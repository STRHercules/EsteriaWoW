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

#ifndef _ITEM_HISTORY_RULES_H
#define _ITEM_HISTORY_RULES_H

#include "Define.h"
#include <algorithm>
#include <iterator>
#include <span>

// What an item can earn, and what each step opens. Everything a player can pick is on a fixed list here; the client is
// sent the texts, so changing a list needs no client release. IDs are stored: never reuse one.

enum class ItemDeed : uint8
{
    Kill,
    Boss,
    BloodDuel
};

enum class ItemTier : uint8
{
    None    = 0,
    Known   = 1,    // its history shows in the tooltip
    Trusted = 2,    // titles
    Bonded  = 3,    // engravings
    Storied = 4,    // effects
    Legend  = 5     // the rare ones, and a realm announcement
};

struct ItemTierInfo
{
    uint32 Points;
    char const* Name;
};

inline constexpr ItemTierInfo ItemTiers[] =
{
    { 0,     "New" },
    { 250,   "Known" },
    { 1500,  "Trusted" },
    { 6000,  "Bonded" },
    { 20000, "Storied" },
    { 60000, "Legend" }
};

constexpr ItemTier GetItemTier(uint32 points)
{
    uint8 tier = 0;
    while (tier + 1u < std::size(ItemTiers) && points >= ItemTiers[tier + 1].Points)
        ++tier;
    return ItemTier(tier);
}

// Points for a deed, cut to what is left of the day's limit.
constexpr uint32 GetDeedPoints(ItemDeed deed, uint32 earnedToday, uint32 dailyCap)
{
    uint32 const points = deed == ItemDeed::BloodDuel ? 100 : deed == ItemDeed::Boss ? 50 : 1;
    return std::min(points, dailyCap > earnedToday ? dailyCap - earnedToday : 0);
}

// What a Legend's owner gets out of it: a percentage of the item's own stats and weapon damage, set by
// EsteriaItems.Familiarity.Power. One quality step is 13.8% on stats and 10.6% on weapon damage (Legendary to Cosmic).
// The bonus stays below that alone, and stops where it and the item's upgrades together would get there.
inline constexpr float MaxFamiliarPower = 10.0f;
inline constexpr float MaxStatGain      = 13.0f;
inline constexpr float MaxDamageGain    = 10.0f;

// `upgraded` is `base` with the item's upgrades on it. Never less than `upgraded`.
constexpr float AddFamiliarPower(float base, float upgraded, float power, float maxGain)
{
    float const room = base * (1.0f + maxGain / 100.0f) - upgraded;
    return upgraded + std::max(0.0f, std::min(base * power / 100.0f, room));
}

// What an item did, over all its owners.
struct ItemDeeds
{
    uint32 Kills = 0;
    uint32 Bosses = 0;
    uint32 BloodDuels = 0;
};

enum class ItemChoiceKind : uint8
{
    Title       = 1,
    Engraving   = 2,
    Effect      = 3
};

struct ItemChoice
{
    uint8 Id;               // 0 is none
    char const* Text;
    ItemTier Tier;          // of the owner who picks it
    ItemDeeds Needs;        // of the item, whoever carried it
    uint32 Value = 0;       // engraving: tooltip frame color (RGB); effect: the enchantment whose glow it borrows
};

inline constexpr ItemChoice ItemTitles[] =
{
    { 1, "the Tested",          ItemTier::Trusted, { 500, 0, 0 } },
    { 2, "the Relentless",      ItemTier::Trusted, { 5000, 0, 0 } },
    { 3, "Bane of Champions",   ItemTier::Trusted, { 0, 25, 0 } },
    { 4, "Bane of Kings",       ItemTier::Trusted, { 0, 250, 0 } },
    { 5, "the Bloodied",        ItemTier::Trusted, { 0, 0, 25 } },
    { 6, "the Unforgotten",     ItemTier::Legend,  { 0, 0, 0 } },
    { 7, "Breaker of Thrones",  ItemTier::Legend,  { 0, 1000, 0 } },
    { 8, "the Crimson Verdict", ItemTier::Legend,  { 0, 0, 100 } }
};

inline constexpr ItemChoice ItemEngravings[] =
{
    { 1, "Held fast, and never sold cheap.",        ItemTier::Bonded, {}, 0xC0A060 },
    { 2, "By this hand, and no other.",             ItemTier::Bonded, {}, 0x7FA7D9 },
    { 3, "What it has seen, it does not forget.",   ItemTier::Bonded, {}, 0x9A7FD1 },
    { 4, "Let them come.",                          ItemTier::Bonded, {}, 0xC9504A },
    { 5, "Roots run deeper than steel.",            ItemTier::Bonded, {}, 0x6FAF6A },
    { 6, "Cold is patient.",                        ItemTier::Bonded, {}, 0x8FD3E8 },
    { 7, "Songs will be sung of this.",             ItemTier::Legend, {}, 0xFF9B30 }
};

inline constexpr ItemChoice ItemEffects[] =
{
    { 1, "Embers",          ItemTier::Storied, {}, 803 },
    { 2, "Frost",           ItemTier::Storied, {}, 1894 },
    { 3, "Holy light",      ItemTier::Storied, {}, 1900 },
    { 4, "Shadow",          ItemTier::Storied, {}, 1899 },
    { 5, "Sunfire",         ItemTier::Storied, {}, 2671 },
    { 6, "Storm",           ItemTier::Legend,  {}, 2673 },
    { 7, "Blood",           ItemTier::Legend,  {}, 3789 }
};

constexpr std::span<ItemChoice const> GetItemChoices(ItemChoiceKind kind)
{
    switch (kind)
    {
        case ItemChoiceKind::Title:
            return ItemTitles;
        case ItemChoiceKind::Engraving:
            return ItemEngravings;
        case ItemChoiceKind::Effect:
            return ItemEffects;
    }
    return {};
}

constexpr ItemChoice const* FindItemChoice(ItemChoiceKind kind, uint8 id)
{
    for (ItemChoice const& choice : GetItemChoices(kind))
        if (choice.Id == id)
            return &choice;
    return nullptr;
}

constexpr bool IsItemChoiceOpen(ItemChoice const& choice, uint32 ownerPoints, ItemDeeds const& deeds)
{
    return GetItemTier(ownerPoints) >= choice.Tier && deeds.Kills >= choice.Needs.Kills &&
        deeds.Bosses >= choice.Needs.Bosses && deeds.BloodDuels >= choice.Needs.BloodDuels;
}

#endif
