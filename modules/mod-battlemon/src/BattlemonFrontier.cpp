#include "BattlemonBattles.h"
#include "BattlemonMgr.h"

#include "Chat.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Player.h"
#include "StringFormat.h"
#include "TemporarySummon.h"
#include "Timer.h"
#include "World.h"

#include <bit>
#include <cmath>

// The Battle Frontier page (UI/FrontierFrame.lua).
//  - Battle Tower: after all eight badges and the Champion's title. TOWERSTART summons the next opponent beside the
//    trainer, a roaming trainer's look with a random team of three at level 50; the trainer's first three party
//    Pokemon fight at level 50 too, without the bag (BattlemonBattles::BeginTower). Each win adds to the streak and pays
//    Battlemon Points (more the longer it runs, a bonus every seventh); a loss ends it. Nothing faints for real.
//  - Ranked ladder: CHALLENGE RANKED in the battle addon invites the target; both teams at level 50, Species Clause.
//    Elo with K 32 from 1000, one season per calendar month (characters.battlemon_ranked).

namespace
{
uint32 Season()
{
    tm const t = Acore::Time::TimeBreakdown(GameTime::GetGameTime().count());
    return static_cast<uint32>((t.tm_year + 1900) * 100 + t.tm_mon + 1);
}

struct Ladder
{
    int32 rating = 1000;
    uint32 wins = 0;
    uint32 losses = 0;
};

Ladder LoadLadder(uint32 guid, uint32 season)
{
    Ladder l;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT rating, wins, losses FROM battlemon_ranked WHERE guid = {} AND season = {}", guid, season))
    {
        l.rating = result->Fetch()[0].Get<int32>();
        l.wins = result->Fetch()[1].Get<uint32>();
        l.losses = result->Fetch()[2].Get<uint32>();
    }
    return l;
}
}

void BattlemonMgr::FlattenLevel(BattlemonBattler& b, uint32 level) const
{
    b.level = level;
    ApplyStats(b);
    b.hp = b.maxHp;
    b.fainted = false;
    b.status = BmStatus::None;
    b.obeyCap = 0;
}

bool BattlemonMgr::TowerEligible(uint32 guid)
{
    bool champion = false;
    if (QueryResult result = CharacterDatabase.Query("SELECT champion_wins FROM battlemon_league WHERE guid = {}", guid))
        champion = result->Fetch()[0].Get<uint32>() > 0;
    return champion && std::popcount(BadgeMask(guid)) >= 8;
}

void BattlemonMgr::TowerStart(Player* player)
{
    uint32 const guid = player->GetGUID().GetCounter();
    if (!TowerEligible(guid))
    {
        SendAddon(player, "BM\tMSG\tThe Battle Tower opens to trainers with all eight badges who have beaten the "
                          "Champion.");
        return;
    }
    if (player->IsInCombat() || HasActiveEncounter(player) || IsExternallyReserved(player->GetGUID())
        || player->GetMap()->Instanceable())
    {
        SendAddon(player, "BM\tMSG\tFinish what you're doing first: the Battle Tower needs you out of combat, in the "
                          "open world.");
        return;
    }
    std::vector<uint32> looks;
    for (auto const& [entry, def] : _trainers)
        if (def.kind == TRAINER_ROAMING)
            looks.push_back(entry);
    if (looks.empty())
        return;
    float x, y, z;
    player->GetClosePoint(x, y, z, player->GetCombatReach(), 4.0f);
    // Only its challenger sees it, so a crowd at the Tower does not fill up with opponents.
    TempSummon* opponent = player->SummonCreature(looks[urand(0, uint32(looks.size() - 1))], Position(x, y, z, 0.0f),
                                                  TEMPSUMMON_TIMED_DESPAWN, 15 * MINUTE * IN_MILLISECONDS, 0, nullptr,
                                                  true);
    if (!opponent)
        return;
    opponent->SetFacingToObject(player);
    opponent->SetReactState(REACT_PASSIVE);
    opponent->ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE);
    uint32 streak = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT streak FROM battlemon_tower WHERE guid = {}", guid))
        streak = result->Fetch()[0].Get<uint32>();
    opponent->Whisper(Acore::StringFormat("Battle Tower, battle {} of your streak. Let's go!", streak + 1),
                      LANG_UNIVERSAL, player);
    BattlemonBattles::Instance().ChallengeTower(player, opponent);
}

