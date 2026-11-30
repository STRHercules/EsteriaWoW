// Standalone check for src/BattlemonEvolution.h. Run via tests/test_evolution.py.
#include "BattlemonEvolution.h"

#include <cstdio>

using namespace BattlemonEvolution;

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
    auto links = Parse("IVYSAUR,Level,16");
    CHECK(links.size() == 1 && links[0].target == "IVYSAUR" && links[0].method == "Level" && links[0].param == "16");
    CHECK(Parse("").empty() && Parse("A,B").empty());
    auto eevee = Parse("VAPOREON,Item,WATERSTONE,ESPEON,HappinessDay,,UMBREON,HappinessNight,,LEAFEON,LocationFlag,MossRock");
    CHECK(eevee.size() == 4 && eevee[1].param.empty() && eevee[3].param == "MossRock");

    Context c;
    c.level = 15;
    CHECK(!Matches(links[0], c, Trigger::LevelUp));
    c.level = 16;
    CHECK(Matches(links[0], c, Trigger::LevelUp) && !Matches(links[0], c, Trigger::Trade));
    c.everstone = true;
    CHECK(!Matches(links[0], c, Trigger::LevelUp));
    c.everstone = false;

    // Eevee: a stone works any time, Espeon/Umbreon need friendship and the right time of day.
    c.usedItem = "WATERSTONE";
    CHECK(First(eevee, c, Trigger::Item) == &eevee[0]);
    c.everstone = true;
    CHECK(First(eevee, c, Trigger::Item) == &eevee[0]); // an Everstone never blocks a stone
    c.everstone = false;
    c.friendship = 100;
    CHECK(First(eevee, c, Trigger::LevelUp) == nullptr);
    c.friendship = 255;
    c.day = true;
    CHECK(First(eevee, c, Trigger::LevelUp) == &eevee[1]);
    c.day = false;
    CHECK(First(eevee, c, Trigger::LevelUp) == &eevee[2]);
    c.flags = {"MossRock"};
    c.friendship = 0;
    CHECK(First(eevee, c, Trigger::LevelUp) == &eevee[3]);

    // Trade, trade with an item, and a trade for a particular species.
    auto trade = Parse("ALAKAZAM,Trade,");
    CHECK(Matches(trade[0], Context(), Trigger::Trade) && !Matches(trade[0], Context(), Trigger::LevelUp));
    auto kings = Parse("POLITOED,TradeItem,KINGSROCK");
    Context t;
    CHECK(!Matches(kings[0], t, Trigger::Trade));
    t.heldItem = "KINGSROCK";
    CHECK(Matches(kings[0], t, Trigger::Trade) && ConsumesHeldItem("TradeItem") && !ConsumesHeldItem("Level"));
    auto shelmet = Parse("ACCELGOR,TradeSpecies,KARRABLAST");
    Context s;
    s.partnerSpecies = "KARRABLAST";
    CHECK(Matches(shelmet[0], s, Trigger::Trade));
    s.partnerSpecies = "PIKACHU";
    CHECK(!Matches(shelmet[0], s, Trigger::Trade));

    // Tyrogue picks by Attack and Defense; Wurmple by its number; gendered methods.
    auto tyrogue = Parse("HITMONLEE,AttackGreater,20,HITMONCHAN,DefenseGreater,20,HITMONTOP,AtkDefEqual,20");
    Context ty;
    ty.level = 20;
    ty.atk = 30;
    ty.def = 20;
    CHECK(First(tyrogue, ty, Trigger::LevelUp) == &tyrogue[0]);
    ty.atk = 20;
    ty.def = 30;
    CHECK(First(tyrogue, ty, Trigger::LevelUp) == &tyrogue[1]);
    ty.def = 20;
    CHECK(First(tyrogue, ty, Trigger::LevelUp) == &tyrogue[2]);
    ty.level = 19;
    CHECK(First(tyrogue, ty, Trigger::LevelUp) == nullptr);
    auto wurmple = Parse("SILCOON,Silcoon,7,CASCOON,Cascoon,7");
    Context w;
    w.level = 7;
    w.personality = 12;
    CHECK(First(wurmple, w, Trigger::LevelUp) == &wurmple[0]);
    w.personality = 17;
    CHECK(First(wurmple, w, Trigger::LevelUp) == &wurmple[1]);
    auto burmy = Parse("WORMADAM,LevelFemale,20,MOTHIM,LevelMale,20");
    Context b;
    b.level = 20;
    b.gender = 'F';
    CHECK(First(burmy, b, Trigger::LevelUp) == &burmy[0]);
    b.gender = 'M';
    CHECK(First(burmy, b, Trigger::LevelUp) == &burmy[1]);

    // Moves, party and held-item methods; Shedinja and None never fire on their own.
    auto lick = Parse("LICKILICKY,HasMove,ROLLOUT");
    Context m;
    CHECK(!Matches(lick[0], m, Trigger::LevelUp));
    m.moves = {"LICK", "ROLLOUT"};
    CHECK(Matches(lick[0], m, Trigger::LevelUp));
    auto mantyke = Parse("MANTINE,HasInParty,REMORAID");
    Context p;
    CHECK(!Matches(mantyke[0], p, Trigger::LevelUp));
    p.partySpecies = {"REMORAID"};
    CHECK(Matches(mantyke[0], p, Trigger::LevelUp));
    auto sneasel = Parse("WEAVILE,NightHoldItem,RAZORCLAW");
    Context n;
    n.heldItem = "RAZORCLAW";
    n.day = true;
    CHECK(!Matches(sneasel[0], n, Trigger::LevelUp));
    n.day = false;
    CHECK(Matches(sneasel[0], n, Trigger::LevelUp));
    CHECK(!Matches(Parse("SHEDINJA,Shedinja,20")[0], Context(), Trigger::LevelUp));
    CHECK(!Matches(Parse("PERRSERKER,None,")[0], Context(), Trigger::LevelUp));
    std::puts("ok");
    return 0;
}
