#include "BattlemonBattle.h"
#include "BattlemonHeldItems.h"
#include "BattlemonMgr.h"

#include "Random.h"

#include <algorithm>
#include <vector>

// Field effects and lasting battle effects: entry hazards, screens, terrains, Trick Room, Tailwind, Gravity, Substitute,
// Leech Seed, Taunt, Encore, Perish Song and the like. The state lives on BattlemonEncounter (one side each) and on the
// battlers themselves; BattlemonBattle.cpp calls in at the right moments.

namespace
{
bool Has(std::string const& text, char const* part)
{
    return text.find(part) != std::string::npos;
}

BmSideState& SideOf(BmCtx& ctx, BattlemonBattler const& b)
{
    return ctx.enc->sides[b.side & 1];
}

void Heal(BmCtx& ctx, BattlemonBattler& b, int32 amount, char const* text = " restored HP!")
{
    if (amount <= 0 || b.fainted || b.hp <= 0 || b.hp >= b.maxHp || b.healBlock)
        return;
    b.hp = std::min(b.maxHp, b.hp + amount);
    BmMsg(ctx, b.name + text);
}

// Moves that must not be picked by Metronome, Copycat and friends.
bool CallBanned(std::string const& move)
{
    static char const* const BANNED[] = { "STRUGGLE", "METRONOME", "COPYCAT", "SLEEPTALK", "MIRRORMOVE", "ASSIST",
                                          "MEFIRST", "NATUREPOWER", "PROTECT", "DETECT", "ENDURE", "KINGSSHIELD",
                                          "SPIKYSHIELD", "BANEFULBUNKER", "FOCUSPUNCH", "COUNTER", "MIRRORCOAT",
                                          "METALBURST", "BIDE", "SNATCH", "TRANSFORM", "MIMIC", "SKETCH", "SHELLTRAP",
                                          "BEAKBLAST", "INSTRUCT", "FOLLOWME", "RAGEPOWDER", "HELPINGHAND", "WIDEGUARD",
                                          "QUICKGUARD", "DESTINYBOND", "AFTERYOU", "QUASH", "SPOTLIGHT", "WHIRLWIND",
                                          "ROAR", "TELEPORT", "BATONPASS", "FLING", "TRICK", "SWITCHEROO" };
    for (char const* name : BANNED)
        if (move == name)
            return true;
    return false;
}

thread_local int g_callDepth = 0;

// Uses `def` as a free move for `user` (Metronome and the other call-a-move moves).
void CallMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& def)
{
    if (g_callDepth > 2)
        return;
    ++g_callDepth;
    BattlemonSlot slot;
    slot.def = &def;
    slot.pp = slot.maxPp = 1;
    BmExecuteMove(ctx, user, target, slot, user.side == 0);
    --g_callDepth;
}

void EndTimer(BmCtx& ctx, uint8& turns, char const* text)
{
    if (!turns)
        return;
    if (--turns == 0)
        BmMsg(ctx, text);
}
} // namespace

void BmCallMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& def)
{
    CallMove(ctx, user, target, def);
}

bool BmCallBanned(std::string const& move)
{
    return CallBanned(move);
}

bool BmGrounded(BattlemonBattler const& b, BattlemonEncounter const& enc)
{
    if (enc.gravity || b.smackedDown || BmHeld(b) == "IRONBALL")
        return true;
    return !(BmHasType(b, "FLYING") || BmHasAbility(b, "LEVITATE") || b.magnetRise || BmHeld(b) == "AIRBALLOON");
}

void BmClearVolatiles(BattlemonBattler& b)
{
    b.trappedBy = -1;
    b.octolocked = false;
    b.noEscape = 0;
    b.substitute = 0;
    b.leechSeed = false;
    b.taunt = 0;
    b.torment = false;
    b.encore = 0;
    b.disable = 0;
    b.disabledMove.clear();
    b.lastMove.clear();
    b.infatuated = false;
    b.destinyBond = false;
    b.perish = 0;
    b.nightmare = false;
    b.ingrain = false;
    b.aquaRing = false;
    b.endure = false;
    b.stockpile = 0;
    b.lockOn = false;
    b.bindTurns = 0;
    b.lockedMove.clear();
    b.lockedTurns = 0;
    b.truantSkip = false;
    b.slowStart = 0;
    b.abilitySuppressed = false;
    b.magnetRise = 0;
    b.charged = false;
    b.magicCoat = false;
    b.streak = 0;
    b.firstTurn = true;
    b.actedThisTurn = false;
    b.bindStrong = false;
    BmClearExtraVolatiles(b);
    b.ability = BmPickAbility(b.species, b.ind.abilitySlot); // Skill Swap, Role Play and Worry Seed end with the battle
    if (b.mega)
        b.ability = b.megaAbility;
}

void BmSetTerrain(BmCtx& ctx, BmTerrain terrain, uint8 turns)
{
    if (!ctx.enc || ctx.enc->terrain == terrain)
        return;
    ctx.enc->terrain = terrain;
    ctx.enc->terrainTurns = turns;
    char const* text = terrain == BmTerrain::Electric ? "Electric current runs across the battlefield!"
        : terrain == BmTerrain::Grassy ? "Grass grew to cover the battlefield!"
        : terrain == BmTerrain::Misty ? "Mist swirled about the battlefield!"
                                      : "The battlefield got weird!";
    BmMsg(ctx, text);
}

