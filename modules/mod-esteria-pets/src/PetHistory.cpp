/*
 * What a tamed pet has done in its life. pet_history keeps it by the pet's number, so it goes wherever the pet goes:
 * the bank, a crate, another player. While the pet is out it is counted here and saved with its owner.
 *
 * Message (see PetBank.cpp), sent along with a pet's sheet:
 *   history\t<id>\t<first owner>\t<unix time tamed, 0 unknown>\t<owners>\t<count,...>   in the order of PetHistoryRules
 */

#include "AllCreatureScript.h"
#include "DatabaseEnv.h"
#include "EsteriaPets.h"
#include "GameTime.h"
#include "Map.h"
#include "ObjectAccessor.h"
#include "Pet.h"
#include "PetHistoryRules.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "WorldSession.h"

namespace
{
    using namespace PetHistoryRules;

    // Short enough for std::string to keep in place: looked up very often.
    constexpr char KEY[] = "EsteriaPetPast";
    constexpr char FOES[] = "EsteriaPetFoes";

    constexpr char const* COLUMN[COUNTERS] =
    {
        "kills", "assists", "player_kills", "dungeon_bosses", "raid_bosses", "deaths", "damage_dealt", "damage_taken",
        "times_healed", "healing_taken", "times_fed", "yards", "seconds"
    };

    // On a pet that is out.
    struct PetPast : DataMap::Base
    {
        History history;
        std::string about;      // the message up to the counts
        uint32 sinceSample = 0;
        Position sample;
    };

    // On a creature: the pets that have hurt it.
    struct Foes : DataMap::Base
    {
        GuidSet pets;
    };

    PetPast* Past(Unit* unit)
    {
        return unit && unit->IsPet() ? unit->CustomData.Get<PetPast>(KEY) : nullptr;
    }

    std::string About(Field* fields)
    {
        return Acore::StringFormat("{}\t{}\t{}\t", fields[0].Get<std::string>(), fields[1].Get<uint32>(),
            fields[2].Get<uint32>());
    }

    std::array<uint64, COUNTERS> Counts(Field* fields)
    {
        std::array<uint64, COUNTERS> counts{};
        for (uint32 i = 0; i < COUNTERS; ++i)
            counts[i] = fields[3 + i].Get<uint64>();
        return counts;
    }

    std::string Joined(std::array<uint64, COUNTERS> const& counts)
    {
        std::string text;
        for (uint64 count : counts)
            text += (text.empty() ? "" : ",") + std::to_string(count);
        return text;
    }

    // Calls use(player, fields) with the pet's row, which is there from now on.
    template <typename Use>
    void Load(Player* player, uint32 number, Use use)
    {
        WorldSession* session = player->GetSession();
        CharacterDatabase.Execute(EsteriaPets::EnsureHistorySql(player, number));
        session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
            "SELECT {} FROM pet_history h WHERE h.pet_id = {}", EsteriaPets::HISTORY_COLUMNS, number))
            .WithCallback([session, use](QueryResult result)
            {
                if (Player* player = session->GetPlayer(); player && result)
                    use(player, result->Fetch());
            }));
    }

    std::string InsertSql(char const* verb, Player* player, uint32 number, int64 tamed)
    {
        std::string owner = player->GetName();
        CharacterDatabase.EscapeString(owner);
        return Acore::StringFormat("{} INTO pet_history (pet_id, first_owner, tamed_at, keeper) "
            "VALUES ({}, '{}', {}, {})", verb, number, owner, tamed, player->GetSession()->GetAccountId());
    }
}

char const* const EsteriaPets::HISTORY_COLUMNS = "h.first_owner, h.tamed_at, h.owners, h.kills, h.assists, "
    "h.player_kills, h.dungeon_bosses, h.raid_bosses, h.deaths, h.damage_dealt, h.damage_taken, h.times_healed, "
    "h.healing_taken, h.times_fed, h.yards, h.seconds";

std::string EsteriaPets::HistoryText(Field* fields)
{
    return About(fields) + Joined(Counts(fields));
}

std::string EsteriaPets::EnsureHistorySql(Player* player, uint32 petNumber)
{
    return InsertSql("INSERT IGNORE", player, petNumber, 0);
}

void EsteriaPets::StartHistory(Player* player, uint32 petNumber)
{
    CharacterDatabase.Execute(InsertSql("REPLACE", player, petNumber, GameTime::GetGameTime().count()));
}

void EsteriaPets::TrackHistory(Player* player)
{
    for (Pet* pet : player->GetPets())
    {
        uint32 const number = pet->GetCharmInfo()->GetPetNumber();
        if (pet->getPetType() != HUNTER_PET || !number || Past(pet))
            continue;
        Load(player, number, [number](Player* player, Field* fields)
        {
            Pet* pet = Out(player, number);
            if (!pet || Past(pet))
                return;
            PetPast* past = pet->CustomData.GetDefault<PetPast>(KEY);
            past->history.counts = Counts(fields);
            past->about = About(fields);
            past->sample = pet->GetPosition();
        });
    }
}

void EsteriaPets::SaveHistory(Pet* pet, CharacterDatabaseTransaction trans)
{
    PetPast* past = Past(pet);
    if (!past)
        return;
    std::string sets;
    for (uint32 i = 0; i < COUNTERS; ++i)
        sets += Acore::StringFormat("{}{} = {}", i ? ", " : "", COLUMN[i], past->history.counts[i]);
    std::string const sql = Acore::StringFormat("UPDATE pet_history SET {} WHERE pet_id = {}", sets,
        pet->GetCharmInfo()->GetPetNumber());
    if (trans)
        trans->Append(sql);
    else
        CharacterDatabase.Execute(sql);
}

