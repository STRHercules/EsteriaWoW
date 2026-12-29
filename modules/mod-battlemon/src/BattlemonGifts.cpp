#include "BattlemonBall.h"
#include "BattlemonChat.h"
#include "BattlemonDexNav.h"
#include "BattlemonMgr.h"
#include "BattlemonSpawns.h"
#include "BattlemonSql.h"

#include "Chat.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptedGossip.h"
#include "StringFormat.h"

#include <algorithm>

// Gifts, in-game trades and milestone rewards (src/BattlemonGifts.cpp).
//  - Gift trainers: one roaming trainer in ten (spawn id % 10 == 3) gives each character one Pokemon, the classic
//    gifts of the games (a Togepi egg, an Eevee, a Lapras...), chosen by the spawn so each has its own.
//  - Traders: one in ten (spawn id % 10 == 7) wants a Pokemon that lives in its zone and offers another for it; both
//    change every day. Its Pokemon carries the trader's name as original trainer, so it gets the traded EXP boost.
//  - Milestones: distinct species caught pay out once each (10, 25, 50 ... 300); 50 gives the DexNav.

namespace
{
constexpr uint32 SENDER_GIFT = 7001;       // action: unused
constexpr uint32 SENDER_TRADE_LIST = 7002; // action: page
constexpr uint32 SENDER_TRADE_PICK = 7003; // action: battlemon_owned.id given
constexpr uint32 NPC_OT = 0xFFFFFFF0u;     // an original trainer id no character has: the trader

struct Gift
{
    uint32 species;
    uint32 level; // 0: an egg
};

// The games' gift Pokemon.
constexpr Gift GIFTS[] = {
    { 175, 0 },  { 133, 20 }, { 131, 25 }, { 351, 25 }, { 137, 20 }, { 106, 25 }, { 107, 25 }, { 147, 15 },
    { 447, 0 },  { 636, 0 },  { 374, 20 }, { 213, 15 }, { 129, 5 },  { 442, 25 }, { 570, 20 }, { 479, 20 },
    { 440, 0 },  { 633, 20 }, { 138, 20 }, { 140, 20 }, { 142, 25 }, { 1, 10 },   { 4, 10 },   { 7, 10 },
    { 25, 10 },  { 152, 10 }, { 155, 10 }, { 158, 10 }, { 236, 15 }, { 438, 0 },
};

struct Milestone
{
    uint32 species;     // distinct species caught
    char const* item;   // Battlemon bag item ("" none)
    uint32 count;
    bool dexNav;
};

constexpr Milestone MILESTONES[] = {
    { 10, "GREATBALL", 10, false }, { 25, "ULTRABALL", 10, false }, { 50, "TIMERBALL", 5, true },
    { 75, "RARECANDY", 3, false },  { 100, "MASTERBALL", 1, false }, { 150, "RARECANDY", 5, false },
    { 200, "MASTERBALL", 1, false }, { 300, "MASTERBALL", 2, false },
};

void Tell(Player* player, std::string const& text)
{
    ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
}

uint32 Today()
{
    return static_cast<uint32>(GameTime::GetGameTime().count() / DAY);
}

uint32 Mix(uint32 a, uint32 b)
{
    uint32 h = a * 2654435761u ^ (b + 0x9E3779B9u + (a << 6) + (a >> 2));
    h ^= h >> 16;
    h *= 0x45d9f3bu;
    return h ^ (h >> 16);
}

uint32 Role(Creature* creature)
{
    return creature->GetSpawnId() % 10;
}
}

BattlemonForm const* BattlemonMgr::BaseFormOf(uint32 speciesId) const
{
    BattlemonForm const* best = nullptr;
    for (uint32 formId : _formIds)
        if (BattlemonForm const* f = GetBattlemonForm(formId))
            if (f->speciesId == speciesId && f->variant.empty() && (!best || f->id < best->id))
                best = f;
    return best;
}

uint32 BattlemonMgr::SpeciesCaught(uint32 guid)
{
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT COUNT(DISTINCT species_id) FROM battlemon_owned WHERE guid = {0} OR ot_guid = {0}", guid))
        return result->Fetch()[0].Get<uint32>();
    return 0;
}

