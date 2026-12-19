/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */

#include "AreaDefines.h"
#include "CellImpl.h"
#include "Chat.h"
#include "GridNotifiers.h"
#include "GridNotifiersImpl.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Map.h"
#include "MotionMaster.h"
#include "PathGenerator.h"
#include "Player.h"
#include "TargetedMovementGenerator.h"
#include "World.h"
#include "WorldPvpRules.h"
#include "WorldSession.h"

namespace
{
constexpr float Reach = 5.0f;
constexpr float Sight = 40.0f;
constexpr float Leash = 80.0f;

// Use the officer's location, not the suspect's. A gate guard can see across a zone boundary.
// Several older city templates also spawn in towns, so never qualify an entry globally.
bool IsCityOfficer(Creature const& guard)
{
    if (!guard.GetSpawnId() || guard.IsSummon() || guard.GetCharmerOrOwnerGUID())
        return false;

    uint32 const zone = guard.GetZoneId();
    switch (zone)
    {
        case AREA_STORMWIND_CITY:
        case AREA_IRONFORGE:
        case AREA_DARNASSUS:
        case AREA_THE_EXODAR:
        case AREA_ORGRIMMAR:
        case AREA_THUNDER_BLUFF:
        case AREA_UNDERCITY:
        case AREA_SILVERMOON_CITY:
        case AREA_SHATTRATH_CITY:
        case AREA_DALARAN:
            break;
        default:
            if (!Acore::WorldPvp::IsCapital(sAreaTableStore.LookupEntry(guard.GetAreaId())))
                return false;
    }

    // Capital garrisons also include templates without CREATURE_FLAG_EXTRA_GUARD.
    // Do not move a faction leader just because their template has the guard flag.
    if (guard.IsRacialLeader() || guard.IsDungeonBoss())
        return false;
    if (guard.IsGuard())
        return true;

    uint32 const entry = guard.GetEntry();
    switch (zone)
    {
        case AREA_STORMWIND_CITY: return entry == 29712 || entry == 1756 || entry == 4995;
        case AREA_ORGRIMMAR: return entry == 31416 || entry == 32367 || entry == 31564;
        case AREA_DALARAN: return entry == 30659 || entry == 35587;
        case AREA_UNDERCITY: return entry == 13839 || entry == 31739;
        case AREA_SILVERMOON_CITY: return entry == 20672 || entry == 18147;
        case AREA_DARNASSUS: return entry == 4423 || entry == 36481;
        case AREA_SHATTRATH_CITY: return entry == 18103 || entry == 20331 || entry == 19688;
        default: return false;
    }
}

bool CanRespond(Creature& guard, Player& player)
{
    return guard.IsAlive() && guard.IsInWorld() && !guard.IsEngaged() && !guard.IsInEvadeMode() &&
        !guard.IsInCombat() && !guard.GetCharmerOrOwnerGUID() && !guard.IsSummon() &&
        !guard.IsNonMeleeSpellCast(false) &&
        !guard.HasUnitState(UNIT_STATE_LOST_CONTROL | UNIT_STATE_ROOT) &&
        guard.IsWithinDistInMap(&player, Sight) && guard.CanSeeOrDetect(&player) &&
        guard.IsWithinLOSInMap(&player) && player.GetExactDist(guard.GetHomePosition()) <= Leash;
}

FollowMovementGenerator<Creature>* FollowFor(Creature& guard, Player const& player)
{
    MotionMaster* movement = guard.GetMotionMaster();
    if (movement->GetMotionSlotType(MOTION_SLOT_ACTIVE) != FOLLOW_MOTION_TYPE)
        return nullptr;

    auto* follow = static_cast<FollowMovementGenerator<Creature>*>(movement->GetMotionSlot(MOTION_SLOT_ACTIVE));
    return follow->GetTarget() == &player ? follow : nullptr;
}

bool Following(Creature& guard, Player const& player)
{
    auto* follow = FollowFor(guard, player);
    return follow && !follow->AllowsCatchUpTeleport();
}

bool HasRoute(Creature& guard, Player const& player)
{
    PathGenerator path(&guard);
    return path.CalculatePath(player.GetPositionX(), player.GetPositionY(), player.GetPositionZ()) &&
        path.GetPathType() == PATHFIND_NORMAL;
}
}

