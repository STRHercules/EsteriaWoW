#include "MountBondMgr.h"

#include "AscendantMgr.h"
#include "Chat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "LegacyMgr.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "Random.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Tokenize.h"
#include "Util.h"
#include "WorldPacket.h"
#include "WorldSession.h"

/*
 * Every owned mount bonds with its account by being ridden, Riding is an Ascendant skill, and the riding rank decides
 * how fast flying mounts fly. The plan is .agents/plans/mount-bonding.
 *
 * Client protocol (wowdecomp Addons/EsteriaCosmetics/MountBonds.lua), addon whispers to oneself, tab-separated:
 *   client -> server "EMBC"                    server -> client "EMBS"
 *     HI                       page opened       H <version> <on> <highest level> <level for a name>
 *     G <mount>                one bond          T <tree> <name>
 *     B <mount> <node> <rank>  learn that rank   N <node> <tree> <slot> <level> <needs> <ranks> <cost> <group>
 *     R <mount>                reset               <per rank> <base> <param> <icon> <name>
 *     N <mount> <name>         rename            D <node> <description>
 *                                                R <riding level> <rank name> <flight %>
 *                                                  <next level> <next name> <next %>
 *                                                K <mount> <tree> <level> <xp> <level start> <next level> <points free>
 *                                                  <points spent> <places> <reset copper> <name>
 *                                                O <mount> <node>:<rank>,...
 *                                                E                                     end of the answer to HI
 *                                                F <Ascendant::Result or Refusal>
 */
using namespace Ascendant;

namespace MountBonds
{
namespace
{
    constexpr char const* DATA_KEY = "esteria-mounts";
    constexpr uint32 PROTOCOL = 1;
    constexpr uint32 REQUESTS_PER_SECOND = 10;
    constexpr uint16 TREE_GROUND = 1;
    constexpr uint16 TREE_FLYING = 2;
    constexpr uint16 TREE_AQUATIC = 3;
    constexpr uint32 SPELL_SLOW_FALL = 130;
    constexpr uint32 SPELL_SWIFT_WHITE_STEED = 23228;   // Battlemon rides are this mount with a display of their own
    constexpr uint32 POKEMON_DISPLAYS = 400000;
    constexpr uint32 VISUAL_FLOURISH = 7961;            // SpellVisualKit "Level Up (No Sound)"
    constexpr float FLOAT_YARDS = 8.0f;                 // dismounting lower than this needs no slow fall
    constexpr uint32 GATHER_WINDOW = 8 * IN_MILLISECONDS;   // from the dismount to the end of the gathering cast
    constexpr uint32 LOOT_DELAY = 300;                  // the loot window opens in the meantime
    constexpr uint32 LOOT_PATIENCE = 30 * IN_MILLISECONDS;
    constexpr uint32 UNKNOWN_RANK = std::numeric_limits<uint32>::max();
    constexpr std::array<Effect, 11> EFFECTS = { XP_PCT, RIDE_START, RIDE_CAST, RIDE_SEAT, RIDE_FALL, RIDE_SWIM,
        RIDE_REMOUNT, RIDE_WATER, RIDE_BREATH, RIDE_FLOAT, RIDE_FLOURISH };

    // Next to Ascendant::Result
    enum Refusal : uint32
    {
        REFUSE_MOUNT = 20, REFUSE_NAME = 21, REFUSE_NAME_LEVEL = 22
    };

    uint32 NowMs()
    {
        return uint32(GameTime::GetGameTimeMS().count());
    }

    bool Before(uint32 now, uint32 until)
    {
        return int32(until - now) > 0;
    }

    // Spell of the mount the player sits on, 0 on foot and on a Pokemon
    uint32 MountAura(Player const* player)
    {
        if (!player->IsMounted())
            return 0;
        Unit::AuraEffectList const& auras = player->GetAuraEffectsByType(SPELL_AURA_MOUNTED);
        if (auras.empty())
            return 0;
        uint32 const spell = auras.front()->GetId();
        bool const pokemon = spell == SPELL_SWIFT_WHITE_STEED &&
            player->GetUInt32Value(UNIT_FIELD_MOUNTDISPLAYID) >= POKEMON_DISPLAYS;
        return pokemon ? 0 : spell;
    }

