// Trainers, gyms and badges. Definitions come from world.battlemon_trainer / battlemon_gym (tools/gen_trainers.py);
// badges and wins from characters.battlemon_badge / battlemon_trainer_win.
//
// Gym leaders (kind 2) field a fixed, hand-built team: perfect IVs, focused EVs, a helpful nature, a held item on the
// ace and a moveset chosen from level-up and tutor moves for coverage and setup. Their badges have to be earned in
// order, and each one raises the level a trainer's Pokemon may reach. Roaming trainers (kind 1) build a team from the
// zone they stand in: its level range (topped up by a couple of levels), its species, the trainer's favourite types.
// Both play with the sharper bot (BattlemonBattles::BotChoose). Legacy roster NPCs (BattlemonNpcTrainers.h) keep
// their old behaviour.

#include "BattlemonMgr.h"
#include "LegacyMgr.h"
#include "BattlemonEvolution.h"
#include "BattlemonHeldItems.h"
#include "BattlemonSpawns.h"
#include "BattlemonSql.h"
#include "BattlemonStatRules.h"
#include "BattlemonStats.h"
#include "BattlemonNpcTrainers.h"
#include "BattlemonTrainerProgression.h"

#include "Chat.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "Log.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "QueryResult.h"
#include "Random.h"
#include "StringFormat.h"
#include "TemporarySummon.h"

#include <algorithm>
#include <bit>
#include <set>
#include <sstream>

namespace
{
// Natures over Attack, Defense, Speed, Sp. Atk, Sp. Def: index = up * 5 + down.
constexpr uint8 ADAMANT = 3;
constexpr uint8 JOLLY = 13;
constexpr uint8 MODEST = 15;
constexpr uint8 TIMID = 10;

// Setup and status moves a trainer reaches for once its attacks are chosen, best first.
char const* const PHYSICAL_SETUP[] = {"DRAGONDANCE", "SWORDSDANCE", "SHELLSMASH", "BULKUP", "HONECLAWS", "WORKUP"};
char const* const SPECIAL_SETUP[] = {"QUIVERDANCE", "NASTYPLOT", "SHELLSMASH", "CALMMIND", "WORKUP", "GROWTH"};
char const* const STATUS_MOVES[] = {"SPORE", "SLEEPPOWDER", "WILLOWISP", "THUNDERWAVE", "TOXIC", "STEALTHROCK",
                                    "RECOVER", "ROOST"};

std::string Title(std::string type)
{
    std::transform(type.begin(), type.end(), type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!type.empty())
        type[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(type[0])));
    return type;
}

bool HasType(BattlemonSpecies const* s, std::string const& type)
{
    return s && (s->type1 == type || s->type2 == type);
}
} // namespace

void BattlemonMgr::LoadTrainers()
{
    _trainers.clear();
    _gyms = {};
    if (QueryResult result = WorldDatabase.Query("SELECT gym, badge, type, level_cap FROM battlemon_gym"))
    {
        do
        {
            Field* f = result->Fetch();
            uint8 const gym = f[0].Get<uint8>();
            if (gym >= _gyms.size())
                continue;
            _gyms[gym].badge = f[1].Get<std::string>();
            _gyms[gym].type = f[2].Get<std::string>();
            _gyms[gym].cap = std::clamp<uint32>(f[3].Get<uint8>(), 1, 100);
        } while (result->NextRow());
    }
    if (QueryResult result = WorldDatabase.Query("SELECT entry, kind, gym, faction, types, team FROM battlemon_trainer"))
    {
        do
        {
            Field* f = result->Fetch();
            TrainerDef def;
            def.entry = f[0].Get<uint32>();
            def.kind = f[1].Get<uint8>();
            def.gym = std::min<uint8>(f[2].Get<uint8>(), 8);
            std::string const faction = f[3].Get<std::string>();
            def.faction = faction.empty() ? 0 : faction[0];
            std::stringstream types(f[4].Get<std::string>());
            for (std::string t; std::getline(types, t, ',');)
                if (!t.empty())
                    def.types.push_back(t);
            // species@level[:ITEM],...; a rival lists one such team per badge count, separated by '|'.
            auto parseTeam = [this, &def](std::string const& text) {
                std::vector<TrainerMon> out;
                std::stringstream team(text);
                for (std::string member; std::getline(team, member, ',');)
                {
                    size_t const at = member.find('@');
                    if (at == std::string::npos)
                        continue;
                    size_t const colon = member.find(':', at);
                    TrainerMon mon;
                    mon.speciesId = static_cast<uint32>(std::strtoul(member.substr(0, at).c_str(), nullptr, 10));
                    mon.level = static_cast<uint32>(
                        std::strtoul(member.substr(at + 1, colon - at - 1).c_str(), nullptr, 10));
                    if (colon != std::string::npos)
                        mon.item = member.substr(colon + 1);
                    if (mon.speciesId && GetSpecies(mon.speciesId))
                        out.push_back(mon);
                    else
                        LOG_ERROR("module", "Battlemon: trainer {} names unknown species {}", def.entry, member);
                }
                return out;
            };
            std::string const teamText = f[5].Get<std::string>();
            if (def.kind == TRAINER_RIVAL)
            {
                std::stringstream tiers(teamText);
                for (std::string tier; std::getline(tiers, tier, '|');)
                    def.tiers.push_back(parseTeam(tier));
            }
            else
                def.team = parseTeam(teamText);
            if ((def.kind == TRAINER_GYM || def.kind == TRAINER_LEAGUE) && def.team.empty())
                LOG_ERROR("module", "Battlemon: trainer {} has no usable team", def.entry);
            _trainers[def.entry] = std::move(def);
        } while (result->NextRow());
    }
    {
        std::lock_guard<std::mutex> guard(_badgeLock);
        _badges.clear(); // the caps may have changed; masks are re-read on demand
    }
    LOG_INFO("module", "Battlemon: {} trainers ({} badges defined)", _trainers.size(),
             std::count_if(_gyms.begin() + 1, _gyms.end(), [](Gym const& g) { return !g.badge.empty(); }));
}

