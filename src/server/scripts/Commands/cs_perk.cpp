/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

// Paths of Fate commands. For players: .perk workshop summons the Mobile Workshop perk's camp (the Codex button sends it).
// For debugging: .perk info shows a character's points and ranks, .perk reset refunds them all.

#include "Chat.h"
#include "CommandScript.h"
#include "GameObject.h"
#include "GameTime.h"
#include "Map.h"
#include "PerkRules.h"
#include "Player.h"
#include "RBAC.h"
#include "TemporarySummon.h"
#include <unordered_map>

using namespace Acore::ChatCommands;

namespace
{
    constexpr uint8 AUDIT_GM_RESET = 4;
    constexpr uint8 AUDIT_GM_TRAIT_RESET = 3; // esteria_trait_audit.action

    constexpr uint8 PERK_MOBILE_WORKSHOP = 39;
    constexpr uint32 WORKSHOP_OBJECTS[] = { 1744, 1743, 1798 }; // anvil, forge, campfire
    constexpr uint32 WORKSHOP_MERCHANT = 24780;                 // Field Repair Bot 110G
    constexpr Seconds WORKSHOP_STAYS = 5min, WORKSHOP_COOLDOWN = 1h;
    // shortcut: in memory, so a restart clears the hour; move it into the characters db if that is abused.
    std::unordered_map<ObjectGuid, Seconds> workshopReady;
}

class perk_commandscript : public CommandScript
{
public:
    perk_commandscript() : CommandScript("perk_commandscript") { }

    ChatCommandTable GetCommands() const override
    {
        static ChatCommandTable perkCommandTable =
        {
            { "info",  HandlePerkInfoCommand,  rbac::RBAC_PERM_COMMAND_DEBUG, Console::No },
            { "reset", HandlePerkResetCommand, rbac::RBAC_PERM_COMMAND_DEBUG, Console::No },
            { "traits", HandlePerkTraitsCommand, rbac::RBAC_PERM_COMMAND_DEBUG, Console::No },
            { "workshop", HandlePerkWorkshopCommand, SEC_PLAYER, Console::No }
        };

        static ChatCommandTable commandTable =
        {
            { "perk", perkCommandTable }
        };
        return commandTable;
    }

    static Player* Target(ChatHandler* handler, Optional<PlayerIdentifier> target)
    {
        if (!target)
            target = PlayerIdentifier::FromTargetOrSelf(handler);
        return target && target->IsConnected() ? target->GetConnectedPlayer() : nullptr;
    }

    static bool HandlePerkInfoCommand(ChatHandler* handler, Optional<PlayerIdentifier> target)
    {
        Player* player = Target(handler, target);
        if (!player)
        {
            handler->SendErrorMessage("No online character selected.");
            return false;
        }

        EsteriaPerks::Ranks const& ranks = player->GetEsteriaPerkRanks();
        handler->PSendSysMessage("{}: level {}, {} of {} perk points spent, trait {}, {} respecs.", player->GetName(),
            player->GetLevel(), EsteriaPerks::Spent(ranks), EsteriaPerks::Earned(player->GetLevel()),
            player->GetEsteriaTrait(), player->GetEsteriaPerkRespecs());
        for (size_t i = 0; i < EsteriaPerks::CardCount; ++i)
            if (ranks[i])
                handler->PSendSysMessage("  perk {} (path {}, tier {}): rank {} of {}", EsteriaPerks::Cards[i].id,
                    EsteriaPerks::Cards[i].path, EsteriaPerks::Cards[i].tier, ranks[i], EsteriaPerks::Cards[i].maxRank);
        return true;
    }

