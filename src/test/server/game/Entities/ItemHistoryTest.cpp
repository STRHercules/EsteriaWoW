/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "ItemHistory.h"
#include "gtest/gtest.h"
#include <set>

TEST(ItemHistoryTest, TiersStartAtTheirPoints)
{
    EXPECT_EQ(GetItemTier(0), ItemTier::None);
    for (std::size_t i = 1; i < std::size(ItemTiers); ++i)
    {
        EXPECT_EQ(GetItemTier(ItemTiers[i].Points - 1), ItemTier(i - 1));
        EXPECT_EQ(GetItemTier(ItemTiers[i].Points), ItemTier(i));
    }
    EXPECT_EQ(GetItemTier(UINT32_MAX), ItemTier::Legend);
}

TEST(ItemHistoryTest, DeedsStopPayingAtTheDailyLimit)
{
    EXPECT_EQ(GetDeedPoints(ItemDeed::Kill, 0, 1000), 1u);
    EXPECT_EQ(GetDeedPoints(ItemDeed::Boss, 0, 1000), 50u);
    EXPECT_EQ(GetDeedPoints(ItemDeed::BloodDuel, 0, 1000), 100u);
    EXPECT_EQ(GetDeedPoints(ItemDeed::BloodDuel, 970, 1000), 30u);
    EXPECT_EQ(GetDeedPoints(ItemDeed::Kill, 1000, 1000), 0u);
    EXPECT_EQ(GetDeedPoints(ItemDeed::Kill, 1200, 1000), 0u);   // the limit was lowered during the day
}

TEST(ItemHistoryTest, ChoicesNeedTheTierAndTheDeeds)
{
    ItemChoice const* bloodied = FindItemChoice(ItemChoiceKind::Title, 5);
    ASSERT_TRUE(bloodied);
    uint32 const trusted = ItemTiers[uint8(ItemTier::Trusted)].Points;
    EXPECT_TRUE(IsItemChoiceOpen(*bloodied, trusted, { 0, 0, 25 }));
    EXPECT_FALSE(IsItemChoiceOpen(*bloodied, trusted - 1, { 0, 0, 25 }));
    EXPECT_FALSE(IsItemChoiceOpen(*bloodied, trusted, { 9999, 9999, 24 }));
    EXPECT_FALSE(FindItemChoice(ItemChoiceKind::Title, 0));
    EXPECT_FALSE(FindItemChoice(ItemChoiceKind::Effect, 200));
}

TEST(ItemHistoryTest, PowerStaysUnderAQualityStep)
{
    EXPECT_FLOAT_EQ(AddFamiliarPower(100.0f, 100.0f, 2.0f, MaxStatGain), 102.0f);
    EXPECT_FLOAT_EQ(AddFamiliarPower(100.0f, 110.0f, 2.0f, MaxStatGain), 112.0f);   // of the item's own stat
    EXPECT_FLOAT_EQ(AddFamiliarPower(100.0f, 110.0f, 10.0f, MaxStatGain), 113.0f);  // only up to the limit
    EXPECT_FLOAT_EQ(AddFamiliarPower(100.0f, 115.0f, 10.0f, MaxDamageGain), 115.0f); // an upgrade is never cut
    EXPECT_FLOAT_EQ(AddFamiliarPower(100.0f, 105.0f, 0.0f, MaxStatGain), 105.0f);
    EXPECT_FLOAT_EQ(AddFamiliarPower(-20.0f, -20.0f, 10.0f, MaxStatGain), -20.0f);
    EXPECT_FLOAT_EQ(AddFamiliarPower(0.0f, 0.0f, 10.0f, MaxDamageGain), 0.0f);
}

TEST(ItemHistoryTest, ChoiceIdsAreUnique)
{
    for (ItemChoiceKind const kind : { ItemChoiceKind::Title, ItemChoiceKind::Engraving, ItemChoiceKind::Effect })
    {
        std::set<uint8> ids;
        for (ItemChoice const& choice : GetItemChoices(kind))
            EXPECT_TRUE(choice.Id && ids.insert(choice.Id).second);
    }
}

TEST(ItemHistoryTest, OwnersAreListedInOrderWithoutTheHidden)
{
    ItemHistory history;
    EXPECT_FALSE(history.IsKnown());
    history.Owners[1] = { "Ann", 300, 0, false };
    history.Owners[2] = { "Bob", 100, 250, false };
    history.Owners[3] = { "Cid", 200, 0, true };
    EXPECT_TRUE(history.IsKnown());
    EXPECT_EQ(history.GetOwnerNames(5), (std::vector<std::string>{ "Bob", "Ann" }));
    EXPECT_EQ(history.GetOwnerNames(1), (std::vector<std::string>{ "Ann" }));
    EXPECT_EQ(history.GetFamiliarity(2), 250u);
    EXPECT_EQ(history.GetFamiliarity(9), 0u);
}
