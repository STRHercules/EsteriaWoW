#include "BattlemonBall.h"
#include "BattlemonChat.h"
#include "BattlemonFollower.h"
#include "BattlemonBattle.h"
#include "BattlemonMgr.h"
#include "BattlemonSql.h"

#include "Bag.h"
#include "Chat.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Item.h"
#include "ItemScript.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptMgr.h"

#include <algorithm>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace
{
void Tell(Player* player, char const* text)
{
    ChatHandler(player->GetSession()).SendSysMessage(std::string(BATTLEMON_CHAT_TAG) + text);
}
}

// Same refusals as the Center: nothing happens mid-battle, mid-duel or mid-combat.
bool BattlemonMgr::CanBoxAction(Player* player)
{
    if (!player || !ShouldHandle(player) || player->IsInCombat() || HasRemoteSession(player)
        || IsExternallyReserved(player->GetGUID()) || HasActiveEncounter(player))
    {
        if (player)
            Tell(player, "Finish your battle first.");
        return false;
    }
    return true;
}

std::vector<BattlemonOwned> BattlemonMgr::LoadBoxed(uint32 guid) const
{
    std::unordered_set<uint32> inParty;
    for (uint8 slot = 1; slot <= 6; ++slot)
        inParty.insert(PartyOwnedId(guid, slot));
    std::vector<BattlemonOwned> rows = LoadOwned(guid);
    rows.erase(std::remove_if(rows.begin(), rows.end(),
        [&](BattlemonOwned const& r) { return inParty.count(r.id) != 0; }), rows.end());
    return rows;
}

bool BattlemonMgr::SealPokemon(Player* player, uint32 ownedId)
{
    if (!CanBoxAction(player))
        return false;

    uint32 const guid = SessionLowGuid(player);
    BattlemonOwned const row = LoadOwnedById(ownedId);
    // Ownership comes from the database row, never from the client's idea of who owns what.
    if (!row.id || row.guid != guid)
    {
        Tell(player, "That Pokemon is not yours.");
        return false;
    }
    for (uint8 slot = 1; slot <= 6; ++slot)
    {
        if (PartyOwnedId(guid, slot) == ownedId)
        {
            Tell(player, "Take it out of your party first.");
            return false;
        }
    }

    // The ball it was caught in, holding this species; the old one-per-species ball when that is not installed.
    BattlemonBall::Origin const origin = LoadOrigin(row.id);
    BattlemonItemDef const* ballDef = GetItem(origin.ball);
    uint32 entry = BattlemonBall::PokemonEntry(ballDef ? ballDef->id : 0, row.speciesId, row.shiny);
    if (!entry || !sObjectMgr->GetItemTemplate(entry))
        entry = BattlemonBall::LegacyEntry(row.speciesId, row.shiny);
    if (!sObjectMgr->GetItemTemplate(entry))
    {
        Tell(player, "Poke Ball items for this Pokemon are not installed on this server.");
        return false;
    }
    ItemPosCountVec dest;
    if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, entry, 1) != EQUIP_ERR_OK)
    {
        Tell(player, "Your bags are full.");
        return false;
    }
    Item* item = player->StoreNewItem(dest, entry, true);
    if (!item)
        return false;
    if (sBattlemonFollower->Chosen(player) == ownedId)
        sBattlemonFollower->Choose(player, 0);
    // The tag that names this Pokemon in every link to the item, so any tooltip can ask for it (MONINFO).
    item->SetEnchantment(PERM_ENCHANTMENT_SLOT, BattlemonBall::TagEnchant(ownedId), 0, 0);

    // The item and the Pokemon move in one transaction: a crash can never leave a Pokemon
    // that belongs to nobody, or a ball with nothing in it.
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    player->SaveInventoryAndGoldToDB(trans);
    trans->Append("UPDATE battlemon_owned SET guid = 0 WHERE id = {} AND guid = {}", ownedId, guid);
    trans->Append("REPLACE INTO battlemon_ball_item (item_guid, owned_id) VALUES ({}, {})",
        item->GetGUID().GetCounter(), ownedId);
    CommitThen(player, trans, [this, guid](Player* p) { SendOwnedList(p, guid); });
    std::string const name = !row.nickname.empty() ? row.nickname
        : GetBattlemonForm(row.formId) ? GetBattlemonForm(row.formId)->name : "your Pokemon";
    SendAddon(player, "BM\tMSG\t" + name + " is back in its " + (ballDef ? ballDef->name : "Poke Ball")
                          + ". The ball is in your bags: trade, mail or auction it, or use it to take it back.");
    return true;
}

