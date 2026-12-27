#include "AscendantMgr.h"

#include "Chat.h"
#include "Config.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "InstanceScript.h"
#include "ItemTemplate.h"
#include "LegacyMgr.h"
#include "Log.h"
#include "Mail.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "Random.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Tokenize.h"
#include "WorldPacket.h"
#include "WorldSession.h"

namespace Ascendant
{
namespace
{
    constexpr char const* DATA_KEY = "ascendant";
    constexpr uint32 PROTOCOL = 1;
    constexpr uint32 REQUESTS_PER_SECOND = 10;
    constexpr char const* SETTING = "mod-esteria-ascendant";    // index 0: 1 = level 500 visuals off
    constexpr uint32 VISUAL_LEVEL_UP = 7961;                    // SpellVisualKit "Level Up (No Sound)"
    constexpr uint32 BURST_GAP = 30 * IN_MILLISECONDS;
    constexpr std::size_t INSPECTED_SKILLS = 12;                // keeps the answer under 255 bytes

    uint32 Today()
    {
        return uint32(GameTime::GetGameTime().count() / DAY);
    }

    uint32 NowMs()
    {
        return uint32(GameTime::GetGameTimeMS().count());
    }

    // one line, no field separators
    std::string Clean(std::string text)
    {
        std::replace_if(text.begin(), text.end(), [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
        return text;
    }
}

Mgr* Mgr::instance()
{
    static Mgr instance;
    return &instance;
}

void Mgr::LoadConfig()
{
    _enabled = sConfigMgr->GetOption<bool>("Ascendant.Enable", true);
    _combatEffects = sConfigMgr->GetOption<bool>("Ascendant.CombatEffects.Enable", true);
    _yieldEffects = sConfigMgr->GetOption<bool>("Ascendant.YieldEffects.Enable", true);
    _rates[KIND_WEAPON] = std::max(0.0f, sConfigMgr->GetOption<float>("Ascendant.XpRate.Weapon", 1.0f));
    _rates[KIND_GATHERING] = std::max(0.0f, sConfigMgr->GetOption<float>("Ascendant.XpRate.Gather", 1.0f));
    _rates[KIND_CRAFTING] = std::max(0.0f, sConfigMgr->GetOption<float>("Ascendant.XpRate.Craft", 1.0f));
    _rates[KIND_RIDING] = std::max(0.0f, sConfigMgr->GetOption<float>("Ascendant.XpRate.Riding", 1.0f));
    _softCap = sConfigMgr->GetOption<uint32>("Ascendant.DailySoftCap", 25000);
    _overPct = std::min<uint32>(100, sConfigMgr->GetOption<uint32>("Ascendant.DailyOverRatePct", 25));
    _catchUp = std::max(1.0f, sConfigMgr->GetOption<float>("Ascendant.CatchUpRate", 2.0f));
    _mastercraft = std::clamp(sConfigMgr->GetOption<float>("Ascendant.MastercraftPct", 3.0f), 0.0f, 100.0f);
    _itemsPerDay = sConfigMgr->GetOption<uint32>("Ascendant.BonusItemsPerDay", 40);
    _respecBase = sConfigMgr->GetOption<uint32>("Ascendant.RespecBaseGold", 10);
    _respecMax = std::min<uint32>(200000, sConfigMgr->GetOption<uint32>("Ascendant.RespecMaxGold", 1000));
    _respecDecay = sConfigMgr->GetOption<uint32>("Ascendant.RespecDecayDays", 7);
    _legacyXp = sConfigMgr->GetOption<uint32>("Ascendant.LegacyXpPerLevel", 250);
    _curve.Set(std::clamp(sConfigMgr->GetOption<float>("Ascendant.Curve.Base", 100.0f), 1.0f, 1000000.0f),
        std::clamp(sConfigMgr->GetOption<float>("Ascendant.Curve.Exponent", 1.25f), 0.0f, 3.0f),
        std::clamp<uint32>(sConfigMgr->GetOption<uint32>("Ascendant.Curve.FlatAt", 100), 1, 1000));
}

void Mgr::LoadWorld()
{
    _skills.clear();
    _nodes.clear();
    _milestones.clear();
    _bonusItems.clear();
    _exempt.clear();
    _explosives.clear();
    _perfectCuts.clear();
    _masterworks.clear();

    if (QueryResult result = WorldDatabase.Query(
        "SELECT `skill_id`, `kind`, `final_cap`, `sort`, `name`, `icon`, `achievement` FROM `ascendant_skill`"))
        do
        {
            Field* fields = result->Fetch();
            Skill skill;
            skill.id = fields[0].Get<uint16>();
            uint8 const kind = fields[1].Get<uint8>();
            skill.cap = fields[2].Get<uint16>();
            skill.sort = fields[3].Get<uint16>();
            skill.name = Clean(fields[4].Get<std::string>());
            skill.icon = Clean(fields[5].Get<std::string>());
            skill.achievement = fields[6].Get<uint32>();
            if (kind >= MAX_KIND || !skill.cap)
            {
                LOG_ERROR("module.ascendant", "Ascendant: skill {} has a wrong kind or cap, skipped", skill.id);
                continue;
            }
            skill.kind = Kind(kind);
            _skills[skill.id] = std::move(skill);
        } while (result->NextRow());

    if (QueryResult result = WorldDatabase.Query(
        "SELECT `id`, `skill_id`, `slot`, `req_level`, `req_node`, `max_rank`, `cost`, `exclusive_group`, "
        "`effect_key`, `per_rank`, `base`, `param`, `name`, `description`, `icon` FROM `ascendant_node`"))
        do
        {
            Field* fields = result->Fetch();
            Node node;
            node.id = fields[0].Get<uint16>();
            node.skill = fields[1].Get<uint16>();
            node.slot = fields[2].Get<uint8>();
            node.reqLevel = fields[3].Get<uint16>();
            node.reqNode = fields[4].Get<uint16>();
            node.maxRank = fields[5].Get<uint8>();
            node.cost = fields[6].Get<uint8>();
            node.group = fields[7].Get<uint8>();
            std::string const key = fields[8].Get<std::string>();
            node.effect = EffectByName(key);
            node.perRank = fields[9].Get<float>();
            node.base = fields[10].Get<float>();
            node.param = fields[11].Get<float>();
            node.name = Clean(fields[12].Get<std::string>());
            node.description = Clean(fields[13].Get<std::string>());
            node.icon = Clean(fields[14].Get<std::string>());
            if (node.effect == MAX_EFFECT || !_skills.contains(node.skill) || !node.maxRank || !node.cost)
            {
                LOG_ERROR("module.ascendant", "Ascendant: node {} (effect '{}') is broken, skipped", node.id, key);
                continue;
            }
            _nodes[node.id] = std::move(node);
        } while (result->NextRow());

    std::erase_if(_nodes, [this](auto const& entry)
    {
        Node const& node = entry.second;
        if (!node.reqNode || (_nodes.contains(node.reqNode) && _nodes.at(node.reqNode).skill == node.skill))
            return false;
        LOG_ERROR("module.ascendant", "Ascendant: node {} needs unknown node {}, skipped", node.id, node.reqNode);
        return true;
    });

    if (QueryResult result = WorldDatabase.Query(
        "SELECT `level`, `points`, `text`, `reward`, `item` FROM `ascendant_milestone` ORDER BY `level`"))
        do
        {
            Field* fields = result->Fetch();
            Milestone m{ fields[0].Get<uint16>(), fields[1].Get<uint8>(), Clean(fields[2].Get<std::string>()),
                Clean(fields[3].Get<std::string>()), fields[4].Get<uint32>() };
            if (m.item && !sObjectMgr->GetItemTemplate(m.item))
            {
                LOG_ERROR("module.ascendant", "Ascendant: milestone {} gives unknown item {}", m.level, m.item);
                m.item = 0;
            }
            _milestones.push_back(std::move(m));
        } while (result->NextRow());

    if (QueryResult result = WorldDatabase.Query(
        "SELECT `skill_id`, `effect_key`, `item`, `rare` FROM `ascendant_bonus_item`"))
        do
        {
            Field* fields = result->Fetch();
            BonusItem bonus{ fields[0].Get<uint16>(), EffectByName(fields[1].Get<std::string>()),
                fields[2].Get<uint32>(), fields[3].Get<uint8>() != 0 };
            if (bonus.effect == MAX_EFFECT || !_skills.contains(bonus.skill) ||
                !sObjectMgr->GetItemTemplate(bonus.item))
                LOG_ERROR("module.ascendant", "Ascendant: bonus item {} of skill {} is broken, skipped", bonus.item,
                    bonus.skill);
            else
                _bonusItems.push_back(bonus);
        } while (result->NextRow());

    if (QueryResult result = WorldDatabase.Query("SELECT `creature_entry` FROM `ascendant_exempt`"))
        do
            _exempt.insert(result->Fetch()[0].Get<uint32>());
        while (result->NextRow());

    if (QueryResult result = WorldDatabase.Query(
        "SELECT `spellId`, `perfectItemType` FROM `skill_perfect_item_template`"))
        do
            _perfectCuts[result->Fetch()[0].Get<uint32>()] = result->Fetch()[1].Get<uint32>();
        while (result->NextRow());

    if (QueryResult result = WorldDatabase.Query("SELECT `property`, `stat`, `amount` FROM `ascendant_masterwork`"))
        do
        {
            Field* fields = result->Fetch();
            uint32 const property = fields[0].Get<uint32>();
            if (sItemRandomPropertiesStore.LookupEntry(property))
                _masterworks[fields[1].Get<uint32>()][fields[2].Get<uint32>()] = property;
            else
                LOG_ERROR("module.ascendant", "Ascendant: Masterwork property {} does not exist, skipped", property);
        } while (result->NextRow());

    for (auto const& [entry, proto] : *sObjectMgr->GetItemTemplateStore())
        if (proto.Class == ITEM_CLASS_TRADE_GOODS && proto.SubClass == ITEM_SUBCLASS_EXPLOSIVES)
            for (auto const& use : proto.Spells)
                if (use.SpellId > 0)
                    _explosives.insert(uint32(use.SpellId));

    if (_enabled && (_skills.empty() || _nodes.empty() || _milestones.empty()))
    {
        LOG_ERROR("module.ascendant", "Ascendant: skills, nodes or milestones are missing, the system stays off");
        _enabled = false;
    }
    LOG_INFO("server.loading", ">> Loaded {} Ascendant skills, {} nodes, {} milestones, {} bonus items", _skills.size(),
        _nodes.size(), _milestones.size(), _bonusItems.size());
}

void Mgr::Reload()
{
    LoadConfig();
    LoadWorld();
    std::lock_guard<std::mutex> guard(_lock);
    for (auto& [guid, state] : _states)
        for (auto const& [skill, progress] : state->skills)
            Rebuild(*state, skill);
}

State* Mgr::Get(Player const* player) const
{
    return _enabled && player ? Loaded(player) : nullptr;
}

State* Mgr::Loaded(Player const* player)
{
    Handle const* handle = player->CustomData.Get<Handle>(DATA_KEY);
    return handle ? handle->state.get() : nullptr;
}

Skill const* Mgr::GetSkill(uint16 skill) const
{
    auto it = _skills.find(skill);
    return it == _skills.end() ? nullptr : &it->second;
}

uint16 Mgr::SkillValue(Player const* player, uint16 skill)
{
    if (skill == SKILL_SHIELD)
        return player->HasSkill(SKILL_SHIELD) ? player->GetLevel() : 0;
    return player->GetPureSkillValue(skill);
}

uint32 Mgr::PerfectCut(uint32 recipe) const
{
    auto it = _perfectCuts.find(recipe);
    return it == _perfectCuts.end() ? 0 : it->second;
}

std::map<uint32, uint32> const* Mgr::Masterworks(uint32 stat) const
{
    auto it = _masterworks.find(stat);
    return it == _masterworks.end() ? nullptr : &it->second;
}

Progress* Mgr::Active(State* state, uint16 skill) const
{
    if (!state || !skill)
        return nullptr;
    auto it = state->skills.find(skill);
    return it != state->skills.end() && it->second.active ? &it->second : nullptr;
}

Fx const* Mgr::Find(State* state, uint16 skill, Effect effect) const
{
    Progress const* progress = Active(state, skill);
    return progress && progress->fx[effect].on ? &progress->fx[effect] : nullptr;
}

uint32 Mgr::PointsOf(State const& state, uint16 skill) const
{
    auto it = state.skills.find(skill);
    if (it == state.skills.end())
        return 0;
    uint32 const total = Points(_milestones, LevelOf(it->second));
    uint32 const spent = Spent(_nodes, state.ranks, skill);
    return total > spent ? total - spent : 0;
}

void Mgr::Rebuild(State& state, uint16 skill) const
{
    auto it = state.skills.find(skill);
    if (it != state.skills.end())
        it->second.fx = BuildFx(_nodes, state.ranks, skill);
}

void Mgr::Load(uint32 guid, uint32 account, State& state)
{
    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `skill_id`, `xp`, `respecs`, `respec_day`, `day`, `day_xp`, `claimed` FROM `character_ascendant` "
        "WHERE `guid` = {}", guid))
        do
        {
            Field* fields = result->Fetch();
            Progress& progress = state.skills[fields[0].Get<uint16>()];
            progress.xp = fields[1].Get<uint64>();
            progress.respecs = fields[2].Get<uint32>();
            progress.respecDay = fields[3].Get<uint32>();
            progress.day = fields[4].Get<uint32>();
            progress.dayXp = fields[5].Get<uint32>();
            progress.claimed = fields[6].Get<uint32>();
        } while (result->NextRow());

    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `node_id`, `node_rank` FROM `character_ascendant_node` WHERE `guid` = {}", guid))
        do
        {
            Field* fields = result->Fetch();
            state.ranks[fields[0].Get<uint16>()] = fields[1].Get<uint8>();
        } while (result->NextRow());