void BattlemonMgr::CheckMilestones(Player* player)
{
    uint32 const guid = player->GetGUID().GetCounter();
    uint32 const caught = SpeciesCaught(guid);
    for (Milestone const& m : MILESTONES)
    {
        if (caught < m.species)
            break;
        if (CharacterDatabase.Query("SELECT 1 FROM battlemon_milestone WHERE guid = {} AND milestone = {}", guid,
                                    m.species))
            continue;
        CharacterDatabase.DirectExecute("INSERT IGNORE INTO battlemon_milestone (guid, milestone, at) VALUES ({}, {}, {})",
                                        guid, m.species, NowSeconds());
        std::string reward;
        if (*m.item && GetItem(m.item))
        {
            BagAdd(guid, m.item, m.count);
            reward = Acore::StringFormat("{} x{}", GetItem(m.item)->name, m.count);
        }
        if (m.dexNav && sObjectMgr->GetItemTemplate(BattlemonDexNav::ITEM_ENTRY)
            && !player->HasItemCount(BattlemonDexNav::ITEM_ENTRY, 1, true))
        {
            player->AddItem(BattlemonDexNav::ITEM_ENTRY, 1);
            reward += (reward.empty() ? "" : " and ") + std::string("the DexNav");
        }
        SendBag(player, guid);
        SendAddon(player, Acore::StringFormat("BM\tMSG\t|cffe8c46bMilestone!|r {} species caught. You received {}.",
                                              m.species, reward.empty() ? std::string("a pat on the back") : reward));
    }
}

bool BattlemonMgr::DexNavUnlocked(uint32 guid)
{
    return CharacterDatabase.Query("SELECT 1 FROM battlemon_milestone WHERE guid = {} AND milestone = 50", guid)
        || SpeciesCaught(guid) >= 50;
}

// The gift egg: the baby rolled as a Day Care egg would be, without parents.
uint32 BattlemonMgr::MakeGiftEgg(uint32 guid, uint32 speciesId)
{
    BattlemonSpecies const* sp = GetSpecies(speciesId);
    BattlemonForm const* form = BaseFormOf(speciesId);
    if (!sp || !form)
        return 0;
    BattlemonStats::Individual const ind = RollIndividual(sp);
    std::vector<std::string> moves = PickMoves(speciesId, 1, form->id);
    moves.resize(4);
    bool const shiny = RollShinyRolls(1 + (HasShinyCharm(guid) ? 2 : 0));
    uint32 const steps = std::max<uint32>(1, uint32(uint64(std::max<uint32>(sp->hatchSteps, 256)) * _hatchTimePercent / 100));
    CharacterDatabase.DirectExecute(
        "INSERT INTO battlemon_egg (guid, species_id, form_id, shiny, gender, iv_hp, iv_atk, iv_def, iv_spa, iv_spd, "
        "iv_spe, nature, ability_slot, move1, move2, move3, move4, hatch_at, steps_left, steps_total) VALUES ({}, {}, "
        "{}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {})",
        guid, speciesId, form->id, shiny ? 1 : 0, SqlQuote(std::string(1, RollGender(sp->genderRatio))), ind.iv[0],
        ind.iv[1], ind.iv[2], ind.iv[3], ind.iv[4], ind.iv[5], ind.nature, ind.abilitySlot, SqlQuote(moves[0]),
        SqlQuote(moves[1]), SqlQuote(moves[2]), SqlQuote(moves[3]), NowSeconds(), steps, steps);
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT MAX(id) FROM battlemon_egg WHERE guid = {} AND item_guid = 0", guid))
        if (!result->Fetch()[0].IsNull())
            return result->Fetch()[0].Get<uint32>();
    return 0;
}

