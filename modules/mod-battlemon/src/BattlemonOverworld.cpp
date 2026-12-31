#include "BattlemonOverworld.h"
#include "BattlemonTuning.h"

#include "BattlemonFollower.h"
#include "BattlemonBattles.h"
#include "BattlemonMgr.h"
#include "BattlemonRaid.h"
#include "BattlemonSpawns.h"
#include "BattlemonModelCatalog.h"
#include "Config.h"
#include "Creature.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Map.h"
#include "MotionMaster.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "Random.h"
#include "TemporarySummon.h"
#include "StringFormat.h"
#include "Tokenize.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <ctime>
#include <string>
#include <utility>

// Swimming depth in a lake or the sea (not lava or slime, not a puddle at a critter's feet): only swimmers and
// amphibians belong there, and nothing hovers over it.
static BattlemonWild::Habitat HabitatOf(Creature const* creature)
{
    LiquidData const& liquid = creature->GetLiquidData();
    bool const water = (liquid.Status & MAP_LIQUID_STATUS_SWIMMING) &&
        (liquid.Flags & (MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN)) && liquid.Level - liquid.DepthLevel >= 1.5f;
    return water ? BattlemonWild::Habitat::WATER : BattlemonWild::Habitat::LAND;
}

BattlemonOverworld* BattlemonOverworld::instance()
{
    static BattlemonOverworld inst;
    return &inst;
}

void BattlemonOverworld::LoadConfig()
{
    _enabled = BattlemonTuning::Option<bool>("BattlemonOverworld.Enable", true);
    _morphCritters = BattlemonTuning::Option<bool>("BattlemonOverworld.MorphCritters", false);
    _refreshMinSeconds = BattlemonTuning::Option<uint32>("BattlemonOverworld.RefreshMin", 480);
    _refreshMaxSeconds = BattlemonTuning::Option<uint32>("BattlemonOverworld.RefreshMax", 900);
    _interactHoldSeconds = BattlemonTuning::Option<uint32>("BattlemonOverworld.InteractHold", 900);
    _formPoolSize = BattlemonTuning::Option<uint32>("BattlemonOverworld.FormPool", 0);
    if (_refreshMinSeconds > _refreshMaxSeconds)
        std::swap(_refreshMinSeconds, _refreshMaxSeconds);

    _scale = BattlemonTuning::Option<float>("BattlemonOverworld.Scale", 1.5f);
    _hover = BattlemonTuning::Option<float>("BattlemonOverworld.Hover", 0.0f);
    _scaleFromHeight = BattlemonTuning::Option<bool>("BattlemonOverworld.ScaleFromHeight", true);
    _scaleAtMeters = BattlemonTuning::Option<float>("BattlemonOverworld.ScaleAtMeters", 1.0f);
    _scaleMin = BattlemonTuning::Option<float>("BattlemonOverworld.ScaleMin", 0.7f);
    _scaleMax = BattlemonTuning::Option<float>("BattlemonOverworld.ScaleMax", 1.75f);
    if (_scaleAtMeters < 0.1f)
        _scaleAtMeters = 0.1f;
    if (_scaleMin > _scaleMax)
        std::swap(_scaleMin, _scaleMax);

    _alphaChance = std::clamp(BattlemonTuning::Option<float>("BattlemonOverworld.AlphaChance", 1.0f), 0.0f, 100.0f);
    _alphaScale = std::clamp(BattlemonTuning::Option<float>("BattlemonOverworld.AlphaScale", 2.0f), 1.0f, 5.0f);
    _alphaLevels = std::min<uint32>(BattlemonTuning::Option<uint32>("BattlemonOverworld.AlphaLevels", 10), 50);
    _alphaAura = BattlemonTuning::Option<uint32>("BattlemonOverworld.AlphaAura", 22518);
    _bossSpotEvery = BattlemonTuning::Option<uint32>("BattlemonOverworld.BossSpotEvery", 200);
    _bossScale = std::clamp(BattlemonTuning::Option<float>("BattlemonOverworld.BossScale", 3.0f), 1.0f, 8.0f);
    _bossLevels = std::min<uint32>(BattlemonTuning::Option<uint32>("BattlemonOverworld.BossLevels", 20), 60);
    _bossAura = BattlemonTuning::Option<uint32>("BattlemonOverworld.BossAura", 0);
    _bossRespawnHours = std::max<uint32>(BattlemonTuning::Option<uint32>("BattlemonOverworld.BossRespawnHours", 3), 0);
    _hordeChance = std::clamp(BattlemonTuning::Option<float>("BattlemonOverworld.HordeChance", 2.5f), 0.0f, 100.0f);
    _hordeMin = std::clamp<uint32>(BattlemonTuning::Option<uint32>("BattlemonOverworld.HordeMin", 3), 2, 8);
    _hordeMax = std::clamp<uint32>(BattlemonTuning::Option<uint32>("BattlemonOverworld.HordeMax", 5), _hordeMin, 8);

    _trueScale = BattlemonTuning::Option<bool>("BattlemonOverworld.TrueScale", true);
    _humanMeters = std::max(0.5f, BattlemonTuning::Option<float>("BattlemonOverworld.HumanMeters", 1.80f));
    _humanYards = std::max(0.5f, BattlemonTuning::Option<float>("BattlemonOverworld.HumanYards", 2.03f));
    _minMeters = std::max(0.05f, BattlemonTuning::Option<float>("BattlemonOverworld.MinMeters", 0.3f));
    _maxMeters = std::max(_minMeters, BattlemonTuning::Option<float>("BattlemonOverworld.MaxMeters", 6.0f));

    _hoverFlying = BattlemonTuning::Option<float>("BattlemonOverworld.Hover.Flying", 1.25f);
    _hoverLevitate = BattlemonTuning::Option<float>("BattlemonOverworld.Hover.Levitate", 1.0f);
    _hoverGhost = BattlemonTuning::Option<float>("BattlemonOverworld.Hover.Ghost", 0.4f);
    ParseNudges(BattlemonTuning::Option<std::string>("BattlemonOverworld.Nudge", ""));
}

