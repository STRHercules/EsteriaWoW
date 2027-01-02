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
#include "GameTime.h"
#include "CommandScript.h"
#include "Creature.h"
#include "CreatureScript.h"
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "MotionMaster.h"
#include "MoveSplineInit.h"
#include <cmath>
#include "ObjectAccessor.h"
#include "Opcodes.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "SeamlessShips.h"
#include "TemporarySummon.h"
#include "Vehicle.h"
#include "WorldPacket.h"
#include "WorldScript.h"
#include "WorldSessionMgr.h"
#include "WorldState.h"
#include <algorithm>
#include <chrono>
#include <functional>
#include <iterator>
#include <mutex>
#include <set>
#include <unordered_map>

using namespace Acore::ChatCommands;

namespace
{
    enum class SwapMode : uint8
    {
        Stream   = 0, // destination tiles differ: stream them in without blocking
        Adopt    = 1, // destination tiles are identical: keep the parsed ones
        Relocate = 2, // no teleport follows: the server moved the player already (Map::SeamlessTransfer)
        Sea      = 3  // no transfer at all: the clock and the settings every client makes its waves from
    };

    // Relocate also carries the shift (dx, dy) the server applied: the client moves itself and the `keep` objects
    // (everyone travelling with it) by that much, and nothing else.
    void SendTransferPacket(Player* player, uint32 mapId, SwapMode mode, std::vector<ObjectGuid> const& keep = {},
        float dx = 0.0f, float dy = 0.0f)
    {
        WorldPacket data(SMSG_ESTERIA_SEAMLESS_TRANSFER, 4 + 1 + 1 + keep.size() * 8 + 8);
        data << uint32(mapId);
        data << uint8(mode);
        data << uint8(keep.size());

        for (ObjectGuid const& guid : keep)
            data << guid;

        if (mode == SwapMode::Relocate)
            data << dx << dy;

        player->SendDirectMessage(&data);
    }

    enum class SeaWeather : uint8
    {
        Auto      = 0, // follows the storms
        Calm      = 1,
        Rough     = 2,
        Storm     = 3,
        Hurricane = 4
    };

    constexpr char const* SeaWeatherNames[] = { "auto", "calm", "rough", "storm", "hurricane" };
    constexpr uint32 SeaWorldState = 20100;
    constexpr uint32 SeaMaxSize = 300;
    constexpr uint32 SeaMaxRoller = 200;
    constexpr uint32 SeaSendIntervalMs = 10000;

    // The waves of the whole realm (.waves). Clients compute them from the clock, the place and these alone, so that
    // all of them see the same sea and the same ships on it. Main thread only.
    struct SeaSettings
    {
        bool on = true;
        uint32 size = 100;   // percent
        uint32 roller = 100; // percent: the tall breaking wave
        SeaWeather weather = SeaWeather::Auto;

        // One 32-bit world state, as the database keeps them. The top bit tells it from a realm that has none yet.
        [[nodiscard]] uint32 Pack() const
        {
            return 0x80000000 | (on ? 1 : 0) | size << 1 | roller << 10 | uint32(weather) << 18;
        }

        void Unpack(uint32 packed)
        {
            if (!(packed & 0x80000000))
                return;

            on = packed & 1;
            size = std::min((packed >> 1) & 0x1FF, SeaMaxSize);
            roller = std::min((packed >> 10) & 0xFF, SeaMaxRoller);
            weather = SeaWeather(std::min((packed >> 18) & 0x7, uint32(SeaWeather::Hurricane)));
        }
    };

    SeaSettings Sea;

    WorldPacket SeaPacket()
    {
        using namespace std::chrono;
        WorldPacket data(SMSG_ESTERIA_SEAMLESS_TRANSFER, 4 + 1 + 1 + 8 + 4 + 4 + 1);
        data << uint32(0);
        data << uint8(SwapMode::Sea);
        data << uint8(0);
        data << uint64(duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count());
        data << float(Sea.on ? Sea.size / 100.0f : 0.0f);
        data << float(Sea.roller / 100.0f);
        data << uint8(Sea.weather);
        return data;
    }

