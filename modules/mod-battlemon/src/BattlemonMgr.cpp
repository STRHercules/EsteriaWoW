#include "BattlemonNpcTrainers.h"
#include "LegacyMgr.h"
#include "BattlemonChat.h"
#include "BattlemonTuning.h"
#include "BattlemonTrainerProgression.h"
#include "BattlemonMgr.h"
#include "BattlemonRaid.h"
#include "BattlemonRaidRules.h"
#include "BattlemonCenter.h"
#include "BattlemonFollower.h"
#include "BattlemonHeldItems.h"
#include "BattlemonStatRules.h"
#include "BattlemonMoveSlots.h"
#include "BattlemonSpawns.h"
#include "BattlemonSql.h"
#include "BattlemonTrade.h"
#include "BattlemonAuction.h"
#include "BattlemonDexNav.h"
#include "BattlemonTms.h"
#include "BattlemonModelCatalog.h"
#include "BattlemonMega.h"
#include "BattlemonBattle.h"
#include "BattlemonSidecarServer.h"
#include "BattlemonBall.h"
#include "BattlemonWild.h"
#include "BattlemonOverworld.h"
#include "Containers.h"
#include "BattlemonProgress.h"
#include "AchievementMgr.h"
#include "DBCStores.h"
#include "Weather.h"

#include "CharacterCache.h"
#include "DBCStores.h"

#include "Chat.h"
#include "Config.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "Map.h"
#include "GameObject.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "Random.h"
#include "SharedDefines.h"
#include "Timer.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <array>
#include <bit>
#include <ctime>
#include <cstdlib>
#include <iterator>
#include <cctype>
#include <sstream>
#include <unordered_set>

// Column list shared by INSERT and the owned-row SELECTs; ReadIndividual reads them in this order.
#define BM_IND_COLS \
    "iv_hp, iv_atk, iv_def, iv_spa, iv_spd, iv_spe, " \
    "ev_hp, ev_atk, ev_def, ev_spa, ev_spd, ev_spe, nature, ability_slot, ot_guid, " \
    "friendship, hyper_mask, pokerus, pokerus_until, pp_ups, height_scalar, weight_scalar"

namespace
{
// BM_IND_COLS is always the last thing selected, so find it from the end of the row.
void ReadIndividual(ResultSet const& result, BattlemonStats::Individual& ind)
{
    constexpr uint32 colCount = 2 * BattlemonStats::Stat::COUNT + 10;
    Field const* f = result.Fetch() + (result.GetFieldCount() - colCount);
    for (uint32 i = 0; i < BattlemonStats::Stat::COUNT; ++i)
    {
        ind.iv[i] = f[i].Get<uint8>();
        ind.ev[i] = f[BattlemonStats::Stat::COUNT + i].Get<uint16>();
    }
    ind.nature = f[2 * BattlemonStats::Stat::COUNT].Get<uint8>();
    ind.abilitySlot = f[2 * BattlemonStats::Stat::COUNT + 1].Get<uint8>();
    ind.otGuid = f[2 * BattlemonStats::Stat::COUNT + 2].Get<uint32>();
    ind.friendship = f[2 * BattlemonStats::Stat::COUNT + 3].Get<uint8>();
    ind.hyper = f[2 * BattlemonStats::Stat::COUNT + 4].Get<uint8>();
    ind.pokerus = f[2 * BattlemonStats::Stat::COUNT + 5].Get<uint8>();
    ind.pokerusUntil = f[2 * BattlemonStats::Stat::COUNT + 6].Get<uint32>();
    ind.ppUps = f[2 * BattlemonStats::Stat::COUNT + 7].Get<uint8>();
    ind.heightScalar = f[2 * BattlemonStats::Stat::COUNT + 8].Get<uint8>();
    ind.weightScalar = f[2 * BattlemonStats::Stat::COUNT + 9].Get<uint8>();
    // An infection that has run out is a cure.
    if (ind.pokerus == 1 && ind.pokerusUntil <= static_cast<uint32>(GameTime::GetGameTime().count()))
        ind.pokerus = 2;
}
// PP Ups belong to a move, not a slot: when moves are rewritten each slot keeps the PP Ups of the move now in it.
uint8 RemapPpUps(std::string const (&before)[4], uint8 mask, std::string const (&after)[4])
{
    uint8 out = 0;
    for (int to = 0; to < 4; ++to)
        for (int from = 0; from < 4 && !after[to].empty(); ++from)
            if (before[from] == after[to])
                out |= static_cast<uint8>(((mask >> (2 * from)) & 3) << (2 * to));
    return out;
}
} // namespace

namespace
{
    // National Dex ids: legendaries + mythicals (through Gen 9). Ultra Beasts stay in the normal pool.
    constexpr uint32 kLegendarySpecies[] = {
        144, 145, 146, 150, 151,
        243, 244, 245, 249, 250, 251,
        377, 378, 379, 380, 381, 382, 383, 384, 385, 386,
        480, 481, 482, 483, 484, 485, 486, 487, 488, 489, 490, 491, 492, 493,
        494, 638, 639, 640, 641, 642, 643, 644, 645, 646, 647, 648, 649,
        716, 717, 718, 719, 720, 721,
        785, 786, 787, 788, 789, 790, 791, 792, 800, 801, 802, 807, 808, 809,
        888, 889, 890, 891, 892, 893, 894, 895, 896, 897, 898, 905,
        1001, 1002, 1003, 1004, 1007, 1008, 1014, 1015, 1016, 1017, 1020, 1021, 1022, 1023, 1024, 1025
    };

    // Grass/fire/water starter lines (all three stages), gens 1-9.
    constexpr uint32 kStarterSpecies[] = {
        1, 2, 3, 4, 5, 6, 7, 8, 9,
        152, 153, 154, 155, 156, 157, 158, 159, 160,
        252, 253, 254, 255, 256, 257, 258, 259, 260,
        387, 388, 389, 390, 391, 392, 393, 394, 395,
        495, 496, 497, 498, 499, 500, 501, 502, 503,
        650, 651, 652, 653, 654, 655, 656, 657, 658,
        722, 723, 724, 725, 726, 727, 728, 729, 730,
        810, 811, 812, 813, 814, 815, 816, 817, 818,
        906, 907, 908, 909, 910, 911, 912, 913, 914
    };

    std::unordered_set<uint32> const kLegendarySet(std::begin(kLegendarySpecies), std::end(kLegendarySpecies));
    std::unordered_set<uint32> const kStarterSet(std::begin(kStarterSpecies), std::end(kStarterSpecies));

    bool IsLegendarySpecies(uint32 id)
    {
        return kLegendarySet.count(id) != 0;
    }

    bool IsStarterSpecies(uint32 id)
    {
        return kStarterSet.count(id) != 0;
    }

    BattlemonForm const* PickForm(std::vector<uint32> const& ids,
                                  std::unordered_map<uint32, BattlemonForm> const& forms)
    {
        if (ids.empty())
            return nullptr;
        uint32 id = ids[urand(0, static_cast<uint32>(ids.size() - 1))];
        auto it = forms.find(id);
        return it == forms.end() ? nullptr : &it->second;
    }

    std::vector<std::string> Split(std::string const& s, char delim)
    {
        std::vector<std::string> out;
        std::string cur;
        for (char c : s)
        {
            if (c == delim)
            {
                out.push_back(cur);
                cur.clear();
            }
            else
                cur.push_back(c);
        }
        out.push_back(cur);
        return out;
    }

    std::string MoveName(BattlemonBattler const& b, int i)
    {
        // Transform and Mimic only last the battle: save the moves it came in with (a Sketch is written there too).
        if (!b.movesOrigin.empty())
            return i < static_cast<int>(b.movesOrigin.size()) && b.movesOrigin[i].def
                ? b.movesOrigin[i].def->internalName : "";
        if (i < static_cast<int>(b.moves.size()) && b.moves[i].def)
            return b.moves[i].def->internalName;
        return "";
    }

    // The item catalog carries a heal amount but nothing that says which
    // condition a spray lifts, so the mapping lives here. Cure-only items have
    // a null heal_amount, which is why they used to be refused outright.
    BmStatus CureFor(std::string const& item)
    {
        if (item == "AWAKENING" || item == "CHESTOBERRY" || item == "BLUEFLUTE")
            return BmStatus::SLP;
        if (item == "ANTIDOTE" || item == "PECHABERRY")
            return BmStatus::PSN;
        if (item == "BURNHEAL" || item == "RAWSTBERRY")
            return BmStatus::BRN;
        if (item == "PARALYZEHEAL" || item == "PARLYZHEAL" || item == "CHERIBERRY")
            return BmStatus::PAR;
        if (item == "ICEHEAL" || item == "ASPEARBERRY")
            return BmStatus::FRZ;
        return BmStatus::None;
    }

    bool CuresEverything(std::string const& item)
    {
        return item == "FULLHEAL" || item == "FULLRESTORE" || item == "LUMBERRY"
            || item == "HEALPOWDER" || item == "LAVACOOKIE" || item == "OLDGATEAU"
            || item == "CASTELIACONE" || item == "LUMIOSEGALETTE" || item == "SHALOURSABLE"
            || item == "BIGMALASADA" || item == "PEWTERCRUNCHIES" || item == "RAGECANDYBAR";
    }

    // X items raise one stat of the Pokemon that is out by two stages (Gen 7+).
    bool XItemStat(std::string const& item, BmStat& stat)
    {
        if (item == "XATTACK")
            stat = BmStat::Atk;
        else if (item == "XDEFENSE")
            stat = BmStat::Def;
        else if (item == "XSPATK")
            stat = BmStat::Spa;
        else if (item == "XSPDEF")
            stat = BmStat::Spd;
        else if (item == "XSPEED")
            stat = BmStat::Spe;
        else if (item == "XACCURACY")
            stat = BmStat::Acc;
        else
            return false;
        return true;
    }

    bool IsReviveItem(std::string const& item)
    {
        return item == "REVIVE" || item == "MAXREVIVE" || item == "REVIVALHERB";
    }
}

BattlemonMgr* BattlemonMgr::instance()
{
    static BattlemonMgr inst;
    return &inst;
}

uint32 BattlemonMgr::NowSeconds() const
{
    return static_cast<uint32>(GameTime::GetGameTime().count());
}

void BattlemonMgr::LoadConfig()
{
    _enabled = BattlemonTuning::Option<bool>("Battlemon.Enable", true);
    _announce = BattlemonTuning::Option<bool>("Battlemon.Announce", true);
    _grantToBots = BattlemonTuning::Option<bool>("Battlemon.GrantToBots", false);
    _starterSpecies = BattlemonTuning::Option<uint32>("Battlemon.StarterSpecies", 25);
    _starterLevel = BattlemonTuning::Option<uint32>("Battlemon.StarterLevel", 1);
    _encounterCooldown = BattlemonTuning::Option<uint32>("Battlemon.EncounterCooldown", 300);
    _catchChance = BattlemonTuning::Option<float>("Battlemon.CatchChance", 0.5f);
    _dailyBalls = BattlemonTuning::Option<uint32>("Battlemon.DailyBalls", 5);
    _winBalls = BattlemonTuning::Option<uint32>("Battlemon.WinBalls", 1);
    _bagMaxStack = BattlemonTuning::Option<uint32>("Battlemon.BagMaxStack", 99);
    // 0: no limit, throw for as long as there are balls.
    _catchThrows = static_cast<uint8>(BattlemonTuning::Option<uint32>("Battlemon.CatchThrows", 0));
    _wildDoubleChance = std::min<uint32>(100, BattlemonTuning::Option<uint32>("Battlemon.WildDoubleChance", 10));
    _weightLegendary = BattlemonTuning::Option<uint32>("Battlemon.EncounterLegendary", 1);
    _weightStarter = BattlemonTuning::Option<uint32>("Battlemon.EncounterStarter", 5);
    _weightNormal = BattlemonTuning::Option<uint32>("Battlemon.EncounterNormal", 94);
    _winPoints = BattlemonTuning::Option<uint32>("Battlemon.WinPoints", 10);
    _shinyEvery = BattlemonTuning::Option<uint32>("Battlemon.ShinyEvery", 10);
    _pokerusOdds = BattlemonTuning::Option<uint32>("Battlemon.PokerusOdds", 21845);
    _hyperTrainLevel = std::clamp<uint32>(BattlemonTuning::Option<uint32>("Battlemon.HyperTrainLevel", 50), 1, 100);
    _tutorMoveCost = BattlemonTuning::Option<uint32>("Battlemon.TutorMoveCost", 25);
    _breedEnable = BattlemonTuning::Option<bool>("Battlemon.Breeding.Enable", true);
    _breedInterval = std::max<uint32>(1, BattlemonTuning::Option<uint32>("Battlemon.Breeding.EggIntervalSeconds", 900));
    _breedMaxEggs = std::clamp<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Breeding.MaxEggs", 6), 1, 10);
    _blackoutMoneyMul = std::min<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Blackout.MoneyMultiplier", 10), 1000);
    _blackoutPointsPct = std::min<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Blackout.PointsPercent", 5), 100);
    _yardsPerStep = std::clamp(BattlemonTuning::Option<float>("Battlemon.Breeding.YardsPerStep", 1.0f), 0.1f, 10.0f);
    _penMinHours = std::clamp(BattlemonTuning::Option<float>("Battlemon.Breeding.PenMinHours", 1.0f), 0.01f, 48.0f);
    _penMaxHours = std::clamp(BattlemonTuning::Option<float>("Battlemon.Breeding.PenMaxHours", 6.0f), _penMinHours, 72.0f);
    _penMaxEggs = std::clamp<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Breeding.PenMaxEggs", 3), 1, 10);
    _walkFriendshipYards = BattlemonTuning::Option<uint32>("Battlemon.WalkFriendshipYards", 128);
    _hatchTimePercent = std::clamp<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Breeding.HatchTimePercent", 100), 1, 1000);
    _hatchLevel = std::clamp<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Breeding.HatchLevel", 1), 1, 100);
    _faintReviveHours = BattlemonTuning::Option<uint32>("Battlemon.FaintReviveHours", 1);
    _greatBallMult = BattlemonTuning::Option<float>("Battlemon.GreatBallMult", 1.5f);
    _ultraBallMult = BattlemonTuning::Option<float>("Battlemon.UltraBallMult", 2.0f);
    _badgeCap = BattlemonTuning::Option<bool>("Battlemon.Badges.LevelCap", true);
    _obedience = BattlemonTuning::Option<bool>("Battlemon.Badges.Obedience", true);
    _leagueCarry = BattlemonTuning::Option<bool>("Battlemon.League.CarryDamage", true);
    _rematchMinutes = BattlemonTuning::Option<uint32>("Battlemon.Trainers.RematchMinutes", 60);
    if (_starterLevel < 1)
        _starterLevel = 1;
    if (_starterLevel > 100)
        _starterLevel = 100;
    if (_catchChance < 0.f)
        _catchChance = 0.f;
    if (_catchChance > 1.f)
        _catchChance = 1.f;
    if (_bagMaxStack < 1)
        _bagMaxStack = 1;
    if (_bagMaxStack > 999)
        _bagMaxStack = 999;
    if (_catchThrows > 10)
        _catchThrows = 10;
}

