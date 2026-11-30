#ifndef BATTLEMON_RAID_H
#define BATTLEMON_RAID_H

#include "Define.h"
#include "ObjectGuid.h"

#include <atomic>
#include <mutex>
#include <set>
#include <string>
#include <vector>

// Legendary raids, the world part: on a timer a legendary takes over one generated wild spot (entry 60002) in a zone
// whose spawn rule lists one of its types, is announced to the server and stays for a while. Clicking it joins a raid
// battle (BattlemonBattles::JoinRaid, src/BattlemonRaidBattle.cpp). Update runs on the world thread; the overworld
// asks IsRaidSpot from map threads, so the spot and its look are atomics.
class BattlemonRaids
{
public:
    static BattlemonRaids* instance();

    struct Boss
    {
        uint32 id = 0;      // counts up per spawn; 0 = none up
        uint32 formId = 0;
        uint32 speciesId = 0;
        bool shiny = false;
        uint32 level = 0;
        uint32 zoneId = 0;
        uint32 spawnId = 0;
        uint32 until = 0;   // unix time
        std::string name;
        std::string zone;
    };

    struct Settings
    {
        uint32 everyMinutes = 180; // 0: only by GM
        uint32 minutes = 60;
        uint32 level = 70;
        uint32 hpMultiplier = 8;
        uint32 faints = 4;
        uint32 seconds = 600;
        uint32 lobbySeconds = 20;
        uint32 minLevel = 40;
        uint32 catchPercent = 20;
        float scale = 3.0f;
        uint32 shieldPoints = 8;
        uint32 shieldDamagePercent = 20;
        uint32 shieldBreakPercent = 10;
    };

    void LoadConfig();
    Settings const& GetSettings() const { return _settings; }
    void Update(uint32 now);
    // GM: a raid of `species` (name, "" = random legendary) at the spot nearest (mapId, x, y, z) in `zoneId`;
    // zoneId 0 = anywhere that fits.
    bool Start(std::string const& species, uint32 zoneId, uint32 mapId, float x, float y, float z, std::string& error);
    void Stop(std::string const& why);
    Boss Current() const;
    // Map threads: the raid look of a spawn, false when it is not the raid spot.
    bool IsRaidSpot(uint32 spawnId, uint32& formId, bool& shiny, uint32& level) const;
    bool HasWon(uint32 bossId, uint32 guid) const;
    void MarkWon(uint32 bossId, uint32 guid);

private:
    BattlemonRaids() = default;
    void Announce(std::string const& text) const;
    // Caller holds _lock: a red tower on the map and minimap for every player in the boss's zone, taken away when
    // they leave it or the boss goes. shortcut: it shares the client's one gossip POI with the DexNav flag; a DexNav
    // search replaces it until the player re-enters the zone.
    void UpdateMarkers();
    void BuildSpots();
    bool StartLocked(uint32 formId, uint32 spawnId, uint32 zoneId, uint32 now);

    Settings _settings;
    mutable std::mutex _lock;
    Boss _boss;
    uint32 _nextId = 1;
    uint32 _nextAt = 0;
    std::set<uint32> _won; // guids that beat the current boss
    std::set<ObjectGuid> _marked; // players shown the current boss's marker
    std::vector<uint32> _spots; // land spot spawn ids (entry 60002, no swim override)
    std::atomic<uint32> _spot{0};
    std::atomic<uint32> _form{0};
    std::atomic<uint32> _levelShiny{0}; // level | shiny << 16
};

#define sBattlemonRaids BattlemonRaids::instance()

#endif
