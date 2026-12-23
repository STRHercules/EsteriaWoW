// Standalone check for src/BattlemonDoublesRules.h. Run via tests/test_doubles.py.
#include "BattlemonDoublesRules.h"

#include <cstdio>

using namespace BattlemonDoublesRules;

#define CHECK(x)                                                    \
    do                                                              \
    {                                                               \
        if (!(x))                                                   \
        {                                                           \
            std::printf("FAIL line %d: %s\n", __LINE__, #x);        \
            return 1;                                               \
        }                                                           \
    } while (0)

int main()
{
    auto first = [](int) { return 0; };
    auto last = [](int n) { return n - 1; };

    CHECK(AimOf("User") == Aim::Self && AimOf("NearOther") == Aim::Chosen && AimOf("Other") == Aim::Chosen);
    CHECK(AimOf("AllNearFoes") == Aim::AllFoes && AimOf("AllNearOthers") == Aim::AllOthers && AimOf("BothSides") == Aim::Field);
    CHECK(AimOf("FoeSide") == Aim::Field && AimOf("None") == Aim::Field && AimOf("NearAlly") == Aim::Ally);
    CHECK(NeedsTarget(Aim::Chosen) && !NeedsTarget(Aim::AllFoes) && !NeedsTarget(Aim::Self));

    // Slot 0 (side 0, position 0): the ally is 1, the foes are 2 and 3.
    CHECK(AllyOf(0) == 1 && AllyOf(3) == 2 && FoeSlot(0, 0) == 2 && FoeSlot(0, 1) == 3 && FoeSlot(3, 0) == 0);
    CHECK(SideOf(0) == 0 && SideOf(3) == 1);

    Pick p = Targets(Aim::Chosen, 0, 3, 0xF, first);
    CHECK(p.count == 1 && p.slots[0] == 3);
    p = Targets(Aim::Chosen, 0, 1, 0xF, first); // the ally can be picked
    CHECK(p.count == 1 && p.slots[0] == 1);
    p = Targets(Aim::Chosen, 0, 3, 0x7, first); // the picked foe fainted: the other foe takes it
    CHECK(p.count == 1 && p.slots[0] == 2);
    p = Targets(Aim::Chosen, 0, 3, 0x3, first); // both foes down: nothing to hit
    CHECK(p.count == 0);
    p = Targets(Aim::Chosen, 0, 1, 0xD, first); // the ally fainted: it fails
    CHECK(p.count == 0);
    p = Targets(Aim::Chosen, 0, -1, 0xF, last); // no choice: a random foe
    CHECK(p.count == 1 && p.slots[0] == 3);

    p = Targets(Aim::AllFoes, 0, -1, 0xF, first);
    CHECK(p.count == 2 && p.slots[0] == 2 && p.slots[1] == 3);
    p = Targets(Aim::AllFoes, 0, -1, 0xB, first);
    CHECK(p.count == 1 && p.slots[0] == 3);
    p = Targets(Aim::AllOthers, 2, -1, 0xF, first); // Earthquake from slot 2 hits 0, 1 and its own ally 3
    CHECK(p.count == 3 && p.slots[0] == 0 && p.slots[1] == 1 && p.slots[2] == 3);
    p = Targets(Aim::UserAndAlly, 1, -1, 0xF, first);
    CHECK(p.count == 2 && p.slots[0] == 1 && p.slots[1] == 0);
    p = Targets(Aim::Self, 2, -1, 0xF, first);
    CHECK(p.count == 1 && p.slots[0] == 2);
    p = Targets(Aim::Ally, 0, -1, 0x1, first);
    CHECK(p.count == 0);
    p = Targets(Aim::Field, 1, -1, 0xF, first);
    CHECK(p.count == 1 && p.slots[0] == 2);
    p = Targets(Aim::AllBattlers, 0, -1, 0xE, first);
    CHECK(p.count == 3);
    p = Targets(Aim::ChosenOrSelf, 0, -1, 0xF, first);
    CHECK(p.count == 1 && p.slots[0] == 0);

    CHECK(SpreadMul(1) == 1.0f && SpreadMul(2) == 0.75f);

    OrderKey sw{1, 0, 10, 0}, quick{0, 1, 5, 0}, fast{0, 0, 100, 0}, slow{0, 0, 50, 0}, tie1{0, 0, 50, 1};
    CHECK(Before(sw, quick) && Before(quick, fast) && Before(fast, slow) && !Before(slow, fast) && Before(tie1, slow));
    CHECK(IsSecondPick("DACTION\t7\t2\tMOVE\t1\t2") && !IsSecondPick("DACTION\t7\t1\tMOVE\t1\t2"));
    CHECK(!IsSecondPick("ACTION\t7\t2\t1") && !IsSecondPick("DACTION") && !IsSecondPick(""));
    std::puts("ok");
    return 0;
}