    uint32 RidingLevel(Player const* player)
    {
        Progress const* riding = sAscendantMgr->Active(sAscendantMgr->Get(player), SKILL_RIDING);
        return riding ? sAscendantMgr->LevelOf(*riding) : 0;
    }

    // The rank of Working Saddle that covers this spell, 0 when it gathers nothing
    uint32 GatherRank(SpellInfo const* spell)
    {
        for (SpellEffectInfo const& effect : spell->GetEffects())
        {
            if (effect.Effect == SPELL_EFFECT_OPEN_LOCK && effect.MiscValue == LOCKTYPE_HERBALISM)
                return 1;
            if (effect.Effect == SPELL_EFFECT_OPEN_LOCK && effect.MiscValue == LOCKTYPE_MINING)
                return 2;
            if (effect.Effect == SPELL_EFFECT_SKINNING)
                return 3;
        }
        return 0;
    }

    Progress Respecs(Bond const& bond)
    {
        Progress progress;
        progress.respecs = bond.respecs;
        progress.respecDay = bond.respecDay;
        return progress;
    }

    std::string Clean(std::string text)
    {
        std::replace_if(text.begin(), text.end(), [](char c) { return c == '\t' || c == '\n' || c == '\r'; }, ' ');
        return text;
    }

    std::string Label(uint32 mount, Bond const& bond)
    {
        if (!bond.name.empty())
            return bond.name;
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(mount);
        return spell && spell->SpellName[LOCALE_enUS] ? spell->SpellName[LOCALE_enUS] : "your mount";
    }
}

Mgr* Mgr::instance()
{
    static Mgr instance;
    return &instance;
}

void Mgr::LoadConfig()
{
    _enabled = sConfigMgr->GetOption<bool>("MountBonds.Enable", true);
    _rate = std::max(0.0f, sConfigMgr->GetOption<float>("MountBonds.XpRate", 1.0f));
    _curve.Set(100.0f, 1.25f, MAX_BOND_LEVEL);
}

void Mgr::LoadWorld()
{
    if (QueryResult result = WorldDatabase.Query("SELECT `id`, `name` FROM `mount_bond_tree`"))
        do
            _trees[result->Fetch()[0].Get<uint16>()] = Clean(result->Fetch()[1].Get<std::string>());
        while (result->NextRow());

    if (QueryResult result = WorldDatabase.Query(
        "SELECT `id`, `tree_id`, `slot`, `req_level`, `req_node`, `max_rank`, `cost`, `exclusive_group`, "
        "`effect_key`, `per_rank`, `base`, `param`, `name`, `description`, `icon` FROM `mount_bond_node`"))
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
            if (std::find(EFFECTS.begin(), EFFECTS.end(), node.effect) == EFFECTS.end() ||
                !_trees.contains(node.skill) || !node.maxRank || !node.cost)
            {
                LOG_ERROR("module.mounts", "Mount bonds: node {} (effect '{}') is broken, skipped", node.id, key);
                continue;
            }
            _nodes[node.id] = std::move(node);
        } while (result->NextRow());

    // Mounts by their aura; a spell of the Mounts skill line without one casts the right mount for the rider's skill
    for (uint32 id = 1; id < sSpellMgr->GetSpellInfoStoreSize(); ++id)
    {
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(id);
        if (!spell)
            continue;
        bool mounted = false;
        bool flying = false;
        for (SpellEffectInfo const& effect : spell->GetEffects())
        {
            mounted |= effect.ApplyAuraName == SPELL_AURA_MOUNTED && effect.MiscValue;
            flying |= effect.ApplyAuraName == SPELL_AURA_MOD_INCREASE_MOUNTED_FLIGHT_SPEED;
        }
        if (!mounted)
        {
            SkillLineAbilityMapBounds const bounds = sSpellMgr->GetSkillLineAbilityMapBounds(id);
            if (std::none_of(bounds.first, bounds.second,
                [](auto const& entry) { return entry.second->SkillLine == SKILL_MOUNTS; }))
                continue;
            flying = true;
        }
        _mounts[id] = flying ? TREE_FLYING : TREE_GROUND;
    }

