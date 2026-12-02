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
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "TemporarySummon.h"
#include "Vehicle.h"
#include "WorldPacket.h"
#include "WorldScript.h"
#include <algorithm>
#include <iterator>
#include <mutex>
#include <unordered_map>

using namespace Acore::ChatCommands;

namespace
{
    // shortcut: raw opcode instead of an Opcodes.h entry (that header rebuilds the whole core); move it there
    // when the prototype becomes a feature. Must match wowdecomp Client.cpp.
    constexpr uint16 SMSG_ESTERIA_SEAMLESS_TRANSFER = 0x54F;

    enum class SwapMode : uint8
    {
        Stream   = 0, // destination tiles differ: stream them in without blocking
        Adopt    = 1, // destination tiles are identical: keep the parsed ones
        Relocate = 2  // no teleport follows: the server moved the player already (Map::SeamlessTransfer)
    };

    void SendTransferPacket(Player* player, uint32 mapId, SwapMode mode, std::vector<ObjectGuid> const& keep = {})
    {
        WorldPacket data(SMSG_ESTERIA_SEAMLESS_TRANSFER, 4 + 1 + 1 + keep.size() * 8);
        data << uint32(mapId);
        data << uint8(mode);
        data << uint8(keep.size());

        for (ObjectGuid const& guid : keep)
            data << guid;

        player->SendDirectMessage(&data);
    }

    // keep: objects the client should not take out of range because the new map sends them again under the same
    // GUIDs (the ship and the others aboard), so they stay the same objects on the client.
    bool SendSeamlessTransfer(Player* player, uint32 mapId, float x, float y, float z, float o, SwapMode mode,
        std::vector<ObjectGuid> const& keep = {})
    {
        SendTransferPacket(player, mapId, mode, keep);

        LOG_INFO("module.seamless", "Seamless transfer of {} from map {} to map {} ({}) at {} {} {}, keeping {}",
            player->GetName(), player->GetMapId(), mapId, mode == SwapMode::Adopt ? "adopt" : "stream", x, y, z,
            keep.size());

        bool ok = player->TeleportTo(mapId, x, y, z, o, TELE_TO_NOT_LEAVE_COMBAT | TELE_TO_NOT_UNSUMMON_PET);
        LOG_INFO("module.seamless", "  TeleportTo -> {}, far {}, in world {}", ok, player->IsBeingTeleportedFar(),
            player->IsInWorld());
        return ok;
    }

    // A player on fromMap inside the rect is handed off to toMap at its position plus (dx, dy): zero within one
    // coordinate frame (continent <-> its sea), a rigid shift between frames (sea <-> sea).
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

    // Handoff rules per (map, ADT tile) from `seamless_ocean_boundary`, generated with the sea maps by
    // tools/make_ocean_maps.py (tile ownership + a 50 yd margin on each side that leads elsewhere). Filled once at
    // startup and never changed afterwards, so pointers into it stay valid.
    std::unordered_map<uint32, Boundary> Boundaries;

    uint32 BoundaryKey(uint32 mapId, uint32 tileX, uint32 tileY)
    {
        return (mapId << 12) | (tileY << 6) | tileX;
    }

    void LoadBoundaries()
    {
        // A realm without the generated table (e.g. live) has no sea maps and never hands off.
        if (!WorldDatabase.Query("SHOW TABLES LIKE 'seamless_ocean_boundary'"))
        {
            LOG_INFO("module.seamless", "Seamless Ocean: no seamless_ocean_boundary table, boundary handoffs off");
            return;
        }

        QueryResult result = WorldDatabase.Query("SELECT `map`, `tile_x`, `tile_y`, `to_map`, `mode`, `min_x`, "
            "`max_x`, `min_y`, `max_y`, `dx`, `dy` FROM `seamless_ocean_boundary`");

        if (!result)
            return;

        do
        {
            Field* f = result->Fetch();
            Boundary b{ f[0].Get<uint32>(), f[3].Get<uint32>(), SwapMode(f[4].Get<uint8>()), f[5].Get<float>(),
                f[6].Get<float>(), f[7].Get<float>(), f[8].Get<float>(), f[9].Get<float>(), f[10].Get<float>() };
            Boundaries[BoundaryKey(b.fromMap, f[1].Get<uint8>(), f[2].Get<uint8>())] = b;
        } while (result->NextRow());

        LOG_INFO("module.seamless", "Seamless Ocean: loaded {} boundary tiles", Boundaries.size());
    }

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

