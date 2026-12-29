#include "BattlemonMgr.h"
#include "BattlemonChat.h"
#include "BattlemonOverworld.h"

#include "Chat.h"
#include "Containers.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellMgr.h"
#include "StringFormat.h"
#include "Tokenize.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <mutex>
#include <unordered_map>

// Riding Pokemon (Party > MORE > RIDE, /bm ride, the Party page's action bar buttons): instead of the games' Fly, Surf and Cut, a big enough Pokemon of the
// party carries its trainer as a mount with its own model.
//  - LAND (Arcanine, Rapidash, Mudsdale...): a fast ground mount anywhere a WoW mount works, the dungeons that allow
//    mounts (Zul'Farrak...) included. A FLY Pokemon stays on the ground there.
//  - SURF (Lapras, Gyarados, Wailord...): walks on the water at mount speed; it only starts in or at the water and
//    lets you off when you reach land. Three badges.
//  - FLY (Pidgeot, Charizard, Dragonite...): flies, also over the old continents. Five badges.
// The mount is the stock Swift White Steed aura (speed and the usual dismount rules: combat, indoors, logging out)
// with the Pokemon's display put over it; flying and water walking are movement flags kept on while it lasts.

namespace
{
enum class Ride : uint8 { None, Land, Surf, Fly };

struct Rider
{
    Ride kind = Ride::None;
    uint32 ownedId = 0;
    uint32 display = 0;
    uint32 airDisplay = 0;  // the flying model while airborne (AIR_MODEL species); 0: the same model throughout
    uint32 checkMs = 0;
    Ride species = Ride::None; // what it is by nature: a flyer in a dungeon has kind Land