    if (QueryResult result = WorldDatabase.Query("SELECT `spell`, `tree_id` FROM `mount_bond_mount`"))
        do
        {
            uint32 const spell = result->Fetch()[0].Get<uint32>();
            uint16 const tree = result->Fetch()[1].Get<uint16>();
            if (_mounts.contains(spell) && _trees.contains(tree))
                _mounts[spell] = tree;
            else
                LOG_ERROR("module.mounts", "Mount bonds: mount {} or its tree {} does not exist, skipped", spell, tree);
        } while (result->NextRow());

    if (_enabled && _nodes.empty())
    {
        LOG_ERROR("module.mounts", "Mount bonds: no trees, the system stays off");
        _enabled = false;
    }
    LOG_INFO("server.loading", ">> Loaded {} mount bond trees with {} nodes for {} mounts", _trees.size(),
        _nodes.size(), _mounts.size());
}

Rider* Mgr::Get(Player const* player) const
{
    return _enabled && player ? player->CustomData.Get<Rider>(DATA_KEY) : nullptr;
}

uint16 Mgr::TreeOf(uint32 mount) const
{
    auto it = _mounts.find(mount);
    return it == _mounts.end() ? 0 : it->second;
}

uint32 Mgr::Identify(Player const* player, Rider const& rider, uint32 aura) const
{
    if (_mounts.contains(aura) && player->HasSpell(aura))
        return aura;
    // the scaling mounts: only while the learned spell is one that carries no mount itself
    SpellInfo const* learned = rider.lastCast ? sSpellMgr->GetSpellInfo(rider.lastCast) : nullptr;
    return learned && !learned->HasAura(SPELL_AURA_MOUNTED) && player->HasSpell(rider.lastCast) ? rider.lastCast : 0;
}

uint32 Mgr::LevelOf(Bond const& bond) const
{
    return std::min(_curve.Level(bond.xp), MAX_BOND_LEVEL);
}

uint32 Mgr::FreePoints(uint32 mount, Bond const& bond) const
{
    uint32 const total = BondPoints(LevelOf(bond));
    uint32 const spent = Spent(_nodes, bond.ranks, TreeOf(mount));
    return total > spent ? total - spent : 0;
}

uint32 Mgr::RespecCopper(Bond const& bond) const
{
    return sAscendantMgr->RespecCopper(Respecs(bond));
}

void Mgr::Rebuild(uint32 mount, Bond& bond) const
{
    bond.fx = BuildFx(_nodes, bond.ranks, TreeOf(mount));
}

void Mgr::Load(uint32 accountId, Account& account) const
{
    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `spell`, `xp`, `name`, `respecs`, `respec_day` FROM `account_mount_bond` WHERE `account` = {}",
        accountId))
        do
        {
            Field* fields = result->Fetch();
            Bond& bond = account.bonds[fields[0].Get<uint32>()];
            bond.xp = fields[1].Get<uint32>();
            bond.name = fields[2].Get<std::string>();
            bond.respecs = fields[3].Get<uint32>();
            bond.respecDay = fields[4].Get<uint32>();
        } while (result->NextRow());

    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `spell`, `node_id`, `node_rank` FROM `account_mount_bond_node` WHERE `account` = {}", accountId))
        do
        {
            Field* fields = result->Fetch();
            account.bonds[fields[0].Get<uint32>()].ranks[fields[1].Get<uint16>()] = fields[2].Get<uint8>();
        } while (result->NextRow());

    if (QueryResult result = CharacterDatabase.Query(
        "SELECT `spell`, `zone` FROM `account_mount_bond_place` WHERE `account` = {}", accountId))
        do
            account.bonds[result->Fetch()[0].Get<uint32>()].places.insert(result->Fetch()[1].Get<uint32>());
        while (result->NextRow());

    for (auto& [mount, bond] : account.bonds)
    {
        uint16 const tree = TreeOf(mount);
        uint32 const level = LevelOf(bond);
        // points of a tree that changed since come back
        bool const moved = std::any_of(bond.ranks.begin(), bond.ranks.end(), [this, tree](auto const& entry)
        {
            auto node = _nodes.find(entry.first);
            return node == _nodes.end() || node->second.skill != tree;
        });
        if (moved || !TreeValid(_nodes, bond.ranks, tree, level, BondPoints(level)))
        {
            bond.ranks.clear();
            bond.ranksDirty = true;
        }
        Rebuild(mount, bond);
    }
}

