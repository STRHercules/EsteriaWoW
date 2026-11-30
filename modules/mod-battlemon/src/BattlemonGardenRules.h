#ifndef BATTLEMON_GARDEN_RULES_H
#define BATTLEMON_GARDEN_RULES_H

#include <algorithm>
#include <cstdint>

// Berry soil in player housing (src/BattlemonHousing.cpp): a berry planted in it sprouts, grows into a tree, and the
// tree then bears a berry every RegrowSeconds, up to MaxRipe waiting, for as long as it stands. Times are unix seconds.
namespace BattlemonGardenRules
{
constexpr uint32_t SproutSeconds = 1 * 3600;  // planted -> sapling
constexpr uint32_t TreeSeconds = 4 * 3600;    // planted -> tree, first berries
constexpr uint32_t RegrowSeconds = 2 * 3600;  // one more ripe berry
constexpr uint32_t MaxRipe = 5;
constexpr uint32_t FirstCrop = 3;             // waiting on the tree the moment it is grown

enum Stage : uint8_t { EMPTY = 0, SEEDED = 1, SAPLING = 2, TREE = 3 };

inline Stage StageAt(uint32_t plantedAt, uint32_t now)
{
    if (!plantedAt)
        return EMPTY;
    uint32_t const age = now > plantedAt ? now - plantedAt : 0;
    return age >= TreeSeconds ? TREE : age >= SproutSeconds ? SAPLING : SEEDED;
}

// Berries ready to pick: the first crop when the tree grows, one more per RegrowSeconds since then or since the last
// harvest (pickedAt, 0 = never), capped at MaxRipe.
inline uint32_t Ripe(uint32_t plantedAt, uint32_t pickedAt, uint32_t now)
{
    if (StageAt(plantedAt, now) != TREE)
        return 0;
    uint32_t const grown = plantedAt + TreeSeconds;
    if (pickedAt < grown)
        return std::min(MaxRipe, FirstCrop + (now - grown) / RegrowSeconds);
    return std::min(MaxRipe, (now > pickedAt ? now - pickedAt : 0) / RegrowSeconds);
}

// Seconds until the next change worth showing: the next stage, or the next berry (0 when the tree is full).
inline uint32_t NextIn(uint32_t plantedAt, uint32_t pickedAt, uint32_t now)
{
    Stage const stage = StageAt(plantedAt, now);
    if (stage == EMPTY)
        return 0;
    if (stage != TREE)
        return plantedAt + (stage == SEEDED ? SproutSeconds : TreeSeconds) - now;
    if (Ripe(plantedAt, pickedAt, now) >= MaxRipe)
        return 0;
    uint32_t const since = std::max(pickedAt, plantedAt + TreeSeconds);
    uint32_t const elapsed = (now - since) % RegrowSeconds;
    return RegrowSeconds - elapsed;
}
}

#endif
