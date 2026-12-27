/*
 * Bespoke crafting: the maker of a rare or better weapon or armor may give it a name, a description and another look,
 * once, before anyone else has owned it. The identity itself is the core's (ItemIdentityMgr); this is who may write
 * what, the packets behind the EsteriaItems addon, reports, and the GM commands.
 *
 * CMSG_ESTERIA_ITEM_ACTION: action(u8), then
 *   List:        nothing
 *   Looks:       identity(u32) search(cstring)
 *   Personalize: identity(u32) look item(u32, 0 own) name(cstring) description(cstring)
 *   Report:      identity(u32)
 *   5 and up:    ItemFamiliarity.cpp
 * SMSG_ESTERIA_ITEM_RESULT: action(u8), then
 *   List:        Relic Dust price(u32) count(u8), count * [identity(u32) item(u32) serial(u32)]
 *   Looks:       identity(u32) total(u32) count(u8), count * item(u32)
 *   others:      identity(u32) result(u8)
 */

#include "Bag.h"
#include "Chat.h"
#include "CommandScript.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "EsteriaItemRules.h"
#include "EsteriaItems.h"
#include "GameTime.h"
#include "Item.h"
#include "ItemIdentity.h"
#include "ObjectMgr.h"
#include "Opcodes.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "Transmogrification.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "item_salvage.h"
#include <algorithm>
#include <set>
#include <unordered_map>

using namespace Acore::ChatCommands;
using namespace EsteriaItems;

namespace
{
    enum Action : uint8
    {
        ACTION_LIST         = 1,
        ACTION_LOOKS        = 2,
        ACTION_PERSONALIZE  = 3,
        ACTION_REPORT       = 4
    };

    // shortcut: no paging, the search narrows the looks; add pages when that is not enough
    constexpr std::size_t MaxListed = 60;
    constexpr std::size_t MaxSearch = 50;
    constexpr uint32 ReportCooldown = 10;           // seconds, per account

    // Read on startup and config reload.
    bool Enabled = true;
    uint32 DustPrice = 10;

    // World thread only, like every packet handled here. Forgotten on a restart.
    std::set<std::pair<uint32 /*identity*/, uint32 /*account*/>> Reported;
    std::unordered_map<uint32 /*account*/, uint32> LastReport;

    Optional<ItemIdentity> GetOpenIdentity(Player const& player, Item const& item)
    {
        uint32 const id = item.GetIdentityId();
        if (!id || item.GetOwnerGUID() != player.GetGUID() || item.IsWrapped() || item.IsInTrade())
            return std::nullopt;

        Optional<ItemIdentity> identity = sItemIdentityMgr->Get(id);
        if (!identity || !identity->MayBePersonalizedBy(player.GetGUID().GetCounter()))
            return std::nullopt;
        return identity;
    }

    Item* FindOpenItem(Player& player, uint32 id)
    {
        for (Item* item : GetCarriedItems(player))
            if (id && item->GetIdentityId() == id && GetOpenIdentity(player, *item))
                return item;
        return nullptr;
    }

    bool HasBadWord(std::string const& text, bool isName)
    {
        if (sObjectMgr->IsChatFiltered(text))
            return true;

        std::vector<std::string> const words = EsteriaItems::WordsToCheck(text);
        return std::any_of(words.begin(), words.end(), [isName](std::string const& word)
        {
            return sObjectMgr->IsProfanityName(word) || (isName && sObjectMgr->IsReservedName(word));
        });
    }

    void SendResult(WorldSession& session, Action action, uint32 id, Result result)
    {
        WorldPacket data(SMSG_ESTERIA_ITEM_RESULT, 6);
        data << uint8(action) << id << uint8(result);
        session.SendPacket(&data);
    }

