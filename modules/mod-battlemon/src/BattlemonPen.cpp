#include "BattlemonBall.h"
#include "BattlemonBreedingRules.h"
#include "BattlemonChat.h"
#include "BattlemonFollower.h"
#include "BattlemonMgr.h"
#include "BattlemonOverworld.h"
#include "BattlemonSpawns.h"

#include "Chat.h"
#include "DatabaseEnv.h"
#include "GameObject.h"
#include "GameObjectAI.h"
#include "GameObjectScript.h"
#include "MotionMaster.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptedGossip.h"
#include "StringFormat.h"
#include "TemporarySummon.h"

#include <atomic>
#include <cmath>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

// The Breeding Pen: a piece of housing decor (gameobject 9506200, decor 40400; see
// data/sql/db-world/updates/rev_20261128040000000_battlemon_breeding_pen.sql). A character leaves two of its Pokemon
// there; a compatible pair leaves an egg every PenMinHours-PenMaxHours (by the baby's egg cycles and how well they get
// along), and up to PenMaxEggs wait at the pen, also while the owner is away, until collected. The pen belongs to the
// character, not the object: any Breeding Pen they use shows the same pair.

namespace Rules = BattlemonBreedingRules;

uint32 EsteriaHousingDecorOwner(GameObject const* go); // mod-esteria-housing

namespace
{
void Tell(Player* player, std::string const& text)
{
    if (player && player->GetSession())
        ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
}

std::string Label(BattlemonOwned const& row)
{
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(row.formId);
    std::string const name = !row.nickname.empty() ? row.nickname : form ? form->name : "Pokemon";
    return Acore::StringFormat("Lv.{} {}{}", row.level, row.shiny ? "Shiny " : "", name);
}

}

std::vector<BattlemonOwned> BattlemonMgr::PenParents(uint32 guid)
{
    std::vector<BattlemonOwned> out;
    if (QueryResult result = CharacterDatabase.Query("SELECT owned_id FROM battlemon_pen WHERE guid = {} ORDER BY slot",
                                                     guid))
        do
        {
            BattlemonOwned row = LoadOwnedById(result->Fetch()[0].Get<uint32>());
            if (row.id)
                out.push_back(row);
        } while (result->NextRow());
    return out;
}

uint32 BattlemonMgr::PenSettle(uint32 guid, uint32& nextIn, std::string& verdict, std::string& why)
{
    nextIn = 0;
    verdict.clear();
    why.clear();
    uint32 const now = NowSeconds();
    uint32 eggs = 0;
    uint32 checkedAt = now;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT checked_at, eggs FROM battlemon_pen_state WHERE guid = {}", guid))
    {
        checkedAt = result->Fetch()[0].Get<uint32>();
        eggs = result->Fetch()[1].Get<uint32>();
    }

    std::vector<BattlemonOwned> const parents = PenParents(guid);
    uint32 interval = 0;
    if (parents.size() == 2)
    {
        Rules::Parent p[2];
        for (int i = 0; i < 2; ++i)
        {
            BattlemonSpecies const* sp = GetSpecies(parents[i].speciesId);
            p[i] = { sp ? sp->eggGroups : "", parents[i].gender, parents[i].speciesId, parents[i].ind.otGuid };
        }
        switch (Rules::Check(p[0], p[1]))
        {
            case Rules::Match::Ok:
            {
                uint32 const chance = Rules::EggChancePercent(p[0].species == p[1].species, p[0].ot && p[0].ot == p[1].ot);
                verdict = chance >= 70 ? "get along very well" : chance >= 50 ? "seem to get along"
                                                                              : "do not seem to like each other much";
                uint32 const mother = p[Rules::MotherIndex(p[0], p[1])].species;
                BattlemonSpecies const* baby = GetSpecies(sBattlemonSpawns->BaseSpecies(mother));
                interval = Rules::PenIntervalSeconds(baby ? baby->hatchSteps : 5120, chance, _penMinHours, _penMaxHours);
                break;
            }
            case Rules::Match::Undiscovered: why = "One of them is too young, or too rare, to ever have an egg."; break;
            case Rules::Match::DittoPair: why = "Two Ditto cannot make an egg."; break;
            case Rules::Match::Genderless: why = "A genderless Pokémon only gets along with a Ditto."; break;
            case Rules::Match::SameGender: why = "They are the same gender, so they will not make an egg."; break;
            case Rules::Match::NoSharedGroup: why = "They have nothing in common. They do not seem to like each other."; break;
        }
    }

    // No fertile pair: the clock waits with them, so time alone in the pen is not banked for a later partner.
    uint32 carry = 0;
    if (interval)
    {
        eggs = Rules::PenEggs(eggs, now - std::min(now, checkedAt), interval, _penMaxEggs, carry);
        nextIn = eggs >= _penMaxEggs ? 0 : interval - carry;
    }
    CharacterDatabase.Execute("REPLACE INTO battlemon_pen_state (guid, checked_at, eggs) VALUES ({}, {}, {})", guid,
                              now - carry, eggs);
    return eggs;
}

