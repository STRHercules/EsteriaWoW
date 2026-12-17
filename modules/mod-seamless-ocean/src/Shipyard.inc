// Shipyard commands share the Ship window's private addon channel. Never accept a target
// player, hull identity or model path from the client. Only catalog IDs are editable.
struct DeckArt
{
    uint32 file;
    std::string name;
};

std::map<uint32, DeckArt> DeckCatalog;
std::mutex FitLock;
std::map<uint32, ShipFit> HullFits;
uint32 FitRevision = 1;
constexpr uint32 MaxPieces = 24;

void LoadShipyard()
{
    // Additional collections can reuse the same catalog and stable decor IDs.
    if (QueryResult rows = WorldDatabase.Query("SELECT decor_id, model_fdid, name FROM housing_decor_catalog "
        "WHERE enabled=1 AND surface=0 AND model_fdid BETWEEN 1 AND 99999999 AND "
        "decor_id IN (720,838,947,1294,1410,1411,2089,2090,494,9140)"))
        do
        {
            Field* f = rows->Fetch();
            DeckCatalog.emplace(f[0].Get<uint32>(), DeckArt{f[1].Get<uint32>(), f[2].Get<std::string>()});
        } while (rows->NextRow());

    if (QueryResult rows = CharacterDatabase.Query("SELECT hull,hx,hy,hz,heading,dx,dy,dz,facing,stance FROM seamless_ship_fit"))
        do
        {
            Field* f = rows->Fetch();
            auto& fit = HullFits[f[0].Get<uint32>()];
            for (size_t i = 0; i < fit.size(); ++i)
                fit[i] = f[i + 1].Get<int32>();
        } while (rows->NextRow());

    LOG_INFO("module.seamless", "Shipyard: {} catalog pieces, {} global fits", DeckCatalog.size(), HullFits.size());
}

Position YardPosition(int32 const* v)
{
    return {v[0] * 0.01f, v[1] * 0.01f, v[2] * 0.01f, v[3] * float(M_PI / 180.0)};
}

ShipFit DefaultFit(Creature* ship)
{
    auto const& seats = ship->GetVehicleKit()->Seats;
    auto seat = seats.at(0).SeatInfo;
    Position exit = SeamlessShips::DeckFor(ship->GetEntry()).landing;
    auto cm = [](float v) { return int32(std::round(v * 100.0f)); };
    return {cm(seat->m_attachmentOffsetX), cm(seat->m_attachmentOffsetY), cm(seat->m_attachmentOffsetZ), 0,
        cm(exit.GetPositionX()), cm(exit.GetPositionY()), cm(exit.GetPositionZ()) + 35, 0, -1};
}

template<size_t N>
std::string YardFields(std::array<int32, N> const& values)
{
    std::string out;
    for (int32 v : values)
        out += "\t" + std::to_string(v);

    return out;
}

void ApplyShipFit(Player* captain, Creature* ship)
{
    ShipData* d = Data(captain);
    Vehicle* kit = ship->GetVehicleKit();
    std::lock_guard<std::mutex> guard(FitLock);
    if (d->fitRevision == FitRevision)
        return;

    d->fitRevision = FitRevision;
    d->viewers.clear();
    auto it = HullFits.find(ship->GetEntry());
    d->customFit = it != HullFits.end();
    d->fit = d->customFit ? it->second : DefaultFit(ship);
    Position helm = YardPosition(d->fit.data());
    kit->EnableDeck(SeamlessShips::Walkable, YardPosition(d->fit.data() + 4));
    kit->SetDeckHelm(d->customFit ? std::make_optional(helm) : std::nullopt);
    if (Unit* driver = kit->GetPassenger(0))
        if (driver == captain)
            driver->m_movementInfo.transport.pos = helm;
}