    LOG_DEBUG("module.ascendant", "Ascendant: loaded character {} of account {}", guid, account);
}

void Mgr::OnLogin(Player* player)
{
    if (!_enabled || !player->GetSession() || player->GetSession()->IsBot())
        return;

    uint32 const guid = player->GetGUID().GetCounter();
    uint32 const account = player->GetSession()->GetAccountId();
    std::shared_ptr<State> state;
    {
        std::lock_guard<std::mutex> guard(_lock);
        if (auto it = _states.find(guid); it != _states.end())
            state = it->second;
    }
    if (!state)
    {
        state = std::make_shared<State>();
        Load(guid, account, *state);
        std::lock_guard<std::mutex> guard(_lock);
        _states[guid] = state;
    }

    // a new Player object: nothing is applied to it yet
    state->weapons = state->pve = state->yields = false;
    state->timer = state->stoneskinUntil = 0;
    state->critMelee = state->critRanged = 0.0f;
    state->critSpell = state->hitRanged = state->block = 0;
    state->bobber.Clear();
    state->lure.Clear();
    state->picked.Clear();
    state->made.Clear();
    state->broken = {};
    state->pending.clear();
    state->accountBest.clear();
    if (QueryResult result = CharacterDatabase.Query(
        "SELECT a.`skill_id`, MAX(a.`xp`) FROM `character_ascendant` a JOIN `characters` c ON c.`guid` = a.`guid` "
        "WHERE c.`account` = {} AND a.`guid` <> {} GROUP BY a.`skill_id`", account, guid))
        do
        {
            Field* fields = result->Fetch();
            state->accountBest[fields[0].Get<uint16>()] = fields[1].Get<uint64>();
        } while (result->NextRow());

    bool refunded = false;
    for (auto& [skill, progress] : state->skills)
    {
        progress.active = false;
        refunded |= Refund(*state, skill);
        Rebuild(*state, skill);
    }
    // ranks of nodes that no longer exist
    refunded |= std::erase_if(state->ranks, [this](auto const& entry) { return !_nodes.contains(entry.first); }) > 0;
    if (refunded)
    {
        state->ranksDirty = true;
        ChatHandler(player->GetSession()).SendSysMessage(
            "Ascendant Skills changed since you last played. The Expertise Points of the changed trees were refunded.");
    }

    state->visuals = !player->GetPlayerSetting(SETTING, 0).value;
    player->CustomData.GetDefault<Handle>(DATA_KEY)->state = state;
    Tick(player, *state);
    // what a crash, GM mode or a milestone added later kept back
    for (auto const& [skill, progress] : state->skills)
        Recognize(player, *state, skill);
}

void Mgr::OnLogout(Player* player)
{
    Save(player);
}

void Mgr::OnDelete(CharacterDatabaseTransaction trans, uint32 guid)
{
    trans->Append("DELETE FROM `character_ascendant` WHERE `guid` = {}", guid);
    trans->Append("DELETE FROM `character_ascendant_node` WHERE `guid` = {}", guid);
    std::lock_guard<std::mutex> guard(_lock);
    _states.erase(guid);
}

void Mgr::Save(Player const* player)
{
    if (State* state = Loaded(player))      // also after the system was switched off
        Write(player->GetGUID().GetCounter(), *state);
}

void Mgr::Write(uint32 guid, State& state, CharacterDatabaseTransaction trans)
{
    bool dirty = state.ranksDirty;
    for (auto const& [skill, progress] : state.skills)
        dirty |= progress.dirty;
    if (!dirty)
        return;

    bool const own = !trans;
    if (own)
        trans = CharacterDatabase.BeginTransaction();
    for (auto& [skill, p] : state.skills)
        if (p.dirty)
        {
            trans->Append("REPLACE INTO `character_ascendant` (`guid`, `skill_id`, `xp`, `respecs`, `respec_day`, "
                "`day`, `day_xp`, `claimed`) VALUES ({}, {}, {}, {}, {}, {}, {}, {})", guid, skill, p.xp, p.respecs,
                p.respecDay, p.day, p.dayXp, p.claimed);
            p.dirty = false;
        }
    if (state.ranksDirty)
    {
        trans->Append("DELETE FROM `character_ascendant_node` WHERE `guid` = {}", guid);
        for (auto const& [node, rank] : state.ranks)
            trans->Append("INSERT INTO `character_ascendant_node` (`guid`, `node_id`, `node_rank`) VALUES ({}, {}, {})",
                guid, node, uint32(rank));
        state.ranksDirty = false;
    }
    if (own)
        CharacterDatabase.CommitTransaction(trans);
}

void Mgr::Recognize(Player* player, State& state, uint16 skillId)
{
    Skill const* skill = GetSkill(skillId);
    auto it = state.skills.find(skillId);
    if (!skill || it == state.skills.end())
        return;
    Progress& p = it->second;
    uint32 const level = LevelOf(p);
    if (level > p.claimed)
    {
        std::vector<uint32> const items = Rewards(_milestones, p.claimed, level,
            sObjectMgr->GetItemTemplate(ITEM_CACHE) ? uint32(ITEM_CACHE) : 0);
        p.claimed = level;
        p.dirty = true;
        if (!items.empty())
        {
            // Always by mail: the claim and the items are saved together, so a crash can neither lose nor repeat them.
            CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
            for (std::size_t i = 0; i < items.size(); i += MAX_MAIL_ITEMS)
            {
                MailDraft draft("Ascendant " + skill->name,
                    "Your mastery grows, and it does not go unnoticed. This is for you.");
                for (std::size_t j = i; j < std::min<std::size_t>(items.size(), i + MAX_MAIL_ITEMS); ++j)
                    if (Item* item = Item::CreateItem(items[j], 1, player))
                    {
                        item->SaveToDB(trans);
                        draft.AddItem(item);
                    }
                draft.SendMailTo(trans, MailReceiver(player), MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_GM));
            }
            Write(player->GetGUID().GetCounter(), state, trans);
            CharacterDatabase.CommitTransaction(trans);
            ChatHandler(player->GetSession()).PSendSysMessage("Your Ascendant level {} in {} earned you a reward. "
                "It is in your mailbox.", level, skill->name);
        }
    }

