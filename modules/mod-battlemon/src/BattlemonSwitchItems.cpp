// Trapping, forced switches, Baton Pass and item moves, shared by the wild, singles and doubles engines.
//
// Each engine owns its switching (party slots, duel teams, doubles positions), so the moves here only record what
// should happen and the engine carries it out after the move:
//   ctx.uturnBy + batonPass/teleport   the user leaves (U-turn, Baton Pass, Teleport, Parting Shot)
//   ctx.dragged                        the target is forced out for a random team member (Roar, Dragon Tail)
// Item moves change heldItem directly and mark the battler, so the item it came in with is restored after the battle
// (BattlemonMgr::PersistBattler); duels never save items at all.

#include "BattlemonBattle.h"
#include "BattlemonMgr.h"

#include <algorithm>
#include <unordered_map>

namespace
{
bool Grounded(BattlemonBattler const& b)
{
    if (b.smackedDown || b.heldItem == "IRONBALL")
        return true;
    return !BmHasType(b, "FLYING") && !BmHasAbility(b, "LEVITATE") && !b.magnetRise && b.heldItem != "AIRBALLOON";
}

bool IsBerry(std::string const& item)
{
    return item.size() > 5 && item.compare(item.size() - 5, 5, "BERRY") == 0;
}

// A target whose item cannot be taken, knocked off or swapped.
bool HoldsOn(BmCtx& ctx, BattlemonBattler const& target)
{
    if (BmHasAbility(target, "STICKYHOLD"))
    {
        BmMsg(ctx, target.name + "'s Sticky Hold kept its item in place!");
        return true;
    }
    return false;
}

std::string ItemName(BmCtx& ctx, std::string const& internal)
{
    BattlemonItemDef const* def = ctx.mgr ? ctx.mgr->GetItem(internal) : nullptr;
    return def ? def->name : internal;
}

void Take(BattlemonBattler& from)
{
    from.heldItem.clear();
    from.itemMoved = true;
}

void Give(BattlemonBattler& to, std::string const& item)
{
    to.heldItem = item;
    to.itemMoved = true;
}
} // namespace

int32 BmTrapKey(BattlemonBattler const& b)
{
    return static_cast<int32>(b.side) * 8 + static_cast<int32>(b.partySlot);
}

bool BmCanSwitch(BattlemonBattler const& self, std::vector<BattlemonBattler const*> const& foes, std::string* why)
{
    if (self.heldItem == "SHEDSHELL" || BmHasType(self, "GHOST"))
        return true;
    bool trapped = self.noEscape > 0 || self.bindTurns > 0;
    for (BattlemonBattler const* foe : foes)
    {
        if (trapped)
            break;
        if (!foe || foe->fainted || foe->hp <= 0)
            continue;
        trapped = (self.trappedBy >= 0 && self.trappedBy == BmTrapKey(*foe))
            || (BmHasAbility(*foe, "SHADOWTAG") && !BmHasAbility(self, "SHADOWTAG"))
            || (BmHasAbility(*foe, "ARENATRAP") && Grounded(self))
            || (BmHasAbility(*foe, "MAGNETPULL") && BmHasType(self, "STEEL"));
    }
    if (trapped && why)
        *why = self.name + " can't escape!";
    return !trapped;
}

BmBatonState BmCaptureBaton(BattlemonBattler const& from)
{
    BmBatonState s;
    s.set = true;
    std::copy(std::begin(from.stages), std::end(from.stages), std::begin(s.stages));
    s.substitute = from.substitute;
    s.focusEnergy = from.focusEnergy;
    s.confuseTurns = from.confuseTurns;
    s.leechSeed = from.leechSeed;
    s.ingrain = from.ingrain;
    s.aquaRing = from.aquaRing;
    s.magnetRise = from.magnetRise;
    s.perish = from.perish;
    s.lockOn = from.lockOn;
    s.trappedBy = from.trappedBy;
    return s;
}

void BmApplyBaton(BmCtx& ctx, BmBatonState& state, BattlemonBattler& to)
{
    if (!state.set)
        return;
    std::copy(std::begin(state.stages), std::end(state.stages), std::begin(to.stages));
    to.substitute = state.substitute;
    to.focusEnergy = state.focusEnergy;
    to.confuseTurns = state.confuseTurns;
    to.leechSeed = state.leechSeed;
    to.ingrain = state.ingrain;
    to.aquaRing = state.aquaRing;
    to.magnetRise = state.magnetRise;
    to.perish = state.perish;
    to.lockOn = state.lockOn;
    to.trappedBy = state.trappedBy;
    state = BmBatonState();
    BmMsg(ctx, to.name + " took over the baton!");
}