// One snapshot on entering visibility, editing, reloading the UI or changing maps.
// The client moves pieces with its own hull matrix between snapshots.
void PublishDeck(Player* captain, Creature* ship)
{
    ShipData* d = Data(captain);
    ApplyShipFit(captain, ship);
    uint64 id = ship->GetGUID().GetRawValue();
    std::string key = Acore::StringFormat("{}\t{}", uint32(id >> 32), uint32(id));
    std::map<ObjectGuid, uint32> visible;
    for (auto const& ref : ship->GetMap()->GetPlayers())
    {
        Player* viewer = ref.GetSource();
        if (!viewer || !viewer->IsInWorld() || !viewer->HaveAtClient(ship))
            continue;

        uint32 serial = Data(viewer)->yardSerial;
        visible.emplace(viewer->GetGUID(), serial);
        auto previous = d->viewers.find(viewer->GetGUID());
        if (previous != d->viewers.end() && previous->second == serial)
            continue;

        UiSend(viewer, "rig\t" + key + "\t" + std::to_string(ship->GetEntry()) +
            (d->customFit ? "\t1" : "\t0") + YardFields(d->fit));
        if (!HasShipyard(ship->GetEntry()))
            continue;

        for (auto const& [slot, piece] : d->pieces[ship->GetEntry()])
        {
            auto art = DeckCatalog.find(piece[0]);
            if (art != DeckCatalog.end())
                UiSend(viewer, Acore::StringFormat("prop\t{}\t{}\t{}{}", key, slot, art->second.file, YardFields(piece)));
        }
    }

    d->viewers.swap(visible);
}

bool AtShip(Player* player, Creature* ship)
{
    if (!ship || !ship->IsAlive() || !ship->GetVehicleKit() || !ship->GetVehicleKit()->HasDeck())
        return false;

    if (player->GetTransGUID() == ship->GetGUID())
        return true;

    for (Unit* seat = player->GetVehicleBase(); seat; seat = seat->GetVehicleBase())
        if (seat == ship)
            return true;

    return false;
}