void BattlemonMgr::LoadCatalog()
{
    if (_extension)
        _extension->OnCatalogReload();
    _species.clear();
    _forms.clear();
    _moves.clear();
    _learnsets.clear();
    _tutorMoves.clear();
    _eggMoves.clear();
    _formMoves.clear();
    _items.clear();
    _shop.clear();
    _typeChart.clear();
    _formIds.clear();
    _legendaryFormIds.clear();
    _starterFormIds.clear();
    _normalFormIds.clear();
    _starterFormId = 0;

    if (QueryResult result = WorldDatabase.Query(
            "SELECT id, internal_name, name, type1, type2, hp, atk, def, spa, spd, spe, "
            "gender_ratio, growth_rate, base_exp, sprite, ability1, ability2, hidden_ability, "
            "catch_rate, evolutions, egg_groups, hatch_steps, weight, happiness FROM battlemon_species"))
    {
        do
        {
            Field* f = result->Fetch();
            BattlemonSpecies s;
            s.id = f[0].Get<uint32>();
            s.internalName = f[1].Get<std::string>();
            s.name = f[2].Get<std::string>();
            s.type1 = f[3].Get<std::string>();
            s.type2 = f[4].IsNull() ? "" : f[4].Get<std::string>();
            s.hp = f[5].Get<uint32>();
            s.atk = f[6].Get<uint32>();
            s.def = f[7].Get<uint32>();
            s.spa = f[8].Get<uint32>();
            s.spd = f[9].Get<uint32>();
            s.spe = f[10].Get<uint32>();
            s.genderRatio = f[11].IsNull() ? "Female50Percent" : f[11].Get<std::string>();
            s.growthRate = f[12].IsNull() ? "Medium" : f[12].Get<std::string>();
            s.baseExp = f[13].Get<uint32>();
            s.sprite = f[14].IsNull() ? "" : f[14].Get<std::string>();
            s.ability1 = f[15].IsNull() ? "" : f[15].Get<std::string>();
            s.ability2 = f[16].IsNull() ? "" : f[16].Get<std::string>();
            s.hiddenAbility = f[17].IsNull() ? "" : f[17].Get<std::string>();
            s.catchRate = f[18].IsNull() ? 0 : f[18].Get<uint32>();
            s.evolutions = f[19].IsNull() ? "" : f[19].Get<std::string>();
            s.eggGroups = f[20].IsNull() ? "" : f[20].Get<std::string>();
            s.hatchSteps = f[21].IsNull() ? 5120 : f[21].Get<uint32>();
            s.weight = f[22].IsNull() ? 1.0f : std::max(0.1f, f[22].Get<float>());
            s.baseHappiness = f[23].IsNull() ? 70u : std::min<uint32>(255, f[23].Get<uint32>());
            _species[s.id] = s;
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT species_id, ev_hp, ev_atk, ev_def, ev_spa, ev_spd, ev_spe FROM battlemon_species_ev"))
    {
        do
        {
            Field* f = result->Fetch();
            auto it = _species.find(f[0].Get<uint32>());
            if (it == _species.end())
                continue;
            for (uint32 i = 0; i < BattlemonStats::Stat::COUNT; ++i)
                it->second.evYield[i] = f[1 + i].Get<uint8>();
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT id, species_id, sprite, variant, name, back_sprite FROM battlemon_forms"))
    {
        do
        {
            Field* f = result->Fetch();
            BattlemonForm form;
            form.id = f[0].Get<uint32>();
            form.speciesId = f[1].Get<uint32>();
            form.sprite = f[2].Get<std::string>();
            form.variant = f[3].IsNull() ? "" : f[3].Get<std::string>();
            form.name = f[4].Get<std::string>();
            form.backSprite = f[5].IsNull() ? form.sprite : f[5].Get<std::string>();
            if (!BattlemonModels::Find(form.id, false) && !BattlemonModels::Find(form.id, true))
                continue;
            _forms[form.id] = form;
            _formIds.push_back(form.id);
            // Mega forms are only reached by Mega Evolving in battle: never a random spawn.
            if (BattlemonMega::IsMegaForm(form.name))
                continue;
            if (IsLegendarySpecies(form.speciesId))
                _legendaryFormIds.push_back(form.id);
            else if (IsStarterSpecies(form.speciesId))
                _starterFormIds.push_back(form.id);
            else
                _normalFormIds.push_back(form.id);
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT id, internal_name, name, type, move_category, power, accuracy, pp, priority, "
            "function_code, flags, effect_chance, target FROM battlemon_moves"))
    {
        do
        {
            Field* f = result->Fetch();
            BattlemonMoveDef m;
            m.id = f[0].Get<uint32>();
            m.internalName = f[1].Get<std::string>();
            m.name = f[2].Get<std::string>();
            m.type = f[3].Get<std::string>();
            m.category = f[4].Get<std::string>();
            m.power = f[5].IsNull() ? 0 : f[5].Get<int32>();
            m.accuracy = f[6].IsNull() ? 100 : f[6].Get<int32>();
            m.pp = f[7].IsNull() ? 5 : f[7].Get<int32>();
            m.priority = f[8].Get<int32>();
            m.functionCode = f[9].IsNull() ? "None" : f[9].Get<std::string>();
            m.flags = f[10].IsNull() ? "" : f[10].Get<std::string>();
            m.effectChance = f[11].IsNull() ? 0 : f[11].Get<int32>();
            m.target = f[12].IsNull() ? "" : f[12].Get<std::string>();
            _moves[m.internalName] = m;
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT species_id, level, move_internal_name FROM battlemon_species_moves ORDER BY species_id, id"))
    {
        do
        {
            Field* f = result->Fetch();
            BattlemonLearn l;
            uint32 sid = f[0].Get<uint32>();
            l.level = f[1].Get<uint32>();
            l.moveInternal = f[2].Get<std::string>();
            _learnsets[sid].push_back(l);
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT species_id, move_internal_name FROM battlemon_species_egg_moves ORDER BY species_id, move_internal_name"))
    {
        do
        {
            Field* f = result->Fetch();
            _eggMoves[f[0].Get<uint32>()].push_back(f[1].Get<std::string>());
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT species_id, move_internal_name FROM battlemon_species_tutor_moves ORDER BY species_id, id"))
    {
        do
        {
            Field* f = result->Fetch();
            _tutorMoves[f[0].Get<uint32>()].push_back(f[1].Get<std::string>());
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT form_id, method, level, move_internal_name FROM battlemon_form_moves ORDER BY form_id, id"))
    {
        do
        {
            Field* f = result->Fetch();
            BattlemonFormMoves& fm = _formMoves[f[0].Get<uint32>()];
            if (f[1].Get<std::string>() == "tutor")
                fm.tutor.push_back(f[3].Get<std::string>());
            else
            {
                BattlemonLearn l;
                l.level = f[2].Get<uint32>();
                l.moveInternal = f[3].Get<std::string>();
                fm.levelUp.push_back(l);
            }
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT internal_name, name, battle_use, heal_amount, pocket, id FROM battlemon_items"))
    {
        do
        {
            Field* f = result->Fetch();
            BattlemonItemDef item;
            item.internalName = f[0].Get<std::string>();
            item.name = f[1].Get<std::string>();
            item.battleUse = f[2].IsNull() ? "" : f[2].Get<std::string>();
            item.healAmount = f[3].IsNull() ? "" : f[3].Get<std::string>();
            item.pocket = f[4].IsNull() ? 0 : f[4].Get<uint32>();
            item.id = f[5].Get<uint32>();
            _items[item.internalName] = item;
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT item_internal_name, cost, sort_order FROM battlemon_shop ORDER BY sort_order, item_internal_name"))
    {
        do
        {
            Field* f = result->Fetch();
            BattlemonShopEntry entry;
            entry.itemInternal = f[0].Get<std::string>();
            entry.cost = f[1].Get<uint32>();
            entry.sortOrder = f[2].Get<uint32>();
            if (_items.count(entry.itemInternal))
                _shop.push_back(entry);
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query(
            "SELECT attacker, defender, multiplier FROM battlemon_type_chart"))
    {
        do
        {
            Field* f = result->Fetch();
            _typeChart[f[0].Get<std::string>()][f[1].Get<std::string>()] = f[2].Get<float>();
        } while (result->NextRow());
    }

    BattlemonForm const* starter = GetStarterForm();
    _starterFormId = starter ? starter->id : 0;

    BuildEvolutionItems();
    sBattlemonSpawns->Load(_weightLegendary, _weightStarter, _weightNormal);
    LoadTrainers();

    LOG_INFO("module", "Battlemon: catalog {} species, {} forms ({} legendary, {} starter, {} normal), {} moves",
             _species.size(), _forms.size(), _legendaryFormIds.size(), _starterFormIds.size(),
             _normalFormIds.size(), _moves.size());
}

bool BattlemonMgr::ShouldHandle(Player* player) const
{
    if (!_enabled || !player || !player->GetSession())
        return false;
    if (player->GetSession()->IsBot() && !_grantToBots)
        return false;
    return true;
}

BattlemonSpecies const* BattlemonMgr::GetSpecies(uint32 id) const
{
    auto it = _species.find(id);
    return it == _species.end() ? nullptr : &it->second;
}

BattlemonForm const* BattlemonMgr::GetBattlemonForm(uint32 id) const
{
    auto it = _forms.find(id);
    return it == _forms.end() ? nullptr : &it->second;
}

BattlemonForm const* BattlemonMgr::GetStarterForm() const
{
    BattlemonForm const* fallback = nullptr;
    for (auto const& pair : _forms)
    {
        if (pair.second.speciesId != _starterSpecies)
            continue;
        if (!fallback)
            fallback = &pair.second;
        if (pair.second.variant.empty())
            return &pair.second;
    }
    return fallback;
}

BattlemonMoveDef const* BattlemonMgr::GetMove(std::string const& internal) const
{
    auto it = _moves.find(internal);
    return it == _moves.end() ? nullptr : &it->second;
}

BattlemonForm const* BattlemonMgr::FindForm(uint32 speciesId, std::string const& name) const
{
    for (auto const& entry : _forms)
        if (entry.second.speciesId == speciesId && entry.second.name == name)
            return &entry.second;
    return nullptr;
}

namespace
{
// The Mega form a follower of this row may show, or null (no Mega, a regional form, or no model loaded).
BattlemonForm const* FollowerMegaForm(BattlemonMgr const& mgr, BattlemonOwned const& row)
{
    BattlemonSpecies const* species = mgr.GetSpecies(row.speciesId);
    BattlemonForm const* form = mgr.GetBattlemonForm(row.formId);
    std::string const name = form ? form->name : "";
    if (!species || name.rfind("Alolan ", 0) == 0 || name.rfind("Galarian ", 0) == 0
        || name.rfind("Hisuian ", 0) == 0 || name.rfind("Paldean ", 0) == 0)
        return nullptr;
    BattlemonMega::Entry const* mega = BattlemonMega::ForSpecies(species->internalName, row.heldItem);
    return mega ? mgr.FindForm(row.speciesId, mega->form) : nullptr;
}
} // namespace

uint32 BattlemonMgr::FollowerForm(BattlemonOwned const& row) const
{
    BattlemonForm const* mega = FollowerMegaForm(*this, row);
    if (!mega || !CharacterDatabase.Query("SELECT 1 FROM battlemon_follow_mega WHERE owned_id = {}", row.id))
        return row.formId;
    return mega->id;
}

void BattlemonMgr::ToggleFollowMega(Player* player, uint32 ownedId)
{
    BattlemonOwned const row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != SessionLowGuid(player))
        return;
    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const name = !row.nickname.empty() ? row.nickname : form ? form->name : "That Pokemon";
    BattlemonForm const* mega = FollowerMegaForm(*this, row);
    if (!mega)
    {
        SendAddon(player, "BM\tMSG\t" + name + " has no Mega form to show.");
        return;
    }
    bool const on = !CharacterDatabase.Query("SELECT 1 FROM battlemon_follow_mega WHERE owned_id = {}", row.id);
    if (on)
        CharacterDatabase.DirectExecute("INSERT IGNORE INTO battlemon_follow_mega (owned_id) VALUES ({})", row.id);
    else
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_follow_mega WHERE owned_id = {}", row.id);
    SendAddon(player, "BM\tMSG\t" + name + (on ? " will follow you as " + mega->name + "."
                                                 : " will follow you in its usual form."));
    // A follower that is out now changes at once (Choose despawns it; the next tick summons the new look).
    if (sBattlemonFollower->Chosen(player) == row.id)
        sBattlemonFollower->Choose(player, row.id);
}

BattlemonForm const* BattlemonMgr::RandomForm() const
{
    if (_formIds.empty())
        return GetStarterForm();

    uint32 const legendaryW = _legendaryFormIds.empty() ? 0 : _weightLegendary;
    uint32 const starterW = _starterFormIds.empty() ? 0 : _weightStarter;
    uint32 const normalW = _normalFormIds.empty() ? 0 : _weightNormal;
    uint32 const total = legendaryW + starterW + normalW;
    if (total == 0)
        return PickForm(_normalFormIds, _forms) ? PickForm(_normalFormIds, _forms) : GetStarterForm();

    uint32 const roll = urand(1, total);
    BattlemonForm const* picked = nullptr;
    if (roll <= legendaryW)
        picked = PickForm(_legendaryFormIds, _forms);
    else if (roll <= legendaryW + starterW)
        picked = PickForm(_starterFormIds, _forms);
    else
        picked = PickForm(_normalFormIds, _forms);

    if (!picked)
        picked = PickForm(_normalFormIds, _forms);
    if (!picked)
        picked = GetStarterForm();
    return picked;
}

BattlemonForm const* BattlemonMgr::PickWildForm() const
{
    return RandomForm();
}

BattlemonForm const* BattlemonMgr::PickWildForm(uint32 zoneId, uint32 level, Map* map, bool wildRules,
                                                BattlemonWild::Habitat habitat) const
{
    BattlemonSpawns::Conditions wild;
    wild.habitat = habitat;
    if (wildRules)
    {
        wild.period = BattlemonWild::PeriodOf(GameTime::GetWorldHour());
        // Only zones with weather data have weather; the map is the caller's own (its thread), never another's.
        if (Weather* weather = map ? map->GetOrGenerateZoneDefaultWeather(zoneId) : nullptr)
            wild.weather = BattlemonWild::WeatherBits(weather->GetState());
    }
    bool const conditions = wildRules || habitat != BattlemonWild::Habitat::ANY;
    if (BattlemonForm const* form = sBattlemonSpawns->PickForm(zoneId, level, conditions ? &wild : nullptr))
        return form;
    return RandomForm();
}

// The settings the server acts on: default and highest value. Anything else in an OPTION line is ignored.
struct BmOptionSpec
{
    char const* name;
    int32 fallback;
    int32 max;
};
static constexpr BmOptionSpec BmOptions[] = {
    { "expshare", 1, 1 },    // Gen 6+ party-wide Exp. Share, on by default as in the games
    { "battlespeed", 0, 2 }, // battle playback: 0 normal, 1 fast, 2 fastest (BattlemonBattles::SpeedFactor)
    { "battlestyle", 0, 1 }, // 0 Set, 1 Shift: offered a switch when a trainer sends out its next Pokemon
    { "rideland", 0, INT32_MAX }, // the owned id each action bar ride button summons (0: a random one of its kind)
    { "ridesurf", 0, INT32_MAX },
    { "ridefly", 0, INT32_MAX },
};

static BmOptionSpec const* FindOption(std::string const& name)
{
    for (BmOptionSpec const& spec : BmOptions)
        if (name == spec.name)
            return &spec;
    return nullptr;
}

int32 BattlemonMgr::GetOption(uint32 guid, std::string const& name) const
{
    BmOptionSpec const* spec = FindOption(name);
    if (!spec)
        return 0;
    std::string const key = std::to_string(guid) + ":" + name;
    {
        std::lock_guard<std::mutex> g(_optionLock);
        if (auto it = _optionCache.find(key); it != _optionCache.end())
            return it->second;
    }
    int32 value = spec->fallback;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT value FROM battlemon_option WHERE guid = {} AND name = '{}'", guid, spec->name))
        value = std::clamp(result->Fetch()[0].Get<int32>(), 0, spec->max);
    std::lock_guard<std::mutex> g(_optionLock);
    _optionCache[key] = value;
    return value;
}

void BattlemonMgr::SetOption(uint32 guid, std::string const& name, int32 value)
{
    BmOptionSpec const* spec = FindOption(name);
    if (!spec)
        return;
    value = std::clamp(value, 0, spec->max);
    CharacterDatabase.Execute("REPLACE INTO battlemon_option (guid, name, value) VALUES ({}, '{}', {})", guid,
                              spec->name, value);
    std::lock_guard<std::mutex> g(_optionLock);
    _optionCache[std::to_string(guid) + ":" + name] = value;
}

void BattlemonMgr::SendOptions(Player* player)
{
    uint32 const guid = SessionLowGuid(player);
    for (BmOptionSpec const& spec : BmOptions)
        SendAddon(player, std::string("BM\tOPTION\t") + spec.name + "\t" + std::to_string(GetOption(guid, spec.name)));
}

std::string BattlemonMgr::LevelUpLine(BattlemonOwned const& before, BattlemonOwned const& after) const
{
    BattlemonBattler const a = MakeBattler(before);
    BattlemonBattler const b = MakeBattler(after);
    return Acore::StringFormat("BM\tLEVELUP\t{}\t{}\t{}\t{}\t{},{},{},{},{},{}\t{},{},{},{},{},{}", after.formId, b.name,
                               before.level, after.level, a.maxHp, a.atk, a.def, a.spa, a.spd, a.spe, b.maxHp, b.atk,
                               b.def, b.spa, b.spd, b.spe);
}

void BattlemonMgr::ApplyWildRank(BattlemonBattler& foe, uint8 rank) const
{
    if (!rank)
        return;
    foe.wildRank = rank;
    // An Alpha has three perfect IVs, a Boss all six; both stand at the top of the size range.
    std::vector<uint8> order = { 0, 1, 2, 3, 4, 5 };
    Acore::Containers::RandomShuffle(order);
    for (uint8 i = 0; i < (rank == 2 ? 6 : 3); ++i)
        foe.ind.iv[order[i]] = BattlemonStats::MAX_IV;
    foe.ind.heightScalar = 255;
    ApplyStats(foe);
    float const mul = rank == 2 ? 1.25f : 1.1f;
    foe.atk = static_cast<uint32>(foe.atk * mul);
    foe.def = static_cast<uint32>(foe.def * mul);
    foe.spa = static_cast<uint32>(foe.spa * mul);
    foe.spd = static_cast<uint32>(foe.spd * mul);
    foe.spe = static_cast<uint32>(foe.spe * mul);
    if (rank == 2)
        foe.maxHp *= 2; // a Boss takes twice the beating
    foe.hp = foe.maxHp;
}

void BattlemonMgr::CarryOverworldWeather(BmCtx& ctx, Player* player) const
{
    if (!ctx.enc || !player || !player->IsInWorld())
        return;
    Weather* weather = player->GetMap()->GetOrGenerateZoneDefaultWeather(player->GetZoneId());
    uint16 const bits = weather ? BattlemonWild::WeatherBits(weather->GetState()) : 0;
    BmWeather const w = (bits & BattlemonWild::W_RAIN) ? BmWeather::Rain
        : (bits & BattlemonWild::W_SNOW) ? BmWeather::Hail
        : (bits & BattlemonWild::W_SAND) ? BmWeather::Sand : BmWeather::None;
    if (w == BmWeather::None)
        return;
    ctx.enc->weather = w;
    ctx.enc->weatherTurns = 255; // lasts the whole battle unless a move or ability replaces it
    BmMsg(ctx, w == BmWeather::Rain ? "It is raining." : w == BmWeather::Hail ? "It is snowing."
                                                                              : "A sandstorm is raging.");
}

uint32 BattlemonMgr::SpawnClass(uint32 speciesId) const
{
    return IsLegendarySpecies(speciesId) ? 2u : IsStarterSpecies(speciesId) ? 1u : 0u;
}

bool BattlemonMgr::RollSpawnShiny() const
{
    if (!_shinyEvery)
        return false;
    return urand(1, _shinyEvery) == 1;
}

bool BattlemonMgr::RollShinyRolls(uint32 rolls) const
{
    for (uint32 i = 0; i < rolls; ++i)
        if (RollSpawnShiny())
            return true;
    return false;
}

bool BattlemonMgr::HasShinyCharm(uint32 guid) const
{
    return guid && BagCount(guid, "SHINYCHARM") > 0;
}

std::pair<uint32, uint32> BattlemonMgr::DexProgress(uint32 guid) const
{
    std::vector<uint32> const wanted = sBattlemonSpawns->CharmSpecies();
    std::unordered_set<uint32> owned;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT DISTINCT species_id FROM battlemon_owned WHERE guid = {}", guid))
        do
            owned.insert(result->Fetch()[0].Get<uint32>());
        while (result->NextRow());
    uint32 have = 0;
    for (uint32 id : wanted)
        have += owned.count(id) ? 1 : 0;
    return { have, static_cast<uint32>(wanted.size()) };
}

void BattlemonMgr::AddPoints(Player* player, uint32 points)
{
    if (!player || !points)
        return;
    BattlemonAccount acc = EnsureAccount(player);
    acc.points += points;
    SaveAccount(acc);
    DeliverAddon(player, "BM\tPOINTS\t" + std::to_string(acc.points));
    DeliverAddon(player, Acore::StringFormat("BM\tMSG\tYou received {} Battlemon Points.", points));
}

void BattlemonMgr::QuestCredit(Player* player, uint32 creditEntry, uint32 count)
{
    // Only a character in the world has a quest log (a Pocketmon sidecar session does not).
    if (!player || !player->IsInWorld())
        return;
    for (uint32 i = 0; i < count; ++i)
        player->KilledMonsterCredit(creditEntry);
}

void BattlemonMgr::CatchCredit(Player* player, BattlemonOwned const& row)
{
    using namespace BattlemonProgress;
    QuestCredit(player, CREDIT_CATCH);
    if (!sLegacyMgr->CreditOnce(player, LEGACY_COMPANIONSHIP, 10, LEGACY_MILESTONE_BATTLEMON, row.speciesId))
        sLegacyMgr->Credit(player, LEGACY_COMPANIONSHIP, 1);
    if (BattlemonSpecies const* sp = GetSpecies(row.speciesId))
        for (std::string const& type : { sp->type1, sp->type2 })
            for (uint32 i = 0; i < std::size(TYPES); ++i)
                if (!type.empty() && type == TYPES[i])
                    QuestCredit(player, CREDIT_TYPE_BASE + i);
    if (BattlemonWild::PeriodOf(GameTime::GetWorldHour())
        == BattlemonWild::NIGHT)
        QuestCredit(player, CREDIT_NIGHT);
    BattlemonSpawns::Outbreak const outbreak = sBattlemonSpawns->CurrentOutbreak();
    if (outbreak.until && outbreak.speciesId == row.speciesId && player && outbreak.zoneId == player->GetZoneId())
        QuestCredit(player, CREDIT_OUTBREAK);
}

void BattlemonMgr::CheckAchievements(Player* player)
{
    using namespace BattlemonProgress;
    if (!player || !player->IsInWorld())
        return;
    CheckMilestones(player);
    uint32 const guid = player->GetGUID().GetCounter();
    auto count = [](std::string const& sql) -> uint32 {
        QueryResult result = CharacterDatabase.Query(sql);
        return result && !result->Fetch()[0].IsNull() ? result->Fetch()[0].Get<uint32>() : 0;
    };
    // Caught counts the Pokemon this trainer is original trainer of and met in the wild (rows from before origins
    // were recorded count too), so trading them away does not undo it.
    uint32 value[DEX + 1] = {};
    value[CATCHES] = count(Acore::StringFormat(
        "SELECT COUNT(*) FROM battlemon_owned WHERE ot_guid = {} AND met_how IN (0, 1)", guid));
    value[SHINIES] = count(Acore::StringFormat(
        "SELECT COUNT(*) FROM battlemon_owned WHERE ot_guid = {} AND met_how IN (0, 1) AND shiny = 1", guid));
    value[HATCHED] = count(Acore::StringFormat(
        "SELECT COUNT(*) FROM battlemon_owned WHERE ot_guid = {} AND met_how = 2", guid));
    value[BADGES] = count(Acore::StringFormat("SELECT COUNT(*) FROM battlemon_badge WHERE guid = {}", guid));
    value[CHAMPION] = count(Acore::StringFormat("SELECT COUNT(*) FROM battlemon_hall_of_fame WHERE guid = {}", guid));
    value[TRAINERS] = count(Acore::StringFormat("SELECT COUNT(*) FROM battlemon_trainer_win WHERE guid = {}", guid));
    auto const [have, need] = DexProgress(guid);
    value[DEX] = have;
    for (Achievement const& a : ACHIEVEMENTS)
    {
        uint32 const goal = a.stat == DEX && !a.need ? need : a.need;
        if (!goal || value[a.stat] < goal || player->HasAchieved(a.id))
            continue;
        if (AchievementEntry const* entry = sAchievementStore.LookupEntry(a.id))
            player->CompletedAchievement(entry);
    }
}

void BattlemonMgr::ForgetWalker(ObjectGuid guid)
{
    std::lock_guard<std::mutex> g(_walkLock);
    _walkers.erase(guid);
}

void BattlemonMgr::WalkTick(Player* player, uint32 diff)
{
    if (!player || !player->IsInWorld() || !ShouldHandle(player))
        return;
    uint32 const follower = sBattlemonFollower->Chosen(player);
    float eggYards = 0.0f;
    uint32 friendPoints = 0;
    uint32 credits = 0;
    {
        std::lock_guard<std::mutex> g(_walkLock);
        Walker& w = _walkers[player->GetGUID()];
        w.ms += diff;
        if (w.ms < 1000)
            return;
        float const seconds = w.ms / 1000.0f;
        w.ms = 0;
        float moved = 0.0f;
        // Teleports, zoning and flight paths do not count: only what the player covers at up to 40 yards a second.
        if (w.valid && w.mapId == player->GetMapId() && !player->IsInFlight())
        {
            float const d = player->GetExactDist(w.x, w.y, w.z);
            if (d <= 40.0f * seconds)
                moved = d;
        }
        w.valid = true;
        w.mapId = player->GetMapId();
        w.x = player->GetPositionX();
        w.y = player->GetPositionY();
        w.z = player->GetPositionZ();
        if (moved < 0.1f)
            return;
        w.eggYards += moved;
        if (w.eggYards >= 64.0f)
        {
            eggYards = w.eggYards;
            w.eggYards = 0.0f;
        }
        if (follower)
        {
            w.friendYards += moved;
            w.creditYards += moved;
            if (_walkFriendshipYards && w.friendYards >= _walkFriendshipYards)
            {
                friendPoints = static_cast<uint32>(w.friendYards / _walkFriendshipYards);
                w.friendYards -= friendPoints * _walkFriendshipYards;
            }
            if (w.creditYards >= BattlemonProgress::WALK_CREDIT_YARDS)
            {
                credits = static_cast<uint32>(w.creditYards / BattlemonProgress::WALK_CREDIT_YARDS);
                w.creditYards -= credits * BattlemonProgress::WALK_CREDIT_YARDS;
            }
        }
    }
    if (friendPoints)
    {
        // As in the games, a Soothe Bell and a Luxury Ball each add to what walking together gives.
        BattlemonOwned const row = LoadOwnedById(follower);
        if (row.id && row.guid == player->GetGUID().GetCounter() && row.ind.friendship < 255)
        {
            uint32 const each = 1 + (row.heldItem == "SOOTHEBELL" ? 1 : 0) + (LoadOrigin(row.id).ball == "LUXURYBALL" ? 1 : 0);
            CharacterDatabase.Execute("UPDATE battlemon_owned SET friendship = LEAST(255, friendship + {}) WHERE id = {}",
                                      friendPoints * each, row.id);
        }
    }
    if (credits)
        QuestCredit(player, BattlemonProgress::CREDIT_WALK, credits);
    if (eggYards > 0.0f)
    {
        DaycareWalk(player, static_cast<uint32>(eggYards / _yardsPerStep));
        WalkEggs(player, eggYards);
    }
}

void BattlemonMgr::WalkEggs(Player* player, float yards)
{
    uint32 const guid = player->GetGUID().GetCounter();
    // Eggs carried as items in the bags count down; those in the Egg Box wait.
    std::vector<std::pair<Item*, uint32>> const carried = CarriedEggs(player);
    if (carried.empty())
        return;
    std::string ids;
    for (auto const& [item, id] : carried)
        ids += (ids.empty() ? "" : ",") + std::to_string(id);
    QueryResult result = CharacterDatabase.Query(
        "SELECT SUM(steps_left > 0), SUM(steps_left = 0) FROM battlemon_egg WHERE id IN ({})", ids);
    if (!result || result->Fetch()[0].IsNull())
        return;
    uint32 const walking = result->Fetch()[0].Get<uint32>();
    uint32 ready = result->Fetch()[1].Get<uint32>();
    if (walking)
    {
        uint32 steps = static_cast<uint32>(yards / _yardsPerStep);
        // Flame Body, Magma Armor or Steam Engine in the party hatch eggs in half the steps, as in the games.
        for (uint8 slot = 1; slot <= 6 && steps; ++slot)
        {
            BattlemonOwned const row = LoadOwnedById(PartyOwnedId(guid, slot));
            std::string const ability = row.id ? BmPickAbility(GetSpecies(row.speciesId), row.ind.abilitySlot) : "";
            if (ability == "FLAMEBODY" || ability == "MAGMAARMOR" || ability == "STEAMENGINE")
            {
                steps *= 2;
                break;
            }
        }
        if (steps)
        {
            CharacterDatabase.DirectExecute("UPDATE battlemon_egg SET steps_left = IF(steps_left > {0}, steps_left - {0}, 0) "
                                            "WHERE id IN ({1}) AND steps_left > 0", steps, ids);
            if (QueryResult now = CharacterDatabase.Query(
                    "SELECT COUNT(*) FROM battlemon_egg WHERE id IN ({}) AND steps_left = 0", ids))
                ready = now->Fetch()[0].Get<uint32>();
        }
    }
    // A finished egg hatches on its own, as soon as the trainer is out of battle.
    if (ready && !player->IsInCombat() && !HasRemoteSession(player) && !IsExternallyReserved(player->GetGUID())
        && !HasActiveEncounter(player))
    {
        SendAddon(player, "BM\tMSG\tOh? Your egg is hatching!");
        DaycareHatch(player, true);
    }
}

void BattlemonMgr::CheckShinyCharm(Player* player, uint32 guid)
{
    if (!player || HasShinyCharm(guid) || !GetItem("SHINYCHARM"))
        return;
    auto const [have, need] = DexProgress(guid);
    if (!need || have < need)
        return;
    BagAdd(guid, "SHINYCHARM", 1);
    SendAddon(player, "BM\tMSG\tYour Pokedex is complete! You received the Shiny Charm: shiny Pokemon are now three "
                      "times as likely to appear for you.");
    ChatHandler(nullptr).SendGlobalSysMessage(Acore::StringFormat(
        "|cffe8c46b[Battlemon]|r {} has completed the Pokedex and earned the Shiny Charm!", player->GetName()).c_str());
    SendBag(player, guid);
}

BattlemonStats::Individual BattlemonMgr::RollIndividual(BattlemonSpecies const* species) const
{
    BattlemonStats::Individual ind;
    for (uint8 i = 0; i < BattlemonStats::Stat::COUNT; ++i)
        ind.iv[i] = static_cast<uint8>(urand(0, BattlemonStats::MAX_IV));
    ind.nature = static_cast<uint8>(urand(0, BattlemonStats::NATURE_COUNT - 1));
    ind.heightScalar = BattlemonStats::RollSize(urand);
    ind.weightScalar = BattlemonStats::RollSize(urand);
    if (species)
        ind.friendship = static_cast<uint8>(std::min<uint32>(255, species->baseHappiness));
    if (species && !species->hiddenAbility.empty() && urand(1, 20) == 1)
        ind.abilitySlot = 2;
    else if (species && !species->ability2.empty())
        ind.abilitySlot = static_cast<uint8>(urand(0, 1));
    return ind;
}

uint32 BattlemonMgr::ExpAtLevel(std::string const& growth, uint32 level)
{
    if (level <= 1)
        return 0;
    if (level > 100)
        level = 100;
    uint64 n = level;
    uint64 n3 = n * n * n;
    if (growth == "Fast")
        return static_cast<uint32>(n3 * 4 / 5);
    if (growth == "Slow")
        return static_cast<uint32>(n3 * 5 / 4);
    if (growth == "Parabolic" || growth == "MediumSlow")
    {
        int64 v = static_cast<int64>(n3 * 6 / 5) - static_cast<int64>(15 * n * n) + static_cast<int64>(100 * n) - 140;
        return v < 0 ? 0 : static_cast<uint32>(v);
    }
    return static_cast<uint32>(n3);
}

uint32 BattlemonMgr::ScaledEnemyLevel(uint32 playerLevel) const
{
    int32 delta = 0;
    if (playerLevel >= 2)
        delta = static_cast<int32>(urand(0, 2)) - 1;
    int32 lv = static_cast<int32>(playerLevel) + delta;
    if (lv < 1)
        lv = 1;
    if (lv > 100)
        lv = 100;
    return static_cast<uint32>(lv);
}

uint32 BattlemonMgr::ExpYield(BattlemonBattler const& enemy) const
{
    uint32 base = enemy.species ? enemy.species->baseExp : 64;
    uint32 n = (base * enemy.level) / 7;
    return n < 1 ? 1 : n;
}

std::vector<uint32> BattlemonMgr::AddExp(BattlemonOwned& row, uint32 amount, uint32 levelCap) const
{
    if (row.level >= levelCap)
        return {};
    row.exp += amount;
    BattlemonSpecies const* s = GetSpecies(row.speciesId);
    std::string growth = s ? s->growthRate : "Medium";
    std::vector<uint32> gained;
    while (row.level < std::min<uint32>(100, levelCap))
    {
        uint32 need = ExpAtLevel(growth, row.level + 1);
        if (row.exp >= need)
        {
            ++row.level;
            gained.push_back(row.level);
        }
        else
            break;
    }
    if (row.level >= levelCap)
        row.exp = std::min(row.exp, ExpAtLevel(growth, row.level));
    return gained;
}

char BattlemonMgr::RollGender(std::string const& ratio) const
{
    if (ratio == "AlwaysMale")
        return 'M';
    if (ratio == "AlwaysFemale")
        return 'F';
    if (ratio == "Genderless")
        return 'N';
    uint32 female = 50;
    if (ratio == "FemaleOneEighth")
        female = 13;
    else if (ratio == "Female25Percent")
        female = 25;
    else if (ratio == "Female75Percent")
        female = 75;
    else if (ratio == "FemaleSevenEighths")
        female = 87;
    return urand(1, 100) <= female ? 'F' : 'M';
}

std::vector<std::string> BattlemonMgr::PickMoves(uint32 speciesId, uint32 level, uint32 formId) const
{
    std::vector<BattlemonLearn> const* learnset = nullptr;
    if (auto it = _formMoves.find(formId); it != _formMoves.end() && !it->second.levelUp.empty())
        learnset = &it->second.levelUp;
    else if (auto it = _learnsets.find(speciesId); it != _learnsets.end())
        learnset = &it->second;
    std::vector<std::string> order;
    if (learnset)
    {
        for (BattlemonLearn const& e : *learnset)
            if (e.level <= level)
                order.push_back(e.moveInternal);
    }
    std::vector<std::string> picked;
    std::vector<std::string> used;
    for (auto r = order.rbegin(); r != order.rend(); ++r)
    {
        if (std::find(used.begin(), used.end(), *r) != used.end())
            continue;
        used.push_back(*r);
        picked.insert(picked.begin(), *r);
        if (picked.size() >= 4)
            break;
    }
    if (picked.empty())
        picked.push_back("TACKLE");
    return picked;
}

void BattlemonMgr::FillMoves(BattlemonBattler& b, std::vector<std::string> const& internals) const
{
    b.moves.clear();
    for (std::string const& name : internals)
    {
        BattlemonMoveDef const* def = GetMove(name);
        if (!def)
            continue;
        BattlemonSlot slot;
        slot.def = def;
        slot.maxPp = def->pp > 0 ? def->pp : 5;
        slot.pp = slot.maxPp;
        b.moves.push_back(slot);
        if (b.moves.size() >= 4)
            break;
    }
    if (b.moves.empty())
    {
        // A battler with no usable move leaves the FIGHT menu empty and the
        // battle unplayable, so fall back to anything the catalog has.
        BattlemonMoveDef const* def = GetMove("TACKLE");
        if (!def && !_moves.empty())
            def = &_moves.begin()->second;
        if (def)
        {
            BattlemonSlot slot;
            slot.def = def;
            slot.maxPp = def->pp > 0 ? def->pp : 5;
            slot.pp = slot.maxPp;
            b.moves.push_back(slot);
        }
    }
}

void BattlemonMgr::ApplyStats(BattlemonBattler& b) const
{
    if (!b.species)
        return;
    namespace St = BattlemonStats::Stat;
    using BattlemonStats::Calc;
    b.maxHp = static_cast<int32>(Calc(b.species->hp, b.level, b.ind, St::HP));
    // Stat items (Eviolite, Light Ball, Assault Vest, ...) scale the finished stat, before stages.
    bool const canEvolve = !b.species->evolutions.empty() && b.species->evolutions != "NULL";
    auto item = [&](uint32 stat, uint8 index) {
        float const mul = BattlemonHeldItems::StatMul(b.heldItem, b.species->internalName, index, canEvolve);
        return static_cast<uint32>(stat * mul);
    };
    b.atk = item(Calc(b.species->atk, b.level, b.ind, St::ATK), St::ATK);
    b.def = item(Calc(b.species->def, b.level, b.ind, St::DEF), St::DEF);
    b.spa = item(Calc(b.species->spa, b.level, b.ind, St::SPA), St::SPA);
    b.spd = item(Calc(b.species->spd, b.level, b.ind, St::SPD), St::SPD);
    b.spe = item(Calc(b.species->spe, b.level, b.ind, St::SPE), St::SPE);
    if (b.hp > b.maxHp)
        b.hp = b.maxHp;
    if (b.hp < 0)
        b.hp = 0;
}

BattlemonBattler BattlemonMgr::MakeBattler(BattlemonOwned const& row) const
{
    BattlemonBattler b;
    b.ownedId = row.id;
    b.formId = row.formId;
    b.speciesId = row.speciesId;
    b.species = FormSpecies(row.formId, GetSpecies(row.speciesId)); // a Heat Rotom fights as Electric / Fire
    b.form = GetBattlemonForm(row.formId);
    b.name = !row.nickname.empty() ? row.nickname : b.form ? b.form->name : (b.species ? b.species->name : "???");
    b.sprite = !row.sprite.empty() ? row.sprite : (b.form ? b.form->sprite : "");
    b.backSprite = b.form ? b.form->backSprite : b.sprite;
    b.level = row.level;
    b.exp = row.exp;
    b.gender = row.gender;
    b.shiny = row.shiny;
    b.ind = row.ind;
    b.heldItem = row.heldItem;
    b.itemOrigin = row.heldItem;
    ApplyStats(b);
    b.hp = b.maxHp;
    std::vector<std::string> moves;
    std::vector<uint8> ups; // PP Ups of each move, in the same order
    for (int i = 0; i < 4; ++i)
        if (!row.move[i].empty())
        {
            moves.push_back(row.move[i]);
            ups.push_back(static_cast<uint8>((row.ind.ppUps >> (2 * i)) & 3));
        }
    if (moves.empty())
        moves = PickMoves(row.speciesId, row.level, row.formId);
    FillMoves(b, moves);
    // Each PP Up adds a fifth of the move's base PP (three at most, the cap PP Max reaches at once).
    for (size_t k = 0; k < b.moves.size() && k < ups.size(); ++k)
        if (ups[k] && b.moves[k].def && b.moves[k].def->internalName == moves[k])
        {
            int32 const base = b.moves[k].maxPp;
            b.moves[k].maxPp = base + base * ups[k] / 5;
            b.moves[k].pp = b.moves[k].maxPp;
        }
    BmInitBattler(b);
    return b;
}

BattlemonBattler BattlemonMgr::MakeWild(
    BattlemonForm const& form, uint32 level, bool shiny, bool rollIndividual) const
{
    BattlemonOwned fake;
    fake.formId = form.id;
    fake.speciesId = form.speciesId;
    fake.sprite = form.sprite;
    fake.level = level;
    fake.exp = 0;
    fake.shiny = BattlemonModels::PreferredShiny(form.id, shiny);
    BattlemonSpecies const* s = GetSpecies(form.speciesId);
    fake.gender = RollGender(s ? s->genderRatio : "Female50Percent");
    if (rollIndividual)
    {
        fake.ind = RollIndividual(s);
        // A rare wild Pokemon carries Pokerus; it is infected from the moment it is met.
        if (_pokerusOdds && urand(1, _pokerusOdds) == 1)
        {
            fake.ind.pokerus = 1;
            fake.ind.pokerusUntil = NowSeconds() + BattlemonStatRules::PokerusSeconds(urand(0, 3));
        }
    }
    BattlemonBattler b = MakeBattler(fake);
    b.ownedId = 0;
    FillMoves(b, PickMoves(form.speciesId, level, form.id));
    return b;
}

uint32 BattlemonMgr::MaxHpFor(BattlemonOwned const& row) const
{
    BattlemonSpecies const* sp = FormSpecies(row.formId, GetSpecies(row.speciesId));
    if (!sp)
        return 1;
    uint32 hp = BattlemonStats::Calc(sp->hp, row.level, row.ind, BattlemonStats::Stat::HP);
    return hp ? hp : 1;
}

// A fainted Pokemon comes round on its own after Battlemon.FaintReviveHours, at
// half health. Every read path calls this, so the timer runs without a
// background task and the player never has to relog to collect it.
void BattlemonMgr::ReviveIfDue(BattlemonOwned& row) const
{
    if (!row.id || row.hp > 0 || !row.faintedAt || !_faintReviveHours)
        return;
    if (NowSeconds() < row.faintedAt + _faintReviveHours * 3600)
        return;
    row.hp = std::max<uint32>(1u, MaxHpFor(row) / 2);
    row.faintedAt = 0;
    CharacterDatabase.Execute(
        "UPDATE battlemon_owned SET hp = {}, fainted_at = 0 WHERE id = {}", row.hp, row.id);
}

uint32 BattlemonMgr::ReviveSecondsLeft(BattlemonOwned const& row) const
{
    if (row.hp > 0 || !row.faintedAt || !_faintReviveHours)
        return 0;
    uint32 const due = row.faintedAt + _faintReviveHours * 3600;
    uint32 const now = NowSeconds();
    return now >= due ? 0 : due - now;
}

void BattlemonMgr::PersistBattler(BattlemonBattler const& b)
{
    if (!b.ownedId)
        return;
    // A Nuzlocke loses what faints (after this save, which the grave keeps).
    struct Bury
    {
        BattlemonMgr* mgr;
        uint32 id;
        ~Bury() { if (id) mgr->ChallengeFainted(id); }
    } const bury{ this, b.hp <= 0 ? b.ownedId : 0 };
    uint32 const hp = b.hp < 0 ? 0 : static_cast<uint32>(b.hp);
    // An item taken or swapped by a move (Knock Off, Trick...) comes back after the battle; one stolen into an empty
    // hand from a wild Pokemon (Thief, Covet) is kept, as in the main games.
    std::string const item = b.itemMoved && !(b.itemOrigin.empty() && !b.heldItem.empty()) ? b.itemOrigin : b.heldItem;
    // Stamp the faint time on the way down and clear it on the way back up, but
    // never restart a clock that is already running: healing to 0 twice would
    // otherwise keep a Pokemon down forever.
    CharacterDatabase.Execute(
        "UPDATE battlemon_owned SET level = {}, exp = {}, gender = {}, hp = {}, "
        "fainted_at = IF({} = 0, IF(fainted_at = 0, {}, fainted_at), 0), "
        "move1 = {}, move2 = {}, move3 = {}, move4 = {}, held_item = {}, "
        "ev_hp = {}, ev_atk = {}, ev_def = {}, ev_spa = {}, ev_spd = {}, ev_spe = {}, friendship = {}, pokerus = {}, "
        "pokerus_until = {} WHERE id = {}",
        b.level, b.exp, SqlQuote(std::string(1, b.gender)), hp,
        hp, NowSeconds(),
        SqlQuote(MoveName(b, 0)), SqlQuote(MoveName(b, 1)), SqlQuote(MoveName(b, 2)),
        SqlQuote(MoveName(b, 3)), SqlQuote(item),
        b.ind.ev[0], b.ind.ev[1], b.ind.ev[2], b.ind.ev[3], b.ind.ev[4], b.ind.ev[5], uint32(b.ind.friendship),
        uint32(b.ind.pokerus), b.ind.pokerusUntil, b.ownedId);
}

// Battle end. Only fainting carries over, so a survivor is banked at full
// health rather than at whatever it limped out with.
void BattlemonMgr::PersistParty(BattlemonEncounter& enc)
{
    for (BattlemonBattler& b : enc.party)
    {
        if (!b.ownedId)
            continue;
        if (!b.fainted && b.hp > 0)
            b.hp = b.maxHp;
        PersistBattler(b);
    }
}

uint32 BattlemonMgr::InsertOwned(BattlemonOwned const& row)
{
    if (!GetBattlemonForm(row.formId) || !BattlemonModels::Find(row.formId, row.shiny))
        return 0;

    // The OT's name as it was when they caught or hatched it; it stays even if they rename or delete the character.
    std::string otName;
    if (row.ind.otGuid)
        sCharacterCache->GetCharacterNameByGuid(ObjectGuid::Create<HighGuid::Player>(row.ind.otGuid), otName);

    CharacterDatabase.DirectExecute(
        "INSERT INTO battlemon_owned "
        "(guid, form_id, species_id, sprite, level, exp, gender, hp, shiny, move1, move2, move3, move4, held_item, "
        "ball, ot_name, met_how, met_level, met_at, met_zone, "
        BM_IND_COLS ") "
        "VALUES ({}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, "
        "{}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {})",
        row.guid, row.formId, row.speciesId, SqlQuote(row.sprite), row.level, row.exp,
        SqlQuote(std::string(1, row.gender)), row.hp, row.shiny ? 1 : 0,
        SqlQuote(row.move[0]), SqlQuote(row.move[1]), SqlQuote(row.move[2]), SqlQuote(row.move[3]),
        SqlQuote(row.heldItem),
        SqlQuote(row.ball), SqlQuote(otName), uint32(row.metHow), row.level, NowSeconds(), row.metZone,
        row.ind.iv[0], row.ind.iv[1], row.ind.iv[2], row.ind.iv[3], row.ind.iv[4], row.ind.iv[5],
        row.ind.ev[0], row.ind.ev[1], row.ind.ev[2], row.ind.ev[3], row.ind.ev[4], row.ind.ev[5],
        row.ind.nature, row.ind.abilitySlot, row.ind.otGuid, uint32(row.ind.friendship), uint32(row.ind.hyper),
        uint32(row.ind.pokerus), row.ind.pokerusUntil, uint32(row.ind.ppUps), uint32(row.ind.heightScalar),
        uint32(row.ind.weightScalar));
    // Duplicates of the same form are allowed, so (guid, form_id) no longer
    // identifies a single row; take the newest, which is the one just inserted.
    // LAST_INSERT_ID() is not usable here: the pool may hand out a different
    // connection than the one that ran the INSERT.
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT MAX(id) FROM battlemon_owned WHERE guid = {} AND form_id = {}", row.guid, row.formId))
    {
        Field* f = result->Fetch();
        if (!f[0].IsNull())
            return f[0].Get<uint32>();
    }
    return 0;
}

void BattlemonMgr::SaveAccount(BattlemonAccount const& acc)
{
    // pokeballs is retired in favour of battlemon_bag, but REPLACE INTO would reset
    // an omitted column to its DEFAULT of 10, which the bag migration would then
    // fold back in as free balls. Write it as a literal 0 to keep it consumed.
    CharacterDatabase.Execute(
        "REPLACE INTO battlemon_account "
        "(guid, next_encounter_at, pokeballs, points, balls_granted_day, encounter_count) "
        "VALUES ({}, {}, 0, {}, {}, {})",
        acc.guid, acc.nextEncounterAt, acc.points, acc.ballsGrantedDay,
        acc.encounterCount);
}

uint32 BattlemonMgr::TodayYYYYMMDD() const
{
    std::tm local = Acore::Time::TimeBreakdown(static_cast<time_t>(NowSeconds()));
    return uint32((local.tm_year + 1900) * 10000 + (local.tm_mon + 1) * 100 + local.tm_mday);
}

BattlemonItemDef const* BattlemonMgr::GetItem(std::string const& internal) const
{
    auto it = _items.find(internal);
    return it == _items.end() ? nullptr : &it->second;
}

BattlemonShopEntry const* BattlemonMgr::GetShopEntry(std::string const& internal) const
{
    for (BattlemonShopEntry const& e : _shop)
        if (e.itemInternal == internal)
            return &e;
    return nullptr;
}

uint32 BattlemonMgr::BagCount(uint32 guid, std::string const& item) const
{
    QueryResult result = CharacterDatabase.Query(
        "SELECT count FROM battlemon_bag WHERE guid = {} AND item_internal_name = {}",
        guid, SqlQuote(item));
    if (!result)
        return 0;
    return result->Fetch()[0].Get<uint32>();
}

void BattlemonMgr::BagAdd(uint32 guid, std::string const& item, uint32 count)
{
    if (!count)
        return;
    CharacterDatabase.DirectExecute(
        "INSERT INTO battlemon_bag (guid, item_internal_name, count) VALUES ({}, {}, LEAST({}, {})) "
        "ON DUPLICATE KEY UPDATE count = LEAST({}, count + {})",
        guid, SqlQuote(item), _bagMaxStack, count, _bagMaxStack, count);
}

bool BattlemonMgr::BagTake(uint32 guid, std::string const& item, uint32 count)
{
    if (!count)
        return true;
    if (BagCount(guid, item) < count)
        return false;
    CharacterDatabase.DirectExecute(
        "UPDATE battlemon_bag SET count = count - {} WHERE guid = {} AND item_internal_name = {} AND count >= {}",
        count, guid, SqlQuote(item), count);
    CharacterDatabase.DirectExecute(
        "DELETE FROM battlemon_bag WHERE guid = {} AND item_internal_name = {} AND count = 0",
        guid, SqlQuote(item));
    return true;
}

void BattlemonMgr::SendBag(Player* player, uint32 guid)
{
    // Chunk 0 tells the client to clear first, so an empty bag still needs one
    // packet or stale stacks would linger after the last item is spent.
    std::string const header = "BM\tBAG";
    uint32 seq = 0;
    std::string chunk = header + "\t0";
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT item_internal_name, count FROM battlemon_bag WHERE guid = {} AND count > 0 "
            "ORDER BY item_internal_name", guid))
    {
        do
        {
            Field* f = result->Fetch();
            std::string next = "\t" + f[0].Get<std::string>() + ":" + std::to_string(f[1].Get<uint32>());
            if (chunk.size() + next.size() > 230)
            {
                SendAddon(player, chunk);
                chunk = header + "\t" + std::to_string(++seq);
            }
            chunk += next;
        } while (result->NextRow());
    }
    SendAddon(player, chunk);
    SendAddon(player, "BM\tBALLS\t" + std::to_string(BagCount(guid, "POKEBALL")));
}

void BattlemonMgr::GrantDailyBalls(BattlemonAccount& acc)
{
    if (!_dailyBalls)
        return;
    uint32 const today = TodayYYYYMMDD();
    if (acc.ballsGrantedDay == today)
        return;
    BagAdd(acc.guid, "POKEBALL", _dailyBalls);
    acc.ballsGrantedDay = today;
    SaveAccount(acc);
}

void BattlemonMgr::GrantStarter(uint32 guid)
{
    BattlemonForm const* form = GetStarterForm();
    if (!form)
    {
        LOG_ERROR("module", "Battlemon: cannot grant starter; world catalog has no form for species {}",
                  _starterSpecies);
        return;
    }
    BattlemonOwned row;
    row.guid = guid;
    row.formId = form->id;
    row.speciesId = form->speciesId;
    row.sprite = form->sprite;
    row.shiny = BattlemonModels::PreferredShiny(form->id, false);
    row.level = _starterLevel;
    row.exp = 0;
    BattlemonSpecies const* s = GetSpecies(form->speciesId);
    row.gender = RollGender(s ? s->genderRatio : "Female50Percent");
    std::vector<std::string> moves = PickMoves(row.speciesId, row.level, row.formId);
    for (size_t i = 0; i < 4 && i < moves.size(); ++i)
        row.move[i] = moves[i];
    row.ind = RollIndividual(s);
    row.ind.otGuid = guid;
    row.metHow = BattlemonBall::MET_GIFT;
    row.hp = BattlemonStats::Calc(s ? s->hp : 35, row.level, row.ind, BattlemonStats::Stat::HP);
    uint32 ownedId = InsertOwned(row);
    if (ownedId)
        CharacterDatabase.DirectExecute(
            "REPLACE INTO battlemon_party (guid, slot, owned_id) VALUES ({}, 1, {})", guid, ownedId);
    // The one moment a challenge can still begin: say so now, before the first catch.
    if (Player* player = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(guid)))
        SendAddon(player, "BM\tMSG\t|cffe8c46bWant a challenge?|r Nuzlocke, Hardcore Nuzlocke and Monotype runs "
                          "start from Battlemon > Options > Challenge mode, and only before you catch your second "
                          "Pokémon or your starter levels up.");
}

BattlemonAccount BattlemonMgr::EnsureAccount(uint32 guid)
{
    BattlemonAccount acc;
    acc.guid = guid;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT next_encounter_at, points, balls_granted_day, encounter_count "
            "FROM battlemon_account WHERE guid = {}",
            acc.guid))
    {
        Field* f = result->Fetch();
        acc.nextEncounterAt = f[0].Get<uint32>();
        acc.points = f[1].Get<uint32>();
        acc.ballsGrantedDay = f[2].Get<uint32>();
        acc.encounterCount = f[3].Get<uint32>();
    }
    else
    {
        acc.nextEncounterAt = 0;
        acc.points = 0;
        acc.ballsGrantedDay = 0;
        acc.encounterCount = 0;
        SaveAccount(acc);
    }

    GrantDailyBalls(acc);

    QueryResult owned = CharacterDatabase.Query(
        "SELECT id FROM battlemon_owned WHERE guid = {} LIMIT 1", acc.guid);
    if (!owned)
        GrantStarter(acc.guid);
    return acc;
}

BattlemonAccount BattlemonMgr::EnsureAccount(Player* player)
{
    return EnsureAccount(SessionLowGuid(player));
}

std::vector<BattlemonOwned> BattlemonMgr::LoadOwned(uint32 guid) const
{
    std::vector<BattlemonOwned> out;
    QueryResult result = CharacterDatabase.Query(
        "SELECT id, form_id, species_id, sprite, level, exp, gender, hp, shiny, "
        "move1, move2, move3, move4, fainted_at, held_item, nickname, box, " BM_IND_COLS " "
        "FROM battlemon_owned WHERE guid = {} ORDER BY id", guid);
    if (!result)
        return out;
    do
    {
        Field* f = result->Fetch();
        BattlemonOwned row;
        row.guid = guid;
        row.id = f[0].Get<uint32>();
        row.formId = f[1].Get<uint32>();
        row.speciesId = f[2].Get<uint32>();
        row.sprite = f[3].Get<std::string>();
        row.level = f[4].Get<uint8>();
        row.exp = f[5].Get<uint32>();
        std::string g = f[6].Get<std::string>();
        row.gender = g.empty() ? 'M' : g[0];
        row.hp = f[7].Get<uint32>();
        row.shiny = f[8].Get<uint8>() != 0;
        row.move[0] = f[9].IsNull() ? "" : f[9].Get<std::string>();
        row.move[1] = f[10].IsNull() ? "" : f[10].Get<std::string>();
        row.move[2] = f[11].IsNull() ? "" : f[11].Get<std::string>();
        row.move[3] = f[12].IsNull() ? "" : f[12].Get<std::string>();
        row.faintedAt = f[13].Get<uint32>();
        row.heldItem = f[14].IsNull() ? "" : f[14].Get<std::string>();
        row.nickname = f[15].IsNull() ? "" : f[15].Get<std::string>();
        row.box = f[16].Get<uint8>();
        ReadIndividual(*result, row.ind);
        if (!GetBattlemonForm(row.formId) || !BattlemonModels::Find(row.formId, row.shiny))
            continue;
        ReviveIfDue(row);
        out.push_back(row);
    } while (result->NextRow());
    return out;
}

BattlemonOwned BattlemonMgr::LoadOwnedById(uint32 ownedId) const
{
    BattlemonOwned row;
    if (!ownedId)
        return row;
    QueryResult result = CharacterDatabase.Query(
        "SELECT id, guid, form_id, species_id, sprite, level, exp, gender, hp, shiny, "
        "move1, move2, move3, move4, fainted_at, held_item, nickname, box, " BM_IND_COLS " "
        "FROM battlemon_owned WHERE id = {}", ownedId);
    if (!result)
        return row;
    Field* f = result->Fetch();
    row.id = f[0].Get<uint32>();
    row.guid = f[1].Get<uint32>();
    row.formId = f[2].Get<uint32>();
    row.speciesId = f[3].Get<uint32>();
    row.sprite = f[4].Get<std::string>();
    row.level = f[5].Get<uint8>();
    row.exp = f[6].Get<uint32>();
    std::string g = f[7].Get<std::string>();
    row.gender = g.empty() ? 'M' : g[0];
    row.hp = f[8].Get<uint32>();
    row.shiny = f[9].Get<uint8>() != 0;
    row.move[0] = f[10].IsNull() ? "" : f[10].Get<std::string>();
    row.move[1] = f[11].IsNull() ? "" : f[11].Get<std::string>();
    row.move[2] = f[12].IsNull() ? "" : f[12].Get<std::string>();
    row.move[3] = f[13].IsNull() ? "" : f[13].Get<std::string>();
    row.faintedAt = f[14].Get<uint32>();
    row.heldItem = f[15].IsNull() ? "" : f[15].Get<std::string>();
    row.nickname = f[16].IsNull() ? "" : f[16].Get<std::string>();
    row.box = f[17].Get<uint8>();
    ReadIndividual(*result, row.ind);
    if (!GetBattlemonForm(row.formId) || !BattlemonModels::Find(row.formId, row.shiny))
        return {};
    ReviveIfDue(row);
    return row;
}

uint32 BattlemonMgr::PartyOwnedId(uint32 guid, uint8 slot) const
{
    QueryResult result = CharacterDatabase.Query(
        "SELECT owned_id FROM battlemon_party WHERE guid = {} AND slot = {}", guid, uint32(slot));
    if (!result)
        return 0;
    return result->Fetch()[0].Get<uint32>();
}

uint32 BattlemonMgr::PartyCount(uint32 guid) const
{
    QueryResult result = CharacterDatabase.Query(
        "SELECT COUNT(*) FROM battlemon_party WHERE guid = {}", guid);
    if (!result)
        return 0;
    return result->Fetch()[0].Get<uint32>();
}

std::unordered_set<std::string> BattlemonMgr::TaughtMoves(uint32 ownedId) const
{
    std::unordered_set<std::string> out;
    if (!ownedId)
        return out;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT move_internal_name FROM battlemon_owned_taught WHERE owned_id = {}", ownedId))
    {
        do
        {
            out.insert(result->Fetch()[0].Get<std::string>());
        } while (result->NextRow());
    }
    return out;
}

std::vector<BattlemonLegalMove> BattlemonMgr::LegalMoves(BattlemonOwned const& row) const
{
    std::vector<BattlemonLegalMove> out;
    std::unordered_set<std::string> seen;

    BattlemonFormMoves const* form = nullptr;
    if (auto it = _formMoves.find(row.formId); it != _formMoves.end())
        form = &it->second;

    // A form that defines its own pool replaces the species one for that
    // method: Alolan Raichu should not inherit Kantonian Raichu's list.
    std::vector<BattlemonLearn> const* levelUp = nullptr;
    if (form && !form->levelUp.empty())
        levelUp = &form->levelUp;
    else if (auto it = _learnsets.find(row.speciesId); it != _learnsets.end())
        levelUp = &it->second;

    if (levelUp)
    {
        for (BattlemonLearn const& l : *levelUp)
        {
            if (l.level > row.level || !GetMove(l.moveInternal))
                continue;
            if (!seen.insert(l.moveInternal).second)
                continue;
            BattlemonLegalMove m;
            m.moveInternal = l.moveInternal;
            m.level = l.level;
            out.push_back(m);
        }
    }

    std::unordered_set<std::string> equipped;
    for (int i = 0; i < 4; ++i)
        if (!row.move[i].empty())
            equipped.insert(row.move[i]);
    std::unordered_set<std::string> taught = TaughtMoves(row.id);

    std::vector<std::string> const* tutor = nullptr;
    if (form && !form->tutor.empty())
        tutor = &form->tutor;
    else if (auto it = _tutorMoves.find(row.speciesId); it != _tutorMoves.end())
        tutor = &it->second;

    if (tutor)
    {
        for (std::string const& name : *tutor)
        {
            if (!GetMove(name) || !seen.insert(name).second)
                continue;
            BattlemonLegalMove m;
            m.moveInternal = name;
            m.tutor = true;
            m.taught = taught.count(name) != 0 || equipped.count(name) != 0;
            out.push_back(m);
        }
    }

    // Whatever it knows right now stays legal even if the pool no longer lists
    // it, so a catalog change can never strand a Pokémon with an illegal set.
    for (std::string const& name : equipped)
    {
        if (!GetMove(name) || !seen.insert(name).second)
            continue;
        BattlemonLegalMove m;
        m.moveInternal = name;
        m.taught = true;
        out.push_back(m);
    }
    return out;
}

bool BattlemonMgr::OwnsForm(uint32 guid, uint32 formId, bool shiny) const
{
    QueryResult result = CharacterDatabase.Query(
        "SELECT id FROM battlemon_owned WHERE guid = {} AND form_id = {} AND shiny = {} LIMIT 1",
        guid, formId, shiny ? 1 : 0);
    return result != nullptr;
}

uint32 BattlemonMgr::SecondsUntilReady(BattlemonAccount const& acc) const
{
    uint32 now = NowSeconds();
    if (acc.nextEncounterAt <= now)
        return 0;
    return acc.nextEncounterAt - now;
}

void BattlemonMgr::ClearEncounter(ObjectGuid guid)
{
    ObjectGuid source;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(guid);
        if (it != _encounters.end())
            source = it->second.sourceCreature;
        _encounters.erase(guid);
    }
    if (Player* player = ObjectAccessor::FindPlayer(guid))
        UnlockSource(player, source);
}

void BattlemonMgr::ResetPlayer(Player* player)
{
    if (player && IsExternallyReserved(player->GetGUID()))
        return;
    uint32 guid = SessionLowGuid(player);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_party WHERE guid = {}", guid);
    CharacterDatabase.DirectExecute(
        "DELETE o FROM battlemon_learn_offer o JOIN battlemon_owned w ON w.id = o.owned_id WHERE w.guid = {}", guid);
    // Pokemon left at the Day Care sit at guid 0, so they have to be found through the Day Care's own table.
    CharacterDatabase.DirectExecute(
        "DELETE o FROM battlemon_owned o JOIN battlemon_daycare d ON d.owned_id = o.id WHERE d.guid = {}", guid);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_daycare WHERE guid = {}", guid);
    // The same for the Breeding Pen.
    CharacterDatabase.DirectExecute(
        "DELETE o FROM battlemon_owned o JOIN battlemon_pen p ON p.owned_id = o.id WHERE p.guid = {}", guid);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_pen WHERE guid = {}", guid);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_pen_state WHERE guid = {}", guid);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_egg WHERE guid = {}", guid);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_owned WHERE guid = {}", guid);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_account WHERE guid = {}", guid);
    {
        std::lock_guard<std::mutex> g(_lock);
        _encounters.erase(SessionObjectGuid(player));
    }
    EnsureAccount(player);
}

BattlemonBattler* BattlemonMgr::ActiveBattler(BattlemonEncounter& enc)
{
    if (enc.party.size() < 6)
        enc.party.resize(6);
    uint8 idx = enc.activeSlot ? enc.activeSlot - 1 : 0;
    if (idx >= 6)
        idx = 0;
    return &enc.party[idx];
}

uint8 BattlemonMgr::FirstConsciousSlot(BattlemonEncounter const& enc, uint8 except) const
{
    for (uint8 i = 1; i <= 6; ++i)
    {
        if (i == except)
            continue;
        if (i > enc.party.size())
            break;
        BattlemonBattler const& b = enc.party[i - 1];
        if (b.ownedId && !b.fainted && b.hp > 0)
            return i;
    }
    return 0;
}

bool BattlemonMgr::AnyConscious(BattlemonEncounter const& enc) const
{
    return FirstConsciousSlot(enc, 0) != 0;
}

float BattlemonMgr::TypeMult(std::string const& atk, std::string const& def) const
{
    if (atk.empty() || def.empty())
        return 1.f;
    auto it = _typeChart.find(atk);
    if (it == _typeChart.end())
        return 1.f;
    auto jt = it->second.find(def);
    return jt == it->second.end() ? 1.f : jt->second;
}

float BattlemonMgr::Effectiveness(std::string const& atkType, BattlemonBattler const& def) const
{
    if (!def.species)
        return 1.f;
    float m = TypeMult(atkType, def.species->type1);
    if (!def.species->type2.empty())
        m *= TypeMult(atkType, def.species->type2);
    return m;
}

int32 BattlemonMgr::CalcDamage(BattlemonBattler const& atk, BattlemonBattler const& def,
                               BattlemonMoveDef const& move, bool& crit, float& eff) const
{
    crit = false;
    eff = 1.f;
    if (move.category == "Status" || move.power <= 0)
        return 0;
    uint32 attack = move.category == "Physical" ? atk.atk : atk.spa;
    uint32 defense = move.category == "Physical" ? def.def : def.spd;
    if (defense < 1)
        defense = 1;
    int32 dmg = static_cast<int32>(((((2 * atk.level / 5 + 2) * move.power * attack / defense) / 50) + 2));
    if (atk.species && (move.type == atk.species->type1 || move.type == atk.species->type2))
        dmg = dmg * 3 / 2;
    eff = Effectiveness(move.type, def);
    dmg = static_cast<int32>(dmg * eff);
    crit = urand(1, 16) == 1;
    if (crit)
        dmg = dmg * 3 / 2;
    dmg = dmg * static_cast<int32>(urand(85, 100)) / 100;
    if (dmg < 1 && eff > 0.f)
        dmg = 1;
    return dmg;
}

// A command can also touch another player (a trade partner), so the session only stands in when no player is given.
ObjectGuid BattlemonMgr::SessionObjectGuid(Player* player) const
{
    if (player)
        return player->GetGUID();
    return _currentSession ? _currentSession->playerGuid : ObjectGuid::Empty;
}

uint32 BattlemonMgr::SessionLowGuid(Player* player) const
{
    if (player)
        return player->GetGUID().GetCounter();
    return _currentSession ? _currentSession->guid : 0;
}

void BattlemonMgr::SendMoveAnimation(Player* player, bool playerSide, std::string const& move)
{
    SendAddon(player, std::string(playerSide ? "BM\tFX\t0\t" : "BM\tFX\t1\t") + move);
}

void BattlemonMgr::SendAddon(Player* player, std::string const& payload)
{
    if (_currentSession && (!player || player->GetGUID() == _currentSession->playerGuid))
        _currentSession->outbox.push_back(payload);
    if (!player && _currentSession)
        player = _currentSession->player;
    DeliverAddon(player, payload);
}

// The packet only, with no reference to the session currently being handled: safe to call for another player,
// and from any thread that may use that player.
void BattlemonMgr::DeliverAddon(Player* player, std::string const& payload)
{
    if (!player || !player->GetSession())
        return;
    if (_extension && _extension->OnPacket(player, payload))
        return;
    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, payload.c_str(), LANG_ADDON,
                                 CHAT_TAG_NONE, player->GetGUID(), player->GetName());
    player->SendDirectMessage(&data);
}

void BattlemonMgr::SendAddonDirect(Player* player, std::string const& payload)
{
    DeliverAddon(player, payload);
}

void BattlemonMgr::SyncCollection(Player* player)
{
    if (player)
        SendOwnedList(player, SessionLowGuid(player));
}

void BattlemonMgr::Msg(Player* player, std::string const& text)
{
    SendAddon(player, std::string("BM\tMSG\t") + text);
}

void BattlemonMgr::Msg(BattlemonSession& session, std::string const& text)
{
    SendAddon(session.player, std::string("BM\tMSG\t") + text);
}

void BattlemonMgr::SendCombatFx(Player* player, BattlemonEncounter& enc)
{
    BattlemonBattler* cur = ActiveBattler(enc);
    SendAddon(player, std::string("BM\tAIL\tP\t") + (cur ? BmStatusCode(cur->status) : ""));
    SendAddon(player, std::string("BM\tAIL\tE\t") + BmStatusCode(enc.enemy.status));
    SendAddon(player, std::string("BM\tWEATHER\t") + BmWeatherCode(enc.weather));
}

void BattlemonMgr::TryLearnMoves(BattlemonBattler& b, uint32 newLevel, Player* player)
{
    // A form that defines its own level-up list replaces the species one (Alolan Raichu is not Kantonian Raichu),
    // the same rule LegalMoves uses.
    std::vector<BattlemonLearn> const* learnset = nullptr;
    if (auto fm = _formMoves.find(b.formId); fm != _formMoves.end() && !fm->second.levelUp.empty())
        learnset = &fm->second.levelUp;
    else if (auto it = _learnsets.find(b.speciesId); it != _learnsets.end())
        learnset = &it->second;
    if (!learnset)
        return;
    for (BattlemonLearn const& entry : *learnset)
    {
        if (entry.level != newLevel)
            continue;
        bool known = false;
        for (BattlemonSlot const& slot : b.moves)
        {
            if (slot.def && slot.def->internalName == entry.moveInternal)
            {
                known = true;
                break;
            }
        }
        if (known)
            continue;
        BattlemonMoveDef const* def = GetMove(entry.moveInternal);
        if (!def)
            continue;
        if (b.moves.size() >= 4)
        {
            // Mainline asks which move to forget. The answer cannot be taken mid-battle, so the offer waits in
            // the database (surviving a logout) and the addon is asked for it when the battle screen closes.
            if (b.ownedId)
                CharacterDatabase.Execute(
                    "INSERT IGNORE INTO battlemon_learn_offer (owned_id, move_internal_name, level) VALUES ({}, {}, {})",
                    b.ownedId, SqlQuote(entry.moveInternal), newLevel);
            SendAddon(player, std::string("BM\tMSG\t") + b.name + " wants to learn " + def->name
                                  + "! You will be asked once the battle is over.");
            continue;
        }
        BattlemonSlot slot;
        slot.def = def;
        slot.maxPp = def->pp > 0 ? def->pp : 5;
        slot.pp = slot.maxPp;
        b.moves.push_back(slot);
        SendAddon(player, std::string("BM\tMSG\t") + b.name + " learned " + def->name + "!");
    }
}

std::string BattlemonMgr::FormatState(BattlemonBattler const& b, char side) const
{
    std::ostringstream ss;
    ss << "BM\t" << side << '\t' << b.ownedId << '\t' << b.formId << '\t' << b.speciesId << '\t'
       << b.name << '\t' << b.level << '\t' << b.exp << '\t' << b.gender << '\t' << b.hp << '\t'
       << b.maxHp << '\t' << b.sprite << '\t' << b.backSprite << '\t' << uint32(b.partySlot)
       << '\t' << (b.shiny ? 1 : 0);
    for (BattlemonSlot const& m : b.moves)
    {
        if (!m.def)
            continue;
        ss << '\t' << m.def->internalName << '\t' << m.def->name << '\t' << m.pp << '\t' << m.maxPp;
    }
    // An empty field ends the moves; then its types right now (a Mega's, a changed one's). A disguise shows its own.
    BattlemonSpecies const* disguise = b.illusion && b.form ? GetSpecies(b.form->speciesId) : nullptr;
    ss << "\t\t" << (disguise ? disguise->type1 : BmType1(b)) << '\t' << (disguise ? disguise->type2 : BmType2(b));
    return ss.str();
}

// The switch menu used to grey out slots using database HP, which is stale the
// moment anything goes down mid-fight. This is the battle's own view of the
// bench and it is the only thing that menu may be drawn from. One line per slot
// rather than one packed line, because six long form names overflow the 255
// byte addon message limit.
void BattlemonMgr::SendBattleParty(Player* player, BattlemonEncounter& enc)
{
    for (uint8 i = 1; i <= 6; ++i)
    {
        BattlemonBattler const& b = enc.party[i - 1];
        std::ostringstream ss;
        ss << "BM\tBPARTY\t" << uint32(i) << '\t' << b.ownedId << '\t'
           << (b.hp < 0 ? 0 : b.hp) << '\t' << b.maxHp << '\t' << b.level << '\t'
           << (b.shiny ? 1 : 0) << '\t' << (i == enc.activeSlot ? 1 : 0) << '\t' << b.name;
        SendAddon(player, ss.str());
    }
}

void BattlemonMgr::SendReady(Player* player, BattlemonAccount const& acc)
{
    uint32 wait = SecondsUntilReady(acc);
    SendAddon(player, std::string("BM\tREADY\t") + (wait == 0 ? "1" : "0") + "\t" + std::to_string(wait));
    SendAddon(player, "BM\tPOINTS\t" + std::to_string(acc.points));
    SendBag(player, acc.guid);
}

void BattlemonMgr::SendOwnedList(Player* player, uint32 guid)
{
    SendAddon(player, "BM\tOWNEDBEGIN");
    uint32 slots[6] = {};
    for (uint8 i = 1; i <= 6; ++i)
        slots[i - 1] = PartyOwnedId(guid, i);
    std::ostringstream ps;
    ps << "BM\tPARTYSLOTS";
    for (uint32 id : slots)
        ps << '\t' << id;
    SendAddon(player, ps.str());

    for (BattlemonOwned const& row : LoadOwned(guid))
    {
        std::ostringstream ss;
        ss << "BM\tOWNED\t" << row.id << '\t' << row.formId << '\t' << row.level << '\t'
           << row.exp << '\t' << row.gender << '\t' << row.hp;
        for (int i = 0; i < 4; ++i)
            ss << '\t' << row.move[i];
        // Name and sprite trail the moves so the addon can label the party
        // without depending on its own catalog copy.
        BattlemonForm const* form = GetBattlemonForm(row.formId);
        std::string name = form ? form->name : "";
        std::string sprite = form ? form->sprite : row.sprite;
        if (name.empty())
        {
            BattlemonSpecies const* sp = GetSpecies(form ? form->speciesId : row.speciesId);
            if (sp)
                name = sp->name;
        }
        // Seconds until it comes round on its own, 0 when it is not fainted.
        // Trails everything else so older parsers keep working.
        // Nickname, box and Pokerus (0 never, 1 infected, 2 cured) trail the older fields.
        ss << '\t' << name << '\t' << sprite << '\t' << (row.shiny ? 1 : 0)
           << '\t' << ReviveSecondsLeft(row) << '\t' << row.heldItem << '\t' << row.nickname << '\t'
           << uint32(row.box) << '\t' << uint32(row.ind.pokerus) << '\t' << uint32(row.ind.heightScalar) << '\t'
           << uint32(row.ind.weightScalar);
        SendAddon(player, ss.str());
    }
    SendAddon(player, "BM\tOWNEDEND");
    SendBoxes(player, guid);
    if (player)
        NotifyFollower(player, sBattlemonFollower->Chosen(player));
}

namespace
{
// A nickname or box name: up to 12 characters (UTF-8 aware, at most 24 bytes) of letters, digits, spaces and a few
// marks. Pipes, tabs and other control characters never reach the database or another client.
std::string CleanName(std::string const& raw)
{
    std::string out;
    size_t chars = 0;
    for (size_t i = 0; i < raw.size() && chars < 12;)
    {
        unsigned char const c = static_cast<unsigned char>(raw[i]);
        size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
        if (!len || i + len > raw.size())
            break;
        bool ok = len > 1;
        for (size_t k = 1; k < len; ++k)
            ok = ok && (static_cast<unsigned char>(raw[i + k]) & 0xC0) == 0x80;
        if (len == 1)
            ok = std::isalnum(c) || c == ' ' || c == '\'' || c == '-' || c == '.' || c == '!' || c == '?';
        if (ok && out.size() + len <= 24)
        {
            out.append(raw, i, len);
            ++chars;
        }
        i += len;
    }
    size_t const start = out.find_first_not_of(' ');
    if (start == std::string::npos)
        return "";
    return out.substr(start, out.find_last_not_of(' ') - start + 1);
}
} // namespace

void BattlemonMgr::SendBoxes(Player* player, uint32 guid)
{
    std::string names[BOX_COUNT];
    if (QueryResult result = CharacterDatabase.Query("SELECT box, name FROM battlemon_box WHERE guid = {}", guid))
    {
        do
        {
            uint8 const box = result->Fetch()[0].Get<uint8>();
            if (box >= 1 && box <= BOX_COUNT)
                names[box - 1] = result->Fetch()[1].Get<std::string>();
        } while (result->NextRow());
    }
    std::string line = "BM\tBOXES";
    for (std::string const& n : names)
        line += "\t" + n;
    SendAddon(player, line);
}

void BattlemonMgr::SetNickname(Player* player, uint32 ownedId, std::string const& raw)
{
    uint32 const guid = SessionLowGuid(player);
    BattlemonOwned const row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != guid)
    {
        SendAddon(player, "BM\tMSG\tThat Pokémon is not yours.");
        return;
    }
    if (HasActiveEncounter(player))
    {
        SendAddon(player, "BM\tMSG\tFinish the battle first.");
        return;
    }
    std::string const nick = CleanName(raw);
    CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET nickname = {} WHERE id = {}", SqlQuote(nick), row.id);
    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const species = form ? form->name : "Your Pokémon";
    SendAddon(player, "BM\tMSG\t" + (nick.empty() ? species + "'s nickname was cleared."
                                                    : species + " is now called " + nick + "."));
    SendOwnedList(player, guid);
}

void BattlemonMgr::SetBox(Player* player, uint32 ownedId, uint32 box)
{
    uint32 const guid = SessionLowGuid(player);
    if (box > BOX_COUNT)
        return;
    CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET box = {} WHERE id = {} AND guid = {}", box, ownedId,
                                    guid);
    SendOwnedList(player, guid);
}

void BattlemonMgr::SetBoxName(Player* player, uint32 box, std::string const& raw)
{
    uint32 const guid = SessionLowGuid(player);
    if (box < 1 || box > BOX_COUNT)
        return;
    std::string const name = CleanName(raw);
    if (name.empty())
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_box WHERE guid = {} AND box = {}", guid, box);
    else
        CharacterDatabase.DirectExecute("REPLACE INTO battlemon_box (guid, box, name) VALUES ({}, {}, {})", guid, box,
                                        SqlQuote(name));
    SendBoxes(player, guid);
}

void BattlemonMgr::NotifyFollower(Player* player, uint32 ownedId)
{
    SendAddon(player, "BM\tFOLLOW\t" + std::to_string(ownedId));
}

void BattlemonMgr::SendMonInfo(Player* player, uint32 ownedId)
{
    uint32 const guid = SessionLowGuid(player);
    BattlemonOwned const row = LoadOwnedById(ownedId);
    BattlemonSpecies const* sp = GetSpecies(row.speciesId);
    // Ownership comes from the row, never from the id the client sent.
    if (!row.id || row.guid != guid || !sp)
        return;

    using namespace BattlemonStats;
    uint32 const level = row.level;
    uint32 stat[Stat::COUNT];
    uint32 const base[Stat::COUNT] = { sp->hp, sp->atk, sp->def, sp->spa, sp->spd, sp->spe };
    for (uint8 i = 0; i < Stat::COUNT; ++i)
        stat[i] = Calc(base[i], level, row.ind, i);

    // Experience: what the level started at, what the next needs, and what is held (all totals, as in the games).
    uint32 const expThis = ExpAtLevel(sp->growthRate, level);
    uint32 const expNext = level >= 100 ? expThis : ExpAtLevel(sp->growthRate, level + 1);

    // The original trainer's name. The id may belong to a deleted character or to nobody (older rows).
    std::string ot = "Unknown";
    BattlemonBall::Origin const origin = LoadOrigin(row.id);
    if (!origin.otName.empty())
        ot = origin.otName;
    else if (row.ind.otGuid)
    {
        if (QueryResult result = CharacterDatabase.Query("SELECT name FROM characters WHERE guid = {}", row.ind.otGuid))
            ot = result->Fetch()[0].Get<std::string>();
    }
    std::replace(ot.begin(), ot.end(), '\t', ' ');
    SendOrigin(player, row.id, origin);

    uint32 const hp = row.hp > 0 ? stat[Stat::HP] : 0;
    SendAddon(player, Acore::StringFormat("BM\tINFO\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", ownedId, level, row.exp, expThis,
                                           expNext, uint32(row.ind.nature), uint32(row.ind.abilitySlot),
                                           BmPickAbility(sp, row.ind.abilitySlot), ot, row.heldItem.empty() ? "-" : row.heldItem,
                                           hp));
    SendAddon(player, Acore::StringFormat("BM\tINFOEXTRA\t{}\t{}\t{}\t{}\t{}", ownedId, uint32(row.ind.friendship),
                                           uint32(row.ind.hyper), uint32(row.ind.pokerus), uint32(row.ind.ppUps)));
    SendAddon(player, Acore::StringFormat("BM\tINFOSTAT\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}",
                                           ownedId, stat[0], stat[1], stat[2], stat[3], stat[4], stat[5],
                                           uint32(row.ind.iv[0]), uint32(row.ind.iv[1]), uint32(row.ind.iv[2]),
                                           uint32(row.ind.iv[3]), uint32(row.ind.iv[4]), uint32(row.ind.iv[5]),
                                           uint32(row.ind.ev[0]), uint32(row.ind.ev[1]), uint32(row.ind.ev[2]),
                                           uint32(row.ind.ev[3]), uint32(row.ind.ev[4]), uint32(row.ind.ev[5])));
}

void BattlemonMgr::SendDexOwned(Player* player, uint32 guid)
{
    // The two dex tabs are independent: owning a shiny does not light up the
    // normal entry, and vice versa.
    SendDexList(player, guid, false);
    SendDexList(player, guid, true);
    // DEXCHARM have need charm: the Shiny Charm's species count (DexProgress) for the Pokedex header.
    auto const [have, need] = DexProgress(guid);
    SendAddon(player, Acore::StringFormat("BM\tDEXCHARM\t{}\t{}\t{}", have, need, HasShinyCharm(guid) ? 1 : 0));
}

void BattlemonMgr::SendDexList(Player* player, uint32 guid, bool shiny)
{
    QueryResult result = CharacterDatabase.Query(
        "SELECT DISTINCT form_id FROM battlemon_owned WHERE guid = {} AND shiny = {} ORDER BY form_id",
        guid, shiny ? 1 : 0);
    if (!result)
        return;
    std::string const header = shiny ? "BM\tDEXSHINY" : "BM\tDEXOWNED";
    std::string chunk = header;
    do
    {
        uint32 formId = result->Fetch()[0].Get<uint32>();
        if (!GetBattlemonForm(formId) || !BattlemonModels::Find(formId, shiny))
            continue;
        std::string next = "\t" + std::to_string(formId);
        if (chunk.size() + next.size() > 230)
        {
            SendAddon(player, chunk);
            chunk = header;
        }
        chunk += next;
    } while (result->NextRow());
    if (chunk.size() > header.size())
        SendAddon(player, chunk);
}

void BattlemonMgr::SendShop(Player* player)
{
    std::string const header = "BM\tSHOP";
    uint32 seq = 0;
    std::string chunk = header + "\t0";
    for (BattlemonShopEntry const& e : _shop)
    {
        std::string next = "\t" + e.itemInternal + ":" + std::to_string(e.cost);
        if (chunk.size() + next.size() > 230)
        {
            SendAddon(player, chunk);
            chunk = header + "\t" + std::to_string(++seq);
        }
        chunk += next;
    }
    SendAddon(player, chunk);
}

bool BattlemonMgr::TryBuy(Player* player, std::string const& item, uint32 qty, std::string& message)
{
    if (qty < 1)
        return false;
    if (qty > 99)
        qty = 99;

    BattlemonShopEntry const* entry = GetShopEntry(item);
    if (!entry)
    {
        message = "That isn't for sale.";
        return false;
    }
    BattlemonItemDef const* def = GetItem(item);
    BattlemonAccount acc = EnsureAccount(player);
    uint32 const cost = entry->cost * qty;
    if (cost > acc.points)
    {
        message = "That costs " + std::to_string(cost) + " points, you have " + std::to_string(acc.points) + ".";
        return false;
    }
    if (BagCount(acc.guid, item) + qty > _bagMaxStack)
    {
        message = "You can't carry more than " + std::to_string(_bagMaxStack) + " of those.";
        return false;
    }

    acc.points -= cost;
    SaveAccount(acc);
    BagAdd(acc.guid, item, qty);
    message = "Bought " + std::to_string(qty) + "x " + (def ? def->name : item) + " for "
        + std::to_string(cost) + " points.";
    return true;
}

void BattlemonMgr::Buy(Player* player, std::string const& item, uint32 qty)
{
    std::string message;
    bool const ok = TryBuy(player, item, qty, message);
    if (!message.empty())
        SendAddon(player, "BM\tMSG\t" + message);
    if (!ok)
        return;
    BattlemonAccount const acc = EnsureAccount(player);
    SendAddon(player, "BM\tPOINTS\t" + std::to_string(acc.points));
    SendBag(player, acc.guid);
}

void BattlemonMgr::SendLearnOffer(Player* player)
{
    if (!player || HasActiveEncounter(player) || IsExternallyReserved(player->GetGUID()))
        return;
    uint32 const guid = SessionLowGuid(player);
    // Every pass either returns or deletes an offer, so this always ends.
    for (;;)
    {
        QueryResult result = CharacterDatabase.Query(
            "SELECT o.id, o.owned_id, o.move_internal_name FROM battlemon_learn_offer o "
            "JOIN battlemon_owned w ON w.id = o.owned_id WHERE w.guid = {} ORDER BY o.id LIMIT 1", guid);
        if (!result)
        {
            SendEvolveOffer(player); // moves first, then evolutions
            return;
        }
        Field* f = result->Fetch();
        uint32 const offerId = f[0].Get<uint32>();
        uint32 const ownedId = f[1].Get<uint32>();
        std::string const move = f[2].Get<std::string>();

        BattlemonOwned row = LoadOwnedById(ownedId);
        BattlemonMoveDef const* def = GetMove(move);
        // Stale: the Pokemon is gone, the move is unknown, or it already has it by another route.
        if (!row.id || !def || BattlemonMoveSlots::Knows(row.move, move))
        {
            CharacterDatabase.Execute("DELETE FROM battlemon_learn_offer WHERE id = {}", offerId);
            continue;
        }
        BattlemonForm const* form = GetBattlemonForm(row.formId);
        std::string const name = form ? form->name : "Your Pokémon";
        if (BattlemonMoveSlots::Count(row.move) < 4)
        {
            // A slot opened up since the offer was made (a move was swapped out): just learn it.
            std::string unused;
            std::string const before[4] = {row.move[0], row.move[1], row.move[2], row.move[3]};
            BattlemonMoveSlots::Place(row.move, move, 0, unused);
            CharacterDatabase.DirectExecute(
                "UPDATE battlemon_owned SET move1 = {}, move2 = {}, move3 = {}, move4 = {}, pp_ups = {} WHERE id = {}",
                SqlQuote(row.move[0]), SqlQuote(row.move[1]), SqlQuote(row.move[2]), SqlQuote(row.move[3]),
                uint32(RemapPpUps(before, row.ind.ppUps, row.move)), ownedId);
            CharacterDatabase.Execute("DELETE FROM battlemon_learn_offer WHERE id = {}", offerId);
            SendAddon(player, "BM\tMSG\t" + name + " learned " + def->name + "!");
            SendOwnedList(player, guid);
            continue;
        }
        SendAddon(player, "BM\tLEARNOFFER\t" + std::to_string(ownedId) + "\t" + move + "\t" + row.move[0] + "\t"
                              + row.move[1] + "\t" + row.move[2] + "\t" + row.move[3] + "\t" + name);
        return;
    }
}

void BattlemonMgr::AnswerLearnOffer(Player* player, uint32 ownedId, std::string const& move, uint32 slot)
{
    if (HasActiveEncounter(player) || IsExternallyReserved(player->GetGUID()))
    {
        SendAddon(player, "BM\tMSG\tFinish the battle first.");
        return;
    }
    uint32 const guid = SessionLowGuid(player);
    BattlemonOwned row = LoadOwnedById(ownedId);
    // Ownership from the database, and only moves the server itself queued can be learned this way.
    QueryResult offer = CharacterDatabase.Query(
        "SELECT id FROM battlemon_learn_offer WHERE owned_id = {} AND move_internal_name = {}", ownedId, SqlQuote(move));
    if (!row.id || row.guid != guid || !offer)
    {
        SendAddon(player, "BM\tMSG\tThat move can no longer be learned.");
        SendLearnOffer(player);
        return;
    }
    BattlemonMoveDef const* def = GetMove(move);
    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const name = form ? form->name : "Your Pokémon";
    if (slot > 4 || !def)
    {
        SendAddon(player, "BM\tMSG\tChoose one of the four moves, or decline.");
        return;
    }

    CharacterDatabase.DirectExecute("DELETE FROM battlemon_learn_offer WHERE owned_id = {} AND move_internal_name = {}",
                                    ownedId, SqlQuote(move));
    if (slot == 0)
    {
        SendAddon(player, "BM\tMSG\t" + name + " did not learn " + def->name + ".");
    }
    else
    {
        std::string forgot;
        std::string const before[4] = {row.move[0], row.move[1], row.move[2], row.move[3]};
        if (!BattlemonMoveSlots::Place(row.move, move, slot, forgot))
        {
            SendAddon(player, "BM\tMSG\t" + name + " already knows " + def->name + ".");
        }
        else
        {
            CharacterDatabase.DirectExecute(
                "UPDATE battlemon_owned SET move1 = {}, move2 = {}, move3 = {}, move4 = {}, pp_ups = {} WHERE id = {}",
                SqlQuote(row.move[0]), SqlQuote(row.move[1]), SqlQuote(row.move[2]), SqlQuote(row.move[3]),
                uint32(RemapPpUps(before, row.ind.ppUps, row.move)), ownedId);
            BattlemonMoveDef const* old = GetMove(forgot);
            SendAddon(player, "BM\tMSG\t" + name + (forgot.empty()
                ? " learned " : " forgot " + (old ? old->name : forgot) + " and learned ") + def->name + "!");
            SendOwnedList(player, guid);
        }
    }
    SendLearnOffer(player); // the next one, if any
}

void BattlemonMgr::SendLearnset(Player* player, uint32 ownedId)
{
    BattlemonOwned row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != SessionLowGuid(player))
        return;

    SendAddon(player, "BM\tLEARN\t" + std::to_string(ownedId) + "\t" + std::to_string(_tutorMoveCost));

    // Same 230-byte chunking the dex uses; a full tutor pool is ~90 moves.
    std::string const header = "BM\tLEARNADD";
    std::string chunk = header;
    for (BattlemonLegalMove const& m : LegalMoves(row))
    {
        char src = !m.tutor ? 'L' : (m.taught ? 'P' : 'T');
        std::string next = "\t" + m.moveInternal + ":" + src + ":" + std::to_string(m.level);
        if (chunk.size() + next.size() > 230)
        {
            SendAddon(player, chunk);
            chunk = header;
        }
        chunk += next;
    }
    if (chunk.size() > header.size())
        SendAddon(player, chunk);
    SendAddon(player, "BM\tLEARNEND\t" + std::to_string(ownedId));
}

void BattlemonMgr::SetMoves(Player* player, uint32 ownedId, std::vector<std::string> const& moves)
{
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(SessionObjectGuid(player));
        if (it != _encounters.end() && it->second.active)
        {
            SendAddon(player, "BM\tMSG\tYou can't change moves during a battle.");
            return;
        }
    }

    uint32 guid = SessionLowGuid(player);
    BattlemonAccount acc = EnsureAccount(player);
    BattlemonOwned row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != guid)
    {
        SendAddon(player, "BM\tMSG\tThat Pokemon isn't yours.");
        return;
    }

    std::unordered_map<std::string, BattlemonLegalMove> pool;
    for (BattlemonLegalMove const& m : LegalMoves(row))
        pool[m.moveInternal] = m;

    std::string picked[4];
    std::unordered_set<std::string> seen;
    uint8 count = 0;
    std::vector<std::string> buying;
    for (std::string const& name : moves)
    {
        if (name.empty() || count >= 4)
            continue;
        auto it = pool.find(name);
        if (it == pool.end())
        {
            SendAddon(player, "BM\tMSG\tIt can't learn " + name + ".");
            return;
        }
        if (!seen.insert(name).second)
        {
            SendAddon(player, "BM\tMSG\tEach move can only be picked once.");
            return;
        }
        if (it->second.tutor && !it->second.taught)
            buying.push_back(name);
        picked[count++] = name;
    }
    if (!count)
    {
        SendAddon(player, "BM\tMSG\tIt needs at least one move.");
        return;
    }

    uint32 cost = uint32(buying.size()) * _tutorMoveCost;
    if (cost > acc.points)
    {
        SendAddon(player, "BM\tMSG\tYou need " + std::to_string(cost) + " Battlemon Points for that ("
                              + std::to_string(acc.points) + " available).");
        return;
    }

    // Charge once per Pokemon and move, so swapping a bought move out and back
    // in later costs nothing.
    for (std::string const& name : buying)
        CharacterDatabase.DirectExecute(
            "REPLACE INTO battlemon_owned_taught (owned_id, move_internal_name) VALUES ({}, {})",
            ownedId, SqlQuote(name));
    if (cost)
    {
        acc.points -= cost;
        SaveAccount(acc);
    }

    CharacterDatabase.DirectExecute(
        "UPDATE battlemon_owned SET move1 = {}, move2 = {}, move3 = {}, move4 = {}, pp_ups = {} WHERE id = {}",
        SqlQuote(picked[0]), SqlQuote(picked[1]), SqlQuote(picked[2]), SqlQuote(picked[3]),
        uint32(RemapPpUps(row.move, row.ind.ppUps, picked)), ownedId);

    if (cost)
        SendAddon(player, "BM\tMSG\tMoves updated for " + std::to_string(cost) + " points.");
    else
        SendAddon(player, "BM\tMSG\tMoves updated.");
    SendAddon(player, "BM\tPOINTS\t" + std::to_string(acc.points));
    SendOwnedList(player, guid);
    SendLearnset(player, ownedId);
}

void BattlemonMgr::SendStatus(Player* player)
{
    BattlemonAccount acc = EnsureAccount(player);
    uint32 guid = acc.guid;
    SendAddon(player, "BM\tHELLO\tOK");
    SendGmFlag(player);
    SendOptions(player);
    SendBadges(player);
    SendReady(player, acc);
    SendOwnedList(player, guid);
    SendDexOwned(player, guid);

    std::lock_guard<std::mutex> g(_lock);
    auto it = _encounters.find(SessionObjectGuid(player));
    if (it != _encounters.end() && it->second.active)
    {
        BattlemonEncounter& enc = it->second;
        BattlemonBattler* cur = ActiveBattler(enc);
        SendAddon(player, "BM\tWILD");
        if (cur)
            SendAddon(player, FormatState(*cur, 'P'));
        SendAddon(player, FormatState(enc.enemy, 'E'));
        SendCombatFx(player, enc);
        if (enc.catchPending)
        {
            if (enc.catchAllowed)
                SendAddon(player, std::string("BM\tCATCH\t1\t") + std::to_string(uint32(enc.catchThrowsLeft))
                                      + "\t" + std::to_string(uint32(_catchThrows)));
            else
                SendAddon(player, "BM\tCATCH\t0");
        }
        return;
    }

    uint32 leadId = 0;
    for (uint8 i = 1; i <= 6 && !leadId; ++i)
        leadId = PartyOwnedId(guid, i);
    if (leadId)
    {
        BattlemonBattler b = MakeBattler(LoadOwnedById(leadId));
        b.partySlot = 1;
        SendAddon(player, FormatState(b, 'P'));
    }
}

void BattlemonMgr::BeginCooldown(uint32 guid)
{
    CharacterDatabase.Execute(
        "UPDATE battlemon_account SET next_encounter_at = {} WHERE guid = {}",
        NowSeconds() + _encounterCooldown, guid);
}

void BattlemonMgr::AwardEvs(BattlemonBattler& winner, BattlemonBattler const& foe)
{
    if (!foe.species)
        return;
    BattlemonSpecies const& e = *foe.species;
    uint32 const base[BattlemonStats::Stat::COUNT] = {e.hp, e.atk, e.def, e.spa, e.spd, e.spe};
    bool any = false;
    uint16 gain[BattlemonStats::Stat::COUNT] = {};
    for (uint8 i = 0; i < BattlemonStats::Stat::COUNT; ++i)
    {
        any = any || e.evYield[i];
        gain[i] = e.evYield[i];
    }
    // shortcut: species with no battlemon_species_ev row give 1 EV in their best base stat.
    if (!any)
        gain[std::max_element(base, base + BattlemonStats::Stat::COUNT) - base] = 1;
    BattlemonHeldItems::ScaleEvs(winner.heldItem, gain);
    if (BattlemonStatRules::PokerusActive(winner.ind.pokerus, winner.ind.pokerusUntil, NowSeconds()))
        for (uint16& g : gain)
            g = static_cast<uint16>(g * 2);
    for (uint8 i = 0; i < BattlemonStats::Stat::COUNT; ++i)
        BattlemonStats::AddEv(winner.ind, i, gain[i]);
    ApplyStats(winner);
    PersistBattler(winner);
}

void BattlemonMgr::AwardAndPersist(Player* player, BattlemonEncounter& enc)
{
    BattlemonBattler* cur = ActiveBattler(enc);
    if (!cur || !cur->ownedId)
        return;
    BattlemonTrainerProgression::AwardPractice(player);
    uint32 const cap = LevelCap(player);
    uint32 const guid = SessionLowGuid(player);

    // Gen 6+ Exp. Share (the default, an Options toggle): every member that fought and stands gets the foe's full
    // experience and the rest of the party half. Off, Gen 1-5: the fighters split it, and a held Exp. Share that sat
    // out shares a second half.
    bool const shareAll = GetOption(guid, "expshare") != 0;
    std::vector<BattlemonBattler*> fighters;
    std::vector<BattlemonBattler*> sharers;
    for (size_t i = 0; i < enc.party.size() && i < 8; ++i)
    {
        BattlemonBattler& member = enc.party[i];
        if (!member.ownedId || member.fainted)
            continue;
        if (&member == cur || (enc.seenMask & (1u << i)))
            fighters.push_back(&member);
        else if (shareAll || BattlemonHeldItems::Is(member.heldItem, BattlemonHeldItems::Kind::ExpShare))
            sharers.push_back(&member);
    }
    uint32 const fightShare = shareAll ? 1u
        : static_cast<uint32>(sharers.empty() ? fighters.size() : fighters.size() * 2);
    uint32 const shareShare = shareAll ? 2u : static_cast<uint32>(sharers.size() * 2);
    uint32 const baseExp = enc.enemy.species ? enc.enemy.species->baseExp : 64;

    std::vector<uint32> leveled;
    auto award = [&](BattlemonBattler& member, uint32 share) {
        BattlemonOwned row = LoadOwnedById(member.ownedId);
        if (!row.id)
            return;
        bool const traded = row.ind.otGuid && row.ind.otGuid != guid;
        uint32 gained = BattlemonStatRules::ExpGain(baseExp, enc.enemy.level, row.level, share, false, traded,
                                                    BattlemonHeldItems::ExpMul(member.heldItem));
        if (float const pct = sLegacyMgr->Mod(player, "battlemon_xp_pct"); pct > 0.0f)
            gained += uint32(gained * pct / 100.0f);
        if (row.level >= cap)
            gained = 0;
        BattlemonOwned const before = row;
        auto levels = AddExp(row, gained, cap);
        member.exp = row.exp;
        member.level = row.level;
        SendAddon(player, std::string("BM\tMSG\t") + member.name + " gained " + std::to_string(gained) +
                              " EXP. Points!");
        if (!levels.empty())
        {
            ApplyStats(member);
            leveled.push_back(member.ownedId);
            SendAddon(player, LevelUpLine(before, row));
        }
        for (uint32 lv : levels)
        {
            member.ind.friendship = BattlemonStatRules::ClampFriendship(
                member.ind.friendship + BattlemonStatRules::FriendshipLevelGain(
                    member.ind.friendship, BattlemonHeldItems::Is(member.heldItem, BattlemonHeldItems::Kind::SootheBell)));
            SendAddon(player, std::string("BM\tMSG\t") + member.name + " grew to level " + std::to_string(lv) + "!");
            TryLearnMoves(member, lv, player);
        }
    };

    for (BattlemonBattler* member : fighters)
    {
        award(*member, fightShare);
        AwardEvs(*member, enc.enemy); // stands, fought: earns the foe's EV yield
    }
    for (BattlemonBattler* member : sharers)
    {
        award(*member, shareShare);
        if (shareAll)
            AwardEvs(*member, enc.enemy); // Gen 6+: everyone the Exp. Share reaches earns EVs too
        else
            PersistBattler(*member);
    }
    SpreadPokerus(enc);
    for (uint32 id : leveled)
        QueueEvolution(player, id, static_cast<int>(BattlemonEvolution::Trigger::LevelUp));
}

// After a win, an infected party member may pass Pokerus to a neighbour in the party (one in three), mainline-style.
void BattlemonMgr::SpreadPokerus(BattlemonEncounter& enc)
{
    uint32 const now = NowSeconds();
    size_t const n = std::min<size_t>(enc.party.size(), 6);
    std::vector<bool> infected(n, false);
    for (size_t i = 0; i < n; ++i)
        infected[i] = BattlemonStatRules::PokerusActive(enc.party[i].ind.pokerus, enc.party[i].ind.pokerusUntil, now);
    for (size_t i = 0; i < n; ++i)
    {
        if (!infected[i])
            continue;
        for (int step : { -1, 1 })
        {
            if ((step < 0 && i == 0) || (step > 0 && i + 1 >= n))
                continue;
            BattlemonBattler& other = enc.party[i + step];
            if (!other.ownedId || other.ind.pokerus != 0 || !roll_chance_i(33))
                continue;
            other.ind.pokerus = 1;
            other.ind.pokerusUntil = now + BattlemonStatRules::PokerusSeconds(urand(0, 3));
            PersistBattler(other);
        }
    }
}

bool BattlemonMgr::WinItemPerks(Player* player, uint32 guid, std::vector<BattlemonBattler> const& party)
{
    // Pickup finds better things the higher its level, as in the main games (one roll of ten per win).
    static char const* const PICKUP[] = { "POTION", "ANTIDOTE", "SUPERPOTION", "GREATBALL", "REPEL", "ESCAPEROPE",
                                          "FULLHEAL", "HYPERPOTION", "ULTRABALL", "REVIVE", "RARECANDY", "SUNSTONE",
                                          "MOONSTONE", "HEARTSCALE", "FULLRESTORE", "MAXREVIVE", "PPUP", "MAXELIXIR" };
    constexpr uint32 PICKUP_COUNT = sizeof(PICKUP) / sizeof(PICKUP[0]);
    bool coin = false;
    bool gotItem = false;
    for (BattlemonBattler const& b : party)
    {
        if (!b.ownedId)
            continue;
        std::string const held = b.itemMoved ? b.itemOrigin : b.heldItem;
        if (BattlemonHeldItems::Is(held, BattlemonHeldItems::Kind::AmuletCoin))
            coin = true;
        if (!held.empty())
            continue;
        std::string const ability = BmPickAbility(b.species, b.ind.abilitySlot);
        std::string found;
        if (ability == "PICKUP" && roll_chance_i(10))
        {
            uint32 const band = std::min<uint32>(b.level / 10, PICKUP_COUNT - 9);
            found = PICKUP[band + urand(0, 8)];
        }
        else if (ability == "HONEYGATHER" && roll_chance_i(std::min<int>(50, 5 + static_cast<int>(b.level) / 2)))
            found = "HONEY";
        BattlemonItemDef const* def = found.empty() ? nullptr : GetItem(found);
        if (!def)
            continue;
        BagAdd(guid, found, 1);
        gotItem = true;
        DeliverAddon(player, "BM\tMSG\t" + b.name + " picked up " + def->name + "!");
    }
    if (gotItem)
        SendBag(player, guid);
    return coin;
}

void BattlemonMgr::AwardWinPoints(Player* player, std::vector<BattlemonBattler> const& party)
{
    uint32 guid = SessionLowGuid(player);
    bool const coin = WinItemPerks(player, guid, party);
    if (!_winPoints)
        return;
    uint32 const points = _winPoints * (coin ? 2 : 1);
    CharacterDatabase.DirectExecute(
        "UPDATE battlemon_account SET points = points + {} WHERE guid = {}", points, guid);
    uint32 total = 0;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT points FROM battlemon_account WHERE guid = {}", guid))
        total = result->Fetch()[0].Get<uint32>();
    SendAddon(player, "BM\tPOINTS\t" + std::to_string(total));
    SendAddon(player, std::string("BM\tMSG\tYou earned ") + std::to_string(points) + " Battlemon Points!"
                          + (coin ? " (Amulet Coin)" : ""));
}

void BattlemonMgr::AwardWinBalls(Player* player)
{
    if (!_winBalls)
        return;
    uint32 guid = SessionLowGuid(player);
    BagAdd(guid, "POKEBALL", _winBalls);
    SendBag(player, guid);
}

Creature* BattlemonMgr::FindSourceCreature(Player* player, ObjectGuid guid) const
{
    if (!player || guid.IsEmpty() || !player->GetMap())
        return nullptr;
    return player->GetMap()->GetCreature(guid);
}

void BattlemonMgr::DespawnSource(Player* player, BattlemonEncounter& enc)
{
    Creature* src = FindSourceCreature(player, enc.sourceCreature);
    enc.sourceCreature.Clear();
    if (!src)
        return;
    // World spawn comes back later and remorphs. Temp summons just vanish. A beaten Boss spot rests a while.
    sBattlemonOverworld->OnDefeated(src);
    src->DespawnOrUnsummon(0ms, Seconds(urand(90, 240)));
}

void BattlemonMgr::UnlockSource(Player* player, ObjectGuid guid)
{
    if (Creature* src = FindSourceCreature(player, guid))
    {
        src->RemoveUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
        BattlemonOverworld::instance()->Touch(src); // same species when the player comes back
    }
}

void BattlemonMgr::OnWildDoublesResult(Player* player, int winner, std::vector<BattlemonBattler> const& mine,
                                       std::vector<BattlemonBattler> const& foes, ObjectGuid source, bool skipCooldown)
{
    if (!player)
        return;
    BattlemonEncounter enc;
    enc.party = mine;
    enc.party.resize(6);
    enc.activeSlot = 1;
    for (uint8 i = 0; i < 6; ++i)
        if (enc.party[i].ownedId && !enc.party[i].fainted && enc.party[i].hp > 0)
        {
            enc.activeSlot = i + 1;
            break;
        }
    enc.seenMask = 0;
    for (uint8 i = 0; i < 6; ++i)
        if (enc.party[i].fought)
            enc.seenMask |= 1u << i;
    enc.sourceCreature = source;
    enc.skipCooldown = skipCooldown;
    if (winner != 0 || foes.empty())
    {
        bool standing = false;
        for (BattlemonBattler const& member : enc.party)
            standing = standing || (member.ownedId && !member.fainted && member.hp > 0);
        PersistParty(enc);
        if (!skipCooldown)
            BeginCooldown(SessionLowGuid(player));
        UnlockSource(player, source);
        if (standing)
            SendAddon(player, "BM\tMSG\tGot away safely!");
        else
            Blackout(player, enc.party);
        SendReady(player, EnsureAccount(player));
        return;
    }
    for (BattlemonBattler const& foe : foes)
    {
        enc.enemy = foe;
        AwardAndPersist(player, enc);
    }
    enc.rewardsDone = true;
    // A foe caught mid-battle is already in the bag: only the others are offered.
    std::vector<BattlemonBattler> catchable;
    for (BattlemonBattler const& foe : foes)
        if (!foe.caught)
            catchable.push_back(foe);
    bool busy = false; // this runs after the double's playback; a new fight may have started since
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(SessionObjectGuid(player));
        busy = it != _encounters.end() && it->second.active;
    }
    if (catchable.empty() || busy || IsExternallyReserved(player->GetGUID()))
    {
        FinishWin(player, enc);
        return;
    }
    enc.enemy = catchable.front();
    enc.catchQueue.assign(catchable.begin() + 1, catchable.end());
    enc.active = true;
    enc.catchPending = true;
    enc.catchAllowed = true;
    enc.catchThrowsLeft = _catchThrows;
    {
        std::lock_guard<std::mutex> g(_lock);
        _encounters[SessionObjectGuid(player)] = enc;
    }
    // Sent after the double's END has reached the client, so the overworld HUD takes it (in pet-battle mode).
    SendAddon(player, "BM\tWILD");
    SendAddon(player, FormatState(*ActiveBattler(enc), 'P'));
    SendAddon(player, FormatState(enc.enemy, 'E'));
    SendAddon(player, "BM\tMSG\tYou can try to catch " + enc.enemy.name + ".");
    SendAddon(player, std::string("BM\tCATCH\t1\t") + std::to_string(uint32(enc.catchThrowsLeft)) + "\t"
                          + std::to_string(uint32(_catchThrows)));
}

void BattlemonMgr::FinishWin(Player* player, BattlemonEncounter& enc)
{
    // A wild double battle offers each fainted foe in turn.
    if (!enc.catchQueue.empty())
    {
        enc.enemy = enc.catchQueue.front();
        enc.catchQueue.erase(enc.catchQueue.begin());
        enc.catchPending = true;
        enc.catchThrowsLeft = _catchThrows;
        SendAddon(player, FormatState(enc.enemy, 'E'));
        SendAddon(player, "BM\tMSG\tYou can try to catch " + enc.enemy.name + ".");
        SendAddon(player, std::string("BM\tCATCH\t1\t") + std::to_string(uint32(enc.catchThrowsLeft)) + "\t"
                              + std::to_string(uint32(_catchThrows)));
        return;
    }
    if (!enc.rewardsDone)
        AwardAndPersist(player, enc);
    PersistParty(enc);
    QuestCredit(player, BattlemonProgress::CREDIT_WILD_WIN);
    AwardWinPoints(player, enc.party);
    AwardWinBalls(player);
    if (!enc.skipCooldown)
        BeginCooldown(SessionLowGuid(player));
    enc.active = false;
    enc.catchPending = false;
    enc.catchThrowsLeft = 0;
    enc.raidBalls = 0;
    enc.forcedSwitch = false;
    DespawnSource(player, enc);
    SendAddon(player, "BM\tEND\tWIN");
    SendReady(player, EnsureAccount(player));
}

void BattlemonMgr::FinishLose(Player* player, BattlemonEncounter& enc)
{
    PersistParty(enc);
    if (!enc.skipCooldown)
        BeginCooldown(SessionLowGuid(player));
    enc.active = false;
    enc.forcedSwitch = false;
    UnlockSource(player, enc.sourceCreature);
    enc.sourceCreature.Clear();
    SendAddon(player, "BM\tMSG\tAll your Pokémon have fainted.");
    Blackout(player, enc.party);
    SendAddon(player, "BM\tEND\tLOSE");
    SendReady(player, EnsureAccount(player));
}

void BattlemonMgr::StartWild(Player* player)
{
    StartWild(player, 0, false, false);
}

bool BattlemonMgr::HasActiveEncounter(Player* player)
{
    if (!player)
        return false;
    std::lock_guard<std::mutex> g(_lock);
    auto it = _encounters.find(SessionObjectGuid(player));
    return it != _encounters.end() && it->second.active;
}

void BattlemonMgr::StartWild(Player* player, uint32 formId, bool shiny, bool skipCooldown,
                             ObjectGuid sourceCreature)
{
    if (player && IsExternallyReserved(player->GetGUID()))
    {
        SendAddon(player, "BM\tMSG\tFinish your pet duel first.");
        return;
    }
    if (player && HasActiveEncounter(player))
    {
        SendAddon(player, "BM\tMSG\tFinish your current battle first.");
        return;
    }
    if (_forms.empty())
    {
        SendAddon(player, "BM\tMSG\tBattlemon catalog is empty. Import forms.csv into battlemon_forms.");
        return;
    }

    BattlemonForm const* form = formId ? GetBattlemonForm(formId) : nullptr;
    if (formId && !form)
    {
        SendAddon(player, "BM\tMSG\tThat Battlemon is not in the catalog.");
        return;
    }

    BattlemonAccount acc = EnsureAccount(player);
    if (!skipCooldown)
    {
        uint32 wait = SecondsUntilReady(acc);
        if (wait > 0)
        {
            SendReady(player, acc);
            SendAddon(player, "BM\tMSG\tNo wild Battlemon yet. Check back in a few minutes.");
            return;
        }
    }

    uint32 guid = acc.guid;
    BattlemonEncounter enc;
    enc.party.resize(6);
    bool any = false;
    for (uint8 i = 1; i <= 6; ++i)
    {
        uint32 ownedId = PartyOwnedId(guid, i);
        if (!ownedId)
            continue;
        BattlemonOwned row = LoadOwnedById(ownedId);
        if (!row.id)
            continue;
        uint32 const cap = LevelCap(player);
        if (row.level > cap && !_obedience)
        {
            SendAddon(player, "BM\tMSG\tA party Pokemon exceeds your Pokemon Trainer level limit.");
            continue;
        }
        enc.party[i - 1] = MakeBattler(row);
        enc.party[i - 1].manualMega = true;
        // Above the badge cap it still fights, but may ignore orders.
        if (row.level > cap)
            enc.party[i - 1].obeyCap = static_cast<uint8>(cap);
        enc.party[i - 1].partySlot = i;
        enc.party[i - 1].side = 0;
        // Only fainting carries between battles. A bruised Pokemon turns up
        // healthy; a fainted one turns up down and cannot be sent out.
        if (row.hp == 0)
        {
            enc.party[i - 1].hp = 0;
            enc.party[i - 1].fainted = true;
        }
        any = true;
    }
    if (!any)
    {
        SendAddon(player, "BM\tMSG\tYou have no party. Set a lead in the Party screen.");
        return;
    }

    enc.activeSlot = FirstConsciousSlot(enc, 0);
    if (!enc.activeSlot)
    {
        SendAddon(player, "BM\tMSG\tYour whole team has fainted. Use a Revive, or give them time to come round.");
        return;
    }
    enc.seenMask = static_cast<uint8>(1u << (enc.activeSlot - 1));
    BattlemonBattler* lead = ActiveBattler(enc);
    uint32 const zoneId = player->GetZoneId();
    uint32 enemyLevel = lead ? sBattlemonSpawns->EnemyLevel(zoneId, ScaledEnemyLevel(lead->level)) : 1;
    // The party's first Pokemon, fainted or not, works its ability on the wild Pokemon met (as in the games).
    BattlemonBattler leader;
    std::string const leadAbility = LeadAbility(guid, &leader);
    // A world Pokemon fights at the level it shows.
    if (Creature* src = FindSourceCreature(player, sourceCreature))
        enemyLevel = std::clamp<uint32>(src->GetLevel(), 1, 100);
    else if (!form && lead)
    {
        auto reroll = [&]() { return sBattlemonSpawns->EnemyLevel(zoneId, ScaledEnemyLevel(lead->level)); };
        // Hustle, Pressure, Vital Spirit: half the time, a wild Pokemon from the top of the level range.
        if ((leadAbility == "HUSTLE" || leadAbility == "PRESSURE" || leadAbility == "VITALSPIRIT") && urand(0, 1))
            enemyLevel = std::max({ enemyLevel, reroll(), reroll() });
        // Intimidate, Keen Eye: half the time, a Pokemon five or more levels below the lead is passed over.
        if ((leadAbility == "INTIMIDATE" || leadAbility == "KEENEYE") && enemyLevel + 5 <= leader.level && urand(0, 1))
            enemyLevel = std::max(enemyLevel, reroll());
    }
    // A Pokemon picked here (not one clicked in the world, which already shows whether it is shiny) gets the Shiny
    // Charm's and an outbreak's extra rolls.
    bool const picked = !form;
    if (!form)
    {
        // On the water only swimmers turn up, on land no fish.
        BattlemonWild::Habitat const habitat = player->IsInWater() ? BattlemonWild::Habitat::WATER
                                                                   : BattlemonWild::Habitat::LAND;
        form = PickWildForm(zoneId, enemyLevel, player->GetMap(), true, habitat);
        // Static and Magnet Pull: half the time, an Electric or a Steel Pokemon if the area has one.
        char const* drawn = leadAbility == "STATIC" ? "ELECTRIC" : leadAbility == "MAGNETPULL" ? "STEEL" : nullptr;
        if (drawn && urand(0, 1))
            for (int tries = 0; tries < 12; ++tries)
            {
                BattlemonForm const* other = PickWildForm(zoneId, enemyLevel, player->GetMap(), true, habitat);
                BattlemonSpecies const* sp = other ? GetSpecies(other->speciesId) : nullptr;
                if (sp && (sp->type1 == drawn || sp->type2 == drawn))
                {
                    form = other;
                    break;
                }
            }
    }
    if (!form || !lead)
        return;

    if (!skipCooldown)
    {
        // Every _shinyEvery-th addon encounter is a guaranteed shiny.
        ++acc.encounterCount;
        shiny = _shinyEvery > 0 && (acc.encounterCount % _shinyEvery) == 0;
        SaveAccount(acc);
    }
    if (picked && !shiny)
        shiny = RollShinyRolls(BattlemonWild::WildExtraRolls(HasShinyCharm(acc.guid),
            sBattlemonSpawns->OutbreakShinyRolls(zoneId, form->speciesId) > 0,
            sBattlemonSpawns->OutbreakShinyRolls(zoneId, form->speciesId)));

    // Now and then two wild Pokemon appear together: a double battle on the duel engine, when the party has two
    // Pokemon able to fight.
    uint32 conscious = 0;
    for (BattlemonBattler const& member : enc.party)
        if (member.ownedId && !member.fainted && member.hp > 0)
            ++conscious;
    if (_extension && conscious >= 2 && _wildDoubleChance && urand(1, 100) <= _wildDoubleChance)
    {
        uint32 const partnerLevel = sBattlemonSpawns->EnemyLevel(zoneId, ScaledEnemyLevel(lead->level));
        if (BattlemonForm const* partner = PickWildForm(zoneId, partnerLevel, player->GetMap()))
        {
            std::vector<BattlemonBattler> foes = { MakeWild(*form, enemyLevel, shiny, true),
                                                   MakeWild(*partner, partnerLevel, false, true) };
            if (!sourceCreature.IsEmpty())
            {
                foes[0].ind.heightScalar = BattlemonOverworld::WildSize(sourceCreature, form->id);
                ApplyWildRank(foes[0], sBattlemonOverworld->RankOf(sourceCreature));
            }
            for (uint8 i = 0; i < foes.size(); ++i)
            {
                foes[i].side = 1;
                foes[i].partySlot = i + 1u;
                foes[i].heldItem = sBattlemonSpawns->RollHeldItem(foes[i].speciesId);
                ApplyLeadAbility(leadAbility, leader.ownedId ? &leader : nullptr, foes[i]);
            }
            // Two at once are one encounter: either may be the one a Nuzlocke catches.
            ChallengeEncounter(player, foes[0]);
            foes[1].challengeFirst = foes[0].challengeFirst || foes[1].shiny;
            if (_extension->StartWildDoubles(player, foes, sourceCreature, skipCooldown))
            {
                if (Creature* src = FindSourceCreature(player, sourceCreature))
                    src->SetUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
                return;
            }
        }
    }

    enc.enemy = MakeWild(*form, enemyLevel, shiny, true);
    enc.enemy.side = 1;
    // What it holds in the wild, from the games' tables (a Snorlax's Leftovers); it keeps it when caught.
    enc.enemy.heldItem = sBattlemonSpawns->RollHeldItem(enc.enemy.speciesId);
    ApplyLeadAbility(leadAbility, leader.ownedId ? &leader : nullptr, enc.enemy);
    ChallengeEncounter(player, enc.enemy);
    MarkSeen(SessionLowGuid(player), enc.enemy.speciesId);
    // The sprite in the world was sized by its guid: the battle and the catch keep that size.
    if (!sourceCreature.IsEmpty())
    {
        enc.enemy.ind.heightScalar = BattlemonOverworld::WildSize(sourceCreature, form->id);
        ApplyWildRank(enc.enemy, sBattlemonOverworld->RankOf(sourceCreature));
    }
    enc.active = true;
    enc.catchPending = false;
    enc.skipCooldown = skipCooldown;
    {
        std::lock_guard<std::mutex> g(_lock);
        enc.fished = _fishing.erase(player->GetGUID()) > 0;
    }
    enc.sourceCreature = sourceCreature;
    enc.forcedSwitch = false;
    enc.weather = BmWeather::None;
    enc.weatherTurns = 0;
    {
        BmCtx ctx{ _currentSession, this, &enc, false };
        CarryOverworldWeather(ctx, player);
        if (BattlemonBattler* p = ActiveBattler(enc))
        {
            BmOnSwitchIn(ctx, *p, enc.enemy);
            BmOnSwitchIn(ctx, enc.enemy, *p);
        }
    }
    {
        std::lock_guard<std::mutex> g(_lock);
        _encounters[SessionObjectGuid(player)] = enc;
    }
    if (Creature* src = FindSourceCreature(player, sourceCreature))
        src->SetUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
    BattlemonBattler* shown = ActiveBattler(enc);
    SendAddon(player, "BM\tWILD");
    if (shown)
        SendAddon(player, FormatState(*shown, 'P'));
    SendAddon(player, FormatState(enc.enemy, 'E'));
    SendCombatFx(player, enc);
    SendBattleParty(player, enc);
    if (enc.enemy.shiny)
    {
        SendAddon(player, "BM\tMSG\tSomething is sparkling...");
        SendAddon(player, std::string("BM\tMSG\tA wild SHINY ") + enc.enemy.name + " appeared!");
    }
    else
        SendAddon(player, std::string("BM\tMSG\tA wild ") + enc.enemy.name + " appeared!");
    if (enc.enemy.wildRank == 2)
        SendAddon(player, "BM\tMSG\tIt's a Boss Pokémon! It towers over you, and it will be very hard to catch.");
    else if (enc.enemy.wildRank == 1)
        SendAddon(player, "BM\tMSG\tIt's an Alpha! It looks much stronger than usual.");
}

void BattlemonMgr::RunAway(Player* player, bool forced)
{
    bool wasActive = false;
    bool skipCooldown = false;
    ObjectGuid source;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(SessionObjectGuid(player));
        if (it != _encounters.end() && it->second.active)
        {
            // A trapped Pokemon cannot flee either, unless it has Run Away or holds a Smoke Ball.
            BattlemonEncounter& enc = it->second;
            BattlemonBattler* cur = ActiveBattler(enc);
            std::string why;
            bool const standing = cur && !cur->fainted && cur->hp > 0;
            bool const sure = !standing || BmHasAbility(*cur, "RUNAWAY") || cur->heldItem == "SMOKEBALL";
            if (!forced && !sure && !BmCanSwitch(*cur, {&enc.enemy}, &why))
            {
                SendAddon(player, "BM\tMSG\t" + why);
                return;
            }
            // Leaving after the foe fainted (the catch prompt) is not an escape. Otherwise roll as the games do; a
            // failed attempt spends the turn and the wild Pokemon attacks.
            if (!forced && !sure && !enc.catchPending)
            {
                enc.runAttempts = std::min<uint8>(enc.runAttempts + 1, 50);
                if (!BattlemonWild::CanEscape(BmOrderSpeed(*cur, enc), BmOrderSpeed(enc.enemy, enc), enc.runAttempts,
                                              urand(0, 255)))
                {
                    SendAddon(player, "BM\tMSG\tCan't escape!");
                    WildFoeTurn(player, enc, cur);
                    return;
                }
            }
            wasActive = true;
            skipCooldown = it->second.skipCooldown;
            source = it->second.sourceCreature;
            PersistParty(it->second);
        }
        _encounters.erase(SessionObjectGuid(player));
    }
    UnlockSource(player, source);
    // Only a real escape from an addon Fight costs the encounter cooldown.
    if (wasActive)
    {
        if (!skipCooldown)
            BeginCooldown(SessionLowGuid(player));
        SendAddon(player, "BM\tMSG\tGot away safely!");
    }
    SendAddon(player, "BM\tEND\tRUN");
    if (wasActive)
        SendReady(player, EnsureAccount(player));
}

