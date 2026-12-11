#include "LegacyMgr.h"

#include "Chat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Log.h"
#include "Player.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Tokenize.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"
#include "WorldPvpWilderness.h"
#include "DBCStores.h"
#include "ObjectMgr.h"

#include <algorithm>
#include <cmath>

namespace
{
    constexpr uint32 RANK_SEARCH_LIMIT = 1000000;
    constexpr uint32 POINTS_PER_TIER = 5;
    constexpr uint8 ROOT_BRANCH = 255;
    char const* const AFFINITY_NAMES[LEGACY_AFFINITY_SLOTS] = { "Warfare", "Exploration", "Artisanry", "Survival",
        "Commerce", "Homesteading", "Companionship", "Infamy", "PvP" };

    uint32 Today()
    {
        return uint32(GameTime::GetGameTime().count() / DAY);
    }
}

LegacyMgr* LegacyMgr::instance()
{
    static LegacyMgr mgr;
    return &mgr;
}

void LegacyMgr::LoadConfig()
{
    _enabled = sConfigMgr->GetOption<bool>("Legacy.Enable", true);
    _sharePct = sConfigMgr->GetOption<uint32>("Legacy.XpSharePct", 10);
    _dailyCap = sConfigMgr->GetOption<uint32>("Legacy.DailyCap", 50000);
    _overCapPct = std::min<uint32>(sConfigMgr->GetOption<uint32>("Legacy.OverCapPct", 25), 100);
    _levelMilestoneXp = sConfigMgr->GetOption<uint32>("Legacy.LevelMilestoneXp", 1000);
    _rankBase = std::max(1.0, double(sConfigMgr->GetOption<float>("Legacy.RankBaseXp", 1000.0f)));
    _rankExponent = std::clamp(double(sConfigMgr->GetOption<float>("Legacy.RankExponent", 1.5f)), 0.0, 4.0);

    _respecBaseGold = sConfigMgr->GetOption<uint32>("Legacy.RespecBaseGold", 10);
    _respecMaxGold = std::max(_respecBaseGold, sConfigMgr->GetOption<uint32>("Legacy.RespecMaxGold", 1000));
    _respecDecayDays = std::max<uint32>(1, sConfigMgr->GetOption<uint32>("Legacy.RespecDecayDays", 7));

    _themeXp = sConfigMgr->GetOption<uint32>("Legacy.ThemeXpPerAffinity", 10);
    _backfillPct = std::min<uint32>(sConfigMgr->GetOption<uint32>("Legacy.BackfillPct", 35), 50);
    _affinityTier1 = std::max<uint32>(1, sConfigMgr->GetOption<uint32>("Legacy.AffinityTier1", 250));
    _affinityTier2 = std::max<uint64>(_affinityTier1, sConfigMgr->GetOption<uint32>("Legacy.AffinityTier2", 1000));

    for (uint32 rank : { 1u, 10u, 100u })
        if (RankForXp(XpForRank(rank)) != rank || RankForXp(XpForRank(rank) - 1) != rank - 1)
            LOG_ERROR("module.legacy", "Rank curve self-check failed at rank {}", rank);
}

void LegacyMgr::LoadNodes()
{
    std::map<uint16, LegacyNode> nodes;
    if (QueryResult result = WorldDatabase.Query(
        "SELECT `id`, `tree`, `branch`, `tier`, `max_rank`, `cost`, `requires_node`, `requires_affinity`, "
        "`effect_type`, `effect_key`, `effect_value`, `name`, `description`, `icon`, `pve_combat` FROM `legacy_node`"))
    {
        do
        {
            Field* f = result->Fetch();
            LegacyNode node;
            node.id = f[0].Get<uint16>();
            node.tree = f[1].Get<uint8>();
            node.branch = f[2].Get<uint8>();
            node.tier = f[3].Get<uint8>();
            node.maxRank = f[4].Get<uint8>();
            node.cost = f[5].Get<uint8>();
            node.requiresNode = f[6].Get<uint16>();
            node.requiresAffinity = f[7].Get<uint8>();
            node.effectType = f[8].Get<uint8>();
            node.effectKey = f[9].Get<std::string>();
            node.effectValue = f[10].Get<float>();
            node.name = f[11].Get<std::string>();
            node.description = f[12].Get<std::string>();
            node.icon = f[13].Get<std::string>();
            node.pveCombat = f[14].Get<uint8>() != 0;
            // Tabs separate fields on the wire; a tab in data would shift every field after it.
            for (std::string* text : { &node.name, &node.description, &node.icon, &node.effectKey })
                std::replace(text->begin(), text->end(), '\t', ' ');
            if (!node.id || !node.maxRank || !node.cost || node.tree > uint8(LegacyTree::PvP))
            {
                LOG_ERROR("module.legacy", "legacy_node {} rejected: zero id, rank or cost, or unknown tree", node.id);
                continue;
            }
            nodes[node.id] = std::move(node);
        } while (result->NextRow());
    }
    for (auto const& [id, node] : nodes)
        if (node.requiresNode && !nodes.contains(node.requiresNode))
            LOG_ERROR("module.legacy", "legacy_node {} requires missing node {}; it can never be bought", id,
                node.requiresNode);

    std::lock_guard<std::mutex> guard(_lock);
    _nodes = std::move(nodes);
    for (auto& [accountId, account] : _accounts)
        Rebuild(account);
    LOG_INFO("module.legacy", "Loaded {} Legacy nodes", _nodes.size());
}