BattlemonMgr::TrainerDef const* BattlemonMgr::GetTrainer(uint32 entry) const
{
    auto it = _trainers.find(entry);
    return it == _trainers.end() ? nullptr : &it->second;
}

bool BattlemonMgr::IsTrainer(uint32 entry) const
{
    return GetTrainer(entry) || BattlemonNpcTrainers::Find(entry);
}

// 1 for roaming trainers; gym leaders, the League and the rival all play at the top level (2).
uint8 BattlemonMgr::TrainerSkill(uint32 entry) const
{
    TrainerDef const* def = GetTrainer(entry);
    if (!def)
        return 0;
    return def->kind == TRAINER_ROAMING ? 1 : 2;
}

bool BattlemonMgr::SinglesOnly(uint32 entry) const
{
    TrainerDef const* def = GetTrainer(entry);
    return def && (def->kind == TRAINER_GYM || def->kind == TRAINER_LEAGUE);
}

std::string BattlemonMgr::LeagueName(uint8 stage) const
{
    for (auto const& entry : _trainers)
        if (entry.second.kind == TRAINER_LEAGUE && entry.second.gym == stage)
            if (CreatureTemplate const* tmpl = sObjectMgr->GetCreatureTemplate(entry.first))
                return tmpl->Name;
    return "the League";
}

std::string BattlemonMgr::BadgeName(uint8 gym) const
{
    return gym < _gyms.size() ? _gyms[gym].badge : "";
}

uint8 BattlemonMgr::BadgeMask(uint32 guid)
{
    std::lock_guard<std::mutex> guard(_badgeLock);
    auto it = _badges.find(guid);
    if (it != _badges.end())
        return it->second;
    uint8 mask = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT gym FROM battlemon_badge WHERE guid = {}", guid))
    {
        do
        {
            uint8 const gym = result->Fetch()[0].Get<uint8>();
            if (gym >= 1 && gym <= 8)
                mask |= static_cast<uint8>(1u << (gym - 1));
        } while (result->NextRow());
    }
    _badges[guid] = mask;
    return mask;
}

// Badges are earned in order, so the count is how far along the trainer is.
uint32 BattlemonMgr::LevelCap(Player const* player)
{
    uint32 cap = BattlemonTrainerProgression::LevelCap(player);
    if (_badgeCap && player)
    {
        uint32 const badges = static_cast<uint32>(std::popcount(BadgeMask(player->GetGUID().GetCounter())));
        cap = std::min(cap, _gyms[std::min<uint32>(badges, 8)].cap);
    }
    return std::clamp<uint32>(cap, 1, 100);
}

void BattlemonMgr::SetBadge(uint32 guid, uint8 gym, bool on)
{
    if (gym == 0)
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_badge WHERE guid = {}", guid);
    else if (on)
        CharacterDatabase.DirectExecute("REPLACE INTO battlemon_badge (guid, gym, earned_at) VALUES ({}, {}, {})", guid,
                                        gym, NowSeconds());
    else
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_badge WHERE guid = {} AND gym = {}", guid, gym);
    std::lock_guard<std::mutex> guard(_badgeLock);
    _badges.erase(guid);
}

