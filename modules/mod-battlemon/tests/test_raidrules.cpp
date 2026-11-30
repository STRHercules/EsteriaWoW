#include "BattlemonRaidRules.h"

#include <cassert>
#include <cstdio>

int main()
{
    using namespace BattlemonRaidRules;
    assert(RaidBalls(0.0f) == 1);
    assert(RaidBalls(0.01f) == 2);
    assert(RaidBalls(0.25f) == 3); // ceil(1.25) = 2 more
    assert(RaidBalls(0.2f) == 2);  // exactly one fifth: one more
    assert(RaidBalls(1.0f) == 6 && RaidBalls(5.0f) == 6 && RaidBalls(-1.0f) == 1);

    assert(CatchOdds(20, 1.0f, false) == 200);
    assert(CatchOdds(20, 2.0f, false) == 400);
    assert(CatchOdds(20, 100.0f, false) == 1000);
    assert(CatchOdds(0, 1.0f, true) == 1000);

    assert(BossActions(100, 100) == 1 && BossActions(51, 100) == 1 && BossActions(50, 100) == 2);
    assert(!AuraDue(60, 100, false) && AuraDue(50, 100, false) && !AuraDue(40, 100, true) && !AuraDue(0, 100, false));

    assert(!ShieldDue(61, 100, 0, false) && ShieldDue(60, 100, 0, false) && !ShieldDue(60, 100, 0, true));
    assert(!ShieldDue(31, 100, 1, false) && ShieldDue(30, 100, 1, false) && !ShieldDue(10, 100, 2, false));
    assert(!ShieldDue(0, 100, 0, false));
    assert(ShieldHit(0.0f) == 0 && ShieldHit(0.5f) == 1 && ShieldHit(1.0f) == 1 && ShieldHit(2.0f) == 2);

    assert(Check(0, 3, 0, 10) == Outcome::Won);
    assert(Check(-5, 0, 99, 10) == Outcome::Won); // the knockout counts even on the last faint
    assert(Check(10, 0, 0, 10) == Outcome::Lost);
    assert(Check(10, 2, 10, 10) == Outcome::Lost);
    assert(Check(10, 2, 9, 10) == Outcome::Ongoing);

    assert(ZoneFits({"WATER", "ICE"}, "ICE", "FLYING"));
    assert(ZoneFits({"FLYING"}, "ICE", "FLYING"));
    assert(!ZoneFits({"FIRE"}, "ICE", ""));
    assert(!ZoneFits({}, "ICE", ""));
    std::puts("ok raid rules");
    return 0;
}
