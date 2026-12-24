/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef __GAMETIME_H
#define __GAMETIME_H

#include "Define.h"
#include "Duration.h"

namespace GameTime
{
    // Server start time
    AC_GAME_API Seconds GetStartTime();

    // Current server time (unix)
    AC_GAME_API Seconds GetGameTime();

    // Milliseconds since server start
    AC_GAME_API Milliseconds GetGameTimeMS();

    /// Current chrono system_clock time point
    AC_GAME_API SystemTimePoint GetSystemTime();

    /// Current chrono steady_clock time point
    AC_GAME_API TimePoint Now();

    /// Uptime
    AC_GAME_API Seconds GetUptime();

    /// Uptime since a given time point
    inline Microseconds Elapsed(TimePoint start)
    {
        return std::chrono::duration_cast<Microseconds>(Now() - start);
    }

    /// Check if a duration has elapsed since a given time point
    template<class T>
    inline bool HasElapsed(TimePoint start, T duration)
    {
        return (Now() - start) >= duration;
    }

    /// The world's own clock (sky, night creatures, day and night bonuses): a 24-hour world day passes in 3 real
    /// hours. 05:00-21:00 is day (2 real hours) and 21:00-05:00 is night (1 real hour), as the client's sky shows it.
    /// Real dates, resets and events keep using GetGameTime().
    constexpr uint32 WORLD_CLOCK_SPEED = 8;

    constexpr uint32 WorldSecondOfDay(Seconds realTime)
    {
        return uint32(realTime.count() * WORLD_CLOCK_SPEED % 86400);
    }

    constexpr bool IsNightHour(uint32 hour)
    {
        return hour >= 21 || hour < 5;
    }

    /// Hour (0-23) on the world clock
    AC_GAME_API uint32 GetWorldHour();

    /// Whether it is night on the world clock
    AC_GAME_API bool IsNight();

    /// Today's real date with the world clock's time of day, for the client's clock
    AC_GAME_API time_t GetWorldClock();

    /// Update all timers
    void UpdateGameTimers();
}

#endif