void BattlemonMgr::SendBadges(Player* player)
{
    if (!player)
        return;
    uint32 const guid = player->GetGUID().GetCounter();
    for (uint8 gym = 1; gym <= 8; ++gym)
    {
        if (_gyms[gym].badge.empty())
            continue;
        // The two leaders (Alliance, Horde) of the gym, as "name - where".
        std::string leaders[2];
        for (auto const& entry : _trainers)
        {
            TrainerDef const& def = entry.second;
            CreatureTemplate const* tmpl = sObjectMgr->GetCreatureTemplate(def.entry);
            if (def.kind != TRAINER_GYM || def.gym != gym || !tmpl)
                continue;
            std::string where = tmpl->SubName;
            size_t const cut = where.find(" Gym Leader");
            if (cut != std::string::npos)
                where = where.substr(0, cut);
            leaders[def.faction == 'H' ? 1 : 0] = tmpl->Name + " - " + where;
        }
        SendAddon(player, Acore::StringFormat("BM\tBADGE\t{}\t{}\t{}\t{}\t{}\t{}", gym, _gyms[gym].badge, _gyms[gym].type,
                                              _gyms[gym].cap, leaders[0], leaders[1]));
    }
    uint32 champion = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT champion_wins FROM battlemon_league WHERE guid = {}", guid))
        champion = result->Fetch()[0].Get<uint32>();
    uint8 next = 0;
    {
        std::lock_guard<std::mutex> lock(_leagueLock);
        if (auto it = _league.find(guid); it != _league.end() && it->second.expires > NowSeconds())
            next = it->second.next;
    }
    // mask, cap, times crowned Champion, the League stage the player is up to (0 = no run in progress)
    SendAddon(player, Acore::StringFormat("BM\tBADGES\t{}\t{}\t{}\t{}", BadgeMask(guid), LevelCap(player), champion,
                                          next));
}

std::string BattlemonMgr::TrainerGreeting(Player* player, Creature* trainer)
{
    TrainerDef const* def = trainer ? GetTrainer(trainer->GetEntry()) : nullptr;
    if (!def || !player)
        return "";
    if (def->kind == TRAINER_GYM)
    {
        Gym const& gym = _gyms[def->gym];
        if (BadgeMask(player->GetGUID().GetCounter()) & (1u << (def->gym - 1)))
            return Acore::StringFormat("You already carry the {}. A rematch will still sharpen us both.", gym.badge);
        return Acore::StringFormat("So you seek the {}? My {} Pokemon have broken stronger trainers than you.",
                                   gym.badge, Title(gym.type));
    }
    if (def->kind == TRAINER_LEAGUE)
    {
        if (def->gym == 5)
            return "Four of the finest trainers in Azeroth fell before you. I will not. Show me everything.";
        if (def->gym == 1)
            return "Welcome to the Battlemon League. Win five battles in a row and no rest between: the title of "
                   "Champion is yours. Fall once, and you begin again with me.";
        return Acore::StringFormat("You have come this far. {} is waiting beyond me, if you can get past.",
                                   LeagueName(def->gym + 1));
    }
    if (def->kind == TRAINER_RIVAL)
        return Acore::StringFormat("There you are! {} badges, huh? Mine are catching up. Let's see whose team grew more!",
                                   std::popcount(BadgeMask(player->GetGUID().GetCounter())));
    return "Our eyes met, trainer. In these lands that means a Pokemon battle!";
}

bool BattlemonMgr::CanChallenge(Player* player, Creature* trainer, std::string& why)
{
    TrainerDef const* def = trainer ? GetTrainer(trainer->GetEntry()) : nullptr;
    if (!def || !player)
        return true;
    uint32 const guid = player->GetGUID().GetCounter();
    if (def->kind == TRAINER_GYM)
    {
        uint8 const mask = BadgeMask(guid);
        for (uint8 gym = 1; gym < def->gym; ++gym)
        {
            if (!(mask & (1u << (gym - 1))))
            {
                why = Acore::StringFormat("Come back when you hold the {}. The gyms are faced in order.", BadgeName(gym));
                return false;
            }
        }
        return true;
    }
    if (def->kind == TRAINER_LEAGUE)
    {
        if (std::popcount(BadgeMask(guid)) < 8)
        {
            why = "The Battlemon League only faces trainers who carry all eight badges.";
            return false;
        }
        // The first stage starts (or restarts) a run; every later one needs the stage before it won in this run.
        if (def->gym > 1)
        {
            std::lock_guard<std::mutex> lock(_leagueLock);
            auto it = _league.find(guid);
            if (it == _league.end() || it->second.expires <= NowSeconds() || it->second.next != def->gym)
            {
                uint8 const due = (it == _league.end() || it->second.expires <= NowSeconds()) ? 1 : it->second.next;
                why = Acore::StringFormat("The League is fought in order. Your next opponent is {}.", LeagueName(due));
                return false;
            }
        }
        return true;
    }
    if (def->kind == TRAINER_RIVAL)
    {
        // A rival only answers the trainer it came looking for.
        TempSummon const* summon = trainer->ToTempSummon();
        if (!summon || summon->GetSummonerGUID() != player->GetGUID())
        {
            why = "Not now, I'm waiting for someone.";
            return false;
        }
        return true;
    }
    if (!_rematchMinutes)
        return true;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT last_win FROM battlemon_trainer_win WHERE guid = {} AND trainer_key = {}", guid,
            trainer->GetSpawnId()))
    {
        uint32 const last = result->Fetch()[0].Get<uint32>();
        uint32 const ready = last + _rematchMinutes * 60;
        if (NowSeconds() < ready)
        {
            why = Acore::StringFormat("You beat me already. Give me {} more minutes to rebuild my team.",
                                      (ready - NowSeconds() + 59) / 60);
            return false;
        }
    }
    return true;
}

