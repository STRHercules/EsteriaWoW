/*
 * The Pet Codex: the species an account has tamed or studied with Beast Lore and its like.
 *
 * pet_species (world database, tools/build_pets.py) says which species a creature is; the addon has the same list with
 * names and places. Species not recorded yet show as dots on the minimap, for the kinds the character can tame.
 *
 * Messages (see PetBank.cpp):
 *   ESTPET\tcodex         -> codex\t<bit per kind this character can tame>, seen\t<species,...> as often as needed
 *   ESTPET\tlook\t<entry> -> the client learns what this creature looks like
 *   ESTPET\ttrack\t<0|1>  switches the dots
 *   new\t<species>        one was just recorded
 */

#include "AchievementMgr.h"
#include "Creature.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "EsteriaPets.h"
#include "GameTime.h"
#include "Log.h"
#include "PetRules.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringConvert.h"
#include "WorldSession.h"

#include <unordered_map>
#include <unordered_set>

namespace
{
    constexpr char KEY[] = "EsteriaCodex"; // short enough for std::string to keep in place: looked up very often
    constexpr uint32 SPECIES_PER_FAMILY = 10000000;
    constexpr std::size_t CHUNK = 180;

    // Filled at startup and only read after that.
    std::unordered_map<uint32, uint32> speciesOf;   // creature entry -> species
    std::unordered_map<uint32, uint32> milestones;  // number of species -> achievement

    // On each player; bots have none. An account has one character online at a time.
    struct Codex : DataMap::Base
    {
        bool loaded = false;    // the addon says whether it wants dots before that
        std::unordered_set<uint32> seen;
        bool track = true;
    };

    uint32 SpeciesOf(uint32 entry)
    {
        auto species = speciesOf.find(entry);
        return species == speciesOf.end() ? 0 : species->second;
    }

    bool CanTame(Player const* player, uint32 species)
    {
        return player->HasSpell(PetRules::TAME[PetRules::KindOfFamily(species / SPECIES_PER_FAMILY)]);
    }

    // Sends the dots again for everything around.
    void RefreshDots(Player* player)
    {
        for (auto const& [guid, object] : *player->GetObjectVisibilityContainer().GetVisibleWorldObjectsMap())
            if (guid.IsCreature() && SpeciesOf(guid.GetEntry()))
                object->ForceValuesUpdateAtIndex(UNIT_DYNAMIC_FLAGS);
    }

    void SendCodex(Player* player, Codex const& codex)
    {
        uint32 kinds = 0;
        for (uint32 kind = 0; kind < PetRules::KINDS; ++kind)
            if (player->HasSpell(PetRules::TAME[kind]))
                kinds |= 1 << kind;
        EsteriaPets::Send(player, "codex\t" + std::to_string(kinds));
        std::string chunk;
        for (uint32 species : codex.seen)
        {
            chunk += (chunk.empty() ? "" : ",") + std::to_string(species);
            if (chunk.size() > CHUNK)
            {
                EsteriaPets::Send(player, "seen\t" + chunk);
                chunk.clear();
            }
        }
        EsteriaPets::Send(player, "seen\t" + chunk);
    }
}

void EsteriaPets::Record(Player* player, uint32 entry)
{
    uint32 const species = SpeciesOf(entry);
    Codex* codex = player->CustomData.Get<Codex>(KEY);
    if (!species || !codex || !codex->loaded || !codex->seen.insert(species).second)
        return;
    CharacterDatabase.Execute(
        "INSERT IGNORE INTO account_pet_codex (account, species, `character`, recorded_at) VALUES ({}, {}, {}, {})",
        player->GetSession()->GetAccountId(), species, player->GetGUID().GetCounter(),
        GameTime::GetGameTime().count());
    Send(player, "new\t" + std::to_string(species));
    RefreshDots(player);
    if (auto milestone = milestones.find(codex->seen.size()); milestone != milestones.end())
        if (AchievementEntry const* achievement = sAchievementStore.LookupEntry(milestone->second))
            player->CompletedAchievement(achievement);
}

