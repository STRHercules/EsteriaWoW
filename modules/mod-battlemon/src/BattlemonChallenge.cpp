#include "BattlemonMgr.h"
#include "BattlemonSql.h"

#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Player.h"
#include "StringFormat.h"

#include <algorithm>

// Challenge modes (the Options page's Challenge row, UI/ChallengeFrame.lua). Chosen before the run really starts: only
// while the character owns nothing but its starter, still at the level it came at.
//  - Nuzlocke: only the first wild Pokemon met in each zone may be caught (a shiny always may; a species already
//    caught does not use the zone up); a Pokemon that faints in a wild or trainer battle is gone for good (it leaves
//    the collection for characters.battlemon_challenge_grave); blacking out ends the run.
//  - Hardcore Nuzlocke: the same, and no items from the bag in battle (Poke Balls are fine).
//  - Monotype: only Pokemon of the chosen type may be caught or put in the party (the starter always may).

namespace
{

char const* ModeName(uint8 mode)
{
    switch (mode)
    {
        case BattlemonMgr::CHALLENGE_NUZLOCKE: return "Nuzlocke";
        case BattlemonMgr::CHALLENGE_HARDCORE: return "Hardcore Nuzlocke";
        case BattlemonMgr::CHALLENGE_MONOTYPE: return "Monotype";
        default: return "Off";
    }
}
}

BattlemonMgr::Challenge BattlemonMgr::GetChallenge(uint32 guid)
{
    {
        std::lock_guard<std::mutex> g(_challengeLock);
        if (auto it = _challenges.find(guid); it != _challenges.end())
            return it->second;
    }
    Challenge c;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT mode, mono_type, failed, starter_id FROM battlemon_challenge WHERE guid = {}", guid))
    {
        Field* f = result->Fetch();
        c.mode = f[0].Get<uint8>();
        c.type = f[1].Get<std::string>();
        c.failed = f[2].Get<uint8>() != 0;
        c.starter = f[3].Get<uint32>();
    }
    std::lock_guard<std::mutex> g(_challengeLock);
    _challenges[guid] = c;
    return c;
}

bool BattlemonMgr::ChallengeEligible(uint32 guid, std::string& why)
{
    uint32 count = 0, level = 0;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT COUNT(*), COALESCE(MAX(level), 0) FROM battlemon_owned WHERE guid = {0} OR ot_guid = {0}", guid))
    {
        count = result->Fetch()[0].Get<uint32>();
        level = result->Fetch()[1].Get<uint32>();
    }
    if (count > 1 || level > std::max<uint32>(_starterLevel, 1))
    {
        why = "A challenge has to begin before you catch a second Pokémon or your starter levels up. This character "
              "is past that point.";
        return false;
    }
    return true;
}

void BattlemonMgr::SetChallenge(Player* player, uint8 mode, std::string const& type)
{
    uint32 const guid = player->GetGUID().GetCounter();
    Challenge const now = GetChallenge(guid);
    if (mode == CHALLENGE_OFF)
    {
        if (now.mode != CHALLENGE_OFF)
        {
            CharacterDatabase.DirectExecute("DELETE FROM battlemon_challenge WHERE guid = {}", guid);
            CharacterDatabase.DirectExecute("DELETE FROM battlemon_challenge_zone WHERE guid = {}", guid);
            SendAddon(player, "BM\tMSG\tYou gave up your challenge. Your fallen Pokémon stay in the graveyard.");
        }
    }
    else
    {
        std::string why;
        if (mode > CHALLENGE_MONOTYPE || now.mode != CHALLENGE_OFF)
            why = "Give up your current challenge first.";
        else if (mode == CHALLENGE_MONOTYPE && (type.empty() || type.size() > 16
                 || std::any_of(type.begin(), type.end(), [](char c) { return c < 'A' || c > 'Z'; })))
            why = "Choose a type for Monotype.";
        if (!why.empty() || !ChallengeEligible(guid, why))
        {
            SendAddon(player, "BM\tMSG\t" + why);
            SendChallenge(player);
            return;
        }
        uint32 const starter = PartyOwnedId(guid, 1);
        CharacterDatabase.DirectExecute(
            "REPLACE INTO battlemon_challenge (guid, mode, mono_type, failed, starter_id, started_at) "
            "VALUES ({}, {}, {}, 0, {}, {})", guid, uint32(mode), SqlQuote(mode == CHALLENGE_MONOTYPE ? type : ""),
            starter, NowSeconds());
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_challenge_zone WHERE guid = {}", guid);
        SendAddon(player, Acore::StringFormat("BM\tMSG\t|cffe8c46bThe {} challenge begins!|r Good luck, trainer.",
                                              ModeName(mode)));
    }
    {
        std::lock_guard<std::mutex> g(_challengeLock);
        _challenges.erase(guid);
    }
    SendChallenge(player);
}

