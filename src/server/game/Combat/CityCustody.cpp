/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */

#include "Chat.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Map.h"
#include "Player.h"
#include "PlayerSettings.h"
#include "WorldPvpBountyTargets.h"
#include "WorldPvpRules.h"
#include "WorldSession.h"

namespace
{
constexpr uint32 BedsPerBlock = 20;

WorldLocation ReleasePoint()
{
    return WorldLocation(MAP_EASTERN_KINGDOMS, -8833.38f, 628.628f, 94.0066f, 1.06535f);
}

// Where the Stockades' own exit leads.
WorldLocation EscapePoint()
{
    return WorldLocation(MAP_EASTERN_KINGDOMS, -8764.83f, 846.075f, 87.4842f, 3.77934f);
}

uint64 CityTime()
{
    return GameTime::GetGameTime().count();
}
}

bool Player::ReadCityCase(PreparedQueryResult result)
{
    // The outer join returns one row even for a free character. Missing data is a database failure.
    if (!result)
        return false;

    Field* row = result->Fetch();
    _cityCase = {};
    _cityCase.id = row[0].Get<uint64>();
    if (!InCityCustody())
        return true;

    uint32 const bed = row[1].Get<uint32>();
    uint64 const databaseNow = row[10].Get<uint64>();
    uint64 const localNow = CityTime();
    auto const localDeadline = [databaseNow, localNow](uint64 stamp)
    {
        return localNow + (stamp > databaseNow ? stamp - databaseNow : 0);
    };
    _cityCase.deadline = localDeadline(row[2].Get<uint64>());
    _cityCase.release = localDeadline(row[3].Get<uint64>());
    _cityCase.fine = row[4].Get<uint32>();
    _cityCase.duration = row[5].Get<uint32>();
    _cityCase.state = static_cast<CityCase::State>(row[6].Get<uint8>());
    _cityCase.murders = row[7].Get<uint32>();
    _cityCase.theft = row[8].Get<uint32>();
    _cityCase.reward = row[9].Get<uint64>();
    if (_cityCase.state < CityCase::Paid && _cityCase.release > localNow)
    {
        if (!bed)
            return false;

        // Reserve capacity during the offer without admitting the player to a prison map.
        if (_cityCase.state == CityCase::Serving || _cityCase.deadline <= localNow)
            _cityCase.block = 1 + (bed - 1) / BedsPerBlock;
    }

    return true;
}

bool Player::RefreshCityCase()
{
    auto* stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CITY_CASE);
    stmt->SetData(0, GetGUID().GetCounter());
    return ReadCityCase(CharacterDatabase.Query(stmt)) && InCityCustody();
}

void Player::FailCityCase()
{
    _cityCase.failed = true;
    GetSession()->KickPlayer("City custody transfer or persistence failed. Reconnect to recover.", true);
}

WorldLocation Player::CityDestination()
{
    if (!CityPrisonBlock())
    {
        ClearScriptedPrivateInstance();
        return _cityCase.escaped ? EscapePoint() : ReleasePoint();
    }

    PrepareScriptedPrivateInstance(MAP_STORMWIND_STOCKADE, ReleasePoint(),
        ObjectGuid::Create<HighGuid::Instance>(CityPrisonBlock()));
    return WorldLocation(MAP_STORMWIND_STOCKADE, 54.23f, 0.28f, -18.34f, 6.26f);
}

bool Player::TransferCityCase()
{
    WorldLocation const destination = CityDestination();
    _cityCase.transfer = true;
    return TeleportTo(destination);
}

