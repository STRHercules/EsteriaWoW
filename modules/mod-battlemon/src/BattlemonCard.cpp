#include "BattlemonBall.h"
#include "BattlemonMgr.h"
#include "BattlemonSql.h"

#include "CharacterCache.h"
#include "DatabaseEnv.h"
#include "Player.h"
#include "StringFormat.h"

#include <algorithm>
#include <bit>
#include <sstream>

// The Trainer Card (UI/TrainerCardFrame.lua): a character's badges, Dex counts and shinies, with a theme, a title it
// has earned, a motto and up to six Pokemon of its own choosing on show. Anyone may look at anyone's card by name
// (CARD), from a link in chat or the Battlemon entry of a player's portrait menu; only the owner changes it (CARDSET).

namespace
{
constexpr uint32 CardThemes = 12;  // UI/TrainerCardFrame.lua THEMES
constexpr uint32 CardStyles = 3;   // UI/TrainerCardFrame.lua STYLES (band: solid, fade, glow)
constexpr uint32 CardFacings = 8;  // the character model turned in eighths
constexpr size_t MottoChars = 60;  // UTF-8 characters
constexpr size_t ShowcaseSize = 6;

// No colour codes, links or control characters from a player into anyone else's card; at most MottoChars characters.
std::string CleanMotto(std::string const& raw)
{
    std::string out;
    size_t chars = 0;
    for (size_t i = 0; i < raw.size() && chars < MottoChars;)
    {
        unsigned char const c = static_cast<unsigned char>(raw[i]);
        size_t const len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
        if (c >= 0x20 && c != '|' && c != 0x7F && i + len <= raw.size())
        {
            out.append(raw, i, len);
            ++chars;
        }
        i += len;
    }
    return out;
}

uint32 Count(std::string const& sql)
{
    if (QueryResult result = CharacterDatabase.Query(sql))
        if (!result->Fetch()[0].IsNull())
            return result->Fetch()[0].Get<uint32>();
    return 0;
}
}

void BattlemonMgr::MarkSeen(uint32 guid, uint32 speciesId)
{
    if (guid && speciesId)
        CharacterDatabase.Execute("INSERT IGNORE INTO battlemon_dex_seen (guid, species_id) VALUES ({}, {})", guid,
                                  speciesId);
}

// What a character has earned the right to put under its name, most basic first.
std::vector<std::string> BattlemonMgr::CardTitles(uint32 guid)
{
    std::vector<std::string> titles = { "Pokémon Trainer" };
    uint32 const badges = static_cast<uint32>(std::popcount(BadgeMask(guid)));
    uint32 const caught = Count(Acore::StringFormat(
        "SELECT COUNT(DISTINCT species_id) FROM battlemon_owned WHERE guid = {} OR ot_guid = {}", guid, guid));
    if (badges >= 1)
        titles.push_back("Gym Challenger");
    if (badges >= 4)
        titles.push_back("Ace Trainer");
    if (badges >= 8)
        titles.push_back("Elite Trainer");
    if (Count(Acore::StringFormat("SELECT champion_wins FROM battlemon_league WHERE guid = {}", guid)))
        titles.push_back("Champion");
    if (caught >= 50)
        titles.push_back("Collector");
    if (caught >= 300)
        titles.push_back("Pokédex Master");
    if (Count(Acore::StringFormat("SELECT COUNT(*) FROM battlemon_owned WHERE ot_guid = {} AND shiny = 1", guid)))
        titles.push_back("Shiny Hunter");
    if (Count(Acore::StringFormat("SELECT COUNT(*) FROM battlemon_owned WHERE ot_guid = {} AND met_how = {}", guid,
                                  uint32(BattlemonBall::MET_HATCHED))))
        titles.push_back("Breeder");
    return titles;
}

