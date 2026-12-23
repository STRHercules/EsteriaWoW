#include "Incarnations.h"

#include "Chat.h"
#include "DatabaseEnv.h"
#include "Log.h"
#include "Player.h"
#include "Random.h"
#include "StringConvert.h"
#include "Tokenize.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <set>
#include <unordered_map>

namespace
{
    struct Category
    {
        uint8 kind = 0;
        uint32 key = 0;
        uint32 classMask = 0;
    };

    std::unordered_map<uint32, Category> s_categories;
    std::unordered_map<uint32, uint32> s_formCategory;
    std::unordered_map<uint32, uint32> s_creatureCategory;
    std::map<std::pair<uint32, uint32>, std::string> s_looks; // (category, display) -> name

    // account -> unlocked looks; loaded on the first list request of a session, then kept in step with unlocks.
    std::mutex s_ownedLock;
    std::unordered_map<uint32, std::set<std::pair<uint32, uint32>>> s_owned;

    void Reply(Player* player, std::string const& body)
    {
        // CHAT_MSG_WHISPER, never CHAT_MSG_ADDON: see FreebornClaim.h (the client rejects type 0xFF).
        WorldPacket data;
        ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player,
            std::string(Incarnations::AddonPrefix) + "\t" + body);
        player->GetSession()->SendPacket(&data);
    }

    std::set<std::pair<uint32, uint32>>& Owned(uint32 account) // caller holds s_ownedLock
    {
        auto found = s_owned.find(account);
        if (found != s_owned.end())
            return found->second;
        auto& owned = s_owned[account];
        if (QueryResult result = CharacterDatabase.Query(
            "SELECT `category`, `display` FROM `account_incarnation` WHERE `account` = {}", account))
        {
            do
                owned.emplace((*result)[0].Get<uint32>(), (*result)[1].Get<uint32>());
            while (result->NextRow());
        }
        return owned;
    }

    void SendOwned(Player* player)
    {
        std::vector<std::string> chunks(1);
        {
            std::lock_guard<std::mutex> guard(s_ownedLock);
            for (auto const& [category, display] : Owned(player->GetSession()->GetAccountId()))
            {
                std::string entry = std::to_string(category) + ":" + std::to_string(display) + ",";
                if (chunks.back().size() + entry.size() > 180) // stays inside the client's 255 byte addon message
                    chunks.emplace_back();
                chunks.back() += entry;
            }
        }
        Reply(player, "ownreset");
        for (std::string const& chunk : chunks)
            if (!chunk.empty())
                Reply(player, "own\t" + chunk);
    }
}

void Incarnations::LoadFromDB()
{
    s_categories.clear();
    s_formCategory.clear();
    s_creatureCategory.clear();
    s_looks.clear();

    if (QueryResult result = WorldDatabase.Query("SELECT `id`, `kind`, `key`, `class_mask` FROM `esteria_incarnation_category`"))
    {
        do
        {
            Field* fields = result->Fetch();
            Category category{fields[1].Get<uint8>(), fields[2].Get<uint32>(), fields[3].Get<uint32>()};
            uint32 id = fields[0].Get<uint32>();
            if (category.kind == KIND_FORM)
                s_formCategory[category.key] = id;
            else if (category.kind == KIND_SUMMON)
                s_creatureCategory[category.key] = id;
            else
                continue;
            s_categories[id] = category;
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query("SELECT `form`, `category` FROM `esteria_incarnation_form`"))
    {
        do
        {
            Field* fields = result->Fetch();
            auto category = s_categories.find(fields[1].Get<uint32>());
            if (category != s_categories.end() && category->second.kind == KIND_FORM)
                s_formCategory[fields[0].Get<uint32>()] = category->first;
        } while (result->NextRow());
    }

    if (QueryResult result = WorldDatabase.Query("SELECT `category`, `display`, `name` FROM `esteria_incarnation`"))
    {
        do
        {
            Field* fields = result->Fetch();
            if (s_categories.count(fields[0].Get<uint32>()))
                s_looks.emplace(std::make_pair(fields[0].Get<uint32>(), fields[1].Get<uint32>()),
                    fields[2].Get<std::string>());
        } while (result->NextRow());
    }

    LOG_INFO("server.loading", ">> Loaded {} incarnation categories and {} looks", s_categories.size(), s_looks.size());
}

uint32 Incarnations::CategoryForForm(uint32 form)
{
    auto found = s_formCategory.find(form);
    return found == s_formCategory.end() ? 0 : found->second;
}

uint32 Incarnations::CategoryForCreature(uint32 entry)
{
    auto found = s_creatureCategory.find(entry);
    return found == s_creatureCategory.end() ? 0 : found->second;
}

bool Incarnations::IsLook(uint32 category, uint32 display, uint8 playerClass)
{
    auto found = s_categories.find(category);
    if (found == s_categories.end() || !playerClass || !(found->second.classMask & (1u << (playerClass - 1))))
        return false;
    return !display || s_looks.count({category, display});
}

std::string Incarnations::UnlockRandom(Player* player)
{
    uint32 const account = player->GetSession()->GetAccountId();
    std::pair<uint32, uint32> look;
    std::string name;
    {
        std::lock_guard<std::mutex> guard(s_ownedLock);
        auto& owned = Owned(account);
        std::vector<std::map<std::pair<uint32, uint32>, std::string>::const_iterator> open;
        for (auto itr = s_looks.begin(); itr != s_looks.end(); ++itr)
            if (!owned.count(itr->first))
                open.push_back(itr);
        if (open.empty())
            return "";
        auto const picked = open[urand(0, open.size() - 1)];
        look = picked->first;
        name = picked->second;
        owned.insert(look);
    }
    CharacterDatabase.Execute("INSERT IGNORE INTO `account_incarnation` (`account`, `category`, `display`) "
        "VALUES ({}, {}, {})", account, look.first, look.second);
    SendOwned(player);
    return name;
}

bool Incarnations::OwnsAll(Player* player)
{
    std::lock_guard<std::mutex> guard(s_ownedLock);
    auto const& owned = Owned(player->GetSession()->GetAccountId());
    return std::all_of(s_looks.begin(), s_looks.end(), [&](auto const& look) { return owned.count(look.first) > 0; });
}

bool Incarnations::HandleAddonMessage(Player* player, std::string const& msg)
{
    std::string const prefix = std::string(AddonPrefix) + "\t";
    if (!player || msg.compare(0, prefix.size(), prefix) != 0)
        return false;

    std::vector<std::string_view> args = Acore::Tokenize(std::string_view(msg).substr(prefix.size()), '\t', false);
    if (args.empty())
        return true;

    if (args[0] == "list")
    {
        std::string body = "list\t";
        for (auto const& [category, display] : player->GetIncarnations())
            body += std::to_string(category) + ":" + std::to_string(display) + ",";
        Reply(player, body);
        SendOwned(player);
        return true;
    }

    if (args[0] == "set" && args.size() == 3)
    {
        Optional<uint32> category = Acore::StringTo<uint32>(args[1]);
        Optional<uint32> display = Acore::StringTo<uint32>(args[2]);
        bool owned = category && display && !*display;
        if (category && display && *display)
        {
            std::lock_guard<std::mutex> guard(s_ownedLock);
            owned = Owned(player->GetSession()->GetAccountId()).count({*category, *display}) > 0;
        }
        if (owned && IsLook(*category, *display, player->getClass()) && player->SetIncarnation(*category, *display))
            Reply(player, "ok\t" + std::to_string(*category) + "\t" + std::to_string(*display));
        else
            Reply(player, "err\t" + std::string(args[1]));
        return true;
    }

    return true;
}
