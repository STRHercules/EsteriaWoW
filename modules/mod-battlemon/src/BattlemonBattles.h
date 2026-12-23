#ifndef BATTLEMON_BATTLES_H
#define BATTLEMON_BATTLES_H

#include "BattlemonExtension.h"
#include "BattlemonTypes.h"
#include "Position.h"
#include "TaskScheduler.h"
#include <array>
#include <deque>
#include <iosfwd>
#include <mutex>
#include <unordered_map>
#include <unordered_set>

class Player;
class Creature;
struct BmCtx;

class BattlemonBattles final : public BattlemonExtension
{
public:
    static BattlemonBattles& Instance();
    void LoadConfig();
    void LoadTunables();
    void Update(uint32 diff);
    void Enqueue(ObjectGuid player, std::string const& message, bool disconnect = false);
    bool IsReserved(ObjectGuid guid) const override;
    bool OnPacket(Player* player, std::string const& payload) override;
    bool IsPlaybackBusy(ObjectGuid guid) const override;
    void OnCatalogReload() override;
    bool StartWildDoubles(Player* player, std::vector<BattlemonBattler> const& foes, ObjectGuid source,
                          bool skipCooldown) override;
    void Leave(Player* player);
    void ChallengeTrainer(Player* player, Creature* trainer, bool doubles = false);
    // The Battle Tower (src/BattlemonFrontier.cpp): a battle at level 50 against `opponent` (summoned beside the
    // player), three Pokemon a side, no bag; the result goes to BattlemonMgr::OnTowerResult.
    void ChallengeTower(Player* player, Creature* opponent);
    // Legendary raids (src/BattlemonRaidBattle.cpp): clicking the raid legendary joins its lobby (a WoW group joins
    // together); the battle starts when four have joined or the lobby time runs out, NPC partners filling the rest.
    void JoinRaid(Player* player, Creature* boss);
    // Battle fuzzer (.bmb simulate): `count` bot-vs-bot battles with BuildFuzzTeam teams through the real duel code,
    // checking HP, stage and PP bounds after every step. Returns the report lines.
    // `verbose` also writes every battle line to Server.log ("Battlemon fuzz log"), to see which effects fired.
    std::vector<std::string> Simulate(uint32 count, bool doubles, uint32 level, bool verbose = false);

private:
    enum class ActionKind { None, Move, Switch, Struggle, Item, Ball };
    struct Action
    {
        ActionKind kind = ActionKind::None;
        uint8 index = 0;   // Item: the team slot it is used on
        std::string item;  // Item: the bag item's internal name
        bool mega = false; // Move: Mega Evolve first (MEGAMOVE)
    };
    // What a player puts up in a wagered duel; the winner takes both stakes (a draw gives them back).
    enum WagerKind : uint8 { WAGER_NONE = 0, WAGER_GOLD = 1, WAGER_POKEMON = 2, WAGER_ITEM = 3 };
    struct Wager
    {
        uint8 kind = WAGER_NONE;
        uint32 amount = 0;  // gold: copper; item: count
        uint32 ownedId = 0; // pink slip: battlemon_owned.id
        std::string item;   // bag item internal name
    };
    struct Duel
    {
        uint64 id = 0;
        ObjectGuid trainer = ObjectGuid::Empty;
        uint32 trainerEntry = 0;
        uint32 trainerSpawn = 0; // the creature's spawn guid: a roaming trainer's rematch key
        std::array<BmBatonState, 2> baton = {};                    // singles: Baton Pass waiting for the replacement
        std::array<std::array<BmBatonState, 2>, 2> batonPos = {};  // doubles: per side and position
        std::string trainerName;
        std::array<ObjectGuid, 2> players;
        std::array<std::vector<BattlemonBattler>, 2> teams;
        std::array<uint8, 2> active = {};
        std::array<Action, 2> actions;
        std::array<bool, 2> forced = {};
        std::array<bool, 2> bots = {};
        BattlemonEncounter field;
        // Double battle: two Pokemon per side. slots[side][position] is the team index of the battler out there
        // (-1 = empty); picks are this turn's choices; forcedPos marks the positions owed a replacement.
        bool doubles = false;
        std::array<std::array<int8, 2>, 2> slots = {{{-1, -1}, {-1, -1}}};
        struct Pick
        {
            bool set = false;
            ActionKind kind = ActionKind::None;
            uint8 index = 0;
            int8 target = -1;
            std::string item; // Item / Ball: the bag item
        };
        std::array<std::array<Pick, 2>, 2> picks;
        std::array<std::array<bool, 2>, 2> forcedPos = {{{false, false}, {false, false}}};
        uint32 revision = 1;
        uint64 deadline = 0;
        uint64 botAt = 0;
        bool sim = false;                     // a fuzzer battle: no players, both sides bots
        mutable std::deque<std::string> simLog; // its last log lines
        bool simVerbose = false;
        bool wild = false;                    // a wild double battle: side 1 is two wild Pokemon, nobody's trainer
        ObjectGuid wildSource = ObjectGuid::Empty;
        bool wildSkipCooldown = false;
        std::array<Wager, 2> stakes; // held in escrow (battlemon_wager_stake) until Finish
        bool staked = false;
        uint32 runRevision = 0;               // wild doubles: the turn of the last escape try
        uint8 runAttempts = 0;
        // Shift style (Options, trainer singles): the trainer's next Pokemon, announced and held back while the
        // player decides whether to switch first; -1 when nothing is waiting.
        int8 shiftNext = -1;
        bool shiftAsked = false; // offered for this replacement already (cleared when the trainer's Pokemon comes in)
        bool tower = false;      // a Battle Tower battle: level 50, no bag, no rewards but the streak
        bool ranked = false;     // a ranked ladder battle between two players: level 50, Species Clause
    };
    struct Invite
    {
        ObjectGuid from;
        uint64 expires = 0;
        bool doubles = false;
        Wager wager; // the challenger's stake; the other side matches it (or picks a Pokemon for a pink slip)
        bool ranked = false;
    };
    // Who stands where: singles index = side; doubles side * 2 + position; a raid the four raiders 0-3, the boss 4.
    enum class SceneLayout : uint8 { Singles, Doubles, Raid };
    static constexpr size_t SceneActors = 5;
    struct Scene
    {
        std::array<ObjectGuid, SceneActors> actors;
        std::vector<ObjectGuid> effects;
        std::array<uint32, SceneActors> displays = {};
        uint32 map = 0;
        uint32 instance = 0;
        Position origin;
        float range = 0.0f; // how far its players may stand from the origin; 0 = MaxDistance
        std::array<Position, SceneActors> homes;
        std::array<ObjectGuid, 4> participants; // whose phase it is: a duel's two players, a raid's four
        std::array<uint32, 4> previousPhases = {};
        uint32 phase = 0;
        uint64 animationAt = 0;
        uint8 visualCast = 0;
        bool ending = false;
    };
    struct Input
    {
        ObjectGuid player;
        std::string message;
        bool disconnect = false;
        bool packet = false;
        bool deferred = false;
        ObjectGuid trainer = ObjectGuid::Empty;
        bool doubles = false;
        bool wild = false;
        bool tower = false;
        bool raid = false; // `trainer` is the raid legendary clicked
    };
    struct WildPending
    {
        std::vector<BattlemonBattler> foes;
        ObjectGuid source;
        bool skipCooldown = false;
    };

