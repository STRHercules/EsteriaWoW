/*
 * Legacy: account-wide progression shared by every character on an account (see EsteriaWoW/LEGACY.md).
 *
 * One cached LegacyAccount per account with a real (non-bot) character online. Rank is never stored: it is derived
 * from lifetime XP through the rank curve, and available points are rank minus points spent, so nothing can drift.
 */
#pragma once

#include "Define.h"

#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class Player;

// Main-tree branches; slot 8 of the affinity array is PvP Affinity (every PvP-tree branch reads it).
enum LegacyBranch : uint8
{
    LEGACY_WARFARE = 0, LEGACY_EXPLORATION, LEGACY_ARTISANRY, LEGACY_SURVIVAL, LEGACY_COMMERCE,
    LEGACY_HOMESTEADING, LEGACY_COMPANIONSHIP, LEGACY_INFAMY,
    LEGACY_PVP_AFFINITY = 8,
    LEGACY_AFFINITY_SLOTS = 9,
};

// account_legacy_milestone kinds: each (kind, ref) pays once per account.
enum LegacyMilestone : uint8
{
    LEGACY_MILESTONE_LEVEL = 1,         // ref = character level reached
    LEGACY_MILESTONE_COLLECTION = 2,    // ref = mount or companion spell
    LEGACY_MILESTONE_DECOR = 3,         // ref = housing decor id, first placed
    LEGACY_MILESTONE_WORLD_HOME = 4,    // ref = 0, first world home raised
    LEGACY_MILESTONE_BATTLEMON = 5,     // ref = Battlemon species, first caught
    LEGACY_MILESTONE_BACKFILL = 6,      // ref = 0, the one-time launch grant
};

// Which talent set a player's combat uses right now (besides the always-on convenience talents).
enum class LegacyContext : uint8
{
    PvE = 0,   // main-tree combat talents
    PvP = 1,   // the PvP tree: Wilderness, or PvP-flagged in the open world
    Off = 2,   // neither: battlegrounds, arenas, duels
};

enum class LegacyTree : uint8
{
    Main = 0,
    PvP  = 1,
};

struct LegacyNode
{
    uint16 id = 0;
    uint8 tree = 0;
    uint8 branch = 0;      // 0-7 main branches, 255 the root
    uint8 tier = 0;
    uint8 maxRank = 1;
    uint8 cost = 1;
    uint16 requiresNode = 0;
    uint8 requiresAffinity = 0;
    uint8 effectType = 0;  // 0 aura spell (later phases), 1 server modifier
    bool pveCombat = false; // main-tree combat talent: only in the PvE context
    std::string effectKey;
    float effectValue = 0.0f;
    std::string icon;
    std::string name;
    std::string description;
};

struct LegacyAccount
{
    uint64 xp = 0;
    uint32 dailyXp = 0;
    uint32 dailyDay = 0;
    uint32 respecs[2] = { 0, 0 };
    uint32 respecDay[2] = { 0, 0 };
    uint64 affinity[LEGACY_AFFINITY_SLOTS] = {};           // per branch, fed only by that branch's theme activity
    std::map<uint16, uint8> talents;                       // node -> rank
    std::unordered_map<std::string, float> totals;         // effect key -> summed value, always on
    std::unordered_map<std::string, float> pveTotals;      // main-tree combat talents: the PvE context only
    std::unordered_map<std::string, float> pvpTotals;      // the PvP tree: the PvP context only
    uint32 refs = 0;                                       // real characters of this account online
    bool dirty = false;
};

enum class LegacyBuyResult : uint8
{
    Ok,
    Unloaded,
    NoNode,
    MaxRank,
    NeedsNode,
    NeedsTier,
    NeedsAffinity,
    NoPoints,
};

class LegacyMgr
{
public:
    static LegacyMgr* instance();

    void LoadConfig();
    void LoadNodes();
    bool Enabled() const { return _enabled; }
    // Legacy only follows real players: playerbot sessions, including bot-driven alts, earn and get nothing.
    bool Tracks(Player const* player) const;

    void OnLogin(Player* player);
    void OnLogout(Player* player);
    void Save(uint32 accountId);

    // Normal XP the player earned (or would have earned at the level cap); credits XpSharePct of it.
    void OnNormalXp(Player* player, uint32 xp);
    void OnLevelChanged(Player* player, uint8 oldLevel);
    // Adds Legacy XP to the player's account. Capped gains count toward the daily soft cap. Returns XP added.
    uint64 GrantXp(Player* player, uint64 amount, bool capped);

