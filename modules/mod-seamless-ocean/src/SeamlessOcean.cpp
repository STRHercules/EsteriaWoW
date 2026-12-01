/*
 * Seamless Ocean prototype: a server-authoritative map change without a loading screen.
 *
 * The server arms the client with SMSG_ESTERIA_SEAMLESS_TRANSFER (destination map + client swap mode), then runs the
 * stock far teleport. A client that understands the message skips the loading screen for SMSG_TRANSFER_PENDING /
 * SMSG_NEW_WORLD of that map, swaps terrain in place, keeps the player object and answers with the stock
 * MSG_MOVE_WORLDPORT_ACK, so WorldSession::HandleMoveWorldportAck does the authoritative map change unchanged.
 * A client without the extension ignores the message and gets a normal loading screen.
 */

#include "Chat.h"
#include "CommandScript.h"
#include "Creature.h"
#include "DBCStores.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "TemporarySummon.h"
#include "Vehicle.h"
#include "WorldPacket.h"

using namespace Acore::ChatCommands;

namespace
{
    // shortcut: raw opcode instead of an Opcodes.h entry (that header rebuilds the whole core); move it there
    // when the prototype becomes a feature. Must match wowdecomp Client.cpp.
    constexpr uint16 SMSG_ESTERIA_SEAMLESS_TRANSFER = 0x54F;

    enum class SwapMode : uint8
    {
        Stream = 0, // destination tiles differ: stream them in without blocking
        Adopt  = 1  // destination tiles are identical: keep the parsed ones
    };

    bool SendSeamlessTransfer(Player* player, uint32 mapId, float x, float y, float z, float o, SwapMode mode)
    {
        WorldPacket data(SMSG_ESTERIA_SEAMLESS_TRANSFER, 4 + 1);
        data << uint32(mapId);
        data << uint8(mode);
        player->SendDirectMessage(&data);

        LOG_INFO("module.seamless", "Seamless transfer of {} from map {} to map {} ({}) at {} {} {}",
            player->GetName(), player->GetMapId(), mapId, mode == SwapMode::Adopt ? "adopt" : "stream", x, y, z);

        bool ok = player->TeleportTo(mapId, x, y, z, o, TELE_TO_NOT_LEAVE_COMBAT | TELE_TO_NOT_UNSUMMON_PET);
        LOG_INFO("module.seamless", "  TeleportTo -> {}, far {}, in world {}", ok, player->IsBeingTeleportedFar(),
            player->IsInWorld());
        return ok;
    }

    // A player on fromMap whose position enters the box is handed off to toMap at its position plus (dx, dy):
    // zero within one coordinate frame (continent <-> its sea), a rigid shift between frames (sea <-> sea).
    struct Boundary
    {
        uint32 fromMap;
        uint32 toMap;
        SwapMode mode;
        float minX, maxX, minY, maxY;
        float dx = 0.0f;
        float dy = 0.0f;
    };

    constexpr float AdtSize = 1600.0f / 3.0f;
    constexpr float SeaSeamShift = 49 * AdtSize; // Western Sea ADT x 10 (EK frame) meets Eastern Sea x 59 (Kalimdor)

    // shortcut: hardcoded test boundaries; phase 4 replaces them with lines generated alongside the sea maps.
    // Each pair leaves a gap (hysteresis) so a player cannot ping-pong. West = +y in both frames.
    constexpr Boundary Boundaries[] =
    {
        // EK <-> Western Sea in tiles both have byte-identical (ADT x 22..25, y 52..54), so the client adopts them.
        { 0,    1461, SwapMode::Adopt, -11700.0f, -10700.0f, 4300.0f, 5300.0f },
        { 1461, 0,    SwapMode::Adopt, -11700.0f, -10700.0f, 3300.0f, 4200.0f },
        // Western Sea <-> Eastern Sea, frame change in open water (ADT y 52..53): nothing shared, so it streams.
        { 1461, 1462, SwapMode::Stream, -11700.0f, -10700.0f, 11300.0f, 11733.0f, 0.0f, -SeaSeamShift },
        { 1462, 1461, SwapMode::Stream, -11700.0f, -10700.0f, -15467.0f, -15000.0f, 0.0f, SeaSeamShift },
        // Kalimdor <-> Eastern Sea in Kalimdor's east-edge tile x 55 (ADT y 47..48), identical on both.
        { 1,    1462, SwapMode::Adopt, -9500.0f, -8600.0f, -12800.0f, -12600.0f },
        { 1462, 1,    SwapMode::Adopt, -9500.0f, -8600.0f, -12500.0f, -12267.0f },
    };