bool EsteriaPets::HandleCodexRequest(Player* player, std::vector<std::string_view> const& args)
{
    if (args[0] != "codex" && args[0] != "look" && args[0] != "track")
        return false;
    Codex* codex = player->CustomData.Get<Codex>(KEY);
    if (!codex)
        return true;
    uint32 const number = args.size() > 1 ? Acore::StringTo<uint32>(args[1]).value_or(0) : 0;
    if (args[0] == "codex")
    {
        if (codex->loaded)
            SendCodex(player, *codex);
    }
    else if (args[0] == "track")
    {
        codex->track = number != 0;
        RefreshDots(player);
    }
    else if (SpeciesOf(number))
        DescribeCreature(player, number);
    return true;
}

class esteria_pet_codex_playerscript : public PlayerScript
{
public:
    esteria_pet_codex_playerscript() : PlayerScript("esteria_pet_codex_playerscript", { PLAYERHOOK_ON_LOGIN }) { }

    void OnPlayerLogin(Player* player) override
    {
        WorldSession* session = player->GetSession();
        if (session->IsBot())
            return;
        player->CustomData.Set(KEY, new Codex());
        session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
            "SELECT species FROM account_pet_codex WHERE account = {}", session->GetAccountId()))
            .WithCallback([session, guid = player->GetGUID()](QueryResult result)
            {
                Player* player = session->GetPlayer();
                if (!player || player->GetGUID() != guid)
                    return;
                Codex* codex = player->CustomData.Get<Codex>(KEY);
                if (!codex)
                    return;
                codex->loaded = true;
                if (result)
                    do
                        codex->seen.insert((*result)[0].Get<uint32>());
                    while (result->NextRow());
                if (player->IsInWorld())
                    RefreshDots(player);
            }));
    }
};

class esteria_pet_codex_unitscript : public UnitScript
{
public:
    esteria_pet_codex_unitscript() : UnitScript("esteria_pet_codex_unitscript", true,
        { UNITHOOK_ON_PATCH_VALUES_UPDATE }) { }

    // Runs for every unit sent to every player: the cheap tests come first.
    void OnPatchValuesUpdate(Unit const* unit, ByteBuffer& buffer, BuildValuesCachePosPointers& positions,
        Player* target) override
    {
        Creature const* creature = unit->ToCreature();
        if (positions.UnitDynamicFlagsPos < 0 || !creature || !creature->IsAlive() || creature->GetOwnerGUID() ||
            !(creature->GetCreatureTemplate()->type_flags & CREATURE_TYPE_FLAG_TAMEABLE))
            return;
        Codex const* codex = target->CustomData.Get<Codex>(KEY);
        if (!codex || !codex->loaded || !codex->track)
            return;
        uint32 const species = SpeciesOf(creature->GetEntry());
        if (!species || codex->seen.count(species) || !CanTame(target, species))
            return;
        std::size_t const position = positions.UnitDynamicFlagsPos;
        buffer.put(position, buffer.read<uint32>(position) | uint32(UNIT_DYNFLAG_TRACK_UNIT));
    }
};

class esteria_pet_codex_worldscript : public WorldScript
{
public:
    esteria_pet_codex_worldscript() : WorldScript("esteria_pet_codex_worldscript", { WORLDHOOK_ON_STARTUP }) { }

    void OnStartup() override
    {
        if (QueryResult result = WorldDatabase.Query("SELECT entry, species FROM pet_species"))
            do
                speciesOf[(*result)[0].Get<uint32>()] = (*result)[1].Get<uint32>();
            while (result->NextRow());
        if (QueryResult result = WorldDatabase.Query("SELECT species, achievement FROM pet_codex_milestone"))
            do
                milestones[(*result)[0].Get<uint16>()] = (*result)[1].Get<uint32>();
            while (result->NextRow());
        LOG_INFO("server.loading", ">> Pet Codex: {} creatures, {} milestones", speciesOf.size(), milestones.size());
    }
};

void AddSC_esteria_pet_codex()
{
    new esteria_pet_codex_playerscript();
    new esteria_pet_codex_unitscript();
    new esteria_pet_codex_worldscript();
}
