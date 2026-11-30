#include "BattlemonBattle.h"
#include "BattlemonDoublesRules.h"
#include "BattlemonHeldItems.h"
#include "BattlemonMgr.h"

#include "Random.h"

#include <algorithm>

// The engine side of double battles. A duel (BattlemonBattles.cpp) fills BattlemonEncounter::actives with the four
// battlers on the field (slot = side * 2 + position) and calls in here to aim and run each move. A single-target move is
// run once; a spread move runs once per battler it hits, at 3/4 damage when it hits more than one.

namespace Rules = BattlemonDoublesRules;

int BmSlotOf(BattlemonEncounter const& enc, BattlemonBattler const& b)
{
    for (int i = 0; i < 4; ++i)
        if (enc.actives[i] == &b)
            return i;
    return b.side * 2;
}

BattlemonBattler* BmAlly(BattlemonEncounter const& enc, BattlemonBattler const& b)
{
    for (int i = 0; i < 4; ++i)
        if (enc.actives[i] == &b)
            return enc.actives[Rules::AllyOf(i)];
    return nullptr;
}

unsigned BmAliveMask(BattlemonEncounter const& enc)
{
    unsigned mask = 0;
    for (int i = 0; i < 4; ++i)
        if (enc.actives[i] && !enc.actives[i]->fainted && enc.actives[i]->hp > 0)
            mask |= 1u << i;
    return mask;
}

// Order of a move or switch: switches first, then priority, then speed (reversed in Trick Room), then luck.
Rules::OrderKey BmDoublesKey(BmCtx& ctx, int slot, BattlemonSlot const* move)
{
    BattlemonBattler const& b = *ctx.enc->actives[slot];
    Rules::OrderKey key;
    key.bracket = move ? 0 : 1;
    key.priority = move && move->def ? BmMovePriority(b, *move->def, *ctx.enc) : 0;
    key.speed = BmOrderSpeed(b, *ctx.enc);
    key.tie = urand(0, 1u << 20);
    return key;
}

namespace
{
int Redirect(BmCtx& ctx, int user, BattlemonMoveDef const& move, int chosen)
{
    BattlemonEncounter const& enc = *ctx.enc;
    if (chosen < 0 || Rules::SideOf(chosen) == Rules::SideOf(user))
        return chosen;
    if (move.functionCode == "CannotBeRedirected" || (enc.actives[user] && (BmHasAbility(*enc.actives[user], "STALWART")
                                                                            || BmHasAbility(*enc.actives[user], "PROPELLERTAIL"))))
        return chosen;
    int const foeSide = Rules::SideOf(chosen);
    // Follow Me, Rage Powder and Spotlight draw single-target attacks.
    if (move.category != "Status" && enc.follow[foeSide] >= 0)
    {
        int const slot = foeSide * 2 + enc.follow[foeSide];
        if (enc.actives[slot] && !enc.actives[slot]->fainted && enc.actives[slot]->hp > 0)
            return slot;
    }
    // Lightning Rod and Storm Drain pull in Electric and Water moves.
    char const* const rod = move.type == "ELECTRIC" ? "LIGHTNINGROD" : move.type == "WATER" ? "STORMDRAIN" : nullptr;
    if (rod)
        for (int slot = 0; slot < 4; ++slot)
            if (slot != user && enc.actives[slot] && !enc.actives[slot]->fainted && enc.actives[slot]->hp > 0
                && BmHasAbility(*enc.actives[slot], rod))
                return slot;
    return chosen;
}
} // namespace

