#include "BattlemonBattle.h"
#include "BattlemonMgr.h"
#include "BattlemonStatRules.h"

#include "Random.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <vector>

bool BmIsProtectMove(BattlemonMoveDef const& move)
{
    // Wide Guard, Quick Guard, Mat Block and Crafty Shield guard the side instead (BmApplyFieldMove).
    return move.functionCode.find("ProtectUser") != std::string::npos
        && move.functionCode.find("ProtectUserSide") == std::string::npos;
}

bool BmIsOHKOMove(BattlemonMoveDef const& move)
{
    return move.functionCode.find("OHKO") != std::string::npos;
}

bool BmIsTwoTurnMove(BattlemonMoveDef const& move)
{
    return move.functionCode.find("TwoTurnAttack") != std::string::npos
        || move.functionCode == "TwoTurnAttackOneTurnInSun";
}

bool BmIsRechargeMove(BattlemonMoveDef const& move)
{
    return move.functionCode == "AttackAndSkipNextTurn";
}

bool BmDrainsHalf(BattlemonMoveDef const& move)
{
    return move.functionCode.find("HealUserByHalfOfDamageDone") != std::string::npos;
}

uint8 BmHitCount(BattlemonMoveDef const& move)
{
    std::string const& c = move.functionCode;
    if (c.find("HitTwoToFiveTimes") != std::string::npos)
    {
        uint32 r = urand(1, 100);
        if (r <= 35)
            return 2;
        if (r <= 70)
            return 3;
        if (r <= 85)
            return 4;
        return 5;
    }
    if (c == "HitTenTimes")
        return 10; // Population Bomb
    if (c.find("HitTwoTimes") != std::string::npos || c.find("HitThreeTimes") != std::string::npos)
        return c.find("HitThreeTimes") != std::string::npos ? 3 : 2;
    return 1;
}

float BmRecoilFraction(BattlemonMoveDef const& move)
{
    std::string const& c = move.functionCode;
    if (c.find("RecoilHalfOfDamageDealt") != std::string::npos)
        return 0.5f;
    if (c.find("RecoilThirdOfDamageDealt") != std::string::npos)
        return 1.f / 3.f;
    if (c.find("RecoilQuarterOfDamageDealt") != std::string::npos
        || c.find("Recoil1/4") != std::string::npos)
        return 0.25f;
    if (c.find("Recoil") != std::string::npos && c.find("Damage") != std::string::npos)
        return 0.25f;
    return 0.f;
}

namespace
{
    int8 DigitAtEnd(std::string const& s)
    {
        if (s.empty())
            return 1;
        char c = s.back();
        if (c >= '1' && c <= '6')
            return static_cast<int8>(c - '0');
        return 1;
    }

    bool StartsWith(std::string const& s, char const* p)
    {
        size_t n = std::strlen(p);
        return s.size() >= n && s.compare(0, n, p) == 0;
    }

    std::vector<BmStat> ParseStats(std::string body)
    {
        std::vector<BmStat> out;
        auto eat = [&](char const* tok, BmStat st) -> bool {
            size_t n = std::strlen(tok);
            if (body.size() >= n && body.compare(0, n, tok) == 0)
            {
                out.push_back(st);
                body.erase(0, n);
                return true;
            }
            return false;
        };
        while (!body.empty())
        {
            if (StartsWith(body, "MainStats"))
            {
                out.push_back(BmStat::Atk);
                out.push_back(BmStat::Def);
                out.push_back(BmStat::Spa);
                out.push_back(BmStat::Spd);
                out.push_back(BmStat::Spe);
                body.erase(0, 9);
                continue;
            }
            if (eat("SpAtk", BmStat::Spa) || eat("SpDef", BmStat::Spd) || eat("Attack", BmStat::Atk)
                || eat("Defense", BmStat::Def) || eat("Speed", BmStat::Spe) || eat("Accuracy", BmStat::Acc)
                || eat("Evasion", BmStat::Eva) || eat("Eva", BmStat::Eva)
                || eat("Atk", BmStat::Atk) || eat("Def", BmStat::Def) || eat("Acc", BmStat::Acc)
                || eat("Spe", BmStat::Spe) || eat("Spa", BmStat::Spa) || eat("Spd", BmStat::Spe))
                continue;
            body.erase(0, 1);
        }
        return out;
    }

