// Waterline footprints in ship-local yards (stern, bow, half beam). Exclude bowsprits, sails and rigging.
struct WaterHull
{
    float stern;
    float bow;
    float beam;
};

WaterHull Footprint(uint32 entry)
{
    if ((IsPirateEntry(entry) && entry != PirateGalleonEntry) || IsPatrol(entry))
        entry = SailPlan(entry).modelHull;

    switch (entry)
    {
        case 9610001: return { -3.8f, 4.4f, 2.1f };
        case 9610002: return { -5.9f, 7.2f, 2.3f };
        case 9610003: return { -2.6f, 3.5f, 1.2f };
        case 9610004: return { -18, 26, 6 };
        case 9610006: return { -2.8f, 2.5f, 0.65f };
        case 9610007: return { -30, 53, 13 };
        case 9610008: return { -28, 53, 13 };
        case 9610009: return { -12, 14, 4 };
        case 9610010: return { -13, 12, 4 };
        case 9610011: return { -24, 23, 8 };
        case 9610012: return { -25, 26, 8 };
        case 9610060: return { -3.5f, 5, 2 };
        case 9610061: return { -7, 7, 2.3f };
        case 9610062: return { -5.6f, 5, 1.5f };
        case 9610063: return { -4.4f, 3.6f, 2.2f };
        case 9610064: return { -6, 8, 3 };
        case 9610065: return { -11, 9, 3.6f };
        case 9610066: return { -15, 12, 4 };
        case 9610067: return { -11, 13, 6 };
        case 9610068: return { -14, 11, 5 };
        case 9610069: return { -25, 25, 8 };
        case 9610070: return { -23, 25, 8 };
        case 9610071: return { -28, 30, 10 };
        case PirateGalleonEntry: return { -22, 23, 8 };
        case 9610072: return { -30, 31, 10 };
        case 9610073: return { -7, 4, 1.6f };
        case 9610074: return { -6, 6, 2 };
        case 9610075: return { -5, 5, 2 };
        case 9610076: return { -29, 19, 7 };
        case 9610077: return { -42, 33, 12 };
        default: return { -4, 4, 2 };
    }
}

struct HullBox
{
    float x, y, c, s, length, beam;

    HullBox(Position const& pos, WaterHull shape)
    {
        c = std::cos(pos.GetOrientation());
        s = std::sin(pos.GetOrientation());
        float offset = (shape.bow + shape.stern) * 0.5f;
        x = pos.GetPositionX() + offset * c;
        y = pos.GetPositionY() + offset * s;
        length = (shape.bow - shape.stern) * 0.5f;
        beam = shape.beam;
    }

    // Separating axes of both hulls. Positive is clearance, negative is penetration.
    float Gap(HullBox const& b, float* nx = nullptr, float* ny = nullptr) const
    {
        float dx = b.x - x, dy = b.y - y;
        float dot = std::abs(c * b.c + s * b.s), cross = std::abs(c * b.s - s * b.c);
        float gaps[] = { std::abs(dx*c + dy*s) - length - b.length*dot - b.beam*cross,
            std::abs(dy*c - dx*s) - beam - b.beam*dot - b.length*cross,
            std::abs(dx*b.c + dy*b.s) - b.length - length*dot - beam*cross,
            std::abs(dy*b.c - dx*b.s) - b.beam - beam*dot - length*cross };
        int axis = int(std::max_element(gaps, gaps + 4) - gaps);
        if (nx && ny)
        {
            float u = axis < 2 ? c : b.c, v = axis < 2 ? s : b.s;
            *nx = axis % 2 ? -v : u;
            *ny = axis % 2 ? u : v;
            if (dx * *nx + dy * *ny > 0)
            {
                *nx = -*nx;
                *ny = -*ny;
            }
        }
        return gaps[axis];
    }
};

struct Contact
{
    Position clear;
    float nx = 0, ny = 0;
};

