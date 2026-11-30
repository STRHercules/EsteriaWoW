// The wild rules in src/BattlemonWild.h: periods, weather mapping, the spawn factor, held-item rolls and shiny rolls.
#include "BattlemonWild.h"

#include <cassert>
#include <cstdio>

using namespace BattlemonWild;

int main()
{
    // Gen 2 / Gen 4 periods: morning 04-10, day 10-20, night 20-04.
    assert(PeriodOf(3) == NIGHT && PeriodOf(4) == MORNING && PeriodOf(9) == MORNING);
    assert(PeriodOf(10) == DAY && PeriodOf(19) == DAY && PeriodOf(20) == NIGHT && PeriodOf(0) == NIGHT);

    // WoW weather states to Sword/Shield weathers; an unknown state is no weather.
    assert(WeatherBits(0) & W_SUN && WeatherBits(0) & W_NORMAL);
    assert(WeatherBits(4) & W_RAIN && WeatherBits(86) & W_THUNDER && WeatherBits(7) == W_SNOW);
    assert(WeatherBits(8) & W_BLIZZARD && WeatherBits(41) == W_SAND && WeatherBits(2) == 0);

    // A night species (Hoothoot) is gone by day, there at night; time 0 means "ignore time".
    assert(Factor(NIGHT, 0, DAY, 0, 3.0f) == 0.0f);
    assert(Factor(NIGHT, 0, NIGHT, 0, 3.0f) == 1.0f);
    assert(Factor(NIGHT, 0, 0, 0, 3.0f) == 1.0f);
    // Snorunt in snow is boosted; in fine weather it is not; with no weather nothing changes.
    assert(Factor(ALL_TIMES, W_SNOW | W_BLIZZARD, DAY, WeatherBits(7), 3.0f) == 3.0f);
    assert(Factor(ALL_TIMES, W_SNOW | W_BLIZZARD, DAY, WeatherBits(0), 3.0f) == 1.0f);
    assert(Factor(ALL_TIMES, W_SNOW, DAY, 0, 3.0f) == 1.0f);

    // Shellder: 50% Pearl, 5% Big Pearl, in either order in the table.
    std::vector<Held> const shellder = ParseHeld("BIGPEARL:5,PEARL:50,BAD,:7,ZERO:0");
    assert(shellder.size() == 2 && shellder[0].item == "PEARL");
    assert(RollHeld(shellder, 1) == "PEARL" && RollHeld(shellder, 50) == "PEARL");
    assert(RollHeld(shellder, 51) == "BIGPEARL" && RollHeld(shellder, 55) == "BIGPEARL");
    assert(RollHeld(shellder, 56).empty() && RollHeld({}, 1).empty());
    assert(RollHeld(ParseHeld("LIGHTBALL:100"), 100) == "LIGHTBALL");

    // Shiny rolls as in the games: 1 base, +5 Masuda, +2 Charm; outbreaks add their own.
    assert(EggRolls(false, false) == 1 && EggRolls(true, false) == 6 && EggRolls(true, true) == 8);
    assert(WildExtraRolls(true, false, 3) == 2 && WildExtraRolls(false, true, 3) == 3 && WildExtraRolls(true, true, 3) == 5);
    // Catching mid-fight: full-HP Pidgey (rate 255) in a Poke Ball is a third; at 1 HP almost sure; asleep 83%.
    assert(CatchOdds(30, 30, 255, 1.0f, 1.0f) == 333);
    assert(CatchOdds(1, 30, 255, 1.0f, 1.0f) >= 977);
    assert(CatchOdds(30, 30, 255, 1.0f, 2.5f) == 833 && CatchOdds(1, 30, 255, 1.0f, 2.5f) == 1000);
    // Mewtwo (rate 3) at full HP in an Ultra Ball: under 1%; a 0-HP or broken battler never divides by zero.
    assert(CatchOdds(200, 200, 3, 2.0f, 1.0f) < 10);
    assert(CatchOdds(0, 0, 255, 1.0f, 1.0f) == 0);
    assert(CatchOdds(-5, 30, 45, 1.0f, 1.0f) > CatchOdds(30, 30, 45, 1.0f, 1.0f));
    // Shakes: a sure catch wobbles three times and clicks; a hopeless one never wobbles; over many throws the shake
    // checks reproduce CatchOdds, and nobody with under 31 species gets a critical capture.
    auto never = [] { return 0.999999; };
    auto always = [] { return 0.0; };
    CatchRoll sure = RollCatch(1000, 0, never);
    assert(sure.caught && sure.shakes == 3 && !sure.critical);
    CatchRoll none = RollCatch(0, 0, never);
    assert(!none.caught && none.shakes == 0);
    assert(RollCatch(333, 700, always).critical && RollCatch(333, 700, always).caught);
    assert(!RollCatch(333, 30, always).critical);
    uint32_t seed = 12345, caught = 0, crits = 0;
    auto lcg = [&seed] { seed = seed * 1103515245u + 12345u; return (seed >> 8) / double(1u << 24); };
    for (int i = 0; i < 20000; ++i)
        caught += RollCatch(333, 0, lcg).caught ? 1 : 0;
    assert(caught > 6200 && caught < 7100); // a third
    for (int i = 0; i < 20000; ++i)
        crits += RollCatch(333, 700, lcg).critical ? 1 : 0;
    assert(crits > 2400 && crits < 3200); // 85 x 2.5 / 6 / 256 = 13.8%

    // Escape: as fast or faster always runs; slower runs more often with each try.
    assert(CanEscape(100, 100, 1, 255) && CanEscape(120, 100, 1, 255));
    assert(!CanEscape(50, 100, 1, 200) && CanEscape(50, 100, 1, 10)); // F = 64 + 30 = 94
    assert(CanEscape(50, 100, 7, 255)); // F = 64 + 210 > 255

    // Water or land: fish and jellies only swim, crabs and amphibians do both, everything else stays on land.
    assert(AquaticOf(129, "Water2,Dragon", "WATER", "") == Aquatic::WATER_ONLY);     // Magikarp
    assert(AquaticOf(339, "Water2", "WATER", "GROUND") == Aquatic::WATER_ONLY);      // Barboach
    assert(AquaticOf(72, "Water3", "WATER", "POISON") == Aquatic::WATER_ONLY);       // Tentacool
    assert(AquaticOf(118, "WATER_TWO", "WATER", "") == Aquatic::WATER_ONLY);         // the other spelling
    assert(AquaticOf(592, "Amorphous", "WATER", "GHOST") == Aquatic::WATER_ONLY);    // Frillish, by the list
    assert(AquaticOf(98, "Water3", "WATER", "") == Aquatic::AMPHIBIOUS);             // Krabby walks
    assert(AquaticOf(54, "Water1,Field", "WATER", "") == Aquatic::AMPHIBIOUS);       // Psyduck
    assert(AquaticOf(60, "MONSTER,WATER_ONE", "WATER", "") == Aquatic::AMPHIBIOUS);  // Poliwag
    assert(AquaticOf(345, "Water3", "ROCK", "GRASS") == Aquatic::AMPHIBIOUS);        // Lileep, a fossil on shores
    assert(AquaticOf(25, "Field,Fairy", "ELECTRIC", "") == Aquatic::LAND);           // Pikachu
    assert(Allowed(Aquatic::LAND, Habitat::LAND) && !Allowed(Aquatic::LAND, Habitat::WATER));
    assert(!Allowed(Aquatic::WATER_ONLY, Habitat::LAND) && Allowed(Aquatic::WATER_ONLY, Habitat::WATER));
    assert(Allowed(Aquatic::AMPHIBIOUS, Habitat::LAND) && Allowed(Aquatic::AMPHIBIOUS, Habitat::WATER));
    assert(Allowed(Aquatic::WATER_ONLY, Habitat::ANY) && Allowed(Aquatic::LAND, Habitat::ANY));
    std::puts("ok wild rules");
    return 0;
}