    bool Shows(uint32 shown) const { return shown == display || (airDisplay && shown == airDisplay); }
};

constexpr uint32 MountSpell = 23228;    // Swift White Steed: mounted, +100% speed
constexpr uint32 SlowFallSpell = 130;   // a rider dropped mid-air floats down
constexpr float FlySpeedRate = 3.8f;    // 280% flying, like an epic flying mount
constexpr uint8 SurfBadges = 3;
constexpr uint8 FlyBadges = 5;
// Each rideable model's mount display (its overworld display + this) carries its riding size: a mount draws at its
// display's scale, not the object scale the overworld sizes Pokemon with. tools/stage_ride_mounts.py adds them.
constexpr uint32 RideDisplayOffset = 400000;
constexpr uint32 AirCheckMs = 250;      // how soon takeoff and landing swap the model

// Flying mounts whose Pixelmon flight is a different, spread-wing model (the "(Flying)" forms; same palette): in the
// air they switch to it. The others carry their flight clip in their own model (tools/pixelmon/fly_clip.py).
constexpr char const* AIR_MODEL[] = {
    "PIDGEOT", "FLYGON", "STARAPTOR", "BRAVIARY", "CORVIKNIGHT", "HONCHKROW", "LUGIA", "HOOH", "ZAPDOS", "MOLTRES",
    "ARTICUNO", "SWELLOW", "STARAVIA",
};

// The flying twin of a ground form's variant: base (no variant) -> pixelmon:base:none:flying, "...:always" ->
// "...:flying"; anything else (Megas...) has none.
std::string AirVariant(std::string const& variant)
{
    if (variant.empty())
        return "pixelmon:base:none:flying";
    std::string const always = ":always";
    if (variant.size() > always.size() && variant.compare(variant.size() - always.size(), always.size(), always) == 0)
        return variant.substr(0, variant.size() - always.size()) + ":flying";
    return {};
}

struct Rideable
{
    char const* species;
    Ride kind;
};

constexpr Rideable RIDEABLE[] = {
    // Fly
    {"CHARIZARD", Ride::Fly}, {"PIDGEOT", Ride::Fly}, {"DRAGONITE", Ride::Fly}, {"AERODACTYL", Ride::Fly},
    {"SALAMENCE", Ride::Fly}, {"ALTARIA", Ride::Fly}, {"FLYGON", Ride::Fly}, {"TOGEKISS", Ride::Fly},
    {"STARAPTOR", Ride::Fly}, {"BRAVIARY", Ride::Fly}, {"MANDIBUZZ", Ride::Fly}, {"NOIVERN", Ride::Fly},
    {"CORVIKNIGHT", Ride::Fly}, {"SKARMORY", Ride::Fly}, {"FEAROW", Ride::Fly}, {"HONCHKROW", Ride::Fly},
    {"TALONFLAME", Ride::Fly}, {"ARCHEOPS", Ride::Fly}, {"HYDREIGON", Ride::Fly}, {"LATIAS", Ride::Fly},
    {"LATIOS", Ride::Fly}, {"LUGIA", Ride::Fly}, {"HOOH", Ride::Fly}, {"RAYQUAZA", Ride::Fly},
    {"ZAPDOS", Ride::Fly}, {"MOLTRES", Ride::Fly}, {"ARTICUNO", Ride::Fly}, {"TROPIUS", Ride::Fly},
    {"DRAGAPULT", Ride::Fly}, {"SWELLOW", Ride::Fly}, {"UNFEZANT", Ride::Fly}, {"STARAVIA", Ride::Fly},
    // Surf
    {"LAPRAS", Ride::Surf}, {"GYARADOS", Ride::Surf}, {"WAILORD", Ride::Surf}, {"WAILMER", Ride::Surf},
    {"SHARPEDO", Ride::Surf}, {"MILOTIC", Ride::Surf}, {"KINGDRA", Ride::Surf}, {"DEWGONG", Ride::Surf},
    {"LANTURN", Ride::Surf}, {"MANTINE", Ride::Surf}, {"TENTACRUEL", Ride::Surf}, {"KYOGRE", Ride::Surf},
    {"PRIMARINA", Ride::Surf}, {"SAMUROTT", Ride::Surf}, {"SWAMPERT", Ride::Surf}, {"FERALIGATR", Ride::Surf},
    {"BLASTOISE", Ride::Surf}, {"VAPOREON", Ride::Surf}, {"SEAKING", Ride::Surf}, {"STARMIE", Ride::Surf},
    {"CLOYSTER", Ride::Surf}, {"WALREIN", Ride::Surf}, {"HUNTAIL", Ride::Surf}, {"GOREBYSS", Ride::Surf},
    {"RELICANTH", Ride::Surf}, {"FLOATZEL", Ride::Surf}, {"BASCULEGION", Ride::Surf}, {"DONDOZO", Ride::Surf},
    {"PALAFIN", Ride::Surf}, {"EMPOLEON", Ride::Surf}, {"GASTRODON", Ride::Surf}, {"QUAGSIRE", Ride::Surf},
    // Land
    {"ARCANINE", Ride::Land}, {"RAPIDASH", Ride::Land}, {"TAUROS", Ride::Land}, {"MUDSDALE", Ride::Land},
    {"STOUTLAND", Ride::Land}, {"LUXRAY", Ride::Land}, {"ENTEI", Ride::Land}, {"RAIKOU", Ride::Land},
    {"SUICUNE", Ride::Land}, {"GOGOAT", Ride::Land}, {"URSARING", Ride::Land}, {"URSALUNA", Ride::Land},
    {"RHYHORN", Ride::Land}, {"RHYDON", Ride::Land}, {"RHYPERIOR", Ride::Land}, {"TORTERRA", Ride::Land},
    {"HOUNDOOM", Ride::Land}, {"MIGHTYENA", Ride::Land}, {"ZEBSTRIKA", Ride::Land}, {"ABSOL", Ride::Land},
    {"NIDOKING", Ride::Land}, {"NIDOQUEEN", Ride::Land}, {"SAWSBUCK", Ride::Land}, {"BOUFFALANT", Ride::Land},
    {"LYCANROC", Ride::Land}, {"ZACIAN", Ride::Land}, {"ZAMAZENTA", Ride::Land}, {"KORAIDON", Ride::Land},
    {"MIRAIDON", Ride::Land}, {"CYCLIZAR", Ride::Land}, {"WYRDEER", Ride::Land}, {"NINETALES", Ride::Land},
    {"KANGASKHAN", Ride::Land}, {"CAMERUPT", Ride::Land}, {"TYRANTRUM", Ride::Land}, {"GARCHOMP", Ride::Land},
    {"TYPHLOSION", Ride::Land}, {"MAMOSWINE", Ride::Land}, {"PILOSWINE", Ride::Land}, {"DONPHAN", Ride::Land},
    {"GIRAFARIG", Ride::Land}, {"FARIGIRAF", Ride::Land}, {"SNORLAX", Ride::Land}, {"PONYTA", Ride::Land},
    {"DODRIO", Ride::Land}, {"SKIDDO", Ride::Land}, {"LUCARIO", Ride::Land}, {"GROUDON", Ride::Land},
};

std::mutex s_lock;
std::unordered_map<ObjectGuid, Rider> s_riders;

Ride KindOf(BattlemonSpecies const* sp)
{
    if (sp)
        for (Rideable const& r : RIDEABLE)
            if (sp->internalName == r.species)
                return r.kind;
    return Ride::None;
}

char const* KindName(Ride kind)
{
    return kind == Ride::Fly ? "flying" : kind == Ride::Surf ? "surfing" : "riding";
}

// The battlemon_option holding the Pokemon the LAND, SURF or FLY button summons.
char const* RideOption(Ride kind)
{
    return kind == Ride::Fly ? "ridefly" : kind == Ride::Surf ? "ridesurf" : "rideland";
}

void Tell(Player* player, std::string const& text)
{
    ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
}

// The open world, or a dungeon where WoW mounts work (Spell::CheckCast's rule); never a battleground or arena.
bool MapAllowsRiding(Map* map)
{
    if (!map->Instanceable())
        return true;
    InstanceTemplate const* instance = sObjectMgr->GetInstanceTemplate(map->GetId());
    return map->IsDungeon() && instance && instance->AllowMount;
}

// Water under or right in front of the player (Surf starts at the shore).
bool AtWater(Player* player)
{
    if (player->IsInWater())
        return true;
    Map* map = player->GetMap();
    for (float d : { 0.0f, 3.0f, 6.0f })
    {
        Position const at = player->GetNearPosition(d, 0.0f);
        float const water = map->GetWaterLevel(at.GetPositionX(), at.GetPositionY());
        float const ground = map->GetHeight(player->GetPhaseMask(), at.GetPositionX(), at.GetPositionY(),
                                            at.GetPositionZ() + 5.0f);
        if (water > INVALID_HEIGHT && water > ground + 0.3f && std::fabs(water - player->GetPositionZ()) < 4.0f)
            return true;
    }
    return false;
}

void Stop(Player* player, Rider const& r, bool fell)
{
    if (r.kind == Ride::Fly)
    {
        player->SetCanFly(false);
        player->SetSpeed(MOVE_FLIGHT, 1.0f, true);
        if (fell && !player->IsMounted())
            player->AddAura(SlowFallSpell, player); // dismounted in the air: float down instead of falling
    }
    if (r.kind == Ride::Surf)
        player->SetWaterWalking(false);
    if (player->IsMounted() && r.Shows(player->GetUInt32Value(UNIT_FIELD_MOUNTDISPLAYID)))
        player->RemoveAurasByType(SPELL_AURA_MOUNTED);
}
}

