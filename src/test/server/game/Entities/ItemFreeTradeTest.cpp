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

#include "ItemTemplate.h"
#include "gtest/gtest.h"

namespace
{
ItemTemplate Make(uint32 bonding, uint32 inventoryType)
{
    ItemTemplate proto{};
    proto.Class = ITEM_CLASS_ARMOR;
    proto.Bonding = bonding;
    proto.InventoryType = inventoryType;
    return proto;
}
}

TEST(ItemFreeTradeTest, ModeDecidesWhatIsFreed)
{
    ItemTemplate const gear = Make(BIND_WHEN_PICKED_UP, INVTYPE_CHEST);
    ItemTemplate const mount = Make(BIND_WHEN_PICKED_UP, INVTYPE_NON_EQUIP);

    EXPECT_FALSE(gear.CanBeFreed(ITEM_FREE_TRADE_OFF));
    EXPECT_TRUE(gear.CanBeFreed(ITEM_FREE_TRADE_GEAR));
    EXPECT_FALSE(mount.CanBeFreed(ITEM_FREE_TRADE_GEAR));
    EXPECT_TRUE(mount.CanBeFreed(ITEM_FREE_TRADE_ALL));
}

TEST(ItemFreeTradeTest, SomeItemsAlwaysStayBound)
{
    EXPECT_FALSE(Make(BIND_QUEST_ITEM, INVTYPE_CHEST).CanBeFreed(ITEM_FREE_TRADE_ALL));

    ItemTemplate heirloom = Make(BIND_WHEN_PICKED_UP, INVTYPE_CHEST);
    heirloom.Flags = ITEM_FLAG_IS_BOUND_TO_ACCOUNT;
    EXPECT_FALSE(heirloom.CanBeFreed(ITEM_FREE_TRADE_ALL));

    ItemTemplate emblem = Make(BIND_WHEN_PICKED_UP, INVTYPE_NON_EQUIP);
    emblem.BagFamily = BAG_FAMILY_MASK_CURRENCY_TOKENS;
    EXPECT_FALSE(emblem.CanBeFreed(ITEM_FREE_TRADE_ALL));

    ItemTemplate questStarter = Make(BIND_WHEN_PICKED_UP, INVTYPE_NON_EQUIP);
    questStarter.StartQuest = 1;
    EXPECT_FALSE(questStarter.CanBeFreed(ITEM_FREE_TRADE_ALL));
}

TEST(ItemFreeTradeTest, FreedItemKeepsItsAuthoredBonding)
{
    ItemTemplate proto = Make(BIND_WHEN_PICKED_UP, INVTYPE_CHEST);
    EXPECT_EQ(proto.GetEffectiveBonding(), uint32(BIND_WHEN_PICKED_UP));

    proto.FreeTrade = true;
    EXPECT_EQ(proto.GetEffectiveBonding(), uint32(NO_BIND));
    EXPECT_EQ(proto.Bonding, uint32(BIND_WHEN_PICKED_UP));
}