void BattlemonMgr::UseMove(Player* player, uint8 slotIndex, bool mega)
{
    // The Mega Ring (the Key Stone) is checked before taking the lock: BagCount queries the database.
    bool const keyStone = mega && HasKeyStone(SessionLowGuid(player));
    std::lock_guard<std::mutex> g(_lock);
    auto it = _encounters.find(SessionObjectGuid(player));
    if (it == _encounters.end() || !it->second.active || it->second.catchPending)
        return;
    BattlemonEncounter& enc = it->second;
    BattlemonBattler* cur = ActiveBattler(enc);
    if (!cur)
        return;
    cur->megaWanted = keyStone;
    // ActiveBattler hands back whatever sits in the slot, fainted or not. Without
    // this the turn runs as a no-op that still reprints the faint, which reads
    // like a real attack that missed.
    if (cur->fainted || cur->hp <= 0)
    {
        cur->fainted = true;
        if (!AnyConscious(enc))
        {
            FinishLose(player, enc);
            return;
        }
        enc.forcedSwitch = true;
        SendAddon(player, std::string("BM\tMSG\t") + cur->name + " can't fight. Choose another Pokémon!");
        SendBattleParty(player, enc);
        SendAddon(player, "BM\tSWITCHNEED");
        return;
    }

    BattlemonSlot* pSlot = nullptr;
    BattlemonSlot struggle;
    BattlemonMoveDef fallback;
    if (!cur->charging && !cur->mustRecharge)
    {
        if (slotIndex >= cur->moves.size() || !cur->moves[slotIndex].def)
            return;
        pSlot = &cur->moves[slotIndex];
        if (!BmMoveAllowed(*cur, *pSlot))
        {
            BattlemonMoveDef const* locked = GetMove(cur->choiceMove);
            SendAddon(player, "BM\tMSG\t" + cur->name + " can only use " + (locked ? locked->name : cur->choiceMove)
                                  + " while holding its Choice item!");
            return;
        }
        if (pSlot->pp <= 0)
        {
            bool const usable = std::any_of(cur->moves.begin(), cur->moves.end(), [](BattlemonSlot const& move)
            {
                return move.def && move.pp > 0;
            });
            if (usable)
            {
                SendAddon(player, "BM\tMSG\tThere's no PP left for this move!");
                return;
            }
            struggle.def = GetMove("STRUGGLE");
            if (!struggle.def)
            {
                fallback.internalName = "STRUGGLE";
                fallback.name = "Struggle";
                fallback.type = "NORMAL";
                fallback.category = "Physical";
                fallback.power = 50;
                fallback.accuracy = 100;
                fallback.functionCode = "StruggleRecoil"; // a quarter of max HP, typeless (BattlemonMovesExtra.cpp)
                struggle.def = &fallback;
            }
            pSlot = &struggle;
        }
    }

    BattlemonSlot* eSlot = PickEnemyMove(enc);

    auto movePri = [this, &enc](BattlemonBattler const& b, BattlemonSlot* slot) -> int32 {
        if (b.charging && !b.chargeMove.empty())
        {
            if (BattlemonMoveDef const* m = GetMove(b.chargeMove))
                return BmMovePriority(b, *m, enc);
        }
        if (slot && slot->def)
            return BmMovePriority(b, *slot->def, enc);
        return 0;
    };

    {
        BmCtx start{ _currentSession, this, &enc, false };
        BmRoundStart(start, *cur, pSlot ? pSlot->def : nullptr, &enc.enemy);
        BmRoundStart(start, enc.enemy, eSlot ? eSlot->def : nullptr, cur);
    }
    int32 pPri = movePri(*cur, pSlot);
    int32 ePri = movePri(enc.enemy, eSlot);
    uint32 pSpe = BmOrderSpeed(*cur, enc);
    uint32 eSpe = BmOrderSpeed(enc.enemy, enc);
    bool playerFirst = pPri > ePri || (pPri == ePri && (pSpe > eSpe || (pSpe == eSpe && urand(0, 1))));

    BmCtx ctx{ _currentSession, this, &enc, false };
    auto runAction = [&](BattlemonBattler& actor, BattlemonBattler& target, BattlemonSlot* slot, bool playerSide)
    {
        BmRunSingleAction(ctx, actor, target, slot, playerSide);
        SendAddon(player, FormatState(*cur, 'P'));
        SendAddon(player, FormatState(enc.enemy, 'E'));
        SendCombatFx(player, enc);
    };
    // After each action, a switching move may end the battle (1) or put another of your Pokemon in (2), which then
    // does not take the turn chosen for the one it replaced.
    if (playerFirst)
    {
        runAction(*cur, enc.enemy, pSlot, true);
        int const r = WildSwitchMoves(player, enc, ctx, cur);
        if (r == 1)
            return;
        if (!enc.enemy.fainted && !cur->fainted)
        {
            runAction(enc.enemy, *cur, eSlot, false);
            if (WildSwitchMoves(player, enc, ctx, cur) == 1)
                return;
        }
    }
    else
    {
        runAction(enc.enemy, *cur, eSlot, false);
        int const r = WildSwitchMoves(player, enc, ctx, cur);
        if (r == 1)
            return;
        if (r == 0 && !enc.enemy.fainted && !cur->fainted)
        {
            runAction(*cur, enc.enemy, pSlot, true);
            if (WildSwitchMoves(player, enc, ctx, cur) == 1)
                return;
        }
    }

    if (!enc.enemy.fainted && !cur->fainted)
        BmEndOfRound(ctx, *cur, enc.enemy);

    bool const leaves = ctx.uturn && ctx.uturnBy == cur;
    if (leaves && ctx.batonPass)
        enc.baton = BmCaptureBaton(*cur);
    FinishTurn(player, enc, *cur, leaves);
}

