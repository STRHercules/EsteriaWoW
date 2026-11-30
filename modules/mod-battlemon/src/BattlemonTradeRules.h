#ifndef BATTLEMON_TRADE_RULES_H
#define BATTLEMON_TRADE_RULES_H

// The rules of a Pokemon-for-Pokemon trade, apart from the networking and the database. Header-only and free of
// core types so tests/test_traderules.cpp can compile it on its own.

#include <cstddef>
#include <cstdint>

namespace BattlemonTradeRules
{
enum class Check : uint8_t
{
    Ok,
    NothingOffered,  // neither side put a Pokemon up
    WouldBeEmpty     // a side would be left with no Pokemon at all
};

// `owned` is how many Pokemon each side has now; `gives`/`gets` are 1 when that side puts one up / receives one.
// Both sides must keep at least one Pokemon (a trainer with none cannot fight or even open the party screen).
inline Check Validate(uint32_t ownedA, bool givesA, uint32_t ownedB, bool givesB)
{
    if (!givesA && !givesB)
        return Check::NothingOffered;
    // A gives 1 and gets 1 if B gives, and vice versa.
    // Signed: a side that "gives" a Pokemon it does not have must not wrap around to a huge number.
    int64_t const afterA = int64_t(ownedA) - (givesA ? 1 : 0) + (givesB ? 1 : 0);
    int64_t const afterB = int64_t(ownedB) - (givesB ? 1 : 0) + (givesA ? 1 : 0);
    if (afterA < 1 || afterB < 1)
        return Check::WouldBeEmpty;
    return Check::Ok;
}

// The party after `gave` leaves and `received` arrives (0 = nothing arrives). The newcomer takes the traded
// Pokemon's slot, as in the mainline games; if nothing arrives the party closes up so slot 1 (the lead) is never
// empty. A Pokemon that was in the box stays out of the party.
inline void NewParty(uint32_t (&party)[6], uint32_t gave, uint32_t received)
{
    int slot = -1;
    for (int i = 0; i < 6; ++i)
        if (gave && party[i] == gave)
            slot = i;
    if (slot < 0)
        return;
    party[slot] = received;
    // Close gaps, keeping order.
    uint32_t packed[6] = {};
    int n = 0;
    for (int i = 0; i < 6; ++i)
        if (party[i])
            packed[n++] = party[i];
    for (int i = 0; i < 6; ++i)
        party[i] = packed[i];
}

// Wonder Trade's reserve stash is seeded with `count` Pokemon drawn from `candidates` species/forms (sorted, with
// legendaries and mythicals already left out). The i-th seed takes candidate SeedPick(i, ...), spread evenly over the
// whole list so every part of the Dex is there and nothing repeats until every candidate has been used once.
inline size_t SeedPick(size_t i, size_t count, size_t candidates)
{
    if (!count || !candidates)
        return 0;
    return static_cast<size_t>(uint64_t(i % count) * candidates / count);
}

// Its level, from minLevel to maxLevel. Stepping by a prime keeps levels unrelated to Dex order (early species are
// not all low level) while still using every level in the range.
inline uint32_t SeedLevel(size_t i, uint32_t minLevel, uint32_t maxLevel)
{
    if (maxLevel <= minLevel)
        return minLevel;
    uint32_t const span = maxLevel - minLevel + 1;
    auto gcd = [](uint32_t a, uint32_t b) { while (b) { uint32_t const t = a % b; a = b; b = t; } return a; };
    uint32_t step = 37;
    while (gcd(span, step) != 1) // a shared factor with the span would skip some levels
        ++step;
    return minLevel + static_cast<uint32_t>((uint64_t(i) * step) % span);
}
} // namespace BattlemonTradeRules

#endif
