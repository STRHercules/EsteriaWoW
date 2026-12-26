#ifndef ESTERIA_MOUNT_RULES_H
#define ESTERIA_MOUNT_RULES_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string_view>
#include <unordered_map>

// The numbers of mount bonds with no server types in them, so tests/test_mountrules.cpp can check them alone.
namespace MountBonds
{
    struct RidingRank
    {
        uint32_t level = 0;             // Ascendant Riding
        uint32_t flight = 0;            // percent, as in the mount's own aura; 0 = the mount decides
        std::string_view name;
    };

    // Speed ends with the last one; Ascendant Riding levels go on.
    inline constexpr std::array<RidingRank, 4> RIDING_RANKS =
    {{
        { 0, 0, "Artisan" }, { 10, 310, "Master" }, { 50, 380, "Ascendant" }, { 100, 420, "Legendary" }
    }};

    inline uint32_t RankOf(uint32_t level)
    {
        uint32_t rank = 0;
        while (rank + 1 < RIDING_RANKS.size() && RIDING_RANKS[rank + 1].level <= level)
            ++rank;
        return rank;
    }

    inline constexpr uint32_t MAX_BOND_LEVEL = 30;
    inline constexpr uint32_t NAME_LEVEL = 5;
    inline constexpr uint32_t XP_PER_TRIP = 8;          // one trip = TRIP_SECONDS of travel
    inline constexpr uint32_t XP_PER_PLACE = 150;       // the mount's first time in a zone
    inline constexpr float MAX_CAST_PCT = 60.0f;        // the most all sources together shorten a mount's cast

    inline uint32_t BondPoints(uint32_t level)
    {
        return std::min(level, MAX_BOND_LEVEL) / 2;
    }

    // Counts the time a rider really travels. Time and not yards: a faster mount earns no more.
    class Travel
    {
    public:
        static constexpr uint32_t TRIP_SECONDS = 5;
        static constexpr float MIN_YARDS = 5.0f;        // in one second; the slowest mount does 11
        static constexpr float MAX_YARDS = 200.0f;      // farther is a teleport
        static constexpr float CELL_YARDS = 100.0f;
        static constexpr uint32_t CELL_SECONDS = 20;    // what one square pays per window, so circles run dry
        static constexpr uint32_t WINDOW_SECONDS = 600;

        // Where the rider is not travelling (afk, on a taxi, dismounted): the next step starts afresh.
        void Pause()
        {
            _known = false;
        }

        // Once a second. True when that second counted as travel.
        bool Step(uint32_t map, float x, float y, float z)
        {
            if (++_window >= WINDOW_SECONDS)
            {
                _window = 0;
                _cells.clear();
            }
            bool const same = _known && map == _map;
            float const yards = std::hypot(x - _x, y - _y, z - _z);
            _known = true;
            _map = map;
            _x = x;
            _y = y;
            _z = z;
            if (!same || yards < MIN_YARDS || yards > MAX_YARDS)
                return false;
            uint64_t const cell = uint64_t(map) << 32 | uint64_t(uint16_t(int32_t(std::floor(x / CELL_YARDS)))) << 16 |
                uint16_t(int32_t(std::floor(y / CELL_YARDS)));
            uint32_t& used = _cells[cell];
            if (used >= CELL_SECONDS)
                return false;
            ++used;
            ++_seconds;
            return true;
        }

        // True once per TRIP_SECONDS of travel
        bool TakeTrip()
        {
            if (_seconds < TRIP_SECONDS)
                return false;
            _seconds -= TRIP_SECONDS;
            return true;
        }

    private:
        bool _known = false;
        uint32_t _map = 0;
        float _x = 0.0f;
        float _y = 0.0f;
        float _z = 0.0f;
        uint32_t _seconds = 0;
        uint32_t _window = 0;
        std::unordered_map<uint64_t, uint32_t> _cells;
    };

    // Up to 24 letters, digits, single spaces and ' - . ; empty takes the name away. Other alphabets pass byte by byte.
    inline bool ValidName(std::string_view name)
    {
        std::size_t letters = 0;
        char last = ' ';                                // so that it cannot start with a space
        for (char const c : name)
        {
            unsigned char const byte = static_cast<unsigned char>(c);
            bool const plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
                byte >= 0x80;
            if (!plain && c != ' ' && c != '\'' && c != '-' && c != '.')
                return false;
            if (c == ' ' && last == ' ')
                return false;
            letters += (byte & 0xC0) != 0x80;           // not the inside of a UTF-8 letter
            last = c;
        }
        return name.empty() || (last != ' ' && letters <= 24);
    }
}

#endif
