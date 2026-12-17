/*
 * Player ships, the game around them (see SeamlessShips.h for the hulls):
 *
 * - Shipwright: buys individual hulls for the account (gold + Salvaged Timber + Pirate Doubloons), picks the hull the whistle
 *   calls, sells upgrades per account and tier (Hull Plating, Rigging, Cargo Hold, Cannons, Gunpowder), repairs a
 *   damaged or sunk hull, sells timber and opens or closes the captain's ship to combat (ship PvP, opt-in).
 * - Ship's Whistle: calls the chosen hull (not while it is sunk) or sends it away.
 * - Ships keep hull damage between calls. A sunk ship waits RepairWaitSec or a Shipwright repair.
 * - Ship's Hold (captain's action bar): per character cargo; size from the tier and the Cargo Hold upgrade. Deposit,
 *   withdraw, patch the hull with timber, salvage a wreck, open/close the ship to combat.
 * - Guns: the captain fires the bow chaser and a broadside of every unmanned cannon; a player in a cannon mount
 *   fires it (Fire Cannon, Chain Shot, Grapeshot). Hulls only take cannon damage. Cannons hit pirate ships, creatures
 *   the shooter may attack, and other players' ships when both captains opted in (never their own group's).
 * - A player ship sunk by another player spills up to SpillItems unbound items from its hold into floating wreckage
 *   the attackers may salvage for WreckLifeSec; nothing spills to pirates.
 * - Pirate ships come for captains of armed ships at sea; sinking one pays timber, doubloons and gold to every crew
 *   that hit it.
 * - Sailing achievements (category 15302, ids 9700-9739): completed by this module (no criteria), progress in
 *   `seamless_ship_stats`. Client and server data: tools/stage_ships.py.
 */

#include "SeamlessShips.h"
#include "Bag.h"
#include "CellImpl.h"
#include "Chat.h"
#include "Creature.h"
#include "CreatureScript.h"
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "GameTime.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Group.h"
#include "Item.h"
#include "ItemScript.h"
#include "Log.h"
#include "Mail.h"
#include "Map.h"
#include "MapMgr.h"
#include <atomic>
#include "ObjectAccessor.h"
#include "MoveSplineInit.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptedCreature.h"
#include "ScriptedGossip.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellInfo.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "StringConvert.h"
#include "TemporarySummon.h"
#include "Tokenize.h"
#include "UnitScript.h"
#include "Vehicle.h"
#include "VehicleRules.h"
#include "WorldPacket.h"
#include "WorldScript.h"
#include "WorldSession.h"
#include <array>
#include <bitset>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>

namespace
{
    // ---------------------------------------------------------------------------------------------- ids
    // Keep in step with tools/stage_ships.py (client + server data) and data/sql/db-world/seamless_ships_game.sql.
    constexpr uint32 WhistleItem = 961050;
    constexpr uint32 HearthItem = 961053;
    constexpr uint32 HearthPrice = 10 * GOLD;
    constexpr uint32 TimberItem = 961051;   // Salvaged Timber
    constexpr uint32 DoubloonItem = 961052; // Pirate Doubloon

    enum Spells : uint32
    {
        SPELL_FURL_SAILS   = 962001,
        SPELL_FULL_SAIL    = 962003,
        SPELL_SHIPS_HOLD   = 962005,
        SPELL_BOW_CHASER   = 962010,
        SPELL_BROADSIDE    = 962011,
        SPELL_CHAIN_SHOT   = 962012,
        SPELL_CHAINED      = 962013, // the chain shot's snare
        SPELL_COLORS       = 962014, // open to ship combat
        SPELL_PIRATE_SHOT  = 962015,
        SPELL_RIGGING      = 962016, // Rigging upgrade: run speed
        SPELL_FIRE_CANNON  = 962017,
        SPELL_GRAPESHOT    = 962018,
        SPELL_BOARD        = 962019, // click spell of hulls and cannon mounts
        SPELL_CANNON_SHOT  = 962020  // one broadside cannon's shot
    };

    constexpr uint32 ShipwrightText = 9610100;
    constexpr uint32 HoldText = 9610101;    // also the hold's gossip menu id (a player-sourced menu)
    constexpr uint32 UpgradeText = 9610102;

    // ---------------------------------------------------------------------------------------------- tuning
    constexpr float MaxDockHeight = 8.0f;     // how far above the water a dock's deck may be
    constexpr uint32 RepairWaitSec = 10 * MINUTE;
    constexpr uint32 CombatLockMs = 15 * IN_MILLISECONDS;  // after a hit: no patching, no dismissing
    constexpr uint32 PvpToggleLockMs = 60 * IN_MILLISECONDS;
    constexpr float PatchFraction = 0.25f;    // hull repaired per Salvaged Timber
    constexpr uint32 TimberPrice = 5 * GOLD;  // Shipwright sells timber in fives
    constexpr uint32 SpillItems = 3;
    constexpr uint32 WreckLifeSec = 5 * MINUTE;
    constexpr uint32 WreckOwnersOnlySec = 60;
    constexpr float SalvageRange = 40.0f;
    constexpr float BroadsideRange = 100.0f;
    constexpr float BroadsideArc = 0.87f;     // radians either side of each beam
    constexpr uint32 PirateRollMs = 60 * IN_MILLISECONDS;
    constexpr uint32 PirateChancePct = 20;
    constexpr float PirateSpawnDistance = 180.0f;
    constexpr uint32 PirateLifeMs = 15 * MINUTE * IN_MILLISECONDS;
    constexpr uint32 PirateIdleMs = 90 * IN_MILLISECONDS;
    // Sea wrecks: derelicts any captain under sail may find and salvage (timber, gold, sometimes doubloons).
    constexpr uint32 SeaWreckRollMs = 45 * IN_MILLISECONDS;
    constexpr uint32 SeaWreckChancePct = 30;
    constexpr uint32 SeaWreckLifeSec = 10 * MINUTE;
    constexpr float SeaWreckMinDistance = 120.0f;
    constexpr float SeaWreckMaxDistance = 220.0f;
    constexpr float SeaWreckSpacing = 300.0f;  // no new wreck this close to another
    constexpr float SeaWreckScale = 2.5f;      // the spilled-cargo art, big enough to see from the helm
    constexpr uint32 HoldPageSize = 20;

    // ---------------------------------------------------------------------------------------------- upgrades
    enum Track : uint8 { Plating, Rigging, Cargo, Cannons, Powder, TrackCount };

    struct TrackInfo
    {
        char const* name;
        char const* effect;
    };

    constexpr TrackInfo Tracks[TrackCount] =
    {
        { "Hull Plating", "+15% hull per rank" },
        { "Rigging",      "+5% speed per rank" },
        { "Cargo Hold",   "+4 hold slots per rank" },
        { "Cannons",      "one cannon mount per rank" },
        { "Gunpowder",    "+10% cannon damage per rank" }
    };

    uint8 MaxRank(HullTier const& tier, uint8 track)
    {
        return track == Cannons ? tier.cannons : (track == Powder && !tier.bowDamage ? 0 : tier.maxRank);
    }

    struct Cost
    {
        uint32 money;
        uint32 timber;
        uint32 doubloons;
    };

    Cost UpgradeCost(HullTier const& tier, uint8 rank /* the rank bought, from 1 */)
    {
        uint32 base = std::max<uint32>(tier.cost / 10, 25 * GOLD);
        return { base * rank, 5u * tier.tier * rank, rank >= 3 ? 5u * rank : 0u };
    }

    // ---------------------------------------------------------------------------------------------- achievements
    enum Stat : uint8
    {
        STAT_YARDS, STAT_PASSENGER_YARDS, STAT_CROSSINGS, STAT_SEAS, STAT_HULLS, STAT_SHOTS, STAT_GUNNER_SHOTS,
        STAT_CANNON_KILLS, STAT_PIRATES, STAT_DOUBLOONS, STAT_PATCHES, STAT_SHIPS_SUNK, STAT_TIMES_SUNK,
        STAT_SALVAGES, STAT_COUNT
    };

    enum Achievement : uint32
    {
        ACH_SEA_LEGS = 9700, ACH_LONGBOAT, ACH_SLOOP, ACH_FRIGATE, ACH_GALLEON, ACH_EVERY_HULL,
        ACH_YARDS_1K, ACH_YARDS_10K, ACH_YARDS_50K, ACH_YARDS_100K, ACH_YARDS_500K, ACH_YARDS_1M,
        ACH_SEVEN_SEAS, ACH_CROSSINGS, ACH_FERRYMAN, ACH_FULL_CREW, ACH_FULL_HOLD,
        ACH_FIRST_UPGRADE, ACH_MAX_TRACK, ACH_PRIDE_OF_FLEET, ACH_FIRST_CANNON, ACH_SIX_CANNONS,
        ACH_SHOTS_100, ACH_GUNNER_500, ACH_SHOTS_5000, ACH_KILLS_50, ACH_KILLS_500,
        ACH_PIRATE_1, ACH_PIRATE_10, ACH_PIRATE_50, ACH_PIRATE_250, ACH_DOUBLOONS_100, ACH_PATCHES_25,
        ACH_COLORS, ACH_SINK_1, ACH_SINK_10, ACH_SINK_100, ACH_SUNK, ACH_SALVAGER, ACH_ADMIRAL
    };

    static_assert(ACH_ADMIRAL == 9739, "achievement ids must match tools/stage_ships.py");

    // Stat thresholds (stat, value, achievement).
    struct Threshold
    {
        Stat stat;
        uint64 value;
        uint32 achievement;
    };

    constexpr Threshold Thresholds[] =
    {
        { STAT_YARDS, 1000, ACH_YARDS_1K }, { STAT_YARDS, 10000, ACH_YARDS_10K },
        { STAT_YARDS, 50000, ACH_YARDS_50K }, { STAT_YARDS, 100000, ACH_YARDS_100K },
        { STAT_YARDS, 500000, ACH_YARDS_500K }, { STAT_YARDS, 1000000, ACH_YARDS_1M },
        { STAT_CROSSINGS, 100, ACH_CROSSINGS }, { STAT_PASSENGER_YARDS, 10000, ACH_FERRYMAN },
        { STAT_SHOTS, 100, ACH_SHOTS_100 }, { STAT_GUNNER_SHOTS, 500, ACH_GUNNER_500 },
        { STAT_SHOTS, 5000, ACH_SHOTS_5000 }, { STAT_CANNON_KILLS, 50, ACH_KILLS_50 },
        { STAT_CANNON_KILLS, 500, ACH_KILLS_500 }, { STAT_PIRATES, 1, ACH_PIRATE_1 },
        { STAT_PIRATES, 10, ACH_PIRATE_10 }, { STAT_PIRATES, 50, ACH_PIRATE_50 },
        { STAT_PIRATES, 250, ACH_PIRATE_250 }, { STAT_DOUBLOONS, 100, ACH_DOUBLOONS_100 },
        { STAT_PATCHES, 25, ACH_PATCHES_25 }, { STAT_SHIPS_SUNK, 1, ACH_SINK_1 },
        { STAT_SHIPS_SUNK, 10, ACH_SINK_10 }, { STAT_SHIPS_SUNK, 100, ACH_SINK_100 },
        { STAT_TIMES_SUNK, 1, ACH_SUNK }, { STAT_SALVAGES, 1, ACH_SALVAGER }
    };

    constexpr uint32 AdmiralParts[] = { ACH_GALLEON, ACH_YARDS_100K, ACH_SEVEN_SEAS, ACH_PIRATE_50, ACH_SHOTS_5000,
        ACH_PRIDE_OF_FLEET, ACH_SINK_10 };

    // Sea maps (mod-seamless-ocean tools/make_ocean_maps.py SEAS): bit = map - FirstSea.
    constexpr uint32 FirstSea = 1461;
    constexpr uint32 LastSea = 1471;
    constexpr uint32 SevenSeas = 7;

    bool IsSeaMap(uint32 mapId)
    {
        return mapId >= FirstSea && mapId <= LastSea && mapId != 1463 && mapId != 1469;
    }

    // ---------------------------------------------------------------------------------------------- player data
    struct HullState
    {
        uint32 damage = 0;
        uint32 sunkUntil = 0; // unix time
    };

    // Loaded at login, written through as it changes (stats in batches). An account plays one character at a time,
    // so the account-wide parts (tiers, upgrades) cached here cannot change behind its back.
    using ShipFit = std::array<int32, 9>;
    using CannonFit = std::array<int32, 4>;
    using ShipPiece = std::array<int32, 6>;

    struct HoldItem
    {
        uint32 guid;
        uint32 entry;
        uint32 count;
    };

    struct SalvageWindow
    {
        ObjectGuid wreck;
        uint32 mapId = 0;
        uint32 token = 0;
        uint32 expires = 0;
        bool credited = false;
        bool pirate = false;
        bool node = false;
        std::vector<HoldItem> rows; // guid zero for generated goods, entry zero for copper
    };

    struct ShipData final : DataMap::Base
    {
        bool loaded = false;
        std::set<uint32> ownedHulls;
        std::set<uint8> tiers; // derived from owned hulls, only for upgrades and achievements
        uint32 chosen = 0;
        std::map<uint8, std::array<uint8, TrackCount>> upgrades;
        std::map<uint8, HullState> hulls;
        bool pvp = false;
        uint32 pvpChangedMs = 0;
        std::array<uint64, STAT_COUNT> stats{};
        bool statsDirty = false;
        uint32 updateTimer = 0;
        uint32 saveTimer = 0;
        uint32 pirateTimer = PirateRollMs;
        uint32 wreckTimer = SeaWreckRollMs;
        SalvageWindow salvage;
        uint32 lastMap = 0;
        Position lastPos;
        bool havePos = false;
        ShipFit fit{};
        bool customFit = false;
        uint32 fitRevision = 0;
        std::map<uint32, std::pair<std::string, uint32>> names;
        uint32 renameMs = 0;
        uint32 boardMs = 0;
        bool beacon = false;
        uint32 yardSerial = 0;
        uint32 yardCooldown = 0;
        std::map<ObjectGuid, uint32> viewers;
        std::map<uint32, std::map<uint32, ShipPiece>> pieces;
        std::map<uint32, std::map<uint32, CannonFit>> guns;
        uint32 holdPage = 0;
        uint32 radarTimer = 0;
        bool radarOn = false; // radar lines are going to the client (EsteriaShips minimap pins)
    };

    ShipData* Data(Player* player)
    {
        return player->CustomData.GetDefault<ShipData>("SeamlessShips");
    }

    void ApplyShipFit(Player* captain, Creature* ship);

    uint8 Rank(ShipData const* d, uint8 tier, uint8 track)
    {
        auto it = d->upgrades.find(tier);
        return it == d->upgrades.end() ? 0 : it->second[track];
    }

    void Load(Player* player)
    {
        ShipData* d = Data(player);
        uint32 guid = player->GetGUID().GetCounter();
        uint32 account = player->GetSession()->GetAccountId();

        if (QueryResult rows = CharacterDatabase.Query("SELECT hull,slot,x,y,z,yaw FROM seamless_ship_cannon WHERE guid={}", guid))
            do
            {
                Field* fields = rows->Fetch();
                auto& fit = d->guns[fields[0].Get<uint32>()][fields[1].Get<uint8>()];
                for (size_t i = 0; i < fit.size(); ++i)
                    fit[i] = fields[i + 2].Get<int32>();
            } while (rows->NextRow());

        if (QueryResult rows = CharacterDatabase.Query("SELECT hull,slot,decor,x,y,z,yaw,scale "
            "FROM seamless_ship_decor WHERE guid={}", guid))
            do
            {
                Field* f = rows->Fetch();
                auto& piece = d->pieces[f[0].Get<uint32>()][f[1].Get<uint32>()];
                piece[0] = int32(f[2].Get<uint32>());
                for (size_t i = 1; i < piece.size(); ++i)
                    piece[i] = f[2 + i].Get<int32>();
            } while (rows->NextRow());

        if (QueryResult r = CharacterDatabase.Query("SELECT hull FROM seamless_ship_hull_unlock WHERE account = {}", account))
            do
            {
                if (Hull const* hull = FindHull(r->Fetch()[0].Get<uint32>()))
                {
                    d->ownedHulls.insert(hull->entry);
                    d->tiers.insert(hull->tier);
                }
            } while (r->NextRow());

        if (QueryResult r = CharacterDatabase.Query("SELECT `hull` FROM `seamless_ship` WHERE `guid` = {}", guid))
            d->chosen = r->Fetch()[0].Get<uint32>();

        if (QueryResult r = CharacterDatabase.Query("SELECT `tier`, `track`, `rank` FROM `seamless_ship_upgrade` "
            "WHERE `account` = {}", account))
            do
            {
                Field* f = r->Fetch();
                uint8 track = f[1].Get<uint8>();
                if (track < TrackCount)
                    d->upgrades[f[0].Get<uint8>()][track] = f[2].Get<uint8>();
            } while (r->NextRow());

        if (QueryResult r = CharacterDatabase.Query("SELECT `tier`, `damage`, `sunk_until` FROM `seamless_ship_state` "
            "WHERE `guid` = {}", guid))
            do
            {
                Field* f = r->Fetch();
                d->hulls[f[0].Get<uint8>()] = { f[1].Get<uint32>(), f[2].Get<uint32>() };
            } while (r->NextRow());

        d->pvp = bool(CharacterDatabase.Query("SELECT 1 FROM `seamless_ship_pvp` WHERE `guid` = {}", guid));

        if (QueryResult r = CharacterDatabase.Query("SELECT `stat`, `value` FROM `seamless_ship_stats` WHERE `guid` = {}",
            guid))
            do
            {
                Field* f = r->Fetch();
                uint8 stat = f[0].Get<uint8>();
                if (stat < STAT_COUNT)
                    d->stats[stat] = f[1].Get<uint64>();
            } while (r->NextRow());

        if (QueryResult rows = CharacterDatabase.Query("SELECT hull,name,revision FROM seamless_ship_name "
            "WHERE guid={}", guid))
            do
            {
                Field* f = rows->Fetch();
                d->names[f[0].Get<uint32>()] = {f[1].Get<std::string>(), f[2].Get<uint32>()};
            } while (rows->NextRow());

        d->loaded = true;
    }