uint32 BattlemonOverworld::DisplayId(uint32 formId, bool shiny)
{
    return BattlemonModels::Display(formId, shiny);
}

bool BattlemonOverworld::ParseDisplay(uint32 displayId, uint32& formId, bool& shiny)
{
    return BattlemonModels::Parse(displayId, formId, shiny);
}

void BattlemonOverworld::StartLinkedWild(Player* player, uint32 formId, bool shiny, ObjectGuid source)
{
    if (!player)
        return;
    sBattlemonMgr->StartWild(player, formId, shiny, true, source);
}

bool BattlemonOverworld::TryStartFromCreature(Player* player, Creature* creature)
{
    if (!_enabled || !player || !creature || creature->GetOwnerGUID())
        return false;
    if (!sBattlemonMgr->IsEnabled() || !sBattlemonMgr->ShouldHandle(player))
        return false;
    if (sBattlemonMgr->HasActiveEncounter(player))
        return true;

    uint32 formId = 0;
    bool shiny = false;
    if (!ParseDisplay(creature->GetDisplayId(), formId, shiny))
        return false;
    if (!sBattlemonMgr->GetBattlemonForm(formId))
        return false;
    // The raid legendary: clicking it joins (or opens) the raid lobby instead of a wild battle.
    uint32 raidForm = 0;
    uint32 raidLevel = 0;
    bool raidShiny = false;
    if (sBattlemonRaids->IsRaidSpot(creature->GetSpawnId(), raidForm, raidShiny, raidLevel))
    {
        BattlemonBattles::Instance().JoinRaid(player, creature);
        return true;
    }

    StartLinkedWild(player, formId, shiny, creature->GetGUID());
    return true;
}

