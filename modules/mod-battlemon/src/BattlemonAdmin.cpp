// The GM panel (addon page ADMIN, /bm admin). Only accounts at SEC_GAMEMASTER or above are answered, and only they
// are told the panel exists (BM\tGM on STATUS). Every request is validated here; the addon is never trusted.
//
//   GET [SPAWN|OPTS|LIVE|LOG]          the state of one section (SPAWN when none is named)
//   SET <knob> <value> | ZONE <min> <max> <types> | PREVIEW                       spawn rules (BattlemonSpawns)
//   OPT <option> <value> | OPTRESET <option>     live override of a whitelisted .conf option, saved in the world DB
//   LOOKUP|HEAL|READY|ENDBATTLE <name>           player tools; <name> may be "." for yourself
//   POINTS <name> <+-n> | ITEM <name> <item> <+-n> | MON <name> <species|#form> <level> <shiny> | LEVEL <name> <n>
//   BADGE <name> <gym 1-8, 0 = all> <1 grant | 0 take> | RIVAL <name> (summon their rival now)
//   WILD <species|#form> <shiny> | ANNOUNCE <text> | PRICE <item> <cost> | RELOAD (administrators)
// Replies are BM\tADMIN\t... lines closed by BM\tADMIN\tEND; errors and confirmations go out as BM\tMSG.

#include "BattlemonMgr.h"
#include "BattlemonBattles.h"
#include "BattlemonFollower.h"
#include "BattlemonOverworld.h"
#include "BattlemonSpawnRules.h"
#include "BattlemonSpawns.h"
#include "BattlemonSql.h"
#include "BattlemonStats.h"
#include "BattlemonTrade.h"
#include "BattlemonTuning.h"

#include "Chat.h"
#include "Config.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "StringFormat.h"
#include "WorldSession.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <shared_mutex>
#include <unordered_set>

