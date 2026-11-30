#include "BattlemonBattles.h"
#include "BattlemonBattle.h"
#include "BattlemonDoublesRules.h"
#include "BattlemonMgr.h"
#include "BattlemonRaid.h"
#include "BattlemonRaidRules.h"

#include "Chat.h"
#include "Creature.h"
#include "Group.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "Random.h"
#include "StringFormat.h"
#include "WorldSession.h"

#include <algorithm>
#include <iterator>
#include <limits>

// Legendary raids, the battle: up to four trainers, one Pokemon each, against one boss. The move engine is the double
// battles' (BmDoublesRunMove); each action re-binds the field's four slots so the engine sees one trainer's Pokemon
// (and its partner, for moves aimed at an ally) against the boss. Side 0's field state is shared by all four seats.
// Each player sees a singles duel (P = own Pokemon, E = the boss) plus RAID and RALLY lines.

namespace Rules = BattlemonDoublesRules;
namespace RaidRules = BattlemonRaidRules;

namespace
{
constexpr float JoinYards = 40.0f;   // from the boss to click it, and for a group member to come along
constexpr float StayYards = 100.0f;  // a trainer further than this from the boss leaves the raid

char const* const PartnerNames[] = { "Ace Trainer Rowan", "Ranger Mira", "Veteran Tobin", "Ace Trainer Lysa",
                                     "Ranger Corwin", "Veteran Ilse", "Ace Trainer Bram", "Ranger Nessa" };

bool Standing(BattlemonBattler const& b)
{
    return b.hp > 0 && !b.fainted;
}

// The same fallback attack the other battles use when nothing has PP left.
BattlemonSlot StruggleSlot(BattlemonMoveDef& fallback)
{
    BattlemonSlot struggle;
    struggle.def = sBattlemonMgr->GetMove("STRUGGLE");
    if (!struggle.def)
    {
        fallback.internalName = "STRUGGLE";
        fallback.name = "Struggle";
        fallback.type = "NORMAL";
        fallback.category = "Physical";
        fallback.power = 50;
        fallback.accuracy = 100;
        fallback.target = "NearOther";
        fallback.functionCode = "RecoilQuarterOfDamageDealt";
        struggle.def = &fallback;
    }
    struggle.pp = struggle.maxPp = 1;
    return struggle;
}

int FirstUsableMove(BattlemonBattler const& b)
{
    for (uint8 i = 0; i < b.moves.size(); ++i)
        if (b.moves[i].def && b.moves[i].pp > 0 && BmMoveAllowed(b, b.moves[i]))
            return i;
    return -1;
}
} // namespace

BattlemonBattler* BattlemonBattles::RaidMon(Raid& raid, uint8 seat)
{
    RaidSeat& s = raid.seats[seat];
    return s.used && !s.team.empty() ? &s.team[0] : nullptr;
}

// Every seat that can act this round has chosen.
bool BattlemonBattles::RaidAllChosen(Raid const& raid)
{
    return std::all_of(raid.seats.begin(), raid.seats.end(), [](RaidSeat const& s)
    {
        return !s.used || s.down || s.team.empty() || !Standing(s.team[0]) || s.action.kind != ActionKind::None;
    });
}

void BattlemonBattles::RaidBind(Raid& raid, int8 a, int8 b)
{
    raid.field.actives[0] = a >= 0 ? RaidMon(raid, static_cast<uint8>(a)) : nullptr;
    raid.field.actives[1] = b >= 0 ? RaidMon(raid, static_cast<uint8>(b)) : nullptr;
    raid.field.actives[2] = raid.boss.empty() ? nullptr : &raid.boss[0];
    raid.field.actives[3] = nullptr;
    raid.slotSeat = {{a, b, 4, -1}};
}

// The scene all four share belongs to one of them; when they leave it passes to another.
Player* BattlemonBattles::RaidSceneOwner(Raid& raid)
{
    if (Player* owner = ObjectAccessor::FindPlayer(raid.sceneOwner))
        return owner;
    raid.sceneOwner = ObjectGuid::Empty;
    for (RaidSeat const& seat : raid.seats)
        if (Player* player = ObjectAccessor::FindPlayer(seat.player))
        {
            raid.sceneOwner = seat.player;
            return player;
        }
    return nullptr;
}

// After a raider's move: the damage counts for its share, and while the shield is up a damaging hit breaks points
// off it (two if super effective); the last point shatters it, costing the boss HP and its other actions this round.
void BattlemonBattles::RaidAfterHit(Raid& raid, BmCtx& ctx, int8 seat, int32 damage, BattlemonMoveDef const* move)
{
    BattlemonBattles::RaidSeat& raider = raid.seats[seat];
    raider.damage += std::max(0, damage);
    BattlemonBattler& boss = raid.boss[0];
    if (!raid.shield || damage <= 0 || !move || move->power <= 0 || !Standing(boss))
        return;
    float const effect = sBattlemonMgr->TypeChartMul(move->type, BmType1(boss))
        * (BmType2(boss).empty() ? 1.0f : sBattlemonMgr->TypeChartMul(move->type, BmType2(boss)));
    uint32 const broken = std::min(raid.shield, RaidRules::ShieldHit(effect));
    raid.shield -= broken;
    if (raid.shield)
    {
        BroadcastRaid(raid, Acore::StringFormat("LOG\tThe shield cracked! ({} of {} left)", raid.shield,
                                                raid.shieldMax));
        return;
    }
    raid.field.raidShieldMul = 1.0f;
    raid.stunned = true;
    int32 const burst = boss.maxHp * static_cast<int32>(sBattlemonRaids->GetSettings().shieldBreakPercent) / 100;
    BroadcastRaid(raid, "LOG\t" + raider.trainer + "'s " + raider.team[0].name + " shattered the shield! "
        + boss.name + " is stunned!");
    if (burst > 0)
    {
        int32 const before = boss.hp;
        int32 const cap = raid.field.raidHitCap;
        raid.field.raidHitCap = 0; // the shatter is not one hit
        BmApplyDamage(ctx, boss, burst, nullptr, nullptr);
        raid.field.raidHitCap = cap;
        raider.damage += std::max(0, before - boss.hp);
    }
}

