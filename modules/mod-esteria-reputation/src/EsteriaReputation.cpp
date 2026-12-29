/*
 * Reputation tokens. Reputation is account-wide (src/server/game/Reputation/AccountReputation.h); a player can take
 * earned reputation out of the account into a token item and trade, mail or sell it, and whoever uses the token gets
 * exactly that much. The token's faction and amount are its item template, so there is nothing per item to lose or
 * copy: entry = TokenBase + faction * 10 + amount index (data/sql/db-world/esteria_reputation.sql).
 *
 * The balance change and the item are written in one transaction, with the rest of the character.
 *
 * The reputation page (wowdecomp Addons/EsteriaCharacter) talks over addon whispers to self:
 *   ESTREP\tinfo\t<faction name>            -> info\t<faction name>\t<can withdraw>\t<banked past Exalted>
 *   ESTREP\tmake\t<faction name>\t<amount>  -> info (as above), or err\t<reason>
 */

#include "Chat.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Item.h"
#include "ItemScript.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ReputationMgr.h"
#include "StringConvert.h"
#include "Tokenize.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <array>

namespace
{
    constexpr char PREFIX[] = "ESTREP\t";
    constexpr uint32 TOKEN_BASE = 4300000;
    constexpr std::array<int32, 5> AMOUNTS = { 100, 500, 1000, 5000, 10000 };

    void Send(Player* player, std::string const& body)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, PREFIX + body);
        player->SendDirectMessage(&data);
    }

    FactionEntry const* FindFaction(std::string_view name)
    {
        for (uint32 i = 1; i < sFactionStore.GetNumRows(); ++i)
            if (FactionEntry const* faction = sFactionStore.LookupEntry(i))
                if (AccountReputationMgr::IsShared(faction) && faction->name[LOCALE_enUS] == name)
                    return faction;
        return nullptr;
    }

    void SendInfo(Player* player, FactionEntry const* faction)
    {
        ReputationMgr const& reputation = player->GetReputationMgr();
        Send(player, Acore::StringFormat("info\t{}\t{}\t{}", faction->name[LOCALE_enUS],
            sObjectMgr->GetItemTemplate(TOKEN_BASE + faction->ID * 10) ?
                reputation.GetWithdrawableReputation(faction) : 0, reputation.GetBankedReputation(faction)));
    }

    // A player on the way to another map is not saved right away, which would split the item from the balance.
    bool CanMoveReputation(Player* player)
    {
        return !player->GetSession()->IsBot() && player->IsInWorld() && player->IsAlive() &&
            !player->IsBeingTeleported() && !player->GetTradeData();
    }

    void Save(Player* player)
    {
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveToDB(trans, false, false);
        CharacterDatabase.CommitTransaction(trans);
    }

    std::string MakeToken(Player* player, FactionEntry const* faction, int32 amount)
    {
        auto const index = std::find(AMOUNTS.begin(), AMOUNTS.end(), amount);
        uint32 const entry = TOKEN_BASE + faction->ID * 10 + uint32(index - AMOUNTS.begin());
        if (index == AMOUNTS.end() || !sObjectMgr->GetItemTemplate(entry))
            return "There is no token for that.";

        if (!CanMoveReputation(player))
            return "You cannot do that right now.";

        ItemPosCountVec dest;
        if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, entry, 1) != EQUIP_ERR_OK)
            return "You need a free bag slot.";

        if (!player->GetReputationMgr().WithdrawReputation(faction, amount))
            return "You have not earned enough. Reputation can only be taken out down to Neutral.";

        Item* item = player->StoreNewItem(dest, entry, true);
        if (!item)
        {
            player->GetReputationMgr().DepositReputation(faction, amount);
            return "You need a free bag slot.";
        }

        item->SetGuidValue(ITEM_FIELD_CREATOR, player->GetGUID());
        item->SetState(ITEM_CHANGED, player);
        player->SendNewItem(item, 1, true, true);
        Save(player);
        return "";
    }
}

class item_esteria_reputation_token : public ItemScript
{
public:
    item_esteria_reputation_token() : ItemScript("item_esteria_reputation_token") { }

    bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
    {
        uint32 const token = item->GetEntry() - TOKEN_BASE;
        FactionEntry const* faction = sFactionStore.LookupEntry(token / 10);
        if (!faction || token % 10 >= AMOUNTS.size() || !CanMoveReputation(player))
        {
            player->SendEquipError(EQUIP_ERR_CANT_DO_RIGHT_NOW, item, nullptr);
            return true;
        }

        int32 const amount = AMOUNTS[token % 10];
        if (!player->GetReputationMgr().DepositReputation(faction, amount))
        {
            player->SendEquipError(EQUIP_ERR_CANT_DO_RIGHT_NOW, item, nullptr);
            return true;
        }

        uint32 count = 1;
        player->DestroyItemCount(item, count, true);
        Save(player);
        ChatHandler(player->GetSession()).PSendSysMessage("Your account gained {} reputation with {}.", amount,
            faction->name[LOCALE_enUS]);
        SendInfo(player, faction);
        return true;
    }
};

class esteria_reputation_playerscript : public PlayerScript
{
public:
    esteria_reputation_playerscript() : PlayerScript("esteria_reputation_playerscript",
        { PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT }) { }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 language, std::string& msg, Player* receiver) override
    {
        if (language != LANG_ADDON || type != CHAT_MSG_WHISPER || receiver != player || !msg.starts_with(PREFIX))
            return true;

        std::vector<std::string_view> const args = Acore::Tokenize(msg, '\t', true);
        FactionEntry const* faction = args.size() > 2 ? FindFaction(args[2]) : nullptr;
        if (!faction)
        {
            Send(player, "err\tReputation with that faction cannot be put into a token.");
            return false;
        }

        if (args[1] == "make" && args.size() > 3)
        {
            std::string const error = MakeToken(player, faction, Acore::StringTo<int32>(args[3]).value_or(0));
            if (!error.empty())
                Send(player, "err\t" + error);
        }
        SendInfo(player, faction);
        return false;
    }
};

void AddSC_esteria_reputation()
{
    new item_esteria_reputation_token();
    new esteria_reputation_playerscript();
}