void BattlemonMgr::RidePokemon(Player* player, std::string const& arg)
{
    Ride const wanted = arg == "LAND" ? Ride::Land : arg == "SURF" ? Ride::Surf : arg == "FLY" ? Ride::Fly : Ride::None;
    bool const random = arg == "RANDOM";
    uint32 ownedId = static_cast<uint32>(std::strtoul(arg.c_str(), nullptr, 10));
    uint32 const guid = player->GetGUID().GetCounter();

    Rider current;
    {
        std::lock_guard<std::mutex> g(s_lock);
        if (auto it = s_riders.find(player->GetGUID()); it != s_riders.end())
            current = it->second;
    }
    auto getOff = [&](Ride next)
    {
        bool const airborne = player->HasUnitMovementFlag(MOVEMENTFLAG_FLYING);
        {
            std::lock_guard<std::mutex> g(s_lock);
            s_riders.erase(player->GetGUID());
        }
        Stop(player, current, false);
        if (airborne && next != Ride::Fly)
            player->AddAura(SlowFallSpell, player); // a stray press in the sky must not be deadly
    };
    if (current.kind != Ride::None
        && (wanted != Ride::None ? current.species == wanted : random || !ownedId || ownedId == current.ownedId))
    {
        getOff(Ride::None);
        return;
    }
    if (player->IsInCombat() || HasActiveEncounter(player) || IsExternallyReserved(player->GetGUID())
        || player->IsInFlight() || !MapAllowsRiding(player->GetMap()) || !player->IsOutdoors())
    {
        Tell(player, "You can't ride a Pokémon here or now: outdoors, out of combat and where mounts are allowed.");
        return;
    }
    uint8 const badges = static_cast<uint8>(std::popcount(BadgeMask(guid)));

    BattlemonOwned row;
    if (random || wanted != Ride::None)
    {
        if (wanted != Ride::None)
        {
            row = LoadOwnedById(static_cast<uint32>(GetOption(guid, RideOption(wanted))));
            if (row.guid != guid || KindOf(GetSpecies(row.speciesId)) != wanted)
                row = {}; // none set, or traded away since
        }
        if (!row.id)
        {
            bool const surf = badges >= SurfBadges && AtWater(player);
            std::vector<BattlemonOwned> able;
            for (BattlemonOwned const& owned : LoadOwned(guid))
            {
                Ride const kind = KindOf(GetSpecies(owned.speciesId));
                if (owned.hp && kind != Ride::None
                    && (random ? kind == Ride::Land || (kind == Ride::Surf && surf)
                            || (kind == Ride::Fly && badges >= FlyBadges)
                               : kind == wanted))
                    able.push_back(owned);
            }
            if (able.empty())
            {
                Tell(player, random ? "None of your Pokémon can carry you here right now."
                                    : "You have no healthy Pokémon for " + std::string(KindName(wanted)) + ".");
                return;
            }
            row = Acore::Containers::SelectRandomContainerElement(able);
        }
    }
    else
    {
        bool inParty = false;
        for (uint8 slot = 1; slot <= 6 && !inParty; ++slot)
        {
            uint32 const member = PartyOwnedId(guid, slot);
            if (!member || (ownedId && member != ownedId))
                continue;
            row = LoadOwnedById(member);
            inParty = row.id && row.guid == guid && (ownedId || KindOf(GetSpecies(row.speciesId)) != Ride::None);
        }
        if (!inParty)
        {
            Tell(player, "Only a Pokémon in your party can carry you.");
            return;
        }
    }
    Ride kind = KindOf(GetSpecies(row.speciesId));
    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const name = !row.nickname.empty() ? row.nickname : form ? form->name : "Your Pokémon";
    if (kind == Ride::None)
    {
        Tell(player, name + " isn't big enough to carry you. Arcanine, Lapras and Pidgeot are.");
        return;
    }
    if (row.hp == 0)
    {
        Tell(player, name + " has fainted and can't carry you.");
        return;
    }
    if (kind == Ride::Surf && badges < SurfBadges)
    {
        Tell(player, "Riding across the water takes three badges.");
        return;
    }
    if (kind == Ride::Fly && badges < FlyBadges)
    {
        Tell(player, "Flying on a Pokémon takes five badges.");
        return;
    }
    if (kind == Ride::Surf && !AtWater(player))
    {
        Tell(player, name + " needs water to swim in. Stand at the water's edge.");
        return;
    }
    Ride const species = kind;
    if (kind == Ride::Fly && player->GetMap()->Instanceable())
        kind = Ride::Land;
    if (!sSpellMgr->GetSpellInfo(MountSpell))
        return;
    if (current.kind != Ride::None)
        getOff(kind);
    if (player->IsMounted())
        player->RemoveAurasByType(SPELL_AURA_MOUNTED);
    player->AddAura(MountSpell, player);
    if (!player->IsMounted())
    {
        Tell(player, "You can't ride here.");
        return;
    }
    uint32 const display = RideDisplayOffset + BattlemonOverworld::DisplayId(row.formId, row.shiny);
    player->SetUInt32Value(UNIT_FIELD_MOUNTDISPLAYID, display);
    uint32 airDisplay = 0;
    if (BattlemonSpecies const* sp = GetSpecies(row.speciesId); kind == Ride::Fly && form && sp
        && std::find(std::begin(AIR_MODEL), std::end(AIR_MODEL), sp->internalName) != std::end(AIR_MODEL))
        if (std::string const want = AirVariant(form->variant); !want.empty())
            for (auto const& [id, other] : _forms)
                if (other.speciesId == form->speciesId && other.variant == want)
                {
                    uint32 air = BattlemonOverworld::DisplayId(id, row.shiny);
                    if (!air)
                        air = BattlemonOverworld::DisplayId(id, false);
                    airDisplay = air ? RideDisplayOffset + air : 0;
                    break;
                }
    if (kind == Ride::Fly)
    {
        player->SetCanFly(true);
        player->SetSpeed(MOVE_FLIGHT, FlySpeedRate, true);
    }
    if (kind == Ride::Surf)
        player->SetWaterWalking(true);
    {
        std::lock_guard<std::mutex> g(s_lock);
        s_riders[player->GetGUID()] = { kind, row.id, display, airDisplay, airDisplay ? AirCheckMs : 1000,
                                          species };
    }
    Tell(player, "You are " + std::string(KindName(kind)) + " on " + name + "! Use RIDE again (or dismount) to get off.");
}