    void SendList(WorldSession& session, Player& player)
    {
        std::vector<ItemIdentity> open;
        if (Enabled)
            for (Item const* item : GetCarriedItems(player))
                if (Optional<ItemIdentity> identity = GetOpenIdentity(player, *item);
                    identity && open.size() < MaxListed)
                    open.push_back(*identity);

        WorldPacket data(SMSG_ESTERIA_ITEM_RESULT, 6 + open.size() * 12);
        data << uint8(ACTION_LIST) << GetPrice() << uint8(open.size());
        for (ItemIdentity const& identity : open)
            data << identity.Id << identity.ItemEntry << identity.Serial;
        session.SendPacket(&data);
    }

    void SendLooks(WorldSession& session, Player& player, uint32 id, std::string search)
    {
        std::vector<ItemTemplate const*> looks;
        if (Item* item = FindOpenItem(player, id))
            looks = FindLooks(player, *item->GetTemplate(), std::move(search));

        std::size_t const count = std::min(looks.size(), MaxListed);
        WorldPacket data(SMSG_ESTERIA_ITEM_RESULT, 10 + count * 4);
        data << uint8(ACTION_LOOKS) << id << uint32(looks.size()) << uint8(count);
        for (std::size_t i = 0; i < count; ++i)
            data << looks[i]->ItemId;
        session.SendPacket(&data);
    }

    Result Personalize(WorldSession& session, Player& player, uint32 id, uint32 look, std::string const& name,
        std::string const& description)
    {
        Item* item = FindOpenItem(player, id);
        if (!item)
            return RESULT_NOT_ALLOWED;
        // Dust in an open trade window could not be taken.
        if (player.GetTradeData() || player.GetDigitalInventory().Failed())
            return RESULT_BUSY;
        if (Result const result = CheckRequest(player, *item->GetTemplate(), look, name, description);
            result != RESULT_OK)
            return result;

        uint32 const price = GetPrice();
        if (price && !player.HasItemCount(ItemSalvage::RelicDustEntry, price))
            return RESULT_NO_DUST;

        // The dust and the words go in one transaction, so a crash never takes one without the other.
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        if (!sItemIdentityMgr->Personalize(id, player, name, description, look, trans))
            return RESULT_NOT_ALLOWED;
        if (price)
        {
            player.DestroyItemCount(ItemSalvage::RelicDustEntry, price, true);
            player.SaveInventoryAndGoldToDB(trans);
        }
        CharacterDatabase.CommitTransaction(trans);

        if (Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(id))
            ItemIdentityMgr::LogEvent(*identity, ItemIdentityEvent::Personalized, session.GetAccountId(),
                player.GetGUID().GetCounter());
        if (item->IsEquipped())
            player.SetVisibleItemSlot(item->GetSlot(), item);
        return RESULT_OK;
    }

    Result Report(WorldSession& session, Player& player, uint32 id)
    {
        Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(id);
        if (!identity || (identity->Name.empty() && identity->Description.empty()))
            return RESULT_NOT_ALLOWED;

        uint32 const account = session.GetAccountId();
        if (Reported.contains({ id, account }))
            return RESULT_OK;

        uint32 const now = uint32(GameTime::GetGameTime().count());
        uint32& last = LastReport[account];
        if (now < last + ReportCooldown)
            return RESULT_BUSY;

        last = now;
        Reported.insert({ id, account });
        ItemIdentityMgr::LogEvent(*identity, ItemIdentityEvent::Reported, account,
            player.GetGUID().GetCounter());
        ChatHandler(&session).SendGlobalGMSysMessage(Acore::StringFormat("{} reported the text on item {} by {}: "
            "\"{}\" \"{}\". Use .itemtext clear {} to remove it.", player.GetName(), id, identity->CreatorName,
            identity->Name, identity->Description, id).c_str());
        return RESULT_OK;
    }

