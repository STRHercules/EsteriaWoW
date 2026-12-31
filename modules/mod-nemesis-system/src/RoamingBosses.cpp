// Roaming beasts and bosses: six named hostile creatures that appear at the spawn points of ordinary wildlife, roam
// between those points and pay everyone who fought them. The roster is in the world table `roaming_boss`.

#include "Chat.h"
#include "Config.h"
#include "CreatureScript.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Formulas.h"
#include "Group.h"
#include "Map.h"
#include "MapMgr.h"
#include "MotionMaster.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "PathGenerator.h"
#include "Player.h"
#include "Random.h"
#include "ScriptedCreature.h"
#include "TemporarySummon.h"
#include "WorldScript.h"
#include "WorldSession.h"
#include "WorldSessionMgr.h"

#include <algorithm>
#include <array>
#include <set>
#include <unordered_map>
#include <vector>

namespace
{
    enum RoamingBossSpells : uint32
    {
        SPELL_ENRAGE    = 8599,
        SPELL_CLEAVE    = 15496, // weapon damage, so it scales with the boss
        SPELL_WAR_STOMP = 16727
    };

    enum RoamingBossItems : uint32
    {
        ITEM_DREAMSHARD  = 900200,
        ITEM_DREAM_CRATE = 3450102
    };

    // Wings, Emote, Dance, Incarnation
    std::array<uint32, 4> constexpr DREAM_TOKENS = { 3450201, 3450202, 3450203, 3450204 };

    uint32 constexpr POINT_ROAM = 1;
    uint32 constexpr CHECK_INTERVAL = 10 * IN_MILLISECONDS;
    uint32 constexpr MARKER_INTERVAL = 3 * IN_MILLISECONDS; // the EsteriaRoaming addon drops a skull after 10 s of silence
    uint32 constexpr LIFETIME = 3 * HOUR * IN_MILLISECONDS;

    struct RoamingBoss
    {
        uint32 entry;
        bool isGroup;
        std::vector<WorldLocation> points;
    };

    struct Slot
    {
        bool isGroup;
        uint32 delay = 0; // ms until the next spawn, while no boss is alive
        uint32 entry = 0;
        uint32 mapId = 0;
        ObjectGuid guid = {};
    };

    std::vector<RoamingBoss> Bosses; // filled at startup, read-only afterwards
    std::array<Slot, 6> Slots = {{ { false }, { false }, { false }, { false }, { true }, { true } }};

    void AnnounceWorld(std::string const& message)
    {
        sWorldSessionMgr->SendServerMessage(SERVER_MSG_STRING, message);
    }

    std::string ZoneName(WorldObject const* object)
    {
        AreaTableEntry const* zone = sAreaTableStore.LookupEntry(object->GetZoneId());
        return zone ? zone->area_name[0] : "the wilds";
    }

    Creature* FindBoss(Slot const& slot)
    {
        Map* map = slot.guid ? sMapMgr->FindBaseMap(slot.mapId) : nullptr;
        Creature* boss = map ? map->GetCreature(slot.guid) : nullptr;
        return boss && boss->IsAlive() ? boss : nullptr;
    }

    // Tells the EsteriaRoaming addon of everyone in the boss's zone where it is, for the map and minimap skulls.
    void SendMarkers()
    {
        for (Slot const& slot : Slots)
        {
            Creature* boss = FindBoss(slot);
            if (!boss)
                continue;

            std::string const message = Acore::StringFormat("ERB\t{}\t{}\t{:.0f}\t{:.0f}\t{:.0f}\t{}\t{}", boss->GetEntry(),
                boss->GetMapId(), boss->GetPositionX(), boss->GetPositionY(), boss->GetPositionZ(), boss->GetLevel(), boss->GetName());
            boss->GetMap()->DoForAllPlayers([&](Player* player)
            {
                if (player->GetSession()->IsBot() || player->GetZoneId() != boss->GetZoneId() || !player->InSamePhase(boss))
                    return;

                WorldPacket data;
                ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, message);
                player->SendDirectMessage(&data);
            });
        }
    }

    void GiveItem(Player* player, uint32 item, uint32 count)
    {
        if (!player->AddItem(item, count))
            player->SendItemRetrievalMail(item, count);
    }
}

struct npc_roaming_boss : public ScriptedAI
{
    npc_roaming_boss(Creature* creature) : ScriptedAI(creature) { }

    void Reset() override
    {
        scheduler.CancelAll();
        _fighters.clear();
        _enraged = false;
        _roamTimer = 5 * IN_MILLISECONDS;
    }

