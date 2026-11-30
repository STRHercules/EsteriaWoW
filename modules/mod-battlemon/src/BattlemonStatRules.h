#ifndef BATTLEMON_STAT_RULES_H
#define BATTLEMON_STAT_RULES_H

// Mainline stat-related rules that need no core types, so tests/test_statrules.cpp can compile this alone:
// critical-hit odds, experience, Hidden Power, and the power of moves that scale with a stat.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace BattlemonStatRules
{
// Gen 7+ critical-hit chance is 1 in this number at crit stage 0, 1, 2 and 3 or more.
constexpr uint32_t CritDenominator(int stage)
{
    return stage <= 0 ? 24u : stage == 1 ? 8u : stage == 2 ? 2u : 1u;
}

// Hidden Power's type from the six IVs (HP, Atk, Def, SpA, SpD, Spe order). Returns an index into HP_TYPES.
constexpr char const* HP_TYPES[16] = {"FIGHTING", "FLYING", "POISON", "GROUND", "ROCK", "BUG", "GHOST", "STEEL",
                                      "FIRE", "WATER", "GRASS", "ELECTRIC", "PSYCHIC", "ICE", "DRAGON", "DARK"};

inline char const* HiddenPowerType(uint8_t const (&iv)[6])
{
    uint32_t const bit = 1;
    uint32_t sum = (iv[0] & bit) + 2 * (iv[1] & bit) + 4 * (iv[2] & bit) + 8 * (iv[5] & bit) + 16 * (iv[3] & bit) +
                   32 * (iv[4] & bit);
    return HP_TYPES[sum * 15 / 63];
}

// Experience for one participant (Gen 5+ scaled formula). `share` is how many ways the foe's experience is split.
inline uint32_t ExpGain(uint32_t baseExp, uint32_t foeLevel, uint32_t winnerLevel, uint32_t share, bool trainerFoe,
                        bool traded, float itemMul)
{
    if (!share)
        share = 1;
    double const raw = static_cast<double>(baseExp) * foeLevel / (5.0 * share);
    double const scale = std::pow((2.0 * foeLevel + 10.0) / (foeLevel + winnerLevel + 10.0), 2.5);
    double total = (raw * scale + 1.0) * (trainerFoe ? 1.5 : 1.0) * (traded ? 1.5 : 1.0) * itemMul;
    return total < 1.0 ? 1u : static_cast<uint32_t>(total);
}

// Eruption and Water Spout style: power falls with the user's HP (Dragon Energy too).
inline int32_t PowerFromUserHp(int32_t base, int32_t hp, int32_t maxHp)
{
    int64_t const p = static_cast<int64_t>(base) * std::max(0, hp) / std::max(1, maxHp);
    return static_cast<int32_t>(std::max<int64_t>(1, p));
}

// Flail and Reversal: more power the lower the user's HP.
inline int32_t PowerFlail(int32_t hp, int32_t maxHp)
{
    int64_t const k = 48 * static_cast<int64_t>(std::max(0, hp)) / std::max(1, maxHp);
    return k >= 33 ? 20 : k >= 17 ? 40 : k >= 10 ? 80 : k >= 5 ? 100 : k >= 2 ? 150 : 200;
}

// Crush Grip and Wring Out: up to 120 at full target HP (this engine's version).
inline int32_t PowerFromTargetHp(int32_t hp, int32_t maxHp)
{
    return PowerFromUserHp(120, hp, maxHp);
}

// Stored Power and Power Trip: 20 plus 20 per positive stat stage.
inline int32_t PowerStoredPower(int positiveStages)
{
    return 20 + 20 * std::max(0, positiveStages);
}

// Punishment: 60 plus 20 per positive stage on the target, at most 200.
inline int32_t PowerPunishment(int positiveStages)
{
    return std::min(200, 60 + 20 * std::max(0, positiveStages));
}

inline int32_t PowerElectroBall(uint32_t userSpeed, uint32_t targetSpeed)
{
    uint32_t const t = std::max(1u, targetSpeed);
    uint32_t const ratio = userSpeed / t;
    return ratio >= 4 ? 150 : ratio >= 3 ? 120 : ratio >= 2 ? 80 : ratio >= 1 ? 60 : 40;
}

inline int32_t PowerGyroBall(uint32_t userSpeed, uint32_t targetSpeed)
{
    uint32_t const u = std::max(1u, userSpeed);
    return static_cast<int32_t>(std::min<uint32_t>(150, 25u * targetSpeed / u + 1));
}

// Low Kick and Grass Knot: power from the target's weight in kg.
inline int32_t PowerFromTargetWeight(float kg)
{
    return kg < 10.0f ? 20 : kg < 25.0f ? 40 : kg < 50.0f ? 60 : kg < 100.0f ? 80 : kg < 200.0f ? 100 : 120;
}

// Heavy Slam and Heat Crash: power from how many times heavier the user is than the target.
inline int32_t PowerFromWeightRatio(float userKg, float targetKg)
{
    float const ratio = userKg / (targetKg > 0.1f ? targetKg : 0.1f);
    return ratio >= 5.0f ? 120 : ratio >= 4.0f ? 100 : ratio >= 3.0f ? 80 : ratio >= 2.0f ? 60 : 40;
}

// Return and Frustration: 0-255 friendship becomes 1-102 power.
inline int32_t PowerReturn(uint32_t friendship)
{
    return std::max<int32_t>(1, static_cast<int32_t>(std::min(friendship, 255u) * 10 / 25));
}

inline int32_t PowerFrustration(uint32_t friendship)
{
    return PowerReturn(255 - std::min(friendship, 255u));
}

// Friendship change from a level-up: +5 below 100, +4 below 200, +3 above; a Soothe Bell adds half again.
inline int FriendshipLevelGain(uint32_t friendship, bool soothe)
{
    int const base = friendship < 100 ? 5 : friendship < 200 ? 4 : 3;
    return soothe ? base * 3 / 2 : base;
}

// Vitamins and wings-of-effort items lower it, EV-lowering berries raise it, in the same three bands.
inline int FriendshipVitamin(uint32_t friendship)
{
    return friendship < 100 ? -5 : friendship < 200 ? -5 : -10;
}

inline int FriendshipBerry(uint32_t friendship)
{
    return friendship < 100 ? 10 : friendship < 200 ? 5 : 2;
}

inline uint8_t ClampFriendship(int value)
{
    return static_cast<uint8_t>(std::clamp(value, 0, 255));
}

// How long a Pokerus infection lasts, in seconds: one to four real days, picked by `roll` (any integer).
constexpr uint32_t PokerusSeconds(uint32_t roll)
{
    return (roll % 4 + 1) * 86400u;
}

// A Pokemon with an unexpired infection earns double EVs.
constexpr bool PokerusActive(uint8_t pokerus, uint32_t until, uint32_t now)
{
    return pokerus == 1 && until > now;
}
} // namespace BattlemonStatRules

#endif