void Mgr::OnLogin(Player* player)
{
    if (!_enabled || !player->GetSession() || player->GetSession()->IsBot())
        return;
    uint32 const accountId = player->GetSession()->GetAccountId();
    std::shared_ptr<Account> account;
    {
        std::lock_guard<std::mutex> guard(_lock);
        if (auto it = _accounts.find(accountId); it != _accounts.end())
            account = it->second;
    }
    if (!account)
    {
        account = std::make_shared<Account>();
        Load(accountId, *account);
        std::lock_guard<std::mutex> guard(_lock);
        _accounts[accountId] = account;
    }
    Rider* rider = player->CustomData.GetDefault<Rider>(DATA_KEY);
    rider->account = account;
    rider->rank = UNKNOWN_RANK;
}

void Mgr::Save(Player* player)
{
    Rider const* rider = player->CustomData.Get<Rider>(DATA_KEY);   // also after the system was switched off
    if (!rider || !rider->account)
        return;
    uint32 const account = player->GetSession()->GetAccountId();
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    for (auto& [mount, bond] : rider->account->bonds)
    {
        if (bond.dirty)
        {
            std::string name = bond.name;
            CharacterDatabase.EscapeString(name);
            trans->Append("REPLACE INTO `account_mount_bond` (`account`, `spell`, `xp`, `name`, `respecs`, "
                "`respec_day`) VALUES ({}, {}, {}, '{}', {}, {})", account, mount, bond.xp, name, bond.respecs,
                bond.respecDay);
            bond.dirty = false;
        }
        if (bond.ranksDirty)
        {
            trans->Append("DELETE FROM `account_mount_bond_node` WHERE `account` = {} AND `spell` = {}", account,
                mount);
            for (auto const& [node, rank] : bond.ranks)
                trans->Append("INSERT INTO `account_mount_bond_node` (`account`, `spell`, `node_id`, `node_rank`) "
                    "VALUES ({}, {}, {}, {})", account, mount, node, uint32(rank));
            bond.ranksDirty = false;
        }
        for (uint32 const zone : bond.newPlaces)
            trans->Append("REPLACE INTO `account_mount_bond_place` (`account`, `spell`, `zone`) VALUES ({}, {}, {})",
                account, mount, zone);
        bond.newPlaces.clear();
    }
    if (trans->GetSize())
        CharacterDatabase.CommitTransaction(trans);
}

// ------------------------------------------------------------------------------------------------------ in the saddle

void Mgr::Update(Player* player, uint32 diff)
{
    Rider* rider = Get(player);
    if (!rider)
        return;

    if (uint32 const aura = MountAura(player); aura != rider->aura)
    {
        if (rider->aura)
            Dismount(player, *rider);
        if (aura)
            MountUp(player, *rider, aura);
    }
    uint32 const now = NowMs();
    if (rider->startUntil && !Before(now, rider->startUntil))
    {
        rider->startUntil = 0;
        player->UpdateSpeed(MOVE_RUN, true);
    }
    if (rider->remountAt && !Before(now, rider->remountAt))
        Remount(player, *rider);

    if (rider->timer > diff)
    {
        rider->timer -= diff;
        return;
    }
    rider->timer = IN_MILLISECONDS;
    if (!rider->aura)
        return;
    Refresh(player, *rider);
    Ride(player, *rider);
}

void Mgr::MountUp(Player* player, Rider& rider, uint32 aura)
{
    rider.aura = aura;
    rider.mount = Identify(player, rider, aura);
    rider.remountAt = 0;
    Refresh(player, rider);
    if (Fx const& start = rider.fx[RIDE_START]; start.on)
    {
        rider.startUntil = NowMs() + uint32(start.param * IN_MILLISECONDS);
        player->UpdateSpeed(MOVE_RUN, true);
    }
    if (rider.fx[RIDE_FLOURISH].on)
        player->SendPlaySpellVisual(VISUAL_FLOURISH);
}

