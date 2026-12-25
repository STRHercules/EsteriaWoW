#include "AscendantRules.h"

#include <cstdio>
#include <cstdlib>

using namespace Ascendant;

#define CHECK(expr) do { if (!(expr)) { std::printf("line %d: %s\n", __LINE__, #expr); std::exit(1); } } while (0)

namespace
{
    // The shape every skill uses (data/sql/db-world/esteria_ascendant.sql), ids 1-9 for skill 44
    NodeMap Tree()
    {
        struct Row { uint16_t id, level, req; uint8_t ranks, cost, group; Effect effect; float perRank, base, param; };
        Row const rows[] =
        {
            { 1, 3,  0, 3, 3, 0, EXECUTE, 1, 1, 20 },      { 2, 3,  0, 5, 1, 0, DAMAGE_PCT, 0.3f, 0, 0 },
            { 3, 5,  0, 5, 1, 0, CRIT_PCT, 0.1f, 0, 0 },   { 4, 10, 0, 3, 2, 0, BLEED, 6.5f, 0, 5 },
            { 5, 10, 0, 3, 1, 0, PARRY_PCT, 0.5f, 0, 0 },  { 6, 20, 0, 3, 2, 0, PARRY_PCT, 0.5f, 0, 0 },
            { 7, 20, 0, 3, 2, 0, SUNDER, 1, 0, 10 },       { 8, 75, 6, 1, 8, 1, EXECUTE_COOLDOWN, 0, 12, 0 },
            { 9, 75, 7, 1, 8, 1, SUNDER_SPREAD, 0, 1, 0 },
        };
        NodeMap nodes;
        for (Row const& r : rows)
        {
            Node node;
            node.id = r.id; node.skill = 44; node.reqLevel = r.level; node.reqNode = r.req; node.maxRank = r.ranks;
            node.cost = r.cost; node.group = r.group; node.effect = r.effect; node.perRank = r.perRank;
            node.base = r.base; node.param = r.param;
            nodes[r.id] = node;
        }
        return nodes;
    }

    void Curves()
    {
        Curve curve;
        curve.Set(100.0f, 1.25f, 100);
        // plan section 5
        CHECK(curve.Total(1) == 0);
        CHECK(curve.Total(3) == 338);
        CHECK(curve.Total(10) == 7029);
        CHECK(curve.Total(50) == 288834);
        CHECK(curve.Total(100) == 1389672);
        CHECK(curve.Total(1000) == 29850372);
        CHECK(curve.Level(0) == 1);
        for (uint32_t level : { 2u, 3u, 99u, 100u, 101u, 102u, 250u, 1000u })
        {
            CHECK(curve.Level(curve.Total(level)) == level);
            CHECK(curve.Level(curve.Total(level) - 1) == level - 1);
        }
    }

    void Buying()
    {
        NodeMap const nodes = Tree();
        std::vector<Milestone> const milestones = { { 1, 1, "" }, { 3, 2, "" }, { 5, 5, "" }, { 10, 4, "" },
            { 15, 3, "" }, { 20, 4, "" }, { 25, 3, "" }, { 30, 3, "" }, { 40, 3, "" }, { 50, 4, "" }, { 60, 3, "" },
            { 75, 5, "" }, { 100, 5, "" }, { 250, 0, "" } };
        CHECK(Points(milestones, 1) == 1);
        CHECK(Points(milestones, 4) == 3);
        CHECK(Points(milestones, 100) == 45);
        CHECK(Points(milestones, 1000) == 45);

        RankMap ranks;
        CHECK(CanBuy(nodes, ranks, 99, 1, 100, 45) == RESULT_NO_NODE);
        CHECK(CanBuy(nodes, ranks, 1, 1, 2, 45) == RESULT_LEVEL);
        CHECK(CanBuy(nodes, ranks, 1, 1, 3, 2) == RESULT_POINTS);
        CHECK(CanBuy(nodes, ranks, 1, 1, 3, 3) == RESULT_OK);
        CHECK(CanBuy(nodes, ranks, 1, 2, 3, 45) == RESULT_WRONG_RANK);     // no skipping
        ranks[1] = 1;
        CHECK(CanBuy(nodes, ranks, 1, 1, 100, 45) == RESULT_WRONG_RANK);   // the same request twice buys once
        ranks[1] = 3;
        CHECK(CanBuy(nodes, ranks, 1, 4, 100, 45) == RESULT_MAX_RANK);

        ranks[6] = 2;
        CHECK(CanBuy(nodes, ranks, 8, 1, 100, 45) == RESULT_NEEDS_NODE);
        ranks[6] = 3;
        ranks[7] = 3;
        CHECK(CanBuy(nodes, ranks, 8, 1, 74, 45) == RESULT_LEVEL);
        CHECK(CanBuy(nodes, ranks, 8, 1, 100, 45) == RESULT_OK);
        ranks[8] = 1;
        CHECK(CanBuy(nodes, ranks, 9, 1, 100, 45) == RESULT_EXCLUSIVE);
        CHECK(Spent(nodes, ranks, 44) == 9 + 6 + 6 + 8);
        CHECK(Spent(nodes, ranks, 43) == 0);

        // the whole tree with one capstone costs 48, three more than anyone has
        ranks = { { 1, 3 }, { 2, 5 }, { 3, 5 }, { 4, 3 }, { 5, 3 }, { 6, 3 }, { 7, 3 }, { 8, 1 } };
        CHECK(Spent(nodes, ranks, 44) == 48);
        CHECK(!TreeValid(nodes, ranks, 44, 100, 45));
        ranks.erase(5);
        CHECK(TreeValid(nodes, ranks, 44, 100, 45));
        CHECK(!TreeValid(nodes, ranks, 44, 60, 45));
        ranks[6] = 2;                                                      // its capstone lost its base
        CHECK(!TreeValid(nodes, ranks, 44, 100, 45));
    }