    constexpr uint32 BoundaryCheckIntervalMs = 250;
    constexpr uint32 HandoffCooldownMs = 2000; // after a completed handoff, before the next may start

    // Seamless Test Ship: a driveable vehicle (data/sql/db-world/seamless_test_ship.sql). The client swims it at the
    // surface whatever the water-walk flag says, so creature speed_swim sets its speed.
    constexpr uint32 ShipEntry = 9610000;
    constexpr uint32 PassengerWaitMs = 10000; // how long a new ship waits for its passengers to arrive
    // The client is still finishing the vehicle exit when a same-tick handoff arrives, and its move to a shifted
    // position (frame change) is then lost; within a frame nothing moves, so only those crossings wait.
    constexpr uint32 ShipExitDelayMs = 1000;

    struct ShipPassenger
    {
        ObjectGuid guid;
        int8 seat;
    };

    struct BoundaryState final : DataMap::Base
    {
        uint32 checkTimer = 0;
        uint32 cooldown = 0;
        // Creature GUIDs are per map, so the ship is despawned before a handoff and summoned again after it.
        // shortcut: ship identity and its passenger list live on the driver in memory; move them to a DB table
        // when ships must outlive their driver or survive a restart.
        ObjectGuid ship;
        bool shipPending = false;
        std::vector<ShipPassenger> passengers; // players to seat again once they reach the driver's new ship
        uint32 passengerWait = 0;
        // A frame-changing crossing by ship waits ShipExitDelayMs after everyone left the ship before handing off.
        Boundary const* delayed = nullptr;
        Position delayedPos;
        std::vector<ShipPassenger> delayedPassengers;
        uint32 delayedWait = 0;
    };

    BoundaryState* GetState(Player* player)
    {
        return player->CustomData.GetDefault<BoundaryState>("SeamlessOcean");
    }

    Creature* DrivenShip(Player* player)
    {
        Unit* base = player->GetVehicleBase();

        if (!base || base->GetEntry() != ShipEntry || base->GetCharmerGUID() != player->GetGUID())
            return nullptr;

        return base->ToCreature();
    }

    void DespawnShip(Player* player)
    {
        BoundaryState* state = GetState(player);

        if (Creature* ship = ObjectAccessor::GetCreature(*player, state->ship))
            ship->DespawnOrUnsummon();

        state->ship.Clear();
    }

    bool SpawnShip(Player* player, Position const& pos)
    {
        DespawnShip(player);

        Creature* ship = player->SummonCreature(ShipEntry, pos, TEMPSUMMON_MANUAL_DESPAWN);

        if (!ship)
            return false;

        GetState(player)->ship = ship->GetGUID();
        ship->SetWaterWalking(true);
        player->EnterVehicle(ship, 0);
        ship->SetWaterWalking(true); // again: once the driver's client controls the ship it needs the move packet
        return true;
    }

    // Player passengers (not the driver) and their seats. Creature passengers are not carried.
    std::vector<ShipPassenger> PlayerPassengers(Creature* ship)
    {
        std::vector<ShipPassenger> result;
        Vehicle* kit = ship->GetVehicleKit();

        for (auto const& [seatId, seat] : kit->Seats)
            if (Unit* unit = kit->GetPassenger(seatId))
                if (seatId != 0 && unit->IsPlayer())
                    result.push_back({ unit->GetGUID(), seatId });

        return result;
    }

    // Seats each waiting passenger who has arrived on the driver's map; gives up on the rest after PassengerWaitMs.
    void BoardWaitingPassengers(Player* driver, BoundaryState* state)
    {
        Creature* ship = ObjectAccessor::GetCreature(*driver, state->ship);
        state->passengerWait = state->passengerWait > BoundaryCheckIntervalMs
            ? state->passengerWait - BoundaryCheckIntervalMs : 0;

        std::erase_if(state->passengers, [&](ShipPassenger const& p)
        {
            Player* passenger = ObjectAccessor::FindPlayer(p.guid);

            if (ship && passenger && passenger->IsInWorld() && !passenger->IsBeingTeleported()
                && passenger->GetMap() == driver->GetMap())
            {
                passenger->EnterVehicle(ship, p.seat);
                LOG_INFO("module.seamless", "  {} re-boarded {}'s ship in seat {}", passenger->GetName(),
                    driver->GetName(), p.seat);
                return true;
            }

            if (!state->passengerWait || !ship)
            {
                LOG_INFO("module.seamless", "  gave up waiting for passenger {} of {}", p.guid.ToString(),
                    driver->GetName());
                return true;
            }

            return false;
        });
    }