void BattlemonBattles::BroadcastRaid(Raid const& raid, std::string const& payload)
{
    for (RaidSeat const& seat : raid.seats)
        if (!seat.player.IsEmpty())
            Send(ObjectAccessor::FindPlayer(seat.player), payload);
}

// Map threads (a click on the legendary): queued for the world thread, like a trainer challenge.
void BattlemonBattles::JoinRaid(Player* player, Creature* boss)
{
    if (!player || !boss)
        return;
    std::lock_guard<std::mutex> guard(_queueMutex);
    if (_inputs.size() < 4096)
    {
        Input input;
        input.player = player->GetGUID();
        input.trainer = boss->GetGUID();
        input.raid = true;
        _inputs.push_back(input);
    }
}

void BattlemonBattles::JoinRaidNow(Player* player, Creature* bossCreature)
{
    BattlemonRaids::Boss const boss = sBattlemonRaids->Current();
    BattlemonRaids::Settings const& settings = sBattlemonRaids->GetSettings();
    if (!player || !bossCreature || !boss.id)
        return;
    if (_raidByPlayer.count(player->GetGUID()))
    {
        Send(player, "NOTICE\tYou are already in this raid.");
        return;
    }
    // Who comes along: the clicker, and the group members near the boss.
    std::vector<Player*> joining = { player };
    if (Group* group = player->GetGroup())
        for (GroupReference* ref = group->GetFirstMember(); ref; ref = ref->next())
            if (Player* member = ref->GetSource(); member && member != player && member->IsInMap(player)
                && member->IsWithinDistInMap(bossCreature, JoinYards))
                joining.push_back(member);

    auto check = [&](Player* who, std::string& why) -> std::vector<BattlemonBattler>
    {
        std::vector<BattlemonBattler> team;
        if (!_enabled || !sBattlemonMgr->ShouldHandle(who) || !Eligible(who) || IsReserved(who->GetGUID())
            || IsPlaybackBusy(who->GetGUID()) || sBattlemonMgr->HasActiveEncounter(who)
            || sBattlemonMgr->HasRemoteSession(who) || _raidByPlayer.count(who->GetGUID()))
            why = "is busy or in combat.";
        else if (!who->IsWithinDistInMap(bossCreature, JoinYards))
            why = "is too far from the legendary.";
        else if (sBattlemonRaids->HasWon(boss.id, who->GetGUID().GetCounter()))
            why = "has already beaten this legendary.";
        else
        {
            team = sBattlemonMgr->BuildDuelParty(who, _teamSize);
            // The first party member at the level floor goes first; the lobby lets them pick another.
            auto const able = std::find_if(team.begin(), team.end(),
                                           [&](BattlemonBattler const& b) { return b.level >= settings.minLevel; });
            if (team.empty())
                why = "has no Pokemon ready to fight.";
            else if (able == team.end())
            {
                why = Acore::StringFormat("needs a Pokemon of at least level {} in the party.", settings.minLevel);
                team.clear();
            }
            else
                std::iter_swap(team.begin(), able);
        }
        return team;
    };

    // An open lobby at this boss, else a new one.
    Raid* raid = nullptr;
    for (auto& pair : _raids)
        if (!pair.second.started && pair.second.bossId == boss.id && pair.second.mapId == player->GetMapId()
            && std::any_of(pair.second.seats.begin(), pair.second.seats.end(),
                           [](RaidSeat const& s) { return !s.used; }))
        {
            raid = &pair.second;
            break;
        }
    if (!raid)
    {
        Raid fresh;
        fresh.id = _nextId++;
        fresh.bossId = boss.id;
        fresh.formId = boss.formId;
        fresh.shiny = boss.shiny;
        fresh.mapId = player->GetMapId();
        fresh.origin = bossCreature->GetPosition();
        fresh.lobbyUntil = Now() + settings.lobbySeconds * 1000;
        uint64 const freshId = fresh.id;
        raid = &_raids.emplace(freshId, std::move(fresh)).first->second;
    }
    for (Player* who : joining)
    {
        std::string why;
        std::vector<BattlemonBattler> team = check(who, why);
        auto seat = std::find_if(raid->seats.begin(), raid->seats.end(), [](RaidSeat const& s) { return !s.used; });
        if (team.empty() || seat == raid->seats.end())
        {
            Send(player, "NOTICE\t" + who->GetName() + " " + (team.empty() ? why : "found the raid full."));
            continue;
        }
        seat->used = true;
        seat->player = who->GetGUID();
        seat->trainer = who->GetName();
        seat->team = std::move(team);
        _raidByPlayer[who->GetGUID()] = raid->id;
        std::lock_guard<std::mutex> guard(_queueMutex);
        _reserved.insert(who->GetGUID());
    }
    uint64 const raidId = raid->id;
    uint32 humans = 0;
    for (RaidSeat const& seat : raid->seats)
        humans += seat.player.IsEmpty() ? 0 : 1;
    if (!humans)
    {
        _raids.erase(raidId);
        return;
    }
    if (!settings.lobbySeconds)
    {
        BeginRaid(*raid);
        return;
    }
    SendRaidLobby(*raid);
}

