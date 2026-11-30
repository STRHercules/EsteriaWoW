#include "BattlemonDexNav.h"
#include "BattlemonDexNavRules.h"
#include "BattlemonMgr.h"
#include "BattlemonOverworld.h"
#include "BattlemonSpawns.h"
#include "BattlemonWild.h"

#include "Creature.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "GossipDef.h"
#include "Item.h"
#include "ItemScript.h"
#include "Map.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "Random.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "TemporarySummon.h"
#include "Timer.h"
#include "Weather.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace Rules = BattlemonDexNavRules;

namespace
{
constexpr float FIND_MIN_YARDS = 25.0f;
constexpr float FIND_MAX_YARDS = 45.0f;
constexpr uint32 POI_FLAGS = 6;

void Send(Player* player, std::string const& payload)
{
    sBattlemonMgr->SendAddonDirect(player, payload);
}

// The time and weather the spawn rules see, as BattlemonMgr::PickWildForm works them out.
BattlemonSpawns::Conditions Now(Player* player)
{
    BattlemonSpawns::Conditions wild;
    wild.period = BattlemonWild::PeriodOf(Acore::Time::TimeBreakdown(GameTime::GetGameTime().count()).tm_hour);
    if (Weather* weather = player->GetMap()->GetOrGenerateZoneDefaultWeather(player->GetZoneId()))
        wild.weather = BattlemonWild::WeatherBits(weather->GetState());
    return wild;
}

// The level a world Pokemon in this zone shows (BattlemonOverworld::RollLevel's rule).
uint32 ZoneLevel(uint32 zoneId)
{
    BattlemonSpawns::Zone zone;
    if (sBattlemonSpawns->GetSettings().enable && sBattlemonSpawns->GetZone(zoneId, zone))
        return std::clamp<uint32>(sBattlemonSpawns->EnemyLevel(zoneId, sBattlemonSpawns->LevelHint(zoneId)), 1, 100);
    AreaTableEntry const* area = sAreaTableStore.LookupEntry(zoneId);
    uint32 const base = area && area->area_level > 0 ? static_cast<uint32>(area->area_level) : 5;
    return std::clamp<uint32>(urand(base > 2 ? base - 2 : 1, base + 2), 1, 100);
}

// A flag on the world map and minimap; icon 0 (blank) takes the last one away.
void SendFlag(Player* player, float x, float y, uint32 icon, std::string const& name)
{
    WorldPacket data(SMSG_GOSSIP_POI, 4 + 4 + 4 + 4 + 4 + name.size() + 1);
    data << uint32(POI_FLAGS);
    data << float(x);
    data << float(y);
    data << uint32(icon);
    data << uint32(0);
    data << name;
    player->GetSession()->SendPacket(&data);
}

uint32 Degrees(Player* player, Creature* target)
{
    return static_cast<uint32>(player->GetRelativeAngle(target) * 180.0f / float(M_PI) + 0.5f) % 360;
}

bool Locked(Creature* creature)
{
    return creature->HasUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
}
}

BattlemonDexNav* BattlemonDexNav::instance()
{
    static BattlemonDexNav inst;
    return &inst;
}

BattlemonDexNav::State& BattlemonDexNav::StateFor(Player* player)
{
    State& state = _states[player->GetGUID()];
    if (!state.loaded)
    {
        state.loaded = true;
        if (QueryResult result = CharacterDatabase.Query(
                "SELECT species_id, searches FROM battlemon_dexnav WHERE guid = {}", player->GetGUID().GetCounter()))
        {
            do
            {
                Field* f = result->Fetch();
                state.searches[f[0].Get<uint32>()] = f[1].Get<uint32>();
            } while (result->NextRow());
        }
    }
    return state;
}