    if (level < LEVEL_ACHIEVEMENT || player->IsGameMaster())    // GM mode earns no achievements
        return;
    auto complete = [player](uint32 id)
    {
        if (AchievementEntry const* achievement = sAchievementStore.LookupEntry(id);
            achievement && !player->HasAchieved(id))
            player->CompletedAchievement(achievement);
    };
    complete(skill->achievement);
    if (level >= LEVEL_250)
        complete(ACHIEVEMENT_250);
    if (std::count_if(state.skills.begin(), state.skills.end(), [this](auto const& entry)
        { return LevelOf(entry.second) >= LEVEL_ACHIEVEMENT; }) >= 5)
        complete(ACHIEVEMENT_FIVE);
}

void Mgr::Glow(Player* player, State const& state) const
{
    for (uint8 const slot : { EQUIPMENT_SLOT_MAINHAND, EQUIPMENT_SLOT_OFFHAND, EQUIPMENT_SLOT_RANGED })
    {
        Item* item = player->GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
        auto it = state.visuals && item ? state.skills.find(uint16(item->GetSkill())) : state.skills.end();
        bool const wanted = it != state.skills.end() && it->second.active && LevelOf(it->second) >= LEVEL_VISUALS;
        // The half for temporary enchantments: a real one, and the glow of a permanent one, stay as they are.
        uint16 const field = PLAYER_VISIBLE_ITEM_1_ENCHANTMENT + slot * 2;
        uint16 const shown = player->GetUInt16Value(field, 1);
        if (wanted && !shown)
            player->SetUInt16Value(field, 1, ENCHANT_GLOW);
        else if (!wanted && shown == ENCHANT_GLOW)
            player->SetUInt16Value(field, 1, 0);
    }
}