BattlemonSlot* BattlemonMgr::PickEnemyMove(BattlemonEncounter& enc) const
{
    if (enc.enemy.charging || enc.enemy.mustRecharge || enc.enemy.moves.empty())
        return nullptr;
    std::vector<uint8> usable;
    for (uint8 i = 0; i < enc.enemy.moves.size(); ++i)
        if (enc.enemy.moves[i].def && enc.enemy.moves[i].pp > 0)
            usable.push_back(i);
    if (!usable.empty())
        return &enc.enemy.moves[usable[urand(0, static_cast<uint32>(usable.size() - 1))]];
    if (enc.enemy.moves[0].def)
        return &enc.enemy.moves[0];
    return nullptr;
}

// Everything that happens after both sides have acted, shared by attacking and
// by spending the turn on an item.
void BattlemonMgr::FinishTurn(Player* player, BattlemonEncounter& enc, BattlemonBattler& cur, bool uturn)
{
    ++enc.turn;
    SendAddon(player, FormatState(cur, 'P'));
    SendAddon(player, FormatState(enc.enemy, 'E'));
    SendCombatFx(player, enc);
    SendBattleParty(player, enc);

    if (enc.enemy.fainted)
    {
        SendAddon(player, std::string("BM\tMSG\t") + enc.enemy.name + " fainted!");
        // Duplicates are allowed, so every faint offers a throw.
        enc.catchPending = true;
        enc.catchAllowed = true;
        enc.catchThrowsLeft = _catchThrows;
        SendAddon(player, std::string("BM\tCATCH\t1\t") + std::to_string(uint32(enc.catchThrowsLeft))
                              + "\t" + std::to_string(uint32(_catchThrows)));
        return;
    }
    // Anything that drove HP to zero counts, not just damage that set the flag,
    // or a Pokemon can sit on the field at 0 HP and the fight never resolves.
    if (cur.fainted || cur.hp <= 0)
    {
        cur.fainted = true;
        PersistBattler(cur);
        SendAddon(player, std::string("BM\tMSG\t") + cur.name + " fainted!");
        SendBattleParty(player, enc);
        uint8 next = FirstConsciousSlot(enc, enc.activeSlot);
        if (!next)
        {
            FinishLose(player, enc);
            return;
        }
        enc.forcedSwitch = true;
        SendAddon(player, "BM\tSWITCHNEED");
        return;
    }
    if (uturn && FirstConsciousSlot(enc, enc.activeSlot))
    {
        enc.forcedSwitch = true;
        SendAddon(player, "BM\tSWITCHNEED");
    }
}

