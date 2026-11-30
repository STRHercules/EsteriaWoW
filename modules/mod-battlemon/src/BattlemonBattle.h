#ifndef BATTLEMON_BATTLE_H
#define BATTLEMON_BATTLE_H

#include "BattlemonDoublesRules.h"
#include "BattlemonSession.h"
#include "BattlemonTypes.h"

#include <string>
#include <functional>

class BattlemonMgr;

struct BmCtx
{
    BattlemonSession* session = nullptr;
    BattlemonMgr* mgr = nullptr;
    BattlemonEncounter* enc = nullptr;
    bool uturn = false;
    // Switching moves: who switches itself out (U-turn, Baton Pass, Teleport, Parting Shot), whether its boosts pass,
    // whether it was a status move (Teleport: a wild Pokemon flees), and who is forced out (Roar, Dragon Tail).
    // `pursuit` is set while Pursuit strikes a Pokemon that is switching out (double power).
    BattlemonBattler* uturnBy = nullptr;
    bool batonPass = false;
    bool teleport = false;
    BattlemonBattler* dragged = nullptr;
    bool pursuit = false;
    // Double battles: the damage factor for a move that hits several battlers, whether to skip the "used" line for
    // the second target of one move, and the scene slots (side * 2 + position) of the user and target for animation.
    float spreadMul = 1.f;
    bool quietUse = false;
    int animActor = -1;
    int animTarget = -1;
    // Each side's whole team when the engine has one (Beat Up, Assist, Healing Wish, Supreme Overlord); side 0 of a
    // wild battle falls back to enc->party. See BmTeam.
    std::vector<BattlemonBattler>* teams[2] = {};
    // Raids: a spread move from the boss runs in waveCount waves; bindWave(w) puts wave w's raiders in slots 0 and 1.
    int waveCount = 0;
    std::function<void(int)> bindWave = {};
    std::function<void(std::string const&)> output = {};
    std::function<void(bool, std::string const&)> animation = {};
};

bool BmHasAbility(BattlemonBattler const& b, char const* id);
bool BmMoveHasFlag(BattlemonMoveDef const& m, char const* flag);
bool BmHasType(BattlemonBattler const& b, char const* type);
std::string BmType1(BattlemonBattler const& b);
std::string BmType2(BattlemonBattler const& b);
std::string BmPickAbility(BattlemonSpecies const* s, uint8 slot);
void BmInitBattler(BattlemonBattler& b);
void BmResetStages(BattlemonBattler& b);
// False when a Choice item has locked `b` into a different move (a locked move with no PP left frees it).
bool BmMoveAllowed(BattlemonBattler const& b, BattlemonSlot const& slot);
// Eats a berry whose condition is now met.
void BmHeldItemCheck(BmCtx& ctx, BattlemonBattler& b);

float BmStageMul(int8 stage);
float BmAccStageMul(int8 stage);
uint32 BmEffectiveSpeed(BattlemonBattler const& b, BattlemonEncounter const& enc);
std::string BmStatusCode(BmStatus s);
std::string BmWeatherCode(BmWeather w);

void BmMsg(BmCtx& ctx, std::string const& text);
void BmApplyDamage(BmCtx& ctx, BattlemonBattler& target, int32 dmg, BattlemonBattler* user, BattlemonMoveDef const* move);
bool BmTryStatus(BmCtx& ctx, BattlemonBattler& target, BattlemonBattler* source, BmStatus st, bool silentFail);
bool BmChangeStage(BmCtx& ctx, BattlemonBattler& target, BattlemonBattler* source, BmStat stat, int8 delta, bool selfChange);
void BmSetWeather(BmCtx& ctx, BmWeather w, uint8 turns, BattlemonBattler* setter);

