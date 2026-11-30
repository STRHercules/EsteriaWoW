#include "BattlemonBattle.h"
#include "BattlemonHeldItems.h"
#include "BattlemonMgr.h"
#include "BattlemonStatRules.h"
#include "BattlemonStatRules.h"

#include "Player.h"
#include "Random.h"

#include <algorithm>
#include <sstream>
#include <string>

void BmMsg(BmCtx& ctx, std::string const& text)
{
    if (ctx.output)
        ctx.output(text);
    else if (ctx.mgr && ctx.session)
        ctx.mgr->Msg(*ctx.session, text);
}

std::string BmStatusCode(BmStatus s)
{
    switch (s)
    {
        case BmStatus::BRN: return "BRN";
        case BmStatus::PAR: return "PAR";
        case BmStatus::SLP: return "SLP";
        case BmStatus::PSN: return "PSN";
        case BmStatus::TOX: return "TOX";
        case BmStatus::FRZ: return "FRZ";
        default: return "";
    }
}

std::string BmWeatherCode(BmWeather w)
{
    switch (w)
    {
        case BmWeather::Rain: return "Rain";
        case BmWeather::Sun: return "Sun";
        case BmWeather::Sand: return "Sand";
        case BmWeather::Hail: return "Hail";
        default: return "";
    }
}

float BmStageMul(int8 stage)
{
    if (stage > 6)
        stage = 6;
    if (stage < -6)
        stage = -6;
    if (stage >= 0)
        return (2.f + stage) / 2.f;
    return 2.f / (2.f - stage);
}

float BmAccStageMul(int8 stage)
{
    if (stage > 6)
        stage = 6;
    if (stage < -6)
        stage = -6;
    if (stage >= 0)
        return (3.f + stage) / 3.f;
    return 3.f / (3.f - stage);
}

// The held-item rules number statuses like BmStatus.
static_assert(static_cast<int>(BmStatus::BRN) == 1 && static_cast<int>(BmStatus::PAR) == 2 &&
              static_cast<int>(BmStatus::SLP) == 3 && static_cast<int>(BmStatus::PSN) == 4 &&
              static_cast<int>(BmStatus::TOX) == 5 && static_cast<int>(BmStatus::FRZ) == 6,
              "BattlemonHeldItems.h status numbers must match BmStatus");

static std::string BmItemName(BmCtx& ctx, std::string const& item)
{
    BattlemonItemDef const* def = ctx.mgr ? ctx.mgr->GetItem(item) : nullptr;
    return def ? def->name : item;
}

bool BmMoveAllowed(BattlemonBattler const& b, BattlemonSlot const& slot)
{
    if (b.choiceMove.empty() || !BattlemonHeldItems::IsChoice(b.heldItem) || !slot.def
        || slot.def->internalName == b.choiceMove)
        return true;
    for (BattlemonSlot const& m : b.moves)
        if (m.def && m.def->internalName == b.choiceMove)
            return m.pp <= 0;
    return true;
}

void BmHeldItemCheck(BmCtx& ctx, BattlemonBattler& b)
{
    if (BmHeld(b).empty() || b.fainted || b.hp <= 0)
        return;
    bool const berry = BattlemonHeldItems::IsBerryItem(b.heldItem);
    if (berry && b.nervous)
        return; // a foe's Unnerve
    BattlemonHeldItems::BerryUse use = BattlemonHeldItems::Berry(b.heldItem, b.hp, b.maxHp,
        static_cast<uint8>(b.status), b.confuseTurns > 0, BmHasAbility(b, "GLUTTONY"));
    if (!use.eat)
        return;
    BmMsg(ctx, b.name + " ate its " + BmItemName(ctx, b.heldItem) + "!");
    BmNoteConsumed(b, b.heldItem);
    b.heldItem.clear();
    int const ripe = BmHasAbility(b, "RIPEN") ? 2 : 1;
    if (use.heal && !b.healBlock)
    {
        b.hp = std::min(b.maxHp, b.hp + use.heal * ripe);
        BmMsg(ctx, b.name + " restored its HP!");
    }
    if (use.cure)
    {
        b.status = BmStatus::None;
        b.statusTurns = 0;
        BmMsg(ctx, b.name + " shook off its condition!");
    }
    if (use.cureConfusion)
    {
        b.confuseTurns = 0;
        BmMsg(ctx, b.name + " snapped out of its confusion!");
    }
    if (use.stat == 7)
    {
        b.focusEnergy = true;
        BmMsg(ctx, b.name + " is getting pumped!");
    }
    else if (use.stat == 8)
        BmChangeStage(ctx, b, &b, static_cast<BmStat>(urand(0, 4)), static_cast<int8>(2 * ripe), true);
    else if (use.stat >= 0)
        BmChangeStage(ctx, b, &b, static_cast<BmStat>(use.stat), static_cast<int8>(ripe), true);
    if (berry && BmHasAbility(b, "CHEEKPOUCH") && b.hp < b.maxHp && !b.healBlock)
    {
        b.hp = std::min(b.maxHp, b.hp + std::max(1, b.maxHp / 3));
        BmMsg(ctx, b.name + "'s Cheek Pouch restored its HP!");
    }
}

uint32 BmEffectiveSpeed(BattlemonBattler const& b, BattlemonEncounter const& enc)
{
    float s = static_cast<float>(b.spe) * BmStageMul(b.stages[static_cast<int>(BmStat::Spe)]);
    s *= BmSpeedWeatherMul(b, enc);
    s *= BattlemonHeldItems::SpeedMul(BmHeld(b));
    if (BmHeld(b) == "IRONBALL")
        s *= 0.5f;
    if (enc.sides[b.side & 1].swamp)
        s *= 0.25f;
    if (b.paradoxStat == static_cast<int8>(BmStat::Spe))
        s *= 1.5f;
    if (BmHasAbility(b, "SURGESURFER") && enc.terrain == BmTerrain::Electric)
        s *= 2.f;
    if (b.status == BmStatus::PAR && !BmHasAbility(b, "QUICKFEET"))
        s *= 0.5f;
    if (enc.sides[b.side & 1].tailwind)
        s *= 2.f;
    if (BmHasAbility(b, "UNBURDEN") && b.hadItem && b.heldItem.empty())
        s *= 2.f;
    if (BmHasAbility(b, "SLOWSTART") && b.slowStart)
        s *= 0.5f;
    if (s < 1.f)
        s = 1.f;
    return static_cast<uint32>(s);
}

