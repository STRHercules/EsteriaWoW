#ifndef BATTLEMON_PROGRESS_H
#define BATTLEMON_PROGRESS_H

// Written by tools/gen_progress.py; edit the lists there and re-run it.
#include <cstdint>

namespace BattlemonProgress
{
enum Stat : uint8_t
{
    CATCHES,
    SHINIES,
    HATCHED,
    BADGES,
    CHAMPION,
    TRAINERS,
    DEX,
};

struct Achievement
{
    uint32_t id;
    Stat stat;
    uint32_t need; // DEX 0: every species the Shiny Charm asks for
};

inline constexpr Achievement ACHIEVEMENTS[] = {
    { 9600, CATCHES, 1 }, // Gotcha!
    { 9601, CATCHES, 25 }, // Catching On
    { 9602, CATCHES, 100 }, // Pokemon Collector
    { 9603, CATCHES, 250 }, // Seasoned Catcher
    { 9604, CATCHES, 500 }, // Master Catcher
    { 9605, CATCHES, 1000 }, // Gotta Catch 'Em All
    { 9610, SHINIES, 1 }, // Something Shiny
    { 9611, SHINIES, 10 }, // Shiny Hunter
    { 9612, SHINIES, 50 }, // Shining Legend
    { 9620, HATCHED, 1 }, // Oh? An Egg!
    { 9621, HATCHED, 10 }, // Egg Hatcher
    { 9622, HATCHED, 50 }, // Breeding Expert
    { 9630, BADGES, 1 }, // First Badge
    { 9631, BADGES, 4 }, // Halfway There
    { 9632, BADGES, 8 }, // All Eight Badges
    { 9633, CHAMPION, 1 }, // Pokemon Champion
    { 9640, TRAINERS, 10 }, // Up-and-Coming Trainer
    { 9641, TRAINERS, 50 }, // Veteran Trainer
    { 9642, TRAINERS, 150 }, // Ace Trainer
    { 9645, DEX, 50 }, // Pokedex: 50
    { 9646, DEX, 150 }, // Pokedex: 150
    { 9647, DEX, 400 }, // Pokedex: 400
    { 9648, DEX, 0 }, // Pokedex Complete
};

// Quest credit creatures (world creature_template): KilledMonsterCredit on Battlemon events.
constexpr uint32_t CREDIT_TYPE_BASE = 967001; // + index in TYPES: caught one of that type
inline constexpr char const* TYPES[] = { "NORMAL", "FIRE", "WATER", "ELECTRIC", "GRASS", "ICE", "FIGHTING", "POISON", "GROUND", "FLYING", "PSYCHIC", "BUG", "ROCK", "GHOST", "DRAGON", "DARK", "STEEL", "FAIRY" };
constexpr uint32_t CREDIT_CATCH = 967020; // Pokemon caught
constexpr uint32_t CREDIT_WILD_WIN = 967021; // Wild battles won
constexpr uint32_t CREDIT_TRAINER = 967022; // Trainers defeated
constexpr uint32_t CREDIT_HATCH = 967023; // Eggs hatched
constexpr uint32_t CREDIT_EVOLVE = 967024; // Pokemon evolved
constexpr uint32_t CREDIT_DUEL = 967025; // Duels won against players
constexpr uint32_t CREDIT_NIGHT = 967028; // Pokemon caught at night
constexpr uint32_t CREDIT_OUTBREAK = 967029; // Outbreak Pokemon caught
constexpr uint32_t CREDIT_WALK = 967030; // Hundreds of yards walked with your follower
constexpr uint32_t WALK_CREDIT_YARDS = 100;

// Battlemon Points for turning in a Battlemon quest (ids QUEST_FIRST-QUEST_LAST).
constexpr uint32_t QUEST_FIRST = 96000;
constexpr uint32_t QUEST_LAST = 96099;
constexpr uint32_t DAILY_POINTS = 100;
constexpr uint32_t WEEKLY_POINTS = 500;
}

#endif