void BattlemonMgr::SetRide(Player* player, uint32 ownedId)
{
    uint32 const guid = player->GetGUID().GetCounter();
    BattlemonOwned const row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != guid)
    {
        Tell(player, "That Pokémon is not yours.");
        return;
    }
    BattlemonForm const* form = GetBattlemonForm(row.formId);
    std::string const name = !row.nickname.empty() ? row.nickname : form ? form->name : "Your Pokémon";
    Ride const kind = KindOf(GetSpecies(row.speciesId));
    if (kind == Ride::None)
    {
        Tell(player, name + " isn't big enough to carry you. Arcanine, Lapras and Pidgeot are.");
        return;
    }
    std::string const option = RideOption(kind);
    bool const clear = GetOption(guid, option) == static_cast<int32>(row.id);
    SetOption(guid, option, clear ? 0 : static_cast<int32>(row.id));
    SendAddon(player, "BM\tOPTION\t" + option + '\t' + std::to_string(clear ? 0 : row.id));
    Tell(player, name + (clear ? " is no longer your " : " is now your ") + KindName(kind) + " Pokémon.");
}

// Every second while riding (a quarter second for an AIR_MODEL flyer): the mount aura gone (combat, indoors, a WoW
// mount) ends the ride; Surf ends on land; flight speed is put back when an aura change recalculated it; a flyer with
// a separate flying model shows it while airborne and its standing model on the ground.
void BattlemonMgr::RideTick(Player* player, uint32 diff)
{
    Rider r;
    {
        std::lock_guard<std::mutex> g(s_lock);
        auto it = s_riders.find(player->GetGUID());
        if (it == s_riders.end())
            return;
        if (it->second.checkMs > diff)
        {
            it->second.checkMs -= diff;
            return;
        }
        it->second.checkMs = it->second.airDisplay ? AirCheckMs : 1000;
        r = it->second;
    }
    uint32 const shown = player->GetUInt32Value(UNIT_FIELD_MOUNTDISPLAYID);
    bool const mounted = player->IsMounted() && r.Shows(shown);
    bool const ashore = r.kind == Ride::Surf && !AtWater(player);
    bool const flyingInside = r.kind == Ride::Fly && player->GetMap()->Instanceable(); // flew through the portal
    if (mounted && !ashore && !flyingInside && player->IsAlive())
    {
        if (r.kind == Ride::Fly && std::fabs(player->GetSpeedRate(MOVE_FLIGHT) - FlySpeedRate) > 0.01f)
            player->SetSpeed(MOVE_FLIGHT, FlySpeedRate, true);
        if (r.airDisplay)
        {
            uint32 const want = player->HasUnitMovementFlag(MOVEMENTFLAG_FLYING) ? r.airDisplay : r.display;
            if (shown != want)
                player->SetUInt32Value(UNIT_FIELD_MOUNTDISPLAYID, want);
        }
        return;
    }
    {
        std::lock_guard<std::mutex> g(s_lock);
        s_riders.erase(player->GetGUID());
    }
    Stop(player, r, true);
    if (ashore)
        Tell(player, "You reached the shore and climbed off.");
}

