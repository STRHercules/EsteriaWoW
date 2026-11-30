#include "BattlemonSpawns.h"
#include "BattlemonEvolution.h"
#include "BattlemonMega.h"
#include "BattlemonMgr.h"

#include "Chat.h"
#include "Common.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "ObjectAccessor.h"
#include "Log.h"
#include "Player.h"
#include "Random.h"
#include "StringFormat.h"
#include "Timer.h"
#include "WorldSession.h"

#include <algorithm>
#include <cstdlib>
#include <set>
#include <shared_mutex>
#include <sstream>

namespace Rules = BattlemonSpawnRules;

namespace
{
std::set<std::string> const TYPE_NAMES = {
    "NORMAL", "FIRE", "WATER", "ELECTRIC", "GRASS", "ICE", "FIGHTING", "POISON", "GROUND",
    "FLYING", "PSYCHIC", "BUG", "ROCK", "GHOST", "DRAGON", "DARK", "STEEL", "FAIRY"};

bool ToUint(std::string const& text, uint32 lo, uint32 hi, uint32& out)
{
    char* stop = nullptr;
    unsigned long const v = std::strtoul(text.c_str(), &stop, 10);
    if (text.empty() || *stop != '\0' || v < lo || v > hi)
        return false;
    out = static_cast<uint32>(v);
    return true;
}

bool ToFloat(std::string const& text, float lo, float hi, float& out)
{
    char* stop = nullptr;
    float const v = std::strtof(text.c_str(), &stop);
    if (text.empty() || *stop != '\0' || !(v >= lo) || v > hi)
        return false;
    out = v;
    return true;
}

// Validates one knob and returns its canonical text; the canonical text, never the caller's, is what gets saved.
bool ParseSetting(BattlemonSpawns::Settings& s, std::string const& name, std::string const& value,
                  std::string& canonical, std::string& error)
{
    uint32 u = 0;
    float f = 0.0f;
    bool isFloat = false;
    if (name == "enable" && ToUint(value, 0, 1, u))
        s.enable = u != 0;
    else if (name == "level_mode" && ToUint(value, 0, 2, u))
        s.levelMode = u;
    else if (name == "rarity_exponent" && ToFloat(value, 0.0f, 3.0f, f))
    {
        s.rarityExponent = f;
        isFloat = true;
    }
    else if (name == "stage_step" && ToUint(value, 0, 50, u))
        s.stageStep = u;
    else if (name == "leak" && ToFloat(value, 0.0f, 1.0f, f))
    {
        s.leak = f;
        isFloat = true;
    }
    else if (name == "weight_legendary" && ToUint(value, 0, 1000, u))
        s.weightLegendary = u;
    else if (name == "weight_starter" && ToUint(value, 0, 1000, u))
        s.weightStarter = u;
    else if (name == "weight_normal" && ToUint(value, 0, 1000, u))
        s.weightNormal = u;
    else if (name == "time_rules" && ToUint(value, 0, 1, u))
        s.timeRules = u != 0;
    else if (name == "weather_boost" && ToFloat(value, 1.0f, 10.0f, f))
    {
        s.weatherBoost = f;
        isFloat = true;
    }
    else if (name == "outbreak_every" && ToUint(value, 0, 1440, u))
        s.outbreakEvery = u;
    else if (name == "outbreak_minutes" && ToUint(value, 5, 600, u))
        s.outbreakMinutes = u;
    else if (name == "outbreak_share" && ToUint(value, 0, 100, u))
        s.outbreakShare = u;
    else if (name == "outbreak_shiny_rolls" && ToUint(value, 0, 20, u))
        s.outbreakShinyRolls = u;
    else
    {
        error = "Bad value for " + name + ".";
        return false;
    }
    canonical = isFloat ? Acore::StringFormat("{}", f) : std::to_string(u);
    return true;
}
} // namespace

BattlemonSpawns* BattlemonSpawns::instance()
{
    static BattlemonSpawns inst;
    return &inst;
}

