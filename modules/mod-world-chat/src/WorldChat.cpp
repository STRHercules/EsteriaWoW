/*
<--------------------------------------------------------------------------->
- Developer(s): Ouizzy
- Complete: 100%
- ScriptName: 'World chat'
<--------------------------------------------------------------------------->
*/

#include <ranges>

#include "WorldChat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "StringFormat.h"
#include "WorldSessionMgr.h"

#if AC_COMPILER == AC_COMPILER_GNU
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#endif

static WC::Config g_wcConfig;

static std::string strToLower(std::string str) {
    std::transform(str.begin(), str.end(), str.begin(), ::tolower);
    return str;
}

WC::PlayerState::PlayerState() : chatEnabled(g_wcConfig.loginState) {
}

void WC::WorldChat_Config::OnBeforeConfigLoad(const bool /*reload*/) {
    g_wcConfig.enabled      = sConfigMgr->GetOption<bool>("WorldChat.Enable", true);
    g_wcConfig.crossFaction = sConfigMgr->GetOption<bool>("WorldChat.CrossFaction", true);
    g_wcConfig.announce     = sConfigMgr->GetOption<bool>("WorldChat.Announce", true);
    g_wcConfig.channelName  = strToLower(sConfigMgr->GetOption<std::string>("WorldChat.ChannelName", "world"));
    g_wcConfig.loginState   = sConfigMgr->GetOption<bool>("WorldChat.OnLogin.State", true);

    g_wcConfig.discord      = sConfigMgr->GetOption<bool>("WorldChat.Discord.Enable", false);

    std::string channelMessage;
    if (g_wcConfig.channelName != "") {
        channelMessage = " or use /join " + g_wcConfig.channelName;
    }

    std::string factionMessage;
    if (g_wcConfig.crossFaction) {
        factionMessage = " with your faction";
    }

    g_wcConfig.announceMessage = Acore::StringFormat(
        "This server is running the |cff4CFF00WorldChat |rmodule. Use .chat{} to communicate{}.", channelMessage,
        factionMessage);
}

void WC::SendWorldMessage(Player const &sender, const std::string &msg, const int team) {
    if (msg.empty()) {
        return;
    }

    if (!g_wcConfig.enabled) {
        ChatHandler(sender.GetSession()).PSendSysMessage(
            Acore::StringFormat("[WC] {}World Chat System is disabled.|r", ChatColor::RED)
        );
        return;
    }

    if (!sender.CanSpeak()) {
        ChatHandler(sender.GetSession()).PSendSysMessage(
            Acore::StringFormat("[WC] {}You can't use World Chat while muted!|r", ChatColor::RED)
        );
        return;
    }

    if (!g_wcConfig.playerStates[sender.GetGUID().GetCounter()].chatEnabled) {
        ChatHandler(sender.GetSession()).PSendSysMessage(
            Acore::StringFormat("[WC] {}World Chat is hidden. (.chat off)|r", ChatColor::RED)
        );
        return;
    }

    // One-faction messages and playerbot chatter stay in the game
    if (g_wcConfig.discord && team == -1 && !sender.GetSession()->IsBot()) {
        std::string text = msg;
        CharacterDatabase.EscapeString(text);
        CharacterDatabase.Execute("INSERT INTO world_chat_relay (to_game, name, message) VALUES (0, '{}', '{}')",
                                  sender.GetName(), text);
    }

    const AccountTypes senderSecurity = sender.GetSession()->GetSecurity();

    WorldSessionMgr::SessionMap sessions = sWorldSessionMgr->GetAllSessions();
    for (WorldSession* const &session: sessions | std::views::values) {
        if (!session) {
            LOG_DEBUG("WorldChat", "Skipping invalid session.");
            continue;
        }

        const Player* target = session->GetPlayer();

        if (!target || !target->IsInWorld()) {
            LOG_DEBUG("WorldChat", "Skipping invalid/loading player.");
            continue;
        }

        if (const uint64 targetGuid = target->GetGUID().GetCounter();
            !g_wcConfig.playerStates[targetGuid].chatEnabled) {
            LOG_DEBUG("WorldChat", "Skipping disabled player.");
            continue;
        }

        if (target->GetTeamId() != team && team != -1) {
            return;
        }

        if (sender.GetTeamId() != target->GetTeamId()
            && !g_wcConfig.crossFaction
            && senderSecurity == SEC_PLAYER
            && target->GetSession()->GetSecurity() == SEC_PLAYER) {
            continue;
        }

        const std::string &senderName = sender.GetName();

        std::string outMessage;
        if (sender.isGMChat() || sender.IsDeveloper()) {
            outMessage = Acore::StringFormat(
                MessageTemplate,
                GMIcon,
                ClassColor[sender.getClass()],
                senderName,
                senderName,
                ChatColor::WHITE,
                msg);
        } else {
            // Checked, not indexed raw: a persistent team outside this table must never read
            // past the array, which is what a raw index would do for Freeborn before its
            // badge entry exists.
            uint8 const senderTeam = sender.GetTeamId();
            std::string_view const senderTeamIcon =
                senderTeam < TeamColored.size() ? TeamColored[senderTeam] : std::string_view();

            outMessage = Acore::StringFormat(
                MessageTemplate,
                senderTeamIcon,
                ClassColor[sender.getClass()],
                senderName,
                senderName,
                ChatColor::WHITE,
                msg);
        }
        ChatHandler(target->GetSession()).PSendSysMessage(outMessage);
    }
}