    // A code can hold several raise/lower segments, e.g. LowerUserDefSpDef1RaiseUserAtkSpAtkSpd2. Each segment is
    // its stat names followed by the number of stages; anything after the digit is another effect's name.
    bool TryStatCode(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, std::string const& code)
    {
        static char const* const KEYS[] = { "RaiseTarget", "LowerTarget", "RaiseUser", "LowerUser", "RaiseAllies" };
        struct Hit { size_t pos; int key; };
        std::vector<Hit> hits;
        for (int k = 0; k < 5; ++k)
            for (size_t at = code.find(KEYS[k]); at != std::string::npos; at = code.find(KEYS[k], at + 1))
                hits.push_back({ at, k });
        if (hits.empty())
            return false;
        std::sort(hits.begin(), hits.end(), [](Hit const& x, Hit const& y) { return x.pos < y.pos; });
        bool any = false;
        for (size_t i = 0; i < hits.size(); ++i)
        {
            size_t const start = hits[i].pos + std::strlen(KEYS[hits[i].key]);
            size_t const end = i + 1 < hits.size() ? hits[i + 1].pos : code.size();
            std::string rest = code.substr(start, end - start);
            if (rest.find("IfUserStats") != std::string::npos)
                continue;
            size_t digit = rest.find_first_of("0123456789");
            int8 mag = 1;
            if (digit != std::string::npos)
            {
                mag = static_cast<int8>(rest[digit] - '0');
                rest.erase(digit);
            }
            auto stats = ParseStats(rest);
            if (stats.empty())
                continue;
            bool const onUser = hits[i].key >= 2;
            int const sign = hits[i].key % 2 == 0 ? 1 : -1;
            BattlemonBattler& who = onUser ? user : target;
            for (BmStat st : stats)
                BmChangeStage(ctx, who, &user, st, static_cast<int8>(sign * mag), onUser);
            any = true;
        }
        return any;
    }

    void ClearStages(BattlemonBattler& b)
    {
        for (int8& s : b.stages)
            s = 0;
    }