// The wild battle ends without a winner (a Pokemon was driven off or teleported away), like running.
void BattlemonMgr::EndWildEscape(Player* player, BattlemonEncounter& enc, std::string const& text)
{
    PersistParty(enc);
    if (!enc.skipCooldown)
        BeginCooldown(SessionLowGuid(player));
    enc.active = false;
    enc.forcedSwitch = false;
    UnlockSource(player, enc.sourceCreature);
    enc.sourceCreature.Clear();
    SendAddon(player, "BM\tMSG\t" + text);
    SendAddon(player, "BM\tEND\tRUN");
    SendReady(player, EnsureAccount(player));
}

// Switching moves in a wild battle, run right after the action that used them. Roar or Dragon Tail on the wild
// Pokemon, or a Teleport by either side, ends the battle (1). The wild Pokemon's Roar drags yours out for a random
// conscious team member (2). A wild Pokemon's U-turn has nobody to switch to and is ignored. 0 otherwise.
int BattlemonMgr::WildSwitchMoves(Player* player, BattlemonEncounter& enc, BmCtx& ctx, BattlemonBattler*& cur)
{
    BattlemonBattler* const dragged = ctx.dragged;
    bool const teleport = ctx.teleport;
    BattlemonBattler* const by = ctx.uturnBy;
    ctx.dragged = nullptr;
    ctx.teleport = false;
    if (by == &enc.enemy)
    {
        ctx.uturn = false;
        ctx.uturnBy = nullptr;
        ctx.batonPass = false;
    }
    if (dragged == &enc.enemy && !enc.enemy.fainted && enc.enemy.hp > 0)
    {
        EndWildEscape(player, enc, "The wild " + enc.enemy.name + " fled!");
        return 1;
    }
    if (teleport && by == &enc.enemy)
    {
        EndWildEscape(player, enc, "The wild " + enc.enemy.name + " teleported away!");
        return 1;
    }
    if (teleport && by == cur)
    {
        EndWildEscape(player, enc, "Got away safely!");
        return 1;
    }
    if (!dragged || dragged != cur || cur->fainted || cur->hp <= 0)
        return 0;
    std::vector<uint8> bench;
    for (uint8 slot = 1; slot <= enc.party.size() && slot <= 6; ++slot)
    {
        BattlemonBattler const& b = enc.party[slot - 1];
        if (slot != enc.activeSlot && b.ownedId && !b.fainted && b.hp > 0)
            bench.push_back(slot);
    }
    if (bench.empty())
        return 0;
    uint8 const slot = bench[urand(0, static_cast<uint32>(bench.size() - 1))];
    BmOnSwitchOut(*cur);
    PersistBattler(*cur);
    enc.activeSlot = slot;
    enc.seenMask |= static_cast<uint8>(1u << (slot - 1));
    cur = ActiveBattler(enc);
    BmOnSwitchIn(ctx, *cur, enc.enemy);
    SendAddon(player, "BM\tMSG\t" + cur->name + " was dragged out!");
    SendAddon(player, FormatState(*cur, 'P'));
    SendBattleParty(player, enc);
    return 2;
}

