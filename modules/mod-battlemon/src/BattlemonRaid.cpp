#include "BattlemonRaid.h"
#include "BattlemonMgr.h"
#include "BattlemonOverworld.h"
#include "BattlemonRaidRules.h"
#include "BattlemonSpawns.h"
#include "BattlemonTuning.h"

#include "Chat.h"
#include "Containers.h"
#include "GossipDef.h"
#include "DBCStores.h"
#include "GameTime.h"
#include "MapMgr.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "Random.h"
#include "StringFormat.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <cctype>
#include <shared_mutex>

namespace
{
std::string Lower(std::string text)
{
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return std::tolower(c); });
    return text;
}

std::vector<std::string> ZoneTypes(uint32 zoneId)
{
    std::vector<std::string> out;
    BattlemonSpawns::Zone zone;
    if (sBattlemonSpawns->GetZone(zoneId, zone))
        for (auto const& type : zone.types)
            if (type.second > 0.0f)
                out.push_back(type.first);
    return out;
}

void SendMarker(Player* player, float x, float y, uint32 icon, std::string const& name)
{
    WorldPacket data(SMSG_GOSSIP_POI, 4 + 4 + 4 + 4 + 4 + name.size() + 1);
    data << uint32(6); // the DexNav's flags: shown on the map and minimap
    data << float(x);
    data << float(y);
    data << uint32(icon);
    data << uint32(0);
    data << name;
    player->GetSession()->SendPacket(&data);
}

// Every legendary and mythical in the catalog, as its base form.
std::vector<uint32> LegendaryForms()
{
    std::vector<uint32> out;
    for (auto const& pair : sBattlemonMgr->SpeciesMap())
        if (sBattlemonMgr->SpawnClass(pair.first) == 2)
            if (BattlemonForm const* form = sBattlemonMgr->BaseFormOf(pair.first); form && !form->sprite.empty())
                out.push_back(form->id);
    return out;
}
} // namespace

BattlemonRaids* BattlemonRaids::instance()
{
    static BattlemonRaids service;
    return &service;
}

void BattlemonRaids::LoadConfig()
{
    Settings s;
    s.everyMinutes = BattlemonTuning::Option<uint32>("Battlemon.Raid.EveryMinutes", 180);
    s.minutes = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.Minutes", 60), 5u, 600u);
    s.level = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.Level", 70), 1u, 100u);
    s.hpMultiplier = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.HpMultiplier", 8), 1u, 50u);
    s.faints = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.Faints", 4), 1u, 20u);
    s.seconds = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.Seconds", 600), 60u, 3600u);
    s.lobbySeconds = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.LobbySeconds", 20), 0u, 120u);
    s.minLevel = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.MinLevel", 40), 1u, 100u);
    s.catchPercent = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.CatchPercent", 20), 1u, 100u);
    s.scale = std::clamp(BattlemonTuning::Option<float>("Battlemon.Raid.Scale", 3.0f), 1.0f, 6.0f);
    s.shieldPoints = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.ShieldPoints", 8), 0u, 60u);
    s.shieldDamagePercent = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.ShieldDamagePercent", 20),
                                       1u, 100u);
    s.shieldBreakPercent = std::clamp(BattlemonTuning::Option<uint32>("Battlemon.Raid.ShieldBreakPercent", 10),
                                      0u, 50u);
    std::lock_guard<std::mutex> guard(_lock);
    _settings = s;
}

void BattlemonRaids::Announce(std::string const& text) const
{
    ChatHandler(nullptr).SendGlobalSysMessage(("|cffe8c46b[Battlemon]|r " + text).c_str());
}

// Caller holds _lock.
void BattlemonRaids::BuildSpots()
{
    if (!_spots.empty())
        return;
    for (auto const& pair : sObjectMgr->GetAllCreatureData())
        if (pair.second.id == BattlemonOverworldIds::WildSpotEntry
            && !sObjectMgr->GetCreatureMovementOverride(pair.first))
            _spots.push_back(pair.first);
}

// Caller holds _lock.
bool BattlemonRaids::StartLocked(uint32 formId, uint32 spawnId, uint32 zoneId, uint32 now)
{
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(formId);
    AreaTableEntry const* area = sAreaTableStore.LookupEntry(zoneId);
    if (!form || !area || !spawnId)
        return false;
    _boss = Boss();
    _boss.id = _nextId++;
    _boss.formId = formId;
    _boss.speciesId = form->speciesId;
    _boss.shiny = sBattlemonMgr->RollShinyRolls(1);
    _boss.level = _settings.level;
    _boss.zoneId = zoneId;
    _boss.spawnId = spawnId;
    _boss.until = now + _settings.minutes * 60;
    _boss.name = form->name;
    _boss.zone = area->area_name[0];
    _won.clear();
    _form = formId;
    _levelShiny = _boss.level | (_boss.shiny ? 1u << 16 : 0u);
    _spot = spawnId; // last: a map thread that sees the spot sees its look
    Announce(Acore::StringFormat("A legendary {}{} has appeared in {}! Gather up to four trainers and face it "
                                 "together within {} minutes; a red tower marks it on your map there.",
                                 _boss.shiny ? "shiny " : "", _boss.name, _boss.zone, _settings.minutes));
    return true;
}

