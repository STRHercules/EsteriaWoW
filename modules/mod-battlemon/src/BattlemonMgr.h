#ifndef BATTLEMON_MGR_H
#define BATTLEMON_MGR_H

#include "BattlemonSession.h"
#include "BattlemonEvolution.h"
#include "BattlemonExtension.h"
#include "BattlemonBall.h"
#include "BattlemonTypes.h"
#include "BattlemonWild.h"
#include "DatabaseEnvFwd.h"
#include "ObjectGuid.h"

#include <array>
#include <functional>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Creature;
struct BmCtx;
class Item;
class Map;
class Player;
class GameObject;
struct Position;

// Where a ball is thrown from, for the special balls' rules (BattlemonMgr::BallMultiplier).
struct BattlemonBallContext
{
    uint32 turn = 0;                         // turns already played (Quick Ball: 0, Timer Ball)
    bool fished = false;                     // hooked with a rod (Lure Ball, Dive Ball)
    bool water = false;                      // the thrower is in water (Dive Ball)
    bool dark = false;                       // night, or under a roof (Dusk Ball)
    uint32 owner = 0;                        // the thrower's character (Repeat Ball)
    BattlemonBattler const* mine = nullptr;  // the thrower's Pokemon out (Level Ball, Love Ball)
};

class BattlemonMgr
{
public:
    static BattlemonMgr* instance();

    void SetExtension(BattlemonExtension* extension) { _extension = extension; }
    bool IsExternallyReserved(ObjectGuid guid) const;
    // The battle scene is still playing out (the encounter may already be over): the player is in its phase.
    bool IsExternallyPlaybackBusy(ObjectGuid guid) const;
    bool HasRemoteSession(Player* player) const;
    bool GetBattleSnapshot(Player* player, BattlemonEncounter& snapshot);
    std::vector<BattlemonBattler> BuildDuelParty(Player* player, uint8 limit);
    std::vector<BattlemonBattler> BuildGeneratedTeam(uint32 averageLevel, uint32 trainerLevel, uint8 limit) const;
    std::vector<BattlemonBattler> BuildTrainerTeam(uint32 entry, uint32 level, uint8 limit) const;
    // Battle fuzzer: any form (variants too), any ability slot, four random moves from the whole catalog and,
    // half the time, a random held item.
    std::vector<BattlemonBattler> BuildFuzzTeam(uint8 size, uint32 level) const;
    // End of a wild double battle (BattlemonBattles): winner 0 = the player. A win pays EXP and EVs for both foes and
    // opens a catch prompt for each in turn; a loss or flight ends it as a wild single battle would.
    void OnWildDoublesResult(Player* player, int winner, std::vector<BattlemonBattler> const& mine,
                             std::vector<BattlemonBattler> const& foes, ObjectGuid source, bool skipCooldown);
    // Legendary raids (src/BattlemonRaid.cpp): the boss (perfect IVs, HP times hpMultiplier) and a won raid's
    // reward: EXP and EVs for the lead, `balls` Poke Balls and a catch prompt for a fresh copy limited to that many
    // throws at Battlemon.Raid.CatchPercent.
    BattlemonBattler MakeRaidBoss(uint32 formId, uint32 level, bool shiny, uint32 hpMultiplier) const;
    void OnRaidResult(Player* player, std::vector<BattlemonBattler> const& mine, uint32 formId, uint32 level,
                      bool shiny, uint32 balls);

    // Trainers, gyms and badges (BattlemonTrainers.cpp; data from tools/gen_trainers.py).
    // League: the Elite Four (stages 1-4) and the Champion (5). Rival: summoned beside the player after each badge.
    enum TrainerKind : uint8 { TRAINER_ROAMING = 1, TRAINER_GYM = 2, TRAINER_LEAGUE = 3, TRAINER_RIVAL = 4 };
    struct TrainerMon
    {
        uint32 speciesId = 0;
        uint32 level = 1;
        std::string item;
    };
    struct TrainerDef
    {
        uint32 entry = 0;
        uint8 kind = 0;
        uint8 gym = 0;
        char faction = 0;
        std::vector<std::string> types; // roaming: favoured types
        std::vector<TrainerMon> team;   // gym and league: the authored team
        std::vector<std::vector<TrainerMon>> tiers; // rival: the team after badge 1, 2, ... 8
    };
    // Gym leaders and the League fight one on one only.
    bool SinglesOnly(uint32 entry) const;
    // League: starts or continues the player's run, and carries damage and fainting into the next battle.
    // False (with the reason) when nothing of the team can still fight.
    bool PrepareLeagueTeam(Player* player, uint32 entry, std::vector<BattlemonBattler>& team, std::string& why);
    // Summons the player's rival (by faction) beside them for five minutes; the team matches their badge count.
    void SummonRival(Player* player);
    TrainerDef const* GetTrainer(uint32 entry) const;
    // A trainer NPC of either kind, or one of the legacy rosters in BattlemonNpcTrainers.h.
    bool IsTrainer(uint32 entry) const;
    // How sharply the bot plays this trainer: 0 legacy, 1 roaming, 2 gym leader.
    uint8 TrainerSkill(uint32 entry) const;
    // False (with the reason) for a gym whose earlier badges are missing, or a roaming trainer beaten too recently.
    bool CanChallenge(Player* player, Creature* trainer, std::string& why);
    std::string TrainerGreeting(Player* player, Creature* trainer);
    std::vector<BattlemonBattler> BuildTrainerTeam(Player* player, Creature* trainer, uint32 partyLevel, uint8 limit);
    // Rewards a win (points, EXP, the badge) and records it for the rematch cooldown.
    void OnTrainerResult(Player* player, uint32 entry, uint32 spawnId, ObjectGuid trainerGuid, bool won,
                         std::vector<BattlemonBattler> const& mine, std::vector<BattlemonBattler> const& foes);
    // The highest level the player's Pokemon may use and reach: the profession cap and the badge cap.
    uint32 LevelCap(Player const* player);
    uint8 BadgeMask(uint32 guid);
    // GM tool: grant (on) or take a badge; gym 0 takes them all.
    void SetBadge(uint32 guid, uint8 gym, bool on);
    void SendBadges(Player* player);
    std::string BadgeName(uint8 gym) const;
    std::string FormatBattlerState(BattlemonBattler const& battler, char side) const;

