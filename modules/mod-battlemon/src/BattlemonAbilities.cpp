#include "BattlemonBattle.h"
#include "BattlemonHeldItems.h"
#include "BattlemonMgr.h"

#include "Player.h"
#include "Random.h"

#include <algorithm>
#include <cstring>
#include <vector>

bool BmHasAbility(BattlemonBattler const& b, char const* id)
{
    bool const shielded = b.heldItem == "ABILITYSHIELD"; // raw item: BmHeld itself asks about Klutz
    return (shielded || (!b.abilitySuppressed && !b.gassed)) && !b.ability.empty() && b.ability == id;
}

bool BmMoveHasFlag(BattlemonMoveDef const& m, char const* flag)
{
    if (m.flags.empty() || !flag)
        return false;
    std::string const& f = m.flags;
    size_t start = 0;
    size_t n = std::strlen(flag);
    while (start <= f.size())
    {
        size_t comma = f.find(',', start);
        size_t len = (comma == std::string::npos ? f.size() : comma) - start;
        while (len && f[start] == ' ')
        {
            ++start;
            --len;
        }
        if (len == n && f.compare(start, len, flag) == 0)
            return true;
        if (comma == std::string::npos)
            break;
        start = comma + 1;
    }
    return false;
}

bool BmHasType(BattlemonBattler const& b, char const* type)
{
    if (!type)
        return false;
    return BmType1(b) == type || BmType2(b) == type || (!b.addedType.empty() && b.addedType == type);
}

std::string BmType1(BattlemonBattler const& b)
{
    if (b.typeOverridden)
        return b.typeOverride1;
    if (b.mega)
        return b.megaType1;
    return b.species ? b.species->type1 : "";
}

std::string BmType2(BattlemonBattler const& b)
{
    if (b.typeOverridden)
        return b.typeOverride2;
    if (b.mega)
        return b.megaType2;
    return b.species ? b.species->type2 : "";
}

// Slot 0/1/2 = ability1/ability2/hidden; a slot the species lacks falls back to ability1.
std::string BmPickAbility(BattlemonSpecies const* s, uint8 slot)
{
    if (!s)
        return "";
    if (slot == 1 && !s->ability2.empty())
        return s->ability2;
    if (slot == 2 && !s->hiddenAbility.empty())
        return s->hiddenAbility;
    return s->ability1;
}

void BmResetStages(BattlemonBattler& b)
{
    for (int i = 0; i < 7; ++i)
        b.stages[i] = 0;
    b.focusEnergy = false;
    b.laserFocus = false;
    b.weightShift = 0.f;
}

void BmInitBattler(BattlemonBattler& b)
{
    b.ability = BmPickAbility(b.species, b.ind.abilitySlot);
    b.status = BmStatus::None;
    b.statusTurns = 0;
    b.confuseTurns = 0;
    b.flinch = false;
    BmResetStages(b);
    b.protectThisTurn = false;
    b.protectLastTurn = false;
    b.charging = false;
    b.chargeMove.clear();
    b.semiInvuln = false;
    b.mustRecharge = false;
    b.flashFire = false;
    b.yawn = 0;
    b.typeOverridden = false;
    b.typeOverride1.clear();
    b.typeOverride2.clear();
    b.hadItem = !b.heldItem.empty();
    b.disguiseBroken = false;
    BmClearVolatiles(b);
}

bool BmStatusImmune(BattlemonBattler const& b, BmStatus st)
{
    if (BmHasAbility(b, "PURIFYINGSALT") || BmHasAbility(b, "COMATOSE"))
        return true;
    // Minior's Meteor Form (Shields Down above half HP) shrugs off every status.
    if (BmHasAbility(b, "SHIELDSDOWN") && !b.formChanged)
        return true;
    if (st == BmStatus::BRN && (BmHasAbility(b, "THERMALEXCHANGE") || BmHasAbility(b, "WATERBUBBLE")))
        return true;
    if (st == BmStatus::SLP && BmHasAbility(b, "SWEETVEIL"))
        return true;
    if ((st == BmStatus::PSN || st == BmStatus::TOX) && BmHasAbility(b, "PASTELVEIL"))
        return true;
    switch (st)
    {
        case BmStatus::PAR:
            return BmHasAbility(b, "LIMBER") || BmHasType(b, "ELECTRIC");
        case BmStatus::SLP:
            return BmHasAbility(b, "INSOMNIA") || BmHasAbility(b, "VITALSPIRIT");
        case BmStatus::PSN:
        case BmStatus::TOX:
            return BmHasAbility(b, "IMMUNITY") || BmHasType(b, "POISON") || BmHasType(b, "STEEL");
        case BmStatus::BRN:
            return BmHasAbility(b, "WATERVEIL") || BmHasType(b, "FIRE");
        case BmStatus::FRZ:
            return BmHasAbility(b, "MAGMAARMOR") || BmHasType(b, "ICE");
        default:
            return false;
    }
}

