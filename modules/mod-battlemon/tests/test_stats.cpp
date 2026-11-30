// Standalone check for src/BattlemonStats.h. Build and run:
// Run via tests/test_stats.py, which compiles and runs it.
#include "BattlemonStats.h"

#include <cstdio>
#include <cstdlib>

using namespace BattlemonStats;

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
    // Default Individual must equal the old fixed formula, so existing rows keep their stats.
    Individual legacy;
    // Old code: (2*80+31)*50/100 = 95, then +50+10 for HP and +5 for other stats.
    CHECK(Calc(80, 50, legacy, Stat::HP) == 155);
    CHECK(Calc(80, 50, legacy, Stat::ATK) == 100);

    // Bulbasaur-style reference (Gen 3+ formula): base 45 HP, L50, IV 31, EV 0 -> 120.
    CHECK(Calc(45, 50, legacy, Stat::HP) == 120);

    // base 130 Atk, L78, Adamant, IV 31, EV 252: core (260+31+63)*78/100 = 276, (276+5)*1.1 = 309.
    Individual g;
    g.nature = 3; // Adamant: +Atk -SpA
    g.ev[Stat::ATK] = 252;
    CHECK(Calc(130, 78, g, Stat::ATK) == 309);
    CHECK(NatureMod(3, Stat::ATK) == 110);
    CHECK(NatureMod(3, Stat::SPA) == 90);
    CHECK(NatureMod(3, Stat::SPE) == 100);
    CHECK(NatureMod(3, Stat::HP) == 100);
    for (int n : {0, 6, 12, 18, 24}) // the five neutral natures
        for (uint8_t s = 0; s < Stat::COUNT; ++s)
            CHECK(NatureMod(static_cast<uint8_t>(n), s) == 100);

    // EV caps: 252 per stat, 510 total.
    Individual e;
    CHECK(AddEv(e, Stat::ATK, 300) == 252);
    CHECK(AddEv(e, Stat::ATK, 1) == 0);
    CHECK(AddEv(e, Stat::DEF, 252) == 252);
    CHECK(AddEv(e, Stat::SPE, 252) == 6); // 510 - 504
    CHECK(AddEv(e, Stat::HP, 1) == 0);

    // Vitamins, feathers and the lowering berries.
    Individual v;
    CHECK(ApplyEvItem(v, *FindEvItem("PROTEIN")) == 10 && v.ev[Stat::ATK] == 10);
    CHECK(ApplyEvItem(v, *FindEvItem("MUSCLEFEATHER")) == 1 && v.ev[Stat::ATK] == 11);
    CHECK(ApplyEvItem(v, *FindEvItem("KELPSYBERRY")) == -10 && v.ev[Stat::ATK] == 1);
    CHECK(ApplyEvItem(v, *FindEvItem("KELPSYBERRY")) == -1 && ApplyEvItem(v, *FindEvItem("KELPSYBERRY")) == 0);
    CHECK(ApplyEvItem(e, *FindEvItem("PROTEIN")) == 0 && FindEvItem("POTION") == nullptr);

    // Shedinja has one HP at any level and EV; mints and candies.
    Individual sh;
    sh.ev[Stat::HP] = 252;
    CHECK(Calc(1, 100, sh, Stat::HP) == 1 && Calc(1, 1, Individual(), Stat::HP) == 1);
    CHECK(MintNature("ADAMANTMINT") == 3 && MintNature("SERIOUSMINT") == 12 && MintNature("POTION") == -1);
    CHECK(CandyExp("EXPCANDYXL") == 30000 && CandyExp("RARECANDY") == 0);

    // Hyper Training counts a stat as a 31 IV without changing the stored one.
    Individual ht;
    for (uint8_t& iv : ht.iv)
        iv = 0;
    uint32_t const plain = Calc(100, 100, ht, Stat::ATK);
    ht.hyper = 1u << Stat::ATK;
    CHECK(Calc(100, 100, ht, Stat::ATK) == plain + 31);
    CHECK(Calc(100, 100, ht, Stat::DEF) == Calc(100, 100, Individual{}, Stat::DEF) - 31 && ht.iv[Stat::ATK] == 0);
    CHECK(EffectiveIv(ht, Stat::ATK) == 31 && EffectiveIv(ht, Stat::SPE) == 0);

    // Size: two rolls added (0-255), height x0.8-1.2, weight follows height with its own +-10%.
    CHECK(RollSize([](uint32_t lo, uint32_t) { return lo; }) == 0);
    CHECK(RollSize([](uint32_t, uint32_t hi) { return hi; }) == 255);
    Individual size;
    size.heightScalar = 0;
    size.weightScalar = 0;
    CHECK(HeightMul(size) == 0.8f && WeightMul(size) > 0.719f && WeightMul(size) < 0.721f);
    size.heightScalar = 255;
    size.weightScalar = 255;
    CHECK(HeightMul(size) > 1.199f && HeightMul(size) < 1.201f && WeightMul(size) > 1.319f && WeightMul(size) < 1.321f);
    CHECK(HeightMul(Individual{}) > 0.99f && HeightMul(Individual{}) < 1.01f);
    std::puts("ok");
    return 0;
}
