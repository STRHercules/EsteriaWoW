#ifndef PLAYERBOTS_HEROGEARROLE_H
#define PLAYERBOTS_HEROGEARROLE_H

#include "PlayerbotAI.h"
#include "SharedDefines.h"
#include "StatsCollector.h"

// Every classless Hero is a paladin in the database, so gear is scored as the class and spec the build plays like.
struct HeroGearRole
{
    uint8 cls = 0; // 0: not known, score with the character's own class
    int tab = 0;
    CollectorType type = CollectorType::MELEE_DMG;
};

// By cw_archetypes id.
inline HeroGearRole GearRoleForArchetype(uint32 archetype)
{
    switch (archetype)
    {
        case 1:  // Blade Dancer
        case 8:  // Rime Reaver
        case 13: // Spellblade
            return { CLASS_ROGUE, ROGUE_TAB_COMBAT, CollectorType::MELEE_DMG };
        case 2:  // Battle Mage
            return { CLASS_MAGE, MAGE_TAB_FIRE, CollectorType::SPELL_DMG };
        case 3:  // Ranger of the Light
        case 10: // Venomstalker
            return { CLASS_HUNTER, HUNTER_TAB_MARKSMANSHIP, CollectorType::RANGED };
        case 4:  // Shadow Mender
            return { CLASS_PRIEST, PRIEST_TAB_HOLY, CollectorType::SPELL_HEAL };
        case 5:  // Stealthy Healer
            return { CLASS_DRUID, DRUID_TAB_RESTORATION, CollectorType::SPELL_HEAL };
        case 6:  // Storm Warrior
            return { CLASS_SHAMAN, SHAMAN_TAB_ENHANCEMENT, CollectorType::MELEE_DMG };
        case 7:  // Hellfire Knight
            return { CLASS_WARRIOR, WARRIOR_TAB_ARMS, CollectorType::MELEE_DMG };
        case 9:  // Stoneguard
            return { CLASS_DRUID, DRUID_TAB_FERAL, CollectorType::MELEE_TANK };
        case 11: // Nightclaw
            return { CLASS_DRUID, DRUID_TAB_FERAL, CollectorType::MELEE_DMG };
        case 12: // Dawnward
            return { CLASS_PALADIN, PALADIN_TAB_PROTECTION, CollectorType::MELEE_TANK };
        default:
            return {};
    }
}

#endif
