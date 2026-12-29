#include "BattlemonBall.h"
#include "BattlemonChat.h"
#include "BattlemonMgr.h"

#include "Bag.h"
#include "Chat.h"
#include "DatabaseEnv.h"
#include "Item.h"
#include "ObjectMgr.h"
#include "ItemScript.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringFormat.h"

#include <algorithm>

// Pokemon Eggs. An egg is a battlemon_egg row, either in an item (item_guid set, guid 0: the egg goes wherever the
// item goes, trade, mail or auction, and hatches in the bags of whoever walks with it) or in its trainer's Egg Box
// (guid set, item_guid 0: it waits there and does not hatch). Up to Battlemon.Breeding.MaxEggs are carried at a time
// when new ones arrive from a Breeding Pen or the Day Care; the rest go to the box (EGG_BOX_SIZE). The Battlemon
// window's EGG BOX page (UI/EggFrame.lua) moves them between the two.

namespace
{
void Tell(Player* player, std::string const& text)
{
    if (player && player->GetSession())
        ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
}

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
    // The bags empty themselves into digital storage, so an egg there is still carried.
    for (Item* item : player->GetDigitalInventory().Items())
        visit(item);
}

uint32 BoxedEggs(uint32 guid)
{
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT COUNT(*) FROM battlemon_egg WHERE guid = {} AND item_guid = 0", guid))
        return result->Fetch()[0].Get<uint32>();
    return 0;
}
}

std::vector<std::pair<Item*, uint32>> BattlemonMgr::CarriedEggs(Player* player)
{
    std::vector<std::pair<Item*, uint32>> out;
    std::string ids;
    std::vector<Item*> items;
    ForEachBagItem(player, [&](Item* item) {
        if (item->GetEntry() != BattlemonBall::EGG_ITEM_ENTRY)
            return;
        items.push_back(item);
        ids += (ids.empty() ? "" : ",") + std::to_string(item->GetGUID().GetCounter());
    });
    if (items.empty())
        return out;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT item_guid, id FROM battlemon_egg WHERE item_guid IN ({})", ids))
        do
        {
            uint32 const itemGuid = result->Fetch()[0].Get<uint32>();
            for (Item* item : items)
                if (item->GetGUID().GetCounter() == itemGuid)
                    out.emplace_back(item, result->Fetch()[1].Get<uint32>());
        } while (result->NextRow());
    return out;
}

void BattlemonMgr::DestroyEggItem(Player* player, Item* item)
{
    if (!player->GetDigitalInventory().Destroy(item->GetGUID().GetCounter()))
        player->DestroyItem(item->GetBagSlot(), item->GetSlot(), true);
}

uint32 BattlemonMgr::EggRoom(Player* player)
{
    uint32 const carried = player->GetItemCount(BattlemonBall::EGG_ITEM_ENTRY);
    uint32 const boxed = BoxedEggs(player->GetGUID().GetCounter());
    return (carried < _breedMaxEggs ? _breedMaxEggs - carried : 0)
        + (boxed < BattlemonBall::EGG_BOX_SIZE ? BattlemonBall::EGG_BOX_SIZE - boxed : 0);
}

void BattlemonMgr::PlaceEgg(Player* player, uint32 eggId)
{
    ItemPosCountVec dest;
    if (eggId && player->GetItemCount(BattlemonBall::EGG_ITEM_ENTRY) < _breedMaxEggs
        && player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, BattlemonBall::EGG_ITEM_ENTRY, 1) == EQUIP_ERR_OK)
        EggToBag(player, eggId);
}

bool BattlemonMgr::EggToBag(Player* player, uint32 eggId)
{
    uint32 const guid = player->GetGUID().GetCounter();
    if (!CharacterDatabase.Query("SELECT 1 FROM battlemon_egg WHERE id = {} AND guid = {} AND item_guid = 0", eggId,
                                 guid))
    {
        Tell(player, "That egg is not in your Egg Box.");
        return false;
    }
    if (!sObjectMgr->GetItemTemplate(BattlemonBall::EGG_ITEM_ENTRY))
    {
        Tell(player, "Egg items are not installed on this server.");
        return false;
    }
    ItemPosCountVec dest;
    if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, BattlemonBall::EGG_ITEM_ENTRY, 1) != EQUIP_ERR_OK)
    {
        Tell(player, "Your bags are full.");
        return false;
    }
    Item* item = player->StoreNewItem(dest, BattlemonBall::EGG_ITEM_ENTRY, true);
    if (!item)
        return false;
    item->SetEnchantment(PERM_ENCHANTMENT_SLOT, BattlemonBall::EGG_TAG_BASE + eggId, 0, 0);
    // The item and the egg move together, on the async connection item saves need (see CommitThen).
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    player->SaveInventoryAndGoldToDB(trans);
    trans->Append("UPDATE battlemon_egg SET guid = 0, item_guid = {} WHERE id = {} AND guid = {} AND item_guid = 0",
                  item->GetGUID().GetCounter(), eggId, guid);
    CommitThen(player, trans, [this](Player* p) { SendEggs(p); });
    return true;
}