bool Player::ReloadCityWarrant()
{
    // A successful empty ledger and a failed SELECT both yield a null result. Check the
    // aggregate before replacing the live projection, including when clearing a warrant.
    uint32 const guid = GetGUID().GetCounter();
    auto* charges = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CITY_CHARGES);
    charges->SetData(0, guid);
    charges->SetData(1, guid);
    PreparedQueryResult totals = CharacterDatabase.Query(charges);
    if (!totals)
        return false;

    Acore::Crime::Offenses fresh;
    auto* stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CITY_OFFENSES);
    stmt->SetData(0, guid);
    if (PreparedQueryResult offenses = CharacterDatabase.Query(stmt))
    {
        do
        {
            Field* row = offenses->Fetch();
            uint8 const source = row[0].Get<uint8>();
            fresh.Record(source == 1 || source == 4, row[1].Get<uint16>(), row[2].Get<uint64>());
        } while (offenses->NextRow());
    }

    auto const active = fresh.Active(GameTime::GetGameTime().count());
    if (active.murders != totals->Fetch()[0].Get<uint64>() || active.theftPoints != totals->Fetch()[1].Get<uint64>())
        return false;

    _cityOffenses = std::move(fresh);
    StopCityWatch();
    _nextCityWatchCheck = {};
    return true;
}

bool Player::RecordCityCharge(CityCharge charge)
{
    if (InCityCustody() || !Acore::WorldPvp::CanUseBountyEscrow())
        return false;

    bool const fleeing = charge == CityCharge::Evading;
    uint16 const points = fleeing ? 9 : 12;
    auto trans = CharacterDatabase.BeginTransaction();
    trans->Append("INSERT INTO character_city_offense "
        "(offender_guid,victim_guid,source,receipt,points,occurred_at,expires_at) "
        "VALUES ({},0,{},UUID_SHORT(),{},UTC_TIMESTAMP(),UTC_TIMESTAMP()+INTERVAL 1 DAY)",
        GetGUID().GetCounter(), uint32(charge), points);
    if (!CharacterDatabase.AsyncCommitTransaction(trans).m_future.get())
        return false;

    _cityOffenses.Record(false, points, GameTime::GetGameTime().count() + DAY);
    ChatHandler(GetSession()).PSendSysMessage("City charge: {}. +{} points ({} total).",
        fleeing ? "Evading pursuit" : "Breaking & Entering", points, GetCityWarrant().Points());
    return true;
}

namespace
{
void Dismiss(Creature& guard, Player const& player)
{
    if (!Following(guard, player))
        return;

    MotionMaster* movement = guard.GetMotionMaster();
    if (guard.IsAlive() && !guard.IsEngaged() && !guard.GetCharmerOrOwnerGUID() &&
        movement->GetMotionSlotType(MOTION_SLOT_CONTROLLED) == NULL_MOTION_TYPE)
        movement->MoveTargetedHome();
    else
        movement->MovementExpiredOnSlot(MOTION_SLOT_ACTIVE);
}
}

void Player::StopCityWatch()
{
    if (FindMap())
        for (ObjectGuid id : _cityOfficers)
            if (Creature* guard = GetMap()->GetCreature(id))
                Dismiss(*guard, *this);

    _cityOfficers.clear();
    _cityGuard.Clear();
    _cityLostSince = {};
    _cityWarnedAgain = false;
}

