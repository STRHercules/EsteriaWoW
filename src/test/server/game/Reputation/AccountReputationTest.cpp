/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 */

#include "AccountReputation.h"
#include "gtest/gtest.h"
#include <thread>
#include <vector>

TEST(AccountReputationTest, OnlyEarnedReputationAboveNeutralCanLeave)
{
    EXPECT_EQ(AccountReputation::Withdrawable(5000, 0), 5000);
    EXPECT_EQ(AccountReputation::Withdrawable(5000, 3000), 5000);       // the starting 3000 stays
    EXPECT_EQ(AccountReputation::Withdrawable(50000, -42000), 8000);    // the climb out of Hated stays
    EXPECT_EQ(AccountReputation::Withdrawable(5000, -6000), 0);
    EXPECT_EQ(AccountReputation::Withdrawable(-100, 3000), 0);
}

TEST(AccountReputationTest, TakeRefusesBadAmounts)
{
    AccountReputation account;
    account.Set(3, 1000);
    uint32 const version = account.GetVersion();

    EXPECT_FALSE(account.Take(3, 0, 0));
    EXPECT_FALSE(account.Take(3, -500, 0));
    EXPECT_FALSE(account.Take(3, 1001, 0));
    EXPECT_FALSE(account.Take(3, 500, -600));
    EXPECT_FALSE(account.Take(4, 100, 0));
    EXPECT_EQ(account.Get(3), 1000);
    EXPECT_EQ(account.GetVersion(), version);

    EXPECT_TRUE(account.Take(3, 1000, 0));
    EXPECT_EQ(account.Get(3), 0);
    EXPECT_NE(account.GetVersion(), version);
}

TEST(AccountReputationTest, CharactersCannotSpendTheSameReputationTwice)
{
    AccountReputation account;
    account.Set(0, 100000);

    std::atomic<int32> taken{ 0 };
    std::vector<std::thread> characters;
    for (int i = 0; i < 8; ++i)
        characters.emplace_back([&]
        {
            while (account.Take(0, 100, 0))
                ++taken;
        });
    for (std::thread& character : characters)
        character.join();

    EXPECT_EQ(taken, 1000);
    EXPECT_EQ(account.Get(0), 0);
}