bool BmStatLossBlocked(BattlemonBattler const& target, BattlemonBattler const* source)
{
    if (source == &target)
        return false;
    return BmHasAbility(target, "CLEARBODY") || BmHasAbility(target, "FULLMETALBODY") || BmHeld(target) == "CLEARAMULET"
        || BmHasAbility(target, "WHITESMOKE") || (BmHasAbility(target, "FLOWERVEIL") && BmHasType(target, "GRASS"));
}

float BmSpeedWeatherMul(BattlemonBattler const& b, BattlemonEncounter const& enc)
{
    if (enc.weather == BmWeather::None)
        return 1.f;
    if (BmHasAbility(b, "AIRLOCK") || BmHasAbility(b, "CLOUDNINE"))
        return 1.f;
    // foe weather suppression checked by caller via enc still applying; Air Lock on either side
    if (enc.weather == BmWeather::Rain)
    {
        if (BmHasAbility(b, "SWIFTSWIM"))
            return 2.f;
    }
    else if (enc.weather == BmWeather::Sun)
    {
        if (BmHasAbility(b, "CHLOROPHYLL"))
            return 2.f;
    }
    else if (enc.weather == BmWeather::Sand)
    {
        if (BmHasAbility(b, "SANDRUSH"))
            return 2.f;
    }
    else if (enc.weather == BmWeather::Hail)
    {
        if (BmHasAbility(b, "SLUSHRUSH"))
            return 2.f;
    }
    return 1.f;
}

bool BmWeatherSuppressed(BattlemonEncounter const& enc, BattlemonBattler const& a, BattlemonBattler const& b)
{
    (void)enc;
    return BmHasAbility(a, "AIRLOCK") || BmHasAbility(a, "CLOUDNINE")
        || BmHasAbility(b, "AIRLOCK") || BmHasAbility(b, "CLOUDNINE");
}

float BmAccuracyAbilityMul(BattlemonBattler const& user, BattlemonBattler const& target)
{
    if (BmHasAbility(user, "NOGUARD") || BmHasAbility(target, "NOGUARD"))
        return 1000.f;
    float m = 1.f;
    if (BmHasAbility(user, "VICTORYSTAR"))
        m *= 1.1f;
    if (BmHasAbility(target, "TANGLEDFEET") && target.confuseTurns > 0)
        m *= 0.5f;
    if (BmHasAbility(user, "COMPOUNDEYES"))
        m *= 1.3f;
    if (BmHasAbility(user, "HUSTLE") )
        m *= 0.8f;
    return m;
}

float BmEvasionWeatherMul(BattlemonBattler const& target, BattlemonEncounter const& enc, BattlemonBattler const& other)
{
    if (BmWeatherSuppressed(enc, target, other))
        return 1.f;
    if (enc.weather == BmWeather::Sand && BmHasAbility(target, "SANDVEIL"))
        return 0.8f; // applied to accuracy of attacker
    if (enc.weather == BmWeather::Hail && BmHasAbility(target, "SNOWCLOAK"))
        return 0.8f;
    return 1.f;
}

void BmOnSwitchOut(BattlemonBattler& leaving)
{
    BmOnSwitchOutExtra(leaving);
    if (BmHasAbility(leaving, "REGENERATOR") && leaving.hp > 0)
        leaving.hp = std::min(leaving.maxHp, leaving.hp + leaving.maxHp / 3);
    if (BmHasAbility(leaving, "NATURALCURE"))
    {
        leaving.status = BmStatus::None;
        leaving.statusTurns = 0;
    }
    leaving.flinch = false;
    leaving.protectThisTurn = false;
    leaving.charging = false;
    leaving.chargeMove.clear();
    leaving.choiceMove.clear();
    leaving.semiInvuln = false;
    leaving.mustRecharge = false;
    leaving.yawn = 0;
    BmResetStages(leaving);
    BmClearVolatiles(leaving);
}

