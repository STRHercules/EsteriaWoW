/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#include "InstanceMapScript.h"
#include "InstanceScript.h"
#include "Map.h"
#include "MotionMaster.h"
#include "TaskScheduler.h"
#include "TemporarySummon.h"

class instance_the_stockade : public InstanceMapScript
{
public:
    instance_the_stockade() : InstanceMapScript("instance_the_stockade", MAP_STORMWIND_STOCKADE) { }

    InstanceScript* GetInstanceScript(InstanceMap* map) const override
    {
        return new instance_the_stockade_InstanceMapScript(map);
    }

    struct instance_the_stockade_InstanceMapScript : public InstanceScript
    {
        instance_the_stockade_InstanceMapScript(Map* map) : InstanceScript(map) { }

        void OnPlayerEnter(Player* player) override
        {
            InstanceScript::OnPlayerEnter(player);
            if (!instance->CityPrisonBlock() || _started)
                return;

            _started = true;
            Patrol({ 82.0f, -2.0f, -26.0f }, { 160.0f, 1.0f, -26.0f });
            Patrol({ 111.7f, -41.3f, -34.8f }, { 105.5f, -105.8f, -35.1f });
            Patrol({ 110.5f, 42.9f, -34.8f }, { 108.5f, 82.4f, -34.9f });
        }

        void Update(uint32 diff) override
        {
            InstanceScript::Update(diff);
            if (_started)
                _patrols.Update(diff);
        }

    private:
        void Patrol(Position start, Position end)
        {
            constexpr uint32 CityGuard = 68;
            TempSummon* guard = instance->SummonCreature(CityGuard, start);
            if (!guard)
                return;

            guard->SetReactState(REACT_PASSIVE);
            guard->SetFaction(35);
            guard->ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE);
            guard->SetImmuneToAll(true);
            guard->SetWalk(true);
            _patrols.Schedule(Seconds(1), [this, id = guard->GetGUID(), start, end](TaskContext context)
            {
                if (Creature* watch = instance->GetCreature(id))
                {
                    if (watch->IsStopped())
                    {
                        Position const& target = watch->GetDistance(start) < watch->GetDistance(end) ? end : start;
                        watch->GetMotionMaster()->MovePoint(1, target, FORCED_MOVEMENT_WALK, 0.0f, true, false);
                    }
                    context.Repeat(Seconds(3));
                }
            });
        }

        bool _started = false;
        TaskScheduler _patrols;
    };
};

void AddSC_instance_the_stockade()
{
    new instance_the_stockade();
}
