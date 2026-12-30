#include "PetRules.h"

#include <cstdio>
#include <cstdlib>
#include <set>

#define CHECK(x) do { if (!(x)) { std::printf("failed: %s (line %d)\n", #x, __LINE__); std::exit(1); } } while (0)

using namespace PetRules;

int main()
{
    // Values: always the same for a pet, in range, and every one of them possible.
    std::set<int> found;
    for (std::uint64_t pet = 1; pet < 2000; ++pet)
    {
        CHECK(RollValues(pet) == RollValues(pet));
        for (std::uint8_t value : RollValues(pet))
        {
            CHECK(value <= BEST_VALUE);
            found.insert(value);
        }
    }
    CHECK(found.size() == BEST_VALUE + 1);
    CHECK(RollValues(1) != RollValues(2));

    // The most any stat can reach over the worst pet is 15%.
    Genes pet;
    CHECK(Percent(pet, HEALTH) == 0);
    pet.values.fill(BEST_VALUE);
    pet.trained[HEALTH] = MAX_RANK;
    CHECK(Percent(pet, HEALTH) == 15 && Percent(pet, ATTACK) == 5);
    pet.values[SPEED] = 16;
    CHECK(Percent(pet, SPEED) == 3);

    // Training: the first rank takes 5, the second 10 more, and it ends at 25.
    CHECK(Earned(0) == 0 && Earned(4) == 0 && Earned(5) == 1 && Earned(14) == 1 && Earned(15) == 2);
    CHECK(EffortFor(MAX_RANKS) == 1625 && Earned(1624) == 24 && Earned(1625) == 25 && Earned(4000000000u) == 25);

    Genes trainee;
    CHECK(!CanTrain(trainee, HEALTH));
    trainee.effort = 4000000000u;
    int ranks = 0;
    for (std::uint32_t stat = 0; stat < STATS; ++stat)
        for (; CanTrain(trainee, stat); ++ranks)
            ++trainee.trained[stat];
    CHECK(ranks == 25 && trainee.trained[HEALTH] == 10 && trainee.trained[ATTACK] == 10 && trainee.trained[ARMOR] == 5);
    CHECK(!CanTrain(trainee, STATS));

    // Kinds.
    CHECK(KindOfFamily(1) == BEAST && KindOfFamily(0) == BEAST && KindOfFamily(60) == DRAGON);
    CHECK(KindOfFamily(67) == ELEMENTAL && KindOfFamily(69) == UNDEAD && KindOfFamily(71) == MECHANICAL);
    CHECK(KindOfSpell(1515) == BEAST && KindOfSpell(1462) == BEAST && KindOfSpell(930213) == BEAST);
    CHECK(KindOfSpell(930200) == DRAGON && KindOfSpell(930212) == DRAGONKIN && KindOfSpell(930252) == MECHANICAL);

    std::puts("pet rules: all checks passed");
}