// A bag item used in battle, shared by wild and trainer battles. X items and PP restorers work on `active`, the
// Pokemon out; medicine on `target` (null = the one out), and a revive must name a fainted member. Returns why it
// cannot be used, or "" when it can; with `apply` it also takes the item from the bag and uses it.
std::string BattlemonMgr::BattleItem(Player* player, uint32 owner, std::string const& item, BattlemonBattler& active,
                                     BattlemonBattler* target, BmCtx& ctx, bool apply,
                                     std::function<void(std::string const&)> const& say)
{
    if (ChallengeNoItems(owner))
        return "Hardcore Nuzlocke: no items from the bag in battle.";
    BmStat xStat = BmStat::Atk;
    bool const xItem = XItemStat(item, xStat);
    BattlemonItemDef const* def = GetItem(item);
    bool const ppItem = item == "ETHER" || item == "MAXETHER" || item == "ELIXIR" || item == "MAXELIXIR"
        || item == "LEPPABERRY";
    if (!def || (def->battleUse != "OnPokemon" && !xItem && !ppItem))
        return "You can't use that here.";
    if (BagCount(owner, item) < 1)
        return "You have no " + def->name + "s left!";
    auto take = [&]() -> bool
    {
        if (!BagTake(owner, item, 1))
            return false;
        SendBag(player, owner);
        say("You used a " + def->name + ".");
        return true;
    };

    if (xItem)
    {
        if (active.stages[static_cast<int>(xStat)] >= 6)
            return active.name + " can't go any higher.";
        if (!apply)
            return "";
        if (!take())
            return "You have no " + def->name + "s left!";
        BmChangeStage(ctx, active, &active, xStat, 2, true);
        return "";
    }

    if (ppItem)
    {
        // Elixirs restore every move of the Pokemon that is out; an Ether (or a Leppa Berry) the move lowest on PP.
        bool const all = item == "ELIXIR" || item == "MAXELIXIR";
        bool const full = item == "MAXETHER" || item == "MAXELIXIR";
        BattlemonSlot* lowest = nullptr;
        for (BattlemonSlot& slot : active.moves)
            if (slot.def && slot.pp < slot.maxPp
                && (!lowest || slot.pp * lowest->maxPp < lowest->pp * slot.maxPp))
                lowest = &slot;
        if (!lowest)
            return "It won't have any effect. " + active.name + "'s moves are at full PP.";
        if (!apply)
            return "";
        if (!take())
            return "You have no " + def->name + "s left!";
        for (BattlemonSlot& slot : active.moves)
            if (slot.def && (all || &slot == lowest))
                slot.pp = full ? slot.maxPp : std::min(slot.maxPp, slot.pp + 10);
        say(active.name + "'s PP was restored.");
        return "";
    }

    bool const revive = IsReviveItem(item);
    if (!target)
    {
        if (revive)
            return "Choose a fainted Pokémon to revive.";
        target = &active;
    }
    bool const targetDown = target->fainted || target->hp <= 0;
    if (revive != targetDown)
        return revive ? target->name + " has not fainted." : target->name + " has fainted. Use a Revive first.";

    int32 heal = 0;
    if (!def->healAmount.empty())
    {
        if (def->healAmount == "full")
            heal = target->maxHp;
        else if (def->healAmount == "half")
            heal = target->maxHp / 2;
        else if (def->healAmount == "quarter")
            heal = target->maxHp / 4;
        else
            heal = atoi(def->healAmount.c_str());
    }
    BmStatus const cures = CureFor(item);
    bool const curesAll = CuresEverything(item);
    bool const wouldCure = (curesAll || cures != BmStatus::None)
        && target->status != BmStatus::None
        && (curesAll || target->status == cures
            || (cures == BmStatus::PSN && target->status == BmStatus::TOX));
    if (heal <= 0 && !wouldCure)
        return curesAll || cures != BmStatus::None ? target->name + " has nothing to cure." : "You can't use that here.";
    if (heal > 0 && !revive && target->hp >= target->maxHp && !wouldCure)
        return target->name + " is already at full health.";
    if (!apply)
        return "";
    if (!take())
        return "You have no " + def->name + "s left!";

    if (revive)
    {
        target->fainted = false;
        target->status = BmStatus::None;
        target->statusTurns = 0;
        target->hp = std::max<int32>(1, std::min<int32>(target->maxHp, heal));
        say(target->name + " was revived!");
        return "";
    }
    if (heal > 0)
    {
        int32 const before = target->hp;
        target->hp = std::min<int32>(target->maxHp, target->hp + heal);
        say(target->name + " recovered " + std::to_string(target->hp - before) + " HP!");
    }
    if (wouldCure)
    {
        target->status = BmStatus::None;
        target->statusTurns = 0;
        say(target->name + " shook off its condition!");
    }
    return "";
}

// The wild Pokemon's half of a turn you spent on an item or a ball.
void BattlemonMgr::WildFoeTurn(Player* player, BattlemonEncounter& enc, BattlemonBattler* cur)
{
    BmCtx ctx{ _currentSession, this, &enc, false };
    if (BattlemonSlot* eSlot = PickEnemyMove(enc))
        BmRunSingleAction(ctx, enc.enemy, *cur, eSlot, false);
    if (WildSwitchMoves(player, enc, ctx, cur) == 1)
        return;
    if (!enc.enemy.fainted && !cur->fainted)
        BmEndOfRound(ctx, *cur, enc.enemy);
    FinishTurn(player, enc, *cur, false);
}

void BattlemonMgr::UseItem(Player* player, std::string const& item, uint8 targetSlot)
{
    if (IsEscapeItem(item))
    {
        // Every BattlemonMgr encounter is a wild one, so these always work here (trainers use the duel engine).
        if (!HasActiveEncounter(player))
            return;
        if (ChallengeNoItems(SessionLowGuid(player)))
        {
            SendAddon(player, "BM\tMSG\tHardcore Nuzlocke: no items from the bag in battle.");
            return;
        }
        BattlemonItemDef const* def = GetItem(item);
        if (!BagTake(SessionLowGuid(player), item, 1))
        {
            SendAddon(player, "BM\tMSG\tYou have none of those left.");
            return;
        }
        SendBag(player, SessionLowGuid(player));
        SendAddon(player, "BM\tMSG\tYou used the " + (def ? def->name : item) + "!");
        RunAway(player, true);
        return;
    }
    std::lock_guard<std::mutex> g(_lock);
    auto it = _encounters.find(SessionObjectGuid(player));
    if (it == _encounters.end() || !it->second.active || it->second.catchPending)
        return;
    BattlemonEncounter& enc = it->second;
    BattlemonBattler* cur = ActiveBattler(enc);
    if (!cur)
        return;

    // Nothing can be used while you still owe a switch: the turn that follows
    // would resolve against a battler that is not standing. Reviving the bench
    // has to wait until something conscious is out, exactly as switching does.
    if (cur->fainted || cur->hp <= 0)
    {
        cur->fainted = true;
        if (!AnyConscious(enc))
        {
            FinishLose(player, enc);
            return;
        }
        enc.forcedSwitch = true;
        SendAddon(player, std::string("BM\tMSG\t") + cur->name + " can't fight. Choose another Pokémon!");
        SendBattleParty(player, enc);
        SendAddon(player, "BM\tSWITCHNEED");
        return;
    }

    BattlemonBattler* target = targetSlot >= 1 && targetSlot <= 6 && enc.party[targetSlot - 1].ownedId
        ? &enc.party[targetSlot - 1] : nullptr;
    BmCtx ctx{ _currentSession, this, &enc, false };
    auto say = [&](std::string const& text) { SendAddon(player, "BM\tMSG\t" + text); };
    std::string const why = BattleItem(player, SessionLowGuid(player), item, *cur, target, ctx, true, say);
    if (!why.empty())
    {
        say(why); // refusing costs nothing; the turn is not spent
        return;
    }
    if (target && IsReviveItem(item))
        PersistBattler(*target);
    // Using an item is your action for the turn, so the foe still attacks.
    WildFoeTurn(player, enc, cur);
}

// Out of battle a Pokemon is either healthy or fainted, so the only item that
// really does anything here is a revive. The rest are accepted and refused with
// a reason rather than silently ignored.
void BattlemonMgr::BagUse(Player* player, std::string const& item, uint32 ownedId, int stat)
{
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(SessionObjectGuid(player));
        if (it != _encounters.end() && it->second.active)
        {
            SendAddon(player, "BM\tMSG\tUse the bag inside the battle menu during a fight.");
            return;
        }
    }

    uint32 guid = SessionLowGuid(player);
    EnsureAccount(player);

    BattlemonItemDef const* def = GetItem(item);
    if (!def)
    {
        SendAddon(player, "BM\tMSG\tYou can't use that.");
        return;
    }
    BattlemonOwned row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != guid)
    {
        SendAddon(player, "BM\tMSG\tChoose one of your Pokémon.");
        return;
    }

    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const name = form ? form->name : "Your Pokémon";
    uint32 const maxHp = MaxHpFor(row);

    if (IsReviveItem(item))
    {
        if (row.hp > 0)
        {
            SendAddon(player, "BM\tMSG\t" + name + " has not fainted.");
            return;
        }
        uint32 restored = maxHp;
        if (def->healAmount == "half")
            restored = std::max<uint32>(1u, maxHp / 2);
        if (!BagTake(guid, item, 1))
        {
            SendAddon(player, "BM\tMSG\tYou have no " + def->name + "s left!");
            return;
        }
        CharacterDatabase.Execute(
            "UPDATE battlemon_owned SET hp = {}, fainted_at = 0 WHERE id = {}", restored, row.id);
        SendBag(player, guid);
        SendOwnedList(player, guid);
        SendAddon(player, "BM\tMSG\tYou used a " + def->name + ". " + name + " was revived!");
        return;
    }

    if (BattlemonStats::EvItem const* evItem = BattlemonStats::FindEvItem(item.c_str()))
    {
        BattlemonStats::Individual trial = row.ind;
        if (BattlemonStats::ApplyEvItem(trial, *evItem) == 0)
        {
            SendAddon(player, "BM\tMSG\t" + name + (evItem->delta > 0 ? " can't take any more of that." : " has no effort to lose."));
            return;
        }
        if (!BagTake(guid, item, 1))
        {
            SendAddon(player, "BM\tMSG\tYou have no " + def->name + "s left!");
            return;
        }
        row.ind = trial;
        // Vitamins make a Pokemon a little less fond of its trainer; the EV-lowering berries do the opposite.
        bool const vitamin = evItem->delta == 10;
        if (vitamin || evItem->delta < 0)
            row.ind.friendship = BattlemonStatRules::ClampFriendship(row.ind.friendship +
                (vitamin ? BattlemonStatRules::FriendshipVitamin(row.ind.friendship)
                         : BattlemonStatRules::FriendshipBerry(row.ind.friendship)));
        CharacterDatabase.Execute("UPDATE battlemon_owned SET ev_hp = {}, ev_atk = {}, ev_def = {}, ev_spa = {}, "
                                  "ev_spd = {}, ev_spe = {}, friendship = {} WHERE id = {}", row.ind.ev[0], row.ind.ev[1],
                                  row.ind.ev[2], row.ind.ev[3], row.ind.ev[4], row.ind.ev[5],
                                  uint32(row.ind.friendship), row.id);
        SendBag(player, guid);
        SendOwnedList(player, guid);
        SendAddon(player, "BM\tMSG\tYou used a " + def->name + ". " + name + (evItem->delta > 0 ? " got stronger!" : " relaxed."));
        return;
    }
    if (int const nature = BattlemonStats::MintNature(item.c_str()); nature >= 0)
    {
        if (row.ind.nature == nature)
        {
            SendAddon(player, "BM\tMSG\t" + name + " already has that nature.");
            return;
        }
        if (!BagTake(guid, item, 1))
        {
            SendAddon(player, "BM\tMSG\tYou have no " + def->name + "s left!");
            return;
        }
        CharacterDatabase.Execute("UPDATE battlemon_owned SET nature = {} WHERE id = {}", nature, row.id);
        SendBag(player, guid);
        SendOwnedList(player, guid);
        SendAddon(player, "BM\tMSG\tYou used a " + def->name + ". " + name + "'s stats will now grow differently!");
        return;
    }
    if (IsEvolutionItem(item))
    {
        EvolveWithItem(player, row, item);
        return;
    }
    if (item == "BOTTLECAP" || item == "GOLDBOTTLECAP")
    {
        // Hyper Training: the chosen stat (or all of them for the gold cap) counts as a perfect IV in battle.
        bool const gold = item == "GOLDBOTTLECAP";
        if (row.level < _hyperTrainLevel)
        {
            SendAddon(player, "BM\tMSG\t" + name + " must be at least level " + std::to_string(_hyperTrainLevel) +
                                  " to be Hyper Trained.");
            return;
        }
        if (!gold && (stat < 0 || stat >= static_cast<int>(BattlemonStats::Stat::COUNT)))
        {
            SendAddon(player, "BM\tMSG\tChoose which stat to train.");
            return;
        }
        uint8 const wanted = gold ? 0x3F : static_cast<uint8>(1u << stat);
        uint8 todo = 0;
        for (uint8 i = 0; i < BattlemonStats::Stat::COUNT; ++i)
            if ((wanted >> i & 1) && !(row.ind.hyper >> i & 1) && row.ind.iv[i] < BattlemonStats::MAX_IV)
                todo |= static_cast<uint8>(1u << i);
        if (!todo)
        {
            SendAddon(player, "BM\tMSG\tIt won't have any effect on " + name + ".");
            return;
        }
        if (!BagTake(guid, item, 1))
        {
            SendAddon(player, "BM\tMSG\tYou have no " + def->name + "s left!");
            return;
        }
        row.ind.hyper |= todo;
        CharacterDatabase.Execute("UPDATE battlemon_owned SET hyper_mask = {} WHERE id = {}", uint32(row.ind.hyper), row.id);
        SendBag(player, guid);
        SendOwnedList(player, guid);
        SendAddon(player, "BM\tMSG\tYou used a " + def->name + ". " + name + " looks stronger than its stats show!");
        return;
    }
    if (item == "PPUP" || item == "PPMAX")
    {
        // A move slot (0-3, sent in the stat field) gains one PP Up, or all three with PP Max.
        if (stat < 0 || stat > 3 || row.move[stat].empty())
        {
            SendAddon(player, "BM\tMSG\tChoose which of " + name + "'s moves to boost.");
            return;
        }
        uint8 const have = static_cast<uint8>((row.ind.ppUps >> (2 * stat)) & 3);
        uint8 const want = item == "PPMAX" ? 3 : static_cast<uint8>(std::min(3, have + 1));
        BattlemonMoveDef const* move = GetMove(row.move[stat]);
        std::string const moveName = move ? move->name : row.move[stat];
        if (want <= have || (move && move->pp <= 1))
        {
            SendAddon(player, "BM\tMSG\t" + moveName + "'s PP can't go any higher.");
            return;
        }
        if (!BagTake(guid, item, 1))
        {
            SendAddon(player, "BM\tMSG\tYou have no " + def->name + "s left!");
            return;
        }
        row.ind.ppUps = static_cast<uint8>((row.ind.ppUps & ~(3u << (2 * stat))) | (want << (2 * stat)));
        CharacterDatabase.Execute("UPDATE battlemon_owned SET pp_ups = {} WHERE id = {}", uint32(row.ind.ppUps), row.id);
        int32 const base = move ? move->pp : 5;
        SendBag(player, guid);
        SendAddon(player, Acore::StringFormat("BM\tMSG\t{}'s {} PP rose to {}.", name, moveName, base + base * want / 5));
        SendMonInfo(player, row.id);
        return;
    }
    if (std::string const tmMove = BattlemonTms::MoveFor(item); !tmMove.empty())
    {
        // A TM or HM teaches a move from the Pokemon's own pools and is not used up. The move becomes "taught" (free
        // in the move manager from then on) and is offered through the usual learn prompt.
        BattlemonMoveDef const* move = GetMove(tmMove);
        std::string const moveName = move ? move->name : tmMove;
        if (BagCount(guid, item) < 1 || !move)
        {
            SendAddon(player, "BM\tMSG\tYou don't have that machine.");
            return;
        }
        if (BattlemonMoveSlots::Knows(row.move, tmMove))
        {
            SendAddon(player, "BM\tMSG\t" + name + " already knows " + moveName + ".");
            return;
        }
        bool learnable = false;
        for (BattlemonLegalMove const& m : LegalMoves(row))
            learnable = learnable || m.moveInternal == tmMove;
        if (!learnable)
        {
            SendAddon(player, "BM\tMSG\t" + name + " can't learn " + moveName + ".");
            return;
        }
        CharacterDatabase.DirectExecute(
            "REPLACE INTO battlemon_owned_taught (owned_id, move_internal_name) VALUES ({}, {})", row.id, SqlQuote(tmMove));
        CharacterDatabase.DirectExecute(
            "INSERT IGNORE INTO battlemon_learn_offer (owned_id, move_internal_name, level) VALUES ({}, {}, {})", row.id,
            SqlQuote(tmMove), row.level);
        SendAddon(player, "BM\tMSG\tYou booted up the " + def->name + ". " + name + " wants to learn " + moveName + ".");
        SendLearnOffer(player);
        return;
    }
    // Ethers and Elixirs restore PP, which only runs down inside a battle: they are used from the battle bag.
    if (item == "ETHER" || item == "MAXETHER" || item == "ELIXIR" || item == "MAXELIXIR")
    {
        SendAddon(player, "BM\tMSG\t" + def->name + " restores PP during a battle. Use it from the battle bag.");
        return;
    }
    uint32 const candyExp = BattlemonStats::CandyExp(item.c_str());
    if (item == "RARECANDY" || candyExp)
    {
        BattlemonSpecies const* sp = GetSpecies(row.speciesId);
        std::string const growth = sp ? sp->growthRate : "Medium";
        uint32 const cap = LevelCap(player);
        if (row.level >= std::min<uint32>(100, cap))
        {
            SendAddon(player, "BM\tMSG\t" + name + " can't grow any higher right now.");
            return;
        }
        if (!BagTake(guid, item, 1))
        {
            SendAddon(player, "BM\tMSG\tYou have no " + def->name + "s left!");
            return;
        }
        uint32 const nextLevelExp = ExpAtLevel(growth, row.level + 1);
        uint32 const amount = candyExp ? candyExp : nextLevelExp - std::min(row.exp, nextLevelExp);
        BattlemonOwned const before = row;
        auto const levels = AddExp(row, amount, cap);
        if (row.hp > 0)
            row.hp = MaxHpFor(row);
        for (size_t i = 0; i < levels.size(); ++i)
            row.ind.friendship = BattlemonStatRules::ClampFriendship(row.ind.friendship +
                BattlemonStatRules::FriendshipLevelGain(
                    row.ind.friendship, BattlemonHeldItems::Is(row.heldItem, BattlemonHeldItems::Kind::SootheBell)));
        CharacterDatabase.Execute("UPDATE battlemon_owned SET level = {}, exp = {}, hp = {}, friendship = {} WHERE id = {}",
                                  row.level, row.exp, row.hp, uint32(row.ind.friendship), row.id);
        BattlemonBattler learner = MakeBattler(row);
        for (uint32 lv : levels)
            TryLearnMoves(learner, lv, player);
        if (!levels.empty())
            QueueEvolution(player, row.id, static_cast<int>(BattlemonEvolution::Trigger::LevelUp));
        SendBag(player, guid);
        SendOwnedList(player, guid);
        SendAddon(player, "BM\tMSG\t" + name + (levels.empty() ? std::string(" gained some experience.")
                                                              : " grew to level " + std::to_string(row.level) + "!"));
        if (!levels.empty())
            SendAddon(player, LevelUpLine(before, row));
        SendLearnOffer(player); // moves, then a waiting evolution
        return;
    }
    if (row.hp == 0)
    {
        SendAddon(player, "BM\tMSG\t" + name + " has fainted. Only a Revive will help.");
        return;
    }
    // Damage does not carry between battles, so a healthy Pokemon is always at
    // full health out here and there is nothing for a potion or cure to fix.
    SendAddon(player, "BM\tMSG\t" + name + " is fit and ready. Save that for a battle.");
}

float BattlemonMgr::BallMultiplier(std::string const& ball) const
{
    if (ball == "GREATBALL")
        return _greatBallMult;
    if (ball == "ULTRABALL")
        return _ultraBallMult;
    return 1.f;
}