// Four moves chosen the way a strong player would: the best attack of each of its own types, the best attack of
// another type for coverage, then a setup or status move that suits it, then more attacks. Gym leaders may also use
// their tutor (TM) moves.
std::vector<std::string> BattlemonMgr::PickSmartMoves(uint32 speciesId, uint32 level, uint32 formId, bool tutor) const
{
    BattlemonSpecies const* sp = GetSpecies(speciesId);
    std::set<std::string> pool;
    std::vector<BattlemonLearn> const* learnset = nullptr;
    auto form = _formMoves.find(formId);
    if (form != _formMoves.end() && !form->second.levelUp.empty())
        learnset = &form->second.levelUp;
    else if (auto it = _learnsets.find(speciesId); it != _learnsets.end())
        learnset = &it->second;
    if (learnset)
        for (BattlemonLearn const& e : *learnset)
            if (e.level <= level)
                pool.insert(e.moveInternal);
    if (tutor)
    {
        if (form != _formMoves.end() && !form->second.tutor.empty())
            pool.insert(form->second.tutor.begin(), form->second.tutor.end());
        else if (auto it = _tutorMoves.find(speciesId); it != _tutorMoves.end())
            pool.insert(it->second.begin(), it->second.end());
    }
    if (!sp || pool.empty())
        return PickMoves(speciesId, level, formId);

    bool const physical = sp->atk >= sp->spa;
    auto attackScore = [&](BattlemonMoveDef const& m) -> float {
        if (m.power <= 0 || m.category == "Status")
            return -1.0f;
        std::string const& fn = m.functionCode;
        if (fn.find("OHKO") != std::string::npos)
            return -1.0f;
        float s = static_cast<float>(m.power) * (m.accuracy > 0 ? m.accuracy / 100.0f : 1.0f);
        if (m.type == sp->type1 || m.type == sp->type2)
            s *= 1.5f;
        if ((m.category == "Physical") != physical)
            s *= 0.6f;
        if (fn.find("SkipNextTurn") != std::string::npos || fn.find("TwoTurn") != std::string::npos)
            s *= 0.55f;
        if (fn.find("UserFaints") != std::string::npos || fn.find("Recoil") != std::string::npos)
            s *= 0.8f;
        return s;
    };

    std::vector<std::string> chosen;
    std::set<std::string> usedTypes;
    auto pickBest = [&](auto const& accept) {
        BattlemonMoveDef const* best = nullptr;
        float bestScore = 0.0f;
        for (std::string const& name : pool)
        {
            BattlemonMoveDef const* m = GetMove(name);
            if (!m || std::find(chosen.begin(), chosen.end(), name) != chosen.end() || !accept(*m))
                continue;
            float const s = attackScore(*m);
            if (s > bestScore)
            {
                bestScore = s;
                best = m;
            }
        }
        if (best)
        {
            chosen.push_back(best->internalName);
            usedTypes.insert(best->type);
        }
    };
    pickBest([&](BattlemonMoveDef const& m) { return m.type == sp->type1; });
    if (!sp->type2.empty())
        pickBest([&](BattlemonMoveDef const& m) { return m.type == sp->type2; });
    pickBest([&](BattlemonMoveDef const& m) { return !usedTypes.count(m.type); });
    auto addFirst = [&](auto const& list) {
        for (char const* name : list)
            if (pool.count(name) && chosen.size() < 4 && std::find(chosen.begin(), chosen.end(), name) == chosen.end())
            {
                chosen.push_back(name);
                return true;
            }
        return false;
    };
    if (!addFirst(physical ? PHYSICAL_SETUP : SPECIAL_SETUP))
        addFirst(STATUS_MOVES);
    while (chosen.size() < 4)
    {
        size_t const before = chosen.size();
        pickBest([](BattlemonMoveDef const&) { return true; });
        if (chosen.size() == before)
            break;
    }
    if (chosen.empty())
        return PickMoves(speciesId, level, formId);
    return chosen;
}