    void JustEngagedWith(Unit* /*who*/) override
    {
        me->SetHomePosition(me->GetPosition()); // it is far from its spawn point by now; evade to here

        scheduler.Schedule(8s, [this](TaskContext context)
        {
            DoCastVictim(SPELL_CLEAVE);
            context.Repeat(8s, 12s);
        });

        if (me->GetCreatureTemplate()->rank == CREATURE_ELITE_RAREELITE)
            scheduler.Schedule(15s, [this](TaskContext context)
            {
                DoCastSelf(SPELL_WAR_STOMP);
                context.Repeat(20s, 25s);
            });
    }

    void DamageTaken(Unit* attacker, uint32& damage, DamageEffectType /*type*/, SpellSchoolMask /*school*/) override
    {
        if (attacker)
            if (Player* player = attacker->GetCharmerOrOwnerPlayerOrPlayerItself())
                _fighters.insert(player->GetGUID());

        if (!_enraged && me->HealthBelowPctDamaged(30, damage))
        {
            _enraged = true;
            DoCastSelf(SPELL_ENRAGE, true);
        }
    }

    void JustDied(Unit* killer) override
    {
        // Everyone who hit it, plus their group members nearby, so healers are paid too.
        std::set<Player*> winners;
        for (ObjectGuid const& guid : _fighters)
        {
            Player* fighter = ObjectAccessor::GetPlayer(*me, guid);
            if (!fighter)
                continue;

            winners.insert(fighter);
            if (Group* group = fighter->GetGroup())
                for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
                    if (Player* member = itr->GetSource())
                        if (member->IsAtGroupRewardDistance(me))
                            winners.insert(member);
        }

        for (Player* player : winners)
        {
            // No Dream rewards for farming beasts that give no experience.
            if (!player->IsAtGroupRewardDistance(me) || me->GetLevel() <= Acore::XP::GetGrayLevel(player->GetLevel()))
                continue;

            GiveItem(player, ITEM_DREAMSHARD, urand(5, 10));
            if (roll_chance_i(5))
                GiveItem(player, ITEM_DREAM_CRATE, 1);
            if (roll_chance_i(1))
                GiveItem(player, DREAM_TOKENS[urand(0, DREAM_TOKENS.size() - 1)], 1);
        }

        Player* slayer = killer ? killer->GetCharmerOrOwnerPlayerOrPlayerItself() : nullptr;
        AnnounceWorld(slayer
            ? Acore::StringFormat("[Roaming]: {} has been slain by {} in {}.", me->GetName(), slayer->GetName(), ZoneName(me))
            : Acore::StringFormat("[Roaming]: {} has been slain in {}.", me->GetName(), ZoneName(me)));
    }

    void MovementInform(uint32 type, uint32 id) override
    {
        if (type != POINT_MOTION_TYPE || id != POINT_ROAM)
            return;

        me->SetHomePosition(me->GetPosition());
        me->GetMotionMaster()->MoveRandom(15.0f);
        _roamTimer = urand(30, 90) * IN_MILLISECONDS;
    }

    void UpdateAI(uint32 diff) override
    {
        _age += diff;

        if (UpdateVictim())
        {
            scheduler.Update(diff);
            DoMeleeAttackIfReady();
            return;
        }

        if (me->IsInEvadeMode())
            return;

        if (_age >= LIFETIME)
        {
            me->DespawnOrUnsummon();
            return;
        }

        if (_roamTimer > diff)
        {
            _roamTimer -= diff;
            return;
        }

        _roamTimer = 2 * MINUTE * IN_MILLISECONDS; // long enough to walk there; arriving sets a shorter one
        Roam();
    }

private:
    // Walks to another spawn point 30 to 150 yards away, if there is a proper path to it.
    void Roam()
    {
        std::vector<Position> nearby;
        for (RoamingBoss const& boss : Bosses)
            if (boss.entry == me->GetEntry())
                for (WorldLocation const& point : boss.points)
                    if (point.GetMapId() == me->GetMapId())
                        if (float const distance = me->GetDistance(point); distance > 30.0f && distance < 150.0f)
                            nearby.push_back(point);

        if (!nearby.empty())
        {
            Position const& target = nearby[urand(0, nearby.size() - 1)];
            PathGenerator path(me);
            if (path.CalculatePath(target.GetPositionX(), target.GetPositionY(), target.GetPositionZ()) && path.GetPathType() == PATHFIND_NORMAL)
            {
                me->GetMotionMaster()->MovePoint(POINT_ROAM, target, FORCED_MOVEMENT_WALK);
                return;
            }
        }

        me->GetMotionMaster()->MoveRandom(30.0f);
    }

