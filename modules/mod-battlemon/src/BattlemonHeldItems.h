#ifndef BATTLEMON_HELD_ITEMS_H
#define BATTLEMON_HELD_ITEMS_H

// What a held item does, apart from the battle engine and the database. Header-only and free of core types so
// tests/test_helditems.cpp can compile it on its own. Items are named by battlemon_items.internal_name.
// Status numbers match BmStatus (0 none, 1 BRN, 2 PAR, 3 SLP, 4 PSN, 5 TOX, 6 FRZ); BattlemonBattle.cpp
// static_asserts that.

#include "BattlemonMega.h"

#include <cstdint>
#include <cstring>
#include <string>

namespace BattlemonHeldItems
{
enum class Kind : uint8_t
{
    TypeBoost,    // +20% to moves of one type
    ChoiceBand,   // physical x1.5, locks the first move used
    ChoiceSpecs,  // special x1.5, locks the first move used
    ChoiceScarf,  // speed x1.5, locks the first move used
    MuscleBand,   // physical x1.1
    WiseGlasses,  // special x1.1
    LifeOrb,      // damage x1.3, 10% of max HP lost per attack
    ExpertBelt,   // super effective hits x1.2
    FocusSash,    // survives one hit from full HP at 1 HP, then is used up
    Leftovers,    // heals 1/16 of max HP every round
    BlackSludge,  // like Leftovers for a Poison type, hurts anything else by 1/8
    HealBerry,    // eaten at half HP or less
    StatusBerry,  // eaten when the matching status lands
    LuckyEgg,     // +50% experience
    Everstone,    // breeding: passes its holder's nature on
    DestinyKnot,  // breeding: five IVs are inherited instead of three
    MachoBrace,   // EV yields doubled
    PowerItem,    // +8 EVs in stat `arg` (Stat order) after every win
    StatItem,     // multiplies the stats in bitmask `arg` (1 << Stat index) by `mul`, only for species in `type` (csv) if set
    Eviolite,     // Def and SpD x1.5 while the holder can still evolve
    CritItem,     // raises the holder's critical-hit stage by one
    ExpShare,     // holder earns experience even without fighting
    SootheBell,   // friendship rises faster
    EvoItem,      // no battle effect; some Pokemon evolve when traded holding it, or on a level-up
    ResistBerry,  // halves one super-effective hit of `type` (Chilan: any Normal hit), then is eaten
    PinchBerry,   // at 1/4 HP: +1 stage of BmStat `arg` (7 = critical-hit rate, 8 = +2 to a random stat)
    QuarterBerry, // at 1/4 HP: heals a third of max HP (Figy, Wiki, Mago, Aguav, Iapapa)
    ConfuseBerry, // cures confusion (Persim)
    TypeItem,     // no boost; sets the type of Judgment / Multi-Attack / Techno Blast (Memories, Drives)
    AmuletCoin,   // doubles the points a win pays
    Battle        // holdable; its effect lives in the battle engine (BattlemonMovesExtra.cpp and friends)
};

struct Entry
{
    char const* name;
    Kind kind;
    char const* type; // TypeBoost: the move type
    int32_t arg;      // HealBerry: HP healed (negative = that percent of max HP); StatusBerry: the status, 255 = any
    float mul = 1.0f; // StatItem multiplier
};

constexpr Entry TABLE[] = {
    {"CHARCOAL", Kind::TypeBoost, "FIRE", 0},       {"MYSTICWATER", Kind::TypeBoost, "WATER", 0},
    {"MIRACLESEED", Kind::TypeBoost, "GRASS", 0},   {"MAGNET", Kind::TypeBoost, "ELECTRIC", 0},
    {"NEVERMELTICE", Kind::TypeBoost, "ICE", 0},    {"BLACKBELT", Kind::TypeBoost, "FIGHTING", 0},
    {"POISONBARB", Kind::TypeBoost, "POISON", 0},   {"SOFTSAND", Kind::TypeBoost, "GROUND", 0},
    {"SHARPBEAK", Kind::TypeBoost, "FLYING", 0},    {"TWISTEDSPOON", Kind::TypeBoost, "PSYCHIC", 0},
    {"SILVERPOWDER", Kind::TypeBoost, "BUG", 0},    {"HARDSTONE", Kind::TypeBoost, "ROCK", 0},
    {"SPELLTAG", Kind::TypeBoost, "GHOST", 0},      {"DRAGONFANG", Kind::TypeBoost, "DRAGON", 0},
    {"BLACKGLASSES", Kind::TypeBoost, "DARK", 0},   {"METALCOAT", Kind::TypeBoost, "STEEL", 0},
    {"SILKSCARF", Kind::TypeBoost, "NORMAL", 0},
    {"CHOICEBAND", Kind::ChoiceBand, "", 0},        {"CHOICESPECS", Kind::ChoiceSpecs, "", 0},
    {"CHOICESCARF", Kind::ChoiceScarf, "", 0},      {"MUSCLEBAND", Kind::MuscleBand, "", 0},
    {"WISEGLASSES", Kind::WiseGlasses, "", 0},      {"LIFEORB", Kind::LifeOrb, "", 0},
    {"EXPERTBELT", Kind::ExpertBelt, "", 0},        {"FOCUSSASH", Kind::FocusSash, "", 0},
    {"LEFTOVERS", Kind::Leftovers, "", 0},          {"BLACKSLUDGE", Kind::BlackSludge, "", 0},
    {"ORANBERRY", Kind::HealBerry, "", 10},         {"SITRUSBERRY", Kind::HealBerry, "", -25},
    {"CHERIBERRY", Kind::StatusBerry, "", 2},       {"CHESTOBERRY", Kind::StatusBerry, "", 3},
    {"PECHABERRY", Kind::StatusBerry, "", 4},       {"RAWSTBERRY", Kind::StatusBerry, "", 1},
    {"ASPEARBERRY", Kind::StatusBerry, "", 6},      {"LUMBERRY", Kind::StatusBerry, "", 255},
    {"LUCKYEGG", Kind::LuckyEgg, "", 0},            {"EVERSTONE", Kind::Everstone, "", 0},
    {"DESTINYKNOT", Kind::DestinyKnot, "", 0},
    {"MACHOBRACE", Kind::MachoBrace, "", 0},        {"POWERWEIGHT", Kind::PowerItem, "", 0},
    {"POWERBRACER", Kind::PowerItem, "", 1},        {"POWERBELT", Kind::PowerItem, "", 2},
    {"POWERLENS", Kind::PowerItem, "", 3},          {"POWERBAND", Kind::PowerItem, "", 4},
    {"POWERANKLET", Kind::PowerItem, "", 5},
    {"ASSAULTVEST", Kind::StatItem, "", 1 << 4, 1.5f},
    {"LIGHTBALL", Kind::StatItem, "PIKACHU", (1 << 1) | (1 << 3), 2.0f},
    {"THICKCLUB", Kind::StatItem, "CUBONE,MAROWAK", 1 << 1, 2.0f},
    {"DEEPSEATOOTH", Kind::StatItem, "CLAMPERL", 1 << 3, 2.0f},
    {"DEEPSEASCALE", Kind::StatItem, "CLAMPERL", 1 << 4, 2.0f},
    {"METALPOWDER", Kind::StatItem, "DITTO", 1 << 2, 1.5f},
    {"QUICKPOWDER", Kind::StatItem, "DITTO", 1 << 5, 2.0f},
    {"SOULDEW", Kind::StatItem, "LATIAS,LATIOS", (1 << 3) | (1 << 4), 1.5f},
    {"EVIOLITE", Kind::Eviolite, "", 0},
    {"SCOPELENS", Kind::CritItem, "", 0},
    {"RAZORCLAW", Kind::CritItem, "", 0},
    {"EXPSHARE", Kind::ExpShare, "", 0},
    {"SOOTHEBELL", Kind::SootheBell, "", 0},
    {"KINGSROCK", Kind::EvoItem, "", 0},      {"DRAGONSCALE", Kind::EvoItem, "", 0},
    {"UPGRADE", Kind::EvoItem, "", 0},        {"DUBIOUSDISC", Kind::EvoItem, "", 0},
    {"ELECTIRIZER", Kind::EvoItem, "", 0},    {"MAGMARIZER", Kind::EvoItem, "", 0},
    {"PROTECTOR", Kind::EvoItem, "", 0},      {"REAPERCLOTH", Kind::EvoItem, "", 0},
    {"RAZORFANG", Kind::EvoItem, "", 0},      {"PRISMSCALE", Kind::EvoItem, "", 0},
    {"OVALSTONE", Kind::EvoItem, "", 0},      {"SACHET", Kind::EvoItem, "", 0},
    {"WHIPPEDDREAM", Kind::EvoItem, "", 0},   {"STRAWBERRYSWEET", Kind::EvoItem, "", 0},
    {"BERRYSWEET", Kind::EvoItem, "", 0},     {"LOVESWEET", Kind::EvoItem, "", 0},
    {"STARSWEET", Kind::EvoItem, "", 0},      {"CLOVERSWEET", Kind::EvoItem, "", 0},
    {"FLOWERSWEET", Kind::EvoItem, "", 0},    {"RIBBONSWEET", Kind::EvoItem, "", 0},
    // Type-resist berries
    {"OCCABERRY", Kind::ResistBerry, "FIRE", 0},      {"PASSHOBERRY", Kind::ResistBerry, "WATER", 0},
    {"WACANBERRY", Kind::ResistBerry, "ELECTRIC", 0}, {"RINDOBERRY", Kind::ResistBerry, "GRASS", 0},
    {"YACHEBERRY", Kind::ResistBerry, "ICE", 0},      {"CHOPLEBERRY", Kind::ResistBerry, "FIGHTING", 0},
    {"KEBIABERRY", Kind::ResistBerry, "POISON", 0},   {"SHUCABERRY", Kind::ResistBerry, "GROUND", 0},
    {"COBABERRY", Kind::ResistBerry, "FLYING", 0},    {"PAYAPABERRY", Kind::ResistBerry, "PSYCHIC", 0},
    {"TANGABERRY", Kind::ResistBerry, "BUG", 0},      {"CHARTIBERRY", Kind::ResistBerry, "ROCK", 0},
    {"KASIBBERRY", Kind::ResistBerry, "GHOST", 0},    {"HABANBERRY", Kind::ResistBerry, "DRAGON", 0},
    {"COLBURBERRY", Kind::ResistBerry, "DARK", 0},    {"BABIRIBERRY", Kind::ResistBerry, "STEEL", 0},
    {"ROSELIBERRY", Kind::ResistBerry, "FAIRY", 0},   {"CHILANBERRY", Kind::ResistBerry, "NORMAL", 0},
    // Pinch berries (BmStat: 0 Atk, 1 Def, 2 SpA, 3 SpD, 4 Spe)
    {"LIECHIBERRY", Kind::PinchBerry, "", 0},  {"GANLONBERRY", Kind::PinchBerry, "", 1},
    {"PETAYABERRY", Kind::PinchBerry, "", 2},  {"APICOTBERRY", Kind::PinchBerry, "", 3},
    {"SALACBERRY", Kind::PinchBerry, "", 4},   {"LANSATBERRY", Kind::PinchBerry, "", 7},
    {"STARFBERRY", Kind::PinchBerry, "", 8},
    {"FIGYBERRY", Kind::QuarterBerry, "", -33}, {"WIKIBERRY", Kind::QuarterBerry, "", -33},
    {"MAGOBERRY", Kind::QuarterBerry, "", -33}, {"AGUAVBERRY", Kind::QuarterBerry, "", -33},
    {"IAPAPABERRY", Kind::QuarterBerry, "", -33},
    {"PERSIMBERRY", Kind::ConfuseBerry, "", 0},
    // Plates boost their type and set Judgment's; Memories and Drives only set Multi-Attack's / Techno Blast's.
    {"FLAMEPLATE", Kind::TypeBoost, "FIRE", 0},     {"SPLASHPLATE", Kind::TypeBoost, "WATER", 0},
    {"ZAPPLATE", Kind::TypeBoost, "ELECTRIC", 0},   {"MEADOWPLATE", Kind::TypeBoost, "GRASS", 0},
    {"ICICLEPLATE", Kind::TypeBoost, "ICE", 0},     {"FISTPLATE", Kind::TypeBoost, "FIGHTING", 0},
    {"TOXICPLATE", Kind::TypeBoost, "POISON", 0},   {"EARTHPLATE", Kind::TypeBoost, "GROUND", 0},
    {"SKYPLATE", Kind::TypeBoost, "FLYING", 0},     {"MINDPLATE", Kind::TypeBoost, "PSYCHIC", 0},
    {"INSECTPLATE", Kind::TypeBoost, "BUG", 0},     {"STONEPLATE", Kind::TypeBoost, "ROCK", 0},
    {"SPOOKYPLATE", Kind::TypeBoost, "GHOST", 0},   {"DRACOPLATE", Kind::TypeBoost, "DRAGON", 0},
    {"DREADPLATE", Kind::TypeBoost, "DARK", 0},     {"IRONPLATE", Kind::TypeBoost, "STEEL", 0},
    {"PIXIEPLATE", Kind::TypeBoost, "FAIRY", 0},
    {"FIREMEMORY", Kind::TypeItem, "FIRE", 0},         {"WATERMEMORY", Kind::TypeItem, "WATER", 0},
    {"ELECTRICMEMORY", Kind::TypeItem, "ELECTRIC", 0}, {"GRASSMEMORY", Kind::TypeItem, "GRASS", 0},
    {"ICEMEMORY", Kind::TypeItem, "ICE", 0},           {"FIGHTINGMEMORY", Kind::TypeItem, "FIGHTING", 0},
    {"POISONMEMORY", Kind::TypeItem, "POISON", 0},     {"GROUNDMEMORY", Kind::TypeItem, "GROUND", 0},
    {"FLYINGMEMORY", Kind::TypeItem, "FLYING", 0},     {"PSYCHICMEMORY", Kind::TypeItem, "PSYCHIC", 0},
    {"BUGMEMORY", Kind::TypeItem, "BUG", 0},           {"ROCKMEMORY", Kind::TypeItem, "ROCK", 0},
    {"GHOSTMEMORY", Kind::TypeItem, "GHOST", 0},       {"DRAGONMEMORY", Kind::TypeItem, "DRAGON", 0},
    {"DARKMEMORY", Kind::TypeItem, "DARK", 0},         {"STEELMEMORY", Kind::TypeItem, "STEEL", 0},
    {"FAIRYMEMORY", Kind::TypeItem, "FAIRY", 0},
    {"BURNDRIVE", Kind::TypeItem, "FIRE", 0},   {"CHILLDRIVE", Kind::TypeItem, "ICE", 0},
    {"DOUSEDRIVE", Kind::TypeItem, "WATER", 0}, {"SHOCKDRIVE", Kind::TypeItem, "ELECTRIC", 0},
    {"AMULETCOIN", Kind::AmuletCoin, "", 0},
    // Effects handled by the battle engine itself.
    {"LEPPABERRY", Kind::Battle, "", 0},     {"SHEDSHELL", Kind::Battle, "", 0},
    {"SMOKEBALL", Kind::Battle, "", 0},      {"AIRBALLOON", Kind::Battle, "", 0},
    {"FLAMEORB", Kind::Battle, "", 0},       {"TOXICORB", Kind::Battle, "", 0},
    {"ROCKYHELMET", Kind::Battle, "", 0},    {"WHITEHERB", Kind::Battle, "", 0},
    {"MENTALHERB", Kind::Battle, "", 0},     {"POWERHERB", Kind::Battle, "", 0},
    {"BRIGHTPOWDER", Kind::Battle, "", 0},   {"WIDELENS", Kind::Battle, "", 0},
    {"ZOOMLENS", Kind::Battle, "", 0},       {"METRONOME", Kind::Battle, "", 0},
    {"SHELLBELL", Kind::Battle, "", 0},      {"BIGROOT", Kind::Battle, "", 0},
    {"LIGHTCLAY", Kind::Battle, "", 0},      {"HEATROCK", Kind::Battle, "", 0},
    {"DAMPROCK", Kind::Battle, "", 0},       {"SMOOTHROCK", Kind::Battle, "", 0},
    {"ICYROCK", Kind::Battle, "", 0},        {"GRIPCLAW", Kind::Battle, "", 0},
    {"BINDINGBAND", Kind::Battle, "", 0},    {"REDCARD", Kind::Battle, "", 0},
    {"EJECTBUTTON", Kind::Battle, "", 0},    {"WEAKNESSPOLICY", Kind::Battle, "", 0},
    {"HEAVYDUTYBOOTS", Kind::Battle, "", 0}, {"SAFETYGOGGLES", Kind::Battle, "", 0},
    {"PROTECTIVEPADS", Kind::Battle, "", 0}, {"STICKYBARB", Kind::Battle, "", 0},
    {"IRONBALL", Kind::Battle, "", 0},       {"LAGGINGTAIL", Kind::Battle, "", 0},
    {"FULLINCENSE", Kind::Battle, "", 0},    {"LUCKYPUNCH", Kind::Battle, "", 0},
    {"LEEK", Kind::Battle, "", 0},           {"THROATSPRAY", Kind::Battle, "", 0},
    {"BLUNDERPOLICY", Kind::Battle, "", 0},  {"ROOMSERVICE", Kind::Battle, "", 0},
    {"ADRENALINEORB", Kind::Battle, "", 0},
    // Gen 8-9 held items and Quick Claw (effects in BattlemonBattle.cpp, BattlemonField.cpp and the Extra files).
    {"BOOSTERENERGY", Kind::Battle, "", 0},  {"COVERTCLOAK", Kind::Battle, "", 0},
    {"LOADEDDICE", Kind::Battle, "", 0},     {"CLEARAMULET", Kind::Battle, "", 0},
    {"MIRRORHERB", Kind::Battle, "", 0},     {"PUNCHINGGLOVE", Kind::Battle, "", 0},
    {"ABILITYSHIELD", Kind::Battle, "", 0},  {"QUICKCLAW", Kind::Battle, "", 0},
    {"UTILITYUMBRELLA", Kind::Battle, "", 0},
    // Gems: one use of a move of their type at 1.3x power, then gone.
    {"NORMALGEM", Kind::Battle, "", 0}, {"FIREGEM", Kind::Battle, "", 0}, {"WATERGEM", Kind::Battle, "", 0},
    {"ELECTRICGEM", Kind::Battle, "", 0}, {"GRASSGEM", Kind::Battle, "", 0}, {"ICEGEM", Kind::Battle, "", 0},
    {"FIGHTINGGEM", Kind::Battle, "", 0}, {"POISONGEM", Kind::Battle, "", 0}, {"GROUNDGEM", Kind::Battle, "", 0},
    {"FLYINGGEM", Kind::Battle, "", 0}, {"PSYCHICGEM", Kind::Battle, "", 0}, {"BUGGEM", Kind::Battle, "", 0},
    {"ROCKGEM", Kind::Battle, "", 0}, {"GHOSTGEM", Kind::Battle, "", 0}, {"DRAGONGEM", Kind::Battle, "", 0},
    {"DARKGEM", Kind::Battle, "", 0}, {"STEELGEM", Kind::Battle, "", 0}, {"FAIRYGEM", Kind::Battle, "", 0},
};

inline Entry const* Find(std::string const& item)
{
    for (Entry const& e : TABLE)
        if (item == e.name)
            return &e;
    return nullptr;
}

inline bool IsHoldable(std::string const& item)
{
    for (BattlemonMega::Entry const& mega : BattlemonMega::TABLE)
        if (*mega.stone && item == mega.stone)
            return true; // Mega Stones: no effect until their Pokemon Mega Evolves (BmRoundStart)
    return Find(item) != nullptr;
}

inline bool Is(std::string const& item, Kind kind)
{
    Entry const* e = Find(item);
    return e && e->kind == kind;
}

inline bool IsChoice(std::string const& item)
{
    Entry const* e = Find(item);
    return e && (e->kind == Kind::ChoiceBand || e->kind == Kind::ChoiceSpecs || e->kind == Kind::ChoiceScarf);
}

inline bool SpeciesListed(char const* csv, std::string const& species)
{
    std::string const list = std::string(",") + csv + ",";
    return list.find("," + species + ",") != std::string::npos;
}

// Multiplier on one of the holder's own stats (Stat order; HP never changes) before stat stages.
inline float StatMul(std::string const& item, std::string const& species, uint8_t stat, bool canEvolve)
{
    Entry const* e = Find(item);
    if (!e)
        return 1.0f;
    if (e->kind == Kind::Eviolite)
        return canEvolve && (stat == 2 || stat == 4) ? 1.5f : 1.0f;
    if (e->kind != Kind::StatItem || !(e->arg & (1 << stat)))
        return 1.0f;
    return !*e->type || SpeciesListed(e->type, species) ? e->mul : 1.0f;
}

inline int CritBonus(std::string const& item)
{
    return Is(item, Kind::CritItem) ? 1 : 0;
}

// Multiplier on the attacker's offence for one move.
inline float AttackMul(std::string const& item, std::string const& category, std::string const& moveType)
{
    Entry const* e = Find(item);
    if (!e)
        return 1.0f;
    switch (e->kind)
    {
        case Kind::TypeBoost: return moveType == e->type ? 1.2f : 1.0f;
        case Kind::ChoiceBand: return category == "Physical" ? 1.5f : 1.0f;
        case Kind::ChoiceSpecs: return category == "Special" ? 1.5f : 1.0f;
        case Kind::MuscleBand: return category == "Physical" ? 1.1f : 1.0f;
        case Kind::WiseGlasses: return category == "Special" ? 1.1f : 1.0f;
        case Kind::LifeOrb: return 1.3f;
        default: return 1.0f;
    }
}

inline float SpeedMul(std::string const& item)
{
    return Is(item, Kind::ChoiceScarf) ? 1.5f : 1.0f;
}

// Applied after type effectiveness is known.
inline float AfterEffMul(std::string const& item, float effectiveness)
{
    return Is(item, Kind::ExpertBelt) && effectiveness > 1.0f ? 1.2f : 1.0f;
}

inline float ExpMul(std::string const& item)
{
    return Is(item, Kind::LuckyEgg) ? 1.5f : 1.0f;
}

// Adjusts the EVs a win is about to grant (Stat order): Macho Brace doubles them, a Power item adds 8 to its stat.
inline void ScaleEvs(std::string const& item, uint16_t (&gain)[6])
{
    Entry const* e = Find(item);
    if (!e)
        return;
    if (e->kind == Kind::MachoBrace)
        for (uint16_t& g : gain)
            g = static_cast<uint16_t>(g * 2);
    else if (e->kind == Kind::PowerItem)
        gain[e->arg] = static_cast<uint16_t>(gain[e->arg] + 8);
}

// HP lost by a Life Orb holder after dealing damage.
inline int32_t LifeOrbRecoil(std::string const& item, int32_t maxHp)
{
    return Is(item, Kind::LifeOrb) ? (maxHp / 10 > 1 ? maxHp / 10 : 1) : 0;
}

// End-of-round HP change: positive heals, negative hurts.
inline int32_t EndOfRoundHp(std::string const& item, int32_t maxHp, bool isPoisonType)
{
    int32_t const sixteenth = maxHp / 16 > 1 ? maxHp / 16 : 1;
    if (Is(item, Kind::Leftovers))
        return sixteenth;
    if (Is(item, Kind::BlackSludge))
        return isPoisonType ? sixteenth : -(maxHp / 8 > 1 ? maxHp / 8 : 1);
    return 0;
}

// A Focus Sash holder at full HP that would be knocked out is left at 1 HP.
inline bool SashSaves(std::string const& item, int32_t hp, int32_t maxHp, int32_t damage)
{
    return Is(item, Kind::FocusSash) && hp == maxHp && damage >= hp;
}

struct BerryUse
{
    bool eat = false;
    int32_t heal = 0;     // HP restored
    bool cure = false;    // status removed
    bool cureConfusion = false;
    int8_t stat = -1;     // PinchBerry: the stat to raise (see Kind::PinchBerry)
};

// Whether a berry is eaten now, given the holder's HP and status (BmStatus numbering). Gluttony eats the
// quarter-HP berries at half HP instead.
inline BerryUse Berry(std::string const& item, int32_t hp, int32_t maxHp, uint8_t status, bool confused = false,
                      bool gluttony = false)
{
    BerryUse use;
    Entry const* e = Find(item);
    if (!e || hp <= 0)
        return use;
    bool const pinch = hp * (gluttony ? 2 : 4) <= maxHp;
    if (e->kind == Kind::HealBerry && hp * 2 <= maxHp && hp < maxHp)
    {
        use.eat = true;
        use.heal = e->arg >= 0 ? e->arg : maxHp * -e->arg / 100;
    }
    else if (e->kind == Kind::QuarterBerry && pinch && hp < maxHp)
    {
        use.eat = true;
        use.heal = maxHp * -e->arg / 100;
    }
    else if (e->kind == Kind::PinchBerry && pinch)
    {
        use.eat = true;
        use.stat = static_cast<int8_t>(e->arg);
    }
    else if (e->kind == Kind::ConfuseBerry && confused)
    {
        use.eat = true;
        use.cureConfusion = true;
    }
    else if (e->kind == Kind::StatusBerry && (status != 0 || (e->arg == 255 && confused)))
    {
        bool const poison = e->arg == 4 && (status == 4 || status == 5); // Pecha cures bad poison too
        if (e->arg == 255 || e->arg == status || poison)
        {
            use.eat = true;
            use.cure = status != 0;
            use.cureConfusion = e->arg == 255 && confused; // Lum cures confusion too
        }
    }
    return use;
}

// A resist berry that halves this hit: its type matches and the hit is super effective (Chilan: any Normal hit).
inline bool ResistBerry(std::string const& item, std::string const& moveType, float effectiveness)
{
    Entry const* e = Find(item);
    return e && e->kind == Kind::ResistBerry && moveType == e->type
        && (effectiveness > 1.0f || moveType == "NORMAL");
}

// The type a Plate, Memory or Drive gives Judgment, Multi-Attack and Techno Blast; "" if none.
inline std::string ItemType(std::string const& item)
{
    Entry const* e = Find(item);
    if (!e || (e->kind != Kind::TypeItem && !(e->kind == Kind::TypeBoost && std::strstr(e->name, "PLATE"))))
        return "";
    return e->type;
}

inline bool IsBerryItem(std::string const& item)
{
    return item.size() > 5 && item.compare(item.size() - 5, 5, "BERRY") == 0;
}
} // namespace BattlemonHeldItems

#endif
