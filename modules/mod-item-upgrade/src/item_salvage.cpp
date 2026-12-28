/*
 * See item_salvage.h.
 */

#include "item_salvage.h"
#include "Bag.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Item.h"
#include "ItemIdentity.h"
#include "Log.h"
#include "Mail.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "QuestDef.h"
#include "Random.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "World.h"
#include <mutex>
#include <unordered_set>
#include <vector>

namespace
{
    // Written once at startup, read only afterwards.
    std::unordered_map<uint32, ItemSalvage::Materials> Recipes; // crafted item -> materials it can return
    std::unordered_set<uint32> Excluded;                        // quest rewards and items a vendor sells for gold
    std::unordered_set<uint32> Devices;                         // made by engineers, neither weapon nor armor

    std::vector<ItemSalvage::Exhibit> Exhibits;     // oldest first
    std::mutex ExhibitsLock;                        // maps update on several threads

    ItemSalvage::Materials GetReagents(SpellInfo const& spell, uint32 made)
    {
        ItemSalvage::Materials reagents;
        for (uint8 i = 0; i < MAX_SPELL_REAGENTS; ++i)
            if (spell.Reagent[i] > 0 && spell.ReagentCount[i] > 0)
                reagents[uint32(spell.Reagent[i])] += spell.ReagentCount[i];

        for (auto& [entry, count] : reagents)
            count /= made;

        return reagents;
    }

    // Nothing else, such as a trade, a refund or a loot window, has a claim on it.
    bool IsLoose(Player const& player, Item const& item)
    {
        return !item.IsEquipped() && !item.IsNotEmptyBag() && !item.IsRefundable() && !item.IsBOPTradable() &&
            !item.IsWrapped() && !item.IsInTrade() && !item.m_lootGenerated && item.GetState() != ITEM_REMOVED &&
            item.GetGUID() != player.GetLootGUID() && !item.GetTemplate()->HasFlag(ITEM_FLAG_NO_USER_DESTROY);
    }

    bool CanDonate(Player const& player, Item const& item)
    {
        return item.GetIdentityId() && item.GetCount() == 1 && IsLoose(player, item);
    }

    // Why this item cannot be salvaged is not explained: the list only shows what can be.
    bool CanSalvage(Player const& player, Item const& item)
    {
        ItemTemplate const* proto = item.GetTemplate();
        bool const isGear = (proto->Class == ITEM_CLASS_WEAPON || proto->Class == ITEM_CLASS_ARMOR) &&
            item.GetCount() == 1 && item.GetMaxStackCount() == 1;
        if ((!isGear && !Devices.contains(proto->ItemId)) || proto->Quality > ITEM_QUALITY_EPIC ||
            proto->Duration || proto->HasFlag(ITEM_FLAG_CONJURED))
            return false;

        // Nothing for what stays bound, bound already or not yet.
        if (proto->GetEffectiveBonding() != NO_BIND || item.IsSoulBound() || item.IsBoundByEnchant() ||
            item.IsBoundAccountWide())
            return false;

        if (!IsLoose(player, item) || Excluded.contains(proto->ItemId))
            return false;

        auto const recipe = Recipes.find(proto->ItemId);
        return recipe != Recipes.end() ? !recipe->second.empty() :
            ItemSalvage::RelicDust(proto->Quality, proto->ItemLevel) > 0;
    }