    // A driver's ship has the same GUID on every map, so a client that kept it across a handoff gets it back as the
    // same object. shortcut: assumes map GUID generators (counting up from 1) never reach 0xF00000; give ships a
    // persistent id when ships move to a DB table.
    ObjectGuid::LowType ShipCounter(Player* player)
    {
        return 0xF00000 | (player->GetGUID().GetCounter() & 0xFFFFF);
    }

    // Map::SummonCreature with the driver's fixed ship GUID instead of a generated one (at the player, so the grid
    // is loaded).
    bool SpawnShip(Player* player, Position const& pos)
    {
        DespawnShip(player);

        Map* map = player->GetMap();
        TempSummon* ship = new TempSummon(nullptr, player->GetGUID());

        if (!ship->Create(ShipCounter(player), map, player->GetPhaseMask(), ShipEntry, 0, pos.GetPositionX(),
            pos.GetPositionY(), pos.GetPositionZ(), pos.GetOrientation()))
        {
            delete ship;
            return false;
        }

        ship->SetHomePosition(pos);
        ship->InitStats(0);

        if (!map->AddToMap(ship->ToCreature(), true))
        {
            delete ship;
            return false;
        }

        ship->InitSummon();

        GetState(player)->ship = ship->GetGUID();
        ship->SetWaterWalking(true);
        player->EnterVehicle(ship, 0);
        ship->SetWaterWalking(true); // again: once the driver's client controls the ship it needs the move packet
        LOG_INFO("module.seamless", "ship {} summoned for {} on map {}, aboard {}, driving {}", ship->GetGUID().ToString(),
            player->GetName(), map->GetId(), player->GetVehicleBase() == ship, DrivenShip(player) != nullptr);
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
        float x = player->GetPositionX();
        float y = player->GetPositionY();
        int32 tileX = int32(32.0f - y / AdtSize); // ADT x runs along world y, ADT y along world x
        int32 tileY = int32(32.0f - x / AdtSize);

        if (Boundaries.empty() || tileX < 0 || tileX > 63 || tileY < 0 || tileY > 63)
            return nullptr;

        auto it = Boundaries.find(BoundaryKey(player->GetMapId(), tileX, tileY));

        if (it == Boundaries.end())
            return nullptr;

        Boundary const& b = it->second;
        return x >= b.minX && x <= b.maxX && y >= b.minY && y <= b.maxY ? &b : nullptr;
    }

    // Swimmers, flyers and the driver of the test ship; no other vehicles or transports.
    bool CanCrossBoundary(Player* player)
    {
        return player->IsInWorld() && player->IsAlive() && !player->IsBeingTeleported() && !player->IsInFlight()
            && (!player->GetVehicle() || DrivenShip(player)) && !player->GetTransport();
    }

    // Same-frame handoffs (continent <-> its sea) move the player without a teleport. Detected during the map
    // update (map threads), done from the world update once no map is updating.
    struct Relocation
    {
        ObjectGuid player;
        uint32 fromMap;
        uint32 toMap;
    };

    std::mutex RelocationLock;
    std::vector<Relocation> PendingRelocations;

    void QueueRelocation(Player* player, uint32 toMap)
    {
        std::lock_guard<std::mutex> guard(RelocationLock);
        PendingRelocations.push_back({ player->GetGUID(), player->GetMapId(), toMap });
    }