    void SaveStats(Player* player)
    {
        ShipData* d = Data(player);

        if (!d->statsDirty)
            return;

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();

        for (uint8 i = 0; i < STAT_COUNT; ++i)
            if (d->stats[i])
                trans->Append("REPLACE INTO `seamless_ship_stats` (`guid`, `stat`, `value`) VALUES ({}, {}, {})",
                    player->GetGUID().GetCounter(), i, d->stats[i]);

        CharacterDatabase.CommitTransaction(trans);
        d->statsDirty = false;
    }

    void SaveHullState(Player* player, uint8 tier)
    {
        HullState const& s = Data(player)->hulls[tier];
        CharacterDatabase.Execute("REPLACE INTO `seamless_ship_state` (`guid`, `tier`, `damage`, `sunk_until`) "
            "VALUES ({}, {}, {}, {})", player->GetGUID().GetCounter(), tier, s.damage, s.sunkUntil);
    }

    // ---------------------------------------------------------------------------------------------- achievements
    void Grant(Player* player, uint32 id)
    {
        if (player->HasAchieved(id))
            return;

        if (AchievementEntry const* entry = sAchievementStore.LookupEntry(id))
            player->CompletedAchievement(entry);
    }

    void CheckAchievements(Player* player)
    {
        ShipData* d = Data(player);

        for (Threshold const& t : Thresholds)
            if (d->stats[t.stat] >= t.value)
                Grant(player, t.achievement);

        if (std::bitset<64>(d->stats[STAT_SEAS]).count() >= SevenSeas)
            Grant(player, ACH_SEVEN_SEAS);

        if (std::bitset<64>(d->stats[STAT_HULLS]).count() >= std::size(Hulls))
            Grant(player, ACH_EVERY_HULL);

        constexpr uint32 TierAchievements[] = { 0, 0, ACH_LONGBOAT, ACH_SLOOP, ACH_FRIGATE, ACH_GALLEON };

        for (uint8 tier : d->tiers)
            if (tier < std::size(TierAchievements) && TierAchievements[tier])
                Grant(player, TierAchievements[tier]);

        for (auto const& [tierId, ranks] : d->upgrades)
        {
            HullTier const* tier = FindTier(tierId);

            if (!tier)
                continue;

            bool all = true;

            for (uint8 t = 0; t < TrackCount; ++t)
            {
                if (ranks[t])
                    Grant(player, ACH_FIRST_UPGRADE);

                if (MaxRank(*tier, t) && ranks[t] >= MaxRank(*tier, t))
                    Grant(player, ACH_MAX_TRACK);

                all = all && ranks[t] >= MaxRank(*tier, t);
            }

            if (ranks[Cannons])
                Grant(player, ACH_FIRST_CANNON);

            if (tier->tier == 5 && all)
                Grant(player, ACH_PRIDE_OF_FLEET);

            if (tier->tier == 5 && ranks[Cannons] >= 6)
                Grant(player, ACH_SIX_CANNONS);
        }

        if (d->pvp)
            Grant(player, ACH_COLORS);

        if (std::all_of(std::begin(AdmiralParts), std::end(AdmiralParts), [player](uint32 a) { return player->HasAchieved(a); }))
            Grant(player, ACH_ADMIRAL);
    }

    void AddStat(Player* player, Stat stat, uint64 amount = 1)
    {
        ShipData* d = Data(player);
        d->stats[stat] += amount;
        d->statsDirty = true;
        CheckAchievements(player);
    }

    void SetStatBit(Player* player, Stat stat, uint32 bit)
    {
        ShipData* d = Data(player);

        if (d->stats[stat] & (uint64(1) << bit))
            return;

        d->stats[stat] |= uint64(1) << bit;
        d->statsDirty = true;
        CheckAchievements(player);
    }

    // ---------------------------------------------------------------------------------------------- items
    // Into the bags, else by mail (never lost).
    void GiveItems(Player* player, uint32 entry, uint32 count, char const* subject)
    {
        if (!count)
            return;

        ItemPosCountVec dest;
        uint32 noSpace = 0;
        player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, entry, count, &noSpace);

        if (count > noSpace)
            if (Item* item = player->StoreNewItem(dest, entry, true))
                player->SendNewItem(item, count - noSpace, true, false);

        if (!noSpace)
            return;

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        MailDraft draft(subject, "Your bags were full, so it was sent here.");
        ItemTemplate const* proto = sObjectMgr->GetItemTemplate(entry);
        uint32 stack = proto ? std::max<uint32>(proto->GetMaxStackSize(), 1) : 1;

        for (uint32 left = noSpace; left;)
        {
            uint32 n = std::min(left, stack);

            if (Item* item = Item::CreateItem(entry, n, player))
            {
                item->SaveToDB(trans);
                draft.AddItem(item);
            }

            left -= n;
        }