void BmApplyHazards(BmCtx& ctx, BattlemonBattler& b)
{
    if (!ctx.enc || b.fainted || b.hp <= 0)
        return;
    BmExtraSwitchIn(ctx, b);
    if (BmHeld(b) == "HEAVYDUTYBOOTS")
        return;
    BmSideState& s = SideOf(ctx, b);
    bool const grounded = BmGrounded(b, *ctx.enc);
    bool const magic = BmHasAbility(b, "MAGICGUARD");
    if (s.stealthRock && !magic && ctx.mgr)
    {
        float eff = ctx.mgr->TypeChartMul("ROCK", BmType1(b));
        if (!BmType2(b).empty())
            eff *= ctx.mgr->TypeChartMul("ROCK", BmType2(b));
        BmApplyDamage(ctx, b, std::max(1, static_cast<int32>(b.maxHp * eff / 8.f)), nullptr, nullptr);
        BmMsg(ctx, "Pointed stones dug into " + b.name + "!");
    }
    if (b.hp > 0 && s.spikes && grounded && !magic)
    {
        int32 const divisor = s.spikes == 1 ? 8 : s.spikes == 2 ? 6 : 4;
        BmApplyDamage(ctx, b, std::max(1, b.maxHp / divisor), nullptr, nullptr);
        BmMsg(ctx, b.name + " was hurt by the spikes!");
    }
    if (b.hp > 0 && s.toxicSpikes && grounded)
    {
        if (BmHasType(b, "POISON"))
        {
            s.toxicSpikes = 0;
            BmMsg(ctx, b.name + " absorbed the poison spikes!");
        }
        else
            BmTryStatus(ctx, b, nullptr, s.toxicSpikes >= 2 ? BmStatus::TOX : BmStatus::PSN, true);
    }
    if (b.hp > 0 && s.stickyWeb && grounded)
    {
        BmMsg(ctx, b.name + " was caught in a sticky web!");
        BmChangeStage(ctx, b, nullptr, BmStat::Spe, -1, false);
    }
}

float BmFieldDamageMul(BmCtx& ctx, BattlemonBattler const& atk, BattlemonBattler const& def, BattlemonMoveDef const& move,
                       bool crit)
{
    if (!ctx.enc)
        return 1.f;
    BattlemonEncounter const& enc = *ctx.enc;
    float m = 1.f;
    BmSideState const& guard = enc.sides[def.side & 1];
    bool const physical = move.category == "Physical";
    if (!crit && (guard.auroraVeil || (physical ? guard.reflect : guard.lightScreen)))
        m *= 0.5f;
    if (BmGrounded(atk, enc))
    {
        if (enc.terrain == BmTerrain::Electric && move.type == "ELECTRIC")
            m *= 1.3f;
        else if (enc.terrain == BmTerrain::Grassy && move.type == "GRASS")
            m *= 1.3f;
        else if (enc.terrain == BmTerrain::Psychic && move.type == "PSYCHIC")
            m *= 1.3f;
    }
    if (enc.terrain == BmTerrain::Misty && move.type == "DRAGON" && BmGrounded(def, enc))
        m *= 0.5f;
    if (enc.mudSport && move.type == "ELECTRIC")
        m *= 1.f / 3.f;
    if (enc.waterSport && move.type == "FIRE")
        m *= 1.f / 3.f;
    if (atk.charged && move.type == "ELECTRIC")
        m *= 2.f;
    if (atk.helpingHand)
        m *= 1.5f;
    if (BattlemonBattler const* mate = BmAlly(enc, atk); mate && mate->hp > 0 && !mate->fainted)
    {
        if (BmHasAbility(*mate, "BATTERY") && move.category == "Special")
            m *= 1.3f;
        if (BmHasAbility(*mate, "POWERSPOT"))
            m *= 1.3f;
        if (BmHasAbility(*mate, "STEELYSPIRIT") && move.type == "STEEL")
            m *= 1.5f;
    }
    if (BattlemonBattler const* guard = BmAlly(enc, def); guard && guard->hp > 0 && !guard->fainted
        && BmHasAbility(*guard, "FRIENDGUARD"))
        m *= 0.75f;
    return m;
}

// Terrains and Safeguard stop a status from landing.
bool BmFieldBlocksStatus(BmCtx& ctx, BattlemonBattler const& target, BattlemonBattler const* source, BmStatus st)
{
    if (!ctx.enc)
        return false;
    BattlemonEncounter const& enc = *ctx.enc;
    if (st == BmStatus::SLP && enc.uproar && !BmHasAbility(target, "SOUNDPROOF"))
        return true;
    if (BmGrounded(target, enc))
    {
        if (enc.terrain == BmTerrain::Misty)
            return true;
        if (enc.terrain == BmTerrain::Electric && st == BmStatus::SLP)
            return true;
    }
    return enc.sides[target.side & 1].safeguard && source && source != &target;
}

int32 BmMovePriority(BattlemonBattler const& b, BattlemonMoveDef const& m, BattlemonEncounter const& enc)
{
    int32 p = m.priority;
    bool const status = m.category == "Status" || m.power <= 0;
    if (status && BmHasAbility(b, "PRANKSTER"))
        ++p;
    if (BmHasAbility(b, "GALEWINGS") && m.type == "FLYING" && b.hp == b.maxHp)
        ++p;
    if (BmHasAbility(b, "TRIAGE") && Has(m.functionCode, "Heal"))
        p += 3;
    if (m.functionCode == "HigherPriorityInGrassyTerrain" && enc.terrain == BmTerrain::Grassy && BmGrounded(b, enc))
        ++p;
    return p;
}

uint32 BmOrderSpeed(BattlemonBattler const& b, BattlemonEncounter const& enc)
{
    if (BmHasAbility(b, "STALL") || BmHeld(b) == "LAGGINGTAIL" || BmHeld(b) == "FULLINCENSE")
        return 0;
    uint32 const speed = BmEffectiveSpeed(b, enc);
    uint32 const order = enc.trickRoom ? 100000u - std::min(speed, 99999u) : speed;
    return b.quickFirst ? 200000u + order : order; // Quick Claw / Quick Draw: first in its bracket
}

// Taunt, Torment, Disable and Encore decide what the battler may use this turn; Encore may swap the slot.
bool BmPrepareMove(BmCtx& ctx, BattlemonBattler& user, BattlemonSlot*& slot)
{
    BattlemonMoveDef const& m = *slot->def;
    if (user.taunt && (m.category == "Status" || m.power <= 0))
    {
        BmMsg(ctx, user.name + " can't use " + m.name + " after the taunt!");
        return false;
    }
    if (user.torment && m.internalName == user.lastMove)
    {
        BmMsg(ctx, user.name + " can't use the same move twice in a row due to the torment!");
        return false;
    }
    if (user.disable && m.internalName == user.disabledMove)
    {
        BmMsg(ctx, m.name + " is disabled!");
        return false;
    }
    if (user.encore && !user.lastMove.empty() && m.internalName != user.lastMove)
    {
        for (BattlemonSlot& candidate : user.moves)
            if (candidate.def && candidate.def->internalName == user.lastMove && candidate.pp > 0)
            {
                slot = &candidate;
                return true;
            }
        BmMsg(ctx, user.name + " can only repeat its last move, and cannot!");
        return false;
    }
    return true;
}