    template <typename Check>
    std::vector<Item*> GetCarried(Player& player, Check check)
    {
        std::vector<Item*> items;
        auto const add = [&](Item* item)
        {
            if (item && check(player, *item))
                items.push_back(item);
        };

        for (Item* item : player.GetDigitalInventory().Items())
            add(item);
        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
            add(player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
        for (uint8 slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
            if (Bag const* bag = player.GetBagByPos(slot))
                for (uint32 inside = 0; inside < bag->GetBagSize(); ++inside)
                    add(bag->GetItemByPos(inside));

        return items;
    }

    // The item can move while the confirmation is open, so it must still be among those that were offered.
    Item* FindToDestroy(Player& player, uint32 itemGuid, bool (*check)(Player const&, Item const&))
    {
        if (!player.IsAlive() || player.IsInCombat() || player.GetTradeData() || player.IsNonMeleeSpellCast(false) ||
            player.GetDigitalInventory().Failed())
            return nullptr;

        std::vector<Item*> const found = GetCarried(player, [&](Player const& owner, Item const& item)
        {
            return item.GetGUID().GetCounter() == itemGuid && check(owner, item);
        });
        return found.empty() ? nullptr : found.front();
    }

    // One of its stack. DestroyItem does not reach digital storage.
    void DestroyOne(Player& player, Item* item)
    {
        if (Player::IsInventoryPos(item->GetPos()) && player.GetItemByPos(item->GetPos()) == item)
        {
            uint32 count = 1;
            player.DestroyItemCount(item, count, true);
        }
        else if (item->GetCount() == 1)
            player.GetDigitalInventory().Destroy(item->GetGUID().GetCounter());
        else    // devices, all alike, so any stack of them will do
            player.GetDigitalInventory().Consume(item->GetEntry(), 1);
    }

    // The gems in its sockets, except those that would stay bound.
    void AddGems(Item const& item, ItemSalvage::Materials& returned)
    {
        for (uint8 slot = SOCK_ENCHANTMENT_SLOT; slot < SOCK_ENCHANTMENT_SLOT + MAX_GEM_SOCKETS; ++slot)
        {
            SpellItemEnchantmentEntry const* enchant =
                sSpellItemEnchantmentStore.LookupEntry(item.GetEnchantmentId(EnchantmentSlot(slot)));
            ItemTemplate const* gem = enchant ? sObjectMgr->GetItemTemplate(enchant->GemID) : nullptr;
            if (gem && gem->GetEffectiveBonding() == NO_BIND)
                ++returned[gem->ItemId];
        }
    }

    void LoadExhibits()
    {
        std::lock_guard guard(ExhibitsLock);
        Exhibits.clear();
        if (QueryResult result = CharacterDatabase.Query("SELECT `identity_id`, `guid` FROM `item_identity_log` "
            "WHERE `event` = {} ORDER BY `id`", uint32(ItemIdentityEvent::Donated)))
            do
            {
                Field const* fields = result->Fetch();
                Exhibits.push_back({ fields[0].Get<uint32>(), fields[1].Get<uint32>() });
            } while (result->NextRow());
    }

    // Player::AddItem would mail what does not fit in a transaction of its own.
    void Deliver(Player& player, uint32 entry, uint32 count, CharacterDatabaseTransaction trans)
    {
        ItemPosCountVec dest;
        if (player.CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, entry, count) == EQUIP_ERR_OK)
        {
            player.SendNewItem(player.StoreNewItem(dest, entry, true), count, true, false);
            return;
        }

        if (Item* item = Item::CreateItem(entry, count, &player))
        {
            if (player.GetDigitalInventory().Store(item))
                return;

            item->SaveToDB(trans);
            MailDraft("Salvaged materials", "You could not carry these.")
                .AddItem(item)
                .SendMailTo(trans, MailReceiver(&player), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM),
                    MAIL_CHECK_MASK_COPIED);
        }
    }
}

void ItemSalvage::Load()
{
    LoadExhibits();
    Recipes.clear();
    Excluded.clear();
    Devices.clear();
    if (!IsOpen())
        return;

    for (uint32 i = 0; i < sSkillLineAbilityStore.GetNumRows(); ++i)
    {
        SkillLineAbilityEntry const* ability = sSkillLineAbilityStore.LookupEntry(i);
        SpellInfo const* spell = ability ? sSpellMgr->GetSpellInfo(ability->Spell) : nullptr;
        if (!spell)
            continue;

        for (SpellEffectInfo const& effect : spell->Effects)
        {
            if (!effect.ItemType ||
                (effect.Effect != SPELL_EFFECT_CREATE_ITEM && effect.Effect != SPELL_EFFECT_CREATE_ITEM_2))
                continue;

            Materials const reagents = GetReagents(*spell, uint32(std::max(1, effect.CalcValue())));
            if (reagents.empty())
                continue;

            ItemTemplate const* made = sObjectMgr->GetItemTemplate(effect.ItemType);
            if (made && ability->SkillLine == SKILL_ENGINEERING && made->Class == ITEM_CLASS_TRADE_GOODS &&
                made->SubClass == ITEM_SUBCLASS_DEVICES)
                Devices.insert(made->ItemId);

            auto const [recipe, isNew] = Recipes.try_emplace(effect.ItemType, reagents);
            if (!isNew)
                KeepCommon(recipe->second, reagents);
        }
    }

    for (auto const& [id, quest] : sObjectMgr->GetQuestTemplates())
    {
        Excluded.insert(std::begin(quest->RewardItemId), std::end(quest->RewardItemId));
        Excluded.insert(std::begin(quest->RewardChoiceItemId), std::end(quest->RewardChoiceItemId));
    }

    if (QueryResult result = WorldDatabase.Query("SELECT `entry` FROM `item_template` WHERE "
        "`entry` IN (SELECT `item` FROM `npc_vendor` WHERE `ExtendedCost` = 0) OR "
        "`entry` IN (SELECT `item` FROM `game_event_npc_vendor` WHERE `ExtendedCost` = 0)"))
        do
        {
            Excluded.insert(result->Fetch()[0].Get<uint32>());
        } while (result->NextRow());

    LOG_INFO("server.loading", ">> Loaded salvage: {} crafted items, {} excluded", Recipes.size(), Excluded.size());
}

