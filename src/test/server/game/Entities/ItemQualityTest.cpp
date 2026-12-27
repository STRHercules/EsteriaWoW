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

#include "SharedDefines.h"
#include "gtest/gtest.h"

TEST(ItemQualityTest, RankFollowsPowerNotTheNumber)
{
    EXPECT_GT(GetItemQualityRank(ITEM_QUALITY_COSMIC), GetItemQualityRank(ITEM_QUALITY_LEGENDARY));
    EXPECT_GT(GetItemQualityRank(ITEM_QUALITY_ASTRAL), GetItemQualityRank(ITEM_QUALITY_COSMIC));
    EXPECT_EQ(GetItemQualityRank(ITEM_QUALITY_VANITY), GetItemQualityRank(ITEM_QUALITY_NORMAL));
}

TEST(ItemQualityTest, StockDataIsNeverAskedForANewQuality)
{
    for (uint32 quality = 0; quality < MAX_ITEM_QUALITY; ++quality)
    {
        EXPECT_LE(GetStockItemQuality(quality), uint32(ITEM_QUALITY_HEIRLOOM));
        if (quality <= ITEM_QUALITY_HEIRLOOM)
        {
            EXPECT_EQ(GetStockItemQuality(quality), quality);
        }
    }
}
