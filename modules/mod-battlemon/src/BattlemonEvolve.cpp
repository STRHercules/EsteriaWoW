#include "BattlemonEvolution.h"
#include "BattlemonHeldItems.h"
#include "BattlemonMega.h"
#include "BattlemonMgr.h"
#include "BattlemonProgress.h"
#include "BattlemonModelCatalog.h"
#include "BattlemonFollower.h"
#include "BattlemonSql.h"

#include "DatabaseEnv.h"
#include "Log.h"
#include "Player.h"
#include "Random.h"
#include "StringFormat.h"

#include <algorithm>
#include <ctime>

// Evolution: level-ups, Rare Candy, evolution items and trades decide that a Pokemon may evolve (BattlemonEvolution.h
// holds the rules). Level-ups and trades queue an offer that the player answers once the battle is over, exactly like
// a move to learn; an evolution item acts at once.

namespace Evo = BattlemonEvolution;

namespace
{
bool IsDay()
{
    std::time_t const now = std::time(nullptr);
    std::tm const* local = std::localtime(&now);
    int const hour = local ? local->tm_hour : 12;
    return hour >= 6 && hour < 18;
}

// What the player is standing near, for the Eevee and Magneton lines: WoW zones stand in for the games' special rocks.
std::vector<std::string> FlagsFor(Player* player)
{
    std::vector<std::string> flags;
    if (!player)
        return flags;
    uint32 const zone = player->GetZoneId();
    // Teldrassil, Ashenvale, Felwood, Feralas, Eversong, Bloodmyst, Zangarmarsh, Grizzly Hills
    for (uint32 z : { 141u, 331u, 361u, 357u, 3430u, 3525u, 3521u, 394u })
        if (zone == z)
            flags.push_back("MossRock");
    // Dun Morogh, Winterspring, Alterac, Borean Tundra, Howling Fjord, Dragonblight, Storm Peaks, Icecrown
    for (uint32 z : { 1u, 618u, 36u, 3537u, 495u, 65u, 67u, 210u })
        if (zone == z)
            flags.push_back("IceRock");
    // Searing Gorge, Blasted Lands, Netherstorm, Storm Peaks, Thousand Needles
    for (uint32 z : { 51u, 4u, 3523u, 67u, 400u })
        if (zone == z)
            flags.push_back("Magnetic");
    return flags;
}
} // namespace

uint32 BattlemonMgr::SpeciesByInternal(std::string const& internal) const
{
    for (auto const& pair : _species)
        if (pair.second.internalName == internal)
            return pair.first;
    return 0;
}

bool BattlemonMgr::IsEvolutionItem(std::string const& item) const
{
    return _evoItems.count(item) != 0;
}

void BattlemonMgr::BuildEvolutionItems()
{
    std::unordered_set<std::string> items;
    for (auto const& pair : _species)
        for (Evo::Link const& link : Evo::Parse(pair.second.evolutions))
            if (link.method == "Item" || link.method == "ItemMale" || link.method == "ItemFemale")
                items.insert(link.param);
    _evoItems = std::move(items);
}

void BattlemonMgr::BuildEvolutionContext(Player* player, BattlemonOwned const& row, Evo::Context& c) const
{
    BattlemonSpecies const* sp = GetSpecies(row.speciesId);
    c.level = row.level;
    c.friendship = row.ind.friendship;
    c.gender = row.gender;
    if (sp)
    {
        c.atk = BattlemonStats::Calc(sp->atk, row.level, row.ind, BattlemonStats::Stat::ATK);
        c.def = BattlemonStats::Calc(sp->def, row.level, row.ind, BattlemonStats::Stat::DEF);
    }
    c.personality = row.id;
    c.day = IsDay();
    c.heldItem = row.heldItem;
    c.everstone = row.heldItem == "EVERSTONE";
    for (std::string const& move : row.move)
    {
        if (move.empty())
            continue;
        c.moves.push_back(move);
        if (BattlemonMoveDef const* def = GetMove(move))
            c.moveTypes.push_back(def->type);
    }
    for (uint8 slot = 1; slot <= 6; ++slot)
    {
        uint32 const id = PartyOwnedId(row.guid, slot);
        if (!id || id == row.id)
            continue;
        BattlemonOwned const mate = LoadOwnedById(id);
        if (BattlemonSpecies const* ms = mate.id ? GetSpecies(mate.speciesId) : nullptr)
        {
            c.partySpecies.push_back(ms->internalName);
            if (ms->type1 == "DARK" || ms->type2 == "DARK")
                c.darkInParty = true;
        }
    }
    c.flags = FlagsFor(player);
}