void YardCommand(Player* player, std::vector<std::string_view> const& args)
{
    ShipData* d = Data(player);
    Creature* ship = SeamlessOwnShip(player);
    ChatHandler chat(player->GetSession());
    if (!d->loaded || !player->IsAlive() || !AtShip(player, ship))
    {
        chat.SendNotification("Board your own ship first.");
        return;
    }

    bool admin = player->GetSession()->GetSecurity() >= SEC_ADMINISTRATOR;
    uint32 hull = ship->GetEntry();
    uint32 owner = player->GetGUID().GetCounter();
    auto& pieces = d->pieces[hull];
    auto arg = [&args](size_t i)
    {
        return i < args.size() ? Acore::StringTo<int32>(args[i]).value_or(-999999) : -999999;
    };

    if (args.size() < 2)
        return;

    if (args[1] != "open" && (arg(2) != int32(hull) || d->yardCooldown))
        return;

    if (!d->ownedHulls.count(hull))
        return;

    if (!HasShipyard(hull) && !(admin && (args[1] == "fit" || args[1] == "reset" || args[1] == "open")))
    {
        chat.SendNotification("Shipyard requires a Sloop or larger ship, or a Vrykul longboat, longship or ghostship.");
        return;
    }

    HullTier const* tier = TierOf(ship);
    if (!tier)
        return;

    if (args[1] == "mount" || args[1] == "unmount")
    {
        int32 slot = arg(3);
        if (slot < 1 || slot > tier->cannons || slot > Rank(d, tier->tier, Cannons) ||
            RecentlyHit(ship) || player->IsInCombat())
        {
            chat.SendNotification("Use an unlocked cannon outside combat.");
            return;
        }

        auto& guns = d->guns[hull];
        if (args[1] == "unmount")
        {
            guns.erase(slot);
            CharacterDatabase.Execute("DELETE FROM seamless_ship_cannon WHERE guid={} AND hull={} AND slot={}",
                owner, hull, slot);
        }
        else
        {
            CannonFit fit{arg(4), arg(5), arg(6), arg(7)};
            Position pos = YardPosition(fit.data());
            if (fit[3] < -360 || fit[3] > 360 || !SeamlessShips::OnDeck(hull, pos, true))
            {
                chat.SendNotification("Pick a clear deck surface for the cannon.");
                return;
            }

            for (auto const& [other, saved] : guns)
                if (int32(other) != slot && pos.GetExactDist(YardPosition(saved.data())) < 1.5f)
                {
                    chat.SendNotification("Leave room between cannons.");
                    return;
                }

            guns[slot] = fit;
            CharacterDatabase.Execute("REPLACE INTO seamless_ship_cannon (guid,hull,slot,x,y,z,yaw) "
                "VALUES ({},{},{},{},{},{},{})", owner, hull, slot, fit[0], fit[1], fit[2], fit[3]);
        }

        chat.SendNotification("Cannon position saved. Pack and summon the ship to apply it.");
    }
    else if (args[1] == "cannon")
    {
        if (RecentlyHit(ship) || player->IsInCombat() || arg(3) != Rank(d, tier->tier, Cannons) + 1)
            return;

        npc_seamless_shipwright::BuyUpgrade(player, tier->tier, Cannons);
    }
    else if (args[1] == "fit" || args[1] == "reset")
    {
        if (!admin)
            return;

        ShipFit fit{};
        if (args[1] == "fit")
        {
            for (size_t i = 0; i < fit.size(); ++i)
            {
                fit[i] = arg(i + 3);
                if (fit[i] < -9500 || fit[i] > 9500)
                    return;
            }

            if (fit[8] < -1 || fit[8] >= 506 || !SeamlessShips::OnDeck(hull, YardPosition(fit.data() + 4)))
            {
                chat.SendNotification("Pick a dismount point on the deck and a valid animation.");
                return;
            }
        }

        std::lock_guard<std::mutex> guard(FitLock);
        if (args[1] == "reset")
        {
            CharacterDatabase.DirectExecute("DELETE FROM seamless_ship_fit WHERE hull={}", hull);
            HullFits.erase(hull);
        }
        else
        {
            CharacterDatabase.DirectExecute("REPLACE INTO seamless_ship_fit (hull,hx,hy,hz,heading,dx,dy,dz,facing,stance) "
                "VALUES ({},{},{},{},{},{},{},{},{},{})", hull, fit[0], fit[1], fit[2], fit[3], fit[4], fit[5], fit[6], fit[7], fit[8]);
            HullFits[hull] = fit;
        }

        ++FitRevision;
    }
    else if (args[1] == "put" || args[1] == "remove")
    {
        int32 slot = arg(3);
        if (slot < 1 || slot > int32(MaxPieces))
            return;

        if (args[1] == "remove")
        {
            if (!pieces.erase(slot))
                return;

            CharacterDatabase.DirectExecute("DELETE FROM seamless_ship_decor WHERE guid={} AND hull={} AND slot={}", owner, hull, slot);
        }
        else
        {
            ShipPiece piece{arg(4), arg(5), arg(6), arg(7), arg(8), arg(9)};
            if (!DeckCatalog.count(piece[0]) || piece[4] < -360 || piece[4] > 360 || piece[5] < 50 ||
                piece[5] > 200 || !SeamlessShips::OnDeck(hull, YardPosition(piece.data() + 1)))
            {
                chat.SendNotification("Choose a point on your ship's deck.");
                return;
            }

            CharacterDatabase.DirectExecute("REPLACE INTO seamless_ship_decor (guid,hull,slot,decor,x,y,z,yaw,scale) "
                "VALUES ({},{},{},{},{},{},{},{},{})", owner, hull, slot, piece[0], piece[1], piece[2], piece[3], piece[4], piece[5]);
            pieces[slot] = piece;
        }
    }
    else if (args[1] != "open")
        return;

    d->yardCooldown = 300;
    d->viewers.clear();
    PublishDeck(player, ship);
    uint64 id = ship->GetGUID().GetRawValue();
    UiSend(player, Acore::StringFormat("yard\t{}\t{}\t{}\t{}\t{}\t{}{}", hull, uint32(id >> 32), uint32(id),
        admin ? 1 : 0, MaxPieces, d->customFit ? 1 : 0, YardFields(d->fit)));
    if (!HasShipyard(hull))
    {
        UiSend(player, "yardend");
        return;
    }

    if (tier->cannons)
    {
        uint8 rank = Rank(d, tier->tier, Cannons);
        Cost cost = rank < tier->cannons ? UpgradeCost(*tier, rank + 1) : Cost{};
        UiSend(player, Acore::StringFormat("mounts\t{}\t{}\t{}\t{}\t{}\t{}", tier->name, rank,
            tier->cannons, cost.money, cost.timber, cost.doubloons));
        for (auto const& [slot, fit] : d->guns[hull])
            UiSend(player, "gunpos\t" + std::to_string(slot) + YardFields(fit));
    }

    for (auto const& [decor, art] : DeckCatalog)
        UiSend(player, Acore::StringFormat("art\t{}\t{}\t{}", decor, art.file, art.name));

    for (auto const& [slot, piece] : pieces)
        UiSend(player, "placed\t" + std::to_string(slot) + YardFields(piece));

    UiSend(player, "yardend");
}