void LegacyMgr::Rebuild(LegacyAccount& account) const
{
    account.totals.clear();
    account.pveTotals.clear();
    account.pvpTotals.clear();
    for (auto const& [nodeId, rank] : account.talents)
    {
        auto found = _nodes.find(nodeId);
        if (found == _nodes.end() || found->second.effectType != 1 || found->second.effectKey.empty())
            continue;
        LegacyNode const& node = found->second;
        auto& into = node.tree == uint8(LegacyTree::PvP) ? account.pvpTotals
            : (node.pveCombat ? account.pveTotals : account.totals);
        into[node.effectKey] += node.effectValue * std::min(rank, node.maxRank);
    }
}

bool LegacyMgr::Tracks(Player const* player) const
{
    return _enabled && player && player->GetSession() && !player->GetSession()->IsBot();
}

void LegacyMgr::OnLogin(Player* player)
{
    if (!Tracks(player))
        return;
    uint32 const accountId = player->GetSession()->GetAccountId();
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(accountId);
        if (found != _accounts.end())
        {
            ++found->second.refs;
            return;
        }
    }

    LegacyAccount loaded;
    LoadAccount(accountId, loaded);

    bool inserted;
    {
        std::lock_guard<std::mutex> guard(_lock);
        // Another character of the account may have loaded it while we queried; keep that copy.
        auto [entry, added] = _accounts.try_emplace(accountId, loaded);
        ++entry->second.refs;
        inserted = added;
    }
    if (inserted)   // outside the lock: Backfill grants through GrantXp, which takes it
        Backfill(player);
}

// The launch grant: what the account's characters already did, priced as the live rules would have paid it (the XP
// share of every level, the level milestones, and the Exploration / Artisanry / Survival theme XP for explored areas,
// flight paths and profession points), times Legacy.BackfillPct. Legacy XP only: no Affinity. Once per account.
void LegacyMgr::Backfill(Player* player)
{
    uint32 const accountId = player->GetSession()->GetAccountId();
    if (!_backfillPct || CharacterDatabase.Query("SELECT 1 FROM `account_legacy_milestone` WHERE `account_id` = {} "
        "AND `kind` = {} AND `ref` = 0", accountId, uint32(LEGACY_MILESTONE_BACKFILL)))
        return;
    // Mark it first: a crash after this loses the grant rather than paying it twice.
    CharacterDatabase.DirectExecute("INSERT IGNORE INTO `account_legacy_milestone` (`account_id`, `kind`, `ref`) "
        "VALUES ({}, {}, 0)", accountId, uint32(LEGACY_MILESTONE_BACKFILL));

    auto bits = [](std::string const& text) {
        uint64 n = 0;
        for (std::string_view word : Acore::Tokenize(text, ' ', false))
            if (Optional<uint32> v = Acore::StringTo<uint32>(word))
                for (uint32 x = *v; x; x &= x - 1)
                    ++n;
        return n;
    };
    uint64 levelXp = 0, milestones = 0, areas = 0, flights = 0, skillPoints = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT `level`, `xp`, `exploredZones`, `taximask` FROM `characters` "
        "WHERE `account` = {}", accountId))
    {
        do
        {
            Field* f = result->Fetch();
            uint8 const level = f[0].Get<uint8>();
            uint64 xp = f[1].Get<uint32>();
            for (uint8 l = 1; l < level; ++l)
                xp += sObjectMgr->GetXPForLevel(l);
            levelXp += xp;
            for (uint32 m = 10; m <= level; m += 10)
                milestones += uint64(_levelMilestoneXp) * (m / 10);
            areas += bits(f[2].Get<std::string>());
            flights += bits(f[3].Get<std::string>());
        } while (result->NextRow());
    }
    if (QueryResult result = CharacterDatabase.Query("SELECT s.`skill`, s.`value` FROM `character_skills` s JOIN `characters` c "
        "ON c.`guid` = s.`guid` WHERE c.`account` = {}", accountId))
    {
        do
        {
            Field* f = result->Fetch();
            SkillLineEntry const* line = sSkillLineStore.LookupEntry(f[0].Get<uint16>());
            if (line && (line->categoryId == SKILL_CATEGORY_PROFESSION || line->categoryId == SKILL_CATEGORY_SECONDARY))
                skillPoints += f[1].Get<uint16>();
        } while (result->NextRow());
    }
    // the live hooks: 5 Exploration per area, 10 per flight path, 2 Artisanry / Survival per skill point
    uint64 const worth = levelXp * _sharePct / 100 + milestones + (areas * 5 + flights * 10 + skillPoints * 2) * _themeXp;
    uint64 const grant = worth * _backfillPct / 100;
    LOG_INFO("module", "Legacy backfill: account {} granted {} ({}% of {}: level XP {}, milestones {}, areas {}, flight "
        "paths {}, skill points {})", accountId, grant, _backfillPct, worth, levelXp, milestones, areas, flights, skillPoints);
    if (!grant)
        return;
    GrantXp(player, grant, false);
    Save(accountId);
    Send(player, Acore::StringFormat("BF\t{}", grant));
    ChatHandler(player->GetSession()).PSendSysMessage("|cffe6c56aYour Legacy remembers.|r Everything your characters "
        "have already done is worth {} Legacy XP, granted once to your whole account.", grant);
}