bool BattlemonMgr::UnsealPokemon(Player* player, Item* item)
{
    if (!CanBoxAction(player))
        return false;

    uint32 const itemGuid = item->GetGUID().GetCounter();
    QueryResult result = CharacterDatabase.Query(
        "SELECT owned_id FROM battlemon_ball_item WHERE item_guid = {}", itemGuid);
    if (!result)
    {
        Tell(player, "This Poke Ball is empty.");
        return false;
    }
    uint32 const ownedId = result->Fetch()[0].Get<uint32>();
    BattlemonOwned const row = LoadOwnedById(ownedId);
    // guid 0 is the only state a sealed Pokemon may be in; anything else means this ball is stale.
    if (!row.id || row.guid != 0)
    {
        Tell(player, "This Poke Ball is empty.");
        return false;
    }

    uint32 const guid = SessionLowGuid(player);
    EnsureAccount(guid);

    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = {} WHERE id = {} AND guid = 0", guid, ownedId);
    trans->Append("DELETE FROM battlemon_ball_item WHERE item_guid = {}", itemGuid);
    std::string const name = GetBattlemonForm(row.formId) ? GetBattlemonForm(row.formId)->name : "A Pokemon";
    player->DestroyItem(item->GetBagSlot(), item->GetSlot(), true); // item is gone after this line
    player->SaveInventoryAndGoldToDB(trans);
    CommitThen(player, trans, [this, guid](Player* p) { SendOwnedList(p, guid); });
    ChatHandler(player->GetSession()).PSendSysMessage(BATTLEMON_CHAT_TAG "{} was released into your collection.", name);
    return true;
}

BattlemonItemDef const* BattlemonMgr::GetItemById(uint32 id) const
{
    for (auto const& entry : _items)
        if (entry.second.id == id)
            return &entry.second;
    return nullptr;
}

BattlemonBall::Origin BattlemonMgr::LoadOrigin(uint32 ownedId) const
{
    BattlemonBall::Origin o;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT ball, ot_name, met_how, met_level, met_at, met_zone FROM battlemon_owned WHERE id = {}", ownedId))
    {
        Field* f = result->Fetch();
        o.ball = f[0].Get<std::string>();
        o.otName = f[1].Get<std::string>();
        o.metHow = f[2].Get<uint8>();
        o.metLevel = f[3].Get<uint8>();
        o.metAt = f[4].Get<uint32>();
        o.metZone = f[5].Get<uint32>();
    }
    if (o.ball.empty())
        o.ball = "POKEBALL";
    return o;
}

// BM ORIGIN id ball how level at zone: the summary's "Met" line.
void BattlemonMgr::SendOrigin(Player* player, uint32 ownedId, BattlemonBall::Origin const& o)
{
    std::string zone;
    if (AreaTableEntry const* area = o.metZone ? sAreaTableStore.LookupEntry(o.metZone) : nullptr)
        zone = area->area_name[0];
    std::replace(zone.begin(), zone.end(), '\t', ' ');
    SendAddon(player, Acore::StringFormat("BM\tORIGIN\t{}\t{}\t{}\t{}\t{}\t{}", ownedId, o.ball, uint32(o.metHow),
                                           o.metLevel, o.metAt, zone.empty() ? "-" : zone));
}

namespace
{
// Every item in the backpack and the four bags.
template <typename F>
void ForEachBagItem(Player* player, F&& visit)
{
    for (uint8 i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
        if (Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, i))
            visit(item);
    for (uint8 b = INVENTORY_SLOT_BAG_START; b < INVENTORY_SLOT_BAG_END; ++b)
        if (Bag* bag = player->GetBagByPos(b))
            for (uint32 j = 0; j < bag->GetBagSize(); ++j)
                if (Item* item = bag->GetItemByPos(static_cast<uint8>(j)))
                    visit(item);
}

bool IsBagItemEntry(uint32 entry)
{
    return entry >= BattlemonBall::BAG_ITEM_BASE && entry < BattlemonBall::BAG_ITEM_BASE + 1000;
}

// How many of `item` can go back into the Battlemon bag (it holds at most maxStack of each); def = its catalog item.
uint32 DepositCount(BattlemonMgr const& mgr, Item* item, uint32 guid, uint32 maxStack, BattlemonItemDef const*& def)
{
    def = IsBagItemEntry(item->GetEntry()) ? mgr.GetItemById(item->GetEntry() - BattlemonBall::BAG_ITEM_BASE) : nullptr;
    if (!def)
        return 0;
    uint32 const have = mgr.BagCount(guid, def->internalName);
    return have >= maxStack ? 0 : std::min(item->GetCount(), maxStack - have);
}
}

