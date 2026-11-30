#ifndef BATTLEMON_RAID_RULES_H
#define BATTLEMON_RAID_RULES_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

// Legendary raids (src/BattlemonRaid.cpp, src/BattlemonRaidBattle.cpp): the rules that need no server types.
namespace BattlemonRaidRules
{
constexpr int Seats = 4;
constexpr uint32_t MaxBalls = 6;

// Catch tries a seat earns: one, plus up to five more by its share of the damage dealt (0-1).
inline uint32_t RaidBalls(float share)
{
    share = std::clamp(share, 0.0f, 1.0f);
    return std::min<uint32_t>(MaxBalls, 1 + static_cast<uint32_t>(std::ceil(share * 5.0f - 1e-4f)));
}

// Odds of one throw in thousandths: the raid's base percent times the ball's multiplier; a Master Ball always works.
inline uint32_t CatchOdds(uint32_t basePercent, float ballMul, bool master)
{
    if (master)
        return 1000;
    return std::min<uint32_t>(1000, static_cast<uint32_t>(basePercent * 10.0f * std::max(0.0f, ballMul)));
}

// The boss acts twice a round once it is at or below half HP.
inline int BossActions(int32_t hp, int32_t maxHp)
{
    return hp * 2 <= maxHp ? 2 : 1;
}

// The aura flares once, the first time the boss is at or below half HP.
inline bool AuraDue(int32_t hp, int32_t maxHp, bool flared)
{
    return !flared && hp > 0 && hp * 2 <= maxHp;
}

enum class Outcome { Ongoing, Won, Lost };

inline Outcome Check(int32_t bossHp, uint32_t faintsLeft, uint64_t now, uint64_t endsAt)
{
    if (bossHp <= 0)
        return Outcome::Won;
    if (faintsLeft == 0 || now >= endsAt)
        return Outcome::Lost;
    return Outcome::Ongoing;
}

// A zone may host a legendary when its spawn rule lists one of the legendary's types (upper case, "" = none).
inline bool ZoneFits(std::vector<std::string> const& zoneTypes, std::string const& type1, std::string const& type2)
{
    for (std::string const& t : zoneTypes)
        if ((!type1.empty() && t == type1) || (!type2.empty() && t == type2))
            return true;
    return false;
}
}

#endif
