#ifndef MOD_CW_BOT_STAT_POINTS_H
#define MOD_CW_BOT_STAT_POINTS_H

#include <array>
#include <cstddef>
#include <cstdint>

// How a bot spends its own primary stat points. No game types, so tests/bot_stat_points_test.cpp builds alone.
namespace ClasslessWildcard
{
    using StatPoints = std::array<uint32_t, 5>; // STR, AGI, STA, INT, SPI

    // Percent per stat for each cw_archetypes id; all zero for an id this table does not know.
    constexpr StatPoints ArchetypeStatShares(uint32_t archetype)
    {
        constexpr std::array<StatPoints, 14> SHARES = {{
            { 0, 0, 0, 0, 0 },
            { 10, 70, 20, 0, 0 },   // 1 Blade Dancer
            { 0, 0, 20, 70, 10 },   // 2 Battle Mage
            { 0, 70, 15, 15, 0 },   // 3 Ranger of the Light
            { 0, 0, 15, 60, 25 },   // 4 Shadow Mender
            { 0, 0, 15, 60, 25 },   // 5 Stealthy Healer
            { 35, 35, 20, 10, 0 },  // 6 Storm Warrior
            { 65, 0, 25, 10, 0 },   // 7 Hellfire Knight
            { 10, 65, 20, 5, 0 },   // 8 Rime Reaver
            { 20, 25, 55, 0, 0 },   // 9 Stoneguard
            { 0, 75, 20, 5, 0 },    // 10 Venomstalker
            { 35, 45, 20, 0, 0 },   // 11 Nightclaw
            { 35, 5, 60, 0, 0 },    // 12 Dawnward
            { 0, 50, 20, 30, 0 },   // 13 Spellblade
        }};
        return archetype < SHARES.size() ? SHARES[archetype] : SHARES[0];
    }

    // Adds `points` to `alloc`, each to the stat furthest below its share. Nothing already spent moves.
    constexpr StatPoints SpreadStatPoints(StatPoints alloc, StatPoints const& shares, uint32_t points)
    {
        uint64_t shareTotal = 0;
        uint64_t spent = 0;
        for (std::size_t i = 0; i < alloc.size(); ++i)
        {
            shareTotal += shares[i];
            spent += alloc[i];
        }
        if (!shareTotal)
            return alloc;
        for (; points; --points)
        {
            ++spent;
            std::size_t best = 0;
            int64_t bestGap = INT64_MIN;
            for (std::size_t i = 0; i < alloc.size(); ++i)
            {
                int64_t const gap = int64_t(shares[i] * spent) - int64_t(alloc[i] * shareTotal);
                if (shares[i] && gap > bestGap)
                {
                    best = i;
                    bestGap = gap;
                }
            }
            ++alloc[best];
        }
        return alloc;
    }
}

#endif