void BmOnSwitchIn(BmCtx& ctx, BattlemonBattler& incoming, BattlemonBattler& foe, bool hazards)
{
    if (incoming.fainted || incoming.hp <= 0)
        return;
    incoming.fought = true;
    if (hazards)
        BmApplyHazards(ctx, incoming);
    if (incoming.fainted || incoming.hp <= 0)
        return;
    BmAbilitySwitchInExtra(ctx, incoming, foe);
    if (incoming.fainted || incoming.hp <= 0)
        return;
    if (BmHasAbility(incoming, "INTIMIDATE") && !foe.fainted)
    {
        BmMsg(ctx, incoming.name + "'s Intimidate cuts " + foe.name + "'s Attack!");
        if (BmHasAbility(foe, "GUARDDOG"))
            BmChangeStage(ctx, foe, &foe, BmStat::Atk, 1, true);
        else
            BmChangeStage(ctx, foe, &incoming, BmStat::Atk, -1, false);
        if (BmHeld(foe) == "ADRENALINEORB")
        {
            BmNoteConsumed(foe, foe.heldItem);
            foe.heldItem.clear();
            BmChangeStage(ctx, foe, &foe, BmStat::Spe, 1, true);
        }
    }
    if (BmHasAbility(incoming, "DRIZZLE"))
        BmSetWeather(ctx, BmWeather::Rain, 255, &incoming);
    if (BmHasAbility(incoming, "DROUGHT"))
        BmSetWeather(ctx, BmWeather::Sun, 255, &incoming);
    if (BmHasAbility(incoming, "SANDSTREAM"))
        BmSetWeather(ctx, BmWeather::Sand, 255, &incoming);
    if (BmHasAbility(incoming, "SNOWWARNING"))
        BmSetWeather(ctx, BmWeather::Hail, 255, &incoming);
    if (BmHasAbility(incoming, "TRACE") && !foe.ability.empty() && foe.ability != "TRACE")
    {
        incoming.ability = foe.ability;
        BmMsg(ctx, incoming.name + " traced " + foe.name + "'s " + incoming.ability + "!");
        if (BmHasAbility(incoming, "INTIMIDATE"))
            BmChangeStage(ctx, foe, &incoming, BmStat::Atk, -1, false);
        if (BmHasAbility(incoming, "DRIZZLE"))
            BmSetWeather(ctx, BmWeather::Rain, 255, &incoming);
        if (BmHasAbility(incoming, "DROUGHT"))
            BmSetWeather(ctx, BmWeather::Sun, 255, &incoming);
        if (BmHasAbility(incoming, "SANDSTREAM"))
            BmSetWeather(ctx, BmWeather::Sand, 255, &incoming);
        if (BmHasAbility(incoming, "SNOWWARNING"))
            BmSetWeather(ctx, BmWeather::Hail, 255, &incoming);
    }
    if (BmHasAbility(incoming, "PRESSURE"))
        BmMsg(ctx, incoming.name + " is exerting its Pressure!");
    if (BmHasAbility(incoming, "ELECTRICSURGE") || BmHasAbility(incoming, "HADRONENGINE"))
        BmSetTerrain(ctx, BmTerrain::Electric, 5);
    if (BmHasAbility(incoming, "GRASSYSURGE"))
        BmSetTerrain(ctx, BmTerrain::Grassy, 5);
    if (BmHasAbility(incoming, "MISTYSURGE"))
        BmSetTerrain(ctx, BmTerrain::Misty, 5);
    if (BmHasAbility(incoming, "PSYCHICSURGE"))
        BmSetTerrain(ctx, BmTerrain::Psychic, 5);
    if (BmHasAbility(incoming, "ORICHALCUMPULSE"))
        BmSetWeather(ctx, BmWeather::Sun, 255, &incoming);
    if (BmHasAbility(incoming, "DOWNLOAD") && !foe.fainted)
    {
        BmStat const stat = foe.def < foe.spd ? BmStat::Atk : BmStat::Spa;
        BmMsg(ctx, incoming.name + "'s Download analysed " + foe.name + "!");
        BmChangeStage(ctx, incoming, &incoming, stat, 1, true);
    }
    if (BmHasAbility(incoming, "DAUNTLESSSHIELD"))
        BmChangeStage(ctx, incoming, &incoming, BmStat::Def, 1, true);
    if (BmHasAbility(incoming, "INTREPIDSWORD"))
        BmChangeStage(ctx, incoming, &incoming, BmStat::Atk, 1, true);
    if (BmHasAbility(incoming, "SLOWSTART"))
    {
        incoming.slowStart = 5;
        BmMsg(ctx, incoming.name + " can't get it going!");
    }
    if (BmHasAbility(incoming, "SCREENCLEANER") && ctx.enc)
        for (BmSideState& side : ctx.enc->sides)
            side.reflect = side.lightScreen = side.auroraVeil = 0;
    if (BmHasAbility(incoming, "MOLDBREAKER"))
        BmMsg(ctx, incoming.name + " breaks the mold!");
    if (BmHasAbility(incoming, "TERAVOLT"))
        BmMsg(ctx, incoming.name + " is radiating a bursting aura!");
    if (BmHasAbility(incoming, "TURBOBLAZE"))
        BmMsg(ctx, incoming.name + " is radiating a blazing aura!");
    if (BmHasAbility(incoming, "FOREWARN") || BmHasAbility(incoming, "ANTICIPATION") || BmHasAbility(incoming, "FRISK"))
        BmMsg(ctx, incoming.name + " sizes up " + foe.name + "!");
}

