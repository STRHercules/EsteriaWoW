/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 * SPDX-License-Identifier: AGPL-3.0-or-later
 */
#ifndef AC_CITY_WARRANT_H
#define AC_CITY_WARRANT_H

#include <algorithm>
#include <cstdint>
#include <vector>

namespace Acore::Crime
{
constexpr std::uint16_t MurderPoints = 10;
constexpr std::uint16_t TheftPoints = 3;
constexpr std::uint16_t AttemptPoints = 1;
constexpr std::uint16_t EscapePoints = 30; // enough on its own to be pursued

enum class Response
{
    None,
    Confront,
    Pursue
};

struct Penalty
{
    std::uint32_t fineGold;
    std::uint32_t minutes;
};

struct Warrant
{
    std::uint64_t murders = 0;
    std::uint64_t theftPoints = 0;
    std::uint64_t nextExpiry = 0;

    [[nodiscard]] constexpr std::uint64_t Points() const { return murders * MurderPoints + theftPoints; }

    [[nodiscard]] constexpr Response GuardResponse() const
    {
        if (Points() >= 30)
            return Response::Pursue;

        return Points() >= 10 ? Response::Confront : Response::None;
    }

    // Player contracts must never increase a sentence.
    [[nodiscard]] constexpr Penalty Quote(std::uint64_t automaticCopper) const
    {
        if (GuardResponse() == Response::None)
            return {};

        auto const units = (theftPoints + 2) / 3;
        auto const bounty = automaticCopper / 250000;
        return { static_cast<std::uint32_t>(std::min<std::uint64_t>(500, 10 * murders + 25 * bounty + 2 * units)),
            static_cast<std::uint32_t>(std::min<std::uint64_t>(60, 2 + 4 * murders + 2 * bounty + units)) };
    }
};

// Only the character database owns settlement. This projection is discarded on logout.
class Offenses
{
public:
    constexpr void Record(bool murder, std::uint16_t points, std::uint64_t expiry)
    {
        _entries.push_back({ murder, points, expiry });
        _dirty = true;
    }

    [[nodiscard]] constexpr Warrant Active(std::uint64_t now)
    {
        if (!_dirty && (!_current.nextExpiry || now < _current.nextExpiry))
            return _current;

        std::erase_if(_entries, [now](Entry const& entry) { return entry.expiry <= now; });
        _current = {};
        for (Entry const& entry : _entries)
        {
            if (entry.murder)
                ++_current.murders;
            else
                _current.theftPoints += entry.points;

            if (!_current.nextExpiry || entry.expiry < _current.nextExpiry)
                _current.nextExpiry = entry.expiry;
        }
        _dirty = false;
        return _current;
    }

private:
    struct Entry
    {
        bool murder;
        std::uint16_t points;
        std::uint64_t expiry;
    };

    std::vector<Entry> _entries;
    Warrant _current;
    bool _dirty = false;
};
}

#endif