// Each player sees the lobby (who is in, how long is left) and their own party to pick from.
void BattlemonBattles::SendRaidLobby(Raid& raid)
{
    BattlemonRaids::Settings const& settings = sBattlemonRaids->GetSettings();
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(raid.formId);
    uint64 const left = raid.lobbyUntil > Now() ? (raid.lobbyUntil - Now() + 999) / 1000 : 0;
    uint32 humans = 0;
    uint32 ready = 0;
    for (RaidSeat const& seat : raid.seats)
        if (!seat.player.IsEmpty())
            ++humans, ready += seat.ready ? 1 : 0;
    // The boss's types, for each party member's matchup: its best damaging move against them (x100; 0 = none).
    BattlemonSpecies const* bossSpecies = form ? sBattlemonMgr->FormSpecies(form->id,
        sBattlemonMgr->GetSpecies(form->speciesId)) : nullptr;
    auto matchup = [&](BattlemonBattler const& b)
    {
        float best = 0.0f;
        for (BattlemonSlot const& slot : b.moves)
            if (bossSpecies && slot.def && slot.def->power > 0 && slot.def->category != "Status")
                best = std::max(best, sBattlemonMgr->TypeChartMul(slot.def->type, bossSpecies->type1)
                    * (bossSpecies->type2.empty() ? 1.0f
                                                  : sBattlemonMgr->TypeChartMul(slot.def->type, bossSpecies->type2)));
        return static_cast<uint32>(best * 100.0f + 0.5f);
    };
    uint32 const bossLevel = sBattlemonRaids->Current().level;
    for (RaidSeat const& seat : raid.seats)
    {
        Player* player = ObjectAccessor::FindPlayer(seat.player);
        if (!player)
            continue;
        // RAIDLOBBY <boss> <seconds left> <trainers> <ready> <min level> <you are ready 0/1> <form> <level> <shiny>
        Send(player, Acore::StringFormat("RAIDLOBBY\t{}{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}",
            raid.shiny ? "Shiny " : "", form ? form->name : "Legendary", left, humans, ready, settings.minLevel,
            seat.ready ? 1 : 0, raid.formId, bossLevel, raid.shiny ? 1 : 0));
        // RAIDSEAT <seat> <trainer> <pokemon> <level> <ready> <you> <form> <shiny>; an open place is "-"
        for (uint8 i = 0; i < raid.seats.size(); ++i)
        {
            RaidSeat const& other = raid.seats[i];
            if (other.player.IsEmpty() || other.team.empty())
            {
                Send(player, Acore::StringFormat("RAIDSEAT\t{}\t-", i + 1));
                continue;
            }
            BattlemonBattler const& b = other.team[0];
            Send(player, Acore::StringFormat("RAIDSEAT\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", i + 1, other.trainer,
                b.name, b.level, other.ready ? 1 : 0, &other == &seat ? 1 : 0, b.formId, b.shiny ? 1 : 0));
        }
        Send(player, "RAIDTEAMCLEAR");
        // RAIDTEAM <slot> <name> <level> <hp> <maxhp> <chosen> <allowed> <form> <shiny> <best effectiveness x100>
        for (uint8 i = 0; i < seat.team.size(); ++i)
        {
            BattlemonBattler const& b = seat.team[i];
            Send(player, Acore::StringFormat("RAIDTEAM\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", i + 1, b.name,
                b.level, b.hp, b.maxHp, i == 0 ? 1 : 0, b.level >= settings.minLevel ? 1 : 0, b.formId,
                b.shiny ? 1 : 0, matchup(b)));
        }
    }
}

void BattlemonBattles::RaidPick(Player* player, uint32 slot)
{
    auto const it = _raidByPlayer.find(player->GetGUID());
    if (it == _raidByPlayer.end() || _raids.at(it->second).started)
        return;
    Raid& raid = _raids.at(it->second);
    for (RaidSeat& seat : raid.seats)
    {
        if (seat.player != player->GetGUID())
            continue;
        if (slot < 1 || slot > seat.team.size() || seat.team[slot - 1].level < sBattlemonRaids->GetSettings().minLevel)
        {
            Send(player, "ERROR\tThat Pokemon can't join the raid.");
            return;
        }
        std::swap(seat.team[0], seat.team[slot - 1]);
        seat.ready = false; // a new pick: confirm again
    }
    SendRaidLobby(raid);
}

// Everyone ready starts the raid at once; otherwise it starts when the lobby time runs out.
void BattlemonBattles::RaidReady(Player* player)
{
    auto const it = _raidByPlayer.find(player->GetGUID());
    if (it == _raidByPlayer.end() || _raids.at(it->second).started)
        return;
    Raid& raid = _raids.at(it->second);
    bool all = true;
    for (RaidSeat& seat : raid.seats)
    {
        if (seat.player == player->GetGUID())
            seat.ready = true;
        if (!seat.player.IsEmpty() && !seat.ready)
            all = false;
    }
    if (all)
        BeginRaid(raid);
    else
        SendRaidLobby(raid);
}

