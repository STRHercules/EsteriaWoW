#ifndef BATTLEMON_STATS_H
#define BATTLEMON_STATS_H

// Mainline (Gen 3+) stat maths. Header-only and free of core types so tests/test_stats.cpp
// can compile it on its own.

#include <algorithm>
#include <cstdint>
#include <cstring>

namespace BattlemonStats
{
// Index order used by every array below.
namespace Stat
{
enum : uint8_t { HP = 0, ATK, DEF, SPA, SPD, SPE, COUNT };
}

constexpr uint16_t MAX_EV_STAT = 252;
constexpr uint16_t MAX_EV_TOTAL = 510;
constexpr uint8_t MAX_IV = 31;
constexpr uint8_t NATURE_COUNT = 25;

// What makes one Pokemon different from another of the same species.
// Defaults reproduce the old fixed maths (IV 31, no EVs, neutral nature), so rows
// and trainer teams that never rolled one keep their exact stats.
struct Individual
{
    uint8_t iv[Stat::COUNT] = {MAX_IV, MAX_IV, MAX_IV, MAX_IV, MAX_IV, MAX_IV};
    uint16_t ev[Stat::COUNT] = {};
    uint8_t nature = 0;      // 0..24; Hardy (0) is neutral
    uint8_t abilitySlot = 0; // 0 = ability1, 1 = ability2, 2 = hidden
    uint32_t otGuid = 0;     // original trainer's character guid; 0 = unknown
    uint8_t friendship = 70; // 0-255
    uint8_t hyper = 0;       // bit n set: stat n (Stat order) is Hyper Trained and counts as a 31 IV in battle
    uint8_t pokerus = 0;     // 0 never, 1 infected until pokerusUntil, 2 cured
    uint32_t pokerusUntil = 0; // unix time the infection ends
    uint8_t ppUps = 0;       // PP Ups per move slot, two bits each (slot n: bits 2n..2n+1, 0-3)
    // Scarlet/Violet-style size, 0-255 around 128 (RollSize): how tall it is next to its species, and its weight.
    uint8_t heightScalar = 128;
    uint8_t weightScalar = 128;
};

// Two rolls added, so most Pokemon are near average and XXS / XXL ones are rare.
template <typename Rng>
uint8_t RollSize(Rng&& rng)
{
    return static_cast<uint8_t>(rng(0, 128) + rng(0, 127));
}

// Height is the species height x 0.8-1.2; weight follows the height, then its own +-10%.
constexpr float HeightMul(Individual const& ind)
{
    return 0.8f + 0.4f * ind.heightScalar / 255.0f;
}

constexpr float WeightMul(Individual const& ind)
{
    return HeightMul(ind) * (0.9f + 0.2f * ind.weightScalar / 255.0f);
}

// The IV a stat is worked out with: Hyper Training makes it 31 without touching the real one (breeding and
// Hidden Power keep using the real value).
constexpr uint32_t EffectiveIv(Individual const& ind, uint8_t stat)
{
    return (ind.hyper >> stat) & 1 ? MAX_IV : ind.iv[stat];
}

// Natures run in the mainline order: +stat = nature / 5, -stat = nature % 5, over
// Atk, Def, Spe, SpA, SpD. Equal means neutral (Hardy, Docile, Serious, Bashful, Quirky).
constexpr uint8_t NATURE_AXIS[5] = {Stat::ATK, Stat::DEF, Stat::SPE, Stat::SPA, Stat::SPD};

// Percent multiplier: 110, 100 or 90.
constexpr uint32_t NatureMod(uint8_t nature, uint8_t stat)
{
    if (nature >= NATURE_COUNT || stat == Stat::HP)
        return 100;
    uint8_t const up = NATURE_AXIS[nature / 5];
    uint8_t const down = NATURE_AXIS[nature % 5];
    if (up == down)
        return 100;
    return stat == up ? 110 : stat == down ? 90 : 100;
}

inline uint32_t Calc(uint32_t base, uint32_t level, Individual const& ind, uint8_t stat)
{
    uint32_t const core = (2 * base + EffectiveIv(ind, stat) + ind.ev[stat] / 4) * level / 100;
    if (stat == Stat::HP)
        return base == 1 ? 1 : core + level + 10; // Shedinja's one HP
    return (core + 5) * NatureMod(ind.nature, stat) / 100;
}

// Adds EVs honouring both caps; returns how many were actually added.
inline uint16_t AddEv(Individual& ind, uint8_t stat, uint16_t amount)
{
    uint32_t total = 0;
    for (uint8_t i = 0; i < Stat::COUNT; ++i)
        total += ind.ev[i];
    uint32_t const totalRoom = total >= MAX_EV_TOTAL ? 0 : MAX_EV_TOTAL - total;
    uint32_t const room = std::min<uint32_t>(MAX_EV_STAT - ind.ev[stat], totalRoom);
    uint16_t const added = static_cast<uint16_t>(std::min<uint32_t>(amount, room));
    ind.ev[stat] = static_cast<uint16_t>(ind.ev[stat] + added);
    return added;
}

// Out-of-battle EV items: vitamins +10, feathers +1, the six EV-reducing berries -10 (Stat order in `stat`).
struct EvItem
{
    char const* name;
    uint8_t stat;
    int16_t delta;
};

constexpr EvItem EV_ITEMS[] = {
    {"HPUP", Stat::HP, 10},       {"PROTEIN", Stat::ATK, 10},    {"IRON", Stat::DEF, 10},
    {"CALCIUM", Stat::SPA, 10},   {"ZINC", Stat::SPD, 10},       {"CARBOS", Stat::SPE, 10},
    {"HEALTHFEATHER", Stat::HP, 1},  {"MUSCLEFEATHER", Stat::ATK, 1}, {"RESISTFEATHER", Stat::DEF, 1},
    {"GENIUSFEATHER", Stat::SPA, 1}, {"CLEVERFEATHER", Stat::SPD, 1}, {"SWIFTFEATHER", Stat::SPE, 1},
    {"POMEGBERRY", Stat::HP, -10},   {"KELPSYBERRY", Stat::ATK, -10}, {"QUALOTBERRY", Stat::DEF, -10},
    {"HONDEWBERRY", Stat::SPA, -10}, {"GREPABERRY", Stat::SPD, -10},  {"TAMATOBERRY", Stat::SPE, -10},
};

inline EvItem const* FindEvItem(char const* item)
{
    for (EvItem const& e : EV_ITEMS)
        if (std::strcmp(e.name, item) == 0)
            return &e;
    return nullptr;
}

// Applies the item; returns the EV change actually made (negative for a berry), 0 when nothing could change.
inline int ApplyEvItem(Individual& ind, EvItem const& item)
{
    if (item.delta > 0)
        return AddEv(ind, item.stat, static_cast<uint16_t>(item.delta));
    uint16_t const take = std::min<uint16_t>(ind.ev[item.stat], static_cast<uint16_t>(-item.delta));
    ind.ev[item.stat] = static_cast<uint16_t>(ind.ev[item.stat] - take);
    return -static_cast<int>(take);
}

// Mints: a mint changes the nature the stats are worked out with (Serious is the neutral one).
struct Mint
{
    char const* name;
    uint8_t nature;
};

constexpr Mint MINTS[] = {
    {"LONELYMINT", 1},  {"BRAVEMINT", 2},   {"ADAMANTMINT", 3}, {"NAUGHTYMINT", 4}, {"BOLDMINT", 5},
    {"RELAXEDMINT", 7}, {"IMPISHMINT", 8},  {"LAXMINT", 9},     {"TIMIDMINT", 10},  {"HASTYMINT", 11},
    {"SERIOUSMINT", 12}, {"JOLLYMINT", 13}, {"NAIVEMINT", 14},  {"MODESTMINT", 15},  {"MILDMINT", 16},
    {"QUIETMINT", 17},  {"RASHMINT", 19},   {"CALMMINT", 20},   {"GENTLEMINT", 21},  {"SASSYMINT", 22},
    {"CAREFULMINT", 23},
};

// The nature a mint gives, or -1 when `item` is not a mint.
inline int MintNature(char const* item)
{
    for (Mint const& m : MINTS)
        if (std::strcmp(m.name, item) == 0)
            return m.nature;
    return -1;
}

// Experience candies: Rare Candy is a whole level (0 here, handled by the caller); the others add a fixed amount.
inline uint32_t CandyExp(char const* item)
{
    if (!std::strcmp(item, "EXPCANDYXS")) return 100;
    if (!std::strcmp(item, "EXPCANDYS")) return 800;
    if (!std::strcmp(item, "EXPCANDYM")) return 3000;
    if (!std::strcmp(item, "EXPCANDYL")) return 10000;
    if (!std::strcmp(item, "EXPCANDYXL")) return 30000;
    return 0;
}
} // namespace BattlemonStats

#endif