    void LoadConfig();
    void LoadCatalog();

    bool IsEnabled() const { return _enabled; }
    bool Announce() const { return _announce; }
    bool GrantToBots() const { return _grantToBots; }
    bool ShouldHandle(Player* player) const;

    BattlemonSpecies const* GetSpecies(uint32 id) const;
    BattlemonForm const* GetBattlemonForm(uint32 id) const;
    BattlemonForm const* GetStarterForm() const;
    BattlemonMoveDef const* GetMove(std::string const& internal) const;
    // The catalog form of `speciesId` named `name` (Mega forms), or null when it is not loaded.
    BattlemonForm const* FindForm(uint32 speciesId, std::string const& name) const;
    // The form a follower shows: its Mega form when the owner turned that on (battlemon_follow_mega), else its own.
    uint32 FollowerForm(BattlemonOwned const& row) const;
    // FOLLOWMEGA: turns a Pokemon's Mega look as a follower on or off.
    void ToggleFollowMega(Player* player, uint32 ownedId);
    // Same legendary/starter/normal weights as the addon Fight button.
    BattlemonForm const* PickWildForm() const;
    // Zone-aware pick (falls back to the old global one when spawning is switched off).
    // Wild rules (time of day, the zone's weather from `map`, outbreaks) apply unless wildRules is false (trainers).
    // habitat: where it stands in the overworld (fish only in water, land Pokemon never in it).
    // Gen 4+: rain, snow or a sandstorm in the player's zone is on the field when the battle starts, until replaced.
    void CarryOverworldWeather(BmCtx& ctx, Player* player) const;
    BattlemonForm const* PickWildForm(uint32 zoneId, uint32 level, Map* map = nullptr, bool wildRules = true,
                                      BattlemonWild::Habitat habitat = BattlemonWild::Habitat::ANY) const;
    std::vector<uint32> const& FormIds() const { return _formIds; }
    std::unordered_map<uint32, BattlemonSpecies> const& SpeciesMap() const { return _species; }
    std::unordered_map<std::string, BattlemonMoveDef> const& Moves() const { return _moves; }
    // 0 normal, 1 starter, 2 legendary: the encounter-weight class a species belongs to.
    uint32 SpawnClass(uint32 speciesId) const;
    uint32 ScaledEnemyLevel(uint32 playerLevel) const;
    // ShinyEvery as 1-in-N for world spawns (not the per-player encounter counter).
    bool RollSpawnShiny() const;
    // `rolls` chances at the base shiny odds (Shiny Charm, Masuda Method and outbreaks add rolls).
    bool RollShinyRolls(uint32 rolls) const;
    bool HasShinyCharm(uint32 guid) const;
    // Species owned toward the Shiny Charm, and how many it takes (BattlemonSpawns::CharmSpecies).
    std::pair<uint32, uint32> DexProgress(uint32 guid) const;
    // Hands over the Shiny Charm once every species it asks for is owned.
    void CheckShinyCharm(Player* player, uint32 guid);
    // Progress (BattlemonProgress.h): WoW quest credit on Battlemon events, achievements, walking.
    void QuestCredit(Player* player, uint32 creditEntry, uint32 count = 1);
    // Adds Battlemon Points and tells the player.
    void AddPoints(Player* player, uint32 points);
    // Credits a catch: any Pokemon, its types, at night, an outbreak species.
    void CatchCredit(Player* player, BattlemonOwned const& row);
    void CheckAchievements(Player* player);
    // Every player update: distance walked counts down eggs, raises the follower's friendship and credits walk quests.
    void WalkTick(Player* player, uint32 diff);
    void ForgetWalker(ObjectGuid guid);