// Moves that cannot be used at all right now (First Impression after the first turn, Sucker Punch too late...).
bool BmMoveFailsEarly(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move)
{
    std::string const& c = move.functionCode;
    if (Has(c, "FailsIfNotUserFirstTurn") && !user.firstTurn)
        return true;
    if (c == "FailsIfTargetActed" && target.actedThisTurn)
        return true;
    if (c == "FailsIfTargetActed" && !target.plannedMove.empty())
    {
        // Sucker Punch and Thunderclap need an attack coming ("-": the target is switching).
        BattlemonMoveDef const* next = target.plannedMove == "-" || !ctx.mgr ? nullptr : ctx.mgr->GetMove(target.plannedMove);
        if (!next || next->power <= 0 || next->category == "Status")
            return true;
    }
    if (c == "FailsIfUserDamagedThisTurn" && user.lastHitDamage > 0)
    {
        BmMsg(ctx, user.name + " lost its focus and couldn't move!");
        return true;
    }
    if (c == "FailsIfTargetHasNoItem" && target.heldItem.empty())
        return true;
    if (c == "ThrowUserItemAtTarget" && (user.heldItem.empty() || BmHasAbility(user, "KLUTZ")))
    {
        BmMsg(ctx, "But it failed!");
        return true;
    }
    if (ctx.enc && c == "UserFaintsExplosive" && (BmHasAbility(target, "DAMP") || BmHasAbility(user, "DAMP")))
    {
        BmMsg(ctx, "Damp prevents the explosion!");
        return true;
    }
    if (ctx.enc && user.side != target.side && BmMovePriority(user, move, *ctx.enc) > 0)
        for (BattlemonBattler* guard : { &target, BmAlly(*ctx.enc, target) })
            if (guard && guard->hp > 0 && !guard->fainted
                && (BmHasAbility(*guard, "DAZZLING") || BmHasAbility(*guard, "QUEENLYMAJESTY")
                    || BmHasAbility(*guard, "ARMORTAIL")))
            {
                BmMsg(ctx, guard->name + " is protected by its ability!");
                return true;
            }
    if (ctx.enc && ctx.enc->terrain == BmTerrain::Psychic && user.side != target.side
        && BmMovePriority(user, move, *ctx.enc) > 0 && BmGrounded(target, *ctx.enc) && move.target != "User")
    {
        BmMsg(ctx, target.name + " is protected by the Psychic Terrain!");
        return true;
    }
    return BmExtraFailsEarly(ctx, user, target, move);
}

// Bookkeeping after any action, however it ended.
void BmAfterAction(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move)
{
    user.streak = user.lastMove == move.internalName ? std::min<uint8>(5, user.streak + 1) : 0;
    user.lastMove = move.internalName;
    user.actedThisTurn = true;
    user.firstTurn = false;
    user.lockOn = false;
    if (ctx.enc)
        ctx.enc->lastMoveUsed = move.internalName;
    if (move.type == "ELECTRIC")
        user.charged = false;
    BmExtraAfterAction(ctx, user, move);
    std::string const& c = move.functionCode;
    if (c == "UserFaintsExplosive" && !user.fainted)
    {
        user.hp = 0;
        user.fainted = true;
        BmMsg(ctx, user.name + " exploded!");
    }
    else if ((c == "UserLosesHalfOfTotalHP" || c == "UserLosesHalfOfTotalHPExplosive") && !user.fainted)
        BmApplyDamage(ctx, user, user.maxHp / 2, nullptr, nullptr);
    // Outrage, Thrash and Petal Dance keep the user going for two or three turns, then confuse it.
    if (c == "MultiTurnAttackConfuseUserAtEnd" && !user.fainted)
    {
        if (user.lockedMove.empty())
        {
            user.lockedMove = move.internalName;
            user.lockedTurns = static_cast<uint8>(urand(1, 2));
        }
        else if (user.lockedTurns && --user.lockedTurns == 0)
        {
            user.lockedMove.clear();
            if (!user.confuseTurns)
            {
                user.confuseTurns = static_cast<uint8>(urand(2, 5));
                BmMsg(ctx, user.name + " became confused due to fatigue!");
            }
        }
    }
}

namespace
{
void SetAbilityMsg(BmCtx& ctx, BattlemonBattler& who, std::string const& ability)
{
    if (who.heldItem == "ABILITYSHIELD")
    {
        BmMsg(ctx, who.name + "'s Ability is protected by the effects of its Ability Shield!");
        return;
    }
    who.ability = ability;
    BmMsg(ctx, who.name + " acquired " + ability + "!");
}
} // namespace