    // A player and what travels with it: its pet and other summons (totems are dropped), and when it drives the
    // ship, the ship and everyone aboard with their own summons.
    void GatherTravellers(Player* player, std::vector<Player*>& players, std::vector<Creature*>& creatures)
    {
        auto addCreature = [&](Unit* unit)
        {
            Creature* creature = unit ? unit->ToCreature() : nullptr;

            if (creature && creature->IsInWorld() && creature->GetMap() == player->GetMap()
                && std::find(creatures.begin(), creatures.end(), creature) == creatures.end())
                creatures.push_back(creature);
        };

        auto addPlayer = [&](Player* p)
        {
            players.push_back(p);
            p->UnsummonAllTotems();

            for (Unit* controlled : p->m_Controlled)
                addCreature(controlled);
        };

        addPlayer(player);

        if (Creature* ship = DrivenShip(player))
        {
            addCreature(ship);

            for (auto const& [seatId, seat] : ship->GetVehicleKit()->Seats)
            {
                Unit* passenger = ship->GetVehicleKit()->GetPassenger(seatId);

                if (!passenger || passenger == player)
                    continue;

                if (Player* p = passenger->ToPlayer())
                    addPlayer(p);
                else
                    addCreature(passenger);
            }
        }
    }

    void ProcessRelocations()
    {
        std::vector<Relocation> todo;
        {
            std::lock_guard<std::mutex> guard(RelocationLock);
            todo.swap(PendingRelocations);
        }

        for (Relocation const& r : todo)
        {
            Player* player = ObjectAccessor::FindPlayer(r.player);

            // Re-checked: the player may have died, logged out or moved since the map update queued it.
            if (!player || !player->IsInWorld() || player->GetMapId() != r.fromMap || player->IsBeingTeleported())
                continue;

            Map* to = sMapMgr->CreateBaseMap(r.toMap);

            if (!to || to->Instanceable())
                continue;

            std::vector<Player*> players;
            std::vector<Creature*> creatures;
            GatherTravellers(player, players, creatures);

            for (Player* p : players)
            {
                SendTransferPacket(p, r.toMap, SwapMode::Relocate);
                GetState(p)->cooldown = HandoffCooldownMs;
            }

            to->SeamlessTransfer(players, creatures);

            Unit* base = player->GetVehicleBase();
            LOG_INFO("module.seamless", "{} relocated from map {} to map {} with {} players, {} creatures (vehicle "
                "{} entry {} map {} charmer {}, controlled {})", player->GetName(), r.fromMap, r.toMap, players.size(),
                creatures.size(), base ? base->GetGUID().ToString() : "none", base ? base->GetEntry() : 0,
                base ? int32(base->GetMapId()) : -1, base ? base->GetCharmerGUID().ToString() : "none",
                player->m_Controlled.size());
        }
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

        // Every update, not every check: the driver is off the ship until it is back. Not from OnPlayerMapChanged:
        // that runs inside Map::AddPlayerToMap.
        if (state->shipPending && player->IsInWorld() && !player->IsBeingTeleported())
        {
            state->shipPending = false;
            bool ok = SpawnShip(player, player->GetPosition());
            LOG_INFO("module.seamless", "  ship for {} {} on map {}", player->GetName(),
                ok ? "re-boarded" : "could not be summoned", player->GetMapId());
            return;
        }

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
            HandOff(player, state, *boundary, state->delayedPos, nullptr, true,
                std::move(state->delayedPassengers));
            return;
        }

        if (!state->passengers.empty() && !state->shipPending)
            BoardWaitingPassengers(player, state);

        // The driver left the ship (or it died): clear it away.
        if (!state->ship.IsEmpty() && !DrivenShip(player))
        {
            Unit* base = player->GetVehicleBase();
            LOG_INFO("module.seamless", "{} no longer drives ship {} (vehicle {}, charmer {}): despawning, found {}",
                player->GetName(), state->ship.ToString(), base ? base->GetGUID().ToString() : "none",
                base ? base->GetCharmerGUID().ToString() : "none",
                ObjectAccessor::GetCreature(*player, state->ship) != nullptr);
            DespawnShip(player);
        }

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

        // Same coordinate frame: no teleport, the player (and its ship and crew) just change map.
        if (boundary->dx == 0.0f && boundary->dy == 0.0f)
        {
            QueueRelocation(player, boundary->toMap);
            return;
        }