    BattlemonBattles();
    void Process(Input const& input);
    void Poll();
    void Challenge(Player* player, bool doubles, Wager const& wager, Player* named = nullptr, bool ranked = false);
    void Begin(Player* a, Player* b, bool doubles, std::array<Wager, 2> const& stakes, bool ranked = false);
    // Wagers: read "GOLD <gold>" / "PINK <owned id>" / "ITEM <item> <count>"; check a player can put one up; take
    // both into escrow (false = neither taken); pay the winner, or give both back on a draw (winner < 0).
    static bool ParseWager(std::istream& stream, Wager& wager);
    bool CanStake(Player* player, Wager const& wager, std::string& why) const;
    std::string DescribeWager(Wager const& wager) const;
    bool TakeStakes(Duel& duel, std::array<Wager, 2> const& stakes);
    void SettleStakes(Duel const& duel, int winner);
    static void PayStake(ObjectGuid to, Wager const& wager);

public:
    // At startup: stakes left in escrow by a crash or restart go back to their owners.
    static void RefundStakes();

private:
    void BeginTrainer(Player* player, Creature* trainer, bool doubles = false);
    void BeginTower(Player* player, Creature* opponent);
    void BeginWild(Player* player);
    bool DuelValid(Duel const& duel) const;
    void SubmitSide(Duel& duel, uint8 side, uint32 revision, Action action);
    void Submit(Player* player, uint32 revision, Action action);
    void Resolve(Duel& duel);
    void Publish(Duel& duel);
    void Finish(uint64 id, int winner, std::string const& reason);
    void CancelPlayer(ObjectGuid player);
    void BotChoose(Duel& duel, uint8 side);
    bool SmartSwitch(Duel& duel, uint8 side);
    void Switch(Duel& duel, uint8 side, uint8 index);
    void Send(Player* player, std::string const& payload);
    void SendRaw(Player* player, std::string const& payload) const;
    uint64 PlaybackAt(ObjectGuid player) const;
    void SetPlayback(ObjectGuid player, uint64 until);
    void ClearPlayback(ObjectGuid player);
    void FlushPlayback();
    void Deliver(ObjectGuid player, std::string const& payload, uint64 at);
    void Broadcast(Duel const& duel, std::string const& payload);
    void ShowScene(Player* owner, BattlemonBattler const& a, BattlemonBattler const& b);
    // origin / range: where the scene stands and how far its players may be (a raid: the boss's spot).
    void ShowSceneN(Player* owner, std::array<BattlemonBattler const*, SceneActors> const& battlers,
                    SceneLayout layout, Position const* origin = nullptr, float range = 0.0f);
    // A player leaving a scene they share but do not own goes back to their own phase.
    void DropFromScene(ObjectGuid owner, ObjectGuid player);
    void ClearScene(ObjectGuid owner);
    void EndScene(ObjectGuid owner);
    bool SceneValid(ObjectGuid owner) const;
    void Animate(ObjectGuid owner, uint8 actor, uint8 target, std::string const& move);
    bool AnimateNative(ObjectGuid owner, uint8 actor, uint8 target, std::string const& move);
    bool Eligible(Player* player) const;
    bool Near(Player* a, Player* b) const;
    bool PetMode(ObjectGuid guid) const;
    int Bench(Duel const& duel, uint8 side) const;