// Runs one move for the battler in `actorSlot`; `chosen` is the slot the player aimed at (-1 for none).
void BmDoublesRunMove(BmCtx& ctx, int actorSlot, BattlemonSlot* move, int chosen)
{
    BattlemonEncounter& enc = *ctx.enc;
    BattlemonBattler* user = enc.actives[actorSlot];
    if (!user || user->fainted || user->hp <= 0)
        return;
    bool const isPlayer = actorSlot < 2;
    BattlemonBattler* anyFoe = enc.actives[Rules::FoeSlot(actorSlot, 0)] ? enc.actives[Rules::FoeSlot(actorSlot, 0)]
                                                                         : enc.actives[Rules::FoeSlot(actorSlot, 1)];
    if (!anyFoe)
        anyFoe = user;

    BattlemonSlot scratch;
    BmActionPlan plan = BmBeginAction(ctx, *user, *anyFoe, move, scratch);
    if (!plan.ok)
        return;
    BattlemonMoveDef const& def = *plan.slot->def;
    if (user->charging || plan.continuing)
        chosen = user->targetSlot; // the second turn goes where the first was aimed
    user->targetSlot = static_cast<int8>(chosen);
    if (plan.spendPp)
    {
        if (plan.slot->pp > 0)
            --plan.slot->pp;
        BmLeppaCheck(ctx, *user, *plan.slot);
        if (BattlemonHeldItems::IsChoice(user->heldItem) && user->choiceMove.empty())
            user->choiceMove = def.internalName;
    }

    Rules::Aim const aim = Rules::AimOf(def.target);
    chosen = Redirect(ctx, actorSlot, def, chosen);
    bool const spread = aim == Rules::Aim::AllFoes || aim == Rules::Aim::AllOthers;
    // Raids: a spread move from the boss is one action that reaches every raider, two at a time in the foe slots
    // (ctx.bindWave re-binds them), so it is announced and rolled once.
    int const waves = spread && ctx.bindWave && ctx.waveCount > 1 ? ctx.waveCount : 1;
    bool const target_codes = def.functionCode.find("RaiseTarget") != std::string::npos
        || def.functionCode.find("LowerTarget") != std::string::npos;
    int hit = 0;
    int reached = 0;
    for (int wave = 0; wave < waves && !user->fainted; ++wave)
    {
        if (waves > 1)
            ctx.bindWave(wave);
        Rules::Pick const pick = Rules::Targets(aim, actorSlot, chosen, BmAliveMask(enc),
            [](int n) { return static_cast<int>(urand(0, static_cast<uint32>(n - 1))); });
        reached += pick.count;
        bool const several = waves > 1 || pick.count > 1;
        float const spreadMul = spread ? Rules::SpreadMul(several ? std::max(2, pick.count) : pick.count) : 1.f;
        for (int i = 0; i < pick.count && !user->fainted; ++i)
        {
            int const slot = pick.slots[i];
            BattlemonBattler& target = *enc.actives[slot];
            bool const foeTarget = Rules::SideOf(slot) != Rules::SideOf(actorSlot);
            if (foeTarget && spread && several && enc.wideGuard[Rules::SideOf(slot)])
            {
                BmMsg(ctx, target.name + " is protected by Wide Guard!");
                continue;
            }
            if (foeTarget && BmMovePriority(*user, def, enc) > 0 && enc.quickGuard[Rules::SideOf(slot)])
            {
                BmMsg(ctx, target.name + " is protected by Quick Guard!");
                continue;
            }
            if (def.functionCode == "HealAllyOrDamageFoe" && !foeTarget)
            {
                BmMsg(ctx, user->name + " used " + def.name + "!");
                if (target.hp < target.maxHp)
                {
                    target.hp = std::min(target.maxHp, target.hp + std::max(1, target.maxHp / 2));
                    BmMsg(ctx, target.name + " restored HP!");
                }
                ++hit;
                continue;
            }
            ctx.spreadMul = spreadMul;
            ctx.quietUse = hit > 0;
            ctx.animActor = actorSlot;
            ctx.animTarget = slot;
            // A move on the user (or the field) keeps its target a foe, as in a single battle, unless it works on a
            // chosen ally; the user-side effects of a move for the user and ally are applied to the ally below.
            BattlemonBattler* effectTarget = &target;
            if ((aim == Rules::Aim::Self || aim == Rules::Aim::Field) && anyFoe != user)
                effectTarget = enc.actives[Rules::FoeSlot(actorSlot, 0)]
                    && !enc.actives[Rules::FoeSlot(actorSlot, 0)]->fainted ? enc.actives[Rules::FoeSlot(actorSlot, 0)]
                    : anyFoe;
            if (aim == Rules::Aim::UserAndAlly && !target_codes && slot == actorSlot)
                effectTarget = anyFoe;
            if (aim == Rules::Aim::UserAndAlly && slot != actorSlot)
            {
                // The ally gets the same effect: a move that raises "the target" is aimed at it, anything else is done
                // as the ally.
                ctx.quietUse = true;
                if (target_codes)
                    BmApplyFunctionCode(ctx, *user, target, def, 0, false, false);
                else
                    BmApplyFunctionCode(ctx, target, *anyFoe, def, 0, false, false);
                ++hit;
                continue;
            }
            if (aim == Rules::Aim::AllAllies)
            {
                BmMsg(ctx, user->name + " used " + def.name + "!");
                BmApplyFunctionCode(ctx, target, *anyFoe, def, 0, false, false);
                ++hit;
                continue;
            }
            BmExecuteMove(ctx, *user, *effectTarget, *plan.slot, isPlayer);
            ++hit;
        }
    }
    if (reached == 0)
    {
        BmMsg(ctx, user->name + " used " + def.name + "!");
        BmMsg(ctx, "But there was no target...");
    }
    ctx.spreadMul = 1.f;
    ctx.quietUse = false;
    ctx.animActor = ctx.animTarget = -1;
    BmAfterAction(ctx, *user, def);
}

// Switch-in effects with two foes on the field: Intimidate hits both of them.
void BmOnSwitchInDoubles(BmCtx& ctx, BattlemonBattler& incoming)
{
    incoming.fought = true;
    BattlemonEncounter& enc = *ctx.enc;
    int const slot = BmSlotOf(enc, incoming);
    BattlemonBattler* foes[2] = { enc.actives[Rules::FoeSlot(slot, 0)], enc.actives[Rules::FoeSlot(slot, 1)] };
    BattlemonBattler* first = foes[0] && !foes[0]->fainted ? foes[0] : foes[1];
    if (!first)
        return;
    BmOnSwitchIn(ctx, incoming, *first);
    BattlemonBattler* second = first == foes[0] ? foes[1] : nullptr;
    if (second && !second->fainted && BmHasAbility(incoming, "INTIMIDATE") && !incoming.fainted)
        BmChangeStage(ctx, *second, &incoming, BmStat::Atk, -1, false);
}

void BmDoublesEndOfRound(BmCtx& ctx)
{
    BattlemonEncounter& enc = *ctx.enc;
    BattlemonBattler* present[4];
    int n = 0;
    for (BattlemonBattler* b : enc.actives)
        if (b)
            present[n++] = b;
    if (n < 2)
        return;
    BmEndOfRoundMulti(ctx, present, n);
}
