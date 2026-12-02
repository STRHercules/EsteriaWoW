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

    struct BoundaryState final : DataMap::Base
    {
        uint32 checkTimer = 0;
        uint32 cooldown = 0;
        // shortcut: ship identity lives on the driver in memory; move it to a DB table when ships must outlive
        // their driver or survive a restart.
        ObjectGuid ship;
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

    // A driver's ship has a fixed GUID, so it cannot collide with the destination map's own creatures when it
    // travels there (Map::SeamlessTransfer). shortcut: assumes map GUID generators (counting up from 1) never reach
    // 0xF00000; give ships a persistent id when ships move to a DB table.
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
                    stale->GetEntry() == ShipEntry ? " (stale ship, removed)" : "");

                if (stale->GetEntry() == ShipEntry)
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
        }
    }
}

// Starts a handoff when a player crosses a boundary; logs each completed map change.
class SeamlessOceanPlayerScript : public PlayerScript
{
public:
    SeamlessOceanPlayerScript() : PlayerScript("SeamlessOceanPlayerScript",
        { PLAYERHOOK_ON_MAP_CHANGED, PLAYERHOOK_ON_UPDATE, PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_ON_BEFORE_TELEPORT }) { }

    void OnPlayerLogout(Player* player) override
    {
        DespawnShip(player);
    }

    // A teleport leaves the ship behind, where the driver's map can no longer find it to despawn it.
    bool OnPlayerBeforeTeleport(Player* player, uint32 /*mapId*/, float /*x*/, float /*y*/, float /*z*/,
        float /*o*/, uint32 /*options*/, Unit* /*target*/) override
    {
        DespawnShip(player);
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

        if (state->checkTimer > diff)
        {
            state->checkTimer -= diff;
            return;
        }

        state->checkTimer = BoundaryCheckIntervalMs;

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
