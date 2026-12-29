#include "BattlemonFollower.h"
#include "BattlemonChat.h"
#include "BattlemonMgr.h"
#include "BattlemonRaid.h"
#include "BattlemonSidecarServer.h"
#include "BattlemonSpawns.h"
#include "BattlemonTrade.h"
#include "BattlemonTuning.h"

#include "Chat.h"
#include "ChatCommand.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Group.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "StringFormat.h"

#include <cstdlib>
#include "WorldSession.h"

using namespace Acore::ChatCommands;

namespace
{
    bool IsBattlemonAddon(uint32 lang, std::string const& msg)
    {
        return lang == LANG_ADDON && msg.size() >= 3 && msg.compare(0, 3, "BM\t") == 0;
    }
}

class BattlemonWorldScript : public WorldScript
{
public:
    BattlemonWorldScript() : WorldScript("BattlemonWorldScript", {
        WORLDHOOK_ON_BEFORE_CONFIG_LOAD,
        WORLDHOOK_ON_STARTUP,
        WORLDHOOK_ON_UPDATE
    }) { }

    void OnBeforeConfigLoad(bool /*reload*/) override
    {
        sBattlemonMgr->LoadConfig();
        sBattlemonFollower->LoadConfig();
        sBattlemonTrade->LoadConfig();
        sBattlemonRaids->LoadConfig();
    }

    void OnUpdate(uint32 diff) override
    {
        _expireMs += diff;
        if (_expireMs < 15000)
            return;
        _expireMs = 0;
        sBattlemonTrade->Expire();
        sBattlemonSpawns->Update(static_cast<uint32>(GameTime::GetGameTime().count()));
        sBattlemonRaids->Update(static_cast<uint32>(GameTime::GetGameTime().count()));
    }

    void OnStartup() override
    {
        // GM live overrides live in the world database, which is not up yet when the config first loads.
        BattlemonTuning::LoadFromDb();
        sBattlemonMgr->ApplyTuning();
        sBattlemonMgr->LoadCatalog();
        sBattlemonFollower->LoadTitles();
        sBattlemonMgr->LoadGarden();
    }

private:
    uint32 _expireMs = 0;
};

class BattlemonPlayerScript : public PlayerScript
{
public:
    BattlemonPlayerScript() : PlayerScript("BattlemonPlayerScript", {
        PLAYERHOOK_ON_LOGIN,
        PLAYERHOOK_ON_LOGOUT,
        PLAYERHOOK_ON_UPDATE,
        PLAYERHOOK_ON_BEFORE_TELEPORT,
        PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE,
        PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT,
        PLAYERHOOK_CAN_PLAYER_USE_GROUP_CHAT
    }) { }

    void OnPlayerLogin(Player* player) override
    {
        if (!sBattlemonMgr->ShouldHandle(player))
            return;

        sBattlemonFollower->OnLogin(player);
        sBattlemonMgr->CheckAchievements(player); // progress made before the achievements existed counts

        BattlemonAccount const acc = sBattlemonMgr->EnsureAccount(player);
        if (!sBattlemonMgr->Announce())
            return;

        uint32 leadId = sBattlemonMgr->PartyOwnedId(acc.guid, 1);
        BattlemonOwned lead = sBattlemonMgr->LoadOwnedById(leadId);
        BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(lead.formId);
        uint32 wait = sBattlemonMgr->SecondsUntilReady(acc);
        std::string ready = wait == 0 ? "Fight is ready" : Acore::StringFormat("Fight in {}s", wait);
        ChatHandler(player->GetSession()).SendSysMessage(Acore::StringFormat(
            BATTLEMON_CHAT_TAG "|cff00ff00Battlemon:|r {} Lv.{} — {}. Open the Battlemon addon (/bm).",
            form ? form->name : "???", lead.level ? lead.level : 1, ready));
    }

    void OnPlayerLogout(Player* player) override
    {
        if (player)
        {
            sBattlemonFollower->OnLogout(player);
            sBattlemonTrade->OnLogout(player);
            sBattlemonMgr->ClearEncounter(player->GetGUID());
            sBattlemonMgr->ForgetWalker(player->GetGUID());
        }
    }

    void OnPlayerUpdate(Player* player, uint32 diff) override
    {
        sBattlemonFollower->Tick(player, diff);
        sBattlemonMgr->WalkTick(player, diff);
    }

    // The follower belongs to the map the player is leaving; Tick summons a new one on arrival.
    bool OnPlayerBeforeTeleport(Player* player, uint32 /*mapid*/, float /*x*/, float /*y*/, float /*z*/,
        float /*orientation*/, uint32 /*options*/, Unit* /*target*/) override
    {
        sBattlemonFollower->Despawn(player);
        return true;
    }

    void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
    {
        if (!IsBattlemonAddon(lang, msg))
            return;
        sBattlemonMgr->HandleAddon(player, msg);
    }

    bool OnPlayerCanUseChat(Player* /*player*/, uint32 /*type*/, uint32 lang, std::string& msg, Player* /*receiver*/) override
    {
        return !IsBattlemonAddon(lang, msg);
    }