void EsteriaPets::SendHistory(Player* player, uint32 petNumber)
{
    std::string const head = "history\t" + std::to_string(petNumber) + "\t";
    if (PetPast* past = Past(Out(player, petNumber)))
        return Send(player, head + past->about + Joined(past->history.counts));
    Load(player, petNumber, [head](Player* player, Field* fields) { Send(player, head + HistoryText(fields)); });
}

class esteria_pet_history_unitscript : public UnitScript
{
public:
    esteria_pet_history_unitscript() : UnitScript("esteria_pet_history_unitscript", true,
        { UNITHOOK_ON_DAMAGE, UNITHOOK_ON_HEAL, UNITHOOK_ON_UNIT_DEATH }) { }

    // Not what is left over when the victim dies.
    void OnDamage(Unit* attacker, Unit* victim, uint32& damage) override
    {
        if (attacker == victim)
            return;
        uint32 const dealt = std::min(damage, victim->GetHealth());
        if (PetPast* past = Past(attacker))
        {
            past->history.counts[DAMAGE_DEALT] += dealt;
            if (dealt && victim->IsCreature())
                victim->CustomData.GetDefault<Foes>(FOES)->pets.insert(attacker->GetGUID());
        }
        if (PetPast* past = Past(victim))
            past->history.counts[DAMAGE_TAKEN] += dealt;
    }

    void OnHeal(Unit* /*healer*/, Unit* receiver, uint32& gain) override
    {
        if (PetPast* past = Past(receiver))
            CountHeal(past->history, gain);
    }

    void OnUnitDeath(Unit* unit, Unit* killer) override
    {
        if (PetPast* past = Past(unit))
            ++past->history.counts[DEATHS];

        Victim victim;
        GuidSet pets;
        if (Creature* creature = unit->ToCreature())
        {
            if (Foes* foes = creature->CustomData.Get<Foes>(FOES))
                pets.swap(foes->pets);
            if (creature->IsCritter() || creature->IsTotem() || creature->GetOwnerGUID().IsPlayer())
                return;
            Map const* map = creature->GetMap();
            victim.boss = creature->isWorldBoss() || creature->IsDungeonBoss();
            victim.raid = map->IsRaid() || !map->IsDungeon();
        }
        else
            victim.player = true;

        if (Past(killer))
            pets.insert(killer->GetGUID());
        for (ObjectGuid const& guid : pets)
            if (PetPast* past = Past(ObjectAccessor::GetPet(*unit, guid)))
                CountKill(past->history, victim, killer && killer->GetGUID() == guid);
    }
};

class esteria_pet_history_creaturescript : public AllCreatureScript
{
public:
    esteria_pet_history_creaturescript() : AllCreatureScript("esteria_pet_history_creaturescript") { }

    void OnAllCreatureUpdate(Creature* creature, uint32 diff) override
    {
        PetPast* past = Past(creature);
        if (!past || (past->sinceSample += diff) < 1000)
            return;
        if (creature->IsAlive())
            CountTime(past->history, past->sinceSample, creature->GetExactDist(&past->sample));
        past->sample = creature->GetPosition();
        past->sinceSample = 0;
    }

    // A fight the creature got away from is over; the next one starts without the pets of this one.
    void OnCreatureSelectLevel(CreatureTemplate const* /*cinfo*/, Creature* creature) override
    {
        if (!creature->IsPet())
            creature->CustomData.Erase(FOES);
    }

    void OnCreatureRemoveWorld(Creature* creature) override
    {
        if (Past(creature))
            EsteriaPets::SaveHistory(creature->ToPet());
    }
};

class esteria_pet_history_playerscript : public PlayerScript
{
public:
    esteria_pet_history_playerscript() : PlayerScript("esteria_pet_history_playerscript", { PLAYERHOOK_ON_SAVE }) { }

    void OnPlayerSave(Player* player) override
    {
        for (Pet* pet : player->GetPets())
            EsteriaPets::SaveHistory(pet);
    }
};

// 6991: Feed Pet, one meal for every pet that is out.
class spell_esteria_feed_pet : public SpellScript
{
    PrepareSpellScript(spell_esteria_feed_pet);

    void Fed()
    {
        if (Player* player = GetCaster()->ToPlayer())
            for (Pet* pet : player->GetPets())
                if (PetPast* past = pet->IsAlive() ? Past(pet) : nullptr)
                    ++past->history.counts[TIMES_FED];
    }

    void Register() override
    {
        AfterCast += SpellCastFn(spell_esteria_feed_pet::Fed);
    }
};

class esteria_pet_history_worldscript : public WorldScript
{
public:
    esteria_pet_history_worldscript() : WorldScript("esteria_pet_history_worldscript", { WORLDHOOK_ON_STARTUP }) { }

    // As for account_pet: a released pet's past must not wait for the next pet with its id.
    void OnStartup() override
    {
        CharacterDatabase.DirectExecute(
            "DELETE h FROM pet_history h LEFT JOIN character_pet p ON p.id = h.pet_id WHERE p.id IS NULL");
    }
};

void AddSC_esteria_pet_history()
{
    RegisterSpellScript(spell_esteria_feed_pet);
    new esteria_pet_history_unitscript();
    new esteria_pet_history_creaturescript();
    new esteria_pet_history_playerscript();
    new esteria_pet_history_worldscript();
}