void BattlemonMgr::RideEnd(Player* player)
{
    Rider r;
    {
        std::lock_guard<std::mutex> g(s_lock);
        auto it = s_riders.find(player->GetGUID());
        if (it == s_riders.end())
            return;
        r = it->second;
        s_riders.erase(it);
    }
    Stop(player, r, false);
}

bool BattlemonMgr::IsRideable(uint32 speciesId) const
{
    return KindOf(GetSpecies(speciesId)) != Ride::None;
}

// Rider seats: offsets per mount display (RideDisplayOffset + the Pokemon's display) in the mount model's units on top
// of its attachment 0, and the bone the rider hangs from (-1: the bone under the seat). battlemon_ride_seat has the
// default seats, which GMs set; battlemon_ride_seat_player has the seats players set for themselves, which win over the
// default and which everyone sees. The addon applies them through the client's EsteriaRideSetSeat and
// EsteriaRideSetPlayerSeat. RIDESEATS answers BM RIDESEAT <display> <x> <y> <z> <bone> per default,
// BM RIDESEATP <player guid> <display> <x> <y> <z> <bone> per online player's own seat, then BM RIDESEATEND <1 for a
// GM>. A change goes to everyone online at once (those two, or BM RIDESEATCLR <display>,
// BM RIDESEATPCLR <player guid> <display>). tools/stage_ride_mounts.py bakes saved defaults into the models.
namespace
{
std::string SeatText(uint32 display, float x, float y, float z, int32 bone)
{
    return Acore::StringFormat("{}\t{:.4f}\t{:.4f}\t{:.4f}\t{}", display, x, y, z, bone);
}

// As UnitGUID shows it.
std::string GuidText(uint32 guid)
{
    return Acore::StringFormat("0x{:016X}", ObjectGuid::Create<HighGuid::Player>(guid).GetRawValue());
}
}

