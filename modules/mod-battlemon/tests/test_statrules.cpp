// Standalone check for src/BattlemonStatRules.h. Run via tests/test_statrules.py.
#include "BattlemonStatRules.h"

#include <cstdio>
#include <cstring>

using namespace BattlemonStatRules;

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
    // Gen 7+ crit odds.
    CHECK(CritDenominator(0) == 24 && CritDenominator(1) == 8 && CritDenominator(2) == 2 && CritDenominator(3) == 1);
    CHECK(CritDenominator(7) == 1 && CritDenominator(-1) == 24);

    // Hidden Power: all-odd IVs is Dark, all-even is Fighting; the documented 30/31 example is Ice-free.
    uint8_t odd[6] = {31, 31, 31, 31, 31, 31};
    uint8_t even[6] = {30, 30, 30, 30, 30, 30};
    CHECK(std::strcmp(HiddenPowerType(odd), "DARK") == 0);
    CHECK(std::strcmp(HiddenPowerType(even), "FIGHTING") == 0);
    uint8_t flying[6] = {31, 30, 30, 30, 30, 30}; // HP odd only: sum 1 -> 1*15/63 = 0 -> Fighting
    CHECK(std::strcmp(HiddenPowerType(flying), "FIGHTING") == 0);
    uint8_t ice[6] = {30, 31, 30, 31, 31, 31};    // a=0,b=1,c=0,d(spe)=1,e(spa)=1,f(spd)=1 -> 2+8+16+32=58 -> 13 Ice
    CHECK(std::strcmp(HiddenPowerType(ice), "ICE") == 0);

    // Experience: a same-level foe, base 64, split one way, wild: floor((64*10/5)*1 + 1) = 129.
    CHECK(ExpGain(64, 10, 10, 1, false, false, 1.0f) == 129);
    CHECK(ExpGain(64, 10, 10, 2, false, false, 1.0f) == 65);                 // halved by sharing
    CHECK(ExpGain(64, 10, 10, 1, true, false, 1.0f) == 193);                  // trainer foe x1.5
    CHECK(ExpGain(64, 10, 10, 1, false, true, 1.5f) == 290);                  // traded x1.5 and Lucky Egg x1.5
    CHECK(ExpGain(64, 5, 50, 1, false, false, 1.0f) < ExpGain(64, 50, 5, 1, false, false, 1.0f)); // underlevel foe pays less
    CHECK(ExpGain(0, 1, 100, 1, false, false, 1.0f) >= 1);

    // Variable-power moves.
    CHECK(PowerFromUserHp(150, 100, 100) == 150 && PowerFromUserHp(150, 50, 100) == 75 && PowerFromUserHp(150, 0, 100) == 1);
    CHECK(PowerFlail(100, 100) == 20 && PowerFlail(1, 100) == 200 && PowerFlail(20, 100) == 100);
    CHECK(PowerStoredPower(0) == 20 && PowerStoredPower(3) == 80 && PowerStoredPower(-4) == 20);
    CHECK(PowerPunishment(0) == 60 && PowerPunishment(20) == 200);
    CHECK(PowerElectroBall(200, 50) == 150 && PowerElectroBall(100, 50) == 80 && PowerElectroBall(50, 100) == 40);
    CHECK(PowerGyroBall(50, 100) == 51 && PowerGyroBall(1, 1000) == 150);

    // Weight moves.
    CHECK(PowerFromTargetWeight(5.0f) == 20 && PowerFromTargetWeight(24.9f) == 40 && PowerFromTargetWeight(60.0f) == 80);
    CHECK(PowerFromTargetWeight(460.0f) == 120);
    CHECK(PowerFromWeightRatio(100.0f, 10.0f) == 120 && PowerFromWeightRatio(100.0f, 40.0f) == 60 &&
          PowerFromWeightRatio(10.0f, 100.0f) == 40);

    // Friendship: Return peaks at 102, Frustration mirrors it; level-ups and items move it in bands.
    CHECK(PowerReturn(255) == 102 && PowerReturn(0) == 1 && PowerFrustration(0) == 102 && PowerFrustration(255) == 1);
    CHECK(FriendshipLevelGain(50, false) == 5 && FriendshipLevelGain(150, false) == 4 && FriendshipLevelGain(250, false) == 3);
    CHECK(FriendshipLevelGain(50, true) == 7);
    CHECK(FriendshipVitamin(50) == -5 && FriendshipVitamin(220) == -10 && FriendshipBerry(50) == 10 && FriendshipBerry(250) == 2);
    CHECK(ClampFriendship(300) == 255 && ClampFriendship(-4) == 0);

    // Pokerus lasts one to four days and only counts while unexpired.
    CHECK(PokerusSeconds(0) == 86400 && PokerusSeconds(3) == 4 * 86400 && PokerusSeconds(7) == 4 * 86400);
    CHECK(PokerusActive(1, 100, 50) && !PokerusActive(1, 100, 100) && !PokerusActive(2, 100, 50) && !PokerusActive(0, 100, 50));
    std::puts("ok");
    return 0;
}