bool LegacyMgr::LoadAccount(uint32 accountId, LegacyAccount& out)
{
    out = LegacyAccount();
    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `xp`, `daily_xp`, `daily_day`, `respecs`, `pvp_respecs`, `respec_day`, `pvp_respec_day` "
        "FROM `account_legacy` WHERE `account_id` = {}", accountId))
    {
        Field* fields = result->Fetch();
        out.xp = fields[0].Get<uint64>();
        out.dailyXp = fields[1].Get<uint32>();
        out.dailyDay = fields[2].Get<uint32>();
        out.respecs[0] = fields[3].Get<uint32>();
        out.respecs[1] = fields[4].Get<uint32>();
        out.respecDay[0] = fields[5].Get<uint32>();
        out.respecDay[1] = fields[6].Get<uint32>();
    }
    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `node_id`, `node_rank` FROM `account_legacy_talent` WHERE `account_id` = {}", accountId))
    {
        do
        {
            Field* fields = result->Fetch();
            out.talents[fields[0].Get<uint16>()] = fields[1].Get<uint8>();
        } while (result->NextRow());
    }
    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `branch`, `value` FROM `account_legacy_affinity` WHERE `account_id` = {}", accountId))
    {
        do
        {
            Field* fields = result->Fetch();
            if (uint8 const branch = fields[0].Get<uint8>(); branch < LEGACY_AFFINITY_SLOTS)
                out.affinity[branch] = fields[1].Get<uint64>();
        } while (result->NextRow());
    }

    std::lock_guard<std::mutex> guard(_lock);
    Rebuild(out);
    return true;
}

void LegacyMgr::OnLogout(Player* player)
{
    if (!Tracks(player))
        return;
    uint32 const accountId = player->GetSession()->GetAccountId();
    Save(accountId);
    std::lock_guard<std::mutex> guard(_lock);
    auto found = _accounts.find(accountId);
    if (found != _accounts.end() && --found->second.refs == 0)
        _accounts.erase(found);
}

void LegacyMgr::Save(uint32 accountId)
{
    LegacyAccount copy;
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(accountId);
        if (found == _accounts.end() || !found->second.dirty)
            return;
        found->second.dirty = false;
        copy = found->second;
    }
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append(
        "REPLACE INTO `account_legacy` (`account_id`, `xp`, `daily_xp`, `daily_day`, `respecs`, `pvp_respecs`, "
        "`respec_day`, `pvp_respec_day`) VALUES ({}, {}, {}, {}, {}, {}, {}, {})",
        accountId, copy.xp, copy.dailyXp, copy.dailyDay, copy.respecs[0], copy.respecs[1], copy.respecDay[0],
        copy.respecDay[1]);
    for (uint8 branch = 0; branch < LEGACY_AFFINITY_SLOTS; ++branch)
        if (copy.affinity[branch])
            trans->Append("REPLACE INTO `account_legacy_affinity` (`account_id`, `branch`, `value`) VALUES ({}, {}, {})",
                accountId, branch, copy.affinity[branch]);
    CharacterDatabase.CommitTransaction(trans);
}