namespace
{
enum class Loader
{
    Core,
    Follower,
    Trade,
    Overworld,
    Battles
};

// The options a GM may change live. kind: b bool, u whole number, f decimal. def is the default when the .conf
// leaves the option out. Startup-only options (ports, actor entries, catalog switches) are deliberately absent.
struct Knob
{
    char const* name;
    char kind;
    double lo;
    double hi;
    char const* def;
    Loader loader;
};

Knob const KNOBS[] = {
    { "Battlemon.Announce", 'b', 0, 1, "1", Loader::Core },
    { "Battlemon.StarterLevel", 'u', 1, 100, "1", Loader::Core },
    { "Battlemon.EncounterCooldown", 'u', 0, 86400, "300", Loader::Core },
    { "Battlemon.CatchChance", 'f', 0, 1, "0.5", Loader::Core },
    { "Battlemon.CatchThrows", 'u', 0, 10, "0", Loader::Core },
    { "Battlemon.WildDoubleChance", 'u', 0, 100, "10", Loader::Core },
    { "Battlemon.GreatBallMult", 'f', 1, 10, "1.5", Loader::Core },
    { "Battlemon.UltraBallMult", 'f', 1, 10, "2.0", Loader::Core },
    { "Battlemon.ShinyEvery", 'u', 0, 1000000, "10", Loader::Core },
    { "Battlemon.PokerusOdds", 'u', 0, 1000000, "21845", Loader::Core },
    { "Battlemon.WinPoints", 'u', 0, 100000, "10", Loader::Core },
    { "Battlemon.WinBalls", 'u', 0, 99, "1", Loader::Core },
    { "Battlemon.DailyBalls", 'u', 0, 99, "5", Loader::Core },
    { "Battlemon.BagMaxStack", 'u', 1, 999, "99", Loader::Core },
    { "Battlemon.TutorMoveCost", 'u', 0, 100000, "25", Loader::Core },
    { "Battlemon.HyperTrainLevel", 'u', 1, 100, "50", Loader::Core },
    { "Battlemon.FaintReviveHours", 'u', 0, 168, "1", Loader::Core },
    { "Battlemon.Badges.LevelCap", 'b', 0, 1, "1", Loader::Core },
    { "Battlemon.Badges.Obedience", 'b', 0, 1, "1", Loader::Core },
    { "Battlemon.League.CarryDamage", 'b', 0, 1, "1", Loader::Core },
    { "Battlemon.Trainers.RematchMinutes", 'u', 0, 10080, "60", Loader::Core },
    { "Battlemon.Breeding.Enable", 'b', 0, 1, "1", Loader::Core },
    { "Battlemon.Breeding.EggIntervalSeconds", 'u', 1, 86400, "900", Loader::Core },
    { "Battlemon.Breeding.MaxEggs", 'u', 1, 10, "6", Loader::Core },
    { "Battlemon.Breeding.YardsPerStep", 'f', 0.1, 10, "1.0", Loader::Core },
    { "Battlemon.Breeding.PenMinHours", 'f', 0.01, 48, "1.0", Loader::Core },
    { "Battlemon.Breeding.PenMaxHours", 'f', 0.01, 72, "6.0", Loader::Core },
    { "Battlemon.Breeding.PenMaxEggs", 'u', 1, 10, "3", Loader::Core },
    { "Battlemon.WalkFriendshipYards", 'u', 0, 100000, "128", Loader::Core },
    { "Battlemon.Breeding.HatchTimePercent", 'u', 1, 1000, "100", Loader::Core },
    { "Battlemon.Breeding.HatchLevel", 'u', 1, 100, "1", Loader::Core },
    { "Battlemon.Follower.Enable", 'b', 0, 1, "1", Loader::Follower },
    { "Battlemon.Follower.Scale", 'f', 0.1, 2, "1.0", Loader::Follower },
    { "Battlemon.Follower.MaxScale", 'f', 0, 10, "0", Loader::Follower },
    { "Battlemon.Follower.Distance", 'f', 0.5, 10, "2.0", Loader::Follower },
    { "Battlemon.Follower.Angle", 'f', 0, 360, "135", Loader::Follower },
    { "Battlemon.Follower.Debug", 'b', 0, 1, "0", Loader::Follower },
    { "Battlemon.Trade.Enable", 'b', 0, 1, "1", Loader::Trade },
    { "Battlemon.Trade.Remote", 'b', 0, 1, "1", Loader::Trade },
    { "Battlemon.Trade.Distance", 'f', 1, 500, "40", Loader::Trade },
    { "Battlemon.Trade.Wonder", 'b', 0, 1, "1", Loader::Trade },
    { "Battlemon.Trade.WonderWait", 'u', 0, 600, "10", Loader::Trade },
    { "Battlemon.Trade.WonderSeed", 'u', 0, 5000, "200", Loader::Trade },
    { "BattlemonOverworld.Enable", 'b', 0, 1, "1", Loader::Overworld },
    { "BattlemonOverworld.MorphCritters", 'b', 0, 1, "0", Loader::Overworld },
    { "BattlemonOverworld.RefreshMin", 'u', 30, 86400, "480", Loader::Overworld },
    { "BattlemonOverworld.RefreshMax", 'u', 30, 86400, "900", Loader::Overworld },
    { "BattlemonOverworld.Scale", 'f', 0.1, 5, "1.5", Loader::Overworld },
    { "BattlemonOverworld.ScaleMin", 'f', 0.1, 5, "0.7", Loader::Overworld },
    { "BattlemonOverworld.ScaleMax", 'f', 0.1, 5, "1.75", Loader::Overworld },
    { "BattlemonOverworld.Hover", 'f', 0, 10, "0", Loader::Overworld },
    { "BattlemonBattles.EnableDuels", 'b', 0, 1, "1", Loader::Battles },
    { "BattlemonBattles.EnableBotDuels", 'b', 0, 1, "1", Loader::Battles },
    { "BattlemonBattles.GenerateBotTeams", 'b', 0, 1, "1", Loader::Battles },
    { "BattlemonBattles.AllowClassic", 'b', 0, 1, "1", Loader::Battles },
    { "BattlemonBattles.NativeSpellVisuals", 'b', 0, 1, "1", Loader::Battles },
    { "BattlemonBattles.TeamSize", 'u', 1, 6, "6", Loader::Battles },
    { "BattlemonBattles.TurnSeconds", 'u', 10, 300, "45", Loader::Battles },
    { "BattlemonBattles.InviteSeconds", 'u', 5, 120, "30", Loader::Battles },
    { "BattlemonBattles.BotThinkMilliseconds", 'u', 200, 10000, "1500", Loader::Battles },
    { "BattlemonBattles.MaxDistance", 'f', 5, 100, "25", Loader::Battles },
};

Knob const* FindKnob(std::string const& name)
{
    for (Knob const& k : KNOBS)
        if (name == k.name)
            return &k;
    return nullptr;
}

// The canonical text of a value for `knob`, or false when it is not a number of the right kind inside the range.
bool CanonicalValue(Knob const& knob, std::string const& text, std::string& out)
{
    char* stop = nullptr;
    double const v = std::strtod(text.c_str(), &stop);
    if (text.empty() || *stop != '\0' || !std::isfinite(v) || v < knob.lo || v > knob.hi)
        return false;
    if (knob.kind == 'f')
        out = Acore::StringFormat("{}", static_cast<float>(v));
    else if (v != std::floor(v))
        return false;
    else
        out = std::to_string(static_cast<uint64>(v));
    return true;
}

std::vector<std::string> SplitTabs(std::string const& text)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (true)
    {
        size_t const tab = text.find('\t', start);
        out.push_back(text.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
        if (tab == std::string::npos)
            return out;
        start = tab + 1;
    }
}

bool ParseInt(std::string const& text, int64 lo, int64 hi, int64& out)
{
    char* stop = nullptr;
    long long const v = std::strtoll(text.c_str(), &stop, 10);
    if (text.empty() || *stop != '\0' || v < lo || v > hi)
        return false;
    out = v;
    return true;
}

std::string Upper(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string Lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// Tabs and newlines would split the reply into the wrong fields; the addon message limit is 255 bytes.
std::string Clean(std::string s, size_t max = 120)
{
    std::replace(s.begin(), s.end(), '\t', ' ');
    std::replace(s.begin(), s.end(), '\n', ' ');
    std::replace(s.begin(), s.end(), '\r', ' ');
    return s.size() > max ? s.substr(0, max) : s;
}

std::string WorldQuote(std::string s)
{
    WorldDatabase.EscapeString(s);
    return "'" + s + "'";
}

std::string ZoneName(uint32 zoneId)
{
    AreaTableEntry const* area = sAreaTableStore.LookupEntry(zoneId);
    return area && area->area_name[0] ? area->area_name[0] : std::to_string(zoneId);
}
} // namespace

void BattlemonMgr::SendGmFlag(Player* player)
{
    // A Pocketmon session is not the player at the keyboard, so it never learns the panel exists.
    if ((_currentSession && _currentSession->remote) || !player || !player->GetSession())
        return;
    AccountTypes const sec = player->GetSession()->GetSecurity();
    if (sec >= SEC_GAMEMASTER)
        SendAddon(player, "BM\tGM\t" + std::to_string(uint32(sec)));
}

void BattlemonMgr::ApplyTuning()
{
    LoadConfig();
    sBattlemonFollower->LoadConfig();
    sBattlemonTrade->LoadConfig();
    sBattlemonOverworld->LoadConfig();
    BattlemonBattles::Instance().LoadTunables();
}

void BattlemonMgr::AdminAudit(Player* gm, std::string const& action)
{
    std::string const who = Acore::StringFormat("{} (account {})", gm->GetName(), gm->GetSession()->GetAccountId());
    LOG_INFO("module.battlemon.admin", "{}: {}", who, action);
    WorldDatabase.Execute("INSERT INTO battlemon_admin_log (at, gm, action) VALUES ({}, {}, {})",
                          NowSeconds(), WorldQuote(Clean(gm->GetName(), 32)), WorldQuote(Clean(action, 250)));
}

void BattlemonMgr::AdminSendSpawn(Player* gm, bool preview)
{
    uint32 const zoneId = gm->GetZoneId();
    for (auto const& setting : sBattlemonSpawns->SettingsList())
        SendAddon(gm, "BM\tADMIN\tSET\t" + setting.first + "\t" + setting.second);

    BattlemonSpawns::Zone zone;
    bool const hasZone = sBattlemonSpawns->GetZone(zoneId, zone);
    SendAddon(gm, Acore::StringFormat("BM\tADMIN\tZONE\t{}\t{}\t{}\t{}", zoneId, hasZone ? zone.minLevel : 0u,
                                      hasZone ? zone.maxLevel : 0u, hasZone ? zone.typesText : ""));
    if (!preview)
        return;

    BattlemonSpawns::Settings const settings = sBattlemonSpawns->GetSettings();
    BattlemonOwned const lead = LoadOwnedById(PartyOwnedId(gm->GetGUID().GetCounter(), 1));
    uint32 const scaled = ScaledEnemyLevel(lead.id ? lead.level : 1);
    uint32 const level = hasZone && settings.enable
        ? BattlemonSpawnRules::EnemyLevel(settings.levelMode, scaled, zone.minLevel, zone.maxLevel,
                                          (zone.minLevel + zone.maxLevel) / 2)
        : scaled;
    std::string line = Acore::StringFormat("BM\tADMIN\tODDS\t{}", level);
    auto const odds = sBattlemonSpawns->Odds(zoneId, level);
    for (size_t i = 0; i < odds.size() && i < 12; ++i)
        line += Acore::StringFormat("\t{}~{:.1f}", odds[i].first, odds[i].second * 100.0f);
    SendAddon(gm, line);
}

void BattlemonMgr::AdminSendOption(Player* gm, char const* name)
{
    Knob const* knob = FindKnob(name);
    if (!knob)
        return;
    std::string const conf = sConfigMgr->GetOption<std::string>(knob->name, knob->def, false);
    std::string live;
    bool const overridden = BattlemonTuning::Lookup(knob->name, live);
    SendAddon(gm, Acore::StringFormat("BM\tADMIN\tOPT\t{}\t{}\t{}\t{}\t{}\t{}\t{}", knob->name,
                                      overridden ? live : conf,
                                      conf, std::string(1, knob->kind), knob->lo, knob->hi, overridden ? 1 : 0));
}

void BattlemonMgr::AdminSendLive(Player* gm)
{
    std::unordered_set<ObjectGuid> fighting;
    size_t encounters = 0;
    {
        std::lock_guard<std::mutex> g(_lock);
        for (auto const& entry : _encounters)
            if (entry.second.active)
                fighting.insert(entry.first);
        encounters = fighting.size();
    }
    uint32 online = 0;
    uint32 bots = 0;
    std::vector<std::string> rows;
    {
        std::shared_lock<std::shared_mutex> lock(*HashMapHolder<Player>::GetLock());
        for (auto const& [guid, p] : ObjectAccessor::GetPlayers())
        {
            if (!p || !p->GetSession() || !p->IsInWorld())
                continue;
            if (p->GetSession()->IsBot())
            {
                ++bots;
                continue;
            }
            ++online;
            if (rows.size() < 20)
                rows.push_back(Acore::StringFormat("BM\tADMIN\tWHO\t{}\t{}\t{}\t{}", p->GetName(), p->GetLevel(),
                                                   Clean(ZoneName(p->GetZoneId()), 40), fighting.count(guid) ? 1 : 0));
        }
    }
    SendAddon(gm, Acore::StringFormat("BM\tADMIN\tLIVE\t{}\t{}\t{}\t{}\t{}", online, bots, encounters,
                                      _species.size(), _forms.size()));
    for (std::string const& row : rows)
        SendAddon(gm, row);
}

void BattlemonMgr::AdminSendLog(Player* gm)
{
    if (QueryResult result = WorldDatabase.Query(
            "SELECT at, gm, action FROM battlemon_admin_log ORDER BY id DESC LIMIT 15"))
    {
        do
        {
            Field* f = result->Fetch();
            SendAddon(gm, Acore::StringFormat("BM\tADMIN\tLOG\t{}\t{}\t{}", f[0].Get<uint32>(),
                                              Clean(f[1].Get<std::string>(), 32), Clean(f[2].Get<std::string>(), 180)));
        } while (result->NextRow());
    }
}

void BattlemonMgr::AdminSendPlayer(Player* gm, Player* target)
{
    uint32 const guid = target->GetGUID().GetCounter();
    BattlemonAccount const acc = EnsureAccount(guid);
    uint32 owned = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT COUNT(*) FROM battlemon_owned WHERE guid = {}", guid))
        owned = static_cast<uint32>(result->Fetch()[0].Get<uint64>());
    BattlemonOwned const lead = LoadOwnedById(PartyOwnedId(guid, 1));
    BattlemonForm const* form = lead.id ? GetBattlemonForm(lead.formId) : nullptr;
    std::string const leadText = form ? Acore::StringFormat("{} Lv.{}", form->name, lead.level) : "none";
    bool fighting = false;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(target->GetGUID());
        fighting = it != _encounters.end() && it->second.active;
    }
    SendAddon(gm, Acore::StringFormat("BM\tADMIN\tPLAYER\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}",
                                      target->GetName(),
                                      target->GetLevel(), uint32(target->GetSession()->GetSecurity()), acc.points,
                                      BagCount(guid, "POKEBALL"), owned, Clean(leadText, 60), fighting ? 1 : 0,
                                      SecondsUntilReady(acc), Clean(ZoneName(target->GetZoneId()), 40),
                                      uint32(BadgeMask(guid)), LevelCap(target)));
}

