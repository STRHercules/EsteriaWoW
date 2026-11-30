#ifndef BATTLEMON_TMS_H
#define BATTLEMON_TMS_H

// The Technical and Hidden Machines: which move each TM / HM item teaches. Our own table (the catalog items carry no
// move): TM01-TM92 follow the Generation 4 list, TM93-TM100 add later favourites, HM01-HM06 are Cut, Fly, Surf,
// Strength, Defog and Rock Smash. A machine is never used up; it teaches a Pokemon whose level-up or tutor pool has
// the move. Header-only so tests/test_tms.py can read it and tools/gen_tm_items.py can write the item SQL from it.

#include <cstring>
#include <string>

namespace BattlemonTms
{
struct Machine
{
    char const* item;
    char const* move;
};

constexpr Machine TABLE[] = {
    {"TM01", "FOCUSPUNCH"}, {"TM02", "DRAGONCLAW"}, {"TM03", "WATERPULSE"}, {"TM04", "CALMMIND"}, {"TM05", "ROAR"},
    {"TM06", "TOXIC"}, {"TM07", "HAIL"}, {"TM08", "BULKUP"}, {"TM09", "BULLETSEED"}, {"TM10", "HIDDENPOWER"},
    {"TM11", "SUNNYDAY"}, {"TM12", "TAUNT"}, {"TM13", "ICEBEAM"}, {"TM14", "BLIZZARD"}, {"TM15", "HYPERBEAM"},
    {"TM16", "LIGHTSCREEN"}, {"TM17", "PROTECT"}, {"TM18", "RAINDANCE"}, {"TM19", "GIGADRAIN"}, {"TM20", "SAFEGUARD"},
    {"TM21", "FRUSTRATION"}, {"TM22", "SOLARBEAM"}, {"TM23", "IRONTAIL"}, {"TM24", "THUNDERBOLT"}, {"TM25", "THUNDER"},
    {"TM26", "EARTHQUAKE"}, {"TM27", "RETURN"}, {"TM28", "DIG"}, {"TM29", "PSYCHIC"}, {"TM30", "SHADOWBALL"},
    {"TM31", "BRICKBREAK"}, {"TM32", "DOUBLETEAM"}, {"TM33", "REFLECT"}, {"TM34", "SHOCKWAVE"},
    {"TM35", "FLAMETHROWER"}, {"TM36", "SLUDGEBOMB"}, {"TM37", "SANDSTORM"}, {"TM38", "FIREBLAST"},
    {"TM39", "ROCKTOMB"}, {"TM40", "AERIALACE"}, {"TM41", "TORMENT"}, {"TM42", "FACADE"}, {"TM43", "SECRETPOWER"},
    {"TM44", "REST"}, {"TM45", "ATTRACT"}, {"TM46", "THIEF"}, {"TM47", "STEELWING"}, {"TM48", "SKILLSWAP"},
    {"TM49", "SNATCH"}, {"TM50", "OVERHEAT"}, {"TM51", "ROOST"}, {"TM52", "FOCUSBLAST"}, {"TM53", "ENERGYBALL"},
    {"TM54", "FALSESWIPE"}, {"TM55", "BRINE"}, {"TM56", "FLING"}, {"TM57", "CHARGEBEAM"}, {"TM58", "ENDURE"},
    {"TM59", "DRAGONPULSE"}, {"TM60", "DRAINPUNCH"}, {"TM61", "WILLOWISP"}, {"TM62", "SILVERWIND"},
    {"TM63", "EMBARGO"}, {"TM64", "EXPLOSION"}, {"TM65", "SHADOWCLAW"}, {"TM66", "PAYBACK"}, {"TM67", "RECYCLE"},
    {"TM68", "GIGAIMPACT"}, {"TM69", "ROCKPOLISH"}, {"TM70", "FLASH"}, {"TM71", "STONEEDGE"}, {"TM72", "AVALANCHE"},
    {"TM73", "THUNDERWAVE"}, {"TM74", "GYROBALL"}, {"TM75", "SWORDSDANCE"}, {"TM76", "STEALTHROCK"},
    {"TM77", "PSYCHUP"}, {"TM78", "CAPTIVATE"}, {"TM79", "DARKPULSE"}, {"TM80", "ROCKSLIDE"}, {"TM81", "XSCISSOR"},
    {"TM82", "SLEEPTALK"}, {"TM83", "NATURALGIFT"}, {"TM84", "POISONJAB"}, {"TM85", "DREAMEATER"},
    {"TM86", "GRASSKNOT"}, {"TM87", "SWAGGER"}, {"TM88", "PLUCK"}, {"TM89", "UTURN"}, {"TM90", "SUBSTITUTE"},
    {"TM91", "FLASHCANNON"}, {"TM92", "TRICKROOM"}, {"TM93", "WILDCHARGE"}, {"TM94", "SCALD"}, {"TM95", "SNARL"},
    {"TM96", "VOLTSWITCH"}, {"TM97", "DAZZLINGGLEAM"}, {"TM98", "BULLDOZE"}, {"TM99", "LOWSWEEP"},
    {"TM100", "NASTYPLOT"}, {"HM01", "CUT"}, {"HM02", "FLY"}, {"HM03", "SURF"}, {"HM04", "STRENGTH"},
    {"HM05", "DEFOG"}, {"HM06", "ROCKSMASH"},
};

// The move `item` teaches, or "" when it is not a machine.
inline std::string MoveFor(std::string const& item)
{
    for (Machine const& m : TABLE)
        if (item == m.item)
            return m.move;
    return "";
}
} // namespace BattlemonTms

#endif