bool BmImmuneToMove(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler& target, BattlemonMoveDef const& move, bool show);
bool BmCanAct(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& foe);
void BmOnSwitchIn(BmCtx& ctx, BattlemonBattler& incoming, BattlemonBattler& foe, bool hazards = true);
void BmOnSwitchOut(BattlemonBattler& leaving);
void BmOnBeingHit(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move);
void BmEndOfRound(BmCtx& ctx, BattlemonBattler& a, BattlemonBattler& b);
void BmEndOfRoundMulti(BmCtx& ctx, BattlemonBattler* const* act, int n);
void BmEndOfRoundAbility(BmCtx& ctx, BattlemonBattler& b, BattlemonEncounter& enc, BattlemonBattler const& other);

bool BmStatusImmune(BattlemonBattler const& b, BmStatus st);
bool BmStatLossBlocked(BattlemonBattler const& target, BattlemonBattler const* source);
bool BmWeatherSuppressed(BattlemonEncounter const& enc, BattlemonBattler const& a, BattlemonBattler const& b);
float BmSpeedWeatherMul(BattlemonBattler const& b, BattlemonEncounter const& enc);
float BmAccuracyAbilityMul(BattlemonBattler const& user, BattlemonBattler const& target);
float BmEvasionWeatherMul(BattlemonBattler const& target, BattlemonEncounter const& enc, BattlemonBattler const& other);
float BmUserAtkMul(BattlemonBattler const& user, BattlemonMoveDef const& move);
float BmTargetDefMul(BattlemonBattler const& target, BattlemonMoveDef const& move, bool crit);
float BmAfterEffMul(BattlemonBattler const& user, BattlemonBattler const& target, float eff);

int32 BmCalcDamage(BmCtx& ctx, BattlemonBattler const& atk, BattlemonBattler const& def,
                   BattlemonMoveDef const& move, bool& crit, float& eff, uint8 hitCount);
void BmExecuteMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonSlot& slot, bool isPlayer);
void BmRunSingleAction(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonSlot* slot, bool isPlayer);
struct BmActionPlan
{
    BattlemonSlot* slot = nullptr;
    bool spendPp = true;
    bool ok = false;
    bool continuing = false; // the second turn of a charging or locked move
};
BmActionPlan BmBeginAction(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& foe, BattlemonSlot* slot,
                           BattlemonSlot& scratch);

// ---- BattlemonDoubles.cpp: double battles (slot = side * 2 + position; see BattlemonEncounter::actives)
int BmSlotOf(BattlemonEncounter const& enc, BattlemonBattler const& b);
BattlemonBattler* BmAlly(BattlemonEncounter const& enc, BattlemonBattler const& b);
unsigned BmAliveMask(BattlemonEncounter const& enc);
BattlemonDoublesRules::OrderKey BmDoublesKey(BmCtx& ctx, int slot, BattlemonSlot const* move);
void BmDoublesRunMove(BmCtx& ctx, int actorSlot, BattlemonSlot* move, int chosen);
void BmOnSwitchInDoubles(BmCtx& ctx, BattlemonBattler& incoming);
void BmDoublesEndOfRound(BmCtx& ctx);

bool BmApplyFunctionCode(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target,
                         BattlemonMoveDef const& move, int32 damage, bool targetFainted, bool additional);
bool BmIsProtectMove(BattlemonMoveDef const& move);
bool BmIsOHKOMove(BattlemonMoveDef const& move);
bool BmIsTwoTurnMove(BattlemonMoveDef const& move);
bool BmIsRechargeMove(BattlemonMoveDef const& move);
uint8 BmHitCount(BattlemonMoveDef const& move);
float BmRecoilFraction(BattlemonMoveDef const& move);
// A copy of the move with its type and power settled for this use (Hidden Power, Weather Ball, Eruption, Facade...).
BattlemonMoveDef BmResolveMove(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target,
                               BattlemonMoveDef const& move);
// True for moves that deal a set amount; `out` is that amount (0 = the move fails, e.g. Counter with nothing to counter).
bool BmFixedDamage(BattlemonMoveDef const& move, BattlemonBattler const& user, BattlemonBattler const& target,
                   int32& out);