    Boundary const* FindCrossedBoundary(Player* player)
    {
        for (Boundary const& b : Boundaries)
        {
            if (b.fromMap != player->GetMapId())
                continue;

            float x = player->GetPositionX();
            float y = player->GetPositionY();

            if (x >= b.minX && x <= b.maxX && y >= b.minY && y <= b.maxY)
                return &b;
        }

        return nullptr;
    }

    // Swimmers, flyers and the driver of the test ship; no other vehicles or transports.
    bool CanCrossBoundary(Player* player)
    {
        return player->IsInWorld() && player->IsAlive() && !player->IsBeingTeleported() && !player->IsInFlight()
            && (!player->GetVehicle() || DrivenShip(player)) && !player->GetTransport();
    }
}

// Starts a handoff when a player crosses a boundary; logs each completed map change.
class SeamlessOceanPlayerScript : public PlayerScript
{
public:
    SeamlessOceanPlayerScript() : PlayerScript("SeamlessOceanPlayerScript",
        { PLAYERHOOK_ON_MAP_CHANGED, PLAYERHOOK_ON_UPDATE, PLAYERHOOK_ON_LOGOUT }) { }

    void OnPlayerLogout(Player* player) override
    {
        DespawnShip(player);
    }

    void OnPlayerMapChanged(Player* player) override
    {
        LOG_INFO("module.seamless", "  {} is now in world on map {}", player->GetName(), player->GetMapId());
        GetState(player)->cooldown = HandoffCooldownMs;
    }

    void OnPlayerUpdate(Player* player, uint32 diff) override
    {
        BoundaryState* state = GetState(player);
        state->cooldown = state->cooldown > diff ? state->cooldown - diff : 0;

        if (state->checkTimer > diff)
        {
            state->checkTimer -= diff;
            return;
        }

        state->checkTimer = BoundaryCheckIntervalMs;

        if (state->delayed)
        {
            if (state->delayedWait > BoundaryCheckIntervalMs)
            {
                state->delayedWait -= BoundaryCheckIntervalMs;
                return;
            }

            Boundary const* boundary = state->delayed;
            state->delayed = nullptr;
            HandOff(player, state, *boundary, state->delayedPos, true, std::move(state->delayedPassengers));
            return;
        }

        // Not from OnPlayerMapChanged: that runs inside Map::AddPlayerToMap.
        if (state->shipPending && player->IsInWorld() && !player->IsBeingTeleported())
        {
            state->shipPending = false;
            bool ok = SpawnShip(player, player->GetPosition());
            LOG_INFO("module.seamless", "  ship for {} {} on map {}", player->GetName(),
                ok ? "re-boarded" : "could not be summoned", player->GetMapId());
            return;
        }

        if (!state->passengers.empty() && !state->shipPending)
            BoardWaitingPassengers(player, state);

        // The driver left the ship (or it died): clear it away.
        if (!state->ship.IsEmpty() && !DrivenShip(player))
            DespawnShip(player);

        if (state->cooldown || !CanCrossBoundary(player))
            return;

        Boundary const* boundary = FindCrossedBoundary(player);

        // A realm without the destination map row (e.g. live) never hands off.
        if (!boundary || !sMapStore.LookupEntry(boundary->toMap))
            return;

        LOG_INFO("module.seamless", "{} crossed the boundary of map {} into map {}", player->GetName(),
            boundary->fromMap, boundary->toMap);

        // Set before teleporting: a refused teleport must not be retried every check.
        state->cooldown = HandoffCooldownMs;

        Position pos = player->GetPosition();

        Creature* ship = DrivenShip(player);

        if (!ship)
        {
            HandOff(player, state, *boundary, pos, false, {});
            return;
        }

        pos = ship->GetPosition();
        std::vector<ShipPassenger> passengers = PlayerPassengers(ship);
        ship->GetVehicleKit()->RemoveAllPassengers();
        DespawnShip(player);

        for (ShipPassenger const& p : passengers)
            if (Player* passenger = ObjectAccessor::FindPlayer(p.guid))
                GetState(passenger)->cooldown = HandoffCooldownMs; // off the ship inside the box: no own handoff

        if (boundary->dx == 0.0f && boundary->dy == 0.0f)
        {
            HandOff(player, state, *boundary, pos, true, std::move(passengers));
            return;
        }

        state->delayed = boundary;
        state->delayedPos = pos;
        state->delayedPassengers = std::move(passengers);
        state->delayedWait = ShipExitDelayMs;
    }

private:
    // Hands the player (and, with a ship, its passengers) to boundary.toMap at pos + (dx, dy); the ship is summoned
    // and everyone re-seated once they arrive.
    static void HandOff(Player* player, BoundaryState* state, Boundary const& boundary, Position const& pos,
        bool withShip, std::vector<ShipPassenger> passengers)
    {
        float const destX = pos.GetPositionX() + boundary.dx;
        float const destY = pos.GetPositionY() + boundary.dy;
        bool ok = SendSeamlessTransfer(player, boundary.toMap, destX, destY, pos.GetPositionZ(), pos.GetOrientation(),
            boundary.mode);

        if (!withShip)
            return;

        if (!ok)
        {
            SpawnShip(player, pos); // refused: put the driver back aboard where they were; passengers stay off
            return;
        }

        state->shipPending = true;
        state->passengers.clear();
        state->passengerWait = PassengerWaitMs;

        // Passengers travel with the driver; each is seated again when it reaches the new ship.
        for (ShipPassenger const& p : passengers)
        {
            Player* passenger = ObjectAccessor::FindPlayer(p.guid);

            if (passenger && SendSeamlessTransfer(passenger, boundary.toMap, destX, destY, pos.GetPositionZ(),
                pos.GetOrientation(), boundary.mode))
            {
                GetState(passenger)->cooldown = HandoffCooldownMs;
                state->passengers.push_back(p);
            }
        }
    }
};