void Mgr::Tick(Player* player, State& state)
{
    LegacyContext const context = LegacyMgr::Context(player);
    state.pve = CombatEffects() && context == LegacyContext::PvE;
    state.yields = YieldEffects() && context != LegacyContext::Off;

    std::string opened;
    state.weapons = false;
    for (auto const& [id, skill] : _skills)
    {
        bool const active = SkillValue(player, id) >= skill.cap;
        auto it = state.skills.find(id);
        if (active && it == state.skills.end())
        {
            it = state.skills.emplace(id, Progress()).first;
            it->second.dirty = true;
            opened += (opened.empty() ? "" : ", ") + skill.name;
        }
        if (it == state.skills.end())
            continue;
        state.weapons |= active && skill.kind == KIND_WEAPON;
        if (it->second.active != active)
        {
            it->second.active = active;
            SendSkill(player, state, id);
        }
        if (it->second.pendingXp)
        {
            Send(player, Acore::StringFormat("X\t{}\t{}", id, it->second.pendingXp));
            it->second.pendingXp = 0;
            SendSkill(player, state, id);
        }
    }
    Glow(player, state);
    if (!opened.empty())
        ChatHandler(player->GetSession()).PSendSysMessage(
            "You have mastered {}. Your Ascendant path is open: type /ascendant to spend your first Expertise Point.",
            opened);
}

