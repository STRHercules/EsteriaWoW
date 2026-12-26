#include "MountBondMgr.h"

#include "AllSpellScript.h"
#include "Chat.h"
#include "CommandScript.h"
#include "PerkFx.h"
#include "Player.h"
#include "PlayerScript.h"
#include "Spell.h"
#include "SpellInfo.h"
#include "UnitScript.h"
#include "WorldScript.h"

using namespace Acore::ChatCommands;

namespace
{
    constexpr uint32 SPELL_DAZED = 1604;

    float MountCast(Player const* player, SpellInfo const* spell)
    {
        return sMountBonds->CastReduction(player, spell);
    }

    class MountBondWorld final : public WorldScript
    {
    public:
        MountBondWorld() : WorldScript("EsteriaMountBondWorld", {
            WORLDHOOK_ON_AFTER_CONFIG_LOAD,
            WORLDHOOK_ON_STARTUP
        }) { }

        void OnAfterConfigLoad(bool /*reload*/) override { sMountBonds->LoadConfig(); }

        void OnStartup() override
        {
            sMountBonds->LoadWorld();
            EsteriaPerkFx::MountCastProbe = MountCast;
        }
    };

    class MountBondPlayer final : public PlayerScript
    {
    public:
        MountBondPlayer() : PlayerScript("EsteriaMountBondPlayer", {
            PLAYERHOOK_ON_LOGIN,
            PLAYERHOOK_ON_LOGOUT,
            PLAYERHOOK_ON_SAVE,
            PLAYERHOOK_ON_UPDATE,
            PLAYERHOOK_ON_SPELL_CAST,
            PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE
        }) { }

        void OnPlayerLogin(Player* player) override { sMountBonds->OnLogin(player); }
        void OnPlayerLogout(Player* player) override { sMountBonds->Save(player); }
        void OnPlayerSave(Player* player) override { sMountBonds->Save(player); }
        void OnPlayerUpdate(Player* player, uint32 diff) override { sMountBonds->Update(player, diff); }

        void OnPlayerSpellCast(Player* player, Spell* spell, bool /*skipCheck*/) override
        {
            sMountBonds->OnCast(player, spell);
        }

        // The page's requests: an addon whisper to oneself, "EMBC\t<body>".
        void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
        {
            static constexpr std::string_view prefix = "EMBC\t";
            if (player && lang == LANG_ADDON && msg.size() > prefix.size() && msg.starts_with(prefix))
                sMountBonds->HandleClient(player, msg.substr(prefix.size()));
        }
    };

    class MountBondUnit final : public UnitScript
    {
    public:
        MountBondUnit() : UnitScript("EsteriaMountBondUnit", true, { UNITHOOK_MODIFY_RUN_SPEED_RATE }) { }

        void ModifyRunSpeedRate(Unit const* unit, float& speed) override
        {
            Player const* player = unit->ToPlayer();
            if (player && player->IsMounted())
                speed *= 1.0f + sMountBonds->StartBonus(player) / 100.0f;
        }
    };

    class MountBondSpell final : public AllSpellScript
    {
    public:
        MountBondSpell() : AllSpellScript("EsteriaMountBondSpell", { ALLSPELLHOOK_ON_SPELL_CHECK_CAST }) { }

        // strict: the check that starts the cast, so that a daze is rolled once
        void OnSpellCheckCast(Spell* spell, bool strict, SpellCastResult& result) override
        {
            if (!strict || spell->GetSpellInfo()->Id != SPELL_DAZED || result != SPELL_CAST_OK)
                return;
            Unit* target = spell->m_targets.GetUnitTarget();
            Player* player = target ? target->ToPlayer() : nullptr;
            if (player && sMountBonds->ShrugsOffDaze(player))
                result = SPELL_FAILED_IMMUNE;
        }
    };

    class MountBondCommands final : public CommandScript
    {
    public:
        MountBondCommands() : CommandScript("esteria_mountbond_commandscript") { }

        ChatCommandTable GetCommands() const override
        {
            static ChatCommandTable table =
            {
                { "info",  HandleInfo,  SEC_GAMEMASTER, Console::No },
                { "addxp", HandleAddXp, SEC_GAMEMASTER, Console::No },
            };
            static ChatCommandTable root =
            {
                { "mountbond", table },
            };
            return root;
        }

        // The selected player's rider data, while on a mount that bonds
        static MountBonds::Rider* Target(ChatHandler* handler, Player*& target)
        {
            target = handler->getSelectedPlayerOrSelf();
            MountBonds::Rider* rider = sMountBonds->Get(target);
            if (rider && rider->account && rider->mount)
                return rider;
            handler->SendSysMessage("The target is not riding a mount that bonds.");
            return nullptr;
        }

        static bool HandleInfo(ChatHandler* handler)
        {
            Player* target = nullptr;
            MountBonds::Rider* rider = Target(handler, target);
            if (!rider)
                return false;
            MountBonds::Bond const& bond = rider->account->bonds[rider->mount];
            handler->PSendSysMessage("{} rides mount {}: bond level {}, {} XP, {} places, riding rank {}.",
                target->GetName(), rider->mount, sMountBonds->LevelOf(bond), bond.xp, bond.places.size(),
                MountBonds::RIDING_RANKS[std::min<std::size_t>(rider->rank, MountBonds::RIDING_RANKS.size() - 1)].name);
            return true;
        }

        static bool HandleAddXp(ChatHandler* handler, uint32 amount)
        {
            Player* target = nullptr;
            MountBonds::Rider* rider = Target(handler, target);
            if (!rider)
                return false;
            sMountBonds->GiveXp(target, *rider, rider->mount, amount);
            return HandleInfo(handler);
        }
    };
}

void AddSC_esteria_mount_bonds()
{
    new MountBondWorld();
    new MountBondPlayer();
    new MountBondUnit();
    new MountBondSpell();
    new MountBondCommands();
}