bool BmImmuneToMove(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler& target, BattlemonMoveDef const& move, bool show)
{
    auto fail = [&](std::string const& why) {
        if (show)
            BmMsg(ctx, why);
        return true;
    };
    if (target.commanding && &user != &target)
        return fail(target.name + " is inside its ally's mouth and avoided the attack!");
    if (BmMoveHasFlag(move, "Sound") && BmHasAbility(target, "SOUNDPROOF"))
        return fail(target.name + "'s Soundproof blocked the move!");
    if (BmMoveHasFlag(move, "Powder") && (BmHasAbility(target, "OVERCOAT") || BmHasType(target, "GRASS")
                                          || BmHeld(target) == "SAFETYGOGGLES"))
        return fail("It doesn't affect " + target.name + "...");
    if (BmMoveHasFlag(move, "Bullet") && BmHasAbility(target, "BULLETPROOF"))
        return fail(target.name + "'s Bulletproof blocked the move!");

    bool const gravity = (ctx.enc && ctx.enc->gravity) || target.smackedDown || BmHeld(target) == "IRONBALL";
    if (move.type == "GROUND" && !gravity && BmHeld(target) == "AIRBALLOON" && move.category != "Status")
        return fail(target.name + " is floating on its Air Balloon!");
    static char const* const WIND[] = { "GUST", "WHIRLWIND", "TWISTER", "AIRCUTTER", "HURRICANE", "TAILWIND",
                                        "PETALBLIZZARD", "SANDSTORM", "BLIZZARD", "ICYWIND", "HEATWAVE", "FAIRYWIND",
                                        "BLEAKWINDSTORM", "WILDBOLTSTORM", "SANDSEARSTORM", "SPRINGTIDESTORM" };
    if (BmHasAbility(target, "WINDRIDER") && &user != &target)
        for (char const* w : WIND)
            if (move.internalName == w)
            {
                BmChangeStage(ctx, target, &target, BmStat::Atk, 1, true);
                return fail(target.name + "'s Wind Rider raised its Attack!");
            }
    if (move.type == "GROUND" && !gravity && target.magnetRise)
        return fail(target.name + " is floating on electromagnetism!");
    if (move.type == "GROUND" && BmHasAbility(target, "EARTHEATER"))
    {
        target.hp = std::min(target.maxHp, target.hp + std::max(1, target.maxHp / 4));
        return fail(target.name + "'s Earth Eater restored HP!");
    }
    if (move.type == "FIRE" && BmHasAbility(target, "WELLBAKEDBODY"))
    {
        BmChangeStage(ctx, target, &target, BmStat::Def, 2, true);
        return fail(target.name + "'s Well-Baked Body sharply raised Defense!");
    }
    if (move.type == "GROUND" && !gravity && BmHasAbility(target, "LEVITATE"))
        return fail(target.name + "'s Levitate makes it immune to Ground!");
    if (move.type == "FIRE" && BmHasAbility(target, "FLASHFIRE"))
    {
        target.flashFire = true;
        return fail(target.name + "'s Flash Fire absorbed the Fire move!");
    }
    if (move.type == "ELECTRIC")
    {
        if (BmHasAbility(target, "VOLTABSORB"))
        {
            int32 heal = std::max(1, target.maxHp / 4);
            target.hp = std::min(target.maxHp, target.hp + heal);
            return fail(target.name + "'s Volt Absorb restored HP!");
        }
        if (BmHasAbility(target, "LIGHTNINGROD"))
        {
            BmChangeStage(ctx, target, &target, BmStat::Spa, 1, true);
            return fail(target.name + "'s Lightning Rod raised Sp. Atk!");
        }
        if (BmHasAbility(target, "MOTORDRIVE"))
        {
            BmChangeStage(ctx, target, &target, BmStat::Spe, 1, true);
            return fail(target.name + "'s Motor Drive raised Speed!");
        }
    }
    if (move.type == "WATER")
    {
        if (BmHasAbility(target, "WATERABSORB") || BmHasAbility(target, "DRYSKIN"))
        {
            int32 heal = std::max(1, target.maxHp / 4);
            target.hp = std::min(target.maxHp, target.hp + heal);
            return fail(target.name + " restored HP!");
        }
        if (BmHasAbility(target, "STORMDRAIN"))
        {
            BmChangeStage(ctx, target, &target, BmStat::Spa, 1, true);
            return fail(target.name + "'s Storm Drain raised Sp. Atk!");
        }
    }
    if (move.type == "GRASS" && BmHasAbility(target, "SAPSIPPER"))
    {
        BmChangeStage(ctx, target, &target, BmStat::Atk, 1, true);
        return fail(target.name + "'s Sap Sipper raised Attack!");
    }
    if (BmHasAbility(target, "WONDERGUARD"))
    {
        if (ctx.mgr)
        {
            bool crit = false;
            // type-only: use TypeMult via a dummy calc path
            std::string t1 = BmType1(target);
            std::string t2 = BmType2(target);
            float m = 1.f;
            // Effectiveness is computed in BmCalcDamage; approximate here
            (void)crit;
            (void)m;
        }
        // Wonder Guard checked after type chart in execute
    }
    (void)user;
    return false;
}

