/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 */

#include "AccountReputation.h"
#include "DBCEnums.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Log.h"
#include "Timer.h"

AccountReputationMgr* AccountReputationMgr::instance()
{
    static AccountReputationMgr instance;
    return &instance;
}

bool AccountReputationMgr::IsShared(FactionEntry const* faction)
{
    if (!faction || faction->reputationListID < 0 ||
        faction->reputationListID >= int32(AccountReputation::MaxFactions))
        return false;

    uint32 const flags = faction->ReputationFlags[0];
    return !(flags & (FACTION_FLAG_HIDDEN | FACTION_FLAG_INVISIBLE_FORCED)) || (flags & FACTION_FLAG_SPECIAL);
}

void AccountReputationMgr::LoadFromDB()
{
    uint32 const oldMSTime = getMSTime();
    uint32 count = 0;

    if (QueryResult result = CharacterDatabase.Query("SELECT account, faction, standing FROM account_reputation"))
    {
        do
        {
            Field* fields = result->Fetch();
            FactionEntry const* faction = sFactionStore.LookupEntry(fields[1].Get<uint16>());
            if (!IsShared(faction))
                continue;

            Get(fields[0].Get<uint32>())->Set(faction->reputationListID, fields[2].Get<int32>());
            ++count;
        } while (result->NextRow());
    }

    LOG_INFO("server.loading", ">> Loaded {} Account Reputations in {} ms", count, GetMSTimeDiffToNow(oldMSTime));
}

std::shared_ptr<AccountReputation> AccountReputationMgr::Get(uint32 accountId)
{
    std::lock_guard<std::mutex> guard(_lock);
    std::shared_ptr<AccountReputation>& account = _accounts[accountId];
    if (!account)
        account = std::make_shared<AccountReputation>();
    return account;
}