        Position pos = player->GetPosition();

        Creature* ship = DrivenShip(player);

        if (!ship)
        {
            HandOff(player, state, *boundary, pos, nullptr, false, {});
            return;
        }

        pos = ship->GetPosition();
        std::vector<ShipPassenger> passengers = PlayerPassengers(ship);
        ship->GetVehicleKit()->RemoveAllPassengers();

        for (ShipPassenger const& p : passengers)
            if (Player* passenger = ObjectAccessor::FindPlayer(p.guid))
                GetState(passenger)->cooldown = HandoffCooldownMs; // off the ship inside the box: no own handoff

        if (boundary->dx == 0.0f && boundary->dy == 0.0f)
        {
            HandOff(player, state, *boundary, pos, ship, true, std::move(passengers));
            return;
        }

        DespawnShip(player);
        state->delayed = boundary;
        state->delayedPos = pos;
        state->delayedPassengers = std::move(passengers);
        state->delayedWait = ShipExitDelayMs;
    }

private:
    // Hands the player (and, with a ship, its passengers) to boundary.toMap at pos + (dx, dy); the ship is summoned
    // and everyone re-seated once they arrive. `ship` is the emptied old ship when it still exists (crossings within
    // one frame): the clients keep it and everyone aboard, and it is despawned only once they all left its map.
    static void HandOff(Player* player, BoundaryState* state, Boundary const& boundary, Position const& pos,
        Creature* ship, bool withShip, std::vector<ShipPassenger> passengers)
    {
        // A frame change moves only the client's own player, so there everything else is sent again instead.
        std::vector<ObjectGuid> crew;

        if (ship && boundary.dx == 0.0f && boundary.dy == 0.0f)
        {
            crew.push_back(ship->GetGUID());
            crew.push_back(player->GetGUID());

            for (ShipPassenger const& p : passengers)
                crew.push_back(p.guid);
        }

        auto keepFor = [&crew](ObjectGuid self)
        {
            std::vector<ObjectGuid> keep;
            std::copy_if(crew.begin(), crew.end(), std::back_inserter(keep), [&](ObjectGuid g) { return g != self; });
            return keep;
        };

        float const destX = pos.GetPositionX() + boundary.dx;
        float const destY = pos.GetPositionY() + boundary.dy;
        bool ok = SendSeamlessTransfer(player, boundary.toMap, destX, destY, pos.GetPositionZ(), pos.GetOrientation(),
            boundary.mode, keepFor(player->GetGUID()));

        if (!withShip)
            return;

        if (!ok)
        {
            // Refused: put the driver back aboard where they were; passengers stay off.
            if (ship)
                player->EnterVehicle(ship, 0);
            else
                SpawnShip(player, pos);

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
                pos.GetOrientation(), boundary.mode, keepFor(p.guid)))
            {
                GetState(passenger)->cooldown = HandoffCooldownMs;
                state->passengers.push_back(p);
            }
        }

        // Only now: a despawn sends the ship's destroy to everyone still on its map at once.
        if (ship)
            ship->DespawnOrUnsummon();

        state->ship.Clear();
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

        if (mode && *mode == "relocate")
        {
            QueueRelocation(player, mapId);
            return true;
        }

        if (mode && *mode == "adopt")
            swapMode = SwapMode::Adopt;
        else if (mode && *mode != "stream")
        {
            handler->SendErrorMessage("Mode must be adopt, stream or relocate.");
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

class SeamlessOceanWorldScript : public WorldScript
{
public:
    SeamlessOceanWorldScript() : WorldScript("SeamlessOceanWorldScript", { WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE })
    { }

    void OnStartup() override
    {
        LoadBoundaries();
    }

    // Runs after MapMgr::Update has waited for every map thread.
    void OnUpdate(uint32 /*diff*/) override
    {
        ProcessRelocations();
    }
};

void AddSeamlessOceanScripts()
{
    new SeamlessOceanCommandScript();
    new SeamlessOceanPlayerScript();
    new SeamlessOceanWorldScript();
}