void BmOnBeingHit(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move)
{
    if (move.category != "Status")
        BmEndIllusion(&ctx, target);
    if (target.fainted || target.hp <= 0)
        return;
    if (BmHasAbility(target, "COLORCHANGE") && !move.type.empty())
    {
        target.typeOverridden = true;
        target.typeOverride1 = move.type;
        target.typeOverride2.clear();
        BmMsg(ctx, target.name + "'s Color Change made it " + move.type + " type!");
    }
    // Long Reach and Protective Pads never make contact.
    if (!BmMoveHasFlag(move, "Contact") || BmHasAbility(user, "LONGREACH") || BmHeld(user) == "PROTECTIVEPADS")
        return;
    if (BmHeld(target) == "ROCKYHELMET" && !BmHasAbility(user, "MAGICGUARD") && user.hp > 0)
    {
        BmApplyDamage(ctx, user, std::max(1, user.maxHp / 6), nullptr, nullptr);
        BmMsg(ctx, user.name + " was hurt by the Rocky Helmet!");
    }
    if (BmHasAbility(target, "ROUGHSKIN") || BmHasAbility(target, "IRONBARBS"))
    {
        if (!BmHasAbility(user, "MAGICGUARD"))
        {
            int32 dmg = std::max(1, user.maxHp / 8);
            BmApplyDamage(ctx, user, dmg, nullptr, nullptr);
            BmMsg(ctx, user.name + " was hurt by " + target.name + "'s " + target.ability + "!");
        }
    }
    if (BmHasAbility(target, "STATIC") && urand(1, 100) <= 30)
        BmTryStatus(ctx, user, &target, BmStatus::PAR, true);
    if (BmHasAbility(target, "POISONPOINT") && urand(1, 100) <= 30)
        BmTryStatus(ctx, user, &target, BmStatus::PSN, true);
    if (BmHasAbility(target, "FLAMEBODY") && urand(1, 100) <= 30)
        BmTryStatus(ctx, user, &target, BmStatus::BRN, true);
    if (BmHasAbility(target, "EFFECTSPORE") && urand(1, 100) <= 30)
    {
        uint32 r = urand(0, 2);
        BmStatus st = r == 0 ? BmStatus::PSN : (r == 1 ? BmStatus::PAR : BmStatus::SLP);
        BmTryStatus(ctx, user, &target, st, true);
    }
}

void BmEndOfRoundAbility(BmCtx& ctx, BattlemonBattler& b, BattlemonEncounter& enc, BattlemonBattler const& other)
{
    if (b.fainted || b.hp <= 0)
        return;
    bool weatherOff = BmWeatherSuppressed(enc, b, other);
    if (BmHasAbility(b, "SPEEDBOOST"))
        BmChangeStage(ctx, b, &b, BmStat::Spe, 1, true);
    if (BmHasAbility(b, "SHEDSKIN") && b.status != BmStatus::None && urand(1, 100) <= 33)
    {
        b.status = BmStatus::None;
        b.statusTurns = 0;
        BmMsg(ctx, b.name + "'s Shed Skin cured its status!");
    }
    if (!weatherOff && enc.weather == BmWeather::Rain && BmHasAbility(b, "HYDRATION") && b.status != BmStatus::None)
    {
        b.status = BmStatus::None;
        b.statusTurns = 0;
        BmMsg(ctx, b.name + "'s Hydration cured its status!");
    }
    if (!weatherOff && enc.weather == BmWeather::Rain && (BmHasAbility(b, "RAINDISH") || BmHasAbility(b, "DRYSKIN")))
    {
        int32 heal = std::max(1, b.maxHp / 16);
        if (BmHasAbility(b, "DRYSKIN"))
            heal = std::max(1, b.maxHp / 8);
        b.hp = std::min(b.maxHp, b.hp + heal);
        BmMsg(ctx, b.name + " restored a little HP!");
    }
    if (!weatherOff && enc.weather == BmWeather::Sun && BmHasAbility(b, "SOLARPOWER") && !BmHasAbility(b, "MAGICGUARD"))
    {
        int32 dmg = std::max(1, b.maxHp / 8);
        BmApplyDamage(ctx, b, dmg, nullptr, nullptr);
        BmMsg(ctx, b.name + " is hurt by Solar Power!");
    }
    if (!weatherOff && enc.weather == BmWeather::Sun && BmHasAbility(b, "DRYSKIN") && !BmHasAbility(b, "MAGICGUARD"))
    {
        int32 dmg = std::max(1, b.maxHp / 8);
        BmApplyDamage(ctx, b, dmg, nullptr, nullptr);
        BmMsg(ctx, b.name + " is hurt by Dry Skin!");
    }
    if (!weatherOff && enc.weather == BmWeather::Hail && BmHasAbility(b, "ICEBODY"))
    {
        int32 heal = std::max(1, b.maxHp / 16);
        b.hp = std::min(b.maxHp, b.hp + heal);
        BmMsg(ctx, b.name + "'s Ice Body restored HP!");
    }
}