void BmApplyDamage(BmCtx& ctx, BattlemonBattler& target, int32 dmg, BattlemonBattler* user, BattlemonMoveDef const* move)
{
    if (dmg < 0)
        dmg = 0;
    if (ctx.enc && &target == ctx.enc->raidBoss && dmg > 0)
    {
        if (ctx.enc->raidHitCap > 0)
            dmg = std::min(dmg, ctx.enc->raidHitCap);
        dmg = std::max<int32>(1, static_cast<int32>(dmg * ctx.enc->raidShieldMul));
    }
    bool const hit = move && user && user != &target;
    if (hit && BmHasAbility(target, "DISGUISE") && !target.disguiseBroken)
    {
        target.disguiseBroken = true;
        BmMsg(ctx, target.name + "'s disguise served it as a decoy!");
        target.hp = std::max(1, target.hp - target.maxHp / 8);
        return;
    }
    if (hit && BmIceFaceBlocks(ctx, target, *move))
        return;
    if (hit && target.substitute > 0 && !BmMoveHasFlag(*move, "BypassSubstitute") && !BmMoveHasFlag(*move, "Sound")
        && !BmHasAbility(*user, "INFILTRATOR"))
    {
        int32 const taken = std::min(dmg, target.substitute);
        target.substitute -= taken;
        BmMsg(ctx, target.substitute > 0 ? "The substitute took damage for " + target.name + "!"
                                         : target.name + "'s substitute faded!");
        return;
    }
    if (move && target.endure && dmg >= target.hp)
    {
        dmg = target.hp - 1;
        BmMsg(ctx, target.name + " endured the hit!");
    }
    if (move && move->functionCode == "CannotMakeTargetFaint" && dmg >= target.hp)
        dmg = target.hp - 1;
    if (move && BmHasAbility(target, "STURDY") && target.hp == target.maxHp && dmg >= target.hp)
    {
        dmg = target.hp - 1;
        BmMsg(ctx, target.name + " held on with Sturdy!");
    }
    else if (move && BattlemonHeldItems::SashSaves(BmHeld(target), target.hp, target.maxHp, dmg))
    {
        dmg = target.hp - 1;
        BmNoteConsumed(target, target.heldItem);
        target.heldItem.clear();
        BmMsg(ctx, target.name + " hung on using its Focus Sash!");
    }
    if (hit && dmg > 0 && target.timesHit < 6)
        ++target.timesHit; // Rage Fist
    if (move && user)
    {
        target.lastHitDamage += dmg;
        target.lastHitPhysical = move->category == "Physical";
        if (target.bideTurns)
            target.bideDamage += dmg;
    }
    target.hp -= dmg;
    if (target.hp < 0)
        target.hp = 0;
    if (target.hp == 0 && !target.fainted && target.ownedId && target.ind.friendship)
        --target.ind.friendship; // fainting in battle costs a little friendship
    if (hit && dmg > 0 && target.rage && target.hp > 0)
    {
        BmMsg(ctx, target.name + "'s rage is building!");
        BmChangeStage(ctx, target, &target, BmStat::Atk, 1, true);
    }
    if (target.hp == 0)
    {
        target.fainted = true;
        if (ctx.enc)
            ctx.enc->sides[target.side & 1].faintedThisRound = true;
        if (hit && target.destinyBond && !user->fainted)
        {
            user->hp = 0;
            user->fainted = true;
            BmMsg(ctx, user->name + " took its attacker down with it!");
        }
        if (hit && target.grudge)
            for (BattlemonSlot& slot : user->moves)
                if (slot.def && slot.def->internalName == move->internalName && slot.pp > 0)
                {
                    slot.pp = 0;
                    BmMsg(ctx, user->name + "'s " + move->name + " lost all its PP due to the grudge!");
                }
        // Receiver and Power of Alchemy take over a fallen ally's ability.
        if (ctx.enc)
            if (BattlemonBattler* mate = BmAlly(*ctx.enc, target); mate && !mate->fainted && mate->hp > 0
                && (BmHasAbility(*mate, "RECEIVER") || BmHasAbility(*mate, "POWEROFALCHEMY")) && !target.ability.empty()
                && target.ability != "RECEIVER" && target.ability != "POWEROFALCHEMY" && target.ability != "TRACE"
                && target.ability != "WONDERGUARD" && target.ability != "ILLUSION" && target.ability != "IMPOSTER")
            {
                mate->ability = target.ability;
                BmMsg(ctx, mate->name + " took over " + target.name + "'s " + target.ability + "!");
            }
    }
}

bool BmTryStatus(BmCtx& ctx, BattlemonBattler& target, BattlemonBattler* source, BmStatus st, bool silentFail)
{
    if (target.fainted || target.hp <= 0)
        return false;
    if (st == BmStatus::None)
        return false;
    if (target.status != BmStatus::None)
        return false;
    // Corrosion poisons Poison and Steel types (an ability that blocks poison still does).
    bool const corrodes = source && BmHasAbility(*source, "CORROSION") && (st == BmStatus::PSN || st == BmStatus::TOX)
        && !BmHasAbility(target, "IMMUNITY") && !BmHasAbility(target, "PASTELVEIL")
        && !BmHasAbility(target, "PURIFYINGSALT");
    if (!corrodes && BmStatusImmune(target, st))
    {
        if (!silentFail)
            BmMsg(ctx, "It doesn't affect " + target.name + "...");
        return false;
    }
    if (BmFieldBlocksStatus(ctx, target, source, st))
    {
        if (!silentFail)
            BmMsg(ctx, "It doesn't affect " + target.name + "...");
        return false;
    }
    if (ctx.enc && ctx.enc->weather == BmWeather::Sun && BmHasAbility(target, "LEAFGUARD")
        && !BmWeatherSuppressed(*ctx.enc, target, target))
        return false;
    if (source && source != &target && BmHasAbility(*source, "SHEERFORCE"))
        return false;
    target.status = st;
    if (st == BmStatus::SLP)
        target.statusTurns = static_cast<uint8>(urand(1, 3));
    else if (st == BmStatus::TOX)
        target.statusTurns = 1;
    else
        target.statusTurns = 0;
    char const* word = "afflicted";
    switch (st)
    {
        case BmStatus::BRN: word = "burned"; break;
        case BmStatus::PAR: word = "paralyzed"; break;
        case BmStatus::SLP: word = "asleep"; break;
        case BmStatus::PSN:
        case BmStatus::TOX: word = "poisoned"; break;
        case BmStatus::FRZ: word = "frozen"; break;
        default: break;
    }
    BmMsg(ctx, target.name + " was " + word + "!");
    if (source && source != &target && BmHasAbility(*source, "POISONPUPPETEER")
        && (st == BmStatus::PSN || st == BmStatus::TOX) && !target.confuseTurns && !BmHasAbility(target, "OWNTEMPO"))
    {
        target.confuseTurns = static_cast<uint8>(urand(2, 5));
        BmMsg(ctx, target.name + " became confused!");
    }
    if (source && BmHasAbility(target, "SYNCHRONIZE")
        && (st == BmStatus::BRN || st == BmStatus::PAR || st == BmStatus::PSN))
        BmTryStatus(ctx, *source, &target, st, true);
    return true;
}