    void SendSea()
    {
        WorldPacket data = SeaPacket();
        sWorldSessionMgr->SendGlobalMessage(&data);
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

    // Ships are driveable creature vehicles kept at the surface (SeamlessShips.h: hulls and tiers). Hulls were
    // measured moving at run speed (speed_run); the GM test ship (.seamless ship) uses TestShipEntry.

    struct BoundaryState final : DataMap::Base
    {
        uint32 checkTimer = 0;
        uint32 cooldown = 0;
        ObjectGuid ship;
        uint32 shipMap = 0;
        bool pack = false;
        bool hearth = false;
        uint32 landingMs = 0;
        uint32 landingPhase = 0;
        Position saved;
        uint32 saveMs = 0;
        float cruiseSpeed = 0.0f;
        float heading = 0.0f;
        Position destination;
        bool underway = false;
    };

    BoundaryState* GetState(Player* player)
    {
        return player->CustomData.GetDefault<BoundaryState>("SeamlessOcean");
    }

    Creature* DrivenShip(Player* player)
    {
        Unit* base = player->GetVehicleBase();

        if (!base || !IsShipEntry(base->GetEntry()) || base->GetCharmerGUID() != player->GetGUID())
            return nullptr;

        return base->ToCreature();
    }

    // The world thread owns cross-map updates. Map workers only touch local hulls.
    std::mutex FleetLock;
    std::set<ObjectGuid> Fleet;

    Creature* LocateShip(BoundaryState* state)
    {
        if (!state->ship)
            return nullptr;

        Map* map = sMapMgr->FindMap(state->shipMap, 0);
        return map ? map->GetCreature(state->ship) : nullptr;
    }

    void SaveBerth(Player* player, Creature* ship)
    {
        if (!FindHull(ship->GetEntry()) || !ship->IsAlive())
            return;

        BoundaryState* state = GetState(player);
        state->saved.Relocate(*ship);
        state->saveMs = 0;
        CharacterDatabase.DirectExecute("REPLACE INTO seamless_ship_berth "
            "(guid,hull,map_id,phase_mask,x,y,z,facing) VALUES ({},{},{},{},{},{},{},{})",
            player->GetGUID().GetCounter(), ship->GetEntry(), ship->GetMapId(), ship->GetPhaseMask(),
            ship->GetPositionX(), ship->GetPositionY(), ship->GetPositionZ(), ship->GetOrientation());
    }

    void DespawnShip(Player* player, bool logout = false)
    {
        BoundaryState* state = GetState(player);

        state->cruiseSpeed = 0.0f;
        state->underway = false;
        if (!state->ship)
            return;

        {
            std::lock_guard<std::mutex> guard(FleetLock);
            Fleet.erase(player->GetGUID());
        }

        Creature* ship = LocateShip(state);
        if (logout && ship && ship->IsAlive() && (!state->pack || SeamlessShips::UnderFire(ship)))
            SaveBerth(player, ship);
        else
            CharacterDatabase.DirectExecute("DELETE FROM seamless_ship_berth WHERE guid={}",
                player->GetGUID().GetCounter());

        if (ship)
        {
            SeamlessShips::OnShipDespawning(player, ship);
            ship->DespawnOrUnsummon();
        }

        state->pack = false;
        state->hearth = false;
        state->landingMs = 0;
        state->ship.Clear();
    }

    // A driver's ship has a fixed GUID, so it cannot collide with the destination map's own creatures when it
    // travels there (Map::SeamlessTransfer). shortcut: assumes map GUID generators (counting up from 1) never reach
    // 0xF00000; give ships a persistent id when ships move to a DB table.
    ObjectGuid::LowType ShipCounter(Player* player)
    {
        return 0xF00000 | (player->GetGUID().GetCounter() & 0xFFFFF);
    }

    // An active hull loads its own grid, including on a different map from the captain.
    bool SpawnShip(Player* player, Position const& pos, uint32 entry, Map* restored = nullptr, uint32 phase = 0)
    {
        DespawnShip(player);

        Map* map = restored ? restored : player->GetMap();
        TempSummon* ship = new TempSummon(nullptr, player->GetGUID());

        if (!ship->Create(ShipCounter(player), map, restored ? phase : player->GetPhaseMask(), entry, 0, pos.GetPositionX(),
            pos.GetPositionY(), pos.GetPositionZ(), pos.GetOrientation()))
        {
            delete ship;
            return false;
        }

        Position start = pos;
        if (FindHull(entry) && !SeamlessShips::ClearRoute(ship, start))
        {
            delete ship;
            return false;
        }

        ship->SetHomePosition(pos);
        ship->InitStats(0);
        ship->setActive(true);

        if (!map->AddToMap(ship->ToCreature(), true))
        {
            delete ship;
            return false;
        }

        ship->InitSummon();

        BoundaryState* state = GetState(player);
        state->ship = ship->GetGUID();
        state->shipMap = map->GetId();
        {
            std::lock_guard<std::mutex> guard(FleetLock);
            Fleet.insert(player->GetGUID());
        }
        ship->SetWaterWalking(true);
        SeamlessShips::PrepareDeck(player, ship);
        if (!restored)
            player->EnterVehicle(ship, 0);
        ship->SetWaterWalking(true); // again: once the driver's client controls the ship it needs the move packet

        // Forced after boarding, so the change goes to the driver's client, which moves the ship.
        if (Hull const* hull = FindHull(entry))
            ship->SetSpeed(MOVE_TURN_RATE, hull->turnRate / float(M_PI), true);

        SeamlessShips::OnShipSpawned(player, ship);
        SaveBerth(player, ship);

        LOG_INFO("module.seamless", "ship {} summoned for {} on map {}, aboard {}, driving {}", ship->GetGUID().ToString(),
            player->GetName(), map->GetId(), player->GetVehicleBase() == ship, DrivenShip(player) != nullptr);
        return true;
    }

    Boundary const* FindCrossedBoundary(uint32 mapId, Position const& position)
    {
        float x = position.GetPositionX();
        float y = position.GetPositionY();
        int32 tileX = int32(32.0f - y / AdtSize); // ADT x runs along world y, ADT y along world x
        int32 tileY = int32(32.0f - x / AdtSize);

        if (Boundaries.empty() || tileX < 0 || tileX > 63 || tileY < 0 || tileY > 63)
            return nullptr;

        auto it = Boundaries.find(BoundaryKey(mapId, tileX, tileY));

        if (it == Boundaries.end())
            return nullptr;

        Boundary const& b = it->second;
        return x >= b.minX && x <= b.maxX && y >= b.minY && y <= b.maxY ? &b : nullptr;
    }

    void StopCourse(Creature* ship, BoundaryState* state)
    {
        if (state->underway)
        {
            ship->GetMotionMaster()->Clear();
            ship->StopMoving();
        }

        state->underway = false;
        state->cruiseSpeed = 0.0f;
    }

    // Check the next short leg, including the sea-map margin. Never start an unattended map change.
    bool PlotCourse(Creature* ship, float heading, Position& end)
    {
        for (int i = 0; i <= 16; i += 2)
        {
            end.Relocate(ship->GetPositionX() + i * std::cos(heading), ship->GetPositionY() + i * std::sin(heading),
                ship->GetPositionZ(), heading);
            if (!end.IsPositionValid() || FindCrossedBoundary(ship->GetMapId(), end))
                return false;

            LiquidData liquid = ship->GetMap()->GetLiquidData(ship->GetPhaseMask(), end.GetPositionX(),
                end.GetPositionY(), end.GetPositionZ() + 2.0f, 2.0f, MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN);
            if (liquid.Status == LIQUID_MAP_NO_WATER || liquid.Level - liquid.DepthLevel < 8.0f ||
                std::abs(liquid.Level - ship->GetPositionZ()) > 3.0f)
                return false;
        }

        return SeamlessShips::ClearRoute(ship, end);
    }

    void LeaveDeck(Player* player)
    {
        ObjectGuid guid = player->GetTransGUID();
        if (!player->GetVehicle() && guid.IsCreatureOrVehicle())
            if (Creature* ship = ObjectAccessor::GetCreature(*player, guid))
                if (Vehicle* kit = ship->GetVehicleKit())
                    kit->RemoveWalker(player);
    }

    // Swimmers, flyers and ship captains; no other vehicles or transports.
    bool CanCrossBoundary(Player* player)
    {
        return player->IsInWorld() && player->IsAlive() && !player->IsBeingTeleported() && !player->IsInFlight()
            && (!player->GetVehicle() || DrivenShip(player)) && !player->GetTransport()
            && (player->GetVehicle() || !player->GetTransGUID().IsCreatureOrVehicle());
    }

    // Handoffs move the player (and its ship and crew) without a teleport, shifted by (dx, dy) between frames.
    // Detected during the map update (map threads), done from the world update once no map is updating.
    struct Relocation
    {
        ObjectGuid player;
        uint32 fromMap;
        uint32 toMap;
        float dx;
        float dy;
    };

    std::mutex RelocationLock;
    std::vector<Relocation> PendingRelocations;

    void QueueRelocation(Player* player, uint32 toMap, float dx = 0.0f, float dy = 0.0f)
    {
        std::lock_guard<std::mutex> guard(RelocationLock);
        PendingRelocations.push_back({ player->GetGUID(), player->GetMapId(), toMap, dx, dy });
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

        // Cannon mounts and the galleon deck are vehicles seated on the ship, with their own passengers.
        std::function<void(Unit*)> addAboard = [&](Unit* vehicle)
        {
            for (auto const& [seatId, seat] : vehicle->GetVehicleKit()->Seats)
            {
                Unit* passenger = vehicle->GetVehicleKit()->GetPassenger(seatId);

                if (!passenger || passenger == player)
                    continue;

                if (Player* p = passenger->ToPlayer())
                    addPlayer(p);
                else
                {
                    addCreature(passenger);

                    if (passenger->GetVehicleKit())
                        addAboard(passenger);
                }
            }
        };

        if (Creature* ship = DrivenShip(player))
        {
            addCreature(ship);
            addAboard(ship);
            for (Player* walker : ship->GetVehicleKit()->DeckWalkers())
                addPlayer(walker);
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

            // A creature already holding a traveller's GUID on the destination (a ship left behind there, a pet
            // GUID from another map's generator) would collide in its object store: try again after the cooldown.
            auto taken = std::find_if(creatures.begin(), creatures.end(), [to](Creature* c)
            {
                Creature* other = to->GetCreature(c->GetGUID());
                return other && other != c;
            });

            if (taken != creatures.end())
            {
                Creature* stale = to->GetCreature((*taken)->GetGUID());
                LOG_WARN("module.seamless", "{} not relocated to map {}: {} is already there{}", player->GetName(),
                    r.toMap, stale->GetGUID().ToString(),
                    IsShipEntry(stale->GetEntry()) ? " (stale ship, removed)" : "");

                if (IsShipEntry(stale->GetEntry()))
                    stale->DespawnOrUnsummon();

                continue;
            }

            std::vector<ObjectGuid> travelling;

            for (Player* p : players)
                travelling.push_back(p->GetGUID());

            for (Creature* c : creatures)
                travelling.push_back(c->GetGUID());

            for (Player* p : players)
            {
                std::vector<ObjectGuid> keep;
                std::copy_if(travelling.begin(), travelling.end(), std::back_inserter(keep),
                    [p](ObjectGuid g) { return g != p->GetGUID(); });
                SendTransferPacket(p, r.toMap, SwapMode::Relocate, keep, r.dx, r.dy);
                GetState(p)->cooldown = HandoffCooldownMs;
            }

            to->SeamlessTransfer(players, creatures, r.dx, r.dy);

            Unit* base = player->GetVehicleBase();
            LOG_INFO("module.seamless", "{} relocated from map {} to map {} shifted {} {} with {} players, {} "
                "creatures (vehicle {} entry {} map {} charmer {}, controlled {})", player->GetName(), r.fromMap,
                r.toMap, r.dx, r.dy, players.size(),
                creatures.size(), base ? base->GetGUID().ToString() : "none", base ? base->GetEntry() : 0,
                base ? int32(base->GetMapId()) : -1, base ? base->GetCharmerGUID().ToString() : "none",
                player->m_Controlled.size());

            if (Creature* ship = DrivenShip(player))
            {
                GetState(player)->shipMap = ship->GetMapId();
                SaveBerth(player, ship);
                SeamlessShips::OnShipCrossed(player, r.toMap);
            }
        }
    }
}

Creature* SeamlessDrivenShip(Player* player)
{
    if (Creature* ship = DrivenShip(player))
        return ship;

    return GetState(player)->underway ? SeamlessOwnShip(player) : nullptr;
}

bool SeamlessAutopilot(Player* player)
{
    return GetState(player)->cruiseSpeed > 0.0f;
}

bool SeamlessSetCourse(Player* player)
{
    Creature* ship = DrivenShip(player);
    BoundaryState* state = GetState(player);
    if (!ship || ship->GetGUID() != state->ship || !ship->GetVehicleKit()->HasDeck() ||
        !ship->HasUnitMovementFlag(MOVEMENTFLAG_FORWARD) || SeamlessShips::UnderFire(ship) ||
        !PlotCourse(ship, ship->GetOrientation(), state->destination))
        return false;

    state->heading = ship->GetOrientation();
    state->cruiseSpeed = ship->GetSpeed(ship->HasUnitMovementFlag(MOVEMENTFLAG_WALKING) ? MOVE_WALK : MOVE_RUN);
    player->ExitVehicle();
    if (player->GetVehicle())
        StopCourse(ship, state);

    return SeamlessAutopilot(player);
}

bool SeamlessTakeHelm(Player* player)
{
    Creature* ship = SeamlessOwnShip(player);
    if (!ship || !ship->IsAlive() || !player->IsAlive() || player->GetVehicle() ||
        player->GetTransGUID() != ship->GetGUID() || !ship->GetVehicleKit() || !ship->GetVehicleKit()->HasEmptySeat(0))
        return false;

    StopCourse(ship, GetState(player));
    player->EnterVehicle(ship, 0);
    return true;
}

Creature* SeamlessOwnShip(Player* player)
{
    BoundaryState* state = GetState(player);
    return state->shipMap == player->GetMapId() ? ObjectAccessor::GetCreature(*player, state->ship) : nullptr;
}

uint32 SeamlessDeployedHull(Player* player)
{
    return GetState(player)->ship.GetEntry();
}

void SeamlessHearth(Player* player)
{
    BoundaryState* state = GetState(player);
    ChatHandler chat(player->GetSession());
    if (!state->ship || state->pack)
        chat.SendNotification("Summon your ship before using the Ship Hearth.");
    else if (player->GetTransGUID() == state->ship || DrivenShip(player))
        chat.SendNotification("You are already aboard.");
    else if (!player->IsAlive() || player->IsInFlight() || player->IsBeingTeleported() || player->GetVehicle())
        chat.SendNotification("You cannot return to your ship right now.");
    else if (!state->landingMs)
        state->hearth = true;
}

bool SeamlessPackRemote(Player* player)
{
    BoundaryState* state = GetState(player);
    if (!state->ship || state->shipMap == player->GetMapId())
        return false;

    state->pack = true;
    return true;
}

void SeamlessRestoreShip(Player* player, uint32 entry, uint32 mapId, uint32 phase, Position const& pos)
{
    auto const* record = sMapStore.LookupEntry(mapId);
    if (!record || record->Instanceable() || !phase || !MapMgr::IsValidMapCoord(mapId, pos))
        return;

    if (Map* map = sMapMgr->CreateBaseMap(mapId))
        if (!SpawnShip(player, pos, entry, map, phase))
            LOG_ERROR("module.seamless", "Cannot restore hull {} on map {}", entry, mapId);
}

bool SeamlessBorderTile(uint32 mapId, float x, float y)
{
    return Acore::IsValidMapCoord(x, y) &&
        Boundaries.count(BoundaryKey(mapId, uint32(32.0f - y / AdtSize), uint32(32.0f - x / AdtSize)));
}

bool SeamlessSpawnShip(Player* player, Position const& pos, uint32 entry)
{
    return SpawnShip(player, pos, entry);
}

void SeamlessDespawnShip(Player* player)
{
    DespawnShip(player);
}

uint32 SeamlessShipCounter(Player* player)
{
    return ShipCounter(player);
}

// Starts a handoff when a player crosses a boundary; logs each completed map change.
class SeamlessOceanPlayerScript : public PlayerScript
{
public:
    SeamlessOceanPlayerScript() : PlayerScript("SeamlessOceanPlayerScript",
        { PLAYERHOOK_ON_MAP_CHANGED, PLAYERHOOK_ON_UPDATE, PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_ON_BEFORE_TELEPORT,
          PLAYERHOOK_ON_LOGIN }) { }