    // Moves that copy, swap, steal or reset stat stages, set crit stages, or rewrite stats. True when handled.
    bool TryStatSpecial(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, std::string const& c)
    {
        if (c == "ResetAllBattlersStatStages")
        {
            ClearStages(user);
            ClearStages(target);
            if (ctx.enc)
                for (BattlemonBattler* b : ctx.enc->actives)
                    if (b)
                        ClearStages(*b);
            BmMsg(ctx, "All stat changes were eliminated!");
            return true;
        }
        if (c == "ResetTargetStatStages")
        {
            ClearStages(target);
            BmMsg(ctx, target.name + "'s stat changes were removed!");
            return true;
        }
        if (c == "UserCopyTargetStatStages")
        {
            std::copy(target.stages, target.stages + 7, user.stages);
            BmMsg(ctx, user.name + " copied " + target.name + "'s stat changes!");
            return true;
        }
        if (c == "InvertTargetStatStages")
        {
            for (int8& s : target.stages)
                s = static_cast<int8>(-s);
            BmMsg(ctx, target.name + "'s stat changes were turned upside down!");
            return true;
        }
        if (c == "UserTargetSwapStatStages")
        {
            std::swap_ranges(user.stages, user.stages + 7, target.stages);
            BmMsg(ctx, user.name + " switched all stat changes with " + target.name + "!");
            return true;
        }
        if (c == "UserTargetSwapAtkSpAtkStages")
        {
            std::swap(user.stages[0], target.stages[0]);
            std::swap(user.stages[2], target.stages[2]);
            BmMsg(ctx, user.name + " switched its offensive stat changes with " + target.name + "!");
            return true;
        }
        if (c == "UserTargetSwapDefSpDefStages")
        {
            std::swap(user.stages[1], target.stages[1]);
            std::swap(user.stages[3], target.stages[3]);
            BmMsg(ctx, user.name + " switched its defensive stat changes with " + target.name + "!");
            return true;
        }
        if (c == "UserStealTargetPositiveStatStages")
        {
            bool took = false;
            for (int i = 0; i < 7; ++i)
                if (target.stages[i] > 0)
                {
                    user.stages[i] = static_cast<int8>(std::min(6, user.stages[i] + target.stages[i]));
                    target.stages[i] = 0;
                    took = true;
                }
            if (took)
                BmMsg(ctx, user.name + " stole " + target.name + "'s stat boosts!");
            return true;
        }
        if (c == "MaxUserAttackLoseHalfOfTotalHP")
        {
            if (user.hp <= user.maxHp / 2 || user.stages[0] >= 6)
                return false;
            BmApplyDamage(ctx, user, user.maxHp / 2, nullptr, nullptr);
            user.stages[0] = 6;
            BmMsg(ctx, user.name + " cut its own HP and maximized its Attack!");
            return true;
        }
        if (c == "RaiseUserMainStats1LoseThirdOfTotalHP")
        {
            if (user.hp <= user.maxHp / 3)
                return false;
            BmApplyDamage(ctx, user, user.maxHp / 3, nullptr, nullptr);
            for (BmStat st : { BmStat::Atk, BmStat::Def, BmStat::Spa, BmStat::Spd, BmStat::Spe })
                BmChangeStage(ctx, user, &user, st, 1, true);
            return true;
        }
        if (c == "RaiseUserCriticalHitRate2")
        {
            if (user.focusEnergy)
                return false;
            user.focusEnergy = true;
            BmMsg(ctx, user.name + " is getting pumped!");
            return true;
        }
        if (c == "EnsureNextCriticalHit")
        {
            user.laserFocus = true;
            BmMsg(ctx, user.name + " concentrated intensely!");
            return true;
        }
        if (c == "RaiseTargetRandomStat2")
        {
            std::vector<BmStat> open;
            for (int i = 0; i < 7; ++i)
                if (user.stages[i] < 6)
                    open.push_back(static_cast<BmStat>(i));
            if (open.empty())
                return false;
            BmChangeStage(ctx, user, &user, open[urand(0, static_cast<uint32>(open.size() - 1))], 2, true);
            return true;
        }
        if (c == "UserSwapBaseAtkDef")
        {
            std::swap(user.atk, user.def);
            BmMsg(ctx, user.name + " switched its Attack and Defense!");
            return true;
        }
        if (c == "UserTargetSwapBaseSpeed")
        {
            std::swap(user.spe, target.spe);
            BmMsg(ctx, user.name + " switched Speed with " + target.name + "!");
            return true;
        }
        if (c == "UserTargetAverageBaseAtkSpAtk")
        {
            user.atk = target.atk = (user.atk + target.atk) / 2;
            user.spa = target.spa = (user.spa + target.spa) / 2;
            BmMsg(ctx, user.name + " shared its power with " + target.name + "!");
            return true;
        }
        if (c == "UserTargetAverageBaseDefSpDef")
        {
            user.def = target.def = (user.def + target.def) / 2;
            user.spd = target.spd = (user.spd + target.spd) / 2;
            BmMsg(ctx, user.name + " shared its guard with " + target.name + "!");
            return true;
        }
        if (c == "UserTargetAverageHP")
        {
            int32 const avg = (user.hp + target.hp) / 2;
            user.hp = std::min(user.maxHp, avg);
            target.hp = std::min(target.maxHp, avg);
            BmMsg(ctx, "The battlers shared their pain!");
            return true;
        }
        return false;
    }

