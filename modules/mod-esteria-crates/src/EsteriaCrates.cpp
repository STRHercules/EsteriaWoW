/*
 * Loot crates: server half of the EsteriaCrates addon (wowdecomp/Addons/EsteriaCrates).
 *
 * The addon talks over the addon channel like the other Esteria windows: an addon whisper to oneself, which reaches
 * OnPlayerBeforeSendChatMessage as LANG_ADDON. Every value the client sends is re-checked here; the client never
 * chooses a reward, a price or a roll.
 *
 *   client -> server  "ECRC\t<body>"      server -> client  "ECRS\t<body>"
 *
 * client -> server
 *   HI                                  the addon is loaded
 *   L                                   every crate on offer (LC..., LE)
 *   D:<crate>                           crate details (H, S..., N..., RE)
 *   O:<crate>:<req>                     open one crate with one matching key
 *   B:<crate>:<qty>:<unitPrice>:<req>   buy keys for this crate at the price the client showed
 *   C:<crate>:<qty>:<unitPrice>:<req>   buy the crate itself, when its edition has a price
 *
 * server -> client
 *   OPEN:<crate>
 *   LC:<crate>:<key>:<keyPrice>:<cratePrice>:<crates>:<keys>:<pool>:<keyCurrency>
 *   LE
 *   H:<crate>:<key>:<price>:<crates>:<keys>:<pool>:<total>:<rewards>:<maxBuy>:<cratePrice>:<keyCurrency>
 *                                                     keyCurrency: 0 when keys cost copper, else the item they cost
 *   S:<crate>:<item>,<count>,<weight>,<rarity>;...    the reward list in index order, once per HI
 *   N:<crate>:<why>:<idx>;...                         rewards this player cannot win now: why 1 already owned,
 *                                                     2 cannot be learned yet (level, riding, profession, reputation)
 *   RE:<crate>
 *   W:<req>:<crate>:<idx>:<item>:<count>:<where>      the committed result; where 0 bags, 1 mail, 2 storage,
 *                                                     3 mail because a Unique is already carried
 *   K:<req>:<crate>:<qty>:<copper>                    keys bought
 *   P:<req>:<crate>:<qty>:<copper>                    crates bought
 *   E:<req>:<code>                                    refused, nothing changed
 *
 * The crate never gives a reward listed in N, and total is what is left without them.
 *
 * Before naming an item the server pushes its item query answer once per session, so the window never waits on the
 * client's item cache. A long reward list is not pushed: the window asks for the few items it shows.
 *
 * An edition is a crate item pinned to one pool version; see data/sql/db-world/esteria_crates.sql.
 */
#include "CratePool.h"

#include "Bag.h"
#include "Chat.h"
#include "DatabaseEnv.h"
#include "Field.h"
#include "Item.h"
#include "ItemScript.h"
#include "Log.h"
#include "Mail.h"
#include "Opcodes.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "Random.h"
#include "StringFormat.h"
#include "StringConvert.h"
#include "Tokenize.h"
#include "WorldPacket.h"
#include "WorldScript.h"
#include "WorldSession.h"

#include <cctype>
#include <chrono>
#include <deque>
#include <limits>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Owned by the modules that hand these cosmetics out.
bool KnowsEsteriaAppearance(Player* player, uint32 item);               // mod-transmog
bool KnowsEveryEsteriaDance(Player* player);                            // mod-esteria-emotes
bool IsDreamTokenUsedUp(Player* player, std::string const& script);     // mod-seasonpass

namespace
{
    constexpr char PREFIX_IN[] = "ECRC\t";
    constexpr size_t PREFIX_LEN = sizeof(PREFIX_IN) - 1;
    constexpr char PREFIX_OUT[] = "ECRS\t";
    constexpr char ITEM_SCRIPT[] = "item_esteria_crate";
    constexpr size_t REPLAY_DEPTH = 8;
    constexpr size_t MAX_BODY = 240;    // an addon message stops at 255 bytes, prefix included
    constexpr size_t PUSH_LIMIT = 100;  // longer reward lists are not pushed into the client's item cache
    constexpr auto MIN_REQUEST_GAP = std::chrono::milliseconds(200);

    struct Reward
    {
        uint32 item;
        uint32 count;
        uint32 weight;
        uint8 rarity;
    };

    struct Edition
    {
        uint32 crate;
        uint32 key;
        uint32 pool;
        uint32 price; // copper per crate, 0 when crates are not sold
        std::vector<Reward> rewards;
        std::vector<uint32> weights;
        uint32 total;
    };