// Item saves are prepared statements that only exist on the async connection (committing them with
// DirectCommitTransaction crashes the server), so commit async and refresh the bag once it is written.
void BattlemonMgr::CommitThen(Player* player, CharacterDatabaseTransaction trans, std::function<void(Player*)> after)
{
    ObjectGuid const who = player->GetGUID();
    player->GetSession()->AddTransactionCallback(CharacterDatabase.AsyncCommitTransaction(trans))
        .AfterComplete([who, after = std::move(after)](bool /*success*/) {
            if (Player* p = ObjectAccessor::FindPlayer(who))
                after(p);
        });
}

void BattlemonMgr::WithdrawBagItem(Player* player, std::string const& internal, uint32 count)
{
    if (!CanBoxAction(player))
        return;
    BattlemonItemDef const* def = GetItem(internal);
    uint32 const entry = def ? BattlemonBall::BagItemEntry(def->id) : 0;
    if (!entry || !sObjectMgr->GetItemTemplate(entry))
    {
        Tell(player, "That item has no WoW item on this server yet.");
        return;
    }
    uint32 const guid = SessionLowGuid(player);
    count = std::min(count, BagCount(guid, internal));
    if (!count)
        return;
    // As many as fit; the rest stay in the Battlemon bag.
    ItemPosCountVec dest;
    uint32 noSpace = 0;
    if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, entry, count, &noSpace) != EQUIP_ERR_OK)
        count -= std::min(count, noSpace);
    if (!count || dest.empty())
    {
        Tell(player, "Your bags are full.");
        return;
    }
    Item* item = player->StoreNewItem(dest, entry, true);
    if (!item)
        return;
    // The bag and the WoW inventory change in one transaction, so a crash cannot leave the items in both.
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_bag SET count = count - {} WHERE guid = {} AND item_internal_name = {} AND count >= {}",
                  count, guid, SqlQuote(internal), count);
    trans->Append("DELETE FROM battlemon_bag WHERE guid = {} AND item_internal_name = {} AND count = 0",
                  guid, SqlQuote(internal));
    player->SaveInventoryAndGoldToDB(trans);
    CommitThen(player, trans, [this, guid](Player* p) { SendBag(p, guid); });
    SendAddon(player, Acore::StringFormat("BM\tMSG\t{} x{} moved to your WoW bags.", def->name, count));
}

// Takes `item` back into the Battlemon bag (all of it, or what fits); false when it is not a bag item.
bool BattlemonMgr::DepositBagItem(Player* player, Item* item)
{
    if (!CanBoxAction(player))
        return false;
    uint32 const guid = SessionLowGuid(player);
    EnsureAccount(guid);
    BattlemonItemDef const* def = nullptr;
    uint32 const count = DepositCount(*this, item, guid, _bagMaxStack, def);
    if (!def)
        return false;
    if (!count)
    {
        Tell(player, "Your Battlemon bag is full of those.");
        return true;
    }
    uint32 taken = count;
    player->DestroyItemCount(item, taken, true); // item may be gone after this line
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("INSERT INTO battlemon_bag (guid, item_internal_name, count) VALUES ({}, {}, {}) "
                  "ON DUPLICATE KEY UPDATE count = count + {}", guid, SqlQuote(def->internalName), count, count);
    player->SaveInventoryAndGoldToDB(trans);
    CommitThen(player, trans, [this, guid](Player* p) { SendBag(p, guid); });
    SendAddon(player, Acore::StringFormat("BM\tMSG\t{} x{} put in your Battlemon bag.", def->name, count));
    return true;
}

void BattlemonMgr::DepositAllBagItems(Player* player)
{
    if (!CanBoxAction(player))
        return;
    std::vector<Item*> items;
    ForEachBagItem(player, [&](Item* item) {
        if (IsBagItemEntry(item->GetEntry()))
            items.push_back(item);
    });
    if (items.empty())
    {
        Tell(player, "There are no Battlemon items in your WoW bags.");
        return;
    }
    uint32 const guid = SessionLowGuid(player);
    EnsureAccount(guid);
    uint32 moved = 0;
    std::unordered_map<std::string, uint32> added; // per item, what this call has queued so far
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    for (Item* item : items)
    {
        BattlemonItemDef const* def = nullptr;
        uint32 count = DepositCount(*this, item, guid, _bagMaxStack, def);
        if (!def)
            continue;
        uint32& queued = added[def->internalName];
        uint32 const have = BagCount(guid, def->internalName) + queued;
        count = have >= _bagMaxStack ? 0 : std::min(item->GetCount(), _bagMaxStack - have);
        if (!count)
            continue;
        uint32 taken = count;
        player->DestroyItemCount(item, taken, true);
        trans->Append("INSERT INTO battlemon_bag (guid, item_internal_name, count) VALUES ({}, {}, {}) "
                      "ON DUPLICATE KEY UPDATE count = count + {}", guid, SqlQuote(def->internalName), count, count);
        queued += count;
        moved += count;
    }
    player->SaveInventoryAndGoldToDB(trans);
    CommitThen(player, trans, [this, guid](Player* p) { SendBag(p, guid); });
    SendAddon(player, moved ? Acore::StringFormat("BM\tMSG\t{} item(s) put in your Battlemon bag.", moved)
                            : std::string("BM\tMSG\tYour Battlemon bag is full of those."));
}