void Player::BeginCityCase()
{
    if (InCityCustody() || IsInCombat() || IsBeingTeleported() || GetTransport() || GetTradeData() ||
        InBattlegroundQueue() || IsUsingLfg() || duel || GetDigitalInventory().Failed() ||
        GetScriptedPrivateMapId() != MAPID_INVALID || GetSession()->PlayerLogout())
        return;

    uint32 const guid = GetGUID().GetCounter();
    auto* charges = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CITY_CHARGES);
    charges->SetData(0, guid);
    charges->SetData(1, guid);
    PreparedQueryResult result = CharacterDatabase.Query(charges);
    if (!result)
        return;

    Field* row = result->Fetch();
    Acore::Crime::Warrant const warrant{ row[0].Get<uint64>(), row[1].Get<uint64>() };
    if (warrant.GuardResponse() == Acore::Crime::Response::None)
        return;

    uint64 const reward = row[3].Get<uint64>();
    auto const quote = warrant.Quote(reward);
    auto trans = CharacterDatabase.BeginTransaction();
    // A single character DB worker serializes first-fit reservations. Unique indexes also reject collisions.
    trans->Append(CharacterDatabase.GetPreparedStatement(CHAR_FREE_CITY_BEDS));
    auto* insert = CharacterDatabase.GetPreparedStatement(CHAR_INS_CITY_CASE);
    insert->SetData(0, guid);
    insert->SetData(1, uint32(quote.minutes * MINUTE));
    insert->SetData(2, uint32(quote.minutes * MINUTE));
    insert->SetData(3, uint32(quote.fineGold * GOLD));
    insert->SetData(4, uint32(warrant.murders));
    insert->SetData(5, uint32(warrant.theftPoints));
    insert->SetData(6, reward);
    insert->SetData(7, row[2].Get<uint64>());
    trans->Append(insert);
    SavePositionInDB(GetWorldLocation(), GetZoneId(), GetGUID(), trans);
    if (!CharacterDatabase.AsyncCommitTransaction(trans).m_future.get() || !RefreshCityCase())
    {
        FailCityCase();
        return;
    }

    auto* stmt = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CITY_OFFENSES);
    stmt->SetData(0, guid);
    if (PreparedQueryResult offenses = CharacterDatabase.Query(stmt))
    {
        uint32 evasion = 0, burglary = 0, escapes = 0;
        do
        {
            uint8 const source = offenses->Fetch()[0].Get<uint8>();
            evasion += source == uint8(CityCharge::Evading);
            burglary += source == uint8(CityCharge::BreakingAndEntering);
            escapes += source == uint8(CityCharge::PrisonEscape);
        } while (offenses->NextRow());
        if (evasion || burglary || escapes)
            ChatHandler(GetSession()).PSendSysMessage(
                "Charges include Evading Pursuit x{}, Breaking & Entering x{} and Prison Escape x{}.",
                evasion, burglary, escapes);
    }
    InterruptNonMeleeSpells(true);
    SetControlled(true, UNIT_STATE_ROOT);
    SendCityCase();
}

void Player::SendCityCase()
{
    if (!InCityCustody() || _cityCase.failed || !IsInWorld() || IsBeingTeleported())
        return;

    uint64 const now = CityTime();
    bool const choosing = _cityCase.state == CityCase::Choice && _cityCase.deadline > now;
    uint64 const until = choosing ? _cityCase.deadline : _cityCase.release;
    uint64 const left = until > now ? until - now : 0;
    WorldPacket packet;
    ChatHandler::BuildChatPacket(packet, CHAT_MSG_WHISPER, LANG_ADDON, this, this,
        Acore::StringFormat("EsteriaCrime\tJ\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", _cityCase.id,
            choosing ? 1 : 0, left, _cityCase.fine, _cityCase.duration, _cityCase.murders,
            _cityCase.theft, _cityCase.reward));
    SendDirectMessage(&packet);
    if (!_cityCase.notified && choosing)
        ChatHandler(GetSession()).PSendSysMessage(
            "Arrested. Pay {}g with .citypay {} or serve {} minutes with .cityserve {}. "
            "Service starts automatically in {} seconds.",
            _cityCase.fine / GOLD, _cityCase.id, _cityCase.duration / MINUTE, _cityCase.id, left);
    else if (!_cityCase.notified && left)
        ChatHandler(GetSession()).PSendSysMessage("Stockades sentence: {} seconds remaining. "
            "With a lockpick in your inventory you could try the exit.", left);

    _cityCase.notified = true;
}