void BattlemonBattles::BeginRaid(Raid& raid)
{
    BattlemonRaids::Settings const& settings = sBattlemonRaids->GetSettings();
    BattlemonRaids::Boss const boss = sBattlemonRaids->Current();
    if (boss.id != raid.bossId)
    {
        FinishRaid(raid.id, false, "The legendary has gone.");
        return;
    }
    uint32 const partnerLevel = settings.level > 5 ? settings.level - 5 : 1;
    uint32 name = urand(0, static_cast<uint32>(std::size(PartnerNames) - 1));
    for (RaidSeat& seat : raid.seats)
    {
        if (seat.used)
            continue;
        seat.team = sBattlemonMgr->BuildGeneratedTeam(partnerLevel, partnerLevel, 1);
        if (seat.team.empty())
            continue;
        seat.used = true;
        seat.trainer = PartnerNames[name++ % std::size(PartnerNames)];
    }
    raid.boss = { sBattlemonMgr->MakeRaidBoss(raid.formId, boss.level, raid.shiny, settings.hpMultiplier) };
    raid.boss[0].side = 1;
    raid.field.raidBoss = &raid.boss[0];
    raid.field.raidHitCap = std::max<int32>(1, raid.boss[0].maxHp / static_cast<int32>(settings.hpMultiplier));
    for (RaidSeat& seat : raid.seats)
        for (BattlemonBattler& member : seat.team)
            member.side = 0;
    raid.started = true;
    raid.faintsLeft = settings.faints;
    raid.endsAt = Now() + settings.seconds * 1000;
    raid.deadline = Now() + _turnSeconds * 1000;
    raid.botAt = Now() + _botThinkMs;

    BmCtx context{nullptr, sBattlemonMgr, &raid.field, false};
    context.output = [this, &raid](std::string const& text) { BroadcastRaid(raid, "LOG\t" + text); };
    std::string const title = (raid.shiny ? "Shiny " : "") + raid.boss[0].name;
    for (RaidSeat const& seat : raid.seats)
        if (Player* player = ObjectAccessor::FindPlayer(seat.player))
        {
            Send(player, "START\tDUEL\t" + title + "\tRAID");
            sBattlemonMgr->MarkSeen(player->GetGUID().GetCounter(), raid.boss[0].speciesId);
        }
    if (Player* first = ObjectAccessor::FindPlayer(raid.seats[0].player))
        sBattlemonMgr->CarryOverworldWeather(context, first);
    BroadcastRaid(raid, "LOG\tThe legendary " + raid.boss[0].name + " attacks! Defeat it within "
        + std::to_string(settings.seconds / 60) + " minutes.");
    for (uint8 i = 0; i < RaidRules::Seats; ++i)
        if (BattlemonBattler* mon = RaidMon(raid, i))
        {
            RaidBind(raid, static_cast<int8>(i), -1);
            BmOnSwitchIn(context, *mon, raid.boss[0]);
        }
    for (uint8 i = 0; i < RaidRules::Seats; ++i)
        if (BattlemonBattler* mon = RaidMon(raid, i))
        {
            BmOnSwitchIn(context, raid.boss[0], *mon); // its Intimidate and the like, once
            break;
        }
    PublishRaid(raid);
}

void BattlemonBattles::SubmitRaid(Player* player, uint32 revision, Action action)
{
    auto const it = _raidByPlayer.find(player->GetGUID());
    if (it == _raidByPlayer.end())
        return;
    Raid& raid = _raids.at(it->second);
    if (!raid.started || IsPlaybackBusy(player->GetGUID()))
        return;
    if (revision != raid.revision)
    {
        Send(player, "ERROR\tThat turn has already changed. Waiting for the current state.");
        PublishRaid(raid);
        return;
    }
    auto seat = std::find_if(raid.seats.begin(), raid.seats.end(),
                             [&](RaidSeat const& s) { return s.player == player->GetGUID(); });
    BattlemonBattler* mon = seat == raid.seats.end() ? nullptr : &seat->team[0];
    if (!mon || seat->down || !Standing(*mon) || seat->action.kind != ActionKind::None)
        return;
    if (action.kind == ActionKind::Move)
    {
        if (action.index >= mon->moves.size() || !mon->moves[action.index].def
            || (!mon->charging && !mon->mustRecharge && mon->lockedMove.empty() && mon->moves[action.index].pp <= 0)
            || !BmMoveAllowed(*mon, mon->moves[action.index]))
        {
            Send(player, "ERROR\tThat move has no PP or is unavailable.");
            return;
        }
    }
    else if (action.kind == ActionKind::Struggle)
    {
        if (FirstUsableMove(*mon) >= 0)
        {
            Send(player, "ERROR\tUse an available move before Struggle.");
            return;
        }
    }
    else
    {
        Send(player, "ERROR\tIn a raid your Pokemon can only fight: no switching or items.");
        return;
    }
    action.mega = false;
    seat->action = action;
    Send(player, "WAIT");
    if (RaidAllChosen(raid))
        ResolveRaid(raid);
    else
        PublishRaid(raid);
}

// NPC partners pick at once; with humansToo (the turn timed out) players who did not choose use their first move.
void BattlemonBattles::RaidAutoChoose(Raid& raid, bool humansToo)
{
    BattlemonBattler& boss = raid.boss[0];
    for (RaidSeat& seat : raid.seats)
    {
        if (!seat.used || seat.down || seat.team.empty() || !Standing(seat.team[0])
            || seat.action.kind != ActionKind::None || (!seat.player.IsEmpty() && !humansToo))
            continue;
        BattlemonBattler const& mon = seat.team[0];
        int best = -1;
        float bestScore = std::numeric_limits<float>::lowest();
        for (uint8 i = 0; i < mon.moves.size(); ++i)
        {
            BattlemonSlot const& slot = mon.moves[i];
            if (!slot.def || slot.pp <= 0 || !BmMoveAllowed(mon, slot))
                continue;
            BattlemonMoveDef const& move = *slot.def;
            float const effect = sBattlemonMgr->TypeChartMul(move.type, BmType1(boss))
                * (BmType2(boss).empty() ? 1.0f : sBattlemonMgr->TypeChartMul(move.type, BmType2(boss)));
            float score = move.power > 0 ? move.power * effect * (BmHasType(mon, move.type.c_str()) ? 1.5f : 1.0f)
                * (move.accuracy <= 0 ? 1.0f : move.accuracy / 100.0f) : 20.0f;
            score += frand(0.0f, 12.0f);
            if (score > bestScore)
                bestScore = score, best = i;
        }
        seat.action = best < 0 ? Action{ActionKind::Struggle, 0} : Action{ActionKind::Move, static_cast<uint8>(best)};
    }
}