bool ItemSalvage::IsOpen()
{
    return sWorld->getIntConfig(CONFIG_ESTERIA_ITEMS_FREE_TRADE) != ITEM_FREE_TRADE_OFF;
}

std::vector<Item*> ItemSalvage::GetSalvageable(Player& player)
{
    return IsOpen() ? GetCarried(player, CanSalvage) : std::vector<Item*>();
}

std::vector<Item*> ItemSalvage::GetDonatable(Player& player)
{
    return GetCarried(player, CanDonate);
}

uint32 ItemSalvage::GetDust(Item const& item)
{
    ItemTemplate const* proto = item.GetTemplate();
    return Recipes.contains(proto->ItemId) ? 0 : RelicDust(proto->Quality, proto->ItemLevel);
}

std::string ItemSalvage::Salvage(Player& player, uint32 itemGuid, bool atCurator, Materials& returned)
{
    Item* item = IsOpen() ? FindToDestroy(player, itemGuid, CanSalvage) : nullptr;
    if (!item)
        return "That item cannot be salvaged now.";

    ItemTemplate const* proto = item->GetTemplate();
    Materials given;
    auto const recipe = Recipes.find(proto->ItemId);
    if (recipe == Recipes.end())
        given[RelicDustEntry] = ReturnedUnits(GetDust(*item), atCurator ? CuratorDustPct : 100,
            atCurator ? urand(0, 99) : 0);
    else
    {
        uint32 const pct = urand(MinReturnPct, MaxReturnPct);
        for (auto const& [entry, count] : recipe->second)
            if (uint32 const units = ReturnedUnits(count, pct, urand(0, 99)))
                given[entry] = units;
    }
    AddGems(*item, given);

    for (auto const& [entry, count] : given)
        if (!sObjectMgr->GetItemTemplate(entry))
        {
            LOG_ERROR("module", "Salvage of item {} needs missing item {}", proto->ItemId, entry);
            return "That item cannot be salvaged now.";
        }

    // The item and its materials change in one transaction, so a crash leaves all of it or none.
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    DestroyOne(player, item);
    for (auto const& [entry, count] : given)
        Deliver(player, entry, count, trans);
    player.SaveInventoryAndGoldToDB(trans);
    CharacterDatabase.CommitTransaction(trans);

    LOG_INFO("module", "{} salvaged item {} (guid {}) for {} kinds of material{}", player.GetName(), proto->ItemId,
        itemGuid, given.size(), atCurator ? " at the Curator" : "");
    returned = std::move(given);
    return "";
}

std::string ItemSalvage::Donate(Player& player, uint32 itemGuid)
{
    Item* item = FindToDestroy(player, itemGuid, CanDonate);
    Optional<ItemIdentity> const identity = item ? sItemIdentityMgr->Get(item->GetIdentityId()) : std::nullopt;
    if (!identity)
        return "The museum cannot take that item now.";

    uint32 const donor = player.GetGUID().GetCounter();
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    sItemIdentityMgr->Donate(identity->Id, trans);
    ItemIdentityMgr::LogEvent(*identity, ItemIdentityEvent::Donated, player.GetSession()->GetAccountId(), donor,
        trans);
    DestroyOne(player, item);
    player.SaveInventoryAndGoldToDB(trans);
    CharacterDatabase.CommitTransaction(trans);

    std::lock_guard guard(ExhibitsLock);
    Exhibits.push_back({ identity->Id, donor });
    return "";
}

std::vector<ItemSalvage::Exhibit> ItemSalvage::GetExhibits(std::size_t first, std::size_t count, std::size_t& total)
{
    std::lock_guard guard(ExhibitsLock);
    total = Exhibits.size();
    std::vector<Exhibit> shown;
    for (std::size_t i = first; i < total && shown.size() < count; ++i)
        shown.push_back(Exhibits[total - 1 - i]);
    return shown;
}
