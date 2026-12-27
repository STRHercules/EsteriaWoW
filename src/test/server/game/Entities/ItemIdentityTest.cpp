/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "ItemIdentity.h"
#include "ItemTemplate.h"
#include "gtest/gtest.h"

namespace
{
    ItemTemplate MakeProto(uint32 itemClass, int32 stackable)
    {
        ItemTemplate proto{};
        proto.Class = itemClass;
        proto.Stackable = stackable;
        return proto;
    }
}

// The ID shares a field with the random suffix factor, so an item must never need both.
TEST(ItemIdentityTest, OnlyUnstackableGearWithoutSuffix)
{
    ItemTemplate const sword = MakeProto(ITEM_CLASS_WEAPON, 1);
    EXPECT_TRUE(ItemIdentityMgr::CanHaveIdentity(sword, 0));
    EXPECT_TRUE(ItemIdentityMgr::CanHaveIdentity(sword, 2164));    // Masterwork is a positive random property
    EXPECT_FALSE(ItemIdentityMgr::CanHaveIdentity(sword, -40));

    EXPECT_TRUE(ItemIdentityMgr::CanHaveIdentity(MakeProto(ITEM_CLASS_ARMOR, 1), 0));
    EXPECT_FALSE(ItemIdentityMgr::CanHaveIdentity(MakeProto(ITEM_CLASS_WEAPON, 200), 0));
    EXPECT_FALSE(ItemIdentityMgr::CanHaveIdentity(MakeProto(ITEM_CLASS_TRADE_GOODS, 1), 0));
}