void BattlemonSpawns::Load(uint32 confLegendary, uint32 confStarter, uint32 confNormal)
{
    Settings settings;
    settings.weightLegendary = confLegendary;
    settings.weightStarter = confStarter;
    settings.weightNormal = confNormal;
    std::unordered_map<uint32, Zone> zones;
    std::unordered_map<uint32, float> multipliers;
    std::unordered_map<uint32, std::set<uint32>> habitat;
    std::vector<Entry> entries;
    std::unordered_map<uint32, Rules::EvoLink> links;

    if (QueryResult result = WorldDatabase.Query("SELECT name, value FROM battlemon_spawn_setting"))
    {
        do
        {
            Field* f = result->Fetch();
            std::string canonical, error;
            if (!ParseSetting(settings, f[0].Get<std::string>(), f[1].Get<std::string>(), canonical, error))
                LOG_WARN("module", "Battlemon spawns: ignoring setting '{}' = '{}'", f[0].Get<std::string>(),
                         f[1].Get<std::string>());
        } while (result->NextRow());
    }
    if (QueryResult result = WorldDatabase.Query(
            "SELECT zone_id, min_level, max_level, types FROM battlemon_spawn_zone"))
    {
        do
        {
            Field* f = result->Fetch();
            Zone zone;
            zone.minLevel = f[1].Get<uint32>();
            zone.maxLevel = f[2].Get<uint32>();
            zone.typesText = f[3].Get<std::string>();
            if (!Rules::ParseTypes(zone.typesText, zone.types) || zone.minLevel < 1 || zone.maxLevel < zone.minLevel)
            {
                LOG_WARN("module", "Battlemon spawns: ignoring zone {} (bad levels or types)", f[0].Get<uint32>());
                continue;
            }
            zones[f[0].Get<uint32>()] = std::move(zone);
        } while (result->NextRow());
    }
    if (QueryResult result = WorldDatabase.Query("SELECT species_id, multiplier FROM battlemon_spawn_species"))
    {
        do
        {
            Field* f = result->Fetch();
            multipliers[f[0].Get<uint32>()] = std::max(0.0f, f[1].Get<float>());
        } while (result->NextRow());
    }
    // Optional table: absent or empty means no habitat filtering.
    if (QueryResult result = WorldDatabase.Query("SELECT species_id, zone_id FROM battlemon_spawn_habitat"))
    {
        do
        {
            Field* f = result->Fetch();
            habitat[f[0].Get<uint32>()].insert(f[1].Get<uint32>());
        } while (result->NextRow());
    }

    // Time, weather, held items and the Shiny Charm list (battlemon_species_wild; optional).
    struct WildRow
    {
        uint8 time = BattlemonWild::ALL_TIMES;
        uint16 weather = 0;
        bool exempt = false;
    };
    std::unordered_map<uint32, WildRow> wildRows;
    std::unordered_map<uint32, std::vector<BattlemonWild::Held>> held;
    if (QueryResult result = WorldDatabase.Query(
            "SELECT species_id, time_mask, weather_mask, held_items, dex_exempt FROM battlemon_species_wild"))
    {
        do
        {
            Field* f = result->Fetch();
            uint32 const id = f[0].Get<uint32>();
            WildRow& row = wildRows[id];
            row.time = static_cast<uint8>(f[1].Get<uint32>() & BattlemonWild::ALL_TIMES);
            row.weather = static_cast<uint16>(f[2].Get<uint32>());
            row.exempt = f[4].Get<uint32>() != 0;
            std::vector<BattlemonWild::Held> items = BattlemonWild::ParseHeld(f[3].Get<std::string>());
            // Only items the catalog has: a stale table must not hand out unknown items.
            items.erase(std::remove_if(items.begin(), items.end(),
                [](BattlemonWild::Held const& h) { return !sBattlemonMgr->GetItem(h.item); }), items.end());
            if (!items.empty())
                held[id] = std::move(items);
        } while (result->NextRow());
    }

    // Species first: group every spawnable form under its species.
    std::unordered_map<uint32, Entry> bySpecies;
    for (uint32 formId : sBattlemonMgr->FormIds())
    {
        BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(formId);
        BattlemonSpecies const* species = form ? sBattlemonMgr->GetSpecies(form->speciesId) : nullptr;
        if (!species || form->sprite.empty() || BattlemonMega::IsMegaForm(form->name))
            continue; // Mega forms only appear by Mega Evolving in battle
        Entry& entry = bySpecies[species->id];
        entry.speciesId = species->id;
        entry.name = species->name;
        entry.type1 = species->type1;
        entry.type2 = species->type2;
        entry.catchRate = species->catchRate;
        entry.spawnClass = sBattlemonMgr->SpawnClass(species->id);
        entry.aquatic = BattlemonWild::AquaticOf(species->id, species->eggGroups, species->type1, species->type2);
        if (auto w = wildRows.find(species->id); w != wildRows.end())
        {
            entry.timeMask = w->second.time ? w->second.time : BattlemonWild::ALL_TIMES;
            entry.weatherMask = w->second.weather;
            entry.dexExempt = w->second.exempt;
        }
        entry.formIds.push_back(formId);
    }
    for (auto& pair : bySpecies)
        entries.push_back(std::move(pair.second));

    // Evolutions are target,method,parameter triples naming the target by internal name. "Level" and its
    // variants (LevelDay, LevelFemale, ...) carry the level as the parameter.
    std::unordered_map<std::string, uint32> idByName;
    for (auto const& species : sBattlemonMgr->SpeciesMap())
        idByName[species.second.internalName] = species.first;
    for (auto const& species : sBattlemonMgr->SpeciesMap())
    {
        for (BattlemonEvolution::Link const& link : BattlemonEvolution::Parse(species.second.evolutions))
        {
            auto target = idByName.find(link.target);
            if (target == idByName.end())
                continue;
            bool const byLevel = link.method.compare(0, 5, "Level") == 0;
            links.emplace(target->second, Rules::EvoLink{ species.first,
                byLevel ? static_cast<uint32>(std::strtoul(link.param.c_str(), nullptr, 10)) : 0u });
        }
    }

    std::lock_guard<std::mutex> guard(_lock);
    _settings = settings;
    _zones = std::move(zones);
    _speciesMultiplier = std::move(multipliers);
    _habitat = std::move(habitat);
    _links = std::move(links);
    _entries = std::move(entries);
    _held = std::move(held);
    LOG_INFO("module", "Battlemon spawns: {} species, {} zone rules, {} habitat species, {} with wild rules, {} with held "
             "items, zone-aware spawning {}", _entries.size(), _zones.size(), _habitat.size(), wildRows.size(),
             _held.size(), _settings.enable ? "on" : "off");
}

