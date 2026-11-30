#ifndef BATTLEMON_DEXNAV_H
#define BATTLEMON_DEXNAV_H

#include "Define.h"
#include "ObjectGuid.h"

#include <mutex>
#include <string>
#include <unordered_map>

class Player;

// The DexNav (Omega Ruby / Alpha Sapphire): a key item (item_template ITEM_ENTRY, ScriptName item_battlemon_dexnav;
// data/sql/db-world/base/2026_11_26_10_battlemon_dexnav.sql) that lists the species living in the player's zone
// right now and, for the one they pick, puts a wild one nearby: a private overworld Pokemon (only its finder sees it)
// that the player walks to and clicks to battle, guided by distance and direction and a map/minimap flag.
// Search levels (characters.battlemon_dexnav) and chains add shiny rolls: src/BattlemonDexNavRules.h.
//
// Requests (addon -> server): DEXNAV <LIST | SEARCH speciesId | PING | STOP>.
// Replies: BM DNLIST open zoneId level chainSpecies chain, then BM DNSP id:permille:searches ... (12 per line),
// BM DNEND | BM DNFOUND species form level shiny chain searches yards angle | BM DNPOS yards angle |
// BM DNGONE engaged chain | BM DNFAIL text. yards is whole yards; angle is degrees counter-clockwise from the
// player's facing (0 ahead, 90 to the left).
class BattlemonDexNav
{
public:
    static constexpr uint32 ITEM_ENTRY = 964001; // keep in step with the SQL above and tools/stage_item_icons.py
    static constexpr uint32 LIST_CAP = 60;
    static constexpr uint32 PER_LINE = 12;
    static constexpr uint32 DESPAWN_MS = 5 * 60 * 1000; // an untouched find leaves after five minutes

    static BattlemonDexNav* instance();

    void Handle(Player* player, std::string const& arg);
    // The item: open the DexNav on this zone's list.
    void SendList(Player* player, bool open);
    void OnLogin(Player* player);
    void OnLogout(Player* player);

private:
    struct State
    {
        bool loaded = false;
        std::unordered_map<uint32, uint32> searches; // species -> times searched
        uint32 lastSpecies = 0;
        uint32 chain = 0;
        bool engaged = false; // the current find was battled
        ObjectGuid target;
        uint32 targetMap = 0;
    };

    BattlemonDexNav() = default;

    void Search(Player* player, uint32 speciesId);
    void Ping(Player* player);
    void Stop(Player* player);
    // Caller holds _lock.
    State& StateFor(Player* player);
    void DropTarget(Player* player, State& state);

    std::mutex _lock;
    std::unordered_map<ObjectGuid, State> _states;
};

#define sBattlemonDexNav BattlemonDexNav::instance()

#endif
