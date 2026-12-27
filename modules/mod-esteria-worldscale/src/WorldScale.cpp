/*
 * Creatures of the imported continents fight every player at that player's level.
 *
 * A creature has one level, health pool and damage on the server. Only what crosses between it and a player is converted:
 * damage taken and dealt here, level and health per viewer here, and the level in hit, armor, resistance and experience
 * formulas by Unit::GetLevelAgainst / Creature::getLevelForTarget in the core.
 */

#include "AllCreatureScript.h"
#include "Config.h"
#include "Creature.h"
#include "LootMgr.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "StringConvert.h"
#include "Tokenize.h"
#include "UnitScript.h"
#include "WorldScript.h"
#include <cmath>
#include <unordered_set>

namespace
{
    std::unordered_set<uint32> maps;
    uint8 minLevel = 10;

    // Creature stats end at 83.
    CreatureBaseStats const* Stats(Creature const* creature, uint8 level)
    {
        return sObjectMgr->GetCreatureBaseStats(std::min<uint8>(level, 83), creature->GetCreatureTemplate()->unit_class);
    }

    // How much more health the creature would have at the viewer's level than it really has.
    float HealthRatio(Creature const* creature, Unit const* viewer)
    {
        uint32 const expansion = creature->GetCreatureTemplate()->expansion;
        float const own = Stats(creature, creature->GetLevel())->BaseHealth[expansion];
        return own ? Stats(creature, creature->getLevelForTarget(viewer))->BaseHealth[expansion] / own : 1.0f;
    }

    float DamageRatio(Creature const* creature, Unit const* target)
    {
        uint32 const expansion = creature->GetCreatureTemplate()->expansion;
        auto swing = [expansion](CreatureBaseStats const* stats) { return stats->BaseDamage[expansion] + stats->AttackPower / 14.0f; };
        float const own = swing(Stats(creature, creature->GetLevel()));
        return own ? swing(Stats(creature, creature->getLevelForTarget(target))) / own : 1.0f;
    }

    // Rounds up as often as the lost fraction asks for: small hits on a low creature must neither vanish nor grow.
    uint32 Convert(uint32 amount, float ratio)
    {
        float const exact = amount * ratio;
        return uint32(exact) + (frand(0.0f, 1.0f) < exact - std::floor(exact) ? 1 : 0);
    }

    // The creature's side of a hit it lands on a player or on what a player controls.
    template <class T>
    void ScaleHit(Unit* target, Unit* attacker, T& damage)
    {
        if (Creature const* creature = attacker ? attacker->ToCreature() : nullptr; creature && damage > 0 && creature->ScalesTo(target))
            damage = T(Convert(uint32(damage), DamageRatio(creature, target)));
    }
}

class WorldScaleWorldScript : public WorldScript
{
public:
    WorldScaleWorldScript() : WorldScript("WorldScaleWorldScript", { WORLDHOOK_ON_AFTER_CONFIG_LOAD }) { }

    void OnAfterConfigLoad(bool /*reload*/) override
    {
        maps.clear();
        minLevel = std::max<uint8>(1, sConfigMgr->GetOption<uint8>("WorldScale.MinLevel", 10));
        if (!sConfigMgr->GetOption<bool>("WorldScale.Enable", true))
            return;

        std::string const list = sConfigMgr->GetOption<std::string>("WorldScale.Maps", "");
        for (std::string_view token : Acore::Tokenize(list, ',', false))
            if (Optional<uint32> map = Acore::StringTo<uint32>(token))
                maps.insert(*map);
    }
};

class WorldScaleCreatureScript : public AllCreatureScript
{
public:
    WorldScaleCreatureScript() : AllCreatureScript("WorldScaleCreatureScript") { }

    void OnCreatureAddWorld(Creature* creature) override
    {
        // Critters are mod-battlemon's, with levels of their own.
        bool const scales = maps.contains(creature->GetMapId()) && !creature->IsPet() && !creature->IsTotem() && !creature->IsCritter();
        creature->SetScaleFrom(scales ? minLevel : 0);
    }
};