    void OnPlayerLogin(Player* player) override
    {
        WorldPacket data = SeaPacket();
        player->SendDirectMessage(&data);
    }

    void OnPlayerLogout(Player* player) override
    {
        LeaveDeck(player);
        DespawnShip(player, true);
    }

    // Leave a moored vessel in its original map when the captain teleports.
    bool OnPlayerBeforeTeleport(Player* player, uint32 /*mapId*/, float /*x*/, float /*y*/, float /*z*/,
        float /*o*/, uint32 /*options*/, Unit* /*target*/) override
    {
        if (Creature* ship = SeamlessOwnShip(player))
        {
            StopCourse(ship, GetState(player));
            if (DrivenShip(player) == ship)
                player->ExitVehicle();
        }
        LeaveDeck(player);
        return true;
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

        if (!player->IsInWorld() || player->IsBeingTeleported())
            return;

        // Complete a hearth on the first destination map tick. At the previous
        // one-second fleet cadence a captain could already have fallen through.
        if (state->landingMs)
        {
            state->landingMs = state->landingMs > diff ? state->landingMs - diff : 0;
            Creature* ship = SeamlessOwnShip(player);
            if (!state->landingMs || !player->IsAlive() || player->GetTransGUID() || player->GetVehicle())
            {
                state->landingMs = 0;
                return;
            }

            if (!ship || !ship->IsAlive() || !ship->GetVehicleKit() || !ship->GetVehicleKit()->HasDeck() ||
                !player->InSamePhase(ship))
                return;

            Position dest = SeamlessShips::HearthLanding(player, ship);
            if (player->GetExactDist2d(&dest) > 8.0f || std::abs(player->GetPositionZ() - dest.GetPositionZ()) > 40.0f)
            {
                state->landingMs = 0;
                return;
            }

            if (!player->HaveAtClient(ship))
                player->UpdateVisibilityOf(ship);
            if (!player->HaveAtClient(ship))
                return;

            Vehicle* deck = ship->GetVehicleKit();
            deck->BeginDeckExit(player);
            player->RemoveUnitMovementFlag(MOVEMENTFLAG_SWIMMING | MOVEMENTFLAG_FALLING);
            player->SetFallInformation(GameTime::GetGameTime().count(), dest.GetPositionZ());
            Movement::MoveSplineInit land(player);
            land.MoveTo(dest.GetPositionX(), dest.GetPositionY(), dest.GetPositionZ(), false);
            land.SetFacing(deck->DeckExitFacing());
            land.SetVelocity(30.0f);
            land.SetTransportExit();
            if (!land.Launch())
                deck->RemoveWalker(player);
            else
            {
                state->landingMs = 0;
                LOG_INFO("module.seamless", "Ship Hearth attached captain to {} on map {}", ship->GetGUID().ToString(), ship->GetMapId());
            }
            return;
        }

        if (state->checkTimer > diff)
        {
            state->checkTimer -= diff;
            return;
        }

        state->checkTimer = BoundaryCheckIntervalMs;

        if (state->ship && state->shipMap == player->GetMapId())
        {
            Creature* ship = SeamlessOwnShip(player);
            if (!ship)
                return; // The world tick owns cross-map lookup and missing-hull cleanup.
            if (!ship->IsAlive())
                DespawnShip(player);
            else if (DrivenShip(player))
            {
                StopCourse(ship, state);
            }
            else
            {
                bool walking = player->GetTransGUID() == state->ship && !player->GetVehicle();
                if (SeamlessAutopilot(player))
                {
                    if (!player->IsAlive() || ship->GetCharmerGUID() || SeamlessShips::UnderFire(ship) ||
                        (!walking && state->underway))
                        StopCourse(ship, state);
                    else if (walking)
                    {
                        if (!PlotCourse(ship, state->heading, state->destination))
                            StopCourse(ship, state);
                        else
                        {
                            Movement::MoveSplineInit sail(ship);
                            sail.MoveTo(state->destination.GetPositionX(), state->destination.GetPositionY(),
                                state->destination.GetPositionZ(), false);
                            sail.SetVelocity(state->cruiseSpeed);
                            sail.Launch();
                            state->underway = true;
                        }
                    }
                }

                if (walking || player->GetVehicle())
                    return;
            }
        }

        if (state->cooldown || !CanCrossBoundary(player))
            return;

        Boundary const* boundary = FindCrossedBoundary(player->GetMapId(), *player);

        // A realm without the destination map row (e.g. live) never hands off.
        if (!boundary || !sMapStore.LookupEntry(boundary->toMap))
            return;

        LOG_INFO("module.seamless", "{} crossed the boundary of map {} into map {}", player->GetName(),
            boundary->fromMap, boundary->toMap);

        // Set now: the relocation runs later (world update) and must not be queued again every check.
        state->cooldown = HandoffCooldownMs;

        // No teleport: the player (and its ship and crew) change map, shifted between coordinate frames.
        QueueRelocation(player, boundary->toMap, boundary->dx, boundary->dy);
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

        static ChatCommandTable wavesTable =
        {
            { "on",      HandleWavesOnCommand,      SEC_GAMEMASTER, Console::Yes },
            { "off",     HandleWavesOffCommand,     SEC_GAMEMASTER, Console::Yes },
            { "size",    HandleWavesSizeCommand,    SEC_GAMEMASTER, Console::Yes },
            { "roller",  HandleWavesRollerCommand,  SEC_GAMEMASTER, Console::Yes },
            { "weather", HandleWavesWeatherCommand, SEC_GAMEMASTER, Console::Yes },
            { "reset",   HandleWavesResetCommand,   SEC_GAMEMASTER, Console::Yes },
            { "",        HandleWavesCommand,        SEC_GAMEMASTER, Console::Yes }
        };

        static ChatCommandTable commandTable =
        {
            { "seamless", seamlessTable },
            { "waves",    wavesTable }
        };

        return commandTable;
    }