void Player::ChooseCityPenalty(uint64 id, bool pay)
{
    if (!id || id != _cityCase.id || _cityCase.state != CityCase::Choice || _cityCase.failed ||
        !IsInWorld() || IsBeingTeleported() || GetMap()->CityPrisonBlock() != CityPrisonBlock())
        return;

    uint32 const guid = GetGUID().GetCounter();
    auto trans = CharacterDatabase.BeginTransaction();
    if (pay)
    {
        if (CityTime() >= _cityCase.deadline || GetTradeData() || GetDigitalInventory().Failed() ||
            !Acore::WorldPvp::CanUseBountyEscrow() || !HasEnoughMoney(_cityCase.fine))
        {
            ChatHandler(GetSession()).SendNotification("Unable to pay this fine.");
            return;
        }

        SaveInventoryAndGoldToDB(trans);
        auto* debit = CharacterDatabase.GetPreparedStatement(CHAR_PAY_CITY_CASE);
        debit->SetData(0, guid);
        debit->SetData(1, id);
        debit->SetData(2, GetMoney());
        trans->Append(debit);
    }
    else
    {
        auto* serve = CharacterDatabase.GetPreparedStatement(CHAR_SERVE_CITY_CASE);
        serve->SetData(0, guid);
        serve->SetData(1, id);
        trans->Append(serve);
    }

    if (!CharacterDatabase.AsyncCommitTransaction(trans).m_future.get())
    {
        GetDigitalInventory().DisconnectOnPersistenceFailure("City case transaction could not be verified.");
        _cityCase.failed = true;
        return;
    }

    if (pay)
    {
        auto* verify = CharacterDatabase.GetPreparedStatement(CHAR_SEL_CITY_PAYMENT);
        verify->SetData(0, guid);
        verify->SetData(1, id);
        PreparedQueryResult receipt = CharacterDatabase.Query(verify);
        if (!receipt)
        {
            GetDigitalInventory().DisconnectOnPersistenceFailure("Unable to verify city fine receipt.");
            _cityCase.failed = true;
            return;
        }

        if (receipt->Fetch()[0].Get<uint8>() != CityCase::Paid)
            return;

        SetMoney(receipt->Fetch()[1].Get<uint32>());
        _cityCase.state = CityCase::Paid;
    }
    else if (!RefreshCityCase() || _cityCase.id != id || _cityCase.state != CityCase::Serving)
    {
        FailCityCase();
        return;
    }

    StopCityWatch();
    SetControlled(false, UNIT_STATE_ROOT);
}

bool Player::CanEscapeCity() const
{
    return _cityCase.state == CityCase::Serving && _cityCase.block && !_cityCase.failed && IsAlive() && IsInWorld() &&
        !IsBeingTeleported() && GetMap()->CityPrisonBlock() == _cityCase.block;
}

bool Player::EscapeCityCase()
{
    if (!CanEscapeCity())
        return false;

    uint32 const guid = GetGUID().GetCounter();
    auto trans = CharacterDatabase.BeginTransaction();
    auto* charge = CharacterDatabase.GetPreparedStatement(CHAR_INS_CITY_CHARGE);
    charge->SetData(0, guid);
    charge->SetData(1, uint8(CityCharge::PrisonEscape));
    charge->SetData(2, Acore::Crime::EscapePoints);
    trans->Append(charge);

    // Ends this case without settling its charges or its bounty, so the next arrest counts them again.
    auto* release = CharacterDatabase.GetPreparedStatement(CHAR_RELEASE_CITY_CASE);
    release->SetData(0, uint8(0));
    release->SetData(1, guid);
    release->SetData(2, _cityCase.id);
    trans->Append(release);
    if (!CharacterDatabase.AsyncCommitTransaction(trans).m_future.get())
    {
        FailCityCase();
        return false;
    }

    if (!ReloadCityWarrant())
        _cityOffenses.Record(false, Acore::Crime::EscapePoints, CityTime() + DAY);

    _cityCase.state = CityCase::Releasing;
    _cityCase.block = 0;
    _cityCase.escaped = true;
    if (!TransferCityCase())
    {
        FailCityCase();
        return false;
    }
    return true;
}