void BattlemonDexNav::Handle(Player* player, std::string const& arg)
{
    if (!player || !sBattlemonMgr->ShouldHandle(player))
        return;
    std::string const sub = arg.substr(0, arg.find('\t'));
    if (sub == "LIST")
        SendList(player, false);
    else if (sub == "SEARCH" && sub.size() < arg.size())
        Search(player, static_cast<uint32>(std::strtoul(arg.c_str() + sub.size() + 1, nullptr, 10)));
    else if (sub == "PING")
        Ping(player);
    else if (sub == "STOP")
        Stop(player);
}

void BattlemonDexNav::SendList(Player* player, bool open)
{
    if (!player || !player->GetMap())
        return;
    uint32 const zoneId = player->GetZoneId();
    uint32 const level = sBattlemonSpawns->LevelHint(zoneId);
    BattlemonSpawns::Conditions const wild = Now(player);
    auto odds = sBattlemonSpawns->SpeciesOdds(zoneId, level, &wild);
    // shortcut: a zone without a rule lists the whole catalog, so only the likeliest LIST_CAP are shown.
    if (odds.size() > LIST_CAP)
        odds.resize(LIST_CAP);

    std::lock_guard<std::mutex> guard(_lock);
    State& state = StateFor(player);
    Send(player, Acore::StringFormat("BM\tDNLIST\t{}\t{}\t{}\t{}\t{}", open ? 1 : 0, zoneId, level, state.lastSpecies,
                                     state.chain));
    std::string line;
    uint32 inLine = 0;
    for (auto const& [speciesId, chance] : odds)
    {
        auto it = state.searches.find(speciesId);
        BattlemonSpecies const* sp = sBattlemonMgr->GetSpecies(speciesId);
        uint32 const aquatic = sp ? static_cast<uint32>(BattlemonWild::AquaticOf(sp->id, sp->eggGroups, sp->type1,
                                                                                 sp->type2)) : 0;
        line += Acore::StringFormat("\t{}:{}:{}:{}", speciesId, Rules::Permille(chance),
                                    it == state.searches.end() ? 0 : it->second, aquatic);
        if (++inLine == PER_LINE)
        {
            Send(player, "BM\tDNSP" + line);
            line.clear();
            inLine = 0;
        }
    }
    if (inLine)
        Send(player, "BM\tDNSP" + line);
    Send(player, "BM\tDNEND");
}