bool BmChangeStage(BmCtx& ctx, BattlemonBattler& target, BattlemonBattler* source, BmStat stat, int8 delta, bool selfChange)
{
    // Mirror Armor sends a foe's stat drop back (with no source, so it cannot bounce again).
    if (delta < 0 && !selfChange && source && source != &target && BmHasAbility(target, "MIRRORARMOR")
        && !source->fainted)
    {
        BmMsg(ctx, target.name + "'s Mirror Armor reflected the stat drop!");
        return BmChangeStage(ctx, *source, nullptr, stat, delta, false);
    }
    if (BmHasAbility(target, "CONTRARY"))
        delta = static_cast<int8>(-delta);
    else if (BmHasAbility(target, "SIMPLE"))
        delta = static_cast<int8>(delta * 2);
    if (delta < 0 && !selfChange && source && source != &target)
    {
        bool const mist = ctx.enc && ctx.enc->sides[target.side & 1].mist;
        bool const keenEye = BmHasAbility(target, "KEENEYE") || BmHasAbility(target, "ILLUMINATE");
        if (mist || BmStatLossBlocked(target, source) || (stat == BmStat::Acc && keenEye)
            || (stat == BmStat::Atk && BmHasAbility(target, "HYPERCUTTER")) || (stat == BmStat::Def && BmHasAbility(target, "BIGPECKS")))
        {
            BmMsg(ctx, target.name + "'s stats weren't lowered!");
            return false;
        }
    }
    else if (delta < 0 && !selfChange && BmStatLossBlocked(target, source))
    {
        BmMsg(ctx, target.name + "'s stats weren't lowered!");
        return false;
    }
    int idx = static_cast<int>(stat);
    int8 next = static_cast<int8>(target.stages[idx] + delta);
    if (next > 6)
        next = 6;
    if (next < -6)
        next = -6;
    if (next == target.stages[idx])
        return false;
    (next > target.stages[idx] ? target.statsRaised : target.statsLowered) = true;
    target.stages[idx] = next;
    char const* names[] = { "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed", "accuracy", "evasiveness" };
    std::string how = delta >= 2 ? " sharply rose" : (delta <= -2 ? " harshly fell" : (delta > 0 ? " rose" : " fell"));
    BmMsg(ctx, target.name + "'s " + names[idx] + how + "!");
    if (delta < 0 && !selfChange && source && source != &target)
        BmAbilityOnStatDrop(ctx, target, source);
    if (delta < 0 && BmHeld(target) == "WHITEHERB" && !target.fainted)
    {
        for (int8& s : target.stages)
            s = std::max<int8>(s, 0);
        BmNoteConsumed(target, target.heldItem);
        target.heldItem.clear();
        BmMsg(ctx, target.name + " returned its stats to normal using its White Herb!");
    }
    return true;
}

void BmSetWeather(BmCtx& ctx, BmWeather w, uint8 turns, BattlemonBattler* setter)
{
    if (!ctx.enc)
        return;
    ctx.enc->weather = w;
    ctx.enc->strongWinds = false; // shortcut: Delta Stream ends only when another weather starts, not when it leaves
    if (setter && turns == 5)
    {
        std::string const& rock = BmHeld(*setter);
        if ((w == BmWeather::Sun && rock == "HEATROCK") || (w == BmWeather::Rain && rock == "DAMPROCK")
            || (w == BmWeather::Sand && rock == "SMOOTHROCK") || (w == BmWeather::Hail && rock == "ICYROCK"))
            turns = 8;
    }
    ctx.enc->weatherTurns = turns;
    std::string name = BmWeatherCode(w);
    if (setter)
        BmMsg(ctx, setter->name + " whipped up " + name + "!");
    else if (!name.empty())
        BmMsg(ctx, name + " started to fall!");
}

void BmMsgAil(BmCtx& ctx)
{
    if (!ctx.mgr || !ctx.session || !ctx.enc)
        return;
    ctx.mgr->SendCombatFx(ctx.session->player, *ctx.enc);
}

bool BmCanAct(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& /*foe*/)
{
    if (b.fainted || b.hp <= 0)
        return false;
    // Commander: a Tatsugiri in Dondozo's mouth does nothing until Dondozo leaves the field or faints.
    if (b.commanding)
    {
        BattlemonBattler* mate = ctx.enc ? BmAlly(*ctx.enc, b) : nullptr;
        if (mate && !mate->fainted && mate->hp > 0)
            return false;
        b.commanding = false;
    }
    if (b.skyDropped)
    {
        BmMsg(ctx, b.name + " is being held in the sky!");
        return false;
    }
    if (b.mustRecharge)
    {
        b.mustRecharge = false;
        BmMsg(ctx, b.name + " must recharge!");
        return false;
    }
    if (b.status == BmStatus::SLP)
    {
        uint8 const tick = BmHasAbility(b, "EARLYBIRD") ? 2 : 1;
        if (b.statusTurns <= tick)
        {
            b.status = BmStatus::None;
            b.statusTurns = 0;
            BmMsg(ctx, b.name + " woke up!");
        }
        else
        {
            b.statusTurns = static_cast<uint8>(b.statusTurns - tick);
            BmMsg(ctx, b.name + " is fast asleep!");
            return false;
        }
    }
    if (b.status == BmStatus::FRZ)
    {
        if (urand(1, 100) <= 20)
        {
            b.status = BmStatus::None;
            BmMsg(ctx, b.name + " thawed out!");
        }
        else
        {
            BmMsg(ctx, b.name + " is frozen solid!");
            return false;
        }
    }
    if (b.status == BmStatus::PAR && urand(1, 100) <= 25)
    {
        BmMsg(ctx, b.name + " is paralyzed! It can't move!");
        return false;
    }
    if (b.flinch)
    {
        b.flinch = false;
        if (BmHasAbility(b, "INNERFOCUS"))
            return true;
        BmMsg(ctx, b.name + " flinched!");
        if (BmHasAbility(b, "STEADFAST"))
            BmChangeStage(ctx, b, &b, BmStat::Spe, 1, true);
        return false;
    }
    if (b.infatuated && urand(1, 100) <= 50)
    {
        BmMsg(ctx, b.name + " is immobilized by love!");
        return false;
    }
    if (b.confuseTurns > 0)
    {
        --b.confuseTurns;
        if (b.confuseTurns == 0)
            BmMsg(ctx, b.name + " snapped out of confusion!");
        else
        {
            BmMsg(ctx, b.name + " is confused!");
            if (urand(1, 100) <= 33)
            {
                BmMsg(ctx, "It hurt itself in its confusion!");
                int32 dmg = static_cast<int32>(((2 * b.level / 5 + 2) * 40 * b.atk / std::max(1u, b.def)) / 50 + 2);
                if (dmg < 1)
                    dmg = 1;
                if (!BmHasAbility(b, "MAGICGUARD"))
                    BmApplyDamage(ctx, b, dmg, nullptr, nullptr);
                return false;
            }
        }
    }
    return true;
}