void WC::WorldChat_Discord::OnStartup() {
    if (g_wcConfig.discord) {
        // Discord messages from before a restart are old news
        CharacterDatabase.DirectExecute("DELETE FROM world_chat_relay WHERE to_game = 1");
    }
}

void WC::WorldChat_Discord::OnUpdate(const uint32 diff) {
    _queries.ProcessReadyCallbacks();

    if (!g_wcConfig.enabled || !g_wcConfig.discord) {
        return;
    }

    _pruneTimer += diff;
    if (_pruneTimer >= HOUR * IN_MILLISECONDS) {
        _pruneTimer = 0;
        CharacterDatabase.Execute("DELETE FROM world_chat_relay WHERE created < NOW() - INTERVAL 1 HOUR");
    }

    _pollTimer += diff;
    if (_waiting || _pollTimer < IN_MILLISECONDS) {
        return;
    }

    _pollTimer = 0;
    _waiting = true;
    _queries.AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
        "SELECT id, name, message FROM world_chat_relay WHERE to_game = 1 AND id > {} ORDER BY id LIMIT 20", _lastId))
        .WithCallback([this](QueryResult result) { Deliver(std::move(result)); }));
}

void WC::WorldChat_Discord::Deliver(QueryResult result) {
    _waiting = false;
    if (!result) {
        return;
    }

    // A bare "|" would let Discord users inject fake links, colors and textures
    auto const escape = [](std::string const& text) {
        std::string out;
        for (char const c: text) {
            out.append(c == '|' ? 2 : 1, c);
        }
        return out;
    };

    do {
        Field* fields = result->Fetch();
        _lastId = fields[0].Get<uint64>();
        std::string const line = Acore::StringFormat("[World][|cff5865F2Discord|r][{}]: {}",
            escape(fields[1].Get<std::string>()), escape(fields[2].Get<std::string>()));

        for (WorldSession* const session: sWorldSessionMgr->GetAllSessions() | std::views::values) {
            Player const* target = session ? session->GetPlayer() : nullptr;
            if (target && target->IsInWorld() && !session->IsBot()
                && g_wcConfig.playerStates[target->GetGUID().GetCounter()].chatEnabled) {
                ChatHandler(session).SendSysMessage(line);
            }
        }
    } while (result->NextRow());

    CharacterDatabase.Execute("DELETE FROM world_chat_relay WHERE to_game = 1 AND id <= {}", _lastId);
}

void WC::WorldChat_Announce::OnPlayerLogin(Player* player) {
    if (g_wcConfig.enabled && g_wcConfig.announce) {
        ChatHandler(player->GetSession()).SendSysMessage(g_wcConfig.announceMessage);
    }
}