    void Effects()
    {
        NodeMap const nodes = Tree();
        FxTable const fx = BuildFx(nodes, { { 1, 2 }, { 5, 3 }, { 6, 1 }, { 777, 1 } }, 44);
        CHECK(fx[EXECUTE].on && fx[EXECUTE].amount == 3.0f && fx[EXECUTE].param == 20.0f);
        CHECK(fx[PARRY_PCT].amount == 2.0f);                               // two nodes with one effect add up
        CHECK(!fx[BLEED].on);
        CHECK(!BuildFx(nodes, { { 1, 2 } }, 43)[EXECUTE].on);              // another skill's tree
        for (uint8_t i = 0; i < MAX_EFFECT; ++i)
        {
            CHECK(!EFFECT_NAMES[i].empty());
            CHECK(EffectByName(EFFECT_NAMES[i]) == i);
        }
        CHECK(EffectByName("nonsense") == MAX_EFFECT);
    }

    void Earning()
    {
        CHECK(SoftCap(0, 100, 25000, 25) == 100);
        CHECK(SoftCap(24950, 100, 25000, 25) == 50 + 12);
        CHECK(SoftCap(30000, 100, 25000, 25) == 25);
        CHECK(SoftCap(30000, 100, 0, 25) == 100);

        CHECK(GatherXp(60, 299) == 0 && GatherXp(60, 300) == 18 && GatherXp(60, 350) == 36 && GatherXp(60, 400) == 60);
        CHECK(CraftXp(299, 1) == 0 && CraftXp(300, 1) == 15 && CraftXp(425, 10) == 60 && CraftXp(425, 11) == 20);
        CHECK(CraftXp(425, 50) == 20 && CraftXp(425, 51) == 5);

        CHECK(KillShare(0, 0, 1, 100) == 0.0f);
        CHECK(KillShare(100, 100, 1, 100) == 1.0f);                        // solo kill
        CHECK(KillShare(10, 10, 5, 100) == 1.0f);                          // half a fair share of five pays in full
        CHECK(std::abs(KillShare(1, 1, 5, 100) - 0.1f) < 0.001f);          // a follower's scratch does not
        CHECK(std::abs(KillShare(25, 100, 1, 100) - 0.25f) < 0.001f);      // swapped weapon: only its part
        CHECK(KillShare(10, 10, 1, 0) == 0.0f);

        CHECK(LockXp(60, 299) == 0 && LockXp(60, 300) == 30 && LockXp(15, 400) == 15);

        // Masterwork: strength 4, agility 3, stamina 7, attack power 38
        auto any = [](uint32_t) { return true; };
        StatLine line = MasterworkLine({ { 7, 150 }, { 4, 100 }, { 32, 50 } }, 3.0f, any);
        CHECK(line.stat == 4 && line.value == 8);                       // 3% of 100 + 50 + 100
        line = MasterworkLine({ { 7, 90 } }, 5.0f, any);
        CHECK(line.stat == 7 && line.value == 5);                       // stamina only when alone, 5% of its own value
        line = MasterworkLine({ { 38, 100 }, { 3, 40 } }, 3.0f, any);
        CHECK(line.stat == 38 && line.value == 5);                      // attack power is worth half
        line = MasterworkLine({ { 48, 100 }, { 3, 4 } }, 3.0f, [](uint32_t stat) { return stat != 48; });
        CHECK(line.stat == 3 && line.value == 3);
        CHECK(!MasterworkLine({}, 3.0f, any).value && !MasterworkLine({ { 4, -5 } }, 3.0f, any).value);
        CHECK(MasterworkLine({ { 4, 4 } }, 3.0f, any).value == 1);      // never nothing

        // rewards: milestone items once, a cache (9) every 25 levels past 100
        std::vector<Milestone> const gifts = { { 50, 0, "", "", 9 }, { 100, 5, "" }, { 250, 0, "", "", 8 } };
        CHECK(Rewards(gifts, 1, 49, 9).empty() && Rewards(gifts, 50, 124, 9).empty());
        CHECK(Rewards(gifts, 49, 50, 9).size() == 1 && Rewards(gifts, 124, 125, 9).size() == 1);
        CHECK(Rewards(gifts, 125, 125, 9).empty() && Rewards(gifts, 200, 150, 9).empty());
        CHECK(Rewards(gifts, 0, 250, 9).size() == 8);                   // 50, 250 and six caches
        CHECK(Rewards(gifts, 249, 250, 9) == (std::vector<uint32_t>{ 8, 9 }));
        CHECK(Rewards(gifts, 0, 1000, 0).size() == 2);                  // without the cache item

        CHECK(BlockShare(0) == 0.0f && BlockShare(3) == 1.0f && BlockShare(50) == 1.0f);

        CHECK(RespecGold(false, 0, 10, 1000) == 0);
        CHECK(RespecGold(true, 0, 10, 1000) == 10 && RespecGold(true, 3, 10, 1000) == 80);
        CHECK(RespecGold(true, 40, 10, 1000) == 1000);
        CHECK(RecentRespecs(3, 100, 100, 7) == 3 && RecentRespecs(3, 100, 114, 7) == 1);
        CHECK(RecentRespecs(3, 100, 500, 7) == 0 && RecentRespecs(3, 100, 90, 7) == 3);
    }
}

int main()
{
    Curves();
    Buying();
    Effects();
    Earning();
    std::puts("AscendantRules: all checks passed");
}