void Mgr::Dismount(Player* player, Rider& rider)
{
    float const seconds = rider.fx[RIDE_FLOAT].amount;
    rider.leftMount = rider.mount;
    rider.leftAt = NowMs();
    rider.leftFx = rider.fx[RIDE_REMOUNT].amount;
    rider.aura = rider.mount = 0;
    rider.fx.clear();
    rider.travel.Pause();
    if (rider.startUntil)
    {
        rider.startUntil = 0;
        player->UpdateSpeed(MOVE_RUN, true);
    }
    for (uint32 const spell : { SPELL_SADDLE, SPELL_WATER_STRIDER, SPELL_DEEP_BREATH })
        player->RemoveAurasDueToSpell(spell);
    rider.fall = rider.swim = 0;
    rider.water = rider.breath = false;

    if (seconds > 0.0f && player->IsAlive() && !player->IsMounted() && !player->IsInFlight() && !player->IsInWater() &&
        !player->HasAuraType(SPELL_AURA_FEATHER_FALL) &&
        player->GetPositionZ() - player->GetFloorZ() > FLOAT_YARDS)
        if (Aura* aura = player->AddAura(SPELL_SLOW_FALL, player))
        {
            aura->SetMaxDuration(int32(seconds * IN_MILLISECONDS));
            aura->SetDuration(aura->GetMaxDuration());
        }
}

// The client leaves the saddle to gather, so the rider is put back into it once the loot is taken.
void Mgr::Remount(Player* player, Rider& rider)
{
    uint32 const now = NowMs();
    if (player->IsMounted() || !player->IsAlive() || player->IsInCombat() ||
        !Before(now, rider.leftAt + GATHER_WINDOW + LOOT_PATIENCE))
    {
        rider.remountAt = 0;
        return;
    }
    if (player->GetLootGUID() || player->isMoving() || player->IsNonMeleeSpellCast(false))
    {
        rider.remountAt = now + LOOT_DELAY;
        return;
    }
    rider.remountAt = 0;
    rider.lastCast = rider.leftMount;
    player->CastSpell(player, rider.leftMount, true);
}

void Mgr::OnCast(Player* player, Spell const* spell)
{
    Rider* rider = Get(player);
    if (!rider)
        return;
    SpellInfo const* info = spell->GetSpellInfo();
    if (_mounts.contains(info->Id))
    {
        if (player->HasSpell(info->Id))
            rider->lastCast = info->Id;
        return;
    }
    if (!rider->leftMount || rider->leftFx <= 0.0f || player->IsMounted())
        return;
    uint32 const now = NowMs();
    if (uint32 const rank = GatherRank(info); rank && rider->leftFx >= float(rank) &&
        Before(now, rider->leftAt + GATHER_WINDOW))
        rider->remountAt = now + LOOT_DELAY;
}