    BattlemonAccount EnsureAccount(Player* player);
    BattlemonAccount EnsureAccount(uint32 guid);
    std::vector<BattlemonOwned> LoadOwned(uint32 guid) const;
    uint32 PartyOwnedId(uint32 guid, uint8 slot) const; // 1-6
    BattlemonOwned LoadOwnedById(uint32 ownedId) const;
    bool OwnsForm(uint32 guid, uint32 formId, bool shiny) const;
    BattlemonItemDef const* GetItem(std::string const& internal) const;
    BattlemonShopEntry const* GetShopEntry(std::string const& internal) const;
    std::vector<BattlemonShopEntry> const& ShopEntries() const { return _shop; }
    // Shared by the addon's BUY and the Center's menu shop; message is what the player should be told.
    bool TryBuy(Player* player, std::string const& item, uint32 qty, std::string& message);
    uint32 BagCount(uint32 guid, std::string const& item) const;
    void BagAdd(uint32 guid, std::string const& item, uint32 count);
    bool BagTake(uint32 guid, std::string const& item, uint32 count);
    // Balls at a wild Pokemon still standing: the Gen 3-4 odds (thousandths), and the throw itself (spends the ball,
    // wobbles through say/hold, stores a catch); false = nothing thrown, `why` says why.
    using BallContext = BattlemonBallContext;
    BallContext MakeBallContext(Player* player, uint32 turn, bool fished, BattlemonBattler const* mine) const;
    uint32 StandingCatchOdds(BattlemonBattler const& foe, std::string const& ball, BallContext const& at = {}) const;
    // Poke Doll, Fluffy Tail, Poke Toy: a sure escape from a wild battle.
    static bool IsEscapeItem(std::string const& item)
    {
        return item == "POKEDOLL" || item == "FLUFFYTAIL" || item == "POKETOY";
    }
    // Fishing marks the encounter it starts (enc.fished); read once by StartWild.
    void MarkFishing(Player* player);
    // The lead Pokemon's ability out of battle, on a wild Pokemon just met: Synchronize (its nature), Cute Charm (the
    // other gender), Compound Eyes (its held item). The lead is party slot 1, fainted or not, as in the games.
    void ApplyLeadAbility(std::string const& lead, BattlemonBattler const* leader, BattlemonBattler& foe);
    std::string LeadAbility(uint32 guid, BattlemonBattler* leader = nullptr);
    // Losing every Pokemon to a wild Pokemon or a trainer: money and Battlemon Points, as the games take prize money.
    void Blackout(Player* player, std::vector<BattlemonBattler> const& team);
    // Gifts, in-game trades and milestones (src/BattlemonGifts.cpp).
    BattlemonForm const* BaseFormOf(uint32 speciesId) const;
    uint32 SpeciesCaught(uint32 guid);
    void CheckMilestones(Player* player);
    bool DexNavUnlocked(uint32 guid);
    uint32 MakeGiftEgg(uint32 guid, uint32 speciesId);
    void TraderOffer(Creature* creature, uint32& wanted, uint32& offered);
    void AddNpcExtras(Player* player, Creature* creature);      // gossip lines on a roaming trainer
    bool NpcExtraSelect(Player* player, Creature* creature, uint32 sender, uint32 action);
    // Day Care: steps walked count as EXP for the Pokemon staying there (1 per step, as in Gen 4).
    void DaycareWalk(Player* player, uint32 steps);
    // Form changes outside battle (src/BattlemonFormChange.cpp): the species data a form fights with (its own types,
    // stats and abilities from BattlemonForms.h, else the species'), whether a species changes, and the FORM command.
    BattlemonSpecies const* FormSpecies(uint32 formId, BattlemonSpecies const* base) const;
    bool CanChangeForm(uint32 speciesId) const;
    void ChangeForm(Player* player, uint32 ownedId);
    // Challenge modes (src/BattlemonChallenge.cpp): Nuzlocke, Hardcore Nuzlocke, Monotype.
    enum ChallengeMode : uint8 { CHALLENGE_OFF = 0, CHALLENGE_NUZLOCKE = 1, CHALLENGE_HARDCORE = 2, CHALLENGE_MONOTYPE = 3 };
    struct Challenge
    {
        uint8 mode = CHALLENGE_OFF;
        std::string type;   // Monotype: the type allowed
        bool failed = false; // the run ended (blacked out); its rules stop
        uint32 starter = 0;  // battlemon_owned.id of the starter (Monotype lets it stay)
    };
    Challenge GetChallenge(uint32 guid);
    bool ChallengeEligible(uint32 guid, std::string& why);
    void SetChallenge(Player* player, uint8 mode, std::string const& type);
    void ChallengeEncounter(Player* player, BattlemonBattler& foe);
    bool ChallengeAllowsCatch(uint32 guid, BattlemonBattler const& foe, std::string& why);
    bool ChallengeAllowsParty(uint32 guid, BattlemonOwned const& row, std::string& why);
    bool ChallengeNoItems(uint32 guid);
    void ChallengeFainted(uint32 ownedId);
    void ChallengeBlackout(Player* player);
    void SendChallenge(Player* player);
    // Riding Pokemon (src/BattlemonRide.cpp): RIDE <owned id> (0: the first rideable party member), or
    // RIDE LAND|SURF|FLY|RANDOM for the action bar buttons, which reach every owned Pokemon. Again: get off.
    void RidePokemon(Player* player, std::string const& arg);
    // RIDESET <owned id>: makes it the LAND, SURF or FLY button's Pokemon; again clears it.
    void SetRide(Player* player, uint32 ownedId);
    void RideTick(Player* player, uint32 diff);
    void RideEnd(Player* player);
    bool IsRideable(uint32 speciesId) const;
    // Rider seats (the addon's Ride Fitter): RIDESEATS lists them; RIDESEATSET / RIDESEATCLEAR change the default
    // for a GM, and the player's own seat, which everyone sees, for anyone else.
    void RideSeatCommand(Player* player, std::string const& cmd, std::string const& arg);
    // Battle Frontier (src/BattlemonFrontier.cpp): the Battle Tower (8 badges and the Champion's title; level-50
    // streaks against random teams) and the ranked ladder (Elo, a season per month).
    void FlattenLevel(BattlemonBattler& b, uint32 level) const;
    bool TowerEligible(uint32 guid);
    void TowerStart(Player* player);
    void OnTowerResult(Player* player, bool won);
    void OnRankedResult(uint32 winnerGuid, uint32 loserGuid);
    void SendFrontier(Player* player);
    bool ThrowAt(Player* player, uint32 owner, std::string const& ball, BattlemonBattler const& foe, uint32 odds,
                 bool& caught, std::string& why, std::function<void(std::string const&)> const& say,
                 std::function<void(uint32)> const& hold);
    // A bag item used in battle (wild or trainer): "" when usable, else why not; `apply` spends and uses it.
    std::string BattleItem(Player* player, uint32 owner, std::string const& item, BattlemonBattler& active,
                           BattlemonBattler* target, BmCtx& ctx, bool apply,
                           std::function<void(std::string const&)> const& say);
    std::vector<BattlemonLegalMove> LegalMoves(BattlemonOwned const& row) const;
    std::unordered_set<std::string> TaughtMoves(uint32 ownedId) const;
    uint32 SecondsUntilReady(BattlemonAccount const& acc) const;
    uint32 PartyCount(uint32 guid) const;

