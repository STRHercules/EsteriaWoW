// World homes: one house per account placed in the open world, kept there by weekly upkeep (wowdecomp
// docs/housing/world-homes.md). Included inside mod_esteria_housing.cpp's namespace, after the other sections. The addon
// (WorldHome.lua) sends "wh\t<verb>\t..." over ActionCommerce and gets one "worldhome" answer back over SMSG_COMMERCE.
//
// A world home's exterior is built by Exterior() like a plot's: its look lives under the pseudo plot WorldLot(account) in
// housing_plot_style/fixture/spot, and a Plot made from the site stands in for the neighborhood plot. Grids are never
// unloaded on this core, so the pieces stay on the continent until the server stops.
//
// Apartments: GMs place apartment buildings (.apartment add); a player rents a unit at the building's door. A unit is the
// account's one world home (the same housing_world_home row, coffer, lock and pack-up rules) with housing_apartment_unit
// naming its building; it has no exterior of its own and no condition, and a cheaper weekly rent.

    enum WorldHomeState : uint8 { WhActive = 0, WhLocked = 1, WhPacked = 2 };
    constexpr uint32 WorldLotBase = 0x80000000u; // above any housing_neighborhood id
    constexpr uint32 WeekSeconds = 7 * 24 * 3600;
    constexpr uint32 PreviewMs = 30000;

    struct WorldHome
    {
        uint32 account = 0, house = 0, zone = 0;
        uint8 state = WhPacked;
        uint16 map = 0;
        float pos[4] = { 0, 0, 0, 0 };   // the house: x y z yaw
        float stand[2] = { 0, 0 };       // where the owner stood placing it; the front door faces it
        uint64 coffer = 0, owed = 0;     // copper
        uint32 dueAt = 0, owedWeeks = 0;
        uint8 condition = 100;
        bool warned = false;             // the pack-up warning went out
        uint32 building = 0;             // an apartment unit: its building (pos is the building's); 0 a house of its own
        uint8 unit = 0;
        uint8 skirt = 0;                 // foundation skirt style, an index into SkirtNames, plus SkirtOff
    };

    // The client's foundation skirt styles (Extensions/Foundation, World\Esteria\Houses\Foundation.styles holds their
    // textures in this order). The server sends a house's style as its art kit, SkirtArtKit: 200 and up is no
    // GameObjectArtKit row, so the client applies nothing else for it.
    char const* const SkirtNames[] = { "Timber and stone", "Grey blocks", "Fieldstone", "Castle stone", "Cobblestone",
        "Red brick", "Wood planks", "Abbey brick", "River rock" };
    constexpr uint8 SkirtCount = uint8(std::size(SkirtNames));
    constexpr uint8 SkirtOff = 0x80; // the owner wants no foundation; the style is kept for when it comes back
    constexpr uint8 SkirtArtKit(uint8 skirt) { return skirt & SkirtOff ? NoSkirtArtKit : uint8(200 + skirt); }
    constexpr uint8 CleanSkirt(uint8 skirt) { return (skirt & ~SkirtOff) < SkirtCount ? skirt : uint8(skirt & SkirtOff); }

    // An apartment building a GM placed (housing_apartment_building): its exterior is a house style on the pseudo lot
    // BuildingLot(id); its front door mat opens the units menu.
    struct ApartmentBuilding
    {
        uint32 id = 0, zone = 0, style = 0;
        uint16 map = 0;
        float pos[4] = { 0, 0, 0, 0 };
        uint8 units = 0;
        uint8 skirt = 0;  // foundation skirt style, as WorldHome::skirt
    };
    constexpr uint32 BuildingLotBase = 0x40000000u; // above any neighborhood id, below WorldLotBase

    struct WorldHomeConfig
    {
        std::set<uint32> maps = { 0, 1, 530, 571, 1820 }, blocked;
        uint32 placePrice = 2500000, upkeep = 500000, maxWeeks = 12, packWeeks = 4, wear = 20, surcharge = 50;
        uint32 aptFee = 500000, aptRent = 250000, aptUnits = 12, aptStyle = 90042;
        float footprint = 14, spread = 6, spacing = 80, clearance = 20, taxi = 60, trigger = 40;
        float mobClearance = 2; // plain monsters and gathering nodes: only clear of the walls
        std::vector<std::pair<uint32, uint32>> materials; // item -> condition points each
    };

    WorldHomeConfig s_wh;
    std::map<uint32, WorldHome> s_worldHomes;                           // account -> its world home
    std::unordered_map<uint32, std::vector<ObjectGuid>> s_worldSpawned; // account -> exterior pieces on the home's map
    std::unordered_map<uint32, std::pair<float, float>> s_worldDoor;    // account -> its door mat (x, y)
    struct WorldPreview { uint16 map = 0; std::vector<ObjectGuid> guids; uint32 msLeft = 0; };
    std::unordered_map<uint32, WorldPreview> s_worldPreview;            // account -> its preview
    struct DungeonDoor { uint32 map; float x, y; };
    std::vector<DungeonDoor> s_dungeonDoors;                            // area triggers that teleport somewhere
    uint32 s_worldTick = 0;
    std::map<uint32, ApartmentBuilding> s_buildings;                    // id -> building
    std::unordered_map<uint32, std::vector<ObjectGuid>> s_buildingSpawned;
    std::unordered_map<uint32, std::pair<float, float>> s_buildingDoor; // id -> its door mat (x, y)

    // "Floating" house styles (housing_exterior_style.category): islands placed in mid-air at the player's own height. Their
    // origin is their lawn; FloatingRadius reaches their rim, in yards at size 1.
    constexpr float FloatingRadius = 24.0f;
    constexpr uint32 FloatHoldMs = 8000;
    constexpr uint32 SpellSlowFall = 130;
    std::map<ObjectGuid, uint32> s_settling; // players an island may not be under (yet): ms left held up, 0 = not looked at
    bool Floating(uint32 style)
    {
        auto it = s_styleCategory.find(style);
        return it != s_styleCategory.end() && it->second == "Floating";
    }

    Lot WorldLot(uint32 account) { return { WorldLotBase | account, 0 }; }
    Lot BuildingLot(uint32 id) { return { BuildingLotBase | id, 0 }; }
    char const* HomeKind(WorldHome const& h) { return h.building ? "apartment" : "world home"; }
    bool ApartmentDoor(Player* player, GameObject* go);

    std::set<uint32> NumberSet(std::string const& text)
    {
        std::set<uint32> out;
        for (std::string_view part : Acore::Tokenize(text, ',', false))
            if (uint32 n = uint32(std::strtoul(std::string(part).c_str(), nullptr, 10)); n || part == "0")
                out.insert(n);
        return out;
    }

    void LoadWorldHomeConfig()
    {
        s_wh.maps = NumberSet(sConfigMgr->GetOption<std::string>("EsteriaHousing.WorldHome.Maps", "0,1,530,571,1820"));
        s_wh.blocked = NumberSet(sConfigMgr->GetOption<std::string>("EsteriaHousing.WorldHome.BlockedAreas", ""));
        s_wh.placePrice = sConfigMgr->GetOption<uint32>("EsteriaHousing.WorldHome.PlacePrice", 2500000);
        s_wh.upkeep = std::min<uint32>(sConfigMgr->GetOption<uint32>("EsteriaHousing.WorldHome.WeeklyUpkeep", 500000), 100000000);
        s_wh.maxWeeks = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EsteriaHousing.WorldHome.MaxPrepaidWeeks", 12), 1, 52);
        s_wh.packWeeks = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EsteriaHousing.WorldHome.PackUpWeeks", 4), 1, 52);
        s_wh.wear = std::min<uint32>(sConfigMgr->GetOption<uint32>("EsteriaHousing.WorldHome.WeeklyWear", 20), 100);
        s_wh.surcharge = std::min<uint32>(sConfigMgr->GetOption<uint32>("EsteriaHousing.WorldHome.DisrepairSurcharge", 50), 400);
        s_wh.footprint = std::clamp(sConfigMgr->GetOption<float>("EsteriaHousing.WorldHome.FootprintYards", 14.0f), 4.0f, 60.0f);
        s_wh.spread = std::clamp(sConfigMgr->GetOption<float>("EsteriaHousing.WorldHome.MaxHeightSpread", 6.0f), 0.5f, 50.0f);
        s_wh.spacing = std::max(0.0f, sConfigMgr->GetOption<float>("EsteriaHousing.WorldHome.Spacing", 80.0f));
        s_wh.clearance = std::max(0.0f, sConfigMgr->GetOption<float>("EsteriaHousing.WorldHome.SpawnClearance", 20.0f));
        s_wh.mobClearance = std::max(0.0f, sConfigMgr->GetOption<float>("EsteriaHousing.WorldHome.MonsterClearance", 2.0f));
        s_wh.taxi = std::max(0.0f, sConfigMgr->GetOption<float>("EsteriaHousing.WorldHome.FlightMasterClearance", 60.0f));
        s_wh.trigger = std::max(0.0f, sConfigMgr->GetOption<float>("EsteriaHousing.WorldHome.EntranceClearance", 40.0f));
        s_wh.aptFee = sConfigMgr->GetOption<uint32>("EsteriaHousing.Apartment.MoveInFee", 500000);
        s_wh.aptRent = std::min<uint32>(sConfigMgr->GetOption<uint32>("EsteriaHousing.Apartment.WeeklyRent", 250000), 100000000);
        s_wh.aptUnits = std::clamp<uint32>(sConfigMgr->GetOption<uint32>("EsteriaHousing.Apartment.Units", 12), 1, 24); // one gossip menu
        s_wh.aptStyle = sConfigMgr->GetOption<uint32>("EsteriaHousing.Apartment.Style", 90042);
        s_wh.materials.clear();
        std::string const list = sConfigMgr->GetOption<std::string>("EsteriaHousing.WorldHome.Materials",
            "4470:1,2996:1,2997:2,4305:3,4339:4,14048:5,21840:6,41510:8,2318:1,2319:2,4234:3,4304:4,8170:5,21887:6,33568:8,"
            "2840:1,2841:2,3575:3,3860:4,12359:5,23445:6,36916:7,36913:8,2836:1,2838:2,7912:3,12365:4");
        for (std::string_view part : Acore::Tokenize(list, ',', false))
        {
            std::string const s(part);
            size_t const colon = s.find(':');
            uint32 const item = uint32(std::strtoul(s.c_str(), nullptr, 10));
            uint32 const points = colon == std::string::npos ? 1 : uint32(std::strtoul(s.c_str() + colon + 1, nullptr, 10));
            if (item && points)
                s_wh.materials.push_back({ item, std::min<uint32>(points, 100) });
        }
    }

    uint64 WeekCost(WorldHome const& h)
    {
        if (h.building)
            return s_wh.aptRent;
        uint64 const cost = h.condition ? s_wh.upkeep : uint64(s_wh.upkeep) * (100 + s_wh.surcharge) / 100;
        float const pct = std::min(sLegacyMgr->ModAccount(h.account, "upkeep_discount_pct"), 90.0f);   // the owner may be offline
        return pct > 0.0f ? uint64(cost * (1.0f - pct / 100.0f)) : cost;
    }

    // The neighborhood plot a world home stands in for: its spot is the house, its cornerstone where the owner stood.
    Plot WorldPlot(WorldHome const& h)
    {
        Plot p;
        p.map = h.map;
        for (int i = 0; i < 4; ++i) p.house[i] = h.pos[i];
        p.corner[0] = h.stand[0]; p.corner[1] = h.stand[1]; p.corner[2] = h.pos[2];
        return p;
    }

    void SaveWorldHome(WorldHome const& h)
    {
        CharacterDatabase.Execute("REPLACE INTO housing_world_home (account_id, house_id, state, map_id, zone_id, pos_x, pos_y, "
            "pos_z, yaw, stand_x, stand_y, coffer, owed, due_at, owed_weeks, cond, warned, skirt) VALUES ({}, {}, {}, {}, {}, {}, {}, {}, "
            "{}, {}, {}, {}, {}, {}, {}, {}, {}, {})", h.account, h.house, h.state, h.map, h.zone, h.pos[0], h.pos[1], h.pos[2], h.pos[3],
            h.stand[0], h.stand[1], h.coffer, h.owed, h.dueAt, h.owedWeeks, h.condition, uint8(h.warned), h.skirt);
        if (h.building)
            CharacterDatabase.Execute("REPLACE INTO housing_apartment_unit (account_id, building_id, unit) VALUES ({}, {}, {})",
                h.account, h.building, h.unit);
        else
            CharacterDatabase.Execute("DELETE FROM housing_apartment_unit WHERE account_id = {}", h.account);
    }

    // artKit: sent on every piece (the client reads the skirt style off whichever model has a foundation outline)
    std::vector<ObjectGuid> SpawnPieces(Map* map, std::vector<Placement> const& pieces, uint8 artKit, bool large = true)
    {
        uint32 mat = 0;
        for (ExteriorPiece const& e : s_exterior)
            if (e.role == "front_door")
                mat = e.entry;
        std::vector<ObjectGuid> out;
        for (Placement p : pieces)
        {
            // no foundation: a mat that would lie on it lies on the terrain, so a slope neither buries nor floats it
            if (artKit == NoSkirtArtKit && p.entry == mat && p.z - pieces.front().z < 0.5f)
                if (float const ground = map->GetHeight(p.x, p.y, p.z + 4.0f, false); std::fabs(ground - p.z) < 4.0f)
                    p.z = ground + 0.02f;
            if (ObjectGuid const guid = SpawnPiece(map, p, large); !guid.IsEmpty())
            {
                if (artKit)
                    if (GameObject* go = map->GetGameObject(guid))
                        go->SetGoArtKit(artKit);
                out.push_back(guid);
            }
        }
        return out;
    }

    void DeletePieces(uint16 mapId, std::vector<ObjectGuid> const& guids)
    {
        if (Map* map = sMapMgr->FindBaseNonInstanceMap(mapId))
            for (ObjectGuid const& guid : guids)
                if (GameObject* go = map->GetGameObject(guid))
                {
                    for (ExteriorPiece const& e : s_exterior) // whoever stands on an island must not drop out of the sky
                        if (e.entry == go->GetEntry() && Floating(e.style))
                            for (auto const& ref : map->GetPlayers())
                                if (Player* p = ref.GetSource(); p && p->GetExactDist2d(go) < (FloatingRadius + 3) * go->GetObjectScale()
                                    && std::fabs(p->GetPositionZ() - go->GetPositionZ()) < 50 * go->GetObjectScale())
                                    s_settling[p->GetGUID()] = 0;
                    go->SetRespawnTime(0);
                    go->Delete();
                }
    }

    void DespawnWorldHome(uint32 account)
    {
        auto it = s_worldSpawned.find(account);
        if (it != s_worldSpawned.end())
        {
            if (auto h = s_worldHomes.find(account); h != s_worldHomes.end())
                DeletePieces(h->second.map, it->second);
            s_worldSpawned.erase(it);
        }
        s_worldDoor.erase(account);
    }

    void SpawnWorldHome(WorldHome const& h)
    {
        DespawnWorldHome(h.account);
        if (h.state == WhPacked || h.building) // a unit's exterior is its building's
            return;
        Map* map = sMapMgr->CreateBaseMap(h.map);
        if (!map || map->Instanceable())
            return;
        Lot const lot = WorldLot(h.account);
        Plot const plot = WorldPlot(h);
        std::vector<Placement> const pieces = Exterior(lot, plot);
        s_worldSpawned[h.account] = SpawnPieces(map, pieces, SkirtArtKit(h.skirt));
        uint32 mat = 0;
        for (ExteriorPiece const& e : s_exterior)
            if (e.role == "front_door")
                mat = e.entry;
        for (Placement const& p : pieces) // the mat, or a piece that is itself the door (the vault seal)
        {
            GameObjectTemplate const* go = sObjectMgr->GetGameObjectTemplate(p.entry);
            if ((mat && p.entry == mat) || (go && go->type == GAMEOBJECT_TYPE_GOOBER))
                s_worldDoor[h.account] = { p.x, p.y };
        }
    }

    bool OnFloatingHome(Player* p)
    {
        for (auto const& [account, h] : s_worldHomes)
        {
            if (h.state == WhPacked || h.building || h.map != p->GetMapId())
                continue;
            PlotLook const l = LookOf(WorldLot(account));
            float const z = p->GetPositionZ() - h.pos[2] - l.dz;
            if (Floating(l.style) && z > -3 && z < 30 * l.scale
                && p->GetExactDist2d(h.pos[0] + l.dx, h.pos[1] + l.dy) < (FloatingRadius + 1) * l.scale)
                return true;
        }
        return false;
    }

    // Someone arriving on an island is held up until their client has loaded it; with no island there (any more) they
    // drift down instead of falling to their death.
    void SettleTick(uint32 diff)
    {
        for (auto it = s_settling.begin(); it != s_settling.end();)
        {
            Player* p = ObjectAccessor::FindConnectedPlayer(it->first);
            if (!p)
            {
                it = s_settling.erase(it);
                continue;
            }
            if (!p->IsInWorld() || p->IsBeingTeleported())
            {
                ++it;
                continue;
            }
            if (it->second) // held
            {
                if (it->second > diff)
                {
                    it->second -= diff;
                    ++it;
                    continue;
                }
                p->SetDisableGravity(false);
                it = s_settling.erase(it);
                continue;
            }
            bool const held = OnFloatingHome(p) && !p->IsFlying() && p->IsAlive();
            float const ground = p->GetMap()->GetHeight(p->GetPhaseMask(), p->GetPositionX(), p->GetPositionY(),
                p->GetPositionZ() + 2, true, 1000);
            if (p->IsAlive() && !p->IsFlying() && !p->IsInFlight() && (held || p->GetPositionZ() - ground > 10))
                p->CastSpell(p, SpellSlowFall, true);
            if (held)
            {
                p->SetDisableGravity(true);
                it->second = FloatHoldMs;
                ++it;
            }
            else
            {
                p->SetDisableGravity(false); // in case it was packed up while they were held
                it = s_settling.erase(it);
            }
        }
    }

    // Turns the house until the door Exterior() picks faces the stand point squarely (turning moves the door, so a few
    // passes). Returns the yaw.
    float FaceDoor(Lot const& lot, WorldHome h)
    {
        for (int pass = 0; pass < 4; ++pass)
        {
            Rooms::Pose door;
            Plot const plot = WorldPlot(h);
            Exterior(lot, plot, &door);
            if (!door.nx && !door.ny)
                break;
            float const want = std::atan2(h.stand[1] - door.y, h.stand[0] - door.x);
            float const have = std::atan2(door.ny, door.nx);
            float delta = std::remainder(want - have, 2 * float(M_PI));
            h.pos[3] = std::remainder(h.pos[3] + delta, 2 * float(M_PI));
            if (std::fabs(delta) < 0.01f)
                break;
        }
        return h.pos[3];
    }

    // Everything a site must pass. h has map, pos (x y; z is set here from the ground, an island keeps its own) and stand
    // filled in.
    std::string CheckWorldSite(Player* player, WorldHome& h, float scale, bool floating)
    {
        bool const gm = player->IsGameMaster();
        if (!s_wh.maps.count(h.map))
            return "Homes can't be built on this continent.";
        Map* map = player->GetMap();
        if (map->Instanceable() || map->IsBattlegroundOrArena())
            return "Homes can't be built inside a dungeon, raid or battleground.";
        if (player->IsInCombat())
            return "You can't build while in combat.";
        if (!player->IsAlive())
            return "You can't build while dead.";
        if (player->IsInFlight() || player->IsFalling() || (player->IsFlying() && !floating))
            return "Stand on the ground to build.";
        if (player->IsInWater() && !floating)
            return "You can't build in water.";
        if (player->GetTransport())
            return "You can't build on a ship or zeppelin.";
        uint32 const phase = player->GetPhaseMask();
        float const r = (floating ? FloatingRadius : s_wh.footprint) * scale;
        float const top = player->GetPositionZ() + 20.0f;
        float lo = 1e9f, hi = -1e9f, centre = 0;
        for (int i = 0; i <= 12; ++i)
        {
            float x = h.pos[0], y = h.pos[1];
            if (i)
            {
                float const a = float(i - 1) * float(M_PI) / 6;
                x += r * std::cos(a);
                y += r * std::sin(a);
            }
            if (floating) // nothing needed below; only a hill or the roof of a cave is in its way
            {
                if (!Acore::IsValidMapCoord(x, y))
                    return "Homes can't be built out here.";
                if (map->GetGridHeight(x, y) > h.pos[2] + 4.0f)
                    return "The land is in the way here. Go higher.";
                continue;
            }
            // the terrain alone: world models (a tree's canopy) and gameobjects (the preview, or the home itself when
            // moving it) over a sample would read as a cliff
            float const z = map->GetHeight(x, y, top, false, 60.0f);
            if (z <= INVALID_HEIGHT)
                return "There isn't solid ground under the whole house.";
            if (map->IsInWater(phase, x, y, z + 0.5f, 2.0f))
                return "Part of the house would stand in water.";
            lo = std::min(lo, z);
            hi = std::max(hi, z);
            if (!i)
                centre = z;
        }
        if (!floating)
        {
            if (hi - lo > s_wh.spread * std::max(1.0f, scale))
                return "The ground is too steep here.";
            h.pos[2] = centre;
        }
        uint32 zone = 0, area = 0;
        map->GetZoneAndAreaId(phase, zone, area, h.pos[0], h.pos[1], h.pos[2]);
        h.zone = zone;
        if (gm)
            return "";
        uint32 constexpr refused = AREA_FLAG_CAPITAL | AREA_FLAG_CITY | AREA_FLAG_SLAVE_CAPITAL | AREA_FLAG_SLAVE_CAPITAL2
            | AREA_FLAG_SANCTUARY | AREA_FLAG_ARENA;
        for (uint32 id : { area, zone })
        {
            if (s_wh.blocked.count(id))
                return "Homes can't be built in this area.";
            if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(id); a && (a->flags & refused))
                return "Homes can't be built in a city or sanctuary.";
        }
        for (auto const& [account, other] : s_worldHomes)
            if (account != h.account && other.state != WhPacked && other.map == h.map
                && std::hypot(other.pos[0] - h.pos[0], other.pos[1] - h.pos[1]) < s_wh.spacing)
                return "Another home stands too close.";
        for (auto const& [id, b] : s_buildings)
            if (b.map == h.map && std::hypot(b.pos[0] - h.pos[0], b.pos[1] - h.pos[1]) < s_wh.spacing)
                return "An apartment building stands too close.";
        for (TaxiNodesEntry const* node : sTaxiNodesStore)
            if (node && node->map_id == h.map && std::hypot(node->x - h.pos[0], node->y - h.pos[1]) < s_wh.taxi + r)
                return "This is too close to a flight master.";
        for (DungeonDoor const& d : s_dungeonDoors)
            if (d.map == h.map && std::hypot(d.x - h.pos[0], d.y - h.pos[1]) < s_wh.trigger + r)
                return "This is too close to an entrance.";
        // World spawns keep a clearance from the walls: the full one for anyone with a service (quest givers, vendors,
        // trainers, innkeepers, guards with gossip) and for objects (quest objects, mailboxes, forges); plain monsters and
        // herb, ore and fishing nodes only have to stay clear of the house itself. Critters and plain doodads don't count.
        struct Near
        {
            float x, y, reach;
            bool operator()(WorldObject* o) const { return o->GetExactDist2d(x, y) <= reach; }
        } near{ h.pos[0], h.pos[1], r + std::max(s_wh.clearance, s_wh.mobClearance) };
        std::list<WorldObject*> found;
        Acore::WorldObjectListSearcher<Near> searcher(player, found, near, GRID_MAP_TYPE_MASK_CREATURE | GRID_MAP_TYPE_MASK_GAMEOBJECT);
        Cell::VisitObjects(h.pos[0], h.pos[1], map, searcher, near.reach);
        auto const node = [](GameObject const* go) {
            if (go->GetGoType() == GAMEOBJECT_TYPE_FISHINGHOLE)
                return true;
            if (go->GetGoType() != GAMEOBJECT_TYPE_CHEST)
                return false;
            LockEntry const* lock = sLockStore.LookupEntry(go->GetGOInfo()->GetLockId());
            for (uint8 i = 0; lock && i < MAX_LOCK_CASE; ++i)
                if (lock->Type[i] == LOCK_KEY_SKILL && (lock->Index[i] == LOCKTYPE_HERBALISM || lock->Index[i] == LOCKTYPE_MINING))
                    return true;
            return false;
        };
        for (WorldObject* o : found)
        {
            if (float const up = o->GetPositionZ() - h.pos[2]; floating && (up < -20 * scale || up > 35 * scale))
                continue; // well below or above the island
            float const d = o->GetExactDist2d(h.pos[0], h.pos[1]);
            if (Creature* c = o->ToCreature(); c && c->GetSpawnId() && !c->IsCritter())
                if (d <= r + (c->GetNpcFlags() ? s_wh.clearance : s_wh.mobClearance))
                    return "This is too close to " + c->GetName() + ".";
            if (GameObject* go = o->ToGameObject(); go && go->GetSpawnId() && go->GetGoType() != GAMEOBJECT_TYPE_GENERIC)
                if (d <= r + (node(go) ? s_wh.mobClearance : s_wh.clearance))
                    return "This is too close to " + go->GetName() + ".";
        }
        return "";
    }

    // Copies the look of the house's first plot (style, size, parts, wall and roof spots) to the world home, standing
    // square on its spot. A house on no plot gets the default look.
    void CopyLook(uint32 account, uint32 houseId)
    {
        Lot const to = WorldLot(account);
        std::optional<Lot> from;
        if (auto lots = s_houseLots.find(houseId); lots != s_houseLots.end() && !lots->second.empty())
            from = *lots->second.begin();
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        for (char const* table : { "housing_plot_style", "housing_plot_fixture", "housing_plot_spot" })
            trans->Append("DELETE FROM {} WHERE neighborhood_id = {} AND plot = 0", table, to.first);
        s_plotLook.erase(to);
        for (auto it = s_plotFixture.begin(); it != s_plotFixture.end();)
            it = std::get<0>(it->first) == to.first ? s_plotFixture.erase(it) : std::next(it);
        for (auto it = s_plotSpot.begin(); it != s_plotSpot.end();)
            it = std::get<0>(it->first) == to.first ? s_plotSpot.erase(it) : std::next(it);
        if (from)
        {
            PlotLook look = LookOf(*from);
            look.dx = look.dy = look.dz = look.turn = 0;
            s_plotLook[to] = look;
            trans->Append("INSERT INTO housing_plot_style (neighborhood_id, plot, style, offset_x, offset_y, turn, offset_z, scale) "
                "VALUES ({}, 0, {}, 0, 0, 0, 0, {})", to.first, look.style, look.scale);
            std::vector<std::pair<std::tuple<uint32, uint8, uint32, uint8>, uint32>> fixtures;
            for (auto const& [key, component] : s_plotFixture)
                if (std::get<0>(key) == from->first && std::get<1>(key) == from->second)
                    fixtures.push_back({ { to.first, 0, std::get<2>(key), std::get<3>(key) }, component });
            for (auto const& [key, component] : fixtures)
            {
                s_plotFixture[key] = component;
                trans->Append("INSERT INTO housing_plot_fixture (neighborhood_id, plot, theme, type, component) VALUES ({}, 0, {}, {}, {})",
                    to.first, std::get<2>(key), std::get<3>(key), component);
            }
            std::vector<std::pair<std::tuple<uint32, uint8, uint32, uint8>, uint8>> spots;
            for (auto const& [key, type] : s_plotSpot)
                if (std::get<0>(key) == from->first && std::get<1>(key) == from->second)
                    spots.push_back({ { to.first, 0, std::get<2>(key), std::get<3>(key) }, type });
            for (auto const& [key, type] : spots)
            {
                s_plotSpot[key] = type;
                trans->Append("INSERT INTO housing_plot_spot (neighborhood_id, plot, shape, spot, type) VALUES ({}, 0, {}, {}, {})",
                    to.first, std::get<2>(key), std::get<3>(key), type);
            }
        }
        CharacterDatabase.CommitTransaction(trans);
    }

    // The house a placement would use: the chosen one of the account's, the one it held before being packed up, or 0 for
    // a new house (made only when placing for real).
    std::string ChooseHouse(uint32 account, uint32 choice, uint32& houseId)
    {
        houseId = 0;
        if (choice)
        {
            auto it = s_houses.find(choice);
            if (it == s_houses.end() || it->second.account != account)
                return "That is not your house.";
            houseId = choice;
        }
        return "";
    }

    // Where the house goes: in front of the player, its door toward them.
    WorldHome SiteInFront(Player* player, uint32 account, float scale, bool floating)
    {
        WorldHome h;
        if (auto it = s_worldHomes.find(account); it != s_worldHomes.end())
            h = it->second;
        h.account = account;
        h.map = uint16(player->GetMapId());
        float const o = player->GetOrientation(), reach = (floating ? FloatingRadius : s_wh.footprint) * scale + 4.0f;
        h.stand[0] = player->GetPositionX();
        h.stand[1] = player->GetPositionY();
        h.pos[0] = h.stand[0] + reach * std::cos(o);
        h.pos[1] = h.stand[1] + reach * std::sin(o);
        h.pos[2] = player->GetPositionZ();
        h.pos[3] = o;
        return h;
    }

    void ClearPreview(uint32 account)
    {
        auto it = s_worldPreview.find(account);
        if (it == s_worldPreview.end())
            return;
        DeletePieces(it->second.map, it->second.guids);
        s_worldPreview.erase(it);
    }

    // The character an account's mail goes to: its most played.
    ObjectGuid MailTarget(uint32 account)
    {
        if (QueryResult r = CharacterDatabase.Query("SELECT guid FROM characters WHERE account = {} ORDER BY totaltime DESC LIMIT 1", account))
            return ObjectGuid::Create<HighGuid::Player>(r->Fetch()[0].Get<uint32>());
        return ObjectGuid::Empty;
    }

    void MailOwner(uint32 account, std::string const& subject, std::string const& body)
    {
        ObjectGuid const to = MailTarget(account);
        if (to.IsEmpty())
            return;
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        MailDraft(subject, body).SendMailTo(trans, MailReceiver(ObjectAccessor::FindConnectedPlayer(to), to.GetCounter()),
            MailSender(MAIL_CREATURE, 9500100));
        CharacterDatabase.CommitTransaction(trans);
    }

    std::string Gold(uint64 copper)
    {
        std::string out = std::to_string(copper / 10000) + "g";
        if (copper % 10000)
            out += " " + std::to_string(copper % 10000 / 100) + "s";
        return out;
    }

    void PackUp(WorldHome& h, bool unpaid)
    {
        DespawnWorldHome(h.account);
        h.state = WhPacked;
        h.owed = 0;
        h.owedWeeks = 0;
        h.warned = false;
        h.dueAt = 0;
        bool const unit = h.building;
        h.building = 0; // a unit moved out of is free again
        h.unit = 0;
        SaveWorldHome(h);
        LOG_INFO("module", "housing: {} of account {} packed up ({})", unit ? "apartment" : "world home", h.account,
            unpaid ? "upkeep unpaid" : "by its owner");
        if (unpaid && unit)
            MailOwner(h.account, "Your apartment lease ended", "Your apartment's rent went unpaid, so its unit was let go. Its "
                "rooms and decor are saved: rent a unit or place a home again from the World Home window.");
        else if (unpaid)
            MailOwner(h.account, "Your home was packed up", "Your world home's upkeep went unpaid, so it was taken down. Its "
                "rooms and decor are saved: place it again from the World Home window.");
    }

    // Pays what is owed from the coffer if it can, unlocking the home.
    void Settle(WorldHome& h)
    {
        if (h.state != WhLocked || h.coffer < h.owed)
            return;
        h.coffer -= h.owed;
        h.owed = 0;
        h.owedWeeks = 0;
        h.warned = false;
        h.state = WhActive;
    }

    // One week due: the coffer pays it, or it is owed and the home locks; enough owed weeks pack it up.
    void ChargeWeek(WorldHome& h)
    {
        uint64 const cost = WeekCost(h);
        if (h.state == WhActive && h.coffer >= cost)
        {
            h.coffer -= cost;
            sLegacyMgr->CreditAccount(h.account, LEGACY_HOMESTEADING, 10);
        }
        else
        {
            h.owed += cost;
            ++h.owedWeeks;
            if (h.state == WhActive)
            {
                h.state = WhLocked;
                MailOwner(h.account, "Your home is locked", std::string("Your ") + HomeKind(h) + "'s coffer couldn't pay this week's upkeep of " + Gold(cost)
                    + ", so its door is locked. Deposit gold in the World Home window to pay what's owed and open it again.");
            }
        }
        if (!h.building) // apartments need no materials
            h.condition = uint8(h.condition > s_wh.wear ? h.condition - s_wh.wear : 0);
        h.dueAt += WeekSeconds;
        if (h.owedWeeks + 1 == s_wh.packWeeks && !h.warned)
        {
            h.warned = true;
            MailOwner(h.account, "Your home will be packed up", std::string("Your ") + HomeKind(h) + " owes " + Gold(h.owed) + ". If next week's upkeep "
                "isn't paid too, it will be taken down (its rooms and decor are kept).");
        }
    }

    // The door mat of what Exterior() builds on a pseudo lot, or the piece that is itself the door.
    std::optional<std::pair<float, float>> DoorOf(std::vector<Placement> const& pieces)
    {
        uint32 mat = 0;
        for (ExteriorPiece const& e : s_exterior)
            if (e.role == "front_door")
                mat = e.entry;
        std::optional<std::pair<float, float>> door;
        for (Placement const& p : pieces)
        {
            GameObjectTemplate const* go = sObjectMgr->GetGameObjectTemplate(p.entry);
            if ((mat && p.entry == mat) || (go && go->type == GAMEOBJECT_TYPE_GOOBER))
                door = std::make_pair(p.x, p.y);
        }
        return door;
    }

    void DespawnBuilding(uint32 id)
    {
        if (auto it = s_buildingSpawned.find(id); it != s_buildingSpawned.end())
        {
            if (auto b = s_buildings.find(id); b != s_buildings.end())
                DeletePieces(b->second.map, it->second);
            s_buildingSpawned.erase(it);
        }
        s_buildingDoor.erase(id);
    }

    // A building stands like a world home, its front (+x of its style) along its yaw.
    void SpawnBuilding(ApartmentBuilding const& b)
    {
        DespawnBuilding(b.id);
        Map* map = sMapMgr->CreateBaseMap(b.map);
        if (!map || map->Instanceable())
            return;
        Lot const lot = BuildingLot(b.id);
        PlotLook look;
        look.style = b.style;
        s_plotLook[lot] = look;
        Plot plot;
        plot.map = b.map;
        for (int i = 0; i < 4; ++i) plot.house[i] = b.pos[i];
        plot.corner[0] = b.pos[0] + 50 * std::cos(b.pos[3]); // straight out from the front: its front door is the one built
        plot.corner[1] = b.pos[1] + 50 * std::sin(b.pos[3]);
        plot.corner[2] = b.pos[2];
        std::vector<Placement> const pieces = Exterior(lot, plot);
        s_buildingSpawned[b.id] = SpawnPieces(map, pieces, SkirtArtKit(b.skirt));
        if (auto door = DoorOf(pieces))
            s_buildingDoor[b.id] = *door;
    }

    void LoadApartmentBuildings()
    {
        for (auto const& [id, b] : s_buildings)
            DespawnBuilding(id);
        s_buildings.clear();
        if (QueryResult r = CharacterDatabase.Query("SELECT building_id, map_id, zone_id, pos_x, pos_y, pos_z, yaw, units, style, "
            "skirt FROM housing_apartment_building"))
            do
            {
                Field* f = r->Fetch();
                ApartmentBuilding b;
                b.id = f[0].Get<uint32>(); b.map = f[1].Get<uint16>(); b.zone = f[2].Get<uint32>();
                for (int i = 0; i < 4; ++i) b.pos[i] = f[3 + i].Get<float>();
                b.units = f[7].Get<uint8>(); b.style = f[8].Get<uint32>();
                b.skirt = f[9].Get<uint8>() < SkirtCount ? f[9].Get<uint8>() : 0;
                s_buildings[b.id] = b;
            } while (r->NextRow());
        for (auto const& [id, b] : s_buildings)
            SpawnBuilding(b);
    }

    WorldHome const* UnitTenant(uint32 building, uint8 unit)
    {
        for (auto const& [account, h] : s_worldHomes)
            if (h.building == building && h.unit == unit && h.state != WhPacked)
                return &h;
        return nullptr;
    }

    void WorldHomeTick()
    {
        uint32 const now = uint32(GameTime::GetGameTime().count());
        CharacterDatabase.Execute("REPLACE INTO housing_world_clock (id, last_tick) VALUES (1, {})", now);
        for (auto& [account, h] : s_worldHomes)
        {
            if (h.state == WhPacked || !h.dueAt || now < h.dueAt)
                continue;
            while (h.state != WhPacked && now >= h.dueAt)
            {
                ChargeWeek(h);
                if (h.owedWeeks >= s_wh.packWeeks)
                    PackUp(h, true);
            }
            if (h.state != WhPacked)
                SaveWorldHome(h);
        }
    }

    void LoadWorldHomes()
    {
        s_worldHomes.clear();
        s_dungeonDoors.clear();
        if (QueryResult r = WorldDatabase.Query("SELECT a.map, a.x, a.y FROM areatrigger a JOIN areatrigger_teleport t ON t.ID = a.entry"))
            do
            {
                Field* f = r->Fetch();
                s_dungeonDoors.push_back({ f[0].Get<uint32>(), f[1].Get<float>(), f[2].Get<float>() });
            } while (r->NextRow());
        LoadApartmentBuildings();
        if (QueryResult r = CharacterDatabase.Query("SELECT w.account_id, w.house_id, w.state, w.map_id, w.zone_id, w.pos_x, w.pos_y, "
            "w.pos_z, w.yaw, w.stand_x, w.stand_y, w.coffer, w.owed, w.due_at, w.owed_weeks, w.cond, w.warned, "
            "COALESCE(u.building_id, 0), COALESCE(u.unit, 0), w.skirt FROM housing_world_home w "
            "LEFT JOIN housing_apartment_unit u ON u.account_id = w.account_id"))
            do
            {
                Field* f = r->Fetch();
                WorldHome h;
                h.account = f[0].Get<uint32>(); h.house = f[1].Get<uint32>(); h.state = std::min<uint8>(f[2].Get<uint8>(), WhPacked);
                h.map = f[3].Get<uint16>(); h.zone = f[4].Get<uint32>();
                for (int i = 0; i < 4; ++i) h.pos[i] = f[5 + i].Get<float>();
                h.stand[0] = f[9].Get<float>(); h.stand[1] = f[10].Get<float>();
                h.coffer = f[11].Get<uint64>(); h.owed = f[12].Get<uint64>(); h.dueAt = f[13].Get<uint32>();
                h.owedWeeks = f[14].Get<uint32>(); h.condition = std::min<uint8>(f[15].Get<uint8>(), 100); h.warned = f[16].Get<uint8>();
                h.building = f[17].Get<uint32>(); h.unit = f[18].Get<uint8>();
                h.skirt = CleanSkirt(f[19].Get<uint8>());
                if (h.building && !s_buildings.count(h.building)) // its building was removed: back to a packed-up home
                    h.building = h.unit = 0, h.state = WhPacked;
                if (!s_houses.count(h.house))
                    h.state = WhPacked;
                s_worldHomes[h.account] = h;
            } while (r->NextRow());
        // weeks the realm was down don't count
        uint32 const now = uint32(GameTime::GetGameTime().count());
        if (QueryResult r = CharacterDatabase.Query("SELECT last_tick FROM housing_world_clock WHERE id = 1"))
            if (uint32 const last = r->Fetch()[0].Get<uint32>(); last && now > last + 300)
            {
                uint32 const down = now - last;
                for (auto& [account, h] : s_worldHomes)
                    if (h.dueAt)
                    {
                        h.dueAt += down;
                        SaveWorldHome(h);
                    }
                LOG_INFO("module", "housing: world home upkeep paused for {} s of downtime", down);
            }
        size_t spawned = 0;
        for (auto const& [account, h] : s_worldHomes)
            if (h.state != WhPacked)
            {
                SpawnWorldHome(h);
                ++spawned;
            }
        LOG_INFO("module", "housing: {} world homes ({} standing), {} apartment buildings, {} entrances kept clear",
            s_worldHomes.size(), spawned, s_buildings.size(), s_dungeonDoors.size());
    }

    // A door challenge is bound to a character and a live world spawn. It never grants
    // MayEnter, household membership, editing, storage rights, or neighborhood access.
    struct DoorPick
    {
        ObjectGuid door;
        uint32 owner, house, nonce, target;
        uint64 expires, pressed = 0;
        uint32 limit = 0, breaks = 0, attempts = 0;
        bool entering = false;
        bool prison = false; // the Stockades exit instead of a home
    };

    // How forgiving a lock is. "near" lists how far off each hint still shows, with the turn it allows.
    struct LockRules
    {
        uint32 open, attempts, breaks, grace, seconds, cooldown;
        std::vector<std::pair<uint32, uint32>> near;
    };
    LockRules const HomeLock{ 6, 24, 3, 650, 60, 60, { { 15, 80 }, { 32, 55 }, { 60, 35 } } };
    // Six tries and one vague hint: even perfect play gets out about half the time.
    LockRules const PrisonLock{ 2, 6, 2, 450, 45, 180, { { 10, 55 } } };
    std::unordered_map<ObjectGuid, DoorPick> s_doorPicks;
    std::unordered_map<ObjectGuid, uint64> s_pickCooldown;

    char const* PrivateHouseDenial(Player* player, WorldHome const& h, House const& house)
    {
        if (h.state != WhActive || h.building || h.house != house.id || house.account != h.account)
            return "Only active standalone world homes can be picked.";
        if (h.account == player->GetSession()->GetAccountId() || MayEnter(player, house))
            return "You already have access. Use the front door normally.";
        if (!s_wh.maps.count(h.map) || IsNeighborhoodMap(h.map) || IsHousingMap(h.map))
            return "Lockpicking is unavailable on this map.";
        if (!Room(house))
            return "The interior for this home is unavailable.";
        // An interior can also be attached to a neighborhood plot.
        for (auto const& [lot, houseId] : s_plotHouse)
            if (houseId == h.house)
                return "This home shares a neighborhood interior and is protected.";
        return nullptr;
    }

    char const* DoorDenial(Player* player, GameObject* go, WorldHome const& h, House const& house)
    {
        if (!sWorld->getBoolConfig(CONFIG_ESTERIA_WORLD_PVP) ||
            !sWorld->getBoolConfig(CONFIG_ESTERIA_CITY_WATCH_ARRESTS) || !Acore::WorldPvp::CanUseBountyEscrow())
            return "The realm's crime system is unavailable.";
        if (!player->IsInWorld() || player->IsBeingTeleported() || player->GetSession()->PlayerLogout())
            return "Finish travelling before picking a lock.";
        if (!player->IsAlive() || player->IsInCombat() || player->InCityCustody())
            return "You must be alive, out of combat and free of custody.";
        if (player->IsInFlight() || player->GetVehicle() || player->GetTransport())
            return "Leave your vehicle or transport before picking a lock.";
        if (!player->GetMap()->IsWorldMap() || HoodOfMap(player->GetMap()) || player->GetMapId() != h.map)
            return "Only world home entrances can be picked.";
        if (char const* reason = PrivateHouseDenial(player, h, house))
            return reason;
        auto pieces = s_worldSpawned.find(h.account);
        auto door = s_worldDoor.find(h.account);
        if (!go || !go->IsInWorld() || pieces == s_worldSpawned.end() || door == s_worldDoor.end() ||
            go->GetExactDist2d(door->second.first, door->second.second) > 1.0f ||
            std::find(pieces->second.begin(), pieces->second.end(), go->GetGUID()) == pieces->second.end())
            return "This door is no longer active. Click the current front door.";

        // Use the same phase and scaled interaction bounds as ordinary game object use.
        // The mat sits flush with the foundation. Also check the space directly above it
        // at player eye level, keeping terrain, walls and dynamic collision enabled.
        if (!go->IsWithinDistInMap(player))
            return "Move within reach of the front door.";
        if (!player->IsWithinLOSInMap(go) &&
            !player->IsWithinLOS(go->GetPositionX(), go->GetPositionY(), go->GetPositionZ()))
            return "The lock is obstructed. Face the door from outside.";
        return nullptr;
    }

    // House doors only count usable stacks in the backpack and equipped bags. The entry-based
    // inventory APIs also count or consume digital storage, which prisoners may use too.
    struct CarriedPicks
    {
        Item* stack = nullptr;
        uint32 count = 0;
    };

    CarriedPicks FindLockpicks(Player* player, bool prison)
    {
        CarriedPicks result;
        if (prison)
            result.count = player->GetDigitalInventory().Count(Acore::WorldPvp::FenceLockpick.entry);
        auto include = [&](Item* item)
        {
            if (item && item->GetEntry() == Acore::WorldPvp::FenceLockpick.entry &&
                item->GetOwnerGUID() == player->GetGUID() && item->GetCount() &&
                !item->IsInTrade() && !item->m_lootGenerated)
            {
                if (!result.stack)
                    result.stack = item;
                result.count += item->GetCount();
            }
        };
        for (uint8 i = INVENTORY_SLOT_ITEM_START; i < INVENTORY_SLOT_ITEM_END; ++i)
            include(player->GetItemByPos(INVENTORY_SLOT_BAG_0, i));
        for (uint8 i = INVENTORY_SLOT_BAG_START; i < INVENTORY_SLOT_BAG_END; ++i)
            if (Bag* bag = player->GetBagByPos(i))
                for (uint32 j = 0; j < bag->GetBagSize(); ++j)
                    include(bag->GetItemByPos(j));
        return result;
    }

    constexpr char NeedPick[] = "Carry a lockpick from the Underbelly Fence in Dalaran.";

    constexpr uint32 STOCKADE_EXIT = 503;

    char const* PrisonDenial(Player* player)
    {
        if (!sWorld->getBoolConfig(CONFIG_ESTERIA_CITY_WATCH_ARRESTS) || !Acore::WorldPvp::CanUseBountyEscrow() ||
            !player->CanEscapeCity())
            return "You cannot break out right now.";
        AreaTrigger const* exit = sObjectMgr->GetAreaTrigger(STOCKADE_EXIT);
        if (!exit || !player->IsInAreaTriggerRadius(exit, 3.0f))
            return "Stay by the exit to work on its lock.";
        return nullptr;
    }

    void OfferPick(Player* player, DoorPick challenge, char const* denial)
    {
        ChatHandler chat(player->GetSession());
        if (denial)
        {
            chat.SendNotification(denial);
            return;
        }
        ObjectGuid const guid = player->GetGUID();
        uint64 const now = GameTime::GetGameTimeMS().count();
        auto cooldown = s_pickCooldown.find(guid);
        if (cooldown != s_pickCooldown.end() && cooldown->second > now)
        {
            chat.PSendSysMessage("You can try this again in {} seconds.", (cooldown->second - now + 999) / 1000);
            return;
        }

        CarriedPicks const picks = FindLockpicks(player, challenge.prison);
        if (!picks.count)
        {
            chat.SendNotification(NeedPick);
            return;
        }
        auto it = s_doorPicks.find(guid);
        if (it == s_doorPicks.end() || it->second.expires <= now || it->second.door != challenge.door ||
            it->second.prison != challenge.prison)
        {
            challenge.nonce = urand(1, 999999999);
            challenge.target = urand(10, 170);
            challenge.expires = now + (challenge.prison ? PrisonLock : HomeLock).seconds * 1000;
            it = s_doorPicks.insert_or_assign(guid, challenge).first;
        }
        DoorPick const& pick = it->second;
        if (!pick.entering && !pick.pressed)
            SendCommerce(player, Acore::StringFormat("pick\topen\t{}\t{}\t{}\t{}", pick.nonce, picks.count,
                (pick.expires - now) / 1000, uint32(pick.prison)));
    }

    void HandlePick(Player* player, Fields const& f)
    {
        ObjectGuid const guid = player->GetGUID();
        auto it = s_doorPicks.find(guid);
        if (f.size() < 3 || it == s_doorPicks.end() || it->second.nonce != Num(f, 2) || it->second.entering)
            return;
        DoorPick& pick = it->second;
        LockRules const& rules = pick.prison ? PrisonLock : HomeLock;
        uint64 const now = GameTime::GetGameTimeMS().count();
        auto home = s_worldHomes.find(pick.owner);
        auto house = s_houses.find(pick.house);
        auto close = [&]()
        {
            s_doorPicks.erase(guid);
            SendCommerce(player, "pick\tclose");
        };
        if (now >= pick.expires || !player->IsInWorld() ||
            (!pick.prison && (home == s_worldHomes.end() || house == s_houses.end())))
            return close();
        if (char const* reason = pick.prison ? PrisonDenial(player) :
            DoorDenial(player, player->GetMap()->GetGameObject(pick.door), home->second, house->second))
        {
            ChatHandler(player->GetSession()).SendNotification(reason);
            return close();
        }

        CarriedPicks picks = FindLockpicks(player, pick.prison);
        if (!picks.count || player->GetDigitalInventory().Failed())
        {
            ChatHandler(player->GetSession()).SendNotification(NeedPick);
            return close();
        }
        if (f[1] == "press" && !pick.pressed && f.size() == 4)
        {
            uint32 const angle = Num(f, 3); // 1..181, zero means malformed
            if (!angle || angle > 181)
                return;
            if (++pick.attempts > rules.attempts)
            {
                s_pickCooldown[guid] = now + rules.cooldown * 1000;
                ChatHandler(player->GetSession()).SendNotification("The lock has jammed. Try again later.");
                return close();
            }
            uint32 const error = uint32(std::abs(int(angle - 1) - int(pick.target)));
            pick.limit = error <= rules.open ? 100 : 15;
            for (auto hint = rules.near.rbegin(); pick.limit != 100 && hint != rules.near.rend(); ++hint)
                if (error <= hint->first)
                    pick.limit = hint->second;
            pick.pressed = now;
            SendCommerce(player, Acore::StringFormat("pick\tturn\t{}\t{}", pick.nonce, pick.limit));
            return;
        }
        if (f[1] != "release" || !pick.pressed)
            return;
        uint64 const held = now - pick.pressed;
        pick.pressed = 0;
        if (pick.limit != 100 || held < 1000)
        {
            if (pick.limit < 100 && held >= pick.limit * 10 + rules.grace)
            {
                uint32 remaining = picks.stack ? 1 : 0;
                if (picks.stack)
                    player->DestroyItemCount(picks.stack, remaining, true);
                else
                    player->DestroyItemCount(Acore::WorldPvp::FenceLockpick.entry, 1, true);
                if (remaining)
                    return close();
                auto trans = CharacterDatabase.BeginTransaction();
                player->SaveInventoryAndGoldToDB(trans);
                if (!CharacterDatabase.AsyncCommitTransaction(trans).m_future.get())
                {
                    player->GetDigitalInventory().DisconnectOnPersistenceFailure("Could not save broken lockpick.");
                    return close();
                }
                --picks.count;
                if (++pick.breaks >= rules.breaks)
                {
                    s_pickCooldown[guid] = now + rules.cooldown * 1000;
                    ChatHandler(player->GetSession()).SendNotification("Too many lockpicks broken. Try again later.");
                    return close();
                }
                if (!picks.count)
                {
                    ChatHandler(player->GetSession()).SendNotification("Your last lockpick broke. Visit the Underbelly Fence.");
                    return close();
                }
            }
            SendCommerce(player, Acore::StringFormat("pick\treset\t{}\t{}", pick.nonce, picks.count));
            return;
        }

        // Only the server knows the solution. Consume the challenge before initiating a transfer.
        if (pick.prison)
        {
            close();
            if (!player->EscapeCityCase())
                LOG_ERROR("module", "housing: {} picked the Stockades exit but was not released", guid.ToString());
            return;
        }
        if (!player->RecordCityCharge(Player::CityCharge::BreakingAndEntering))
            return close();
        pick.entering = true;
        pick.expires = now + 30000;
        SendCommerce(player, "pick\tclose");
        if (!EnterHouse(player, house->second))
        {
            s_pending.erase(guid);
            s_doorPicks.erase(guid);
        }
    }

    bool ConsumePick(Player* player, House const& house)
    {
        auto it = s_doorPicks.find(player->GetGUID());
        if (it == s_doorPicks.end())
            return false;
        DoorPick const pick = it->second;
        s_doorPicks.erase(it);
        auto home = s_worldHomes.find(pick.owner);
        return pick.entering && pick.house == house.id && home != s_worldHomes.end() &&
            pick.expires > uint64(GameTime::GetGameTimeMS().count()) && !PrivateHouseDenial(player, home->second, house);
    }

    // The front door mat of a world home: in, for whoever may, unless its upkeep is owed.
    bool WorldHomeDoor(Player* player, GameObject* go)
    {
        for (auto const& [account, door] : s_worldDoor)
        {
            auto h = s_worldHomes.find(account);
            if (h == s_worldHomes.end() || h->second.map != go->GetMapId() || go->GetExactDist2d(door.first, door.second) > 1.0f)
                continue;
            auto house = s_houses.find(h->second.house);
            if (house == s_houses.end())
                return true;
            bool const owner = account == player->GetSession()->GetAccountId();
            if (h->second.state == WhLocked)
                ChatHandler(player->GetSession()).SendNotification(owner ? "Your home is locked until its upkeep is paid "
                    "(World Home window)." : "This home is locked: its upkeep is unpaid.");
            else if (MayEnter(player, house->second))
                EnterHouse(player, house->second);
            else
                OfferPick(player, DoorPick{ go->GetGUID(), h->second.account, h->second.house },
                    DoorDenial(player, go, h->second, house->second));
            return true;
        }
        return ApartmentDoor(player, go);
    }

    bool IsHousingGM(Player* player) { return player->GetSession()->GetSecurity() >= SEC_GAMEMASTER; }

    // "worldhome" state(0 none 1 standing 2 locked 3 packed) house zone coffer weekCost dueIn owed owedWeeks packWeeks
    //   condition placePrice cofferRoom message unit(0: a house of its own) buildingName dx dy dz turn scale (its placement)
    //   skirt (foundation style) gm (1: may open the Apartments window) foundation (0 off, 1 on) style
    // then "whskirt" index name (foundation styles), "whhouse" id label foundation style (the account's houses; foundation: what
    // its look starts with, 0 or 1), "whstyle" id name foundation category (house styles), "whmat" item points count name (accepted materials)
    void SendWorldHome(Player* player, std::string const& message = "")
    {
        uint32 const account = player->GetSession()->GetAccountId();
        auto it = s_worldHomes.find(account);
        WorldHome const* h = it == s_worldHomes.end() ? nullptr : &it->second;
        uint32 const now = uint32(GameTime::GetGameTime().count());
        uint8 const state = !h ? 0 : h->state == WhActive ? 1 : h->state == WhLocked ? 2 : 3;
        PlotLook const look = LookOf(WorldLot(account));
        auto const Fmt = [](float v) { char b[24]; std::snprintf(b, sizeof(b), "%.2f", v); return std::string(b); };
        std::string zone;
        if (h && h->state != WhPacked)
            if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(h->zone))
                zone = a->area_name[0];
        uint64 const cap = uint64(s_wh.upkeep) * s_wh.maxWeeks + (h ? h->owed : 0);
        uint64 const room = h && h->state != WhPacked && cap > h->coffer ? cap - h->coffer : 0;
        std::ostringstream out;
        out << Join({ "worldhome", S(state), S(h ? h->house : 0), zone, S(h ? h->coffer : 0), S(h ? WeekCost(*h) : s_wh.upkeep),
            S(h && h->dueAt > now ? h->dueAt - now : 0), S(h ? h->owed : 0), S(h ? h->owedWeeks : 0), S(s_wh.packWeeks),
            S(h ? h->condition : 100), S(s_wh.placePrice), S(room), message, S(h && h->state != WhPacked ? h->unit : 0),
            h && h->building && s_exteriorStyles.count(s_buildings[h->building].style) ? s_exteriorStyles[s_buildings[h->building].style]
                : std::string(), Fmt(look.dx), Fmt(look.dy), Fmt(look.dz), Fmt(look.turn), Fmt(look.scale),
            S(h ? h->skirt & ~SkirtOff : 0), S(IsHousingGM(player) ? 1 : 0), S(h && h->skirt & SkirtOff ? 0 : 1), S(look.style) });
        for (uint8 i = 0; i < SkirtCount; ++i)
            out << '\n' << Join({ "whskirt", S(i), SkirtNames[i] });
        for (uint32 id : s_accountHouses[account])
        {
            House const& house = s_houses[id];
            std::string label = "House " + std::to_string(id) + " (" + std::to_string(house.rooms.size()) + " rooms)";
            uint32 style = PlotLook().style;
            if (auto lots = s_houseLots.find(id); lots != s_houseLots.end() && !lots->second.empty())
            {
                style = LookOf(*lots->second.begin()).style;
                if (Hood const* hood = FindHood(lots->second.begin()->first))
                    label += ", plot " + std::to_string(lots->second.begin()->second + 1) + " in " + HoodName(*hood);
            }
            out << "\n" << Join({ "whhouse", S(id), label, S(s_bareStyles.count(style) ? 0 : 1), S(style) });
        }
        for (auto const& [id, name] : s_exteriorStyles)
            out << "\n" << Join({ "whstyle", S(id), name, S(s_bareStyles.count(id) ? 0 : 1), s_styleCategory[id] });
        for (auto const& [item, points] : s_wh.materials)
            if (ItemTemplate const* proto = sObjectMgr->GetItemTemplate(item))
                out << "\n" << Join({ "whmat", S(item), S(points), S(player->GetItemCount(item)), proto->Name1 });
        SendCommerce(player, out.str());
    }

    // Moving into a free unit of building b: the account's one world home, as a unit (house choice as PlaceWorldHome's).
    std::string RentUnit(Player* player, ApartmentBuilding const& b, uint32 choice)
    {
        uint32 const account = player->GetSession()->GetAccountId();
        auto existing = s_worldHomes.find(account);
        if (existing != s_worldHomes.end() && existing->second.state != WhPacked)
            return "You already have a home. Pack it up or move out first.";
        if (player->GetMapId() != b.map || player->GetExactDist2d(b.pos[0], b.pos[1]) > 60.0f)
            return "Stand at the building's door to rent a unit.";
        uint8 unit = 0;
        for (uint8 u = 1; u <= b.units && !unit; ++u)
            if (!UnitTenant(b.id, u))
                unit = u;
        if (!unit)
            return "Every unit here is taken.";
        uint32 houseId = 0;
        if (std::string const error = ChooseHouse(account, choice, houseId); !error.empty())
            return error;
        if (!player->HasEnoughMoney(s_wh.aptFee))
            return "Moving in costs " + Gold(s_wh.aptFee) + ".";
        if (!houseId)
        {
            House* made = Claim(player);
            if (!made)
                return "Housing could not create your house.";
            houseId = made->id;
        }
        ClearPreview(account);
        WorldHome h = existing != s_worldHomes.end() ? existing->second : WorldHome{}; // a packed-up home keeps its coffer
        h.account = account;
        h.house = houseId;
        h.state = WhActive;
        h.map = b.map;
        h.zone = b.zone;
        for (int i = 0; i < 4; ++i) h.pos[i] = b.pos[i];
        h.stand[0] = b.pos[0];
        h.stand[1] = b.pos[1];
        h.owed = 0;
        h.owedWeeks = 0;
        h.warned = false;
        h.condition = 100;
        h.dueAt = uint32(GameTime::GetGameTime().count()) + WeekSeconds; // the move-in fee covers the first week
        h.building = b.id;
        h.unit = unit;
        s_worldHomes[account] = h;
        SaveWorldHome(h);
        player->ModifyMoney(-int32(s_wh.aptFee));
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        SyncHomeSpells(player);
        LOG_INFO("module", "housing: {} rented unit {} of apartment building {} (house {})", player->GetName(), unit, b.id, houseId);
        return "";
    }

    enum ApartmentAct : uint32 { AptEnter = 1, AptRentNew = 2, AptRentHouse = 3, AptVisit = 4 };
    uint32 AptAction(uint32 kind, uint32 value) { return kind << 28 | (value & 0x0FFFFFFFu); }

    ApartmentBuilding const* BuildingAtDoor(GameObject* go)
    {
        for (auto const& [id, door] : s_buildingDoor)
            if (auto b = s_buildings.find(id); b != s_buildings.end() && b->second.map == go->GetMapId()
                && go->GetExactDist2d(door.first, door.second) <= 1.0f)
                return &b->second;
        return nullptr;
    }

    // An apartment building's front door: your unit, renting one, or knocking at a neighbour's.
    bool ApartmentDoor(Player* player, GameObject* go)
    {
        ApartmentBuilding const* b = BuildingAtDoor(go);
        if (!b)
            return false;
        uint32 const account = player->GetSession()->GetAccountId();
        auto mine = s_worldHomes.find(account);
        bool const homeless = mine == s_worldHomes.end() || mine->second.state == WhPacked;
        ClearGossipMenuFor(player);
        if (!homeless && mine->second.building == b->id)
            AddGossipItemFor(player, GOSSIP_ICON_INTERACT_1, "Go up to your apartment (unit " + std::to_string(mine->second.unit) + ").",
                b->id, AptAction(AptEnter, 0));
        else if (homeless)
        {
            uint32 free = 0;
            for (uint8 u = 1; u <= b->units; ++u)
                free += UnitTenant(b->id, u) ? 0 : 1;
            std::string const confirm = "Rent a unit here? The rent of " + Gold(s_wh.aptRent) + " a week comes from your home's "
                "coffer (World Home window); the first week is included.";
            if (free)
            {
                AddGossipItemFor(player, GOSSIP_ICON_MONEY_BAG, "Rent a unit with a new home (" + std::to_string(free) + " free).",
                    b->id, AptAction(AptRentNew, 0), confirm, s_wh.aptFee, false);
                for (uint32 id : s_accountHouses[account])
                    AddGossipItemFor(player, GOSSIP_ICON_MONEY_BAG, "Rent a unit for house " + std::to_string(id) + " ("
                        + std::to_string(s_houses[id].rooms.size()) + " rooms).", b->id, AptAction(AptRentHouse, id), confirm,
                        s_wh.aptFee, false);
            }
            else
                AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Every unit here is taken.", b->id, 0);
        }
        else
            AddGossipItemFor(player, GOSSIP_ICON_CHAT, "You have a home elsewhere. Pack it up to rent here.", b->id, 0);
        for (uint8 u = 1; u <= b->units; ++u)
            if (WorldHome const* t = UnitTenant(b->id, u); t && t->account != account)
                if (auto house = s_houses.find(t->house); house != s_houses.end())
                    AddGossipItemFor(player, GOSSIP_ICON_CHAT, "Knock at unit " + std::to_string(u) + " (" + house->second.owner + ").",
                        b->id, AptAction(AptVisit, t->account));
        SendGossipMenuFor(player, DEFAULT_GOSSIP_MESSAGE, go->GetGUID());
        return true;
    }

    bool ApartmentSelect(Player* player, GameObject* go, uint32 sender, uint32 action)
    {
        CloseGossipMenuFor(player);
        ApartmentBuilding const* b = BuildingAtDoor(go);
        if (!b || b->id != sender)
            return true;
        uint32 const kind = action >> 28, value = action & 0x0FFFFFFFu;
        uint32 const account = player->GetSession()->GetAccountId();
        ChatHandler chat(player->GetSession());
        if (kind == AptEnter || kind == AptVisit)
        {
            auto h = s_worldHomes.find(kind == AptEnter ? account : value);
            if (h == s_worldHomes.end() || h->second.building != b->id || h->second.state == WhPacked)
                return true;
            auto house = s_houses.find(h->second.house);
            if (house == s_houses.end())
                return true;
            if (h->second.state == WhLocked)
                chat.SendNotification(kind == AptEnter ? "Your apartment is locked until its rent is paid (World Home window)."
                    : "This apartment is locked: its rent is unpaid.");
            else if (MayEnter(player, house->second))
                EnterHouse(player, house->second);
            else
                chat.SendNotification("Nobody answers. The tenant has not opened it to you.");
        }
        else if (kind == AptRentNew || kind == AptRentHouse)
        {
            std::string const error = RentUnit(player, *b, kind == AptRentHouse ? value : 0);
            if (!error.empty())
                chat.SendNotification("{}", error);
            SendWorldHome(player, error.empty() ? "Welcome home: unit " + std::to_string(s_worldHomes[account].unit) + "." : error);
        }
        return true;
    }

    // The Placement keys' answer, as a plot's: dx north and dy west of the spot, dz up, turn degrees, scale (0: the
    // house's own size, before placing).
    struct Nudge { float dx = 0, dy = 0, dz = 0, turn = 0, scale = 0; };

    std::string CheckNudge(Nudge const& n)
    {
        if (!std::isfinite(n.dx) || !std::isfinite(n.dy) || !std::isfinite(n.dz) || !std::isfinite(n.turn) || !std::isfinite(n.scale)
            || n.dx * n.dx + n.dy * n.dy > PlotReachYd * PlotReachYd + 0.01f || std::fabs(n.dz) > PlotHeightYd + 0.01f)
            return "The house cannot move that far from its spot.";
        if (n.scale && (n.scale < HouseMinScale - 0.001f || n.scale > HouseMaxScale + 0.001f))
            return "The house cannot be that size.";
        return "";
    }

    void SaveWorldLook(Lot const& lot, PlotLook const& look)
    {
        s_plotLook[lot] = look;
        CharacterDatabase.Execute("REPLACE INTO housing_plot_style (neighborhood_id, plot, style, offset_x, offset_y, turn, offset_z, "
            "scale) VALUES ({}, {}, {}, {}, {}, {}, {}, {})", lot.first, lot.second, look.style, look.dx, look.dy, look.turn, look.dz,
            look.scale);
    }

    // Moves a standing world home within reach of where it was placed (the plot Placement keys), every rule checked again.
    std::string AdjustWorldHome(Player* player, Nudge const& n)
    {
        auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
        if (it == s_worldHomes.end() || it->second.state == WhPacked || it->second.building)
            return "You have no world home standing.";
        WorldHome& h = it->second;
        if (std::string const error = CheckNudge(n); !error.empty())
            return error;
        if (player->GetMapId() != h.map || player->GetExactDist2d(h.pos[0], h.pos[1]) > 100.0f)
            return "Stand near your home to move it.";
        Lot const lot = WorldLot(h.account);
        PlotLook look = LookOf(lot);
        float const scale = n.scale ? n.scale : look.scale;
        WorldHome site = h;
        site.pos[0] += n.dx;
        site.pos[1] += n.dy;
        if (std::string const error = CheckWorldSite(player, site, scale, Floating(look.style)); !error.empty())
            return error;
        look.dx = n.dx; look.dy = n.dy; look.dz = n.dz; look.turn = n.turn; look.scale = scale;
        SaveWorldLook(lot, look);
        SpawnWorldHome(h);
        return "";
    }

    // A standing home's foundation skirt style, for free: the pieces respawn with the new art kit.
    std::string SkirtWorldHome(Player* player, uint64 skirt)
    {
        auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
        if (it == s_worldHomes.end() || it->second.state == WhPacked || it->second.building)
            return "You have no world home standing.";
        if (skirt >= SkirtCount)
            return "That foundation is not available.";
        it->second.skirt = uint8(skirt | (it->second.skirt & SkirtOff));
        SaveWorldHome(it->second);
        SpawnWorldHome(it->second);
        return std::string("Foundation: ") + SkirtNames[skirt] + ".";
    }

    // The foundation under a standing home, on or off, for free.
    std::string FoundationWorldHome(Player* player, bool on)
    {
        auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
        if (it == s_worldHomes.end() || it->second.state == WhPacked || it->second.building)
            return "You have no world home standing.";
        it->second.skirt = uint8((it->second.skirt & ~SkirtOff) | (on ? 0 : SkirtOff));
        SaveWorldHome(it->second);
        SpawnWorldHome(it->second);
        return on ? "Your home stands on a foundation." : "Your home stands without a foundation.";
    }

    // style: a house style (housing_exterior_style) to build it in, or 0 for the chosen house's own look. n moves it from
    // the spot in front of the player, as the Placement keys do. foundation: "1" on, "0" off, else as the style starts.
    std::string PlaceWorldHome(Player* player, uint32 choice, uint32 style, bool preview, Nudge const& n, uint8 skirt,
        std::string const& foundation)
    {
        if (skirt >= SkirtCount)
            skirt = 0;
        uint32 const account = player->GetSession()->GetAccountId();
        auto existing = s_worldHomes.find(account);
        if (existing != s_worldHomes.end() && existing->second.state != WhPacked)
            return existing->second.building ? "You rent an apartment. Move out first to build a home of your own."
                : "Your world home already stands. Pack it up first to move it.";
        uint32 houseId = 0;
        if (std::string const error = ChooseHouse(account, choice, houseId); !error.empty())
            return error;
        if (style && !s_exteriorStyles.count(style))
            return "That house style is not available.";
        if (std::string const error = CheckNudge(n); !error.empty())
            return error;
        // the look the house will have, worked out under the world home's own lot (preview included)
        Lot const lot = WorldLot(account);
        float scale = 1;
        if (houseId)
            if (auto lots = s_houseLots.find(houseId); lots != s_houseLots.end() && !lots->second.empty())
                scale = LookOf(*lots->second.begin()).scale;
        if (n.scale)
            scale = n.scale;
        bool const floating = Floating(style); // a house's own look never is: plots don't take them
        WorldHome h = SiteInFront(player, account, scale, floating);
        h.pos[0] += n.dx; // the spot itself moves; the door still turns toward where the player stands
        h.pos[1] += n.dy;
        if (std::string const error = CheckWorldSite(player, h, scale, floating); !error.empty())
            return error;
        if (!preview && !player->HasEnoughMoney(s_wh.placePrice))
            return "Building a home here costs " + Gold(s_wh.placePrice) + ".";
        if (!preview && !houseId)
        {
            House* made = Claim(player);
            if (!made)
                return "Housing could not create your house.";
            houseId = made->id;
        }
        CopyLook(account, houseId);
        PlotLook look = LookOf(lot);
        if (style)
            look.style = style;
        if (foundation == "0" || (foundation != "1" && s_bareStyles.count(look.style)))
            skirt |= SkirtOff;
        look.scale = scale;
        look.dz = n.dz;
        look.turn = 0; // FaceDoor turns the door toward the player first; the player's turn goes on top
        SaveWorldLook(lot, look);
        h.pos[3] = FaceDoor(lot, h);
        look.turn = n.turn;
        SaveWorldLook(lot, look);
        ClearPreview(account);
        if (preview)
        {
            WorldPreview& p = s_worldPreview[account];
            p.map = h.map;
            p.msLeft = PreviewMs;
            p.guids = SpawnPieces(player->GetMap(), Exterior(lot, WorldPlot(h)), SkirtArtKit(skirt));
            return "";
        }
        uint32 const now = uint32(GameTime::GetGameTime().count());
        h.house = houseId;
        h.skirt = skirt;
        h.state = WhActive;
        h.owed = 0;
        h.owedWeeks = 0;
        h.warned = false;
        if (existing == s_worldHomes.end())
            h.condition = 100;
        h.dueAt = now + WeekSeconds; // the placement fee covers the first week
        s_worldHomes[account] = h;
        SaveWorldHome(h);
        player->ModifyMoney(-int32(s_wh.placePrice));
        sLegacyMgr->CreditOnce(player, LEGACY_HOMESTEADING, 50, LEGACY_MILESTONE_WORLD_HOME, 0);
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        SpawnWorldHome(h);
        SyncHomeSpells(player);
        LOG_INFO("module", "housing: {} placed world home (house {}) on map {} at {:.1f} {:.1f} {:.1f}", player->GetName(), houseId,
            h.map, h.pos[0], h.pos[1], h.pos[2]);
        return "";
    }

    std::string DepositWorldHome(Player* player, uint64 copper)
    {
        auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
        if (it == s_worldHomes.end() || it->second.state == WhPacked)
            return "You have no world home standing.";
        WorldHome& h = it->second;
        uint64 const cap = uint64(s_wh.upkeep) * s_wh.maxWeeks + h.owed;
        copper = std::min<uint64>(copper, cap > h.coffer ? cap - h.coffer : 0);
        if (!copper)
            return "The coffer is full.";
        if (copper > uint64(MAX_MONEY_AMOUNT) || !player->HasEnoughMoney(uint32(copper)))
            return "You don't have that much gold.";
        player->ModifyMoney(-int32(copper));
        h.coffer += copper;
        Settle(h);
        SaveWorldHome(h);
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        return "";
    }

    // Takes materials from the bags, in the configured order, until the home is in perfect condition.
    std::string MaintainWorldHome(Player* player)
    {
        auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
        if (it == s_worldHomes.end() || it->second.state == WhPacked)
            return "You have no world home standing.";
        WorldHome& h = it->second;
        if (h.building)
            return "Apartments need no repairs.";
        if (h.condition >= 100)
            return "Your home is in perfect condition.";
        uint32 used = 0;
        for (auto const& [item, points] : s_wh.materials)
        {
            if (h.condition >= 100)
                break;
            uint32 const need = (100 - h.condition + points - 1) / points;
            uint32 const n = std::min(need, player->GetItemCount(item));
            if (!n)
                continue;
            player->DestroyItemCount(item, n, true);
            h.condition = uint8(std::min<uint32>(100, h.condition + n * points));
            used += n;
        }
        if (!used)
            return "You carry none of the materials a home needs.";
        SaveWorldHome(h);
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        return "Repaired with " + std::to_string(used) + " materials.";
    }

    // ---- apartment buildings, for GMs: the .apartment commands and the Apartments window share these

    ApartmentBuilding* ClosestBuilding(Player* player)
    {
        ApartmentBuilding* best = nullptr;
        float bestDistance = 60;
        for (auto& [id, b] : s_buildings)
            if (b.map == player->GetMapId())
                if (float const d = player->GetExactDist2d(b.pos[0], b.pos[1]); d < bestDistance)
                {
                    best = &b;
                    bestDistance = d;
                }
        return best;
    }

    // 16 yd in front of the GM, its front door toward them, on the terrain there
    void InFront(Player* player, ApartmentBuilding& b)
    {
        Map* map = player->GetMap();
        float const o = player->GetOrientation(), reach = 16.0f;
        b.pos[0] = player->GetPositionX() + reach * std::cos(o);
        b.pos[1] = player->GetPositionY() + reach * std::sin(o);
        b.pos[2] = map->GetHeight(b.pos[0], b.pos[1], player->GetPositionZ() + 10.0f, false, 50.0f);
        if (b.pos[2] <= INVALID_HEIGHT)
            b.pos[2] = player->GetPositionZ();
        b.pos[3] = Position::NormalizeOrientation(o + float(M_PI));
        uint32 area = 0;
        map->GetZoneAndAreaId(player->GetPhaseMask(), b.zone, area, b.pos[0], b.pos[1], b.pos[2]);
    }

    void RebuildBuilding(ApartmentBuilding const& b)
    {
        CharacterDatabase.Execute("UPDATE housing_apartment_building SET zone_id = {}, pos_x = {}, pos_y = {}, pos_z = {}, yaw = {}, "
            "skirt = {} WHERE building_id = {}", b.zone, b.pos[0], b.pos[1], b.pos[2], b.pos[3], b.skirt, b.id);
        DespawnBuilding(b.id); // tenants keep their units: those belong to the building id, not its spot
        SpawnBuilding(b);
    }

    constexpr char const* NoBuilding = "No apartment building within 60 yd.";

    std::string AptAdd(Player* player, uint32 units)
    {
        if (player->GetMap()->Instanceable())
            return "Apartment buildings stand in the open world.";
        if (!s_exteriorStyles.count(s_wh.aptStyle))
            return "House style " + std::to_string(s_wh.aptStyle) + " (EsteriaHousing.Apartment.Style) is not loaded.";
        ApartmentBuilding b;
        b.id = s_buildings.empty() ? 1 : s_buildings.rbegin()->first + 1;
        b.map = uint16(player->GetMapId());
        b.style = s_wh.aptStyle;
        b.units = uint8(std::clamp<uint32>(units ? units : s_wh.aptUnits, 1, 24));
        InFront(player, b);
        CharacterDatabase.Execute("INSERT INTO housing_apartment_building (building_id, map_id, zone_id, pos_x, pos_y, pos_z, yaw, "
            "units, style) VALUES ({}, {}, {}, {}, {}, {}, {}, {}, {})", b.id, b.map, b.zone, b.pos[0], b.pos[1], b.pos[2],
            b.pos[3], b.units, b.style);
        s_buildings[b.id] = b;
        SpawnBuilding(b);
        return "Apartment building " + std::to_string(b.id) + " placed with " + std::to_string(b.units) + " units.";
    }

    std::string AptMove(Player* player)
    {
        ApartmentBuilding* b = ClosestBuilding(player);
        if (!b)
            return NoBuilding;
        InFront(player, *b);
        RebuildBuilding(*b);
        return "Apartment building " + std::to_string(b->id) + " moved.";
    }

    // yards along the building's own facing (forward: out of its front door, side: to its left as you face the door), up,
    // and degrees anticlockwise
    std::string AptNudge(Player* player, float forward, float side, float up, float turn)
    {
        ApartmentBuilding* b = ClosestBuilding(player);
        if (!b)
            return NoBuilding;
        if (!std::isfinite(forward) || !std::isfinite(side) || !std::isfinite(up) || !std::isfinite(turn)
            || std::fabs(forward) > 50 || std::fabs(side) > 50 || std::fabs(up) > 50)
            return "Nudge at most 50 yd at a time.";
        float const yaw = b->pos[3];
        b->pos[0] += forward * std::cos(yaw) - side * std::sin(yaw);
        b->pos[1] += forward * std::sin(yaw) + side * std::cos(yaw);
        b->pos[2] += up;
        b->pos[3] = Position::NormalizeOrientation(yaw + turn * float(M_PI) / 180.0f);
        RebuildBuilding(*b);
        char buf[160];
        std::snprintf(buf, sizeof(buf), "Apartment building %u now at %.2f %.2f %.2f, facing %.0f degrees.", b->id, b->pos[0],
            b->pos[1], b->pos[2], b->pos[3] * 180.0f / float(M_PI));
        return buf;
    }

    std::string AptSkirt(Player* player, uint32 skirt)
    {
        ApartmentBuilding* b = ClosestBuilding(player);
        if (!b)
            return NoBuilding;
        if (skirt >= SkirtCount)
            return "That foundation is not available.";
        b->skirt = uint8(skirt);
        RebuildBuilding(*b);
        return "Apartment building " + std::to_string(b->id) + " foundation: " + SkirtNames[b->skirt] + ".";
    }

    // once nobody rents there
    std::string AptRemove(Player* player)
    {
        ApartmentBuilding* b = ClosestBuilding(player);
        if (!b)
            return NoBuilding;
        for (uint8 u = 1; u <= b->units; ++u)
            if (WorldHome const* t = UnitTenant(b->id, u))
                return "Unit " + std::to_string(u) + " is rented by " + AccountName(t->account)
                    + ": .worldhome pack moves a tenant out first.";
        uint32 const id = b->id;
        DespawnBuilding(id);
        s_buildings.erase(id);
        s_plotLook.erase(BuildingLot(id));
        CharacterDatabase.Execute("DELETE FROM housing_apartment_building WHERE building_id = {}", id);
        return "Apartment building " + std::to_string(id) + " removed.";
    }

    // "aptgm" near(0/1) id units zone skirt distance message, then "aptunit" unit tenant (rented units) and "whskirt"
    // index name: the building closest to the GM, for the Apartments window.
    void SendAptGM(Player* player, std::string const& message)
    {
        ApartmentBuilding const* b = ClosestBuilding(player);
        std::string zone;
        if (b)
            if (AreaTableEntry const* a = sAreaTableStore.LookupEntry(b->zone))
                zone = a->area_name[0];
        char dist[16];
        std::snprintf(dist, sizeof(dist), "%.0f", b ? player->GetExactDist2d(b->pos[0], b->pos[1]) : 0.0f);
        std::ostringstream out;
        out << Join({ "aptgm", S(b ? 1 : 0), S(b ? b->id : 0), S(b ? b->units : 0), zone, S(b ? b->skirt : 0), dist, message });
        if (b)
            for (uint8 u = 1; u <= b->units; ++u)
                if (WorldHome const* t = UnitTenant(b->id, u))
                    out << '\n' << Join({ "aptunit", S(u), AccountName(t->account) });
        for (uint8 i = 0; i < SkirtCount; ++i)
            out << '\n' << Join({ "whskirt", S(i), SkirtNames[i] });
        SendCommerce(player, out.str());
    }

    // the Apartments window's verbs ("gm..."), refused to anyone below GameMaster
    void HandleAptGM(Player* player, std::string const& cmd, Fields const& f)
    {
        if (!IsHousingGM(player))
            return;
        auto num = [&](size_t i) { return i < f.size() ? std::strtoul(f[i].c_str(), nullptr, 10) : 0ul; };
        auto flt = [&](size_t i) { return i < f.size() ? std::strtof(f[i].c_str(), nullptr) : 0.0f; };
        std::string message;
        if (cmd == "gmadd")
            message = AptAdd(player, uint32(num(2)));
        else if (cmd == "gmmove")
            message = AptMove(player);
        else if (cmd == "gmnudge")
            message = AptNudge(player, flt(2), flt(3), flt(4), flt(5));
        else if (cmd == "gmskirt")
            message = AptSkirt(player, uint32(num(2)));
        else if (cmd == "gmremove")
            message = AptRemove(player);
        SendAptGM(player, message);
    }

    // To the front door of the account's world home (an apartment: its building's), facing the house.
    std::string GoWorldHome(Player* player)
    {
        if (std::string const block = TravelBlock(player); !block.empty())
            return block;
        auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
        if (it == s_worldHomes.end() || it->second.state == WhPacked)
            return "You have no world home standing.";
        WorldHome const& h = it->second;
        uint16 map = h.map;
        float cx = h.pos[0], cy = h.pos[1], z = h.pos[2];
        std::pair<float, float> door = { cx, cy };
        if (h.building)
        {
            auto b = s_buildings.find(h.building);
            if (b == s_buildings.end())
                return "Your apartment building is gone.";
            map = b->second.map; cx = b->second.pos[0]; cy = b->second.pos[1]; z = b->second.pos[2];
            if (auto d = s_buildingDoor.find(h.building); d != s_buildingDoor.end())
                door = d->second;
        }
        else if (auto d = s_worldDoor.find(h.account); d != s_worldDoor.end())
            door = d->second;
        // 3 yd out from the mat, away from the house; no mat known: 12 yd in front of the house's yaw
        float dx = door.first - cx, dy = door.second - cy;
        float const len = std::sqrt(dx * dx + dy * dy);
        float x, y;
        if (len > 0.5f)
            x = door.first + dx / len * 3, y = door.second + dy / len * 3;
        else
            x = cx + std::cos(h.pos[3]) * 12, y = cy + std::sin(h.pos[3]) * 12;
        if (Floating(LookOf(WorldLot(h.account)).style) && !h.building) // before its door, which is behind the island's middle
        {
            Rooms::Pose out;
            Exterior(WorldLot(h.account), WorldPlot(h), &out);
            x = out.x + out.nx * 1.5f; y = out.y + out.ny * 1.5f; z = out.z;
            cx = out.x - out.nx; cy = out.y - out.ny;
            s_settling[player->GetGUID()] = 0;
        }
        else if (Map* m = sMapMgr->CreateBaseMap(map))
            if (float const ground = m->GetHeight(player->GetPhaseMask(), x, y, z + 10, true, 60); ground > INVALID_HEIGHT)
                z = ground;
        if (!player->TeleportTo(map, x, y, z + 0.5f, std::atan2(cy - y, cx - x)))
        {
            s_settling.erase(player->GetGUID());
            return "You can't travel there right now.";
        }
        return "";
    }

    // "whpins" then "whpin" x y owner state(0 open to you, 1 closed, 2 locked, 3 yours): every standing world home
    // on the asker's map, for the minimap.
    void SendWorldHomePins(Player* player)
    {
        uint32 const account = player->GetSession()->GetAccountId();
        std::ostringstream out;
        out << "whpins";
        for (auto const& [owner, h] : s_worldHomes)
        {
            if (h.state == WhPacked || h.building || h.map != player->GetMapId())
                continue;
            auto house = s_houses.find(h.house);
            if (house == s_houses.end())
                continue;
            int const state = owner == account ? 3 : h.state == WhLocked ? 2 : MayEnter(player, house->second) ? 0 : 1;
            char xy[48];
            std::snprintf(xy, sizeof(xy), "%.1f\t%.1f", h.pos[0], h.pos[1]);
            out << "\nwhpin\t" << xy << '\t' << AccountName(owner) << '\t' << state;
        }
        SendCommerce(player, out.str());
    }

    void HandleWorldHome(Player* player, Fields const& f)
    {
        std::string const& cmd = f.size() > 1 ? f[1] : std::string();
        if (cmd == "pins") // asked every few seconds by every client: no log, no window
            return SendWorldHomePins(player);
        if (cmd.rfind("gm", 0) == 0) // the GM Apartments window
            return HandleAptGM(player, cmd, f);
        auto num = [&](size_t i) { return i < f.size() ? std::strtoull(f[i].c_str(), nullptr, 10) : 0ull; };
        auto flt = [&](size_t i) { return i < f.size() ? std::strtof(f[i].c_str(), nullptr) : 0.0f; };
        std::string message;
        if (cmd == "preview" || cmd == "place")
        {
            std::string const error = PlaceWorldHome(player, uint32(num(2)), uint32(num(3)), cmd == "preview",
                { flt(4), flt(5), flt(6), flt(7), flt(8) }, uint8(std::min<uint64>(num(9), 255)), f.size() > 10 ? f[10] : std::string());
            message = !error.empty() ? error : cmd == "preview" ? "Here is your home for 30 seconds." : "Your home stands here.";
        }
        else if (cmd == "deposit")
        {
            std::string const error = DepositWorldHome(player, num(2));
            message = error.empty() ? "Deposited." : error;
        }
        else if (cmd == "adjust")
        {
            std::string const error = AdjustWorldHome(player, { flt(2), flt(3), flt(4), flt(5), flt(6) });
            message = error.empty() ? "Your home moved." : error;
        }
        else if (cmd == "go")
        {
            message = GoWorldHome(player);
            if (message.empty())
                return; // gone: nothing to show
        }
        else if (cmd == "skirt")
            message = SkirtWorldHome(player, num(2));
        else if (cmd == "foundation")
            message = FoundationWorldHome(player, num(2) != 0);
        else if (cmd == "maintain")
            message = MaintainWorldHome(player);
        else if (cmd == "pack")
        {
            auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
            if (it == s_worldHomes.end() || it->second.state == WhPacked)
                message = "You have no world home standing.";
            else if (it->second.state == WhLocked)
                message = "Pay what's owed before packing up.";
            else
            {
                bool const unit = it->second.building;
                PackUp(it->second, false);
                message = unit ? "You moved out. Your rooms, decor and coffer are kept."
                    : "Your home is packed up. Its rooms, decor and coffer are kept.";
            }
        }
        SendWorldHome(player, message);
    }

    void WorldHomeUpdate(uint32 diff)
    {
        SettleTick(diff);
        for (auto it = s_worldPreview.begin(); it != s_worldPreview.end();)
        {
            if (it->second.msLeft > diff)
            {
                it->second.msLeft -= diff;
                ++it;
                continue;
            }
            DeletePieces(it->second.map, it->second.guids);
            it = s_worldPreview.erase(it);
        }
        if ((s_worldTick += diff) >= 60000)
        {
            s_worldTick = 0;
            uint64 const now = GameTime::GetGameTimeMS().count();
            std::erase_if(s_doorPicks, [now](auto const& item) { return item.second.expires <= now; });
            std::erase_if(s_pickCooldown, [now](auto const& item) { return item.second <= now; });
            WorldHomeTick();
        }
    }

    // The way out of the Stockades. A prisoner carrying a lockpick can try it; anyone else just walks out.
    class EsteriaStockadeExit : public AreaTriggerScript
    {
    public:
        EsteriaStockadeExit() : AreaTriggerScript("at_esteria_stockade_exit") { }

        bool OnTrigger(Player* player, AreaTrigger const* /*trigger*/) override
        {
            if (!player->InCityCustody())
                return false;

            std::lock_guard<std::recursive_mutex> guard(s_lock);
            DoorPick challenge{};
            challenge.prison = true;
            OfferPick(player, challenge, PrisonDenial(player));
            return true;
        }
    };

    // On login: a word if the home is locked or the coffer can't cover the next week.
    class EsteriaHousingWorldHomes : public PlayerScript
    {
    public:
        EsteriaHousingWorldHomes() : PlayerScript("EsteriaHousingWorldHomes", { PLAYERHOOK_ON_LOGIN, PLAYERHOOK_ON_LOGOUT }) { }

        void OnPlayerLogout(Player* player) override
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            if (s_doorPicks.erase(player->GetGUID()))
                s_pending.erase(player->GetGUID());
        }

        void OnPlayerLogin(Player* player) override
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            if (!s_config.enabled || !s_loaded)
                return;
            auto it = s_worldHomes.find(player->GetSession()->GetAccountId());
            if (it == s_worldHomes.end())
                return;
            WorldHome const& h = it->second;
            if (h.state == WhLocked)
                ChatHandler(player->GetSession()).PSendSysMessage("|cffff6060Your {} is locked: it owes {}. {} more unpaid "
                    "week(s) and it will be packed up.|r", HomeKind(h), Gold(h.owed), s_wh.packWeeks - h.owedWeeks);
            else if (h.state == WhActive && h.coffer < WeekCost(h))
                ChatHandler(player->GetSession()).PSendSysMessage("|cffffd000Your world home's coffer can't pay next week's upkeep "
                    "of {}.|r", Gold(WeekCost(h)));
            if (h.state != WhPacked && !h.building && h.condition == 0)
                ChatHandler(player->GetSession()).PSendSysMessage("|cffffd000Your world home has fallen into disrepair: its upkeep "
                    "costs {}% more until you repair it with materials.|r", s_wh.surcharge);
        }
    };

    // GM tools: .worldhome info / pack, on the closest world home within 100 yd.
    class worldhome_commandscript : public CommandScript
    {
    public:
        worldhome_commandscript() : CommandScript("worldhome_commandscript") { }

        Acore::ChatCommands::ChatCommandTable GetCommands() const override
        {
            using namespace Acore::ChatCommands;
            static ChatCommandTable table =
            {
                { "info", HandleInfo, rbac::RBAC_PERM_COMMAND_GM, Console::No },
                { "pack", HandlePack, rbac::RBAC_PERM_COMMAND_GM, Console::No },
            };
            static ChatCommandTable apartment =
            {
                { "add", HandleAptAdd, rbac::RBAC_PERM_COMMAND_GM, Console::No },
                { "remove", HandleAptRemove, rbac::RBAC_PERM_COMMAND_GM, Console::No },
                { "list", HandleAptList, rbac::RBAC_PERM_COMMAND_GM, Console::No },
                { "move", HandleAptMove, rbac::RBAC_PERM_COMMAND_GM, Console::No },
                { "nudge", HandleAptNudge, rbac::RBAC_PERM_COMMAND_GM, Console::No },
                { "skirt", HandleAptSkirt, rbac::RBAC_PERM_COMMAND_GM, Console::No },
            };
            static ChatCommandTable root = { { "worldhome", table }, { "apartment", apartment } };
            return root;
        }

        // .apartment add [units]: a building in front of you, its front door toward you
        static bool HandleAptAdd(ChatHandler* handler, Optional<uint8> units)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            handler->SendSysMessage(AptAdd(handler->GetSession()->GetPlayer(), units.value_or(0)));
            return true;
        }

        // .apartment move: the closest building (60 yd) to the spot .apartment add would use, tenants and all
        static bool HandleAptMove(ChatHandler* handler)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            handler->SendSysMessage(AptMove(handler->GetSession()->GetPlayer()));
            return true;
        }

        // .apartment nudge forward [side] [up] [turn]: see AptNudge
        static bool HandleAptNudge(ChatHandler* handler, float forward, Optional<float> side, Optional<float> up, Optional<float> turn)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            handler->SendSysMessage(AptNudge(handler->GetSession()->GetPlayer(), forward, side.value_or(0), up.value_or(0),
                turn.value_or(0)));
            return true;
        }

        // .apartment skirt [n]: the closest building's foundation stone (World Home window order); no n lists them
        static bool HandleAptSkirt(ChatHandler* handler, Optional<uint8> skirt)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            Player* player = handler->GetSession()->GetPlayer();
            if (skirt && *skirt < SkirtCount)
            {
                handler->SendSysMessage(AptSkirt(player, *skirt));
                return true;
            }
            ApartmentBuilding const* b = ClosestBuilding(player);
            if (!b)
            {
                handler->SendSysMessage(NoBuilding);
                return true;
            }
            handler->PSendSysMessage("Apartment building {} foundation: {} ({}). Choose with .apartment skirt <n>:", b->id,
                b->skirt, SkirtNames[b->skirt]);
            for (uint8 i = 0; i < SkirtCount; ++i)
                handler->PSendSysMessage("  {}: {}", i, SkirtNames[i]);
            return true;
        }

        // .apartment remove: the closest building within 60 yd, once nobody rents there
        static bool HandleAptRemove(ChatHandler* handler)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            handler->SendSysMessage(AptRemove(handler->GetSession()->GetPlayer()));
            return true;
        }

        static bool HandleAptList(ChatHandler* handler)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            if (s_buildings.empty())
                handler->SendSysMessage("No apartment buildings.");
            for (auto const& [id, b] : s_buildings)
            {
                uint32 rented = 0;
                for (uint8 u = 1; u <= b.units; ++u)
                    rented += UnitTenant(id, u) ? 1 : 0;
                handler->PSendSysMessage("Building {}: map {} at {:.1f} {:.1f} {:.1f}, {} of {} units rented.", id, b.map, b.pos[0],
                    b.pos[1], b.pos[2], rented, b.units);
            }
            return true;
        }

        static WorldHome* Closest(Player* player)
        {
            WorldHome* best = nullptr;
            float bestDistance = 100;
            for (auto& [account, h] : s_worldHomes)
                if (h.state != WhPacked && h.map == player->GetMapId())
                    if (float const d = player->GetExactDist2d(h.pos[0], h.pos[1]); d < bestDistance)
                    {
                        best = &h;
                        bestDistance = d;
                    }
            return best;
        }

        static bool HandleInfo(ChatHandler* handler)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            WorldHome* h = Closest(handler->GetSession()->GetPlayer());
            if (!h)
            {
                handler->SendSysMessage("No world home within 100 yd.");
                return true;
            }
            handler->PSendSysMessage("World home of account {} ({}): house {}, {}, coffer {}, owes {} ({} weeks), condition {}.",
                h->account, AccountName(h->account), h->house, h->state == WhLocked ? "locked" : "standing", Gold(h->coffer),
                Gold(h->owed), h->owedWeeks, h->condition);
            return true;
        }

        static bool HandlePack(ChatHandler* handler)
        {
            std::lock_guard<std::recursive_mutex> guard(s_lock);
            WorldHome* h = Closest(handler->GetSession()->GetPlayer());
            if (!h)
            {
                handler->SendSysMessage("No world home within 100 yd.");
                return true;
            }
            PackUp(*h, false);
            MailOwner(h->account, "Your home was packed up", "A Game Master took your world home down. Its rooms, decor and coffer "
                "are saved: place it again from the World Home window.");
            handler->PSendSysMessage("Packed up the world home of account {}.", h->account);
            return true;
        }
    };