BattlemonBattler BattlemonMgr::MakeTrainerMon(BattlemonForm const& form, uint32 level, uint8 skill,
                                              std::string const& item) const
{
    BattlemonSpecies const* s = GetSpecies(form.speciesId);
    BattlemonOwned fake;
    fake.formId = form.id;
    fake.speciesId = form.speciesId;
    fake.sprite = form.sprite;
    fake.level = std::clamp<uint32>(level, 1, 100);
    fake.gender = RollGender(s ? s->genderRatio : "Female50Percent");
    fake.ind = RollIndividual(s);
    bool const physical = !s || s->atk >= s->spa;
    bool const fast = s && s->spe >= 80;
    uint8 const attack = physical ? BattlemonStats::Stat::ATK : BattlemonStats::Stat::SPA;
    // Gym leaders are flawless; roaming trainers are well trained but not perfect.
    for (uint8 i = 0; i < BattlemonStats::Stat::COUNT; ++i)
    {
        fake.ind.iv[i] = skill >= TRAINER_GYM ? 31 : static_cast<uint8>(urand(20, 31));
        fake.ind.ev[i] = 0;
    }
    uint16 const focus = skill >= TRAINER_GYM ? 252 : 128;
    fake.ind.ev[attack] = focus;
    fake.ind.ev[BattlemonStats::Stat::SPE] = focus;
    fake.ind.ev[BattlemonStats::Stat::HP] = skill >= TRAINER_GYM ? 4 : 0;
    fake.ind.nature = physical ? (fast ? JOLLY : ADAMANT) : (fast ? TIMID : MODEST);
    if (!item.empty() && GetItem(item))
        fake.heldItem = item;
    BattlemonBattler b = MakeBattler(fake);
    b.ownedId = 0;
    FillMoves(b, PickSmartMoves(form.speciesId, fake.level, form.id, skill >= TRAINER_GYM));
    return b;
}

std::vector<BattlemonBattler> BattlemonMgr::BuildTrainerTeam(Player* player, Creature* trainer, uint32 partyLevel,
                                                             uint8 limit)
{
    if (!trainer)
        return {};
    TrainerDef const* def = GetTrainer(trainer->GetEntry());
    if (!def)
        return BuildTrainerTeam(trainer->GetEntry(), partyLevel, limit);
    auto plainForm = [this](uint32 speciesId) -> BattlemonForm const* {
        BattlemonForm const* best = nullptr;
        for (uint32 id : _formIds)
        {
            BattlemonForm const* f = GetBattlemonForm(id);
            if (f && f->speciesId == speciesId && f->variant.empty() && (!best || f->id < best->id))
                best = f;
        }
        return best;
    };
    std::vector<BattlemonBattler> team;
    if (def->kind != TRAINER_ROAMING)
    {
        // Gym and League: the same fight for everyone, the authored team at the authored levels. The rival brings the
        // team for the player's badge count, so it grows with them.
        std::vector<TrainerMon> const* authored = &def->team;
        if (def->kind == TRAINER_RIVAL)
        {
            if (def->tiers.empty())
                return {};
            uint32 const badges = std::popcount(BadgeMask(player ? player->GetGUID().GetCounter() : 0));
            authored = &def->tiers[std::clamp<uint32>(badges, 1, static_cast<uint32>(def->tiers.size())) - 1];
        }
        for (TrainerMon const& mon : *authored)
        {
            BattlemonForm const* form = plainForm(mon.speciesId);
            if (!form)
                return {};
            team.push_back(MakeTrainerMon(*form, mon.level, TRAINER_GYM, mon.item));
        }
    }
    else
    {
        // Roaming: the zone sets the level (its top, plus up to two) and the species; the trainer's types lead.
        uint32 const zoneId = trainer->GetZoneId();
        BattlemonSpawns::Zone zone;
        uint32 level = std::clamp<uint32>(partyLevel + 2, 5, 100);
        if (sBattlemonSpawns->GetZone(zoneId, zone))
            level = std::clamp<uint32>(zone.maxLevel + urand(0, 2), 2, 100);
        uint32 const size = level < 15 ? 2 : level < 25 ? 3 : level < 40 ? 4 : level < 55 ? 5 : 6;
        std::set<uint32> species;
        for (uint32 slot = 0; slot < size && slot < std::max<uint8>(limit, 1); ++slot)
        {
            // The ace leads the levels; the rest trail it by up to three.
            uint32 const memberLevel = slot + 1 == size ? level : std::max<uint32>(2, level - urand(1, 3));
            BattlemonForm const* pick = nullptr;
            for (uint32 tries = 0; tries < 16; ++tries)
            {
                BattlemonForm const* form = PickWildForm(zoneId, memberLevel, nullptr, false);
                if (!form || form->sprite.empty() || species.count(form->speciesId))
                    continue;
                bool const favoured = std::any_of(def->types.begin(), def->types.end(),
                    [&](std::string const& t) { return HasType(GetSpecies(form->speciesId), t); });
                if (!pick || favoured)
                    pick = form;
                if (favoured)
                    break;
            }
            if (!pick)
                continue;
            species.insert(pick->speciesId);
            team.push_back(MakeTrainerMon(*pick, memberLevel, TRAINER_ROAMING, ""));
        }
    }
    for (size_t i = 0; i < team.size(); ++i)
        team[i].partySlot = static_cast<uint8>(i + 1);
    return team;
}

