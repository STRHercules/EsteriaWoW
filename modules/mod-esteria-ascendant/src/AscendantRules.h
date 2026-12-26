#ifndef ESTERIA_ASCENDANT_RULES_H
#define ESTERIA_ASCENDANT_RULES_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

// The numbers of Ascendant Skills with no server types in them, so tests/test_ascendantrules.cpp can check them alone.
namespace Ascendant
{
    enum Kind : uint8_t { KIND_WEAPON = 0, KIND_GATHERING = 1, KIND_CRAFTING = 2, KIND_RIDING = 3, MAX_KIND };

    // What a node does. Names match ascendant_node.effect_key, in this order.
    enum Effect : uint8_t
    {
        DAMAGE_PCT, CRIT_PCT, HIT_PCT, PARRY_PCT,
        EXECUTE, EXECUTE_WINDOW, EXECUTE_COOLDOWN, BLEED, SUNDER, SUNDER_SPREAD,
        STRIKE, RIPOSTE, SLOW_AFTER, TEMPO, LONGER,
        PIERCE, PIERCE_SECOND, RANGE, DISTANCE_PCT, OPENER_PCT, SLOW,
        KILL_CLEAVE, MOMENTUM, MOMENTUM_SWEEP, MOMENTUM_GUARD, STAGGER, WEAKEN, GUARD_PCT, GUARD_AFTER, PUSHBACK,
        KNOCKDOWN, DODGE_PCT, VENOM, VENOM_SPREAD, BEHIND_PCT, COMBO, COMBO_COUNT, SPEED_AFTER, DODGE_TEMPO,
        FOCUS, MANA_RETURN, LOW_SHIELD, OPENER_SWEEP, DISARM, PIN, STILL_PCT, PIERCE_BLEED, MOVE_SPEED,
        BLOCK_PCT, BLOCK_VALUE,
        XP_PCT, YIELD_PCT, DOUBLE_YIELD, SECOND_YIELD, BONUS_ITEM, SECOND_ITEM, RARE_ITEM, TROPHY, STONESKIN, REST_PCT,
        SALVAGE_PCT, SALVAGE_RARE, CLOTH_PCT, BOX_ITEM, BOX_RARE, CHEST_ITEM, CHEST_RARE,
        POOL_PCT, QUICK_BITE, LURE_TIME,
        REAGENT_PCT, MADE_A, MADE_B, MADE_C, MADE_TWICE, GEM_RARE, PERFECT_PCT, CRAFT_RARE, TRANSMUTE_PCT,
        TRANSMUTE_RARE, AURA_TIME, REPAIR_PCT, EXPLOSIVE_PCT,
        MASTERWORK, MASTERWORK_A, MASTERWORK_B, MASTERWORK_PLUS,
        BANDAGE_PCT, BANDAGE_OTHERS, BANDAGE_SELF, BANDAGE_CLEANSE, BANDAGE_COOLDOWN,
        // carried out by mod-esteria-mounts, whose bond trees use them too
        RIDE_START, RIDE_CAST, RIDE_SEAT, RIDE_FALL, RIDE_SWIM, RIDE_REMOUNT, RIDE_WATER, RIDE_BREATH, RIDE_FLOAT,
        RIDE_FLOURISH,
        MAX_EFFECT
    };

    inline constexpr std::array<std::string_view, MAX_EFFECT> EFFECT_NAMES =
    {
        "damage_pct", "crit_pct", "hit_pct", "parry_pct",
        "execute", "execute_window", "execute_cooldown", "bleed", "sunder", "sunder_spread",
        "strike", "riposte", "slow_after", "tempo", "longer",
        "pierce", "pierce_second", "range", "distance_pct", "opener_pct", "slow",
        "kill_cleave", "momentum", "momentum_sweep", "momentum_guard", "stagger", "weaken", "guard_pct", "guard_after",
        "pushback",
        "knockdown", "dodge_pct", "venom", "venom_spread", "behind_pct", "combo", "combo_count", "speed_after",
        "dodge_tempo",
        "focus", "mana_return", "low_shield", "opener_sweep", "disarm", "pin", "still_pct", "pierce_bleed",
        "move_speed",
        "block_pct", "block_value",
        "xp_pct", "yield_pct", "double_yield", "second_yield", "bonus_item", "second_item", "rare_item", "trophy",
        "stoneskin", "rest_pct",
        "salvage_pct", "salvage_rare", "cloth_pct", "box_item", "box_rare", "chest_item", "chest_rare",
        "pool_pct", "quick_bite", "lure_time",
        "reagent_pct", "made_a", "made_b", "made_c", "made_twice", "gem_rare", "perfect_pct", "craft_rare",
        "transmute_pct",
        "transmute_rare", "aura_time", "repair_pct", "explosive_pct",
        "masterwork", "masterwork_a", "masterwork_b", "masterwork_plus",
        "bandage_pct", "bandage_others", "bandage_self", "bandage_cleanse", "bandage_cooldown",
        "ride_start", "ride_cast", "ride_seat", "ride_fall", "ride_swim", "ride_remount", "ride_water", "ride_breath",
        "ride_float", "ride_flourish"
    };