void Mgr::Award(Player* player, State& state, uint16 skillId, float base)
{
    Progress* p = Active(&state, skillId);
    Skill const* skill = GetSkill(skillId);
    if (!p || !skill || base <= 0.0f)
        return;
    uint32 const amount = uint32(base * _rates[skill->kind] * (1.0f + p->fx[XP_PCT].amount / 100.0f) + 0.5f);
    if (!amount)
        return;

    if (uint32 const today = Today(); p->day != today)
    {
        p->day = today;
        p->dayXp = 0;
    }
    uint32 gain = SoftCap(p->dayXp, amount, _softCap, _overPct);
    p->dayXp += gain;
    // shortcut: the account's best is read at login, so two of its characters online at once see each other's gains
    // only after a relog.
    if (auto best = state.accountBest.find(skillId); best != state.accountBest.end() && p->xp < best->second)
        gain = uint32(gain * _catchUp);
    if (!gain)
        return;

    uint32 const before = LevelOf(*p);
    p->xp += gain;
    p->pendingXp += gain;
    p->dirty = true;
    LOG_DEBUG("module.ascendant", "Ascendant: {} earns {} XP in {} (base {}, today {})", player->GetName(), gain,
        skill->name, amount, p->dayXp);

    uint32 const after = LevelOf(*p);
    if (uint32 const now = NowMs(); after >= LEVEL_VISUALS && state.visuals && now - state.burstAt >= BURST_GAP)
    {
        state.burstAt = now;
        player->SendPlaySpellVisual(VISUAL_LEVEL_UP);
    }
    if (after <= before)
        return;
    std::string text;
    for (Milestone const& m : _milestones)
        if (m.level > before && m.level <= after && !m.text.empty())
            text = m.text;
    Send(player, Acore::StringFormat("L\t{}\t{}\t{}\t{}", skillId, after,
        Points(_milestones, after) - Points(_milestones, before), text));
    if (skill->kind != KIND_WEAPON && _legacyXp)    // Legacy already pays for kills
        sLegacyMgr->GrantXp(player, uint64(_legacyXp) * (after - before), true);
    if (before < LEVEL_ANNOUNCE && after >= LEVEL_ANNOUNCE)
        ChatHandler(nullptr).SendWorldText("{} has reached Ascendant level {} in {}. Few ever will.",
            player->GetName(), uint32(LEVEL_ANNOUNCE), skill->name);
    Recognize(player, state, skillId);
}

