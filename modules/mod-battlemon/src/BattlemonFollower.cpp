#include "BattlemonFollower.h"
#include "BattlemonChat.h"
#include "BattlemonTuning.h"
#include "BattlemonMgr.h"
#include "BattlemonModelCatalog.h"
#include "BattlemonOverworld.h"

#include "Chat.h"
#include "Config.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "Map.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "Log.h"
#include "ObjectMgr.h"
#include "PetDefines.h"
#include "QueryResult.h"
#include "Player.h"
#include "TemporarySummon.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr uint32 TICK_MS = 300;
constexpr uint32 SUMMON_COOLDOWN_MS = 3000;
constexpr float MAX_DISTANCE = 60.0f; // further than this the follower is lost; resummon it beside the player

void Tell(Player* player, std::string const& text)
{
    ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
}
}

BattlemonFollower* BattlemonFollower::instance()
{
    static BattlemonFollower inst;
    return &inst;
}

void BattlemonFollower::LoadConfig()
{
    _enabled = BattlemonTuning::Option<bool>("Battlemon.Follower.Enable", true);
    _distance = std::clamp(BattlemonTuning::Option<float>("Battlemon.Follower.Distance", 2.0f), 0.5f, 10.0f);
    _scale = std::clamp(BattlemonTuning::Option<float>("Battlemon.Follower.Scale", 1.0f), 0.1f, 2.0f);
    // 0: no cap, a follower stands its true height however tall that is.
    _maxScale = std::clamp(BattlemonTuning::Option<float>("Battlemon.Follower.MaxScale", 0.0f), 0.0f, 10.0f);
    float const degrees = std::clamp(BattlemonTuning::Option<float>("Battlemon.Follower.Angle", 135.0f), 0.0f, 360.0f);
    _angle = degrees * static_cast<float>(M_PI) / 180.0f;
    _debug = BattlemonTuning::Option<bool>("Battlemon.Follower.Debug", false);
    ++_generation; // followers already out are replaced on the next tick, so a reload shows at once
}

float BattlemonFollower::FollowDistance(Player* player, float followerScale) const
{
    // Body radii are about 0.4 yards at scale 1 for a player and for these models; keep a yard of clear air between.
    return std::max(_distance, 0.4f * player->GetObjectScale() + 0.4f * followerScale + 1.0f);
}

uint32 BattlemonFollower::Chosen(Player* player)
{
    std::lock_guard<std::mutex> guard(_lock);
    auto it = _states.find(player->GetGUID());
    return it == _states.end() ? 0 : it->second.ownedId;
}

bool BattlemonFollower::Choose(Player* player, uint32 ownedId)
{
    if (!_enabled)
    {
        Tell(player, "Following Pokemon are disabled on this server.");
        return false;
    }
    uint32 const guid = player->GetGUID().GetCounter();
    if (ownedId)
    {
        // Ownership comes from the database row, never from what the player typed.
        BattlemonOwned const row = sBattlemonMgr->LoadOwnedById(ownedId);
        if (!row.id || row.guid != guid || !BattlemonOverworldIds::FormEntry(row.formId)
            || !sObjectMgr->GetCreatureTemplate(BattlemonOverworldIds::FormEntry(row.formId)))
        {
            Tell(player, "That Pokemon cannot follow you.");
            return false;
        }
    }

    ObjectGuid actor;
    {
        std::lock_guard<std::mutex> lock(_lock);
        if (ownedId)
        {
            State& st = _states[player->GetGUID()];
            actor = st.actor;
            st.ownedId = ownedId;
            st.actor = ObjectGuid::Empty; // despawned below; Tick brings the new one
            st.summonCooldownMs = 0;
        }
        else if (auto it = _states.find(player->GetGUID()); it != _states.end())
        {
            actor = it->second.actor;
            _states.erase(it);
        }
    }
    DespawnActor(player, actor);

    if (ownedId)
        CharacterDatabase.Execute("REPLACE INTO battlemon_follower (guid, owned_id) VALUES ({}, {})", guid, ownedId);
    else
        CharacterDatabase.Execute("DELETE FROM battlemon_follower WHERE guid = {}", guid);
    sBattlemonMgr->NotifyFollower(player, ownedId);
    return true;
}

