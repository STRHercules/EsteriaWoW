/*
 * Esteria Skate: the Skateboard item, its purchase from Collections and the Skate achievements.
 *
 * Using the Skateboard (item SKATEBOARD) casts the Skateboard aura (spell SKATE_AURA, +100% run speed, cancellable,
 * removed on mounting). The client's Skate extension drives the board while the player has that aura, so cancelling
 * the buff (or the Leave button of the EsteriaSkate addon) ends Skate. While the aura is up this module adds the
 * yards and seconds skated, the capitals and continents visited, airtime and skating with group members to
 * esteria_skate_stats, and completes the achievements below (no criteria: CompletedAchievement, as Battlemon does).
 *
 * Collections talks to it over addon whispers with prefix ESK8 (client -> server "ESK8\tstate" / "ESK8\tbuy\t<price>",
 * server -> client "ESK8S\t..."). A purchase takes the gold out of the economy, like crate keys.
 *
 * Skaters see each other through this module: a riding client whispers itself its board (WRSP5) and rider pose
 * (WRRP5) ten times a second, and they are passed on unread to the players around it, grouped or not.
 */

#include "Chat.h"
#include "DatabaseEnv.h"
#include "DBCStores.h"
#include "Group.h"
#include "Item.h"
#include "Log.h"
#include "Player.h"
#include "PlayerScript.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Tokenize.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <array>
#include <mutex>
#include <unordered_map>

namespace
{
    constexpr uint32 SKATEBOARD = 914800;
    constexpr uint32 SKATE_AURA = 914800;
    constexpr uint32 PRICE = 500 * 10000; // copper
    constexpr char const* PREFIX_IN = "ESK8\t";
    constexpr size_t PREFIX_LEN = 5;
    constexpr char const* PREFIX_OUT = "ESK8S\t";
    constexpr float RELAY_RANGE = 100.0f; // the client draws no board further away
    constexpr uint32 SAMPLE_MS = 1000;
    constexpr float MAX_YARDS_PER_SECOND = 40.0f; // teleports and zoning never count
    constexpr uint32 HANG_TIME_MS = 3000;
    constexpr float CREW_RANGE = 30.0f;
    constexpr uint32 CREW_OTHERS = 2;

    enum Achievement : uint32
    {
        BOARD_CERTIFIED = 9650, FIRST_PUSH, SIDEWALK_SURFER, STREET_SKATER, ROAD_WARRIOR, SHREDDER, AROUND_THE_WORLD,
        SKATE_RAT, BOARD_FOR_LIFE, HANG_TIME, CAPITAL_CRUISER, CONTINENTAL_DRIFT, SKATE_CREW, SKATE_LEGEND
    };
    constexpr std::array<std::pair<uint32, double>, 6> DISTANCE{{{FIRST_PUSH, 100}, {SIDEWALK_SURFER, 1000},
        {STREET_SKATER, 10000}, {ROAD_WARRIOR, 50000}, {SHREDDER, 100000}, {AROUND_THE_WORLD, 500000}}};
    constexpr std::array<std::pair<uint32, uint32>, 2> TIME{{{SKATE_RAT, 3600}, {BOARD_FOR_LIFE, 36000}}};
    // Stormwind, Ironforge, Darnassus, Exodar, Orgrimmar, Undercity, Thunder Bluff, Silvermoon, Shattrath, Dalaran
    constexpr std::array<uint32, 10> CAPITALS{1519, 1537, 1657, 3557, 1637, 1497, 1638, 3487, 3703, 4395};
    constexpr std::array<uint32, 4> CONTINENTS{0, 1, 530, 571};
    constexpr std::array<uint32, 6> LEGEND_NEEDS{SHREDDER, BOARD_FOR_LIFE, HANG_TIME, CAPITAL_CRUISER,
        CONTINENTAL_DRIFT, SKATE_CREW};

    struct Stats
    {
        double yards = 0;
        uint32 seconds = 0, capitals = 0, continents = 0;
        bool loaded = false, dirty = false;
        // not saved
        uint32 sampleMs = 0, airMs = 0, mapId = 0;
        float x = 0, y = 0, z = 0;
        bool valid = false;
    };
    // By character guid. Maps update in parallel, so the table itself is locked; an entry is only touched by its
    // own player's updates and erased at that player's logout (unordered_map nodes stay put).
    std::unordered_map<uint32, Stats> stats;
    std::mutex statsLock;

    Stats* Find(Player* player)
    {
        std::lock_guard<std::mutex> guard(statsLock);
        auto found = stats.find(player->GetGUID().GetCounter());
        return found == stats.end() ? nullptr : &found->second;
    }

