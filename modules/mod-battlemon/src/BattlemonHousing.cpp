#include "BattlemonCenter.h"
#include "BattlemonChat.h"
#include "BattlemonGardenRules.h"
#include "BattlemonMgr.h"
#include "BattlemonOverworld.h"
#include "BattlemonSpawns.h"
#include "BattlemonSql.h"
#include "BattlemonWild.h"

#include "Chat.h"
#include "DatabaseEnv.h"
#include "GameObject.h"
#include "GameObjectScript.h"
#include "GameTime.h"
#include "Map.h"
#include "Player.h"
#include "ScriptedGossip.h"
#include "StringFormat.h"
#include "TemporarySummon.h"

#include <ctime>
#include <mutex>
#include <unordered_map>

// Battlemon pieces for player housing (data/sql/db-world/updates/rev_20261128070000000_battlemon_housing.sql):
//  - Berry Soil (gameobject 9506301): plant a berry from the Battlemon bag; it sprouts, grows into a tree and bears
//    berries for as long as it stands (BattlemonGardenRules.h). The plot belongs to the placed object
//    (characters.battlemon_berry_plot by housing placement id); anyone from the house owner's account tends it.
//  - Fishing Pond (9506302): a Pokemon rod cast into it hooks one of a hidden stock of water Pokemon that changes
//    every StockHours, different for each pond.
//  - Healing Machine (9506303, its own model): sets the party's balls into it, they flash, and the party is healed as
//    at a Pokemon Center.

// mod-esteria-housing: placement id of a placed decor object (0 if none), the account owning its house, the display
// hook a placement spawns with (shared with mod-esteria-arcade: the one set before ours is called for anything else),
// and a respawn that applies a new display.
uint64 EsteriaHousingPlacedId(GameObject const* go);
uint32 EsteriaHousingDecorOwner(GameObject const* go);
extern uint32 (*EsteriaHousingDecorDisplay)(uint64 placed);
bool EsteriaHousingRespawnDecor(GameObject* go);

namespace
{
namespace Garden = BattlemonGardenRules;

// Housing display ids of the retail decor the soil borrows for each stage (housing_decor_catalog 16962, 27614, 4455).
constexpr uint32 SoilDisplay = 64216;     // Loammy Soil
constexpr uint32 SaplingDisplay = 64689;  // Starseed Sapling
constexpr uint32 TreeDisplay = 63441;     // Nagrand Blueberry Bush
constexpr uint32 StockHours = 6;
constexpr uint32 StockSize = 5;

enum Action : uint32
{
    ACTION_PLANT_BASE = 1000, // + index into the planting menu
    ACTION_HARVEST = 1,
    ACTION_DIG = 2,
    ACTION_FISH = 3,
    ACTION_HEAL = 4,
};

struct Plot
{
    uint32 guid = 0;
    std::string berry;
    uint32 plantedAt = 0;
    uint32 pickedAt = 0;
};

std::mutex s_lock;
std::unordered_map<uint64, Plot> s_plots;   // by placement id; loaded at startup
uint32 (*s_previousDisplay)(uint64) = nullptr;

uint32 Now()
{
    return static_cast<uint32>(GameTime::GetGameTime().count());
}

void Tell(Player* player, std::string const& text)
{
    ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
}

uint32 StageDisplay(Garden::Stage stage)
{
    return stage == Garden::TREE ? TreeDisplay : stage == Garden::SAPLING ? SaplingDisplay : SoilDisplay;
}

// The housing display hook: a berry plot shows its stage; everything else goes to whoever hooked it before us.
uint32 PlotDisplay(uint64 placed)
{
    {
        std::lock_guard<std::mutex> g(s_lock);
        auto it = s_plots.find(placed);
        if (it != s_plots.end())
            return StageDisplay(Garden::StageAt(it->second.plantedAt, Now()));
    }
    return s_previousDisplay ? s_previousDisplay(placed) : 0;
}

bool Tends(Player* player, GameObject* go)
{
    return EsteriaHousingDecorOwner(go) == player->GetSession()->GetAccountId();
}

std::string Countdown(uint32 seconds)
{
    return seconds >= 3600 ? Acore::StringFormat("{}h {}m", seconds / 3600, seconds % 3600 / 60)
                           : Acore::StringFormat("{}m", std::max(1u, seconds / 60));
}
}