void BattlemonOverworld::ApplyLook(Creature* creature, uint32 formId, bool shiny, float scaleOverride,
                                   float hoverOverride, float heightMul)
{
    if (!creature || !formId)
        return;
    float rankMul = 1.0f;
    if (heightMul < 0.0f)
    {
        BattlemonStats::Individual size;
        size.heightScalar = WildSize(creature->GetGUID(), formId);
        heightMul = BattlemonStats::HeightMul(size);
        rankMul = RankScale(creature->GetGUID());
    }
    shiny = BattlemonModels::PreferredShiny(formId, shiny);
    uint32 display = DisplayId(formId, shiny);
    if (!display)
        return;

    // Nameplates cache by entry. SetName only changes the server string.
    uint32 const entry = BattlemonOverworldIds::FormEntry(formId);
    // A follower on a titled pool template ("<Zach's Follower>") keeps it: switching it to the plain form entry
    // dropped the title, which then only showed when the client happened to see the first create.
    bool const titled = BattlemonFollower::IsTitleEntry(creature->GetEntry());
    if (entry && !titled && sObjectMgr->GetCreatureTemplate(entry))
    {
        // Always re-init from the form template. Skipping when entry already matches
        // leaves critters stuck with a partial UpdateEntry (wrong display, cube on client)
        // if the first morph ran before overworld SQL/model info was ready.
        creature->UpdateEntry(entry);
        creature->SetDisplayId(display);
        creature->SetNativeDisplayId(display);
        ApplyNudge(creature, formId, scaleOverride, hoverOverride, heightMul);
    }
    else
    {
        if (BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(formId))
            creature->SetName(form->name);
        creature->SetDisplayId(display);
        creature->SetNativeDisplayId(display);
        ApplyNudge(creature, formId, scaleOverride, hoverOverride, heightMul);
    }

    if (rankMul != 1.0f)
        creature->SetObjectScale(creature->GetObjectScale() * rankMul);

    // Outdoor critters morph in place. Clients can keep the old critter model
    // (checkerboard cube) unless we force a fresh create with the new display.
    creature->DestroyForVisiblePlayers();
    creature->UpdateObjectVisibility(true);
}

void BattlemonOverworld::RefreshLook(Creature* creature)
{
    if (!creature || !_enabled)
        return;

    uint32 formId = 0;
    bool shiny = false;
    if (!ParseDisplay(creature->GetDisplayId(), formId, shiny) || !formId)
    {
        MorphCreature(creature, 0);
        return;
    }

    ApplyLook(creature, formId, shiny, 0.0f, HabitatOf(creature) == BattlemonWild::Habitat::WATER ? 0.0f : -1.0f,
              -1.0f);
    // The level shown on the world Pokemon is the level it fights at (a roll in the zone's range).
    creature->SetLevel(RollLevel(creature->GetZoneId()));
    creature->SetNpcFlag(UNIT_NPC_FLAG_GOSSIP);
    creature->SetUnitFlag(UNIT_FLAG_NON_ATTACKABLE);
    creature->SetUnitFlag(UNIT_FLAG_IMMUNE_TO_PC);
    creature->SetFaction(35);
}

static bool IEquals(std::string const& a, char const* b)
{
    if (!b)
        return false;
    size_t n = 0;
    while (b[n])
        ++n;
    if (a.size() != n)
        return false;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

static bool HasType(BattlemonSpecies const* s, char const* type)
{
    return s && (IEquals(s->type1, type) || IEquals(s->type2, type));
}

static bool HasAbility(BattlemonSpecies const* s, char const* ability)
{
    return s && (IEquals(s->ability1, ability) || IEquals(s->ability2, ability) || IEquals(s->hiddenAbility, ability));
}

static bool ParseFloatToken(std::string_view s, float& out)
{
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())))
        s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())))
        s.remove_suffix(1);
    if (s.empty())
        return false;
    try
    {
        size_t n = 0;
        out = std::stof(std::string(s), &n);
        return n > 0;
    }
    catch (...)
    {
        return false;
    }
}

void BattlemonOverworld::LoadSpeciesMetrics()
{
    _heightBySpecies.clear();
    QueryResult result = WorldDatabase.Query("SELECT id, height FROM battlemon_species");
    if (!result)
        return;
    do
    {
        Field* f = result->Fetch();
        uint32 id = f[0].Get<uint32>();
        float height = f[1].Get<float>();
        if (id && height > 0.0f)
            _heightBySpecies[id] = height;
    } while (result->NextRow());
}