void BattlemonMgr::OnTowerResult(Player* player, bool won)
{
    if (!player)
        return;
    uint32 const guid = player->GetGUID().GetCounter();
    uint32 streak = 0, best = 0, battles = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT streak, best, battles FROM battlemon_tower WHERE guid = {}",
                                                     guid))
    {
        streak = result->Fetch()[0].Get<uint32>();
        best = result->Fetch()[1].Get<uint32>();
        battles = result->Fetch()[2].Get<uint32>();
    }
    ++battles;
    if (won)
    {
        ++streak;
        best = std::max(best, streak);
        uint32 const points = 20 + 10 * std::min<uint32>(streak, 20) + (streak % 7 == 0 ? 150 : 0);
        AddPoints(player, points);
        DeliverAddon(player, Acore::StringFormat("BM\tMSG\t|cffe8c46bBattle Tower:|r {} win{} in a row! You earned {} "
                                                 "Battlemon Points.{}", streak, streak == 1 ? "" : "s", points,
                                                 streak % 7 == 0 ? " A seven-win set: bonus points!" : ""));
    }
    else
    {
        DeliverAddon(player, Acore::StringFormat("BM\tMSG\tBattle Tower: your streak ended at {}. Your best is {}.",
                                                 streak, best));
        streak = 0;
    }
    CharacterDatabase.DirectExecute("REPLACE INTO battlemon_tower (guid, streak, best, battles) VALUES ({}, {}, {}, {})",
                                    guid, streak, best, battles);
    SendFrontier(player);
}

void BattlemonMgr::OnRankedResult(uint32 winnerGuid, uint32 loserGuid)
{
    uint32 const season = Season();
    Ladder w = LoadLadder(winnerGuid, season);
    Ladder l = LoadLadder(loserGuid, season);
    double const expected = 1.0 / (1.0 + std::pow(10.0, (l.rating - w.rating) / 400.0));
    int32 const change = std::max<int32>(1, static_cast<int32>(std::lround(32.0 * (1.0 - expected))));
    w.rating += change;
    l.rating = std::max<int32>(0, l.rating - change);
    ++w.wins;
    ++l.losses;
    for (auto const& [guid, row] : { std::pair<uint32, Ladder>(winnerGuid, w), std::pair<uint32, Ladder>(loserGuid, l) })
        CharacterDatabase.DirectExecute(
            "REPLACE INTO battlemon_ranked (guid, season, rating, wins, losses) VALUES ({}, {}, {}, {}, {})", guid, season,
            row.rating, row.wins, row.losses);
    for (auto const& [guid, sign] : { std::pair<uint32, char>(winnerGuid, '+'), std::pair<uint32, char>(loserGuid, '-') })
        if (Player* p = ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(guid)))
        {
            DeliverAddon(p, Acore::StringFormat("BM\tMSG\tRanked: your rating is now {} ({}{}).",
                                                sign == '+' ? w.rating : l.rating, sign, change));
            SendFrontier(p);
        }
}

// BM FRONTIER <tower eligible> <streak> <best> <battles> <season> <rating> <wins> <losses> <rank>, then BM FRONTIERTOP
// <place> <name> <rating> <wins> <losses> for the season's top ten, then BM FRONTIEREND.
void BattlemonMgr::SendFrontier(Player* player)
{
    uint32 const guid = player->GetGUID().GetCounter();
    uint32 streak = 0, best = 0, battles = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT streak, best, battles FROM battlemon_tower WHERE guid = {}",
                                                     guid))
    {
        streak = result->Fetch()[0].Get<uint32>();
        best = result->Fetch()[1].Get<uint32>();
        battles = result->Fetch()[2].Get<uint32>();
    }
    uint32 const season = Season();
    Ladder const me = LoadLadder(guid, season);
    uint32 rank = 0;
    if (me.wins + me.losses)
        if (QueryResult result = CharacterDatabase.Query(
                "SELECT COUNT(*) + 1 FROM battlemon_ranked WHERE season = {} AND rating > {}", season, me.rating))
            rank = result->Fetch()[0].Get<uint32>();
    SendAddon(player, Acore::StringFormat("BM\tFRONTIER\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", TowerEligible(guid) ? 1 : 0,
                                          streak, best, battles, season, me.rating, me.wins, me.losses, rank));
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT c.name, r.rating, r.wins, r.losses FROM battlemon_ranked r JOIN characters c ON c.guid = r.guid "
            "WHERE r.season = {} ORDER BY r.rating DESC, r.wins DESC LIMIT 10", season))
    {
        uint32 place = 0;
        do
        {
            Field* f = result->Fetch();
            SendAddon(player, Acore::StringFormat("BM\tFRONTIERTOP\t{}\t{}\t{}\t{}\t{}", ++place, f[0].Get<std::string>(),
                                                  f[1].Get<int32>(), f[2].Get<uint32>(), f[3].Get<uint32>()));
        } while (result->NextRow());
    }
    SendAddon(player, "BM\tFRONTIEREND");
}
