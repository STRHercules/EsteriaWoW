/*
 * See item_salvage.h.
 */

#include "item_salvage.h"
#include "Bag.h"
#include "CharacterCache.h"
#include "Chat.h"
#include "Creature.h"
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
#include "ScriptedGossip.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringFormat.h"
#include "World.h"
#include "item_upgrade.h"
#include <mutex>
#include <unordered_set>
#include <vector>

namespace
{
    constexpr uint32 PageSize = 20;

    // Written once at startup, read only afterwards.
    std::unordered_map<uint32, ItemSalvage::Materials> Recipes; // crafted item -> materials it can return
    std::unordered_set<uint32> Excluded;                        // quest rewards and items a vendor sells for gold
    std::unordered_set<uint32> Devices;                         // made by engineers, neither weapon nor armor

    struct Exhibit
    {
        uint32 IdentityId = 0;
        uint32 DonorGuid = 0;
    };

    std::vector<Exhibit> Exhibits;  // oldest first
    std::mutex ExhibitsLock;        // maps update on several threads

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
    std::vector<Item const*> GetCarried(Player const& player, Check check)
    {
        std::vector<Item const*> items;
        auto const add = [&](Item const* item)
        {
            if (item && check(player, *item))
                items.push_back(item);
        };

        for (uint8 slot = INVENTORY_SLOT_ITEM_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
            add(player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot));
        for (uint8 slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
            if (Bag const* bag = player.GetBagByPos(slot))
                for (uint32 inside = 0; inside < bag->GetBagSize(); ++inside)
                    add(bag->GetItemByPos(inside));

        return items;
    }

    // The item can move while the confirmation is open. In the bank or in digital storage DestroyItem might not reach
    // it, and what it is destroyed for would be free, so it must still sit in the carried slot it claims.
    Item* FindToDestroy(Player& player, uint32 itemGuid)
    {
        Item* item = player.GetItemByGuid(ObjectGuid::Create<HighGuid::Item>(itemGuid));
        if (!item || !Player::IsInventoryPos(item->GetPos()) || player.GetItemByPos(item->GetPos()) != item ||
            !player.IsAlive() || player.IsInCombat() || player.GetDigitalInventory().Failed())
            return nullptr;

        return item;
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

    void AddPageLinks(Player* player, uint32 sender, uint32 page, bool hasMore)
    {
        if (page)
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "<- [Previous page]", sender, page - 1);
        if (hasMore)
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "[Next page] ->", sender, page + 1);
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "<- [Back]", GOSSIP_SENDER_MAIN, GOSSIP_ACTION_INFO_DEF);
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

bool ItemSalvage::ShowList(Player* player, Creature* creature, uint32 page)
{
    std::vector<Item const*> const items = GetCarried(*player, CanSalvage);
    ClearGossipMenuFor(player);
    std::size_t const first = std::size_t(page) * PageSize;
    std::size_t const last = std::min(items.size(), first + PageSize);
    for (std::size_t i = first; i < last; ++i)
    {
        Item const* item = items[i];
        ItemTemplate const* proto = item->GetTemplate();
        std::string const yield = Recipes.contains(proto->ItemId) ? std::string("part of its materials") :
            Acore::StringFormat("{} Relic Dust", RelicDust(proto->Quality, proto->ItemLevel));
        std::string const name = proto->Name1 + (sItemUpgrade->HasUpgrades(player, item) ? " (upgraded)" : "");
        AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, Acore::StringFormat("{}: {}", name, yield), SenderSalvage,
            item->GetGUID().GetCounter(), Acore::StringFormat("Destroy one {} for {}?\n\nThis cannot be undone. Its "
            "gems come back to you, its upgrades, look and enchants are lost.", name, yield), 0, false);
    }

    if (items.empty())
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "You carry nothing that can be salvaged.", SenderPage, 0);
    AddPageLinks(player, SenderPage, page, last < items.size());
    SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, creature->GetGUID());
    return true;
}

void ItemSalvage::Salvage(Player* player, uint32 itemGuid)
{
    ChatHandler handler(player->GetSession());
    Item* item = IsOpen() ? FindToDestroy(*player, itemGuid) : nullptr;
    if (!item || !CanSalvage(*player, *item))
    {
        handler.SendSysMessage("That item cannot be salvaged now.");
        return;
    }

    ItemTemplate const* proto = item->GetTemplate();
    Materials returned;
    auto const recipe = Recipes.find(proto->ItemId);
    if (recipe == Recipes.end())
        returned[RelicDustEntry] = RelicDust(proto->Quality, proto->ItemLevel);
    else
    {
        uint32 const pct = urand(MinReturnPct, MaxReturnPct);
        for (auto const& [entry, count] : recipe->second)
            if (uint32 const units = ReturnedUnits(count, pct, urand(0, 99)))
                returned[entry] = units;
    }
    AddGems(*item, returned);

    for (auto const& [entry, count] : returned)
        if (!sObjectMgr->GetItemTemplate(entry))
        {
            LOG_ERROR("module", "Salvage of item {} needs missing item {}", proto->ItemId, entry);
            handler.SendSysMessage("That item cannot be salvaged now.");
            return;
        }

    // The item and its materials change in one transaction, so a crash leaves all of it or none.
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    uint32 count = 1;   // of a stack of devices
    player->DestroyItemCount(item, count, true);
    for (auto const& [entry, count] : returned)
        Deliver(*player, entry, count, trans);
    player->SaveInventoryAndGoldToDB(trans);
    CharacterDatabase.CommitTransaction(trans);

    LOG_INFO("module", "{} salvaged item {} (guid {}) for {} kinds of material", player->GetName(), proto->ItemId,
        itemGuid, returned.size());
    if (returned.empty())
        handler.PSendSysMessage("Nothing of {} could be saved.", proto->Name1);
}