void BattlemonMgr::LoadGarden()
{
    std::lock_guard<std::mutex> g(s_lock);
    s_plots.clear();
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT placed_id, guid, berry, planted_at, picked_at FROM battlemon_berry_plot"))
        do
        {
            Field* f = result->Fetch();
            s_plots[f[0].Get<uint64>()] = { f[1].Get<uint32>(), f[2].Get<std::string>(), f[3].Get<uint32>(),
                                            f[4].Get<uint32>() };
        } while (result->NextRow());
    if (EsteriaHousingDecorDisplay != PlotDisplay)
    {
        s_previousDisplay = EsteriaHousingDecorDisplay;
        EsteriaHousingDecorDisplay = PlotDisplay;
    }
    LOG_INFO("module", "Battlemon: {} berry plots", s_plots.size());
}

void BattlemonMgr::GardenMenu(Player* player, GameObject* go)
{
    ClearGossipMenuFor(player);
    uint64 const placed = EsteriaHousingPlacedId(go);
    Plot plot;
    {
        std::lock_guard<std::mutex> g(s_lock);
        auto it = s_plots.find(placed);
        if (it != s_plots.end())
            plot = it->second;
    }
    uint32 const now = Now();
    Garden::Stage const stage = Garden::StageAt(plot.plantedAt, now);
    // The object may still show the stage it spawned with: bring its model up to date.
    if (placed && go->GetDisplayId() != StageDisplay(stage))
    {
        EsteriaHousingRespawnDecor(go);
        Tell(player, "The soil has changed since you last looked.");
        CloseGossipMenuFor(player);
        return;
    }
    BattlemonItemDef const* berry = plot.berry.empty() ? nullptr : GetItem(plot.berry);
    std::string const name = berry ? berry->name : "berry";
    if (stage == Garden::EMPTY)
    {
        Tell(player, "Freshly turned soil, ready for a berry.");
        if (Tends(player, go) && placed)
        {
            uint32 index = 0;
            if (QueryResult result = CharacterDatabase.Query(
                    "SELECT item_internal_name, count FROM battlemon_bag WHERE guid = {} AND count > 0 ORDER BY "
                    "item_internal_name", SessionLowGuid(player)))
                do
                {
                    std::string const item = result->Fetch()[0].Get<std::string>();
                    BattlemonItemDef const* def = GetItem(item);
                    if (!def || def->pocket != 5 || index >= 20)
                        continue;
                    AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, Acore::StringFormat("Plant a {} (you have {})",
                        def->name, result->Fetch()[1].Get<uint32>()), GOSSIP_SENDER_MAIN, ACTION_PLANT_BASE + def->id);
                    ++index;
                } while (result->NextRow());
            if (!index)
                Tell(player, "You have no berries in your Battlemon bag to plant.");
        }
    }
    else if (stage != Garden::TREE)
        Tell(player, Acore::StringFormat("A {} {} is growing here. {} until it changes.",
            name, stage == Garden::SEEDED ? "seed" : "sapling", Countdown(Garden::NextIn(plot.plantedAt, 0, now))));
    else
    {
        uint32 const ripe = Garden::Ripe(plot.plantedAt, plot.pickedAt, now);
        uint32 const next = Garden::NextIn(plot.plantedAt, plot.pickedAt, now);
        Tell(player, Acore::StringFormat("A {} tree. {} ripe {}{}.", name, ripe, ripe == 1 ? "berry" : "berries",
            next ? ", the next in " + Countdown(next) : " (it can hold no more)"));
        if (ripe && Tends(player, go))
            AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, Acore::StringFormat("Pick {} {}", ripe, name),
                             GOSSIP_SENDER_MAIN, ACTION_HARVEST);
    }
    if (stage != Garden::EMPTY && Tends(player, go))
        AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Dig it up (the plant is lost)", GOSSIP_SENDER_MAIN, ACTION_DIG,
                         "Dig up this plant? It is lost.", 0, false);
    SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, go->GetGUID());
}