    // A packet that is too short throws, which the session logs and skips.
    void Handle(WorldSession& session, Player& player, WorldPacket packet)
    {
        uint8 action = 0;
        uint32 id = 0;
        packet >> action;
        if (action == ACTION_LIST)
            return SendList(session, player);
        if (action > ACTION_REPORT)
            return HandleFamiliarity(session, player, action, packet);

        packet >> id;
        if (action == ACTION_LOOKS)
        {
            std::string search;
            packet >> search;
            SendLooks(session, player, id, std::move(search));
        }
        else if (action == ACTION_PERSONALIZE)
        {
            uint32 look = 0;
            std::string name;
            std::string description;
            packet >> look >> name >> description;
            SendResult(session, ACTION_PERSONALIZE, id, Personalize(session, player, id, look, name, description));
        }
        else if (action == ACTION_REPORT)
            SendResult(session, ACTION_REPORT, id, Report(session, player, id));
    }

    class esteria_items_packets : public ServerScript
    {
    public:
        esteria_items_packets() : ServerScript("esteria_items_packets", { SERVERHOOK_CAN_PACKET_RECEIVE }) { }

        bool CanPacketReceive(WorldSession* session, WorldPacket const& packet) override
        {
            if (packet.GetOpcode() != CMSG_ESTERIA_ITEM_ACTION)
                return true;
            if (Player* player = session->GetPlayer())
                Handle(*session, *player, packet);
            return false;
        }
    };

    class esteria_items_world : public WorldScript
    {
    public:
        esteria_items_world() : WorldScript("esteria_items_world", { WORLDHOOK_ON_AFTER_CONFIG_LOAD }) { }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            Enabled = sConfigMgr->GetOption<bool>("EsteriaItems.Personalize.Enable", true);
            DustPrice = sConfigMgr->GetOption<uint32>("EsteriaItems.Personalize.Dust", 10);
        }
    };

    class esteria_items_commandscript : public CommandScript
    {
    public:
        esteria_items_commandscript() : CommandScript("esteria_items_commandscript") { }

        ChatCommandTable GetCommands() const override
        {
            static ChatCommandTable itemTextTable =
            {
                { "info",    HandleInfo,    SEC_GAMEMASTER, Console::Yes },
                { "clear",   HandleClear,   SEC_GAMEMASTER, Console::Yes },
                { "reports", HandleReports, SEC_GAMEMASTER, Console::Yes }
            };
            static ChatCommandTable root =
            {
                { "itemtext", itemTextTable }
            };
            return root;
        }

        typedef Variant<Hyperlink<item>, uint32> ItemArg; // a linked item, or the number a report names

        static Optional<ItemIdentity> Find(ChatHandler* handler, ItemArg const& arg)
        {
            uint32 id = 0;
            if (arg.holds_alternative<uint32>())
                id = arg.get<uint32>();
            else if (Hyperlink<item> const& link = arg.get<Hyperlink<item>>(); !link->RandomSuffix)
                id = link->RandomSuffixBaseAmount;

            Optional<ItemIdentity> identity = sItemIdentityMgr->Get(id);
            if (!identity)
                handler->SendErrorMessage("That item has no identity.");
            return identity;
        }

        static bool HandleInfo(ChatHandler* handler, ItemArg arg)
        {
            Optional<ItemIdentity> const identity = Find(handler, arg);
            if (!identity)
                return false;

            handler->PSendSysMessage("Item {}: entry {}, no. {}, made by {} (character {}), guid {}, look {}, "
                "flags {}.", identity->Id, identity->ItemEntry, identity->Serial, identity->CreatorName,
                identity->CreatorGuid, identity->ItemGuid, identity->LookEntry, identity->Flags);
            handler->PSendSysMessage("Name \"{}\", description \"{}\".", identity->Name, identity->Description);
            return true;
        }

        static bool HandleClear(ChatHandler* handler, ItemArg arg)
        {
            Optional<ItemIdentity> const identity = Find(handler, arg);
            if (!identity)
                return false;

            Player const* gm = handler->GetPlayer();    // null for the console
            ItemIdentityMgr::LogEvent(*identity, ItemIdentityEvent::Cleared,
                gm ? gm->GetSession()->GetAccountId() : 0, gm ? gm->GetGUID().GetCounter() : 0);
            sItemIdentityMgr->ClearText(identity->Id);
            handler->PSendSysMessage("Cleared the text on item {}. Players see it within five minutes.", identity->Id);
            return true;
        }

        static bool HandleReports(ChatHandler* handler)
        {
            QueryResult result = CharacterDatabase.Query("SELECT identity_id, COUNT(*) FROM item_identity_log "
                "WHERE event = {} GROUP BY identity_id ORDER BY MAX(time) DESC LIMIT 200",
                uint32(ItemIdentityEvent::Reported));
            uint32 shown = 0;
            if (result)
                do
                {
                    Field* fields = result->Fetch();
                    Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(fields[0].Get<uint32>());
                    if (!identity || (identity->Name.empty() && identity->Description.empty()))
                        continue;           // dealt with

                    handler->PSendSysMessage("Item {} by {}, reported {} times: \"{}\" \"{}\"", identity->Id,
                        identity->CreatorName, fields[1].Get<uint64>(), identity->Name, identity->Description);
                    ++shown;
                } while (shown < 20 && result->NextRow());
            if (!shown)
                handler->SendSysMessage("No reported item texts.");
            return true;
        }
    };
}