    // .waves — the realm's waves as they are set. Every change is saved and reaches all players at once.
    static bool HandleWavesCommand(ChatHandler* handler)
    {
        handler->PSendSysMessage("Waves for the whole realm: {}, size {:.2f}, roller {:.2f}, weather {}.",
            Sea.on ? "on" : "off", Sea.size / 100.0f, Sea.roller / 100.0f, SeaWeatherNames[uint8(Sea.weather)]);
        handler->SendSysMessage("Change with .waves on | off | size 0-3 | roller 0-2 | "
            "weather auto/calm/rough/storm/hurricane | reset");
        return true;
    }

    static bool ApplySea(ChatHandler* handler)
    {
        sWorldState->setWorldState(SeaWorldState, Sea.Pack());
        SendSea();
        return HandleWavesCommand(handler);
    }

    static bool HandleWavesOnCommand(ChatHandler* handler)
    {
        Sea.on = true;
        return ApplySea(handler);
    }

    static bool HandleWavesOffCommand(ChatHandler* handler)
    {
        Sea.on = false;
        return ApplySea(handler);
    }

    static bool HandleWavesResetCommand(ChatHandler* handler)
    {
        Sea = SeaSettings();
        return ApplySea(handler);
    }

    static bool SetSeaPercent(ChatHandler* handler, float value, uint32 most, uint32& percent)
    {
        if (!(value >= 0.0f && value * 100.0f <= most))
        {
            handler->SendErrorMessage("Give a number from 0 to {}.", most / 100);
            return false;
        }

        percent = uint32(std::lround(value * 100.0f));
        return ApplySea(handler);
    }

