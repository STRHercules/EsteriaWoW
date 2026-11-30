#ifndef BATTLEMON_BALL_H
#define BATTLEMON_BALL_H

#include <cstdint>
#include <string>

// Battlemon items as real WoW items, so they can be traded, mailed and auctioned.
//
// A sealed Pokemon is one item per ball, species and shiny state (data/sql/db-world/base/
// 2026_11_26_04_battlemon_wow_items.sql builds them from the catalog), so the item is the ball it was caught in and
// the auction house can search by species. The Pokemon itself stays in battlemon_owned with guid = 0 and is linked to
// its one item instance through battlemon_ball_item, so no two balls are ever the same Pokemon.
//
// Bag items (potions, berries, TMs...) are plain stackable items, BAG_ITEM_BASE + battlemon_items.id.
namespace BattlemonBall
{
// Keep in step with the SQL above.
constexpr uint32_t BAG_ITEM_BASE = 965000;   // + battlemon_items.id (< 1000)
// Sealed Pokemon: POKEMON_BASE + ((ball item id - FIRST_BALL_ID) * 2 + shiny) * SPECIES_SLOTS + species id. The dev
// client refuses added Item.dbc rows above 5000000 (wowdecomp Engine/Source/Retail/ClientTables.cpp), so the range is
// packed to 4935000-4996599: 28 balls (item ids 405-432), species ids below 1100.
constexpr uint32_t POKEMON_BASE = 4935000;
constexpr uint32_t FIRST_BALL_ID = 405;
constexpr uint32_t BALL_SLOTS = 28;
constexpr uint32_t SPECIES_SLOTS = 1100;
// The 2026-11-05 templates (one per species, no ball): balls sealed before this still open.
constexpr uint32_t LEGACY_BASE = 960000;
constexpr uint32_t LEGACY_SHINY_OFFSET = 2000;
constexpr uint32_t PAGE_SIZE = 10;

constexpr uint32_t BagItemEntry(uint32_t itemId)
{
    return itemId < 1000 ? BAG_ITEM_BASE + itemId : 0;
}

constexpr uint32_t PokemonEntry(uint32_t ballItemId, uint32_t speciesId, bool shiny)
{
    return ballItemId >= FIRST_BALL_ID && ballItemId < FIRST_BALL_ID + BALL_SLOTS && speciesId < SPECIES_SLOTS
        ? POKEMON_BASE + ((ballItemId - FIRST_BALL_ID) * 2 + (shiny ? 1 : 0)) * SPECIES_SLOTS + speciesId : 0;
}
static_assert(PokemonEntry(FIRST_BALL_ID + BALL_SLOTS - 1, SPECIES_SLOTS - 1, true) <= 5000000, "client index budget");

// A sealed ball carries TAG_ENCHANT_BASE + battlemon_owned.id as its permanent enchant: it rides along in every item
// link (bags, bank, trade, mail, auction house, chat), which is how a tooltip names the Pokemon inside. The client
// skips enchant ids it has no record for (wowdecomp Item_C.cpp), and real ones stop far below this (700033).
constexpr uint32_t TAG_ENCHANT_BASE = 1000000000;

constexpr uint32_t TagEnchant(uint32_t ownedId)
{
    return TAG_ENCHANT_BASE + ownedId;
}

constexpr uint32_t LegacyEntry(uint32_t speciesId, bool shiny)
{
    return LEGACY_BASE + (shiny ? LEGACY_SHINY_OFFSET : 0) + speciesId;
}

// Pokemon Eggs as WoW items (data/sql/db-world/base/2026_11_29_00_battlemon_egg_item.sql): one entry for every egg;
// the egg in it is battlemon_egg.item_guid, and its link carries EGG_TAG_BASE + battlemon_egg.id so any tooltip can
// ask how far it is from hatching (EGGINFO). Eggs not in an item wait in their trainer's Egg Box, where they do not
// hatch. Keep in step with the SQL above and tools/stage_item_icons.py.
constexpr uint32_t EGG_ITEM_ENTRY = 964002;
constexpr uint32_t EGG_TAG_BASE = 2000000000;
constexpr uint32_t EGG_BOX_SIZE = 30;

// battlemon_owned.met_how
enum Met : uint8_t
{
    MET_UNKNOWN = 0, // rows from before 2026-11-26
    MET_CAUGHT = 1,
    MET_HATCHED = 2,
    MET_GIFT = 3,    // the starter
    MET_GM = 4       // given from the GM panel
};

// battlemon_owned's origin columns, read when they are shown.
struct Origin
{
    std::string ball = "POKEBALL";
    std::string otName;
    uint8_t metHow = MET_UNKNOWN;
    uint32_t metLevel = 0;
    uint32_t metAt = 0;
    uint32_t metZone = 0;
};

// Gossip senders used by the Center's storage menu (GOSSIP_SENDER_MAIN is the existing service menu).
enum Sender : uint32_t
{
    SENDER_SEAL = 1001, // action = battlemon_owned.id to seal
    SENDER_PAGE = 1002  // action = page number
};
}

#endif