        draft.SendMailTo(trans, MailReceiver(player), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM));
        CharacterDatabase.CommitTransaction(trans);
    }

    bool PayCost(Player* player, Cost const& cost)
    {
        ChatHandler chat(player->GetSession());

        if (!player->HasEnoughMoney(cost.money))
        {
            chat.SendNotification("You don't have enough gold.");
            return false;
        }

        if (cost.timber && !player->HasItemCount(TimberItem, cost.timber))
        {
            chat.SendNotification(Acore::StringFormat("You need {} Salvaged Timber.", cost.timber));
            return false;
        }

        if (cost.doubloons && !player->HasItemCount(DoubloonItem, cost.doubloons))
        {
            chat.SendNotification(Acore::StringFormat("You need {} Pirate Doubloons.", cost.doubloons));
            return false;
        }

        player->ModifyMoney(-int32(cost.money));

        if (cost.timber)
            player->DestroyItemCount(TimberItem, cost.timber, true);

        if (cost.doubloons)
            player->DestroyItemCount(DoubloonItem, cost.doubloons, true);

        return true;
    }

    std::string CostText(Cost const& c)
    {
        std::string text = Acore::StringFormat("{}g", c.money / GOLD);

        if (c.timber)
            text += Acore::StringFormat(", {} timber", c.timber);

        if (c.doubloons)
            text += Acore::StringFormat(", {} doubloons", c.doubloons);

        return text;
    }

    // ---------------------------------------------------------------------------------------------- ship lookups
    Creature* HullOf(Unit* unit) // a hull (player or pirate ship) from itself or one of its mounts
    {
        if (!unit || !IsShipEntry(unit->GetEntry()))
            return nullptr;

        if (IsMountEntry(unit->GetEntry()))
            return unit->GetVehicleBase() ? unit->GetVehicleBase()->ToCreature() : nullptr;

        return unit->ToCreature();
    }

    Player* CaptainOf(Creature* hull) // the owner of a player ship
    {
        if (!hull || !FindHull(hull->GetEntry()) || !hull->IsSummon())
            return nullptr;

        return ObjectAccessor::GetPlayer(*hull, hull->ToTempSummon()->GetSummonerGUID());
    }

    HullTier const* TierOf(Creature* hull)
    {
        Hull const* h = hull ? FindHull(hull->GetEntry()) : nullptr;
        return h ? FindTier(h->tier) : nullptr;
    }

    uint32 MaxHealthFor(Player* captain, HullTier const& tier)
    {
        return uint32(tier.health * (1.0f + 0.15f * Rank(Data(captain), tier.tier, Plating)));
    }

    uint32 HoldSize(Player* player)
    {
        ShipData* d = Data(player);
        Hull const* hull = FindHull(d->chosen);
        HullTier const* tier = hull ? FindTier(hull->tier) : nullptr;
        return tier ? tier->hold + 4u * Rank(d, tier->tier, Cargo) : 0;
    }

    // Last cannon hit given or taken, per hull GUID (map threads write it, so it is locked).
    std::mutex HitLock;
    std::unordered_map<ObjectGuid, uint32> LastHit;

    void MarkHit(Creature* hull)
    {
        if (!hull)
            return;

        std::lock_guard<std::mutex> guard(HitLock);
        LastHit[hull->GetGUID()] = GameTime::GetGameTimeMS().count();
    }

    bool RecentlyHit(Creature* hull)
    {
        if (!hull)
            return false;

        std::lock_guard<std::mutex> guard(HitLock);
        auto it = LastHit.find(hull->GetGUID());
        return it != LastHit.end() && GameTime::GetGameTimeMS().count() - it->second < CombatLockMs;
    }

    // Every player aboard a hull (helm, seats, cannon mounts, deck).
    void PlayersAboard(Unit* vehicle, std::vector<Player*>& out)
    {
        if (!vehicle || !vehicle->GetVehicleKit())
            return;

        for (Player* walker : vehicle->GetVehicleKit()->DeckWalkers())
            out.push_back(walker);

        for (auto const& [seatId, seat] : vehicle->GetVehicleKit()->Seats)
            if (Unit* passenger = vehicle->GetVehicleKit()->GetPassenger(seatId))
            {
                if (Player* p = passenger->ToPlayer())
                    out.push_back(p);
                else
                    PlayersAboard(passenger, out);
            }
    }

    // True when no seat of the hull or of its mounts is empty.
    bool AllSeatsTaken(Unit* vehicle)
    {
        for (auto const& [seatId, seat] : vehicle->GetVehicleKit()->Seats)
        {
            Unit* passenger = vehicle->GetVehicleKit()->GetPassenger(seatId);

            if (!passenger || (passenger->GetVehicleKit() && !AllSeatsTaken(passenger)))
                return false;
        }

        return true;
    }

    // ---------------------------------------------------------------------------------------------- colours
    void ShowColors(Player* captain)
    {
        Creature* ship = SeamlessOwnShip(captain);

        if (!ship)
            return;

        if (Data(captain)->pvp)
            ship->AddAura(SPELL_COLORS, ship);
        else
            ship->RemoveAurasDueToSpell(SPELL_COLORS);
    }

    // Opening a ship to combat sends off everyone aboard who is not in the captain's group.
    void SetPvp(Player* captain, bool open)
    {
        ShipData* d = Data(captain);
        ChatHandler chat(captain->GetSession());
        uint32 now = GameTime::GetGameTimeMS().count();

        if (d->pvpChangedMs && now - d->pvpChangedMs < PvpToggleLockMs)
        {
            chat.SendNotification("You changed your colours less than a minute ago.");
            return;
        }

        if (RecentlyHit(SeamlessOwnShip(captain)))
        {
            chat.SendNotification("Not in the middle of a fight.");
            return;
        }

        d->pvp = open;
        d->pvpChangedMs = now;

        if (open)
            CharacterDatabase.Execute("REPLACE INTO `seamless_ship_pvp` (`guid`) VALUES ({})",
                captain->GetGUID().GetCounter());
        else
            CharacterDatabase.Execute("DELETE FROM `seamless_ship_pvp` WHERE `guid` = {}", captain->GetGUID().GetCounter());

        ShowColors(captain);

        if (open)
            if (Creature* ship = SeamlessOwnShip(captain))
            {
                std::vector<Player*> aboard;
                PlayersAboard(ship, aboard);

                for (Player* p : aboard)
                    if (p != captain && !p->IsInSameRaidWith(captain))
                        p->ExitVehicle();
            }

        chat.PSendSysMessage(open ? "Your colours fly: other open ships may fire on yours, and you on theirs."
            : "You strike your colours: ship combat is closed to you.");
        CheckAchievements(captain);
    }

    // ---------------------------------------------------------------------------------------------- mounts
    // A cannon or the deck, with a fixed GUID derived from the captain (Map::SeamlessTransfer keeps GUIDs).
    Position YardPosition(int32 const* v);

    void InstallMount(Player* captain, Creature* ship, uint32 entry, uint8 seat)
    {
        Map* map = ship->GetMap();
        TempSummon* mount = new TempSummon(nullptr, ship->GetGUID());

        if (!mount->Create(SeamlessShipCounter(captain), map, ship->GetPhaseMask(), entry, 0, ship->GetPositionX(),
            ship->GetPositionY(), ship->GetPositionZ(), ship->GetOrientation()))
        {
            delete mount;
            return;
        }

        mount->SetHomePosition(*ship);
        mount->InitStats(0);

        if (!map->AddToMap(mount->ToCreature(), true))
        {
            delete mount;
            return;
        }

        mount->CustomData.GetDefault<VehicleRules>("VehicleRules")->restrictedDamage = true;
        if (entry >= FirstCannonEntry && entry < FirstDeckEntry)
        {
            auto const& fits = Data(captain)->guns[ship->GetEntry()];
            auto fit = fits.find(entry - FirstCannonEntry + 1);
            if (fit != fits.end())
                mount->CustomData.GetDefault<VehicleRules>("VehicleRules")->seat = YardPosition(fit->second.data());
        }

        mount->InitSummon();
        mount->AddUnitTypeMask(UNIT_MASK_ACCESSORY);
        mount->EnterVehicle(ship, seat);
    }

    void RemoveMounts(Creature* ship)
    {
        if (!ship->GetVehicleKit())
            return;

        std::vector<Unit*> mounts;

        for (auto const& [seatId, seat] : ship->GetVehicleKit()->Seats)
            if (Unit* passenger = ship->GetVehicleKit()->GetPassenger(seatId))
                if (IsMountEntry(passenger->GetEntry()))
                    mounts.push_back(passenger);

        for (Unit* mount : mounts)
        {
            if (mount->GetVehicleKit())
                mount->GetVehicleKit()->RemoveAllPassengers();

            mount->ExitVehicle();

            if (Creature* c = mount->ToCreature())
                c->DespawnOrUnsummon();
        }
    }

    // ---------------------------------------------------------------------------------------------- firing
    // Set while module damage is dealt: hulls and mounts take no other damage (UnitScript::OnDamage).
    thread_local bool InCannonDamage = false;

    // The player firing a gun (a hull or a cannon mount): its driver or gunner; an unmanned cannon fires for the
    // captain. Pirates have none.
    Player* ShooterOf(Unit* gun)
    {
        if (Player* p = gun->GetCharmerOrOwnerPlayerOrPlayerItself())
            return p;

        if (IsMountEntry(gun->GetEntry()))
            return CaptainOf(HullOf(gun));

        return nullptr;
    }

    float PowderBonus(Creature* gunHull)
    {
        Player* captain = CaptainOf(gunHull);
        HullTier const* tier = TierOf(gunHull);
        return captain && tier ? 1.0f + 0.1f * Rank(Data(captain), tier->tier, Powder) : 1.0f;
    }

    bool HasHullGuns(uint32 entry)
    {
        // Visible barrels on the two frigates and the pirate hull. Empty gunports are not weapons.
        return entry == 9610008 || entry == 9610011 || entry == 9610071;
    }

    bool OnBeam(Creature* hull, Unit* target)
    {
        return std::abs(std::cos(hull->GetRelativeAngle(target))) <= std::sin(BroadsideArc);
    }

    constexpr uint32 Driftwood = 9610041;
    constexpr uint32 FloatingCargo = 9610042;
    constexpr uint32 Strongbox = 9610043;
    constexpr uint32 AlliancePatrol = 9610058;
    constexpr uint32 HordePatrol = 9610059;

    bool IsNode(uint32 entry)
    {
        return entry >= Driftwood && entry <= Strongbox;
    }

    bool IsPatrol(uint32 entry)
    {
        return entry == AlliancePatrol || entry == HordePatrol;
    }

    struct PirateClass
    {
        uint32 modelHull;
        uint32 health, damage, reloadMs;
        float orbit;
        uint32 timberMin, timberMax, doubloonMin, doubloonMax, goldMin, goldMax;
        uint32 weights[3]; // Sloop, tier IV, tier V encounters
    };

    // Indexed by pirate entry. Keep weaker prizes in every bracket and reserve heavies for tier V.
    constexpr PirateClass Pirates[] =
    {
        // hull       hp   hit  reload range   timber coins  gold     weights
        { 9610009, 12000,  450, 3500, 72,     4, 6, 1, 2,  8, 15, { 40, 18, 10 } }, // Blackwater Sloop
        { 9610071, 45000,  900, 3500, 78,    10,14, 4, 6, 30, 50, {  0,  0, 18 } }, // Blackwater Galleon
        { 9610068,  7500,  260, 4000, 65,     2, 4, 1, 1,  4,  8, { 25, 10,  5 } }, // Bilgewater Runner
        { 9610010,  9500,  320, 3250, 68,     3, 5, 1, 2,  6, 11, { 25, 12,  8 } }, // Duskwake Cutter
        { 9610067, 15500,  520, 4400, 73,     5, 7, 1, 3, 10, 18, { 10, 15, 10 } }, // Saltfang Barge
        { 9610008, 23000,  625, 3650, 77,     6, 9, 2, 3, 16, 25, {  0, 25, 16 } }, // Dreadwake Frigate
        { 9610011, 29500,  710, 3800, 75,     8,11, 2, 4, 21, 32, {  0, 20, 18 } }, // Redwake Privateer
        { 9610007, 52000, 1050, 4800, 80,    11,15, 4, 6, 35, 55, {  0,  0, 15 } }  // Blackiron Ironclad
    };
    static_assert(std::size(Pirates) == LastPirateEntry - PirateSloopEntry + 1);

    PirateClass const& PirateOf(uint32 entry)
    {
        return Pirates[entry - PirateSloopEntry];
    }

    PirateClass const& SailPlan(uint32 entry)
    {
        static constexpr PirateClass alliance = { 9610070, 18000, 490, 4200, 75, 0, 0, 0, 0, 0, 0, {} };
        static constexpr PirateClass horde = { 9610069, 18000, 490, 4200, 75, 0, 0, 0, 0, 0, 0, {} };
        return entry == AlliancePatrol ? alliance : entry == HordePatrol ? horde : PirateOf(entry);
    }

    uint32 ChoosePirate(uint8 tier, uint32 roll)
    {
        for (uint32 i = 0; i < std::size(Pirates); ++i)
        {
            uint32 weight = Pirates[i].weights[tier - 3];
            if (roll < weight)
                return PirateSloopEntry + i;

            roll -= weight;
        }

        return PirateSloopEntry;
    }

    uint32 GunDamage(Creature* gunHull)
    {
        if (!gunHull)
            return 0;

        if (IsPirateEntry(gunHull->GetEntry()) || IsPatrol(gunHull->GetEntry()))
            return SailPlan(gunHull->GetEntry()).damage;

        HullTier const* tier = TierOf(gunHull);
        return tier ? uint32(tier->bowDamage * PowderBonus(gunHull)) : 0;
    }

    // What a shot from `gun` at `target` hits: a mount's hull, the target itself, or nothing.
    Unit* ShotVictim(Unit* gun, Unit* target, std::string* why = nullptr)
    {
        auto refuse = [why](char const* text) -> Unit* { if (why) *why = text; return nullptr; };
        Creature* gunHull = HullOf(gun);

        if (!target || !target->IsAlive())
            return refuse("No target.");

        if (IsMountEntry(target->GetEntry()))
            target = HullOf(target);

        if (!target || target == gunHull)
            return refuse("That is your own ship.");

        if (gunHull && IsPatrol(gunHull->GetEntry()))
            return IsPirateEntry(target->GetEntry()) ? target : nullptr;

        if (IsPatrol(target->GetEntry()))
            return gunHull && IsPirateEntry(gunHull->GetEntry()) && !gunHull->IsSummon() ? target :
                refuse("You cannot fire on naval patrols.");

        if (IsNode(target->GetEntry()) || target->IsPlayer() || target->GetEntry() == TestShipEntry || target->GetEntry() == WreckEntry)
            return refuse("Your guns can't hit that.");

        if (FindHull(target->GetEntry()))
        {
            Player* theirs = CaptainOf(target->ToCreature());

            if (!theirs)
                return refuse("That ship has no captain.");

            if (gunHull && IsPirateEntry(gunHull->GetEntry()))
                return target; // pirates fire on anyone

            Player* ours = CaptainOf(gunHull);

            if (!ours || ours == theirs || ours->IsInSameRaidWith(theirs))
                return refuse("That ship sails with you.");

            if (!Data(ours)->pvp)
                return refuse("Your colours are struck: open your ship to combat first (Ship's Hold).");

            if (!Data(theirs)->pvp)
                return refuse("That ship's colours are struck: it is closed to ship combat.");

            return target;
        }

        if (IsPirateEntry(target->GetEntry()))
            return gunHull && IsPirateEntry(gunHull->GetEntry()) ? refuse("") : target;

        if (gunHull && IsPirateEntry(gunHull->GetEntry()))
            return refuse(""); // pirates only fire on player ships

        Player* shooter = ShooterOf(gun);

        if (!shooter || target->GetCharmerOrOwnerPlayerOrPlayerItself() || !shooter->IsValidAttackTarget(target))
            return refuse("Your guns can't hit that.");

        return target;
    }

    void Sink(Creature* hull, Unit* killer);
    void PirateDied(Creature* pirate);

    // Deals a cannon hit: damage log, combat, kill credit to the shooter.
    void Hit(Unit* gun, Unit* victim, uint32 damage, SpellInfo const* spell)
    {
        if (!damage || !victim->IsAlive())
            return;

        Player* shooter = ShooterOf(gun);
        Unit* attacker = shooter ? static_cast<Unit*>(shooter) : gun;
        bool ship = IsShipEntry(victim->GetEntry());

        if (!ship && shooter)
        {
            shooter->SetInCombatWith(victim);
            victim->SetInCombatWith(shooter);
            victim->AddThreat(shooter, float(damage));
        }

        SpellNonMeleeDamage log(attacker, victim, spell, SPELL_SCHOOL_MASK_FIRE);
        log.damage = damage;
        attacker->SendSpellNonMeleeDamageLog(&log);

        auto* rules = ship ? victim->CustomData.Get<VehicleRules>("VehicleRules") : nullptr;
        if (rules)
            rules->allowedHit = spell;

        InCannonDamage = true;
        Unit::DealDamage(attacker, victim, damage, nullptr, SPELL_DIRECT_DAMAGE, SPELL_SCHOOL_MASK_FIRE, spell, false);
        InCannonDamage = false;
        if (rules)
            rules->allowedHit = nullptr;

        MarkHit(HullOf(gun));

        if (ship)
            MarkHit(victim->ToCreature());

        if (!victim->IsAlive() && !ship && shooter)
        {
            AddStat(shooter, STAT_CANNON_KILLS);

            if (urand(1, 100) <= 15)
                GiveItems(shooter, TimberItem, 1, "Salvaged Timber");
        }
    }

    void CountShot(Unit* gun)
    {
        Player* shooter = ShooterOf(gun);

        if (!shooter)
            return;

        AddStat(shooter, STAT_SHOTS);

        if (IsMountEntry(gun->GetEntry()) && gun->GetCharmerGUID() == shooter->GetGUID())
            AddStat(shooter, STAT_GUNNER_SHOTS);
    }

    // ---------------------------------------------------------------------------------------------- the hold
    std::vector<HoldItem> HoldContents(Player* player)
    {
        std::vector<HoldItem> items;

        if (QueryResult r = CharacterDatabase.Query("SELECT ii.`guid`, ii.`itemEntry`, ii.`count` FROM "
            "`seamless_ship_hold` h JOIN `item_instance` ii ON ii.`guid` = h.`item_guid` WHERE h.`guid` = {} "
            "ORDER BY ii.`itemEntry`", player->GetGUID().GetCounter()))
            do
            {
                Field* f = r->Fetch();
                items.push_back({ f[0].Get<uint32>(), f[1].Get<uint32>(), f[2].Get<uint32>() });
            } while (r->NextRow());

        return items;
    }

    std::string ItemText(uint32 entry, uint32 count)
    {
        ItemTemplate const* proto = sObjectMgr->GetItemTemplate(entry);
        std::string name = proto ? proto->Name1 : Acore::StringFormat("item {}", entry);
        return count > 1 ? Acore::StringFormat("{} x{}", name, count) : name;
    }

    bool CanStow(Item* item)
    {
        ItemTemplate const* proto = item->GetTemplate();

        if (item->GetEntry() == WhistleItem || proto->Class == ITEM_CLASS_QUEST || proto->Duration
            || item->IsNotEmptyBag() || item->IsEquipped())
            return false;

        return true;
    }

    // Loads an item instance stored outside any inventory (hold or wreck) for `player`; nullptr if gone.
    Item* LoadLooseItem(Player* player, uint32 itemGuid)
    {
        QueryResult r = CharacterDatabase.Query("SELECT `creatorGuid`, `giftCreatorGuid`, `count`, `duration`, "
            "`charges`, `flags`, `enchantments`, `randomPropertyId`, `durability`, `playedTime`, `text`, `itemEntry` "
            "FROM `item_instance` WHERE `guid` = {}", itemGuid);

        if (!r)
            return nullptr;

        Field* f = r->Fetch();
        uint32 entry = f[11].Get<uint32>();
        ItemTemplate const* proto = sObjectMgr->GetItemTemplate(entry);

        if (!proto)
            return nullptr;

        Item* item = NewItemOrBag(proto);

        if (!item->LoadFromDB(itemGuid, player->GetGUID(), f, entry))
        {
            delete item;
            return nullptr;
        }

        return item;
    }

    // Moves a loose item into the player's bags (or Esteria storage); `table` holds the row naming it.
    bool TakeLooseItem(Player* player, uint32 itemGuid, char const* table)
    {
        Item* item = LoadLooseItem(player, itemGuid);

        if (!item)
            return false;

        ItemPosCountVec dest;
        bool bags = player->CanStoreItem(NULL_BAG, NULL_SLOT, dest, item, false) == EQUIP_ERR_OK;
        bool storage = !bags && player->GetDigitalInventory().Store(item);

        if (!bags && !storage)
        {
            delete item;
            ChatHandler(player->GetSession()).SendNotification("Your bags and storage are full.");
            return false;
        }

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append("DELETE FROM `{}` WHERE `item_guid` = {}", table, itemGuid);

        if (bags)
            player->MoveItemToInventory(dest, item, true);

        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        return true;
    }

    void Deposit(Player* player, uint8 bag, uint8 slot)
    {
        Item* item = player->GetItemByPos(bag, slot);
        ChatHandler chat(player->GetSession());

        if (!item || !CanStow(item))
            return;

        if (HoldContents(player).size() >= HoldSize(player))
        {
            chat.SendNotification("Your hold is full.");
            return;
        }

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->MoveItemFromInventory(bag, slot, true);
        item->DeleteFromInventoryDB(trans);

        if (item->GetState() == ITEM_UNCHANGED)
            item->FSetState(ITEM_CHANGED);

        item->SaveToDB(trans);
        trans->Append("INSERT INTO `seamless_ship_hold` (`item_guid`, `guid`) VALUES ({}, {})",
            item->GetGUID().GetCounter(), player->GetGUID().GetCounter());
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        delete item;

        if (HoldContents(player).size() >= HoldSize(player))
            Grant(player, ACH_FULL_HOLD);
    }

    // Stows an item from the player's Esteria digital inventory (EsteriaInventory's storage, not a bag slot).
    void DepositDigital(Player* player, uint32 itemGuid)
    {
        DigitalInventory& digital = player->GetDigitalInventory();
        std::vector<Item*> held = digital.Items();
        auto found = std::find_if(held.begin(), held.end(),
            [itemGuid](Item* i) { return i->GetGUID().GetCounter() == itemGuid; });

        if (found == held.end() || !CanStow(*found))
            return;

        if (HoldContents(player).size() >= HoldSize(player))
        {
            ChatHandler(player->GetSession()).SendNotification("Your hold is full.");
            return;
        }

        Item* item = digital.TakeForShop(itemGuid);

        if (!item)
            return;

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();

        if (item->GetState() == ITEM_UNCHANGED)
            item->FSetState(ITEM_CHANGED);

        item->SaveToDB(trans);
        trans->Append("INSERT INTO `seamless_ship_hold` (`item_guid`, `guid`) VALUES ({}, {})", itemGuid,
            player->GetGUID().GetCounter());

        // Persist commits the digital removal with the hold row, synchronously; on failure it disconnects the
        // player so no later save can lose the item.
        if (digital.Persist(trans))
        {
            delete item;

            if (HoldContents(player).size() >= HoldSize(player))
                Grant(player, ACH_FULL_HOLD);
        }
    }

    void Withdraw(Player* player, uint32 itemGuid)
    {
        // Only the player's own hold rows.
        if (!CharacterDatabase.Query("SELECT 1 FROM `seamless_ship_hold` WHERE `item_guid` = {} AND `guid` = {}",
            itemGuid, player->GetGUID().GetCounter()))
            return;

        TakeLooseItem(player, itemGuid, "seamless_ship_hold");
    }

    // ---------------------------------------------------------------------------------------------- wrecks
    struct Wreck
    {
        std::set<ObjectGuid> owners; // may salvage at once; anyone after WreckOwnersOnlySec
        std::vector<uint32> items;   // item_instance guids, rows in seamless_ship_spill
        uint32 spawnedAt = 0;        // unix time
        uint32 pirateEntry = 0;
        uint32 openShares = 0;

        bool Available(ObjectGuid player, uint32 now, bool captain) const
        {
            uint32 age = now - spawnedAt;
            if (pirateEntry)
                return age < WreckLifeSec && owners.count(player);

            return captain && age < (seaTier ? SeaWreckLifeSec : WreckLifeSec) &&
                (seaTier || owners.count(player) || age >= WreckOwnersOnlySec);
        }
        uint8 seaTier = 0;           // a sea wreck (no items, open to anyone): loot scales with this hull size
    };

    std::mutex WreckLock;
    // Creature GUIDs are allocated per map. Identical wreck entries can coexist across oceans.
    std::map<std::pair<uint32, ObjectGuid>, Wreck> Wrecks;

    // shortcut: spilled items not salvaged before the wreck sinks (or a restart) are destroyed with it; that is the
    // risk of opening a ship to combat.
    void DestroyLooseItems(std::vector<uint32> const& items)
    {
        if (items.empty())
            return;

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();

        for (uint32 guid : items)
        {
            trans->Append("DELETE FROM `seamless_ship_spill` WHERE `item_guid` = {}", guid);
            Item::DeleteFromDB(trans, guid);
        }

        CharacterDatabase.CommitTransaction(trans);
    }

    void SpawnWreck(Creature* hull, Player* captain, Player* killer)
    {
        // Unbound items only: soulbound cargo never changes hands.
        std::vector<uint32> spill;

        if (QueryResult r = CharacterDatabase.Query("SELECT h.`item_guid` FROM `seamless_ship_hold` h JOIN "
            "`item_instance` ii ON ii.`guid` = h.`item_guid` WHERE h.`guid` = {} AND (ii.`flags` & {}) = 0 "
            "ORDER BY RAND() LIMIT {}", captain->GetGUID().GetCounter(), uint32(ITEM_FIELD_FLAG_SOULBOUND), SpillItems))
            do spill.push_back(r->Fetch()[0].Get<uint32>()); while (r->NextRow());

        if (spill.empty())
            return;

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();

        for (uint32 guid : spill)
        {
            trans->Append("DELETE FROM `seamless_ship_hold` WHERE `item_guid` = {}", guid);
            trans->Append("INSERT INTO `seamless_ship_spill` (`item_guid`) VALUES ({})", guid);
        }

        CharacterDatabase.CommitTransaction(trans);

        Creature* wreck = hull->SummonCreature(WreckEntry, *hull, TEMPSUMMON_TIMED_DESPAWN, WreckLifeSec * IN_MILLISECONDS);

        if (!wreck)
        {
            DestroyLooseItems(spill);
            return;
        }

        wreck->SetWaterWalking(true);
        Wreck w;
        w.items = spill;
        w.spawnedAt = GameTime::GetGameTime().count();
        w.owners.insert(killer->GetGUID());

        if (Creature* killerHull = HullOf(killer->GetVehicleBase()))
        {
            std::vector<Player*> crew;
            PlayersAboard(killerHull, crew);

            for (Player* p : crew)
                w.owners.insert(p->GetGUID());
        }

        if (Group* group = killer->GetGroup())
            for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
                if (Player* member = ref->GetSource())
                    w.owners.insert(member->GetGUID());

        std::lock_guard<std::mutex> guard(WreckLock);
        Wrecks[{wreck->GetMapId(), wreck->GetGUID()}] = std::move(w);
        ChatHandler(captain->GetSession()).PSendSysMessage("Cargo spills from your hold into the sea.");
    }

    // A derelict somewhere off the bow of a captain under sail, now and then. Anyone may salvage it.
    void RollSeaWreck(Player* captain, Creature* ship)
    {
        HullTier const* tier = TierOf(ship);

        if (!tier || !IsSeaMap(ship->GetMapId()) || ship->HasAura(SPELL_FURL_SAILS) || urand(1, 100) > SeaWreckChancePct)
            return;

        std::list<Creature*> near;
        ship->GetCreatureListWithEntryInGrid(near, WreckEntry, SeaWreckSpacing);

        if (!near.empty())
            return;

        float angle = ship->GetOrientation() + frand(-1.2f, 1.2f);
        float dist = frand(SeaWreckMinDistance, SeaWreckMaxDistance);
        Position pos(ship->GetPositionX() + dist * std::cos(angle), ship->GetPositionY() + dist * std::sin(angle),
            ship->GetPositionZ(), frand(0.0f, 2 * float(M_PI)));
        LiquidData liquid = ship->GetMap()->GetLiquidData(ship->GetPhaseMask(), pos.GetPositionX(),
            pos.GetPositionY(), ship->GetPositionZ() + 2.0f, 2.0f, MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN);

        if (liquid.Status == LIQUID_MAP_NO_WATER || liquid.Level - liquid.DepthLevel < 3.0f)
            return;

        pos.m_positionZ = liquid.Level;
        Creature* wreck = ship->GetMap()->SummonCreature(WreckEntry, pos, nullptr, SeaWreckLifeSec * IN_MILLISECONDS);

        if (!wreck)
            return;

        wreck->SetWaterWalking(true);
        wreck->SetObjectScale(SeaWreckScale);
        Wreck w;
        w.spawnedAt = GameTime::GetGameTime().count();
        w.seaTier = tier->tier;
        {
            std::lock_guard<std::mutex> guard(WreckLock);
            Wrecks[{wreck->GetMapId(), wreck->GetGUID()}] = std::move(w);
        }

        float rel = Position::NormalizeOrientation(ship->GetRelativeAngle(wreck));
        char const* side = rel < float(M_PI) / 4 || rel > 7 * float(M_PI) / 4 ? "dead ahead"
            : (rel < float(M_PI) ? "off the port bow" : "off the starboard bow");
        ChatHandler(captain->GetSession()).PSendSysMessage("Your lookout spots wreckage {}, about {} yards out. Sail "
            "within 40 yards and salvage it from the Ship's Hold.", side, uint32(dist));
    }

    void UiSend(Player* player, std::string const& line);
    std::atomic<uint32> SalvageSerial{0};
    std::vector<std::pair<uint32, ObjectGuid>> SinkingWrecks;

    void SendSalvage(Player* player)
    {
        auto const& loot = Data(player)->salvage;
        uint32 now = GameTime::GetGameTime().count();
        UiSend(player, Acore::StringFormat("wreckbegin\t{}\t{}", loot.token, loot.expires > now ? loot.expires - now : 0));
        for (size_t i = 0; i < loot.rows.size(); ++i)
        {
            auto const& row = loot.rows[i];
            if (!row.count)
                continue;

            auto const* proto = row.entry ? sObjectMgr->GetItemTemplate(row.entry) : nullptr;
            UiSend(player, Acore::StringFormat("wreckrow\t{}\t{}\t{}\t{}", i + 1, row.entry, row.count,
                proto ? proto->Name1 : "Gold"));
        }
        UiSend(player, "wreckend");
    }

    void CloseSalvage(Player* player, bool notify = true)
    {
        auto& loot = Data(player)->salvage;
        if (!loot.wreck)
            return;

        std::vector<uint32> lost;
        bool leftovers = false;
        for (auto const& row : loot.rows)
        {
            if (!row.count)
                continue;

            leftovers = true;
            if (row.guid)
                lost.push_back(row.guid);
        }

        DestroyLooseItems(lost);
        {
            std::lock_guard<std::mutex> guard(WreckLock);
            if (loot.pirate)
            {
                auto it = Wrecks.find({loot.mapId, loot.wreck});
                if (it != Wrecks.end() && !--it->second.openShares && it->second.owners.empty())
                {
                    Wrecks.erase(it);
                    SinkingWrecks.emplace_back(loot.mapId, loot.wreck);
                }
            }
            else if (!loot.node)
                SinkingWrecks.emplace_back(loot.mapId, loot.wreck);
        }

        if (notify)
        {
            UiSend(player, Acore::StringFormat("wreckclose\t{}", loot.token));
            if (loot.pirate)
                ChatHandler(player->GetSession()).SendSysMessage(leftovers ?
                    "The rest of your share sinks into the ocean." : "You have collected your share of the plunder.");
            else
                ChatHandler(player->GetSession()).SendSysMessage(leftovers ?
                    "The wreck breaks apart. The remaining loot sinks into the ocean." :
                    "The empty wreck sinks into the ocean.");
        }
        loot = {};
    }

    void LootSalvage(Player* player, uint32 token, uint32 slot)
    {
        auto& loot = Data(player)->salvage;
        if (!loot.wreck || loot.token != token || slot > loot.rows.size())
            return;

        if (!slot || !player->IsAlive() || GameTime::GetGameTime().count() >= loot.expires)
        {
            CloseSalvage(player);
            return;
        }

        HoldItem& row = loot.rows[slot - 1];
        if (!row.count)
            return;

        if (row.guid)
        {
            if (!TakeLooseItem(player, row.guid, "seamless_ship_spill"))
            {
                SendSalvage(player);
                return;
            }
        }
        else if (row.entry)
        {
            GiveItems(player, row.entry, row.count, "Salvaged wreckage");
            if (loot.pirate && row.entry == DoubloonItem)
                AddStat(player, STAT_DOUBLOONS, row.count);
        }
        else
        {
            if (uint64(player->GetMoney()) + row.count > MAX_MONEY_AMOUNT)
            {
                ChatHandler(player->GetSession()).SendNotification("You cannot carry that much gold.");
                SendSalvage(player);
                return;
            }

            player->ModifyMoney(int32(row.count));
        }

        row.count = 0;
        if (!loot.credited)
        {
            loot.credited = true;
            AddStat(player, STAT_SALVAGES);
        }

        if (std::any_of(loot.rows.begin(), loot.rows.end(), [](HoldItem const& r) { return r.count != 0; }))
            SendSalvage(player);
        else
            CloseSalvage(player);
    }

    Creature* ReachableShip(Player* player);

    Creature* SalvageShip(Player* player)
    {
        Creature* ship = HullOf(player->GetVehicleBase());
        if (!ship && player->GetTransGUID().IsCreatureOrVehicle())
            ship = player->GetMap()->GetCreature(player->GetTransGUID());

        return ship && FindHull(ship->GetEntry()) ? ship : ReachableShip(player);
    }

    // Nodes are persistent world spawns. Claim on the map thread before sending the
    // window so two captains cannot roll the same node, even across a grid unload.
    void NearbySalvage(Creature* ship, std::list<Creature*>& results, bool captain)
    {
        ship->GetCreatureListWithEntryInGrid(results, WreckEntry, SalvageRange);
        if (captain)
            for (uint32 entry = Driftwood; entry <= Strongbox; ++entry)
                ship->GetCreatureListWithEntryInGrid(results, entry, SalvageRange);
    }

    // Claim one wreck or one personal pirate share under the shared lock.
    void Salvage(Player* player)
    {
        auto& loot = Data(player)->salvage;
        if (loot.wreck)
        {
            SendSalvage(player);
            return;
        }

        Creature* from = SalvageShip(player);
        if (!from || !from->IsAlive() || !player->IsAlive())
            return;

        std::list<Creature*> wrecks;
        bool captain = from == ReachableShip(player);
        NearbySalvage(from, wrecks, captain);
        wrecks.sort([from](Creature* a, Creature* b) { return from->GetExactDist(a) < from->GetExactDist(b); });
        uint32 now = GameTime::GetGameTime().count();
        for (Creature* unit : wrecks)
        {
            if (!unit->IsAlive())
                continue;

            Wreck wreck;
            uint32 entry = unit->GetEntry();
            if (IsNode(entry))
            {
                loot.node = true;
                loot.rows.push_back({0, TimberItem, entry == Driftwood ? urand(2, 4) : urand(1, 2)});
                if (entry == FloatingCargo)
                    loot.rows.push_back({0, 0, uint32(urand(2, 6) * GOLD)});
                if (entry == Strongbox || (entry == FloatingCargo && roll_chance_i(15)))
                    loot.rows.push_back({0, DoubloonItem, entry == Strongbox ? urand(1, 2) : 1u});
            }
            else
            {
                std::lock_guard<std::mutex> guard(WreckLock);
                auto it = Wrecks.find({unit->GetMapId(), unit->GetGUID()});
                if (it == Wrecks.end() || !it->second.Available(player->GetGUID(), now, captain))
                    continue;

                if (it->second.pirateEntry)
                {
                    it->second.owners.erase(player->GetGUID());
                    ++it->second.openShares;
                    wreck.pirateEntry = it->second.pirateEntry;
                    wreck.spawnedAt = it->second.spawnedAt;
                }
                else
                {
                    wreck = std::move(it->second);
                    Wrecks.erase(it);
                }
            }

            loot.wreck = unit->GetGUID();
            loot.mapId = unit->GetMapId();
            loot.token = ++SalvageSerial;
            loot.expires = now + 120;
            if (loot.node)
                unit->DespawnOrUnsummon();

            if (wreck.pirateEntry)
            {
                PirateClass const& type = PirateOf(wreck.pirateEntry);
                loot.pirate = true;
                loot.expires = std::min<uint32>(loot.expires, wreck.spawnedAt + WreckLifeSec);
                loot.rows.push_back({0, 0, uint32(urand(type.goldMin, type.goldMax) * GOLD)});
                loot.rows.push_back({0, TimberItem, urand(type.timberMin, type.timberMax)});
                loot.rows.push_back({0, DoubloonItem, urand(type.doubloonMin, type.doubloonMax)});
            }
            else if (uint8 tier = wreck.seaTier)
            {
                uint32 gold = urand(2, 8) * tier * std::max<uint32>(1, player->GetLevel() / 20);
                loot.rows.push_back({0, 0, uint32(gold * GOLD)});
                loot.rows.push_back({0, TimberItem, urand(2, 4) * tier});
                if (urand(1, 100) <= 10 + 5 * tier)
                    loot.rows.push_back({0, DoubloonItem, urand(1, tier)});
            }

            for (uint32 guid : wreck.items)
            {
                if (QueryResult row = CharacterDatabase.Query("SELECT itemEntry,count FROM item_instance "
                    "WHERE guid={}", guid))
                    loot.rows.push_back({guid, row->Fetch()[0].Get<uint32>(), row->Fetch()[1].Get<uint32>()});
                else
                    DestroyLooseItems({guid});
            }

            if (loot.rows.empty())
                CloseSalvage(player);
            else
                SendSalvage(player);
            return;
        }
        ChatHandler(player->GetSession()).SendNotification("No wreckage you may salvage within 40 yards.");
    }

    // ---------------------------------------------------------------------------------------------- sinking
    void Sink(Creature* hull, Unit* killer)
    {
        if (Vehicle* kit = hull->GetVehicleKit())
            kit->DropWalkers();

        Player* captain = CaptainOf(hull);
        HullTier const* tier = TierOf(hull);

        if (!captain || !tier)
            return;

        ShipData* d = Data(captain);
        HullState& state = d->hulls[tier->tier];
        state.damage = MaxHealthFor(captain, *tier) / 2; // back at half hull once the wait is over
        state.sunkUntil = GameTime::GetGameTime().count() + RepairWaitSec;
        SaveHullState(captain, tier->tier);
        AddStat(captain, STAT_TIMES_SUNK);
        ChatHandler(captain->GetSession()).PSendSysMessage("Your {} is sunk. A Shipwright can raise it now, or it "
            "will be fit to sail again in {} minutes.", FindHull(hull->GetEntry())->name, RepairWaitSec / MINUTE);

        Player* shooter = killer ? killer->GetCharmerOrOwnerPlayerOrPlayerItself() : nullptr;

        if (!shooter || shooter == captain)
            return;

        // Credit the shooter and the captain they sail with.
        AddStat(shooter, STAT_SHIPS_SUNK);

        if (Player* theirCaptain = CaptainOf(HullOf(shooter->GetVehicleBase())))
            if (theirCaptain != shooter)
                AddStat(theirCaptain, STAT_SHIPS_SUNK);

        SpawnWreck(hull, captain, shooter);
    }

    // ---------------------------------------------------------------------------------------------- pirates