    inline Effect EffectByName(std::string_view name)
    {
        auto it = std::find(EFFECT_NAMES.begin(), EFFECT_NAMES.end(), name);
        return Effect(it - EFFECT_NAMES.begin());
    }

    // The sum of a skill's owned nodes with one effect: amount = base + perRank * rank, param = the node's third value.
    struct Fx
    {
        float amount = 0.0f;
        float param = 0.0f;
        bool on = false;
    };
    using FxTable = std::array<Fx, MAX_EFFECT>;

    struct Node
    {
        uint16_t id = 0;
        uint16_t skill = 0;
        uint8_t slot = 0;
        uint16_t reqLevel = 1;
        uint16_t reqNode = 0;       // must be at its highest rank
        uint8_t maxRank = 1;
        uint8_t cost = 1;
        uint8_t group = 0;          // only one node of a skill's non-zero group may be owned
        Effect effect = MAX_EFFECT;
        float perRank = 0.0f;
        float base = 0.0f;
        float param = 0.0f;
        std::string name;
        std::string description;
        std::string icon;
    };
    using NodeMap = std::map<uint16_t, Node>;
    using RankMap = std::map<uint16_t, uint8_t>;

    struct Milestone
    {
        uint16_t level = 0;
        uint8_t points = 0;
        std::string text;
        std::string reward;         // what else it brings, for the window
        uint32_t item = 0;          // sent by mail
    };

    // cost of level n -> n+1 = base * min(n, flatAt) ^ exponent
    class Curve
    {
    public:
        void Set(float base, float exponent, uint32_t flatAt)
        {
            _totals.assign(1, 0);
            for (uint32_t n = 1; n <= std::max<uint32_t>(1, flatAt); ++n)
            {
                _flat = std::max<uint64_t>(1,
                    uint64_t(std::llround(double(base) * std::pow(double(n), double(exponent)))));
                _totals.push_back(_totals.back() + _flat);
            }
        }

        // XP needed to be at this level; level 1 needs none
        [[nodiscard]] uint64_t Total(uint32_t level) const
        {
            uint32_t const index = level ? level - 1 : 0;
            if (index < _totals.size())
                return _totals[index];
            return _totals.back() + _flat * (index - (_totals.size() - 1));
        }

        [[nodiscard]] uint32_t Level(uint64_t xp) const
        {
            if (xp >= _totals.back())
                return uint32_t(std::min<uint64_t>(_totals.size() + (xp - _totals.back()) / _flat, 100000));
            return uint32_t(std::upper_bound(_totals.begin(), _totals.end(), xp) - _totals.begin());
        }

    private:
        std::vector<uint64_t> _totals{ 0 };     // [i] = XP to be level i + 1
        uint64_t _flat = 1;
    };

    inline uint32_t Points(std::vector<Milestone> const& milestones, uint32_t level)
    {
        uint32_t points = 0;
        for (Milestone const& m : milestones)
            if (m.level <= level)
                points += m.points;
        return points;
    }

    inline uint32_t Spent(NodeMap const& nodes, RankMap const& ranks, uint16_t skill)
    {
        uint32_t spent = 0;
        for (auto const& [id, rank] : ranks)
            if (auto node = nodes.find(id); node != nodes.end() && node->second.skill == skill)
                spent += uint32_t(rank) * node->second.cost;
        return spent;
    }