    // Double battles (BattlemonBattlesDoubles.cpp)
    struct DoublesAction
    {
        ActionKind kind = ActionKind::None;
        uint8 index = 0;  // Item: the team slot it is used on
        int8 target = -1; // Ball: the wild Pokemon's slot (2 or 3)
        std::string item; // Item / Ball: the bag item
        bool mega = false; // Move: Mega Evolve first (MEGAMOVE)
    };
    // Pauses the duel's playback (a ball wobbling): later packets wait behind it.
    void HoldPlayback(Duel& duel, uint32 ms);
    // Shift style: offer the player a free switch before the trainer's replacement comes in.
    bool OfferShift(Duel& duel, int replacement);
    void FinishShift(Duel& duel, int playerIndex);
    // The player's Options battle speed as a factor on playback waits (1 normal, 0.65 fast, 0.4 fastest).
    static float SpeedFactor(ObjectGuid player);
    void StartDoubles(Duel& duel);
    void BindActives(Duel& duel);
    void InitDoublesContext(Duel& duel, BmCtx& context);
    void SubmitDoubles(Player* player, uint32 revision, uint8 pos, DoublesAction action);
    void SubmitDoublesSide(Duel& duel, uint8 side, uint32 revision, uint8 pos, DoublesAction action);
    void ResolveDoubles(Duel& duel);
    void PublishDoubles(Duel& duel);
    void BotChooseDoubles(Duel& duel, uint8 side);
    void SwitchDoubles(Duel& duel, uint8 side, uint8 pos, uint8 index);
    bool OwesDoubles(Duel const& duel, uint8 side) const;
    int BenchDoubles(Duel const& duel, uint8 side) const;
    int ReservesDoubles(Duel const& duel, uint8 side) const;
    bool AllChosenDoubles(Duel const& duel) const;
    void AfterTurnDoubles(Duel& duel);
    static uint64 Now();
    static std::string SimProblem(Duel const& duel);