void BattlemonDexNav::Search(Player* player, uint32 speciesId)
{
    Map* map = player->GetMap();
    if (!map || map->Instanceable())
    {
        Send(player, "BM\tDNFAIL\tThe DexNav only works out in the open world.");
        return;
    }
    if (sBattlemonMgr->HasActiveEncounter(player) || player->IsInCombat())
    {
        Send(player, "BM\tDNFAIL\tFinish your battle first.");
        return;
    }
    uint32 const zoneId = player->GetZoneId();
    BattlemonSpawns::Conditions const wild = Now(player);
    auto const odds = sBattlemonSpawns->SpeciesOdds(zoneId, sBattlemonSpawns->LevelHint(zoneId), &wild);
    if (std::none_of(odds.begin(), odds.end(), [speciesId](auto const& o) { return o.first == speciesId; }))
    {
        Send(player, "BM\tDNFAIL\tThat Pokemon does not live here right now.");
        return;
    }
    std::vector<uint32> const forms = sBattlemonSpawns->SpawnForms(speciesId);
    BattlemonForm const* form = forms.empty() ? nullptr
        : sBattlemonMgr->GetBattlemonForm(forms[urand(0, static_cast<uint32>(forms.size() - 1))]);
    if (!form)
    {
        Send(player, "BM\tDNFAIL\tThat Pokemon does not live here right now.");
        return;
    }

    std::lock_guard<std::mutex> guard(_lock);
    State& state = StateFor(player);
    bool const sameMap = state.target && state.targetMap == player->GetMapId();
    if (Creature* old = sameMap ? map->GetCreature(state.target) : nullptr)
        if (Locked(old))
            state.engaged = true;
    state.chain = Rules::NextChain(state.lastSpecies, state.chain, state.engaged, speciesId);
    state.lastSpecies = speciesId;
    state.engaged = false;
    DropTarget(player, state);
    uint32 const searches = ++state.searches[speciesId];
    CharacterDatabase.Execute("INSERT INTO battlemon_dexnav (guid, species_id, searches) VALUES ({}, {}, 1) "
                              "ON DUPLICATE KEY UPDATE searches = searches + 1", player->GetGUID().GetCounter(),
                              speciesId);

    uint32 const outbreak = sBattlemonSpawns->OutbreakShinyRolls(zoneId, speciesId);
    uint32 const rolls = 1 + BattlemonWild::WildExtraRolls(
        sBattlemonMgr->HasShinyCharm(player->GetGUID().GetCounter()), outbreak > 0, outbreak)
        + Rules::ShinyRolls(state.chain, searches);
    bool const shiny = sBattlemonMgr->RollShinyRolls(rolls);
    uint32 const level = ZoneLevel(zoneId);

    // A swimmer turns up on the water, a land Pokemon on dry ground; an amphibious one on either.
    BattlemonSpecies const* sp = sBattlemonMgr->GetSpecies(speciesId);
    BattlemonWild::Aquatic const aquatic = sp ? BattlemonWild::AquaticOf(sp->id, sp->eggGroups, sp->type1, sp->type2)
                                              : BattlemonWild::Aquatic::LAND;
    Position pos = player->GetNearPosition(frand(FIND_MIN_YARDS, FIND_MAX_YARDS), frand(0.0f, 2.0f * float(M_PI)));
    bool placed = aquatic == BattlemonWild::Aquatic::AMPHIBIOUS;
    for (int tries = 0; tries < 24 && !placed; ++tries)
    {
        Position const at = player->GetNearPosition(frand(FIND_MIN_YARDS, FIND_MAX_YARDS + 15.0f),
                                                    frand(0.0f, 2.0f * float(M_PI)));
        float const ground = map->GetHeight(player->GetPhaseMask(), at.GetPositionX(), at.GetPositionY(),
                                            at.GetPositionZ() + 10.0f);
        float const water = map->GetWaterLevel(at.GetPositionX(), at.GetPositionY());
        bool const wet = water > INVALID_HEIGHT && water > ground + 0.5f && std::fabs(water - at.GetPositionZ()) < 25.0f;
        if (wet != (aquatic == BattlemonWild::Aquatic::WATER_ONLY))
            continue;
        pos.Relocate(at.GetPositionX(), at.GetPositionY(), wet ? water : ground);
        placed = true;
    }
    if (!placed && aquatic == BattlemonWild::Aquatic::WATER_ONLY)
    {
        Send(player, "BM\tDNFAIL\tIt lives in the water. Search again by a lake, a river or the sea.");
        return;
    }
    uint32 entry = BattlemonOverworldIds::FormEntry(form->id);
    if (!sObjectMgr->GetCreatureTemplate(entry))
        entry = BattlemonOverworldIds::CreatureEntry;
    // Only its finder sees it, so nobody else can take the Pokemon a chain is built on.
    TempSummon* found = player->SummonCreature(entry, pos, TEMPSUMMON_TIMED_DESPAWN, DESPAWN_MS, 0, nullptr, true);
    if (!found)
    {
        Send(player, "BM\tDNFAIL\tNothing turned up. Try again a little further on.");
        return;
    }
    sBattlemonOverworld->ApplyLook(found, form->id, shiny, 0.0f, -1.0f, -1.0f);
    found->SetLevel(level); // after ApplyLook: its UpdateEntry picks the template's level again
    found->SetFacingToObject(player);
    state.target = found->GetGUID();
    state.targetMap = player->GetMapId();

    SendFlag(player, found->GetPositionX(), found->GetPositionY(), ICON_POI_REDFLAG, form->name);
    // ApplyLook falls back to the other colouring when a form has only one model: report what is shown.
    uint32 formId = 0;
    bool isShiny = false;
    BattlemonOverworld::ParseDisplay(found->GetDisplayId(), formId, isShiny);
    Send(player, Acore::StringFormat("BM\tDNFOUND\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", speciesId, form->id, level,
                                     isShiny ? 1 : 0, state.chain, searches,
                                     static_cast<uint32>(player->GetDistance(found) + 0.5f), Degrees(player, found)));
}

