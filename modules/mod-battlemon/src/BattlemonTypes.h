#ifndef BATTLEMON_TYPES_H
#define BATTLEMON_TYPES_H

#include "Define.h"
#include "ObjectGuid.h"
#include "BattlemonStats.h"

#include <string>
#include <vector>

enum class BmStatus : uint8
{
    None = 0,
    BRN,
    PAR,
    SLP,
    PSN,
    TOX,
    FRZ
};

enum class BmWeather : uint8
{
    None = 0,
    Rain,
    Sun,
    Sand,
    Hail
};

enum class BmTerrain : uint8
{
    None = 0,
    Electric,
    Grassy,
    Misty,
    Psychic
};

enum class BmStat : uint8
{
    Atk = 0,
    Def = 1,
    Spa = 2,
    Spd = 3,
    Spe = 4,
    Acc = 5,
    Eva = 6
};

struct BattlemonSpecies
{
    uint32 id = 0;
    std::string internalName;
    std::string name;
    std::string type1;
    std::string type2;
    uint32 hp = 1;
    uint32 atk = 1;
    uint32 def = 1;
    uint32 spa = 1;
    uint32 spd = 1;
    uint32 spe = 1;
    std::string genderRatio;
    std::string growthRate;
    uint32 baseExp = 0;
    uint32 catchRate = 0;
    std::string evolutions;
    std::string sprite;
    std::string ability1;
    std::string ability2;
    std::string hiddenAbility;
    std::string eggGroups; // "Monster,Grass"; "Undiscovered" cannot breed, "Ditto" breeds with anything
    uint32 hatchSteps = 5120;
    float weight = 1.0f;     // kg
    uint32 baseHappiness = 70; // the friendship a new one starts with
    // EVs a foe of this species gives, in BattlemonStats::Stat order; all zero if the table has no row.
    uint8 evYield[BattlemonStats::Stat::COUNT] = {};
};

struct BattlemonForm
{
    uint32 id = 0;
    uint32 speciesId = 0;
    std::string sprite;
    std::string variant;
    std::string name;
    std::string backSprite;
};

struct BattlemonMoveDef
{
    uint32 id = 0;
    std::string internalName;
    std::string name;
    std::string type;
    std::string category;
    int32 power = 0;
    int32 accuracy = 100;
    int32 pp = 5;
    int32 priority = 0;
    std::string functionCode;
    std::string flags;
    int32 effectChance = 0;
    std::string target;     // User, NearOther, FoeSide, ...
};

struct BattlemonItemDef
{
    uint32 id = 0; // battlemon_items.id; its WoW item is BattlemonBall::BagItemEntry(id)
    std::string internalName;
    std::string name;
    std::string battleUse;  // "OnPokemon", "OnFoe", or empty
    std::string healAmount; // a number, "full", "half", "quarter", or empty
    uint32 pocket = 0;      // Essentials pocket: 2 medicine, 3 balls, 5 berries, 7 battle items
};

// One line in the shop. Priced in Battlemon Points rather than the catalog's
// Pokemon dollars, which are on a completely different scale.
struct BattlemonShopEntry
{
    std::string itemInternal;
    uint32 cost = 0;
    uint32 sortOrder = 0;
};

struct BattlemonLearn
{
    uint32 level = 1;
    std::string moveInternal;
};

// Per-form replacements for the species pools; only forms Essentials actually
// defines (Alolan, Galarian, Rotom appliances, ...) have these.
struct BattlemonFormMoves
{
    std::vector<BattlemonLearn> levelUp;
    std::vector<std::string> tutor;
};

// One entry the move manager may offer for an owned Pokémon.
struct BattlemonLegalMove
{
    std::string moveInternal;
    uint32 level = 0;   // level it is learned at; 0 for tutor moves
    bool tutor = false; // tutor moves cost points unless already taught
    bool taught = false;
};

struct BattlemonSlot
{
    BattlemonMoveDef const* def = nullptr;
    int32 pp = 0;
    int32 maxPp = 0;
};

