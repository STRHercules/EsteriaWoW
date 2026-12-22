/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it under
 * the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along with
 * this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "SharedDefines.h"
#include "gtest/gtest.h"

TEST(FreebornTeamTest, HostilityIsSymmetricAndLimitedToFreeborn)
{
    EXPECT_FALSE(IsFreebornHostilePlayerTeamPair(TEAM_ALLIANCE, TEAM_ALLIANCE));
    EXPECT_FALSE(IsFreebornHostilePlayerTeamPair(TEAM_ALLIANCE, TEAM_HORDE));
    EXPECT_FALSE(IsFreebornHostilePlayerTeamPair(TEAM_HORDE, TEAM_ALLIANCE));
    EXPECT_FALSE(IsFreebornHostilePlayerTeamPair(TEAM_HORDE, TEAM_HORDE));

    EXPECT_TRUE(IsFreebornHostilePlayerTeamPair(TEAM_FREEBORN, TEAM_ALLIANCE));
    EXPECT_TRUE(IsFreebornHostilePlayerTeamPair(TEAM_ALLIANCE, TEAM_FREEBORN));
    EXPECT_TRUE(IsFreebornHostilePlayerTeamPair(TEAM_FREEBORN, TEAM_HORDE));
    EXPECT_TRUE(IsFreebornHostilePlayerTeamPair(TEAM_HORDE, TEAM_FREEBORN));
    EXPECT_TRUE(IsFreebornHostilePlayerTeamPair(TEAM_FREEBORN, TEAM_FREEBORN));

    EXPECT_FALSE(IsFreebornHostilePlayerTeamPair(TEAM_FREEBORN, TEAM_NEUTRAL));
}

// Groups, guilds and guild charters are shared with the same kind of team only: a Freeborn never
// shares them with a native team, and natives keep sharing them with each other as before.
TEST(FreebornTeamTest, CooperationIsLimitedToMatchingFreebornState)
{
    EXPECT_TRUE(IsFreebornCooperativeTeamPair(TEAM_ALLIANCE, TEAM_ALLIANCE));
    EXPECT_TRUE(IsFreebornCooperativeTeamPair(TEAM_ALLIANCE, TEAM_HORDE));
    EXPECT_TRUE(IsFreebornCooperativeTeamPair(TEAM_HORDE, TEAM_ALLIANCE));
    EXPECT_TRUE(IsFreebornCooperativeTeamPair(TEAM_HORDE, TEAM_HORDE));

    EXPECT_TRUE(IsFreebornCooperativeTeamPair(TEAM_FREEBORN, TEAM_FREEBORN));

    EXPECT_FALSE(IsFreebornCooperativeTeamPair(TEAM_FREEBORN, TEAM_ALLIANCE));
    EXPECT_FALSE(IsFreebornCooperativeTeamPair(TEAM_ALLIANCE, TEAM_FREEBORN));
    EXPECT_FALSE(IsFreebornCooperativeTeamPair(TEAM_FREEBORN, TEAM_HORDE));
    EXPECT_FALSE(IsFreebornCooperativeTeamPair(TEAM_HORDE, TEAM_FREEBORN));

    // TEAM_NEUTRAL never reaches a player structure, but it must not look Freeborn either.
    EXPECT_TRUE(IsFreebornCooperativeTeamPair(TEAM_NEUTRAL, TEAM_ALLIANCE));
    EXPECT_FALSE(IsFreebornCooperativeTeamPair(TEAM_NEUTRAL, TEAM_FREEBORN));
}

// Faction-availability conditions: Esteria is faction-free, so every character satisfies either side.
TEST(FreebornTeamTest, TeamConditionsAreSatisfiedByBothSides)
{
    EXPECT_TRUE(SatisfiesTeamCondition(ALLIANCE));
    EXPECT_TRUE(SatisfiesTeamCondition(HORDE));

    // A value that is not a team is not satisfied.
    EXPECT_FALSE(SatisfiesTeamCondition(0));
}

TEST(FreebornTeamTest, FreebornRacesAreExactlyTheFreebornSet)
{
    // Both twins of a moved race are Freeborn.
    EXPECT_TRUE(IsFreebornRace(RACE_VRYKUL_ALLIANCE));
    EXPECT_TRUE(IsFreebornRace(RACE_VRYKUL_HORDE));
    EXPECT_TRUE(IsFreebornRace(RACE_SETHRAK));
    EXPECT_TRUE(IsFreebornRace(RACE_ARAKKOA_HORDE));
    EXPECT_TRUE(IsFreebornRace(RACE_EREDAR));

    EXPECT_FALSE(IsFreebornRace(RACE_HUMAN));
    EXPECT_FALSE(IsFreebornRace(RACE_ORC));
    EXPECT_FALSE(IsFreebornRace(RACE_KYRIAN_ALLIANCE));
    EXPECT_FALSE(IsFreebornRace(RACE_JINYU_ALLIANCE));
}