void BattlemonDexNav::Ping(Player* player)
{
    std::lock_guard<std::mutex> guard(_lock);
    State& state = StateFor(player);
    if (!state.target)
        return;
    Creature* found = state.targetMap == player->GetMapId() && player->GetMap()
        ? player->GetMap()->GetCreature(state.target) : nullptr;
    if (!found || !found->IsAlive())
    {
        state.target.Clear();
        SendFlag(player, player->GetPositionX(), player->GetPositionY(), ICON_POI_BLANK, "");
        Send(player, Acore::StringFormat("BM\tDNGONE\t{}\t{}", state.engaged ? 1 : 0, state.chain));
        return;
    }
    if (Locked(found))
        state.engaged = true;
    Send(player, Acore::StringFormat("BM\tDNPOS\t{}\t{}", static_cast<uint32>(player->GetDistance(found) + 0.5f),
                                     Degrees(player, found)));
}

void BattlemonDexNav::Stop(Player* player)
{
    std::lock_guard<std::mutex> guard(_lock);
    DropTarget(player, StateFor(player));
}

// Caller holds _lock. A find nobody is battling leaves with the search that replaced it.
void BattlemonDexNav::DropTarget(Player* player, State& state)
{
    if (!state.target)
        return;
    if (Creature* old = state.targetMap == player->GetMapId() && player->GetMap()
            ? player->GetMap()->GetCreature(state.target) : nullptr)
        if (!Locked(old))
            old->DespawnOrUnsummon();
    state.target.Clear();
    SendFlag(player, player->GetPositionX(), player->GetPositionY(), ICON_POI_BLANK, "");
}

void BattlemonDexNav::OnLogin(Player* player)
{
    // Earned at 50 species caught (BattlemonMgr::CheckMilestones); a lost one comes back at the next login.
    if (sObjectMgr->GetItemTemplate(ITEM_ENTRY) && !player->HasItemCount(ITEM_ENTRY, 1, true)
        && sBattlemonMgr->DexNavUnlocked(player->GetGUID().GetCounter()))
        player->AddItem(ITEM_ENTRY, 1);
}

void BattlemonDexNav::OnLogout(Player* player)
{
    std::lock_guard<std::mutex> guard(_lock);
    _states.erase(player->GetGUID());
}

class item_battlemon_dexnav : public ItemScript
{
public:
    item_battlemon_dexnav() : ItemScript("item_battlemon_dexnav") { }

    // Always claims the use so the placeholder spell on the template never casts.
    bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
    {
        if (!sBattlemonMgr->IsEnabled() || !sBattlemonMgr->ShouldHandle(player))
            player->SendEquipError(EQUIP_ERR_CANT_DO_RIGHT_NOW, item, nullptr);
        else
            sBattlemonDexNav->SendList(player, true);
        return true;
    }
};

class BattlemonDexNavPlayerScript : public PlayerScript
{
public:
    BattlemonDexNavPlayerScript() : PlayerScript("BattlemonDexNavPlayerScript", {
        PLAYERHOOK_ON_LOGIN,
        PLAYERHOOK_ON_LOGOUT
    }) { }

    void OnPlayerLogin(Player* player) override
    {
        if (sBattlemonMgr->IsEnabled() && sBattlemonMgr->ShouldHandle(player))
            sBattlemonDexNav->OnLogin(player);
    }

    void OnPlayerLogout(Player* player) override
    {
        if (player)
            sBattlemonDexNav->OnLogout(player);
    }
};

void AddSC_battlemon_dexnav()
{
    new item_battlemon_dexnav();
    new BattlemonDexNavPlayerScript();
}