bool BattlemonMgr::PrepareLeagueTeam(Player* player, uint32 entry, std::vector<BattlemonBattler>& team,
                                     std::string& why)
{
    TrainerDef const* def = GetTrainer(entry);
    if (!player || !def || def->kind != TRAINER_LEAGUE)
        return true;
    uint32 const guid = player->GetGUID().GetCounter();
    std::lock_guard<std::mutex> lock(_leagueLock);
    LeagueRun& run = _league[guid];
    if (def->gym == 1)
    {
        // The first Elite starts a fresh run: everyone at full health, two hours to see it through.
        run = LeagueRun();
        run.expires = NowSeconds() + 2 * 3600;
        return true;
    }
    if (!_leagueCarry)
        return true;
    // Damage and fainting from the battles before stay with the team; PP is restored between battles.
    team.erase(std::remove_if(team.begin(), team.end(), [&run](BattlemonBattler& member) {
        auto it = run.hp.find(member.ownedId);
        if (it == run.hp.end())
            return false;
        member.hp = std::min<int32>(it->second, member.maxHp);
        return member.hp <= 0;
    }), team.end());
    for (size_t i = 0; i < team.size(); ++i)
        team[i].partySlot = static_cast<uint32>(i + 1);
    if (team.empty())
    {
        why = Acore::StringFormat("None of your Pokemon can still fight. The run is over; begin again with {}.",
                                  LeagueName(1));
        _league.erase(guid);
        return false;
    }
    return true;
}

void BattlemonMgr::LeagueResult(Player* player, TrainerDef const& def, bool won, std::vector<BattlemonBattler> const& mine)
{
    uint32 const guid = player->GetGUID().GetCounter();
    if (!won)
    {
        {
            std::lock_guard<std::mutex> lock(_leagueLock);
            _league.erase(guid);
        }
        DeliverAddon(player, Acore::StringFormat("BM\tMSG\tYour League challenge is over. Heal up and begin again "
                                                 "with {}.", LeagueName(1)));
        return;
    }
    if (def.gym < 5)
    {
        {
            std::lock_guard<std::mutex> lock(_leagueLock);
            LeagueRun& run = _league[guid];
            run.next = static_cast<uint8>(def.gym + 1);
            run.expires = NowSeconds() + 2 * 3600;
            for (BattlemonBattler const& member : mine)
                if (member.ownedId)
                    run.hp[member.ownedId] = member.fainted ? 0 : std::max<int32>(member.hp, 0);
        }
        DeliverAddon(player, Acore::StringFormat("BM\tMSG\t|cffe8c46bOnward!|r Your next opponent is {}. Damage and "
                                                 "fainting carry over; you have two hours.", LeagueName(def.gym + 1)));
        return;
    }

    // The Champion has fallen: a new Champion and a Hall of Fame entry with the team that did it.
    {
        std::lock_guard<std::mutex> lock(_leagueLock);
        _league.erase(guid);
    }
    std::string team;
    for (BattlemonBattler const& member : mine)
        if (member.ownedId)
            team += (team.empty() ? "" : ",") + Acore::StringFormat("{}@{}", member.formId, member.level);
    uint32 wins = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT champion_wins FROM battlemon_league WHERE guid = {}", guid))
        wins = result->Fetch()[0].Get<uint32>();
    CharacterDatabase.DirectExecute("INSERT INTO battlemon_league (guid, champion_wins, first_at) VALUES ({}, 1, {}) "
                                    "ON DUPLICATE KEY UPDATE champion_wins = champion_wins + 1", guid, NowSeconds());
    CharacterDatabase.DirectExecute("INSERT INTO battlemon_hall_of_fame (guid, at, team) VALUES ({}, {}, {})", guid,
                                    NowSeconds(), SqlQuote(team));
    if (wins == 0)
    {
        BagAdd(guid, "MASTERBALL", 1);
        SendBag(player, guid);
        DeliverAddon(player, "BM\tMSG\tThe League gives its new Champion a Master Ball.");
    }
    DeliverAddon(player, Acore::StringFormat("BM\tCHAMPION\t{}", wins + 1));
    ChatHandler(player->GetSession()).SendWorldText(Acore::StringFormat(
        "|cffe8c46b[Battlemon]|r {} has defeated the Elite Four and the Champion, and is the new Battlemon Champion!",
        player->GetName()));
    LOG_INFO("module", "Battlemon: {} became Champion (time {})", player->GetName(), wins + 1);
}

