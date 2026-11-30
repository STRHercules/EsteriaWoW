#include "BattlemonBattles.h"
#include "BattlemonMgr.h"
#include "Chat.h"
#include "ChatCommand.h"
#include "Config.h"
#include "Log.h"
#include "Group.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "WorldSession.h"
#include <algorithm>

using namespace Acore::ChatCommands;

namespace
{
    bool IsMessage(uint32 language, std::string const& text)
    {
        return language == LANG_ADDON && text.compare(0, 4, "BMB\t") == 0;
    }
}

class BattlemonBattlesWorld final : public WorldScript
{
public:
    BattlemonBattlesWorld() : WorldScript("BattlemonBattlesWorld", {
        WORLDHOOK_ON_BEFORE_CONFIG_LOAD, WORLDHOOK_ON_UPDATE, WORLDHOOK_ON_STARTUP}) { }

    // Before anyone logs in: wager stakes a crash left in escrow go back to their owners.
    void OnStartup() override
    {
        BattlemonBattles::RefundStakes();
    }

    void OnBeforeConfigLoad(bool /*reload*/) override
    {
        BattlemonBattles::Instance().LoadConfig();
    }

    void OnUpdate(uint32 diff) override
    {
        BattlemonBattles::Instance().Update(diff);
        // A fuzz run at boot, for realms without a console: reports land in the server log.
        if (!_fuzzed)
        {
            _fuzzed = true;
            if (uint32 const count = sConfigMgr->GetOption<uint32>("BattlemonBattles.FuzzOnStartup", 0, false))
            {
                bool const verbose = sConfigMgr->GetOption<bool>("BattlemonBattles.FuzzVerbose", false, false);
                for (bool doubles : {false, true})
                    for (std::string const& line :
                         BattlemonBattles::Instance().Simulate(std::min(count, 5000u), doubles, 50, verbose))
                        LOG_INFO("module", "{}", line);
            }
        }
    }

private:
    bool _fuzzed = false;
};

class BattlemonBattlesPlayer final : public PlayerScript
{
public:
    BattlemonBattlesPlayer() : PlayerScript("BattlemonBattlesPlayer", {
        PLAYERHOOK_ON_BEFORE_LOGOUT, PLAYERHOOK_ON_LOGOUT, PLAYERHOOK_ON_MAP_CHANGED,
        PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE,
        PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT, PLAYERHOOK_CAN_PLAYER_USE_GROUP_CHAT}) { }

    void OnPlayerBeforeLogout(Player* player) override
    {
        BattlemonBattles::Instance().Leave(player);
    }

    void OnPlayerLogout(Player* player) override
    {
        BattlemonBattles::Instance().Enqueue(player->GetGUID(), "", true);
    }

    void OnPlayerMapChanged(Player* player) override
    {
        BattlemonBattles::Instance().Enqueue(player->GetGUID(), "", true);
    }

    void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& language,
        std::string& text) override
    {
        if (IsMessage(language, text))
            BattlemonBattles::Instance().Enqueue(player->GetGUID(), text.substr(4));
    }

    bool OnPlayerCanUseChat(Player* /*player*/, uint32 /*type*/, uint32 language,
        std::string& text, Player* /*receiver*/) override
    {
        return !IsMessage(language, text);
    }

    bool OnPlayerCanUseChat(Player* /*player*/, uint32 /*type*/, uint32 language,
        std::string& text, Group* /*group*/) override
    {
        return !IsMessage(language, text);
    }
};

class BattlemonBattlesCommands final : public CommandScript
{
public:
    BattlemonBattlesCommands() : CommandScript("BattlemonBattlesCommands") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable actions = {
            {"duel", Challenge, SEC_PLAYER, Console::No},
            {"accept", Accept, SEC_PLAYER, Console::No},
            {"decline", Decline, SEC_PLAYER, Console::No},
            {"forfeit", Forfeit, SEC_PLAYER, Console::No},
            {"simulate", Simulate, SEC_ADMINISTRATOR, Console::Yes}
        };
        static ChatCommandTable commands = {{"bmb", actions}};
        return commands;
    }

    static bool Queue(ChatHandler* handler, char const* command)
    {
        if (handler->GetSession())
            BattlemonBattles::Instance().Enqueue(handler->GetSession()->GetPlayer()->GetGUID(), command);
        return true;
    }

    static bool Challenge(ChatHandler* handler) { return Queue(handler, "CHALLENGE"); }
    static bool Accept(ChatHandler* handler) { return Queue(handler, "ACCEPT"); }
    static bool Decline(ChatHandler* handler) { return Queue(handler, "DECLINE"); }
    static bool Forfeit(ChatHandler* handler) { return Queue(handler, "FORFEIT"); }

    // .bmb simulate [count=200] [singles|doubles] [level=50]: the battle fuzzer, run on the world thread right here.
    static bool Simulate(ChatHandler* handler, Optional<uint32> count, Optional<std::string> mode, Optional<uint32> level)
    {
        bool const doubles = mode && *mode == "doubles";
        if (mode && !doubles && *mode != "singles")
        {
            handler->SendSysMessage("Usage: .bmb simulate [count] [singles|doubles] [level]");
            return true;
        }
        for (std::string const& line : BattlemonBattles::Instance().Simulate(std::clamp(count.value_or(200), 1u, 5000u),
                 doubles, std::clamp(level.value_or(50), 1u, 100u)))
            handler->SendSysMessage(line);
        return true;
    }
};

void AddSC_battlemon_battles()
{
    sBattlemonMgr->SetExtension(&BattlemonBattles::Instance());
    new BattlemonBattlesWorld();
    new BattlemonBattlesPlayer();
    new BattlemonBattlesCommands();
}
