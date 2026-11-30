#include "BattlemonGardenRules.h"

#include <cassert>
#include <cstdio>

int main()
{
    using namespace BattlemonGardenRules;
    uint32_t const t0 = 1000000;
    assert(StageAt(0, t0) == EMPTY && Ripe(0, 0, t0) == 0 && NextIn(0, 0, t0) == 0);
    assert(StageAt(t0, t0) == SEEDED && NextIn(t0, 0, t0) == SproutSeconds);
    assert(StageAt(t0, t0 + SproutSeconds) == SAPLING);
    assert(NextIn(t0, 0, t0 + SproutSeconds) == TreeSeconds - SproutSeconds);
    uint32_t const grown = t0 + TreeSeconds;
    assert(StageAt(t0, grown) == TREE && Ripe(t0, 0, grown) == FirstCrop);
    assert(Ripe(t0, 0, grown + RegrowSeconds) == FirstCrop + 1);
    assert(Ripe(t0, 0, grown + 100 * RegrowSeconds) == MaxRipe && NextIn(t0, 0, grown + 100 * RegrowSeconds) == 0);
    // Picked clean: nothing until a regrow period passes, then one per period.
    uint32_t const picked = grown + 5000;
    assert(Ripe(t0, picked, picked) == 0 && NextIn(t0, picked, picked) == RegrowSeconds);
    assert(Ripe(t0, picked, picked + RegrowSeconds) == 1);
    assert(Ripe(t0, picked, picked + 2 * RegrowSeconds + 10) == 2);
    std::puts("ok garden rules");
    return 0;
}