    bool OnPlayerCanUseChat(Player* /*player*/, uint32 /*type*/, uint32 lang, std::string& msg, Group* /*group*/) override
    {
        return !IsBattlemonAddon(lang, msg);
    }
};

class BattlemonCommandScript : public CommandScript
{
public:
    BattlemonCommandScript() : CommandScript("BattlemonCommandScript") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable battlemonTable =
        {
            { "status", HandleStatus, SEC_PLAYER, Console::No },
            { "reset",  HandleReset,  SEC_PLAYER, Console::No },
            { "wild",   HandleWild,   SEC_PLAYER, Console::No },
            { "link",   HandleLink,   SEC_PLAYER, Console::No },
            { "revoke", HandleRevoke, SEC_PLAYER, Console::No },
            { "follow", HandleFollow, SEC_PLAYER, Console::No },
            { "reload", HandleReload, SEC_ADMINISTRATOR, Console::Yes },
            { "outbreak", HandleOutbreak, SEC_GAMEMASTER, Console::No },
            { "raid", HandleRaid, SEC_GAMEMASTER, Console::No },
        };
        static ChatCommandTable root = { { "battlemon", battlemonTable } };
        return root;
    }

    static bool HandleStatus(ChatHandler* handler)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!player)
        {
            handler->SendSysMessage("This command must be used in-game.");
            return true;
        }
        if (!sBattlemonMgr->IsEnabled())
        {
            handler->SendSysMessage("Battlemon is disabled.");
            return true;
        }

        BattlemonAccount const acc = sBattlemonMgr->EnsureAccount(player);
        uint32 leadId = sBattlemonMgr->PartyOwnedId(acc.guid, 1);
        BattlemonOwned lead = sBattlemonMgr->LoadOwnedById(leadId);
        BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(lead.formId);
        uint32 wait = sBattlemonMgr->SecondsUntilReady(acc);
        handler->SendSysMessage(Acore::StringFormat(
            "Battlemon: lead {} Lv.{}  party {}/6  balls {}  points {}  fight {}",
            form ? form->name : "none", lead.level, sBattlemonMgr->PartyCount(acc.guid),
            sBattlemonMgr->BagCount(acc.guid, "POKEBALL"), acc.points,
            wait == 0 ? "READY" : Acore::StringFormat("in {}s", wait)));
        auto const [have, need] = sBattlemonMgr->DexProgress(acc.guid);
        BattlemonSpawns::Outbreak const outbreak = sBattlemonSpawns->CurrentOutbreak();
        handler->SendSysMessage(Acore::StringFormat("Pokedex: {} of {} species{}.  Outbreak: {}", have, need,
            sBattlemonMgr->HasShinyCharm(acc.guid) ? " (Shiny Charm)" : " (all of them earn the Shiny Charm)",
            outbreak.until ? outbreak.species + " in " + outbreak.zone : "none"));
        if (QueryResult eggs = CharacterDatabase.Query(
                "SELECT COUNT(*), MIN(steps_left) FROM battlemon_egg WHERE guid = {}", acc.guid))
            if (uint32 const n = eggs->Fetch()[0].Get<uint32>())
                handler->SendSysMessage(Acore::StringFormat("Eggs: {} (the closest needs {} more steps; walk, ride or fly).",
                                                            n, eggs->Fetch()[1].Get<uint32>()));
        return true;
    }

    // .battlemon outbreak                   what is running
    // .battlemon outbreak <species name>    start one of that species in your zone
    // .battlemon outbreak stop              end it
    static bool HandleOutbreak(ChatHandler* handler, Optional<Tail> arg)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        std::string const what = arg ? std::string(*arg) : "";
        if (what.empty())
        {
            BattlemonSpawns::Outbreak const o = sBattlemonSpawns->CurrentOutbreak();
            uint32 const now = static_cast<uint32>(GameTime::GetGameTime().count());
            handler->SendSysMessage(o.until
                ? Acore::StringFormat("Outbreak: {} in {}, {} min left.", o.species, o.zone, (o.until - now + 59) / 60)
                : std::string("No outbreak running. Usage: .battlemon outbreak <species> | stop"));
            return true;
        }
        if (what == "stop")
        {
            sBattlemonSpawns->StopOutbreak();
            handler->SendSysMessage("Outbreak stopped.");
            return true;
        }
        std::string error;
        if (!player || !sBattlemonSpawns->StartOutbreak(player->GetZoneId(), what, error))
            handler->SendSysMessage(error.empty() ? std::string("Use it in game, in a zone.") : error);
        return true;
    }

    // .battlemon raid                 what is up
    // .battlemon raid start [name]    a raid legendary (random if no name) on the wild spot nearest you
    // .battlemon raid stop            end it
    static bool HandleRaid(ChatHandler* handler, Optional<Tail> arg)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        std::string what = arg ? std::string(*arg) : "";
        if (what.empty())
        {
            BattlemonRaids::Boss const b = sBattlemonRaids->Current();
            uint32 const now = static_cast<uint32>(GameTime::GetGameTime().count());
            handler->SendSysMessage(b.id
                ? Acore::StringFormat("Raid: {}{} Lv.{} in {} (spawn {}), {} min left.", b.shiny ? "shiny " : "",
                                      b.name, b.level, b.zone, b.spawnId, b.until > now ? (b.until - now + 59) / 60 : 0)
                : std::string("No raid up. Usage: .battlemon raid start [legendary] | stop"));
            return true;
        }
        if (what == "stop")
        {
            sBattlemonRaids->Stop("has been sent away by a Game Master.");
            handler->SendSysMessage("Raid stopped.");
            return true;
        }
        if (what.rfind("start", 0) != 0)
        {
            handler->SendSysMessage("Usage: .battlemon raid start [legendary] | stop");
            return true;
        }
        what = what.size() > 6 ? what.substr(6) : "";
        std::string error;
        if (!player || !sBattlemonRaids->Start(what, player->GetZoneId(), player->GetMapId(), player->GetPositionX(),
                                               player->GetPositionY(), player->GetPositionZ(), error))
            handler->SendSysMessage(error.empty() ? std::string("Use it in game, in a zone.") : error);
        return true;
    }

    static bool HandleReset(ChatHandler* handler)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!player)
        {
            handler->SendSysMessage("This command must be used in-game.");
            return true;
        }
        if (!sBattlemonMgr->IsEnabled())
        {
            handler->SendSysMessage("Battlemon is disabled.");
            return true;
        }

        sBattlemonMgr->ResetPlayer(player);
        handler->SendSysMessage("Battlemon reset to the level 1 starter.");
        return true;
    }

    static bool HandleWild(ChatHandler* handler)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!player)
        {
            handler->SendSysMessage("This command must be used in-game.");
            return true;
        }
        if (!sBattlemonMgr->ShouldHandle(player))
        {
            handler->SendSysMessage("Battlemon is disabled.");
            return true;
        }

        sBattlemonMgr->StartWild(player);
        return true;
    }

    static bool HandleLink(ChatHandler* handler)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!player)
        {
            handler->SendSysMessage("This command must be used in-game.");
            return true;
        }
        if (!sBattlemonSidecar->IsEnabled())
        {
            handler->SendSysMessage("Battlemon sidecar is disabled on this realm.");
            return true;
        }
        std::string code = sBattlemonSidecar->CreatePairCode(player->GetGUID().GetCounter());
        if (code.empty())
        {
            handler->SendSysMessage("Could not create a pair code.");
            return true;
        }
        handler->SendSysMessage(Acore::StringFormat(
            "|cff00ff00Battlemon:|r Pocketmon pair code |cffFFFF00{}|r (valid five minutes).",
            code));
        return true;
    }

    static bool HandleRevoke(ChatHandler* handler)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!player)
        {
            handler->SendSysMessage("This command must be used in-game.");
            return true;
        }
        sBattlemonSidecar->RevokeTokensForGuid(player->GetGUID().GetCounter());
        sBattlemonSidecar->RevokeLease(player->GetGUID().GetCounter());
        handler->SendSysMessage("Battlemon Pocketmon tokens revoked for this character.");
        return true;
    }

    // .battlemon follow            the lead Pokemon walks behind you
    // .battlemon follow <1-6>      that party slot instead
    // .battlemon follow off        stop
    static bool HandleFollow(ChatHandler* handler, Optional<std::string> arg)
    {
        Player* player = handler->GetSession() ? handler->GetSession()->GetPlayer() : nullptr;
        if (!player || !sBattlemonMgr->IsEnabled() || !sBattlemonMgr->ShouldHandle(player))
        {
            handler->SendSysMessage("Battlemon is not available.");
            return true;
        }
        std::string const what = arg ? *arg : "1";
        if (what == "off")
        {
            sBattlemonFollower->Choose(player, 0);
            handler->SendSysMessage("Your Pokemon stops following you.");
            return true;
        }
        uint32 const slot = static_cast<uint32>(std::strtoul(what.c_str(), nullptr, 10));
        if (slot < 1 || slot > 6)
        {
            handler->SendSysMessage("Usage: .battlemon follow [1-6 | off]");
            return true;
        }
        uint32 const ownedId = sBattlemonMgr->PartyOwnedId(player->GetGUID().GetCounter(), static_cast<uint8>(slot));
        if (!ownedId)
        {
            handler->SendSysMessage("There is no Pokemon in that party slot.");
            return true;
        }
        if (sBattlemonFollower->Choose(player, ownedId))
            handler->SendSysMessage("Your Pokemon follows you. It hides while you ride, fly or battle.");
        return true;
    }

    static bool HandleReload(ChatHandler* handler)
    {
        sBattlemonMgr->LoadConfig();
        sBattlemonMgr->LoadCatalog();
        handler->SendSysMessage("Battlemon config and world catalog reloaded.");
        return true;
    }
};

void AddSC_battlemon()
{
    new BattlemonWorldScript();
    new BattlemonPlayerScript();
    new BattlemonCommandScript();
}