BattlemonForm const* BattlemonMgr::EvolvedForm(BattlemonOwned const& row, uint32 targetSpecies) const
{
    BattlemonForm const* current = GetBattlemonForm(row.formId);
    std::string const variant = current ? current->variant : "";
    BattlemonForm const* plain = nullptr;
    for (uint32 id : _formIds)
    {
        BattlemonForm const* f = GetBattlemonForm(id);
        if (!f || f->speciesId != targetSpecies || f->sprite.empty() || !BattlemonModels::Find(id, row.shiny)
            || BattlemonMega::IsMegaForm(f->name))
            continue;
        if (f->variant == variant)
            return f; // an Alolan line stays Alolan
        if (f->variant.empty() && !plain)
            plain = f;
    }
    return plain;
}

// The evolution that would happen now, as the link and the form it leads to; false when none.
bool BattlemonMgr::FindEvolution(Player* player, BattlemonOwned const& row, int trigger, std::string const& used,
                                 std::string const& partner, std::string& targetInternal, std::string& method) const
{
    BattlemonSpecies const* sp = GetSpecies(row.speciesId);
    if (!sp || sp->evolutions.empty())
        return false;
    Evo::Context c;
    BuildEvolutionContext(player, row, c);
    c.usedItem = used;
    c.partnerSpecies = partner;
    std::vector<Evo::Link> const links = Evo::Parse(sp->evolutions);
    Evo::Link const* link = Evo::First(links, c, static_cast<Evo::Trigger>(trigger));
    if (!link)
        return false;
    uint32 const target = SpeciesByInternal(link->target);
    if (!target || !EvolvedForm(row, target))
        return false;
    targetInternal = link->target;
    method = link->method;
    return true;
}

void BattlemonMgr::QueueEvolution(Player* player, uint32 ownedId, int trigger, std::string const& partnerSpecies)
{
    BattlemonOwned const row = LoadOwnedById(ownedId);
    std::string target, method;
    if (!row.id || !FindEvolution(player, row, trigger, "", partnerSpecies, target, method))
        return;
    CharacterDatabase.Execute("REPLACE INTO battlemon_evolve_offer (owned_id, trigger_kind, partner) VALUES ({}, {}, {})",
                              ownedId, trigger, SqlQuote(partnerSpecies));
}

void BattlemonMgr::SendEvolveOffer(Player* player)
{
    if (!player || HasActiveEncounter(player) || IsExternallyReserved(player->GetGUID()))
        return;
    uint32 const guid = SessionLowGuid(player);
    for (;;)
    {
        QueryResult result = CharacterDatabase.Query(
            "SELECT o.owned_id, o.trigger_kind, o.partner FROM battlemon_evolve_offer o "
            "JOIN battlemon_owned w ON w.id = o.owned_id WHERE w.guid = {} ORDER BY o.owned_id LIMIT 1", guid);
        if (!result)
            return;
        Field* f = result->Fetch();
        uint32 const ownedId = f[0].Get<uint32>();
        int const trigger = f[1].Get<uint8>();
        std::string const partner = f[2].Get<std::string>();
        BattlemonOwned const row = LoadOwnedById(ownedId);
        std::string target, method;
        // Stale: the Pokemon changed (moved on, lost its level, got an Everstone) since the offer was made.
        if (!row.id || !FindEvolution(player, row, trigger, "", partner, target, method))
        {
            CharacterDatabase.Execute("DELETE FROM battlemon_evolve_offer WHERE owned_id = {}", ownedId);
            continue;
        }
        BattlemonForm const* from = GetBattlemonForm(row.formId);
        BattlemonForm const* to = EvolvedForm(row, SpeciesByInternal(target));
        SendAddonDirect(player, Acore::StringFormat("BM\tEVOLVEOFFER\t{}\t{}\t{}", ownedId,
                                                    from ? from->name : "Your Pokémon", to ? to->name : "?"));
        return;
    }
}

void BattlemonMgr::AnswerEvolveOffer(Player* player, uint32 ownedId, bool yes)
{
    if (HasActiveEncounter(player) || IsExternallyReserved(player->GetGUID()))
    {
        SendAddonDirect(player, "BM\tMSG\tFinish the battle first.");
        return;
    }
    uint32 const guid = SessionLowGuid(player);
    BattlemonOwned const row = LoadOwnedById(ownedId);
    QueryResult offer = CharacterDatabase.Query(
        "SELECT trigger_kind, partner FROM battlemon_evolve_offer WHERE owned_id = {}", ownedId);
    if (!row.id || row.guid != guid || !offer)
    {
        SendAddonDirect(player, "BM\tMSG\tThat Pokémon can no longer evolve.");
        SendEvolveOffer(player);
        return;
    }
    int const trigger = offer->Fetch()[0].Get<uint8>();
    std::string const partner = offer->Fetch()[1].Get<std::string>();
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_evolve_offer WHERE owned_id = {}", ownedId);

    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const name = form ? form->name : "Your Pokémon";
    std::string target, method;
    if (!yes)
        SendAddonDirect(player, "BM\tMSG\tHuh? " + name + " stopped evolving! It may try again next time.");
    else if (!FindEvolution(player, row, trigger, "", partner, target, method))
        SendAddonDirect(player, "BM\tMSG\tThat Pokémon can no longer evolve.");
    else
        Evolve(player, row, target, method);
    SendLearnOffer(player); // moves learned on evolving may need an answer; it ends by asking for the next evolution
}

