#include "AscendantMgr.h"

#include "Chat.h"
#include "CommandScript.h"
#include "Player.h"
#include "PlayerScript.h"
#include "WorldScript.h"

using namespace Acore::ChatCommands;

namespace
{
    using Ascendant::State;

    class AscendantWorld final : public WorldScript
    {
    public:
        AscendantWorld() : WorldScript("EsteriaAscendantWorld", {
            WORLDHOOK_ON_AFTER_CONFIG_LOAD,
            WORLDHOOK_ON_STARTUP
        }) { }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            sAscendantMgr->LoadConfig();
        }

        void OnStartup() override
        {
            sAscendantMgr->LoadWorld();
        }
    };

    class AscendantPlayer final : public PlayerScript
    {
    public:
        AscendantPlayer() : PlayerScript("EsteriaAscendantPlayer", {
            PLAYERHOOK_ON_LOGIN,
            PLAYERHOOK_ON_LOGOUT,
            PLAYERHOOK_ON_SAVE,
            PLAYERHOOK_ON_DELETE_FROM_DB,
            PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE
        }) { }

        void OnPlayerLogin(Player* player) override { sAscendantMgr->OnLogin(player); }
        void OnPlayerLogout(Player* player) override { sAscendantMgr->OnLogout(player); }
        void OnPlayerSave(Player* player) override { sAscendantMgr->Save(player); }

        void OnPlayerDeleteFromDB(CharacterDatabaseTransaction trans, uint32 guid) override
        {
            sAscendantMgr->OnDelete(trans, guid);
        }

        // The window's requests: an addon whisper to oneself, "EASC\t<body>".
        void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
        {
            static constexpr std::string_view prefix = "EASC\t";
            if (player && lang == LANG_ADDON && msg.size() > prefix.size() && msg.starts_with(prefix))
                sAscendantMgr->HandleClient(player, msg.substr(prefix.size()));
        }
    };

    char const* Explain(Ascendant::Result result)
    {
        switch (result)
        {
            case Ascendant::RESULT_OK:               return "Done.";
            case Ascendant::RESULT_OFF:              return "Ascendant Skills are not available right now.";
            case Ascendant::RESULT_NO_NODE:          return "There is no Ascendant node with that id.";
            case Ascendant::RESULT_LOCKED_SKILL:     return "That skill has not reached its final cap.";
            case Ascendant::RESULT_WRONG_RANK:       return "Learn the ranks in order.";
            case Ascendant::RESULT_MAX_RANK:         return "That node is already at its highest rank.";
            case Ascendant::RESULT_LEVEL:            return "Your Ascendant level is too low for that node.";
            case Ascendant::RESULT_NEEDS_NODE:       return "Fill the specialization it builds on first.";
            case Ascendant::RESULT_EXCLUSIVE:        return "You already have the other capstone.";
            case Ascendant::RESULT_POINTS:           return "Not enough Expertise Points.";
            case Ascendant::RESULT_BUSY:
                return "Not while dead, in combat, or in a battleground, arena or duel.";
            case Ascendant::RESULT_NOTHING_TO_RESET: return "That tree has nothing to reset.";
            case Ascendant::RESULT_GOLD:             return "You don't have enough gold.";
            case Ascendant::RESULT_TOO_FAST:         return "Too many requests.";
        }
        return "That didn't work.";
    }

    class AscendantCommands final : public CommandScript
    {
    public:
        AscendantCommands() : CommandScript("esteria_ascendant_commandscript") { }

        ChatCommandTable GetCommands() const override
        {
            static ChatCommandTable table =
            {
                { "list",     HandleList,     SEC_PLAYER,        Console::No },
                { "buy",      HandleBuy,      SEC_PLAYER,        Console::No },
                { "respec",   HandleRespec,   SEC_PLAYER,        Console::No },
                { "info",     HandleInfo,     SEC_GAMEMASTER,    Console::No },
                { "addxp",    HandleAddXp,    SEC_GAMEMASTER,    Console::No },
                { "setlevel", HandleSetLevel, SEC_GAMEMASTER,    Console::No },
                { "reset",    HandleReset,    SEC_ADMINISTRATOR, Console::No },
                { "reload",   HandleReload,   SEC_ADMINISTRATOR, Console::Yes },
            };
            static ChatCommandTable root =
            {
                { "ascendant", table },
            };
            return root;
        }

        static void Print(ChatHandler* handler, Player* player, State& state)
        {
            for (auto const& [id, skill] : sAscendantMgr->Skills())
            {
                auto it = state.skills.find(id);
                if (it == state.skills.end())
                {
                    handler->PSendSysMessage("{} ({}): {}/{}, not open yet", skill.name, id,
                        sAscendantMgr->SkillValue(player, id), skill.cap);
                    continue;
                }
                handler->PSendSysMessage("{} ({}): level {}, {} XP, {} today, {} points free{}", skill.name, id,
                    sAscendantMgr->LevelOf(it->second), it->second.xp, it->second.dayXp,
                    sAscendantMgr->PointsOf(state, id), it->second.active ? "" : " (off: skill below its cap)");
            }
        }

        static bool HandleList(ChatHandler* handler, Optional<uint16> skillId)
        {
            Player* self = handler->GetPlayer();
            State* state = sAscendantMgr->Get(self);
            if (!state)
                return Answer(handler, Ascendant::RESULT_OFF);
            Print(handler, self, *state);
            if (!skillId)
            {
                handler->SendSysMessage("Show a tree with .ascendant list <skill>.");
                return true;
            }
            for (auto const& [id, node] : sAscendantMgr->Nodes())
                if (node.skill == *skillId)
                    handler->PSendSysMessage("  [{}] {} {}/{}, level {}, {} points per rank", id, node.name,
                        uint32(Ascendant::RankOf(state->ranks, id)), uint32(node.maxRank), node.reqLevel,
                        uint32(node.cost));
            handler->SendSysMessage("Learn a rank with .ascendant buy <node>.");
            return true;
        }

        static bool Answer(ChatHandler* handler, Ascendant::Result result)
        {
            handler->SendSysMessage(Explain(result));
            return result == Ascendant::RESULT_OK;
        }

        static bool HandleBuy(ChatHandler* handler, uint16 node)
        {
            Player* self = handler->GetPlayer();
            State* state = sAscendantMgr->Get(self);
            if (!state)
                return Answer(handler, Ascendant::RESULT_OFF);
            return Answer(handler, sAscendantMgr->Buy(self, node, uint8(Ascendant::RankOf(state->ranks, node) + 1)));
        }

        static bool HandleRespec(ChatHandler* handler, uint16 skill, Optional<std::string> confirm)
        {
            Player* self = handler->GetPlayer();
            State* state = sAscendantMgr->Get(self);
            if (!state)
                return Answer(handler, Ascendant::RESULT_OFF);
            auto it = state->skills.find(skill);
            if (it == state->skills.end())
                return Answer(handler, Ascendant::RESULT_LOCKED_SKILL);
            if (confirm != "confirm")
            {
                handler->PSendSysMessage("Resetting this tree costs {} gold. Type .ascendant respec {} confirm.",
                    sAscendantMgr->RespecCopper(it->second) / GOLD, skill);
                return true;
            }
            return Answer(handler, sAscendantMgr->Respec(self, skill, false));
        }

        // GM: the selected player and one of the skills
        static Player* Target(ChatHandler* handler, uint16 skill = 0)
        {
            Player* target = handler->getSelectedPlayerOrSelf();
            if (!sAscendantMgr->Get(target))
            {
                handler->SendSysMessage("Ascendant Skills are off, or the target is a bot.");
                return nullptr;
            }
            if (skill && !sAscendantMgr->GetSkill(skill))
            {
                handler->PSendSysMessage("Skill {} has no Ascendant track.", skill);
                return nullptr;
            }
            return target;
        }

        static bool HandleInfo(ChatHandler* handler)
        {
            Player* target = Target(handler);
            if (!target)
                return false;
            handler->PSendSysMessage("Ascendant Skills of {}:", target->GetName());
            Print(handler, target, *sAscendantMgr->Get(target));
            return true;
        }

        static bool HandleAddXp(ChatHandler* handler, uint16 skill, uint32 amount)
        {
            Player* target = Target(handler, skill);
            if (!target)
                return false;
            sAscendantMgr->SetXp(target, skill, sAscendantMgr->Get(target)->skills[skill].xp + amount);
            return HandleInfo(handler);
        }

        static bool HandleSetLevel(ChatHandler* handler, uint16 skill, uint32 level)
        {
            Player* target = Target(handler, skill);
            if (!target || !level || level > 100000)
                return false;
            sAscendantMgr->SetXp(target, skill, sAscendantMgr->XpForLevel(level));
            return HandleInfo(handler);
        }

        static bool HandleReset(ChatHandler* handler, uint16 skill)
        {
            Player* target = Target(handler, skill);
            if (!target)
                return false;
            sAscendantMgr->Reset(target, skill);
            return HandleInfo(handler);
        }

        static bool HandleReload(ChatHandler* handler)
        {
            sAscendantMgr->Reload();
            handler->SendSysMessage("Ascendant config, trees and milestones reloaded.");
            return true;
        }
    };
}

void AddSC_esteria_ascendant()
{
    new AscendantWorld();
    new AscendantPlayer();
    new AscendantCommands();
}