    GuidSet _fighters;
    uint32 _age = 0;
    uint32 _roamTimer = 0;
    bool _enraged = false;
};

class RoamingBossWorldScript : public WorldScript
{
public:
    RoamingBossWorldScript() : WorldScript("RoamingBossWorldScript", { WORLDHOOK_ON_STARTUP, WORLDHOOK_ON_UPDATE }) { }

    void OnStartup() override
    {
        QueryResult result = WorldDatabase.Query("SELECT `entry`, `source`, `is_group` FROM `roaming_boss`");
        if (!result)
            return;

        std::unordered_map<uint32, std::vector<WorldLocation>> points;
        for (auto const& [spawnId, data] : sObjectMgr->GetAllCreatureData())
            if (data.phaseMask & PHASEMASK_NORMAL)
                points[data.id].emplace_back(data.mapid, data.posX, data.posY, data.posZ, data.orientation);

        std::size_t total = 0;
        do
        {
            Field* fields = result->Fetch();
            uint32 const entry = fields[0].Get<uint32>();
            std::vector<WorldLocation> const& spots = points[fields[1].Get<uint32>()];
            if (spots.empty() || !sObjectMgr->GetCreatureTemplate(entry))
            {
                LOG_ERROR("module", "Roaming boss {} has no creature template or its source {} has no spawns.", entry, fields[1].Get<uint32>());
                continue;
            }

            total += spots.size();
            Bosses.push_back({ entry, fields[2].Get<bool>(), spots });
        }
        while (result->NextRow());

        // Spread the first spawns out instead of announcing six at once.
        for (std::size_t i = 0; i < Slots.size(); ++i)
            Slots[i].delay = (2 + i * 5) * MINUTE * IN_MILLISECONDS;

        LOG_INFO("module", ">> Loaded {} roaming bosses with {} possible locations.", Bosses.size(), total);
    }

    void OnUpdate(uint32 diff) override
    {
        _markerTimer += diff;
        if (_markerTimer >= MARKER_INTERVAL)
        {
            _markerTimer = 0;
            SendMarkers();
        }

        _timer += diff;
        if (_timer < CHECK_INTERVAL)
            return;

        uint32 const elapsed = _timer;
        _timer = 0;

        if (!sConfigMgr->GetOption<bool>("RoamingBosses.Enable", true))
            return;

        for (Slot& slot : Slots)
        {
            if (slot.guid)
            {
                if (FindBoss(slot))
                    continue;

                slot.guid.Clear();
                slot.entry = 0;
                slot.delay = urand(30, 60) * MINUTE * IN_MILLISECONDS;
            }
            else if (slot.delay > elapsed)
                slot.delay -= elapsed;
            else
                Spawn(slot); // on failure the next check tries another boss and place
        }
    }

private:
    void Spawn(Slot& slot)
    {
        std::vector<RoamingBoss const*> choices;
        for (RoamingBoss const& boss : Bosses)
            if (boss.isGroup == slot.isGroup && std::none_of(Slots.begin(), Slots.end(), [&](Slot const& other) { return other.entry == boss.entry; }))
                choices.push_back(&boss);

        if (choices.empty())
            return;

        RoamingBoss const& boss = *choices[urand(0, choices.size() - 1)];
        WorldLocation const& point = boss.points[urand(0, boss.points.size() - 1)];
        Creature* creature = sMapMgr->CreateBaseMap(point.GetMapId())->SummonCreature(boss.entry, point);
        if (!creature)
            return;

        if (!creature->IsOutdoors())
        {
            creature->DespawnOrUnsummon();
            return;
        }

        creature->setActive(true); // keeps roaming with no player near
        slot.entry = boss.entry;
        slot.mapId = point.GetMapId();
        slot.guid = creature->GetGUID();
        LOG_INFO("module", "Roaming boss {} ({}) spawned: .go xyz {} {} {} {}", creature->GetName(), boss.entry,
            point.GetPositionX(), point.GetPositionY(), point.GetPositionZ(), point.GetMapId());

        AnnounceWorld(Acore::StringFormat("[Roaming]: {} (level {}) has been sighted in {}!",
            creature->GetName(), creature->GetLevel(), ZoneName(creature)));
    }

    uint32 _timer = 0;
    uint32 _markerTimer = 0;
};

void AddSC_roaming_bosses()
{
    RegisterCreatureAI(npc_roaming_boss);
    new RoamingBossWorldScript();
}