void LegacyMgr::OnNormalXp(Player* player, uint32 xp)
{
    if (xp && _sharePct)
        GrantXp(player, uint64(xp) * _sharePct / 100, true);
}

void LegacyMgr::OnLevelChanged(Player* player, uint8 oldLevel)
{
    if (!Tracks(player) || !_levelMilestoneXp)
        return;
    uint32 const accountId = player->GetSession()->GetAccountId();
    uint64 const guid = player->GetGUID().GetCounter();
    for (uint32 level = oldLevel + 1u; level <= player->GetLevel(); ++level)
    {
        if (level % 10)
            continue;
        uint64 const ref = (guid << 8) | level;
        // Once per character and level: a GM level-down and re-level never pays twice.
        if (CharacterDatabase.Query("SELECT 1 FROM `account_legacy_milestone` WHERE `account_id` = {} AND `kind` = {} "
            "AND `ref` = {}", accountId, LEGACY_MILESTONE_LEVEL, ref))
            continue;
        CharacterDatabase.Execute("INSERT IGNORE INTO `account_legacy_milestone` (`account_id`, `kind`, `ref`) "
            "VALUES ({}, {}, {})", accountId, LEGACY_MILESTONE_LEVEL, ref);
        GrantXp(player, uint64(_levelMilestoneXp) * (level / 10), false);
    }
}

uint64 LegacyMgr::GrantXp(Player* player, uint64 amount, bool capped)
{
    if (!amount || !Tracks(player))
        return 0;
    uint32 const accountId = player->GetSession()->GetAccountId();
    uint64 gained = amount;
    uint32 oldRank;
    uint32 newRank;
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(accountId);
        if (found == _accounts.end())
            return 0;
        LegacyAccount& account = found->second;

        if (capped)   // play-earned XP (share and theme activity) gets the capstones' Legacy XP bonus
            if (auto bonus = account.totals.find("legacy_xp_pct"); bonus != account.totals.end() && bonus->second > 0.0f)
                amount += uint64(double(amount) * bonus->second / 100.0);
        gained = amount;

        if (capped && _dailyCap)
        {
            uint32 const today = Today();
            if (account.dailyDay != today)
            {
                account.dailyDay = today;
                account.dailyXp = 0;
            }
            uint64 const room = account.dailyXp < _dailyCap ? _dailyCap - account.dailyXp : 0;
            uint64 const full = std::min(amount, room);
            gained = full + (amount - full) * _overCapPct / 100;
            account.dailyXp = uint32(std::min<uint64>(uint64(account.dailyXp) + amount, UINT32_MAX));
        }

        oldRank = RankForXp(account.xp);
        account.xp += gained;
        newRank = RankForXp(account.xp);
        account.dirty = true;
    }

    Send(player, Acore::StringFormat("X\t{}", gained));
    if (newRank > oldRank)
    {
        Send(player, Acore::StringFormat("R\t{}", newRank));
        ChatHandler(player->GetSession()).PSendSysMessage(
            "|cffe6c56aYour Legacy has reached Rank {}.|r All characters on your account share it.", newRank);
    }
    SendState(player);
    return gained;
}

float LegacyMgr::Mod(Player const* player, std::string_view key)
{
    if (!Tracks(player))
        return 0.0f;
    std::lock_guard<std::mutex> guard(_lock);
    auto found = _accounts.find(player->GetSession()->GetAccountId());
    if (found == _accounts.end())
        return 0.0f;
    std::string const k(key);
    LegacyAccount const& account = found->second;
    float value = 0.0f;
    if (auto total = account.totals.find(k); total != account.totals.end())
        value += total->second;
    if (account.pveTotals.empty() && account.pvpTotals.empty())
        return value;
    LegacyContext const context = Context(player);
    auto const& set = context == LegacyContext::PvE ? account.pveTotals : account.pvpTotals;
    if (context != LegacyContext::Off)
        if (auto total = set.find(k); total != set.end())
            value += total->second;
    return value;
}