bool SafeCourse(Unit* ship, Position& destination, Contact* hit = nullptr)
{
    if (hit)
        hit->clear = *ship;

    if (!destination.IsPositionValid())
        return false;

    Hull const* hull = FindHull(ship->GetEntry());
    float draft = hull ? hull->draft : 8.0f;
    WaterHull shape = Footprint(ship->GetEntry());
    float distance = ship->GetExactDist2d(&destination);
    if (distance > 64.0f)
        return false;

    float yaw = std::remainder(destination.GetOrientation() - ship->GetOrientation(), float(2 * M_PI));
    float sweep = distance + std::abs(yaw) * std::max(-shape.stern, shape.bow);
    // Always the water's surface, also for a hull that was pushed under it or climbed another one.
    float level = ship->GetPositionZ();
    LiquidData afloat = ship->GetMap()->GetLiquidData(ship->GetPhaseMask(), ship->GetPositionX(),
        ship->GetPositionY(), level + 2.0f, 2.0f, MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN);
    if (afloat.Status != LIQUID_MAP_NO_WATER)
        level = afloat.Level;

    if (hit)
        hit->clear.m_positionZ = level;

    if (hit && ship->IsInWorld() && !sweep)
    {
        destination.m_positionZ = level;
        return true;
    }

    int steps = std::max(1, int(std::ceil(sweep / 1.5f)));
    std::list<Unit*> nearby;
    float radius = 115.0f + distance;
    // Spawn checks run before AddToMap, when IsWithinDistInMap would always report false.
    auto check = [ship, radius](Unit* other)
    {
        return other != ship && other->IsCreature() && other->IsAlive() && ship->InSamePhase(other) &&
            ship->GetExactDist2d(other) <= radius && (FindHull(other->GetEntry()) || IsPirateEntry(other->GetEntry()) || IsPatrol(other->GetEntry()));
    };
    Acore::UnitListSearcher<decltype(check)> searcher(ship, nearby, check);
    Cell::VisitObjects(ship, searcher, radius);
    HullBox start(*ship, shape);
    std::vector<HullBox> obstacles;
    for (Unit* other : nearby)
        obstacles.emplace_back(*other, Footprint(other->GetEntry()));

    for (int i = 1; i <= steps; ++i)
    {
        float t = float(i) / steps;
        Position pos(ship->GetPositionX() + t * (destination.GetPositionX() - ship->GetPositionX()),
            ship->GetPositionY() + t * (destination.GetPositionY() - ship->GetPositionY()), level,
            ship->GetOrientation() + t * yaw);
        HullBox box(pos, shape);
        for (HullBox const& other : obstacles)
        {
            float gap = box.Gap(other);
            if (gap < 0.5f && (!ship->IsInWorld() || !sweep || gap < start.Gap(other) - 0.001f))
            {
                if (hit)
                    box.Gap(other, &hit->nx, &hit->ny);
                return false;
            }
        }

        auto water = [&](float forward, float side)
        {
            float x = pos.GetPositionX() + forward * box.c - side * box.s;
            float y = pos.GetPositionY() + forward * box.s + side * box.c;
            if (!Acore::IsValidMapCoord(x, y))
                return false;

            LiquidData liquid = ship->GetMap()->GetLiquidData(ship->GetPhaseMask(), x, y, level + 2.0f, 2.0f,
                MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN);

            // The bow crosses a map border before the captain does, onto tiles only the next map has.
            if (liquid.Status == LIQUID_MAP_NO_WATER && SeamlessBorderTile(ship->GetMapId(), x, y) &&
                ship->GetMap()->GetGridHeight(x, y) <= INVALID_HEIGHT)
                return true;

            if (liquid.Status == LIQUID_MAP_NO_WATER || liquid.Level - liquid.DepthLevel < draft ||
                std::abs(liquid.Level - level) > 3.0f) // retail seas join ours up to 2 yards higher
            {
                float size = std::hypot(forward, side);
                float nx = size ? (pos.GetPositionX() - x) / size : -box.c;
                float ny = size ? (pos.GetPositionY() - y) / size : -box.s;
                if (hit)
                {
                    hit->nx = nx;
                    hit->ny = ny;
                }

                // A stranded extremity may retreat through its existing shoal, never advance onto another.
                if (!size || !ship->IsInWorld() || yaw != 0.0f)
                    return false;

                float dx = pos.GetPositionX() - ship->GetPositionX();
                float dy = pos.GetPositionY() - ship->GetPositionY();
                if (dx * nx + dy * ny <= 0.25f * t * distance)
                    return false;

                LiquidData old = ship->GetMap()->GetLiquidData(ship->GetPhaseMask(), x - dx, y - dy,
                    level + 2.0f, 2.0f, MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN);
                return old.Status == LIQUID_MAP_NO_WATER || old.Level - old.DepthLevel < draft;
            }

            if (!forward && !side)
                level = liquid.Level;

            return true;
        };

        if (!water(0, 0) || !water(shape.bow, 0) || !water(shape.stern, 0) ||
            !water(0, shape.beam) || !water(0, -shape.beam) ||
            !water(shape.bow * 0.65f, shape.beam * 0.7f) || !water(shape.bow * 0.65f, -shape.beam * 0.7f) ||
            !water(shape.stern * 0.65f, shape.beam * 0.7f) || !water(shape.stern * 0.65f, -shape.beam * 0.7f))
            return false;

        if (hit)
        {
            hit->clear = pos;
            hit->clear.m_positionZ = level;
        }
    }

    destination.m_positionZ = level;
    return true;
}

// A rejected helm packet returns a verified correction. Keep the clear portion of the sweep,
// slide along the contacted face and give the rudder room to turn on the following input.
bool HelmCourse(Unit* ship, Position& destination)
{
    Contact hit;
    if (SafeCourse(ship, destination, &hit))
        return true;

    Position requested = destination;
    destination = hit.clear;
    if (!hit.nx && !hit.ny)
        return false;

    float dx = requested.GetPositionX() - hit.clear.GetPositionX();
    float dy = requested.GetPositionY() - hit.clear.GetPositionY();
    float slide = std::clamp(dy * hit.nx - dx * hit.ny, -2.0f, 2.0f);
    for (float along : { slide, 0.0f })
    {
        Position bump(hit.clear.GetPositionX() + 1.25f * hit.nx - along * hit.ny,
            hit.clear.GetPositionY() + 1.25f * hit.ny + along * hit.nx,
            hit.clear.GetPositionZ(), hit.clear.GetOrientation());
        if (SafeCourse(ship, bump))
        {
            destination = bump;
            break;
        }
    }
    return false;
}