struct BattlemonOwned
{
    uint32 id = 0;
    uint32 guid = 0;
    uint32 formId = 0;
    uint32 speciesId = 25;
    std::string sprite;
    uint32 level = 1;
    uint32 exp = 0;
    char gender = 'M';
    // hp 0 means fainted. faintedAt is the unix time it went down, so the
    // revive timer can run without a background task.
    uint32 hp = 0;
    uint32 faintedAt = 0;
    bool shiny = false;
    BattlemonStats::Individual ind;
    std::string heldItem; // battlemon_items.internal_name, empty = none
    std::string move[4];
    std::string nickname; // empty = the species name
    uint8 box = 0;        // storage box 1-8, 0 = none (only shown under ALL)
    // Where it came from, written once by InsertOwned (battlemon_owned.ball / met_*); LoadOwned does not read them.
    std::string ball = "POKEBALL"; // the ball it was caught in (its sealed item is that ball)
    uint8 metHow = 0;              // BattlemonBall::Met
    uint32 metZone = 0;            // AreaTable id of the zone it was met in, 0 = unknown
};

struct BattlemonAccount
{
    uint32 guid = 0;
    uint32 nextEncounterAt = 0;
    uint32 points = 0;
    uint32 ballsGrantedDay = 0;
    uint32 encounterCount = 0;
};

struct BattlemonBattler
{
    uint32 ownedId = 0;
    uint32 formId = 0;
    uint32 speciesId = 0;
    uint32 partySlot = 0;
    BattlemonSpecies const* species = nullptr;
    BattlemonForm const* form = nullptr;
    std::string name;
    std::string sprite;
    std::string backSprite;
    uint32 level = 1;
    uint32 exp = 0;
    char gender = 'M';
    bool shiny = false;
    BattlemonStats::Individual ind;
    std::string heldItem;   // consumed (cleared) in battle by berries and the Focus Sash
    std::string choiceMove; // the move a Choice item has locked this battler into
    int32 hp = 1;
    int32 maxHp = 1;
    uint32 atk = 1;
    uint32 def = 1;
    uint32 spa = 1;
    uint32 spd = 1;
    uint32 spe = 1;
    std::vector<BattlemonSlot> moves;
    bool fainted = false;
    bool fought = false; // has been on the field this battle (EXP: a participant)
    uint8 wildRank = 0;  // a wild Alpha (1) or Boss (2) from the overworld (BattlemonOverworld::Rank)
    bool caught = false; // a wild Pokemon caught mid-battle: it left the field, no catch prompt after

    std::string ability;
    BmStatus status = BmStatus::None;
    uint8 statusTurns = 0;
    uint8 confuseTurns = 0;
    bool flinch = false;
    int8 stages[7] = {}; // BmStat order
    bool focusEnergy = false; // +2 critical-hit stages until it leaves the field
    bool laserFocus = false;  // the next hit is a critical hit
    float weightShift = 0.f;  // kg added to the species weight in battle (Autotomize takes 100 off)