void BattlemonRaids::UpdateMarkers()
{
    CreatureData const* spot = _boss.id ? sObjectMgr->GetCreatureData(_boss.spawnId) : nullptr;
    std::string const name = "Legendary " + _boss.name;
    std::set<ObjectGuid> online;
    std::shared_lock<std::shared_mutex> playersLock(*HashMapHolder<Player>::GetLock());
    for (auto const& pair : ObjectAccessor::GetPlayers())
    {
        Player* player = pair.second;
        if (!player || !player->IsInWorld() || !player->GetSession())
            continue;
        online.insert(player->GetGUID());
        bool const wanted = spot && player->GetMapId() == spot->mapid && player->GetZoneId() == _boss.zoneId;
        bool const shown = _marked.count(player->GetGUID()) != 0;
        if (wanted && !shown)
        {
            SendMarker(player, spot->posX, spot->posY, ICON_POI_REDTOWER, name);
            _marked.insert(player->GetGUID());
        }
        else if (!wanted && shown)
        {
            SendMarker(player, player->GetPositionX(), player->GetPositionY(), ICON_POI_BLANK, "");
            _marked.erase(player->GetGUID());
        }
    }
    // Logged out: forget them (they log back in without it).
    for (auto it = _marked.begin(); it != _marked.end();)
        it = online.count(*it) ? std::next(it) : _marked.erase(it);
}

void BattlemonRaids::Update(uint32 now)
{
    std::lock_guard<std::mutex> guard(_lock);
    UpdateMarkers();
    if (_boss.id && now >= _boss.until)
    {
        Announce(Acore::StringFormat("The legendary {} in {} has vanished.", _boss.name, _boss.zone));
        _spot = 0;
        _boss = Boss();
        _nextAt = 0;
    }
    if (_boss.id || !_settings.everyMinutes || !sBattlemonMgr->IsEnabled())
        return;
    if (!_nextAt)
    {
        _nextAt = now + _settings.everyMinutes * 60;
        return;
    }
    if (now < _nextAt)
        return;
    _nextAt = 0;

    std::vector<uint32> const forms = LegendaryForms();
    BuildSpots();
    if (forms.empty() || _spots.empty())
        return;
    uint32 const formId = forms[urand(0, static_cast<uint32>(forms.size() - 1))];
    BattlemonSpecies const* species = sBattlemonMgr->GetSpecies(sBattlemonMgr->GetBattlemonForm(formId)->speciesId);
    // A spot in a zone that fits its types; failing that, any zone with a spawn rule.
    uint32 fallbackSpot = 0;
    uint32 fallbackZone = 0;
    for (uint32 tries = 0; tries < 300; ++tries)
    {
        uint32 const spawnId = _spots[urand(0, static_cast<uint32>(_spots.size() - 1))];
        CreatureData const* data = sObjectMgr->GetCreatureData(spawnId);
        if (!data)
            continue;
        uint32 const zoneId = sMapMgr->GetZoneId(data->phaseMask, data->mapid, data->posX, data->posY, data->posZ);
        std::vector<std::string> const types = ZoneTypes(zoneId);
        if (types.empty())
            continue;
        if (species && BattlemonRaidRules::ZoneFits(types, species->type1, species->type2))
        {
            StartLocked(formId, spawnId, zoneId, now);
            return;
        }
        if (!fallbackSpot)
            fallbackSpot = spawnId, fallbackZone = zoneId;
    }
    if (fallbackSpot)
        StartLocked(formId, fallbackSpot, fallbackZone, now);
}

bool BattlemonRaids::Start(std::string const& speciesName, uint32 zoneId, uint32 mapId, float x, float y, float z,
                           std::string& error)
{
    std::lock_guard<std::mutex> guard(_lock);
    if (_boss.id)
    {
        error = "A raid is already up: " + _boss.name + " in " + _boss.zone + ". Stop it first.";
        return false;
    }
    std::vector<uint32> const forms = LegendaryForms();
    uint32 formId = 0;
    if (speciesName.empty() && !forms.empty())
        formId = forms[urand(0, static_cast<uint32>(forms.size() - 1))];
    for (uint32 id : forms)
        if (!formId && Lower(sBattlemonMgr->GetBattlemonForm(id)->name) == Lower(speciesName))
            formId = id;
    if (!formId)
    {
        error = "No legendary or mythical named " + speciesName + " in the catalog.";
        return false;
    }
    BuildSpots();
    uint32 best = 0;
    float bestDist = 0.0f;
    for (uint32 spawnId : _spots)
    {
        CreatureData const* data = sObjectMgr->GetCreatureData(spawnId);
        if (!data || data->mapid != mapId)
            continue;
        float const d = (data->posX - x) * (data->posX - x) + (data->posY - y) * (data->posY - y)
            + (data->posZ - z) * (data->posZ - z);
        if (best && d >= bestDist)
            continue;
        if (zoneId && sMapMgr->GetZoneId(data->phaseMask, data->mapid, data->posX, data->posY, data->posZ) != zoneId)
            continue;
        best = spawnId;
        bestDist = d;
    }
    if (!best)
    {
        error = "No generated wild spot in this zone to put it on.";
        return false;
    }
    if (!StartLocked(formId, best, zoneId, static_cast<uint32>(GameTime::GetGameTime().count())))
    {
        error = "That zone has no name to announce.";
        return false;
    }
    return true;
}