BattlemonForm const* BattlemonMgr::AdminResolveForm(std::string const& text) const
{
    if (text.empty())
        return nullptr;
    int64 n = 0;
    if (text[0] == '#')
        return ParseInt(text.substr(1), 1, 1000000, n) ? GetBattlemonForm(static_cast<uint32>(n)) : nullptr;
    uint32 speciesId = 0;
    if (ParseInt(text, 1, 100000, n))
        speciesId = static_cast<uint32>(n);
    else
    {
        std::string const wanted = Lower(text);
        for (auto const& entry : _species)
            if (Lower(entry.second.name) == wanted)
                speciesId = entry.first;
    }
    // The species' plain form when it has one, else any of its forms.
    BattlemonForm const* fallback = nullptr;
    for (auto const& entry : _forms)
    {
        if (entry.second.speciesId != speciesId)
            continue;
        if (entry.second.variant.empty())
            return &entry.second;
        if (!fallback)
            fallback = &entry.second;
    }
    return fallback;
}

uint32 BattlemonMgr::AdminGiveMon(uint32 guid, BattlemonForm const& form, uint32 level, bool shiny)
{
    BattlemonSpecies const* s = GetSpecies(form.speciesId);
    BattlemonOwned row;
    row.guid = guid;
    row.formId = form.id;
    row.speciesId = form.speciesId;
    row.sprite = form.sprite;
    row.shiny = shiny;
    row.level = level;
    row.exp = ExpAtLevel(s ? s->growthRate : "", level);
    row.gender = RollGender(s ? s->genderRatio : "Female50Percent");
    std::vector<std::string> const moves = PickMoves(row.speciesId, row.level, row.formId);
    for (size_t i = 0; i < 4 && i < moves.size(); ++i)
        row.move[i] = moves[i];
    row.ind = RollIndividual(s);
    row.ind.otGuid = guid;
    row.metHow = BattlemonBall::MET_GM;
    row.hp = MaxHpFor(row);
    uint32 id = InsertOwned(row);
    if (!id && shiny)
    {
        // Some forms have no shiny model; give the normal one rather than nothing.
        row.shiny = false;
        id = InsertOwned(row);
    }
    if (!id)
        return 0;
    for (uint8 slot = 1; guid && slot <= 6; ++slot) // guid 0 (the Wonder Trade reserve) has no party
    {
        if (!PartyOwnedId(guid, slot))
        {
            CharacterDatabase.DirectExecute("REPLACE INTO battlemon_party (guid, slot, owned_id) VALUES ({}, {}, {})",
                                            guid, slot, id);
            break;
        }
    }
    return id;
}