bool Mgr::GiveItem(Player* player, State& state, uint16 skill, uint32 item, uint32 count, bool rare)
{
    Progress* p = Active(&state, skill);
    ItemTemplate const* proto = sObjectMgr->GetItemTemplate(item);
    if (!p || !proto || !count || proto->MaxCount > 0)      // unique items are never handed out twice
        return false;
    if (uint32 const today = Today(); p->itemDay != today)
    {
        p->itemDay = today;
        p->items = p->rares = 0;
    }
    if (rare ? p->rares >= 1 : p->items >= _itemsPerDay)
        return false;
    if (!rare)
        count = std::min(count, _itemsPerDay - p->items);

    ItemPosCountVec dest;
    if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, item, count) == EQUIP_ERR_OK)
    {
        if (!player->AddItem(item, count))
            return false;
    }
    else
        player->SendItemRetrievalMail(item, count);
    (rare ? p->rares : p->items) += count;
    LOG_DEBUG("module.ascendant", "Ascendant: {} gets {} x{} from skill {}", player->GetName(), item, count, skill);
    return true;
}

void Mgr::GiveBonus(Player* player, State& state, uint16 skill, Effect effect)
{
    std::vector<BonusItem const*> rows;
    for (BonusItem const& bonus : _bonusItems)
        if (bonus.skill == skill && bonus.effect == effect)
            rows.push_back(&bonus);
    if (rows.empty())
        return;
    BonusItem const& pick = *rows[urand(0, rows.size() - 1)];
    GiveItem(player, state, skill, pick.item, 1, pick.rare);
}

Result Mgr::Busy(Player* player) const
{
    if (!player->IsAlive() || player->IsInCombat() || player->InBattleground() || player->InArena() || player->duel)
        return RESULT_BUSY;
    if (InstanceScript* instance = player->GetInstanceScript(); instance && instance->IsEncounterInProgress())
        return RESULT_BUSY;
    return RESULT_OK;
}

Result Mgr::Buy(Player* player, uint16 nodeId, uint8 wantedRank)
{
    State* state = Get(player);
    if (!state)
        return RESULT_OFF;
    auto node = _nodes.find(nodeId);
    if (node == _nodes.end())
        return RESULT_NO_NODE;
    uint16 const skill = node->second.skill;
    Progress const* progress = Active(state, skill);
    if (!progress)
        return RESULT_LOCKED_SKILL;
    if (Result const busy = Busy(player); busy != RESULT_OK)
        return busy;
    uint32 const level = LevelOf(*progress);
    if (Result const result = CanBuy(_nodes, state->ranks, nodeId, wantedRank, level, Points(_milestones, level));
        result != RESULT_OK)
        return result;

    state->ranks[nodeId] = wantedRank;
    state->ranksDirty = true;
    Rebuild(*state, skill);
    Save(player);
    SendRanks(player, *state, skill);
    SendSkill(player, *state, skill);
    Send(player, Acore::StringFormat("B\t{}\t{}", nodeId, uint32(wantedRank)));
    return RESULT_OK;
}

uint32 Mgr::RespecCopper(Progress const& progress) const
{
    uint32 const recent = RecentRespecs(progress.respecs, progress.respecDay, Today(), _respecDecay);
    return RespecGold(progress.respecDay != 0, recent, _respecBase, _respecMax) * GOLD;
}

void Mgr::CountRespec(Progress& progress) const
{
    // the free first reset does not make the next one dearer
    progress.respecs = progress.respecDay ?
        RecentRespecs(progress.respecs, progress.respecDay, Today(), _respecDecay) + 1 : 0;
    progress.respecDay = Today();
}

// Takes the skill's ranks away when they no longer fit the definitions or the points; true if it did.
bool Mgr::Refund(State& state, uint16 skill) const
{
    auto it = state.skills.find(skill);
    if (it == state.skills.end())
        return false;
    uint32 const level = LevelOf(it->second);
    if (TreeValid(_nodes, state.ranks, skill, level, Points(_milestones, level)))
        return false;
    std::erase_if(state.ranks, [this, skill](auto const& entry)
    {
        auto node = _nodes.find(entry.first);
        return node != _nodes.end() && node->second.skill == skill;
    });
    state.ranksDirty = true;
    return true;
}