bool BattlemonMgr::EggToBox(Player* player, uint32 eggId)
{
    uint32 const guid = player->GetGUID().GetCounter();
    if (BoxedEggs(guid) >= BattlemonBall::EGG_BOX_SIZE)
    {
        Tell(player, "Your Egg Box is full.");
        return false;
    }
    for (auto const& [item, id] : CarriedEggs(player))
    {
        if (id != eggId)
            continue;
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append("UPDATE battlemon_egg SET guid = {}, item_guid = 0 WHERE id = {} AND item_guid = {}", guid, eggId,
                      item->GetGUID().GetCounter());
        DestroyEggItem(player, item); // item is gone after this line
        player->SaveInventoryAndGoldToDB(trans);
        CommitThen(player, trans, [this](Player* p) { SendEggs(p); });
        return true;
    }
    Tell(player, "That egg is not in your bags.");
    return false;
}

// BM EGG <id> <steps left> <steps in all> <in bags 0/1> per egg, then BM EGGEND <carried> <carry limit> <boxed>
// <box size> <yards per step x100>; open: also BM EGGOPEN.
void BattlemonMgr::SendEggs(Player* player, bool open)
{
    uint32 const guid = player->GetGUID().GetCounter();
    std::vector<std::pair<Item*, uint32>> const carried = CarriedEggs(player);
    std::string ids;
    for (auto const& [item, id] : carried)
        ids += "," + std::to_string(id);
    uint32 boxed = 0;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT id, steps_left, GREATEST(steps_total, steps_left), item_guid FROM battlemon_egg "
            "WHERE (guid = {} AND item_guid = 0) OR id IN (0{}) ORDER BY item_guid = 0, id", guid, ids))
        do
        {
            Field* f = result->Fetch();
            bool const inBag = f[3].Get<uint32>() != 0;
            boxed += inBag ? 0 : 1;
            SendAddon(player, Acore::StringFormat("BM\tEGG\t{}\t{}\t{}\t{}", f[0].Get<uint32>(), f[1].Get<uint32>(),
                                                  f[2].Get<uint32>(), inBag ? 1 : 0));
        } while (result->NextRow());
    SendAddon(player, Acore::StringFormat("BM\tEGGEND\t{}\t{}\t{}\t{}\t{}", carried.size(), _breedMaxEggs, boxed,
                                          BattlemonBall::EGG_BOX_SIZE, uint32(_yardsPerStep * 100.0f + 0.5f)));
    if (open)
        SendAddon(player, "BM\tEGGOPEN");
}

// BM EGGINFO <id> <steps left> <steps in all> <yards per step x100>: an egg item's tooltip, wherever it is shown.
void BattlemonMgr::SendEggInfo(Player* player, uint32 eggId)
{
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT steps_left, GREATEST(steps_total, steps_left) FROM battlemon_egg WHERE id = {} AND item_guid <> 0",
            eggId))
        SendAddon(player, Acore::StringFormat("BM\tEGGINFO\t{}\t{}\t{}\t{}", eggId, result->Fetch()[0].Get<uint32>(),
                                              result->Fetch()[1].Get<uint32>(),
                                              uint32(_yardsPerStep * 100.0f + 0.5f)));
}

// Right-click on an egg: the Egg Box page, and how close the eggs are in chat.
class item_battlemon_egg : public ItemScript
{
public:
    item_battlemon_egg() : ItemScript("item_battlemon_egg") { }

    bool OnUse(Player* player, Item* /*item*/, SpellCastTargets const& /*targets*/) override
    {
        if (sBattlemonMgr->ShouldHandle(player))
        {
            sBattlemonMgr->SendEggs(player, true);
            sBattlemonMgr->DaycareHatch(player);
        }
        return true;
    }
};

void AddSC_battlemon_eggs()
{
    new item_battlemon_egg();
}