void BattlemonBattles::RaidSeatMove(Raid& raid, BmCtx& ctx, uint8 seatIndex)
{
    RaidSeat& seat = raid.seats[seatIndex];
    BattlemonBattler& mon = seat.team[0];
    BattlemonBattler& boss = raid.boss[0];
    BattlemonMoveDef fallback;
    BattlemonSlot struggle = StruggleSlot(fallback);
    BattlemonSlot* move = seat.action.kind == ActionKind::Move ? &mon.moves[seat.action.index] : &struggle;
    Rules::Aim const aim = move->def ? Rules::AimOf(move->def->target) : Rules::Aim::Chosen;
    // A partner sits in the ally slot only for moves aimed at an ally, so a spread move never hits a partner.
    int8 ally = -1;
    if (aim == Rules::Aim::Ally || aim == Rules::Aim::UserAndAlly || aim == Rules::Aim::AllAllies
        || aim == Rules::Aim::ChosenOrSelf)
        for (uint8 i = 0; i < RaidRules::Seats; ++i)
        {
            BattlemonBattler* other = RaidMon(raid, i);
            BattlemonBattler* best = ally >= 0 ? RaidMon(raid, static_cast<uint8>(ally)) : nullptr;
            if (other && i != seatIndex && !raid.seats[i].down && Standing(*other)
                && (!best || other->hp * best->maxHp < best->hp * other->maxHp))
                ally = static_cast<int8>(i);
        }
    RaidBind(raid, static_cast<int8>(seatIndex), ally);
    ctx.teams[0] = &seat.team;
    int const target = aim == Rules::Aim::Chosen ? 2 : aim == Rules::Aim::Ally ? (ally >= 0 ? 1 : -1)
        : aim == Rules::Aim::ChosenOrSelf ? (ally >= 0 ? 1 : 0) : -1;
    int32 const before = boss.hp;
    ctx.uturn = false;
    ctx.dragged = nullptr;
    ctx.batonPass = false;
    BmDoublesRunMove(ctx, 0, move, target);
    RaidAfterHit(raid, ctx, static_cast<int8>(seatIndex), before - std::max(0, boss.hp), move->def);
}

void BattlemonBattles::RaidBossMove(Raid& raid, BmCtx& ctx)
{
    BattlemonBattler& boss = raid.boss[0];
    std::vector<uint8> standing;
    for (uint8 i = 0; i < RaidRules::Seats; ++i)
        if (BattlemonBattler* mon = RaidMon(raid, i); mon && !raid.seats[i].down && Standing(*mon))
            standing.push_back(i);
    if (standing.empty() || !Standing(boss) || raid.stunned)
        return;
    // Its best move against one of them, a spread move counted against all; a little luck so it is not predictable.
    int bestMove = -1;
    int bestTarget = -1;
    float bestScore = std::numeric_limits<float>::lowest();
    for (uint8 i = 0; i < boss.moves.size(); ++i)
    {
        BattlemonSlot& slot = boss.moves[i];
        if (!slot.def)
            continue;
        if (slot.pp <= 0)
            slot.pp = slot.maxPp; // a raid boss never runs out
        BattlemonMoveDef const& move = *slot.def;
        Rules::Aim const aim = Rules::AimOf(move.target);
        auto score = [&](BattlemonBattler const& t)
        {
            float const effect = sBattlemonMgr->TypeChartMul(move.type, BmType1(t))
                * (BmType2(t).empty() ? 1.0f : sBattlemonMgr->TypeChartMul(move.type, BmType2(t)));
            return move.power * effect * (BmHasType(boss, move.type.c_str()) ? 1.5f : 1.0f)
                * (move.accuracy <= 0 ? 1.0f : move.accuracy / 100.0f);
        };
        bool const spread = aim == Rules::Aim::AllFoes || aim == Rules::Aim::AllOthers;
        if (move.power <= 0)
        {
            float const s = 25.0f + frand(0.0f, 30.0f);
            if (s > bestScore)
                bestScore = s, bestMove = i, bestTarget = spread || !Rules::NeedsTarget(aim) ? -1
                    : standing[urand(0, static_cast<uint32>(standing.size() - 1))];
            continue;
        }
        if (spread)
        {
            float total = 0.0f;
            for (uint8 t : standing)
                total += score(*RaidMon(raid, t)) * 0.75f;
            if (total + frand(0.0f, 20.0f) > bestScore)
                bestScore = total, bestMove = i, bestTarget = -1;
            continue;
        }
        for (uint8 t : standing)
        {
            float const s = score(*RaidMon(raid, t)) + frand(0.0f, 20.0f);
            if (s > bestScore)
                bestScore = s, bestMove = i, bestTarget = t;
        }
    }
    BattlemonMoveDef fallback;
    BattlemonSlot struggle = StruggleSlot(fallback);
    BattlemonSlot* move = bestMove >= 0 ? &boss.moves[bestMove] : &struggle;
    ctx.teams[1] = &raid.boss;
    ctx.uturn = false;
    ctx.dragged = nullptr;
    ctx.batonPass = false;
    if (bestTarget >= 0)
    {
        RaidBind(raid, static_cast<int8>(bestTarget), -1);
        BmDoublesRunMove(ctx, 2, move, 0);
        return;
    }
    // A spread move is one action against everyone: the engine runs it in waves of two raiders in the foe slots.
    // A move on itself or the field sees the first wave only and happens once.
    ctx.waveCount = static_cast<int>((standing.size() + 1) / 2);
    ctx.bindWave = [this, &raid, &standing](int wave)
    {
        size_t const first = static_cast<size_t>(wave) * 2;
        RaidBind(raid, static_cast<int8>(standing[first]),
                 first + 1 < standing.size() ? static_cast<int8>(standing[first + 1]) : -1);
    };
    ctx.bindWave(0);
    BmDoublesRunMove(ctx, 2, move, -1);
    ctx.waveCount = 0;
    ctx.bindWave = nullptr;
}

