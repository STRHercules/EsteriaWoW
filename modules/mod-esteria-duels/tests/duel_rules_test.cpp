#include "DuelRules.h"

#include "gtest/gtest.h"

using namespace EsteriaDuels;

TEST(EsteriaDuels, SeasonsAreCalendarQuarters)
{
    EXPECT_EQ(SeasonOf(1798761599), 20264u) << "2026-12-31 23:59:59 UTC";
    EXPECT_EQ(SeasonOf(1798761600), 20271u) << "2027-01-01 00:00:00 UTC";
    EXPECT_EQ(SeasonOf(1806537599), 20271u) << "2027-03-31 23:59:59 UTC";
    EXPECT_EQ(SeasonOf(1806537600), 20272u) << "2027-04-01 00:00:00 UTC";
}

TEST(EsteriaDuels, StakesStayInsideTheLimits)
{
    StakeLimits limits;
    EXPECT_FALSE(limits.Allows(0));
    EXPECT_FALSE(limits.Allows(9999));
    EXPECT_TRUE(limits.Allows(10000));
    EXPECT_TRUE(limits.Allows(100000000));
    EXPECT_FALSE(limits.Allows(100000001));
}

TEST(EsteriaDuels, NoConfigurationLetsThePotOverflow)
{
    StakeLimits limits;
    limits.Set(0, 4000000000u);
    EXPECT_FALSE(limits.Allows(0)) << "a Gold Duel always has a stake";
    EXPECT_LE(uint64_t(limits.max) * 2, 2000000000u);
    limits.Set(500, 100);
    EXPECT_EQ(limits.min, limits.max) << "a minimum above the maximum falls back to it";
}