#include "ShipNavigation.inc"

    struct npc_ocean_salvage : public ScriptedAI
    {
        explicit npc_ocean_salvage(Creature* creature) : ScriptedAI(creature) { }

        void Reset() override
        {
            me->SetReactState(REACT_PASSIVE);
            me->SetWaterWalking(true);
            me->CustomData.GetDefault<VehicleRules>("VehicleRules")->restrictedDamage = true;
        }

        void UpdateAI(uint32 /*diff*/) override { }
    };

    struct npc_seamless_pirateAI : public ScriptedAI
    {
        explicit npc_seamless_pirateAI(Creature* creature) : ScriptedAI(creature) { }

        std::set<ObjectGuid> crews; // players who hit it
        ObjectGuid target;
        uint32 thinkTimer = 0;
        uint32 fireTimer = 3000;
        uint32 lifeTimer = PirateLifeMs;
        uint32 idleTimer = 0;
        float turn = 1.0f;
        uint32 escapeMs = 0;
        float escapeHeading = 0;

        int direction = 1;
        bool returning = false;

        void Reset() override
        {
            crews.clear();
            target.Clear();
            fireTimer = 3000;
            lifeTimer = PirateLifeMs;
            idleTimer = thinkTimer = escapeMs = 0;
            direction = 1;
            returning = false;
            me->CustomData.GetDefault<VehicleRules>("VehicleRules")->restrictedDamage = true;
            me->SetWaterWalking(true);
            me->SetRegeneratingHealth(false);
            me->SetReactState(REACT_PASSIVE);
            uint32 health = SailPlan(me->GetEntry()).health;
            me->SetCreateHealth(health);
            me->SetStatFlatModifier(UNIT_MOD_HEALTH, BASE_VALUE, float(health));
            me->SetMaxHealth(health);
            me->SetHealth(health);
        }

        // Ignore melee acquisition and retaliation. UpdateAI alone selects and pursues ship targets.
        void AttackStart(Unit* /*target*/) override { }

        void DamageTaken(Unit* attacker, uint32& /*damage*/, DamageEffectType, SpellSchoolMask) override
        {
            if (InCannonDamage && attacker && attacker->IsPlayer())
                crews.insert(attacker->GetGUID());
        }

        bool Eligible(Creature* ship) const
        {
            if (!ship->IsAlive() || ship == me)
                return false;

            if (IsPatrol(me->GetEntry()))
                return IsPirateEntry(ship->GetEntry());

            if (IsPatrol(ship->GetEntry()))
                return !me->IsSummon();

            HullTier const* tier = TierOf(ship);
            if (!tier || tier->tier < 3 || tier->tier > 5 ||
                !PirateOf(me->GetEntry()).weights[tier->tier - 3])
                return false;

            Player* owner = CaptainOf(ship);
            return owner && (HasHullGuns(ship->GetEntry()) || Rank(Data(owner), tier->tier, Cannons));
        }

        // The nearest eligible player hull within 210 yards, preferring the current target.
        Creature* FindTarget()
        {
            if (Creature* current = ObjectAccessor::GetCreature(*me, target))
                if (Eligible(current) && me->IsWithinDist2d(current, 210.0f))
                    return current;

            std::list<Unit*> nearby;
            Acore::AnyUnitInObjectRangeCheck check(me, 210.0f);
            Acore::UnitListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(me, nearby, check);
            Cell::VisitObjects(me, searcher, 210.0f);
            Creature* best = nullptr;

            for (Unit* u : nearby)
                if (Creature* c = u->ToCreature())
                    if (Eligible(c) && (!best || me->GetDistance2d(c) < me->GetDistance2d(best)))
                        best = c;

            target = best ? best->GetGUID() : ObjectGuid::Empty;
            return best;
        }

        bool Steer(float heading, bool drift = false)
        {
            Position end(me->GetPositionX() + 12.0f * std::cos(heading),
                me->GetPositionY() + 12.0f * std::sin(heading), me->GetPositionZ(), drift ? me->GetOrientation() : heading);
            if (!SafeCourse(me, end))
                return false;

            Movement::MoveSplineInit sail(me);
            sail.MoveTo(end.GetPositionX(), end.GetPositionY(), end.GetPositionZ(), false);
            sail.SetVelocity(me->IsSummon() ? me->GetSpeed(MOVE_SWIM) : 12.0f);
            if (drift)
                sail.SetOrientationFixed(true);
            sail.Launch();
            return true;
        }

        // Database ships patrol a lane in both directions. A blocked leg turns
        // around early. After combat the next destination is still anchored to home.
        void Patrol()
        {
            Position const& home = me->GetHomePosition();
            for (int i = 0; i < 2; ++i)
            {
                float dx = home.GetPositionX() + direction * 430.0f * std::cos(home.GetOrientation()) - me->GetPositionX();
                float dy = home.GetPositionY() + direction * 430.0f * std::sin(home.GetOrientation()) - me->GetPositionY();
                if (dx * dx + dy * dy > 225.0f && Steer(std::atan2(dy, dx)))
                    return;

                direction = -direction;
            }

            me->StopMoving();
        }

        void UpdateAI(uint32 diff) override
        {
            if (!me->IsAlive())
                return;

            if (me->IsSummon() && lifeTimer <= diff)
            {
                me->DespawnOrUnsummon();
                return;
            }

            if (me->IsSummon())
                lifeTimer -= diff;

            thinkTimer = thinkTimer > diff ? thinkTimer - diff : 0;
            fireTimer = fireTimer > diff ? fireTimer - diff : 0;

            if (thinkTimer)
                return;

            thinkTimer = 250;
            bool roaming = !me->IsSummon();
            float homeDistance = roaming ? me->GetExactDist2d(&me->GetHomePosition()) : 0.0f;
            if (homeDistance > 650.0f)
                returning = true;
            else if (homeDistance < 460.0f)
                returning = false;

            Creature* prey = returning ? nullptr : FindTarget();
            if (roaming && !prey)
            {
                escapeMs = 0;
                Patrol();
                return;
            }

            if (!prey)
            {
                idleTimer += 250;
                if (idleTimer == 250)
                    me->StopMoving();

                if (idleTimer >= PirateIdleMs)
                    me->DespawnOrUnsummon();

                return;
            }

            idleTimer = 0;
            PirateClass const& type = SailPlan(me->GetEntry());
            float dist = me->GetExactDist2d(prey);
            // Spiral in from the flank, run parallel at range, and open the distance if rushed.
            float bearing = me->GetAngle(prey);
            float angle = float(M_PI) * 0.5f + std::clamp((type.orbit - dist) / 30.0f, -0.95f, 1.05f);
            if (escapeMs && Steer(escapeHeading, true))
                escapeMs -= 250;
            else if (!Steer(bearing + turn * angle))
            {
                escapeMs = 0;
                // A long hull may not be able to swing its stern clear. Drift out without
                // rotating, keeping the same escape vector across successive AI ticks.
                bool clear = false;
                for (float offset : { 0.0f, 0.8f, -0.8f, 1.57f, -1.57f })
                {
                    escapeHeading = bearing + float(M_PI) + turn * offset;
                    if (Steer(escapeHeading, true))
                    {
                        escapeMs = 1500;
                        clear = true;
                        break;
                    }
                }
                if (!clear)
                {
                    if (Steer(bearing - turn * angle))
                        turn = -turn;
                    else
                        me->StopMoving();
                }
            }
            else
                escapeMs = 0;

            if (!fireTimer && dist >= 35.0f && dist <= 90.0f)
            {
                me->CastSpell(prey, SPELL_PIRATE_SHOT, true);
                fireTimer = type.reloadMs;
            }
        }

        void JustDied(Unit* /*killer*/) override
        {
            if (IsPirateEntry(me->GetEntry()))
                PirateDied(me);

            me->DespawnOrUnsummon(1ms);
        }
    };

    // Every crew that hit the pirate gets the full reward: its shooters, their captains and everyone aboard.
    void PirateDied(Creature* pirate)
    {
        auto* ai = dynamic_cast<npc_seamless_pirateAI*>(pirate->AI());

        if (!ai)
            return;

        std::set<Player*> recipients;

        for (ObjectGuid guid : ai->crews)
        {
            Player* shooter = ObjectAccessor::GetPlayer(*pirate, guid);

            if (!shooter)
                continue;

            std::vector<Player*> crew{ shooter };

            if (Creature* hull = HullOf(shooter->GetVehicleBase()))
                PlayersAboard(hull, crew);

            recipients.insert(crew.begin(), crew.end());
        }

        if (recipients.empty())
            return;

        // Independent of the defeated summon. Keep its silhouette but use the inert wreck
        // entry so targeting, collision, radar and spawn limits all see a wreck.
        Creature* wreck = pirate->GetMap()->SummonCreature(WreckEntry, *pirate, nullptr, WreckLifeSec * IN_MILLISECONDS);
        Wreck w;
        w.spawnedAt = GameTime::GetGameTime().count();
        w.pirateEntry = pirate->GetEntry();
        for (Player* p : recipients)
        {
            AddStat(p, STAT_PIRATES);
            w.owners.insert(p->GetGUID());
            if (wreck)
                ChatHandler(p->GetSession()).PSendSysMessage("The {} goes down. Sail within 40 yards and use Salvage "
                    "within five minutes to claim your share.", pirate->GetName());
        }

        if (!wreck)
            return;

        wreck->SetDisplayId(pirate->GetDisplayId());
        wreck->SetObjectScale(pirate->GetObjectScale());
        wreck->SetWaterWalking(true);
        wreck->SetReactState(REACT_PASSIVE);
        wreck->CustomData.GetDefault<VehicleRules>("VehicleRules")->restrictedDamage = true;
        std::lock_guard<std::mutex> guard(WreckLock);
        Wrecks[{wreck->GetMapId(), wreck->GetGUID()}] = std::move(w);
    }

    // Now and then a pirate comes for the captain of an armed ship, out of sight ahead in deep water.
    void RollPirate(Player* captain, Creature* ship)
    {
        HullTier const* tier = TierOf(ship);

        if (!tier || tier->tier < 3 || tier->tier > 5 || (!Rank(Data(captain), tier->tier, Cannons) && !HasHullGuns(ship->GetEntry())) || ship->HasAura(SPELL_FURL_SAILS)
            || urand(1, 100) > PirateChancePct)
            return;

        std::list<Creature*> pirates;
        for (uint32 entry = PirateSloopEntry; entry <= LastPirateEntry && pirates.empty(); ++entry)
            ship->GetCreatureListWithEntryInGrid(pirates, entry, 400.0f);

        if (!pirates.empty())
            return;

        Position pos(ship->GetPositionX() + PirateSpawnDistance * std::cos(ship->GetOrientation()),
            ship->GetPositionY() + PirateSpawnDistance * std::sin(ship->GetOrientation()), ship->GetPositionZ());
        LiquidData liquid = ship->GetMap()->GetLiquidData(ship->GetPhaseMask(), pos.GetPositionX(),
            pos.GetPositionY(), ship->GetPositionZ() + 2.0f, 2.0f, MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN);

        if (liquid.Status == LIQUID_MAP_NO_WATER || liquid.Level - liquid.DepthLevel < 8.0f)
            return;

        pos.m_positionZ = liquid.Level;
        pos.SetOrientation(pos.GetAngle(ship->GetPositionX(), ship->GetPositionY()));
        uint32 entry = ChoosePirate(tier->tier, urand(0, 99));

        if (Creature* pirate = ship->SummonCreature(entry, pos, TEMPSUMMON_MANUAL_DESPAWN))
        {
            Position start = pirate->GetPosition();
            if (!SafeCourse(pirate, start))
            {
                pirate->DespawnOrUnsummon();
                return;
            }

            pirate->SetLevel(captain->GetLevel());
            ChatHandler(captain->GetSession()).PSendSysMessage("Sails on the horizon: a {} bears down on you!",
                pirate->GetName());
        }
    }
}