class SeamlessOceanCommandScript : public CommandScript
{
public:
    SeamlessOceanCommandScript() : CommandScript("SeamlessOceanCommandScript") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable seamlessTable =
        {
            { "go",   HandleGoCommand,   SEC_GAMEMASTER, Console::No },
            { "ship",  HandleShipCommand,  SEC_GAMEMASTER, Console::No },
            { "board", HandleBoardCommand, SEC_GAMEMASTER, Console::No }
        };

        static ChatCommandTable commandTable =
        {
            { "seamless", seamlessTable }
        };

        return commandTable;
    }

    // .seamless go <mapId> [adopt|stream] — moves the GM to the same coordinates on another map
    static bool HandleGoCommand(ChatHandler* handler, uint32 mapId, Optional<std::string> mode)
    {
        Player* player = handler->GetSession()->GetPlayer();

        if (mapId == player->GetMapId())
        {
            handler->SendErrorMessage("Already on map {}.", mapId);
            return false;
        }

        SwapMode swapMode = SwapMode::Stream;

        if (mode && *mode == "adopt")
            swapMode = SwapMode::Adopt;
        else if (mode && *mode != "stream")
        {
            handler->SendErrorMessage("Mode must be adopt or stream.");
            return false;
        }

        if (!SendSeamlessTransfer(player, mapId, player->GetPositionX(), player->GetPositionY(),
            player->GetPositionZ(), player->GetOrientation(), swapMode))
        {
            handler->SendErrorMessage("Teleport to map {} was refused.", mapId);
            return false;
        }

        return true;
    }

    // .seamless board — puts the selected player into a free passenger seat of the GM's ship
    static bool HandleBoardCommand(ChatHandler* handler)
    {
        Player* player = handler->GetSession()->GetPlayer();
        Player* target = handler->getSelectedPlayer();
        Creature* ship = DrivenShip(player);

        if (!ship || !target || target == player)
        {
            handler->SendErrorMessage("Drive your ship (.seamless ship) and select another player.");
            return false;
        }

        int8 seat = ship->GetVehicleKit()->GetNextEmptySeat(0, true);

        if (seat < 0)
        {
            handler->SendErrorMessage("The ship is full.");
            return false;
        }

        target->ExitVehicle();
        target->EnterVehicle(ship, seat);
        handler->PSendSysMessage("{} boards seat {}.", target->GetName(), seat);
        return true;
    }

    // .seamless ship — summons the test ship under the GM and boards it; again to dismiss it
    static bool HandleShipCommand(ChatHandler* handler)
    {
        Player* player = handler->GetSession()->GetPlayer();

        if (!GetState(player)->ship.IsEmpty())
        {
            player->ExitVehicle();
            DespawnShip(player);
            handler->SendSysMessage("Ship dismissed.");
            return true;
        }

        if (player->GetVehicle() || player->GetTransport())
        {
            handler->SendErrorMessage("Leave your vehicle or transport first.");
            return false;
        }

        if (!SpawnShip(player, player->GetPosition()))
        {
            handler->SendErrorMessage("Could not summon creature {} (is seamless_test_ship.sql applied?).", ShipEntry);
            return false;
        }

        return true;
    }
};

void AddSeamlessOceanScripts()
{
    new SeamlessOceanCommandScript();
    new SeamlessOceanPlayerScript();
}