void BattlemonBattles::ResolveRaid(Raid& raid)
{
    BattlemonBattler& boss = raid.boss[0];
    BmCtx context{nullptr, sBattlemonMgr, &raid.field, false};
    context.teams[1] = &raid.boss;
    context.output = [this, &raid](std::string const& text) { BroadcastRaid(raid, "LOG\t" + text); };
    // Every move plays in the scene the four share: the engine's slots map to the raiders' places and the boss's.
    context.animation = [this, &raid, &context](bool playerSide, std::string const& moveName)
    {
        int8 const actor = context.animActor >= 0 ? raid.slotSeat[context.animActor]
            : (playerSide ? raid.slotSeat[0] : 4);
        int8 const target = context.animTarget >= 0 ? raid.slotSeat[context.animTarget]
            : (playerSide ? 4 : raid.slotSeat[0]);
        if (actor < 0 || target < 0 || raid.sceneOwner.IsEmpty())
            return;
        Animate(raid.sceneOwner, static_cast<uint8>(actor), static_cast<uint8>(target), moveName);
        auto scene = _scenes.find(raid.sceneOwner);
        uint64 const until = scene == _scenes.end() ? Now() : scene->second.animationAt;
        for (RaidSeat const& seat : raid.seats)
            if (!seat.player.IsEmpty())
                SetPlayback(seat.player, until);
    };
    raid.field.actNext = raid.field.actLast = raid.field.allySwap = -1;

    // Who acts, in order: the seats' choices and the boss's one or two actions.
    struct Entry
    {
        int seat; // 0-3, or 4 for the boss
        Rules::OrderKey key;
    };
    std::vector<Entry> entries;
    BattlemonMoveDef fallback;
    BattlemonSlot struggle = StruggleSlot(fallback);
    for (uint8 i = 0; i < RaidRules::Seats; ++i)
    {
        RaidSeat& seat = raid.seats[i];
        BattlemonBattler* mon = RaidMon(raid, i);
        if (!mon || seat.down || !Standing(*mon) || seat.action.kind == ActionKind::None)
            continue;
        BattlemonSlot* move = seat.action.kind == ActionKind::Move ? &mon->moves[seat.action.index] : &struggle;
        RaidBind(raid, static_cast<int8>(i), -1);
        BmRoundStart(context, *mon, move->def, &boss);
        Rules::OrderKey key;
        key.priority = move->def ? BmMovePriority(*mon, *move->def, raid.field) : 0;
        key.speed = BmOrderSpeed(*mon, raid.field);
        key.tie = urand(0, 1u << 20);
        entries.push_back({i, key});
    }
    int const bossActions = RaidRules::BossActions(boss.hp, boss.maxHp);
    for (int n = 0; n < bossActions; ++n)
    {
        Rules::OrderKey key;
        key.speed = BmOrderSpeed(boss, raid.field);
        key.tie = urand(0, 1u << 20);
        if (n > 0)
            key.priority = -7; // the second action comes after everyone
        entries.push_back({4, key});
    }
    std::sort(entries.begin(), entries.end(),
              [](Entry const& a, Entry const& b) { return Rules::Before(a.key, b.key); });

    for (Entry const& entry : entries)
    {
        if (!Standing(boss))
            break;
        if (entry.seat == 4)
            RaidBossMove(raid, context);
        else if (BattlemonBattler* mon = RaidMon(raid, static_cast<uint8>(entry.seat)); mon && Standing(*mon))
            RaidSeatMove(raid, context, static_cast<uint8>(entry.seat));
        // At half HP the boss's aura flares once: the trainers' boosts are gone and it shakes off its troubles.
        if (RaidRules::AuraDue(boss.hp, boss.maxHp, raid.aura))
        {
            raid.aura = true;
            BroadcastRaid(raid, "LOG\t" + boss.name + "'s aura flared! The raiders' stat boosts were wiped away!");
            for (uint8 i = 0; i < RaidRules::Seats; ++i)
                if (BattlemonBattler* mon = RaidMon(raid, i))
                    for (int8& stage : mon->stages)
                        stage = std::min<int8>(stage, 0);
            boss.status = BmStatus::None;
            for (int8& stage : boss.stages)
                stage = std::max<int8>(stage, 0);
            BmChangeStage(context, boss, &boss, BmStat::Def, 1, true);
            BmChangeStage(context, boss, &boss, BmStat::Spd, 1, true);
        }
        // At 60% and 30% HP it raises a shield: every hit is softened until the raiders break it.
        uint32 const points = sBattlemonRaids->GetSettings().shieldPoints;
        if (points && RaidRules::ShieldDue(boss.hp, boss.maxHp, raid.shieldsRaised, raid.shield > 0))
        {
            ++raid.shieldsRaised;
            raid.shield = raid.shieldMax = points;
            raid.field.raidShieldMul = sBattlemonRaids->GetSettings().shieldDamagePercent / 100.0f;
            BroadcastRaid(raid, "LOG\t" + boss.name + " raised a shield! Attack it to break it; super-effective "
                "moves break it faster.");
        }
    }
    raid.stunned = false;

    // End of the round for everyone on the field.
    if (Standing(boss))
    {
        std::vector<BattlemonBattler*> present;
        for (uint8 i = 0; i < RaidRules::Seats; ++i)
            if (BattlemonBattler* mon = RaidMon(raid, i); mon && !raid.seats[i].down && Standing(*mon))
                present.push_back(mon);
        present.push_back(&boss);
        RaidBind(raid, -1, -1);
        raid.field.actives[0] = present.size() > 1 ? present[0] : nullptr;
        raid.field.actives[1] = present.size() > 2 ? present[1] : nullptr;
        BmEndOfRoundMulti(context, present.data(), static_cast<int>(present.size()));
    }
    // Those who sat out this round come back; those who fell this round sit out the next one.
    for (uint8 i = 0; i < RaidRules::Seats; ++i)
    {
        RaidSeat& seat = raid.seats[i];
        BattlemonBattler* mon = RaidMon(raid, i);
        if (!mon)
            continue;
        if (seat.down)
        {
            seat.down = 0;
            mon->hp = mon->maxHp;
            mon->fainted = false;
            mon->status = BmStatus::None;
            BmResetStages(*mon);
            BroadcastRaid(raid, "LOG\t" + mon->name + " is back in the fight!");
        }
        else if (!Standing(*mon))
        {
            seat.down = 1;
            raid.faintsLeft = raid.faintsLeft ? raid.faintsLeft - 1 : 0;
            BroadcastRaid(raid, Acore::StringFormat("LOG\t{} will need a round to recover. ({} faint{} left)",
                mon->name, raid.faintsLeft, raid.faintsLeft == 1 ? "" : "s"));
        }
        seat.action = Action();
    }
    ++raid.field.turn;
    switch (RaidRules::Check(boss.hp, raid.faintsLeft, Now(), raid.endsAt))
    {
        case RaidRules::Outcome::Won:
            FinishRaid(raid.id, true, "The legendary " + boss.name + " was defeated!");
            return;
        case RaidRules::Outcome::Lost:
            FinishRaid(raid.id, false, raid.faintsLeft ? "Time is up! The legendary got away."
                                                       : "Too many Pokemon fainted. The legendary got away.");
            return;
        default:
            break;
    }
    ++raid.revision;
    uint64 ready = Now();
    for (RaidSeat const& seat : raid.seats)
        if (!seat.player.IsEmpty())
            ready = std::max(ready, PlaybackAt(seat.player));
    raid.deadline = ready + _turnSeconds * 1000;
    raid.botAt = ready + _botThinkMs;
    PublishRaid(raid);
}