void BmLeppaCheck(BmCtx& ctx, BattlemonBattler& user, BattlemonSlot& slot)
{
    if (slot.pp > 0 || !slot.def || user.heldItem != "LEPPABERRY" || BmHasAbility(user, "KLUTZ"))
        return;
    BmNoteConsumed(user, user.heldItem);
    user.heldItem.clear();
    slot.pp = std::min(slot.maxPp, 10);
    BmMsg(ctx, user.name + " ate its Leppa Berry and restored " + slot.def->name + "'s PP!");
}

int32 BmFlingPower(std::string const& item)
{
    if (item.empty())
        return 0;
    static std::unordered_map<std::string, int32> const power = {
        {"IRONBALL", 130}, {"HARDSTONE", 100}, {"RAREBONE", 100}, {"DEEPSEATOOTH", 90}, {"GRIPCLAW", 90},
        {"THICKCLUB", 90}, {"POISONBARB", 70}, {"DRAGONFANG", 70}, {"POWERBRACER", 70}, {"POWERBELT", 70},
        {"POWERLENS", 70}, {"POWERBAND", 70}, {"POWERANKLET", 70}, {"POWERWEIGHT", 70}, {"QUICKCLAW", 80},
        {"STICKYBARB", 80}, {"SHARPBEAK", 50}, {"LIFEORB", 30}, {"FLAMEORB", 30}, {"TOXICORB", 30}, {"LIGHTBALL", 30},
        {"KINGSROCK", 30}, {"RAZORFANG", 30}, {"METALCOAT", 30}, {"MAGNET", 30}, {"BLACKBELT", 30},
        {"LEFTOVERS", 10}, {"CHOICEBAND", 10}, {"CHOICESCARF", 10}, {"CHOICESPECS", 10}, {"FOCUSSASH", 10},
        {"SILKSCARF", 10}, {"EXPERTBELT", 10}};
    if (auto it = power.find(item); it != power.end())
        return it->second;
    return IsBerry(item) ? 10 : 30;
}