    void ResetPlayer(Player* player);
    void StartWild(Player* player);
    // formId 0 = random. skipCooldown: overworld; does not check or start EncounterCooldown.
    // sourceCreature: overworld sprite to despawn after a catch or KO.
    void StartWild(Player* player, uint32 formId, bool shiny, bool skipCooldown,
                   ObjectGuid sourceCreature = ObjectGuid::Empty);
    bool HasActiveEncounter(Player* player);
    void UseMove(Player* player, uint8 slotIndex, bool mega = false);
    // The Mega Ring in the Battlemon bag: the Key Stone a trainer needs to choose Mega Evolution.
    bool HasKeyStone(uint32 guid) const;
    // forced: the battle must end (WoW combat, left the area): no escape roll.
    void RunAway(Player* player, bool forced = false);
    // A ball thrown at the targeted wild Pokemon outside battle: a long-shot catch; a miss starts the battle.
    // wowItem: thrown from a ball item in the WoW bags (right-click) instead of the Battlemon bag; one is used up.
    void ThrowOverworld(Player* player, std::string const& ballArg, Item* wowItem = nullptr);
    // The player's target is a wild Pokemon in the world (not a follower or someone's summon).
    bool TargetsWildPokemon(Player* player, uint32* formId = nullptr, bool* shiny = nullptr) const;
    // Casts a Pokemon rod (OLDROD / GOODROD / SUPERROD, or the best one carried when rod is empty) into the water in
    // front of the player: after a bite, a battle with a water Pokemon of this zone. Rods catch nothing else.
    // carried: the rod is a WoW item in the player's bags (right-clicked), not in the Battlemon bag.
    // pond: a housing Fishing Pond's hidden stock (form ids) and where its water is; the cast skips the water check.
    void FishWithRod(Player* player, std::string const& rod, bool carried = false,
                     std::vector<uint32> const* pondStock = nullptr, Position const* pondSpot = nullptr);
    void ThrowBall(Player* player, std::string const& ballArg = "");
    // targetSlot 0 means the battler that is out; a revive names a bench slot.
    void UseItem(Player* player, std::string const& item, uint8 targetSlot = 0);
    void BagUse(Player* player, std::string const& item, uint32 ownedId, int stat = -1);
    void SkipCatch(Player* player);
    void SwitchParty(Player* player, uint8 slot);
    void SetParty(Player* player, uint32 ownedIds[6]);
    void ClearEncounter(ObjectGuid guid);
    void SendStatus(Player* player);
    void UseCenterService(Player* player, uint32 action);
    // Player housing (BattlemonHousing.cpp): berry soil, the Fishing Pond and the Healing Machine.
    void LoadGarden();
    void GardenMenu(Player* player, GameObject* go);
    void GardenAction(Player* player, GameObject* go, uint32 action);
    std::vector<uint32> PondStock(uint64 placed) const;
    void PondUse(Player* player, GameObject* go);
    void HealingMachineUse(Player* player, GameObject* go);
    // False (and tells the player) while they are in a battle, a duel or in combat.
    bool CanBoxAction(Player* player);
    // A message for `player` only. SendAddon also copies into the current sender's sidecar outbox, which is
    // wrong when the message is for somebody else (the other side of a trade); this touches no shared state.
    void SendAddonDirect(Player* player, std::string const& payload);
    // Held items: one per Pokemon, taken from and returned to the bag. Replies go to the addon.
    bool GiveHeldItem(Player* player, uint32 ownedId, std::string const& item);
    bool TakeHeldItem(Player* player, uint32 ownedId);
    // Day Care: two compatible Pokemon left here may produce eggs, which hatch after a while. Replies go to chat.
    bool BreedingEnabled() const { return _breedEnable; }
    std::vector<BattlemonOwned> DaycareParents(Player* player);
    bool DaycareDeposit(Player* player, uint32 ownedId);
    bool DaycareTake(Player* player, uint32 ownedId);
    void DaycareCheck(Player* player);  // how the pair gets along; adds the eggs found since the last visit
    // Hatches every egg whose steps are done; quiet skips the "nothing to hatch / still walking" replies.
    void DaycareHatch(Player* player, bool quiet = false);  // hatches the eggs that are ready
    // Re-sends the collection and party after something outside the addon changed them (a trade).
    void SyncCollection(Player* player);
    // The GM panel (BattlemonAdmin.cpp). Only GM accounts are answered, and only they are told it exists.
    void HandleAdmin(Player* player, std::string const& arg);
    void SendGmFlag(Player* player);
    // Re-runs every module loader so saved live overrides (BattlemonTuning) take effect.
    void ApplyTuning();
    // Rolls a baby from the pair into a new egg in `guid`'s Egg Box; returns its battlemon_egg.id (0 on failure).
    uint32 MakeEgg(uint32 guid, BattlemonOwned const (&parents)[2]);
    // Eggs (src/BattlemonEggs.cpp): carried as WoW items (they hatch as you walk) or kept in the Egg Box (they wait).
    std::vector<std::pair<Item*, uint32>> CarriedEggs(Player* player); // carried or stored egg items, with egg ids
    static void DestroyEggItem(Player* player, Item* item);
    uint32 EggRoom(Player* player);               // new eggs it can still take: carried up to MaxEggs, then the box
    void PlaceEgg(Player* player, uint32 eggId);  // a new egg from the box into the bags while it carries < MaxEggs
    bool EggToBag(Player* player, uint32 eggId);  // Egg Box -> an egg item
    bool EggToBox(Player* player, uint32 eggId);  // egg item -> Egg Box
    void SendEggs(Player* player, bool open = false);
    void SendEggInfo(Player* player, uint32 eggId);
    // The Breeding Pen (housing decor, src/BattlemonPen.cpp): two Pokemon of this character's that leave an egg
    // every few hours, kept at the pen until collected.
    std::vector<BattlemonOwned> PenParents(uint32 guid);
    bool PenDeposit(Player* player, uint32 ownedId);
    bool PenTake(Player* player, uint32 ownedId);
    // Brings the pen's eggs up to now; returns those waiting, the seconds to the next one (0: none coming) and how
    // the pair gets along ("" when there is no fertile pair, with why in `why`).
    uint32 PenSettle(uint32 guid, uint32& nextIn, std::string& verdict, std::string& why);
    void PenCollect(Player* player);
    // Trainer Card (src/BattlemonCard.cpp): anyone's card by name, the owner's edits, earned titles, Dex "seen".
    void SendCard(Player* viewer, std::string const& name);
    void SetCard(Player* player, std::string const& arg);
    std::vector<std::string> CardTitles(uint32 guid);
    void MarkSeen(uint32 guid, uint32 speciesId);
    // An Alpha or Boss from the overworld: perfect IVs, raised stats; harder to catch (CatchDivisor).
    void ApplyWildRank(BattlemonBattler& foe, uint8 rank) const;
    static uint32 CatchDivisor(BattlemonBattler const& foe)
    {
        return foe.wildRank == 2 ? 10 : foe.wildRank == 1 ? 2 : 1;
    }
    // The BREEDING PEN page: its status (open: also bring the page up), and PEN / PENPUT / PENTAKE / PENCOLLECT.
    void SendPen(Player* player, bool open = false);
    void HandlePenCommand(Player* player, std::string const& cmd, std::string const& arg);
    // Move learning with a full set of four: the level-up queues an offer, and once the battle is over the
    // player is asked which move to forget (or to skip it). LEARNQ asks for the next offer, LEARNREPLY answers it.
    void SendLearnOffer(Player* player);
    // Per-character server settings (battlemon_option); only names in OptionDefault are accepted.
    int32 GetOption(uint32 guid, std::string const& name) const;
    void SetOption(uint32 guid, std::string const& name, int32 value);
    void SendOptions(Player* player);
    // BM LEVELUP: the level-up window's stats before and after (the same row, before and after AddExp).
    std::string LevelUpLine(BattlemonOwned const& before, BattlemonOwned const& after) const;
    // Evolution (BattlemonEvolve.cpp). A level-up or trade queues an offer; the player is asked once the battle is
    // over (EVOLVEQ), answers with EVOLVEREPLY. An evolution item acts at once. `trigger` is BattlemonEvolution::Trigger.
    void QueueEvolution(Player* player, uint32 ownedId, int trigger, std::string const& partnerSpecies = "");
    void SendEvolveOffer(Player* player);
    void AnswerEvolveOffer(Player* player, uint32 ownedId, bool yes);
    bool EvolveWithItem(Player* player, BattlemonOwned const& row, std::string const& item);
    bool IsEvolutionItem(std::string const& item) const;
    uint32 SpeciesByInternal(std::string const& internal) const;
    void AnswerLearnOffer(Player* player, uint32 ownedId, std::string const& move, uint32 slot);
    // BM\tFOLLOW\t<battlemon_owned.id>, 0 for none: lets the addon mark and toggle the follower.
    void NotifyFollower(Player* player, uint32 ownedId);
    // The summary screen's numbers for one of the caller's Pokemon: BM\tINFO (identity, experience, ability, original
    // trainer, held item) and BM\tINFOSTAT (the six computed stats, IVs and EVs). Only for the caller's own Pokemon.
    void SendMonInfo(Player* player, uint32 ownedId);
    // Pokemon not in the party, i.e. what sits in storage.
    std::vector<BattlemonOwned> LoadBoxed(uint32 guid) const;
    // Sealing turns a stored Pokemon into a Poke Ball item; using the ball releases it to the user.
    bool SealPokemon(Player* player, uint32 ownedId);
    bool UnsealPokemon(Player* player, Item* item);
    // The bag as WoW items (BattlemonBall.cpp): BAGOUT turns bag items into WoW items that trade and auction,
    // using one (right-click) or BAGIN (every one in the WoW bags) puts them back.
    void WithdrawBagItem(Player* player, std::string const& internal, uint32 count);
    bool DepositBagItem(Player* player, Item* item);
    void DepositAllBagItems(Player* player);
    BattlemonItemDef const* GetItemById(uint32 id) const;
    // MONINFO: a sealed Pokemon's full data for its ball's tooltip (only Pokemon sealed in a ball answer).
    void SendSealedMon(Player* player, uint32 ownedId);
    BattlemonBall::Origin LoadOrigin(uint32 ownedId) const;
    void SendOrigin(Player* player, uint32 ownedId, BattlemonBall::Origin const& origin);
    // Commits on the async connection (item saves exist only there), then runs `after` if the player is still on.
    void CommitThen(Player* player, CharacterDatabaseTransaction trans, std::function<void(Player*)> after);
    void HandleAddon(Player* player, std::string const& msg);
    void HandleCommand(BattlemonSession& session, std::string const& msg);