    // Legendary raids: up to four trainers, one Pokemon each, against one boss (BattlemonRaids).
    struct RaidSeat
    {
        ObjectGuid player = ObjectGuid::Empty; // empty: an NPC partner (or nobody, when `used` is false)
        bool used = false;
        std::string trainer;
        std::vector<BattlemonBattler> team; // a player's whole party (only the first fights); a partner's one
        Action action;
        uint8 down = 0;    // 1: fainted, sits out the next round, then comes back at full HP
        bool ready = false; // lobby: pressed Ready with the Pokemon they picked
        int32 damage = 0;  // dealt to the boss
    };
    struct Raid
    {
        uint64 id = 0;
        uint32 bossId = 0;
        uint32 formId = 0;
        bool shiny = false;
        uint32 mapId = 0;
        Position origin;
        std::array<RaidSeat, 4> seats;
        std::vector<BattlemonBattler> boss; // one battler, a vector for BmCtx::teams
        BattlemonEncounter field;
        bool started = false;
        bool aura = false;
        ObjectGuid sceneOwner = ObjectGuid::Empty; // the player whose scene all four share
        // The engine's four slots this action: which seat (0-3) or the boss (4) each holds, -1 empty.
        std::array<int8, 4> slotSeat = {{-1, -1, -1, -1}};
        uint32 shield = 0;        // points left on the boss's shield, 0 = down
        uint32 shieldMax = 0;
        uint32 shieldsRaised = 0;
        bool stunned = false;     // the shield just broke: the boss loses its other actions this round
        uint32 faintsLeft = 0;
        uint32 revision = 1;
        uint64 lobbyUntil = 0;
        uint64 endsAt = 0;
        uint64 deadline = 0;
        uint64 botAt = 0;
    };
    static BattlemonBattler* RaidMon(Raid& raid, uint8 seat); // the seat's fighting Pokemon, null for none
    static bool RaidAllChosen(Raid const& raid);
    void JoinRaidNow(Player* player, Creature* boss);
    void BeginRaid(Raid& raid);
    // Lobby: RAIDLOBBY / RAIDTEAM lines to every player in it; RAIDPICK <team slot> and RAIDREADY.
    void SendRaidLobby(Raid& raid);
    void RaidPick(Player* player, uint32 slot);
    void RaidReady(Player* player);
    // Puts seats a and b (-1 = nobody) in the engine's slots 0 and 1 and the boss in slot 2.
    void RaidBind(Raid& raid, int8 a, int8 b);
    void RaidAfterHit(Raid& raid, BmCtx& ctx, int8 seat, int32 damage, BattlemonMoveDef const* move);
    Player* RaidSceneOwner(Raid& raid);
    void SubmitRaid(Player* player, uint32 revision, Action action);
    void ResolveRaid(Raid& raid);
    void PublishRaid(Raid& raid);
    void FinishRaid(uint64 id, bool won, std::string const& reason);
    void LeaveRaid(ObjectGuid player, std::string const& why);
    void PollRaids();
    void BroadcastRaid(Raid const& raid, std::string const& payload);
    void RaidAutoChoose(Raid& raid, bool humansToo);
    void RaidSeatMove(Raid& raid, BmCtx& ctx, uint8 seat);
    void RaidBossMove(Raid& raid, BmCtx& ctx);
    std::unordered_map<uint64, Raid> _raids;
    std::unordered_map<ObjectGuid, uint64> _raidByPlayer;

    bool _enabled = true;
    bool _allowClassic = true;
    bool _defaultPet = true;
    bool _duelsEnabled = true;
    bool _botsEnabled = true;
    bool _generateBots = true;
    bool _worldActors = true;
    bool _nativeSpellVisuals = true;
    uint8 _teamSize = 6;
    uint32 _turnSeconds = 45;
    uint32 _inviteSeconds = 30;
    uint32 _botThinkMs = 1500;
    uint32 _actorEntry = 60000;
    float _distance = 25.0f;
    uint64 _nextId = 1;
    int _simWinner = -1;
    std::deque<std::string> _simTail;
    TaskScheduler _scheduler;
    mutable std::mutex _queueMutex;
    struct Delivery
    {
        ObjectGuid player;
        std::string payload;
        uint64 at;
    };
    std::deque<Delivery> _deliveries;
    std::unordered_set<ObjectGuid> _timedPlayers;
    std::unordered_map<ObjectGuid, uint64> _playbackUntil;
    std::deque<Input> _inputs;
    std::unordered_map<ObjectGuid, WildPending> _wildPending; // guarded by _queueMutex
    std::unordered_set<ObjectGuid> _reserved;
    std::unordered_map<ObjectGuid, bool> _preferences;
    std::unordered_map<ObjectGuid, uint64> _lastCommand;
    std::unordered_map<ObjectGuid, uint64> _lastSecondPick; // the addon sends both double battle picks at once
    std::unordered_map<ObjectGuid, Invite> _invites;
    std::unordered_map<ObjectGuid, uint64> _byPlayer;
    std::unordered_map<uint64, Duel> _duels;
    std::unordered_map<ObjectGuid, Scene> _scenes;
};

#endif
