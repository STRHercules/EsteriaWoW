#include "PetHistoryRules.h"

#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::printf("failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

using namespace PetHistoryRules;

int main()
{
    History pet;
    auto const& counts = pet.counts;

    // The killing blow is a kill, taking part is help; a boss counts for both.
    CountKill(pet, {}, true);
    CountKill(pet, {}, false);
    CHECK(counts[KILLS] == 1 && counts[ASSISTS] == 1);
    CountKill(pet, { false, true, true }, false);
    CountKill(pet, { false, true, false }, true);
    CHECK(counts[RAID_BOSSES] == 1 && counts[DUNGEON_BOSSES] == 1);
    CHECK(counts[KILLS] == 2 && counts[ASSISTS] == 2);

    // Players count only for the one who lands the blow, and never as kills.
    CountKill(pet, { true }, false);
    CHECK(counts[PLAYER_KILLS] == 0);
    CountKill(pet, { true }, true);
    CHECK(counts[PLAYER_KILLS] == 1 && counts[KILLS] == 2);

    // A heal at full health is none.
    CountHeal(pet, 0);
    CountHeal(pet, 250);
    CHECK(counts[TIMES_HEALED] == 1 && counts[HEALING_TAKEN] == 250);

    // Parts of a yard and of a second add up.
    for (int i = 0; i < 4; ++i)
        CountTime(pet, 1250, 8.75f);
    CHECK(counts[SECONDS] == 5 && counts[YARDS] == 35);

    // A teleport is not travelled, but the time still passes.
    CountTime(pet, 1000, 4000.0f);
    CHECK(counts[SECONDS] == 6 && counts[YARDS] == 35);

    std::puts("pet history rules: all checks passed");
}