// The trader's two Pokemon today: what it wants (from its own zone) and what it offers (any ordinary species).
void BattlemonMgr::TraderOffer(Creature* creature, uint32& wanted, uint32& offered)
{
    wanted = offered = 0;
    uint32 const seed = Mix(creature->GetSpawnId(), Today());
    auto const odds = sBattlemonSpawns->SpeciesOdds(creature->GetZoneId(),
                                                    sBattlemonSpawns->LevelHint(creature->GetZoneId()), nullptr);
    if (!odds.empty())
        wanted = odds[seed % std::min<size_t>(odds.size(), 12)].first; // one of the zone's common ones
    if (!_normalFormIds.empty())
        for (uint32 i = 0; i < 16 && !offered; ++i)
        {
            BattlemonForm const* f = GetBattlemonForm(_normalFormIds[Mix(seed, i) % _normalFormIds.size()]);
            if (f && f->variant.empty() && f->speciesId != wanted && BaseFormOf(f->speciesId) == f)
                offered = f->speciesId;
        }
}

void BattlemonMgr::AddNpcExtras(Player* player, Creature* creature)
{
    TrainerDef const* def = GetTrainer(creature->GetEntry());
    if (!def || def->kind != TRAINER_ROAMING)
        return;
    uint32 const guid = player->GetGUID().GetCounter();
    if (Role(creature) == 3)
    {
        Gift const& gift = GIFTS[(creature->GetSpawnId() / 10) % std::size(GIFTS)];
        BattlemonSpecies const* sp = GetSpecies(gift.species);
        if (sp && !CharacterDatabase.Query("SELECT 1 FROM battlemon_npc_gift WHERE guid = {} AND spawn_id = {}", guid,
                                           creature->GetSpawnId()))
            AddGossipItemFor(player, GOSSIP_ICON_TALK, gift.level ? "I'd like to raise your " + sp->name + "."
                                                                  : "I'll look after the egg you found.",
                             SENDER_GIFT, 0);
    }
    else if (Role(creature) == 7)
    {
        uint32 wanted = 0, offered = 0;
        TraderOffer(creature, wanted, offered);
        BattlemonSpecies const* w = GetSpecies(wanted);
        BattlemonSpecies const* o = GetSpecies(offered);
        if (w && o && !CharacterDatabase.Query(
                "SELECT 1 FROM battlemon_npc_trade WHERE guid = {} AND spawn_id = {} AND day = {}", guid,
                creature->GetSpawnId(), Today()))
            AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, "Trade: my " + w->name + " for your " + o->name + ".",
                             SENDER_TRADE_LIST, 0);
    }
}