void BattlemonBattles::PublishRaid(Raid& raid)
{
    if (!raid.started)
        return;
    BattlemonBattler const& boss = raid.boss[0];
    uint64 const now = Now();
    uint32 const secondsLeft = raid.endsAt > now ? static_cast<uint32>((raid.endsAt - now) / 1000) : 0;
    for (RaidSeat const& seat : raid.seats)
    {
        Player* player = ObjectAccessor::FindPlayer(seat.player);
        if (!player)
            continue;
        BattlemonBattler const& mon = seat.team[0];
        Send(player, sBattlemonMgr->FormatBattlerState(mon, 'P').substr(3));
        Send(player, "AIL\tP\t" + BmStatusCode(mon.status));
        Send(player, sBattlemonMgr->FormatBattlerState(boss, 'E').substr(3));
        Send(player, "AIL\tE\t" + BmStatusCode(boss.status));
        Send(player, "TEAMCLEAR");
        Send(player, Acore::StringFormat("TEAM\t1\t{}\t{}\t{}\t{}\t1", mon.name, mon.level, mon.hp, mon.maxHp));
        Send(player, "WEATHER\t" + BmWeatherCode(raid.field.weather));
        Send(player, Acore::StringFormat("RAID\t{}\t{}\t{}\t{}\t{}", secondsLeft, raid.faintsLeft,
                                         sBattlemonRaids->GetSettings().faints, raid.shield, raid.shieldMax));
        for (uint8 i = 0; i < RaidRules::Seats; ++i)
        {
            RaidSeat const& other = raid.seats[i];
            if (!other.used || other.team.empty())
                continue;
            BattlemonBattler const& b = other.team[0];
            Send(player, Acore::StringFormat("RALLY\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", i + 1, other.trainer,
                b.name, b.level, std::max(0, b.hp), b.maxHp, other.down || !Standing(b) ? 1 : 0,
                &other == &seat ? 1 : 0, b.formId, b.shiny ? 1 : 0));
        }
        uint64 const ready = std::max(now, PlaybackAt(player->GetGUID()));
        uint64 const remaining = raid.deadline > ready ? (raid.deadline - ready + 999) / 1000 : 0;
        bool const choosing = !seat.down && Standing(mon) && seat.action.kind == ActionKind::None;
        Send(player, Acore::StringFormat("TURN\t{}\t{}\t{}", raid.revision, choosing ? "CHOOSE" : "WAIT", remaining));
    }
    // One scene for all four: the raiders in a line before the boss on its spot.
    if (Player* owner = RaidSceneOwner(raid))
    {
        std::array<BattlemonBattler const*, SceneActors> shown = {};
        for (uint8 i = 0; i < RaidRules::Seats; ++i)
            shown[i] = RaidMon(raid, i);
        shown[4] = &boss;
        ShowSceneN(owner, shown, SceneLayout::Raid, &raid.origin, StayYards);
    }
}