void BattlemonMgr::HandleAdmin(Player* player, std::string const& arg)
{
    if (!player || !player->GetSession())
        return;
    if (_currentSession && _currentSession->remote)
    {
        SendAddon(player, "BM\tMSG\tThe GM panel only works from the game client.");
        return;
    }
    AccountTypes const sec = player->GetSession()->GetSecurity();
    if (sec < SEC_GAMEMASTER)
    {
        // Nothing comes back: for a player the panel does not exist.
        LOG_WARN("module.battlemon.admin", "{} (account {}) sent an admin request without GM rights",
                 player->GetName(), player->GetSession()->GetAccountId());
        return;
    }

    std::vector<std::string> const parts = SplitTabs(arg);
    std::string const verb = parts.empty() || parts[0].empty() ? "GET" : Upper(parts[0]);
    auto part = [&parts](size_t i) -> std::string { return i < parts.size() ? parts[i] : ""; };
    std::string error;
    std::string done;

    // Sections of the panel. GET and the spawn verbs answer with the spawn page, as the old panel expects.
    if (verb == "GET")
    {
        std::string const section = Upper(part(1));
        if (section == "OPTS")
            for (Knob const& k : KNOBS)
                AdminSendOption(player, k.name);
        else if (section == "LIVE")
            AdminSendLive(player);
        else if (section == "LOG")
            AdminSendLog(player);
        else
            AdminSendSpawn(player, false);
        SendAddon(player, "BM\tADMIN\tEND");
        return;
    }
    if (verb == "SET" || verb == "ZONE" || verb == "PREVIEW")
    {
        if (verb == "SET" && parts.size() >= 3)
        {
            if (sBattlemonSpawns->SetSetting(parts[1], parts[2], error))
                AdminAudit(player, "spawn " + parts[1] + " = " + parts[2]);
        }
        else if (verb == "ZONE" && parts.size() >= 4)
        {
            uint32 const zoneId = player->GetZoneId();
            uint32 const lo = static_cast<uint32>(std::strtoul(parts[1].c_str(), nullptr, 10));
            uint32 const hi = static_cast<uint32>(std::strtoul(parts[2].c_str(), nullptr, 10));
            if (sBattlemonSpawns->SetZone(zoneId, lo, hi, parts[3], error))
                AdminAudit(player, Acore::StringFormat("zone {} levels {}-{} types {}", zoneId, lo, hi, parts[3]));
        }
        else if (verb != "PREVIEW")
            error = "Missing values.";
        if (!error.empty())
            SendAddon(player, "BM\tMSG\t" + error);
        AdminSendSpawn(player, verb == "PREVIEW");
        SendAddon(player, "BM\tADMIN\tEND");
        return;
    }

    if (verb == "OPT" || verb == "OPTRESET")
    {
        Knob const* knob = FindKnob(part(1));
        std::string value;
        if (!knob)
            error = "That option cannot be changed live.";
        else if (verb == "OPT" && !CanonicalValue(*knob, part(2), value))
        {
            char const* what = knob->kind == 'f' ? "a number" : (knob->kind == 'b' ? "0 or 1" : "a whole number");
            error = Acore::StringFormat("{} takes {} from {} to {}.", knob->name, what, knob->lo, knob->hi);
        }
        else
        {
            if (verb == "OPT")
                BattlemonTuning::Set(knob->name, value);
            else
                BattlemonTuning::Clear(knob->name);
            switch (knob->loader)
            {
                case Loader::Core:
                    LoadConfig();
                    break;
                case Loader::Follower:
                    sBattlemonFollower->LoadConfig();
                    break;
                case Loader::Trade:
                    sBattlemonTrade->LoadConfig();
                    break;
                case Loader::Overworld:
                    sBattlemonOverworld->LoadConfig();
                    break;
                case Loader::Battles:
                    BattlemonBattles::Instance().LoadTunables();
                    break;
            }
            done = verb == "OPT" ? Acore::StringFormat("{} = {} (live)", knob->name, value)
                                 : Acore::StringFormat("{} back to the .conf value", knob->name);
            AdminAudit(player, done);
        }
        if (knob)
            AdminSendOption(player, knob->name);
    }
    else if (verb == "LOOKUP" || verb == "HEAL" || verb == "READY" || verb == "ENDBATTLE" || verb == "POINTS"
             || verb == "ITEM" || verb == "MON" || verb == "LEVEL" || verb == "BADGE" || verb == "RIVAL")
    {
        std::string name = part(1);
        Player* target = nullptr;
        if (name.empty() || name == ".")
            target = player;
        else if (normalizePlayerName(name))
            target = ObjectAccessor::FindPlayerByName(name);
        if (!target || !target->GetSession())
            error = "No player of that name is online.";
        else
            AdminPlayerTool(player, target, verb, parts, error, done);
        if (target && target->GetSession())
            AdminSendPlayer(player, target);
    }
    else if (verb == "WILD" || verb == "ANNOUNCE" || verb == "PRICE" || verb == "RELOAD")
        AdminWorldTool(player, verb, parts, error, done);
    else
        error = "Unknown admin request.";

    if (!error.empty())
        SendAddon(player, "BM\tMSG\t|cffff6060" + error + "|r");
    else if (!done.empty())
        SendAddon(player, "BM\tMSG\t|cff8cd980" + done + "|r");
    SendAddon(player, "BM\tADMIN\tEND");
}