// -------------------------------------------------------------------------------------------------- SeamlessOcean.cpp hooks
namespace SeamlessShips
{
    bool ClearRoute(Creature* ship, Position& end)
    {
        return SafeCourse(ship, end);
    }

    bool UnderFire(Creature* ship)
    {
        return RecentlyHit(ship);
    }

    struct DeckMesh
    {
        short const (*faces)[9];
        size_t count;
        Position landing;
    };

    static DeckMesh DeckFor(uint32 entry)
    {
        switch (entry)
        {
#include "ShipDecks.inl"
            default:
                return {};
        }
    }

    // Reject offsets outside the measured deck. Allow small edge errors and a jump above the surface.
    static bool OnDeck(uint32 entry, Position const& pos, bool snap = false)
    {
        DeckMesh mesh = DeckFor(entry);
        float x = pos.GetPositionX() * 100.0f;
        float y = pos.GetPositionY() * 100.0f;
        for (size_t i = 0; i < mesh.count; ++i)
        {
            short const* p = mesh.faces[i];
            float ax = p[3] - p[0], ay = p[4] - p[1], bx = p[6] - p[0], by = p[7] - p[1];
            float det = ax * by - ay * bx;
            float u = ((x - p[0]) * by - (y - p[1]) * bx) / det;
            float v = ((y - p[1]) * ax - (x - p[0]) * ay) / det;
            if (u < -0.05f || v < -0.05f || u + v > 1.05f)
                continue;

            float height = (p[2] + u * (p[5] - p[2]) + v * (p[8] - p[2])) * 0.01f;
            if (snap ? std::abs(pos.GetPositionZ() - height) <= 0.2f :
                (pos.GetPositionZ() >= height - 0.6f && pos.GetPositionZ() <= height + 3.0f))
                return true;
        }

        return false;
    }

    static bool Walkable(uint32 entry, Position const& pos)
    {
        return OnDeck(entry, pos);
    }

    void PrepareDeck(Player* captain, Creature* ship)
    {
        if (FindHull(ship->GetEntry()) && ship->GetVehicleKit())
        {
            auto* rules = ship->CustomData.GetDefault<VehicleRules>("VehicleRules");
            rules->restrictedDamage = true;
            rules->canMove = HelmCourse;
            Data(captain)->fitRevision = 0;
            ApplyShipFit(captain, ship);
        }
    }

    // The stock unit-name query handles vehicle GUIDs. Reserve a separate cache
    // key per owner and hull, flipping one bit to notify visible units on rename.
    void ApplyName(Player* captain, Creature* ship)
    {
        auto const& [name, revision] = Data(captain)->names[ship->GetEntry()];
        if (name.empty() && !revision)
            return;

        uint32 key = 0x40000000u | ((revision & 1u) << 27) |
            ((ship->GetEntry() - TestShipEntry) << 20) | (captain->GetGUID().GetCounter() & 0xFFFFFu);
        ship->SetName(name.empty() ? ship->GetCreatureTemplate()->Name : name);
        ship->SetUInt32Value(UNIT_FIELD_PET_NAME_TIMESTAMP, revision);
        ship->SetUInt32Value(UNIT_FIELD_PETNUMBER, name.empty() ? 0 : key);
    }

    void OnShipSpawned(Player* captain, Creature* ship)
    {
        Hull const* hull = FindHull(ship->GetEntry());
        HullTier const* tier = hull ? FindTier(hull->tier) : nullptr;

        if (!tier)
            return;

        ShipData* d = Data(captain);
        ApplyName(captain, ship);
        uint32 health = MaxHealthFor(captain, *tier);
        HullState& state = d->hulls[tier->tier];
        ship->SetRegeneratingHealth(false);
        ship->SetCreateHealth(health);
        ship->SetStatFlatModifier(UNIT_MOD_HEALTH, BASE_VALUE, float(health));
        ship->SetMaxHealth(health);
        ship->SetHealth(std::max<int64>(1, int64(health) - state.damage));
        ship->SetUnitFlag(UNIT_FLAG_IMMUNE_TO_PC | UNIT_FLAG_IMMUNE_TO_NPC);

        if (uint8 rigging = Rank(d, tier->tier, Rigging))
        {
            int32 pct = 5 * rigging;
            ship->CastCustomSpell(ship, SPELL_RIGGING, &pct, nullptr, nullptr, true);
        }

        if (hull->deckSeat != NoSeat)
            InstallMount(captain, ship, hull->deckEntry, hull->deckSeat);

        for (uint8 i = 0; i < Rank(d, tier->tier, Cannons) && i < std::size(hull->cannonSeats); ++i)
            if (hull->cannonSeats[i] != NoSeat)
                InstallMount(captain, ship, FirstCannonEntry + i, hull->cannonSeats[i]);

        if (d->pvp)
            ship->AddAura(SPELL_COLORS, ship);
        Grant(captain, ACH_SEA_LEGS);
        SetStatBit(captain, STAT_HULLS, HullStatBit(*hull));
    }

    void OnShipDespawning(Player* captain, Creature* ship)
    {
        Hull const* hull = FindHull(ship->GetEntry());

        if (hull && ship->IsAlive())
        {
            HullState& state = Data(captain)->hulls[hull->tier];
            state.damage = ship->GetMaxHealth() - ship->GetHealth();
            SaveHullState(captain, hull->tier);
        }

        if (Vehicle* kit = ship->GetVehicleKit())
            kit->DropWalkers();

        RemoveMounts(ship);

        std::lock_guard<std::mutex> guard(HitLock);
        LastHit.erase(ship->GetGUID());
    }

    void OnShipCrossed(Player* captain, uint32 toMap)
    {
        if (!FindHull(SeamlessDrivenShip(captain) ? SeamlessDrivenShip(captain)->GetEntry() : 0))
            return;

        AddStat(captain, STAT_CROSSINGS);

        if (IsSeaMap(toMap))
            SetStatBit(captain, STAT_SEAS, toMap - FirstSea);
    }
}

namespace
{
    // ---------------------------------------------------------------------------------------------- gossip helpers
    bool OpenHold(Player* player);
    void UiState(Player* player, char const* open); // ship windows: state lines, then "open\t<window>" when set

    void ShowUpgrades(Player* player, Creature* creature, uint8 tierId);
}

// Sells individual hulls (account-wide) and upgrades, sets which hull the whistle calls, repairs hulls, sells timber, sets
// the captain's colours and hands out the whistle.
class npc_seamless_shipwright : public CreatureScript
{
public:
    npc_seamless_shipwright() : CreatureScript("npc_seamless_shipwright") { }

    enum Actions : uint32
    {
        ACTION_CHOOSE_HULL = 1000,  // + index into Hulls
        ACTION_BUY_HULL    = 2000,  // + index into Hulls
        ACTION_LIST_HULLS  = 2100,  // + tier
        ACTION_WHISTLE     = 3000,
        ACTION_REPAIR      = 3001,
        ACTION_TIMBER      = 3002,
        ACTION_PVP         = 3003,
        ACTION_MAIN        = 3004,
        ACTION_HEARTH      = 3005,
        ACTION_UPGRADES    = 4000,  // + tier: that tier's upgrade menu
        ACTION_BUY_UPGRADE = 5000   // + tier * 10 + track
    };

    bool OnGossipHello(Player* player, Creature* creature) override
    {
        ClearGossipMenuFor(player);
        ShipData* d = Data(player);
        Hull const* chosen = FindHull(d->chosen);
        for (HullTier const& tier : HullTiers)
        {
            AddGossipItemFor(player, GOSSIP_ICON_VENDOR, Acore::StringFormat("Browse {} hulls", tier.name),
                GOSSIP_SENDER_MAIN, ACTION_LIST_HULLS + tier.tier);
            if (d->tiers.count(tier.tier))
                AddGossipItemFor(player, GOSSIP_ICON_TRAINER, Acore::StringFormat("{} upgrades", tier.name),
                    GOSSIP_SENDER_MAIN, ACTION_UPGRADES + tier.tier);
        }

        if (chosen)
            if (uint32 cost = RepairCost(player))
                AddGossipItemFor(player, GOSSIP_ICON_MONEY_BAG, Acore::StringFormat("Repair your {}", chosen->name),
                    GOSSIP_SENDER_MAIN, ACTION_REPAIR, "Repair your ship?", cost, false);

        AddGossipItemFor(player, GOSSIP_ICON_VENDOR, Acore::StringFormat("Buy 5 Salvaged Timber ({}g)",
            5 * TimberPrice / GOLD), GOSSIP_SENDER_MAIN, ACTION_TIMBER, "", 5 * TimberPrice, false);
        AddGossipItemFor(player, GOSSIP_ICON_BATTLE, d->pvp ? "Strike your colours (close your ship to combat)"
            : "Fly your colours (open your ship to ship combat)", GOSSIP_SENDER_MAIN, ACTION_PVP,
            d->pvp ? "" : "Other players whose colours fly may fire on your ship, sink it and salvage unbound cargo "
            "from its hold. Fly your colours?", 0, false);

        if (!player->HasItemCount(WhistleItem, 1, true))
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "I need a Ship's Whistle.", GOSSIP_SENDER_MAIN, ACTION_WHISTLE);

        if (!player->HasItemCount(HearthItem, 1, true))
            AddGossipItemFor(player, GOSSIP_ICON_VENDOR, "Buy a Ship Hearth (10g)", GOSSIP_SENDER_MAIN, ACTION_HEARTH);
        SendGossipMenuFor(player, ShipwrightText, creature->GetGUID());
        UiState(player, "shipwright");
        return true;
    }

    bool OnGossipSelect(Player* player, Creature* creature, uint32 /*sender*/, uint32 action) override
    {
        if (action > ACTION_LIST_HULLS && action < ACTION_WHISTLE)
        {
            HullTier const* tier = FindTier(action - ACTION_LIST_HULLS);
            if (!tier)
                return false;

            ClearGossipMenuFor(player);
            ShipData* d = Data(player);
            for (uint32 i = 0; i < std::size(Hulls); ++i)
            {
                Hull const& h = Hulls[i];
                if (h.tier != tier->tier)
                    continue;
                if (d->ownedHulls.count(h.entry))
                    AddGossipItemFor(player, GOSSIP_ICON_TAXI, Acore::StringFormat("Sail the {}{}", h.name,
                        h.entry == d->chosen ? " (current)" : ""), GOSSIP_SENDER_MAIN, ACTION_CHOOSE_HULL + i);
                else
                    AddGossipItemFor(player, GOSSIP_ICON_VENDOR, Acore::StringFormat("{} (level {}): {}", h.name,
                        tier->level, tier->cost ? CostText({tier->cost, tier->timber, tier->doubloons}) : "Free"),
                        GOSSIP_SENDER_MAIN, ACTION_BUY_HULL + i,
                        Acore::StringFormat("Unlock the {} for your account?", h.name), tier->cost, false);
            }
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back", GOSSIP_SENDER_MAIN, ACTION_MAIN);
            SendGossipMenuFor(player, ShipwrightText, creature->GetGUID());
            return true;
        }

        if (action >= ACTION_BUY_UPGRADE)
        {
            BuyUpgrade(player, uint8((action - ACTION_BUY_UPGRADE) / 10), uint8((action - ACTION_BUY_UPGRADE) % 10));
            ShowUpgrades(player, creature, uint8((action - ACTION_BUY_UPGRADE) / 10));
            return true;
        }

        if (action >= ACTION_UPGRADES)
        {
            ShowUpgrades(player, creature, uint8(action - ACTION_UPGRADES));
            return true;
        }

        if (action == ACTION_WHISTLE)
            GiveWhistle(player);
        else if (action == ACTION_HEARTH)
            BuyHearth(player);
        else if (action == ACTION_REPAIR)
            Repair(player);
        else if (action == ACTION_TIMBER)
        {
            if (player->HasEnoughMoney(5 * TimberPrice))
            {
                player->ModifyMoney(-int32(5 * TimberPrice));
                GiveItems(player, TimberItem, 5, "Salvaged Timber");
            }
        }
        else if (action == ACTION_PVP)
            SetPvp(player, !Data(player)->pvp);
        else if (action >= ACTION_BUY_HULL && action - ACTION_BUY_HULL < std::size(Hulls))
            BuyHull(player, Hulls[action - ACTION_BUY_HULL].entry);
        else if (action >= ACTION_CHOOSE_HULL && action - ACTION_CHOOSE_HULL < std::size(Hulls))
            Choose(player, Hulls[action - ACTION_CHOOSE_HULL]);

        return OnGossipHello(player, creature);
    }

    static uint32 RepairCost(Player* player)
    {
        ShipData* d = Data(player);
        Hull const* hull = FindHull(d->chosen);

        if (!hull)
            return 0;

        HullState const& s = d->hulls[hull->tier];
        uint32 damage = s.damage;

        // A summoned ship's live damage counts, not what was saved when it was called.
        if (Creature* ship = SeamlessOwnShip(player))
            if (FindHull(ship->GetEntry()) == hull && ship->IsAlive())
                damage = ship->GetMaxHealth() - ship->GetHealth();

        bool sunk = s.sunkUntil > GameTime::GetGameTime().count();
        return damage || sunk ? std::max<uint32>(damage * hull->tier * 2, 1 * SILVER) : 0;
    }

    // Also called by the ship windows (UiCommand).
    static void BuyHearth(Player* player)
    {
        ChatHandler chat(player->GetSession());
        if (player->HasItemCount(HearthItem, 1, true))
            chat.SendNotification("You already own a Ship Hearth.");
        else if (!player->HasEnoughMoney(HearthPrice))
            chat.SendNotification("A Ship Hearth costs 10 gold.");
        else if (!player->AddItem(HearthItem, 1))
            chat.SendNotification("Make room in your bags for the Ship Hearth.");
        else
            player->ModifyMoney(-int32(HearthPrice));
    }

    static void GiveWhistle(Player* player)
    {
        if (!player->HasItemCount(WhistleItem, 1, true) && !player->AddItem(WhistleItem, 1))
            ChatHandler(player->GetSession()).SendNotification("Make room in your bags for the whistle.");
    }

    static void Repair(Player* player)
    {
        ShipData* d = Data(player);
        Hull const* hull = FindHull(d->chosen);
        uint32 cost = RepairCost(player);

        if (!hull || !cost)
            return;

        if (!player->HasEnoughMoney(cost))
        {
            ChatHandler(player->GetSession()).SendNotification("You don't have enough gold.");
            return;
        }

        player->ModifyMoney(-int32(cost));
        d->hulls[hull->tier] = {};
        SaveHullState(player, hull->tier);

        if (Creature* ship = SeamlessOwnShip(player))
            if (FindHull(ship->GetEntry()) == hull && ship->IsAlive())
                ship->SetHealth(ship->GetMaxHealth());

        ChatHandler(player->GetSession()).PSendSysMessage("Your {} is repaired.", hull->name);
    }

    static void Choose(Player* player, Hull const& hull)
    {
        ShipData* d = Data(player);

        if (!d->ownedHulls.count(hull.entry))
            return;

        d->chosen = hull.entry;
        CharacterDatabase.Execute("REPLACE INTO `seamless_ship` (`guid`, `hull`) VALUES ({}, {})",
            player->GetGUID().GetCounter(), hull.entry);

        if (SeamlessOwnShip(player))
            ChatHandler(player->GetSession()).PSendSysMessage("The {} comes the next time you whistle.", hull.name);
    }

    static void BuyHull(Player* player, uint32 entry)
    {
        Hull const* hull = FindHull(entry);
        HullTier const* tier = hull ? FindTier(hull->tier) : nullptr;
        ShipData* d = Data(player);

        if (!tier || !d->loaded || d->ownedHulls.count(entry))
            return;

        if (player->GetLevel() < tier->level)
        {
            ChatHandler(player->GetSession()).SendNotification(Acore::StringFormat("You must be level {} to buy a {}.",
                tier->level, hull->name));
            return;
        }

        if (!PayCost(player, { tier->cost, tier->timber, tier->doubloons }))
            return;

        d->ownedHulls.insert(entry);
        d->tiers.insert(tier->tier);
        CharacterDatabase.DirectExecute("INSERT IGNORE INTO seamless_ship_hull_unlock (account, hull) VALUES ({}, {})",
            player->GetSession()->GetAccountId(), entry);
        LOG_INFO("module.seamless", "{} bought hull {} for {} copper", player->GetName(), entry, tier->cost);
        Choose(player, *hull);
        GiveWhistle(player);
        CheckAchievements(player);
    }

    static void BuyUpgrade(Player* player, uint8 tierId, uint8 track)
    {
        HullTier const* tier = FindTier(tierId);
        ShipData* d = Data(player);

        if (!tier || track >= TrackCount || !d->tiers.count(tierId))
            return;

        uint8 rank = Rank(d, tierId, track);

        if (rank >= MaxRank(*tier, track) || !PayCost(player, UpgradeCost(*tier, rank + 1)))
            return;

        d->upgrades[tierId][track] = rank + 1;
        CharacterDatabase.Execute("REPLACE INTO `seamless_ship_upgrade` (`account`, `tier`, `track`, `rank`) VALUES "
            "({}, {}, {}, {})", player->GetSession()->GetAccountId(), tierId, track, rank + 1);
        ChatHandler(player->GetSession()).PSendSysMessage("{} rank {} fitted to your {} hulls. It takes effect the "
            "next time you call your ship.", Tracks[track].name, rank + 1, tier->name);
        CheckAchievements(player);
    }
};