void BattlemonMgr::RideSeatCommand(Player* player, std::string const& cmd, std::string const& arg)
{
    bool const gm = player->GetSession()->GetSecurity() >= SEC_GAMEMASTER;
    uint32 const guid = player->GetGUID().GetCounter();
    auto everyone = [this](std::string const& message, Player* except = nullptr)
    {
        for (auto const& [id, other] : ObjectAccessor::GetPlayers())
            if (other && other != except && other->IsInWorld())
                DeliverAddon(other, message);
    };
    if (cmd == "RIDESEATS")
    {
        if (QueryResult result = WorldDatabase.Query("SELECT display, x, y, z, bone FROM battlemon_ride_seat"))
            do
            {
                Field* f = result->Fetch();
                SendAddon(player, "BM\tRIDESEAT\t" + SeatText(f[0].Get<uint32>(), f[1].Get<float>(),
                                                             f[2].Get<float>(), f[3].Get<float>(), f[4].Get<int32>()));
            } while (result->NextRow());
        if (QueryResult result = CharacterDatabase.Query(
                "SELECT s.guid, s.display, s.x, s.y, s.z, s.bone FROM battlemon_ride_seat_player s "
                "JOIN characters c ON c.guid = s.guid WHERE c.online = 1 OR s.guid = {}", guid))
            do
            {
                Field* f = result->Fetch();
                uint32 const rider = f[0].Get<uint32>();
                std::string const message = "BM\tRIDESEATP\t" + GuidText(rider) + '\t'
                    + SeatText(f[1].Get<uint32>(), f[2].Get<float>(), f[3].Get<float>(), f[4].Get<float>(),
                               f[5].Get<int32>());
                SendAddon(player, message);
                if (rider == guid)
                    everyone(message, player); // those already online learn the newcomer's seats
            } while (result->NextRow());
        SendAddon(player, Acore::StringFormat("BM\tRIDESEATEND\t{}", gm ? 1 : 0));
        return;
    }
    std::vector<std::string> parts;
    for (std::string_view part : Acore::Tokenize(arg, '\t', true))
        parts.emplace_back(part);
    uint32 const display = parts.empty() ? 0 : static_cast<uint32>(std::strtoul(parts[0].c_str(), nullptr, 10));
    // Pokemon displays reach 400979, so their mount displays run to 800979.
    if (display <= RideDisplayOffset || display >= 2 * RideDisplayOffset)
        return;
    std::string const ownCleared = Acore::StringFormat("BM\tRIDESEATPCLR\t{}\t{}", GuidText(guid), display);
    if (cmd == "RIDESEATCLEAR")
    {
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_ride_seat_player WHERE guid = {} AND display = {}", guid,
                                        display);
        everyone(ownCleared);
        if (gm)
        {
            WorldDatabase.DirectExecute("DELETE FROM battlemon_ride_seat WHERE display = {}", display);
            everyone(Acore::StringFormat("BM\tRIDESEATCLR\t{}", display));
        }
        return;
    }
    if (parts.size() < 4)
        return;
    float const limit = gm ? 3.0f : 1.5f; // the fitter's sliders end at 1.5
    float v[3];
    for (int i = 0; i < 3; ++i)
    {
        v[i] = std::strtof(parts[i + 1].c_str(), nullptr);
        if (!std::isfinite(v[i]) || std::fabs(v[i]) > limit)
            return;
    }
    int32 const bone = parts.size() > 4 ? static_cast<int32>(std::strtol(parts[4].c_str(), nullptr, 10)) : -1;
    if (bone < -1 || bone >= 1024)
        return;
    std::string const seat = SeatText(display, v[0], v[1], v[2], bone);
    if (gm)
    {
        WorldDatabase.DirectExecute("REPLACE INTO battlemon_ride_seat (display, x, y, z, bone, author, updated) "
                                    "VALUES ({}, {}, {}, {}, {}, '{}', {})", display, v[0], v[1], v[2], bone,
                                    player->GetName(), GameTime::GetGameTime().count());
        // A seat of the GM's own, from before, would hide the new default from them.
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_ride_seat_player WHERE guid = {} AND display = {}", guid,
                                        display);
        everyone(ownCleared);
        everyone("BM\tRIDESEAT\t" + seat);
        return;
    }
    bool riding = false; // only the Pokemon under them, so a player cannot fill the table with made-up displays
    {
        std::lock_guard<std::mutex> g(s_lock);
        auto it = s_riders.find(player->GetGUID());
        riding = it != s_riders.end() && it->second.Shows(display);
    }
    if (!riding)
    {
        SendAddon(player, "BM\tMSG\tRide the Pokémon while you save your seat on it.");
        return;
    }
    CharacterDatabase.DirectExecute("REPLACE INTO battlemon_ride_seat_player (guid, display, x, y, z, bone) "
                                    "VALUES ({}, {}, {}, {}, {}, {})", guid, display, v[0], v[1], v[2], bone);
    everyone("BM\tRIDESEATP\t" + GuidText(guid) + '\t' + seat);
}

class BattlemonRidePlayerScript : public PlayerScript
{
public:
    BattlemonRidePlayerScript() : PlayerScript("BattlemonRidePlayerScript", { PLAYERHOOK_ON_UPDATE,
                                                                             PLAYERHOOK_ON_LOGOUT }) { }

    void OnPlayerUpdate(Player* player, uint32 diff) override
    {
        sBattlemonMgr->RideTick(player, diff);
    }

    void OnPlayerLogout(Player* player) override
    {
        sBattlemonMgr->RideEnd(player);
    }
};

void AddSC_battlemon_ride()
{
    new BattlemonRidePlayerScript();
}
