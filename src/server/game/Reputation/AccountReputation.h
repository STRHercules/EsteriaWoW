/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 */

#ifndef __ACORE_ACCOUNT_REPUTATION_H
#define __ACORE_ACCOUNT_REPUTATION_H

#include "Define.h"
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <unordered_map>

struct FactionEntry;

// Reputation an account has earned, shared by its characters. Each value is what was earned on top of a character's
// own starting reputation, so starting reputation is never shared, banked or put into a token.
class AccountReputation
{
public:
    static constexpr std::size_t MaxFactions = 128;
    static constexpr int32 MaxEarned = 1000000000;

    int32 Get(uint32 listId) const { return _earned[listId].load(); }
    void Set(uint32 listId, int32 earned) { _earned[listId].store(earned); }

    // Returns the new balance. Characters of one account can be on different map threads.
    int32 Add(uint32 listId, int32 delta)
    {
        int32 const now = _earned[listId].fetch_add(delta) + delta;
        ++_version;
        return now;
    }

    // Takes amount only while at least amount was earned and the character keeps standing >= 0.
    bool Take(uint32 listId, int32 amount, int32 base)
    {
        int32 now = _earned[listId].load();
        do
        {
            if (amount <= 0 || Withdrawable(now, base) < amount)
                return false;
        } while (!_earned[listId].compare_exchange_weak(now, now - amount));
        ++_version;
        return true;
    }

    // What can leave the account: only earned reputation, and never below Neutral.
    static int32 Withdrawable(int32 earned, int32 base)
    {
        int32 const total = earned + base;
        int32 const most = total < earned ? total : earned;
        return most > 0 ? most : 0;
    }

    uint32 GetVersion() const { return _version.load(); }

private:
    std::array<std::atomic<int32>, MaxFactions> _earned{};
    std::atomic<uint32> _version{ 0 };
};

class AccountReputationMgr
{
public:
    static AccountReputationMgr* instance();

    void LoadFromDB();
    std::shared_ptr<AccountReputation> Get(uint32 accountId);

    // Hidden factions (profession specializations, team headers) stay with the character.
    static bool IsShared(FactionEntry const* faction);

private:
    std::mutex _lock;
    std::unordered_map<uint32, std::shared_ptr<AccountReputation>> _accounts;
};

#define sAccountReputationMgr AccountReputationMgr::instance()

#endif