void BattlemonOverworld::ParseNudges(std::string const& raw)
{
    _nudges.clear();
    for (std::string_view token : Acore::Tokenize(raw, ',', false))
    {
        std::vector<std::string_view> parts = Acore::Tokenize(token, ':', true);
        if (parts.empty())
            continue;
        uint32 formId = 0;
        try
        {
            formId = static_cast<uint32>(std::stoul(std::string(parts[0])));
        }
        catch (...)
        {
            continue;
        }
        if (!formId)
            continue;
        NudgeOverride nudge;
        if (parts.size() > 1)
            nudge.hasScale = ParseFloatToken(parts[1], nudge.scale);
        if (parts.size() > 2)
            nudge.hasHover = ParseFloatToken(parts[2], nudge.hover);
        if (nudge.hasScale || nudge.hasHover)
            _nudges[formId] = nudge;
    }
}

uint8 BattlemonOverworld::WildSize(ObjectGuid guid, uint32 formId)
{
    uint64 h = guid.GetRawValue() * 0x9E3779B97F4A7C15ull ^ (uint64(formId) * 0xC2B2AE3D27D4EB4Full);
    h ^= h >> 29;
    return static_cast<uint8>((h & 0xFF) % 129 + ((h >> 8) & 0xFF) % 128);
}

void BattlemonOverworld::ComputeNudge(uint32 formId, float& scale, float& hover, float heightMul) const
{
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(formId);
    BattlemonSpecies const* species = form ? sBattlemonMgr->GetSpecies(form->speciesId) : nullptr;

    float autoScale = 1.0f;
    float meters = 0.0f;
    if (species)
        if (auto it = _heightBySpecies.find(species->id); it != _heightBySpecies.end())
            meters = it->second;
    if (_trueScale && meters > 0.0f)
        autoScale = std::clamp(meters * heightMul, _minMeters, _maxMeters) * _humanYards / _humanMeters;
    else if (_scaleFromHeight && species)
    {
        float height = 0.0f;
        if (auto it = _heightBySpecies.find(species->id); it != _heightBySpecies.end())
            height = it->second;
        if (height > 0.0f)
            autoScale = height / _scaleAtMeters;
        autoScale = std::clamp(autoScale, _scaleMin, _scaleMax);
    }

    float autoHover = 0.0f;
    if (HasType(species, "FLYING"))
        autoHover = std::max(autoHover, _hoverFlying);
    if (HasAbility(species, "LEVITATE"))
        autoHover = std::max(autoHover, _hoverLevitate);
    if (HasType(species, "GHOST"))
        autoHover = std::max(autoHover, _hoverGhost);

    scale = _trueScale && meters > 0.0f ? autoScale : autoScale * _scale;
    hover = autoHover + _hover;
    if (scale < 0.05f)
        scale = 0.05f;

    if (auto it = _nudges.find(formId); it != _nudges.end())
    {
        if (it->second.hasScale)
            scale = it->second.scale;
        if (it->second.hasHover)
            hover = it->second.hover;
    }
}

void BattlemonOverworld::ApplyNudge(Creature* creature, uint32 formId, float scaleOverride, float hoverOverride,
                                    float heightMul)
{
    if (!creature)
        return;
    float scale = 1.0f;
    float hover = 0.0f;
    ComputeNudge(formId, scale, hover, heightMul);
    if (scaleOverride > 0.0f)
        scale = scaleOverride;
    if (hoverOverride >= 0.0f)
        hover = hoverOverride;
    creature->SetObjectScale(scale);

    if (creature->IsHovering() && hover <= 0.01f)
        creature->SetHover(false);

    creature->SetFloatValue(UNIT_FIELD_HOVERHEIGHT, hover > 0.01f ? hover : 0.0f);
    if (hover > 0.01f)
    {
        if (!creature->IsHovering())
            creature->SetHover(true);
        else if (creature->GetMap())
        {
            float ground = creature->GetFloorZ();
            creature->Relocate(creature->GetPositionX(), creature->GetPositionY(), ground + hover);
        }
    }
}

