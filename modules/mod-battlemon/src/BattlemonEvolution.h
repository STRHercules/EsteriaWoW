#ifndef BATTLEMON_EVOLUTION_H
#define BATTLEMON_EVOLUTION_H

// When a Pokemon may evolve. Header-only and free of core types so tests/test_evolution.cpp can compile it alone.
// battlemon_species.evolutions is a comma list of target,method,parameter triples (Essentials' format).

#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace BattlemonEvolution
{
struct Link
{
    std::string target; // species internal name
    std::string method;
    std::string param;
};

inline std::vector<Link> Parse(std::string const& evolutions)
{
    // Not getline: a method with no parameter ends the list with an empty field, which getline would drop.
    std::vector<std::string> parts(1);
    for (char ch : evolutions)
    {
        if (ch == ',')
            parts.emplace_back();
        else
            parts.back().push_back(ch);
    }
    if (evolutions.empty())
        parts.clear();
    std::vector<Link> out;
    for (size_t i = 0; i + 2 < parts.size(); i += 3)
        out.push_back({ parts[i], parts[i + 1], parts[i + 2] });
    return out;
}

enum class Trigger : uint8_t
{
    LevelUp, // a level was just gained (battle, Rare Candy, Exp. Candy)
    Item,    // an evolution item was used on it
    Trade    // it was just traded
};

struct Context
{
    uint32_t level = 1;
    uint32_t friendship = 70;
    char gender = 'M';          // 'M', 'F' or 'N'
    uint32_t atk = 1, def = 1;  // finished stats, for Tyrogue
    uint32_t personality = 0;   // any number stable per Pokemon (its id): Wurmple's cocoon
    bool day = true;
    std::string heldItem;
    std::string usedItem;       // Trigger::Item
    std::string partnerSpecies; // Trigger::Trade: internal name of the Pokemon received in return
    std::vector<std::string> moves;       // internal names it knows
    std::vector<std::string> moveTypes;   // types of those moves
    std::vector<std::string> partySpecies; // internal names of the rest of the party
    bool darkInParty = false;
    std::vector<std::string> flags; // "Magnetic", "MossRock", "IceRock": what the player is standing near
    bool everstone = false;
};

constexpr uint32_t HAPPY = 220; // friendship needed for the happiness methods

inline bool Has(std::vector<std::string> const& list, std::string const& value)
{
    for (std::string const& s : list)
        if (s == value)
            return true;
    return false;
}

inline uint32_t Number(std::string const& param)
{
    return static_cast<uint32_t>(std::strtoul(param.c_str(), nullptr, 10));
}

// Whether `link` fires for this trigger. An Everstone stops level-ups and trades, never an evolution item.
inline bool Matches(Link const& link, Context const& c, Trigger trigger)
{
    std::string const& m = link.method;
    if (trigger == Trigger::Item)
    {
        if (m == "Item")
            return c.usedItem == link.param;
        if (m == "ItemMale")
            return c.usedItem == link.param && c.gender == 'M';
        if (m == "ItemFemale")
            return c.usedItem == link.param && c.gender == 'F';
        return false;
    }
    if (c.everstone)
        return false;
    if (trigger == Trigger::Trade)
    {
        if (m == "Trade")
            return true;
        if (m == "TradeItem")
            return c.heldItem == link.param;
        if (m == "TradeSpecies")
            return c.partnerSpecies == link.param;
        return false;
    }
    // Trigger::LevelUp
    bool const atLevel = c.level >= Number(link.param);
    if (m == "Level")
        return atLevel;
    if (m == "LevelMale")
        return atLevel && c.gender == 'M';
    if (m == "LevelFemale")
        return atLevel && c.gender == 'F';
    if (m == "LevelDay")
        return atLevel && c.day;
    if (m == "LevelNight")
        return atLevel && !c.day;
    if (m == "Happiness")
        return c.friendship >= HAPPY;
    if (m == "HappinessDay")
        return c.friendship >= HAPPY && c.day;
    if (m == "HappinessNight")
        return c.friendship >= HAPPY && !c.day;
    if (m == "HappinessMoveType")
        return c.friendship >= HAPPY && Has(c.moveTypes, link.param);
    if (m == "Beauty") // stand-in: the games use the Beauty contest stat; here a very fond Feebas will do
        return c.friendship >= HAPPY;
    if (m == "HasMove")
        return Has(c.moves, link.param);
    if (m == "HoldItem")
        return c.heldItem == link.param;
    if (m == "DayHoldItem")
        return c.day && c.heldItem == link.param;
    if (m == "NightHoldItem")
        return !c.day && c.heldItem == link.param;
    if (m == "AttackGreater")
        return atLevel && c.atk > c.def;
    if (m == "DefenseGreater")
        return atLevel && c.def > c.atk;
    if (m == "AtkDefEqual")
        return atLevel && c.atk == c.def;
    if (m == "Silcoon")
        return atLevel && c.personality % 10 < 5;
    if (m == "Cascoon")
        return atLevel && c.personality % 10 >= 5;
    if (m == "Ninjask")
        return atLevel;
    if (m == "HasInParty")
        return Has(c.partySpecies, link.param);
    if (m == "LevelDarkInParty")
        return atLevel && c.darkInParty;
    if (m == "LocationFlag")
        return Has(c.flags, link.param);
    return false; // None, Event, LevelRain, Shedinja (made by Ninjask) and anything unknown
}

// The first link that fires, or nullptr.
inline Link const* First(std::vector<Link> const& links, Context const& c, Trigger trigger)
{
    for (Link const& link : links)
        if (Matches(link, c, trigger))
            return &link;
    return nullptr;
}

// True for methods that use up the held item when they fire.
inline bool ConsumesHeldItem(std::string const& method)
{
    return method == "TradeItem" || method == "HoldItem" || method == "DayHoldItem" || method == "NightHoldItem";
}
} // namespace BattlemonEvolution

#endif