bool BmApplyFieldMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                      int32 damage, bool targetFainted)
{
    if (!ctx.enc)
        return false;
    BattlemonEncounter& enc = *ctx.enc;
    std::string const& c = move.functionCode;
    BmSideState& mine = SideOf(ctx, user);
    BmSideState& theirs = SideOf(ctx, target);
    bool const damaging = move.category != "Status" && move.power > 0;
    auto fail = [&](char const* text) {
        BmMsg(ctx, text);
        return false;
    };

    // ---- entry hazards and their removal
    if (c == "AddStealthRocksToFoeSide")
    {
        if (theirs.stealthRock)
            return fail("But it failed!");
        theirs.stealthRock = true;
        BmMsg(ctx, "Pointed stones float in the air around the foe's team!");
        return true;
    }
    if (c == "AddSpikesToFoeSide")
    {
        if (theirs.spikes >= 3)
            return fail("But it failed!");
        ++theirs.spikes;
        BmMsg(ctx, "Spikes were scattered on the ground around the foe's team!");
        return true;
    }
    if (c == "AddToxicSpikesToFoeSide")
    {
        if (theirs.toxicSpikes >= 2)
            return fail("But it failed!");
        ++theirs.toxicSpikes;
        BmMsg(ctx, "Poison spikes were scattered on the ground around the foe's team!");
        return true;
    }
    if (c == "AddStickyWebToFoeSide")
    {
        if (theirs.stickyWeb)
            return fail("But it failed!");
        theirs.stickyWeb = true;
        BmMsg(ctx, "A sticky web spreads out beneath the foe's team!");
        return true;
    }
    if (c == "RemoveUserBindingAndEntryHazards")
    {
        user.bindTurns = 0;
        user.leechSeed = false;
        if (mine.stealthRock || mine.spikes || mine.toxicSpikes || mine.stickyWeb)
            BmMsg(ctx, user.name + " blew away the hazards!");
        mine.stealthRock = mine.stickyWeb = false;
        mine.spikes = mine.toxicSpikes = 0;
        return true;
    }
    if (Has(c, "RemoveSideEffects")) // Defog: the evasion drop is a stat code; this clears both sides
    {
        for (BmSideState& s : enc.sides)
        {
            s.stealthRock = s.stickyWeb = false;
            s.spikes = s.toxicSpikes = 0;
            s.reflect = s.lightScreen = s.auroraVeil = s.mist = s.safeguard = 0;
        }
        enc.terrain = BmTerrain::None;
        BmMsg(ctx, "The field was cleared!");
        return true;
    }
    if (c == "RemoveTerrain")
    {
        enc.terrain = BmTerrain::None;
        return true;
    }

    // ---- screens, Tailwind, Mist, Safeguard, Wish
    if (c == "StartWeakenPhysicalDamageAgainstUserSide" || c == "StartWeakenSpecialDamageAgainstUserSide")
    {
        uint8& turns = c == "StartWeakenPhysicalDamageAgainstUserSide" ? mine.reflect : mine.lightScreen;
        if (turns)
            return fail("But it failed!");
        turns = BmHeld(user) == "LIGHTCLAY" ? 8 : 5;
        BmMsg(ctx, c == "StartWeakenPhysicalDamageAgainstUserSide" ? "Reflect made the team stronger against physical moves!"
                                                                    : "Light Screen made the team stronger against special moves!");
        return true;
    }
    if (c == "StartWeakenDamageAgainstUserSideIfHail")
    {
        if (enc.weather != BmWeather::Hail || mine.auroraVeil)
            return fail("But it failed!");
        mine.auroraVeil = BmHeld(user) == "LIGHTCLAY" ? 8 : 5;
        BmMsg(ctx, "Aurora Veil made the team stronger against physical and special moves!");
        return true;
    }
    if (c == "StartUserSideDoubleSpeed")
    {
        if (mine.tailwind)
            return fail("But it failed!");
        mine.tailwind = 4;
        BmMsg(ctx, "A tailwind blew from behind the team!");
        return true;
    }
    if (c == "StartUserSideImmunityToStatStageLowering")
    {
        if (mine.mist)
            return fail("But it failed!");
        mine.mist = 5;
        BmMsg(ctx, "The team became shrouded in mist!");
        return true;
    }
    if (c == "StartUserSideImmunityToInflictedStatus")
    {
        if (mine.safeguard)
            return fail("But it failed!");
        mine.safeguard = 5;
        BmMsg(ctx, "The team is protected by a mystical veil!");
        return true;
    }
    if (c == "HealUserPositionNextTurn")
    {
        if (mine.wishTurns)
            return fail("But it failed!");
        mine.wishTurns = 2;
        mine.wishHeal = std::max(1, user.maxHp / 2);
        BmMsg(ctx, user.name + " made a wish!");
        return true;
    }
    if (c == "RemoveScreens") // Brick Break and Psychic Fangs strike first (see BmExecuteMove); nothing more to do
        return true;

    // ---- terrains, rooms, Gravity, sports
    if (c == "StartElectricTerrain" || c == "StartGrassyTerrain" || c == "StartMistyTerrain" || c == "StartPsychicTerrain")
    {
        BmTerrain const t = c == "StartElectricTerrain" ? BmTerrain::Electric : c == "StartGrassyTerrain" ? BmTerrain::Grassy
            : c == "StartMistyTerrain" ? BmTerrain::Misty : BmTerrain::Psychic;
        if (enc.terrain == t)
            return fail("But it failed!");
        BmSetTerrain(ctx, t, 5);
        return true;
    }
    if (c == "StartSlowerBattlersActFirst")
    {
        if (enc.trickRoom)
        {
            enc.trickRoom = 0;
            BmMsg(ctx, "The twisted dimensions returned to normal!");
        }
        else
        {
            enc.trickRoom = 5;
            BmMsg(ctx, user.name + " twisted the dimensions!");
        }
        return true;
    }
    if (c == "StartGravity")
    {
        if (enc.gravity)
            return fail("But it failed!");
        enc.gravity = 5;
        BmMsg(ctx, "Gravity intensified!");
        return true;
    }
    if (c == "StartWeakenElectricMoves")
    {
        enc.mudSport = 5;
        BmMsg(ctx, "Electricity's power was weakened!");
        return true;
    }
    if (c == "StartWeakenFireMoves")
    {
        enc.waterSport = 5;
        BmMsg(ctx, "Fire's power was weakened!");
        return true;
    }
    if (c == "StartUserAirborne")
    {
        user.magnetRise = 5;
        BmMsg(ctx, user.name + " levitated with electromagnetism!");
        return true;
    }

    // ---- Substitute, Leech Seed, Taunt and the other lasting effects on a battler
    if (c == "UserMakeSubstitute")
    {
        int32 const cost = std::max(1, user.maxHp / 4);
        if (user.substitute || user.hp <= cost)
            return fail(user.substitute ? "It already has a substitute!" : "It was too weak to make a substitute!");
        BmApplyDamage(ctx, user, cost, nullptr, nullptr);
        user.substitute = cost;
        BmMsg(ctx, user.name + " put in a substitute!");
        return true;
    }
    if (c == "StartLeechSeedTarget")
    {
        if (target.leechSeed || BmHasType(target, "GRASS") || target.substitute)
            return fail("It doesn't affect the target...");
        target.leechSeed = true;
        BmMsg(ctx, target.name + " was seeded!");
        return true;
    }
    if (c == "DisableTargetStatusMoves")
    {
        if (target.taunt || BmHasAbility(target, "OBLIVIOUS"))
            return fail("But it failed!");
        target.taunt = 4;
        BmMsg(ctx, target.name + " fell for the taunt!");
        return true;
    }
    if (c == "DisableTargetUsingSameMoveConsecutively")
    {
        if (target.torment || BmHasAbility(target, "AROMAVEIL"))
            return fail("But it failed!");
        target.torment = true;
        BmMsg(ctx, target.name + " was subjected to torment!");
        return true;
    }
    if (c == "DisableTargetUsingDifferentMove")
    {
        if (target.encore || target.lastMove.empty())
            return fail("But it failed!");
        target.encore = 4;
        BmMsg(ctx, target.name + " received an encore!");
        return true;
    }
    if (c == "DisableTargetLastMoveUsed")
    {
        if (target.disable || target.lastMove.empty())
            return fail("But it failed!");
        target.disable = 5;
        target.disabledMove = target.lastMove;
        BmMsg(ctx, target.name + "'s move was disabled!");
        return true;
    }
    if (c == "AttractTarget")
    {
        bool const opposite = (user.gender == 'M' && target.gender == 'F') || (user.gender == 'F' && target.gender == 'M');
        if (target.infatuated || !opposite || BmHasAbility(target, "OBLIVIOUS"))
            return fail("But it failed!");
        target.infatuated = true;
        BmMsg(ctx, target.name + " fell in love!");
        return true;
    }
    if (c == "AttackerFaintsIfUserFaints")
    {
        user.destinyBond = true;
        BmMsg(ctx, user.name + " is trying to take its foe down with it!");
        return true;
    }
    if (c == "StartPerishCountsForAllBattlers")
    {
        bool any = false;
        std::vector<BattlemonBattler*> everyone = { &user, &target };
        for (BattlemonBattler* b : enc.actives)
            if (b && b != &user && b != &target && b->hp > 0)
                everyone.push_back(b);
        for (BattlemonBattler* b : everyone)
            if (!b->perish && !BmHasAbility(*b, "SOUNDPROOF"))
            {
                b->perish = 4; // counts 3, 2, 1 at the end of each turn, then faints
                any = true;
            }
        if (!any)
            return fail("But it failed!");
        BmMsg(ctx, "All Pokémon that heard the song will faint in three turns!");
        return true;
    }
    if (c == "StartDamageTargetEachTurnIfTargetAsleep")
    {
        if (target.status != BmStatus::SLP || target.nightmare)
            return fail("But it failed!");
        target.nightmare = true;
        BmMsg(ctx, target.name + " began having a nightmare!");
        return true;
    }
    if (c == "StartHealUserEachTurnTrapUserInBattle")
    {
        if (user.ingrain)
            return fail("But it failed!");
        user.ingrain = true;
        BmMsg(ctx, user.name + " planted its roots!");
        return true;
    }
    if (c == "StartHealUserEachTurn")
    {
        if (user.aquaRing)
            return fail("But it failed!");
        user.aquaRing = true;
        BmMsg(ctx, user.name + " surrounded itself with a veil of water!");
        return true;
    }
    if (c == "UserEnduresFaintingThisTurn")
    {
        if (user.endure)
            return fail("But it failed!");
        user.endure = true;
        BmMsg(ctx, user.name + " braced itself!");
        return true;
    }
    if (c == "EnsureNextMoveAlwaysHits")
    {
        user.lockOn = true;
        BmMsg(ctx, user.name + " took aim at " + target.name + "!");
        return true;
    }
    if (c == "BounceBackProblemCausingStatusMoves")
    {
        user.magicCoat = true;
        BmMsg(ctx, user.name + " shrouded itself with Magic Coat!");
        return true;
    }
    if (c == "RaiseUserSpDef1PowerUpElectricMove") // Charge: the stat rise is a stat code
    {
        user.charged = true;
        BmMsg(ctx, user.name + " began charging power!");
        return false; // let the stat code run too
    }
    if (c == "BindTarget" || c == "BindTargetDoublePowerIfTargetUnderwater")
    {
        if (damaging && damage > 0 && !target.bindTurns && !target.fainted)
        {
            target.bindTurns = BmHeld(user) == "GRIPCLAW" ? 7 : static_cast<uint8>(urand(4, 5));
            target.bindStrong = BmHeld(user) == "BINDINGBAND";
            BmMsg(ctx, target.name + " was trapped!");
        }
        return false;
    }

    // ---- healing
    if (c == "HealUserHalfOfTotalHPLoseFlyingTypeThisTurn")
    {
        if (user.hp >= user.maxHp)
            return fail("But it failed!");
        Heal(ctx, user, std::max(1, user.maxHp / 2));
        return true;
    }
    if (c == "HealUserByThreeQuartersOfDamageDone")
    {
        if (damage > 0)
            Heal(ctx, user, std::max(1, damage * 3 / 4));
        return false;
    }
    if (c == "HealUserAndAlliesQuarterOfTotalHP" || c == "HealUserAndAlliesQuarterOfTotalHPCureStatus")
    {
        Heal(ctx, user, std::max(1, user.maxHp / 4));
        if (Has(c, "CureStatus"))
            user.status = BmStatus::None;
        return true;
    }
    if (c == "HealTargetHalfOfTotalHP")
    {
        if (target.hp >= target.maxHp)
            return fail("But it failed!");
        Heal(ctx, target, std::max(1, target.maxHp / 2));
        return true;
    }
    if (c == "HealTargetDependingOnGrassyTerrain")
    {
        Heal(ctx, target, std::max(1, enc.terrain == BmTerrain::Grassy ? target.maxHp * 2 / 3 : target.maxHp / 2));
        return true;
    }
    if (c == "HealUserDependingOnSandstorm")
    {
        Heal(ctx, user, std::max(1, enc.weather == BmWeather::Sand ? user.maxHp * 2 / 3 : user.maxHp / 2));
        return true;
    }
    if (c == "HealUserFullyAndFallAsleep")
    {
        if (user.hp >= user.maxHp || BmHasAbility(user, "INSOMNIA") || BmHasAbility(user, "VITALSPIRIT"))
            return fail("But it failed!");
        user.hp = user.maxHp;
        user.status = BmStatus::SLP;
        user.statusTurns = 3;
        BmMsg(ctx, user.name + " slept and became healthy!");
        return true;
    }
    if (c == "CureUserBurnPoisonParalysis")
    {
        if (user.status != BmStatus::BRN && user.status != BmStatus::PSN && user.status != BmStatus::TOX
            && user.status != BmStatus::PAR)
            return fail("But it failed!");
        user.status = BmStatus::None;
        BmMsg(ctx, user.name + " cured its condition!");
        return true;
    }
    if (c == "CureUserPartyStatus")
    {
        user.status = BmStatus::None;
        if (user.side == 0)
            for (BattlemonBattler& member : enc.party)
                member.status = BmStatus::None;
        BmMsg(ctx, "A soothing aroma cured the team's conditions!");
        return true;
    }
    if (c == "CureTargetBurn")
    {
        if (target.status == BmStatus::BRN)
            target.status = BmStatus::None;
        return false;
    }
    if (c == "CureTargetStatusHealUserHalfOfTotalHP")
    {
        if (target.status == BmStatus::None)
            return fail("But it failed!");
        target.status = BmStatus::None;
        Heal(ctx, user, std::max(1, user.maxHp / 2));
        return true;
    }
    if (c == "UserAddStockpileRaiseDefSpDef1")
    {
        if (user.stockpile >= 3)
            return fail("But it failed!");
        ++user.stockpile;
        BmMsg(ctx, user.name + " stockpiled " + std::to_string(user.stockpile) + "!");
        BmChangeStage(ctx, user, &user, BmStat::Def, 1, true);
        BmChangeStage(ctx, user, &user, BmStat::Spd, 1, true);
        return true;
    }
    if (c == "HealUserDependingOnUserStockpile")
    {
        if (!user.stockpile)
            return fail("But it failed!");
        int32 const divisor = user.stockpile == 1 ? 4 : user.stockpile == 2 ? 2 : 1;
        Heal(ctx, user, std::max(1, user.maxHp / divisor));
        user.stockpile = 0;
        return true;
    }
    if (c == "PowerDependsOnUserStockpile")
    {
        user.stockpile = 0;
        return false;
    }

    // ---- ability changes (battle only: the ability is worked out again from the species afterwards)
    if (c == "SetUserAbilityToTargetAbility")
    {
        if (target.ability.empty())
            return fail("But it failed!");
        SetAbilityMsg(ctx, user, target.ability);
        return true;
    }
    if (c == "SetTargetAbilityToUserAbility")
    {
        if (user.ability.empty())
            return fail("But it failed!");
        SetAbilityMsg(ctx, target, user.ability);
        return true;
    }
    if (c == "UserTargetSwapAbilities")
    {
        if (user.heldItem == "ABILITYSHIELD" || target.heldItem == "ABILITYSHIELD")
            return fail("But it failed!");
        std::swap(user.ability, target.ability);
        BmMsg(ctx, user.name + " swapped abilities with " + target.name + "!");
        return true;
    }
    if (c == "SetTargetAbilityToInsomnia" || c == "SetTargetAbilityToSimple")
    {
        SetAbilityMsg(ctx, target, c == "SetTargetAbilityToInsomnia" ? "INSOMNIA" : "SIMPLE");
        return true;
    }
    if (c == "NegateTargetAbility")
    {
        target.abilitySuppressed = true;
        BmMsg(ctx, target.name + "'s ability was suppressed!");
        return true;
    }
    if (c == "GiveUserStatusToTarget")
    {
        if (user.status == BmStatus::None || target.status != BmStatus::None)
            return fail("But it failed!");
        BmStatus const st = user.status;
        user.status = BmStatus::None;
        user.statusTurns = 0;
        BmTryStatus(ctx, target, &user, st, false);
        return true;
    }

    // ---- reducing PP, calling other moves, delayed damage
    if (c == "LowerPPOfTargetLastMoveBy4" || c == "LowerPPOfTargetLastMoveBy3")
    {
        for (BattlemonSlot& s : target.moves)
            if (s.def && s.def->internalName == target.lastMove)
            {
                s.pp = std::max(0, s.pp - (c == "LowerPPOfTargetLastMoveBy4" ? 4 : 3));
                BmMsg(ctx, target.name + "'s " + s.def->name + " lost PP!");
                return true;
            }
        return fail("But it failed!");
    }
    if (c == "UseRandomMove" && ctx.mgr)
    {
        std::vector<BattlemonMoveDef const*> pool;
        for (auto const& entry : ctx.mgr->Moves())
            if (!CallBanned(entry.first) && !entry.second.name.empty())
                pool.push_back(&entry.second);
        if (pool.empty())
            return fail("But it failed!");
        BattlemonMoveDef const* pick = pool[urand(0, static_cast<uint32>(pool.size() - 1))];
        BmMsg(ctx, "Waggling a finger let it use " + pick->name + "!");
        CallMove(ctx, user, target, *pick);
        return true;
    }
    if ((c == "UseLastMoveUsed" || c == "UseLastMoveUsedByTarget") && ctx.mgr)
    {
        std::string const& name = c == "UseLastMoveUsed" ? enc.lastMoveUsed : target.lastMove;
        BattlemonMoveDef const* def = name.empty() || CallBanned(name) ? nullptr : ctx.mgr->GetMove(name);
        if (!def)
            return fail("But it failed!");
        CallMove(ctx, user, target, *def);
        return true;
    }
    if (c == "UseRandomUserMoveIfAsleep" && ctx.mgr)
    {
        if (user.status != BmStatus::SLP)
            return fail("But it failed!");
        std::vector<BattlemonMoveDef const*> pool;
        for (BattlemonSlot const& s : user.moves)
            if (s.def && !CallBanned(s.def->internalName))
                pool.push_back(s.def);
        if (pool.empty())
            return fail("But it failed!");
        CallMove(ctx, user, target, *pool[urand(0, static_cast<uint32>(pool.size() - 1))]);
        return true;
    }
    if (c == "AttackTwoTurnsLater")
    {
        if (theirs.futureTurns)
            return fail("But it failed!");
        bool crit = false;
        float eff = 1.f;
        BattlemonMoveDef typed = move;
        typed.functionCode = "None";
        theirs.futureDamage = std::max(1, BmCalcDamage(ctx, user, target, typed, crit, eff, 1));
        theirs.futureTurns = 3;
        theirs.futureName = move.name;
        BmMsg(ctx, user.name + " foresaw an attack!");
        return true;
    }

    // ---- double battles
    if (c == "PowerUpAllyMove")
    {
        if (target.hp <= 0 || target.fainted)
            return fail("But it failed!");
        target.helpingHand = true;
        BmMsg(ctx, user.name + " is ready to help " + target.name + "!");
        return true;
    }
    if (c == "RedirectAllMovesToUser" || c == "RedirectAllMovesToTarget")
    {
        BattlemonBattler& who = c == "RedirectAllMovesToUser" ? user : target;
        enc.follow[who.side & 1] = static_cast<int8>(BmSlotOf(enc, who) % 2);
        BmMsg(ctx, who.name + " became the center of attention!");
        return true;
    }
    if (c == "ProtectUserSideFromDamagingMovesIfUserFirstTurn" || c == "ProtectUserSideFromStatusMoves")
    {
        bool const mat = c == "ProtectUserSideFromDamagingMovesIfUserFirstTurn";
        if (mat && !user.firstTurn)
            return fail("But it failed!");
        (mat ? enc.matBlock : enc.craftyShield)[user.side & 1] = true;
        BmMsg(ctx, mat ? user.name + " intends to flip up a mat and block incoming attacks!"
                       : "Crafty Shield protected the team from status moves!");
        return true;
    }
    if (c == "ProtectUserSideFromMultiTargetDamagingMoves" || c == "ProtectUserSideFromPriorityMoves")
    {
        bool& guard = c == "ProtectUserSideFromPriorityMoves" ? enc.quickGuard[user.side & 1] : enc.wideGuard[user.side & 1];
        if (guard)
            return fail("But it failed!");
        guard = true;
        BmMsg(ctx, c == "ProtectUserSideFromPriorityMoves" ? "Quick Guard protected the team!" : "Wide Guard protected the team!");
        return true;
    }
    if (c == "TargetActsNext" || c == "TargetActsLast")
    {
        if (target.actedThisTurn)
            return fail("But it failed!");
        (c == "TargetActsNext" ? enc.actNext : enc.actLast) = static_cast<int8>(BmSlotOf(enc, target));
        BmMsg(ctx, target.name + (c == "TargetActsNext" ? " took the kind offer!" : "'s move was postponed!"));
        return true;
    }
    if (c == "UserSwapsPositionsWithAlly")
    {
        BattlemonBattler* mate = BmAlly(enc, user);
        if (!mate || mate->hp <= 0 || mate->fainted)
            return fail("But it failed!");
        enc.allySwap = static_cast<int8>(BmSlotOf(enc, user));
        BmMsg(ctx, user.name + " and " + mate->name + " switched places!");
        return true;
    }
    if (c == "DamageTargetAlly")
    {
        if (BattlemonBattler* mate = BmAlly(enc, target); mate && mate->hp > 0 && !mate->fainted && !BmHasAbility(*mate, "MAGICGUARD"))
        {
            BmApplyDamage(ctx, *mate, std::max(1, mate->maxHp / 16), nullptr, nullptr);
            BmMsg(ctx, mate->name + " was hurt by the splash!");
        }
        return false;
    }
    if (c == "DoesNothingFailsIfNoAlly")
    {
        BattlemonBattler* mate = BmAlly(enc, user);
        if (!mate || mate->hp <= 0 || mate->fainted)
            return fail("But it failed!");
        BmMsg(ctx, user.name + " and " + mate->name + " held hands!");
        return true;
    }

    // ---- small things that only need doing
    if (c == "RaiseGrassBattlersDef1" || c == "RaiseGroundedGrassBattlersAtkSpAtk1")
    {
        bool const flower = c == "RaiseGrassBattlersDef1";
        for (BattlemonBattler* b : { &user, &target })
            if (BmHasType(*b, "GRASS") && (flower || BmGrounded(*b, enc)))
            {
                if (flower)
                    BmChangeStage(ctx, *b, &user, BmStat::Def, 1, false);
                else
                {
                    BmChangeStage(ctx, *b, &user, BmStat::Atk, 1, false);
                    BmChangeStage(ctx, *b, &user, BmStat::Spa, 1, false);
                }
            }
        return true;
    }
    if (c == "RaisePlusMinusUserAndAlliesDefSpDef1" || c == "RaisePlusMinusUserAndAlliesAtkSpAtk1")
    {
        if (!BmHasAbility(user, "PLUS") && !BmHasAbility(user, "MINUS"))
            return fail("But it failed!");
        bool const defense = c == "RaisePlusMinusUserAndAlliesDefSpDef1";
        BmChangeStage(ctx, user, &user, defense ? BmStat::Def : BmStat::Atk, 1, true);
        BmChangeStage(ctx, user, &user, defense ? BmStat::Spd : BmStat::Spa, 1, true);
        return true;
    }
    if (c == "LowerPoisonedTargetAtkSpAtkSpd1")
    {
        if (target.status != BmStatus::PSN && target.status != BmStatus::TOX)
            return fail("But it failed!");
        for (BmStat st : { BmStat::Atk, BmStat::Spa, BmStat::Spe })
            BmChangeStage(ctx, target, &user, st, -1, false);
        return true;
    }
    if (Has(c, "DoesNothing") || c == "AddMoneyGainedFromBattle" || c == "DoubleMoneyGainedFromBattle")
    {
        if (c != "AddMoneyGainedFromBattle")
            BmMsg(ctx, "But nothing happened!");
        return true;
    }
    (void)targetFainted;
    return false;
}