    // Which team it fights for (0 the player's, 1 the foe's), and the effects that last while it is out.
    uint8 side = 0;
    int32 substitute = 0;     // HP left in its Substitute
    bool leechSeed = false;
    uint8 taunt = 0;          // turns left
    bool torment = false;
    uint8 encore = 0;
    uint8 disable = 0;
    std::string disabledMove;
    std::string lastMove;     // the move it used last, for Torment, Encore, Copycat
    bool infatuated = false;
    bool destinyBond = false;
    uint8 perish = 0;         // turns until it faints; 0 = not counting
    bool nightmare = false;
    bool ingrain = false;
    bool aquaRing = false;
    bool endure = false;
    uint8 stockpile = 0;
    bool lockOn = false;      // its next move cannot miss
    uint8 bindTurns = 0;
    bool bindStrong = false;  // bound by a Binding Band holder: 1/6 a round instead of 1/8
    std::string lockedMove;   // Outrage and friends
    uint8 lockedTurns = 0;
    bool truantSkip = false;
    uint8 obeyCap = 0; // the trainer's badge cap when this Pokemon is above it (it may ignore orders); 0 = obeys
    // Trapping (Mean Look and friends): the battler that holds it here (BmTrapKey), -1 when free. Released when either
    // of them leaves the field.
    int32 trappedBy = -1;
    bool octolocked = false;  // Octolock: loses Defense and Sp. Def at the end of every round while held
    uint8 noEscape = 0;       // Fairy Lock: rounds it cannot switch or flee
    // Item moves (Trick, Knock Off, Thief...) only last the battle: the item it came in with, and whether a move took
    // or swapped it. A consumed berry or Focus Sash stays consumed.
    std::string itemOrigin;
    bool itemMoved = false;
    bool hadItem = false;     // held an item when the battle began (Unburden)
    uint8 slowStart = 0;
    bool abilitySuppressed = false;
    bool disguiseBroken = false;
    uint8 magnetRise = 0;
    bool charged = false;     // Charge: the next Electric move hits twice as hard
    bool actedThisTurn = false;
    bool firstTurn = true;
    bool magicCoat = false;
    bool helpingHand = false; // its ally gave it a boost this turn
    int8 targetSlot = -1;     // the slot (side * 2 + position) its charging move was aimed at
    uint8 streak = 0;         // times in a row it has used the same move (Fury Cutter, Echoed Voice)
    int32 lastHitDamage = 0;  // damage taken this turn, for Counter and Mirror Coat
    bool lastHitPhysical = false;
    bool protectThisTurn = false;
    bool protectLastTurn = false;
    bool charging = false;
    std::string chargeMove;
    bool semiInvuln = false;
    bool mustRecharge = false;
    bool flashFire = false;
    uint8 yawn = 0;
    bool typeOverridden = false;
    std::string typeOverride1;
    std::string typeOverride2;