BattlemonSpawns::Settings BattlemonSpawns::GetSettings() const
{
    std::lock_guard<std::mutex> guard(_lock);
    return _settings;
}

bool BattlemonSpawns::GetZone(uint32 zoneId, Zone& out) const
{
    std::lock_guard<std::mutex> guard(_lock);
    auto it = _zones.find(zoneId);
    if (it == _zones.end())
        return false;
    out = it->second;
    return true;
}

uint32 BattlemonSpawns::EnemyLevel(uint32 zoneId, uint32 scaledLevel) const
{
    std::lock_guard<std::mutex> guard(_lock);
    auto it = _zones.find(zoneId);
    if (!_settings.enable || it == _zones.end())
        return scaledLevel;
    Zone const& zone = it->second;
    return Rules::EnemyLevel(_settings.levelMode, scaledLevel, zone.minLevel, zone.maxLevel,
                             urand(zone.minLevel, zone.maxLevel));
}

uint32 BattlemonSpawns::BaseSpecies(uint32 speciesId) const
{
    std::lock_guard<std::mutex> guard(_lock);
    uint32 current = speciesId;
    for (int depth = 0; depth < 8; ++depth)
    {
        auto it = _links.find(current);
        if (it == _links.end() || !it->second.prevo)
            break;
        current = it->second.prevo;
    }
    return current;
}