int32 BmCalcDamage(BmCtx& ctx, BattlemonBattler const& atk, BattlemonBattler const& def,
                   BattlemonMoveDef const& move, bool& crit, float& eff, uint8 hitCount)
{
    crit = false;
    eff = 1.f;
    if (move.category == "Status" && move.functionCode.find("Counter") == std::string::npos)
        return 0;
    if (!ctx.mgr)
        return 1;

    int32 fixedDamage = 0;
    if (BmFixedDamage(move, atk, def, fixedDamage))
        return fixedDamage;
    if (move.power <= 0)
        return 0;

    int32 power = move.power;
    (void)hitCount; // per-hit power stays
    std::string const& fc = move.functionCode;

    // The critical hit is decided first: it changes which stat stages count.
    int critStage = (BmMoveHasFlag(move, "HighCriticalHitRate") ? 1 : 0) + (atk.focusEnergy ? 2 : 0)
        + BattlemonHeldItems::CritBonus(BmHeld(atk)) + (BmHasAbility(atk, "SUPERLUCK") ? 1 : 0);
    std::string const species = atk.species ? atk.species->internalName : "";
    if ((BmHeld(atk) == "LEEK" && (species == "FARFETCHD" || species == "SIRFETCHD"))
        || (BmHeld(atk) == "LUCKYPUNCH" && species == "CHANSEY"))
        critStage += 2;
    if (fc.find("AlwaysCriticalHit") != std::string::npos || atk.laserFocus
        || (BmHasAbility(atk, "MERCILESS") && (def.status == BmStatus::PSN || def.status == BmStatus::TOX)))
        critStage = 3;
    if (BmHasAbility(def, "BATTLEARMOR") || BmHasAbility(def, "SHELLARMOR")
        || (ctx.enc && ctx.enc->sides[def.side & 1].luckyChant))
        crit = false;
    else
        crit = urand(1, BattlemonStatRules::CritDenominator(critStage)) == 1;

    bool const physical = move.category == "Physical";
    float atkMul = BmUserAtkMul(atk, move);
    if (BmHasAbility(atk, "RECKLESS") && BmRecoilFraction(move) > 0.f)
        atkMul *= 1.2f;

    // Foul Play, Body Press and Psyshock borrow a different stat; Sacred Sword and friends skip the foe's stages.
    BattlemonBattler const* attackOwner = &atk;
    int attackIndex = physical ? 0 : 2;
    uint32 attack = physical ? atk.atk : atk.spa;
    if (fc == "UseTargetAttackInsteadOfUserAttack")
    {
        attack = def.atk;
        attackIndex = 0;
        attackOwner = &def;
    }
    else if (fc == "UseUserDefenseInsteadOfUserAttack")
    {
        attack = atk.def;
        attackIndex = 1;
    }
    // Wonder Room swaps which defence a category hits.
    bool const usesDef = physical != (ctx.enc && ctx.enc->wonderRoom);
    uint32 defense = usesDef ? def.def : def.spd;
    int defenseIndex = usesDef ? 1 : 3;
    if (fc == "UseTargetDefenseInsteadOfTargetSpDef" && !physical)
    {
        defense = def.def;
        defenseIndex = 1;
    }
    int8 aStage = attackOwner->stages[attackIndex];
    int8 dStage = def.stages[defenseIndex];
    if (BmHasAbility(def, "UNAWARE") && aStage > 0)
        aStage = 0;
    if (BmHasAbility(atk, "UNAWARE") && dStage > 0)
        dStage = 0;
    if (crit && aStage < 0)
        aStage = 0;
    if (crit && dStage > 0)
        dStage = 0;
    if (fc.find("IgnoreTargetDefSpDefEvaStatStages") != std::string::npos)
        dStage = 0;
    attack = static_cast<uint32>(std::max(1.f, attack * BmStageMul(aStage) * atkMul));
    float defMul = BmTargetDefMul(def, move, false);
    defense = static_cast<uint32>(std::max(1.f, defense * BmStageMul(dStage) * defMul));

    if (atk.status == BmStatus::BRN && physical && !BmHasAbility(atk, "GUTS"))
        attack = std::max(1u, attack / 2);

    int32 dmg = static_cast<int32>(((((2 * static_cast<int32>(atk.level) / 5 + 2) * power * static_cast<int32>(attack)
                                      / static_cast<int32>(defense)) / 50) + 2));

    bool stab = move.type == BmType1(atk) || move.type == BmType2(atk);
    if (stab)
        dmg = BmHasAbility(atk, "ADAPTABILITY") ? dmg * 2 : dmg * 3 / 2;

    eff = BmTypeEff(ctx, atk, def, move.type);
    if (fc == "EffectivenessIncludesFlyingType")
        eff *= BmTypeEff(ctx, atk, def, "FLYING");
    if (fc == "FreezeTargetSuperEffectiveAgainstWater" && BmHasType(def, "WATER"))
        eff *= 4.f; // Freeze-Dry: Water takes it as super effective instead of resisting
    if (def.tarShot && move.type == "FIRE")
        eff *= 2.f;
    dmg = static_cast<int32>(dmg * eff);
    dmg = static_cast<int32>(dmg * BmAfterEffMul(atk, def, eff));
    if (fc == "IncreasePowerIfSuperEffective" && eff > 1.f)
        dmg = dmg * 4 / 3; // Collision Course, Electro Drift

    if (!BmWeatherSuppressed(*ctx.enc, atk, def))
    {
        if (ctx.enc->weather == BmWeather::Rain)
        {
            if (move.type == "WATER")
                dmg = dmg * 3 / 2;
            if (move.type == "FIRE")
                dmg /= 2;
        }
        if (ctx.enc->weather == BmWeather::Sun)
        {
            if (move.type == "FIRE" || fc == "IncreasePowerInSun") // Hydro Steam is boosted instead of weakened
                dmg = dmg * 3 / 2;
            else if (move.type == "WATER")
                dmg /= 2;
        }
    }

    dmg = static_cast<int32>(dmg * BmFieldDamageMul(ctx, atk, def, move, crit) * ctx.spreadMul
                             * BmExtraDamageMul(ctx, atk, def, move));
    if (crit)
    {
        dmg = dmg * 3 / 2;
        if (BmHasAbility(atk, "SNIPER"))
            dmg = dmg * 3 / 2;
    }

    dmg = dmg * static_cast<int32>(urand(85, 100)) / 100;
    if (dmg < 1 && eff > 0.f)
        dmg = 1;
    return dmg;
}

void BmEndOfRound(BmCtx& ctx, BattlemonBattler& a, BattlemonBattler& b)
{
    BattlemonBattler* const actives[2] = { &a, &b };
    BmEndOfRoundMulti(ctx, actives, 2);
}