    void Msg(Player* player, std::string const& text);
    void Msg(BattlemonSession& session, std::string const& text);
    void SendCombatFx(Player* player, BattlemonEncounter& enc);
    void SendMoveAnimation(Player* player, bool playerSide, std::string const& move);
    float TypeChartMul(std::string const& atk, std::string const& def) const { return TypeMult(atk, def); }

    static uint32 ExpAtLevel(std::string const& growth, uint32 level);

private:
    BattlemonMgr() = default;
    friend class BattlemonTrade; // Wonder Trade seeds its reserve from the spawn pools with AdminGiveMon

    uint32 NowSeconds() const;
    BattlemonForm const* RandomForm() const;
    uint32 ExpYield(BattlemonBattler const& enemy) const;
    std::vector<uint32> AddExp(BattlemonOwned& row, uint32 amount, uint32 levelCap = 100) const;
    char RollGender(std::string const& ratio) const;
    BattlemonStats::Individual RollIndividual(BattlemonSpecies const* species) const;
    std::vector<std::string> PickMoves(uint32 speciesId, uint32 level, uint32 formId = 0) const;
    void FillMoves(BattlemonBattler& b, std::vector<std::string> const& internals) const;
    void ApplyStats(BattlemonBattler& b) const;
    BattlemonBattler MakeBattler(BattlemonOwned const& row) const;
    BattlemonBattler MakeWild(BattlemonForm const& form, uint32 level, bool shiny = false,
                              bool rollIndividual = false) const;
    void PersistBattler(BattlemonBattler const& b);
    uint32 InsertOwned(BattlemonOwned const& row);
    void SaveAccount(BattlemonAccount const& acc);
    void GrantStarter(uint32 guid);
    BattlemonBattler* ActiveBattler(BattlemonEncounter& enc);
    BattlemonSlot* PickEnemyMove(BattlemonEncounter& enc) const;
    void FinishTurn(Player* player, BattlemonEncounter& enc, BattlemonBattler& cur, bool uturn);
    void WildFoeTurn(Player* player, BattlemonEncounter& enc, BattlemonBattler* cur);
    uint8 FirstConsciousSlot(BattlemonEncounter const& enc, uint8 except = 0) const;
    bool AnyConscious(BattlemonEncounter const& enc) const;
    uint32 MaxHpFor(BattlemonOwned const& row) const;
    void ReviveIfDue(BattlemonOwned& row) const;
    uint32 ReviveSecondsLeft(BattlemonOwned const& row) const;
    void PersistParty(BattlemonEncounter& enc);
    void SendBattleParty(Player* player, BattlemonEncounter& enc);
    float BallMultiplier(std::string const& ball) const;
    // The ball's catch multiplier from the games, and a change to the catch rate (Heavy Ball).
    float BallMultiplier(std::string const& ball, BattlemonBattler const& foe, BallContext const& at,
                         int32& rateAdd) const;
    float TypeMult(std::string const& atk, std::string const& def) const;
    float Effectiveness(std::string const& atkType, BattlemonBattler const& def) const;
    int32 CalcDamage(BattlemonBattler const& atk, BattlemonBattler const& def, BattlemonMoveDef const& move, bool& crit, float& eff) const;
    void TryLearnMoves(BattlemonBattler& b, uint32 newLevel, Player* player);
    std::string FormatState(BattlemonBattler const& b, char side) const;
    void SendAddon(Player* player, std::string const& payload);
    ObjectGuid SessionObjectGuid(Player* player) const;
    uint32 SessionLowGuid(Player* player) const;
    void DeliverAddon(Player* player, std::string const& payload);
    void SendReady(Player* player, BattlemonAccount const& acc);
    void SendOwnedList(Player* player, uint32 guid);
    void SendDexOwned(Player* player, uint32 guid);
    void SendDexList(Player* player, uint32 guid, bool shiny);
    void SendBag(Player* player, uint32 guid);
    void SendShop(Player* player);
    void SendLearnset(Player* player, uint32 ownedId);
    void SetMoves(Player* player, uint32 ownedId, std::vector<std::string> const& moves);
    void Buy(Player* player, std::string const& item, uint32 qty);
    void AwardAndPersist(Player* player, BattlemonEncounter& enc);
    void AwardEvs(BattlemonBattler& winner, BattlemonBattler const& foe);
    void BuildEvolutionItems();
    void BuildEvolutionContext(Player* player, BattlemonOwned const& row, BattlemonEvolution::Context& c) const;
    BattlemonForm const* EvolvedForm(BattlemonOwned const& row, uint32 targetSpecies) const;
    bool FindEvolution(Player* player, BattlemonOwned const& row, int trigger, std::string const& used,
                       std::string const& partner, std::string& targetInternal, std::string& method) const;
    void Evolve(Player* player, BattlemonOwned row, std::string const& targetInternal, std::string const& method);
    void SpreadPokerus(BattlemonEncounter& enc);
    void AwardWinPoints(Player* player, std::vector<BattlemonBattler> const& party);
    // Storage: nicknames and the eight named boxes (BOXES lists their names).
    static constexpr uint32 BOX_COUNT = 8;
    void SendBoxes(Player* player, uint32 guid);
    void SetNickname(Player* player, uint32 ownedId, std::string const& raw);
    void SetBox(Player* player, uint32 ownedId, uint32 box);
    void SetBoxName(Player* player, uint32 box, std::string const& raw);
    // After a win: Pickup and Honey Gather find items for the bag; true when someone holds an Amulet Coin.
    bool WinItemPerks(Player* player, uint32 guid, std::vector<BattlemonBattler> const& party);
    void AwardWinBalls(Player* player);
    void GrantDailyBalls(BattlemonAccount& acc);
    uint32 TodayYYYYMMDD() const;
    void FinishWin(Player* player, BattlemonEncounter& enc);
    void FinishLose(Player* player, BattlemonEncounter& enc);
    Creature* FindSourceCreature(Player* player, ObjectGuid guid) const;
    void DespawnSource(Player* player, BattlemonEncounter& enc);
    void UnlockSource(Player* player, ObjectGuid guid);
    void BeginCooldown(uint32 guid);
    void EndWildEscape(Player* player, BattlemonEncounter& enc, std::string const& text);
    int WildSwitchMoves(Player* player, BattlemonEncounter& enc, BmCtx& ctx, BattlemonBattler*& cur);
    void AdminAudit(Player* gm, std::string const& action);
    void AdminSendSpawn(Player* gm, bool preview);
    void AdminSendOption(Player* gm, char const* name);
    void AdminSendLive(Player* gm);
    void AdminSendLog(Player* gm);
    void AdminSendPlayer(Player* gm, Player* target);
    void AdminPlayerTool(Player* gm, Player* target, std::string const& verb, std::vector<std::string> const& parts,
                         std::string& error, std::string& done);
    void AdminWorldTool(Player* gm, std::string const& verb, std::vector<std::string> const& parts,
                        std::string& error, std::string& done);
    BattlemonForm const* AdminResolveForm(std::string const& text) const;
    uint32 AdminGiveMon(uint32 guid, BattlemonForm const& form, uint32 level, bool shiny);
    void LoadTrainers();
    std::vector<std::string> PickSmartMoves(uint32 speciesId, uint32 level, uint32 formId, bool tutor) const;
    BattlemonBattler MakeTrainerMon(BattlemonForm const& form, uint32 level, uint8 skill, std::string const& item) const;