float BmUserAtkMul(BattlemonBattler const& user, BattlemonMoveDef const& move)
{
    float m = 1.f;
    if ((BmHasAbility(user, "HUGEPOWER") || BmHasAbility(user, "PUREPOWER")) && move.category == "Physical")
        m *= 2.f;
    if (BmHasAbility(user, "GUTS") && user.status != BmStatus::None && move.category == "Physical")
        m *= 1.5f;
    if (BmHasAbility(user, "HUSTLE") && move.category == "Physical")
        m *= 1.5f;
    if (BmHasAbility(user, "IRONFIST") && (BmMoveHasFlag(move, "Punch") || BmMoveHasFlag(move, "Punching")))
        m *= 1.2f;
    if (BmHasAbility(user, "TECHNICIAN") && move.power > 0 && move.power <= 60)
        m *= 1.5f;
    if (BmHasAbility(user, "SHEERFORCE") && move.effectChance > 0)
        m *= 1.3f;
    if (user.flashFire && move.type == "FIRE")
        m *= 1.5f;
    // Pinch abilities: a third of the HP or less powers up one type.
    if (user.hp * 3 <= user.maxHp
        && ((BmHasAbility(user, "BLAZE") && move.type == "FIRE") || (BmHasAbility(user, "OVERGROW") && move.type == "GRASS")
            || (BmHasAbility(user, "TORRENT") && move.type == "WATER") || (BmHasAbility(user, "SWARM") && move.type == "BUG")))
        m *= 1.5f;
    if (BmHasAbility(user, "TOUGHCLAWS") && BmMoveHasFlag(move, "Contact"))
        m *= 1.3f;
    if (BmHasAbility(user, "STRONGJAW") && BmMoveHasFlag(move, "Biting"))
        m *= 1.5f;
    if (BmHasAbility(user, "MEGALAUNCHER") && BmMoveHasFlag(move, "Pulse"))
        m *= 1.5f;
    if (BmHasAbility(user, "SHARPNESS") && BmMoveHasFlag(move, "Slicing"))
        m *= 1.5f;
    if (BmHasAbility(user, "PUNKROCK") && BmMoveHasFlag(move, "Sound"))
        m *= 1.3f;
    if (BmHasAbility(user, "STEELWORKER") && move.type == "STEEL")
        m *= 1.5f;
    if (BmHasAbility(user, "DRAGONSMAW") && move.type == "DRAGON")
        m *= 1.5f;
    if (BmHasAbility(user, "TRANSISTOR") && move.type == "ELECTRIC")
        m *= 1.3f;
    if (BmHasAbility(user, "WATERBUBBLE") && move.type == "WATER")
        m *= 2.f;
    if (BmHasAbility(user, "GORILLATACTICS") && move.category == "Physical")
        m *= 1.5f;
    if (BmHasAbility(user, "FLAREBOOST") && user.status == BmStatus::BRN && move.category == "Special")
        m *= 1.5f;
    if (BmHasAbility(user, "TOXICBOOST") && (user.status == BmStatus::PSN || user.status == BmStatus::TOX)
        && move.category == "Physical")
        m *= 1.5f;
    if (BmHasAbility(user, "DEFEATIST") && user.hp * 2 <= user.maxHp)
        m *= 0.5f;
    if (BmHasAbility(user, "SLOWSTART") && user.slowStart && move.category == "Physical")
        m *= 0.5f;
    m *= BattlemonHeldItems::AttackMul(BmHeld(user), move.category, move.type);
    return m;
}

float BmTargetDefMul(BattlemonBattler const& target, BattlemonMoveDef const& move, bool /*crit*/)
{
    float m = 1.f;
    if (BmHasAbility(target, "MARVELSCALE") && target.status != BmStatus::None && move.category == "Physical")
        m *= 1.5f;
    // These multiply the defender's stat, so doubling it halves the damage.
    if (BmHasAbility(target, "THICKFAT") && (move.type == "FIRE" || move.type == "ICE"))
        m *= 2.f;
    if (BmHasAbility(target, "ICESCALES") && move.category == "Special")
        m *= 2.f;
    if (BmHasAbility(target, "FLUFFY") && BmMoveHasFlag(move, "Contact"))
        m *= 2.f;
    if (BmHasAbility(target, "FLUFFY") && move.type == "FIRE")
        m *= 0.5f;
    if (BmHasAbility(target, "FURCOAT") && move.category == "Physical")
        m *= 2.f;
    if (BmHasAbility(target, "HEATPROOF") && move.type == "FIRE")
        m *= 2.f;
    if (BmHasAbility(target, "WATERBUBBLE") && move.type == "FIRE")
        m *= 2.f;
    if (BmHasAbility(target, "PUNKROCK") && BmMoveHasFlag(move, "Sound"))
        m *= 2.f;
    if (BmHasAbility(target, "PURIFYINGSALT") && move.type == "GHOST")
        m *= 2.f;
    return m;
}

float BmAfterEffMul(BattlemonBattler const& user, BattlemonBattler const& target, float eff)
{
    float m = 1.f;
    if (eff > 1.f && (BmHasAbility(target, "FILTER") || BmHasAbility(target, "SOLIDROCK")))
        m *= 0.75f;
    if (eff > 1.f && BmHasAbility(user, "NEUROFORCE"))
        m *= 1.25f;
    if (eff < 1.f && eff > 0.f && BmHasAbility(user, "TINTEDLENS"))
        m *= 2.f;
    if (target.hp == target.maxHp && BmHasAbility(target, "MULTISCALE"))
        m *= 0.5f;
    m *= BattlemonHeldItems::AfterEffMul(BmHeld(user), eff);
    // Prism Armor is a Filter that Mold Breaker cannot touch; Shadow Shield a Multiscale.
    if (eff > 1.f && BmHasAbility(target, "PRISMARMOR"))
        m *= 0.75f;
    if (target.hp == target.maxHp && BmHasAbility(target, "SHADOWSHIELD"))
        m *= 0.5f;
    return m;
}