Result Mgr::Respec(Player* player, uint16 skill, bool free)
{
    State* state = Get(player);
    if (!state)
        return RESULT_OFF;
    auto it = state->skills.find(skill);
    if (it == state->skills.end())
        return RESULT_LOCKED_SKILL;
    if (!Spent(_nodes, state->ranks, skill))
        return RESULT_NOTHING_TO_RESET;
    Progress& progress = it->second;
    if (!free)
    {
        if (Result const busy = Busy(player); busy != RESULT_OK)
            return busy;
        uint32 const price = RespecCopper(progress);
        if (!player->HasEnoughMoney(price))
            return RESULT_GOLD;
        player->ModifyMoney(-int32(price));
        CountRespec(progress);
        progress.dirty = true;
    }
    std::erase_if(state->ranks, [this, skill](auto const& entry)
    {
        auto node = _nodes.find(entry.first);
        return node != _nodes.end() && node->second.skill == skill;
    });
    state->ranksDirty = true;
    Rebuild(*state, skill);
    Save(player);
    SendRanks(player, *state, skill);
    SendSkill(player, *state, skill);
    Send(player, Acore::StringFormat("P\t{}", skill));
    return RESULT_OK;
}

void Mgr::SetXp(Player* player, uint16 skill, uint64 xp)
{
    State* state = Get(player);
    if (!state || !_skills.contains(skill))
        return;
    Progress& progress = state->skills[skill];
    progress.xp = xp;
    progress.dirty = true;
    Refund(*state, skill);
    Rebuild(*state, skill);
    Recognize(player, *state, skill);
    Save(player);
    SendRanks(player, *state, skill);
    SendSkill(player, *state, skill);
}

void Mgr::Reset(Player* player, uint16 skill)
{
    State* state = Get(player);
    if (!state || !state->skills.contains(skill))
        return;
    Progress fresh;
    fresh.active = state->skills[skill].active;
    fresh.claimed = state->skills[skill].claimed;
    state->skills[skill] = fresh;
    SetXp(player, skill, 0);        // no points are left, so this also empties the tree
}

// ------------------------------------------------------------------------------------------------------ the window

/*
 * Client protocol (wowdecomp Addons/EsteriaAscendant), addon whispers to oneself, tab-separated:
 *   client -> server "EASC"                server -> client "EASS"
 *     HI <version>     window loaded         H <version> <on> <soft cap> <over %> <catch-up> <visuals>
 *     T <skill>        its tree              S <skill> <kind> <cap> <sort> <name> <icon>
 *     B <node> <rank>  learn that rank       M <level> <points> <text> <reward>    milestones
 *     R <skill>        reset price           K <skill> <value> <active> <level> <xp> <level start> <next level>
 *     R <skill> 1      reset                   <points free> <points spent> <best level> <XP today> <reset copper>
 *     V <0|1>          level 500 visuals     V <0|1>                               the same back
 *     I <guid>         inspect a player      I <guid> <count> <skill>:<level>,...  low guid; the best skills first
 *                                            E                                     end of the answer to HI
 *                                            N <node> <skill> <slot> <level> <needs> <ranks> <cost> <group>
 *                                              <per rank> <base> <param> <icon> <name>
 *                                            D <node> <description>                on its own: under 255 bytes each
 *                                            O <skill> <node>:<rank>,...           owned ranks, ends the tree too
 *                                            X <skill> <gained>    L <skill> <level> <points> <text>
 *                                            B <node> <rank>       P <skill>       learned, reset
 *                                            RC <skill> <copper>   F <Result> <node or skill>
 */
void Mgr::Send(Player* player, std::string body)
{
    if (!player->GetSession())
        return;
    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, "EASS\t" + body);
    player->SendDirectMessage(&data);
}

void Mgr::SendSkill(Player* player, State const& state, uint16 skill) const
{
    auto it = state.skills.find(skill);
    Progress const progress = it == state.skills.end() ? Progress() : it->second;
    uint32 const level = LevelOf(progress);
    auto best = state.accountBest.find(skill);
    Send(player, Acore::StringFormat("K\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", skill,
        SkillValue(player, skill), progress.active ? 1 : 0, level, progress.xp, _curve.Total(level),
        _curve.Total(level + 1), PointsOf(state, skill), Spent(_nodes, state.ranks, skill),
        best == state.accountBest.end() ? 0 : _curve.Level(best->second),
        progress.day == Today() ? progress.dayXp : 0, RespecCopper(progress)));
}

void Mgr::SendRanks(Player* player, State const& state, uint16 skill) const
{
    std::string body = Acore::StringFormat("O\t{}\t", skill);
    for (auto const& [id, rank] : state.ranks)
        if (auto node = _nodes.find(id); node != _nodes.end() && node->second.skill == skill)
            body += Acore::StringFormat("{}:{},", id, uint32(rank));
    Send(player, body);
}