    // .perk traits [player] [reset]: shows the starting-trait build and whether it is still allowed; `reset` clears
    // it (audited, free, and without touching perk ranks).
    static bool HandlePerkTraitsCommand(ChatHandler* handler, Optional<PlayerIdentifier> target, Optional<std::string> action)
    {
        Player* player = Target(handler, target);
        if (!player)
        {
            handler->SendErrorMessage("No online character selected.");
            return false;
        }

        if (action && *action == "reset")
        {
            player->SetEsteriaTraits({}, AUDIT_GM_TRAIT_RESET, false, 0);
            player->SendEsteriaTraitSnapshot();
            handler->PSendSysMessage("{}: starting traits cleared.", player->GetName());
            return true;
        }

        EsteriaTraits::Selection const& build = player->GetEsteriaTraits();
        EsteriaTraits::Budget const budget = EsteriaTraits::BudgetOf(build);
        handler->PSendSysMessage("{}: {} traits, {} points left (4 +{} flaws -{} merits), {} rechooses, validation result {}.",
            player->GetName(), build.count, budget.remaining(), budget.fromFlaws, budget.spent,
            player->GetEsteriaTraitRespecs(), uint32(EsteriaTraits::Validate(build)));
        for (uint8 i = 0; i < build.count; ++i)
            handler->PSendSysMessage("  trait {}", build.ids[i]);
        return true;
    }

    static bool HandlePerkWorkshopCommand(ChatHandler* handler)
    {
        Player* player = handler->GetPlayer();
        if (!player->GetEsteriaPerkRank(PERK_MOBILE_WORKSHOP))
        {
            handler->SendErrorMessage("You have not learned the Mobile Workshop perk.");
            return false;
        }
        Seconds const now = GameTime::GetGameTime();
        Seconds& ready = workshopReady[player->GetGUID()];
        if (now < ready)
        {
            handler->SendErrorMessage("Your workshop is ready again in {} min.", (ready - now).count() / MINUTE + 1);
            return false;
        }
        if (!player->IsAlive() || player->IsInCombat() || player->IsInFlight() || player->IsFlying() || player->IsInWater()
            || player->GetTransport() || player->GetVehicle() || player->GetMap()->IsBattlegroundOrArena())
        {
            handler->SendErrorMessage("You cannot set up a workshop here. Stand on solid ground, out of combat.");
            return false;
        }

        // A half circle in front of the player: anvil, forge, merchant, fire. All of it faces the player.
        auto place = [player](float angle)
        {
            Position pos;
            float const absolute = player->GetOrientation() + angle;
            player->GetNearPoint(player, pos.m_positionX, pos.m_positionY, pos.m_positionZ, 0.0f, 4.0f, absolute);
            pos.SetOrientation(Position::NormalizeOrientation(absolute + float(M_PI)));
            return pos;
        };
        float angle = 1.2f;
        for (uint32 entry : WORKSHOP_OBJECTS)
        {
            Position const pos = place(angle);
            player->SummonGameObject(entry, pos.GetPositionX(), pos.GetPositionY(), pos.GetPositionZ(), pos.GetOrientation(),
                0.0f, 0.0f, 0.0f, 0.0f, uint32(WORKSHOP_STAYS.count()));
            angle -= 0.8f;
        }
        player->SummonCreature(WORKSHOP_MERCHANT, place(angle), TEMPSUMMON_TIMED_DESPAWN,
            uint32(Milliseconds(WORKSHOP_STAYS).count()));
        ready = now + WORKSHOP_COOLDOWN;
        handler->SendSysMessage("Your workshop is set up for 5 minutes.");
        return true;
    }

    static bool HandlePerkResetCommand(ChatHandler* handler, Optional<PlayerIdentifier> target)
    {
        Player* player = Target(handler, target);
        if (!player)
        {
            handler->SendErrorMessage("No online character selected.");
            return false;
        }

        uint8 const refunded = EsteriaPerks::Spent(player->GetEsteriaPerkRanks());
        player->ResetEsteriaPerks(AUDIT_GM_RESET, false, 0);
        player->SendEsteriaPerkSnapshot();
        handler->PSendSysMessage("{}: {} perk points refunded.", player->GetName(), refunded);
        return true;
    }
};

void AddSC_perk_commandscript()
{
    new perk_commandscript();
}