void BattlemonFollower::OnLogin(Player* player)
{
    if (!_enabled)
        return;
    QueryResult result = CharacterDatabase.Query(
        "SELECT owned_id FROM battlemon_follower WHERE guid = {}", player->GetGUID().GetCounter());
    if (!result)
        return;
    std::lock_guard<std::mutex> lock(_lock);
    _states[player->GetGUID()].ownedId = result->Fetch()[0].Get<uint32>();
}

void BattlemonFollower::OnLogout(Player* player)
{
    ObjectGuid actor;
    {
        std::lock_guard<std::mutex> lock(_lock);
        auto it = _states.find(player->GetGUID());
        if (it == _states.end())
            return;
        actor = it->second.actor;
        _states.erase(it);
    }
    DespawnActor(player, actor);
}

void BattlemonFollower::Despawn(Player* player)
{
    ObjectGuid actor;
    {
        std::lock_guard<std::mutex> lock(_lock);
        auto it = _states.find(player->GetGUID());
        if (it == _states.end())
            return;
        actor = it->second.actor;
        it->second.actor = ObjectGuid::Empty;
    }
    DespawnActor(player, actor);
}

void BattlemonFollower::DespawnActor(Player* player, ObjectGuid actor)
{
    if (actor.IsEmpty())
        return;
    if (Creature* creature = ObjectAccessor::GetCreature(*player, actor))
        creature->DespawnOrUnsummon();
}

bool BattlemonFollower::ShouldShow(Player* player) const
{
    return player->IsInWorld() && player->IsAlive() && !player->IsMounted() && !player->IsInFlight()
        && !player->GetVehicle() && !player->InBattleground()
        && !sBattlemonMgr->HasActiveEncounter(player) && !sBattlemonMgr->IsExternallyReserved(player->GetGUID())
        && !sBattlemonMgr->IsExternallyPlaybackBusy(player->GetGUID());
}

// Where the follower should stand: `dist` yards from the trainer at the configured angle, at the trainer's height.
// Not WorldObject::GetNearPosition: with no terrain height data (some custom maps) that returns the trainer's own
// spot, which put the follower inside the character.
static Position IdealSpot(Player* player, float dist, float relAngle)
{
    float const a = player->GetOrientation() + relAngle;
    return Position(player->GetPositionX() + dist * std::cos(a), player->GetPositionY() + dist * std::sin(a),
                    player->GetPositionZ(), player->GetOrientation());
}

// Writes the name and title into a pool template and rebuilds the query answer clients cache. Only ever called on a
// slot no creature uses yet (startup, or a fresh claim), so no other thread is reading it.
bool BattlemonFollower::NameTemplate(uint32 entry, std::string const& name, std::string const& title)
{
    CreatureTemplate* tmpl = const_cast<CreatureTemplate*>(sObjectMgr->GetCreatureTemplate(entry));
    if (!tmpl)
        return false;
    tmpl->Name = name;
    tmpl->SubName = title;
    tmpl->InitializeQueryData();
    return true;
}

void BattlemonFollower::LoadTitles()
{
    std::lock_guard<std::mutex> lock(_titleLock);
    _titles.clear();
    _nextTitle = TitlePoolBase;
    uint32 named = 0;
    if (QueryResult result = WorldDatabase.Query(
            "SELECT entry, owned_id, form_id, name, title FROM battlemon_follower_title ORDER BY entry"))
    {
        do
        {
            Field* f = result->Fetch();
            uint32 const entry = f[0].Get<uint32>();
            if (!IsTitleEntry(entry))
                continue;
            _titles[(uint64(f[1].Get<uint32>()) << 32) | f[2].Get<uint32>()] = { entry, f[4].Get<std::string>() };
            _nextTitle = std::max(_nextTitle, entry + 1);
            if (NameTemplate(entry, f[3].Get<std::string>(), f[4].Get<std::string>()))
                ++named;
        } while (result->NextRow());
    }
    LOG_INFO("module", "Battlemon: {} follower titles, {} free", named, TitlePoolBase + TitlePoolSize - _nextTitle);
}