void BattlemonMgr::GardenAction(Player* player, GameObject* go, uint32 action)
{
    CloseGossipMenuFor(player);
    uint64 const placed = EsteriaHousingPlacedId(go);
    if (!placed || !Tends(player, go) || !CanBoxAction(player))
        return;
    uint32 const guid = SessionLowGuid(player);
    uint32 const now = Now();
    std::unique_lock<std::mutex> g(s_lock);
    Plot& plot = s_plots[placed];
    Garden::Stage const stage = Garden::StageAt(plot.plantedAt, now);
    if (action >= ACTION_PLANT_BASE && stage == Garden::EMPTY)
    {
        BattlemonItemDef const* def = GetItemById(action - ACTION_PLANT_BASE);
        if (!def || def->pocket != 5 || !BagTake(guid, def->internalName, 1))
        {
            s_plots.erase(placed);
            return;
        }
        plot = { guid, def->internalName, now, 0 };
        CharacterDatabase.Execute("REPLACE INTO battlemon_berry_plot (placed_id, guid, berry, planted_at, picked_at) "
                                  "VALUES ({}, {}, {}, {}, 0)", placed, guid, SqlQuote(def->internalName), now);
        g.unlock();
        SendBag(player, guid);
        Tell(player, "You planted a " + def->name + ". It will sprout in about an hour.");
        return;
    }
    if (action == ACTION_HARVEST && stage == Garden::TREE)
    {
        uint32 const ripe = Garden::Ripe(plot.plantedAt, plot.pickedAt, now);
        std::string const berry = plot.berry;
        if (!ripe)
            return;
        plot.pickedAt = now;
        CharacterDatabase.Execute("UPDATE battlemon_berry_plot SET picked_at = {} WHERE placed_id = {}", now, placed);
        g.unlock();
        BagAdd(guid, berry, ripe);
        SendBag(player, guid);
        BattlemonItemDef const* def = GetItem(berry);
        Tell(player, Acore::StringFormat("You picked {} {}. They're in your Battlemon bag.", ripe,
                                         def ? def->name : berry));
        return;
    }
    if (action == ACTION_DIG && stage != Garden::EMPTY)
    {
        s_plots.erase(placed);
        CharacterDatabase.Execute("DELETE FROM battlemon_berry_plot WHERE placed_id = {}", placed);
        g.unlock();
        EsteriaHousingRespawnDecor(go);
        Tell(player, "You dug the plant up. The soil is ready for a new berry.");
        return;
    }
    if (plot.plantedAt == 0)
        s_plots.erase(placed);
}

// The pond's stock: StockSize water Pokemon that live somewhere in the world, drawn again every StockHours and
// different for each pond (seeded by its placement id). Never shown; a rod finds out.
std::vector<uint32> BattlemonMgr::PondStock(uint64 placed) const
{
    std::vector<uint32> water;
    for (uint32 speciesId : sBattlemonSpawns->CharmSpecies())
        if (BattlemonSpecies const* sp = GetSpecies(speciesId))
            if (BattlemonWild::AquaticOf(speciesId, sp->eggGroups, sp->type1, sp->type2)
                != BattlemonWild::Aquatic::LAND)
                for (uint32 formId : sBattlemonSpawns->SpawnForms(speciesId))
                {
                    water.push_back(formId);
                    break;
                }
    std::vector<uint32> stock;
    if (water.empty())
        return stock;
    uint64 seed = placed * 2654435761ull + Now() / (StockHours * 3600) * 40503ull;
    for (uint32 i = 0; i < StockSize && i < water.size(); ++i)
    {
        seed = seed * 6364136223846793005ull + 1442695040888963407ull;
        uint32 const pick = water[(seed >> 33) % water.size()];
        if (std::find(stock.begin(), stock.end(), pick) == stock.end())
            stock.push_back(pick);
    }
    return stock;
}

void BattlemonMgr::PondUse(Player* player, GameObject* go)
{
    uint64 const placed = EsteriaHousingPlacedId(go);
    std::vector<uint32> const stock = PondStock(placed ? placed : go->GetGUID().GetCounter());
    if (stock.empty())
    {
        Tell(player, "The pond is still.");
        return;
    }
    Position const spot(go->GetPositionX(), go->GetPositionY(), go->GetPositionZ() + 0.1f);
    FishWithRod(player, "", false, &stock, &spot);
}

