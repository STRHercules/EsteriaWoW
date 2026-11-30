#ifndef BATTLEMON_SPAWNS_H
#define BATTLEMON_SPAWNS_H

#include "BattlemonSpawnRules.h"
#include "BattlemonTypes.h"
#include "BattlemonWild.h"
#include "Define.h"

#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// Which wild Pokemon appear where. A zone lists the Pokemon types that live there and a level range; on top of
// that every species is weighted by rarity (catch rate) and held back until the level allows its evolution
// stage. Species are picked first and a form second, so a species with 28 forms is not 28 times as common.
// The numbers are runtime knobs (battlemon_spawn_setting) an administrator edits from the addon's admin panel.
class BattlemonSpawns
{
public:
    static BattlemonSpawns* instance();

    struct Settings
    {
        bool enable = true;
        uint32 levelMode = 0;       // 0 player-scaled (unchanged), 1 roll in the zone's range, 2 clamp into it
        float rarityExponent = 1.0f;  // 0 ignores catch rate
        uint32 stageStep = 8;         // extra levels for an evolution that is not level-based; 0 disables the gate
        float leak = 0.15f;           // weight for a type the zone does not list
        uint32 weightLegendary = 1;
        uint32 weightStarter = 5;
        uint32 weightNormal = 94;
        // Time and weather (battlemon_species_wild): species keep to their times; a matching weather multiplies.
        bool timeRules = true;
        float weatherBoost = 3.0f;
        // Mass outbreaks: one every N minutes (0 = only by GM), lasting M minutes, the species taking this share of
        // the zone's wild picks, with this many extra shiny rolls.
        uint32 outbreakEvery = 120;
        uint32 outbreakMinutes = 60;
        uint32 outbreakShare = 40;
        uint32 outbreakShinyRolls = 3;
    };

    // When and where a pick happens; wild rules only apply when the caller passes one (trainer teams do not).
    struct Conditions
    {
        uint8 period = 0;   // BattlemonWild::Period, 0 = ignore time
        uint16 weather = 0; // BattlemonWild weather bits, 0 = unknown
        // On land fish never appear; in water only swimmers and amphibians do (BattlemonWild::AquaticOf).
        BattlemonWild::Habitat habitat = BattlemonWild::Habitat::ANY;
    };

    struct Outbreak
    {
        uint32 zoneId = 0;
        uint32 speciesId = 0;
        uint32 until = 0; // unix time; 0 = none running
        std::string species;
        std::string zone;
    };

    struct Zone
    {
        uint32 minLevel = 0; // 0 = this zone has no rule
        uint32 maxLevel = 0;
        std::string typesText;
        std::vector<std::pair<std::string, float>> types;
    };

    // Reads the three tables. Call after the catalog (species and forms) is loaded.
    void Load(uint32 confLegendary, uint32 confStarter, uint32 confNormal);

    Settings GetSettings() const;
    bool GetZone(uint32 zoneId, Zone& out) const;

    // The level a wild Pokemon gets in this zone, given the player-scaled level.
    uint32 EnemyLevel(uint32 zoneId, uint32 scaledLevel) const;
    // The level used to decide which evolution stages may appear when no fight level exists yet
    // (an overworld critter morphing): the top of the zone's range, or 100 with no rule.
    uint32 LevelHint(uint32 zoneId) const;
    // Nullptr when spawning is switched off or nothing qualifies; the caller falls back to its old pick.
    BattlemonForm const* PickForm(uint32 zoneId, uint32 level, Conditions const* wild = nullptr) const;
    // What a wild Pokemon of this species holds (often nothing), rolled as in the games.
    std::string RollHeldItem(uint32 speciesId) const;
    // The species the Shiny Charm asks for: every species that spawns, legendaries and mythicals aside.
    std::vector<uint32> CharmSpecies() const;
    // Extra shiny rolls for an outbreak species in its zone, else 0.
    uint32 OutbreakShinyRolls(uint32 zoneId, uint32 speciesId) const;
    // Outbreaks: Update starts and ends them on the clock (world thread); Start / Stop are the GM's.
    void Update(uint32 now);
    bool StartOutbreak(uint32 zoneId, std::string const& speciesName, std::string& error);
    void StopOutbreak();
    Outbreak CurrentOutbreak() const;
    // Species names and their chance (0-1), most likely first; for the admin preview.
    std::vector<std::pair<std::string, float>> Odds(uint32 zoneId, uint32 level) const;
    // Species ids and their chance (0-1) under these conditions, most likely first; for the DexNav.
    std::vector<std::pair<uint32, float>> SpeciesOdds(uint32 zoneId, uint32 level, Conditions const* wild) const;
    // The forms of a species that spawn in the wild (empty when it never does).
    std::vector<uint32> SpawnForms(uint32 speciesId) const;

    // The first stage of a species' evolution line (a Pikachu's is Pichu); itself when it has no earlier stage.
    uint32 BaseSpecies(uint32 speciesId) const;

    // Administrator edits. They validate, persist and apply immediately; `error` says what was wrong.
    bool SetSetting(std::string const& name, std::string const& value, std::string& error);
    bool SetZone(uint32 zoneId, uint32 minLevel, uint32 maxLevel, std::string const& types, std::string& error);
    std::vector<std::pair<std::string, std::string>> SettingsList() const;

private:
    BattlemonSpawns() = default;

    // Copies, not pointers into the manager's species map: a catalog reload rebuilds that map while this table is
    // still in use.
    struct Entry
    {
        uint32 speciesId = 0;
        std::string name;
        std::string type1;
        std::string type2;
        uint32 catchRate = 0;
        uint32 spawnClass = 0; // 0 normal, 1 starter, 2 legendary
        std::vector<uint32> formIds;
        uint8 timeMask = BattlemonWild::ALL_TIMES;
        uint16 weatherMask = 0;
        bool dexExempt = false;
        BattlemonWild::Aquatic aquatic = BattlemonWild::Aquatic::LAND;
    };
    struct Candidate
    {
        Entry const* entry = nullptr;
        float weight = 0.0f;
    };

    // anyZone: ignore the species' home zones (a water spot in a zone whose own species all live on land).
    void Candidates(uint32 zoneId, uint32 level, std::vector<Candidate>& out, float classShare[3],
                    Conditions const* wild = nullptr, bool anyZone = false) const;
    // Caller holds _lock.
    void Announce(std::string const& text) const;
    bool StartLocked(uint32 zoneId, Entry const* entry, uint32 now);

    mutable std::mutex _lock;
    Settings _settings;
    std::unordered_map<uint32, Zone> _zones;
    std::unordered_map<uint32, float> _speciesMultiplier;
    // species -> zones it lives in. A species with rows only appears in those zones; one without appears anywhere.
    std::unordered_map<uint32, std::set<uint32>> _habitat;
    std::unordered_map<uint32, BattlemonSpawnRules::EvoLink> _links;
    std::vector<Entry> _entries;
    std::unordered_map<uint32, std::vector<BattlemonWild::Held>> _held;
    Outbreak _outbreak;
    uint32 _nextOutbreak = 0;
};

#define sBattlemonSpawns BattlemonSpawns::instance()

#endif