void BattlemonMgr::AdminPlayerTool(Player* gm, Player* target, std::string const& verb,
                                   std::vector<std::string> const& parts, std::string& error, std::string& done)
{
    auto part = [&parts](size_t i) -> std::string { return i < parts.size() ? parts[i] : ""; };
    uint32 const guid = target->GetGUID().GetCounter();
    std::string const who = target->GetName();
    bool fighting = false;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(target->GetGUID());
        fighting = it != _encounters.end() && it->second.active;
    }
    int64 n = 0;

    if (verb == "LOOKUP")
        return;
    if (verb == "ENDBATTLE")
    {
        if (!fighting)
        {
            error = who + " is not in a wild battle.";
            return;
        }
        ClearEncounter(target->GetGUID());
        DeliverAddon(target, "BM\tMSG\tA Game Master ended your battle.");
        DeliverAddon(target, "BM\tEND\tRUN");
        done = "Ended " + who + "'s battle.";
    }
    else if (verb == "READY")
    {
        CharacterDatabase.DirectExecute("UPDATE battlemon_account SET next_encounter_at = 0 WHERE guid = {}", guid);
        SendReady(target, EnsureAccount(guid));
        done = who + " can fight again now.";
    }
    else if (verb == "POINTS")
    {
        if (!ParseInt(part(2), -10000000, 10000000, n) || n == 0)
        {
            error = "Points takes a whole number such as 500 or -50.";
            return;
        }
        BattlemonAccount acc = EnsureAccount(guid);
        acc.points = static_cast<uint32>(std::clamp<int64>(int64(acc.points) + n, 0, 100000000));
        SaveAccount(acc);
        DeliverAddon(target, "BM\tPOINTS\t" + std::to_string(acc.points));
        done = Acore::StringFormat("{} now has {} points.", who, acc.points);
    }
    else if (verb == "ITEM")
    {
        std::string const item = Upper(part(2));
        if (!GetItem(item) && item != "BOTTLECAP" && item != "GOLDBOTTLECAP")
        {
            error = "No item " + item + " in the catalog.";
            return;
        }
        if (!ParseInt(part(3), -999, 999, n) || n == 0)
        {
            error = "Quantity is a whole number from -999 to 999.";
            return;
        }
        if (n > 0)
            BagAdd(guid, item, static_cast<uint32>(n));
        else if (!BagTake(guid, item, static_cast<uint32>(-n)))
        {
            error = Acore::StringFormat("{} has only {} {}.", who, BagCount(guid, item), item);
            return;
        }
        SendBag(target, guid);
        done = Acore::StringFormat("{} {} x{} ({} now holds {}).", n > 0 ? "Gave" : "Took", item, n > 0 ? n : -n, who,
                                   BagCount(guid, item));
    }
    else if (verb == "MON")
    {
        BattlemonForm const* form = AdminResolveForm(part(2));
        int64 level = 0;
        if (!form)
        {
            error = "No Pokemon matches " + part(2) + " (use a name, a Dex number or #formId).";
            return;
        }
        if (!ParseInt(part(3).empty() ? "5" : part(3), 1, 100, level))
        {
            error = "Level is from 1 to 100.";
            return;
        }
        uint32 const id = AdminGiveMon(guid, *form, static_cast<uint32>(level), part(4) == "1");
        if (!id)
        {
            error = "That form has no model in this client build.";
            return;
        }
        SendOwnedList(target, guid); // not SyncCollection: that reads the GM's session
        DeliverAddon(target, "BM\tMSG\tA Game Master gave you " + form->name + "!");
        done = Acore::StringFormat("Gave {} a level {} {} (#{}).", who, level, form->name, id);
    }
    else if (verb == "RIVAL")
    {
        // Calls the trainer's rival over now (it normally comes after each new badge), for testing its team.
        SummonRival(target);
        done = "Sent " + who + "'s rival to find them.";
    }
    else if (verb == "BADGE")
    {
        // BADGE <name> <gym 1-8> <1 grant | 0 take>; gym 0 takes every badge.
        int64 gym = 0;
        if (!ParseInt(part(2), 0, 8, gym))
        {
            error = "Badge is a gym number from 1 to 8 (0 takes them all).";
            return;
        }
        uint8 const g = static_cast<uint8>(gym);
        bool const grant = g != 0 && part(3) != "0";
        SetBadge(guid, g, grant);
        SendBadges(target);
        if (g == 0)
            done = "Took every badge from " + who + ".";
        else
            done = Acore::StringFormat("{} the {} {} {}.", grant ? "Gave" : "Took", BadgeName(g), grant ? "to" : "from",
                                       who);
    }
    else if (verb == "HEAL" || verb == "LEVEL")
    {
        if (fighting)
        {
            error = who + " is in a battle; end it first.";
            return;
        }
        if (verb == "LEVEL" && !ParseInt(part(2), 1, 100, n))
        {
            error = "Level is from 1 to 100.";
            return;
        }
        uint32 count = 0;
        if (verb == "HEAL")
        {
            for (BattlemonOwned const& row : LoadOwned(guid))
            {
                CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET hp = {}, fainted_at = 0 WHERE id = {}",
                                                MaxHpFor(row), row.id);
                ++count;
            }
            done = Acore::StringFormat("Healed all {} of {}'s Pokemon.", count, who);
        }
        else
        {
            for (uint8 slot = 1; slot <= 6; ++slot)
            {
                BattlemonOwned row = LoadOwnedById(PartyOwnedId(guid, slot));
                if (!row.id)
                    continue;
                BattlemonSpecies const* s = GetSpecies(row.speciesId);
                row.level = static_cast<uint32>(n);
                CharacterDatabase.DirectExecute(
                    "UPDATE battlemon_owned SET level = {}, exp = {}, hp = {}, fainted_at = 0 WHERE id = {}", row.level,
                    ExpAtLevel(s ? s->growthRate : "", row.level), MaxHpFor(row), row.id);
                ++count;
            }
            done = Acore::StringFormat("Set {} of {}'s party to level {} (moves unchanged).", count, who, n);
        }
        SendOwnedList(target, guid); // not SyncCollection: that reads the GM's session
    }
    if (!done.empty())
        AdminAudit(gm, done);
}