uint32 BattlemonFollower::TitledEntry(Player* player, uint32 ownedId, uint32 formId)
{
    uint64 const key = (uint64(ownedId) << 32) | formId;
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(formId);
    std::lock_guard<std::mutex> lock(_titleLock);
    std::string const title = player->GetName() + "'s Follower";
    if (auto it = _titles.find(key); it != _titles.end() && it->second.second == title)
        return it->second.first;
    if (!form || _nextTitle >= TitlePoolBase + TitlePoolSize)
    {
        LOG_WARN("module", "Battlemon: follower title pool is full; Pokemon {} follows untitled", ownedId);
        return 0;
    }
    uint32 const entry = _nextTitle;
    if (!NameTemplate(entry, form->name, title))
        return 0;
    ++_nextTitle;
    _titles[key] = { entry, title };
    std::string name = form->name;
    std::string escapedTitle = title;
    WorldDatabase.EscapeString(name);
    WorldDatabase.EscapeString(escapedTitle);
    // REPLACE drops the previous owner's row for this Pokemon (unique owned_id + form_id).
    WorldDatabase.Execute("REPLACE INTO battlemon_follower_title (entry, owned_id, form_id, owner_guid, name, title) "
                          "VALUES ({}, {}, {}, {}, '{}', '{}')", entry, ownedId, formId, player->GetGUID().GetCounter(),
                          name, escapedTitle);
    return entry;
}

ObjectGuid BattlemonFollower::Summon(Player* player, uint32 ownedId)
{
    BattlemonOwned const row = sBattlemonMgr->LoadOwnedById(ownedId);
    if (!row.id || row.guid != player->GetGUID().GetCounter())
        return ObjectGuid::Empty;
    // Its Mega form when the owner chose that look (FOLLOWMEGA), else its own.
    uint32 const look = sBattlemonMgr->FollowerForm(row);
    // "<Zach's Follower>" under the name when a titled template is free, the plain overworld one otherwise.
    uint32 entry = TitledEntry(player, row.id, look);
    if (!entry)
        entry = BattlemonOverworldIds::FormEntry(look);
    if (!sObjectMgr->GetCreatureTemplate(entry))
        return ObjectGuid::Empty;

    // A wild sprite is sized to stand in the field; a companion is a fraction of that, so a Dragonite does not tower
    // over its trainer. Its hover is scaled the same way and capped, so a flyer does not float at head height.
    float baseScale = 1.0f;
    float baseHover = 0.0f;
    BattlemonOverworld::instance()->ComputeNudge(look, baseScale, baseHover, BattlemonStats::HeightMul(row.ind));
    float const scale = _maxScale > 0.0f ? std::clamp(baseScale * _scale, 0.3f, _maxScale)
                                         : std::max(baseScale * _scale, 0.1f);
    float const hover = std::min(baseHover * (scale / baseScale), _maxHover);
    float const distance = FollowDistance(player, scale);

    // The client gets the creature the moment it is summoned, with the template's model; ApplyLook's morph comes a
    // beat later. A pool template carries whatever model it was made with, so give it this Pokemon's model first.
    // Each titled template belongs to one (Pokemon, form), so only this follower reads it.
    if (BattlemonFollower::IsTitleEntry(entry))
        if (uint32 const display = BattlemonOverworld::DisplayId(look, BattlemonModels::PreferredShiny(look, row.shiny)))
        {
            CreatureTemplate* tmpl = const_cast<CreatureTemplate*>(sObjectMgr->GetCreatureTemplate(entry));
            if (tmpl->Models.size() != 1 || tmpl->Models[0].CreatureDisplayID != display)
                tmpl->Models = { CreatureModel(display, 1.0f, 1.0f) };
        }

    TempSummon* summon = player->SummonCreature(entry, IdealSpot(player, distance, _angle), TEMPSUMMON_MANUAL_DESPAWN);
    if (!summon)
        return ObjectGuid::Empty;
    // Owned creatures are skipped by the overworld's click-to-battle, so it never starts a wild fight.
    summon->SetOwnerGUID(player->GetGUID());
    summon->SetReactState(REACT_PASSIVE);
    BattlemonOverworld::instance()->ApplyLook(summon, look, row.shiny, scale, hover);
    summon->SetFacingToObject(player);
    summon->GetMotionMaster()->Clear(false);
    return summon->GetGUID();
}