void Player::UpdateCityCase()
{
    using namespace Acore::WorldPvp;
    if (_cityCase.failed)
        return;

    if (_cityCase.state == CityCase::Choice && CityTime() < _cityCase.release)
    {
        if (CityTime() >= _cityCase.deadline)
            ChooseCityPenalty(_cityCase.id, false);
        else
        {
            SetControlled(true, UNIT_STATE_ROOT);
            if (!_cityCase.notified)
                SendCityCase();
        }
        return;
    }

    if (_cityCase.state == CityCase::Serving && _cityCase.block && CityTime() < _cityCase.release)
    {
        if (!GetMap()->CityPrisonBlock())
        {
            if (!TransferCityCase())
                FailCityCase();
        }
        else if (GetMap()->CityPrisonBlock() != _cityCase.block)
            FailCityCase();
        else if (!_cityCase.notified)
            SendCityCase();

        return;
    }

    // Check the same clock that allocated the bed before releasing anyone. A fast world clock
    // must not let a prisoner out early or make another player share an occupied slot.
    if (_cityCase.block && _cityCase.state < CityCase::Paid)
    {
        uint64 const id = _cityCase.id;
        if (!RefreshCityCase() || _cityCase.id != id)
        {
            FailCityCase();
            return;
        }

        if (_cityCase.block)
            return;
    }

    if (_cityCase.state == CityCase::Choice)
    {
        StopCityWatch();
        SetControlled(false, UNIT_STATE_ROOT);
    }

    uint32 const guid = GetGUID().GetCounter();
    if (_cityCase.state != CityCase::Releasing)
    {
        auto trans = CharacterDatabase.BeginTransaction();
        auto* settle = CharacterDatabase.GetPreparedStatement(CHAR_SETTLE_CITY_OFFENSES);
        settle->SetData(0, _cityCase.id);
        settle->SetData(1, guid);
        trans->Append(settle);
        auto* retire = CharacterDatabase.GetPreparedStatement(CHAR_RETIRE_CITY_REWARD);
        retire->SetData(0, guid);
        trans->Append(retire);
        auto* reset = CharacterDatabase.GetPreparedStatement(CHAR_RESET_WORLD_PVP_MURDERS_ON_DEATH);
        reset->SetData(0, guid);
        trans->Append(reset);

        auto const* settings = FindPlayerSettings(CrimeSettingsSource);
        if (settings && settings->size() > WantedUntil)
        {
            PlayerSettingVector cleared = *settings;
            cleared[Notoriety].value = 0;
            cleared[WantedUntil].value = 0;
            trans->Append(PlayerSettingsStore::PrepareReplaceStatement(guid, CrimeSettingsSource, cleared));
        }

        auto* release = CharacterDatabase.GetPreparedStatement(CHAR_RELEASE_CITY_CASE);
        release->SetData(0, uint8(_cityCase.state == CityCase::Paid));
        release->SetData(1, guid);
        release->SetData(2, _cityCase.id);
        trans->Append(release);
        if (!CharacterDatabase.AsyncCommitTransaction(trans).m_future.get())
        {
            FailCityCase();
            return;
        }

        UpdatePlayerSetting(CrimeSettingsSource, Notoriety, 0);
        UpdatePlayerSetting(CrimeSettingsSource, WantedUntil, 0);
        _cityOffenses = {};
        InvalidateBountyTarget(guid);
        _cityCase.state = CityCase::Releasing;
        _cityCase.block = 0;
        if (GetMap()->CityPrisonBlock())
        {
            if (!TransferCityCase())
                FailCityCase();

            return;
        }
    }

    if (!GetMap()->IsWorldMap() || GetMap()->IsScriptedPrivateInstance())
    {
        FailCityCase();
        return;
    }

    auto trans = CharacterDatabase.BeginTransaction();
    SavePositionInDB(GetWorldLocation(), GetZoneId(), GetGUID(), trans);
    auto* close = CharacterDatabase.GetPreparedStatement(CHAR_CLOSE_CITY_CASE);
    close->SetData(0, guid);
    close->SetData(1, _cityCase.id);
    trans->Append(close);
    if (!CharacterDatabase.AsyncCommitTransaction(trans).m_future.get())
    {
        FailCityCase();
        return;
    }

    bool const escaped = _cityCase.escaped;
    _cityCase = {};
    WorldPacket packet;
    ChatHandler::BuildChatPacket(packet, CHAT_MSG_WHISPER, LANG_ADDON, this, this, "EsteriaCrime\tJ\t0\t0\t0");
    SendDirectMessage(&packet);
    if (escaped)
        _nextCityWatchCheck = GameTime::GetGameTimeMS() + Seconds(10); // a head start on the guards outside
    ChatHandler(GetSession()).SendNotification(escaped ? "You broke out! The city watch still wants you." :
        "Your case is settled. You are free to go.");
}