LegacyContext LegacyMgr::Context(Player const* player)
{
    Map const* map = player->FindMap();
    if (!map || map->IsBattlegroundOrArena() || player->InBattleground() || player->duel)
        return LegacyContext::Off;
    Unit const* unit = player;   // Player hides the const flag readers
    if (unit->IsPvP() || unit->IsFFAPvP() || Acore::WorldPvp::IsWildernessLocation(*player))
        return LegacyContext::PvP;
    return LegacyContext::PvE;
}

float LegacyMgr::ModAccount(uint32 accountId, std::string_view key)
{
    if (!_enabled)
        return 0.0f;
    LegacyAccount account;
    bool cached = false;
    {
        std::lock_guard<std::mutex> guard(_lock);
        if (auto found = _accounts.find(accountId); found != _accounts.end())
            account = found->second, cached = true;
    }
    if (!cached && !LoadAccount(accountId, account))
        return 0.0f;
    auto total = account.totals.find(std::string(key));
    return total == account.totals.end() ? 0.0f : total->second;
}

uint32 LegacyMgr::Discounted(Player const* player, uint32 price, std::string_view key)
{
    float const pct = std::min(Mod(player, key), 90.0f);
    return pct > 0.0f ? uint32(price * (1.0f - pct / 100.0f)) : price;
}

uint32 LegacyMgr::PointsSpent(LegacyAccount const& account) const
{
    uint32 spent = 0;
    for (auto const& [nodeId, rank] : account.talents)
    {
        auto found = _nodes.find(nodeId);
        spent += rank * (found != _nodes.end() ? found->second.cost : 1u);   // a retired node still holds its points
    }
    return spent;
}

uint32 LegacyMgr::PointsInBranch(LegacyAccount const& account, uint8 tree, uint8 branch) const
{
    uint32 spent = 0;
    for (auto const& [nodeId, rank] : account.talents)
    {
        auto found = _nodes.find(nodeId);
        if (found != _nodes.end() && found->second.tree == tree && found->second.branch == branch)
            spent += rank * found->second.cost;
    }
    return spent;
}

LegacyBuyResult LegacyMgr::TryBuy(LegacyAccount& account, uint16 nodeId, uint8& newRank)
{
    auto nodeIt = _nodes.find(nodeId);
    if (nodeIt == _nodes.end())
        return LegacyBuyResult::NoNode;
    LegacyNode const& node = nodeIt->second;

    uint8 const rank = account.talents.contains(nodeId) ? account.talents[nodeId] : 0;
    if (rank >= node.maxRank)
        return LegacyBuyResult::MaxRank;
    if (node.requiresNode && !account.talents.contains(node.requiresNode))
        return LegacyBuyResult::NeedsNode;
    if (node.branch != ROOT_BRANCH && node.tier > 1 &&
        PointsInBranch(account, node.tree, node.branch) < (node.tier - 1u) * POINTS_PER_TIER)
        return LegacyBuyResult::NeedsTier;
    uint8 const slot = node.tree == uint8(LegacyTree::PvP) ? uint8(LEGACY_PVP_AFFINITY) : node.branch;
    if (node.requiresAffinity && (slot >= LEGACY_AFFINITY_SLOTS ||
        account.affinity[slot] < AffinityNeeded(node.requiresAffinity)))
        return LegacyBuyResult::NeedsAffinity;
    if (RankForXp(account.xp) < PointsSpent(account) + node.cost)
        return LegacyBuyResult::NoPoints;

    newRank = rank + 1;
    account.talents[nodeId] = newRank;
    Rebuild(account);
    return LegacyBuyResult::Ok;
}

LegacyBuyResult LegacyMgr::Buy(Player* player, uint16 nodeId)
{
    if (!Tracks(player))
        return LegacyBuyResult::Unloaded;
    uint32 const accountId = player->GetSession()->GetAccountId();
    uint8 newRank = 0;
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(accountId);
        if (found == _accounts.end())
            return LegacyBuyResult::Unloaded;
        if (LegacyBuyResult const result = TryBuy(found->second, nodeId, newRank); result != LegacyBuyResult::Ok)
            return result;
    }
    CharacterDatabase.Execute("REPLACE INTO `account_legacy_talent` (`account_id`, `node_id`, `node_rank`) "
        "VALUES ({}, {}, {})", accountId, nodeId, newRank);
    player->UpdateSpeed(MOVE_RUN, true);
    return LegacyBuyResult::Ok;
}