    bool TryStatusCode(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, std::string const& code)
    {
        bool matched = false;
        if (code.find("SleepTargetNextTurn") != std::string::npos)
        {
            if (target.yawn == 0 && !BmStatusImmune(target, BmStatus::SLP) && target.status == BmStatus::None)
            {
                target.yawn = 2;
                BmMsg(ctx, user.name + " made " + target.name + " drowsy!");
            }
            return true;
        }
        if (code.find("SleepTarget") != std::string::npos)
        {
            matched = true;
            BmTryStatus(ctx, target, &user, BmStatus::SLP, true);
        }
        if (code.find("BadPoisonTarget") != std::string::npos)
        {
            matched = true;
            BmTryStatus(ctx, target, &user, BmStatus::TOX, true);
        }
        else if (code.find("PoisonTarget") != std::string::npos)
        {
            matched = true;
            BmTryStatus(ctx, target, &user, BmStatus::PSN, true);
        }
        if (code.find("BurnTarget") != std::string::npos)
        {
            matched = true;
            BmTryStatus(ctx, target, &user, BmStatus::BRN, true);
        }
        if (code.find("ParalyzeTarget") != std::string::npos)
        {
            matched = true;
            BmTryStatus(ctx, target, &user, BmStatus::PAR, true);
        }
        if (code.find("FreezeTarget") != std::string::npos)
        {
            matched = true;
            BmTryStatus(ctx, target, &user, BmStatus::FRZ, true);
        }
        if (code.find("ConfuseTarget") != std::string::npos)
        {
            matched = true;
            if (!BmHasAbility(target, "OWNTEMPO") && target.confuseTurns == 0)
            {
                target.confuseTurns = static_cast<uint8>(urand(2, 5));
                BmMsg(ctx, target.name + " became confused!");
            }
        }
        if (code.find("FlinchTarget") != std::string::npos)
        {
            matched = true;
            if (!BmHasAbility(target, "INNERFOCUS"))
                target.flinch = true;
        }
        return matched;
    }
}

bool BmApplyFunctionCode(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target,
                         BattlemonMoveDef const& move, int32 damage, bool targetFainted, bool additional)
{
    std::string const& c = move.functionCode;
    if (c.empty() || c == "None")
        return false;

    bool did = false;
    if (c.find("IfTargetFaints") != std::string::npos)
    {
        if (targetFainted)
            did = TryStatCode(ctx, user, target, c);
        return did;
    }
    if (BmApplyFieldMove(ctx, user, target, move, damage, targetFainted))
        return true;
    if (BmApplySwitchItemMove(ctx, user, target, move, damage, targetFainted))
        return true;
    if (BmApplyExtraMove(ctx, user, target, move, damage, targetFainted))
        return true;
    if (TryStatSpecial(ctx, user, target, c))
        return true;
    if (c.find("LowerUserWeight") != std::string::npos)
        user.weightShift -= 100.f; // Autotomize: the Speed boost below is handled with the other stat codes

    if (BmDrainsHalf(move) && damage > 0 && !user.healBlock)
    {
        int32 heal = std::max(1, damage / 2);
        if (BmHeld(user) == "BIGROOT")
            heal = heal * 13 / 10;
        user.hp = std::min(user.maxHp, user.hp + heal);
        BmMsg(ctx, user.name + " restored HP!");
        did = true;
    }
    if (c == "HealUserHalfOfTotalHP")
    {
        int32 heal = std::max(1, user.maxHp / 2);
        user.hp = std::min(user.maxHp, user.hp + heal);
        BmMsg(ctx, user.name + " restored HP!");
        return true;
    }
    if (c == "HealUserDependingOnWeather")
    {
        int32 denom = 2;
        if (ctx.enc && !BmWeatherSuppressed(*ctx.enc, user, target))
        {
            if (ctx.enc->weather == BmWeather::Rain || ctx.enc->weather == BmWeather::Sand
                || ctx.enc->weather == BmWeather::Hail)
                denom = 4;
        }
        int32 heal = std::max(1, user.maxHp / denom);
        if (ctx.enc && !BmWeatherSuppressed(*ctx.enc, user, target) && ctx.enc->weather == BmWeather::Sun)
            heal = std::max(1, user.maxHp * 2 / 3);
        user.hp = std::min(user.maxHp, user.hp + heal);
        BmMsg(ctx, user.name + " restored HP!");
        return true;
    }

    if (c.find("StartRain") != std::string::npos)
    {
        BmSetWeather(ctx, BmWeather::Rain, 5, &user);
        did = true;
    }
    else if (c.find("StartSun") != std::string::npos || c.find("StartSunny") != std::string::npos)
    {
        BmSetWeather(ctx, BmWeather::Sun, 5, &user);
        did = true;
    }
    else if (c.find("StartSandstorm") != std::string::npos)
    {
        BmSetWeather(ctx, BmWeather::Sand, 5, &user);
        did = true;
    }
    else if (c.find("StartHail") != std::string::npos || c.find("StartSnow") != std::string::npos)
    {
        BmSetWeather(ctx, BmWeather::Hail, 5, &user);
        did = true;
    }

    if (c == "SwitchOutUserDamagingMove")
    {
        ctx.uturn = true;
        ctx.uturnBy = &user;
        did = true;
    }

    if (c.find("ChargeRaise") == std::string::npos && TryStatCode(ctx, user, target, c))
        did = true;
    if (TryStatusCode(ctx, user, target, c))
        did = true;
    (void)additional;
    return did;
}