// BM CARD <name> <race> <gender> <class> <level> <badge mask> <seen> <caught> <shinies> <since> <theme> <title>
// <motto>; BM CARDMON <slot> <form> <shiny> <level> <name> <owned id> per showcased Pokemon; for its owner BM CARDTITLES <...>;
// then BM CARDEND <own 0/1>.
void BattlemonMgr::SendCard(Player* viewer, std::string const& name)
{
    CharacterCacheEntry const* who = sCharacterCache->GetCharacterCacheByName(name);
    if (!who)
    {
        SendAddon(viewer, "BM\tMSG\tThere is no trainer called " + CleanMotto(name) + ".");
        return;
    }
    uint32 const guid = who->Guid.GetCounter();
    uint32 theme = 0, style = 0, facing = 0, partner = 0;
    std::string title, motto, showcase;
    if (QueryResult result = CharacterDatabase.Query(
            "SELECT theme, title, motto, showcase, style, facing, partner FROM battlemon_trainer_card WHERE guid = {}",
            guid))
    {
        Field* f = result->Fetch();
        theme = f[0].Get<uint32>();
        title = f[1].Get<std::string>();
        motto = f[2].Get<std::string>();
        showcase = f[3].Get<std::string>();
        style = f[4].Get<uint32>();
        facing = f[5].Get<uint32>();
        partner = f[6].Get<uint32>();
    }
    std::vector<std::string> const titles = CardTitles(guid);
    if (std::find(titles.begin(), titles.end(), title) == titles.end())
        title = titles.front(); // a title it no longer holds (or none chosen) shows the basic one
    uint32 const seen = Count(Acore::StringFormat(
        "SELECT COUNT(*) FROM (SELECT species_id FROM battlemon_dex_seen WHERE guid = {0} UNION "
        "SELECT species_id FROM battlemon_dexnav WHERE guid = {0} UNION "
        "SELECT species_id FROM battlemon_owned WHERE guid = {0} OR ot_guid = {0}) s", guid));
    uint32 const caught = Count(Acore::StringFormat(
        "SELECT COUNT(DISTINCT species_id) FROM battlemon_owned WHERE guid = {} OR ot_guid = {}", guid, guid));
    uint32 const shinies = Count(Acore::StringFormat(
        "SELECT COUNT(*) FROM battlemon_owned WHERE ot_guid = {} AND shiny = 1", guid));
    uint32 const since = Count(Acore::StringFormat("SELECT MIN(met_at) FROM battlemon_owned WHERE ot_guid = {}", guid));
    SendAddon(viewer, Acore::StringFormat("BM\tCARD\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}",
                                          who->Name, uint32(who->Race), uint32(who->Sex), uint32(who->Class),
                                          uint32(who->Level), BadgeMask(guid), seen, caught, shinies, since, theme,
                                          title, motto, style, facing));
    // The Hall of Fame: how often it became Champion and the teams that did it, newest first (five at most).
    uint32 const champion = Count(Acore::StringFormat("SELECT champion_wins FROM battlemon_league WHERE guid = {}",
                                                      guid));
    if (champion)
    {
        SendAddon(viewer, Acore::StringFormat("BM\tCARDCHAMP\t{}", champion));
        if (QueryResult result = CharacterDatabase.Query(
                "SELECT at, team FROM battlemon_hall_of_fame WHERE guid = {} ORDER BY id DESC LIMIT 5", guid))
            do
                SendAddon(viewer, Acore::StringFormat("BM\tCARDHOF\t{}\t{}", result->Fetch()[0].Get<uint32>(),
                                                      result->Fetch()[1].Get<std::string>()));
            while (result->NextRow());
    }
    // The partner stands beside the trainer, large; it must still be theirs.
    if (BattlemonOwned const row = LoadOwnedById(partner); row.id && row.guid == guid)
    {
        BattlemonForm const* form = GetBattlemonForm(row.formId);
        SendAddon(viewer, Acore::StringFormat("BM\tCARDPARTNER\t{}\t{}\t{}\t{}\t{}", row.formId, row.shiny ? 1 : 0,
                                              row.level, !row.nickname.empty() ? row.nickname
                                                                               : form ? form->name : "Pokemon", row.id));
    }
    std::istringstream ids(showcase);
    std::string token;
    uint32 slot = 0;
    while (std::getline(ids, token, ',') && slot < ShowcaseSize)
    {
        BattlemonOwned const row = LoadOwnedById(static_cast<uint32>(std::strtoul(token.c_str(), nullptr, 10)));
        if (!row.id || row.guid != guid)
            continue; // traded away, released or in the Day Care since it was picked
        BattlemonForm const* form = GetBattlemonForm(row.formId);
        std::string const shown = !row.nickname.empty() ? row.nickname : form ? form->name : "Pokemon";
        SendAddon(viewer, Acore::StringFormat("BM\tCARDMON\t{}\t{}\t{}\t{}\t{}\t{}", ++slot, row.formId,
                                              row.shiny ? 1 : 0, row.level, shown, row.id));
    }
    bool const own = viewer->GetGUID().GetCounter() == guid;
    if (own)
    {
        std::string line = "BM\tCARDTITLES";
        for (std::string const& t : titles)
            line += "\t" + t;
        SendAddon(viewer, line);
    }
    SendAddon(viewer, Acore::StringFormat("BM\tCARDEND\t{}", own ? 1 : 0));
}

// CARDSET <theme> <title> <showcase ids, comma separated> <motto> <style> <facing> <partner owned id>: the owner's
// own card, checked field by field.
void BattlemonMgr::SetCard(Player* player, std::string const& arg)
{
    std::vector<std::string> parts;
    std::istringstream in(arg);
    std::string part;
    while (std::getline(in, part, '\t'))
        parts.push_back(part);
    parts.resize(7);
    uint32 const guid = player->GetGUID().GetCounter();
    uint32 const theme = std::min<uint32>(static_cast<uint32>(std::strtoul(parts[0].c_str(), nullptr, 10)),
                                          CardThemes - 1);
    std::vector<std::string> const titles = CardTitles(guid);
    std::string const title = std::find(titles.begin(), titles.end(), parts[1]) != titles.end() ? parts[1] : titles.front();
    std::string showcase;
    std::istringstream ids(parts[2]);
    size_t kept = 0;
    while (std::getline(ids, part, ',') && kept < ShowcaseSize)
    {
        uint32 const id = static_cast<uint32>(std::strtoul(part.c_str(), nullptr, 10));
        BattlemonOwned const row = LoadOwnedById(id);
        if (!row.id || row.guid != guid)
            continue;
        showcase += (kept++ ? "," : "") + std::to_string(id);
    }
    uint32 const style = std::min<uint32>(static_cast<uint32>(std::strtoul(parts[4].c_str(), nullptr, 10)),
                                          CardStyles - 1);
    uint32 const facing = static_cast<uint32>(std::strtoul(parts[5].c_str(), nullptr, 10)) % CardFacings;
    BattlemonOwned const partner = LoadOwnedById(static_cast<uint32>(std::strtoul(parts[6].c_str(), nullptr, 10)));
    // Direct, so the card sent back below reads what was just saved (an async write raced it, and every Save showed
    // the card as it was one Save before).
    CharacterDatabase.DirectExecute(
        "REPLACE INTO battlemon_trainer_card (guid, theme, title, motto, showcase, style, facing, partner) "
        "VALUES ({}, {}, {}, {}, {}, {}, {}, {})", guid, theme, SqlQuote(title), SqlQuote(CleanMotto(parts[3])),
        SqlQuote(showcase), style, facing, partner.id && partner.guid == guid ? partner.id : 0);
    SendCard(player, player->GetName());
}