void BattlemonMgr::AdminWorldTool(Player* gm, std::string const& verb, std::vector<std::string> const& parts,
                                  std::string& error, std::string& done)
{
    auto part = [&parts](size_t i) -> std::string { return i < parts.size() ? parts[i] : ""; };
    int64 n = 0;
    if (verb == "WILD")
    {
        BattlemonForm const* form = AdminResolveForm(part(1));
        if (!form)
        {
            error = "No Pokemon matches " + part(1) + ".";
            return;
        }
        // A test encounter for the GM: no cooldown, checked and refused by StartWild if a battle is running.
        StartWild(gm, form->id, part(2) == "1", true);
        done = "Test encounter: " + form->name + ".";
    }
    else if (verb == "ANNOUNCE")
    {
        std::string const text = Clean(part(1), 200);
        if (text.empty())
        {
            error = "Type the announcement first.";
            return;
        }
        ChatHandler(gm->GetSession()).SendWorldText("|cffe8c46b[Battlemon]|r " + text);
        done = "Announced: " + text;
    }
    else if (verb == "PRICE")
    {
        std::string const item = Upper(part(1));
        if (!GetItem(item))
        {
            error = "No item " + item + " in the catalog.";
            return;
        }
        if (!ParseInt(part(2), 0, 1000000, n))
        {
            error = "Cost is a whole number of points; 0 takes it off the shelf.";
            return;
        }
        auto it = std::find_if(_shop.begin(), _shop.end(),
                               [&item](BattlemonShopEntry const& e) { return e.itemInternal == item; });
        if (n == 0)
        {
            if (it != _shop.end())
                _shop.erase(it);
            WorldDatabase.Execute("DELETE FROM battlemon_shop WHERE item_internal_name = {}", WorldQuote(item));
            done = item + " is no longer sold.";
        }
        else
        {
            if (it != _shop.end())
                it->cost = static_cast<uint32>(n);
            else
            {
                BattlemonShopEntry entry;
                entry.itemInternal = item;
                entry.cost = static_cast<uint32>(n);
                entry.sortOrder = 9999;
                _shop.push_back(entry);
            }
            WorldDatabase.Execute("INSERT INTO battlemon_shop (item_internal_name, cost, sort_order) "
                                  "VALUES ({}, {}, 9999) "
                                  "ON DUPLICATE KEY UPDATE cost = VALUES(cost)", WorldQuote(item), n);
            done = Acore::StringFormat("{} now costs {} points.", item, n);
        }
        SendShop(gm);
    }
    else if (verb == "RELOAD")
    {
        if (gm->GetSession()->GetSecurity() < SEC_ADMINISTRATOR)
        {
            error = "Reloading the catalog needs an administrator account.";
            return;
        }
        ApplyTuning();
        LoadCatalog();
        done = "Battlemon config and world catalog reloaded.";
    }
    if (!done.empty())
        AdminAudit(gm, done);
}