void BattlemonMgr::PenCollect(Player* player)
{
    uint32 const guid = player->GetGUID().GetCounter();
    uint32 nextIn = 0;
    std::string verdict, why;
    uint32 const waiting = PenSettle(guid, nextIn, verdict, why);
    if (!waiting)
        return;
    std::vector<BattlemonOwned> const parents = PenParents(guid);
    uint32 const take = std::min(waiting, EggRoom(player));
    // The eggs were laid by this pair, so they are rolled from it (a pen cannot collect without its pair: PenTake
    // collects before a parent leaves).
    if (take && parents.size() == 2)
    {
        BattlemonOwned const pair[2] = { parents[0], parents[1] };
        uint32 const before = player->GetItemCount(BattlemonBall::EGG_ITEM_ENTRY);
        for (uint32 i = 0; i < take; ++i)
            PlaceEgg(player, MakeEgg(guid, pair));
        CharacterDatabase.Execute("UPDATE battlemon_pen_state SET eggs = {} WHERE guid = {}", waiting - take, guid);
        uint32 const bagged = player->GetItemCount(BattlemonBall::EGG_ITEM_ENTRY) - before;
        Tell(player, Acore::StringFormat("You collected {} from the Breeding Pen: {} in your bags, {} in your Egg Box.",
                                         take == 1 ? std::string("an egg") : std::to_string(take) + " eggs", bagged,
                                         take - bagged));
        SendEggs(player);
    }
    if (take < waiting)
        Tell(player, "Your bags and Egg Box are full of eggs. Hatch some and come back for the rest.");
}

bool BattlemonMgr::PenDeposit(Player* player, uint32 ownedId)
{
    if (!_breedEnable)
    {
        Tell(player, "Breeding is switched off on this realm.");
        return false;
    }
    if (!CanBoxAction(player))
        return false;
    uint32 const guid = player->GetGUID().GetCounter();
    BattlemonOwned const row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != guid)
    {
        Tell(player, "That Pokémon is not yours.");
        return false;
    }
    for (uint8 slot = 1; slot <= 6; ++slot)
        if (PartyOwnedId(guid, slot) == ownedId)
        {
            Tell(player, "Take it out of your party first.");
            return false;
        }
    std::unordered_set<uint32> used;
    if (QueryResult result = CharacterDatabase.Query("SELECT slot FROM battlemon_pen WHERE guid = {}", guid))
        do
            used.insert(result->Fetch()[0].Get<uint32>());
        while (result->NextRow());
    if (used.size() >= 2)
    {
        Tell(player, "The pen already holds two Pokémon. Take one back first.");
        return false;
    }
    // Eggs already laid stay waiting; the new pair's clock starts now.
    uint32 nextIn = 0;
    std::string verdict, why;
    uint32 const eggs = PenSettle(guid, nextIn, verdict, why);
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = 0 WHERE id = {} AND guid = {}", ownedId, guid);
    trans->Append("INSERT INTO battlemon_pen (guid, slot, owned_id) VALUES ({}, {}, {})", guid, used.count(1) ? 2 : 1,
                  ownedId);
    trans->Append("REPLACE INTO battlemon_pen_state (guid, checked_at, eggs) VALUES ({}, {}, {})", guid, NowSeconds(),
                  eggs);
    CharacterDatabase.CommitTransaction(trans);
    if (sBattlemonFollower->Chosen(player) == ownedId)
        sBattlemonFollower->Choose(player, 0);
    SyncCollection(player);
    Tell(player, Label(row) + " is settling into the Breeding Pen.");
    return true;
}