namespace
{
int PositiveStagesOf(BattlemonBattler const& b)
{
    int n = 0;
    for (int8 s : b.stages)
        n += std::max<int>(0, s);
    return n;
}

// Battle weight in kg: the species weight, Autotomize's loss, Heavy Metal and Light Metal.
float WeightOf(BattlemonBattler const& b)
{
    float kg = (b.species ? b.species->weight * BattlemonStats::WeightMul(b.ind) : 1.0f) + b.weightShift;
    if (BmHasAbility(b, "HEAVYMETAL"))
        kg *= 2.0f;
    if (BmHasAbility(b, "LIGHTMETAL"))
        kg *= 0.5f;
    return std::max(0.1f, kg);
}
} // namespace

bool BmFixedDamage(BattlemonMoveDef const& move, BattlemonBattler const& user, BattlemonBattler const& target,
                   int32& out)
{
    std::string const& c = move.functionCode;
    if (c == "FixedDamage20")
        out = 20;
    else if (c == "FixedDamage40")
        out = 40;
    else if (c == "FixedDamageUserLevel")
        out = static_cast<int32>(user.level);
    else if (c == "FixedDamageUserLevelRandom")
        out = std::max<int32>(1, static_cast<int32>(user.level) * static_cast<int32>(urand(50, 150)) / 100);
    else if (c == "FixedDamageHalfTargetHP")
        out = std::max(1, target.hp / 2);
    else if (c == "LowerTargetHPToUserHP")
        out = std::max(0, target.hp - user.hp);
    else if (c == "UserFaintsFixedDamageUserHP")
        out = user.hp;
    else if (c == "CounterPhysicalDamage")
        out = user.lastHitPhysical ? user.lastHitDamage * 2 : 0;
    else if (c == "CounterSpecialDamage")
        out = !user.lastHitPhysical ? user.lastHitDamage * 2 : 0;
    else if (c == "CounterDamagePlusHalf")
        out = user.lastHitDamage * 3 / 2;
    else
        return false;
    return true;
}