// A copy of the move with its type and power settled for this use (Hidden Power, Weather Ball, Eruption, Facade...).
BattlemonMoveDef BmResolveMove(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target,
                               BattlemonMoveDef const& move);
// True for moves that deal a set amount; `out` is that amount (0 = the move fails, e.g. Counter with nothing to counter).
bool BmFixedDamage(BattlemonMoveDef const& move, BattlemonBattler const& user, BattlemonBattler const& target,
                   int32& out);
bool BmDrainsHalf(BattlemonMoveDef const& move);

// ---- BattlemonField.cpp: field effects and lasting battle effects
bool BmGrounded(BattlemonBattler const& b, BattlemonEncounter const& enc);
void BmClearVolatiles(BattlemonBattler& b);
void BmSetTerrain(BmCtx& ctx, BmTerrain terrain, uint8 turns);
void BmApplyHazards(BmCtx& ctx, BattlemonBattler& incoming);
float BmFieldDamageMul(BmCtx& ctx, BattlemonBattler const& atk, BattlemonBattler const& def,
                       BattlemonMoveDef const& move, bool crit);
bool BmFieldBlocksStatus(BmCtx& ctx, BattlemonBattler const& target, BattlemonBattler const* source, BmStatus st);
int32 BmMovePriority(BattlemonBattler const& b, BattlemonMoveDef const& m, BattlemonEncounter const& enc);
uint32 BmOrderSpeed(BattlemonBattler const& b, BattlemonEncounter const& enc);
bool BmPrepareMove(BmCtx& ctx, BattlemonBattler& user, BattlemonSlot*& slot);
bool BmMoveFailsEarly(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move);
void BmAfterAction(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move);
// ---- BattlemonSwitchItems.cpp: trapping, forced switches, Baton Pass and item moves
// Identifies a battler for trapping: side and party slot.
int32 BmTrapKey(BattlemonBattler const& b);
// False (with "X can't escape!" in why) when a voluntary switch or flight is blocked by a trap, Fairy Lock, binding or
// a foe's Shadow Tag / Arena Trap / Magnet Pull. Ghost types and Shed Shell always get away.
bool BmCanSwitch(BattlemonBattler const& self, std::vector<BattlemonBattler const*> const& foes, std::string* why);
BmBatonState BmCaptureBaton(BattlemonBattler const& from);
void BmApplyBaton(BmCtx& ctx, BmBatonState& state, BattlemonBattler& to);
// A held Leppa Berry gives a move that has just run out of PP ten back, and is eaten.
void BmLeppaCheck(BmCtx& ctx, BattlemonBattler& user, BattlemonSlot& slot);
// Fling's power for the item it would throw (0 = nothing to throw).
int32 BmFlingPower(std::string const& item);
// Trap, switch and item move effects; true when the move's code was one of them.
bool BmApplySwitchItemMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                           int32 damage, bool targetFainted);
bool BmApplyFieldMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                      int32 damage, bool targetFainted);
void BmBreakScreens(BmCtx& ctx, BattlemonBattler& target, BattlemonMoveDef const& move);
void BmBattlerEndOfRound(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& other);
void BmFieldEndOfRound(BmCtx& ctx, BattlemonBattler& a, BattlemonBattler& b);

float BmTypeEff(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target, std::string const& type);

// ---- BattlemonAbilities.cpp: reactions that need to know what just happened
// After a damaging move landed (ko = the target fainted).
void BmAbilityAfterHit(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                       int32 damage, bool crit, bool ko);
// A stat of `target` was lowered by `source`; returns true when the drop is reflected away.
void BmAbilityOnStatDrop(BmCtx& ctx, BattlemonBattler& target, BattlemonBattler* source);
// The move type after Pixilate, Refrigerate, Normalize, Liquid Voice and friends.
std::string BmAbilityMoveType(BattlemonBattler const& user, BattlemonMoveDef const& move);