class WorldScaleUnitScript : public UnitScript
{
public:
    WorldScaleUnitScript() : UnitScript("WorldScaleUnitScript", true, {
        UNITHOOK_ON_DAMAGE,
        UNITHOOK_MODIFY_PERIODIC_DAMAGE_AURAS_TICK,
        UNITHOOK_MODIFY_MELEE_DAMAGE,
        UNITHOOK_MODIFY_SPELL_DAMAGE_TAKEN,
        UNITHOOK_SHOULD_TRACK_VALUES_UPDATE_POS_BY_INDEX,
        UNITHOOK_ON_PATCH_VALUES_UPDATE
    }) { }

    // Every kind of damage meets here, after the combat log took the player's own number.
    void OnDamage(Unit* attacker, Unit* victim, uint32& damage) override
    {
        if (Creature const* creature = victim ? victim->ToCreature() : nullptr; creature && damage && creature->ScalesTo(attacker))
            damage = Convert(damage, 1.0f / std::max(HealthRatio(creature, attacker), 0.0001f));
    }

    void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override { ScaleHit(target, attacker, damage); }
    void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* /*spellInfo*/) override { ScaleHit(target, attacker, damage); }
    void ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* /*spellInfo*/) override { ScaleHit(target, attacker, damage); }

    bool ShouldTrackValuesUpdatePosByIndex(Unit const* unit, uint8 /*updateType*/, uint16 index) override
    {
        return unit->IsCreature() && (index == UNIT_FIELD_LEVEL || index == UNIT_FIELD_HEALTH || index == UNIT_FIELD_MAXHEALTH) && maps.contains(unit->GetMapId());
    }

    void OnPatchValuesUpdate(Unit const* unit, ByteBuffer& buffer, BuildValuesCachePosPointers& positions, Player* target) override
    {
        Creature const* creature = unit->ToCreature();
        if (!creature || positions.other.empty() || !creature->ScalesTo(target))
            return;

        for (auto const& [index, position] : positions.other)
        {
            uint32 const value = unit->GetUInt32Value(index);
            if (index == UNIT_FIELD_LEVEL)
                buffer.put(position, uint32(creature->getLevelForTarget(target)));
            else if ((index == UNIT_FIELD_HEALTH || index == UNIT_FIELD_MAXHEALTH) && value)
                buffer.put(position, std::max<uint32>(1, uint32(value * double(HealthRatio(creature, target)))));
        }
    }
};

class WorldScalePlayerScript : public PlayerScript
{
public:
    WorldScalePlayerScript() : PlayerScript("WorldScalePlayerScript", { PLAYERHOOK_ON_LEVEL_CHANGED, PLAYERHOOK_ON_BEFORE_LOOT_MONEY }) { }

    // Purses are filled for level 80; they shrink the way quest money does.
    void OnPlayerBeforeLootMoney(Player* player, Loot* loot) override
    {
        Creature const* creature = player->GetMap()->GetCreature(player->GetLootGUID());
        if (!creature || !creature->ScalesTo(player) || !loot->gold)
            return;

        uint32 const own = sObjectMgr->GetQuestMoneyReward(std::min<uint8>(creature->getLevelForTarget(player), 80), 5);
        uint32 const full = sObjectMgr->GetQuestMoneyReward(80, 5);
        if (own && full)
            loot->gold = std::max<uint32>(1, uint64(loot->gold) * own / full);
    }

    void OnPlayerLevelChanged(Player* player, uint8 /*oldLevel*/) override
    {
        if (!maps.contains(player->GetMapId()))
            return;

        auto const* seen = player->GetObjectVisibilityContainer().GetVisibleWorldObjectsMap();
        if (!seen)
            return;

        for (auto const& [guid, object] : *seen)
            if (Creature* creature = object ? object->ToCreature() : nullptr; creature && creature->ScalesTo(player))
                for (uint32 index : { UNIT_FIELD_LEVEL, UNIT_FIELD_HEALTH, UNIT_FIELD_MAXHEALTH })
                    creature->ForceValuesUpdateAtIndex(index);
    }
};

void AddWorldScaleScripts()
{
    new WorldScaleWorldScript();
    new WorldScaleCreatureScript();
    new WorldScaleUnitScript();
    new WorldScalePlayerScript();
}
