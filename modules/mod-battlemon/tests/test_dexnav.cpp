// Standalone check for src/BattlemonDexNavRules.h; tests/test_dexnav.py compiles and runs it.
#include "BattlemonDexNavRules.h"

#include <cstdio>

using namespace BattlemonDexNavRules;

#define CHECK(x)                                             \
    do                                                       \
    {                                                        \
        if (!(x))                                            \
        {                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #x); \
            return 1;                                        \
        }                                                    \
    } while (0)

int main()
{
    CHECK(NextChain(0, 0, false, 25) == 0);    // first search
    CHECK(NextChain(25, 0, true, 25) == 1);    // battled the last find: a link
    CHECK(NextChain(25, 4, true, 25) == 5);
    CHECK(NextChain(25, 4, false, 25) == 4);   // last find still out there: no link, no break
    CHECK(NextChain(25, 4, true, 26) == 0);    // another species breaks it
    CHECK(NextChain(25, CHAIN_CAP, true, 25) == CHAIN_CAP);

    CHECK(ShinyRolls(0, 0) == 0);
    CHECK(ShinyRolls(3, 0) == 0 && ShinyRolls(4, 0) == 1);
    CHECK(ShinyRolls(500, 0) == 10 + MILESTONE_ROLLS); // the chain part caps at 10; 500 is a milestone
    CHECK(ShinyRolls(41, 0) == 10);
    CHECK(ShinyRolls(0, 49) == 0 && ShinyRolls(0, 50) == 1 && ShinyRolls(0, 9999) == 4);
    CHECK(ShinyRolls(50, 0) == 10 + MILESTONE_ROLLS);
    CHECK(ShinyRolls(51, 0) == 10);

    CHECK(Permille(0.0f) == 0 && Permille(-1.0f) == 0);
    CHECK(Permille(0.00001f) == 1);            // rare, never shown as impossible
    CHECK(Permille(0.25f) == 250);
    CHECK(Permille(2.0f) == 1000);
    std::puts("ok");
    return 0;
}
