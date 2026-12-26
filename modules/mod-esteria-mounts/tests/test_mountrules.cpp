// Build and run with tests/test_mountrules.py.
#include "AscendantRules.h"
#include "MountRules.h"

#include <cstdio>
#include <cstdlib>
#include <string>

#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

using namespace MountBonds;

int main()
{
    // ranks open at 10, 50 and 100, and speed never grows past the last one
    CHECK(RIDING_RANKS[RankOf(0)].flight == 0 && RIDING_RANKS[RankOf(9)].flight == 0);
    CHECK(RIDING_RANKS[RankOf(10)].flight == 310 && RIDING_RANKS[RankOf(49)].flight == 310);
    CHECK(RIDING_RANKS[RankOf(50)].flight == 380 && RIDING_RANKS[RankOf(99)].flight == 380);
    CHECK(RIDING_RANKS[RankOf(100)].flight == 420 && RIDING_RANKS[RankOf(100000)].flight == 420);

    // points
    CHECK(BondPoints(1) == 0 && BondPoints(2) == 1 && BondPoints(30) == 15 && BondPoints(31) == 15);
    Ascendant::Curve curve;
    curve.Set(100.0f, 1.25f, MAX_BOND_LEVEL);
    double const hours = double(curve.Total(MAX_BOND_LEVEL)) / XP_PER_TRIP * Travel::TRIP_SECONDS / 3600.0;
    CHECK(hours > 14.0 && hours < 17.0);

    auto trips = [](Travel& travel, int seconds, float step, auto path)
    {
        int count = 0;
        for (int i = 0; i < seconds; ++i)
        {
            auto [x, y] = path(i * step);
            travel.Step(0, x, y, 0.0f);
            count += travel.TakeTrip();
        }
        return count;
    };
    struct Point { float x, y; };
    auto straight = [](float d) { return Point{ d, 0.0f }; };
    auto still = [](float) { return Point{ 5.0f, 5.0f }; };
    auto circle = [](float d) { return Point{ 30.0f * std::cos(d / 30.0f), 30.0f * std::sin(d / 30.0f) }; };

    // the first second only finds out where the rider is
    { Travel t; CHECK(trips(t, 501, 14.0f, straight) == 100); }
    { Travel t; CHECK(trips(t, 501, 80.0f, straight) == 100); }         // skyriding earns no more
    { Travel t; CHECK(trips(t, 501, 14.0f, still) == 0); }
    { Travel t; CHECK(trips(t, 501, 2.0f, straight) == 0); }            // creeping
    { Travel t; CHECK(trips(t, 501, 500.0f, straight) == 0); }          // teleports
    { Travel t; CHECK(trips(t, 590, 14.0f, circle) <= 4 * 4); }         // four squares, 20 seconds each
    { Travel t; trips(t, 590, 14.0f, circle); CHECK(trips(t, 590, 14.0f, circle) > 0); }    // and again later
    {
        Travel t;                                                       // a pause is no jump
        t.Step(0, 0.0f, 0.0f, 0.0f);
        t.Pause();
        CHECK(!t.Step(0, 50.0f, 0.0f, 0.0f) && t.Step(0, 64.0f, 0.0f, 0.0f));
        CHECK(!t.Step(1, 78.0f, 0.0f, 0.0f));                           // another map
    }

    CHECK(ValidName("") && ValidName("Ol' Smoky Jr.") && ValidName("Bucephalus") && ValidName("Zo\xC3\xAB"));
    CHECK(ValidName(std::string(24, 'a')) && !ValidName(std::string(25, 'a')));
    CHECK(!ValidName(" a") && !ValidName("a ") && !ValidName("a  b") && !ValidName(" "));
    CHECK(!ValidName("|cffff0000Red") && !ValidName("a\tb") && !ValidName("a\nb") && !ValidName("x;DROP"));
    std::puts("MountRules: all checks passed");
    return 0;
}