// A new wild Pokemon met: in a Nuzlocke the first one in each zone is the zone's encounter (foe.challengeFirst).
void BattlemonMgr::ChallengeEncounter(Player* player, BattlemonBattler& foe)
{
    uint32 const guid = player->GetGUID().GetCounter();
    Challenge const c = GetChallenge(guid);
    foe.challengeFirst = true;
    if ((c.mode != CHALLENGE_NUZLOCKE && c.mode != CHALLENGE_HARDCORE) || c.failed)
        return;
    uint32 const zone = player->GetZoneId();
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT species_id, at FROM battlemon_challenge_zone WHERE guid = {} AND zone_id = {}", guid, zone))
    {
        // The same species within a few minutes is the same encounter (a missed overworld throw, then its battle).
        foe.challengeFirst = foe.shiny || (result->Fetch()[0].Get<uint32>() == foe.speciesId
                                           && NowSeconds() < result->Fetch()[1].Get<uint32>() + 300);
        return;
    }
    // Dupes clause: a species already caught leaves the zone open, and cannot be caught again.
    if (CharacterDatabase.Query("SELECT 1 FROM battlemon_owned WHERE (guid = {0} OR ot_guid = {0}) AND species_id = {1} "
                                "LIMIT 1", guid, foe.speciesId))
    {
        foe.challengeFirst = foe.shiny;
        return;
    }
    CharacterDatabase.DirectExecute("INSERT IGNORE INTO battlemon_challenge_zone (guid, zone_id, species_id, at) VALUES "
                                    "({}, {}, {}, {})", guid, zone, foe.speciesId, NowSeconds());
    std::string zoneName = "this area";
    if (AreaTableEntry const* area = sAreaTableStore.LookupEntry(zone))
        zoneName = area->area_name[0];
    SendAddon(player, "BM\tMSG\tNuzlocke: this is your encounter for " + zoneName + ".");
}

bool BattlemonMgr::ChallengeAllowsCatch(uint32 guid, BattlemonBattler const& foe, std::string& why)
{
    Challenge const c = GetChallenge(guid);
    if (c.failed || c.mode == CHALLENGE_OFF)
        return true;
    if (c.mode == CHALLENGE_MONOTYPE)
    {
        if (foe.species && (foe.species->type1 == c.type || foe.species->type2 == c.type))
            return true;
        why = "Monotype: you only catch " + c.type + "-type Pokémon.";
        return false;
    }
    if (foe.challengeFirst)
        return true;
    why = "Nuzlocke: this isn't your first encounter here, so you can't catch it.";
    return false;
}

bool BattlemonMgr::ChallengeAllowsParty(uint32 guid, BattlemonOwned const& row, std::string& why)
{
    Challenge const c = GetChallenge(guid);
    if (c.failed || c.mode != CHALLENGE_MONOTYPE || row.id == c.starter)
        return true;
    BattlemonSpecies const* sp = FormSpecies(row.formId, GetSpecies(row.speciesId));
    if (sp && (sp->type1 == c.type || sp->type2 == c.type))
        return true;
    why = "Monotype: only " + c.type + "-type Pokémon may join your party.";
    return false;
}

bool BattlemonMgr::ChallengeNoItems(uint32 guid)
{
    Challenge const c = GetChallenge(guid);
    return c.mode == CHALLENGE_HARDCORE && !c.failed;
}

// A Pokemon that fainted in a Nuzlocke is laid to rest: out of the party and the collection.
void BattlemonMgr::ChallengeFainted(uint32 ownedId)
{
    BattlemonOwned const row = LoadOwnedById(ownedId);
    if (!row.id || !row.guid)
        return;
    Challenge const c = GetChallenge(row.guid);
    if ((c.mode != CHALLENGE_NUZLOCKE && c.mode != CHALLENGE_HARDCORE) || c.failed)
        return;
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_party WHERE guid = {} AND owned_id = {}", row.guid, ownedId);
    CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET guid = 0 WHERE id = {} AND guid = {}", ownedId, row.guid);
    CharacterDatabase.DirectExecute("INSERT IGNORE INTO battlemon_challenge_grave (guid, owned_id, at) VALUES ({}, {}, {})",
                                    row.guid, ownedId, NowSeconds());
}

void BattlemonMgr::ChallengeBlackout(Player* player)
{
    uint32 const guid = player->GetGUID().GetCounter();
    Challenge const c = GetChallenge(guid);
    if ((c.mode != CHALLENGE_NUZLOCKE && c.mode != CHALLENGE_HARDCORE) || c.failed)
        return;
    CharacterDatabase.DirectExecute("UPDATE battlemon_challenge SET failed = 1 WHERE guid = {}", guid);
    {
        std::lock_guard<std::mutex> g(_challengeLock);
        _challenges.erase(guid);
    }
    SendAddon(player, Acore::StringFormat("BM\tMSG\t|cffff6060Your {} run is over.|r Every Pokémon fell. The challenge "
                                          "rules no longer apply.", ModeName(c.mode)));
}

// BM CHALLENGE <mode> <type> <failed> <eligible> <zones used>, BM CHALLENGEGRAVE <form> <level> <name> per fallen
// Pokemon (newest first, 30 at most), BM CHALLENGEEND.
void BattlemonMgr::SendChallenge(Player* player)
{
    uint32 const guid = player->GetGUID().GetCounter();
    Challenge const c = GetChallenge(guid);
    std::string why;
    bool const eligible = ChallengeEligible(guid, why);
    uint32 zones = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT COUNT(*) FROM battlemon_challenge_zone WHERE guid = {}", guid))
        zones = result->Fetch()[0].Get<uint32>();
    SendAddon(player, Acore::StringFormat("BM\tCHALLENGE\t{}\t{}\t{}\t{}\t{}", uint32(c.mode), c.type.empty() ? "-" : c.type,
                                          c.failed ? 1 : 0, eligible ? 1 : 0, zones));
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT g.owned_id FROM battlemon_challenge_grave g WHERE g.guid = {} ORDER BY g.at DESC LIMIT 30", guid))
        do
        {
            BattlemonOwned const row = LoadOwnedById(result->Fetch()[0].Get<uint32>());
            BattlemonForm const* form = row.id ? GetBattlemonForm(row.formId) : nullptr;
            if (!form)
                continue;
            std::string name = !row.nickname.empty() ? row.nickname : form->name;
            std::replace(name.begin(), name.end(), '\t', ' ');
            SendAddon(player, Acore::StringFormat("BM\tCHALLENGEGRAVE\t{}\t{}\t{}", row.formId, row.level, name));
        } while (result->NextRow());
    SendAddon(player, "BM\tCHALLENGEEND");
}