    // ---- BattlemonMovesExtra.cpp
    // The moves it came in with while Transform or Mimic replaced them (PersistBattler saves these instead).
    std::vector<BattlemonSlot> movesOrigin;
    bool transformed = false;
    // Atk, Def, SpA, SpD, Spe before Transform or a form change rewrote them; restored when it leaves the field.
    bool statsSaved = false;
    uint32 statsOrigin[5] = {};
    bool gassed = false;         // a foe's Neutralizing Gas is switching its ability off
    bool nervous = false;        // a foe's Unnerve: it cannot eat berries
    bool lastMoveFailed = false; // its last move missed or failed (Stomping Tantrum)
    uint8 usedMoves = 0;         // bit per move slot used since it came in (Last Resort)
    uint8 rollout = 0;           // Rollout / Ice Ball hits in a row
    bool curled = false;         // Defense Curl doubles Rollout
    uint8 bideTurns = 0;
    int32 bideDamage = 0;
    uint8 foresight = 0;         // 1 Foresight / Odor Sleuth, 2 Miracle Eye
    bool smackedDown = false;    // grounded by Smack Down / Thousand Arrows
    uint8 healBlock = 0;
    uint8 embargo = 0;
    bool magicRoomed = false;    // a Magic Room is up: its item does nothing
    bool imprison = false;
    uint8 throatChop = 0;
    bool powdered = false;
    bool electrified = false;
    bool snatching = false;
    bool cursed = false;
    bool tarShot = false;
    bool noRetreat = false;
    std::string addedType;       // Trick-or-Treat / Forest's Curse
    std::string consumedItem;    // the last item it used up (Recycle, Harvest, Cud Chew)
    bool ateBerry = false;       // Belch
    bool statsRaised = false;    // this turn (Burning Jealousy)
    bool statsLowered = false;   // this turn (Lash Out)
    bool glaiveRush = false;     // Glaive Rush: moves against it cannot miss and hit twice as hard until it acts again
    uint8 timesHit = 0;          // hits taken this battle, up to 6 (Rage Fist); kept through switching
    bool saltCure = false;       // Salt Cure: 1/8 a round (1/4 for Water and Steel types)
    uint8 syrupBomb = 0;         // Syrup Bomb: rounds left of losing a Speed stage
    // ---- BattlemonAbilitiesExtra.cpp
    uint8 cudChew = 0;           // rounds until the eaten berry comes back up
    int8 paradoxStat = -1;       // the stat Protosynthesis / Quark Drive boosts (BmStat), -1 none
    bool paradoxItem = false;    // that boost came from a Booster Energy
    bool formChanged = false;    // Zen Mode, Schooling, Shields Down, Stance Change blade, Hunger Switch...
    bool iceFaceBroken = false;
    bool heroForm = false;       // Zero to Hero: switched out once, comes back as Hero
    bool illusion = false;       // Illusion is still up
    bool gulp = false;           // Gulp Missile: holding something to spit
    uint8 fallenAllies = 0;      // Supreme Overlord
    bool tookTurn = false;       // moved this round before the target did not (Analytic uses target.actedThisTurn)
    // ---- 2026-11-26 round (BmRoundStart and the moves / items it serves)
    bool quickFirst = false;     // Quick Claw / Quick Draw: acts first in its priority bracket this round
    std::string plannedMove;     // the move it chose this round (Me First, Upper Hand, Thunderclap)
    bool beakBlast = false;      // heating its beak: contact burns the attacker until it moves
    bool grudge = false;         // Grudge: the move that knocks it out loses all its PP
    bool rage = false;           // Rage: every hit taken raises its Attack
    uint8 uproar = 0;            // Uproar uses left
    bool skyDropped = false;     // carried up by Sky Drop: cannot act
    bool battleBond = false;     // Battle Bond has fired (once a battle, kept through switching)
    // Mega Evolution lasts the battle, through switching: the form it came from and what the Mega form changed.
    bool mega = false;
    uint32 preMegaFormId = 0;
    // A player's own Pokemon Mega Evolves only on the turn they press MEGA (and carry a Mega Ring, the Key Stone);
    // NPC trainers, wild Pokemon and bots still Mega Evolve on their own.
    bool manualMega = false;
    bool megaWanted = false;
    std::string megaType1;
    std::string megaType2;
    std::string megaAbility;
    // Illusion: while disguised as the last Pokemon of its team, its real name, look and form wait here.
    std::string realName;
    std::string realSprite;
    std::string realBackSprite;
    uint32 realFormId = 0;
    BattlemonForm const* realForm = nullptr;
    // Commander: a Tatsugiri inside its ally Dondozo's mouth; it cannot act or be hit until Dondozo leaves.
    bool commanding = false;
    bool symbiosisGot = false; // has had an item passed by Symbiosis this battle
    bool challengeFirst = false; // a wild Pokemon a Nuzlocke may catch (BattlemonMgr::ChallengeEncounter)
};

// What one team has set up on its own side of the field.
struct BmSideState
{
    bool stealthRock = false;
    bool stickyWeb = false;
    uint8 spikes = 0;       // layers, 0-3
    uint8 toxicSpikes = 0;  // layers, 0-2
    uint8 reflect = 0;      // turns left
    uint8 lightScreen = 0;
    uint8 auroraVeil = 0;
    uint8 tailwind = 0;
    uint8 mist = 0;
    uint8 safeguard = 0;
    uint8 wishTurns = 0;
    int32 wishHeal = 0;
    uint8 futureTurns = 0;  // a Future Sight or Doom Desire coming for this side
    int32 futureDamage = 0;
    std::string futureName;
    // Pledge combinations (4 turns) and Lucky Chant; healingWish is 1 Healing Wish, 2 Lunar Dance, for the next arrival.
    uint8 seaOfFire = 0;
    uint8 rainbow = 0;
    uint8 swamp = 0;
    uint8 luckyChant = 0;
    uint8 healingWish = 0;
    bool faintedThisRound = false; // Retaliate
    bool faintedLastRound = false;
    bool megaUsed = false;         // one Mega Evolution per trainer per battle
};

