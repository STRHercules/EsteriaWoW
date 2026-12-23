#include "ReputationMgr.h"
#include "gtest/gtest.h"

TEST(ReputationRaceMask, StockRacesKeepTheirOwnMask)
{
    EXPECT_EQ(GetReputationRaceMask(RACE_HUMAN, TEAM_ALLIANCE), 0x1u);
    EXPECT_EQ(GetReputationRaceMask(RACE_TROLL, TEAM_HORDE), 0x80u);
    EXPECT_EQ(GetReputationRaceMask(RACE_DRAENEI, TEAM_ALLIANCE), 0x400u);
}

TEST(ReputationRaceMask, CustomRacesUseTheirSidesStockRace)
{
    EXPECT_EQ(GetReputationRaceMask(RACE_VULPERA, TEAM_HORDE), 1u << (RACE_ORC - 1));
    EXPECT_EQ(GetReputationRaceMask(RACE_OGRE_ALLIANCE, TEAM_ALLIANCE), 1u << (RACE_HUMAN - 1));
}