uint32 BattlemonSpawns::LevelHint(uint32 zoneId) const
{
    std::lock_guard<std::mutex> guard(_lock);
    auto it = _zones.find(zoneId);
    return _settings.enable && it != _zones.end() ? it->second.maxLevel : 100;
}

// Caller holds _lock. classShare[c] turns a candidate's weight into a probability: the class is picked by
// its weight (only among classes that have a candidate), then the species by its own weight inside it.
void BattlemonSpawns::Candidates(uint32 zoneId, uint32 level, std::vector<Candidate>& out, float classShare[3],
                                 Conditions const* wild, bool anyZone) const
{
    auto zoneIt = _zones.find(zoneId);
    Zone const* zone = zoneIt == _zones.end() ? nullptr : &zoneIt->second;

    float sum[3] = {};
    for (Entry const& entry : _entries)
    {
        if (level < Rules::MinLevel(entry.speciesId, _links, _settings.stageStep))
            continue;
        if (wild && !BattlemonWild::Allowed(entry.aquatic, wild->habitat))
            continue;
        if (zone && !anyZone)
        {
            auto home = _habitat.find(entry.speciesId);
            if (home != _habitat.end() && !home->second.count(zoneId))
                continue;
        }
        float weight = Rules::RarityWeight(entry.catchRate, _settings.rarityExponent);
        if (auto m = _speciesMultiplier.find(entry.speciesId); m != _speciesMultiplier.end())
            weight *= m->second;
        if (zone)
            weight *= Rules::TypeWeight(zone->types, entry.type1, entry.type2, _settings.leak);
        if (wild)
            weight *= BattlemonWild::Factor(entry.timeMask, entry.weatherMask,
                                            _settings.timeRules ? wild->period : 0, wild->weather, _settings.weatherBoost);
        if (weight <= 0.0f)
            continue;
        out.push_back({ &entry, weight });
        sum[entry.spawnClass] += weight;
    }

    float const classWeight[3] = { static_cast<float>(_settings.weightNormal), static_cast<float>(_settings.weightStarter),
                                   static_cast<float>(_settings.weightLegendary) };
    float total = 0.0f;
    for (int c = 0; c < 3; ++c)
        if (sum[c] > 0.0f)
            total += classWeight[c];
    for (int c = 0; c < 3; ++c)
    {
        if (sum[c] <= 0.0f)
            classShare[c] = 0.0f;
        else if (total > 0.0f)
            classShare[c] = classWeight[c] / total / sum[c];
        else
            classShare[c] = 1.0f / sum[c]; // every class weighted 0: treat them as equal rather than spawn nothing
    }
}

BattlemonForm const* BattlemonSpawns::PickForm(uint32 zoneId, uint32 level, Conditions const* wild) const
{
    std::lock_guard<std::mutex> guard(_lock);
    if (!_settings.enable)
        return nullptr;
    // A running outbreak takes its share of the zone's wild picks, whatever the level, time or weather.
    if (wild && _outbreak.until && _outbreak.zoneId == zoneId && urand(1, 100) <= _settings.outbreakShare)
        for (Entry const& entry : _entries)
            if (entry.speciesId == _outbreak.speciesId && BattlemonWild::Allowed(entry.aquatic, wild->habitat))
                return sBattlemonMgr->GetBattlemonForm(entry.formIds[urand(0, static_cast<uint32>(entry.formIds.size() - 1))]);
    std::vector<Candidate> candidates;
    float share[3];
    Candidates(zoneId, level, candidates, share, wild);
    // Water with no swimmer of its own in the zone: any swimmer of that level, rather than a land Pokemon in a lake.
    if (candidates.empty() && wild && wild->habitat == BattlemonWild::Habitat::WATER)
        Candidates(zoneId, level, candidates, share, wild, true);
    if (candidates.empty())
        return nullptr;

    float roll = frand(0.0f, 1.0f);
    Entry const* picked = candidates.back().entry;
    for (Candidate const& c : candidates)
    {
        roll -= c.weight * share[c.entry->spawnClass];
        if (roll <= 0.0f)
        {
            picked = c.entry;
            break;
        }
    }
    return sBattlemonMgr->GetBattlemonForm(picked->formIds[urand(0, static_cast<uint32>(picked->formIds.size() - 1))]);
}

