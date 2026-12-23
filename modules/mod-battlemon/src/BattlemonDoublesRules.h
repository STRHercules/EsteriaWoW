#ifndef BATTLEMON_DOUBLES_RULES_H
#define BATTLEMON_DOUBLES_RULES_H

// Targeting and turn order for double battles, free of core types so tests/test_doubles.cpp can compile it alone.
// The four battlers on the field are numbered slot = side * 2 + position (side 0 the first team, position 0 or 1).

#include <cstdint>
#include <sstream>
#include <string>

namespace BattlemonDoublesRules
{
// The addon sends both picks of a round in one go, so position 2 must not count against position 1's send limit.
inline bool IsSecondPick(std::string const& message)
{
    std::istringstream in(message);
    std::string command;
    uint32_t revision = 0, position = 0;
    return in >> command >> revision >> position && command == "DACTION" && position == 2;
}

// What a move's target text (battlemon_moves.target) means in a double battle.
enum class Aim : uint8_t
{
    Self,        // User
    Chosen,      // NearOther, Other, NearFoe: one battler the player picks (a foe or the ally)
    ChosenOrSelf,// UserOrNearAlly
    Ally,        // NearAlly
    AllFoes,     // AllNearFoes: spread
    AllOthers,   // AllNearOthers: spread, the ally too
    AllBattlers, // AllBattlers
    UserAndAlly, // UserAndAllies
    AllAllies,   // AllAllies
    RandomFoe,   // RandomNearFoe
    Field        // BothSides, FoeSide, UserSide, None: acts on a side or the field, not on one battler
};

inline Aim AimOf(std::string const& target)
{
    if (target == "User")
        return Aim::Self;
    if (target == "NearOther" || target == "Other" || target == "NearFoe")
        return Aim::Chosen;
    if (target == "UserOrNearAlly")
        return Aim::ChosenOrSelf;
    if (target == "NearAlly")
        return Aim::Ally;
    if (target == "AllNearFoes")
        return Aim::AllFoes;
    if (target == "AllNearOthers")
        return Aim::AllOthers;
    if (target == "AllBattlers")
        return Aim::AllBattlers;
    if (target == "UserAndAllies")
        return Aim::UserAndAlly;
    if (target == "AllAllies")
        return Aim::AllAllies;
    if (target == "RandomNearFoe")
        return Aim::RandomFoe;
    return Aim::Field;
}

inline int SideOf(int slot) { return slot / 2; }
inline int AllyOf(int slot) { return slot ^ 1; }
inline int FoeSlot(int slot, int which) { return (1 - slot / 2) * 2 + which; }

// A move needs the player to pick a target when it can hit one chosen battler.
inline bool NeedsTarget(Aim aim) { return aim == Aim::Chosen || aim == Aim::ChosenOrSelf || aim == Aim::Ally; }

struct Pick
{
    int slots[4] = {-1, -1, -1, -1};
    int count = 0;
    void add(int slot) { slots[count++] = slot; }
};

// The battlers a move used by `user` hits. `chosen` is the slot the player picked (-1 for none); alive has bit n set
// when slot n holds a battler that can still be hit. `roll(n)` returns a number below n. A chosen battler that has
// fainted is replaced by the other foe, as in the games; a move with nothing left to hit returns an empty Pick.
template <class Roll>
Pick Targets(Aim aim, int user, int chosen, unsigned alive, Roll roll)
{
    auto live = [&](int slot) { return slot >= 0 && slot < 4 && (alive >> slot & 1); };
    Pick pick;
    int const foeA = FoeSlot(user, 0);
    int const foeB = FoeSlot(user, 1);
    auto randomFoe = [&]() -> int {
        bool const a = live(foeA);
        bool const b = live(foeB);
        if (a && b)
            return roll(2) == 0 ? foeA : foeB;
        return a ? foeA : b ? foeB : -1;
    };
    switch (aim)
    {
        case Aim::Self:
            pick.add(user);
            break;
        case Aim::Chosen:
        {
            int target = chosen;
            if (target == user || !live(target))
            {
                if (target >= 0 && target != user && SideOf(target) == SideOf(user)) // the ally is gone: the move fails
                    break;
                int const other = target >= 0 && SideOf(target) != SideOf(user) ? (target == foeA ? foeB : foeA) : -1;
                target = live(other) ? other : randomFoe();
            }
            if (target >= 0)
                pick.add(target);
            break;
        }
        case Aim::ChosenOrSelf:
            pick.add(live(chosen) ? chosen : user);
            break;
        case Aim::Ally:
            if (live(AllyOf(user)))
                pick.add(AllyOf(user));
            break;
        case Aim::AllFoes:
            if (live(foeA))
                pick.add(foeA);
            if (live(foeB))
                pick.add(foeB);
            break;
        case Aim::AllOthers:
            if (live(foeA))
                pick.add(foeA);
            if (live(foeB))
                pick.add(foeB);
            if (live(AllyOf(user)))
                pick.add(AllyOf(user));
            break;
        case Aim::AllBattlers:
            for (int slot = 0; slot < 4; ++slot)
                if (live(slot))
                    pick.add(slot);
            break;
        case Aim::UserAndAlly:
            pick.add(user);
            if (live(AllyOf(user)))
                pick.add(AllyOf(user));
            break;
        case Aim::AllAllies:
            if (live(AllyOf(user)))
                pick.add(AllyOf(user));
            break;
        case Aim::RandomFoe:
        {
            int const foe = randomFoe();
            if (foe >= 0)
                pick.add(foe);
            break;
        }
        case Aim::Field:
        {
            int const foe = randomFoe();
            pick.add(foe >= 0 ? foe : user); // side effects are applied through one foe
            break;
        }
    }
    return pick;
}

// A move that hits more than one battler does 3/4 damage to each.
inline float SpreadMul(int targetCount) { return targetCount > 1 ? 0.75f : 1.0f; }

// Turn order key: a switch comes first, then higher priority, then higher speed (Trick Room already reversed by the
// caller), then the tie-break.
struct OrderKey
{
    int bracket = 0; // 1 switches, 0 moves
    int priority = 0;
    uint32_t speed = 0;
    uint32_t tie = 0;
};

inline bool Before(OrderKey const& a, OrderKey const& b)
{
    if (a.bracket != b.bracket)
        return a.bracket > b.bracket;
    if (a.priority != b.priority)
        return a.priority > b.priority;
    if (a.speed != b.speed)
        return a.speed > b.speed;
    return a.tie > b.tie;
}
} // namespace BattlemonDoublesRules

#endif