    // Theme activity: adds Branch Affinity and the matching Legacy XP (amount x ThemeXpPerAffinity, daily-capped).
    // Other modules call this; branch is a LegacyBranch. Bots and unloaded accounts are ignored.
    void Credit(Player* player, uint8 branch, uint32 amount);
    // The same for an account that may be offline (an auction sold while away): online goes through Credit,
    // offline adds straight to the stored rows.
    void CreditAccount(uint32 accountId, uint8 branch, uint32 amount);
    // Credit only the first time this account reaches (kind, ref); false when it already had.
    bool CreditOnce(Player* player, uint8 branch, uint32 amount, LegacyMilestone kind, uint32 ref);
    uint64 AffinityNeeded(uint8 tier) const { return tier == 0 ? 0 : (tier == 1 ? _affinityTier1 : _affinityTier2); }

    // Summed value of one effect key for the player's account; 0 when none.
    // An effect key's total: always-on talents plus the set the player's context switches on.
    float Mod(Player const* player, std::string_view key);
    static LegacyContext Context(Player const* player);
    // Mod for an account that may be offline (a world home's weekly upkeep); reads the database when it is.
    float ModAccount(uint32 accountId, std::string_view key);
    // price less the account's <key> percent, for module purchases
    uint32 Discounted(Player const* player, uint32 price, std::string_view key);

    LegacyBuyResult Buy(Player* player, uint16 nodeId);

    // Character select (no character in the world): the client's character-list request may carry a talent to learn
    // (footer LGB1), and the list carries the account's Legacy as text lines in the window's own message format
    // (tail block LGE1). See LegacyGlue in LegacyScripts.cpp.
    void GlueLearn(uint32 accountId, uint16 nodeId);
    std::string GlueBlob(uint32 accountId);
    // Gold cost of the next respec of that tree, in copper.
    uint32 RespecCost(Player const* player, LegacyTree tree);
    // Clears every node of that tree and charges RespecCost. False when unloaded, empty or unaffordable.
    bool Respec(Player* player, LegacyTree tree);

    uint32 RankForXp(uint64 xp) const;
    uint64 XpForRank(uint32 rank) const;   // lifetime XP needed to reach the rank
    uint32 PointsSpent(LegacyAccount const& account) const;
    uint32 PointsInBranch(LegacyAccount const& account, uint8 tree, uint8 branch) const;
    bool Snapshot(uint32 accountId, LegacyAccount& out);
    uint32 DailyCap() const { return _dailyCap; }

    // Client window (Addons/EsteriaLegacy): addon whispers, client -> server "ELGC\t<body>", server -> client
    // "ELGS\t<body>". See LegacyScripts.cpp for the message list.
    void HandleClient(Player* player, std::string const& body);
    void SendState(Player* player);
    void SendContext(Player* player, LegacyContext context) { Send(player, "CX\t" + std::to_string(uint32(context))); }
    std::map<uint16, LegacyNode> const& Nodes() const { return _nodes; }
    void Reset(uint32 accountId);

private:
    void Send(Player* player, std::string const& body);
    void SendNodes(Player* player);
    void SendTalents(Player* player);
    void Rebuild(LegacyAccount& account) const;
    bool LoadAccount(uint32 accountId, LegacyAccount& out);   // from the database, totals rebuilt
    void Backfill(Player* player);
    // Every purchase rule; on Ok the rank is raised in `account` and returned in newRank. Call under _lock.
    LegacyBuyResult TryBuy(LegacyAccount& account, uint16 nodeId, uint8& newRank);
    std::vector<std::string> NodeLines();
    std::vector<std::string> TalentLines(LegacyAccount const& account) const;
    std::vector<std::string> StateLines(LegacyAccount const& account, uint32 respecMain, uint32 respecPvp) const;
    uint32 RecentRespecs(LegacyAccount const& account, LegacyTree tree) const;

    std::mutex _lock;
    std::unordered_map<uint32, LegacyAccount> _accounts;
    std::map<uint16, LegacyNode> _nodes;
    std::unordered_map<uint32, std::string> _glueResults;   // account -> the B/E line answering its last LGB1

    bool _enabled = false;
    uint32 _sharePct = 10;
    uint32 _dailyCap = 50000;
    uint32 _overCapPct = 25;
    uint32 _levelMilestoneXp = 1000;
    uint32 _backfillPct = 35;
    double _rankBase = 1000.0;
    double _rankExponent = 1.5;
    uint32 _respecBaseGold = 10;
    uint32 _respecMaxGold = 1000;
    uint32 _respecDecayDays = 7;
    uint32 _themeXp = 10;
    uint64 _affinityTier1 = 250;
    uint64 _affinityTier2 = 1000;
};

#define sLegacyMgr LegacyMgr::instance()
