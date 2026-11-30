#ifndef BATTLEMON_DEXNAV_RULES_H
#define BATTLEMON_DEXNAV_RULES_H

// DexNav rules (src/BattlemonDexNav.cpp), free of core types so tests/test_dexnav.cpp can compile them on their own.
//
// As in Omega Ruby / Alpha Sapphire: the search level of a species is how many times this trainer has searched for
// it; the chain is how many DexNav finds of one species in a row the trainer went on to battle. Both add shiny rolls
// (each roll one chance at the base odds, like the Shiny Charm), and every 50th link of a chain is a big boost.

#include <algorithm>
#include <cstdint>

namespace BattlemonDexNavRules
{
constexpr uint32_t CHAIN_CAP = 999;
constexpr uint32_t MILESTONE = 50;
constexpr uint32_t MILESTONE_ROLLS = 20;

// The chain after a new search: the same species again, after battling the last find, adds a link; the same species
// while the last find is still out there keeps it; any other species starts over.
inline uint32_t NextChain(uint32_t lastSpecies, uint32_t chain, bool lastEngaged, uint32_t species)
{
    if (!lastSpecies || lastSpecies != species)
        return 0;
    return lastEngaged ? std::min(chain + 1, CHAIN_CAP) : chain;
}

// Extra shiny rolls for a find: one per 4 links (up to 10), one per 50 searches (up to 4), 20 on a chain milestone.
inline uint32_t ShinyRolls(uint32_t chain, uint32_t searches)
{
    uint32_t rolls = std::min(chain, 40u) / 4 + std::min(searches, 200u) / 50;
    if (chain && chain % MILESTONE == 0)
        rolls += MILESTONE_ROLLS;
    return rolls;
}

// Chances are sent as tenths of a percent, at least 1 so a rare species never reads as impossible.
inline uint32_t Permille(float chance)
{
    if (!(chance > 0.0f))
        return 0;
    return std::max(1u, std::min(1000u, static_cast<uint32_t>(chance * 1000.0f + 0.5f)));
}
}

#endif