    inline uint8_t RankOf(RankMap const& ranks, uint16_t node)
    {
        auto it = ranks.find(node);
        return it == ranks.end() ? 0 : it->second;
    }

    // Codes the window knows (Addons/EsteriaAscendant): keep both in step.
    enum Result : uint8_t
    {
        RESULT_OK = 0, RESULT_OFF, RESULT_NO_NODE, RESULT_LOCKED_SKILL, RESULT_WRONG_RANK, RESULT_MAX_RANK,
        RESULT_LEVEL, RESULT_NEEDS_NODE, RESULT_EXCLUSIVE, RESULT_POINTS, RESULT_BUSY, RESULT_NOTHING_TO_RESET,
        RESULT_GOLD, RESULT_TOO_FAST
    };

    // wantedRank is the rank the player asked for, so a repeated request cannot buy twice
    inline Result CanBuy(NodeMap const& nodes, RankMap const& ranks, uint16_t nodeId, uint8_t wantedRank,
        uint32_t level, uint32_t points)
    {
        auto it = nodes.find(nodeId);
        if (it == nodes.end())
            return RESULT_NO_NODE;
        Node const& node = it->second;
        uint8_t const have = RankOf(ranks, nodeId);
        if (have >= node.maxRank)
            return RESULT_MAX_RANK;
        if (wantedRank != have + 1)
            return RESULT_WRONG_RANK;
        if (level < node.reqLevel)
            return RESULT_LEVEL;
        if (node.reqNode)
        {
            auto need = nodes.find(node.reqNode);
            if (need == nodes.end() || RankOf(ranks, node.reqNode) < need->second.maxRank)
                return RESULT_NEEDS_NODE;
        }
        if (node.group)
            for (auto const& [otherId, other] : nodes)
                if (otherId != nodeId && other.skill == node.skill && other.group == node.group &&
                    RankOf(ranks, otherId))
                    return RESULT_EXCLUSIVE;
        if (Spent(nodes, ranks, node.skill) + node.cost > points)
            return RESULT_POINTS;
        return RESULT_OK;
    }

    // A nodeless, broken or overspent tree is refunded at login.
    inline bool TreeValid(NodeMap const& nodes, RankMap const& ranks, uint16_t skill, uint32_t level, uint32_t points)
    {
        for (auto const& [id, rank] : ranks)
        {
            auto it = nodes.find(id);
            if (it == nodes.end() || it->second.skill != skill)
                continue;
            Node const& node = it->second;
            if (rank > node.maxRank || level < node.reqLevel)
                return false;
            if (node.reqNode)
            {
                auto need = nodes.find(node.reqNode);
                if (need == nodes.end() || RankOf(ranks, node.reqNode) < need->second.maxRank)
                    return false;
            }
        }
        return Spent(nodes, ranks, skill) <= points;
    }

    inline FxTable BuildFx(NodeMap const& nodes, RankMap const& ranks, uint16_t skill)
    {
        FxTable table{};
        for (auto const& [id, rank] : ranks)
        {
            auto it = nodes.find(id);
            if (!rank || it == nodes.end() || it->second.skill != skill || it->second.effect >= MAX_EFFECT)
                continue;
            Fx& fx = table[it->second.effect];
            fx.amount += it->second.base + it->second.perRank * rank;
            fx.param = std::max(fx.param, it->second.param);
            fx.on = true;
        }
        return table;
    }

    // Full rate up to the daily soft cap, overPct percent above it. cap 0 = no cap.
    inline uint32_t SoftCap(uint32_t today, uint32_t amount, uint32_t cap, uint32_t overPct)
    {
        if (!cap)
            return amount;
        uint32_t const full = today >= cap ? 0 : std::min(amount, cap - today);
        return full + uint32_t(uint64_t(amount - full) * overPct / 100);
    }

    // Base XP of gathering something that needs this much skill
    inline uint32_t GatherXp(uint32_t base, uint32_t required)
    {
        return base * (required >= 400 ? 100 : required >= 350 ? 60 : required >= 300 ? 30 : 0) / 100;
    }

    // Base XP of picking a lock that needs this much Lockpicking
    inline uint32_t LockXp(uint32_t base, uint32_t required)
    {
        return base * (required >= 350 ? 100 : required >= 300 ? 50 : 0) / 100;
    }