void LegacyMgr::GlueLearn(uint32 accountId, uint16 nodeId)
{
    if (!_enabled)
        return;
    LegacyAccount account;
    LoadAccount(accountId, account);
    uint8 newRank = 0;
    LegacyBuyResult result;
    {
        std::lock_guard<std::mutex> guard(_lock);
        // A character of the account still cached (logging out) holds the newest copy; buy on that one.
        auto found = _accounts.find(accountId);
        result = TryBuy(found != _accounts.end() ? found->second : account, nodeId, newRank);
        _glueResults[accountId] = result == LegacyBuyResult::Ok ? Acore::StringFormat("B\t{}\t{}", nodeId, newRank)
            : Acore::StringFormat("E\t{}\t{}", uint32(result), nodeId);
    }
    if (result == LegacyBuyResult::Ok)
        CharacterDatabase.Execute("REPLACE INTO `account_legacy_talent` (`account_id`, `node_id`, `node_rank`) "
            "VALUES ({}, {}, {})", accountId, nodeId, newRank);
}

std::string LegacyMgr::GlueBlob(uint32 accountId)
{
    if (!_enabled)
        return {};
    LegacyAccount account;
    bool cached;
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(accountId);
        cached = found != _accounts.end();
        if (cached)
            account = found->second;
    }
    if (!cached)
        LoadAccount(accountId, account);
    std::vector<std::string> lines = NodeLines();
    for (std::string& line : TalentLines(account))
        lines.push_back(std::move(line));
    for (std::string& line : StateLines(account, 0, 0))   // resets cost a character's gold: in game only
        lines.push_back(std::move(line));
    {
        std::lock_guard<std::mutex> guard(_lock);
        if (auto result = _glueResults.find(accountId); result != _glueResults.end())
        {
            lines.push_back(result->second);
            _glueResults.erase(result);
        }
    }
    std::string blob;
    for (std::string const& line : lines)
        blob += line + "\n";
    return blob;
}

uint32 LegacyMgr::RecentRespecs(LegacyAccount const& account, LegacyTree tree) const
{
    uint8 const t = uint8(tree);
    uint32 const decayed = Today() > account.respecDay[t] ? (Today() - account.respecDay[t]) / _respecDecayDays : 0;
    return account.respecs[t] > decayed ? account.respecs[t] - decayed : 0;
}

uint32 LegacyMgr::RespecCost(Player const* player, LegacyTree tree)
{
    if (!Tracks(player))
        return 0;
    std::lock_guard<std::mutex> guard(_lock);
    auto found = _accounts.find(player->GetSession()->GetAccountId());
    if (found == _accounts.end())
        return 0;
    uint32 const recent = std::min<uint32>(RecentRespecs(found->second, tree), 20);
    return uint32(std::min<uint64>(uint64(_respecBaseGold) << recent, _respecMaxGold)) * GOLD;
}

bool LegacyMgr::Respec(Player* player, LegacyTree tree)
{
    uint32 const cost = RespecCost(player, tree);
    if (!Tracks(player) || !player->HasEnoughMoney(cost))
        return false;
    uint32 const accountId = player->GetSession()->GetAccountId();
    std::vector<uint16> cleared;
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(accountId);
        if (found == _accounts.end())
            return false;
        LegacyAccount& account = found->second;
        for (auto it = account.talents.begin(); it != account.talents.end();)
        {
            auto node = _nodes.find(it->first);
            // A node no longer defined is refunded by any respec, so its points are never stranded.
            if (node == _nodes.end() || node->second.tree == uint8(tree))
            {
                cleared.push_back(it->first);
                it = account.talents.erase(it);
            }
            else
                ++it;
        }
        if (cleared.empty())
            return false;
        uint8 const t = uint8(tree);
        account.respecs[t] = RecentRespecs(account, tree) + 1;
        account.respecDay[t] = Today();
        account.dirty = true;
        Rebuild(account);
    }
    player->ModifyMoney(-int32(cost));
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    for (uint16 nodeId : cleared)
        trans->Append("DELETE FROM `account_legacy_talent` WHERE `account_id` = {} AND `node_id` = {}", accountId,
            nodeId);
    CharacterDatabase.CommitTransaction(trans);
    Save(accountId);
    player->UpdateSpeed(MOVE_RUN, true);
    return true;
}

uint64 LegacyMgr::XpForRank(uint32 rank) const
{
    double total = 0.0;
    for (uint32 r = 1; r <= rank; ++r)
        total += _rankBase * std::pow(double(r), _rankExponent);
    return uint64(std::ceil(total));   // rounded up so exactly this much XP reaches the rank
}