// End of a round for every battler on the field: two in a single battle, four in a double battle.
void BmEndOfRoundMulti(BmCtx& ctx, BattlemonBattler* const* act, int n)
{
    // An Air Lock or Cloud Nine anywhere turns the weather off for everybody.
    bool weatherOff = false;
    for (int i = 0; i < n; ++i)
        weatherOff = weatherOff || BmHasAbility(*act[i], "AIRLOCK") || BmHasAbility(*act[i], "CLOUDNINE");
    auto residual = [&](BattlemonBattler& x) {
        if (x.fainted || x.hp <= 0)
            return;
        if (BmHasAbility(x, "POISONHEAL") && (x.status == BmStatus::PSN || x.status == BmStatus::TOX))
        {
            if (x.hp < x.maxHp)
            {
                x.hp = std::min(x.maxHp, x.hp + std::max(1, x.maxHp / 8));
                BmMsg(ctx, x.name + " is healed by poison!");
            }
            return;
        }
        if (BmHasAbility(x, "MAGICGUARD"))
            return;
        if (x.status == BmStatus::BRN)
        {
            int32 dmg = std::max(1, x.maxHp / 16);
            BmApplyDamage(ctx, x, dmg, nullptr, nullptr);
            BmMsg(ctx, x.name + " is hurt by its burn!");
        }
        else if (x.status == BmStatus::PSN)
        {
            int32 dmg = std::max(1, x.maxHp / 8);
            BmApplyDamage(ctx, x, dmg, nullptr, nullptr);
            BmMsg(ctx, x.name + " is hurt by poison!");
        }
        else if (x.status == BmStatus::TOX)
        {
            if (x.statusTurns < 15)
                ++x.statusTurns;
            int32 dmg = std::max(1, x.maxHp * x.statusTurns / 16);
            BmApplyDamage(ctx, x, dmg, nullptr, nullptr);
            BmMsg(ctx, x.name + " is hurt by poison!");
        }
    };
    auto weatherChip = [&](BattlemonBattler& x) {
        if (!ctx.enc || x.fainted || x.hp <= 0 || BmHasAbility(x, "MAGICGUARD"))
            return;
        if (weatherOff)
            return;
        if (ctx.enc->weather == BmWeather::Sand)
        {
            if (BmHasType(x, "ROCK") || BmHasType(x, "STEEL") || BmHasType(x, "GROUND")
                || BmHasAbility(x, "SANDVEIL") || BmHasAbility(x, "SANDRUSH") || BmHasAbility(x, "SANDFORCE"))
                return;
            int32 dmg = std::max(1, x.maxHp / 16);
            BmApplyDamage(ctx, x, dmg, nullptr, nullptr);
            BmMsg(ctx, x.name + " is buffeted by the sandstorm!");
        }
        if (ctx.enc->weather == BmWeather::Hail)
        {
            if (BmHasType(x, "ICE") || BmHasAbility(x, "ICEBODY") || BmHasAbility(x, "SNOWCLOAK")
                || BmHasAbility(x, "SLUSHRUSH"))
                return;
            int32 dmg = std::max(1, x.maxHp / 16);
            BmApplyDamage(ctx, x, dmg, nullptr, nullptr);
            BmMsg(ctx, x.name + " is buffeted by the hail!");
        }
    };

    for (int i = 0; i < n; ++i)
    {
        BattlemonBattler& x = *act[i];
        x.lastHitDamage = 0;
        x.protectLastTurn = x.protectThisTurn;
        x.protectThisTurn = false;
        x.flinch = false;
        x.helpingHand = false;
        x.quickFirst = false;
        x.beakBlast = false;
        x.plannedMove.clear();
    }
    if (ctx.enc)
        for (int s = 0; s < 2; ++s)
        {
            ctx.enc->wideGuard[s] = ctx.enc->quickGuard[s] = false, ctx.enc->follow[s] = -1;
            ctx.enc->matBlock[s] = ctx.enc->craftyShield[s] = ctx.enc->roundUsed[s] = false;
        }

    if (ctx.enc && ctx.enc->weather != BmWeather::None && ctx.enc->weatherTurns != 255)
    {
        if (ctx.enc->weatherTurns > 0)
            --ctx.enc->weatherTurns;
        if (ctx.enc->weatherTurns == 0)
        {
            BmMsg(ctx, "The weather returned to normal!");
            ctx.enc->weather = BmWeather::None;
        }
    }

    auto heldTick = [&](BattlemonBattler& x) {
        if (x.fainted || x.hp <= 0)
            return;
        int32 const change = BattlemonHeldItems::EndOfRoundHp(BmHeld(x), x.maxHp, BmHasType(x, "POISON"));
        if (change > 0 && x.hp < x.maxHp && !x.healBlock)
        {
            x.hp = std::min(x.maxHp, x.hp + change);
            BmMsg(ctx, x.name + " restored a little HP using its " + BmItemName(ctx, x.heldItem) + "!");
        }
        else if (change < 0 && !BmHasAbility(x, "MAGICGUARD"))
        {
            BmApplyDamage(ctx, x, -change, nullptr, nullptr);
            BmMsg(ctx, x.name + " was hurt by its " + BmItemName(ctx, x.heldItem) + "!");
        }
    };

    for (int i = 0; i < n; ++i)
        weatherChip(*act[i]);
    for (int i = 0; i < n; ++i)
        residual(*act[i]);
    for (int i = 0; i < n; ++i)
        heldTick(*act[i]);
    for (int i = 0; i < n; ++i)
        BmHeldItemCheck(ctx, *act[i]);
    for (int i = 0; i < n; ++i)
        BmEndOfRoundAbility(ctx, *act[i], *ctx.enc, *act[(i + 1) % n]);

    auto yawnTick = [&](BattlemonBattler& x) {
        if (x.yawn == 0 || x.fainted)
            return;
        --x.yawn;
        if (x.yawn == 0)
            BmTryStatus(ctx, x, nullptr, BmStatus::SLP, true);
    };
    for (int i = 0; i < n; ++i)
        yawnTick(*act[i]);
    // Leech Seed drains into the opposite slot in a double battle (slots 0-1 face 2-3).
    for (int i = 0; i < n; ++i)
        BmBattlerEndOfRound(ctx, *act[i], *act[n == 4 ? (i + 2) % 4 : (i + 1) % n]);
    BmFieldEndOfRound(ctx, *act[0], *act[n == 4 ? 2 : 1]);
}

void BmExecuteMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonSlot& slot, bool isPlayer)
{
    BattlemonMoveDef const* mv = slot.def;
    if (!mv)
        return;

    if (user.charging && !user.chargeMove.empty())
    {
        // forced continuation
    }

    if (ctx.animation)
        ctx.animation(isPlayer, mv->internalName);
    else if (ctx.session && ctx.session->player && ctx.mgr)
        ctx.mgr->SendMoveAnimation(ctx.session->player, isPlayer, mv->internalName);

    bool twoTurn = BmIsTwoTurnMove(*mv);
    bool sunSkip = twoTurn && ctx.enc && !BmWeatherSuppressed(*ctx.enc, user, target)
        && ((mv->functionCode.find("OneTurnInSun") != std::string::npos && ctx.enc->weather == BmWeather::Sun)
            || (mv->functionCode.find("OneTurnInRain") != std::string::npos && ctx.enc->weather == BmWeather::Rain));
    if (twoTurn && !user.charging && !sunSkip && BmHeld(user) == "POWERHERB")
    {
        BmMsg(ctx, user.name + " became fully charged due to its Power Herb!");
        BmNoteConsumed(user, user.heldItem);
        user.heldItem.clear();
        sunSkip = true;
    }

    bool const skyDrop = mv->functionCode == "TwoTurnAttackInvulnerableInSkyTargetCannotAct";
    if (skyDrop && !user.charging && (&target == &user || target.substitute > 0 || target.fainted
                                      || (target.species
                                          && target.species->weight * BattlemonStats::WeightMul(target.ind)
                                                 + target.weightShift >= 200.f)))
    {
        BmMsg(ctx, user.name + " used " + mv->name + "!");
        BmMsg(ctx, "But it failed!");
        return;
    }
    if (twoTurn && !user.charging && !sunSkip)
    {
        if (skyDrop)
        {
            target.skyDropped = true;
            BmMsg(ctx, user.name + " took " + target.name + " into the sky!");
        }
        user.charging = true;
        user.chargeMove = mv->internalName;
        user.semiInvuln = mv->functionCode.find("Invulnerable") != std::string::npos;
        BmMsg(ctx, user.name + " used " + mv->name + "!");
        if (user.semiInvuln)
            BmMsg(ctx, user.name + " sprang up!");
        else
            BmMsg(ctx, user.name + " is charging up!");
        if (mv->functionCode.find("ChargeRaiseUserDefense1") != std::string::npos)
            BmChangeStage(ctx, user, &user, BmStat::Def, 1, true);
        if (mv->functionCode.find("ChargeRaiseUserSpAtk1") != std::string::npos)
            BmChangeStage(ctx, user, &user, BmStat::Spa, 1, true);
        return;
    }
    if (user.charging)
    {
        user.charging = false;
        user.semiInvuln = false;
        user.chargeMove.clear();
    }
    if (skyDrop)
        target.skyDropped = false;
    user.beakBlast = false;
    if (mv->functionCode != "StartRaiseUserAtk1WhenDamaged")
        user.rage = false;

    if (!ctx.quietUse)
        BmMsg(ctx, user.name + " used " + mv->name + "!");

    // Whether this use worked, for Stomping Tantrum and Rollout (set on every path that succeeds).
    struct FailMark
    {
        BattlemonBattler& who;
        bool ok = false;
        ~FailMark() { who.lastMoveFailed = !ok; }
    } done{ user };
    if (BmBideTurn(ctx, user, target, *mv))
    {
        done.ok = true;
        return;
    }
    int8 stagesBefore[7];
    std::copy(user.stages, user.stages + 7, stagesBefore);

    // Hidden Power, Weather Ball, Eruption and the like decide their type and power now.
    BattlemonMoveDef resolved = BmResolveMove(ctx, user, target, *mv);
    bool const punch = BmMoveHasFlag(resolved, "Punch") || BmMoveHasFlag(resolved, "Punching");
    if (punch && BmHeld(user) == "PUNCHINGGLOVE")
    {
        std::string kept;
        for (size_t at = 0; at <= resolved.flags.size();)
        {
            size_t const comma = std::min(resolved.flags.find(',', at), resolved.flags.size());
            std::string const flag = resolved.flags.substr(at, comma - at);
            if (flag != "Contact" && !flag.empty())
                kept += (kept.empty() ? "" : ",") + flag;
            at = comma + 1;
        }
        resolved.flags = kept;
    }
    if (resolved.functionCode == "HitTwoToFiveTimesOrThreeForAshGreninja" && user.form
        && user.form->name.find("Ash") != std::string::npos)
        resolved.power = 20;
    mv = &resolved;
    // Mold Breaker and its cousins ignore the target's ability for the length of this move (and only they put it
    // back afterwards, so Gastro Acid or Core Enforcer during the move stays).
    struct MoldGuard
    {
        BattlemonBattler& who;
        bool previous;
        bool active = false;
        ~MoldGuard()
        {
            if (active)
                who.abilitySuppressed = previous;
        }
    } mold{ target, target.abilitySuppressed };
    if (&user != &target && (BmHasAbility(user, "MOLDBREAKER") || BmHasAbility(user, "TERAVOLT")
                             || BmHasAbility(user, "TURBOBLAZE") || BmHasAbility(user, "MYCELIUMMIGHT")
                             || mv->functionCode.find("IgnoreTargetAbility") != std::string::npos))
    {
        mold.active = true;
        target.abilitySuppressed = true;
    }
    if ((BmHasAbility(user, "PROTEAN") || BmHasAbility(user, "LIBERO")) && mv->category != "Status" && mv->type != BmType1(user))
    {
        user.typeOverridden = true;
        user.typeOverride1 = mv->type;
        user.typeOverride2.clear();
        BmMsg(ctx, user.name + " became " + mv->type + " type!");
    }

    if (BmMoveFailsEarly(ctx, user, target, *mv))
    {
        BmMsg(ctx, "But it failed!");
        return;
    }

    if (BmIsProtectMove(*mv))
    {
        if (user.protectLastTurn)
        {
            BmMsg(ctx, "But it failed!");
            return;
        }
        user.protectThisTurn = true;
        done.ok = true;
        BmMsg(ctx, user.name + " protected itself!");
        return;
    }

    if (ctx.enc && user.side != target.side && &user != &target)
    {
        uint8 const side = target.side & 1;
        bool const damaging = mv->power > 0 && mv->category != "Status";
        bool const aimed = mv->target != "User" && mv->target != "UserSide" && mv->target != "UserAndAllies"
            && mv->target != "BothSides" && mv->target != "FoeSide" && !mv->target.empty();
        if (damaging && ctx.enc->matBlock[side])
        {
            BmMsg(ctx, mv->name + " was blocked by the kicked-up mat!");
            return;
        }
        if (!damaging && aimed && ctx.enc->craftyShield[side])
        {
            BmMsg(ctx, "Crafty Shield protected " + target.name + "!");
            return;
        }
        if (ctx.enc->quickGuard[side] && BmMovePriority(user, *mv, *ctx.enc) > 0)
        {
            BmMsg(ctx, target.name + " is protected by Quick Guard!");
            return;
        }
    }

    bool const contactMove = BmMoveHasFlag(*mv, "Contact");
    if (target.protectThisTurn && mv->power > 0)
    {
        if (mv->functionCode.find("RemoveProtections") != std::string::npos)
        {
            target.protectThisTurn = false;
            BmMsg(ctx, user.name + " broke through " + target.name + "'s protection!");
        }
        else if (!(contactMove && BmHasAbility(user, "UNSEENFIST")))
        {
            BmMsg(ctx, target.name + " protected itself!");
            if (contactMove && !BmHasAbility(user, "LONGREACH") && BmHeld(user) != "PROTECTIVEPADS")
                BmProtectContact(ctx, user, target);
            BmMoveMissed(ctx, user, *mv);
            return;
        }
    }
    if (target.semiInvuln && !BmHitsSemiInvulnerable(ctx, user, *mv, target))
    {
        BmMsg(ctx, user.name + "'s attack missed!");
        BmMoveMissed(ctx, user, *mv);
        return;
    }
    // Telepathy dodges its own ally's attacks (Earthquake in a double battle).
    if (&user != &target && user.side == target.side && mv->power > 0 && BmHasAbility(target, "TELEPATHY"))
    {
        BmMsg(ctx, target.name + " avoids attacks by its ally Pokemon!");
        return;
    }
    // Thousand Arrows grounds a Flying target before it lands, so it hits.
    if (mv->functionCode == "HitsTargetInSkyGroundsTarget" && mv->type == "GROUND")
        target.smackedDown = true;

    if (BmImmuneToMove(ctx, user, target, *mv, true))
    {
        BmMoveMissed(ctx, user, *mv);
        return;
    }

    if (BmIsOHKOMove(*mv))
    {
        if (user.level < target.level || (mv->functionCode.find("Ice") != std::string::npos && BmHasType(target, "ICE")))
        {
            BmMsg(ctx, "It doesn't affect " + target.name + "...");
            return;
        }
        // 30% plus the level difference; Sheer Cold from a non-Ice user is 20%.
        uint32 const base = mv->functionCode == "OHKOIce" && !BmHasType(user, "ICE") ? 20 : 30;
        if (!user.lockOn && !BmHasAbility(user, "NOGUARD") && !BmHasAbility(target, "NOGUARD")
            && urand(1, 100) > base + (user.level - target.level))
        {
            BmMsg(ctx, user.name + "'s attack missed!");
            BmMoveMissed(ctx, user, *mv);
            return;
        }
        done.ok = true;
        BmApplyDamage(ctx, target, target.hp, &user, mv);
        BmMsg(ctx, "It's a one-hit KO!");
        BmOnBeingHit(ctx, user, target, *mv);
        return;
    }

    int32 acc = mv->accuracy;
    if (user.lockOn)
        acc = 0;
    if (acc > 0 && ctx.enc && ctx.enc->gravity)
        acc = acc * 5 / 3;
    if (acc > 0)
        BmExtraAccuracy(ctx, user, target, *mv, acc);
    if (acc > 0)
    {
        bool const ignoreEva = mv->functionCode.find("IgnoreTargetDefSpDefEvaStatStages") != std::string::npos
            || target.foresight || BmHasAbility(user, "KEENEYE") || BmHasAbility(user, "ILLUMINATE")
            || BmHasAbility(user, "MINDSEYE");
        int const accStage = std::clamp(user.stages[5] - (ignoreEva ? 0 : target.stages[6]), -6, 6);
        float aMul = BmAccStageMul(static_cast<int8>(accStage));
        aMul *= BmAccuracyAbilityMul(user, target);
        aMul *= BmEvasionWeatherMul(target, *ctx.enc, user);
        int32 chance = static_cast<int32>(acc * aMul);
        if (chance < 1)
            chance = 1;
        if (urand(1, 100) > chance)
        {
            BmMsg(ctx, user.name + "'s attack missed!");
            BmMoveMissed(ctx, user, *mv);
            return;
        }
    }

    bool statusMove = mv->category == "Status" || mv->power <= 0;
    if (statusMove)
    {
        if (BmSnatched(ctx, user, target, *mv))
            return;
        bool const aimedAtFoe = mv->target != "User" && mv->target != "UserSide" && mv->target != "UserAndAllies"
            && mv->target != "BothSides" && mv->target != "FoeSide" && !mv->target.empty() && user.side != target.side;
        if (aimedAtFoe && (target.magicCoat || BmHasAbility(target, "MAGICBOUNCE")))
        {
            target.magicCoat = false;
            BmMsg(ctx, mv->name + " was bounced back by " + target.name + "!");
            BmApplyFunctionCode(ctx, target, user, *mv, 0, false, false);
            return;
        }
        if (aimedAtFoe && BmHasAbility(target, "GOODASGOLD"))
        {
            BmMsg(ctx, "It doesn't affect " + target.name + "...");
            return;
        }
        if (aimedAtFoe && target.substitute > 0 && !BmMoveHasFlag(*mv, "BypassSubstitute")
            && !BmHasAbility(user, "INFILTRATOR"))
        {
            BmMsg(ctx, "But it failed!");
            return;
        }
        if (mv->functionCode.empty() || mv->functionCode == "None")
        {
            BmMsg(ctx, "But it failed!");
            return;
        }
        if (!BmApplyFunctionCode(ctx, user, target, *mv, 0, false, false))
            BmMsg(ctx, "But it failed!");
        else
        {
            done.ok = true;
            BmAfterMoveUsed(ctx, user, target, *mv, 0, 1.f, stagesBefore);
        }
        if (BmIsRechargeMove(*mv))
            user.mustRecharge = true;
        return;
    }

    float typeEff = BmTypeEff(ctx, user, target, mv->type);
    if (mv->functionCode == "EffectivenessIncludesFlyingType")
        typeEff *= BmTypeEff(ctx, user, target, "FLYING");
    if (BmHasAbility(target, "WONDERGUARD") && typeEff <= 1.f)
    {
        BmMsg(ctx, "It doesn't affect " + target.name + "...");
        BmMoveMissed(ctx, user, *mv);
        return;
    }
    if (typeEff == 0.f)
    {
        BmMsg(ctx, "It doesn't affect " + target.name + "...");
        BmMoveMissed(ctx, user, *mv);
        return;
    }

    int32 fixedCheck = 0;
    if (BmFixedDamage(*mv, user, target, fixedCheck) && fixedCheck <= 0)
    {
        BmMsg(ctx, "But it failed!");
        return;
    }

    BmBreakScreens(ctx, target, *mv);
    uint8 hits = BmHitCount(*mv);
    if (hits > 1 && BmHasAbility(user, "SKILLLINK") && mv->functionCode.find("HitTwoToFiveTimes") != std::string::npos)
        hits = 5;
    else if (hits > 1 && BmHeld(user) == "LOADEDDICE" && mv->functionCode.find("HitTwoToFiveTimes") != std::string::npos)
        hits = static_cast<uint8>(urand(4, 5));
    else if (hits == 10 && BmHeld(user) == "LOADEDDICE")
        hits = static_cast<uint8>(urand(4, 10));
    if (mv->functionCode == "HitTwoToFiveTimesOrThreeForAshGreninja" && mv->power == 20)
        hits = 3;
    // A Gem of the move's type powers up its first hit and is used up (not for set-damage moves).
    bool gem = false;
    std::string const& held = BmHeld(user);
    int32 fixedAmount = 0;
    if (held.size() > 3 && held.compare(held.size() - 3, 3, "GEM") == 0 && held.substr(0, held.size() - 3) == mv->type
        && !BmFixedDamage(*mv, user, target, fixedAmount))
    {
        gem = true;
        BmMsg(ctx, "The " + BmItemName(ctx, user.heldItem) + " strengthened " + mv->name + "'s power!");
        BmNoteConsumed(user, user.heldItem);
        user.heldItem.clear();
    }
    // Beat Up and Triple Kick give every hit its own power.
    std::vector<int32> const powers = BmHitPowers(ctx, user, *mv);
    if (!powers.empty())
        hits = static_cast<uint8>(std::min<size_t>(powers.size(), 6));
    int32 total = 0;
    bool anyCrit = false;
    float lastEff = 1.f;
    for (uint8 h = 0; h < hits && !target.fainted && target.hp > 0; ++h)
    {
        bool crit = false;
        float eff = 1.f;
        BattlemonMoveDef hit = *mv;
        if (!powers.empty())
            hit.power = powers[h];
        int32 dmg = BmCalcDamage(ctx, user, target, hit, crit, eff, hits);
        if (gem && h == 0)
            dmg = dmg * 13 / 10;
        lastEff = eff;
        if (crit)
            anyCrit = true;
        // A resist berry takes the edge off one super-effective hit (Ripen: three quarters).
        if (BattlemonHeldItems::ResistBerry(BmHeld(target), mv->type, eff) && !target.nervous && dmg > 0)
        {
            dmg = BmHasAbility(target, "RIPEN") ? dmg / 4 : dmg / 2;
            BmMsg(ctx, target.name + "'s " + BmItemName(ctx, target.heldItem) + " weakened the damage!");
            BmNoteConsumed(target, target.heldItem);
            target.heldItem.clear();
        }
        BmApplyDamage(ctx, target, dmg, &user, mv);
        total += dmg;
    }
    if (hits > 1)
        BmMsg(ctx, "Hit " + std::to_string(uint32(hits)) + " times!");
    if (anyCrit)
        BmMsg(ctx, "A critical hit!");
    if (lastEff > 1.f)
        BmMsg(ctx, "It's super effective!");
    else if (lastEff > 0.f && lastEff < 1.f)
        BmMsg(ctx, "It's not very effective...");

    if (BmHasAbility(user, "SHEERFORCE") && mv->effectChance > 0)
        ;
    else
    {
        int32 chance = mv->effectChance;
        if (BmHasAbility(user, "SERENEGRACE"))
            chance *= 2;
        if (ctx.enc && ctx.enc->sides[user.side & 1].rainbow)
            chance *= 2;
        bool applyAdd = chance <= 0 || urand(1, 100) <= static_cast<uint32>(std::min(chance, 100));
        if ((BmHasAbility(target, "SHIELDDUST") || BmHeld(target) == "COVERTCLOAK") && chance > 0)
            applyAdd = false;
        if (applyAdd)
            BmApplyFunctionCode(ctx, user, target, *mv, total, target.fainted, chance > 0);
    }

    float recoil = BmRecoilFraction(*mv);
    if (recoil > 0.f && total > 0 && !BmHasAbility(user, "ROCKHEAD") && !BmHasAbility(user, "MAGICGUARD"))
    {
        int32 rd = std::max(1, static_cast<int32>(total * recoil));
        BmApplyDamage(ctx, user, rd, nullptr, nullptr);
        BmMsg(ctx, user.name + " is damaged by recoil!");
    }

    if (total > 0 && !user.fainted && !BmHasAbility(user, "MAGICGUARD"))
    {
        int32 const orb = BattlemonHeldItems::LifeOrbRecoil(BmHeld(user), user.maxHp);
        if (orb > 0)
        {
            BmApplyDamage(ctx, user, orb, nullptr, nullptr);
            BmMsg(ctx, user.name + " lost some of its HP!");
        }
    }

    if (user.laserFocus && total > 0)
        user.laserFocus = false;
    if (mv->functionCode == "UserFaintsFixedDamageUserHP")
    {
        user.hp = 0;
        user.fainted = true;
    }

    if (mv->type == "FIRE" && target.status == BmStatus::FRZ)
    {
        target.status = BmStatus::None;
        BmMsg(ctx, target.name + " thawed out!");
    }

    BmOnBeingHit(ctx, user, target, *mv);
    if (total > 0)
        BmAbilityAfterHit(ctx, user, target, *mv, total, anyCrit, target.fainted);
    done.ok = true;
    BmAfterMoveUsed(ctx, user, target, *mv, total, lastEff, stagesBefore);
    BmHeldItemCheck(ctx, target);
    BmHeldItemCheck(ctx, user);

    if (BmIsRechargeMove(*mv))
        user.mustRecharge = true;
}