std::vector<std::pair<std::string, float>> BattlemonSpawns::Odds(uint32 zoneId, uint32 level) const
{
    std::lock_guard<std::mutex> guard(_lock);
    std::vector<std::pair<std::string, float>> out;
    std::vector<Candidate> candidates;
    float share[3];
    Candidates(zoneId, level, candidates, share);
    for (Candidate const& c : candidates)
        out.emplace_back(c.entry->name, c.weight * share[c.entry->spawnClass]);
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
    return out;
}

std::vector<std::pair<uint32, float>> BattlemonSpawns::SpeciesOdds(uint32 zoneId, uint32 level,
                                                                   Conditions const* wild) const
{
    std::lock_guard<std::mutex> guard(_lock);
    std::vector<std::pair<uint32, float>> out;
    if (!_settings.enable)
        return out;
    std::vector<Candidate> candidates;
    float share[3];
    Candidates(zoneId, level, candidates, share, wild);
    // A running outbreak takes its share first, as PickForm does.
    bool const outbreak = wild && _outbreak.until && _outbreak.zoneId == zoneId;
    float const rest = outbreak ? 1.0f - std::min(_settings.outbreakShare, 100u) / 100.0f : 1.0f;
    bool listed = false;
    for (Candidate const& c : candidates)
    {
        float chance = c.weight * share[c.entry->spawnClass] * rest;
        if (outbreak && c.entry->speciesId == _outbreak.speciesId)
        {
            chance += 1.0f - rest;
            listed = true;
        }
        out.emplace_back(c.entry->speciesId, chance);
    }
    if (outbreak && !listed)
        out.emplace_back(_outbreak.speciesId, 1.0f - rest);
    std::sort(out.begin(), out.end(), [](auto const& a, auto const& b) { return a.second > b.second; });
    return out;
}

std::vector<uint32> BattlemonSpawns::SpawnForms(uint32 speciesId) const
{
    std::lock_guard<std::mutex> guard(_lock);
    for (Entry const& entry : _entries)
        if (entry.speciesId == speciesId)
            return entry.formIds;
    return {};
}

bool BattlemonSpawns::SetSetting(std::string const& name, std::string const& value, std::string& error)
{
    std::lock_guard<std::mutex> guard(_lock);
    Settings next = _settings;
    std::string canonical;
    if (!ParseSetting(next, name, value, canonical, error))
        return false;
    _settings = next;
    // name passed the whitelist above and canonical is built from the parsed number: both are safe to embed.
    WorldDatabase.Execute("REPLACE INTO battlemon_spawn_setting (name, value) VALUES ('{}', '{}')", name, canonical);
    return true;
}