    // The nth craft of one recipe today (1 = first), for a recipe that turns gray at this skill
    inline uint32_t CraftXp(uint32_t gray, uint32_t nth)
    {
        uint32_t const tier = gray >= 425 ? 100 : gray >= 375 ? 50 : gray >= 300 ? 25 : 0;
        return (nth <= 10 ? 60 : nth <= 50 ? 20 : 5) * tier / 100;
    }

    // Half of a fair share of the kill pays in full; the rest of the credit goes by each weapon's part of the damage.
    inline float KillShare(uint64_t weaponDamage, uint64_t ownDamage, uint32_t groupSize, uint32_t victimMaxHealth)
    {
        if (!ownDamage || !victimMaxHealth)
            return 0.0f;
        double const contribution =
            std::min(1.0, double(ownDamage) * std::max<uint32_t>(1, groupSize) / victimMaxHealth / 0.5);
        return float(contribution * double(std::min(weaponDamage, ownDamage)) / double(ownDamage));
    }

    // A shield earns by blocking: three blocks against the creature pay in full.
    inline float BlockShare(uint32_t blocks)
    {
        return std::min(blocks, 3u) / 3.0f;
    }

    // All trees together: creatures never deal more than this much less damage to the player.
    inline constexpr float MAX_GUARD_PCT = 4.0f;

    struct StatLine
    {
        uint32_t stat = 0;          // ItemModType
        int32_t value = 0;
    };

    // What one point of a stat costs in an item's budget, next to one point of Strength
    inline float StatWeight(uint32_t stat)
    {
        switch (stat)
        {
            case 7: return 2.0f / 3.0f;             // stamina
            case 38: case 39: return 0.5f;          // attack power
            case 43: return 2.0f;                   // mana per 5 seconds
            case 45: return 0.86f;                  // spell power
            default: return 1.0f;
        }
    }

    // The line Masterwork adds: pct percent of the item's stats, all on its strongest one that known() accepts.
    // Stamina only when there is nothing else.
    template<typename Known>
    StatLine MasterworkLine(std::vector<StatLine> const& lines, float pct, Known known)
    {
        float total = 0.0f;
        float strongest = 0.0f;
        StatLine best;
        for (StatLine const& line : lines)
        {
            if (line.value <= 0)
                continue;
            float const worth = line.value * StatWeight(line.stat);
            total += worth;
            float const rank = line.stat == 7 ? worth / 1000.0f : worth;
            if (rank > strongest && known(line.stat))
            {
                strongest = rank;
                best = line;
            }
        }
        if (best.value)
            best.value = std::max(1, int32_t(std::lround(total * pct / 100.0f / StatWeight(best.stat))));
        return best;
    }

    constexpr uint32_t CACHE_EVERY = 25;        // levels, once the points end at CACHE_AFTER
    constexpr uint32_t CACHE_AFTER = 100;

    // The items earned on the way from one level to another: the milestones' own, and a cache every 25 levels past 100
    inline std::vector<uint32_t> Rewards(std::vector<Milestone> const& milestones, uint32_t from, uint32_t to,
        uint32_t cache)
    {
        std::vector<uint32_t> items;
        for (Milestone const& m : milestones)
            if (m.item && m.level > from && m.level <= to)
                items.push_back(m.item);
        auto caches = [](uint32_t level) { return level > CACHE_AFTER ? (level - CACHE_AFTER) / CACHE_EVERY : 0; };
        if (cache && to > from)
            items.insert(items.end(), caches(to) - caches(from), cache);
        return items;
    }

    // Respecs in the last days still count: one is forgotten every decayDays.
    inline uint32_t RecentRespecs(uint32_t respecs, uint32_t lastDay, uint32_t today, uint32_t decayDays)
    {
        uint32_t const forgotten = decayDays && today > lastDay ? (today - lastDay) / decayDays : 0;
        return respecs > forgotten ? respecs - forgotten : 0;
    }

    // Gold; the first respec of a skill is free
    inline uint32_t RespecGold(bool everDone, uint32_t recent, uint32_t base, uint32_t maximum)
    {
        if (!everDone)
            return 0;
        return uint32_t(std::min<uint64_t>(uint64_t(base) << std::min<uint32_t>(recent, 20), maximum));
    }
}

#endif