uint32 LegacyMgr::RankForXp(uint64 xp) const
{
    double needed = 0.0;
    uint32 rank = 0;
    while (rank < RANK_SEARCH_LIMIT)
    {
        needed += _rankBase * std::pow(double(rank + 1), _rankExponent);
        if (double(xp) < needed)
            break;
        ++rank;
    }
    return rank;
}

bool LegacyMgr::Snapshot(uint32 accountId, LegacyAccount& out)
{
    std::lock_guard<std::mutex> guard(_lock);
    auto found = _accounts.find(accountId);
    if (found == _accounts.end())
        return false;
    out = found->second;
    return true;
}

void LegacyMgr::Reset(uint32 accountId)
{
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(accountId);
        if (found != _accounts.end())
        {
            uint32 const refs = found->second.refs;
            found->second = LegacyAccount();
            found->second.refs = refs;
        }
    }
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    for (char const* table : { "account_legacy", "account_legacy_affinity", "account_legacy_talent",
        "account_legacy_milestone" })
        trans->Append("DELETE FROM `{}` WHERE `account_id` = {}", table, accountId);
    CharacterDatabase.CommitTransaction(trans);
}

void LegacyMgr::Send(Player* player, std::string const& body)
{
    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, "ELGS\t" + body);
    player->SendDirectMessage(&data);
}

std::vector<std::string> LegacyMgr::StateLines(LegacyAccount const& account, uint32 respecMain, uint32 respecPvp) const
{
    uint32 const rank = RankForXp(account.xp);
    uint32 const daily = account.dailyDay == Today() ? account.dailyXp : 0;
    std::string values;
    for (uint8 branch = 0; branch < LEGACY_AFFINITY_SLOTS; ++branch)
        values += Acore::StringFormat("{}{}", branch ? "," : "", account.affinity[branch]);
    return {
        Acore::StringFormat("S\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", account.xp, rank, XpForRank(rank),
            XpForRank(rank + 1), PointsSpent(account), daily, _dailyCap, respecMain, respecPvp),
        Acore::StringFormat("F\t{}\t{}\t{}", values, _affinityTier1, _affinityTier2),
    };
}

void LegacyMgr::SendState(Player* player)
{
    LegacyAccount account;
    if (!Tracks(player) || !Snapshot(player->GetSession()->GetAccountId(), account))
        return;
    for (std::string const& line : StateLines(account, RespecCost(player, LegacyTree::Main),
        RespecCost(player, LegacyTree::PvP)))
        Send(player, line);
    SendContext(player, Context(player));
}

std::vector<std::string> LegacyMgr::NodeLines()
{
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> guard(_lock);
        for (auto const& [id, node] : _nodes)
            lines.push_back(Acore::StringFormat("N\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", id, node.tree,
                node.branch, node.tier, node.maxRank, node.cost, node.requiresNode, node.requiresAffinity, node.icon,
                node.name, node.description.substr(0, 150), node.pveCombat ? 1 : 0));
    }
    lines.push_back(Acore::StringFormat("NE\t{}", lines.size()));
    return lines;
}

void LegacyMgr::SendNodes(Player* player)
{
    for (std::string const& line : NodeLines())
        Send(player, line);
}

std::vector<std::string> LegacyMgr::TalentLines(LegacyAccount const& account) const
{
    // Chunks stay well under the 255-byte addon message limit.
    std::vector<std::string> lines;
    std::string chunk;
    for (auto const& [nodeId, rank] : account.talents)
    {
        chunk += Acore::StringFormat("{}:{},", nodeId, rank);
        if (chunk.size() > 200)
        {
            lines.push_back("T\t" + chunk);
            chunk.clear();
        }
    }
    if (!chunk.empty())
        lines.push_back("T\t" + chunk);
    lines.push_back("TE");
    return lines;
}

void LegacyMgr::SendTalents(Player* player)
{
    LegacyAccount account;
    if (!Snapshot(player->GetSession()->GetAccountId(), account))
        return;
    for (std::string const& line : TalentLines(account))
        Send(player, line);
}