    BattlemonExtension* _extension = nullptr;
    bool _enabled = true;
    bool _announce = true;
    bool _grantToBots = false;
    uint32 _starterSpecies = 25;
    uint32 _starterLevel = 1;
    uint32 _encounterCooldown = 300;
    float _catchChance = 0.5f;
    uint32 _dailyBalls = 5;
    uint32 _winBalls = 1;
    uint32 _bagMaxStack = 99;
    uint8 _catchThrows = 0;
    // battlemon_option values by "guid:name", read once per character and kept current by SetOption.
    mutable std::mutex _optionLock;
    mutable std::unordered_map<std::string, int32> _optionCache;
    uint32 _wildDoubleChance = 10; // percent of wild encounters that are double battles
    uint32 _weightLegendary = 1;
    uint32 _weightStarter = 5;
    uint32 _weightNormal = 94;
    uint32 _winPoints = 10;
    std::unordered_set<std::string> _evoItems; // items some species evolves with
    uint32 _shinyEvery = 10;
    uint32 _pokerusOdds = 21845;  // 1 in this many wild Pokemon carry Pokerus; 0 = never
    uint32 _hyperTrainLevel = 50; // the level a Pokemon must reach before a Bottle Cap works
    uint32 _tutorMoveCost = 25;
    bool _breedEnable = true;
    uint32 _breedInterval = 900;        // seconds between egg rolls for a pair
    uint32 _blackoutMoneyMul = 10;  // copper per (badge base x level)
    uint32 _blackoutPointsPct = 5;
    uint32 _breedMaxEggs = 6;  // eggs carried as items when new ones arrive; the rest go to the Egg Box
    float _penMinHours = 1.0f;  // the Breeding Pen's egg interval range (BattlemonBreedingRules::PenIntervalSeconds)
    float _penMaxHours = 6.0f;
    uint32 _penMaxEggs = 3;     // eggs a pen keeps waiting for its owner
    struct Walker
    {
        uint32 ms = 0;
        bool valid = false;
        uint32 mapId = 0;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        float eggYards = 0.0f, friendYards = 0.0f, creditYards = 0.0f;
    };
    std::unordered_map<ObjectGuid, Walker> _walkers;
    std::mutex _walkLock;
    float _yardsPerStep = 1.0f;
    uint32 _walkFriendshipYards = 128;
    void WalkEggs(Player* player, float yards);
    uint32 _hatchSecondsPer256 = 60;    // one 256-step cycle
    uint32 _hatchTimePercent = 100;
    uint32 _hatchLevel = 1;
    uint32 _faintReviveHours = 1;
    float _greatBallMult = 1.5f;
    float _ultraBallMult = 2.0f;
    bool _badgeCap = true;          // badges limit the level a trainer's Pokemon may use and reach
    bool _obedience = true;         // above the cap a Pokemon still fights but may disobey; false blocks it instead
    bool _leagueCarry = true;       // damage and fainting carry from one League battle to the next
    uint32 _rematchMinutes = 60;    // a beaten roaming trainer accepts a rematch after this long