// ---------------------------------------------------------------------------------------------------------------
// Newer abilities: type effectiveness quirks, reactions to hits and stat drops, and the move-type changers.
// ---------------------------------------------------------------------------------------------------------------

float BmTypeEff(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target, std::string const& type)
{
    if (!ctx.mgr)
        return 1.f;
    auto one = [&](std::string const& defType) -> float {
        if (defType.empty())
            return 1.f;
        // Scrappy lets Normal and Fighting hit Ghost; Gravity and being grounded let Ground hit a Flying type.
        if (defType == "GHOST" && BmHasAbility(user, "SCRAPPY") && (type == "NORMAL" || type == "FIGHTING"))
            return 1.f;
        if (defType == "FLYING" && type == "GROUND" && ((ctx.enc && ctx.enc->gravity) || target.smackedDown
                                                         || target.heldItem == "IRONBALL"))
            return 1.f;
        // Foresight / Odor Sleuth and Miracle Eye take the immunity away.
        if (defType == "GHOST" && target.foresight == 1 && (type == "NORMAL" || type == "FIGHTING"))
            return 1.f;
        if (defType == "DARK" && target.foresight == 2 && type == "PSYCHIC")
            return 1.f;
        float const mul = ctx.mgr->TypeChartMul(type, defType);
        if (defType == "FLYING" && mul > 1.f && ctx.enc && ctx.enc->strongWinds)
            return 1.f;
        return mul;
    };
    float const added = target.addedType.empty() || BmType1(target) == target.addedType
            || BmType2(target) == target.addedType ? 1.f : one(target.addedType);
    return one(BmType1(target)) * one(BmType2(target)) * added;
}

std::string BmAbilityMoveType(BattlemonBattler const& user, BattlemonMoveDef const& move)
{
    if (BmHasAbility(user, "NORMALIZE"))
        return "NORMAL";
    if (move.type == "NORMAL")
    {
        if (BmHasAbility(user, "PIXILATE"))
            return "FAIRY";
        if (BmHasAbility(user, "REFRIGERATE"))
            return "ICE";
        if (BmHasAbility(user, "AERILATE"))
            return "FLYING";
        if (BmHasAbility(user, "GALVANIZE"))
            return "ELECTRIC";
    }
    if (BmHasAbility(user, "LIQUIDVOICE") && BmMoveHasFlag(move, "Sound"))
        return "WATER";
    return move.type;
}

void BmAbilityOnStatDrop(BmCtx& ctx, BattlemonBattler& target, BattlemonBattler* source)
{
    if (target.fainted || target.hp <= 0 || !source || source == &target)
        return;
    if (BmHasAbility(target, "DEFIANT"))
    {
        BmMsg(ctx, target.name + "'s Defiant sharply raised its Attack!");
        BmChangeStage(ctx, target, &target, BmStat::Atk, 2, true);
    }
    else if (BmHasAbility(target, "COMPETITIVE"))
    {
        BmMsg(ctx, target.name + "'s Competitive sharply raised its Sp. Atk!");
        BmChangeStage(ctx, target, &target, BmStat::Spa, 2, true);
    }
}

namespace
{
void Boost(BmCtx& ctx, BattlemonBattler& who, BmStat stat, int8 amount)
{
    BmChangeStage(ctx, who, &who, stat, amount, true);
}
} // namespace