BattlemonMoveDef BmResolveMove(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target,
                               BattlemonMoveDef const& move)
{
    BattlemonMoveDef m = move;
    std::string const& c = move.functionCode;
    namespace R = BattlemonStatRules;
    if (c == "TypeDependsOnUserIVs")
        m.type = R::HiddenPowerType(user.ind.iv);
    else if (c == "TypeIsUserFirstType")
        m.type = BmType1(user);
    else if (c == "TypeAndPowerDependOnWeather" && ctx.enc && !BmWeatherSuppressed(*ctx.enc, user, target))
    {
        BmWeather const w = ctx.enc->weather;
        if (w != BmWeather::None)
        {
            m.power = 100;
            m.type = w == BmWeather::Rain ? "WATER" : w == BmWeather::Sun ? "FIRE" : w == BmWeather::Sand ? "ROCK" : "ICE";
        }
    }
    else if (c == "PowerHigherWithUserHP")
        m.power = R::PowerFromUserHp(150, user.hp, user.maxHp);
    // Item moves: Fling hits as hard as its item is heavy, Knock Off hits harder at a target that has an item to lose.
    else if (c == "ThrowUserItemAtTarget")
        m.power = BmFlingPower(user.heldItem);
    else if (c == "RemoveTargetItem" && !target.heldItem.empty())
        m.power = m.power * 3 / 2;
    // Pursuit doubles against a Pokemon that is switching out (the engine strikes before the switch).
    else if (c == "PursueSwitchingFoe" && ctx.pursuit)
        m.power *= 2;
    else if (c == "PowerLowerWithUserHP")
        m.power = R::PowerFlail(user.hp, user.maxHp);
    else if (c == "PowerHigherWithTargetHP")
        m.power = R::PowerFromTargetHp(target.hp, target.maxHp);
    else if (c == "PowerHigherWithUserPositiveStatStages")
        m.power = R::PowerStoredPower(PositiveStagesOf(user));
    else if (c == "PowerHigherWithTargetPositiveStatStages")
        m.power = R::PowerPunishment(PositiveStagesOf(target));
    else if (c == "PowerHigherWithUserFasterThanTarget" && ctx.enc)
        m.power = R::PowerElectroBall(BmEffectiveSpeed(user, *ctx.enc), BmEffectiveSpeed(target, *ctx.enc));
    else if (c == "PowerHigherWithTargetFasterThanUser" && ctx.enc)
        m.power = R::PowerGyroBall(BmEffectiveSpeed(user, *ctx.enc), BmEffectiveSpeed(target, *ctx.enc));
    else if (c == "PowerHigherWithTargetWeight")
        m.power = R::PowerFromTargetWeight(WeightOf(target));
    else if (c == "PowerHigherWithUserHeavierThanTarget")
        m.power = R::PowerFromWeightRatio(WeightOf(user), WeightOf(target));
    else if (c == "PowerHigherWithUserHappiness")
        m.power = R::PowerReturn(user.ind.friendship);
    else if (c == "PowerLowerWithUserHappiness")
        m.power = R::PowerFrustration(user.ind.friendship);
    else if (c == "DoublePowerIfTargetStatusProblem" && target.status != BmStatus::None)
        m.power *= 2;
    else if (c == "DoublePowerIfTargetActed" && target.actedThisTurn)
        m.power *= 2;
    else if (c == "DoublePowerIfTargetNotActed" && !target.actedThisTurn)
        m.power *= 2;
    else if (c == "DoublePowerIfTargetLostHPThisTurn" && target.lastHitDamage > 0)
        m.power *= 2;
    else if (c == "DoublePowerIfUserLostHPThisTurn" && user.lastHitDamage > 0)
        m.power *= 2;
    else if (c == "DoublePowerIfTargetAsleepCureTarget" && target.status == BmStatus::SLP)
        m.power *= 2;
    else if (c == "DoublePowerIfTargetParalyzedCureTarget" && target.status == BmStatus::PAR)
        m.power *= 2;
    else if (c == "PowerDependsOnUserStockpile")
        m.power = std::max(1, 100 * user.stockpile);
    else if (c == "PowerHigherWithConsecutiveUse")
        m.power = std::min(160, m.power << user.streak);
    else if (c == "PowerHigherWithConsecutiveUseOnUserSide")
        m.power = m.power * (1 + std::min<int>(user.streak, 4));
    else if (c == "DoublePowerIfTargetPoisoned" && (target.status == BmStatus::PSN || target.status == BmStatus::TOX))
        m.power *= 2;
    else if (c == "DoublePowerIfUserPoisonedBurnedParalyzed"
             && (user.status == BmStatus::PSN || user.status == BmStatus::TOX || user.status == BmStatus::BRN
                 || user.status == BmStatus::PAR))
        m.power *= 2;
    else if (c == "DoublePowerIfTargetHPLessThanHalf" && target.hp * 2 <= target.maxHp)
        m.power *= 2;
    else if (c == "DoublePowerIfUserHasNoItem" && user.heldItem.empty())
        m.power *= 2;
    BmResolveExtra(ctx, user, target, m);
    // Pixilate, Aerilate, Refrigerate, Galvanize and Normalize change a move's type and add a little power.
    std::string const abilityType = BmAbilityMoveType(user, m);
    if (abilityType != m.type)
    {
        bool const pump = BmHasAbility(user, "PIXILATE") || BmHasAbility(user, "REFRIGERATE")
            || BmHasAbility(user, "AERILATE") || BmHasAbility(user, "GALVANIZE") || BmHasAbility(user, "NORMALIZE");
        if (pump && m.power > 0)
            m.power = m.power * 6 / 5;
        m.type = abilityType;
    }
    return m;
}