bool ItemSalvage::ShowDonations(Player* player, Creature* creature, uint32 page)
{
    std::vector<Item const*> const items = GetCarried(*player, CanDonate);
    ClearGossipMenuFor(player);
    std::size_t const first = std::size_t(page) * PageSize;
    std::size_t const last = std::min(items.size(), first + PageSize);
    for (std::size_t i = first; i < last; ++i)
        if (Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(items[i]->GetIdentityId()))
        {
            std::string const& name = identity->Name.empty() ? items[i]->GetTemplate()->Name1 : identity->Name;
            AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, name, SenderDonate, items[i]->GetGUID().GetCounter(),
                Acore::StringFormat("Give {} to the museum?\n\nYou lose the item for good and get nothing for it. "
                "Everyone can see it there, with your name.", name), 0, false);
        }

    if (items.empty())
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "The museum only takes signed work and gear with a history. You carry none.",
            SenderDonations, 0);
    AddPageLinks(player, SenderDonations, page, last < items.size());
    SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, creature->GetGUID());
    return true;
}

void ItemSalvage::Donate(Player* player, uint32 itemGuid)
{
    ChatHandler handler(player->GetSession());
    Item* item = FindToDestroy(*player, itemGuid);
    Optional<ItemIdentity> const identity =
        item && CanDonate(*player, *item) ? sItemIdentityMgr->Get(item->GetIdentityId()) : std::nullopt;
    if (!identity)
    {
        handler.SendSysMessage("The museum cannot take that item now.");
        return;
    }

    uint32 const donor = player->GetGUID().GetCounter();
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    sItemIdentityMgr->Donate(identity->Id, trans);
    ItemIdentityMgr::LogEvent(*identity, ItemIdentityEvent::Donated, player->GetSession()->GetAccountId(), donor,
        trans);
    player->DestroyItem(item->GetBagSlot(), item->GetSlot(), true);
    player->SaveInventoryAndGoldToDB(trans);
    CharacterDatabase.CommitTransaction(trans);

    {
        std::lock_guard guard(ExhibitsLock);
        Exhibits.push_back({ identity->Id, donor });
    }
    handler.SendSysMessage("The museum thanks you. Your gift is on display.");
}

bool ItemSalvage::ShowMuseum(Player* player, Creature* creature, uint32 page)
{
    std::vector<Exhibit> shown; // newest first
    bool hasMore = false;
    {
        std::lock_guard guard(ExhibitsLock);
        std::size_t const first = std::size_t(page) * PageSize;
        for (std::size_t i = first; i < Exhibits.size() && shown.size() < PageSize; ++i)
            shown.push_back(Exhibits[Exhibits.size() - 1 - i]);
        hasMore = first + shown.size() < Exhibits.size();
    }

    ClearGossipMenuFor(player);
    for (Exhibit const& exhibit : shown)
    {
        Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(exhibit.IdentityId);
        ItemTemplate const* proto = identity ? sObjectMgr->GetItemTemplate(identity->ItemEntry) : nullptr;
        if (proto)
        {
            std::string name = identity->Name.empty() ? proto->Name1 : identity->Name;
            if (!identity->CreatorName.empty())
                name += ", by " + identity->CreatorName;
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, name, SenderExhibit, identity->Id);
        }
    }

    if (shown.empty())
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Nothing is on display yet.", SenderMuseum, 0);
    AddPageLinks(player, SenderMuseum, page, hasMore);
    SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, creature->GetGUID());
    return true;
}

// Sends the item as a link, whose tooltip shows everything the identity holds.
void ItemSalvage::ShowExhibit(Player* player, uint32 identityId)
{
    Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(identityId);
    ItemTemplate const* proto = identity && (identity->Flags & ITEM_IDENTITY_DONATED) ?
        sObjectMgr->GetItemTemplate(identity->ItemEntry) : nullptr;
    if (!proto)
        return;

    ObjectGuid donor;
    {
        std::lock_guard guard(ExhibitsLock);
        for (Exhibit const& exhibit : Exhibits)
            if (exhibit.IdentityId == identityId)
                donor = ObjectGuid::Create<HighGuid::Player>(exhibit.DonorGuid);
    }
    std::string donorName;
    if (!sCharacterCache->GetCharacterNameByGuid(donor, donorName))
        donorName = "someone long gone";

    ChatHandler(player->GetSession()).PSendSysMessage(
        "|c{:08x}|Hitem:{}:0:0:0:0:0:0:{}:{}|h[{}]|h|r{}, given by {}.", ItemQualityColors[proto->Quality],
        proto->ItemId, identityId, player->GetLevel(), identity->Name.empty() ? proto->Name1 : identity->Name,
        identity->CreatorName.empty() ? "" : ", made by " + identity->CreatorName, donorName);
}