void BattlemonMgr::Evolve(Player* player, BattlemonOwned row, std::string const& targetInternal,
                          std::string const& method)
{
    uint32 const targetId = SpeciesByInternal(targetInternal);
    BattlemonSpecies const* target = GetSpecies(targetId);
    BattlemonForm const* newForm = target ? EvolvedForm(row, targetId) : nullptr;
    if (!newForm)
        return;
    BattlemonForm const* oldForm = GetBattlemonForm(row.formId);
    std::string const oldName = oldForm ? oldForm->name : "Your Pokémon";
    uint32 const guid = row.guid;

    row.formId = newForm->id;
    row.speciesId = targetId;
    row.sprite = newForm->sprite;
    if (target->genderRatio == "AlwaysMale")
        row.gender = 'M';
    else if (target->genderRatio == "AlwaysFemale")
        row.gender = 'F';
    if ((row.ind.abilitySlot == 1 && target->ability2.empty()) || (row.ind.abilitySlot == 2 && target->hiddenAbility.empty()))
        row.ind.abilitySlot = 0;
    if (Evo::ConsumesHeldItem(method))
        row.heldItem.clear();
    uint32 const hp = row.hp > 0 ? MaxHpFor(row) : 0;
    CharacterDatabase.DirectExecute(
        "UPDATE battlemon_owned SET form_id = {}, species_id = {}, sprite = {}, gender = {}, ability_slot = {}, "
        "held_item = {}, hp = {} WHERE id = {}",
        row.formId, row.speciesId, SqlQuote(row.sprite), SqlQuote(std::string(1, row.gender)), uint32(row.ind.abilitySlot),
        SqlQuote(row.heldItem), hp, row.id);

    QuestCredit(player, BattlemonProgress::CREDIT_EVOLVE);
    SendAddonDirect(player, "BM\tMSG\tCongratulations! " + oldName + " evolved into " + newForm->name + "!");

    // Evolution moves (level 0 in the learnset) and whatever the new species learns at this level.
    BattlemonOwned const fresh = LoadOwnedById(row.id);
    BattlemonBattler learner = MakeBattler(fresh);
    TryLearnMoves(learner, 0, player);
    TryLearnMoves(learner, fresh.level, player);

    // Nincada: a Poke Ball in the bag lets its empty shell become a Shedinja.
    if (method == "Ninjask")
    {
        uint32 const shedinjaId = SpeciesByInternal("SHEDINJA");
        BattlemonForm const* shedinjaForm = shedinjaId ? EvolvedForm(row, shedinjaId) : nullptr;
        if (shedinjaForm && BagTake(guid, "POKEBALL", 1))
        {
            BattlemonOwned shell = fresh;
            shell.id = 0;
            shell.formId = shedinjaForm->id;
            shell.speciesId = shedinjaId;
            shell.sprite = shedinjaForm->sprite;
            shell.gender = 'N';
            shell.heldItem.clear();
            shell.ind.abilitySlot = 0;
            std::vector<std::string> const moves = PickMoves(shedinjaId, shell.level, shell.formId);
            for (size_t i = 0; i < 4; ++i)
                shell.move[i] = i < moves.size() ? moves[i] : "";
            shell.hp = MaxHpFor(shell);
            if (InsertOwned(shell))
                SendAddonDirect(player, "BM\tMSG\tAn empty shell was left behind... it became a Shedinja!");
        }
    }

    SendBag(player, guid);
    SendOwnedList(player, guid);
    if (sBattlemonFollower->Chosen(player) == row.id)
        sBattlemonFollower->Choose(player, row.id); // summon the new body
}

// An evolution item used on a Pokemon: the evolution happens straight away.
bool BattlemonMgr::EvolveWithItem(Player* player, BattlemonOwned const& row, std::string const& item)
{
    std::string target, method;
    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const name = form ? form->name : "Your Pokémon";
    if (!FindEvolution(player, row, static_cast<int>(Evo::Trigger::Item), item, "", target, method))
    {
        SendAddonDirect(player, "BM\tMSG\tIt won't have any effect on " + name + ".");
        return false;
    }
    if (!BagTake(row.guid, item, 1))
    {
        SendAddonDirect(player, "BM\tMSG\tYou have none of those left.");
        return false;
    }
    Evolve(player, row, target, method);
    SendLearnOffer(player);
    return true;
}