namespace
{
    void ShowUpgrades(Player* player, Creature* creature, uint8 tierId)
    {
        ClearGossipMenuFor(player);
        HullTier const* tier = FindTier(tierId);
        ShipData* d = Data(player);

        if (!tier || !d->tiers.count(tierId))
        {
            CloseGossipMenuFor(player);
            return;
        }

        for (uint8 track = 0; track < TrackCount; ++track)
        {
            uint8 rank = Rank(d, tierId, track);
            uint8 max = MaxRank(*tier, track);

            if (!max)
                continue;

            if (rank >= max)
            {
                AddGossipItemFor(player, GOSSIP_ICON_CHAT, Acore::StringFormat("{} {}/{} (complete)",
                    Tracks[track].name, rank, max), GOSSIP_SENDER_MAIN, npc_seamless_shipwright::ACTION_UPGRADES + tierId);
                continue;
            }

            Cost cost = UpgradeCost(*tier, rank + 1);
            AddGossipItemFor(player, GOSSIP_ICON_TRAINER, Acore::StringFormat("{} {}/{} ({}): {}", Tracks[track].name,
                rank, max, Tracks[track].effect, CostText(cost)), GOSSIP_SENDER_MAIN,
                npc_seamless_shipwright::ACTION_BUY_UPGRADE + tierId * 10 + track,
                Acore::StringFormat("Fit {} rank {} to your {} hulls?", Tracks[track].name, rank + 1, tier->name),
                cost.money, false);
        }

        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back", GOSSIP_SENDER_MAIN, npc_seamless_shipwright::ACTION_MAIN);
        SendGossipMenuFor(player, UpgradeText, creature->GetGUID());
    }

    // The Ship's Hold menu: a player-sourced gossip (menu HoldText), opened from the captain's action bar.
    enum HoldActions : uint32
    {
        HOLD_MAIN      = 1,
        HOLD_WITHDRAW  = 2,
        HOLD_PATCH     = 3,
        HOLD_SALVAGE   = 4,
        HOLD_PVP       = 5,
        HOLD_DEPOSIT   = 100,        // + page
        HOLD_STOW      = 0x10000,    // | bag << 8 | slot
        HOLD_TAKE      = 0x80000000  // | item guid
    };

    void ShowHold(Player* player)
    {
        ClearGossipMenuFor(player);
        ShipData* d = Data(player);
        size_t used = HoldContents(player).size();
        Creature* ship = SeamlessOwnShip(player);

        AddGossipItemFor(player, GOSSIP_ICON_VENDOR, Acore::StringFormat("Stow cargo ({}/{} slots)", used,
            HoldSize(player)), GOSSIP_SENDER_MAIN, HOLD_DEPOSIT);
        AddGossipItemFor(player, GOSSIP_ICON_VENDOR, "Unload cargo", GOSSIP_SENDER_MAIN, HOLD_WITHDRAW);

        if (ship && ship->IsAlive() && ship->GetHealth() < ship->GetMaxHealth())
            AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, Acore::StringFormat("Patch the hull with Salvaged Timber "
                "({}/{})", ship->GetHealth(), ship->GetMaxHealth()), GOSSIP_SENDER_MAIN, HOLD_PATCH);

        AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, "Salvage nearby wreckage", GOSSIP_SENDER_MAIN, HOLD_SALVAGE);
        AddGossipItemFor(player, GOSSIP_ICON_BATTLE, d->pvp ? "Strike your colours (close your ship to combat)"
            : "Fly your colours (open your ship to ship combat)", GOSSIP_SENDER_MAIN, HOLD_PVP, d->pvp ? ""
            : "Other players whose colours fly may fire on your ship, sink it and salvage unbound cargo from its hold. "
              "Fly your colours?", 0, false);

        player->PlayerTalkClass->GetGossipMenu().SetMenuId(HoldText);
        SendGossipMenuFor(player, HoldText, player->GetGUID());
    }

    void ShowDeposit(Player* player, uint32 page)
    {
        ClearGossipMenuFor(player);
        std::vector<std::pair<uint32, Item*>> items; // (action, item)

        auto consider = [&](uint8 bag, uint8 slot)
        {
            if (Item* item = player->GetItemByPos(bag, slot))
                if (CanStow(item))
                    items.emplace_back(HOLD_STOW | (uint32(bag) << 8) | slot, item);
        };

        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
            consider(INVENTORY_SLOT_BAG_0, slot);

        for (uint8 bag = INVENTORY_SLOT_BAG_START; bag < INVENTORY_SLOT_BAG_END; ++bag)
            if (Bag* b = player->GetBagByPos(bag))
                for (uint32 slot = 0; slot < b->GetBagSize(); ++slot)
                    consider(bag, uint8(slot));

        for (size_t i = page * HoldPageSize; i < items.size() && i < (page + 1) * HoldPageSize; ++i)
            AddGossipItemFor(player, GOSSIP_ICON_VENDOR, ItemText(items[i].second->GetEntry(),
                items[i].second->GetCount()), GOSSIP_SENDER_MAIN, items[i].first);

        if ((page + 1) * HoldPageSize < items.size())
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "More...", GOSSIP_SENDER_MAIN, HOLD_DEPOSIT + page + 1);

        if (items.empty())
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Nothing in your bags can be stowed.", GOSSIP_SENDER_MAIN,
                HOLD_MAIN);

        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back", GOSSIP_SENDER_MAIN, HOLD_MAIN);
        Data(player)->holdPage = page;
        player->PlayerTalkClass->GetGossipMenu().SetMenuId(HoldText);
        SendGossipMenuFor(player, HoldText, player->GetGUID());
    }

    void ShowWithdraw(Player* player)
    {
        ClearGossipMenuFor(player);
        std::vector<HoldItem> items = HoldContents(player);

        for (size_t i = 0; i < items.size() && i < 30; ++i)
            AddGossipItemFor(player, GOSSIP_ICON_VENDOR, ItemText(items[i].entry, items[i].count), GOSSIP_SENDER_MAIN,
                HOLD_TAKE | items[i].guid);

        if (items.empty())
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "The hold is empty.", GOSSIP_SENDER_MAIN, HOLD_MAIN);

        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Back", GOSSIP_SENDER_MAIN, HOLD_MAIN);
        player->PlayerTalkClass->GetGossipMenu().SetMenuId(HoldText);
        SendGossipMenuFor(player, HoldText, player->GetGUID());
    }

    void Patch(Player* player)
    {
        Creature* ship = SeamlessOwnShip(player);
        ChatHandler chat(player->GetSession());

        if (!ship || !ship->IsAlive() || ship->GetHealth() >= ship->GetMaxHealth())
            return;

        if (RecentlyHit(ship))
        {
            chat.SendNotification("Not under fire: wait until the guns fall silent.");
            return;
        }

        if (!player->HasItemCount(TimberItem, 1))
        {
            chat.SendNotification("You need Salvaged Timber to patch the hull.");
            return;
        }

        player->DestroyItemCount(TimberItem, 1, true);
        ship->SetHealth(std::min<uint32>(ship->GetMaxHealth(),
            ship->GetHealth() + uint32(ship->GetMaxHealth() * PatchFraction)));
        AddStat(player, STAT_PATCHES);
    }

    bool OpenHold(Player* player)
    {
        if (!SeamlessDrivenShip(player) || !FindHull(SeamlessDrivenShip(player)->GetEntry()))
            return false;

        ShowHold(player);
        UiState(player, "ship");
        return true;
    }
}

// Summons the chosen hull beside the player in deep enough water (swimming, or on a dock above it), or sends the
// current ship away. Returning true keeps the item's carrier spell from being cast.
// Use the native spell pipeline so movement/damage interrupts, cast bar and
// completion all share the same timer. No return request exists before impact.
class spell_seamless_ship_hearth : public SpellScript
{
    PrepareSpellScript(spell_seamless_ship_hearth);

    SpellCastResult CheckReturn()
    {
        Player* player = GetCaster()->ToPlayer();
        if (!player || !GetCastItem() || GetCastItem()->GetEntry() != HearthItem)
            return SPELL_FAILED_BAD_TARGETS;

        if (!SeamlessDeployedHull(player))
        {
            ChatHandler(player->GetSession()).SendNotification("Summon your ship before using the Ship Hearth.");
            return SPELL_FAILED_DONT_REPORT;
        }

        return SPELL_CAST_OK;
    }

    void ReturnToDeck(SpellEffIndex /*effIndex*/)
    {
        if (Player* player = GetCaster()->ToPlayer())
            SeamlessHearth(player);
    }

    void Register() override
    {
        OnCheckCast += SpellCheckCastFn(spell_seamless_ship_hearth::CheckReturn);
        OnEffectHitTarget += SpellEffectFn(spell_seamless_ship_hearth::ReturnToDeck, EFFECT_0, SPELL_EFFECT_DUMMY);
    }
};

class item_seamless_ship_whistle : public ItemScript
{
public:
    item_seamless_ship_whistle() : ItemScript("item_seamless_ship_whistle") { }

    bool OnUse(Player* player, Item* /*item*/, SpellCastTargets const& /*targets*/) override
    {
        ChatHandler chat(player->GetSession());

        if (Creature* ship = SeamlessOwnShip(player))
        {
            if (RecentlyHit(ship))
            {
                chat.SendNotification("Not under fire: your crew won't abandon the fight.");
                return true;
            }

            if (HullOf(player->GetVehicleBase()) == ship)
                player->ExitVehicle();
            SeamlessDespawnShip(player);
            return true;
        }

        ShipData* d = Data(player);
        if (SeamlessPackRemote(player))
            return true;

        Hull const* hull = FindHull(d->chosen);

        if (!hull || !d->ownedHulls.count(hull->entry))
        {
            chat.SendNotification("Visit a Shipwright to choose a ship first.");
            return true;
        }

        uint32 now = GameTime::GetGameTime().count();
        HullState& state = d->hulls[hull->tier];

        if (state.sunkUntil > now)
        {
            chat.SendNotification(Acore::StringFormat("Your {} lies on the sea floor for {} more minutes. A Shipwright "
                "can raise it now.", hull->name, (state.sunkUntil - now + MINUTE - 1) / MINUTE));
            return true;
        }

        if (!player->IsAlive() || player->IsInCombat() || player->GetVehicle() || player->GetTransport()
            || player->IsInFlight() || player->GetMap()->Instanceable())
        {
            chat.SendNotification("You can't call your ship right now.");
            return true;
        }

        auto liquidAt = [player](float z)
        {
            return player->GetMap()->GetLiquidData(player->GetPhaseMask(), player->GetPositionX(),
                player->GetPositionY(), z, player->GetCollisionHeight(), MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN);
        };

        // A dock's deck counts as the ground above the water (no liquid); look again from just under the deck, where
        // the ground is the sea floor.
        LiquidData liquid = liquidAt(player->GetPositionZ());

        if (liquid.Status == LIQUID_MAP_NO_WATER)
            liquid = liquidAt(player->GetPositionZ() - 1.0f);

        // At a sea transfer the captain can still be at the tall hull's deck
        // height. Probe the actual sea surface, retaining the full draft check.
        bool ocean = IsSeaMap(player->GetMapId()) || player->GetMapId() == 1463;
        if (ocean && liquid.Status == LIQUID_MAP_NO_WATER)
            liquid = liquidAt(0.0f);

        float maxHeight = ocean && (liquid.Flags & MAP_LIQUID_TYPE_OCEAN) ? 30.0f : MaxDockHeight;
        if (liquid.Status == LIQUID_MAP_NO_WATER || liquid.Level - liquid.DepthLevel < hull->draft
            || player->GetPositionZ() - liquid.Level > maxHeight)
        {
            chat.SendNotification(Acore::StringFormat("Your {} needs deeper water. Swim out or stand on a dock.",
                hull->name));
            return true;
        }

        Position pos(player->GetPositionX(), player->GetPositionY(), liquid.Level, player->GetOrientation());

        if (!SeamlessSpawnShip(player, pos, hull->entry))
            chat.SendNotification("Your ship could not come.");

        return true;
    }
};

// -------------------------------------------------------------------------------------------------- ship windows
// The EsteriaShips addon (wowdecomp Addons/EsteriaShips): the Shipwright window and the Ship window. Client ->
// server: addon whisper "ESHIP\t<command>\t<args...>"; server -> client: "ESHIPS\t<line>" (state lines between
// "begin" and "end", "radar" lines, "open\t<window>"). The gossip menus stay as the fallback: an "open" line makes the
// addon close them and show its window.
namespace
{
    constexpr char const* UiIn = "ESHIP\t";
    constexpr size_t UiInLen = 6;
    constexpr char const* UiOut = "ESHIPS\t";
    constexpr uint32 ShipwrightEntry = 9610100;
    constexpr float ShipwrightRange = 12.0f;
    constexpr float HoldRange = 40.0f;      // the hold opens from aboard or beside your own ship
    constexpr float RadarRange = 250.0f;    // about the outdoor minimap at its widest zoom
    constexpr uint32 RadarMs = IN_MILLISECONDS; // pins jump ~25 yd between updates at full sail
    constexpr size_t RadarMax = 20;
    constexpr size_t HoldLinesMax = 60;

    void UiSend(Player* player, std::string const& line)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, UiOut + line);
        player->SendDirectMessage(&data);
    }