void BmAbilityAfterHit(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                       int32 damage, bool crit, bool ko)
{
    bool const contact = BmMoveHasFlag(move, "Contact") && !BmHasAbility(user, "LONGREACH")
        && BmHeld(user) != "PROTECTIVEPADS";
    bool const physical = move.category == "Physical";

    // ---- the one that attacked
    if (ko && !user.fainted && user.hp > 0)
    {
        if (BmHasAbility(user, "MOXIE") || BmHasAbility(user, "CHILLINGNEIGH"))
            Boost(ctx, user, BmStat::Atk, 1);
        else if (BmHasAbility(user, "GRIMNEIGH"))
            Boost(ctx, user, BmStat::Spa, 1);
        else if (BmHasAbility(user, "SOULHEART"))
            Boost(ctx, user, BmStat::Spa, 1);
        else if (BmHasAbility(user, "BEASTBOOST"))
        {
            uint32 const stats[5] = { user.atk, user.def, user.spa, user.spd, user.spe };
            Boost(ctx, user, static_cast<BmStat>(std::max_element(stats, stats + 5) - stats), 1);
        }
    }
    if (user.hp > 0 && target.hp > 0 && contact && BmHasAbility(user, "POISONTOUCH") && urand(1, 100) <= 30)
        BmTryStatus(ctx, target, &user, BmStatus::PSN, true);

    // ---- the one that was hit
    if (ko)
    {
        if (BmHasAbility(target, "INNARDSOUT") && !user.fainted)
        {
            BmApplyDamage(ctx, user, damage, nullptr, nullptr);
            BmMsg(ctx, user.name + " was hurt by " + target.name + "'s Innards Out!");
        }
        if (contact && BmHasAbility(target, "AFTERMATH") && !user.fainted && !BmHasAbility(user, "DAMP"))
        {
            BmApplyDamage(ctx, user, std::max(1, user.maxHp / 4), nullptr, nullptr);
            BmMsg(ctx, user.name + " was hurt by the Aftermath!");
        }
        return;
    }
    if (target.hp <= 0)
        return;
    if (BmHasAbility(target, "ANGERPOINT") && crit)
        BmChangeStage(ctx, target, &target, BmStat::Atk, 12, true);
    if (BmHasAbility(target, "JUSTIFIED") && move.type == "DARK")
        Boost(ctx, target, BmStat::Atk, 1);
    if (BmHasAbility(target, "RATTLED") && (move.type == "BUG" || move.type == "GHOST" || move.type == "DARK"))
        Boost(ctx, target, BmStat::Spe, 1);
    if (BmHasAbility(target, "WEAKARMOR") && physical)
    {
        BmChangeStage(ctx, target, &target, BmStat::Def, -1, true);
        Boost(ctx, target, BmStat::Spe, 2);
    }
    if (BmHasAbility(target, "STEAMENGINE") && (move.type == "FIRE" || move.type == "WATER"))
        Boost(ctx, target, BmStat::Spe, 6);
    if (BmHasAbility(target, "WATERCOMPACTION") && move.type == "WATER")
        Boost(ctx, target, BmStat::Def, 2);
    if (BmHasAbility(target, "STAMINA"))
        Boost(ctx, target, BmStat::Def, 1);
    if (BmHasAbility(target, "ELECTROMORPHOSIS"))
        target.charged = true;
    bool const crossedHalf = (target.hp + damage) * 2 > target.maxHp && target.hp * 2 <= target.maxHp;
    if (crossedHalf && BmHasAbility(target, "BERSERK"))
        Boost(ctx, target, BmStat::Spa, 1);
    if (crossedHalf && BmHasAbility(target, "ANGERSHELL"))
    {
        Boost(ctx, target, BmStat::Atk, 1);
        Boost(ctx, target, BmStat::Spa, 1);
        Boost(ctx, target, BmStat::Spe, 1);
        BmChangeStage(ctx, target, &target, BmStat::Def, -1, true);
        BmChangeStage(ctx, target, &target, BmStat::Spd, -1, true);
    }
    if (BmHasAbility(target, "COTTONDOWN"))
        BmChangeStage(ctx, user, &target, BmStat::Spe, -1, false);
    if (BmHasAbility(target, "SANDSPIT") && ctx.enc)
        BmSetWeather(ctx, BmWeather::Sand, 5, &target);
    if (BmHasAbility(target, "SEEDSOWER"))
        BmSetTerrain(ctx, BmTerrain::Grassy, 5);
    if (BmHasAbility(target, "TOXICDEBRIS") && physical && ctx.enc && ctx.enc->sides[user.side & 1].toxicSpikes < 2)
    {
        ++ctx.enc->sides[user.side & 1].toxicSpikes;
        BmMsg(ctx, "Poison spikes were scattered around the attacker's team!");
    }
    if (!contact || user.hp <= 0)
        return;
    if (BmHasAbility(target, "GOOEY") || BmHasAbility(target, "TANGLINGHAIR"))
        BmChangeStage(ctx, user, &target, BmStat::Spe, -1, false);
    if ((BmHasAbility(target, "MUMMY") || BmHasAbility(target, "LINGERINGAROMA"))
        && !BmHasAbility(user, target.ability.c_str()) && user.heldItem != "ABILITYSHIELD")
    {
        user.ability = target.ability;
        BmMsg(ctx, user.name + "'s ability became " + user.ability + "!");
    }
    if (BmHasAbility(target, "WANDERINGSPIRIT") && !user.ability.empty() && user.heldItem != "ABILITYSHIELD")
    {
        std::swap(user.ability, target.ability);
        BmMsg(ctx, user.name + " swapped abilities with " + target.name + "!");
    }
    if (BmHasAbility(target, "CUTECHARM") && urand(1, 100) <= 30 && !user.infatuated
        && ((user.gender == 'M' && target.gender == 'F') || (user.gender == 'F' && target.gender == 'M')))
    {
        user.infatuated = true;
        BmMsg(ctx, user.name + " fell in love with " + target.name + "!");
    }
    if (BmHasAbility(target, "CURSEDBODY") && urand(1, 100) <= 30 && !user.disable)
    {
        user.disable = 4;
        user.disabledMove = move.internalName;
        BmMsg(ctx, user.name + "'s " + move.name + " was disabled!");
    }
    if (BmHasAbility(target, "PERISHBODY") && !user.perish && !target.perish)
    {
        user.perish = target.perish = 4;
        BmMsg(ctx, "Both Pokémon will faint in three turns!");
    }
}