// Damage from a Brick Break style move removes the target's screens first.
void BmBreakScreens(BmCtx& ctx, BattlemonBattler& target, BattlemonMoveDef const& move)
{
    if (!ctx.enc || move.functionCode.find("RemoveScreens") != 0)
        return;
    BmSideState& s = SideOf(ctx, target);
    if (s.reflect || s.lightScreen || s.auroraVeil)
    {
        s.reflect = s.lightScreen = s.auroraVeil = 0;
        BmMsg(ctx, "The screens shattered!");
    }
}

// Everything that ticks down or hurts at the end of a round, for one battler.
void BmBattlerEndOfRound(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& other)
{
    if (!ctx.enc || b.fainted || b.hp <= 0)
    {
        b.actedThisTurn = false;
        return;
    }
    BattlemonEncounter& enc = *ctx.enc;
    bool const magic = BmHasAbility(b, "MAGICGUARD");
    BmExtraEndOfRound(ctx, b, other);
    BmAbilityEndOfRoundExtra(ctx, b, other);
    if (b.fainted || b.hp <= 0)
    {
        b.actedThisTurn = false;
        return;
    }
    if (b.noEscape && b.noEscape != 255)
        --b.noEscape;
    // Octolock squeezes while its holder is still the foe in front of it.
    if (b.octolocked && b.trappedBy >= 0 && b.trappedBy == BmTrapKey(other) && !other.fainted && other.hp > 0)
    {
        BmChangeStage(ctx, b, &other, BmStat::Def, -1, false);
        BmChangeStage(ctx, b, &other, BmStat::Spd, -1, false);
    }
    if (b.leechSeed && !other.fainted && other.hp > 0 && !magic)
    {
        int32 const drain = std::max(1, b.maxHp / 8);
        BmApplyDamage(ctx, b, drain, nullptr, nullptr);
        BmMsg(ctx, b.name + "'s health is sapped by Leech Seed!");
        if (BmHasAbility(b, "LIQUIDOOZE"))
        {
            BmApplyDamage(ctx, other, drain, nullptr, nullptr);
            BmMsg(ctx, other.name + " sucked up the liquid ooze!");
        }
        else
            other.hp = std::min(other.maxHp, other.hp + drain);
    }
    if (b.hp > 0 && b.bindTurns && !magic)
    {
        --b.bindTurns;
        BmApplyDamage(ctx, b, std::max(1, b.maxHp / (b.bindStrong ? 6 : 8)), nullptr, nullptr);
        BmMsg(ctx, b.name + " is hurt by the binding!");
        if (!b.bindTurns)
            BmMsg(ctx, b.name + " was freed!");
    }
    if (b.hp > 0 && b.nightmare)
    {
        if (b.status == BmStatus::SLP && !magic)
        {
            BmApplyDamage(ctx, b, std::max(1, b.maxHp / 4), nullptr, nullptr);
            BmMsg(ctx, b.name + " is locked in a nightmare!");
        }
        else
            b.nightmare = false;
    }
    if (b.hp > 0 && (b.ingrain || b.aquaRing))
        Heal(ctx, b, std::max(1, b.maxHp / 16), b.ingrain ? " absorbed nutrients with its roots!" : "'s veil restored HP!");
    if (b.hp > 0 && enc.terrain == BmTerrain::Grassy && BmGrounded(b, enc))
        Heal(ctx, b, std::max(1, b.maxHp / 16), " is healed by the grassy terrain!");
    if (b.hp > 0 && b.perish)
    {
        --b.perish;
        if (b.perish == 0)
        {
            b.hp = 0;
            b.fainted = true;
            BmMsg(ctx, b.name + "'s perish count fell to 0!");
        }
        else
            BmMsg(ctx, b.name + "'s perish count fell to " + std::to_string(b.perish) + "!");
    }
    if (b.taunt && --b.taunt == 0)
        BmMsg(ctx, b.name + "'s taunt wore off!");
    if (b.encore && --b.encore == 0)
        BmMsg(ctx, b.name + "'s encore ended!");
    if (b.disable && --b.disable == 0)
    {
        b.disabledMove.clear();
        BmMsg(ctx, b.name + " is no longer disabled!");
    }
    if (b.magnetRise)
        --b.magnetRise;
    if (b.slowStart)
        --b.slowStart;
    if (BmHasAbility(b, "HEALER"))
        if (BattlemonBattler* mate = BmAlly(enc, b); mate && mate->hp > 0 && mate->status != BmStatus::None && urand(1, 100) <= 30)
        {
            mate->status = BmStatus::None;
            mate->statusTurns = 0;
            BmMsg(ctx, b.name + "'s Healer cured " + mate->name + "!");
        }
    b.endure = false;
    b.actedThisTurn = false;
    b.firstTurn = false;
}