void BattlemonRaids::Stop(std::string const& why)
{
    std::lock_guard<std::mutex> guard(_lock);
    if (!_boss.id)
        return;
    Announce(Acore::StringFormat("The legendary {} in {} {}", _boss.name, _boss.zone, why));
    _spot = 0;
    _boss = Boss();
    _nextAt = 0;
}

BattlemonRaids::Boss BattlemonRaids::Current() const
{
    std::lock_guard<std::mutex> guard(_lock);
    return _boss;
}

bool BattlemonRaids::IsRaidSpot(uint32 spawnId, uint32& formId, bool& shiny, uint32& level) const
{
    if (!spawnId || _spot.load() != spawnId)
        return false;
    formId = _form.load();
    uint32 const packed = _levelShiny.load();
    level = packed & 0xFFFF;
    shiny = (packed >> 16) != 0;
    return formId != 0;
}

bool BattlemonRaids::HasWon(uint32 bossId, uint32 guid) const
{
    std::lock_guard<std::mutex> guard(_lock);
    return _boss.id == bossId && _won.count(guid);
}

void BattlemonRaids::MarkWon(uint32 bossId, uint32 guid)
{
    std::lock_guard<std::mutex> guard(_lock);
    if (_boss.id == bossId)
        _won.insert(guid);
}

BattlemonBattler BattlemonMgr::MakeRaidBoss(uint32 formId, uint32 level, bool shiny, uint32 hpMultiplier) const
{
    BattlemonForm const* form = GetBattlemonForm(formId);
    if (!form)
        return BattlemonBattler();
    BattlemonBattler boss = MakeWild(*form, level, shiny, true);
    for (uint8 i = 0; i < 6; ++i)
        boss.ind.iv[i] = BattlemonStats::MAX_IV;
    ApplyStats(boss);
    boss.maxHp *= static_cast<int32>(hpMultiplier);
    boss.hp = boss.maxHp;
    return boss;
}

void BattlemonMgr::OnRaidResult(Player* player, std::vector<BattlemonBattler> const& mine, uint32 formId,
                                uint32 level, bool shiny, uint32 balls)
{
    BattlemonForm const* form = GetBattlemonForm(formId);
    if (!player || !form || mine.empty())
        return;
    // The raid leaves no mark: the lead is healed (it recovers between rounds anyway) and earns as for a wild win.
    BattlemonEncounter enc;
    enc.party = mine;
    enc.party.resize(6);
    BattlemonBattler& lead = enc.party[0];
    lead.hp = lead.maxHp;
    lead.status = BmStatus::None;
    lead.fainted = false;
    lead.fought = true;
    enc.activeSlot = 1;
    enc.seenMask = 1;
    enc.skipCooldown = true;
    // The one to catch: a fresh copy with three perfect IVs, as legendaries have in the games.
    enc.enemy = MakeWild(*form, level, shiny, true);
    std::vector<uint8> order = { 0, 1, 2, 3, 4, 5 };
    Acore::Containers::RandomShuffle(order);
    for (uint8 i = 0; i < 3; ++i)
        enc.enemy.ind.iv[order[i]] = BattlemonStats::MAX_IV;
    ApplyStats(enc.enemy);
    enc.enemy.side = 1;
    AwardAndPersist(player, enc);
    enc.rewardsDone = true;
    uint32 const owner = SessionLowGuid(player);
    BagAdd(owner, "POKEBALL", balls);
    SendBag(player, owner);
    bool busy = false;
    {
        std::lock_guard<std::mutex> g(_lock);
        auto it = _encounters.find(SessionObjectGuid(player));
        busy = it != _encounters.end() && it->second.active;
    }
    if (busy || IsExternallyReserved(player->GetGUID()))
    {
        SendAddon(player, "BM\tMSG\tThe legendary got away before you could throw a ball.");
        return;
    }
    enc.enemy.hp = 0;
    enc.enemy.fainted = true;
    enc.active = true;
    enc.catchPending = true;
    enc.catchAllowed = true;
    enc.raidBalls = static_cast<uint8>(balls);
    enc.catchThrowsLeft = enc.raidBalls;
    {
        std::lock_guard<std::mutex> g(_lock);
        _encounters[SessionObjectGuid(player)] = enc;
    }
    SendAddon(player, "BM\tWILD");
    SendAddon(player, FormatState(*ActiveBattler(enc), 'P'));
    SendAddon(player, FormatState(enc.enemy, 'E'));
    SendAddon(player, Acore::StringFormat("BM\tMSG\tYou earned {} Poke Ball{} for the raid. Try to catch {}!", balls,
                                          balls == 1 ? "" : "s", enc.enemy.name));
    SendAddon(player, Acore::StringFormat("BM\tCATCH\t1\t{}\t{}", balls, balls));
}