bool BattlemonMgr::PenTake(Player* player, uint32 ownedId)
{
    if (!CanBoxAction(player))
        return false;
    uint32 const guid = player->GetGUID().GetCounter();
    if (!CharacterDatabase.Query("SELECT 1 FROM battlemon_pen WHERE guid = {} AND owned_id = {}", guid, ownedId))
    {
        Tell(player, "That Pokémon is not in your pen.");
        return false;
    }
    PenCollect(player); // eggs the pair laid go with you before the pair is split
    BattlemonOwned const row = LoadOwnedById(ownedId);
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = {} WHERE id = {} AND guid = 0", guid, ownedId);
    trans->Append("DELETE FROM battlemon_pen WHERE guid = {} AND owned_id = {}", guid, ownedId);
    trans->Append("UPDATE battlemon_pen_state SET checked_at = {} WHERE guid = {}", NowSeconds(), guid);
    CharacterDatabase.CommitTransaction(trans);
    SyncCollection(player);
    Tell(player, "You took " + Label(row) + " back from the Breeding Pen.");
    return true;
}

namespace
{
constexpr uint32 BattlemonPenEntry = 9506300; // gameobject_template (rev_20261128040000000_battlemon_breeding_pen.sql)
constexpr float PenReach = 12.0f;

// The pair always walks about at each pen: the house owner's character that last used it (or, after a restart, the
// owner's character whose pen was most recently active). The pen's AI keeps them there; they are short timed summons
// it keeps topping up, so they leave on their own shortly after the pen is picked up.
std::mutex s_showLock;
struct Shown
{
    uint32 charGuid = 0;      // whose pair this pen shows; 0 not yet known
    uint32 generation = 0;    // s_penGeneration when it was summoned
    std::vector<ObjectGuid> mons;
};
std::unordered_map<ObjectGuid, Shown> s_shown;
std::atomic<uint32> s_penGeneration{ 1 }; // bumped by every deposit or take, so every pen redraws its pair
constexpr uint32 ShowMs = 60 * IN_MILLISECONDS;
constexpr uint32 RefreshMs = 15 * IN_MILLISECONDS;

uint32 OwnerCharacter(GameObject* go)
{
    uint32 const account = EsteriaHousingDecorOwner(go);
    if (!account)
        return 0;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT p.guid FROM battlemon_pen p JOIN characters c ON c.guid = p.guid "
            "LEFT JOIN battlemon_pen_state s ON s.guid = p.guid WHERE c.account = {} "
            "ORDER BY COALESCE(s.checked_at, 0) DESC LIMIT 1", account))
        return result->Fetch()[0].Get<uint32>();
    return 0;
}

// Summons the pair of `charGuid` (0: whoever the pen already shows, else the owner's) unless it is already there.
void ShowPair(GameObject* go, uint32 charGuid = 0)
{
    std::lock_guard<std::mutex> guard(s_showLock);
    Shown& shown = s_shown[go->GetGUID()];
    uint32 const generation = s_penGeneration.load();
    if (!charGuid)
    {
        if (!shown.charGuid && shown.generation == generation)
            return; // nobody's pair to show, and no pen has changed since we looked
        charGuid = shown.charGuid ? shown.charGuid : OwnerCharacter(go);
    }
    std::vector<TempSummon*> alive;
    for (ObjectGuid const& old : shown.mons)
        if (Creature* creature = go->GetMap()->GetCreature(old))
            if (TempSummon* summon = creature->ToTempSummon())
                alive.push_back(summon);
    if (charGuid == shown.charGuid && generation == shown.generation && !alive.empty()
        && alive.size() == shown.mons.size())
    {
        for (TempSummon* summon : alive)
            summon->SetTimer(ShowMs);
        return;
    }
    for (TempSummon* summon : alive)
        summon->DespawnOrUnsummon();
    shown = { charGuid, generation, {} };
    if (!charGuid)
        return;
    std::vector<BattlemonOwned> const parents = sBattlemonMgr->PenParents(charGuid);
    for (size_t i = 0; i < parents.size(); ++i)
    {
        BattlemonOwned const& row = parents[i];
        uint32 const entry = BattlemonOverworldIds::FormEntry(row.formId);
        if (!sObjectMgr->GetCreatureTemplate(entry))
            continue;
        float const angle = go->GetOrientation() + (i ? -1.2f : 1.2f);
        Position spot(go->GetPositionX() + 2.0f * std::cos(angle), go->GetPositionY() + 2.0f * std::sin(angle),
                      go->GetPositionZ(), angle + float(M_PI));
        TempSummon* summon = go->SummonCreature(entry, spot, TEMPSUMMON_TIMED_DESPAWN, ShowMs);
        if (!summon)
            continue;
        // Owned creatures are skipped by the overworld's click-to-battle.
        summon->SetOwnerGUID(ObjectGuid::Create<HighGuid::Player>(charGuid));
        summon->SetReactState(REACT_PASSIVE);
        summon->SetImmuneToAll(true);
        sBattlemonOverworld->ApplyLook(summon, row.formId, row.shiny, 0.0f, -1.0f,
                                       BattlemonStats::HeightMul(row.ind));
        summon->GetMotionMaster()->MoveRandom(2.5f);
        shown.mons.push_back(summon->GetGUID());
    }
}