// Once per round, after both battlers: field timers, Wish and Future Sight.
void BmFieldEndOfRound(BmCtx& ctx, BattlemonBattler& a, BattlemonBattler& b)
{
    if (!ctx.enc)
        return;
    BattlemonEncounter& enc = *ctx.enc;
    for (BattlemonBattler* active : { &a, &b })
    {
        BmSideState& s = enc.sides[active->side & 1];
        if (s.wishTurns && --s.wishTurns == 0)
            Heal(ctx, *active, s.wishHeal, "'s wish came true!");
        if (s.futureTurns && --s.futureTurns == 0 && !active->fainted && active->hp > 0)
        {
            BmMsg(ctx, active->name + " took the " + s.futureName + " attack!");
            BmApplyDamage(ctx, *active, s.futureDamage, nullptr, nullptr);
        }
    }
    for (BmSideState& s : enc.sides)
    {
        EndTimer(ctx, s.reflect, "Reflect wore off!");
        EndTimer(ctx, s.lightScreen, "Light Screen wore off!");
        EndTimer(ctx, s.auroraVeil, "Aurora Veil wore off!");
        EndTimer(ctx, s.tailwind, "The tailwind petered out!");
        EndTimer(ctx, s.mist, "The mist faded!");
        EndTimer(ctx, s.safeguard, "Safeguard wore off!");
    }
    EndTimer(ctx, enc.trickRoom, "The twisted dimensions returned to normal!");
    EndTimer(ctx, enc.gravity, "Gravity returned to normal!");
    EndTimer(ctx, enc.mudSport, "The effects of Mud Sport faded!");
    EndTimer(ctx, enc.waterSport, "The effects of Water Sport faded!");
    BmExtraFieldEndOfRound(ctx, a, b);
    if (enc.terrainTurns && --enc.terrainTurns == 0)
    {
        enc.terrain = BmTerrain::None;
        BmMsg(ctx, "The terrain returned to normal!");
    }
}