bool BattlemonSpawns::SetZone(uint32 zoneId, uint32 minLevel, uint32 maxLevel, std::string const& types,
                              std::string& error)
{
    std::vector<std::pair<std::string, float>> parsed;
    if (!zoneId || minLevel < 1 || maxLevel > 100 || maxLevel < minLevel)
    {
        error = "Levels must be 1-100 with min <= max.";
        return false;
    }
    if (!Rules::ParseTypes(types, parsed))
    {
        error = "Types must look like GRASS:3,BUG:2.";
        return false;
    }
    std::string canonical;
    for (auto const& entry : parsed)
    {
        if (!TYPE_NAMES.count(entry.first))
        {
            error = "Unknown type " + entry.first + ".";
            return false;
        }
        canonical += (canonical.empty() ? "" : ",") + Acore::StringFormat("{}:{}", entry.first, entry.second);
    }
    if (canonical.size() > 255)
    {
        error = "Too many types.";
        return false;
    }

    Zone zone;
    zone.minLevel = minLevel;
    zone.maxLevel = maxLevel;
    zone.typesText = canonical;
    zone.types = std::move(parsed);
    std::lock_guard<std::mutex> guard(_lock);
    _zones[zoneId] = std::move(zone);
    // canonical is rebuilt from whitelisted type names and numbers, so it cannot carry quotes.
    WorldDatabase.Execute("INSERT INTO battlemon_spawn_zone (zone_id, min_level, max_level, types) "
                          "VALUES ({}, {}, {}, '{}') ON DUPLICATE KEY UPDATE min_level = VALUES(min_level), "
                          "max_level = VALUES(max_level), types = VALUES(types)",
                          zoneId, minLevel, maxLevel, canonical);
    return true;
}

std::string BattlemonSpawns::RollHeldItem(uint32 speciesId) const
{
    std::lock_guard<std::mutex> guard(_lock);
    auto it = _held.find(speciesId);
    return it == _held.end() ? std::string() : BattlemonWild::RollHeld(it->second, urand(1, 100));
}

std::vector<uint32> BattlemonSpawns::CharmSpecies() const
{
    std::lock_guard<std::mutex> guard(_lock);
    std::vector<uint32> out;
    for (Entry const& entry : _entries)
        if (entry.spawnClass != 2 && !entry.dexExempt)
            out.push_back(entry.speciesId);
    return out;
}

uint32 BattlemonSpawns::OutbreakShinyRolls(uint32 zoneId, uint32 speciesId) const
{
    std::lock_guard<std::mutex> guard(_lock);
    return _outbreak.until && _outbreak.zoneId == zoneId && _outbreak.speciesId == speciesId
        ? _settings.outbreakShinyRolls : 0;
}

void BattlemonSpawns::Announce(std::string const& text) const
{
    ChatHandler(nullptr).SendGlobalSysMessage(("|cffe8c46b[Battlemon]|r " + text).c_str());
}

// Caller holds _lock.
bool BattlemonSpawns::StartLocked(uint32 zoneId, Entry const* entry, uint32 now)
{
    AreaTableEntry const* area = sAreaTableStore.LookupEntry(zoneId);
    if (!entry || !area)
        return false;
    _outbreak = { zoneId, entry->speciesId, now + _settings.outbreakMinutes * 60, entry->name, area->area_name[0] };
    Announce(Acore::StringFormat("A mass outbreak of {} has been reported in {}! For {} minutes they are everywhere "
                                 "there, and a shiny is likelier.", entry->name, _outbreak.zone,
                                 _settings.outbreakMinutes));
    return true;
}

