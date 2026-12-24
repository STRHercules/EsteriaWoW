#ifndef BATTLEMON_WILD_H
#define BATTLEMON_WILD_H

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

// Rules for what the wild holds and when it appears, from the main games (world table battlemon_species_wild,
// written by tools/gen_wild_data.py from PokeAPI's data). No server types here, so tests can include it.
namespace BattlemonWild
{
// time_mask bits, by the world clock (GameTime::GetWorldHour); night is GameTime::IsNight's.
enum Period : uint8_t
{
    MORNING = 1, // 05:00-09:59
    DAY = 2,     // 10:00-20:59
    NIGHT = 4    // 21:00-04:59
};
constexpr uint8_t ALL_TIMES = MORNING | DAY | NIGHT;

inline uint8_t PeriodOf(int hour)
{
    return hour >= 5 && hour < 10 ? MORNING : hour >= 10 && hour < 21 ? DAY : NIGHT;
}

inline char const* PeriodName(uint8_t period)
{
    return period == MORNING ? "morning" : period == DAY ? "day" : "night";
}

// weather_mask bits, in tools/gen_wild_data.py WEATHERS order (the Sword/Shield Wild Area weathers).
enum Weather : uint16_t
{
    W_NORMAL = 1,
    W_OVERCAST = 2,
    W_SUN = 4,       // intense sun
    W_FOG = 8,
    W_THUNDER = 16,
    W_RAIN = 32,
    W_SAND = 64,
    W_SNOW = 128,
    W_BLIZZARD = 256 // snowstorm
};

// The Sword/Shield weathers a WoW zone weather counts as (WeatherState values from Weather.h); 0 = unknown.
inline uint16_t WeatherBits(uint32_t wowState)
{
    switch (wowState)
    {
        case 0:                                    // fine: clear skies are normal, overcast or sunny weather
            return W_NORMAL | W_OVERCAST | W_SUN;
        case 1:                                    // fog
            return W_FOG | W_OVERCAST;
        case 3: case 4:                            // light / medium rain
            return W_RAIN | W_OVERCAST;
        case 5: case 90:                           // heavy rain, black rain
            return W_RAIN | W_THUNDER;
        case 86:                                   // thunderstorm
            return W_THUNDER | W_RAIN;
        case 6: case 7:                            // light / medium snow
            return W_SNOW;
        case 8: case 106:                          // heavy snow, black snow
            return W_BLIZZARD | W_SNOW;
        case 22: case 41: case 42:                 // sandstorms
            return W_SAND;
        default:
            return 0;
    }
}

// What the time and weather do to a species' spawn weight: out of its times it does not appear (as in the games);
// in a weather it is seen in, it is `boost` times likelier. Weather 0 (a zone without weather) changes nothing.
inline float Factor(uint8_t timeMask, uint16_t weatherMask, uint8_t period, uint16_t weather, float boost)
{
    if (timeMask && period && !(timeMask & period))
        return 0.0f;
    return weather && (weatherMask & weather) ? boost : 1.0f;
}

struct Held
{
    std::string item;
    uint32_t percent = 0;
};

// "BIGPEARL:5,PEARL:50" -> the items it may hold, likeliest first.
inline std::vector<Held> ParseHeld(std::string const& text)
{
    std::vector<Held> out;
    std::stringstream ss(text);
    std::string part;
    while (std::getline(ss, part, ','))
    {
        size_t const colon = part.find(':');
        if (colon == std::string::npos || !colon)
            continue;
        Held h;
        h.item = part.substr(0, colon);
        h.percent = static_cast<uint32_t>(std::strtoul(part.c_str() + colon + 1, nullptr, 10));
        if (h.percent)
            out.push_back(h);
    }
    for (size_t i = 1; i < out.size(); ++i)
        for (size_t j = i; j > 0 && out[j].percent > out[j - 1].percent; --j)
            std::swap(out[j], out[j - 1]);
    return out;
}

// One roll of 1-100 against the items, as the games do: the likeliest item takes the first slice, the next the
// slice after it (Shellder: 50% Pearl and 5% Big Pearl: 1-50 the Pearl, 51-55 the Big Pearl). Empty = holds nothing.
inline std::string RollHeld(std::vector<Held> const& items, uint32_t roll)
{
    uint32_t edge = 0;
    for (Held const& h : items)
    {
        edge += h.percent;
        if (roll <= edge)
            return h.item;
    }
    return "";
}

// Shiny rolls, counted as in the games (each roll is one chance at the base odds): the Shiny Charm adds two; a
// Masuda Method egg (parents from different original trainers) adds five; an outbreak species adds `outbreakRolls`.
constexpr uint32_t CHARM_ROLLS = 2;
constexpr uint32_t MASUDA_ROLLS = 5;

inline uint32_t EggRolls(bool masuda, bool charm)
{
    return 1 + (masuda ? MASUDA_ROLLS : 0) + (charm ? CHARM_ROLLS : 0);
}

inline uint32_t WildExtraRolls(bool charm, bool outbreak, uint32_t outbreakRolls)
{
    return (charm ? CHARM_ROLLS : 0) + (outbreak ? outbreakRolls : 0);
}

// A ball thrown at a wild Pokemon still standing, as in Gens 3-4: a = (3 x max HP - 2 x HP) x catch rate x ball
// bonus / (3 x max HP) x status bonus (sleep and freeze 2.5, the others 1.5). The four shake checks multiply out to
// a / 255, so that is the chance of a catch, in thousandths (1000 = a sure catch).
inline uint32_t CatchOdds(int32_t hp, int32_t maxHp, uint32_t catchRate, float ballBonus, float statusBonus)
{
    if (maxHp <= 0)
        return 0;
    hp = hp < 1 ? 1 : hp > maxHp ? maxHp : hp;
    double const a = double(3 * maxHp - 2 * hp) * catchRate * ballBonus / (3.0 * maxHp) * statusBonus;
    return a >= 255.0 ? 1000u : static_cast<uint32_t>(a * 1000.0 / 255.0);
}

// How a throw plays out, as in the games: each of four shake checks passes with chance (a / 255)^(1/4), so all four
// together give CatchOdds; the ball wobbles once per check passed before one fails. A critical capture (Gen 5) needs a
// single check, and comes more often the more species the player has caught.
struct CatchRoll
{
    bool caught = false;
    bool critical = false;
    uint8_t shakes = 0; // wobbles shown before it broke free or clicked shut (0-3)
};

inline float CriticalMultiplier(uint32_t speciesCaught)
{
    return speciesCaught > 600 ? 2.5f : speciesCaught > 450 ? 2.0f : speciesCaught > 300 ? 1.5f
        : speciesCaught > 150 ? 1.0f : speciesCaught > 30 ? 0.5f : 0.0f;
}

// Running from a wild Pokemon (Gen 3+): sure when yours is at least as fast; otherwise F = speed x 128 / foe speed
// + 30 x attempts (this one included), escaping when a roll of 0-255 comes in under F.
inline bool CanEscape(uint32_t speed, uint32_t foeSpeed, uint32_t attempts, uint32_t roll255)
{
    if (speed >= foeSpeed)
        return true;
    uint32_t const f = speed * 128 / foeSpeed + 30 * attempts;
    return f > 255 || roll255 < f;
}

// `odds` from CatchOdds (thousandths); `rng` returns a uniform double in [0, 1).
template <class Rng>
inline CatchRoll RollCatch(uint32_t odds, uint32_t speciesCaught, Rng&& rng)
{
    CatchRoll roll;
    double const p = odds >= 1000 ? 1.0 : std::pow(odds / 1000.0, 0.25);
    double const a = (odds >= 1000 ? 1000 : odds) * 255.0 / 1000.0;
    if (rng() < a * CriticalMultiplier(speciesCaught) / 6.0 / 256.0)
    {
        roll.critical = true;
        roll.caught = rng() < p;
        roll.shakes = roll.caught ? 1 : 0;
        return roll;
    }
    uint8_t passed = 0;
    while (passed < 4 && rng() < p)
        ++passed;
    roll.caught = passed == 4;
    roll.shakes = passed > 3 ? 3 : passed;
    return roll;
}

// Where a species can stand in the overworld. WATER_ONLY: fish and other swimmers (never on land); AMPHIBIOUS: on
// shores and in water; LAND: never in water.
enum class Aquatic : uint8_t
{
    LAND,
    AMPHIBIOUS,
    WATER_ONLY
};

// Where a pick happens: ANY (battles away from the world), on land or in water.
enum class Habitat : uint8_t
{
    ANY,
    LAND,
    WATER
};

inline bool Allowed(Aquatic aquatic, Habitat habitat)
{
    return habitat == Habitat::ANY || (habitat == Habitat::LAND ? aquatic != Aquatic::WATER_ONLY
                                                                 : aquatic != Aquatic::LAND);
}

// From the egg groups ("Water2,Dragon" or "MONSTER,WATER_ONE": both spellings are in the catalog) and types. Water 2
// is the fish group and Water 3 the invertebrates; the lists fix what the groups get wrong: crabs, fossils and the
// like that walk, and Water 1 swimmers that never leave the water.
inline Aquatic AquaticOf(uint32_t speciesId, std::string const& eggGroups, std::string const& type1,
                         std::string const& type2)
{
    static uint32_t const walkers[] = { 98, 99, 140, 141, 222, 341, 342, 564, 565, 686, 687, 688, 689, 692, 693, 767,
                                        768, 864, 960, 961 };
    static uint32_t const swimmers[] = { 116, 117, 131, 226, 230, 349, 350, 366, 367, 368, 458, 592, 593, 781 };
    for (uint32_t id : swimmers)
        if (id == speciesId)
            return Aquatic::WATER_ONLY;
    bool walker = false;
    for (uint32_t id : walkers)
        walker = walker || id == speciesId;

    std::string norm;
    for (char c : eggGroups)
        if (c != '_' && c != ' ')
            norm += static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c);
    auto has = [&norm](char const* a, char const* b)
    {
        return norm.find(a) != std::string::npos || norm.find(b) != std::string::npos;
    };
    auto isWater = [](std::string const& t)
    {
        return t.size() == 5 && (t[0] == 'W' || t[0] == 'w') && (t[1] == 'A' || t[1] == 'a');
    };
    bool const waterType = isWater(type1) || isWater(type2);
    bool const water1 = has("WATER1", "WATERONE");
    bool const water2 = has("WATER2", "WATERTWO");
    bool const water3 = has("WATER3", "WATERTHREE");
    if (!walker && (water2 || (water3 && waterType)))
        return Aquatic::WATER_ONLY;
    return waterType || water1 || water3 ? Aquatic::AMPHIBIOUS : Aquatic::LAND;
}
}

#endif
