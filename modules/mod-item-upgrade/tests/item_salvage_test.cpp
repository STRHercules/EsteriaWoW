#include "item_salvage.h"
#include "gtest/gtest.h"

using namespace ItemSalvage;

TEST(ItemSalvageTest, NeverReturnsMoreThanWentIn)
{
    for (uint32 count = 1; count <= 200; ++count)
        for (uint32 pct = MinReturnPct; pct <= MaxReturnPct; ++pct)
        {
            uint32 total = 0;
            for (uint32 roll = 0; roll < 100; ++roll)
            {
                uint32 const units = ReturnedUnits(count, pct, roll);
                ASSERT_LE(units, count);
                total += units;
            }

            // Over all rolls the average is exactly pct percent of the materials.
            ASSERT_EQ(total, count * pct);
        }
}

TEST(ItemSalvageTest, SeveralRecipesReturnOnlyWhatAllOfThemUse)
{
    Materials kept = { { 1, 10 }, { 2, 4 }, { 3, 1 } };
    KeepCommon(kept, { { 1, 6 }, { 2, 8 } });
    EXPECT_EQ(kept, (Materials{ { 1, 6 }, { 2, 4 } }));

    KeepCommon(kept, { { 9, 1 } });
    EXPECT_TRUE(kept.empty());
}

TEST(ItemSalvageTest, DustGrowsWithQualityAndSkipsTheRest)
{
    EXPECT_EQ(RelicDust(ITEM_QUALITY_NORMAL, 200), 0u);
    EXPECT_EQ(RelicDust(ITEM_QUALITY_LEGENDARY, 284), 0u);
    EXPECT_EQ(RelicDust(ITEM_QUALITY_UNCOMMON, 10), 1u);
    EXPECT_LT(RelicDust(ITEM_QUALITY_UNCOMMON, 200), RelicDust(ITEM_QUALITY_RARE, 200));
    EXPECT_LT(RelicDust(ITEM_QUALITY_RARE, 200), RelicDust(ITEM_QUALITY_EPIC, 200));
}

TEST(ItemSalvageTest, CuratorGivesTenPercentMoreDustOnAverageAndNeverLess)
{
    for (uint32 dust = 1; dust <= 60; ++dust)
    {
        uint32 total = 0;
        for (uint32 roll = 0; roll < 100; ++roll)
        {
            uint32 const given = ReturnedUnits(dust, CuratorDustPct, roll);
            ASSERT_GE(given, dust);
            total += given;
        }
        ASSERT_EQ(total, dust * 110);
        ASSERT_EQ(ReturnedUnits(dust, 100, 0), dust);
    }
}