#include "Shipyard.inc"

    bool NearShipwright(Player* player)
    {
        return player->FindNearestCreature(ShipwrightEntry, ShipwrightRange) != nullptr;
    }

    // Your own ship, if you are aboard it (any seat, any mount on it) or within HoldRange of it.
    Creature* ReachableShip(Player* player)
    {
        Creature* ship = SeamlessOwnShip(player);

        if (!ship || !ship->IsAlive() || !FindHull(ship->GetEntry()))
            return nullptr;

        if (player->GetTransGUID() == ship->GetGUID())
            return ship;

        for (Unit* base = player->GetVehicleBase(); base; base = base->GetVehicleBase())
            if (base == ship)
                return ship;

        return player->GetMapId() == ship->GetMapId() && player->IsWithinDist(ship, HoldRange) ? ship : nullptr;
    }

    void SeatCounts(Unit* vehicle, uint32& seats, uint32& cannons)
    {
        Vehicle* kit = vehicle->GetVehicleKit();

        if (!kit)
            return;

        for (auto const& [seatId, seat] : kit->Seats)
        {
            Unit* p = kit->GetPassenger(seatId);

            if (p && p->GetEntry() >= FirstCannonEntry && p->GetEntry() < FirstDeckEntry)
                ++cannons;
            else if (p && p->GetEntry() >= FirstDeckEntry && IsMountEntry(p->GetEntry()))
                SeatCounts(p, seats, cannons);
            else
                ++seats;
        }
    }

    void UiState(Player* player, char const* open)
    {
        ShipData* d = Data(player);

        if (!d->loaded)
            return;

        Creature* ship = SeamlessOwnShip(player);
        Hull const* shipHull = ship ? FindHull(ship->GetEntry()) : nullptr;
        uint32 now = GameTime::GetGameTime().count();

        UiSend(player, "begin");
        uint32 deployed = SeamlessDeployedHull(player);
        UiSend(player, Acore::StringFormat("vessel\t{}\t{}", d->names[deployed ? deployed : d->chosen].first,
            deployed));
        UiSend(player, Acore::StringFormat("me\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", d->chosen, d->pvp ? 1 : 0,
            player->GetLevel(), player->GetItemCount(TimberItem), player->GetItemCount(DoubloonItem),
            NearShipwright(player) ? 1 : 0, player->HasItemCount(WhistleItem, 1, true) ? 1 : 0,
            player->HasItemCount(HearthItem, 1, true) ? 1 : 0));

        for (uint8 t = 0; t < TrackCount; ++t)
            UiSend(player, Acore::StringFormat("track\t{}\t{}\t{}", t, Tracks[t].name, Tracks[t].effect));

        for (HullTier const& tier : HullTiers)
        {
            HullState const& s = d->hulls[tier.tier];
            uint32 maxHealth = MaxHealthFor(player, tier);
            uint32 damage = s.damage;

            if (ship && shipHull && shipHull->tier == tier.tier && ship->IsAlive())
                damage = ship->GetMaxHealth() - ship->GetHealth();

            UiSend(player, Acore::StringFormat("tier\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", tier.tier,
                tier.name, tier.level, tier.cost, tier.timber, tier.doubloons, maxHealth, tier.hold, tier.cannons,
                uint32(tier.bowDamage), d->tiers.count(tier.tier) ? 1 : 0, std::min(damage, maxHealth),
                s.sunkUntil > now ? s.sunkUntil - now : 0, tier.hold + 4u * Rank(d, tier.tier, Cargo)));

            if (!d->tiers.count(tier.tier))
                continue;

            for (uint8 t = 0; t < TrackCount; ++t)
            {
                uint8 rank = Rank(d, tier.tier, t);
                uint8 max = MaxRank(tier, t);
                Cost next = rank < max ? UpgradeCost(tier, rank + 1) : Cost{ 0, 0, 0 };
                UiSend(player, Acore::StringFormat("up\t{}\t{}\t{}\t{}\t{}\t{}\t{}", tier.tier, t, rank, max,
                    next.money, next.timber, next.doubloons));
            }
        }

        for (uint32 i = 0; i < std::size(Hulls); ++i)
            UiSend(player, Acore::StringFormat("hull\t{}\t{}\t{}\t{}\t{}\t{}\t{}", i, Hulls[i].entry, Hulls[i].tier,
                Hulls[i].name, Hulls[i].shipClass, d->ownedHulls.count(Hulls[i].entry) ? 1 : 0,
                HasShipyard(Hulls[i].entry) ? 1 : 0));

        UiSend(player, Acore::StringFormat("repair\t{}", npc_seamless_shipwright::RepairCost(player)));

        if (ship && shipHull)
        {
            uint32 seats = 0, cannons = 0;
            SeatCounts(ship, seats, cannons);
            std::vector<Player*> aboard;
            PlayersAboard(ship, aboard);
            UiSend(player, Acore::StringFormat("ship\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", ship->GetEntry(),
                ship->IsAlive() ? ship->GetHealth() : 0, ship->GetMaxHealth(), uint32(aboard.size()), seats, cannons,
                RecentlyHit(ship) ? 1 : 0, ReachableShip(player) ? 1 : 0, SeamlessAutopilot(player) ? 1 : 0,
                ship->GetCharmerGUID() == player->GetGUID() ? 1 : 0));
        }

        std::vector<HoldItem> items = HoldContents(player);
        UiSend(player, Acore::StringFormat("hold\t{}\t{}", uint32(items.size()), HoldSize(player)));

        for (size_t i = 0; i < items.size() && i < HoldLinesMax; ++i)
            UiSend(player, Acore::StringFormat("item\t{}\t{}\t{}", items[i].guid, items[i].entry, items[i].count));

        std::string stats = "stats";

        for (uint64 v : d->stats)
            stats += Acore::StringFormat("\t{}", v);

        UiSend(player, stats);
        UiSend(player, "end");
        UiSend(player, Acore::StringFormat("sail\t{}", d->radarOn ? 1 : 0)); // after a /reload, for the Ship button

        if (open)
            UiSend(player, Acore::StringFormat("open\t{}", open));
    }

    // Nearby pirates, wrecks and other captains' ships, relative to the player (world yards: dx north, dy west), for
    // the addon's minimap pins. Sent while the player is aboard a ship or near their own.
    void UiRadar(Player* player)
    {
        ShipData* d = Data(player);
        if (d->beacon && !SeamlessDeployedHull(player))
        {
            UiSend(player, "beacon");
            d->beacon = false;
        }
        Unit* base = player->GetVehicleBase();
        Creature* salvageShip = SalvageShip(player);
        bool sailing = salvageShip != nullptr;

        if (!sailing)
        {
            if (d->radarOn)
            {
                UiSend(player, "radar\t");
                UiSend(player, "sail\t0");
            }

            d->radarOn = false;
            return;
        }

        Creature* own = ReachableShip(player);
        bool ready = false;
        if (salvageShip)
        {
            std::list<Creature*> wrecks;
            NearbySalvage(salvageShip, wrecks, own == salvageShip);
            uint32 now = GameTime::GetGameTime().count();
            std::lock_guard<std::mutex> guard(WreckLock);
            for (Creature* wreck : wrecks)
            {
                if (IsNode(wreck->GetEntry()) && wreck->IsAlive())
                {
                    ready = true;
                    break;
                }

                auto it = Wrecks.find({wreck->GetMapId(), wreck->GetGUID()});
                if (it != Wrecks.end() && it->second.Available(player->GetGUID(), now, own == salvageShip))
                {
                    ready = true;
                    break;
                }
            }
        }

        UiSend(player, Acore::StringFormat("sail\t1\t{}\t{}\t{}\t{}\t{}", ready ? 1 : 0, own ? 1 : 0,
            SeamlessAutopilot(player) ? 1 : 0, own && own->GetCharmerGUID() == player->GetGUID() ? 1 : 0,
            own && HasShipyard(own->GetEntry()) ? 1 : 0));
        d->radarOn = true;
        std::list<Unit*> around;
        Acore::AnyUnitInObjectRangeCheck check(player, RadarRange);
        Acore::UnitListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(player, around, check);
        Cell::VisitObjects(player, searcher, RadarRange);
        std::vector<std::pair<float, std::string>> pins;

        for (Unit* u : around)
        {
            Creature* c = u->ToCreature();

            if (!c || !c->IsAlive() || c == own || c == base)
                continue;

            char kind = 0;

            if (IsPirateEntry(c->GetEntry()))
                kind = 'p';
            else if (IsPatrol(c->GetEntry()))
                kind = c->GetEntry() == AlliancePatrol ? 'a' : 'h';
            else if (IsNode(c->GetEntry()))
                kind = c->GetEntry() == Driftwood ? 'd' : c->GetEntry() == FloatingCargo ? 'c' : 'b';
            else if (c->GetEntry() == WreckEntry)
                kind = 'w';
            else if (FindHull(c->GetEntry()))
                if (Player* captain = CaptainOf(c))
                    kind = captain->IsInSameRaidWith(player) ? 'f'
                        : (Data(captain)->pvp && d->pvp ? 'e' : 's');

            if (!kind)
                continue;

            pins.emplace_back(player->GetExactDist2dSq(c), Acore::StringFormat("{},{},{}", kind,
                int32(c->GetPositionX() - player->GetPositionX()), int32(c->GetPositionY() - player->GetPositionY())));
        }

        std::sort(pins.begin(), pins.end());
        std::string line = "radar\t";

        for (size_t i = 0; i < pins.size() && i < RadarMax; ++i)
            line += (i ? ";" : "") + pins[i].second;

        UiSend(player, line);
    }

    // Client bag/slot (bag 0 = backpack, slots from 1) to the server's position.
    bool ServerSlot(int32 bag, int32 slot, uint8& outBag, uint8& outSlot)
    {
        if (bag == 0 && slot >= 1 && slot <= INVENTORY_SLOT_ITEM_END - INVENTORY_SLOT_ITEM_START)
        {
            outBag = INVENTORY_SLOT_BAG_0;
            outSlot = uint8(INVENTORY_SLOT_ITEM_START + slot - 1);
            return true;
        }

        if (bag >= 1 && bag <= INVENTORY_SLOT_BAG_END - INVENTORY_SLOT_BAG_START && slot >= 1 && slot <= MAX_BAG_SIZE)
        {
            outBag = uint8(INVENTORY_SLOT_BAG_START + bag - 1);
            outSlot = uint8(slot - 1);
            return true;
        }

        return false;
    }

    // The stowable items in the player's Esteria digital inventory, for the Cargo tab ("dbegin", "ditem"..., "dend").
    constexpr size_t DigitalLinesMax = 200;

    void UiDigital(Player* player)
    {
        UiSend(player, "dbegin");
        size_t n = 0;

        for (Item* item : player->GetDigitalInventory().Items())
            if (CanStow(item) && n++ < DigitalLinesMax)
                UiSend(player, Acore::StringFormat("ditem\t{}\t{}\t{}", item->GetGUID().GetCounter(), item->GetEntry(),
                    item->GetCount()));

        UiSend(player, "dend");
    }

    // A swimmer boards as a walker without ever borrowing the helm or a crew seat.
    bool BoardFromWater(Player* player, Creature* ship)
    {
        if (!ship || !FindHull(ship->GetEntry()) || !ship->IsSummon() || !ship->IsAlive() ||
            !ship->GetVehicleKit() || !ship->GetVehicleKit()->HasDeck() || !player->HaveAtClient(ship) ||
            !player->IsAlive() || player->IsBeingTeleported() || player->GetTransGUID() || player->GetVehicle() ||
            player->IsInFlight() || !player->IsInWater() || !player->InSamePhase(ship) ||
            player->GetExactDist(ship) > HoldRange || player->HasUnitState(UNIT_STATE_ROOT | UNIT_STATE_STUNNED))
            return false;

        ObjectGuid owner = ship->ToTempSummon()->GetSummonerGUID();
        if (owner != player->GetGUID() && (!player->GetGroup() || !player->GetGroup()->IsMember(owner)))
            return false;

        ShipData* d = Data(player);
        if (d->boardMs)
            return false;

        Vehicle* deck = ship->GetVehicleKit();
        Position destination = deck->BeginDeckExit(player);
        player->RemoveUnitMovementFlag(MOVEMENTFLAG_SWIMMING | MOVEMENTFLAG_FALLING);
        player->SetFallInformation(GameTime::GetGameTime().count(), destination.GetPositionZ());
        Movement::MoveSplineInit init(player);
        init.MoveTo(destination.GetPositionX(), destination.GetPositionY(), destination.GetPositionZ(), false);
        init.SetFacing(deck->DeckExitFacing());
        init.SetVelocity(30.0f);
        init.SetTransportExit();
        if (!init.Launch())
        {
            deck->RemoveWalker(player);
            return false;
        }

        d->boardMs = 2000;
        return true;
    }

    void UiCommand(Player* player, std::vector<std::string_view> const& args)
    {
        ChatHandler chat(player->GetSession());
        std::string_view cmd = args[0];
        if (cmd == "wreck" && args.size() == 3)
        {
            auto token = Acore::StringTo<uint32>(args[1]);
            auto slot = Acore::StringTo<uint32>(args[2]);
            if (token && slot)
                LootSalvage(player, *token, *slot);
            return;
        }
        if (cmd == "board" && args.size() == 3)
        {
            uint64 hi = Acore::StringTo<uint32>(args[1]).value_or(0);
            ObjectGuid id((hi << 32) | Acore::StringTo<uint32>(args[2]).value_or(0));
            if (!id.IsCreatureOrVehicle() || !FindHull(id.GetEntry()) ||
                !BoardFromWater(player, ObjectAccessor::GetCreature(*player, id)))
                chat.SendNotification("Swim within 40 yards of your ship or a group member's ship.");
            return;
        }
        if (cmd == "yard")
        {
            YardCommand(player, args);
            return;
        }

        if (cmd == "deckhello")
        {
            ++Data(player)->yardSerial;
            if (Data(player)->salvage.wreck)
                SendSalvage(player);
            return;
        }

        auto arg = [&args](size_t i) { return i < args.size() ? Acore::StringTo<int32>(args[i]).value_or(-1) : -1; };
        bool shipwrightCommand = cmd == "buy" || cmd == "choose" || cmd == "upgrade" || cmd == "repair"
            || cmd == "timber" || cmd == "whistle" || cmd == "hearth";
        bool holdCommand = cmd == "stow" || cmd == "dstow" || cmd == "take" || cmd == "patch";

        if (shipwrightCommand && !NearShipwright(player))
            chat.SendNotification("Speak to a Shipwright for that.");
        else if (holdCommand && !ReachableShip(player))
        {
            chat.SendNotification("Board your ship or stand beside it to reach the hold.");

            if (Creature* ship = SeamlessOwnShip(player))
                LOG_INFO("module.seamless", "{} out of reach of own ship {}: maps {}/{}, distance {:.1f}, vehicle base {}",
                    player->GetName(), ship->GetGUID().ToString(), player->GetMapId(), ship->GetMapId(),
                    player->GetExactDist(ship), player->GetVehicleBase() ? player->GetVehicleBase()->GetGUID().ToString()
                    : "none");
        }
        else if (cmd == "rename")
        {
            Creature* ship = ReachableShip(player);
            ShipData* d = Data(player);
            if (!ship || args.size() != 3 || arg(1) != int32(ship->GetEntry()) || d->renameMs)
            {
                chat.SendNotification("Stand by your vessel and wait a moment before renaming.");
                return;
            }

            std::string name(args[2]);
            if (name == "~")
                name.clear();
            else if (name.size() < 2 || name.size() > 24 ||
                name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 '-") !=
                    std::string::npos || name.find("  ") != std::string::npos ||
                name.front() == ' ' || name.back() == ' ' ||
                name.find_first_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz") == std::string::npos)
            {
                chat.SendNotification("Use 2 to 24 letters, numbers, spaces, apostrophes or hyphens.");
                return;
            }

            auto& saved = d->names[ship->GetEntry()];
            saved.first = name;
            saved.second = std::max<uint32>(saved.second + 1, GameTime::GetGameTime().count());
            d->renameMs = 3000;
            CharacterDatabase.EscapeString(name);
            CharacterDatabase.DirectExecute("REPLACE INTO seamless_ship_name (guid,hull,name,revision) "
                "VALUES ({},{},'{}',{})", player->GetGUID().GetCounter(), ship->GetEntry(), name, saved.second);
            SeamlessShips::ApplyName(player, ship);
        }
        else if (cmd == "autopilot")
        {
            if (!SeamlessSetCourse(player))
                chat.SendNotification("Steer your ship forward in deep water and out of combat first.");
        }
        else if (cmd == "helm")
        {
            if (!SeamlessTakeHelm(player))
                chat.SendNotification("Stand on your own deck with the helm free.");
        }
        else if (cmd == "buy")
            npc_seamless_shipwright::BuyHull(player, uint32(std::max(arg(1), 0)));
        else if (cmd == "choose" && arg(1) > 0 && FindHull(uint32(arg(1))))
            npc_seamless_shipwright::Choose(player, *FindHull(uint32(arg(1))));
        else if (cmd == "upgrade" && arg(1) >= 0 && arg(2) >= 0)
            npc_seamless_shipwright::BuyUpgrade(player, uint8(arg(1)), uint8(arg(2)));
        else if (cmd == "repair")
            npc_seamless_shipwright::Repair(player);
        else if (cmd == "timber" && arg(1) >= 1 && arg(1) <= 20)
        {
            uint32 price = uint32(arg(1)) * 5 * TimberPrice;

            if (!player->HasEnoughMoney(price))
                chat.SendNotification("You don't have enough gold.");
            else
            {
                player->ModifyMoney(-int32(price));
                GiveItems(player, TimberItem, uint32(arg(1)) * 5, "Salvaged Timber");
            }
        }
        else if (cmd == "hearth")
            npc_seamless_shipwright::BuyHearth(player);
        else if (cmd == "whistle")
            npc_seamless_shipwright::GiveWhistle(player);
        else if (cmd == "pvp" && (arg(1) == 0 || arg(1) == 1))
            SetPvp(player, arg(1) == 1);
        else if (cmd == "stow")
        {
            uint8 bag, slot;

            if (ServerSlot(arg(1), arg(2), bag, slot))
                Deposit(player, bag, slot);
        }
        else if (cmd == "dstow" && arg(1) > 0)
        {
            DepositDigital(player, uint32(arg(1)));
            UiDigital(player);
        }
        else if (cmd == "take" && arg(1) > 0)
        {
            Withdraw(player, uint32(arg(1)));
            UiDigital(player);
        }
        else if (cmd == "digital")
        {
            UiDigital(player);
            return;
        }
        else if (cmd == "patch")
            Patch(player);
        else if (cmd == "salvage")
            Salvage(player);
        else if (cmd != "state")
            return;

        UiState(player, nullptr);
    }
}

bool SeamlessShips::CanRecoverHearth(Player* captain, uint32 entry)
{
    Hull const* hull = FindHull(entry);
    return hull && Data(captain)->hulls[hull->tier].sunkUntil <= GameTime::GetGameTime().count();
}

Position SeamlessShips::HearthLanding(Player* captain, Creature* ship)
{
    ApplyShipFit(captain, ship);
    if (captain->GetMap() == ship->GetMap())
        PublishDeck(captain, ship);
    Position world = ship->GetPosition();
    world.RelocateOffset(YardPosition(Data(captain)->fit.data() + 4));
    return world;
}

void SeamlessShips::PublishMoored(Player* player, Creature* ship)
{
    if (!FindHull(ship->GetEntry()))
        return;

    bool local = ship->GetMap() == player->GetMap();
    if (!local && ship->GetVehicleKit() && ship->GetVehicleKit()->HasDeck())
        PublishDeck(player, ship);

    ShipData* d = Data(player);
    if (local && (AtShip(player, ship) || player->GetExactDist2d(ship) < 10.0f))
    {
        if (d->beacon)
            UiSend(player, "beacon");
        d->beacon = false;
        return;
    }

    d->beacon = true;
    UiSend(player, Acore::StringFormat("beacon\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", ship->GetMapId(),
        ship->GetPositionX(), ship->GetPositionY(), ship->GetPositionZ(), local ? 1 : 0,
        local ? ship->GetPositionX() - player->GetPositionX() : 0.0f,
        local ? ship->GetPositionY() - player->GetPositionY() : 0.0f, ship->GetName()));
}

class npc_seamless_pirate : public CreatureScript
{
public:
    npc_seamless_pirate() : CreatureScript("npc_seamless_pirate") { }

    CreatureAI* GetAI(Creature* creature) const override
    {
        return new npc_seamless_pirateAI(creature);
    }
};

// -------------------------------------------------------------------------------------------------- spells
// Board Ship: the click spell of hulls and cannon mounts. A hull seats the clicker in its next free seat, else on
// its deck; a ship open to combat only takes its captain's group.
class spell_seamless_board : public SpellScript
{
    PrepareSpellScript(spell_seamless_board);

    void HandleDummy(SpellEffIndex /*effIndex*/)
    {
        Player* player = GetCaster() ? GetCaster()->ToPlayer() : nullptr;
        Unit* clicked = GetHitUnit();
        Creature* hull = HullOf(clicked);

        if (!player || !hull || player->GetVehicle())
            return;

        if (FindHull(hull->GetEntry()) && player->GetTransGUID() == hull->GetGUID() && clicked == hull)
            return;

        if (FindHull(hull->GetEntry()) && player->IsInWater() && !player->GetTransGUID())
        {
            BoardFromWater(player, hull);
            return;
        }

        Player* captain = CaptainOf(hull);

        if (!captain && FindHull(hull->GetEntry()) && hull->HasAura(SPELL_COLORS))
            return;

        if (captain && captain != player && Data(captain)->pvp && !player->IsInSameRaidWith(captain))
        {
            ChatHandler(player->GetSession()).SendNotification("That ship flies its colours: only its captain's group "
                "may board.");
            return;
        }

        if (IsMountEntry(clicked->GetEntry()))
        {
            if (clicked->GetVehicleKit() && clicked->GetVehicleKit()->HasEmptySeat(0))
                player->EnterVehicle(clicked, 0);

            return;
        }

        Vehicle* kit = hull->GetVehicleKit();

        if (!kit)
            return;

        if (captain == player && kit->HasEmptySeat(0))
        {
            player->EnterVehicle(hull, 0);
            return;
        }

        for (auto const& [seatId, seat] : kit->Seats)
            if (seatId != 0 && !kit->GetPassenger(seatId))
            {
                player->EnterVehicle(hull, seatId);
                return;
            }

        for (auto const& [seatId, seat] : kit->Seats)
        {
            Unit* deck = kit->GetPassenger(seatId);

            if (!deck || deck->GetEntry() < FirstDeckEntry || !deck->GetVehicleKit())
                continue;

            int8 free = deck->GetVehicleKit()->GetNextEmptySeat(0, true);

            if (free >= 0)
            {
                player->EnterVehicle(deck, free);
                return;
            }
        }

        ChatHandler(player->GetSession()).SendNotification("The ship is full.");
    }