bool BmApplySwitchItemMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                           int32 damage, bool targetFainted)
{
    std::string const& c = move.functionCode;
    bool const targetUp = !targetFainted && target.hp > 0 && !target.fainted;
    bool const status = move.power <= 0 || move.category == "Status";

    // ---- Trapping
    if (c == "TrapTargetInBattle" || c == "TrapTargetInBattleMainEffect"
        || c == "TrapTargetInBattleLowerTargetDefSpDef1EachTurn")
    {
        if (!targetUp)
            return true;
        if (BmHasType(target, "GHOST") || target.trappedBy >= 0)
        {
            if (status)
                BmMsg(ctx, "But it failed!");
            return true;
        }
        target.trappedBy = BmTrapKey(user);
        target.octolocked = c == "TrapTargetInBattleLowerTargetDefSpDef1EachTurn";
        BmMsg(ctx, target.name + " can no longer escape!");
        return true;
    }
    if (c == "TrapUserAndTargetInBattle")
    {
        if (targetUp && !BmHasType(target, "GHOST") && !BmHasType(user, "GHOST"))
        {
            target.trappedBy = BmTrapKey(user);
            user.trappedBy = BmTrapKey(target);
            BmMsg(ctx, "Neither Pokemon can escape!");
        }
        return true;
    }
    if (c == "TrapAllBattlersInBattleForOneTurn")
    {
        user.noEscape = 2;
        target.noEscape = 2;
        BmMsg(ctx, "No one will be able to run away during the next turn!");
        return true;
    }

    // ---- Forced switches and switching out
    if (c == "SwitchOutTargetStatusMove" || c == "SwitchOutTargetDamagingMove")
    {
        if (!targetUp)
            return true;
        if (target.ingrain)
        {
            BmMsg(ctx, target.name + " anchored itself with its roots!");
            return true;
        }
        if (BmHasAbility(target, "SUCTIONCUPS") || BmHasAbility(target, "GUARDDOG"))
        {
            BmMsg(ctx, target.name + " anchors itself with its " + (BmHasAbility(target, "GUARDDOG") ? "Guard Dog!" : "Suction Cups!"));
            return true;
        }
        // The engine picks the replacement; with nobody to bring in a status move fails there.
        ctx.dragged = &target;
        return true;
    }
    if (c == "SwitchOutUserPassOnEffects")
    {
        ctx.uturn = true;
        ctx.uturnBy = &user;
        ctx.batonPass = true;
        return true;
    }
    if (c == "SwitchOutUserStatusMove")
    {
        ctx.uturn = true;
        ctx.uturnBy = &user;
        ctx.teleport = true;
        return true;
    }
    if (c == "LowerTargetAtkSpAtk1SwitchOutUser")
    {
        // Parting Shot: lowers the target's Attack and Sp. Atk, then the user leaves.
        BmChangeStage(ctx, target, &user, BmStat::Atk, -1, false);
        BmChangeStage(ctx, target, &user, BmStat::Spa, -1, false);
        ctx.uturn = true;
        ctx.uturnBy = &user;
        return true;
    }

    // ---- Item moves
    if (c == "UserTargetSwapItems")
    {
        if (user.heldItem.empty() && target.heldItem.empty())
        {
            BmMsg(ctx, "But it failed!");
            return true;
        }
        if (HoldsOn(ctx, target))
            return true;
        std::string const mine = user.heldItem;
        Give(user, target.heldItem);
        Give(target, mine);
        BmMsg(ctx, user.name + " switched items with its target!");
        if (!user.heldItem.empty())
            BmMsg(ctx, user.name + " obtained " + ItemName(ctx, user.heldItem) + ".");
        if (!target.heldItem.empty())
            BmMsg(ctx, target.name + " obtained " + ItemName(ctx, target.heldItem) + ".");
        user.choiceMove.clear();
        target.choiceMove.clear();
        return true;
    }
    if (c == "TargetTakesUserItem")
    {
        if (user.heldItem.empty() || !target.heldItem.empty())
        {
            BmMsg(ctx, "But it failed!");
            return true;
        }
        std::string const gift = user.heldItem;
        Take(user);
        Give(target, gift);
        BmMsg(ctx, target.name + " received " + ItemName(ctx, gift) + " from " + user.name + "!");
        return true;
    }
    if (c == "UserTakesTargetItem")
    {
        if (!targetUp || damage <= 0 || target.heldItem.empty() || !user.heldItem.empty() || HoldsOn(ctx, target))
            return true;
        std::string const stolen = target.heldItem;
        Take(target);
        Give(user, stolen);
        BmMsg(ctx, user.name + " stole " + target.name + "'s " + ItemName(ctx, stolen) + "!");
        return true;
    }
    if (c == "RemoveTargetItem" || c == "CorrodeTargetItem")
    {
        bool const knock = c == "RemoveTargetItem";
        if ((knock && (damage <= 0 || target.hp <= 0)) || target.heldItem.empty() || HoldsOn(ctx, target))
        {
            if (!knock)
                BmMsg(ctx, "But it failed!");
            return true;
        }
        std::string const lost = target.heldItem;
        Take(target);
        BmMsg(ctx, knock ? user.name + " knocked off " + target.name + "'s " + ItemName(ctx, lost) + "!"
                         : target.name + "'s " + ItemName(ctx, lost) + " was corroded!");
        return true;
    }
    if (c == "DestroyTargetBerryOrGem")
    {
        if (damage > 0 && IsBerry(target.heldItem))
        {
            std::string const lost = target.heldItem;
            Take(target);
            BmMsg(ctx, target.name + "'s " + ItemName(ctx, lost) + " was burnt up!");
        }
        return true;
    }
    if (c == "UserConsumeTargetBerry")
    {
        if (damage <= 0 || !IsBerry(target.heldItem) || HoldsOn(ctx, target))
            return true;
        std::string const berry = target.heldItem;
        Take(target);
        BmMsg(ctx, user.name + " stole and ate its target's " + ItemName(ctx, berry) + "!");
        // The berry's effect, for the ones that act on their own (the rest only work when held).
        if (berry == "SITRUSBERRY")
            user.hp = std::min(user.maxHp, user.hp + std::max(1, user.maxHp / 4));
        else if (berry == "ORANBERRY")
            user.hp = std::min(user.maxHp, user.hp + 10);
        else if (berry == "LUMBERRY")
        {
            user.status = BmStatus::None;
            user.statusTurns = 0;
            user.confuseTurns = 0;
        }
        return true;
    }
    if (c == "ThrowUserItemAtTarget")
    {
        // The damage was dealt with the power the item gives (BmResolveMove); now the item is gone for good.
        std::string const thrown = user.heldItem;
        BmNoteConsumed(user, thrown);
        user.heldItem.clear();
        if (thrown.empty() || !targetUp)
            return true;
        BmMsg(ctx, user.name + " flung its " + ItemName(ctx, thrown) + "!");
        if (thrown == "FLAMEORB" && !BmStatusImmune(target, BmStatus::BRN) && target.status == BmStatus::None)
            target.status = BmStatus::BRN;
        else if (thrown == "TOXICORB" && !BmStatusImmune(target, BmStatus::TOX) && target.status == BmStatus::None)
            target.status = BmStatus::TOX;
        else if (thrown == "LIGHTBALL" && !BmStatusImmune(target, BmStatus::PAR) && target.status == BmStatus::None)
            target.status = BmStatus::PAR;
        else if (thrown == "POISONBARB" && !BmStatusImmune(target, BmStatus::PSN) && target.status == BmStatus::None)
            target.status = BmStatus::PSN;
        else if ((thrown == "KINGSROCK" || thrown == "RAZORFANG") && !BmHasAbility(target, "INNERFOCUS"))
            target.flinch = true;
        return true;
    }
    return false;
}