void Mgr::Refresh(Player* player, Rider& rider)
{
    rider.fx.clear();
    if (LegacyMgr::Context(player) != LegacyContext::Off)
    {
        State* state = sAscendantMgr->Get(player);
        auto const bond = rider.account->bonds.find(rider.mount);
        bool const dives = TreeOf(rider.mount) == TREE_AQUATIC;
        for (Effect const effect : EFFECTS)
        {
            Fx sum;
            if (Fx const* riding = sAscendantMgr->Find(state, SKILL_RIDING, effect);
                riding && !(dives && effect == RIDE_WATER))
                sum = *riding;
            if (rider.mount && bond != rider.account->bonds.end())
                if (Fx const& own = bond->second.fx[effect]; own.on)
                {
                    sum.amount += own.amount;
                    sum.param = std::max(sum.param, own.param);
                    sum.on = true;
                }
            if (sum.on)
                rider.fx[effect] = sum;
        }
    }
    auto amount = [&rider](Effect effect)
    {
        auto it = rider.fx.find(effect);
        return it == rider.fx.end() ? 0 : int32(std::lround(it->second.amount));
    };

    if (int32 const fall = amount(RIDE_FALL), swim = amount(RIDE_SWIM); fall != rider.fall || swim != rider.swim)
    {
        rider.fall = fall;
        rider.swim = swim;
        player->RemoveAurasDueToSpell(SPELL_SADDLE);
        if (fall || swim)
            player->CastCustomSpell(player, SPELL_SADDLE, &fall, &swim, nullptr, true);
    }
    auto passive = [&](uint32 spell, bool wanted, bool& have)
    {
        if (wanted == have)
            return;
        have = wanted;
        if (wanted)
            player->CastSpell(player, spell, true);
        else
            player->RemoveAurasDueToSpell(spell);
    };
    passive(SPELL_WATER_STRIDER, amount(RIDE_WATER) > 0, rider.water);
    passive(SPELL_DEEP_BREATH, amount(RIDE_BREATH) > 0, rider.breath);

    // The rank raises the mount's own flight speed: everything that reads the aura, skyriding too, agrees with it.
    uint32 const rank = RankOf(RidingLevel(player));
    RidingRank const& speed = RIDING_RANKS[rank];
    if (Aura* aura = rank ? player->GetAura(rider.aura) : nullptr)
        for (uint8 i = 0; i < MAX_SPELL_EFFECTS; ++i)
            if (AuraEffect* effect = aura->GetEffect(i);
                effect && effect->GetAuraType() == SPELL_AURA_MOD_INCREASE_MOUNTED_FLIGHT_SPEED &&
                effect->GetAmount() < int32(speed.flight))
                effect->ChangeAmount(int32(speed.flight));
    if (rank == rider.rank)
        return;
    bool const earned = rider.rank != UNKNOWN_RANK && rank > rider.rank;
    rider.rank = rank;
    if (rider.listening)
        SendRiding(player);
    if (earned)
        ChatHandler(player->GetSession()).PSendSysMessage(
            "You are now a rider of {} rank: your flying mounts fly at {}%.", speed.name, speed.flight);
}

void Mgr::Ride(Player* player, Rider& rider)
{
    if (!rider.mount || !player->IsAlive() || player->isAFK() || player->IsInFlight() || player->GetVehicle() ||
        player->GetTransport())
    {
        rider.travel.Pause();
        return;
    }
    if (!rider.travel.Step(player->GetMapId(), player->GetPositionX(), player->GetPositionY(), player->GetPositionZ()))
        return;

    Bond& bond = rider.account->bonds[rider.mount];
    if (uint32 const zone = player->GetZoneId(); zone && bond.places.insert(zone).second)
    {
        bond.newPlaces.insert(zone);
        GiveXp(player, rider, rider.mount, uint32(std::lround(XP_PER_PLACE * _rate)));
    }
    if (!rider.travel.TakeTrip())
        return;
    if (State* state = sAscendantMgr->Get(player))
        sAscendantMgr->Award(player, *state, SKILL_RIDING, float(XP_PER_TRIP));
    float const bonus = rider.fx.contains(XP_PCT) ? rider.fx[XP_PCT].amount : 0.0f;
    GiveXp(player, rider, rider.mount, uint32(std::lround(XP_PER_TRIP * _rate * (1.0f + bonus / 100.0f))));
}

void Mgr::GiveXp(Player* player, Rider& rider, uint32 mount, uint32 amount)
{
    Bond& bond = rider.account->bonds[mount];
    uint32 const before = LevelOf(bond);
    uint32 const xp = uint32(std::min<uint64>(uint64(bond.xp) + amount, _curve.Total(MAX_BOND_LEVEL)));
    if (xp == bond.xp)
        return;
    bond.xp = xp;
    bond.dirty = true;
    if (rider.listening)
        SendBond(player, mount, bond, false);
    uint32 const after = LevelOf(bond);
    if (after == before)
        return;
    std::string text = Acore::StringFormat("Your bond with {} is now level {}.", Label(mount, bond), after);
    if (BondPoints(after) > BondPoints(before))
        text += " You have a bond point to spend: Collections > Mounts > Bond.";
    if (before < NAME_LEVEL && after >= NAME_LEVEL)
        text += " You can give it a name there.";
    ChatHandler(player->GetSession()).SendSysMessage(text);
}

