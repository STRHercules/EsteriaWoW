#ifndef MOD_BATTLEMON_PHASE_RULES_H
#define MOD_BATTLEMON_PHASE_RULES_H

#include <cstdint>

// Picks the private phase a battle runs in. Kept free of core headers so tests/test_phaserules.cpp can compile it.
namespace BattlemonPhaseRules
{
    constexpr std::uint32_t BATTLE_PHASES = 0x7FFF0000;

    // A mask over every battle phase means "visible everywhere", not ownership of the pool: GMs and some creatures use
    // 0xFFFFFFFF, Northrend's herbs and ore 0x7FFFFFFF.
    inline void Reserve(std::uint32_t& occupied, std::uint32_t mask)
    {
        if ((mask & BATTLE_PHASES) != BATTLE_PHASES)
            occupied |= mask;
    }

    // The highest free battle phase, or 0 when all are taken.
    inline std::uint32_t Pick(std::uint32_t occupied)
    {
        for (std::uint32_t bit = 0x40000000; bit & BATTLE_PHASES; bit >>= 1)
            if (!(occupied & bit))
                return bit;
        return 0;
    }
}

#endif