    void Send(Player* player, std::string const& body)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, PREFIX_OUT + body);
        player->SendDirectMessage(&data);
    }

    void Complete(Player* player, uint32 id)
    {
        if (player->HasAchieved(id))
            return;
        if (AchievementEntry const* entry = sAchievementStore.LookupEntry(id))
            player->CompletedAchievement(entry);
    }

    template <size_t N>
    bool All(uint32 mask, std::array<uint32, N> const&) { return mask == (1u << N) - 1; }

    void CheckAchievements(Player* player, Stats const& s)
    {
        for (auto const& [id, need] : DISTANCE)
            if (s.yards >= need)
                Complete(player, id);
        for (auto const& [id, need] : TIME)
            if (s.seconds >= need)
                Complete(player, id);
        if (All(s.capitals, CAPITALS))
            Complete(player, CAPITAL_CRUISER);
        if (All(s.continents, CONTINENTS))
            Complete(player, CONTINENTAL_DRIFT);
        bool legend = true;
        for (uint32 id : LEGEND_NEEDS)
            legend = legend && player->HasAchieved(id);
        if (legend)
            Complete(player, SKATE_LEGEND);
    }

    // The board in the bags, the bank or Esteria storage: its guid and whether it sits in storage.
    bool FindBoard(Player* player, uint32& guid, bool& digital)
    {
        for (Item* item : player->GetDigitalInventory().Items())
            if (item->GetEntry() == SKATEBOARD)
            {
                guid = item->GetGUID().GetCounter();
                digital = true;
                return true;
            }
        if (Item* item = player->GetItemByEntry(SKATEBOARD))
        {
            guid = item->GetGUID().GetCounter();
            digital = false;
            return true;
        }
        guid = 0;
        digital = false;
        return player->HasItemCount(SKATEBOARD, 1, true);
    }

    Stats& Load(Player* player)
    {
        Stats* entry;
        {
            std::lock_guard<std::mutex> guard(statsLock);
            entry = &stats[player->GetGUID().GetCounter()];
        }
        Stats& s = *entry;
        if (s.loaded)
            return s;
        s.loaded = true;
        if (QueryResult result = CharacterDatabase.Query(
            "SELECT `yards`, `seconds`, `capitals`, `continents` FROM `esteria_skate_stats` WHERE `guid` = {}",
            player->GetGUID().GetCounter()))
        {
            Field* f = result->Fetch();
            s.yards = f[0].Get<double>();
            s.seconds = f[1].Get<uint32>();
            s.capitals = f[2].Get<uint32>();
            s.continents = f[3].Get<uint32>();
        }
        return s;
    }

    void Save(Player* player)
    {
        Stats* found = Find(player);
        if (!found || !found->dirty)
            return;
        Stats& s = *found;
        CharacterDatabase.Execute("REPLACE INTO `esteria_skate_stats` (`guid`, `yards`, `seconds`, `capitals`, "
            "`continents`) VALUES ({}, {}, {}, {}, {})", player->GetGUID().GetCounter(), s.yards, s.seconds,
            s.capitals, s.continents);
        s.dirty = false;
    }

    void SendState(Player* player)
    {
        Stats const& s = Load(player);
        uint32 guid;
        bool digital;
        bool const owned = FindBoard(player, guid, digital);
        Send(player, Acore::StringFormat("state\t{}\t{}\t{}\t{}\t{}\t{}", owned ? 1 : 0, guid, digital ? 1 : 0,
            uint64(s.yards), s.seconds, PRICE));
    }

    void Buy(Player* player, uint32 shownPrice)
    {
        uint32 guid;
        bool digital;
        if (FindBoard(player, guid, digital))
            return Send(player, "err\tYou already have a Skateboard.");
        if (shownPrice != PRICE)
            return SendState(player);
        if (!player->IsAlive() || player->IsInCombat() || player->GetSession()->PlayerLogout())
            return Send(player, "err\tYou can't buy that right now.");
        if (!player->HasEnoughMoney(PRICE))
            return Send(player, "err\tYou don't have enough gold.");

        ItemPosCountVec dest;
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, SKATEBOARD, 1) == EQUIP_ERR_OK)
        {
            Item* item = player->StoreNewItem(dest, SKATEBOARD, true);
            player->SendNewItem(item, 1, true, false);
        }
        else
        {
            Item* item = Item::CreateItem(SKATEBOARD, 1, player);
            if (!item)
                return Send(player, "err\tThe Skateboard is unavailable.");
            if (!player->GetDigitalInventory().Store(item))
            {
                delete item;
                return Send(player, "err\tYour bags and storage are full.");
            }
        }
        player->ModifyMoney(-int32(PRICE));
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        LOG_INFO("module.skate", "{} bought a Skateboard for {} copper (destroyed)", player->GetName(), PRICE);
        Complete(player, BOARD_CERTIFIED);
        SendState(player);
    }

    // A board or pose message by its exact size. The short board message only says the ride ended, so it also passes
    // after the aura is gone.
    // shortcut: every player in range gets every skater, give each viewer only the nearest ones if crowds of skaters lag.
    void Relay(Player* player, std::string const& msg)
    {
        bool const board = msg.compare(0, 6, "WRSP5\t") == 0;
        bool const ended = board && msg.size() == 6 + 70;
        bool const riding = (board && msg.size() == 6 + 104) || (msg.compare(0, 6, "WRRP5\t") == 0 && msg.size() == 6 + 244);
        if (!ended && !(riding && player->HasAura(SKATE_AURA)))
            return;
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, msg);
        player->SendMessageToSetInRange(&data, RELAY_RANGE, false);
    }

    // Skating alongside group members who are skating too.
    uint32 CrewNearby(Player* player)
    {
        Group* group = player->GetGroup();
        if (!group)
            return 0;
        uint32 count = 0;
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
        {
            Player* other = ref->GetSource();
            if (other && other != player && other->IsInMap(player) && other->HasAura(SKATE_AURA)
                && player->IsWithinDist(other, CREW_RANGE))
                ++count;
        }
        return count;
    }

    void Track(Player* player, uint32 diff)
    {
        Stats* found = Find(player);
        if (!player->HasAura(SKATE_AURA))
        {
            if (found)
            {
                found->valid = false;
                found->airMs = 0;
            }
            return;
        }
        Stats& s = found && found->loaded ? *found : Load(player);
        s.airMs = player->IsFalling() ? s.airMs + diff : 0;
        if (s.airMs >= HANG_TIME_MS)
            Complete(player, HANG_TIME);
        s.sampleMs += diff;
        if (s.sampleMs < SAMPLE_MS)
            return;
        float const seconds = s.sampleMs / 1000.0f;
        if (s.valid && s.mapId == player->GetMapId() && !player->IsInFlight())
        {
            float const d = player->GetExactDist(s.x, s.y, s.z);
            if (d <= MAX_YARDS_PER_SECOND * seconds)
                s.yards += d;
            s.seconds += s.sampleMs / 1000;
        }
        s.sampleMs %= 1000;
        s.valid = true;
        s.mapId = player->GetMapId();
        s.x = player->GetPositionX();
        s.y = player->GetPositionY();
        s.z = player->GetPositionZ();
        for (size_t i = 0; i < CAPITALS.size(); ++i)
            if (player->GetZoneId() == CAPITALS[i])
                s.capitals |= 1u << i;
        for (size_t i = 0; i < CONTINENTS.size(); ++i)
            if (player->GetMapId() == CONTINENTS[i])
                s.continents |= 1u << i;
        s.dirty = true;
        if (CrewNearby(player) >= CREW_OTHERS)
            Complete(player, SKATE_CREW);
        CheckAchievements(player, s);
    }

    class SkatePlayer final : public PlayerScript
    {
    public:
        SkatePlayer() : PlayerScript("EsteriaSkatePlayer", {
            PLAYERHOOK_ON_UPDATE,
            PLAYERHOOK_ON_LOGIN,
            PLAYERHOOK_ON_SAVE,
            PLAYERHOOK_ON_LOGOUT,
            PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE
        }) { }

        void OnPlayerUpdate(Player* player, uint32 diff) override { Track(player, diff); }

        void OnPlayerLogin(Player* player) override
        {
            CheckAchievements(player, Load(player));
            uint32 guid;
            bool digital;
            if (FindBoard(player, guid, digital))
                Complete(player, BOARD_CERTIFIED);
        }

        void OnPlayerSave(Player* player) override { Save(player); }

        void OnPlayerLogout(Player* player) override
        {
            Save(player);
            std::lock_guard<std::mutex> guard(statsLock);
            stats.erase(player->GetGUID().GetCounter());
        }

        void OnPlayerBeforeSendChatMessage(Player* player, uint32& type, uint32& lang, std::string& msg) override
        {
            if (!player || lang != LANG_ADDON)
                return;
            if (type == CHAT_MSG_WHISPER)
                Relay(player, msg);
            if (msg.size() <= PREFIX_LEN || msg.compare(0, PREFIX_LEN, PREFIX_IN) != 0)
                return;
            std::vector<std::string_view> args = Acore::Tokenize(std::string_view(msg).substr(PREFIX_LEN), '\t', true);
            if (args.empty())
                return;
            if (args[0] == "state" && args.size() == 1)
                SendState(player);
            else if (args[0] == "buy" && args.size() == 2)
                Buy(player, Acore::StringTo<uint32>(args[1]).value_or(0));
        }
    };
}

void AddSC_esteria_skate()
{
    new SkatePlayer();
}