// A level in the zone's range (battlemon_spawn_zone). A zone with no rule (or zone spawns switched off) uses the
// WoW zone's own level give or take two, so a city or a level-60 zone does not fill with level-100 Pokemon.
uint32 BattlemonOverworld::RollLevel(uint32 zoneId) const
{
    BattlemonSpawns::Zone zone;
    if (sBattlemonSpawns->GetSettings().enable && sBattlemonSpawns->GetZone(zoneId, zone))
        return std::clamp<uint32>(sBattlemonSpawns->EnemyLevel(zoneId, sBattlemonSpawns->LevelHint(zoneId)), 1, 100);
    AreaTableEntry const* area = sAreaTableStore.LookupEntry(zoneId);
    uint32 const base = area && area->area_level > 0 ? static_cast<uint32>(area->area_level) : 5;
    return std::clamp<uint32>(urand(base > 2 ? base - 2 : 1, base + 2), 1, 100);
}

uint32 BattlemonOverworld::PickFormIdAvoiding(uint32 avoidFormId, uint32 zoneId, uint32 level,
                                              BattlemonWild::Habitat habitat)
{
    EnsurePool();
    std::vector<uint32> pool;
    {
        std::lock_guard<std::mutex> g(_lock);
        if (_formPoolSize && !_pool.empty())
            pool = _pool;
    }

    // The zone pick already keeps to the habitat; this catches the catalog-wide fallback when the zone has no rule.
    auto usable = [habitat](BattlemonForm const* form) -> bool
    {
        BattlemonSpecies const* species = form ? sBattlemonMgr->GetSpecies(form->speciesId) : nullptr;
        return form && !form->sprite.empty() && (!species || BattlemonWild::Allowed(
            BattlemonWild::AquaticOf(species->id, species->eggGroups, species->type1, species->type2), habitat));
    };

    uint32 formId = BattlemonOverworldIds::PikachuFormId;
    if (!pool.empty())
    {
        for (uint32 i = 0; i < 12; ++i)
        {
            formId = pool[urand(0, static_cast<uint32>(pool.size() - 1))];
            if (!avoidFormId || formId != avoidFormId)
                break;
        }
        return formId;
    }

    for (uint32 i = 0; i < 12; ++i)
    {
        BattlemonForm const* form = sBattlemonMgr->PickWildForm(zoneId, level, nullptr, true, habitat);
        if (!usable(form))
            continue;
        formId = form->id;
        if (!avoidFormId || formId != avoidFormId)
            break;
    }
    return formId;
}

void BattlemonOverworld::EnsurePool()
{
    if (!_formPoolSize)
        return;
    {
        std::lock_guard<std::mutex> g(_lock);
        if (_pool.size() >= _formPoolSize)
            return;
    }

    std::vector<uint32> built;
    built.reserve(_formPoolSize);
    for (uint32 n = 0; n < _formPoolSize * 8 && built.size() < _formPoolSize; ++n)
    {
        BattlemonForm const* form = sBattlemonMgr->PickWildForm();
        if (!form || form->sprite.empty())
            continue;
        if (std::find(built.begin(), built.end(), form->id) != built.end())
            continue;
        built.push_back(form->id);
    }
    if (built.empty())
        built.push_back(BattlemonOverworldIds::PikachuFormId);

    std::lock_guard<std::mutex> g(_lock);
    if (_pool.size() < _formPoolSize)
        _pool = std::move(built);
}

uint32 BattlemonOverworld::RandomRefreshMs() const
{
    if (!_refreshMaxSeconds)
        return 0;
    uint32 lo = _refreshMinSeconds;
    uint32 hi = _refreshMaxSeconds;
    if (lo > hi)
        std::swap(lo, hi);
    return urand(lo, hi) * 1000;
}

uint32 BattlemonOverworld::LastFormForSpawn(ObjectGuid::LowType spawnId) const
{
    if (!spawnId)
        return 0;
    auto it = _lastFormBySpawnId.find(spawnId);
    return it == _lastFormBySpawnId.end() ? 0 : it->second;
}

