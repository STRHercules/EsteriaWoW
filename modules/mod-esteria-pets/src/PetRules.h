#ifndef ESTERIA_PET_RULES_H
#define ESTERIA_PET_RULES_H

#include <algorithm>
#include <array>
#include <cstdint>

// Individual values, training and the kinds of pet. Kept free of core types so tests/test_petrules.cpp can compile it
// alone.
namespace PetRules
{
    // The order of the pet_genes columns, the addon's bars and the effects of the two bonus spells.
    enum Stat : std::uint8_t { HEALTH, ATTACK, ARMOR, RESISTANCE, SPEED, RECOVERY, STATS };

    constexpr std::uint32_t BEST_VALUE = 31;    // individual values run from 0 to 31
    constexpr std::uint32_t VALUE_PERCENT = 5;  // what a perfect one gives
    constexpr std::uint32_t MAX_RANK = 10;      // trained ranks in one stat, 1% each
    constexpr std::uint32_t MAX_RANKS = 25;     // and in all of them together
    constexpr std::uint32_t RANK_EFFORT = 5;    // the nth rank takes n times this much effort

    struct Genes
    {
        std::array<std::uint8_t, STATS> values{};
        std::array<std::uint8_t, STATS> trained{};
        std::uint32_t effort = 0;               // from kills; never spent, resetting only frees the ranks
    };

    // Pets from before this system, bought ones and the like have no row until something changes: theirs follow from
    // the pet's number, so every look at them agrees. Wild ones are rolled with a random seed.
    inline std::array<std::uint8_t, STATS> RollValues(std::uint64_t seed)
    {
        std::array<std::uint8_t, STATS> values{};
        for (std::uint8_t& value : values)
        {
            // splitmix64
            seed += 0x9E3779B97F4A7C15ull;
            std::uint64_t mixed = seed;
            mixed = (mixed ^ (mixed >> 30)) * 0xBF58476D1CE4E5B9ull;
            mixed = (mixed ^ (mixed >> 27)) * 0x94D049BB133111EBull;
            value = std::uint8_t((mixed ^ (mixed >> 31)) % (BEST_VALUE + 1));
        }
        return values;
    }

    inline std::uint32_t Percent(Genes const& genes, std::uint32_t stat)
    {
        return (genes.values[stat] * VALUE_PERCENT + BEST_VALUE / 2) / BEST_VALUE + genes.trained[stat];
    }

    inline std::uint32_t Trained(Genes const& genes)
    {
        std::uint32_t total = 0;
        for (std::uint8_t rank : genes.trained)
            total += rank;
        return total;
    }

    // Effort needed for this many ranks in all.
    constexpr std::uint32_t EffortFor(std::uint32_t ranks) { return RANK_EFFORT * ranks * (ranks + 1) / 2; }

    inline std::uint32_t Earned(std::uint32_t effort)
    {
        std::uint32_t ranks = 0;
        while (ranks < MAX_RANKS && effort >= EffortFor(ranks + 1))
            ++ranks;
        return ranks;
    }

    inline bool CanTrain(Genes const& genes, std::uint32_t stat)
    {
        return stat < STATS && genes.trained[stat] < MAX_RANK && Trained(genes) < Earned(genes.effort);
    }

    // Kinds, in the order of the addon's filter. Keep in step with tools/build_pets.py.
    enum Kind : std::uint8_t { BEAST, DRAGON, DRAGONKIN, ELEMENTAL, UNDEAD, DEMON, MECHANICAL, KINDS };

    // Tame Beast, then ours: Tame, its hidden second half and Lore are three ids in a row.
    constexpr std::array<std::uint32_t, KINDS> TAME{ 1515, 930200, 930210, 930220, 930230, 930240, 930250 };
    constexpr std::uint32_t BEAST_LORE = 1462;
    constexpr std::uint32_t BONUS_SPELLS[]{ 930290, 930291 };   // three stats each, in the order above
    constexpr std::uint32_t PET_BANK = 930293;

    constexpr bool IsTame(std::uint32_t spell)
    {
        return std::find(TAME.begin(), TAME.end(), spell) != TAME.end();
    }

    constexpr Kind KindOfFamily(std::uint32_t family)
    {
        switch (family)
        {
            case 60: return DRAGON;
            case 61: return DRAGONKIN;
            case 62: case 63: case 64: case 65: case 66: case 67: return ELEMENTAL;
            case 68: case 69: return UNDEAD;
            case 70: return DEMON;
            case 71: return MECHANICAL;
            default: return BEAST;
        }
    }

    // Of any of our spells: 930212 is Dragonkin Lore, so dragonkin.
    constexpr Kind KindOfSpell(std::uint32_t spell)
    {
        for (std::uint8_t kind = DRAGON; kind < KINDS; ++kind)
            if (spell >= TAME[kind] && spell < TAME[kind] + 3)
                return Kind(kind);
        return BEAST;
    }
}

#endif