void BattlemonBattles::FinishRaid(uint64 id, bool won, std::string const& reason)
{
    auto it = _raids.find(id);
    if (it == _raids.end())
        return;
    Raid const raid = std::move(it->second);
    _raids.erase(it);
    if (!raid.sceneOwner.IsEmpty())
        EndScene(raid.sceneOwner);
    int32 total = 0;
    for (RaidSeat const& seat : raid.seats)
        total += seat.damage;
    std::string names;
    for (RaidSeat const& seat : raid.seats)
    {
        if (seat.player.IsEmpty())
            continue;
        Player* player = ObjectAccessor::FindPlayer(seat.player);
        names += (names.empty() ? "" : ", ") + seat.trainer;
        if (raid.started)
        {
            Send(player, "LOG\t" + reason);
            Send(player, std::string("END\t") + (won ? "WIN" : "LOSE"));
        }
        else
        {
            Send(player, "RAIDLOBBY\tCLOSE");
            Send(player, "NOTICE\t" + reason);
        }
        _raidByPlayer.erase(seat.player);
        {
            std::lock_guard<std::mutex> guard(_queueMutex);
            _reserved.erase(seat.player);
        }
        if (!won || !player)
            continue;
        // The catch prompt follows the battle's last held lines, as after a wild double battle.
        sBattlemonRaids->MarkWon(raid.bossId, seat.player.GetCounter());
        uint32 const balls = RaidRules::RaidBalls(total > 0 ? static_cast<float>(seat.damage) / total : 0.0f);
        ObjectGuid const owner = seat.player;
        std::vector<BattlemonBattler> const team = seat.team;
        uint32 const formId = raid.formId;
        uint32 const level = raid.boss.empty() ? 1 : raid.boss[0].level;
        bool const shiny = raid.shiny;
        auto report = [owner, team, formId, level, shiny, balls]()
        {
            sBattlemonMgr->OnRaidResult(ObjectAccessor::FindPlayer(owner), team, formId, level, shiny, balls);
        };
        uint64 at = Now();
        if (uint64 const playback = PlaybackAt(owner); playback != std::numeric_limits<uint64>::max())
            at = std::max(at, playback);
        for (Delivery const& delivery : _deliveries)
            if (delivery.player == owner)
                at = std::max(at, delivery.at);
        if (at > Now())
            _scheduler.Schedule(std::chrono::milliseconds(std::min<uint64>(at - Now() + 100, 15000)),
                [report](TaskContext) { report(); });
        else
            report();
    }
    if (won && !names.empty() && !raid.boss.empty())
        ChatHandler(nullptr).SendGlobalSysMessage(("|cffe8c46b[Battlemon]|r " + names + " defeated the legendary "
            + raid.boss[0].name + "!").c_str());
}

// A player leaves (Leave button, logout, too far, combat): their seat is out; with no player left the raid is lost.
void BattlemonBattles::LeaveRaid(ObjectGuid player, std::string const& why)
{
    auto const found = _raidByPlayer.find(player);
    if (found == _raidByPlayer.end())
        return;
    Raid& raid = _raids.at(found->second);
    _raidByPlayer.erase(found);
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        _reserved.erase(player);
    }
    Player* who = ObjectAccessor::FindPlayer(player);
    for (RaidSeat& seat : raid.seats)
        if (seat.player == player)
        {
            if (raid.started)
            {
                Send(who, "LOG\t" + why);
                Send(who, "END\tLOSE");
                if (raid.sceneOwner == player)
                {
                    ClearScene(player);
                    raid.sceneOwner = ObjectGuid::Empty;
                }
                else
                    DropFromScene(raid.sceneOwner, player);
                BroadcastRaid(raid, "LOG\t" + seat.trainer + " left the raid.");
            }
            else
            {
                Send(who, "RAIDLOBBY\tCLOSE");
                Send(who, "NOTICE\tYou left the raid lobby.");
            }
            seat = RaidSeat();
        }
    if (std::none_of(raid.seats.begin(), raid.seats.end(), [](RaidSeat const& s) { return !s.player.IsEmpty(); }))
    {
        FinishRaid(raid.id, false, "Everyone left the raid.");
        return;
    }
    // The one who left may have been the last to choose (or the last not ready).
    if (raid.started && RaidAllChosen(raid))
        ResolveRaid(raid);
    else if (!raid.started)
        SendRaidLobby(raid);
}

void BattlemonBattles::PollRaids()
{
    uint64 const now = Now();
    BattlemonRaids::Boss const boss = sBattlemonRaids->Current();
    std::vector<uint64> ids;
    for (auto const& pair : _raids)
        ids.push_back(pair.first);
    for (uint64 id : ids)
    {
        auto it = _raids.find(id);
        if (it == _raids.end())
            continue;
        Raid& raid = it->second;
        if (!raid.started && boss.id != raid.bossId)
        {
            FinishRaid(id, false, "The legendary has gone.");
            continue;
        }
        // Trainers who wandered off, died or were pulled into WoW combat leave.
        std::vector<ObjectGuid> leaving;
        for (RaidSeat const& seat : raid.seats)
        {
            if (seat.player.IsEmpty())
                continue;
            Player* player = ObjectAccessor::FindPlayer(seat.player);
            if (!Eligible(player) || player->GetMapId() != raid.mapId
                || player->GetExactDist(&raid.origin) > StayYards)
                leaving.push_back(seat.player);
        }
        for (ObjectGuid guid : leaving)
            LeaveRaid(guid, "You left the raid: stay near the legendary and out of combat.");
        it = _raids.find(id);
        if (it == _raids.end())
            continue;
        if (!raid.started)
        {
            if (now >= raid.lobbyUntil)
                BeginRaid(raid);
            continue;
        }
        if (now >= raid.endsAt)
        {
            FinishRaid(id, false, "Time is up! The legendary got away.");
            continue;
        }
        bool const timedOut = now >= raid.deadline;
        if (now >= raid.botAt || timedOut)
        {
            RaidAutoChoose(raid, timedOut);
            if (RaidAllChosen(raid))
                ResolveRaid(raid);
            else
                raid.botAt = std::numeric_limits<uint64>::max(); // partners have chosen; wait for the players
        }
    }
}