// What a battler does with its turn: the slot of the move to use (or none), and whether it is a fresh choice that
// costs PP. Covers charging moves, locked moves (Outrage), Truant, Taunt, Torment, Encore and Disable.
BmActionPlan BmBeginAction(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& foe, BattlemonSlot* slot,
                           BattlemonSlot& scratch)
{
    BmActionPlan plan;
    user.destinyBond = false;
    user.grudge = false;
    user.glaiveRush = false; // Glaive Rush's opening lasts until the user acts again
    if (user.charging)
    {
        scratch.def = ctx.mgr ? ctx.mgr->GetMove(user.chargeMove) : nullptr;
        if (!scratch.def && slot)
            scratch.def = slot->def;
        if (!scratch.def)
            return plan;
        scratch.pp = scratch.maxPp = 1;
        plan.slot = &scratch;
        plan.spendPp = false;
        plan.continuing = true;
        plan.ok = true;
        return plan;
    }
    if (!BmCanAct(ctx, user, foe))
        return plan;
    // Outrage, Thrash and Petal Dance carry on by themselves.
    if (!user.lockedMove.empty() && ctx.mgr)
    {
        if (BattlemonMoveDef const* def = ctx.mgr->GetMove(user.lockedMove))
        {
            scratch.def = def;
            scratch.pp = scratch.maxPp = 1;
            plan.slot = &scratch;
            plan.spendPp = false;
            plan.continuing = true;
            plan.ok = true;
            return plan;
        }
        user.lockedMove.clear();
    }
    if (!slot || !slot->def)
        return plan;
    if (BmHasAbility(user, "TRUANT"))
    {
        if (user.truantSkip)
        {
            user.truantSkip = false;
            BmMsg(ctx, user.name + " is loafing around!");
            return plan;
        }
        user.truantSkip = true;
    }
    // Obedience, as in the main games: a Pokemon above its trainer's badge cap obeys only when
    // random(0..255) * (level + cap) / 256 is below the cap, so the further above it is, the less it listens.
    if (user.obeyCap && user.level > user.obeyCap
        && urand(0, 255) * (user.level + user.obeyCap) / 256 >= user.obeyCap)
    {
        BmMsg(ctx, user.name + (urand(0, 1) ? " is loafing around!" : " won't obey!"));
        return plan;
    }
    if (!BmPrepareMove(ctx, user, slot))
        return plan;
    plan.slot = slot;
    plan.ok = true;
    return plan;
}

void BmRunSingleAction(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonSlot* slot, bool isPlayer)
{
    BattlemonSlot scratch;
    BmActionPlan const plan = BmBeginAction(ctx, user, target, slot, scratch);
    if (!plan.ok)
        return;
    if (plan.spendPp)
    {
        if (plan.slot->pp > 0)
            --plan.slot->pp;
        BmLeppaCheck(ctx, user, *plan.slot);
        // A Choice item locks the holder into the first move it uses, until it leaves the field.
        if (BattlemonHeldItems::IsChoice(user.heldItem) && user.choiceMove.empty())
            user.choiceMove = plan.slot->def->internalName;
    }
    BmExecuteMove(ctx, user, target, *plan.slot, isPlayer);
    BmAfterAction(ctx, user, *plan.slot->def);
}