// GetItemByGuid would leave out digital storage and include the bank.
std::vector<Item*> EsteriaItems::GetCarriedItems(Player& player)
{
    std::vector<Item*> items = player.GetDigitalInventory().Items();
    for (uint8 slot = EQUIPMENT_SLOT_START; slot < INVENTORY_SLOT_ITEM_END; ++slot)
        if (Item* item = player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot))
            items.push_back(item);
    for (uint8 slot = INVENTORY_SLOT_BAG_START; slot < INVENTORY_SLOT_BAG_END; ++slot)
        if (Bag* bag = player.GetBagByPos(slot))
            for (uint32 inside = 0; inside < bag->GetBagSize(); ++inside)
                if (Item* item = bag->GetItemByPos(inside))
                    items.push_back(item);
    return items;
}

bool EsteriaItems::CanPersonalize(ItemTemplate const& proto)
{
    return GetItemQualityRank(proto.Quality) >= ITEM_QUALITY_RARE && proto.HasSignature() && !proto.RandomSuffix &&
        ItemIdentityMgr::CanHaveIdentity(proto, 0);
}

Result EsteriaItems::CheckRequest(Player& owner, ItemTemplate const& proto, uint32 look, std::string const& name,
    std::string const& description)
{
    if (!Enabled || !CanPersonalize(proto) || (!look && name.empty() && description.empty()))
        return RESULT_NOT_ALLOWED;
    if (!name.empty() && !IsValidName(name))
        return RESULT_BAD_NAME;
    if (!IsValidDescription(description))
        return RESULT_BAD_TEXT;
    if (HasBadWord(name, true) || HasBadWord(description, false))
        return RESULT_BAD_WORD;
    if (look && (!sTransmogrification->IsEnabled() || !sTransmogrification->OwnsLook(&owner, look) ||
        !sTransmogrification->CanTransmogrifyItemWithItem(&owner, &proto, sObjectMgr->GetItemTemplate(look))))
        return RESULT_BAD_LOOK;
    return RESULT_OK;
}

std::vector<ItemTemplate const*> EsteriaItems::FindLooks(Player& owner, ItemTemplate const& proto, std::string search)
{
    if (!Enabled || !sTransmogrification->IsEnabled() || !CanPersonalize(proto))
        return {};

    search.resize(std::min(search.size(), MaxSearch));
    return sTransmogrification->GetLooksFor(&owner, &proto, search);
}

uint32 EsteriaItems::GetPrice()
{
    return ItemSalvage::IsOpen() ? DustPrice : 0;
}

void AddSC_esteria_items()
{
    new esteria_items_packets();
    new esteria_items_world();
    new esteria_items_commandscript();
}