void BattlemonOverworld::MorphCreature(Creature* creature, uint32 avoidFormId)
{
    // The level is rolled first so the species is picked for it (no Metapod below the level it evolves at), and
    // it is the level shown on the nameplate and the level the Pokemon fights at.
    uint32 level = RollLevel(creature->GetZoneId());
    BattlemonWild::Habitat const habitat = HabitatOf(creature);
    ObjectGuid::LowType const spot = creature->GetSpawnId();
    uint32 raidForm = 0;
    bool raidShiny = false;
    if (sBattlemonRaids->IsRaidSpot(spot, raidForm, raidShiny, level))
    {
        {
            std::lock_guard<std::mutex> g(_lock);
            _rank[creature->GetGUID()] = RANK_RAID;
            _tracked[creature->GetGUID()] = Tracked{ RandomRefreshMs(), spot, raidForm };
        }
        DismissHorde(creature);
        ApplyLook(creature, raidForm, raidShiny, 0.0f, -1.0f, -1.0f);
        creature->SetLevel(level);
        creature->SetNpcFlag(UNIT_NPC_FLAG_GOSSIP);
        creature->SetUnitFlag(UNIT_FLAG_NON_ATTACKABLE);
        creature->SetUnitFlag(UNIT_FLAG_IMMUNE_TO_PC);
        creature->SetFaction(35);
        for (uint32 aura : { _alphaAura, _bossAura })
            if (aura)
                creature->RemoveAurasDueToSpell(aura);
        return;
    }
    uint8 rank = RANK_NORMAL;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto down = spot ? _bossDownUntil.find(spot) : _bossDownUntil.end();
        bool const bossReady = down == _bossDownUntil.end() || down->second <= static_cast<uint32>(time(nullptr));
        if (IsBossSpot(spot) && bossReady)
            rank = RANK_BOSS;
        else if (_alphaChance > 0.0f && frand(0.0f, 100.0f) < _alphaChance)
            rank = RANK_ALPHA;
        _rank[creature->GetGUID()] = rank;
    }
    DismissHorde(creature);
    if (rank == RANK_BOSS)
        level = std::min<uint32>(100, level + _bossLevels);
    else if (rank == RANK_ALPHA)
        level = std::min<uint32>(100, level + _alphaLevels);
    uint32 formId = PickFormIdAvoiding(avoidFormId, creature->GetZoneId(), level, habitat);
    BattlemonForm const* picked = sBattlemonMgr->GetBattlemonForm(formId);
    bool shiny = sBattlemonMgr->RollShinyRolls(
        1 + (picked ? sBattlemonSpawns->OutbreakShinyRolls(creature->GetZoneId(), picked->speciesId) : 0));
    ApplyLook(creature, formId, shiny, 0.0f, habitat == BattlemonWild::Habitat::WATER ? 0.0f : -1.0f, -1.0f);
    creature->SetLevel(level);
    creature->SetNpcFlag(UNIT_NPC_FLAG_GOSSIP);
    creature->SetUnitFlag(UNIT_FLAG_NON_ATTACKABLE);
    creature->SetUnitFlag(UNIT_FLAG_IMMUNE_TO_PC);
    creature->SetFaction(35);
    for (uint32 aura : { _alphaAura, _bossAura })
        if (aura)
            creature->RemoveAurasDueToSpell(aura);
    if (uint32 const aura = rank == RANK_BOSS ? _bossAura : rank == RANK_ALPHA ? _alphaAura : 0)
        creature->AddAura(aura, creature);
    // A pack: a few more of the same species around a land Pokemon, each fought on its own.
    if (rank == RANK_NORMAL && spot && habitat != BattlemonWild::Habitat::WATER && _hordeChance > 0.0f
        && frand(0.0f, 100.0f) < _hordeChance)
        SummonHorde(creature, formId, level);

    ObjectGuid::LowType const spawnId = creature->GetSpawnId();
    std::lock_guard<std::mutex> g(_lock);
    if (spawnId)
        _lastFormBySpawnId[spawnId] = formId;
    if (uint32 wait = RandomRefreshMs())
        _tracked[creature->GetGUID()] = Tracked{ wait, spawnId, formId };
    else
        _tracked.erase(creature->GetGUID());
}