// What Baton Pass hands to the Pokemon that comes in.
struct BmBatonState
{
    bool set = false;
    int8 stages[7] = {};
    int32 substitute = 0;
    bool focusEnergy = false;
    uint8 confuseTurns = 0;
    bool leechSeed = false;
    bool ingrain = false;
    bool aquaRing = false;
    uint8 magnetRise = 0;
    uint8 perish = 0;
    bool lockOn = false;
    int32 trappedBy = -1;
};

struct BattlemonEncounter
{
    std::vector<BattlemonBattler> party;
    uint8 activeSlot = 1;
    // Bit (slot - 1) is set once that party member has been on the field; those still standing earn EVs.
    uint8 seenMask = 0;
    BattlemonBattler enemy;
    bool active = false;
    bool catchPending = false;
    bool catchAllowed = false;
    uint8 catchThrowsLeft = 0;
    // Overworld clicks skip the addon Fight cooldown entirely.
    bool skipCooldown = false;
    // World sprite this fight was started from. Empty for addon Fight.
    ObjectGuid sourceCreature;
    // A switch you were forced into by a faint is free. A voluntary one is your
    // action for the turn, so the foe gets to attack.
    bool forcedSwitch = false;
    BmBatonState baton; // set by the player's Baton Pass, applied to the Pokemon that replaces it
    BmWeather weather = BmWeather::None;
    uint8 weatherTurns = 0;
    BmSideState sides[2];
    BmTerrain terrain = BmTerrain::None;
    uint8 terrainTurns = 0;
    uint8 trickRoom = 0;
    uint8 gravity = 0;
    uint8 mudSport = 0;
    uint8 waterSport = 0;
    std::string lastMoveUsed;
    // Double battles: the four battlers on the field (slot = side * 2 + position; null for an empty slot) and the
    // one-turn guards and redirections each side has set.
    BattlemonBattler* actives[4] = {};
    bool wideGuard[2] = {};
    bool quickGuard[2] = {};
    int8 follow[2] = {-1, -1}; // position of the battler drawing attacks on that side this turn, -1 none
    int8 actNext = -1;         // After You: the slot that moves right after the user
    int8 actLast = -1;         // Quash: the slot that moves last
    int8 allySwap = -1;        // Ally Switch: the slot whose battler wants to trade places with its ally
    uint8 magicRoom = 0;
    uint8 wonderRoom = 0;
    bool ionDeluge = false;          // this round: Normal moves become Electric
    std::string pledge[2];           // this round: the Pledge a side used, waiting for its partner's
    std::string lastMoveThisRound;   // Fusion Flare / Fusion Bolt
    bool matBlock[2] = {};           // this round: damaging moves against that side are blocked
    bool craftyShield[2] = {};       // this round: status moves against that side are blocked
    bool roundUsed[2] = {};          // this round: that side used Round (an ally's Round doubles)
    uint8 uproar = 0;                // rounds of Uproar left: nobody can fall asleep
    bool strongWinds = false;        // Delta Stream: Flying types lose their weaknesses
    bool wary = false;               // an overworld throw missed: balls work half as well this encounter
    uint8 runAttempts = 0;           // escape tries this encounter (BattlemonWild::CanEscape)
    uint16 turn = 0;                 // turns played (Quick Ball, Timer Ball)
    bool fished = false;             // hooked with a rod (Lure Ball, Dive Ball)
    // A legendary raid's boss: no single hit takes more than raidHitCap (a normal Pokemon's full HP, so OHKO moves and
    // Super Fang do not end it), and while its shield is up every hit is scaled by raidShieldMul.
    BattlemonBattler const* raidBoss = nullptr;
    int32 raidHitCap = 0;
    float raidShieldMul = 1.0f;
    uint8 raidBalls = 0;             // a legendary raid's catch: the throws it allows (0: not a raid)
    bool ballFetched = false;        // Ball Fetch has brought a Poke Ball back this encounter
    // After a wild double battle: EXP and EVs are already paid, and the other foe waits for its own catch prompt.
    bool rewardsDone = false;
    std::vector<BattlemonBattler> catchQueue;
};

#endif
