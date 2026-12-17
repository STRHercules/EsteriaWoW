#ifndef AC_VEHICLE_RULES_H
#define AC_VEHICLE_RULES_H

#include "DataMap.h"
#include "Position.h"
#include <optional>

class Unit;
class SpellInfo;

// Optional per-instance rules for scripted vehicles, their accessories and standalone NPC vessels.
struct VehicleRules final : DataMap::Base
{
    bool (*canMove)(Unit*, Position&) = nullptr;
    std::optional<Position> seat;
    bool restrictedDamage = false;
    SpellInfo const* allowedHit = nullptr;
};

#endif