// Each ball sits in one of the machine's six imprints (yards from its origin at scale 1, front = +X), flashes while
// the party heals, then vanishes.
void BattlemonMgr::HealingMachineUse(Player* player, GameObject* go)
{
    // Measured on the model (wowdecomp Tools/ArcadeProp BattlemonHealingMachine): a 2 x 3 grid in a basin 0.22 up.
    static float const imprints[6][3] = { { 0.82f, -0.44f, 0.36f }, { 0.82f, 0.44f, 0.36f }, { 0.02f, -0.44f, 0.36f },
                                          { 0.02f, 0.44f, 0.36f }, { -0.78f, -0.44f, 0.36f }, { -0.78f, 0.44f, 0.36f } };
    constexpr uint32 HealMs = 2400;
    if (!CanBoxAction(player) || HasActiveEncounter(player))
        return;
    uint32 balls = 0;
    for (uint8 slot = 1; slot <= 6; ++slot)
        balls += PartyOwnedId(SessionLowGuid(player), slot) ? 1 : 0;
    if (!balls)
    {
        Tell(player, "Set your Pokemon party first.");
        return;
    }
    float const scale = go->GetObjectScale();
    float const c = std::cos(go->GetOrientation()), s = std::sin(go->GetOrientation());
    std::vector<ObjectGuid> placedBalls;
    if (sCreatureDisplayInfoStore.LookupEntry(BattlemonOverworldIds::CaptureOrbDisplay))
        for (uint32 i = 0; i < balls; ++i)
        {
            float const x = imprints[i][0] * scale, y = imprints[i][1] * scale;
            Position const at(go->GetPositionX() + x * c - y * s, go->GetPositionY() + x * s + y * c,
                              go->GetPositionZ() + imprints[i][2] * scale, go->GetOrientation());
            if (TempSummon* ball = go->GetMap()->SummonCreature(BattlemonOverworldIds::CaptureOrbEntry, at, nullptr,
                                                               HealMs + 2000))
            {
                ball->SetObjectScale(scale); // the orb is 0.45 yd across; an imprint is about 0.7
                ball->SetDisableGravity(true);
                placedBalls.push_back(ball->GetGUID());
            }
        }
    Tell(player, "Your Pokemon are set into the Healing Machine...");
    player->HandleEmoteCommand(EMOTE_ONESHOT_USE_STANDING);
    Map* map = go->GetMap();
    // The flashing: every ball blinks off and on a few times while the machine works.
    for (uint32 t = 300; t < HealMs; t += 300)
        player->m_Events.AddEventAtOffset([map, placedBalls, on = (t / 300) % 2 == 0]()
        {
            for (ObjectGuid guid : placedBalls)
                if (Creature* ball = map->GetCreature(guid))
                    ball->SetVisible(on);
        }, Milliseconds(t));
    player->m_Events.AddEventAtOffset([this, player, map, placedBalls]()
    {
        for (ObjectGuid guid : placedBalls)
            if (Creature* ball = map->GetCreature(guid))
                ball->DespawnOrUnsummon();
        UseCenterService(player, BattlemonCenter::Heal);
    }, Milliseconds(HealMs));
}

namespace
{
class go_battlemon_berry_soil : public GameObjectScript
{
public:
    go_battlemon_berry_soil() : GameObjectScript("go_battlemon_berry_soil") { }

    bool OnGossipHello(Player* player, GameObject* go) override
    {
        if (!sBattlemonMgr->ShouldHandle(player))
            return false;
        sBattlemonMgr->GardenMenu(player, go);
        return true;
    }

    bool OnGossipSelect(Player* player, GameObject* go, uint32 /*sender*/, uint32 action) override
    {
        sBattlemonMgr->GardenAction(player, go, action);
        return true;
    }
};

class go_battlemon_fishing_pond : public GameObjectScript
{
public:
    go_battlemon_fishing_pond() : GameObjectScript("go_battlemon_fishing_pond") { }

    bool OnGossipHello(Player* player, GameObject* go) override
    {
        if (!sBattlemonMgr->ShouldHandle(player))
            return false;
        CloseGossipMenuFor(player);
        sBattlemonMgr->PondUse(player, go);
        return true;
    }
};

class go_battlemon_healing_machine : public GameObjectScript
{
public:
    go_battlemon_healing_machine() : GameObjectScript("go_battlemon_healing_machine") { }

    bool OnGossipHello(Player* player, GameObject* go) override
    {
        if (!sBattlemonMgr->ShouldHandle(player))
            return false;
        CloseGossipMenuFor(player);
        sBattlemonMgr->HealingMachineUse(player, go);
        return true;
    }
};
}

void AddSC_battlemon_housing()
{
    new go_battlemon_berry_soil();
    new go_battlemon_fishing_pond();
    new go_battlemon_healing_machine();
}
