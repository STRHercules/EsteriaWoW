#ifndef ESTERIA_PET_HISTORY_RULES_H
#define ESTERIA_PET_HISTORY_RULES_H

#include <array>
#include <cstdint>

// A pet's life in numbers. Kept free of core types so tests/test_pethistoryrules.cpp can compile it alone.
namespace PetHistoryRules
{
    // The order of the pet_history columns and of the numbers in the addon's history message.
    enum Counter : std::uint8_t
    {
        KILLS, ASSISTS, PLAYER_KILLS, DUNGEON_BOSSES, RAID_BOSSES, DEATHS, DAMAGE_DEALT, DAMAGE_TAKEN, TIMES_HEALED,
        HEALING_TAKEN, TIMES_FED, YARDS, SECONDS, COUNTERS
    };

    constexpr std::uint32_t MOST_YARDS_PER_SECOND = 60; // faster than any pet runs: it was moved, not walking

    struct History
    {
        std::array<std::uint64_t, COUNTERS> counts{};
        float yards = 0.0f;                 // the part of a yard not counted yet
        std::uint32_t milliseconds = 0;     // and of a second
    };

    struct Victim
    {
        bool player = false;
        bool boss = false;
        bool raid = false;  // a raid or world boss, else a dungeon's
    };

    // For each pet that took part. Only one of all who did lands the killing blow.
    inline void CountKill(History& history, Victim const& victim, bool killingBlow)
    {
        if (victim.player)
        {
            history.counts[PLAYER_KILLS] += killingBlow;
            return;
        }
        ++history.counts[killingBlow ? KILLS : ASSISTS];
        if (victim.boss)
            ++history.counts[victim.raid ? RAID_BOSSES : DUNGEON_BOSSES];
    }

    inline void CountHeal(History& history, std::uint32_t health)
    {
        history.counts[TIMES_HEALED] += health > 0;
        history.counts[HEALING_TAKEN] += health;
    }

    // Some time alive and out, and how far it moved in it.
    inline void CountTime(History& history, std::uint32_t milliseconds, float yards)
    {
        history.milliseconds += milliseconds;
        history.counts[SECONDS] += history.milliseconds / 1000;
        history.milliseconds %= 1000;

        if (yards * 1000.0f > float(MOST_YARDS_PER_SECOND) * float(milliseconds))
            return;
        history.yards += yards;
        std::uint32_t const whole = std::uint32_t(history.yards);
        history.counts[YARDS] += whole;
        history.yards -= float(whole);
    }
}

#endif
