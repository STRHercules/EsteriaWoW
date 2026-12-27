// g++ -std=c++20 bot_stat_points_test.cpp && ./a.out
#include "../src/BotStatPoints.h"

#include <cassert>

using namespace ClasslessWildcard;

int main()
{
    for (uint32_t id = 1; id <= 13; ++id)
    {
        StatPoints const shares = ArchetypeStatShares(id);
        assert(shares[0] + shares[1] + shares[2] + shares[3] + shares[4] == 100);
        assert(SpreadStatPoints({}, shares, 100) == shares);
    }
    assert(ArchetypeStatShares(99) == StatPoints{});

    // One point at a time ends where one big spend does.
    StatPoints const tank = ArchetypeStatShares(12);
    StatPoints slow{};
    for (int i = 0; i < 100; ++i)
        slow = SpreadStatPoints(slow, tank, 1);
    assert(slow == tank);

    // Points set by hand never come back out.
    assert((SpreadStatPoints({ 0, 0, 0, 0, 38 }, tank, 2) == StatPoints{ 0, 0, 2, 0, 38 }));
    // No shares: nothing is spent.
    assert((SpreadStatPoints({ 1, 2, 3, 4, 5 }, {}, 50) == StatPoints{ 1, 2, 3, 4, 5 }));
}