void BattlemonMgr::SummonRival(Player* player)
{
    if (!player || !player->IsInWorld())
        return;
    char const faction = player->GetTeamId() == TEAM_HORDE ? 'H' : 'A';
    TrainerDef const* rival = nullptr;
    for (auto const& entry : _trainers)
        if (entry.second.kind == TRAINER_RIVAL && entry.second.faction == faction)
            rival = &entry.second;
    if (!rival)
        return;
    float x, y, z;
    player->GetClosePoint(x, y, z, player->GetCombatReach(), 4.0f);
    TempSummon* summon = player->SummonCreature(rival->entry, x, y, z, 0.0f, TEMPSUMMON_TIMED_DESPAWN, 5 * MINUTE * IN_MILLISECONDS);
    if (!summon)
        return;
    summon->SetFacingToObject(player);
    summon->Whisper(TrainerGreeting(player, summon), LANG_UNIVERSAL, player);
}

void BattlemonMgr::OnTrainerResult(Player* player, uint32 entry, uint32 spawnId, ObjectGuid trainerGuid, bool won,
                                   std::vector<BattlemonBattler> const& mine, std::vector<BattlemonBattler> const& foes)
{
    TrainerDef const* def = GetTrainer(entry);
    if (!player || !def)
        return;
    CreatureTemplate const* tmpl = sObjectMgr->GetCreatureTemplate(entry);
    std::string const name = tmpl ? tmpl->Name : "The trainer";
    if (def->kind == TRAINER_LEAGUE)
        LeagueResult(player, *def, won, mine);
    if (!won)
    {
        Blackout(player, mine);
        if (def->kind != TRAINER_LEAGUE)
            DeliverAddon(player, "BM\tMSG\t" + name + " won this time. Heal up and try again.");
        else
            SendBadges(player); // the run is over; Home stops showing its progress
        return;
    }
    uint32 const guid = player->GetGUID().GetCounter();
    uint8 const badgesBefore = static_cast<uint8>(std::popcount(BadgeMask(guid)));
    // What a win is remembered under: one roaming trainer, a gym or League member, or the rival at this badge count.
    uint32 const key = def->kind == TRAINER_ROAMING ? spawnId
        : def->kind == TRAINER_RIVAL ? entry * 16 + badgesBefore : entry;
    uint32 wins = 0;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT wins FROM battlemon_trainer_win WHERE guid = {} AND trainer_key = {}", guid, key))
        wins = result->Fetch()[0].Get<uint32>();
    CharacterDatabase.DirectExecute(
        "REPLACE INTO battlemon_trainer_win (guid, trainer_key, wins, last_win) VALUES ({}, {}, {}, {})", guid, key,
        wins + 1, NowSeconds());

    // Points: gyms and the League pay well the first time and a little on rematches; the rival by how far along you
    // are; a roaming trainer by its strength.
    uint32 foeLevels = 0;
    for (BattlemonBattler const& foe : foes)
        foeLevels += foe.level;
    uint32 const avgFoe = foes.empty() ? 1 : foeLevels / static_cast<uint32>(foes.size());
    uint32 points = 8 + avgFoe / 2;
    if (def->kind == TRAINER_GYM)
        points = wins == 0 ? 150u * def->gym : 25u * def->gym;
    else if (def->kind == TRAINER_LEAGUE)
        points = def->gym == 5 ? (wins == 0 ? 5000u : 1000u) : (wins == 0 ? 400u : 80u);
    else if (def->kind == TRAINER_RIVAL)
        points = 60u * std::max<uint32>(badgesBefore, 1);
    if (WinItemPerks(player, guid, mine))
        points *= 2; // Amulet Coin
    BattlemonAccount acc = EnsureAccount(guid);
    acc.points += points;
    SaveAccount(acc);
    DeliverAddon(player, "BM\tPOINTS\t" + std::to_string(acc.points));
    DeliverAddon(player, Acore::StringFormat("BM\tMSG\tYou defeated {}! You received {} Battlemon Points.", name, points));

    // Experience (the mainline 1.5x for a trainer's Pokemon) and EVs, for every Pokemon still standing. Gen 6+ Exp.
    // Share (the default): one that fought gets it all, the rest half; off, they split it evenly.
    uint32 const cap = LevelCap(player);
    bool const shareAll = GetOption(guid, "expshare") != 0;
    std::vector<BattlemonBattler const*> fighters;
    for (BattlemonBattler const& member : mine)
        if (member.ownedId && member.hp > 0 && !member.fainted)
            fighters.push_back(&member);
    bool leveledAny = false;
    for (BattlemonBattler const* member : fighters)
    {
        BattlemonOwned row = LoadOwnedById(member->ownedId);
        if (!row.id || row.guid != guid)
            continue;
        bool const traded = row.ind.otGuid && row.ind.otGuid != guid;
        BattlemonOwned const before = row;
        uint32 gained = 0;
        BattlemonBattler trainee = MakeBattler(row);
        for (BattlemonBattler const& foe : foes)
        {
            gained += BattlemonStatRules::ExpGain(foe.species ? foe.species->baseExp : 64, foe.level, row.level,
                                                  shareAll ? (member->fought ? 1u : 2u)
                                                           : static_cast<uint32>(fighters.size()), true, traded,
                                                  BattlemonHeldItems::ExpMul(row.heldItem));
            AwardEvs(trainee, foe);
        }
        for (uint8 s = 0; s < BattlemonStats::Stat::COUNT; ++s)
            row.ind.ev[s] = trainee.ind.ev[s];
        if (float const pct = sLegacyMgr->Mod(player, "battlemon_xp_pct"); pct > 0.0f)
            gained += uint32(gained * pct / 100.0f);
        if (row.level >= cap)
            gained = 0;
        auto const levels = AddExp(row, gained, cap);
        for (size_t i = 0; i < levels.size(); ++i)
            row.ind.friendship = BattlemonStatRules::ClampFriendship(row.ind.friendship +
                BattlemonStatRules::FriendshipLevelGain(
                    row.ind.friendship, BattlemonHeldItems::Is(row.heldItem, BattlemonHeldItems::Kind::SootheBell)));
        CharacterDatabase.DirectExecute(
            "UPDATE battlemon_owned SET level = {}, exp = {}, friendship = {}, ev_hp = {}, ev_atk = {}, ev_def = {}, "
            "ev_spa = {}, ev_spd = {}, ev_spe = {} WHERE id = {}", row.level, row.exp, uint32(row.ind.friendship),
            row.ind.ev[0], row.ind.ev[1], row.ind.ev[2], row.ind.ev[3], row.ind.ev[4], row.ind.ev[5], row.id);
        BattlemonForm const* form = GetBattlemonForm(row.formId);
        std::string const monName = form ? form->name : "Your Pokemon";
        DeliverAddon(player, Acore::StringFormat("BM\tMSG\t{} gained {} EXP. Points!", monName, gained));
        if (levels.empty())
            continue;
        leveledAny = true;
        DeliverAddon(player, Acore::StringFormat("BM\tMSG\t{} grew to level {}!", monName, row.level));
        DeliverAddon(player, LevelUpLine(before, row));
        BattlemonBattler learner = MakeBattler(row);
        for (uint32 lv : levels)
            TryLearnMoves(learner, lv, player);
        QueueEvolution(player, row.id, static_cast<int>(BattlemonEvolution::Trigger::LevelUp));
    }

    bool newBadge = false;
    if (def->kind == TRAINER_GYM && !(BadgeMask(guid) & (1u << (def->gym - 1))))
    {
        SetBadge(guid, def->gym, true);
        newBadge = true;
        DeliverAddon(player, Acore::StringFormat("BM\tMSG\t|cffe8c46bYou earned the {}!|r Your Pokemon can now grow to "
                                                 "level {}.", BadgeName(def->gym), LevelCap(player)));
        DeliverAddon(player, Acore::StringFormat("BM\tBADGEWON\t{}", def->gym));
        LOG_INFO("module", "Battlemon: {} earned gym badge {}", player->GetName(), def->gym);
    }
    // A beaten rival leaves; it turns up again after the next badge.
    if (def->kind == TRAINER_RIVAL)
        if (Creature* rival = player->GetMap()->GetCreature(trainerGuid))
        {
            rival->Whisper("Hmph. Next time I'll have a team you won't believe. See you after your next badge!",
                           LANG_UNIVERSAL, player);
            rival->DespawnOrUnsummon(Milliseconds(4000));
        }
    SendBadges(player);
    SendOwnedList(player, guid);
    if (leveledAny)
        SendLearnOffer(player);
    if (newBadge)
        SummonRival(player);
}