bool WC::WorldChat_Announce::OnPlayerCanUseChat(Player* player, uint32 /*type*/, const uint32 lang, std::string &msg,
                                                Channel* channel) {
    if (g_wcConfig.channelName != "" && lang != LANG_ADDON && strToLower(channel->GetName()) == g_wcConfig.
        channelName) {
        SendWorldMessage(*player, msg, -1);
        return false;
    }
    return true;
}

bool WC::WorldChat::HandleWorldChatCommand(ChatHandler* pChat, const char* msg) {
    const std::string message = Acore::String::Trim(std::string(msg));
    if (message.empty()) {
        return false;
    }

    SendWorldMessage(*pChat->GetSession()->GetPlayer(), message, -1);

    return true;
}

bool WC::WorldChat::HandleWorldChatHordeCommand(ChatHandler* pChat, const char* msg) {
    SendWorldMessage(*pChat->GetSession()->GetPlayer(), msg, TEAM_HORDE);

    return true;
}

bool WC::WorldChat::HandleWorldChatAllianceCommand(ChatHandler* pChat, const char* msg) {
    SendWorldMessage(*pChat->GetSession()->GetPlayer(), msg, TEAM_ALLIANCE);

    return true;
}

bool WC::WorldChat::HandleWorldChatOnCommand(ChatHandler* handler) {
    const Player* player = handler->GetSession()->GetPlayer();

    if (!g_wcConfig.enabled) {
        ChatHandler(player->GetSession()).PSendSysMessage(
            Acore::StringFormat("[WC] {}WorldChat System is disabled.|r",
                                ChatColor::RED));
        return true;
    }

    const uint64 guid = player->GetGUID().GetCounter();
    if (g_wcConfig.playerStates[guid].chatEnabled) {
        ChatHandler(player->GetSession()).PSendSysMessage(
            Acore::StringFormat("[WC] {}World Chat is already visible.|r",
                                ChatColor::YELLOW));
        return true;
    }

    g_wcConfig.playerStates[guid].chatEnabled = true;
    ChatHandler(player->GetSession()).PSendSysMessage(
        Acore::StringFormat("[WC] {}World Chat is now visible.|r",
                            ChatColor::GREEN));

    return true;
}

bool WC::WorldChat::HandleWorldChatOffCommand(ChatHandler* handler) {
    const Player* player = handler->GetSession()->GetPlayer();

    if (!sConfigMgr->GetOption<bool>("WorldChat.Enable", true)) {
        ChatHandler(player->GetSession()).PSendSysMessage(
            Acore::StringFormat("[WC] {}World Chat System is disabled.|r",
                                ChatColor::RED));
        return true;
    }

    const uint64 guid = player->GetGUID().GetCounter();
    if (!g_wcConfig.playerStates[guid].chatEnabled) {
        ChatHandler(player->GetSession()).PSendSysMessage(
            Acore::StringFormat("[WC] {}World Chat is already hidden.|r",
                                ChatColor::YELLOW));
        return true;
    }

    g_wcConfig.playerStates[guid].chatEnabled = false;

    ChatHandler(player->GetSession()).PSendSysMessage(
        Acore::StringFormat("[WC] {}World Chat is now hidden.|r",
                            ChatColor::GREEN));

    return true;
}

Acore::ChatCommands::ChatCommandTable WC::WorldChat::GetCommands() const {
    static Acore::ChatCommands::ChatCommandTable chatCommandTable = {
        {"on", HandleWorldChatOnCommand, SEC_PLAYER, Acore::ChatCommands::Console::No},
        {"off", HandleWorldChatOffCommand, SEC_PLAYER, Acore::ChatCommands::Console::No},
        {"", HandleWorldChatCommand, SEC_PLAYER, Acore::ChatCommands::Console::No},
    };
    static Acore::ChatCommands::ChatCommandTable commandTable =
    {
        {"chat", chatCommandTable},
        {"chath", HandleWorldChatHordeCommand, SEC_MODERATOR, Acore::ChatCommands::Console::No},
        {"chata", HandleWorldChatAllianceCommand, SEC_MODERATOR, Acore::ChatCommands::Console::No},
    };

    return commandTable;
}


void AddSC_WorldChatScripts() {
    new WC::WorldChat_Config();
    new WC::WorldChat_Announce();
    new WC::WorldChat_Discord();
    new WC::WorldChat();
}
