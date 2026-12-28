/*
 * The Curator: salvage and the museum, both shown by the EsteriaCurator addon (wowdecomp/Addons/EsteriaCurator).
 *
 * Salvage also works away from him, from the inventory and professions windows, without his 10% extra Relic Dust.
 * The museum does not. The addon only asks: what can be salvaged, what it gives and whether he is near are all
 * decided here.
 *
 *   client -> server  "ECUC\t<body>"      server -> client  "ECUS\t<body>"
 *
 * client -> server
 *   HI                      the addon is loaded
 *   L:<kind>:<page>         one page of S what can be salvaged, D what the museum would take, M what it shows
 *   Q:<guid>                can this item be salvaged? Answers Q or X
 *   S:<guid>:<curator>      salvage it, 1 for the Curator's rate
 *   G:<guid>                give it to the museum
 *
 * server -> client
 *   OPEN:<salvage>          the Curator was spoken to; 0 while salvage is closed
 *   B:<kind>:<page>:<total> R:<kind>:<row>;... E:<kind>
 *                           S, D rows: guid,dust,upgraded,link. Dust 0: part of its materials instead
 *                           M rows: identity,item,donor,maker,name
 *   Q:<row>                 as an S row
 *   S:<item>,<count>;...    salvaged, and what came of it
 *   G                       given
 *   X:<text>                refused
 *   C                       refused, the Curator is not near
 */

#include "CharacterCache.h"
#include "Chat.h"
#include "Creature.h"
#include "Item.h"
#include "ItemIdentity.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "ScriptedGossip.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Tokenize.h"
#include "item_salvage.h"
#include "item_upgrade.h"
#include <mutex>
#include <unordered_set>

namespace
{
    constexpr uint32 CuratorEntry = 9980002;
    constexpr std::string_view PrefixIn = "ECUC\t";
    constexpr char PrefixOut[] = "ECUS\t";
    constexpr std::size_t MaxBody = 240;    // an addon message stops at 255 bytes, prefix included
    constexpr std::size_t PageSize = 10;    // ROWS in the addon

    std::mutex AddonsLock;                  // maps update on several threads
    std::unordered_set<ObjectGuid> Addons;  // players whose addon said HI