    // A League run in progress: the next stage to face and each Pokemon's HP after the last battle.
    struct LeagueRun
    {
        uint8 next = 1;
        uint32 expires = 0;
        std::unordered_map<uint32, int32> hp; // ownedId -> HP left (0 = fainted)
    };
    std::mutex _leagueLock;
    std::unordered_map<uint32, LeagueRun> _league; // character guid -> run
    void LeagueResult(Player* player, TrainerDef const& def, bool won, std::vector<BattlemonBattler> const& mine);
    std::string LeagueName(uint8 stage) const;

    struct Gym
    {
        std::string badge;
        std::string type;
        uint32 cap = 100;
    };
    std::unordered_map<uint32, TrainerDef> _trainers;
    std::array<Gym, 9> _gyms;                    // [0] is the cap with no badge
    std::mutex _badgeLock;
    std::unordered_map<uint32, uint8> _badges;  // character guid -> badge bits, read on first use

    std::unordered_map<uint32, BattlemonSpecies> _species;
    std::unordered_map<uint32, BattlemonForm> _forms;
    std::unordered_map<std::string, BattlemonMoveDef> _moves;
    std::unordered_map<uint32, std::vector<BattlemonLearn>> _learnsets;
    std::unordered_map<uint32, std::vector<std::string>> _tutorMoves;
    std::unordered_map<uint32, std::vector<std::string>> _eggMoves;
    std::unordered_map<uint32, BattlemonFormMoves> _formMoves;
    std::unordered_map<std::string, BattlemonItemDef> _items;
    std::vector<BattlemonShopEntry> _shop;
    std::unordered_map<std::string, std::unordered_map<std::string, float>> _typeChart;
    std::vector<uint32> _formIds;
    std::vector<uint32> _legendaryFormIds;
    std::vector<uint32> _starterFormIds;
    std::vector<uint32> _normalFormIds;
    uint32 _starterFormId = 0;

    std::mutex _lock;
    std::unordered_map<ObjectGuid, BattlemonEncounter> _encounters;
    std::unordered_map<ObjectGuid, uint64> _throwing; // overworld throw still playing out until this game ms (_lock)
    std::unordered_set<ObjectGuid> _fishing;          // a rod hooked this player's next encounter (_lock)
    std::mutex _challengeLock;
    std::unordered_map<uint32, Challenge> _challenges; // by character guid, loaded on first use
    BattlemonSession* _currentSession = nullptr;
};

#define sBattlemonMgr BattlemonMgr::instance()

#endif