void LegacyMgr::Credit(Player* player, uint8 branch, uint32 amount)
{
    if (!amount || branch >= LEGACY_AFFINITY_SLOTS || !Tracks(player))
        return;
    uint64 before;
    uint64 after;
    {
        std::lock_guard<std::mutex> guard(_lock);
        auto found = _accounts.find(player->GetSession()->GetAccountId());
        if (found == _accounts.end())
            return;
        before = found->second.affinity[branch];
        after = before + amount;
        found->second.affinity[branch] = after;
        found->second.dirty = true;
    }
    Send(player, Acore::StringFormat("C\t{}\t{}", branch, amount));
    for (uint8 tier = 1; tier <= 2; ++tier)
        if (before < AffinityNeeded(tier) && after >= AffinityNeeded(tier))
        {
            Send(player, Acore::StringFormat("AU\t{}\t{}", branch, tier));
            ChatHandler(player->GetSession()).PSendSysMessage("|cffe6c56aYour {} Affinity opened {}.|r",
                AFFINITY_NAMES[branch], tier == 1 ? "its tier III Legacy talents" : "its Legacy capstone");
        }
    if (_themeXp)
        GrantXp(player, uint64(amount) * _themeXp, true);   // also sends the state, affinity included
    else
        SendState(player);
}

bool LegacyMgr::CreditOnce(Player* player, uint8 branch, uint32 amount, LegacyMilestone kind, uint32 ref)
{
    if (!Tracks(player))
        return false;
    uint32 const accountId = player->GetSession()->GetAccountId();
    if (CharacterDatabase.Query("SELECT 1 FROM `account_legacy_milestone` WHERE `account_id` = {} AND `kind` = {} "
        "AND `ref` = {}", accountId, uint32(kind), ref))
        return false;
    CharacterDatabase.Execute("INSERT IGNORE INTO `account_legacy_milestone` (`account_id`, `kind`, `ref`) "
        "VALUES ({}, {}, {})", accountId, uint32(kind), ref);
    Credit(player, branch, amount);
    return true;
}

void LegacyMgr::CreditAccount(uint32 accountId, uint8 branch, uint32 amount)
{
    if (!_enabled || !amount || branch >= LEGACY_AFFINITY_SLOTS)
        return;
    if (WorldSession* session = sWorldSessionMgr->FindSession(accountId))
    {
        if (session->IsBot())
            return;
        if (Player* player = session->GetPlayer(); player && player->IsInWorld())
        {
            Credit(player, branch, amount);
            return;
        }
    }
    // shortcut: an account between login query and cache insert can lose this offline credit; fine for small,
    // rare credits (auction sales). Offline credit also skips the daily cap.
    CharacterDatabase.Execute("INSERT INTO `account_legacy_affinity` (`account_id`, `branch`, `value`) VALUES ({}, {}, {}) "
        "ON DUPLICATE KEY UPDATE `value` = `value` + VALUES(`value`)", accountId, branch, amount);
    if (_themeXp)
        CharacterDatabase.Execute("INSERT INTO `account_legacy` (`account_id`, `xp`) VALUES ({}, {}) "
            "ON DUPLICATE KEY UPDATE `xp` = `xp` + VALUES(`xp`)", accountId, uint64(amount) * _themeXp);
}

void LegacyMgr::HandleClient(Player* player, std::string const& body)
{
    if (!Tracks(player))
        return;
    std::vector<std::string_view> args = Acore::Tokenize(body, '\t', true);
    if (args.empty())
        return;
    if (args[0] == "HI")
    {
        SendNodes(player);
        SendTalents(player);
        SendState(player);
    }
    else if (args[0] == "B" && args.size() == 2)
    {
        uint16 const nodeId = Acore::StringTo<uint16>(args[1]).value_or(0);
        LegacyBuyResult const result = Buy(player, nodeId);
        if (result == LegacyBuyResult::Ok)
        {
            LegacyAccount account;
            if (Snapshot(player->GetSession()->GetAccountId(), account))
                Send(player, Acore::StringFormat("B\t{}\t{}", nodeId, account.talents[nodeId]));
        }
        else
            Send(player, Acore::StringFormat("E\t{}\t{}", uint32(result), nodeId));
        SendState(player);
    }
    else if (args[0] == "P" && args.size() == 2)
    {
        uint8 const tree = Acore::StringTo<uint8>(args[1]).value_or(255);
        if (tree > uint8(LegacyTree::PvP))
            return;
        if (Respec(player, LegacyTree(tree)))
        {
            Send(player, Acore::StringFormat("P\t{}", tree));
            SendTalents(player);
        }
        else
            Send(player, Acore::StringFormat("E\t{}\t0", player->HasEnoughMoney(RespecCost(player, LegacyTree(tree)))
                ? 100 : 101));   // 100 nothing to reset, 101 not enough gold
        SendState(player);
    }
}