void Player::UpdateCityWatch()
{
    using Acore::Crime::Response;
    Milliseconds const now = GameTime::GetGameTimeMS();
    if (now < _nextCityWatchCheck)
        return;

    _nextCityWatchCheck = now + Milliseconds(500);
    bool const arrests = sWorld->getBoolConfig(CONFIG_ESTERIA_CITY_WATCH_ARRESTS);
    if (!sWorld->getBoolConfig(CONFIG_ESTERIA_WORLD_PVP) ||
        (!arrests && !sWorld->getBoolConfig(CONFIG_ESTERIA_CITY_WATCH_PREVIEW)) ||
        !IsInWorld() || !IsAlive() || IsGameMaster() || IsSpectator() || IsBeingTeleported() ||
        !Acore::WorldPvp::CanUseBountyEscrow() || IsInFlight() || GetVehicle() ||
        !GetMap()->IsWorldMap() || GetMap()->IsScriptedPrivateInstance())
    {
        StopCityWatch();
        return;
    }

    Response const response = GetCityWarrant().GuardResponse();
    if (response != Response::Pursue && _cityGuard)
        StopCityWatch();
    if (response == Response::None)
        return;

    // One pursuit per suspect. An officer losing sight must not end a chase that others can continue.
    bool lostContact = false;
    std::erase_if(_cityOfficers, [&](ObjectGuid id)
    {
        Creature* guard = GetMap()->GetCreature(id);
        if (!guard || !Following(*guard, *this))
            return true;
        if (CanRespond(*guard, *this))
            return false;

        if (guard->IsAlive() && !guard->IsEngaged() && !guard->IsInCombat() &&
            !guard->HasUnitState(UNIT_STATE_LOST_CONTROL | UNIT_STATE_ROOT) &&
            (!guard->IsWithinDistInMap(this, Sight) || !guard->IsWithinLOSInMap(this) ||
                !guard->CanSeeOrDetect(this) || GetExactDist(guard->GetHomePosition()) > Leash))
            lostContact = true;
        Dismiss(*guard, *this);
        return true;
    });

    float const range = response == Response::Pursue ? Sight : Reach;
    std::list<Creature*> nearby;
    auto officer = [this, range](Creature* candidate)
    {
        return IsWithinDist(candidate, range) && IsCityOfficer(*candidate);
    };
    Acore::CreatureListSearcher searcher(this, nearby, officer);
    Cell::VisitObjects(this, searcher, range);

    Creature* contact = nullptr;
    for (Creature* guard : nearby)
    {
        MotionMaster* movement = guard->GetMotionMaster();
        bool const following = Following(*guard, *this);
        if ((!following && movement->GetMotionSlotType(MOTION_SLOT_ACTIVE) != NULL_MOTION_TYPE) ||
            movement->GetMotionSlotType(MOTION_SLOT_CONTROLLED) != NULL_MOTION_TYPE || !CanRespond(*guard, *this))
            continue;

        if (guard->GetExactDist(this) <= Reach)
        {
            if ((!contact || GetDistanceOrder(guard, contact)) && HasRoute(*guard, *this))
                contact = guard;
            continue;
        }
        if (following || response != Response::Pursue || !HasRoute(*guard, *this))
            continue;

        movement->MoveFollow(this, 1.0f, 0.0f, MOTION_SLOT_ACTIVE, false, false);
        if (auto* follow = FollowFor(*guard, *this))
        {
            follow->DisableCatchUpTeleport();
            _cityOfficers.push_back(guard->GetGUID());
        }
    }

    if (contact)
    {
        if (arrests)
        {
            BeginCityCase();
            if (InCityCustody() && !_cityCase.failed)
            {
                std::erase(_cityOfficers, contact->GetGUID());
                StopCityWatch();
                if (Following(*contact, *this))
                {
                    _cityOfficers.push_back(contact->GetGUID());
                    _cityGuard = contact->GetGUID();
                }
                else
                    contact->PauseMovementForInteraction();
                contact->SetFacingToObject(this);
                contact->Whisper("You are under arrest. Pay the fine here or serve your sentence in the Stockades.",
                    LANG_UNIVERSAL, this);
                return;
            }
            // A temporary restriction, such as a trade or combat, is not evasion.
            _nextCityWatchCheck = now + Seconds(2);
        }
        else
        {
            PreviewCityPenalty();
            _nextCityWatchCheck = now + Seconds(30);
        }
        StopCityWatch();
        return;
    }

    bool const chasing = !_cityOfficers.empty();
    if (chasing)
    {
        bool const first = !_cityGuard;
        _cityGuard = _cityOfficers.front();
        _cityLostSince = {};
        if (first)
        {
            _cityPursuitStart.Relocate(*this);
            _cityPursuitEnd = now + Seconds(20);
        }
        if (Creature* lead = GetMap()->GetCreature(_cityGuard); lead && arrests)
        {
            if (first)
                lead->Yell(Acore::StringFormat("Halt, {}! Fleeing will increase your fine and jail time!", GetName()),
                    LANG_UNIVERSAL, this);
            else if (!_cityWarnedAgain && now + Seconds(12) >= _cityPursuitEnd)
            {
                lead->Yell(Acore::StringFormat("Stop running, {}! Evading arrest is another charge!", GetName()),
                    LANG_UNIVERSAL, this);
                _cityWarnedAgain = true;
            }
        }
        if (now < _cityPursuitEnd)
            return;
    }
    else
    {
        if (!_cityGuard)
            return;
        if (!_cityLostSince.count())
        {
            if (!lostContact)
            {
                StopCityWatch();
                return;
            }
            _cityLostSince = now;
        }
        if (now < _cityLostSince + Seconds(3))
            return;
    }

    // A broken path, dead officer or stationary suspect must not farm additional charges.
    bool const escaped = arrests && GetExactDist(_cityPursuitStart) >= 10.0f;
    StopCityWatch();
    _nextCityWatchCheck = now + Seconds(5);
    if (escaped && !RecordCityCharge(CityCharge::Evading))
        ChatHandler(GetSession()).SendNotification("The city could not record an evasion charge.");
}

void Player::PreviewCityPenalty()
{
    auto* stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CITY_AUTOMATIC_REWARD);
    stmt->SetData(0, GetGUID().GetCounter());
    WorldSession* session = GetSession();
    session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(stmt).WithPreparedCallback(
        [session, guid = GetGUID()](PreparedQueryResult result)
        {
            Player* player = session->GetPlayer();
            if (!result || !player || player->GetGUID() != guid || !player->IsInWorld())
                return;

            auto const warrant = player->GetCityWarrant();
            auto const penalty = warrant.Quote(result->Fetch()[0].Get<uint64>());
            if (penalty.minutes)
                ChatHandler(session).PSendSysMessage("City watch preview: {} points. Fine: {}g or {} minutes in jail.",
                    warrant.Points(), penalty.fineGold, penalty.minutes);
        }));
}