    void Register() override
    {
        OnEffectHitTarget += SpellEffectFn(spell_seamless_board::HandleDummy, EFFECT_0, SPELL_EFFECT_DUMMY);
    }
};

// Ship's Hold: opens the hold menu for the captain.
class spell_seamless_ships_hold : public SpellScript
{
    PrepareSpellScript(spell_seamless_ships_hold);

    void HandleDummy(SpellEffIndex /*effIndex*/)
    {
        if (Player* captain = GetCaster() ? GetCaster()->GetCharmerOrOwnerPlayerOrPlayerItself() : nullptr)
            OpenHold(captain);
    }

    void Register() override
    {
        OnEffectHitTarget += SpellEffectFn(spell_seamless_ships_hold::HandleDummy, EFFECT_0, SPELL_EFFECT_DUMMY);
    }
};

// Aimed shots (Bow Chaser, Fire Cannon, Chain Shot, Grapeshot, the pirates' gun, one broadside cannon): checked at
// cast, dealt when the ball lands.
class spell_seamless_cannon : public SpellScript
{
    PrepareSpellScript(spell_seamless_cannon);

    static Unit* FreeMount(Creature* hull, Unit* target)
    {
        if (!hull || !target || !hull->GetVehicleKit())
            return nullptr;

        // The aimed command always selects the nearest built-in port on equipped hulls.
        // Only the automatic broadside has a beam restriction.
        if (HasHullGuns(hull->GetEntry()))
            return hull;

        Unit* closest = nullptr;
        for (auto const& [seatId, seat] : hull->GetVehicleKit()->Seats)
            if (Unit* mount = hull->GetVehicleKit()->GetPassenger(seatId))
                if (mount->GetEntry() >= FirstCannonEntry && mount->GetEntry() < FirstDeckEntry &&
                    mount->IsAlive() && !mount->GetCharmerGUID() &&
                    (!closest || mount->GetExactDistSq(target) < closest->GetExactDistSq(target)))
                    closest = mount;

        return closest;
    }

    SpellCastResult CheckCast()
    {
        Unit* gun = GetCaster();
        Creature* hull = HullOf(gun);

        if (!hull || !GunDamage(hull))
            return SPELL_FAILED_NO_VALID_TARGETS;

        std::string why;

        if (GetSpellInfo()->Id == SPELL_BOW_CHASER && !FreeMount(hull, GetExplTargetUnit()))
        {
            if (Player* captain = CaptainOf(hull))
                ChatHandler(captain->GetSession()).SendNotification("Select a target and leave a fitted cannon unmanned.");

            return SPELL_FAILED_NO_VALID_TARGETS;
        }

        if (!ShotVictim(gun, GetExplTargetUnit(), &why))
        {
            if (Player* shooter = ShooterOf(gun); shooter && !why.empty())
                ChatHandler(shooter->GetSession()).SendNotification(why);

            return SPELL_FAILED_BAD_TARGETS;
        }

        return SPELL_CAST_OK;
    }

    void HandleLaunch(SpellEffIndex /*effIndex*/)
    {
        if (GetSpellInfo()->Id != SPELL_CANNON_SHOT && GetSpellInfo()->Id != SPELL_PIRATE_SHOT)
            CountShot(GetCaster());
    }

    void HandleHit(SpellEffIndex /*effIndex*/)
    {
        Unit* gun = GetCaster();
        Unit* victim = gun ? ShotVictim(gun, GetHitUnit()) : nullptr;

        if (!victim)
            return;

        uint32 id = GetSpellInfo()->Id;
        uint32 base = GunDamage(HullOf(gun));

        switch (id)
        {
            case SPELL_BOW_CHASER:
                // The helm issues an instant command. Only the mount's delayed spell deals damage.
                if (Unit* mount = FreeMount(HullOf(gun), victim))
                {
                    int32 damage = int32(base);
                    mount->CastCustomSpell(victim, SPELL_CANNON_SHOT, &damage, nullptr, nullptr, true);
                }

                break;
            case SPELL_CANNON_SHOT:
                Hit(gun, victim, uint32(GetEffectValue()), GetSpellInfo());
                break;
            case SPELL_FIRE_CANNON:
                Hit(gun, victim, uint32(base * 1.2f), GetSpellInfo());
                break;
            case SPELL_CHAIN_SHOT:
                Hit(gun, victim, base / 2, GetSpellInfo());

                if (victim->IsAlive())
                    gun->AddAura(SPELL_CHAINED, victim);

                break;
            case SPELL_GRAPESHOT:
            {
                // Spreads over everything the shooter may hit within 10 yards; cuts through crews and creatures.
                std::list<Unit*> around;
                Acore::AnyUnitInObjectRangeCheck check(victim, 10.0f);
                Acore::UnitListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(victim, around, check);
                Cell::VisitObjects(victim, searcher, 10.0f);
                std::set<Unit*> hit{ victim };

                for (Unit* u : around)
                    if (Unit* v = ShotVictim(gun, u))
                        hit.insert(v);

                for (Unit* v : hit)
                    Hit(gun, v, uint32(base * (IsShipEntry(v->GetEntry()) ? 0.6f : 1.5f)), GetSpellInfo());

                break;
            }
            default: // pirate gun
                Hit(gun, victim, base, GetSpellInfo());
                break;
        }
    }

    void Register() override
    {
        OnCheckCast += SpellCheckCastFn(spell_seamless_cannon::CheckCast);
        OnEffectLaunch += SpellEffectFn(spell_seamless_cannon::HandleLaunch, EFFECT_0, SPELL_EFFECT_DUMMY);
        OnEffectHitTarget += SpellEffectFn(spell_seamless_cannon::HandleHit, EFFECT_0, SPELL_EFFECT_DUMMY);
    }
};

// Broadside: every unmanned cannon fires at something it may hit off its beam (port or starboard), nearest first.
class spell_seamless_broadside : public SpellScript
{
    PrepareSpellScript(spell_seamless_broadside);

    void HandleDummy(SpellEffIndex /*effIndex*/)
    {
        Creature* hull = HullOf(GetCaster());
        Player* captain = CaptainOf(hull);

        if (!hull || !captain || !hull->GetVehicleKit())
            return;

        std::vector<Unit*> cannons;

        for (auto const& [seatId, seat] : hull->GetVehicleKit()->Seats)
            if (Unit* p = hull->GetVehicleKit()->GetPassenger(seatId))
                if (p->GetEntry() >= FirstCannonEntry && p->GetEntry() < FirstDeckEntry && !p->GetCharmerGUID())
                    cannons.push_back(p);

        ChatHandler chat(captain->GetSession());

        if (cannons.empty() && !HasHullGuns(hull->GetEntry()))
        {
            chat.SendNotification("No unmanned cannons to fire. Mount cannons at a Shipwright.");
            return;
        }

        std::list<Unit*> around;
        Acore::AnyUnitInObjectRangeCheck check(hull, BroadsideRange);
        Acore::UnitListSearcher<Acore::AnyUnitInObjectRangeCheck> searcher(hull, around, check);
        Cell::VisitObjects(hull, searcher, BroadsideRange);
        std::vector<Unit*> targets;
        std::set<Unit*> seen;

        for (Unit* u : around)
        {
            Unit* victim = ShotVictim(hull, u);

            // Off the beam: within BroadsideArc of 90 degrees either side.
            if (victim && hull->GetExactDist2d(victim) <= BroadsideRange && OnBeam(hull, victim) && seen.insert(victim).second)
                targets.push_back(victim);
        }

        if (targets.empty())
        {
            chat.SendNotification("Nothing to fire on off either beam.");
            return;
        }

        std::sort(targets.begin(), targets.end(), [hull](Unit* a, Unit* b)
            { return hull->GetDistance2d(a) < hull->GetDistance2d(b); });
        int32 damage = int32(GunDamage(hull) * 1.2f);

        // One coordinated shot from each battery with a target on its side. No passenger seat.
        if (HasHullGuns(hull->GetEntry()))
        {
            bool fired[2] = {};
            for (Unit* victim : targets)
            {
                unsigned side = std::sin(hull->GetRelativeAngle(victim)) < 0.0f;
                if (fired[side])
                    continue;

                hull->CastCustomSpell(victim, SPELL_CANNON_SHOT, &damage, nullptr, nullptr, true);
                fired[side] = true;
                AddStat(captain, STAT_SHOTS);
            }
        }

        for (size_t i = 0; i < cannons.size(); ++i)
        {
            cannons[i]->CastCustomSpell(targets[i % targets.size()], SPELL_CANNON_SHOT, &damage, nullptr, nullptr, true);
            AddStat(captain, STAT_SHOTS);
        }
    }

    void Register() override
    {
        OnEffectHitTarget += SpellEffectFn(spell_seamless_broadside::HandleDummy, EFFECT_0, SPELL_EFFECT_DUMMY);
    }
};

// -------------------------------------------------------------------------------------------------- unit hooks
// Hulls and their mounts take only cannon damage; a player hull reaching zero is sunk.
class SeamlessShipsUnitScript : public UnitScript
{
public:
    SeamlessShipsUnitScript() : UnitScript("SeamlessShipsUnitScript", true,
        { UNITHOOK_ON_DAMAGE, UNITHOOK_ON_UNIT_DEATH }) { }

    void OnDamage(Unit* /*attacker*/, Unit* victim, uint32& damage) override
    {
        if (!InCannonDamage && victim && IsShipEntry(victim->GetEntry()) && victim->IsCreature())
            damage = 0;
    }

    void OnUnitDeath(Unit* unit, Unit* killer) override
    {
        if (unit->IsCreature() && FindHull(unit->GetEntry()))
            Sink(unit->ToCreature(), killer);
    }
};

class SeamlessShipsPlayerScript : public PlayerScript
{
public:
    SeamlessShipsPlayerScript() : PlayerScript("SeamlessShipsPlayerScript",
        { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_ON_UPDATE, PLAYERHOOK_ON_GOSSIP_SELECT,
          PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE }) { }

    void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
    {
        if (!player || lang != LANG_ADDON || msg.size() <= UiInLen || msg.compare(0, UiInLen, UiIn) != 0)
            return;

        std::vector<std::string_view> args = Acore::Tokenize(std::string_view(msg).substr(UiInLen), '\t', true);

        if (!args.empty())
            UiCommand(player, args);
    }

    void OnPlayerLogin(Player* player) override
    {
        Load(player);
        if (QueryResult row = CharacterDatabase.Query("SELECT hull,map_id,phase_mask,x,y,z,facing "
            "FROM seamless_ship_berth WHERE guid={}", player->GetGUID().GetCounter()))
        {
            Field* f = row->Fetch();
            Hull const* hull = FindHull(f[0].Get<uint32>());
            ShipData* d = Data(player);
            if (hull && d->ownedHulls.count(hull->entry) &&
                d->hulls[hull->tier].sunkUntil <= GameTime::GetGameTime().count())
                SeamlessRestoreShip(player, hull->entry, f[1].Get<uint32>(), f[2].Get<uint32>(),
                    Position(f[3].Get<float>(), f[4].Get<float>(), f[5].Get<float>(), f[6].Get<float>()));
        }
        CheckAchievements(player);
    }

    void OnPlayerLogout(Player* player) override
    {
        CloseSalvage(player, false);
        SaveStats(player);
    }

    void OnPlayerGossipSelect(Player* player, uint32 menuId, uint32 /*sender*/, uint32 action) override
    {
        if (menuId != HoldText)
            return;

        // Everything but the menu itself needs the captain at the helm of a player ship.
        if (!SeamlessDrivenShip(player) || !FindHull(SeamlessDrivenShip(player)->GetEntry()))
        {
            CloseGossipMenuFor(player);
            return;
        }

        if (action & HOLD_TAKE)
        {
            Withdraw(player, action & ~HOLD_TAKE);
            ShowWithdraw(player);
        }
        else if (action & HOLD_STOW)
        {
            Deposit(player, uint8((action >> 8) & 0xFF), uint8(action & 0xFF));
            ShowDeposit(player, Data(player)->holdPage);
        }
        else if (action >= HOLD_DEPOSIT)
            ShowDeposit(player, action - HOLD_DEPOSIT);
        else if (action == HOLD_WITHDRAW)
            ShowWithdraw(player);
        else
        {
            if (action == HOLD_PATCH)
                Patch(player);
            else if (action == HOLD_SALVAGE)
            {
                CloseGossipMenuFor(player);
                Salvage(player);
                return;
            }
            else if (action == HOLD_PVP)
                SetPvp(player, !Data(player)->pvp);

            ShowHold(player);
        }
    }

    // Once a second: yards sailed, seas seen, a full crew, and the pirate roll for armed ships.
    void OnPlayerUpdate(Player* player, uint32 diff) override
    {
        ShipData* d = Data(player);

        if (!d->loaded)
            return;

        d->boardMs = d->boardMs > diff ? d->boardMs - diff : 0;
        d->renameMs = d->renameMs > diff ? d->renameMs - diff : 0;
        d->yardCooldown = d->yardCooldown > diff ? d->yardCooldown - diff : 0;
        d->saveTimer += diff;

        if (d->saveTimer >= 2 * MINUTE * IN_MILLISECONDS)
        {
            d->saveTimer = 0;
            SaveStats(player);
        }

        d->updateTimer += diff;

        if (d->updateTimer < IN_MILLISECONDS)
            return;

        uint32 elapsed = d->updateTimer;
        d->updateTimer = 0;
        if (d->salvage.wreck && (!player->IsAlive() || GameTime::GetGameTime().count() >= d->salvage.expires))
            CloseSalvage(player);
        d->radarTimer += elapsed;

        if (d->radarTimer >= RadarMs)
        {
            d->radarTimer = 0;
            if (Creature* own = SeamlessOwnShip(player); own && own->IsAlive() && FindHull(own->GetEntry()) &&
                own->GetVehicleKit() && own->GetVehicleKit()->HasDeck())
                PublishDeck(player, own);

            UiRadar(player);
        }

        Creature* ship = SeamlessDrivenShip(player);

        if (!ship || !FindHull(ship->GetEntry()))
        {
            d->havePos = false;
            return;
        }

        // Yards along the water; a map change (sea handoff) starts over, a jump of more than 50 yards (a shift) is
        // left out.
        if (d->havePos && d->lastMap == ship->GetMapId())
        {
            float yards = ship->GetExactDist2d(d->lastPos.GetPositionX(), d->lastPos.GetPositionY());

            if (yards > 0.5f && yards < 50.0f)
            {
                d->stats[STAT_YARDS] += uint64(yards);
                std::vector<Player*> aboard;
                PlayersAboard(ship, aboard);

                if (aboard.size() > 1)
                    d->stats[STAT_PASSENGER_YARDS] += uint64(yards);

                d->statsDirty = true;

                if (aboard.size() > 1 && AllSeatsTaken(ship))
                    Grant(player, ACH_FULL_CREW);
            }
        }

        d->lastPos = ship->GetPosition();
        d->lastMap = ship->GetMapId();
        d->havePos = true;

        if (IsSeaMap(ship->GetMapId()))
            SetStatBit(player, STAT_SEAS, ship->GetMapId() - FirstSea);

        d->pirateTimer = d->pirateTimer > elapsed ? d->pirateTimer - elapsed : 0;

        if (!d->pirateTimer)
        {
            d->pirateTimer = PirateRollMs;
            RollPirate(player, ship);
        }

        d->wreckTimer = d->wreckTimer > elapsed ? d->wreckTimer - elapsed : 0;

        if (!d->wreckTimer)
        {
            d->wreckTimer = SeaWreckRollMs;
            RollSeaWreck(player, ship);
        }

        CheckAchievements(player);
    }
};

class SeamlessShipsWorldScript : public WorldScript
{
    uint32 lastSweep = 0;

public:
    SeamlessShipsWorldScript() : WorldScript("SeamlessShipsWorldScript",
        { WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE }) { }

    void OnUpdate(uint32 /*diff*/) override
    {
        // A captain may have crossed a map boundary with the window open.
        std::vector<std::pair<uint32, ObjectGuid>> pending;
        {
            std::lock_guard<std::mutex> guard(WreckLock);
            pending.swap(SinkingWrecks);
            uint32 now = GameTime::GetGameTime().count();
            if (now != lastSweep)
            {
                lastSweep = now;
                for (auto it = Wrecks.begin(); it != Wrecks.end();)
                {
                    Wreck const& w = it->second;
                    if ((w.pirateEntry || w.seaTier) && now - w.spawnedAt >= (w.pirateEntry ? WreckLifeSec : SeaWreckLifeSec))
                        it = Wrecks.erase(it);
                    else
                        ++it;
                }
            }
        }

        for (auto const& [mapId, guid] : pending)
            if (Map* map = sMapMgr->FindMap(mapId, 0))
                if (Creature* wreck = map->GetCreature(guid))
                    wreck->DespawnOrUnsummon();
    }

    // Wreckage does not outlive a restart: what was spilled and never salvaged sank with it.
    void OnStartup() override
    {
        std::vector<uint32> items;

        LoadShipyard();
        if (QueryResult r = CharacterDatabase.Query("SELECT `item_guid` FROM `seamless_ship_spill`"))
            do items.push_back(r->Fetch()[0].Get<uint32>()); while (r->NextRow());

        DestroyLooseItems(items);

        if (!items.empty())
            LOG_INFO("module.seamless", "Seamless ships: {} unsalvaged wreck items sank", items.size());
    }
};

void AddSeamlessShipsScripts()
{
    new npc_seamless_shipwright();
    new item_seamless_ship_whistle();
    RegisterSpellScript(spell_seamless_ship_hearth);
    new npc_seamless_pirate();
    RegisterCreatureAI(npc_ocean_salvage);
    new SeamlessShipsUnitScript();
    new SeamlessShipsPlayerScript();
    new SeamlessShipsWorldScript();
    RegisterSpellScript(spell_seamless_board);
    RegisterSpellScript(spell_seamless_ships_hold);
    RegisterSpellScript(spell_seamless_cannon);
    RegisterSpellScript(spell_seamless_broadside);
}