void BattlemonSpawns::Update(uint32 now)
{
    std::lock_guard<std::mutex> guard(_lock);
    if (_outbreak.until && now >= _outbreak.until)
    {
        Announce(Acore::StringFormat("The {} outbreak in {} has died down.", _outbreak.species, _outbreak.zone));
        _outbreak = Outbreak();
        _nextOutbreak = 0;
    }
    if (_outbreak.until || !_settings.enable || !_settings.outbreakEvery)
        return;
    if (!_nextOutbreak)
    {
        _nextOutbreak = now + _settings.outbreakEvery * 60;
        return;
    }
    if (now < _nextOutbreak)
        return;
    _nextOutbreak = 0;

    // A zone with a spawn rule, preferring ones where trainers are right now.
    std::vector<uint32> occupied;
    std::shared_lock<std::shared_mutex> playersLock(*HashMapHolder<Player>::GetLock());
    for (auto const& pair : ObjectAccessor::GetPlayers())
        if (Player* p = pair.second; p && p->IsInWorld() && _zones.count(p->GetZoneId()))
            occupied.push_back(p->GetZoneId());
    std::vector<uint32> all;
    for (auto const& pair : _zones)
        all.push_back(pair.first);
    std::vector<uint32> const& from = occupied.empty() ? all : occupied;
    if (from.empty())
        return;
    uint32 const zoneId = from[urand(0, static_cast<uint32>(from.size() - 1))];

    // An ordinary species that lives there at this time of day, weighted as it would spawn at the zone's top level.
    Zone const& zone = _zones.at(zoneId);
    Conditions const now_ = { BattlemonWild::PeriodOf(Acore::Time::TimeBreakdown(static_cast<time_t>(now)).tm_hour), 0 };
    std::vector<Candidate> candidates;
    float share[3];
    Candidates(zoneId, zone.maxLevel, candidates, share, &now_);
    candidates.erase(std::remove_if(candidates.begin(), candidates.end(),
        [](Candidate const& c) { return c.entry->spawnClass != 0; }), candidates.end());
    float total = 0.0f;
    for (Candidate const& c : candidates)
        total += c.weight;
    float roll = frand(0.0f, total);
    for (Candidate const& c : candidates)
    {
        roll -= c.weight;
        if (roll <= 0.0f)
        {
            StartLocked(zoneId, c.entry, now);
            return;
        }
    }
}

bool BattlemonSpawns::StartOutbreak(uint32 zoneId, std::string const& speciesName, std::string& error)
{
    std::lock_guard<std::mutex> guard(_lock);
    std::string wanted = speciesName;
    std::transform(wanted.begin(), wanted.end(), wanted.begin(), ::tolower);
    for (Entry const& entry : _entries)
    {
        std::string name = entry.name;
        std::transform(name.begin(), name.end(), name.begin(), ::tolower);
        if (name == wanted)
        {
            if (StartLocked(zoneId, &entry, static_cast<uint32>(GameTime::GetGameTime().count())))
                return true;
            error = "That zone has no name to announce.";
            return false;
        }
    }
    error = "No spawnable species named " + speciesName + ".";
    return false;
}

void BattlemonSpawns::StopOutbreak()
{
    std::lock_guard<std::mutex> guard(_lock);
    if (_outbreak.until)
        Announce(Acore::StringFormat("The {} outbreak in {} has died down.", _outbreak.species, _outbreak.zone));
    _outbreak = Outbreak();
    _nextOutbreak = 0;
}

BattlemonSpawns::Outbreak BattlemonSpawns::CurrentOutbreak() const
{
    std::lock_guard<std::mutex> guard(_lock);
    return _outbreak;
}

std::vector<std::pair<std::string, std::string>> BattlemonSpawns::SettingsList() const
{
    std::lock_guard<std::mutex> guard(_lock);
    return {
        { "enable", _settings.enable ? "1" : "0" },
        { "level_mode", std::to_string(_settings.levelMode) },
        { "rarity_exponent", Acore::StringFormat("{}", _settings.rarityExponent) },
        { "stage_step", std::to_string(_settings.stageStep) },
        { "leak", Acore::StringFormat("{}", _settings.leak) },
        { "weight_legendary", std::to_string(_settings.weightLegendary) },
        { "weight_starter", std::to_string(_settings.weightStarter) },
        { "weight_normal", std::to_string(_settings.weightNormal) },
        { "time_rules", _settings.timeRules ? "1" : "0" },
        { "weather_boost", Acore::StringFormat("{}", _settings.weatherBoost) },
        { "outbreak_every", std::to_string(_settings.outbreakEvery) },
        { "outbreak_minutes", std::to_string(_settings.outbreakMinutes) },
        { "outbreak_share", std::to_string(_settings.outbreakShare) },
        { "outbreak_shiny_rolls", std::to_string(_settings.outbreakShinyRolls) },
    };
}