    static bool HandleWavesSizeCommand(ChatHandler* handler, float size)
    {
        return SetSeaPercent(handler, size, SeaMaxSize, Sea.size);
    }

    static bool HandleWavesRollerCommand(ChatHandler* handler, float roller)
    {
        return SetSeaPercent(handler, roller, SeaMaxRoller, Sea.roller);
    }

    static bool HandleWavesWeatherCommand(ChatHandler* handler, std::string name)
    {
        for (uint8 i = 0; i < std::size(SeaWeatherNames); ++i)
        {
            if (name == SeaWeatherNames[i])
            {
                Sea.weather = SeaWeather(i);
                return ApplySea(handler);
            }
        }

        handler->SendErrorMessage("Weather is auto, calm, rough, storm or hurricane.");
        return false;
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

        if (!SpawnShip(player, player->GetPosition(), TestShipEntry))
        {
            handler->SendErrorMessage("Could not summon creature {} (is seamless_test_ship.sql applied?).",
                TestShipEntry);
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
        Sea.Unpack(uint32(sWorldState->getWorldState(SeaWorldState)));
    }

    // Runs after MapMgr::Update has waited for every map thread.
    void OnUpdate(uint32 diff) override
    {
        ProcessRelocations();

        // Again and again, as one late packet would leave that player's waves behind the others'.
        _seaElapsed += diff;
        if (_seaElapsed >= SeaSendIntervalMs)
        {
            _seaElapsed = 0;
            SendSea();
        }

        _elapsed += diff;
        if (_elapsed < IN_MILLISECONDS)
            return;

        std::set<ObjectGuid> fleet;
        {
            std::lock_guard<std::mutex> guard(FleetLock);
            fleet = Fleet;
        }

        for (ObjectGuid guid : fleet)
        {
            Player* captain = ObjectAccessor::FindPlayer(guid);
            if (!captain)
                continue;

            BoundaryState* state = GetState(captain);
            Creature* ship = LocateShip(state);
            if (!ship && state->landingMs && !state->pack && !captain->IsBeingTeleported() &&
                captain->GetMapId() == state->shipMap && state->landingPhase &&
                SeamlessShips::CanRecoverHearth(captain, state->ship.GetEntry()))
            {
                // One recovery attempt only for a hull lost during this transfer.
                // Never resurrect a death, a packed vessel or a stale login berth.
                uint32 phase = state->landingPhase;
                state->landingPhase = 0;
                Position saved = state->saved;
                if (SpawnShip(captain, saved, state->ship.GetEntry(), captain->GetMap(), phase))
                {
                    state->landingMs = 10000;
                    ship = LocateShip(state);
                }
            }

            if (!ship && state->landingMs && captain->IsBeingTeleported())
                continue;

            if (!ship || !ship->IsAlive())
            {
                if (state->hearth || state->landingMs)
                    ChatHandler(captain->GetSession()).SendNotification("Your vessel is no longer afloat.");
                DespawnShip(captain);
                continue;
            }

            if (state->pack)
            {
                state->pack = false;
                if (!SeamlessShips::UnderFire(ship))
                    DespawnShip(captain);
                else
                    ChatHandler(captain->GetSession()).SendNotification("Your ship is under fire.");
                continue;
            }

            // Resolve the live hull only after all map workers finish. The berth
            // saved in the database may be several seconds behind a sailing ship.
            if (state->hearth)
            {
                state->hearth = false;
                if (!captain->IsAlive() || captain->IsBeingTeleported() || captain->IsInFlight() ||
                    captain->GetVehicle() || !captain->InSamePhase(ship) || !ship->GetVehicleKit() ||
                    !ship->GetVehicleKit()->HasDeck() || !FindHull(ship->GetEntry()))
                {
                    ChatHandler(captain->GetSession()).SendNotification("Your ship's deck is unavailable.");
                    continue;
                }

                StopCourse(ship, state);
                SaveBerth(captain, ship);
                state->landingPhase = ship->GetPhaseMask();
                Position dest = SeamlessShips::HearthLanding(captain, ship);
                if (dest.IsPositionValid() && captain->TeleportTo(ship->GetMapId(), dest.GetPositionX(),
                    dest.GetPositionY(), dest.GetPositionZ() + 0.5f, dest.GetOrientation()))
                    state->landingMs = 30000;
                else
                    ChatHandler(captain->GetSession()).SendNotification("Unable to return to your vessel.");
                continue;
            }

            if (!ship->GetCharmerGUID() && !state->underway)
                ship->SetHomePosition(*ship);

            SeamlessShips::PublishMoored(captain, ship);

            state->saveMs += _elapsed;
            if (state->saveMs >= 15000 && (state->saved.GetExactDist(ship) > 0.01f ||
                state->saved.GetOrientation() != ship->GetOrientation()))
                SaveBerth(captain, ship);
        }
        _elapsed = 0;
    }

private:
    uint32 _elapsed = 0;
    uint32 _seaElapsed = 0;
};

void AddSeamlessOceanScripts()
{
    new SeamlessOceanCommandScript();
    new SeamlessOceanPlayerScript();
    new SeamlessOceanWorldScript();
    AddSeamlessShipsScripts();
}
