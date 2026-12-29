// Standalone check for src/BattlemonPhaseRules.h; tests/test_phaserules.py compiles and runs it.
#include "BattlemonPhaseRules.h"

#include <cstdio>

using namespace BattlemonPhaseRules;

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
    std::uint32_t occupied = 1;
    Reserve(occupied, 0xFFFFFFFF);  // a GM, or a creature seen in every phase
    Reserve(occupied, 0x7FFFFFFF);  // Northrend's herbs and ore
    CHECK(occupied == 1);
    CHECK(Pick(occupied) == 0x40000000);

    Reserve(occupied, 0x000021C3);  // ordinary quest phases leave the pool alone
    CHECK(occupied == 0x000021C3);
    CHECK(Pick(occupied) == 0x40000000);

    // Each running battle takes one phase; the pool holds 15 and then runs out.
    for (int battle = 0; battle < 15; ++battle)
    {
        std::uint32_t const phase = Pick(occupied);
        CHECK(phase && !(phase & occupied) && (phase & BATTLE_PHASES));
        Reserve(occupied, phase);
    }
    CHECK(Pick(occupied) == 0);
    std::puts("ok");
    return 0;
}