void Mgr::SendAll(Player* player, State const& state) const
{
    Send(player, Acore::StringFormat("H\t{}\t1\t{}\t{}\t{}\t{}", PROTOCOL, _softCap, _overPct, _catchUp,
        state.visuals ? 1 : 0));
    for (auto const& [id, skill] : _skills)
        Send(player, Acore::StringFormat("S\t{}\t{}\t{}\t{}\t{}\t{}", id, uint32(skill.kind), skill.cap, skill.sort,
            skill.name, skill.icon));
    for (Milestone const& m : _milestones)
        Send(player, Acore::StringFormat("M\t{}\t{}\t{}\t{}", m.level, uint32(m.points), m.text, m.reward));
    for (auto const& [id, skill] : _skills)
        SendSkill(player, state, id);
    Send(player, "E");
}

void Mgr::SendTree(Player* player, State const& state, uint16 skill) const
{
    for (auto const& [id, n] : _nodes)
        if (n.skill == skill)
        {
            Send(player, Acore::StringFormat("N\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", id, skill,
                uint32(n.slot), n.reqLevel, n.reqNode, uint32(n.maxRank), uint32(n.cost), uint32(n.group), n.perRank,
                n.base, n.param, n.icon, n.name));
            Send(player, Acore::StringFormat("D\t{}\t{}", id, n.description));
        }
    SendRanks(player, state, skill);
}

void Mgr::SendInspection(Player* player, uint32 guid) const
{
    Player* other = guid ? ObjectAccessor::GetPlayer(*player, ObjectGuid::Create<HighGuid::Player>(guid)) : nullptr;
    State const* theirs = other && player->IsWithinDistInMap(other, INSPECT_DISTANCE, false) &&
        !(player->InBattleground() && player->IsValidAttackTarget(other)) ? Get(other) : nullptr;
    std::vector<std::pair<uint32, uint16>> best;
    if (theirs)
        for (auto const& [id, progress] : theirs->skills)
            best.emplace_back(LevelOf(progress), id);
    std::sort(best.begin(), best.end(), std::greater<>());
    std::string body = Acore::StringFormat("I\t{}\t{}\t", guid, best.size());
    for (std::size_t i = 0; i < std::min(best.size(), INSPECTED_SKILLS); ++i)
        body += Acore::StringFormat("{}:{},", best[i].second, best[i].first);
    Send(player, body);
}

void Mgr::HandleClient(Player* player, std::string const& body)
{
    if (!player->GetSession() || player->GetSession()->IsBot())
        return;
    State* state = Get(player);
    if (!state)
    {
        Send(player, Acore::StringFormat("H\t{}\t0\t0\t0\t1", PROTOCOL));
        return;
    }
    uint32 const now = NowMs();
    if (now - state->requestWindow >= IN_MILLISECONDS)
    {
        state->requestWindow = now;
        state->requests = 0;
    }
    if (++state->requests > REQUESTS_PER_SECOND)
    {
        if (state->requests == REQUESTS_PER_SECOND + 1)
            Send(player, Acore::StringFormat("F\t{}\t0", uint32(RESULT_TOO_FAST)));
        return;
    }

    std::vector<std::string_view> const parts = Acore::Tokenize(body, '\t', true);
    auto number = [&parts](std::size_t index) -> uint32
    {
        return parts.size() > index ? Acore::StringTo<uint32>(parts[index]).value_or(0) : 0;
    };
    if (parts.empty())
        return;
    uint32 const id = number(1);
    if (parts[0] == "HI")
        SendAll(player, *state);
    else if (parts[0] == "I")
        SendInspection(player, id);
    else if (parts[0] == "V")
    {
        state->visuals = id != 0;
        player->UpdatePlayerSetting(SETTING, 0, id ? 0 : 1);
        Glow(player, *state);
        Send(player, Acore::StringFormat("V\t{}", state->visuals ? 1 : 0));
    }
    else if (id > std::numeric_limits<uint16>::max())
        return;
    else if (parts[0] == "T" && _skills.contains(uint16(id)))
        SendTree(player, *state, uint16(id));
    else if (parts[0] == "B")
    {
        uint32 const rank = number(2);
        Result const result = rank > std::numeric_limits<uint8>::max() ? RESULT_WRONG_RANK :
            Buy(player, uint16(id), uint8(rank));
        if (result != RESULT_OK)
            Send(player, Acore::StringFormat("F\t{}\t{}", uint32(result), id));
    }
    else if (parts[0] == "R" && _skills.contains(uint16(id)))
    {
        if (number(2) == 1)
        {
            if (Result const result = Respec(player, uint16(id), false); result != RESULT_OK)
                Send(player, Acore::StringFormat("F\t{}\t{}", uint32(result), id));
        }
        else if (auto it = state->skills.find(uint16(id)); it != state->skills.end())
            Send(player, Acore::StringFormat("RC\t{}\t{}", id, RespecCopper(it->second)));
    }
}
}