// The Gen 3-4 odds of a ball thrown at a wild Pokemon still standing, in thousandths.
// The special balls, as in Scarlet / Violet (Gen 7 for the Apricorn balls): each multiplies the catch odds when its
// condition holds; the Heavy Ball changes the catch rate instead.
float BattlemonMgr::BallMultiplier(std::string const& ball, BattlemonBattler const& foe, BallContext const& at,
                                   int32& rateAdd) const
{
    rateAdd = 0;
    BattlemonSpecies const* sp = foe.species;
    auto has = [&](char const* type) { return sp && (sp->type1 == type || sp->type2 == type); };
    if (ball == "GREATBALL")
        return _greatBallMult;
    if (ball == "ULTRABALL")
        return _ultraBallMult;
    if (ball == "SAFARIBALL" || ball == "SPORTBALL")
        return 1.5f;
    if (ball == "NETBALL")
        return has("WATER") || has("BUG") ? 3.5f : 1.f;
    if (ball == "DIVEBALL")
        return at.water || at.fished ? 3.5f : 1.f;
    if (ball == "NESTBALL")
        return foe.level < 30 ? std::max(1.f, (41.f - float(foe.level)) / 10.f) : 1.f;
    if (ball == "REPEATBALL")
        return at.owner && CharacterDatabase.Query(
            "SELECT 1 FROM battlemon_owned WHERE (guid = {0} OR ot_guid = {0}) AND species_id = {1} LIMIT 1", at.owner,
            foe.speciesId) ? 3.5f : 1.f;
    if (ball == "TIMERBALL")
        return std::min(4.f, 1.f + float(at.turn) * 1229.f / 4096.f);
    if (ball == "DUSKBALL")
        return at.dark ? 3.f : 1.f;
    if (ball == "QUICKBALL")
        return at.turn == 0 ? 5.f : 1.f;
    if (ball == "FASTBALL")
        return sp && sp->spe >= 100 ? 4.f : 1.f;
    if (ball == "LEVELBALL" && at.mine)
        return at.mine->level >= foe.level * 4 ? 8.f : at.mine->level >= foe.level * 2 ? 4.f
             : at.mine->level > foe.level ? 2.f : 1.f;
    if (ball == "LUREBALL")
        return at.fished ? 4.f : 1.f;
    if (ball == "MOONBALL")
        return sp && sp->evolutions.find("MOONSTONE") != std::string::npos ? 4.f : 1.f;
    if (ball == "LOVEBALL" && at.mine)
        return at.mine->speciesId == foe.speciesId && at.mine->gender != 'N' && foe.gender != 'N'
            && at.mine->gender != foe.gender ? 8.f : 1.f;
    if (ball == "HEAVYBALL" && sp)
    {
        float const kg = sp->weight;
        rateAdd = kg < 100.f ? -20 : kg < 200.f ? 0 : kg < 300.f ? 20 : 30;
        return 1.f;
    }
    if (ball == "DREAMBALL")
        return foe.status == BmStatus::SLP ? 4.f : 1.f;
    if (ball == "BEASTBALL")
    {
        static uint32 const beasts[] = { 793, 794, 795, 796, 797, 798, 799, 803, 804, 805, 806 };
        return std::find(std::begin(beasts), std::end(beasts), foe.speciesId) != std::end(beasts) ? 5.f : 0.1f;
    }
    return 1.f; // Poke, Premier, Luxury, Heal, Friend, Cherish: no bonus
}

BattlemonMgr::BallContext BattlemonMgr::MakeBallContext(Player* player, uint32 turn, bool fished,
                                                        BattlemonBattler const* mine) const
{
    BallContext at;
    at.turn = turn;
    at.fished = fished;
    at.mine = mine;
    if (player)
    {
        at.owner = player->GetGUID().GetCounter();
        at.water = player->IsInWater();
        bool const night = BattlemonWild::PeriodOf(GameTime::GetWorldHour())
            == BattlemonWild::NIGHT;
        at.dark = night || !player->IsOutdoors();
    }
    return at;
}

void BattlemonMgr::MarkFishing(Player* player)
{
    std::lock_guard<std::mutex> g(_lock);
    _fishing.insert(player->GetGUID());
}

std::string BattlemonMgr::LeadAbility(uint32 guid, BattlemonBattler* leader)
{
    BattlemonOwned const row = LoadOwnedById(PartyOwnedId(guid, 1));
    if (!row.id)
        return "";
    if (leader)
        *leader = MakeBattler(row);
    return BmPickAbility(GetSpecies(row.speciesId), row.ind.abilitySlot);
}

void BattlemonMgr::ApplyLeadAbility(std::string const& lead, BattlemonBattler const* leader, BattlemonBattler& foe)
{
    if (lead == "SYNCHRONIZE" && leader)
    {
        // Gen 8+: always the lead's nature.
        foe.ind.nature = leader->ind.nature;
        ApplyStats(foe);
        foe.hp = foe.maxHp;
    }
    if (lead == "CUTECHARM" && leader && leader->gender != 'N' && foe.gender != 'N' && foe.species
        && foe.species->genderRatio.find("Always") == std::string::npos && urand(1, 3) <= 2)
        foe.gender = leader->gender == 'M' ? 'F' : 'M';
    if ((lead == "COMPOUNDEYES" || lead == "SUPERLUCK") && foe.heldItem.empty())
        foe.heldItem = sBattlemonSpawns->RollHeldItem(foe.speciesId); // a second try at its held item
}

void BattlemonMgr::Blackout(Player* player, std::vector<BattlemonBattler> const& team)
{
    if (!player)
        return;
    ChallengeBlackout(player);
    uint32 const guid = player->GetGUID().GetCounter();
    // The Gen 4+ prize money: a base by badge count times the highest level in the party.
    static uint32 const base[9] = { 8, 16, 24, 36, 48, 64, 80, 100, 120 };
    uint32 level = 1;
    for (BattlemonBattler const& member : team)
        if (member.ownedId)
            level = std::max(level, member.level);
    uint32 const badges = std::min<uint32>(8, static_cast<uint32>(std::popcount(BadgeMask(guid))));
    uint32 const copper = std::min<uint32>(player->GetMoney(), base[badges] * level * _blackoutMoneyMul);
    BattlemonAccount acc = EnsureAccount(guid);
    uint32 const points = acc.points * _blackoutPointsPct / 100;
    if (copper)
    {
        player->ModifyMoney(-static_cast<int32>(copper));
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
    }
    if (points)
    {
        acc.points -= points;
        SaveAccount(acc);
        DeliverAddon(player, "BM\tPOINTS\t" + std::to_string(acc.points));
    }
    std::string paid;
    if (copper)
        paid = Acore::StringFormat("{}g {}s {}c", copper / 10000, copper / 100 % 100, copper % 100);
    if (points)
        paid += (paid.empty() ? "" : " and ") + std::to_string(points) + " Battlemon Points";
    DeliverAddon(player, "BM\tMSG\tYou blacked out!" + (paid.empty() ? std::string()
        : " In the panic you dropped " + paid + "."));
}

uint32 BattlemonMgr::StandingCatchOdds(BattlemonBattler const& foe, std::string const& ball, BallContext const& at) const
{
    if (ball == "MASTERBALL")
        return 1000;
    BmStatus const st = foe.status;
    float const statusBonus = st == BmStatus::SLP || st == BmStatus::FRZ ? 2.5f : st != BmStatus::None ? 1.5f : 1.f;
    int32 rateAdd = 0;
    float const mul = BallMultiplier(ball, foe, at, rateAdd);
    uint32 const rate = static_cast<uint32>(std::clamp<int32>(
        int32(foe.species && foe.species->catchRate ? foe.species->catchRate : 45) + rateAdd, 1, 255));
    // An Alpha is half as easy to catch, a Boss a tenth (a Master Ball still never fails).
    return BattlemonWild::CatchOdds(foe.hp, foe.maxHp, rate, mul, statusBonus) / CatchDivisor(foe);
}

// A ball thrown at a wild Pokemon, shared by single and double wild battles: spends the ball, plays the wobbles
// (and a critical capture) through `say` and `hold`, and stores the Pokemon on a catch. False when nothing was thrown
// (`why` says why, nothing spent).
bool BattlemonMgr::ThrowAt(Player* player, uint32 owner, std::string const& ball, BattlemonBattler const& foe,
                           uint32 odds, bool& caught, std::string& why,
                           std::function<void(std::string const&)> const& say,
                           std::function<void(uint32)> const& hold)
{
    caught = false;
    BattlemonItemDef const* def = GetItem(ball);
    if (!def || def->battleUse != "OnFoe")
    {
        why = "You can't throw that.";
        return false;
    }
    if (!ChallengeAllowsCatch(owner, foe, why))
        return false;
    if (!BagTake(owner, ball, 1))
    {
        why = "You have no " + def->name + "s left!";
        return false;
    }
    SendBag(player, owner);
    say("You threw a " + def->name + "!");
    if (ball == "MASTERBALL")
        odds = 1000;
    else if (float const pct = sLegacyMgr->Mod(player, "battlemon_catch_pct"); pct > 0.0f)
        odds = std::min<uint32>(1000, uint32(odds * (1.0f + pct / 100.0f)));
    BattlemonWild::CatchRoll const roll = BattlemonWild::RollCatch(odds, DexProgress(owner).first,
        [] { return rand_norm(); });
    if (roll.critical)
    {
        say("Critical capture!");
        hold(700);
    }
    static char const* const wobbles[] = { "Wobble...", "Wobble... wobble...", "Wobble... wobble... wobble..." };
    for (uint8 i = 0; i < roll.shakes; ++i)
    {
        say(wobbles[roll.critical ? 0 : i]);
        hold(900);
    }
    if (!roll.caught)
    {
        static char const* const nearMiss[] = { "", "Aww! It appeared to be caught!", "Aargh! Almost had it!",
                                                "Gah! It was so close, too!" };
        if (roll.shakes && !roll.critical)
            say(nearMiss[roll.shakes]);
        say("Oh no! The wild " + foe.name + " broke free!");
        return true;
    }

    caught = true;
    BattlemonTrainerProgression::AwardPractice(player);
    BattlemonOwned row;
    row.guid = owner;
    row.formId = foe.mega ? foe.preMegaFormId : foe.formId;
    row.speciesId = foe.speciesId;
    row.sprite = foe.sprite;
    row.level = foe.level;
    row.exp = 0;
    row.gender = foe.gender;
    row.hp = static_cast<uint32>(foe.maxHp);
    row.shiny = foe.shiny;
    row.ind = foe.ind;
    row.ind.otGuid = row.guid;
    row.ball = ball;
    if (ball == "FRIENDBALL")
        row.ind.friendship = std::max<uint8>(row.ind.friendship, 150);
    row.metHow = BattlemonBall::MET_CAUGHT;
    row.metZone = player->GetZoneId();
    if (GetItem(foe.heldItem))
        row.heldItem = foe.heldItem;
    for (int i = 0; i < 4; ++i)
        row.move[i] = MoveName(foe, i);
    uint32 ownedId = InsertOwned(row);
    if (ownedId)
    {
        uint8 empty = 0;
        for (uint8 s = 1; s <= 6 && !empty; ++s)
            if (!PartyOwnedId(row.guid, s))
                empty = s;
        if (empty)
            CharacterDatabase.DirectExecute(
                "REPLACE INTO battlemon_party (guid, slot, owned_id) VALUES ({}, {}, {})",
                row.guid, uint32(empty), ownedId);
    }
    say(std::string("Gotcha! ") + (foe.shiny ? "SHINY " : "") + foe.name + " was caught!");
    SendAddon(player, "BM\tDEX\t" + std::to_string(foe.formId) + "\t" + (foe.shiny ? "1" : "0"));
    if (!row.heldItem.empty())
        say(foe.name + " was holding " + GetItem(row.heldItem)->name + ".");
    CheckShinyCharm(player, row.guid);
    CatchCredit(player, row);
    CheckAchievements(player);
    return true;
}

// Outside battle, at the wild Pokemon the player has targeted, as in Legends: Arceus, and played out in the world:
// the player throws (the AttackThrown animation), the capture orb flies over, the Pokemon vanishes into it and it
// wobbles once per shake check, with the lines in chat. The throw is a catch attempt at a fraction of the in-battle
// odds. A catch ends it there, with no battle; a miss lets it out and starts the battle with the Pokemon wary: balls
// work half as well against it.
void BattlemonMgr::FishWithRod(Player* player, std::string const& rodArg, bool carried,
                               std::vector<uint32> const* pondStock, Position const* pondSpot)
{
    constexpr float CastYards = 7.0f;
    constexpr uint32 BobberEntry = 35591; // the stock fishing bobber; only a visual here, no fishing spell runs
    if (!player || !player->GetMap())
        return;
    auto tell = [](Player* p, std::string const& text)
    {
        ChatHandler(p->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
    };
    uint32 const owner = SessionLowGuid(player);
    // Better rods reach stronger Pokemon: the level cap of what bites (0 = the zone's own levels, a little higher).
    struct Rod { char const* item; uint32 cap; };
    static Rod const rods[] = { { "SUPERROD", 0 }, { "GOODROD", 40 }, { "OLDROD", 20 } };
    Rod const* rod = nullptr;
    for (Rod const& r : rods)
        if ((rodArg.empty() || rodArg == r.item) && (carried || BagCount(owner, r.item)))
        {
            rod = &r;
            break;
        }
    if (!rod)
    {
        tell(player, rodArg.empty() ? "You need a Pokemon rod: the Battlemon shop sells them."
                                    : "You don't have that rod in your Battlemon bag.");
        return;
    }
    if (player->IsInCombat() || HasActiveEncounter(player) || IsExternallyReserved(player->GetGUID())
        || player->IsMounted() || player->IsInFlight() || player->IsInWater())
    {
        tell(player, "You can't fish right now.");
        return;
    }
    Map* map = player->GetMap();
    float angle = player->GetOrientation();
    float x = player->GetPositionX() + CastYards * std::cos(angle);
    float y = player->GetPositionY() + CastYards * std::sin(angle);
    float water = 0.0f;
    if (pondSpot)
    {
        x = pondSpot->GetPositionX();
        y = pondSpot->GetPositionY();
        water = pondSpot->GetPositionZ();
        angle = player->GetAbsoluteAngle(x, y);
        player->SetFacingTo(angle);
    }
    else
    {
        water = map->GetWaterLevel(x, y);
        float const ground = map->GetHeight(player->GetPhaseMask(), x, y, player->GetPositionZ() + 5.0f);
        if (water <= INVALID_HEIGHT || water < ground + 0.5f || std::fabs(water - player->GetPositionZ()) > 12.0f)
        {
            tell(player, "Face some water to fish in.");
            return;
        }
    }
    std::vector<uint32> const stock = pondStock ? *pondStock : std::vector<uint32>();
    {
        std::lock_guard<std::mutex> g(_lock);
        uint64 const now = GameTime::GetGameTimeMS().count();
        auto busy = _throwing.find(player->GetGUID());
        if (busy != _throwing.end() && busy->second > now)
            return; // already casting or throwing
        _throwing[player->GetGUID()] = now + 12000;
    }

    BattlemonItemDef const* def = GetItem(rod->item);
    tell(player, "You cast your " + std::string(def ? def->name : rod->item) + "...");
    player->HandleEmoteCommand(EMOTE_ONESHOT_FISHING);
    player->SetUInt32Value(UNIT_NPC_EMOTESTATE, EMOTE_STATE_FISHING);
    ObjectGuid bobber;
    if (GameObject* go = player->SummonGameObject(BobberEntry, x, y, water, angle, 0, 0, 0, 0, 12))
        bobber = go->GetGUID();
    uint32 const biteMs = urand(2500, 6000);
    uint32 const cap = rod->cap;
    player->m_Events.AddEventAtOffset([this, player, bobber, cap, stock, tell]()
    {
        {
            std::lock_guard<std::mutex> g(_lock);
            _throwing.erase(player->GetGUID());
        }
        player->SetUInt32Value(UNIT_NPC_EMOTESTATE, 0);
        if (GameObject* go = player->GetMap()->GetGameObject(bobber))
            go->Delete();
        if (player->IsInCombat() || HasActiveEncounter(player))
            return;
        uint32 const zone = player->GetZoneId();
        uint32 lead = 0;
        for (uint8 slot = 1; slot <= 6 && !lead; ++slot)
            lead = LoadOwnedById(PartyOwnedId(SessionLowGuid(player), slot)).level;
        uint32 level = sBattlemonSpawns->EnemyLevel(zone, ScaledEnemyLevel(lead ? lead : player->GetLevel()));
        level = cap ? std::min(level, cap) : std::min<uint32>(level + 3, 100);
        BattlemonForm const* form = stock.empty()
            ? PickWildForm(zone, level, player->GetMap(), true, BattlemonWild::Habitat::WATER)
            : GetBattlemonForm(stock[urand(0, static_cast<uint32>(stock.size() - 1))]);
        if (!form)
        {
            tell(player, "Not even a nibble... Nothing seems to live in this water.");
            return;
        }
        tell(player, "Oh! A bite!");
        MarkFishing(player);
        StartWild(player, form->id, false, true);
    }, Milliseconds(biteMs));
}

bool BattlemonMgr::TargetsWildPokemon(Player* player, uint32* formId, bool* shiny) const
{
    Creature* target = player ? ObjectAccessor::GetCreature(*player, player->GetTarget()) : nullptr;
    uint32 form = 0;
    bool isShiny = false;
    if (!target || !target->IsAlive() || target->GetOwnerGUID()
        || !BattlemonOverworld::ParseDisplay(target->GetDisplayId(), form, isShiny) || !GetBattlemonForm(form))
        return false;
    if (formId)
        *formId = form;
    if (shiny)
        *shiny = isShiny;
    return true;
}

void BattlemonMgr::ThrowOverworld(Player* player, std::string const& ballArg, Item* wowItem)
{
    constexpr float ThrowRange = 30.0f;
    constexpr uint32 OverworldOddsDivisor = 4; // the long shot: a quarter of the full-HP in-battle odds
    if (!player)
        return;
    std::string const ball = ballArg.empty() ? "POKEBALL" : ballArg;
    uint32 const owner = SessionLowGuid(player);
    BattlemonItemDef const* def = GetItem(ball);
    if (!def || def->battleUse != "OnFoe")
    {
        SendAddon(player, "BM\tMSG\tYou can't throw that.");
        return;
    }
    if (!wowItem && !BagCount(owner, ball))
    {
        SendAddon(player, "BM\tMSG\tYou have no " + def->name + "s left!");
        return;
    }
    Creature* target = ObjectAccessor::GetCreature(*player, player->GetTarget());
    uint32 formId = 0;
    bool shiny = false;
    if (!TargetsWildPokemon(player, &formId, &shiny))
    {
        SendAddon(player, "BM\tMSG\tTarget a wild Pokémon to throw at.");
        return;
    }
    if (!player->IsWithinDistInMap(target, ThrowRange) || !player->IsWithinLOSInMap(target))
    {
        SendAddon(player, "BM\tMSG\tIt's too far away to reach with a throw.");
        return;
    }
    if (player->IsInCombat() || HasActiveEncounter(player))
        return;
    {
        // A time, not a flag: a logout mid-throw drops the player's events, and a flag would then never clear.
        std::lock_guard<std::mutex> g(_lock);
        uint64 const now = GameTime::GetGameTimeMS().count();
        auto busy = _throwing.find(player->GetGUID());
        if (busy != _throwing.end() && busy->second > now)
            return; // the last throw is still in the air
        _throwing[player->GetGUID()] = now + 10000;
    }
    if (wowItem)
    {
        // One ball moves from the WoW stack into the Battlemon bag (both written before the throw takes it). Item
        // saves only commit async (see CommitThen); the bag write is direct, so the throw below always finds it.
        uint32 one = 1;
        player->DestroyItemCount(wowItem, one, true); // wowItem may be gone after this line
        BagAdd(owner, ball, 1);
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveInventoryAndGoldToDB(trans);
        CommitThen(player, trans, [](Player*) { });
    }

    // Decided now, shown over the next few seconds: the roll, the ball taken from the bag and, on a catch, the new
    // Pokemon saved, so nothing is lost if the player logs out mid-throw. Lines are collected with their times.
    BattlemonForm const* form = GetBattlemonForm(formId);
    BattlemonBattler foe = MakeWild(*form, std::clamp<uint32>(target->GetLevel(), 1, 100), shiny, true);
    foe.ind.heightScalar = BattlemonOverworld::WildSize(target->GetGUID(), formId);
    ApplyWildRank(foe, sBattlemonOverworld->RankOf(target->GetGUID()));
    foe.side = 1;
    foe.heldItem = sBattlemonSpawns->RollHeldItem(foe.speciesId);
    ChallengeEncounter(player, foe);
    struct Line { uint32 at; std::string text; };
    auto lines = std::make_shared<std::vector<Line>>();
    auto shakes = std::make_shared<std::vector<uint32>>();
    uint32 clock = 0;
    auto say = [&](std::string const& text) { lines->push_back({ clock, text }); };
    auto hold = [&](uint32 ms) { shakes->push_back(clock); clock += ms; };
    bool caught = false;
    std::string why;
    uint32 const odds = StandingCatchOdds(foe, ball, MakeBallContext(player, 0, false, nullptr))
        / (ball == "MASTERBALL" ? 1 : OverworldOddsDivisor);
    if (!ThrowAt(player, owner, ball, foe, odds, caught, why, say, hold))
    {
        ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + why);
        std::lock_guard<std::mutex> g(_lock);
        _throwing.erase(player->GetGUID());
        return;
    }

    constexpr uint32 ReleaseMs = 350;    // the arm comes forward before the orb leaves the hand
    constexpr float OrbSpeed = 18.0f;   // yards per second
    uint32 const flightMs = std::clamp<uint32>(
        static_cast<uint32>(player->GetExactDist(target) / OrbSpeed * 1000.0f), 250, 1600);
    uint32 const landMs = ReleaseMs + flightMs;
    uint32 const endMs = landMs + clock + 500;
    {
        std::lock_guard<std::mutex> g(_lock);
        _throwing[player->GetGUID()] = GameTime::GetGameTimeMS().count() + endMs;
    }

    ObjectGuid const targetGuid = target->GetGUID();
    target->SetUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
    target->StopMoving();
    target->GetMotionMaster()->Clear(false);
    target->GetMotionMaster()->MoveIdle();
    target->SetFacingToObject(player);
    player->SetFacingToObject(target);
    player->HandleEmoteCommand(EMOTE_ONESHOT_ATTACK_THROWN);

    // The orb, when its model is installed: from the hand to the Pokemon, then it sits where the Pokemon stood.
    ObjectGuid orbGuid;
    if (sCreatureDisplayInfoStore.LookupEntry(BattlemonOverworldIds::CaptureOrbDisplay)
        && sObjectMgr->GetCreatureTemplate(BattlemonOverworldIds::CaptureOrbEntry))
    {
        Position from = player->GetPosition();
        from.m_positionZ += 1.6f;
        if (Creature* orb = player->SummonCreature(BattlemonOverworldIds::CaptureOrbEntry, from,
                                                   TEMPSUMMON_TIMED_DESPAWN, endMs + 600))
        {
            orb->SetDisplayId(BattlemonOverworldIds::CaptureOrbDisplay);
            orb->SetNativeDisplayId(BattlemonOverworldIds::CaptureOrbDisplay);
            orb->SetReactState(REACT_PASSIVE);
            orb->SetImmuneToAll(true);
            orb->ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE);
            orb->SetUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
            orb->SetName("");
            orb->SetDisableGravity(true);
            orb->SetVisible(false); // still in the hand
            orbGuid = orb->GetGUID();
        }
    }
    Position const spot(target->GetPositionX(), target->GetPositionY(), target->GetPositionZ() + 0.25f);

    // Each step looks the player, the orb and the Pokemon up again: any of them may be gone by then.
    auto creature = [](Player* p, ObjectGuid guid) -> Creature* { return p->GetMap()->GetCreature(guid); };
    auto tell = [](Player* p, std::string const& text)
    {
        ChatHandler(p->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
    };

    player->m_Events.AddEventAtOffset([player, orbGuid, spot, creature]()
    {
        if (Creature* orb = creature(player, orbGuid))
        {
            orb->SetVisible(true);
            orb->SetSpeed(MOVE_RUN, OrbSpeed / 7.0f);
            orb->GetMotionMaster()->MovePoint(0, spot.GetPositionX(), spot.GetPositionY(), spot.GetPositionZ() + 0.4f,
                                              FORCED_MOVEMENT_NONE, 0.f, 0.f, false);
        }
    }, Milliseconds(ReleaseMs));

    // It lands: the Pokemon goes into the ball and the ball drops to the ground.
    player->m_Events.AddEventAtOffset([player, orbGuid, targetGuid, spot, creature]()
    {
        if (Creature* mon = creature(player, targetGuid))
            mon->SetVisible(false);
        if (Creature* orb = creature(player, orbGuid))
        {
            orb->GetMotionMaster()->Clear(false);
            orb->NearTeleportTo(spot.GetPositionX(), spot.GetPositionY(), spot.GetPositionZ(), orb->GetOrientation());
        }
    }, Milliseconds(landMs));

    for (size_t n = 0; n < lines->size(); ++n) // "You threw..." as it leaves the hand, the rest once it lands
        player->m_Events.AddEventAtOffset([player, text = (*lines)[n].text, tell]() { tell(player, text); },
                                          Milliseconds(n == 0 ? ReleaseMs : landMs + (*lines)[n].at));
    // A wobble: the ball rocks one way and back on each shake check.
    for (uint32 at : *shakes)
        for (float lean : { 0.6f, -0.6f, 0.0f })
            player->m_Events.AddEventAtOffset([player, orbGuid, lean, creature]()
            {
                if (Creature* orb = creature(player, orbGuid))
                    orb->SetFacingTo(Position::NormalizeOrientation(player->GetOrientation() + lean));
            }, Milliseconds(landMs + at + (lean > 0 ? 0 : lean < 0 ? 250 : 500)));

    std::string const name = foe.name;
    player->m_Events.AddEventAtOffset([this, player, orbGuid, targetGuid, caught, formId, shiny, name, creature,
                                       tell]()
    {
        {
            std::lock_guard<std::mutex> g(_lock);
            _throwing.erase(player->GetGUID());
        }
        if (Creature* orb = creature(player, orbGuid))
            orb->DespawnOrUnsummon(caught ? 900ms : 0ms);
        Creature* mon = creature(player, targetGuid);
        if (caught)
        {
            // Gone from the world; a world spawn comes back later as another Pokemon, a summon just vanishes.
            if (mon)
                mon->DespawnOrUnsummon(0ms, Seconds(urand(90, 240)));
            return;
        }
        if (mon)
        {
            mon->SetVisible(true);
            mon->RemoveUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
        }
        if (!mon || !mon->IsAlive() || player->IsInCombat() || HasActiveEncounter(player))
            return;
        StartWild(player, formId, shiny, true, targetGuid);
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(SessionObjectGuid(player));
        if (it == _encounters.end() || !it->second.active)
            return;
        it->second.wary = true;
        tell(player, "The wild " + name + " noticed you! It's wary of balls now.");
    }, Milliseconds(endMs));
}

void BattlemonMgr::ThrowBall(Player* player, std::string const& ballArg)
{
    std::lock_guard<std::mutex> g(_lock);
    auto it = _encounters.find(SessionObjectGuid(player));
    if (it == _encounters.end() || !it->second.active)
        return;
    BattlemonEncounter& enc = it->second;
    // While the wild Pokemon stands, a throw is your action for the turn, as in the games. The throws after it faints
    // are a Battlemon extra with their own odds and limit.
    bool const midFight = !enc.catchPending;
    BattlemonBattler* cur = ActiveBattler(enc);
    if (midFight && (enc.forcedSwitch || !cur || cur->fainted || cur->hp <= 0))
    {
        SendAddon(player, "BM\tMSG\tChoose a Pokémon to send out first.");
        return;
    }
    bool const limited = _catchThrows || enc.raidBalls; // a raid catch always counts its throws
    uint32 const throwsMax = enc.raidBalls ? enc.raidBalls : _catchThrows;
    if (!midFight && limited && !enc.catchThrowsLeft)
    {
        SendAddon(player, "BM\tMSG\tIt got away!");
        FinishWin(player, enc);
        return;
    }

    std::string const ball = ballArg.empty() ? "POKEBALL" : ballArg;
    uint32 const owner = SessionLowGuid(player);
    auto anyBall = [&]
    {
        // Every ball in the catalog's Poke Balls pocket counts, special balls too.
        QueryResult result = CharacterDatabase.Query(
            "SELECT 1 FROM battlemon_bag WHERE guid = {} AND count > 0 AND item_internal_name LIKE '%BALL' LIMIT 1",
            owner);
        return result != nullptr;
    };
    uint32 const odds = midFight
        ? StandingCatchOdds(enc.enemy, ball, MakeBallContext(player, enc.turn, enc.fished, ActiveBattler(enc)))
            / (enc.wary ? 2 : 1)
        : enc.raidBalls
        ? BattlemonRaidRules::CatchOdds(sBattlemonRaids->GetSettings().catchPercent, BallMultiplier(ball),
                                        ball == "MASTERBALL")
        : static_cast<uint32>(_catchChance * BallMultiplier(ball) * 1000.f)
            / (ball == "MASTERBALL" ? 1 : CatchDivisor(enc.enemy));
    auto say = [&](std::string const& text) { SendAddon(player, "BM\tMSG\t" + text); };
    // HOLD pauses the pet-battle screen's playback so the wobbles come one at a time.
    auto hold = [&](uint32 ms) { SendAddon(player, "BM\tHOLD\t" + std::to_string(ms)); };
    bool caught = false;
    std::string why;
    if (!ThrowAt(player, owner, ball, enc.enemy, odds, caught, why, say, hold))
    {
        say(why);
        // Only end the after-faint prompt when every ball is gone, so picking an empty kind is recoverable.
        if (!midFight && !anyBall())
            FinishWin(player, enc);
        return;
    }
    if (!midFight && limited)
        --enc.catchThrowsLeft;
    if (caught)
    {
        FinishWin(player, enc);
        return;
    }
    if (!enc.ballFetched)
        for (BattlemonBattler const& member : enc.party)
            if (member.hp > 0 && !member.fainted && member.heldItem.empty() && BmHasAbility(member, "BALLFETCH"))
            {
                enc.ballFetched = true;
                BagAdd(owner, ball, 1);
                SendBag(player, owner);
                say(member.name + " fetched the " + GetItem(ball)->name + "!");
                break;
            }
    if (midFight)
    {
        WildFoeTurn(player, enc, cur);
        return;
    }
    if (limited && !enc.catchThrowsLeft)
    {
        SendAddon(player, "BM\tMSG\tIt got away!");
        FinishWin(player, enc);
        return;
    }
    if (!anyBall())
    {
        SendAddon(player, "BM\tMSG\tYou have no balls left!");
        FinishWin(player, enc);
        return;
    }
    SendAddon(player, std::string("BM\tCATCH\t1\t") + std::to_string(uint32(enc.catchThrowsLeft))
                          + "\t" + std::to_string(throwsMax));
}