float Mgr::CastReduction(Player const* player, SpellInfo const* spell) const
{
    if (!_mounts.contains(spell->Id))
        return 0.0f;
    Rider const* rider = Get(player);
    if (!rider || LegacyMgr::Context(player) == LegacyContext::Off)
        return 0.0f;
    Fx const* riding = sAscendantMgr->Find(sAscendantMgr->Get(player), SKILL_RIDING, RIDE_CAST);
    float pct = riding ? riding->amount : 0.0f;
    if (auto bond = rider->account->bonds.find(spell->Id); bond != rider->account->bonds.end())
        pct += bond->second.fx[RIDE_CAST].amount;
    return std::min(pct, MAX_CAST_PCT) / 100.0f;
}

bool Mgr::ShrugsOffDaze(Player const* player) const
{
    Rider const* rider = Get(player);
    if (!rider)
        return false;
    auto it = rider->fx.find(RIDE_SEAT);
    return it != rider->fx.end() && roll_chance_f(it->second.amount);
}

float Mgr::StartBonus(Player const* player) const
{
    Rider const* rider = Get(player);
    if (!rider || !rider->startUntil)
        return 0.0f;
    auto it = rider->fx.find(RIDE_START);
    return it == rider->fx.end() ? 0.0f : it->second.amount;
}

// ----------------------------------------------------------------------------------------------------------- the page

Result Mgr::Buy(Player* player, Rider& rider, uint32 mount, uint16 nodeId, uint32 rank)
{
    auto it = rider.account->bonds.find(mount);
    auto node = _nodes.find(nodeId);
    if (it == rider.account->bonds.end() || node == _nodes.end() || node->second.skill != TreeOf(mount))
        return RESULT_NO_NODE;
    if (rank > std::numeric_limits<uint8>::max())
        return RESULT_WRONG_RANK;
    if (Result const busy = sAscendantMgr->Busy(player); busy != RESULT_OK)
        return busy;
    Bond& bond = it->second;
    uint32 const level = LevelOf(bond);
    if (Result const result = CanBuy(_nodes, bond.ranks, nodeId, uint8(rank), level, BondPoints(level));
        result != RESULT_OK)
        return result;
    bond.ranks[nodeId] = uint8(rank);
    bond.ranksDirty = true;
    Rebuild(mount, bond);
    return RESULT_OK;
}

Result Mgr::Respec(Player* player, Rider& rider, uint32 mount)
{
    auto it = rider.account->bonds.find(mount);
    if (it == rider.account->bonds.end() || it->second.ranks.empty())
        return RESULT_NOTHING_TO_RESET;
    if (Result const busy = sAscendantMgr->Busy(player); busy != RESULT_OK)
        return busy;
    Bond& bond = it->second;
    uint32 const price = RespecCopper(bond);
    if (!player->HasEnoughMoney(price))
        return RESULT_GOLD;
    player->ModifyMoney(-int32(price));
    Progress counted = Respecs(bond);
    sAscendantMgr->CountRespec(counted);
    bond.respecs = counted.respecs;
    bond.respecDay = counted.respecDay;
    bond.ranks.clear();
    bond.dirty = bond.ranksDirty = true;
    Rebuild(mount, bond);
    return RESULT_OK;
}

void Mgr::Send(Player* player, std::string const& body)
{
    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, "EMBS\t" + body);
    player->SendDirectMessage(&data);
}

void Mgr::SendRiding(Player* player) const
{
    uint32 const level = RidingLevel(player);
    uint32 const rank = RankOf(level);
    RidingRank const& now = RIDING_RANKS[rank];
    RidingRank const next = rank + 1 < RIDING_RANKS.size() ? RIDING_RANKS[rank + 1] : RidingRank();
    Send(player, Acore::StringFormat("R\t{}\t{}\t{}\t{}\t{}\t{}", level, now.name, now.flight, next.level, next.name,
        next.flight));
}