    struct Key
    {
        uint32 price;
        uint32 maxPerPurchase;
        uint32 currency; // 0: price is copper; else price is a count of this item
    };

    // Filled once in OnStartup, read-only afterwards.
    std::unordered_map<uint32, Edition> editions;
    std::unordered_map<uint32, Key> keys;

    struct Session
    {
        bool addon = false;
        std::chrono::steady_clock::time_point last;
        std::deque<std::pair<std::string, std::vector<std::string>>> replies;
        std::unordered_set<uint32> cached; // items whose query answer this session already received
        std::unordered_set<uint32> listed; // crates whose reward list the loaded addon already holds
    };

    std::mutex sessionLock;
    std::unordered_map<ObjectGuid, Session> sessions;

    void Send(Player* player, std::string const& body)
    {
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, PREFIX_OUT + body);
        player->SendDirectMessage(&data);
    }

    // Sends the parts joined by ';' in as few messages as fit, each starting with head.
    void SendJoined(Player* player, std::string const& head, std::vector<std::string> const& parts)
    {
        std::string line = head;
        for (std::string const& part : parts)
        {
            if (line.size() > head.size() && line.size() + 1 + part.size() > MAX_BODY)
            {
                Send(player, line);
                line = head;
            }
            if (line.size() > head.size())
                line += ';';
            line += part;
        }
        if (line.size() > head.size())
            Send(player, line);
    }

    bool ValidRequest(std::string_view req)
    {
        if (req.empty() || req.size() > 16)
            return false;
        for (char c : req)
            if (!std::isalnum(static_cast<unsigned char>(c)))
                return false;
        return true;
    }

    bool Knows(Player* player, ItemTemplate const* proto)
    {
        for (auto const& spell : proto->Spells)
            if (spell.SpellTrigger == ITEM_SPELLTRIGGER_LEARN_SPELL_ID && spell.SpellId > 0 &&
                player->HasSpell(spell.SpellId))
                return true;
        return false;
    }

    bool Teaches(ItemTemplate const* proto)
    {
        for (auto const& spell : proto->Spells)
            if (spell.SpellTrigger == ITEM_SPELLTRIGGER_LEARN_SPELL_ID && spell.SpellId > 0)
                return true;
        return false;
    }

    // Every item entry the player carries or stores, read once because a pool can hold thousands of rewards.
    std::unordered_set<uint32> HeldItems(Player* player)
    {
        std::unordered_set<uint32> held;
        for (Item const* item : player->GetDigitalInventory().Items())
            held.insert(item->GetEntry());
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < CURRENCYTOKEN_SLOT_END; ++slot)
        {
            Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item)
                continue;
            held.insert(item->GetEntry());
            if (Bag* bag = item->ToBag())
                for (uint32 i = 0; i < bag->GetBagSize(); ++i)
                    if (Item* inside = bag->GetItemByPos(i))
                        held.insert(inside->GetEntry());
        }
        return held;
    }

    // Whether opening a crate for this reward would be wasted: a known mount, pet or look, a Unique already carried
    // or stored, an unused copy, or a token with nothing left to unlock.
    bool Owns(Player* player, ItemTemplate const* proto, std::unordered_set<uint32> const& held)
    {
        if (Knows(player, proto) || KnowsEsteriaAppearance(player, proto->ItemId))
            return true;
        if ((proto->MaxCount == 1 || Teaches(proto)) && held.contains(proto->ItemId))
            return true;
        std::string const& script = sObjectMgr->GetScriptName(proto->ScriptId);
        return script == "item_dream_dance_token" ? KnowsEveryEsteriaDance(player) :
            IsDreamTokenUsedUp(player, script);
    }

    // A mount or pet this player could not learn if the crate gave it now.
    bool CannotLearn(Player* player, ItemTemplate const* proto)
    {
        return Teaches(proto) && (player->CanUseItem(proto) != EQUIP_ERR_OK || (proto->RequiredReputationFaction &&
            uint32(player->GetReputationRank(proto->RequiredReputationFaction)) < proto->RequiredReputationRank));
    }

    enum Blocked : uint8
    {
        BLOCKED_NO = 0,
        BLOCKED_OWNED = 1,
        BLOCKED_CANNOT_LEARN = 2
    };

    // Per reward, why this player cannot win it.
    std::vector<Blocked> BlockedRewards(Player* player, Edition const& edition)
    {
        std::unordered_set<uint32> const held = HeldItems(player);
        std::vector<Blocked> blocked;
        blocked.reserve(edition.rewards.size());
        for (Reward const& reward : edition.rewards)
        {
            ItemTemplate const* proto = sObjectMgr->GetItemTemplate(reward.item);
            blocked.push_back(Owns(player, proto, held) ? BLOCKED_OWNED :
                CannotLearn(player, proto) ? BLOCKED_CANNOT_LEARN : BLOCKED_NO);
        }
        return blocked;
    }

    // The edition's weights for this player, 0 for what they cannot win.
    std::vector<uint32> OpenWeights(Edition const& edition, std::vector<Blocked> const& blocked)
    {
        std::vector<uint32> weights = edition.weights;
        for (size_t i = 0; i < weights.size(); ++i)
            if (blocked[i] != BLOCKED_NO)
                weights[i] = 0;
        return weights;
    }

    // Answers the client's item query before it has to ask, once per session per item.
    void PushItems(Player* player, std::vector<uint32> const& items)
    {
        std::vector<uint32> fresh;
        {
            std::lock_guard<std::mutex> guard(sessionLock);
            auto& cached = sessions[player->GetGUID()].cached;
            for (uint32 item : items)
                if (cached.insert(item).second)
                    fresh.push_back(item);
        }
        for (uint32 item : fresh)
        {
            WorldPacket query(CMSG_ITEM_QUERY_SINGLE, 4);
            query << item;
            player->GetSession()->HandleItemQuerySingleOpcode(query);
        }
    }

    void SendDetails(Player* player, Edition const& edition)
    {
        Key const& key = keys.at(edition.key);
        std::vector<uint32> items{ edition.crate, edition.key };
        if (edition.rewards.size() <= PUSH_LIMIT)
            for (Reward const& reward : edition.rewards)
                items.push_back(reward.item);
        PushItems(player, items);
        std::vector<Blocked> const blocked = BlockedRewards(player, edition);
        Send(player, Acore::StringFormat("H:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}:{}", edition.crate, edition.key, key.price,
            player->GetItemCount(edition.crate), player->GetItemCount(edition.key), edition.pool,
            EsteriaCrates::Sum(OpenWeights(edition, blocked)), edition.rewards.size(), key.maxPerPurchase,
            edition.price, key.currency));

        bool list;
        {
            std::lock_guard<std::mutex> guard(sessionLock);
            list = sessions[player->GetGUID()].listed.insert(edition.crate).second;
        }
        if (list)
        {
            std::vector<std::string> rewards;
            for (Reward const& reward : edition.rewards)
                rewards.push_back(Acore::StringFormat("{},{},{},{}", reward.item, reward.count, reward.weight,
                    reward.rarity));
            SendJoined(player, Acore::StringFormat("S:{}:", edition.crate), rewards);
        }
        for (Blocked why : { BLOCKED_OWNED, BLOCKED_CANNOT_LEARN })
        {
            std::vector<std::string> indexes;
            for (size_t i = 0; i < blocked.size(); ++i)
                if (blocked[i] == why)
                    indexes.push_back(std::to_string(i));
            SendJoined(player, Acore::StringFormat("N:{}:{}:", edition.crate, uint32(why)), indexes);
        }
        Send(player, Acore::StringFormat("RE:{}", edition.crate));
    }

    void SendList(Player* player)
    {
        for (auto const& [crate, edition] : editions)
        {
            PushItems(player, { crate, edition.key });
            Send(player, Acore::StringFormat("LC:{}:{}:{}:{}:{}:{}:{}:{}", crate, edition.key,
                keys.at(edition.key).price, edition.price, player->GetItemCount(crate),
                player->GetItemCount(edition.key), edition.pool, keys.at(edition.key).currency));
        }
        Send(player, "LE");
    }

    // Replays the stored answer to a request already handled, so a resent packet never opens or buys twice.
    bool Replay(Player* player, std::string const& req)
    {
        std::vector<std::string> answer;
        {
            std::lock_guard<std::mutex> guard(sessionLock);
            for (auto const& [id, replies] : sessions[player->GetGUID()].replies)
                if (id == req)
                    answer = replies;
        }
        for (std::string const& reply : answer)
            Send(player, reply);
        return !answer.empty();
    }

    void Answer(Player* player, std::string const& req, std::string const& reply)
    {
        {
            std::lock_guard<std::mutex> guard(sessionLock);
            auto& replies = sessions[player->GetGUID()].replies;
            replies.emplace_back(req, std::vector<std::string>{ reply });
            if (replies.size() > REPLAY_DEPTH)
                replies.pop_front();
        }
        Send(player, reply);
    }

    void Refuse(Player* player, std::string const& req, char const* code)
    {
        // Refusals change nothing, so they are not stored: the same request may be retried once the cause is fixed.
        Send(player, Acore::StringFormat("E:{}:{}", req, code));
    }

    bool CanAct(Player* player)
    {
        return player->IsAlive() && !player->IsInCombat() && !player->GetDigitalInventory().Failed();
    }

    // Where a new item ended up. The values are also the `mailed` column and the W message's last field.
    enum class Delivered : uint8
    {
        Bags = 0,
        Mail = 1,
        Storage = 2,
        Unique = 3,  // mailed: the player already carries as many as the item allows
        Nowhere = 4
    };

    // Puts a new item in the bags, else in the player's Esteria (digital) storage, else, when allowed, in the mailbox.
    // An item the player may not carry more of (a Unique already owned) skips storage and waits in the mail.
    Delivered Deliver(Player* player, uint32 entry, uint32 count, bool mail, CharacterDatabaseTransaction trans)
    {
        ItemPosCountVec dest;
        InventoryResult const result = player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, entry, count);
        if (result == EQUIP_ERR_OK)
        {
            Item* item = player->StoreNewItem(dest, entry, true, Item::GenerateItemRandomPropertyId(entry));
            player->SendNewItem(item, count, true, false);
            return Delivered::Bags;
        }
        bool const unique = result == EQUIP_ERR_CANT_CARRY_MORE_OF_THIS;
        if (unique && !mail)
            return Delivered::Nowhere;
        Item* item = Item::CreateItem(entry, count, player);
        if (!item)
            return Delivered::Nowhere;
        if (!unique && player->GetDigitalInventory().Store(item))
            return Delivered::Storage;
        if (!mail)
        {
            delete item;
            return Delivered::Nowhere;
        }
        MailDraft("Loot crate reward", unique
            ? "You already carry as many of this item as you may, so this one waits here until you use or remove one."
            : "Your bags and storage were full, so your crate reward was sent here.")
            .AddItem(item)
            .SendMailTo(trans, MailReceiver(player), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM),
                MAIL_CHECK_MASK_COPIED);
        return unique ? Delivered::Unique : Delivered::Mail;
    }

    void Open(Player* player, Edition const& edition, std::string const& req)
    {
        if (!CanAct(player))
            return Refuse(player, req, "state");
        if (!player->GetItemCount(edition.crate))
            return Refuse(player, req, "nocrate");
        if (!player->GetItemCount(edition.key))
            return Refuse(player, req, "nokey");

        std::vector<uint32> const weights = OpenWeights(edition, BlockedRewards(player, edition));
        uint32 const total = EsteriaCrates::Sum(weights);
        if (!total)
            return Refuse(player, req, "owned");

        uint32 const roll = urand(1, total);
        size_t const index = EsteriaCrates::Pick(weights, roll);
        Reward const& reward = edition.rewards[index];

        // Consumption, the reward and the receipt commit together, so a crash leaves all of them or none.
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->DestroyItemCount(edition.crate, 1, true);
        player->DestroyItemCount(edition.key, 1, true);

        uint8 const where = uint8(Deliver(player, reward.item, reward.count, true, trans));

        trans->Append(Acore::StringFormat(
            "INSERT INTO `esteria_crate_opening` (`guid`, `account`, `request`, `crate`, `key_item`, `pool`, `reward`, "
            "`count`, `roll`, `mailed`) VALUES ({}, {}, '{}', {}, {}, {}, {}, {}, {}, {})",
            player->GetGUID().GetCounter(), player->GetSession()->GetAccountId(), req, edition.crate, edition.key,
            edition.pool, reward.item, reward.count, roll, where));
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);

        LOG_INFO("module.crates", "{} opened crate {} (pool {}): roll {}/{} -> item {} x{} (delivery {})",
            player->GetName(), edition.crate, edition.pool, roll, total, reward.item, reward.count, where);
        PushItems(player, { reward.item });
        Answer(player, req, Acore::StringFormat("W:{}:{}:{}:{}:{}:{}", req, edition.crate, index, reward.item,
            reward.count, where));
        SendDetails(player, edition);
    }

    // Buys keys (crate = false) or the crate itself. The gold, or the key's currency item, leaves the economy.
    void Buy(Player* player, Edition const& edition, bool crate, uint32 quantity, uint32 shownPrice,
        std::string const& req)
    {
        Key const& key = keys.at(edition.key);
        uint32 const entry = crate ? edition.crate : edition.key;
        uint32 const price = crate ? edition.price : key.price;
        if (!price)
            return Refuse(player, req, "notsold");
        if (!CanAct(player))
            return Refuse(player, req, "state");
        if (!quantity || quantity > key.maxPerPurchase)
            return Refuse(player, req, "quantity");
        if (shownPrice != price)
        {
            Refuse(player, req, "price");
            return SendDetails(player, edition);
        }

        uint32 const currency = crate ? 0 : key.currency;
        uint64 const total = uint64(price) * quantity;
        if (total > uint64(std::numeric_limits<int32>::max()) ||
            (currency ? !player->HasItemCount(currency, uint32(total)) : !player->HasEnoughMoney(uint32(total))))
            return Refuse(player, req, "money");

        // Purchases go to the bags or storage, never the mail: with both full nothing is charged.
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        if (Deliver(player, entry, quantity, false, trans) == Delivered::Nowhere)
            return Refuse(player, req, "bags");
        if (currency)
            player->DestroyItemCount(currency, uint32(total), true);
        else
            player->ModifyMoney(-int32(total));
        trans->Append(Acore::StringFormat(
            "INSERT INTO `esteria_crate_purchase` (`guid`, `account`, `request`, `item`, `quantity`, `unit_price`, "
            "`total`) VALUES ({}, {}, '{}', {}, {}, {}, {})",
            player->GetGUID().GetCounter(), player->GetSession()->GetAccountId(), req, entry, quantity, price, total));
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);

        LOG_INFO("module.crates", "{} bought {} x item {} for {} {} (destroyed)", player->GetName(), quantity,
            entry, total, currency ? "x item " + std::to_string(currency) : std::string("copper"));
        Answer(player, req, Acore::StringFormat("{}:{}:{}:{}:{}", crate ? "P" : "K", req, edition.crate, quantity,
            total));
        SendDetails(player, edition);
    }

    void HandleMessage(Player* player, std::string const& body)
    {
        std::vector<std::string_view> args = Acore::Tokenize(body, ':', true);
        if (args.empty())
            return;

        if (args[0] == "HI")
        {
            std::lock_guard<std::mutex> guard(sessionLock);
            Session& session = sessions[player->GetGUID()];
            session.addon = true;
            session.listed.clear();
            return;
        }
        if (args[0] == "L")
            return SendList(player);

        uint32 const crate = args.size() > 1 ? Acore::StringTo<uint32>(args[1]).value_or(0) : 0;
        auto const found = editions.find(crate);
        if (found == editions.end())
            return;
        Edition const& edition = found->second;

        if (args[0] == "D" && args.size() == 2)
            return SendDetails(player, edition);

        bool const open = args[0] == "O" && args.size() == 3;
        bool const buy = (args[0] == "B" || args[0] == "C") && args.size() == 5;
        if (!open && !buy)
            return;

        std::string const req(args.back());
        if (!ValidRequest(req) || Replay(player, req))
            return;

        {
            std::lock_guard<std::mutex> guard(sessionLock);
            auto& last = sessions[player->GetGUID()].last;
            auto const now = std::chrono::steady_clock::now();
            if (now - last < MIN_REQUEST_GAP)
                return Refuse(player, req, "busy");
            last = now;
        }

        if (open)
            return Open(player, edition, req);
        Buy(player, edition, args[0] == "C", Acore::StringTo<uint32>(args[2]).value_or(0),
            Acore::StringTo<uint32>(args[3]).value_or(0), req);
    }

    class CratesWorld final : public WorldScript
    {
    public:
        CratesWorld() : WorldScript("EsteriaCratesWorld", { WORLDHOOK_ON_STARTUP }) { }

        void OnStartup() override
        {
            if (QueryResult result = WorldDatabase.Query(
                "SELECT `item`, `price`, `max_per_purchase`, `currency` FROM `esteria_crate_key`"))
            {
                do
                {
                    Field* fields = result->Fetch();
                    uint32 const item = fields[0].Get<uint32>();
                    ItemTemplate const* proto = sObjectMgr->GetItemTemplate(item);
                    uint32 const price = fields[1].Get<uint32>();
                    uint32 const max = fields[2].Get<uint32>();
                    uint32 const currency = fields[3].Get<uint32>();
                    if (!proto || !price || !max || proto->Bonding != NO_BIND || max > proto->GetMaxStackSize() ||
                        (currency && !sObjectMgr->GetItemTemplate(currency)))
                    {
                        LOG_ERROR("module.crates", "Key {} rejected: missing template, zero price or limit, bound, "
                            "limit above stack size, or unknown currency item", item);
                        continue;
                    }
                    keys[item] = { price, max, currency };
                } while (result->NextRow());
            }

            std::unordered_map<uint32, std::vector<Reward>> pools;
            if (QueryResult result = WorldDatabase.Query(
                "SELECT `pool`, `item`, `count`, `weight`, `rarity` FROM `esteria_crate_reward` "
                "ORDER BY `pool`, `idx`"))
            {
                do
                {
                    Field* fields = result->Fetch();
                    pools[fields[0].Get<uint32>()].push_back({ fields[1].Get<uint32>(),
                        fields[2].Get<uint32>(), fields[3].Get<uint32>(), fields[4].Get<uint8>() });
                } while (result->NextRow());
            }

            uint32 const script = sObjectMgr->GetScriptId(ITEM_SCRIPT);
            if (QueryResult result = WorldDatabase.Query(
                "SELECT `crate`, `key_item`, `pool`, `price` FROM `esteria_crate_edition` WHERE `enabled` = 1"))
            {
                do
                {
                    Field* fields = result->Fetch();
                    Edition edition{ fields[0].Get<uint32>(), fields[1].Get<uint32>(), fields[2].Get<uint32>(),
                        fields[3].Get<uint32>(), {}, {}, 0 };
                    ItemTemplate const* crate = sObjectMgr->GetItemTemplate(edition.crate);
                    auto const pool = pools.find(edition.pool);
                    bool valid = crate && crate->ScriptId == script && keys.contains(edition.key) &&
                        pool != pools.end();
                    if (valid)
                    {
                        edition.rewards = pool->second;
                        for (Reward const& reward : edition.rewards)
                        {
                            ItemTemplate const* proto = sObjectMgr->GetItemTemplate(reward.item);
                            valid = valid && proto && reward.count && reward.count <= proto->GetMaxStackSize();
                            edition.weights.push_back(reward.weight);
                        }
                        edition.total = EsteriaCrates::TotalWeight(edition.weights);
                        valid = valid && edition.total;
                    }
                    if (!valid)
                    {
                        LOG_ERROR("module.crates", "Crate edition {} (pool {}) rejected: check the crate script, "
                            "key, reward items, counts and weights", edition.crate, edition.pool);
                        continue;
                    }
                    editions[edition.crate] = std::move(edition);
                } while (result->NextRow());
            }
            LOG_INFO("module.crates", "Loaded {} crate editions and {} key types", editions.size(), keys.size());
        }
    };

    class CratesPlayer final : public PlayerScript
    {
    public:
        CratesPlayer() : PlayerScript("EsteriaCratesPlayer", {
            PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE,
            PLAYERHOOK_ON_LOGOUT
        }) { }

        void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
        {
            if (!player || lang != LANG_ADDON || msg.size() <= PREFIX_LEN ||
                msg.compare(0, PREFIX_LEN, PREFIX_IN) != 0)
                return;
            HandleMessage(player, msg.substr(PREFIX_LEN));
        }

        void OnPlayerLogout(Player* player) override
        {
            std::lock_guard<std::mutex> guard(sessionLock);
            sessions.erase(player->GetGUID());
        }
    };

    class CrateItem final : public ItemScript
    {
    public:
        CrateItem() : ItemScript(ITEM_SCRIPT) { }

        bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
        {
            // Using a crate never consumes it; it only opens the window. Release the client's item lock.
            player->SendEquipError(EQUIP_ERR_NONE, item, nullptr);
            auto const found = editions.find(item->GetEntry());
            if (found == editions.end())
            {
                player->SendSystemMessage("This crate cannot be opened right now.");
                return true;
            }

            bool addon;
            {
                std::lock_guard<std::mutex> guard(sessionLock);
                addon = sessions[player->GetGUID()].addon;
            }
            if (!addon)
            {
                player->SendSystemMessage("Opening crates needs the EsteriaCrates interface, which is not loaded.");
                return true;
            }

            Send(player, Acore::StringFormat("OPEN:{}", found->first));
            SendDetails(player, found->second);
            return true;
        }
    };
}

void AddSC_esteria_crates()
{
    new CratesWorld();
    new CratesPlayer();
    new CrateItem();
}