// ---- BattlemonMovesExtra.cpp: the rest of the move catalog (see the file comment)
std::vector<BattlemonBattler>* BmTeam(BmCtx& ctx, uint8 side);
// Illusion breaks (a damaging hit, switching out); ctx null: quietly.
void BmEndIllusion(BmCtx* ctx, BattlemonBattler& b);
// The held item, or "" while Embargo, Klutz or Magic Room switch it off.
std::string const& BmHeld(BattlemonBattler const& b);
// Records an item the battler used up (Recycle, Belch, Cud Chew, Harvest).
void BmNoteConsumed(BattlemonBattler& b, std::string const& item);
bool BmTransform(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target);
void BmClearExtraVolatiles(BattlemonBattler& b);
// Start of a round, once per battler before anyone moves, with the move it chose (null for a switch): records the
// plan (Me First, Sucker Punch, Upper Hand), rolls Quick Claw / Quick Draw and starts Beak Blast's heat.
// Also Mega Evolves a Pokemon holding its Mega Stone (once per side per battle); `foe` (or the doubles field) is who
// its new ability acts on.
void BmRoundStart(BmCtx& ctx, BattlemonBattler& b, BattlemonMoveDef const* move, BattlemonBattler* foe = nullptr);
void BmResolveExtra(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target, BattlemonMoveDef& m);
bool BmExtraFailsEarly(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move);
// True when `move` reaches a target that is in the sky, underground or underwater (Gust, Earthquake, Surf...).
bool BmHitsSemiInvulnerable(BmCtx& ctx, BattlemonBattler const& user, BattlemonMoveDef const& move,
                            BattlemonBattler const& target);
void BmExtraAccuracy(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target,
                     BattlemonMoveDef const& move, int32& acc);
// The move missed or the target was immune (Jump Kick crash damage, Rollout ends, Blunder Policy).
void BmMoveMissed(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move);
// Per-hit powers for Beat Up and Triple Kick; empty for an ordinary move.
std::vector<int32> BmHitPowers(BmCtx& ctx, BattlemonBattler const& user, BattlemonMoveDef const& move);
// Bide's storing and unleashing; true when it took the turn.
bool BmBideTurn(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move);
// A self-targeting status move stolen by Snatch; true when it was.
bool BmSnatched(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move);
// True = fully handled; false lets the generic stat and status codes run as well.
bool BmApplyExtraMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                      int32 damage, bool targetFainted);
void BmExtraAfterAction(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move);
void BmExtraEndOfRound(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& other);
void BmExtraFieldEndOfRound(BmCtx& ctx, BattlemonBattler& a, BattlemonBattler& b);
void BmExtraSwitchIn(BmCtx& ctx, BattlemonBattler& incoming);
// BattlemonField.cpp: uses `def` as a free move (Metronome, Instruct, Nature Power, Assist), and the moves those skip.
void BmCallMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& def);
bool BmCallBanned(std::string const& move);
// A contact move that hit Spiky Shield, King's Shield, Baneful Bunker or Obstruct pays for it.
void BmProtectContact(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target);

// ---- BattlemonAbilitiesExtra.cpp: the abilities added in the parity rounds
void BmAbilitySwitchInExtra(BmCtx& ctx, BattlemonBattler& incoming, BattlemonBattler& foe);
// Damage multiplier from abilities and items on either side that the older hooks do not cover.
float BmExtraDamageMul(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target,
                       BattlemonMoveDef const& move);
// After a move that landed (damage > 0) or a status move that worked: Dancer, Opportunist, item and ability reactions.
void BmAfterMoveUsed(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                     int32 damage, float eff, int8 const* userStagesBefore);
void BmAbilityEndOfRoundExtra(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& other);
void BmOnSwitchOutExtra(BattlemonBattler& leaving);
// Stance Change picks its forme right before the move.
void BmAbilityBeforeMove(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move);
// Ice Face: a physical hit is taken by the ice instead; true when it was.
bool BmIceFaceBlocks(BmCtx& ctx, BattlemonBattler& target, BattlemonMoveDef const& move);

#endif