// A Breeding Pen object within reach: only there can the pair change or eggs be collected.
GameObject* PenNear(Player* player)
{
    return player->FindNearestGameObject(BattlemonPenEntry, PenReach);
}
}

// BM PEN <at pen 0/1> <eggs waiting> <seconds to the next egg, 0 none> <verdict> <why>, then BM PENMON per parent:
// <slot> <owned id> <form id> <shiny 0/1> <level> <gender> <name>, then BM PENEND. The Battlemon window's
// BREEDING PEN page (UI/PenFrame.lua) draws it; away from a pen it is status only.
void BattlemonMgr::SendPen(Player* player, bool open)
{
    uint32 const guid = player->GetGUID().GetCounter();
    uint32 nextIn = 0;
    std::string verdict, why;
    uint32 const eggs = PenSettle(guid, nextIn, verdict, why);
    std::vector<BattlemonOwned> const parents = PenParents(guid);
    if (parents.size() < 2)
        why = parents.empty() ? "The pen is empty. Leave two Pokémon to see if they get along."
                              : "Leave a second Pokémon to keep it company.";
    SendAddon(player, Acore::StringFormat("BM\tPEN\t{}\t{}\t{}\t{}\t{}", PenNear(player) ? 1 : 0, eggs, nextIn, verdict,
                                          why));
    for (size_t i = 0; i < parents.size(); ++i)
    {
        BattlemonOwned const& row = parents[i];
        BattlemonForm const* form = GetBattlemonForm(row.formId);
        std::string const name = !row.nickname.empty() ? row.nickname : form ? form->name : "Pokemon";
        SendAddon(player, Acore::StringFormat("BM\tPENMON\t{}\t{}\t{}\t{}\t{}\t{}\t{}", i + 1, row.id, row.formId,
                                              row.shiny ? 1 : 0, row.level, std::string(1, row.gender), name));
    }
    SendAddon(player, "BM\tPENEND");
    if (open)
        SendAddon(player, "BM\tPENOPEN");
}

void BattlemonMgr::HandlePenCommand(Player* player, std::string const& cmd, std::string const& arg)
{
    if (cmd != "PEN")
    {
        GameObject* pen = PenNear(player);
        if (!pen)
            Tell(player, "Go to your Breeding Pen to do that.");
        else
        {
            uint32 const ownedId = static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10));
            bool changed = false;
            if (cmd == "PENPUT")
                changed = PenDeposit(player, ownedId);
            else if (cmd == "PENTAKE")
                changed = PenTake(player, ownedId);
            else if (cmd == "PENCOLLECT" && CanBoxAction(player))
                PenCollect(player);
            if (changed)
            {
                ++s_penGeneration;
                ShowPair(pen, player->GetGUID().GetCounter());
            }
        }
    }
    SendPen(player);
}

class go_battlemon_breeding_pen : public GameObjectScript
{
public:
    go_battlemon_breeding_pen() : GameObjectScript("go_battlemon_breeding_pen") { }

    struct AI : public GameObjectAI
    {
        explicit AI(GameObject* go) : GameObjectAI(go) { }
        uint32 _wait = 2 * IN_MILLISECONDS;

        void UpdateAI(uint32 diff) override
        {
            if (_wait > diff)
            {
                _wait -= diff;
                return;
            }
            _wait = RefreshMs;
            ShowPair(me);
        }
    };

    GameObjectAI* GetAI(GameObject* go) const override { return new AI(go); }

    // Using the pen shows the user's pair and opens the Battlemon window's BREEDING PEN page.
    bool OnGossipHello(Player* player, GameObject* go) override
    {
        if (!sBattlemonMgr->ShouldHandle(player))
            return false;
        ShowPair(go, player->GetGUID().GetCounter());
        CloseGossipMenuFor(player);
        sBattlemonMgr->SendPen(player, true);
        return true;
    }
};

void AddSC_battlemon_pen()
{
    new go_battlemon_breeding_pen();
}