// MONINFO: everything about a sealed Pokemon, for the ball's tooltip wherever it is shown (bags, bank, trade, mail,
// auction house, chat links). Only Pokemon sealed in a ball (guid 0) answer, never one in someone's collection.
// BM MON1 id formId shiny level gender nature ability held ot nick
// BM MON2 id hp atk def spa spd spe, then the six IVs and the six EVs
// BM MON3 id ball metHow metLevel metAt move1-4 friendship
void BattlemonMgr::SendSealedMon(Player* player, uint32 ownedId)
{
    BattlemonOwned const row = LoadOwnedById(ownedId);
    BattlemonSpecies const* sp = GetSpecies(row.speciesId);
    if (!row.id || row.guid != 0 || !sp
        || !CharacterDatabase.Query("SELECT 1 FROM battlemon_ball_item WHERE owned_id = {}", row.id))
        return;
    BattlemonBall::Origin const o = LoadOrigin(row.id);
    auto clean = [](std::string text) {
        std::replace(text.begin(), text.end(), '\t', ' ');
        return text.empty() ? std::string("-") : text;
    };
    SendAddon(player, Acore::StringFormat("BM\tMON1\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", row.id, row.formId,
                                           row.shiny ? 1 : 0, row.level, std::string(1, row.gender),
                                           uint32(row.ind.nature), BmPickAbility(sp, row.ind.abilitySlot),
                                           clean(row.heldItem), clean(o.otName), clean(row.nickname)));
    using namespace BattlemonStats;
    uint32 const base[Stat::COUNT] = { sp->hp, sp->atk, sp->def, sp->spa, sp->spd, sp->spe };
    std::string stats;
    for (uint8 i = 0; i < Stat::COUNT; ++i)
        stats += "\t" + std::to_string(Calc(base[i], row.level, row.ind, i));
    for (uint8 i = 0; i < Stat::COUNT; ++i)
        stats += "\t" + std::to_string(uint32(row.ind.iv[i]));
    for (uint8 i = 0; i < Stat::COUNT; ++i)
        stats += "\t" + std::to_string(uint32(row.ind.ev[i]));
    SendAddon(player, "BM\tMON2\t" + std::to_string(row.id) + stats);
    SendAddon(player, Acore::StringFormat("BM\tMON3\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", row.id, o.ball,
                                           uint32(o.metHow), o.metLevel, o.metAt, clean(row.move[0]),
                                           clean(row.move[1]), clean(row.move[2]), clean(row.move[3]),
                                           uint32(row.ind.friendship)));
}

// Right-click on a bag item: it goes back into the Battlemon bag. A ball with a wild Pokemon targeted is thrown at
// it instead (the overworld catch, as /bm throw).
class item_battlemon_bag : public ItemScript
{
public:
    item_battlemon_bag() : ItemScript("item_battlemon_bag") { }

    bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
    {
        BattlemonItemDef const* def = IsBagItemEntry(item->GetEntry())
            ? sBattlemonMgr->GetItemById(item->GetEntry() - BattlemonBall::BAG_ITEM_BASE) : nullptr;
        if (def && def->battleUse == "OnFoe" && sBattlemonMgr->TargetsWildPokemon(player))
        {
            sBattlemonMgr->ThrowOverworld(player, def->internalName, item);
            return true;
        }
        // A rod in the WoW bags fishes as it is; rods are never used up.
        if (def && (def->internalName == "OLDROD" || def->internalName == "GOODROD" || def->internalName == "SUPERROD"))
        {
            sBattlemonMgr->FishWithRod(player, def->internalName, true);
            return true;
        }
        if (!sBattlemonMgr->DepositBagItem(player, item))
            player->SendEquipError(EQUIP_ERR_CANT_DO_RIGHT_NOW, item, nullptr);
        return true;
    }
};

// Right-click on a ball. Always claims the use so the placeholder spell on the template never casts.
class item_battlemon_ball : public ItemScript
{
public:
    item_battlemon_ball() : ItemScript("item_battlemon_ball") { }

    bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
    {
        if (!sBattlemonMgr->UnsealPokemon(player, item))
            player->SendEquipError(EQUIP_ERR_CANT_DO_RIGHT_NOW, item, nullptr);
        return true;
    }
};

void AddSC_battlemon_ball()
{
    new item_battlemon_ball();
    new item_battlemon_bag();
}