void BattlemonMgr::SkipCatch(Player* player)
{
    std::lock_guard<std::mutex> g(_lock);
    auto it = _encounters.find(SessionObjectGuid(player));
    if (it == _encounters.end() || !it->second.active || !it->second.catchPending)
        return;
    FinishWin(player, it->second);
}

void BattlemonMgr::SwitchParty(Player* player, uint8 slot)
{
    std::lock_guard<std::mutex> g(_lock);
    auto it = _encounters.find(SessionObjectGuid(player));
    if (it == _encounters.end() || !it->second.active || it->second.catchPending)
        return;
    if (slot < 1 || slot > 6)
        return;
    BattlemonEncounter& enc = it->second;
    BattlemonBattler& next = enc.party[slot - 1];
    if (!next.ownedId || next.fainted || next.hp <= 0)
    {
        // With nothing left to send out the fight is over. Saying so beats
        // leaving the player in a switch prompt that has no legal answer.
        if (!AnyConscious(enc))
        {
            FinishLose(player, enc);
            return;
        }
        SendAddon(player, "BM\tMSG\tThere's no fighting-fit Pokémon in that slot!");
        SendBattleParty(player, enc);
        return;
    }
    if (slot == enc.activeSlot)
        return;

    bool const free = enc.forcedSwitch;
    BattlemonBattler* cur = ActiveBattler(enc);
    BmCtx ctx{ _currentSession, this, &enc, false };
    // A switch by choice can be blocked by a trap (Mean Look, binding, Shadow Tag...); a replacement never is.
    std::string why;
    if (!free && cur && !cur->fainted && cur->hp > 0 && !BmCanSwitch(*cur, {&enc.enemy}, &why))
    {
        SendAddon(player, "BM\tMSG\t" + why);
        SendBattleParty(player, enc);
        return;
    }
    enc.forcedSwitch = false;
    // Pursuit catches the Pokemon on its way out, at double power, before the switch.
    BattlemonSlot* eSlot = free ? nullptr : PickEnemyMove(enc);
    bool pursued = false;
    if (eSlot && eSlot->def && eSlot->def->functionCode == "PursueSwitchingFoe" && cur && !cur->fainted)
    {
        ctx.pursuit = true;
        BmRunSingleAction(ctx, enc.enemy, *cur, eSlot, false);
        ctx.pursuit = false;
        pursued = true;
    }
    if (cur)
    {
        BmOnSwitchOut(*cur);
        PersistBattler(*cur);
    }
    enc.activeSlot = slot;
    enc.seenMask |= static_cast<uint8>(1u << (slot - 1));
    BmOnSwitchIn(ctx, next, enc.enemy);
    SendAddon(player, std::string("BM\tMSG\tGo! ") + next.name + "!");
    if (free && enc.baton.set)
        BmApplyBaton(ctx, enc.baton, next);
    enc.baton = BmBatonState();

    if (free)
    {
        // Replacing a Pokemon that just fainted, or the free swap a U-turn
        // grants: no turn passes and the foe does not get to attack.
        SendAddon(player, FormatState(next, 'P'));
        SendAddon(player, FormatState(enc.enemy, 'E'));
        SendCombatFx(player, enc);
        SendBattleParty(player, enc);
        return;
    }

    // Switching by choice is your action for the turn, so the foe attacks (unless Pursuit already did).
    BattlemonBattler* active = &next;
    if (eSlot && !pursued)
    {
        BmRunSingleAction(ctx, enc.enemy, next, eSlot, false);
        if (WildSwitchMoves(player, enc, ctx, active) == 1)
            return;
    }
    if (!enc.enemy.fainted && !active->fainted)
        BmEndOfRound(ctx, *active, enc.enemy);
    FinishTurn(player, enc, *active, false);
}

void BattlemonMgr::SetParty(Player* player, uint32 ownedIds[6])
{
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(SessionObjectGuid(player));
        if (it != _encounters.end() && it->second.active)
        {
            SendAddon(player, "BM\tMSG\tYou can't change your party during a battle.");
            return;
        }
    }
    uint32 guid = SessionLowGuid(player);
    EnsureAccount(player);
    std::unordered_set<uint32> used;
    if (!ownedIds[0])
    {
        SendAddon(player, "BM\tMSG\tSlot 1 (lead) cannot be empty.");
        return;
    }
    for (uint8 i = 0; i < 6; ++i)
    {
        uint32 id = ownedIds[i];
        if (!id)
            continue;
        if (!used.insert(id).second)
        {
            SendAddon(player, "BM\tMSG\tEach party member must be unique.");
            return;
        }
        BattlemonOwned row = LoadOwnedById(id);
        if (!row.id || row.guid != guid)
        {
            SendAddon(player, "BM\tMSG\tInvalid party member.");
            return;
        }
        std::string why;
        if (!ChallengeAllowsParty(guid, row, why))
        {
            SendAddon(player, "BM\tMSG\t" + why);
            return;
        }
    }
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_party WHERE guid = {}", guid);
    for (uint8 i = 0; i < 6; ++i)
        if (ownedIds[i])
            CharacterDatabase.DirectExecute(
                "INSERT INTO battlemon_party (guid, slot, owned_id) VALUES ({}, {}, {})",
                guid, uint32(i + 1), ownedIds[i]);
    SendAddon(player, "BM\tMSG\tParty updated.");
    SendOwnedList(player, guid);
}

void BattlemonMgr::HandleAddon(Player* player, std::string const& msg)
{
    if (!ShouldHandle(player))
        return;
    if (sBattlemonSidecar->HasLease(SessionLowGuid(player)))
    {
        SendAddon(player, "BM\tMSG\tBattlemon is open in Pocketmon.");
        return;
    }
    BattlemonSession session;
    session.guid = SessionLowGuid(player);
    session.playerGuid = SessionObjectGuid(player);
    session.player = player;
    HandleCommand(session, msg);
}

void BattlemonMgr::HandleCommand(BattlemonSession& session, std::string const& msg)
{
    if (!_enabled)
        return;
    if (msg.size() < 3 || msg.compare(0, 3, "BM\t") != 0)
        return;

    if (!session.playerGuid)
        session.playerGuid = ObjectGuid::Create<HighGuid::Player>(session.guid);

    if (IsExternallyReserved(session.playerGuid))
    {
        session.outbox.clear();
        session.outbox.push_back("BM\tMSG\tFinish your pet duel first.");
        if (session.player)
            SendAddon(session.player, "BM\tMSG\tFinish your pet duel first.");
        return;
    }
    Player* player = session.player;
    _currentSession = &session;
    session.outbox.clear();

    struct SessionGuard
    {
        BattlemonMgr* mgr;
        BattlemonSession* session;
        ~SessionGuard()
        {
            mgr->_currentSession = nullptr;
            session->outbox.push_back("BM\tSYNC\tEND");
        }
    } guard{ this, &session };

    std::string rest = msg.substr(3);
    std::string cmd;
    std::string arg;
    auto tab = rest.find('\t');
    if (tab == std::string::npos)
        cmd = rest;
    else
    {
        cmd = rest.substr(0, tab);
        arg = rest.substr(tab + 1);
    }

    if (_extension && _extension->IsPlaybackBusy(session.playerGuid)
        && (cmd == "WILD" || cmd == "MOVE" || cmd == "SWITCH" || cmd == "USEITEM"
            || cmd == "BALL" || cmd == "SKIPCATCH"))
        return;

    if (cmd == "HELLO" || cmd == "STATUS")
    {
        SendStatus(player);
        return;
    }
    if (cmd == "WILD")
    {
        uint32 formId = 0;
        bool shiny = false;
        if (!arg.empty())
        {
            auto parts = Split(arg, '\t');
            if (!parts.empty())
                formId = static_cast<uint32>(atoi(parts[0].c_str()));
            if (parts.size() > 1)
                shiny = atoi(parts[1].c_str()) != 0;
        }
        if (formId)
            StartWild(player, formId, shiny, true);
        else
            StartWild(player);
        return;
    }
    if (cmd == "RUN")
    {
        RunAway(player);
        return;
    }
    if (cmd == "MOVE")
    {
        uint8 slot = static_cast<uint8>(atoi(arg.c_str()));
        if (slot > 0)
            --slot;
        UseMove(player, slot, arg.find("MEGA") != std::string::npos);
        return;
    }
    if (cmd == "BALL")
    {
        ThrowBall(player, arg);
        return;
    }
    if (cmd == "OWTHROW")
    {
        ThrowOverworld(player, arg);
        return;
    }
    if (cmd == "FISH")
    {
        FishWithRod(player, arg);
        return;
    }
    if (cmd == "USEITEM")
    {
        // "ITEM" or "ITEM,slot" - the slot is only meaningful for a revive.
        auto parts = Split(arg, ',');
        if (parts.empty() || parts[0].empty())
            return;
        uint8 slot = parts.size() > 1 ? static_cast<uint8>(atoi(parts[1].c_str())) : 0;
        UseItem(player, parts[0], slot);
        return;
    }
    if (cmd == "BAGUSE")
    {
        auto parts = Split(arg, ',');
        if (parts.size() < 2 || parts[0].empty())
            return;
        BagUse(player, parts[0], static_cast<uint32>(atoi(parts[1].c_str())),
               parts.size() > 2 ? atoi(parts[2].c_str()) : -1);
        return;
    }
    if (cmd == "SHOP")
    {
        EnsureAccount(player);
        SendShop(player);
        SendBag(player, SessionLowGuid(player));
        return;
    }
    if (cmd == "BUY")
    {
        auto parts = Split(arg, ',');
        if (parts.empty())
            return;
        uint32 qty = parts.size() > 1 ? static_cast<uint32>(atoi(parts[1].c_str())) : 1;
        Buy(player, parts[0], qty ? qty : 1);
        return;
    }
    if (cmd == "SKIPCATCH")
    {
        SkipCatch(player);
        return;
    }
    if (cmd == "PARTY")
    {
        EnsureAccount(player);
        SendOwnedList(player, SessionLowGuid(player));
        SendDexOwned(player, SessionLowGuid(player));
        return;
    }
    if (cmd == "INFO")
    {
        if (player)
            SendMonInfo(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "BAG")
    {
        if (player)
            SendBag(player, SessionLowGuid(player));
        return;
    }
    if (cmd == "GIVE")
    {
        // ownedId <tab> item
        auto parts = Split(arg, '\t');
        if (player && parts.size() >= 2)
            GiveHeldItem(player, static_cast<uint32>(std::strtoul(parts[0].c_str(), nullptr, 10)), parts[1]);
        return;
    }
    if (cmd == "TAKE")
    {
        if (player)
            TakeHeldItem(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "TRADE")
    {
        sBattlemonTrade->Handle(player, arg);
        return;
    }
    if (cmd == "AUCTION")
    {
        sBattlemonAuction->Handle(player, arg);
        return;
    }
    if (cmd == "DEXNAV")
    {
        sBattlemonDexNav->Handle(player, arg); // needs a world player: a Pocketmon session has none
        return;
    }
    if (cmd == "LEARNQ")
    {
        SendLearnOffer(player);
        return;
    }
    if (cmd == "EVOLVEQ")
    {
        SendEvolveOffer(player);
        return;
    }
    if (cmd == "EVOLVEREPLY")
    {
        // ownedId <tab> 1 (evolve) or 0 (not now)
        auto parts = Split(arg, '\t');
        if (player && parts.size() >= 2)
            AnswerEvolveOffer(player, static_cast<uint32>(std::strtoul(parts[0].c_str(), nullptr, 10)), parts[1] == "1");
        return;
    }
    if (cmd == "LEARNREPLY")
    {
        // ownedId <tab> move <tab> slot (1-4 replaces that move, 0 declines)
        auto parts = Split(arg, '\t');
        if (player && parts.size() >= 3)
            AnswerLearnOffer(player, static_cast<uint32>(std::strtoul(parts[0].c_str(), nullptr, 10)), parts[1],
                             static_cast<uint32>(std::strtoul(parts[2].c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "ADMIN")
    {
        HandleAdmin(player, arg);
        return;
    }
    if (cmd == "SEAL")
    {
        if (player)
            SealPokemon(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "MONINFO")
    {
        if (player)
            SendSealedMon(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "BAGOUT")
    {
        // "ITEM,count"
        size_t const comma = arg.find(',');
        std::string const first = arg.substr(0, comma);
        uint32 const second = comma == std::string::npos ? 1
            : static_cast<uint32>(std::strtoul(arg.substr(comma + 1).c_str(), nullptr, 10));
        if (player)
            WithdrawBagItem(player, first, second);
        return;
    }
    if (cmd == "BAGIN")
    {
        if (player)
            DepositAllBagItems(player);
        return;
    }
    if (cmd == "CARD")
    {
        SendCard(player, arg.empty() ? player->GetName() : arg);
        return;
    }
    if (cmd == "CARDSET")
    {
        SetCard(player, arg);
        return;
    }
    if (cmd == "FRONTIER" || cmd == "TOWERSTART")
    {
        if (!player || !ShouldHandle(player))
            return;
        if (cmd == "TOWERSTART")
            TowerStart(player);
        SendFrontier(player);
        return;
    }
    if (cmd == "RIDESEATS" || cmd == "RIDESEATSET" || cmd == "RIDESEATCLEAR")
    {
        if (player && ShouldHandle(player))
            RideSeatCommand(player, cmd, arg);
        return;
    }
    if (cmd == "RIDE")
    {
        if (player && ShouldHandle(player))
            RidePokemon(player, arg);
        return;
    }
    if (cmd == "RIDESET")
    {
        if (player && ShouldHandle(player))
            SetRide(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "CHALLENGE" || cmd == "CHALLENGESET")
    {
        if (!player || !ShouldHandle(player))
            return;
        if (cmd == "CHALLENGESET")
        {
            // "mode\ttype"
            auto parts = Split(arg, '\t');
            parts.resize(2);
            SetChallenge(player, static_cast<uint8>(std::strtoul(parts[0].c_str(), nullptr, 10)), parts[1]);
        }
        else
            SendChallenge(player);
        return;
    }
    if (cmd == "FORM")
    {
        if (player && ShouldHandle(player))
            ChangeForm(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "EGGS" || cmd == "EGGCARRY" || cmd == "EGGSTORE" || cmd == "EGGINFO")
    {
        // Eggs are WoW items in the real character's bags, so only an in-game character has any.
        if (!player || !ShouldHandle(player))
            return;
        uint32 const eggId = static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10));
        if (cmd == "EGGINFO")
            SendEggInfo(player, eggId);
        else if (cmd == "EGGCARRY")
            EggToBag(player, eggId);
        else if (cmd == "EGGSTORE")
            EggToBox(player, eggId);
        else
            SendEggs(player);
        return;
    }
    if (cmd == "PEN" || cmd == "PENPUT" || cmd == "PENTAKE" || cmd == "PENCOLLECT")
    {
        // The pen's pair and eggs need the real character (it stands at a pen in its house).
        if (player && ShouldHandle(player))
            HandlePenCommand(player, cmd, arg);
        return;
    }
    if (cmd == "OPTION")
    {
        // "name\tvalue": only known settings, clamped to their range; the stored value is echoed back.
        auto parts = Split(arg, '\t');
        if (parts.size() == 2 && FindOption(parts[0]))
        {
            uint32 const guid = SessionLowGuid(player);
            SetOption(guid, parts[0], static_cast<int32>(std::strtol(parts[1].c_str(), nullptr, 10)));
            SendAddon(player, "BM\tOPTION\t" + parts[0] + "\t" + std::to_string(GetOption(guid, parts[0])));
        }
        return;
    }
    if (cmd == "FOLLOWMEGA")
    {
        if (player && ShouldHandle(player))
            ToggleFollowMega(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "FOLLOW")
    {
        // Needs the real character (a sidecar session has no world presence to follow). The id is checked
        // against the database inside Choose; 0 stops following.
        if (player && ShouldHandle(player))
            sBattlemonFollower->Choose(player, static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10)));
        return;
    }
    if (cmd == "NICK" || cmd == "BOX" || cmd == "BOXNAME")
    {
        // "id,name" / "id,box" / "box,name": the name may itself hold commas, so split once.
        size_t const comma = arg.find(',');
        uint32 const first = static_cast<uint32>(std::strtoul(arg.substr(0, comma).c_str(), nullptr, 10));
        std::string const rest = comma == std::string::npos ? "" : arg.substr(comma + 1);
        EnsureAccount(player);
        if (cmd == "NICK")
            SetNickname(player, first, rest);
        else if (cmd == "BOX")
            SetBox(player, first, static_cast<uint32>(std::strtoul(rest.c_str(), nullptr, 10)));
        else
            SetBoxName(player, first, rest);
        return;
    }
    if (cmd == "SETPARTY")
    {
        auto parts = Split(arg, ',');
        uint32 ids[6] = {};
        for (size_t i = 0; i < 6 && i < parts.size(); ++i)
            ids[i] = static_cast<uint32>(atoi(parts[i].c_str()));
        SetParty(player, ids);
        return;
    }
    if (cmd == "LEARNSET")
    {
        EnsureAccount(player);
        SendLearnset(player, static_cast<uint32>(atoi(arg.c_str())));
        return;
    }
    if (cmd == "SETMOVES")
    {
        auto parts = Split(arg, ',');
        if (parts.empty())
            return;
        uint32 ownedId = static_cast<uint32>(atoi(parts[0].c_str()));
        std::vector<std::string> moves;
        for (size_t i = 1; i < parts.size() && moves.size() < 4; ++i)
            if (!parts[i].empty())
                moves.push_back(parts[i]);
        SetMoves(player, ownedId, moves);
        return;
    }
    if (cmd == "SWITCH")
    {
        uint8 slot = static_cast<uint8>(atoi(arg.c_str()));
        SwitchParty(player, slot);
        return;
    }
}

bool BattlemonMgr::HasKeyStone(uint32 guid) const
{
    return BagCount(guid, "MEGARING") > 0;
}

bool BattlemonMgr::IsExternallyReserved(ObjectGuid guid) const
{
    return _extension && _extension->IsReserved(guid);
}

bool BattlemonMgr::IsExternallyPlaybackBusy(ObjectGuid guid) const
{
    return _extension && _extension->IsPlaybackBusy(guid);
}

bool BattlemonMgr::GetBattleSnapshot(Player* player, BattlemonEncounter& snapshot)
{
    if (!player)
        return false;
    std::lock_guard<std::mutex> guard(_lock);
    auto it = _encounters.find(player->GetGUID());
    if (it == _encounters.end() || !it->second.active)
        return false;
    snapshot = it->second;
    return true;
}

std::vector<BattlemonBattler> BattlemonMgr::BuildDuelParty(Player* player, uint8 limit)
{
    std::vector<BattlemonBattler> party;
    if (!player)
        return party;
    uint32 const guid = SessionLowGuid(player);
    uint32 const cap = LevelCap(player);
    for (uint8 slot = 1; slot <= 6 && party.size() < limit; ++slot)
    {
        BattlemonOwned const row = LoadOwnedById(PartyOwnedId(guid, slot));
        if (!row.id || row.guid != guid || !row.hp || !GetBattlemonForm(row.formId)
            || (row.level > cap && !_obedience))
            continue;
        BattlemonBattler battler = MakeBattler(row);
        if (row.level > cap)
            battler.obeyCap = static_cast<uint8>(cap);
        battler.partySlot = static_cast<uint32>(party.size() + 1);
        battler.manualMega = !player->GetSession()->IsBot();
        party.push_back(std::move(battler));
    }
    return party;
}

std::vector<BattlemonBattler> BattlemonMgr::BuildGeneratedTeam(
    uint32 averageLevel, uint32 trainerLevel, uint8 limit) const
{
    std::vector<BattlemonBattler> party;
    if (!limit)
        return party;
    limit = std::min<uint8>(limit, 6);
    averageLevel = std::clamp(averageLevel, 1u, 100u);

    // The catalog encodes evolution branches as target,method,parameter triples.
    // Reverse those links: low-stat evolved species must not enter the beginner pool.
    std::unordered_set<std::string> evolved;
    for (auto const& entry : _species)
    {
        auto const branches = Split(entry.second.evolutions, ',');
        for (std::size_t i = 0; i < branches.size(); i += 3)
            if (!branches[i].empty())
                evolved.insert(branches[i]);
    }
    std::vector<uint32> basic;
    std::vector<uint32> regular;
    std::vector<uint32> rare;
    for (uint32 id : _formIds)
    {
        BattlemonForm const* form = GetBattlemonForm(id);
        BattlemonSpecies const* species = form ? GetSpecies(form->speciesId) : nullptr;
        // Cosmetic/battle-state forms are not independent species rolls.
        if (!species || !form->variant.empty() || !species->catchRate)
            continue;
        uint32 const stats = species->hp + species->atk + species->def + species->spa + species->spd + species->spe;
        bool const special = IsLegendarySpecies(species->id) || stats >= 550 || species->catchRate <= 25;
        if (special)
            rare.push_back(id);
        else
        {
            regular.push_back(id);
            if (stats <= 400 && !evolved.count(species->internalName))
                basic.push_back(id);
        }
    }
    uint32 const minimum = trainerLevel < 20 ? 1 : std::min<uint32>(3, limit);
    uint32 const maximum = trainerLevel < 20 ? std::min<uint32>(3, limit) : limit;
    uint32 const count = urand(minimum, maximum);
    // Tiny parties stay at their rounded average; thereafter use at most +/-3 levels.
    uint32 const spread = averageLevel < 5 ? 0 : std::clamp(averageLevel / 10, 1u, 3u);
    uint32 const low = std::max(1u, averageLevel - spread);
    uint32 const high = std::min(100u, averageLevel + spread);
    for (uint32 slot = 0; slot < count; ++slot)
    {
        std::vector<uint32>* pool = &regular;
        if (trainerLevel < 20)
            pool = &basic;
        else if (trainerLevel >= 60 && !rare.empty() && roll_chance_i(25))
            pool = &rare;
        if (pool->empty())
            pool = trainerLevel < 20 ? &basic : &regular;
        if (pool->empty())
            return {}; // Never silently give a beginner a legendary as a fallback.
        uint32 const index = urand(0, static_cast<uint32>(pool->size() - 1));
        uint32 const formId = (*pool)[index];
        BattlemonForm const* form = GetBattlemonForm(formId);
        if (!form)
            return {};
        BattlemonBattler battler = MakeWild(*form, urand(low, high), false, true);
        battler.partySlot = slot + 1;
        party.push_back(std::move(battler));
        // No duplicate species on one bot's team, including across the basic/regular pools.
        for (auto* candidates : {&basic, &regular, &rare})
            candidates->erase(std::remove_if(candidates->begin(), candidates->end(), [this, form](uint32 id)
            {
                BattlemonForm const* candidate = GetBattlemonForm(id);
                return candidate && candidate->speciesId == form->speciesId;
            }), candidates->end());
    }
    return party;
}

std::vector<BattlemonBattler> BattlemonMgr::BuildFuzzTeam(uint8 size, uint32 level) const
{
    std::vector<BattlemonBattler> party;
    if (_formIds.empty() || _moves.empty())
        return party;
    static std::vector<std::string> moves;
    if (moves.size() != _moves.size())
    {
        moves.clear();
        for (auto const& entry : _moves)
            moves.push_back(entry.first);
    }
    constexpr uint32 items = sizeof(BattlemonHeldItems::TABLE) / sizeof(BattlemonHeldItems::TABLE[0]);
    for (uint8 slot = 0; slot < size; ++slot)
    {
        BattlemonForm const* form = GetBattlemonForm(_formIds[urand(0, static_cast<uint32>(_formIds.size() - 1))]);
        if (!form || !GetSpecies(form->speciesId) || BattlemonMega::IsMegaForm(form->name))
            continue;
        BattlemonBattler b = MakeWild(*form, level, false, true);
        b.ind.abilitySlot = static_cast<uint8>(urand(0, 2));
        b.heldItem = roll_chance_i(50) ? BattlemonHeldItems::TABLE[urand(0, items - 1)].name : "";
        // Half of those that can Mega Evolve hold their stone instead.
        for (BattlemonMega::Entry const& mega : BattlemonMega::TABLE)
            if (b.species && b.species->internalName == mega.species && *mega.stone && roll_chance_i(50))
                b.heldItem = mega.stone;
        b.itemOrigin = b.heldItem;
        ApplyStats(b);
        b.hp = b.maxHp;
        std::vector<std::string> picked;
        while (picked.size() < std::min<size_t>(4, moves.size()))
        {
            std::string const& move = moves[urand(0, static_cast<uint32>(moves.size() - 1))];
            if (std::find(picked.begin(), picked.end(), move) == picked.end())
                picked.push_back(move);
        }
        FillMoves(b, picked);
        BmInitBattler(b);
        b.partySlot = static_cast<uint32>(party.size() + 1);
        party.push_back(std::move(b));
    }
    return party;
}

std::vector<BattlemonBattler> BattlemonMgr::BuildTrainerTeam(uint32 entry, uint32 level, uint8 limit) const
{
    auto const* trainer = BattlemonNpcTrainers::Find(entry);
    if (!trainer || !limit)
        return {};
    std::vector<uint32> species = trainer->species;
    uint32 const count = std::min<uint32>(std::min<uint8>(limit, 6), trainer->random
        ? urand(trainer->minimum, trainer->maximum) : static_cast<uint32>(species.size()));
    std::vector<BattlemonBattler> team;
    for (uint32 slot = 0; slot < count && !species.empty(); ++slot)
    {
        uint32 const index = trainer->random ? urand(0, static_cast<uint32>(species.size() - 1)) : 0;
        uint32 const wanted = species[index];
        species.erase(species.begin() + index);
        BattlemonForm const* selected = nullptr;
        for (uint32 id : _formIds)
        {
            BattlemonForm const* form = GetBattlemonForm(id);
            if (form && form->speciesId == wanted && form->variant.empty()
                && (!selected || form->id < selected->id))
                selected = form;
        }
        // A broken catalog must not silently replace a leader's signature Pokemon.
        if (!selected || !GetSpecies(wanted))
            return {};
        BattlemonBattler member = MakeWild(*selected, std::clamp(level, 1u, 100u), false, true);
        member.partySlot = slot + 1;
        team.push_back(std::move(member));
    }
    return team;
}

std::string BattlemonMgr::FormatBattlerState(BattlemonBattler const& battler, char side) const
{
    return FormatState(battler, side);
}

bool BattlemonMgr::HasRemoteSession(Player* player) const
{
    return player && sBattlemonSidecar->HasLease(SessionLowGuid(player));
}

// Only invoked by the nearby center attendant gossip, never by addon commands.
void BattlemonMgr::UseCenterService(Player* player, uint32 action)
{
    if (!player || !ShouldHandle(player) || player->IsInCombat()
        || HasRemoteSession(player) || IsExternallyReserved(player->GetGUID()) || HasActiveEncounter(player))
        return;

    BattlemonAccount const account = EnsureAccount(player);
    if (action == BattlemonCenter::Heal)
    {
        std::lock_guard<std::mutex> guard(_lock);
        std::vector<BattlemonBattler> party;
        for (uint8 slot = 1; slot <= 6; ++slot)
        {
            BattlemonOwned const row = LoadOwnedById(PartyOwnedId(account.guid, slot));
            if (!row.id)
                continue;
            if (row.guid != account.guid || !GetBattlemonForm(row.formId) || !GetSpecies(row.speciesId))
            {
                Msg(player, "Your party could not be loaded. Please try again.");
                return;
            }
            BattlemonBattler battler = MakeBattler(row);
            // Healing must not repair or replace an equipped move as a side effect.
            for (uint8 move = 0; move < 4; ++move)
            {
                if (MoveName(battler, move) != row.move[move])
                {
                    Msg(player, "Please check your equipped moves before healing.");
                    return;
                }
            }
            party.push_back(battler);
        }
        for (BattlemonBattler const& battler : party)
            PersistBattler(battler);
        Msg(player, party.empty() ? "Set your Pokemon party first."
            : "Your party has been treated. Enjoy your next adventure!");
    }
    else if (action == BattlemonCenter::Shop)
    {
        SendShop(player);
        SendBag(player, account.guid);
        SendAddon(player, "BM\tCENTER\tSHOP");
    }
    else if (action == BattlemonCenter::Party)
    {
        SendOwnedList(player, account.guid);
        SendAddon(player, "BM\tCENTER\tPARTY");
    }
    if (action == BattlemonCenter::Heal && BattlemonCenter::HealCompanion)
        BattlemonCenter::HealCompanion(player);
}