bool BattlemonOverworld::TryMorphCritter(Creature* creature)
{
    if (!_enabled || !_morphCritters)
        return false;
    if (!creature || creature->GetEntry() == BattlemonOverworldIds::CreatureEntry)
        return false;
    if (BattlemonOverworldIds::IsFormEntry(creature->GetEntry()))
        return false;
    if (!creature->IsCritter() || creature->GetScriptId() || creature->IsTrigger())
        return false;
    // A player's own summons (Bloodworms) and companions are not wildlife
    if (TempSummon const* summon = creature->ToTempSummon(); summon && summon->GetSummonerGUID().IsPlayer())
        return false;
    Map const* map = creature->GetMap();
    if (!map || map->Instanceable())
        return false;
    // A generated land spot knows only the terrain's height: stand on a rock, bridge or building floor over it.
    if (creature->GetEntry() == BattlemonOverworldIds::WildSpotEntry &&
        HabitatOf(creature) == BattlemonWild::Habitat::LAND)
    {
        float const top = map->GetHeight(creature->GetPhaseMask(), creature->GetPositionX(), creature->GetPositionY(),
                                         creature->GetPositionZ() + 4.0f);
        if (top > creature->GetPositionZ() + 0.2f && top < creature->GetPositionZ() + 4.0f)
            creature->Relocate(creature->GetPositionX(), creature->GetPositionY(), top);
    }

    uint32 avoid = 0;
    ObjectGuid::LowType const spawnId = creature->GetSpawnId();
    if (spawnId)
    {
        std::lock_guard<std::mutex> g(_lock);
        avoid = LastFormForSpawn(spawnId);
    }
    MorphCreature(creature, avoid);
    return true;
}

void BattlemonOverworld::TickCreature(Creature* creature, uint32 diff)
{
    if (!_refreshMaxSeconds || !creature)
        return;

    uint32 shown = 0;
    bool shiny = false;
    if (!ParseDisplay(creature->GetDisplayId(), shown, shiny))
        return;
    // A raid starting on this spot, or ending on it, changes its look at once; while it is up it never refreshes.
    uint32 raidForm = 0;
    uint32 raidLevel = 0;
    bool raidShiny = false;
    bool const raid = sBattlemonRaids->IsRaidSpot(creature->GetSpawnId(), raidForm, raidShiny, raidLevel);

    uint32 avoid = 0;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _tracked.find(creature->GetGUID());
        if (it == _tracked.end())
            return;
        auto const rank = _rank.find(creature->GetGUID());
        bool const shownAsRaid = rank != _rank.end() && rank->second == RANK_RAID;
        if (raid && shownAsRaid)
            return;
        if (raid != shownAsRaid)
            it->second.remainingMs = 0; // morph below, now
        // Locked in a battle (or a throw): it keeps its species, and the hold starts over when the battle ends.
        if (creature->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE))
        {
            it->second.remainingMs = std::max(it->second.remainingMs, _interactHoldSeconds * 1000);
            return;
        }
        if (it->second.remainingMs > diff)
        {
            it->second.remainingMs -= diff;
            return;
        }
        avoid = it->second.formId ? it->second.formId : shown;
        it->second.remainingMs = RandomRefreshMs();
    }

    MorphCreature(creature, avoid);
}

// A player just dealt with it (a battle ended, they ran, a ball broke free): it keeps its species until nobody has
// touched it for InteractHold seconds, so running away and coming back finds the same Pokemon.
void BattlemonOverworld::Touch(Creature* creature)
{
    if (!creature || !_refreshMaxSeconds)
        return;
    uint32 shown = 0;
    bool shiny = false;
    if (!ParseDisplay(creature->GetDisplayId(), shown, shiny))
        return;
    std::lock_guard<std::mutex> g(_lock);
    Tracked& t = _tracked[creature->GetGUID()];
    if (!t.formId)
    {
        t.formId = shown;
        t.spawnId = creature->GetSpawnId();
    }
    t.remainingMs = std::max(t.remainingMs, _interactHoldSeconds * 1000);
}