bool BattlemonMgr::NpcExtraSelect(Player* player, Creature* creature, uint32 sender, uint32 action)
{
    if (sender < SENDER_GIFT || sender > SENDER_TRADE_PICK)
        return false;
    TrainerDef const* def = GetTrainer(creature->GetEntry());
    if (!def || def->kind != TRAINER_ROAMING || !CanBoxAction(player))
    {
        CloseGossipMenuFor(player);
        return true;
    }
    uint32 const guid = player->GetGUID().GetCounter();
    std::string const npc = creature->GetName();
    if (sender == SENDER_GIFT && Role(creature) == 3)
    {
        CloseGossipMenuFor(player);
        Gift const& gift = GIFTS[(creature->GetSpawnId() / 10) % std::size(GIFTS)];
        if (CharacterDatabase.Query("SELECT 1 FROM battlemon_npc_gift WHERE guid = {} AND spawn_id = {}", guid,
                                    creature->GetSpawnId()))
            return true;
        BattlemonForm const* form = BaseFormOf(gift.species);
        if (!form)
            return true;
        if (!gift.level)
        {
            if (!EggRoom(player))
            {
                Tell(player, "Your bags and Egg Box are full of eggs. Make room and come back.");
                return true;
            }
            PlaceEgg(player, MakeGiftEgg(guid, gift.species));
            SendEggs(player);
            Tell(player, npc + " gave you an egg. It's in your bags or your Egg Box.");
        }
        else
        {
            uint32 const ownedId = AdminGiveMon(guid, *form, gift.level, RollShinyRolls(1));
            if (!ownedId)
                return true;
            CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET met_how = {} WHERE id = {}",
                                            uint32(BattlemonBall::MET_GIFT), ownedId);
            SyncCollection(player);
            Tell(player, npc + " gave you " + form->name + "! Take good care of it.");
        }
        CharacterDatabase.DirectExecute("INSERT IGNORE INTO battlemon_npc_gift (guid, spawn_id, at) VALUES ({}, {}, {})",
                                        guid, creature->GetSpawnId(), NowSeconds());
        CheckMilestones(player);
        return true;
    }
    if (Role(creature) != 7)
    {
        CloseGossipMenuFor(player);
        return true;
    }
    uint32 wanted = 0, offered = 0;
    TraderOffer(creature, wanted, offered);
    BattlemonForm const* give = BaseFormOf(offered);
    if (!give || CharacterDatabase.Query("SELECT 1 FROM battlemon_npc_trade WHERE guid = {} AND spawn_id = {} AND day = {}",
                                         guid, creature->GetSpawnId(), Today()))
    {
        CloseGossipMenuFor(player);
        return true;
    }
    if (sender == SENDER_TRADE_LIST)
    {
        // Your Pokemon of the wanted species, in the boxes (party members stay with you).
        ClearGossipMenuFor(player);
        uint32 shown = 0;
        for (BattlemonOwned const& row : LoadBoxed(guid))
            if (row.speciesId == wanted && shown < 12)
            {
                ++shown;
                BattlemonForm const* f = GetBattlemonForm(row.formId);
                std::string const label = Acore::StringFormat("Lv.{} {}{}", row.level, row.shiny ? "Shiny " : "",
                                                              !row.nickname.empty() ? row.nickname : f ? f->name : "?");
                AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, label, SENDER_TRADE_PICK, row.id,
                                 "Trade " + label + " for " + npc + "'s " + give->name + "?", 0, false);
            }
        if (!shown)
        {
            BattlemonSpecies const* w = GetSpecies(wanted);
            creature->Whisper(Acore::StringFormat("You don't have a {} in your boxes. Catch one around here and come back "
                                                  "today!", w ? w->name : "Pokemon"), LANG_UNIVERSAL, player);
            CloseGossipMenuFor(player);
            return true;
        }
        SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, creature->GetGUID());
        return true;
    }
    CloseGossipMenuFor(player);
    BattlemonOwned const mine = LoadOwnedById(action);
    if (!mine.id || mine.guid != guid || mine.speciesId != wanted)
        return true;
    for (uint8 slot = 1; slot <= 6; ++slot)
        if (PartyOwnedId(guid, slot) == mine.id)
            return true;
    // Its Pokemon comes at the level of yours, with the trader as its original trainer.
    BattlemonSpecies const* s = GetSpecies(offered);
    BattlemonOwned row;
    row.guid = guid;
    row.formId = give->id;
    row.speciesId = offered;
    row.sprite = give->sprite;
    row.level = std::max<uint32>(mine.level, 1);
    row.exp = ExpAtLevel(s ? s->growthRate : "", row.level);
    row.gender = RollGender(s ? s->genderRatio : "Female50Percent");
    std::vector<std::string> const moves = PickMoves(offered, row.level, give->id);
    for (size_t i = 0; i < 4 && i < moves.size(); ++i)
        row.move[i] = moves[i];
    row.ind = RollIndividual(s);
    row.ind.otGuid = NPC_OT;
    row.metHow = BattlemonBall::MET_GIFT;
    row.hp = MaxHpFor(row);
    uint32 const newId = InsertOwned(row);
    if (!newId)
        return true;
    std::string otName = npc;
    CharacterDatabase.EscapeString(otName);
    CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET ot_name = '{}' WHERE id = {}", otName, newId);
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_owned WHERE id = {} AND guid = {}", mine.id, guid);
    CharacterDatabase.DirectExecute("INSERT IGNORE INTO battlemon_npc_trade (guid, spawn_id, day) VALUES ({}, {}, {})",
                                    guid, creature->GetSpawnId(), Today());
    SyncCollection(player);
    creature->Whisper("Thanks! Look after my " + give->name + " for me.", LANG_UNIVERSAL, player);
    Tell(player, "You traded your " + (GetBattlemonForm(mine.formId) ? GetBattlemonForm(mine.formId)->name
                                                                    : std::string("Pokemon"))
                     + " for " + npc + "'s " + give->name + ".");
    CheckMilestones(player);
    return true;
}