void Mgr::SendBond(Player* player, uint32 mount, Bond const& bond, bool ranks) const
{
    uint32 const level = LevelOf(bond);
    Send(player, Acore::StringFormat("K\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", mount, TreeOf(mount), level,
        bond.xp, _curve.Total(level), _curve.Total(std::min(level + 1, MAX_BOND_LEVEL)), FreePoints(mount, bond),
        Spent(_nodes, bond.ranks, TreeOf(mount)), bond.places.size(), RespecCopper(bond), bond.name));
    if (!ranks)
        return;
    std::string body = Acore::StringFormat("O\t{}\t", mount);
    for (auto const& [node, rank] : bond.ranks)
        body += Acore::StringFormat("{}:{},", node, uint32(rank));
    Send(player, body);
}

void Mgr::SendAll(Player* player, Rider& rider) const
{
    rider.listening = true;
    Send(player, Acore::StringFormat("H\t{}\t1\t{}\t{}", PROTOCOL, MAX_BOND_LEVEL, NAME_LEVEL));
    for (auto const& [id, name] : _trees)
        Send(player, Acore::StringFormat("T\t{}\t{}", id, name));
    for (auto const& [id, n] : _nodes)
    {
        Send(player, Acore::StringFormat("N\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", id, n.skill,
            uint32(n.slot), n.reqLevel, n.reqNode, uint32(n.maxRank), uint32(n.cost), uint32(n.group), n.perRank,
            n.base, n.param, n.icon, n.name));
        Send(player, Acore::StringFormat("D\t{}\t{}", id, n.description));
    }
    SendRiding(player);
    for (auto const& [mount, bond] : rider.account->bonds)
        SendBond(player, mount, bond, true);
    Send(player, "E");
}

void Mgr::HandleClient(Player* player, std::string const& body)
{
    if (!player->GetSession() || player->GetSession()->IsBot())
        return;
    Rider* rider = Get(player);
    if (!rider || !rider->account)
    {
        Send(player, Acore::StringFormat("H\t{}\t0\t0\t0", PROTOCOL));
        return;
    }
    uint32 const now = NowMs();
    if (now - rider->requestWindow >= IN_MILLISECONDS)
    {
        rider->requestWindow = now;
        rider->requests = 0;
    }
    if (++rider->requests > REQUESTS_PER_SECOND)
    {
        if (rider->requests == REQUESTS_PER_SECOND + 1)
            Send(player, Acore::StringFormat("F\t{}", uint32(RESULT_TOO_FAST)));
        return;
    }

    std::vector<std::string_view> const parts = Acore::Tokenize(body, '\t', true);
    auto number = [&parts](std::size_t index) -> uint32
    {
        return parts.size() > index ? Acore::StringTo<uint32>(parts[index]).value_or(0) : 0;
    };
    if (parts.empty())
        return;
    if (parts[0] == "HI")
    {
        SendAll(player, *rider);
        return;
    }

    uint32 const mount = number(1);
    uint32 result = RESULT_OK;
    if (!TreeOf(mount) || !player->HasSpell(mount))
        result = REFUSE_MOUNT;
    else if (parts[0] == "B")
        result = number(2) > std::numeric_limits<uint16>::max() ? uint32(RESULT_NO_NODE) :
            uint32(Buy(player, *rider, mount, uint16(number(2)), number(3)));
    else if (parts[0] == "R")
        result = Respec(player, *rider, mount);
    else if (parts[0] == "N")
    {
        auto it = rider->account->bonds.find(mount);
        std::string name(parts.size() > 2 ? parts[2] : std::string_view());
        if (it == rider->account->bonds.end() || LevelOf(it->second) < NAME_LEVEL)
            result = REFUSE_NAME_LEVEL;
        else if (!ValidName(name) || (!name.empty() && !utf8length(name)))    // broken UTF-8 has no length
            result = REFUSE_NAME;
        else
        {
            it->second.name = name;
            it->second.dirty = true;
        }
    }
    else if (parts[0] != "G")
        return;

    if (result != RESULT_OK)
    {
        Send(player, Acore::StringFormat("F\t{}", result));
        return;
    }
    if (parts[0] != "G")
    {
        Save(player);
        if (rider->aura)
            Refresh(player, *rider);
    }
    auto it = rider->account->bonds.find(mount);
    SendBond(player, mount, it == rider->account->bonds.end() ? Bond() : it->second, true);
}
}