    void Send(Player& player, std::string const& body)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, &player, &player, PrefixOut + body);
        player.SendDirectMessage(&data);
    }

    // As few messages as fit, each starting with head.
    void SendJoined(Player& player, std::string const& head, std::vector<std::string> const& rows)
    {
        std::string line = head;
        for (std::string const& row : rows)
        {
            if (line.size() > head.size() && line.size() + 1 + row.size() > MaxBody)
            {
                Send(player, line);
                line = head;
            }
            if (line.size() > head.size())
                line += ';';
            line += row;
        }
        Send(player, line);
    }

    bool IsAtCurator(Player& player)
    {
        Creature* curator = player.FindNearestCreature(CuratorEntry, INTERACTION_DISTANCE);
        return curator && player.GetNPCIfCanInteractWith(curator->GetGUID(), UNIT_NPC_FLAG_GOSSIP);
    }

    std::string GetRow(Player& player, Item const& item)
    {
        std::string const link = Acore::StringFormat("item:{}:{}:{}:{}:{}:0:{}:{}:{}", item.GetEntry(),
            item.GetEnchantmentId(PERM_ENCHANTMENT_SLOT), item.GetEnchantmentId(SOCK_ENCHANTMENT_SLOT),
            item.GetEnchantmentId(SOCK_ENCHANTMENT_SLOT_2), item.GetEnchantmentId(SOCK_ENCHANTMENT_SLOT_3),
            item.GetItemRandomPropertyId(), item.GetItemSuffixFactor(), player.GetLevel());
        return Acore::StringFormat("{},{},{},{}", item.GetGUID().GetCounter(), ItemSalvage::GetDust(item),
            sItemUpgrade->HasUpgrades(&player, &item) ? 1 : 0, link);
    }

    std::string GetRow(ItemSalvage::Exhibit const& exhibit)
    {
        Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(exhibit.IdentityId);
        if (!identity)
            return "";

        std::string donor;
        sCharacterCache->GetCharacterNameByGuid(ObjectGuid::Create<HighGuid::Player>(exhibit.DonorGuid), donor);
        return Acore::StringFormat("{},{},{},{},{}", identity->Id, identity->ItemEntry, donor, identity->CreatorName,
            identity->Name);
    }

    void SendPage(Player& player, std::string const& kind, std::size_t page)
    {
        std::vector<std::string> rows;
        std::size_t total = 0;
        // Past the end once the last item of a page is gone.
        auto const clamp = [&] { page = std::min(page, total ? (total - 1) / PageSize : 0); };
        if (kind == "M")
        {
            ItemSalvage::GetExhibits(0, 0, total);
            clamp();
            for (ItemSalvage::Exhibit const& exhibit : ItemSalvage::GetExhibits(page * PageSize, PageSize, total))
                if (std::string row = GetRow(exhibit); !row.empty())
                    rows.push_back(std::move(row));
        }
        else
        {
            std::vector<Item*> const items =
                kind == "S" ? ItemSalvage::GetSalvageable(player) : ItemSalvage::GetDonatable(player);
            total = items.size();
            clamp();
            for (std::size_t i = page * PageSize; i < std::min(total, (page + 1) * PageSize); ++i)
                rows.push_back(GetRow(player, *items[i]));
        }

        Send(player, Acore::StringFormat("B:{}:{}:{}", kind, page, total));
        if (!rows.empty())
            SendJoined(player, Acore::StringFormat("R:{}:", kind), rows);
        Send(player, "E:" + kind);
    }

    void Handle(Player& player, std::string_view body)
    {
        std::vector<std::string_view> const args = Acore::Tokenize(body, ':', true);
        if (args.empty())
            return;
        if (args[0] == "HI")
        {
            std::lock_guard guard(AddonsLock);
            Addons.insert(player.GetGUID());
            return;
        }

        if (args[0] == "L" && args.size() == 3)
        {
            Optional<uint32> const page = Acore::StringTo<uint32>(args[2]);
            if (!page || (args[1] != "S" && args[1] != "D" && args[1] != "M"))
                return;
            if (args[1] != "S" && !IsAtCurator(player))
                return Send(player, "C");
            return SendPage(player, std::string(args[1]), *page);
        }

        uint32 const guid = args.size() > 1 ? Acore::StringTo<uint32>(args[1]).value_or(0) : 0;
        if (!guid)
            return;

        if (args[0] == "Q")
        {
            for (Item const* item : ItemSalvage::GetSalvageable(player))
                if (item->GetGUID().GetCounter() == guid)
                    return Send(player, "Q:" + GetRow(player, *item));
            Send(player, "X:That item cannot be salvaged.");
        }
        else if (args[0] == "S" && args.size() == 3)
        {
            bool const atCurator = args[2] == "1";
            if (atCurator && !IsAtCurator(player))
                return Send(player, "C");

            ItemSalvage::Materials returned;
            if (std::string const error = ItemSalvage::Salvage(player, guid, atCurator, returned); !error.empty())
                return Send(player, "X:" + error);

            std::vector<std::string> rows;
            for (auto const& [entry, count] : returned)
                rows.push_back(Acore::StringFormat("{},{}", entry, count));
            SendJoined(player, "S:", rows);
        }
        else if (args[0] == "G")
        {
            if (!IsAtCurator(player))
                return Send(player, "C");
            std::string const error = ItemSalvage::Donate(player, guid);
            Send(player, error.empty() ? "G" : "X:" + error);
        }
    }

    class npc_esteria_curator : public CreatureScript
    {
    public:
        npc_esteria_curator() : CreatureScript("npc_esteria_curator") { }

        bool OnGossipHello(Player* player, Creature* /*creature*/) override
        {
            CloseGossipMenuFor(player);
            bool hasAddon;
            {
                std::lock_guard guard(AddonsLock);
                hasAddon = Addons.contains(player->GetGUID());
            }
            if (hasAddon)
                Send(*player, Acore::StringFormat("OPEN:{}", ItemSalvage::IsOpen() ? 1 : 0));
            else
                ChatHandler(player->GetSession()).SendSysMessage("The Curator needs the EsteriaCurator interface, "
                    "which is not loaded. Update your client with the launcher.");
            return true;
        }
    };

    class esteria_curator_player : public PlayerScript
    {
    public:
        esteria_curator_player() : PlayerScript("esteria_curator_player",
            { PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE, PLAYERHOOK_ON_LOGOUT }) { }

        void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
        {
            if (player && lang == LANG_ADDON && msg.starts_with(PrefixIn))
                Handle(*player, std::string_view(msg).substr(PrefixIn.size()));
        }

        void OnPlayerLogout(Player* player) override
        {
            std::lock_guard guard(AddonsLock);
            Addons.erase(player->GetGUID());
        }
    };
}

void AddSC_npc_esteria_curator()
{
    new npc_esteria_curator();
    new esteria_curator_player();
}