void BattlemonFollower::Tick(Player* player, uint32 diff)
{
    // shortcut: one mutex-guarded map hit per player update; move the state onto the Player (DataMap) if
    // profiling ever shows contention between map threads.
    uint32 ownedId = 0;
    bool stale = false;
    ObjectGuid actor;
    {
        std::lock_guard<std::mutex> lock(_lock);
        if (_states.empty())
            return;
        auto it = _states.find(player->GetGUID());
        if (it == _states.end())
            return;
        State& st = it->second;
        st.summonCooldownMs = st.summonCooldownMs > diff ? st.summonCooldownMs - diff : 0;
        st.timerMs += diff;
        if (st.timerMs < TICK_MS)
            return;
        st.timerMs = 0;
        ownedId = st.ownedId;
        actor = st.actor;
        stale = st.generation != _generation;
    }

    Creature* creature = actor.IsEmpty() ? nullptr : ObjectAccessor::GetCreature(*player, actor);
    if (!_enabled || !ShouldShow(player))
    {
        if (creature)
            Despawn(player);
        return;
    }
    // Wrong map, dead, left behind, or in another phase (summoned while a battle scene still held the player in its
    // phase, then stranded there, invisible, when the scene gave the player its phase back): drop it and let the
    // next summon put it beside the player.
    if (creature && (!creature->IsAlive() || creature->GetMap() != player->GetMap()
        || creature->GetExactDist(player) > MAX_DISTANCE || creature->GetPhaseMask() != player->GetPhaseMask()))
    {
        Despawn(player);
        return;
    }
    if (creature && stale)
    {
        Despawn(player); // made under an older configuration; the next pass summons it again
        return;
    }
    if (creature)
    {
        // A follower that is standing still on top of its trainer (the follow path failed, or the player turned
        // while it was idle) is put back at its place instead of overlapping the character.
        float const wanted = FollowDistance(player, creature->GetObjectScale());
        if (_debug)
            LOG_INFO("module.battlemon", "follower: dist2d {:.2f} wanted {:.2f} moving {} scale {:.2f} reach {:.2f} "
                     "playerScale {:.2f} playerReach {:.2f} dz {:.2f}", creature->GetExactDist2d(player), wanted,
                     creature->isMoving(), creature->GetObjectScale(), creature->GetCombatReach(),
                     player->GetObjectScale(), player->GetCombatReach(), creature->GetPositionZ() - player->GetPositionZ());
        // The core's follow generator aims at WorldObject::MovePositionToFirstCollision, which returns the trainer's
        // own spot where the map has no terrain height data, so it walked the follower into the character. Steer it
        // straight to its place instead: a short walk whenever it is out of place, a hop only when far behind.
        Position const place = IdealSpot(player, wanted, _angle);
        float const off = creature->GetExactDist2d(place.GetPositionX(), place.GetPositionY());
        if (off > 15.0f)
        {
            creature->NearTeleportTo(place.GetPositionX(), place.GetPositionY(), place.GetPositionZ(),
                                     player->GetOrientation());
        }
        else if (off > 1.0f)
        {
            float const speed = player->GetSpeed(MOVE_RUN) * (off > 6.0f ? 1.6f : 1.1f);
            creature->GetMotionMaster()->MovePoint(1, place.GetPositionX(), place.GetPositionY(), place.GetPositionZ(),
                                                   FORCED_MOVEMENT_NONE, speed, 0.0f, false, true);
        }
        else if (!creature->isMoving())
        {
            creature->SetFacingTo(player->GetOrientation());
        }
        return;
    }

    {
        std::lock_guard<std::mutex> lock(_lock);
        auto it = _states.find(player->GetGUID());
        if (it == _states.end() || it->second.summonCooldownMs)
            return;
        it->second.summonCooldownMs = SUMMON_COOLDOWN_MS;
    }
    ObjectGuid const made = Summon(player, ownedId);
    if (made.IsEmpty() && sBattlemonMgr->LoadOwnedById(ownedId).guid != player->GetGUID().GetCounter())
    {
        // Traded away, sealed in a ball or deleted: forget it instead of retrying forever.
        Choose(player, 0);
        return;
    }
    std::lock_guard<std::mutex> lock(_lock);
    if (auto it = _states.find(player->GetGUID()); it != _states.end())
    {
        it->second.actor = made;
        it->second.generation = _generation;
    }
}