void BattlemonOverworld::ForgetCreature(Creature* creature)
{
    if (!creature)
        return;
    DismissHorde(creature);
    std::lock_guard<std::mutex> g(_lock);
    _tracked.erase(creature->GetGUID());
    _rank.erase(creature->GetGUID());
}

uint8 BattlemonOverworld::RankOf(ObjectGuid guid) const
{
    std::lock_guard<std::mutex> g(_lock);
    auto it = _rank.find(guid);
    return it == _rank.end() ? RANK_NORMAL : it->second;
}

float BattlemonOverworld::RankScale(ObjectGuid guid) const
{
    uint8 const rank = RankOf(guid);
    return rank == RANK_RAID ? sBattlemonRaids->GetSettings().scale : rank == RANK_BOSS ? _bossScale
        : rank == RANK_ALPHA ? _alphaScale : 1.0f;
}

// Fixed Boss spots: one spawn id in BossSpotEvery, by a hash so they spread over the world and never move.
bool BattlemonOverworld::IsBossSpot(ObjectGuid::LowType spawnId) const
{
    if (!spawnId || !_bossSpotEvery)
        return false;
    uint64 h = uint64(spawnId) * 0x9E3779B97F4A7C15ull;
    h ^= h >> 31;
    return h % _bossSpotEvery == 0;
}

void BattlemonOverworld::OnDefeated(Creature* creature)
{
    if (!creature)
        return;
    std::lock_guard<std::mutex> g(_lock);
    auto it = _rank.find(creature->GetGUID());
    if (it != _rank.end() && it->second == RANK_BOSS && creature->GetSpawnId())
        _bossDownUntil[creature->GetSpawnId()] = static_cast<uint32>(time(nullptr)) + _bossRespawnHours * HOUR;
}

void BattlemonOverworld::SummonHorde(Creature* leader, uint32 formId, uint32 level)
{
    uint32 const entry = BattlemonOverworldIds::FormEntry(formId);
    if (!sObjectMgr->GetCreatureTemplate(entry))
        return;
    uint32 const extra = urand(_hordeMin, _hordeMax) - 1;
    uint32 const lifeMs = std::max<uint32>(RandomRefreshMs(), 60 * IN_MILLISECONDS);
    std::vector<ObjectGuid> pack;
    for (uint32 i = 0; i < extra; ++i)
    {
        float const angle = frand(0.0f, 2.0f * float(M_PI));
        float const dist = frand(3.0f, 7.0f);
        float x = leader->GetPositionX() + dist * std::cos(angle);
        float y = leader->GetPositionY() + dist * std::sin(angle);
        float z = leader->GetPositionZ();
        leader->UpdateAllowedPositionZ(x, y, z);
        TempSummon* member = leader->SummonCreature(entry, x, y, z, angle, TEMPSUMMON_TIMED_DESPAWN, lifeMs);
        if (!member)
            continue;
        ApplyLook(member, formId, false, 0.0f, -1.0f, -1.0f);
        member->SetLevel(std::max<uint32>(1, level - urand(0, 2)));
        member->SetNpcFlag(UNIT_NPC_FLAG_GOSSIP);
        member->SetUnitFlag(UNIT_FLAG_NON_ATTACKABLE);
        member->SetUnitFlag(UNIT_FLAG_IMMUNE_TO_PC);
        member->SetFaction(35);
        member->GetMotionMaster()->MoveRandom(4.0f);
        pack.push_back(member->GetGUID());
    }
    std::lock_guard<std::mutex> g(_lock);
    _hordes[leader->GetGUID()] = std::move(pack);
}

void BattlemonOverworld::DismissHorde(Creature* leader)
{
    std::vector<ObjectGuid> pack;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _hordes.find(leader->GetGUID());
        if (it == _hordes.end())
            return;
        pack = std::move(it->second);
        _hordes.erase(it);
    }
    if (Map* map = leader->GetMap())
        for (ObjectGuid const& guid : pack)
            if (Creature* member = map->GetCreature(guid))
                if (!member->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE)) // one in a battle stays until it ends
                    member->DespawnOrUnsummon();
}
