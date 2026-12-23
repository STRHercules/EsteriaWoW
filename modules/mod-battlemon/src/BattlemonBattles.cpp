#include "BattlemonNpcTrainers.h"
#include "BattlemonTuning.h"
#include "BattlemonTrainerProgression.h"
#include "BattlemonBattles.h"
#include "BattlemonDoublesRules.h"
#include "BattlemonProgress.h"
#include "BattlemonEffectCatalog.h"
#include "BattlemonNativeEffects.h"
#include "BattlemonBattle.h"
#include "BattlemonMgr.h"
#include "BattlemonSidecarServer.h"
#include "BattlemonWild.h"
#include <ctime>
#include "BattlemonOverworld.h"
#include "BattlemonRaid.h"
#include "Chat.h"
#include "Config.h"
#include "Creature.h"
#include "DBCStores.h"
#include "GameTime.h"
#include "Log.h"
#include "Map.h"
#include "MapMgr.h"
#include "MotionMaster.h"
#ifdef MOD_PLAYERBOTS
#include "Playerbots.h"
#endif
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "Random.h"
#include "StringFormat.h"
#include "Spell.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include <algorithm>
#include <set>
#include <chrono>
#include <cmath>
#include <limits>
#include <sstream>
#include <utility>

namespace
{
    constexpr uint32 MaxCommandBytes = 240;
    constexpr uint32 CommandIntervalMs = 150;
    constexpr uint32 MaxWagerGold = 100000; // 1e9 copper: stays inside int32 for ModifyMoney
    constexpr uint32 ActorLifetimeMs = 3600000;
    constexpr float Pi = 3.14159265359f;

    enum BattleMotion : uint32
    {
        MotionAdvance = 1,
        MotionReturn = 2,
        MotionStomp = 3
    };

    // Presentation packets only: never construct/cast a Spell or apply its effects.
    // Wire layout follows Spell::SendSpellStart/SendSpellGo for one unit target.
    void SendNativeVisual(Creature* caster, Creature* target, uint32 spell, uint8 cast, uint32 windup, bool launch)
    {
        SpellCastTargets targets;
        targets.SetUnitTarget(target);
        WorldPacket packet(launch ? SMSG_SPELL_GO : SMSG_SPELL_START, 80);
        packet << caster->GetPackGUID() << caster->GetPackGUID();
        packet << cast << spell;
        if (launch)
        {
            packet << uint32(CAST_FLAG_UNKNOWN_9) << uint32(GameTime::GetGameTimeMS().count());
            packet << uint8(1) << target->GetGUID() << uint8(0); // one hit, no misses
        }
        else
            packet << uint32(CAST_FLAG_NONE) << int32(windup);
        targets.Write(packet);
        caster->SendMessageToSet(&packet, true);
    }

    bool IsBot(Player* player)
    {
        return player && player->GetSession() && player->GetSession()->IsBot();
    }
}

BattlemonBattles& BattlemonBattles::Instance()
{
    static BattlemonBattles service;
    return service;
}

uint64 BattlemonBattles::Now()
{
    return static_cast<uint64>(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
}

BattlemonBattles::BattlemonBattles()
{
    _scheduler.Schedule(std::chrono::milliseconds(200), [this](TaskContext context)
    {
        Poll();
        context.Repeat(std::chrono::milliseconds(200));
    });
}

void BattlemonBattles::LoadConfig()
{
    OnCatalogReload();
    LoadTunables();
}

// The options alone, without ending the duels in progress: what the GM panel re-runs after a live change.
void BattlemonBattles::LoadTunables()
{
    _enabled = BattlemonTuning::Option<bool>("BattlemonBattles.Enable", true);
    _allowClassic = BattlemonTuning::Option<bool>("BattlemonBattles.AllowClassic", true);
    _defaultPet = BattlemonTuning::Option<std::string>("BattlemonBattles.DefaultMode", "pet") != "classic";
    _duelsEnabled = BattlemonTuning::Option<bool>("BattlemonBattles.EnableDuels", true);
    _botsEnabled = BattlemonTuning::Option<bool>("BattlemonBattles.EnableBotDuels", true);
    _generateBots = BattlemonTuning::Option<bool>("BattlemonBattles.GenerateBotTeams", true);
    _worldActors = BattlemonTuning::Option<bool>("BattlemonBattles.WorldActors", true);
    _nativeSpellVisuals = BattlemonTuning::Option<bool>("BattlemonBattles.NativeSpellVisuals", true);
    _teamSize = static_cast<uint8>(std::clamp(BattlemonTuning::Option<uint32>("BattlemonBattles.TeamSize", 6), 1u, 6u));
    _turnSeconds = std::clamp(BattlemonTuning::Option<uint32>("BattlemonBattles.TurnSeconds", 45), 10u, 300u);
    _inviteSeconds = std::clamp(BattlemonTuning::Option<uint32>("BattlemonBattles.InviteSeconds", 30), 5u, 120u);
    _botThinkMs = std::clamp(BattlemonTuning::Option<uint32>("BattlemonBattles.BotThinkMilliseconds", 1500), 200u, 10000u);
    _actorEntry = BattlemonTuning::Option<uint32>("BattlemonBattles.ActorEntry", 60000);
    _distance = std::clamp(BattlemonTuning::Option<float>("BattlemonBattles.MaxDistance", 25.0f), 5.0f, 100.0f);
}

bool BattlemonBattles::IsReserved(ObjectGuid guid) const
{
    std::lock_guard<std::mutex> guard(_queueMutex);
    return _reserved.count(guid) != 0;
}

void BattlemonBattles::Enqueue(ObjectGuid player, std::string const& message, bool disconnect)
{
    if (message.size() > MaxCommandBytes)
        return;
    std::lock_guard<std::mutex> guard(_queueMutex);
    if (_inputs.size() < 4096 || disconnect)
        _inputs.push_back({player, message, disconnect, false});
}

bool BattlemonBattles::IsPlaybackBusy(ObjectGuid guid) const
{
    std::lock_guard<std::mutex> guard(_queueMutex);
    return _playbackUntil.count(guid) != 0;
}

uint64 BattlemonBattles::PlaybackAt(ObjectGuid guid) const
{
    std::lock_guard<std::mutex> guard(_queueMutex);
    auto it = _playbackUntil.find(guid);
    return it == _playbackUntil.end() ? 0 : it->second;
}

bool BattlemonBattles::OnPacket(Player* player, std::string const& payload)
{
    if (!player)
        return false;
    std::string const command = payload.substr(0, payload.find('\t', 3));
    bool const effect = command == "BM\tFX";
    bool const sceneEvent = effect || command == "BM\tWILD" || command == "BM\tEND";
    std::lock_guard<std::mutex> guard(_queueMutex);
    bool const timed = _timedPlayers.count(player->GetGUID()) && (sceneEvent || command == "BM\tP"
        || command == "BM\tE" || command == "BM\tMSG" || command == "BM\tAIL"
        || command == "BM\tWEATHER" || command == "BM\tBPARTY" || command == "BM\tCATCH"
        || command == "BM\tSWITCHNEED" || command == "BM\tHOLD");
    if (timed || sceneEvent)
    {
        _inputs.push_back({player->GetGUID(), payload, false, true, timed});
        if (timed && effect)
            _playbackUntil[player->GetGUID()] = std::numeric_limits<uint64>::max();
    }
    return timed;
}

void BattlemonBattles::SetPlayback(ObjectGuid player, uint64 until)
{
    if (player.IsEmpty())
        return;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        _playbackUntil[player] = until;
    }
    SendRaw(ObjectAccessor::FindPlayer(player), "BMB\tPLAYBACK\t1");
}

void BattlemonBattles::Deliver(ObjectGuid player, std::string const& payload, uint64 at)
{
    _deliveries.push_back({player, payload, at});
}

void BattlemonBattles::ClearPlayback(ObjectGuid player)
{
    _deliveries.erase(std::remove_if(_deliveries.begin(), _deliveries.end(),
        [player](Delivery const& delivery) { return delivery.player == player; }), _deliveries.end());
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        _playbackUntil.erase(player);
    }
    SendRaw(ObjectAccessor::FindPlayer(player), "BMB\tPLAYBACK\t0");
}

void BattlemonBattles::FlushPlayback()
{
    uint64 const now = Now();
    for (auto it = _deliveries.begin(); it != _deliveries.end();)
    {
        if (it->at > now)
        {
            ++it;
            continue;
        }
        SendRaw(ObjectAccessor::FindPlayer(it->player), it->payload);
        it = _deliveries.erase(it);
    }
    std::vector<ObjectGuid> ready;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        for (auto it = _playbackUntil.begin(); it != _playbackUntil.end();)
            if (it->second <= now)
            {
                ready.push_back(it->first);
                it = _playbackUntil.erase(it);
            }
            else
                ++it;
    }
    for (ObjectGuid player : ready)
        SendRaw(ObjectAccessor::FindPlayer(player), "BMB\tPLAYBACK\t0");
}

void BattlemonBattles::Update(uint32 diff)
{
    std::deque<Input> pending;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        pending.swap(_inputs);
    }
    for (Input const& input : pending)
        Process(input);
    _scheduler.Update(diff);
    FlushPlayback();
}

void BattlemonBattles::Send(Player* player, std::string const& payload)
{
    if (!player)
        return;
    std::string const command = payload.substr(0, payload.find('\t'));
    bool const presentation = command == "P" || command == "E" || command == "AIL" || command == "WEATHER"
        || command == "P2" || command == "E2" || command == "EMPTY" || command == "NEED" || command == "MTGT"
        || command == "DOUBLES" || command == "FIELD" || command == "TEAM" || command == "TEAMCLEAR" || command == "TURN" || command == "LOG"
        || command == "END" || command == "RAID" || command == "RALLY";
    uint64 const at = PlaybackAt(player->GetGUID());
    if (presentation && at > Now())
        Deliver(player->GetGUID(), "BMB\t" + payload, at);
    else
        SendRaw(player, "BMB\t" + payload);
}

void BattlemonBattles::SendRaw(Player* player, std::string const& payload) const
{
    if (!player || !player->GetSession() || IsBot(player))
        return;
    WorldPacket packet;
    std::string const& message = payload;
    ChatHandler::BuildChatPacket(packet, CHAT_MSG_WHISPER, message.c_str(), LANG_ADDON,
        CHAT_TAG_NONE, player->GetGUID(), player->GetName());
    player->SendDirectMessage(&packet);
}

void BattlemonBattles::Broadcast(Duel const& duel, std::string const& payload)
{
    if (duel.sim && payload.rfind("LOG\t", 0) == 0)
    {
        duel.simLog.push_back(payload.substr(4));
        if (duel.simVerbose)
            LOG_INFO("module", "Battlemon fuzz log {}: {}", duel.id, payload.substr(4));
        if (duel.simLog.size() > 8)
            duel.simLog.pop_front();
    }
    for (ObjectGuid guid : duel.players)
        Send(ObjectAccessor::FindPlayer(guid), payload);
}

bool BattlemonBattles::Eligible(Player* player) const
{
    return player && player->IsInWorld() && player->IsAlive() && !player->IsInCombat()
        && !player->IsInFlight() && !player->IsFlying() && !player->GetTransport()
        && !player->IsBeingTeleported() && player->GetSession();
}

bool BattlemonBattles::Near(Player* a, Player* b) const
{
    return Eligible(a) && Eligible(b) && a->GetMap() == b->GetMap()
        && a->InSamePhase(b) && a->IsWithinDistInMap(b, _distance) && a->IsWithinLOSInMap(b);
}

bool BattlemonBattles::PetMode(ObjectGuid guid) const
{
    auto it = _preferences.find(guid);
    return _enabled && (!_allowClassic || (it == _preferences.end() ? _defaultPet : it->second));
}

void BattlemonBattles::Process(Input const& input)
{
    if (input.disconnect)
    {
        CancelPlayer(input.player);
        if (!ObjectAccessor::FindPlayer(input.player))
        {
            _preferences.erase(input.player);
            std::lock_guard<std::mutex> guard(_queueMutex);
            _timedPlayers.erase(input.player);
        }
        _lastCommand.erase(input.player);
        _lastSecondPick.erase(input.player);
        return;
    }
    Player* player = ObjectAccessor::FindPlayer(input.player);
    if (!player)
        return;
    if (input.wild)
    {
        BeginWild(player);
        return;
    }
    if (input.raid)
    {
        JoinRaidNow(player, player->GetMap()->GetCreature(input.trainer));
        return;
    }
    if (!input.trainer.IsEmpty())
    {
        if (input.tower)
            BeginTower(player, player->GetMap()->GetCreature(input.trainer));
        else
            BeginTrainer(player, player->GetMap()->GetCreature(input.trainer), input.doubles);
        return;
    }
    if (input.packet)
    {
        bool const timed = input.deferred;
        if (timed && input.message == "BM\tWILD")
        {
            ClearPlayback(input.player);
            BattlemonEncounter encounter;
            if (sBattlemonMgr->GetBattleSnapshot(player, encounter) && encounter.activeSlot
                && encounter.activeSlot <= encounter.party.size())
                ShowScene(player, encounter.party[encounter.activeSlot - 1], encounter.enemy);
        }
        if (input.message.compare(0, 7, "BM\tEND\t") == 0)
            EndScene(input.player);
        else if (input.message.compare(0, 6, "BM\tFX\t") == 0)
        {
            std::istringstream effect(input.message.substr(6));
            unsigned side;
            std::string move;
            if (effect >> side >> move && side < 2)
                Animate(input.player, static_cast<uint8>(side), static_cast<uint8>(1 - side), move);
            if (timed)
            {
                auto scene = _scenes.find(input.player);
                SetPlayback(input.player, scene == _scenes.end() ? Now() : scene->second.animationAt);
            }
        }
        if (timed && input.message.compare(0, 8, "BM\tHOLD\t") == 0)
        {
            // A pause in the playback (a ball wobbling): later packets wait behind it. Never shown to the client.
            uint64 const ms = std::min<uint64>(std::strtoull(input.message.c_str() + 8, nullptr, 10), 5000);
            auto scene = _scenes.find(input.player);
            if (scene != _scenes.end())
            {
                scene->second.animationAt = std::max(Now(), scene->second.animationAt)
                    + static_cast<uint64>(ms * SpeedFactor(input.player));
                SetPlayback(input.player, scene->second.animationAt);
            }
            return;
        }
        if (timed)
        {
            // Pending FX uses a sentinel in the cross-thread action gate. Packet
            // timing must use the scene cursor at this exact point in event order.
            auto scene = _scenes.find(input.player);
            Deliver(input.player, input.message, scene == _scenes.end() ? Now() : scene->second.animationAt);
        }
        return;
    }
    std::istringstream stream(input.message);
    std::string command;
    stream >> command;
    uint64 const now = Now();
    bool const secondPick = BattlemonDoublesRules::IsSecondPick(input.message);
    uint64& last = (secondPick ? _lastSecondPick : _lastCommand)[input.player];
    if (command != "FORFEIT" && last + CommandIntervalMs > now)
        return;
    last = now;
    if (command == "HELLO" || command == "MODE")
    {
        _preferences.try_emplace(input.player, _defaultPet);
        std::string mode;
        stream >> mode;
        if (command == "MODE" && !IsPlaybackBusy(input.player) && !IsReserved(input.player)
            && !sBattlemonMgr->HasActiveEncounter(player))
        {
            if (mode == "pet" || (mode == "classic" && _allowClassic))
                _preferences[input.player] = mode == "pet";
        }
        {
            std::lock_guard<std::mutex> guard(_queueMutex);
            if (PetMode(input.player))
                _timedPlayers.insert(input.player);
            else
                _timedPlayers.erase(input.player);
        }
        Send(player, Acore::StringFormat("MODE\t{}\t{}\t{}", PetMode(input.player) ? "pet" : "classic",
            _enabled && _allowClassic ? 1 : 0, _enabled && _duelsEnabled ? 1 : 0));
        if (auto it = _raidByPlayer.find(input.player); it != _raidByPlayer.end() && _raids.at(it->second).started)
        {
            Raid& raid = _raids.at(it->second);
            Send(player, "START\tDUEL\t" + std::string(raid.shiny ? "Shiny " : "") + raid.boss[0].name + "\tRAID");
            PublishRaid(raid);
        }
        if (auto it = _byPlayer.find(input.player); it != _byPlayer.end())
        {
            Duel& duel = _duels.at(it->second);
            ObjectGuid const other = duel.players[0] == input.player ? duel.players[1] : duel.players[0];
            Player* opponent = ObjectAccessor::FindPlayer(other);
            Send(player, "START\tDUEL\t" + (opponent ? opponent->GetName() : duel.trainerName)
                + (!duel.trainer.IsEmpty() ? "\tTRAINER" : ""));
            Publish(duel);
        }
        return;
    }
    if (!_enabled || !sBattlemonMgr->IsEnabled())
    {
        Send(player, "ERROR\tPet battles are disabled on this realm.");
        return;
    }
    if (command == "FORFEIT")
    {
        if (_raidByPlayer.count(input.player))
        {
            LeaveRaid(input.player, "You left the raid.");
            return;
        }
        // As in the games there is no running from a trainer or another player. WoW combat still ends the battle
        // (the client forfeits on entering combat), as does leaving or logging out (CancelPlayer elsewhere).
        if (auto it = _byPlayer.find(input.player); it != _byPlayer.end() && player->IsInCombat()
            && _duels.at(it->second).staked)
        {
            // WoW combat is not the duelist's choice (anyone can attack them), so a wagered duel ends even.
            Finish(it->second, -1, "WoW combat interrupted the wagered duel. Both stakes go back.");
            return;
        }
        if (auto it = _byPlayer.find(input.player); it != _byPlayer.end() && !player->IsInCombat())
        {
            Duel& duel = _duels.at(it->second);
            if (!duel.wild)
            {
                Send(player, duel.trainer.IsEmpty() ? "ERROR\tThere's no running from a battle against another player!"
                                                    : "ERROR\tNo! There's no running from a trainer battle!");
                return;
            }
            // A wild double battle: the escape roll against the faster foe, one try per turn.
            // shortcut: a failed try does not spend the turn's moves, only the turn's run; spend them if it matters.
            if (duel.runRevision == duel.revision)
            {
                Send(player, "ERROR\tYou already tried to run this turn.");
                return;
            }
            duel.runRevision = duel.revision;
            duel.runAttempts = std::min<uint8>(duel.runAttempts + 1, 50);
            uint32 mine = 0;
            uint32 theirs = 0;
            for (uint8 side = 0; side < 2; ++side)
                for (int8 index : duel.slots[side])
                    if (index >= 0 && duel.teams[side][index].hp > 0)
                        (side ? theirs : mine) = std::max((side ? theirs : mine),
                                                          BmOrderSpeed(duel.teams[side][index], duel.field));
            if (!BattlemonWild::CanEscape(mine, theirs, duel.runAttempts, urand(0, 255)))
            {
                Broadcast(duel, "LOG\tCan't escape!");
                return;
            }
        }
        CancelPlayer(input.player);
        if (sBattlemonMgr->HasActiveEncounter(player))
            sBattlemonMgr->HandleAddon(player, "BM\tRUN");
        return;
    }
    if (command == "CHALLENGE")
    {
        // CHALLENGE [SINGLES|DOUBLES|RANKED] [GOLD <gold> | PINK <owned id> | ITEM <item> <count>]
        std::string variant;
        stream >> variant;
        if (variant == "RANKED")
        {
            Challenge(player, false, {}, nullptr, true); // the ladder takes no wagers
            return;
        }
        Wager wager;
        if (!ParseWager(stream, wager))
        {
            Send(player, "ERROR\tThat wager is not valid.");
            return;
        }
        Challenge(player, variant == "DOUBLES", wager);
    }
    else if (command == "CHALLENGETO")
    {
        // CHALLENGETO <name>: a singles challenge to a player by name (the Battlemon entry of a portrait menu).
        std::string name;
        stream >> name;
        Player* named = name.empty() ? nullptr : ObjectAccessor::FindPlayerByName(name);
        if (!named)
            Send(player, "ERROR\tThat player is not online.");
        else
            Challenge(player, false, {}, named);
    }
    else if (command == "ACCEPT" || command == "DECLINE")
    {
        auto it = _invites.find(input.player);
        if (it == _invites.end())
            return;
        Invite const invite = it->second;
        _invites.erase(it);
        Player* challenger = ObjectAccessor::FindPlayer(invite.from);
        if (command == "ACCEPT" && invite.expires >= now)
        {
            // The accepting side matches the stake; for a pink slip it names its own Pokemon: ACCEPT <owned id>.
            std::array<Wager, 2> stakes = {invite.wager, invite.wager};
            if (invite.wager.kind == WAGER_POKEMON)
            {
                stakes[1].ownedId = 0;
                stream >> stakes[1].ownedId;
            }
            Begin(challenger, player, invite.doubles, stakes, invite.ranked);
        }
        else
            Send(challenger, "NOTICE\tYour duel invitation was declined or expired.");
        Send(player, "INVITECLOSE");
    }
    else if (command == "RAIDPICK")
    {
        uint32 slot = 0;
        if (stream >> slot)
            RaidPick(player, slot);
    }
    else if (command == "RAIDREADY")
        RaidReady(player);
    else if (command == "DACTION")
    {
        // DACTION <revision> <position 1-2> <MOVE|SWITCH|STRUGGLE|ITEM|BALL> <index> <target slot 0-3, or -1> [item]
        uint32 revision = 0;
        uint32 position = 0;
        uint32 index = 0;
        int target = -1;
        std::string kind;
        if (!(stream >> revision >> position >> kind >> index) || position < 1 || position > 2 || index > 6)
            return;
        stream >> target;
        if (target < -1 || target > 3)
            return;
        DoublesAction action;
        action.target = static_cast<int8>(target);
        if ((kind == "MOVE" || kind == "MEGAMOVE") && index >= 1 && index <= 4)
            action.kind = ActionKind::Move, action.index = static_cast<uint8>(index - 1), action.mega = kind == "MEGAMOVE";
        else if (kind == "SWITCH" && index >= 1)
            action.kind = ActionKind::Switch, action.index = static_cast<uint8>(index - 1);
        else if (kind == "STRUGGLE" && index == 0)
            action.kind = ActionKind::Struggle;
        else if ((kind == "ITEM" && index >= 1) || (kind == "BALL" && (target == 2 || target == 3)))
        {
            // DACTION <rev> <pos> ITEM <team slot 1-6> -1 <item> | DACTION <rev> <pos> BALL 0 <foe slot 2-3> <ball>
            if (!(stream >> action.item) || action.item.size() > 32)
                return;
            action.kind = kind == "ITEM" ? ActionKind::Item : ActionKind::Ball;
            action.index = kind == "ITEM" ? static_cast<uint8>(index - 1) : 0;
            // A Poke Doll or Fluffy Tail ends a wild double battle at once: a sure escape.
            auto const it = _byPlayer.find(player->GetGUID());
            if (kind == "ITEM" && BattlemonMgr::IsEscapeItem(action.item) && it != _byPlayer.end()
                && _duels.at(it->second).wild)
            {
                if (!sBattlemonMgr->BagTake(player->GetGUID().GetCounter(), action.item, 1))
                    return;
                BattlemonItemDef const* def = sBattlemonMgr->GetItem(action.item);
                Broadcast(_duels.at(it->second), "LOG\tYou used the " + (def ? def->name : action.item) + "!");
                sBattlemonMgr->HandleAddon(player, "BM\tSTATUS");
                CancelPlayer(player->GetGUID());
                return;
            }
        }
        else
            return;
        SubmitDoubles(player, revision, static_cast<uint8>(position - 1), action);
    }
    else if (command == "ACTION")
    {
        uint32 revision = 0;
        uint32 index = 0;
        std::string kind;
        if (!(stream >> revision >> kind >> index) || index > 6)
            return;
        if (_raidByPlayer.count(input.player))
        {
            if ((kind == "MOVE" || kind == "MEGAMOVE") && index >= 1 && index <= 4)
                SubmitRaid(player, revision, {ActionKind::Move, static_cast<uint8>(index - 1)});
            else if (kind == "STRUGGLE" && index == 0)
                SubmitRaid(player, revision, {ActionKind::Struggle, 0});
            else
                Send(player, "ERROR\tIn a raid your Pokemon can only fight: no switching or items.");
            return;
        }
        if ((kind == "MOVE" || kind == "MEGAMOVE") && index >= 1 && index <= 4)
            Submit(player, revision, {ActionKind::Move, static_cast<uint8>(index - 1), {}, kind == "MEGAMOVE"});
        else if (kind == "SWITCH" && index >= 1)
            Submit(player, revision, {ActionKind::Switch, static_cast<uint8>(index - 1)});
        else if (kind == "STRUGGLE" && index == 0)
            Submit(player, revision, {ActionKind::Struggle, 0});
        else if (kind == "SHIFTKEEP" && index == 0)
        {
            // Shift style: keep the Pokemon out there; the trainer's next one comes in.
            auto const it = _byPlayer.find(player->GetGUID());
            if (it != _byPlayer.end() && _duels.at(it->second).shiftNext >= 0
                && _duels.at(it->second).revision == revision)
                FinishShift(_duels.at(it->second), -1);
        }
        else if (kind == "ITEM" && index >= 1)
        {
            // ACTION <revision> ITEM <team slot 1-6> <item>
            std::string item;
            if (stream >> item && item.size() <= 32)
                Submit(player, revision, {ActionKind::Item, static_cast<uint8>(index - 1), item});
        }
    }
}

void BattlemonBattles::HoldPlayback(Duel& duel, uint32 ms)
{
    auto scene = _scenes.find(duel.players[0]);
    uint64 const until = std::max(Now(), scene == _scenes.end() ? PlaybackAt(duel.players[0]) : scene->second.animationAt)
        + static_cast<uint64>(ms * SpeedFactor(duel.players[0]));
    if (scene != _scenes.end())
        scene->second.animationAt = until;
    for (ObjectGuid participant : duel.players)
        SetPlayback(participant, until);
}

bool BattlemonBattles::ParseWager(std::istream& stream, Wager& wager)
{
    wager = Wager();
    std::string kind;
    if (!(stream >> kind))
        return true; // no wager
    if (kind == "GOLD")
    {
        uint32 gold = 0;
        if (!(stream >> gold) || !gold || gold > MaxWagerGold)
            return false;
        wager.kind = WAGER_GOLD;
        wager.amount = gold * GOLD;
        return true;
    }
    if (kind == "PINK")
    {
        wager.kind = WAGER_POKEMON;
        return static_cast<bool>(stream >> wager.ownedId) && wager.ownedId;
    }
    if (kind == "ITEM")
    {
        wager.kind = WAGER_ITEM;
        return stream >> wager.item >> wager.amount && wager.item.size() <= 32 && wager.amount >= 1
            && wager.amount <= 99;
    }
    return false;
}

bool BattlemonBattles::CanStake(Player* player, Wager const& wager, std::string& why) const
{
    if (!player)
        return false;
    uint32 const guid = player->GetGUID().GetCounter();
    switch (wager.kind)
    {
        case WAGER_GOLD:
            if (!player->HasEnoughMoney(wager.amount))
                why = player->GetName() + " doesn't have " + std::to_string(wager.amount / GOLD) + " gold.";
            break;
        case WAGER_ITEM:
            if (!sBattlemonMgr->GetItem(wager.item))
                why = "There's no such item.";
            else if (sBattlemonMgr->BagCount(guid, wager.item) < wager.amount)
                why = player->GetName() + " doesn't have " + DescribeWager(wager) + ".";
            break;
        case WAGER_POKEMON:
        {
            // A pink slip puts up a Pokemon from the boxes: the party is what fights.
            QueryResult owned = CharacterDatabase.Query("SELECT guid FROM battlemon_owned WHERE id = {}", wager.ownedId);
            if (!owned || owned->Fetch()[0].Get<uint32>() != guid)
                why = player->GetName() + " doesn't own that Pokemon.";
            else if (CharacterDatabase.Query("SELECT 1 FROM battlemon_party WHERE owned_id = {}", wager.ownedId))
                why = "Put the Pokemon in a box first: the party fights, a boxed Pokemon is wagered.";
            break;
        }
        default:
            why = "That wager is not valid.";
            break;
    }
    return why.empty();
}

std::string BattlemonBattles::DescribeWager(Wager const& wager) const
{
    switch (wager.kind)
    {
        case WAGER_GOLD:
            return std::to_string(wager.amount / GOLD) + " gold";
        case WAGER_ITEM:
        {
            BattlemonItemDef const* def = sBattlemonMgr->GetItem(wager.item);
            return std::to_string(wager.amount) + " x " + (def ? def->name : wager.item);
        }
        case WAGER_POKEMON:
            if (QueryResult row = CharacterDatabase.Query(
                    "SELECT species_id, level, shiny, nickname FROM battlemon_owned WHERE id = {}", wager.ownedId))
            {
                Field* f = row->Fetch();
                BattlemonSpecies const* species = sBattlemonMgr->GetSpecies(f[0].Get<uint32>());
                std::string const nick = f[3].Get<std::string>();
                return (f[2].Get<uint32>() ? "shiny " : "") + (nick.empty() ? (species ? species->name : "Pokemon") : nick)
                    + " Lv." + std::to_string(f[1].Get<uint32>());
            }
            return "a Pokemon";
        default:
            return "";
    }
}

bool BattlemonBattles::TakeStakes(Duel& duel, std::array<Wager, 2> const& stakes)
{
    std::array<Player*, 2> players = {ObjectAccessor::FindPlayer(duel.players[0]),
                                      ObjectAccessor::FindPlayer(duel.players[1])};
    for (uint8 side = 0; side < 2; ++side)
    {
        std::string why;
        if (!CanStake(players[side], stakes[side], why))
        {
            for (Player* player : players)
                Send(player, "ERROR\tThe wager fell through: " + why);
            return false;
        }
    }
    if (stakes[0].kind == WAGER_POKEMON && stakes[0].ownedId == stakes[1].ownedId)
        return false;
    uint32 const now = static_cast<uint32>(time(nullptr));
    for (uint8 side = 0; side < 2; ++side)
    {
        Player* player = players[side];
        Wager const& w = stakes[side];
        uint32 const guid = player->GetGUID().GetCounter();
        std::string item = w.item; // a known item name (CanStake), escaped all the same
        CharacterDatabase.EscapeString(item);
        // The escrow row goes in first: if the server stops from here on, the next startup gives the stake back.
        CharacterDatabase.DirectExecute("REPLACE INTO battlemon_wager_stake (duel_id, side, guid, kind, amount, owned_id, "
            "item, created) VALUES ({}, {}, {}, {}, {}, {}, '{}', {})", duel.id, side, guid, w.kind, w.amount,
            w.ownedId, item, now);
        if (w.kind == WAGER_GOLD)
        {
            player->ModifyMoney(-static_cast<int32>(w.amount));
            CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
            player->SaveGoldToDB(trans);
            CharacterDatabase.CommitTransaction(trans);
        }
        else if (w.kind == WAGER_ITEM)
        {
            sBattlemonMgr->BagTake(guid, w.item, w.amount);
            sBattlemonMgr->HandleAddon(player, "BM\tSTATUS");
        }
        else
        {
            CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET guid = 0 WHERE id = {} AND guid = {}", w.ownedId,
                                            guid);
            sBattlemonMgr->SyncCollection(player);
        }
    }
    duel.stakes = stakes;
    duel.staked = true;
    for (uint8 side = 0; side < 2; ++side)
        Send(players[side], "NOTICE\tWager: your " + DescribeWager(stakes[side]) + " against "
            + DescribeWager(stakes[1 - side]) + ". The winner takes both.");
    return true;
}

void BattlemonBattles::PayStake(ObjectGuid to, Wager const& wager)
{
    uint32 const guid = to.GetCounter();
    Player* player = ObjectAccessor::FindConnectedPlayer(to);
    switch (wager.kind)
    {
        case WAGER_GOLD:
            if (player)
            {
                player->ModifyMoney(static_cast<int32>(wager.amount));
                CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
                player->SaveGoldToDB(trans);
                CharacterDatabase.CommitTransaction(trans);
            }
            else
                CharacterDatabase.DirectExecute("UPDATE characters SET money = LEAST(money + {}, {}) WHERE guid = {}",
                                                wager.amount, MAX_MONEY_AMOUNT, guid);
            break;
        case WAGER_ITEM:
            sBattlemonMgr->BagAdd(guid, wager.item, wager.amount);
            break;
        case WAGER_POKEMON:
            // A won Pokemon lands in the winner's boxes.
            CharacterDatabase.DirectExecute("UPDATE battlemon_owned SET guid = {}, box = 0 WHERE id = {} AND guid = 0",
                                            guid, wager.ownedId);
            break;
        default:
            break;
    }
    if (player && wager.kind != WAGER_GOLD)
        sBattlemonMgr->SyncCollection(player);
}

void BattlemonBattles::SettleStakes(Duel const& duel, int winner)
{
    for (uint8 side = 0; side < 2; ++side)
    {
        Wager const& w = duel.stakes[side];
        if (!w.kind)
            continue;
        ObjectGuid const to = winner < 0 ? duel.players[side] : duel.players[winner];
        PayStake(to, w);
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_wager_stake WHERE duel_id = {} AND side = {}", duel.id, side);
    }
    for (uint8 side = 0; side < 2; ++side)
    {
        Player* player = ObjectAccessor::FindPlayer(duel.players[side]);
        std::string const both = DescribeWager(duel.stakes[0]) + " and " + DescribeWager(duel.stakes[1]);
        Send(player, "NOTICE\t" + (winner < 0 ? "The stakes went back to their owners."
                                              : winner == side ? "You won the wager: " + both + "!"
                                                               : "You lost the wager."));
    }
}

void BattlemonBattles::RefundStakes()
{
    QueryResult result = CharacterDatabase.Query(
        "SELECT duel_id, side, guid, kind, amount, owned_id, item FROM battlemon_wager_stake");
    if (!result)
        return;
    uint32 count = 0;
    do
    {
        Field* f = result->Fetch();
        Wager w;
        w.kind = f[3].Get<uint8>();
        w.amount = f[4].Get<uint32>();
        w.ownedId = f[5].Get<uint32>();
        w.item = f[6].Get<std::string>();
        PayStake(ObjectGuid::Create<HighGuid::Player>(f[2].Get<uint32>()), w);
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_wager_stake WHERE duel_id = {} AND side = {}",
                                        f[0].Get<uint32>(), f[1].Get<uint32>());
        ++count;
    } while (result->NextRow());
    LOG_INFO("module", "Battlemon: returned {} wager stake(s) left in escrow by the last shutdown.", count);
}

void BattlemonBattles::Challenge(Player* player, bool doubles, Wager const& wager, Player* named, bool ranked)
{
    if (IsPlaybackBusy(player->GetGUID()))
        return;
    Player* target = named ? named : ObjectAccessor::FindPlayer(player->GetTarget());
    if (!_duelsEnabled || !target || target == player || !Near(player, target)
        || IsReserved(player->GetGUID()) || IsReserved(target->GetGUID())
        || sBattlemonMgr->HasActiveEncounter(player) || sBattlemonMgr->HasActiveEncounter(target)
        || sBattlemonMgr->HasRemoteSession(player)
        || sBattlemonMgr->HasRemoteSession(target))
    {
        Send(player, "ERROR\tSelect an available nearby player or playerbot outside combat.");
        return;
    }
    std::string why;
    if (wager.kind && (IsBot(target) || !CanStake(player, wager, why)))
    {
        Send(player, "ERROR\t" + (why.empty() ? std::string("Playerbots don't take wagers.") : why));
        return;
    }
    if (ranked && IsBot(target))
    {
        Send(player, "ERROR\tRanked battles are between two players.");
        return;
    }
    if (IsBot(target))
    {
        if (_botsEnabled)
            Begin(player, target, doubles, {});
        else
            Send(player, "ERROR\tPlayerbot duels are disabled.");
        return;
    }
    for (auto const& pending : _invites)
        if (pending.second.from == player->GetGUID())
        {
            Send(player, "ERROR\tWait for your pending invitation to expire or be answered.");
            return;
        }
    if (_invites.count(target->GetGUID()))
    {
        Send(player, "ERROR\tThat player already has a pending invitation.");
        return;
    }
    _invites[target->GetGUID()] = {player->GetGUID(), Now() + _inviteSeconds * 1000, doubles, wager, ranked};
    // INVITE <name> <SINGLES|DOUBLES> [<GOLD|PINK|ITEM|RANKED> <what they put up>]
    Send(target, "INVITE\t" + player->GetName() + (doubles ? "\tDOUBLES" : "\tSINGLES")
        + (ranked ? std::string("\tRANKED\tlevel 50") : "")
        + (wager.kind ? "\t" + std::string(wager.kind == WAGER_GOLD ? "GOLD" : wager.kind == WAGER_POKEMON ? "PINK" : "ITEM")
            + "\t" + DescribeWager(wager) : ""));
    Send(player, "NOTICE\tDuel invitation sent to " + target->GetName() + ".");
}

void BattlemonBattles::ChallengeTower(Player* player, Creature* opponent)
{
    if (!player || !opponent)
        return;
    std::lock_guard<std::mutex> guard(_queueMutex);
    if (_inputs.size() < 4096)
    {
        Input input;
        input.player = player->GetGUID();
        input.trainer = opponent->GetGUID();
        input.tower = true;
        _inputs.push_back(input);
    }
}

void BattlemonBattles::BeginTower(Player* player, Creature* opponent)
{
    if (!_enabled || !_duelsEnabled || !Eligible(player) || !opponent || !opponent->IsAlive()
        || IsReserved(player->GetGUID()) || IsPlaybackBusy(player->GetGUID())
        || sBattlemonMgr->HasActiveEncounter(player) || sBattlemonMgr->HasRemoteSession(player))
    {
        Send(player, "ERROR\tThe Battle Tower can't start a battle right now. Stay here, out of combat.");
        if (opponent)
            opponent->DespawnOrUnsummon(1000ms);
        return;
    }
    Duel duel;
    duel.id = _nextId++;
    duel.players[0] = player->GetGUID();
    duel.trainer = opponent->GetGUID();
    duel.trainerEntry = opponent->GetEntry();
    duel.trainerName = opponent->GetName();
    duel.bots[1] = true;
    duel.tower = true;
    duel.teams[0] = sBattlemonMgr->BuildDuelParty(player, 3);
    if (duel.teams[0].size() < 3)
    {
        Send(player, "ERROR\tThe Battle Tower needs three Pokemon in your party able to fight.");
        opponent->DespawnOrUnsummon(1000ms);
        return;
    }
    for (BattlemonBattler& member : duel.teams[0])
        sBattlemonMgr->FlattenLevel(member, 50);
    duel.teams[1] = sBattlemonMgr->BuildFuzzTeam(3, 50);
    if (duel.teams[1].empty())
    {
        opponent->DespawnOrUnsummon(1000ms);
        return;
    }
    duel.deadline = Now() + _turnSeconds * 1000;
    duel.botAt = Now() + _botThinkMs;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        _reserved.insert(player->GetGUID());
    }
    _byPlayer[player->GetGUID()] = duel.id;
    _duels.emplace(duel.id, std::move(duel));
    Duel& stored = _duels.at(_byPlayer.at(player->GetGUID()));
    for (uint8 s = 0; s < 2; ++s)
        for (BattlemonBattler& member : stored.teams[s])
            member.side = s;
    BmCtx context{nullptr, sBattlemonMgr, &stored.field, false};
    context.teams[0] = &stored.teams[0];
    context.teams[1] = &stored.teams[1];
    context.output = [this, &stored](std::string const& text) { Broadcast(stored, "LOG\t" + text); };
    // No TRAINER flag: the bag stays shut, as in the games' Battle Tower.
    Send(player, "START\tDUEL\t" + stored.trainerName);
    BmOnSwitchIn(context, stored.teams[0][0], stored.teams[1][0]);
    BmOnSwitchIn(context, stored.teams[1][0], stored.teams[0][0]);
    Publish(stored);
}

void BattlemonBattles::ChallengeTrainer(Player* player, Creature* trainer, bool doubles)
{
    if (!player || !trainer)
        return;
    std::lock_guard<std::mutex> guard(_queueMutex);
    if (_inputs.size() < 4096)
        _inputs.push_back({player->GetGUID(), "", false, false, false, trainer->GetGUID(), doubles});
}

bool BattlemonBattles::StartWildDoubles(Player* player, std::vector<BattlemonBattler> const& foes, ObjectGuid source,
                                        bool skipCooldown)
{
    if (!_enabled || !player || foes.size() < 2 || IsReserved(player->GetGUID()))
        return false;
    std::lock_guard<std::mutex> guard(_queueMutex);
    if (_inputs.size() >= 4096 || _wildPending.count(player->GetGUID()))
        return false;
    _wildPending[player->GetGUID()] = {foes, source, skipCooldown};
    Input input;
    input.player = player->GetGUID();
    input.wild = true;
    _inputs.push_back(input);
    return true;
}

void BattlemonBattles::BeginWild(Player* player)
{
    WildPending pending;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        auto it = _wildPending.find(player->GetGUID());
        if (it == _wildPending.end())
            return;
        pending = std::move(it->second);
        _wildPending.erase(it);
    }
    Duel duel;
    duel.id = _nextId++;
    duel.players[0] = player->GetGUID();
    duel.bots[1] = true;
    duel.wild = true;
    duel.doubles = true;
    duel.wildSource = pending.source;
    duel.wildSkipCooldown = pending.skipCooldown;
    duel.trainerName = "Wild Pokemon";
    duel.teams[0] = sBattlemonMgr->BuildDuelParty(player, _teamSize);
    duel.teams[1] = std::move(pending.foes);
    if (!Eligible(player) || IsReserved(player->GetGUID()) || sBattlemonMgr->HasActiveEncounter(player)
        || duel.teams[0].size() < 2)
    {
        // Nothing has been paid or started: give the world Pokemon back.
        sBattlemonMgr->OnWildDoublesResult(player, -1, duel.teams[0], {}, pending.source, true);
        Send(player, "ERROR\tThe wild Pokemon got away.");
        return;
    }
    duel.deadline = Now() + _turnSeconds * 1000;
    duel.botAt = Now() + _botThinkMs;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        _reserved.insert(player->GetGUID());
    }
    uint64 const id = duel.id;
    _byPlayer[player->GetGUID()] = id;
    Duel& stored = _duels.emplace(id, std::move(duel)).first->second;
    for (uint8 s = 0; s < 2; ++s)
        for (BattlemonBattler& member : stored.teams[s])
            member.side = s;
    Send(player, "START\tDUEL\t" + stored.trainerName);
    Broadcast(stored, "LOG\tA wild " + stored.teams[1][0].name + " and a wild " + stored.teams[1][1].name
                          + " appeared!");
    {
        BmCtx context{nullptr, sBattlemonMgr, &stored.field, false};
        context.teams[0] = &stored.teams[0];
        context.teams[1] = &stored.teams[1];
        context.output = [this, &stored](std::string const& text) { Broadcast(stored, "LOG\t" + text); };
        sBattlemonMgr->CarryOverworldWeather(context, player);
    }
    for (BattlemonBattler const& foe : stored.teams[1])
        sBattlemonMgr->MarkSeen(player->GetGUID().GetCounter(), foe.speciesId);
    StartDoubles(stored);
}

bool BattlemonBattles::DuelValid(Duel const& duel) const
{
    if (duel.sim)
        return true;
    Player* player = ObjectAccessor::FindPlayer(duel.players[0]);
    if (duel.wild)
        return Eligible(player);
    if (duel.trainer.IsEmpty())
        return Near(player, ObjectAccessor::FindPlayer(duel.players[1]));
    if (!Eligible(player))
        return false;
    Creature* trainer = player->GetMap()->GetCreature(duel.trainer);
    // The player enters a private battle phase; the public trainer stays in its original phase.
    return trainer && trainer->IsAlive() && !trainer->IsInCombat()
        && trainer->GetEntry() == duel.trainerEntry && player->GetDistance(trainer) <= _distance;
}

void BattlemonBattles::BeginTrainer(Player* player, Creature* trainer, bool doubles)
{
    if (!_enabled || !_duelsEnabled || !sBattlemonMgr->ShouldHandle(player) || !Eligible(player)
        || !trainer || !trainer->IsAlive() || trainer->IsInCombat()
        || !sBattlemonMgr->IsTrainer(trainer->GetEntry()) || !player->InSamePhase(trainer)
        || !player->IsWithinDistInMap(trainer, INTERACTION_DISTANCE) || !player->IsWithinLOSInMap(trainer)
        || IsReserved(player->GetGUID()) || IsPlaybackBusy(player->GetGUID())
        || sBattlemonMgr->HasActiveEncounter(player) || sBattlemonMgr->HasRemoteSession(player))
    {
        Send(player, "ERROR\tThe trainer is unavailable. Remain nearby and outside combat.");
        return;
    }
    if (doubles && sBattlemonMgr->SinglesOnly(trainer->GetEntry()))
    {
        Send(player, "ERROR\tGym Leaders and the League only accept single battles.");
        return;
    }
    std::string why;
    if (!sBattlemonMgr->CanChallenge(player, trainer, why))
    {
        Send(player, "ERROR\t" + why);
        return;
    }
    Duel duel;
    duel.id = _nextId++;
    duel.players[0] = player->GetGUID();
    duel.trainer = trainer->GetGUID();
    duel.trainerEntry = trainer->GetEntry();
    duel.trainerSpawn = trainer->GetSpawnId();
    duel.trainerName = trainer->GetName();
    duel.bots[1] = true;
    duel.teams[0] = sBattlemonMgr->BuildDuelParty(player, _teamSize);
    if (duel.teams[0].empty())
    {
        Send(player, "ERROR\tYou need a conscious Pokemon within your profession's level limit.");
        return;
    }
    // A League run carries damage and fainting from one battle to the next.
    if (!sBattlemonMgr->PrepareLeagueTeam(player, trainer->GetEntry(), duel.teams[0], why))
    {
        Send(player, "ERROR\t" + why);
        return;
    }
    uint32 total = 0;
    for (BattlemonBattler const& member : duel.teams[0])
        total += member.level;
    uint32 const count = static_cast<uint32>(duel.teams[0].size());
    uint32 const level = (total + count / 2) / count;
    duel.teams[1] = sBattlemonMgr->BuildTrainerTeam(player, trainer, level, _teamSize);
    if (duel.teams[1].empty())
    {
        Send(player, "ERROR\tThis trainer's Pokemon roster is missing from the installed catalog.");
        return;
    }
    if (doubles)
    {
        if (duel.teams[0].size() < 2 || duel.teams[1].size() < 2)
        {
            Send(player, "ERROR\tA double battle needs at least two conscious Pokemon on each side.");
            return;
        }
        duel.doubles = true;
    }
    duel.deadline = Now() + _turnSeconds * 1000;
    duel.botAt = Now() + _botThinkMs;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        _reserved.insert(player->GetGUID());
    }
    _byPlayer[player->GetGUID()] = duel.id;
    _duels.emplace(duel.id, std::move(duel));
    Duel& stored = _duels.at(_byPlayer.at(player->GetGUID()));
    for (uint8 s = 0; s < 2; ++s)
        for (BattlemonBattler& member : stored.teams[s])
            member.side = s;
    BmCtx context{nullptr, sBattlemonMgr, &stored.field, false};
    context.teams[0] = &stored.teams[0];
    context.teams[1] = &stored.teams[1];
    context.output = [this, &stored](std::string const& text) { Broadcast(stored, "LOG\t" + text); };
    // TRAINER: the bag is open, as in the games.
    Send(player, "START\tDUEL\t" + stored.trainerName + "\tTRAINER");
    sBattlemonMgr->CarryOverworldWeather(context, player);
    for (BattlemonBattler const& foe : stored.teams[1])
        sBattlemonMgr->MarkSeen(player->GetGUID().GetCounter(), foe.speciesId); // the Dex and Trainer Card "seen"
    if (stored.doubles)
    {
        StartDoubles(stored);
        return;
    }
    BmOnSwitchIn(context, stored.teams[0][0], stored.teams[1][0]);
    BmOnSwitchIn(context, stored.teams[1][0], stored.teams[0][0]);
    Publish(stored);
}

void BattlemonBattles::Begin(Player* a, Player* b, bool doubles, std::array<Wager, 2> const& stakes, bool ranked)
{
    if ((a && IsPlaybackBusy(a->GetGUID())) || (b && IsPlaybackBusy(b->GetGUID())))
        return;
    if (!Near(a, b) || IsReserved(a->GetGUID()) || IsReserved(b->GetGUID())
        || sBattlemonMgr->HasActiveEncounter(a) || sBattlemonMgr->HasActiveEncounter(b)
        || sBattlemonMgr->HasRemoteSession(a)
        || sBattlemonMgr->HasRemoteSession(b))
    {
        Send(a, "ERROR\tBoth players must remain nearby and available.");
        Send(b, "ERROR\tThe duel could not start.");
        return;
    }
    Duel duel;
    duel.id = _nextId++;
    duel.players = {a->GetGUID(), b->GetGUID()};
    duel.bots = {IsBot(a), IsBot(b)};
    duel.teams[0] = sBattlemonMgr->BuildDuelParty(a, _teamSize);
    if (duel.bots[1] && _generateBots && !duel.teams[0].empty())
    {
        uint32 totalLevel = 0;
        for (BattlemonBattler const& member : duel.teams[0])
            totalLevel += std::clamp(member.level, 1u, 100u);
        uint32 const members = static_cast<uint32>(duel.teams[0].size());
        uint32 const average = (totalLevel + members / 2) / members;
        duel.teams[1] = sBattlemonMgr->BuildGeneratedTeam(average, a->GetLevel(), _teamSize);
    }
    else
        duel.teams[1] = sBattlemonMgr->BuildDuelParty(b, _teamSize);
    if (doubles && duel.bots[1] && _generateBots && !duel.teams[1].empty() && duel.teams[1].size() < 2)
    {
        // A generated bot team can be a single Pokemon; a double battle needs a second one.
        std::vector<BattlemonBattler> extra = sBattlemonMgr->BuildGeneratedTeam(duel.teams[1][0].level, a->GetLevel(), _teamSize);
        for (BattlemonBattler& member : extra)
            if (duel.teams[1].size() < _teamSize && member.speciesId != duel.teams[1][0].speciesId)
                duel.teams[1].push_back(std::move(member));
    }
    if (duel.teams[0].empty() || duel.teams[1].empty())
    {
        Send(a, "ERROR\tBoth sides need at least one conscious Pokemon in their party.");
        Send(b, "ERROR\tBoth sides need at least one conscious Pokemon in their party.");
        return;
    }
    if (doubles)
    {
        if (duel.teams[0].size() < 2 || duel.teams[1].size() < 2)
        {
            Send(a, "ERROR\tA double battle needs at least two conscious Pokemon on each side.");
            Send(b, "ERROR\tA double battle needs at least two conscious Pokemon on each side.");
            return;
        }
        duel.doubles = true;
    }
    if (ranked)
    {
        // The ladder: both teams at level 50, and no two Pokemon of one species on a team (Species Clause).
        for (uint8 side = 0; side < 2; ++side)
        {
            std::set<uint32> species;
            for (BattlemonBattler& member : duel.teams[side])
            {
                if (!species.insert(member.speciesId).second)
                {
                    Send(a, "ERROR\tRanked battles use the Species Clause: one Pokemon of each species per team.");
                    Send(b, "ERROR\tRanked battles use the Species Clause: one Pokemon of each species per team.");
                    return;
                }
                sBattlemonMgr->FlattenLevel(member, 50);
            }
        }
        duel.ranked = true;
    }
    if (stakes[0].kind && !TakeStakes(duel, stakes))
        return;
    uint64 const ready = std::max(Now(), PlaybackAt(duel.players[0]));
    duel.deadline = ready + _turnSeconds * 1000;
    duel.botAt = ready + _botThinkMs;
#ifdef MOD_PLAYERBOTS
    for (Player* participant : {a, b})
        if (IsBot(participant))
            if (PlayerbotAI* ai = GET_PLAYERBOT_AI(participant))
            {
                participant->GetMotionMaster()->Clear();
                participant->StopMoving();
                ai->SetNextCheckDelay(2000);
            }
#endif
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        for (ObjectGuid guid : duel.players)
            _reserved.insert(guid);
    }
    for (ObjectGuid guid : duel.players)
    {
        _byPlayer[guid] = duel.id;
    }
    for (auto pending = _invites.begin(); pending != _invites.end();)
    {
        if (_byPlayer.count(pending->first) || _byPlayer.count(pending->second.from))
        {
            Send(ObjectAccessor::FindPlayer(pending->first), "INVITECLOSE");
            pending = _invites.erase(pending);
        }
        else
            ++pending;
    }
    _duels.emplace(duel.id, std::move(duel));
    Duel& stored = _duels.at(_byPlayer.at(a->GetGUID()));
    for (uint8 s = 0; s < 2; ++s)
        for (BattlemonBattler& member : stored.teams[s])
            member.side = s;
    BmCtx context{nullptr, sBattlemonMgr, &stored.field, false};
    context.teams[0] = &stored.teams[0];
    context.teams[1] = &stored.teams[1];
    context.output = [this, &stored](std::string const& text) { Broadcast(stored, "LOG\t" + text); };
    Send(a, "START\tDUEL\t" + b->GetName());
    Send(b, "START\tDUEL\t" + a->GetName());
    sBattlemonMgr->CarryOverworldWeather(context, a);
    if (stored.doubles)
    {
        StartDoubles(stored);
        return;
    }
    BmOnSwitchIn(context, stored.teams[0][0], stored.teams[1][0]);
    BmOnSwitchIn(context, stored.teams[1][0], stored.teams[0][0]);
    Publish(stored);
}

int BattlemonBattles::Bench(Duel const& duel, uint8 side) const
{
    for (uint8 i = 0; i < duel.teams[side].size(); ++i)
        if (i != duel.active[side] && duel.teams[side][i].hp > 0 && !duel.teams[side][i].fainted)
            return i;
    return -1;
}

bool BattlemonBattles::OfferShift(Duel& duel, int replacement)
{
    // Trainer singles only, the player's own Pokemon standing, someone to switch to, and Shift chosen in Options.
    if (duel.shiftAsked || duel.sim || duel.wild || duel.doubles || duel.trainer.IsEmpty() || duel.bots[0]
        || duel.forced[0] || Bench(duel, 0) < 0 || sBattlemonMgr->GetOption(duel.players[0].GetCounter(), "battlestyle") != 1)
        return false;
    Player* player = ObjectAccessor::FindPlayer(duel.players[0]);
    if (!player)
        return false;
    duel.shiftNext = static_cast<int8>(replacement);
    duel.shiftAsked = true;
    std::string const next = duel.teams[1][replacement].name;
    Broadcast(duel, "LOG\t" + duel.trainerName + " is about to send in " + next + ".");
    Send(player, Acore::StringFormat("SHIFT\t{}\t{}\t{}", duel.revision, duel.trainerName, next));
    duel.deadline = Now() + _turnSeconds * 1000;
    Publish(duel); // the turn clock, with the SHIFT phase
    return true;
}

void BattlemonBattles::FinishShift(Duel& duel, int playerIndex)
{
    int const next = duel.shiftNext;
    duel.shiftNext = -1;
    if (playerIndex >= 0)
        Switch(duel, 0, static_cast<uint8>(playerIndex));
    if (next >= 0 && duel.forced[1])
        SubmitSide(duel, 1, duel.revision, {ActionKind::Switch, static_cast<uint8>(next)});
    else
        Publish(duel);
}

void BattlemonBattles::Switch(Duel& duel, uint8 side, uint8 index)
{
    BmOnSwitchOut(duel.teams[side][duel.active[side]]);
    duel.active[side] = index;
    duel.forced[side] = false;
    if (side == 1)
        duel.shiftAsked = false;
    BmCtx context{nullptr, sBattlemonMgr, &duel.field, false};
    context.teams[0] = &duel.teams[0];
    context.teams[1] = &duel.teams[1];
    context.output = [this, &duel](std::string const& text) { Broadcast(duel, "LOG\t" + text); };
    BattlemonBattler& incoming = duel.teams[side][index];
    Broadcast(duel, "LOG\tGo, " + incoming.name + "!");
    BmOnSwitchIn(context, incoming, duel.teams[1 - side][duel.active[1 - side]]);
    BmApplyBaton(context, duel.baton[side], incoming);
}

void BattlemonBattles::Submit(Player* player, uint32 revision, Action action)
{
    auto const it = _byPlayer.find(player->GetGUID());
    if (it == _byPlayer.end())
        return;
    Duel& duel = _duels.at(it->second);
    SubmitSide(duel, duel.players[0] == player->GetGUID() ? 0 : 1, revision, action);
}

void BattlemonBattles::SubmitSide(Duel& duel, uint8 side, uint32 revision, Action action)
{
    Player* player = ObjectAccessor::FindPlayer(duel.players[side]);
    if (IsPlaybackBusy(duel.players[0]) || (player && IsPlaybackBusy(player->GetGUID())))
        return;
    if (Now() >= duel.deadline)
    {
        Send(player, "ERROR\tThe turn deadline has passed.");
        return;
    }
    if (!DuelValid(duel))
    {
        Finish(duel.id, -1, "Duelists must remain nearby and outside WoW combat.");
        return;
    }
    BattlemonBattler const& active = duel.teams[side][duel.active[side]];
    if (revision != duel.revision || duel.actions[side].kind != ActionKind::None)
    {
        Send(player, "ERROR\tThat turn has already changed. Waiting for the current state.");
        Publish(duel);
        return;
    }
    if (duel.shiftNext >= 0 && side == 0)
    {
        // The answer to a Shift offer: a switch now, free, before the trainer's next Pokemon comes in.
        if (action.kind != ActionKind::Switch || action.index >= duel.teams[0].size() || action.index == duel.active[0]
            || duel.teams[0][action.index].hp <= 0 || duel.teams[0][action.index].fainted)
        {
            Send(player, "ERROR\tChoose a conscious Pokemon to switch in, or keep the one out there.");
            return;
        }
        FinishShift(duel, action.index);
        return;
    }
    bool const replacing = duel.forced[0] || duel.forced[1];
    if (replacing && (!duel.forced[side] || action.kind != ActionKind::Switch))
    {
        Send(player, "ERROR\tChoose a conscious replacement before the next round.");
        return;
    }
    if (action.kind == ActionKind::Switch)
    {
        if (action.index >= duel.teams[side].size() || action.index == duel.active[side]
            || duel.teams[side][action.index].hp <= 0 || duel.teams[side][action.index].fainted)
        {
            Send(player, "ERROR\tThat Pokemon cannot switch in.");
            return;
        }
        if (replacing)
        {
            Switch(duel, side, action.index);
            // Entry hazards can knock the replacement out at once: it needs replacing in turn, or the side has lost.
            BattlemonBattler& incoming = duel.teams[side][duel.active[side]];
            if (incoming.hp <= 0 || incoming.fainted)
            {
                incoming.fainted = true;
                duel.forced[side] = Bench(duel, side) >= 0;
                if (!duel.forced[side])
                {
                    Publish(duel);
                    Finish(duel.id, 1 - side, "Battle finished.");
                    return;
                }
            }
            ++duel.revision;
            duel.deadline = Now() + _turnSeconds * 1000;
            duel.botAt = Now() + _botThinkMs;
            Publish(duel);
            return;
        }
        // A switch by choice can be blocked by a trap (Mean Look, binding, Shadow Tag...).
        std::string why;
        if (active.hp > 0 && !active.fainted
            && !BmCanSwitch(active, {&duel.teams[1 - side][duel.active[1 - side]]}, &why))
        {
            Send(player, "ERROR\t" + why);
            return;
        }
    }
    else if (active.hp <= 0 || active.fainted)
        return;
    else if (action.kind == ActionKind::Move)
    {
        if (action.index >= active.moves.size() || !active.moves[action.index].def
            || (!active.charging && !active.mustRecharge && active.moves[action.index].pp <= 0))
        {
            Send(player, "ERROR\tThat move has no PP or is unavailable.");
            return;
        }
        if (!BmMoveAllowed(active, active.moves[action.index]))
        {
            Send(player, "ERROR\tLocked into " + active.choiceMove + " by its Choice item.");
            return;
        }
    }
    else if (action.kind == ActionKind::Struggle)
    {
        if (std::any_of(active.moves.begin(), active.moves.end(), [](BattlemonSlot const& move)
            { return move.def && move.pp > 0; }))
        {
            Send(player, "ERROR\tUse an available move before Struggle.");
            return;
        }
    }
    else if (action.kind == ActionKind::Item)
    {
        // As in the games: the bag is open against a trainer, never in a battle against another player.
        if (duel.trainer.IsEmpty() || duel.doubles || side != 0 || !player
            || action.index >= duel.teams[side].size())
        {
            Send(player, "ERROR\tItems can't be used in this battle.");
            return;
        }
        BmCtx check{nullptr, sBattlemonMgr, &duel.field, false};
        BattlemonBattler copy = active;
        BattlemonBattler target = duel.teams[side][action.index];
        std::string const why = sBattlemonMgr->BattleItem(player, player->GetGUID().GetCounter(), action.item, copy,
            action.index == duel.active[side] ? &copy : &target, check, false, [](std::string const&) {});
        if (!why.empty())
        {
            Send(player, "ERROR\t" + why);
            return;
        }
    }
    else
        return;
    duel.actions[side] = action;
    duel.teams[side][duel.active[side]].megaWanted = action.mega && action.kind == ActionKind::Move
        && player && sBattlemonMgr->HasKeyStone(player->GetGUID().GetCounter());
    Send(player, "WAIT");
    if (duel.actions[0].kind != ActionKind::None && duel.actions[1].kind != ActionKind::None)
        Resolve(duel);
}

void BattlemonBattles::Resolve(Duel& duel)
{
    {
        BmCtx start{nullptr, sBattlemonMgr, &duel.field, false};
        start.teams[0] = &duel.teams[0];
        start.teams[1] = &duel.teams[1];
        start.output = [this, &duel](std::string const& text) { Broadcast(duel, "LOG\t" + text); };
        for (uint8 side = 0; side < 2; ++side)
        {
            Action const action = duel.actions[side];
            BattlemonBattler& battler = duel.teams[side][duel.active[side]];
            BattlemonMoveDef const* def = action.kind == ActionKind::Move ? battler.moves[action.index].def
                : action.kind == ActionKind::Struggle ? sBattlemonMgr->GetMove("STRUGGLE") : nullptr;
            BmRoundStart(start, battler, def, &duel.teams[1 - side][duel.active[1 - side]]);
        }
    }
    auto priority = [&duel](uint8 side)
    {
        Action const action = duel.actions[side];
        if (action.kind == ActionKind::Switch || action.kind == ActionKind::Item)
            return 100; // switching and items come before any move
        BattlemonBattler const& battler = duel.teams[side][duel.active[side]];
        if (battler.charging)
            if (BattlemonMoveDef const* move = sBattlemonMgr->GetMove(battler.chargeMove))
                return BmMovePriority(battler, *move, duel.field);
        return action.kind == ActionKind::Move ? BmMovePriority(battler, *battler.moves[action.index].def, duel.field) : 0;
    };
    int32 const priorityA = priority(0);
    int32 const priorityB = priority(1);
    uint32 const speedA = BmOrderSpeed(duel.teams[0][duel.active[0]], duel.field);
    uint32 const speedB = BmOrderSpeed(duel.teams[1][duel.active[1]], duel.field);
    uint8 const first = priorityA > priorityB || (priorityA == priorityB
        && (speedA > speedB || (speedA == speedB && urand(0, 1)))) ? 0 : 1;
    BmCtx context{nullptr, sBattlemonMgr, &duel.field, false};
    context.teams[0] = &duel.teams[0];
    context.teams[1] = &duel.teams[1];
    context.output = [this, &duel](std::string const& text) { Broadcast(duel, "LOG\t" + text); };
    // A side whose Pokemon was forced out (Roar, Dragon Tail) or already struck with Pursuit has no action left.
    std::array<bool, 2> spent = {};
    for (uint8 step = 0; step < 2; ++step)
    {
        uint8 const side = step == 0 ? first : 1 - first;
        Action const action = duel.actions[side];
        if (spent[side])
            continue;
        if (action.kind == ActionKind::Switch)
        {
            // Pursuit catches the Pokemon on its way out, at double power, before the switch.
            uint8 const other = 1 - side;
            Action const chase = duel.actions[other];
            BattlemonBattler& leaving = duel.teams[side][duel.active[side]];
            BattlemonBattler& hunter = duel.teams[other][duel.active[other]];
            if (chase.kind == ActionKind::Move && !spent[other] && hunter.hp > 0 && !hunter.fainted
                && chase.index < hunter.moves.size() && hunter.moves[chase.index].def
                && hunter.moves[chase.index].def->functionCode == "PursueSwitchingFoe" && leaving.hp > 0)
            {
                context.pursuit = true;
                BmRunSingleAction(context, hunter, leaving, &hunter.moves[chase.index], other == 0);
                context.pursuit = false;
                spent[other] = true;
            }
            Switch(duel, side, action.index);
            continue;
        }
        if (action.kind == ActionKind::Item)
        {
            Player* user = ObjectAccessor::FindPlayer(duel.players[side]);
            if (user && action.index < duel.teams[side].size())
            {
                BattlemonBattler& out = duel.teams[side][duel.active[side]];
                std::string const why = sBattlemonMgr->BattleItem(user, user->GetGUID().GetCounter(), action.item,
                    out, &duel.teams[side][action.index], context, true, context.output);
                if (!why.empty())
                    Broadcast(duel, "LOG\t" + why); // the bag changed since it was chosen; the turn is still spent
            }
            for (uint8 viewer = 0; viewer < 2; ++viewer)
                for (uint8 relative = 0; relative < 2; ++relative)
                {
                    uint8 const index = relative == 0 ? viewer : 1 - viewer;
                    Send(ObjectAccessor::FindPlayer(duel.players[viewer]), sBattlemonMgr->FormatBattlerState(
                        duel.teams[index][duel.active[index]], relative == 0 ? 'P' : 'E').substr(3));
                }
            continue;
        }
        BattlemonBattler& actor = duel.teams[side][duel.active[side]];
        BattlemonBattler& target = duel.teams[1 - side][duel.active[1 - side]];
        if (actor.fainted || actor.hp <= 0 || target.fainted || target.hp <= 0)
            continue;
        context.uturn = false;
        BattlemonSlot struggle;
        BattlemonMoveDef fallback;
        BattlemonSlot* move = nullptr;
        if (action.kind == ActionKind::Move)
            move = &actor.moves[action.index];
        else
        {
            struggle.def = sBattlemonMgr->GetMove("STRUGGLE");
            if (!struggle.def)
            {
                fallback.internalName = "STRUGGLE";
                fallback.name = "Struggle";
                fallback.type = "NORMAL";
                fallback.category = "Physical";
                fallback.power = 50;
                fallback.accuracy = 100;
                fallback.functionCode = "RecoilQuarterOfDamageDealt";
                struggle.def = &fallback;
            }
            move = &struggle;
        }
        context.animation = [this, &duel, owner = duel.players[0]](bool playerSide, std::string const& moveName)
        {
            Animate(owner, playerSide ? 0 : 1, playerSide ? 1 : 0, moveName);
            auto scene = _scenes.find(owner);
            uint64 const until = scene == _scenes.end() ? Now() : scene->second.animationAt;
            for (ObjectGuid participant : duel.players)
                SetPlayback(participant, until);
        };
        BmRunSingleAction(context, actor, target, move, side == 0);
        for (uint8 viewer = 0; viewer < 2; ++viewer)
            for (uint8 relative = 0; relative < 2; ++relative)
            {
                uint8 const index = relative == 0 ? viewer : 1 - viewer;
                Send(ObjectAccessor::FindPlayer(duel.players[viewer]), sBattlemonMgr->FormatBattlerState(
                    duel.teams[index][duel.active[index]], relative == 0 ? 'P' : 'E').substr(3));
            }
        if (context.uturn && actor.hp > 0 && Bench(duel, side) >= 0)
        {
            duel.forced[side] = true;
            if (context.batonPass)
                duel.baton[side] = BmCaptureBaton(actor);
        }
        // Roar, Whirlwind, Dragon Tail, Circle Throw: the foe is replaced by a random team member at once, and the
        // newcomer does not take the turn chosen for the one it replaced.
        if (context.dragged && context.dragged->hp > 0 && !context.dragged->fainted)
        {
            uint8 const foe = 1 - side;
            std::vector<uint8> bench;
            for (uint8 i = 0; i < duel.teams[foe].size(); ++i)
                if (i != duel.active[foe] && duel.teams[foe][i].hp > 0 && !duel.teams[foe][i].fainted)
                    bench.push_back(i);
            if (bench.empty())
            {
                if (move->def && move->def->power <= 0)
                    Broadcast(duel, "LOG\tBut it failed!");
            }
            else
            {
                Broadcast(duel, "LOG\t" + context.dragged->name + " was dragged out!");
                Switch(duel, foe, bench[urand(0, static_cast<uint32>(bench.size() - 1))]);
                spent[foe] = true;
            }
        }
        context.dragged = nullptr;
        context.batonPass = false;
        context.teleport = false;
    }
    BattlemonBattler& a = duel.teams[0][duel.active[0]];
    BattlemonBattler& b = duel.teams[1][duel.active[1]];
    // Clear one-turn effects and process the survivor even when its opponent fainted.
    BmEndOfRound(context, a, b);
    std::array<bool, 2> defeated = {};
    for (uint8 side = 0; side < 2; ++side)
    {
        BattlemonBattler& active = duel.teams[side][duel.active[side]];
        if (active.hp <= 0 || active.fainted)
        {
            active.fainted = true;
            duel.forced[side] = Bench(duel, side) >= 0;
            defeated[side] = !duel.forced[side];
        }
    }
    if (defeated[0] || defeated[1])
    {
        Publish(duel);
        Finish(duel.id, defeated[0] && defeated[1] ? -1 : (defeated[0] ? 1 : 0), "Battle finished.");
        return;
    }
    duel.actions = {};
    ++duel.revision;
    uint64 const ready = std::max(Now(), PlaybackAt(duel.players[0]));
    duel.deadline = ready + _turnSeconds * 1000;
    duel.botAt = ready + _botThinkMs;
    Publish(duel);
}

void BattlemonBattles::Publish(Duel& duel)
{
    if (duel.doubles)
    {
        PublishDoubles(duel);
        return;
    }
    for (uint8 side = 0; side < 2; ++side)
    {
        Player* player = ObjectAccessor::FindPlayer(duel.players[side]);
        if (!player || IsBot(player))
            continue;
        for (uint8 relative = 0; relative < 2; ++relative)
        {
            uint8 const index = relative == 0 ? side : 1 - side;
            BattlemonBattler const& active = duel.teams[index][duel.active[index]];
            std::string const encoded = sBattlemonMgr->FormatBattlerState(active, relative == 0 ? 'P' : 'E');
            Send(player, encoded.substr(3));
            Send(player, std::string("AIL\t") + (relative == 0 ? "P\t" : "E\t") + BmStatusCode(active.status));
        }
        Send(player, "TEAMCLEAR");
        for (uint8 i = 0; i < duel.teams[side].size(); ++i)
        {
            BattlemonBattler const& battler = duel.teams[side][i];
            Send(player, Acore::StringFormat("TEAM\t{}\t{}\t{}\t{}\t{}\t{}", i + 1, battler.name,
                battler.level, battler.hp, battler.maxHp, duel.active[side] == i ? 1 : 0));
        }
        Send(player, "WEATHER\t" + BmWeatherCode(duel.field.weather));
        uint64 const ready = std::max(Now(), PlaybackAt(player->GetGUID()));
        uint64 const remaining = duel.deadline > ready ? (duel.deadline - ready + 999) / 1000 : 0;
        std::string const phase = duel.forced[side] ? "SWITCH" : side == 0 && duel.shiftNext >= 0 ? "SHIFT"
            : (duel.forced[1 - side] || duel.actions[side].kind != ActionKind::None ? "WAIT" : "CHOOSE");
        Send(player, Acore::StringFormat("TURN\t{}\t{}\t{}", duel.revision, phase, remaining));
    }
    if (Player* owner = ObjectAccessor::FindPlayer(duel.players[0]))
        ShowScene(owner, duel.teams[0][duel.active[0]], duel.teams[1][duel.active[1]]);
}

namespace
{
// Sharper scoring for trainer bots: the real attacking and defending stats, a rough damage estimate that rewards a
// knockout (and priority to land it), setting up while healthy and not yet boosted, and status on a healthy target.
float SmartScore(BattlemonBattler const& actor, BattlemonBattler const& target, BattlemonMoveDef const& move, float score)
{
    std::string const& fn = move.functionCode;
    if (move.power > 0 && move.category != "Status")
    {
        bool const physical = move.category == "Physical";
        float const a = static_cast<float>(std::max<uint32>(1, physical ? actor.atk : actor.spa));
        float const d = static_cast<float>(std::max<uint32>(1, physical ? target.def : target.spd));
        float const effect = sBattlemonMgr->TypeChartMul(move.type, BmType1(target))
            * sBattlemonMgr->TypeChartMul(move.type, BmType2(target));
        float const stab = BmHasType(actor, move.type.c_str()) ? 1.5f : 1.0f;
        float const estimate = ((2.0f * actor.level / 5.0f + 2.0f) * move.power * a / d / 50.0f + 2.0f) * stab * effect
            * 0.92f;
        score *= std::clamp(a / d, 0.5f, 2.0f);
        if (effect > 0.0f && estimate >= static_cast<float>(target.hp))
            score += 150.0f + (move.priority > 0 ? 60.0f : 0.0f);
        return score;
    }
    if (fn.find("HealUser") != std::string::npos)
        return score;
    if (fn.find("RaiseUser") != std::string::npos)
    {
        bool boosted = false;
        for (int8 stage : actor.stages)
            boosted = boosted || stage >= 2;
        return !boosted && actor.hp * 10 >= actor.maxHp * 7 ? 95.0f : 2.0f;
    }
    bool const inflicts = fn.find("SleepTarget") != std::string::npos || fn.find("ParalyzeTarget") != std::string::npos
        || fn.find("BurnTarget") != std::string::npos || fn.find("PoisonTarget") != std::string::npos;
    if (inflicts)
        return target.status == BmStatus::None ? 70.0f : 0.0f;
    return score;
}

float BestEffect(BattlemonBattler const& attacker, BattlemonBattler const& target)
{
    float best = 0.0f;
    for (BattlemonSlot const& slot : attacker.moves)
        if (slot.def && slot.def->power > 0 && slot.pp > 0)
            best = std::max(best, sBattlemonMgr->TypeChartMul(slot.def->type, BmType1(target))
                                      * sBattlemonMgr->TypeChartMul(slot.def->type, BmType2(target)));
    return best;
}
} // namespace

// A gym leader pulls a Pokemon whose every attack is resisted for a bench member with a super-effective one, two
// times in three so it is not predictable. True when the switch was accepted.
bool BattlemonBattles::SmartSwitch(Duel& duel, uint8 side)
{
    BattlemonBattler const& actor = duel.teams[side][duel.active[side]];
    BattlemonBattler const& target = duel.teams[1 - side][duel.active[1 - side]];
    if (actor.charging || actor.mustRecharge || BestEffect(actor, target) > 0.5f || urand(0, 2) == 0)
        return false;
    for (uint8 i = 0; i < duel.teams[side].size(); ++i)
    {
        BattlemonBattler const& member = duel.teams[side][i];
        if (i == duel.active[side] || member.hp <= 0 || member.fainted || BestEffect(member, target) < 2.0f)
            continue;
        SubmitSide(duel, side, duel.revision, {ActionKind::Switch, i});
        return duel.actions[side].kind != ActionKind::None;
    }
    return false;
}

void BattlemonBattles::BotChoose(Duel& duel, uint8 side)
{
    if (!duel.bots[side] || duel.actions[side].kind != ActionKind::None)
        return;
    Player* bot = ObjectAccessor::FindPlayer(duel.players[side]);
    if (!bot && !duel.sim && !duel.wild && (side != 1 || duel.trainer.IsEmpty()))
        return;
    if (duel.forced[side])
    {
        if (duel.shiftNext >= 0)
            return; // the player is deciding whether to switch first
        int const replacement = Bench(duel, side);
        if (replacement >= 0 && !OfferShift(duel, replacement))
            SubmitSide(duel, side, duel.revision, {ActionKind::Switch, static_cast<uint8>(replacement)});
        return;
    }
    if (duel.forced[1 - side])
        return;
    BattlemonBattler const& actor = duel.teams[side][duel.active[side]];
    BattlemonBattler const& target = duel.teams[1 - side][duel.active[1 - side]];
    // Gym leaders (2) and roaming trainers (1) weigh real stats, take knockouts and set up; a gym leader also
    // switches out of a matchup it cannot win. Player-bots and legacy NPCs keep the plain scoring.
    uint8 const skill = side == 1 && !duel.trainer.IsEmpty() ? sBattlemonMgr->TrainerSkill(duel.trainerEntry) : 0;
    if (skill >= 2 && SmartSwitch(duel, side))
        return;
    int best = -1;
    float bestScore = std::numeric_limits<float>::lowest(); // a usable move always beats Struggle (refused then)
    for (uint8 i = 0; i < actor.moves.size(); ++i)
    {
        BattlemonSlot const& slot = actor.moves[i];
        if (!slot.def || (slot.pp <= 0 && !actor.charging && !actor.mustRecharge)
            || !BmMoveAllowed(actor, slot))
            continue;
        BattlemonMoveDef const& move = *slot.def;
        float const effect = sBattlemonMgr->TypeChartMul(move.type, BmType1(target))
            * sBattlemonMgr->TypeChartMul(move.type, BmType2(target));
        float score = std::max(0, move.power) * effect * (BmHasType(actor, move.type.c_str()) ? 1.5f : 1.0f);
        score *= move.accuracy <= 0 ? 1.0f : move.accuracy / 100.0f;
        if (!move.power)
            score = target.status == BmStatus::None ? 25.0f : 5.0f;
        if (actor.hp < actor.maxHp / 2 && move.functionCode.find("HealUser") != std::string::npos)
            score += 60.0f;
        if (skill)
            score = SmartScore(actor, target, move, score);
        score += frand(0.0f, skill ? 4.0f : 12.0f);
        if (score > bestScore)
        {
            bestScore = score;
            best = i;
        }
    }
    if (best < 0)
        SubmitSide(duel, side, duel.revision, {ActionKind::Struggle, 0});
    else
        SubmitSide(duel, side, duel.revision, {ActionKind::Move, static_cast<uint8>(best)});
}

void BattlemonBattles::Finish(uint64 id, int winner, std::string const& reason)
{
    auto it = _duels.find(id);
    if (it == _duels.end())
        return;
    std::array<ObjectGuid, 2> const players = it->second.players;
    bool const wild = it->second.wild;
    std::vector<BattlemonBattler> wildMine;
    std::vector<BattlemonBattler> wildFoes;
    ObjectGuid const wildSource = it->second.wildSource;
    bool const wildSkip = it->second.wildSkipCooldown;
    if (wild)
    {
        wildMine = it->second.teams[0];
        wildFoes = it->second.teams[1];
    }
    if (it->second.sim)
    {
        _simWinner = winner;
        _simTail = it->second.simLog;
    }
    bool const tower = it->second.tower;
    if (tower)
    {
        sBattlemonMgr->OnTowerResult(ObjectAccessor::FindPlayer(players[0]), winner == 0);
        if (Player* owner = ObjectAccessor::FindPlayer(players[0]))
            if (Creature* opponent = owner->GetMap()->GetCreature(it->second.trainer))
                opponent->DespawnOrUnsummon(5000ms);
    }
    if (it->second.ranked && winner >= 0)
        sBattlemonMgr->OnRankedResult(players[winner].GetCounter(), players[1 - winner].GetCounter());
    if (!it->second.trainer.IsEmpty() && winner == 0 && !tower)
        BattlemonTrainerProgression::AwardPractice(ObjectAccessor::FindPlayer(players[0]));
    // A Nuzlocke loses every Pokemon that fainted against a trainer (not in the Battle Tower).
    if (!it->second.trainer.IsEmpty() && !tower)
    {
        bool lost = false;
        for (BattlemonBattler const& member : it->second.teams[0])
            if (member.ownedId && (member.fainted || member.hp <= 0))
            {
                sBattlemonMgr->ChallengeFainted(member.ownedId);
                lost = true;
            }
        if (lost)
            if (Player* owner = ObjectAccessor::FindPlayer(players[0]))
                sBattlemonMgr->SyncCollection(owner);
    }
    // Gym and roaming trainers pay out (points, EXP, badge) on a win; a draw or a walk-away pays nothing.
    if (!it->second.trainer.IsEmpty() && winner >= 0 && !tower)
    {
        Player* trainer = ObjectAccessor::FindPlayer(players[0]);
        sBattlemonMgr->OnTrainerResult(trainer, it->second.trainerEntry, it->second.trainerSpawn, it->second.trainer,
                                       winner == 0, it->second.teams[0], it->second.teams[1]);
        if (winner == 0)
        {
            sBattlemonMgr->QuestCredit(trainer, BattlemonProgress::CREDIT_TRAINER);
            sBattlemonMgr->CheckAchievements(trainer);
        }
    }
    // A duel won against another player (not a bot) counts for the weekly duel quest.
    if (!it->second.sim && !wild && it->second.trainer.IsEmpty() && winner >= 0 && !players[0].IsEmpty()
        && !players[1].IsEmpty())
    {
        Player* won = ObjectAccessor::FindPlayer(players[winner]);
        Player* lost = ObjectAccessor::FindPlayer(players[1 - winner]);
        if (won && lost && !IsBot(won) && !IsBot(lost))
            sBattlemonMgr->QuestCredit(won, BattlemonProgress::CREDIT_DUEL);
    }
    if (it->second.staked)
        SettleStakes(it->second, winner);
    for (uint8 side = 0; side < 2; ++side)
    {
        if (players[side].IsEmpty())
            continue;
        Player* player = ObjectAccessor::FindPlayer(players[side]);
        Send(player, "LOG\t" + reason);
        Send(player, std::string("END\t") + (winner < 0 ? "DRAW" : (winner == side ? "WIN" : "LOSE")));
#ifdef MOD_PLAYERBOTS
        if (IsBot(player))
            if (PlayerbotAI* ai = GET_PLAYERBOT_AI(player))
                ai->SetNextCheckDelay(0);
#endif
        _byPlayer.erase(players[side]);
        EndScene(players[side]);
    }
    _duels.erase(it);
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        for (ObjectGuid guid : players)
            _reserved.erase(guid);
    }
    if (wild)
    {
        // The last moves and END are still held for playback. The catch prompt that may follow has to reach the
        // client after them: sooner, the overworld HUD still thinks the double is on and the prompt lands in the
        // classic window (and its WILD clears the held queue, END included, leaving the HUD stuck).
        ObjectGuid const owner = players[0];
        uint64 at = Now();
        if (uint64 const playback = PlaybackAt(owner); playback != std::numeric_limits<uint64>::max())
            at = std::max(at, playback);
        for (Delivery const& delivery : _deliveries)
            if (delivery.player == owner)
                at = std::max(at, delivery.at);
        auto report = [owner, winner, wildMine, wildFoes, wildSource, wildSkip]()
        {
            sBattlemonMgr->OnWildDoublesResult(ObjectAccessor::FindPlayer(owner), winner, wildMine, wildFoes,
                                               wildSource, wildSkip);
        };
        if (at > Now())
            _scheduler.Schedule(std::chrono::milliseconds(std::min<uint64>(at - Now() + 100, 15000)),
                [report](TaskContext) { report(); });
        else
            report();
    }
}

void BattlemonBattles::CancelPlayer(ObjectGuid player)
{
    LeaveRaid(player, "You left the raid.");
    if (auto it = _byPlayer.find(player); it != _byPlayer.end())
        for (ObjectGuid participant : _duels.at(it->second).players)
            ClearPlayback(participant);
    ClearPlayback(player);
    if (auto it = _byPlayer.find(player); it != _byPlayer.end())
    {
        Duel const& duel = _duels.at(it->second);
        Finish(duel.id, duel.players[0] == player ? 1 : 0, "Opponent left the duel.");
    }
    for (auto it = _invites.begin(); it != _invites.end();)
    {
        if (it->first == player || it->second.from == player)
        {
            Send(ObjectAccessor::FindPlayer(it->first), "INVITECLOSE");
            it = _invites.erase(it);
        }
        else
            ++it;
    }
    ClearScene(player);
}

void BattlemonBattles::OnCatalogReload()
{
    std::vector<ObjectGuid> playing;
    {
        std::lock_guard<std::mutex> guard(_queueMutex);
        for (auto const& entry : _playbackUntil)
            playing.push_back(entry.first);
    }
    for (ObjectGuid player : playing)
        ClearPlayback(player);
    while (!_duels.empty())
        Finish(_duels.begin()->first, -1, "Pet battles reset for a configuration or catalog reload.");
    while (!_raids.empty())
        FinishRaid(_raids.begin()->first, false, "Raids reset for a configuration or catalog reload.");
    while (!_scenes.empty())
        ClearScene(_scenes.begin()->first);
    for (auto const& invite : _invites)
        Send(ObjectAccessor::FindPlayer(invite.first), "INVITECLOSE");
    _invites.clear();
}

void BattlemonBattles::Poll()
{
    uint64 const now = Now();
    for (auto it = _invites.begin(); it != _invites.end();)
    {
        if (it->second.expires < now)
        {
            Send(ObjectAccessor::FindPlayer(it->first), "INVITECLOSE");
            Send(ObjectAccessor::FindPlayer(it->second.from), "NOTICE\tDuel invitation expired.");
            it = _invites.erase(it);
        }
        else
            ++it;
    }
    // A bot action may finish/erase its duel. Iterate stable ids and re-resolve.
    std::vector<uint64> ids;
    for (auto const& entry : _duels)
        ids.push_back(entry.first);
    for (uint64 id : ids)
    {
        auto it = _duels.find(id);
        if (it == _duels.end())
            continue;
        Duel& duel = it->second;
        Player* a = ObjectAccessor::FindPlayer(duel.players[0]);
        Player* b = ObjectAccessor::FindPlayer(duel.players[1]);
        if (!DuelValid(duel) || !SceneValid(duel.players[0]))
        {
            int const winner = !duel.trainer.IsEmpty() || duel.wild ? -1
                : (!Eligible(a) ? 1 : (!Eligible(b) ? 0 : -1));
            Finish(id, winner, "Duel ended: a player left, entered combat or moved out of range.");
            continue;
        }
#ifdef MOD_PLAYERBOTS
        for (Player* participant : {a, b})
            if (IsBot(participant))
                if (PlayerbotAI* ai = GET_PLAYERBOT_AI(participant))
                    ai->SetNextCheckDelay(2000);
#endif
        if (now >= duel.deadline && duel.shiftNext >= 0)
        {
            FinishShift(duel, -1); // no answer to a Shift offer keeps the Pokemon out there
            continue;
        }
        if (now >= duel.deadline)
        {
            bool const owesA = duel.doubles ? OwesDoubles(duel, 0)
                : duel.forced[0] || (!duel.forced[1] && duel.actions[0].kind == ActionKind::None);
            bool const owesB = duel.doubles ? OwesDoubles(duel, 1)
                : duel.forced[1] || (!duel.forced[0] && duel.actions[1].kind == ActionKind::None);
            Finish(id, owesA == owesB ? -1 : (owesA ? 1 : 0), "Turn timed out.");
            continue;
        }
        if (now >= duel.botAt)
        {
            if (duel.doubles)
                BotChooseDoubles(duel, 0);
            else
                BotChoose(duel, 0);
            it = _duels.find(id);
            if (it != _duels.end())
            {
                if (it->second.doubles)
                    BotChooseDoubles(it->second, 1);
                else
                    BotChoose(it->second, 1);
            }
        }
    }
    PollRaids();
    std::vector<ObjectGuid> finishedScenes;
    for (auto const& entry : _scenes)
        if (entry.second.ending && (now >= entry.second.animationAt || !SceneValid(entry.first)))
            finishedScenes.push_back(entry.first);
    for (ObjectGuid owner : finishedScenes)
        ClearScene(owner);
    for (auto const& preference : _preferences)
    {
        auto scene = _scenes.find(preference.first);
        if (scene != _scenes.end() && scene->second.ending)
            continue;
        if (_byPlayer.count(preference.first) || _raidByPlayer.count(preference.first))
            continue;
        Player* player = ObjectAccessor::FindPlayer(preference.first);
        BattlemonEncounter encounter;
        bool const active = player && sBattlemonMgr->GetBattleSnapshot(player, encounter);
        if (!active || !PetMode(preference.first))
        {
            ClearScene(preference.first);
            continue;
        }
        if (!Eligible(player) || !SceneValid(preference.first))
        {
            sBattlemonMgr->RunAway(player, true);
            ClearScene(preference.first);
            continue;
        }
        if (encounter.activeSlot && encounter.activeSlot <= encounter.party.size())
            ShowScene(player, encounter.party[encounter.activeSlot - 1], encounter.enemy);
    }
}

void BattlemonBattles::EndScene(ObjectGuid owner)
{
    auto it = _scenes.find(owner);
    if (it != _scenes.end() && it->second.animationAt > Now() && SceneValid(owner))
        it->second.ending = true;
    else
        ClearScene(owner);
}

void BattlemonBattles::ClearScene(ObjectGuid owner)
{
    auto it = _scenes.find(owner);
    if (it == _scenes.end())
        return;
    if (Map* map = sMapMgr->FindMap(it->second.map, it->second.instance))
    {
        for (ObjectGuid guid : it->second.actors)
            if (Creature* actor = map->GetCreature(guid))
                actor->DespawnOrUnsummon();
        for (ObjectGuid guid : it->second.effects)
            if (Creature* effect = map->GetCreature(guid))
                effect->DespawnOrUnsummon();
    }
    for (size_t side = 0; side < it->second.participants.size(); ++side)
        if (Player* player = ObjectAccessor::FindPlayer(it->second.participants[side]))
            if (it->second.phase && player->GetPhaseMask() == it->second.phase)
                player->SetPhaseMask(it->second.previousPhases[side], true);
    _scenes.erase(it);
}

void BattlemonBattles::DropFromScene(ObjectGuid owner, ObjectGuid player)
{
    auto it = _scenes.find(owner);
    if (it == _scenes.end())
        return;
    for (size_t i = 0; i < it->second.participants.size(); ++i)
        if (it->second.participants[i] == player)
        {
            if (Player* who = ObjectAccessor::FindPlayer(player))
                if (it->second.phase && who->GetPhaseMask() == it->second.phase)
                    who->SetPhaseMask(it->second.previousPhases[i], true);
            it->second.participants[i] = ObjectGuid::Empty;
        }
}

void BattlemonBattles::ShowScene(Player* owner, BattlemonBattler const& a, BattlemonBattler const& b)
{
    ShowSceneN(owner, {&a, &b, nullptr, nullptr, nullptr}, SceneLayout::Singles);
}

void BattlemonBattles::ShowSceneN(Player* owner, std::array<BattlemonBattler const*, SceneActors> const& battlers,
                                  SceneLayout layout, Position const* origin, float range)
{
    if (!_worldActors || !owner || !sObjectMgr->GetCreatureTemplate(_actorEntry))
        return;
    auto previous = _scenes.find(owner->GetGUID());
    if (previous != _scenes.end() && previous->second.ending)
        ClearScene(owner->GetGUID());
    auto [it, added] = _scenes.try_emplace(owner->GetGUID());
    Scene& scene = it->second;
    if (added)
    {
        scene.origin = origin ? *origin : owner->GetPosition();
        scene.range = range;
        scene.map = owner->GetMapId();
        scene.instance = owner->GetInstanceId();
        scene.participants[0] = owner->GetGUID();
        if (auto duel = _byPlayer.find(owner->GetGUID()); duel != _byPlayer.end())
            std::copy(_duels.at(duel->second).players.begin(), _duels.at(duel->second).players.end(),
                      scene.participants.begin());
        if (auto raid = _raidByPlayer.find(owner->GetGUID()); raid != _raidByPlayer.end())
        {
            size_t n = 0;
            for (RaidSeat const& seat : _raids.at(raid->second).seats)
                if (!seat.player.IsEmpty() && n < scene.participants.size())
                    scene.participants[n++] = seat.player;
        }
        // ANYWHERE means visible in every phase, not ownership of every phase bit.
        // In particular, a GM observer must not exhaust the entire battle phase pool.
        uint32 occupied = PHASEMASK_NORMAL;
        auto reserve = [&occupied](uint32 mask)
        {
            if (mask != PHASEMASK_ANYWHERE)
                occupied |= mask;
        };
        for (auto const& spawn : sObjectMgr->GetAllCreatureData())
            if (spawn.second.mapid == scene.map)
                reserve(spawn.second.phaseMask);
        for (auto const& spawn : sObjectMgr->GetAllGOData())
            if (spawn.second.mapid == scene.map)
                reserve(spawn.second.phaseMask);
        for (auto const& existing : _scenes)
            if (existing.second.map == scene.map && existing.second.instance == scene.instance)
                reserve(existing.second.phase);
        for (auto const& reference : owner->GetMap()->GetPlayers())
            if (Player* player = reference.GetSource())
                reserve(player->GetPhaseMask());
        for (uint32 bit = 0x40000000; bit >= 0x00010000; bit >>= 1)
            if (!(occupied & bit))
            {
                scene.phase = bit;
                break;
            }
        if (!scene.phase)
        {
            Send(owner, "NOTICE\tNo private battle phase is available. Battle cancelled.");
            return;
        }
        for (size_t side = 0; side < scene.participants.size(); ++side)
            if (Player* player = ObjectAccessor::FindPlayer(scene.participants[side]))
            {
                scene.previousPhases[side] = player->GetPhaseMask();
                player->SetPhaseMask(scene.phase, true);
            }
    }
    if (!SceneValid(owner->GetGUID()))
        return;
    // A raid's boss keeps its world size in battle (Battlemon.Raid.Scale times its true size); the raiders stand clear
    // of it. Models are built one yard tall, so the scale is about its height in yards.
    float bossScale = 1.0f;
    if (layout == SceneLayout::Raid && battlers[4])
    {
        float bossHover = 0.0f;
        sBattlemonOverworld->ComputeNudge(battlers[4]->formId, bossScale, bossHover,
                                          BattlemonStats::HeightMul(battlers[4]->ind));
        bossScale *= sBattlemonRaids->GetSettings().scale;
    }
    for (uint8 side = 0; side < SceneActors; ++side)
    {
        if (!battlers[side])
        {
            // An empty position (a fainted Pokemon with nothing left to send): clear its model.
            if (Creature* gone = owner->GetMap()->GetCreature(scene.actors[side]))
                gone->DespawnOrUnsummon();
            scene.actors[side] = ObjectGuid::Empty;
            scene.displays[side] = 0;
            continue;
        }
        BattlemonBattler const& battler = *battlers[side];
        uint32 const display = BattlemonOverworld::DisplayId(battler.formId, battler.shiny);
        if (!sCreatureDisplayInfoStore.LookupEntry(display))
            continue;
        Creature* actor = owner->GetMap()->GetCreature(scene.actors[side]);
        if (actor && scene.displays[side] == display)
        {
            actor->SetMaxHealth(static_cast<uint32>(std::max(1, battler.maxHp)));
            actor->SetHealth(static_cast<uint32>(std::max(1, battler.hp)));
            continue;
        }
        if (actor)
            actor->DespawnOrUnsummon();
        float const facing = scene.origin.GetOrientation();
        // Single battle: index = side. Double battle: index = side * 2 + position, the two of a side spread front to
        // back. Raid: the boss on its spot, the four raiders in a line 12 yards in front of it, facing it.
        bool const doubles = layout == SceneLayout::Doubles;
        bool const raid = layout == SceneLayout::Raid;
        uint8 const teamSide = raid ? (side == 4 ? 1 : 0) : doubles ? side / 2 : side;
        float const lateral = raid ? (side == 4 ? 0.0f : -6.0f + 4.0f * side) : teamSide == 0 ? -7.0f : 7.0f;
        float const depth = raid ? (side == 4 ? 0.0f : std::max(12.0f, bossScale * 0.6f + 6.0f))
            : 8.0f + (doubles ? (side % 2 == 0 ? -3.5f : 3.5f) : 0.0f);
        float const x = scene.origin.GetPositionX() + depth * std::cos(facing) - lateral * std::sin(facing);
        float const y = scene.origin.GetPositionY() + depth * std::sin(facing) + lateral * std::cos(facing);
        float z = scene.origin.GetPositionZ();
        owner->UpdateAllowedPositionZ(x, y, z);
        // That search only looks down from the player's height, so where the ground rises it finds the floor under
        // the hill. Lift onto the terrain unless a roof is in the way (a cave or building over the spot).
        float const ground = owner->GetMap()->GetGridHeight(x, y);
        if (ground > z && owner->IsWithinLOS(x, y, ground + 1.0f))
            z = ground;
        // On a lake or the sea the battlers float on the surface, not on the bed or two yards under it (a bridge high
        // over the water keeps its own height).
        LiquidData const liquid = owner->GetMap()->GetLiquidData(owner->GetPhaseMask(), x, y, z,
                                                                 DEFAULT_COLLISION_HEIGHT, {});
        if (liquid.Status != LIQUID_MAP_NO_WATER && (liquid.Flags & (MAP_LIQUID_TYPE_WATER | MAP_LIQUID_TYPE_OCEAN)) &&
            liquid.Level > ground + 1.0f && z < liquid.Level + 2.0f)
            z = liquid.Level;
        float const turn = raid ? (teamSide == 0 ? Pi : 0.0f) : teamSide == 0 ? Pi / 2 : -Pi / 2;
        actor = owner->SummonCreature(_actorEntry, x, y, z, facing + turn, TEMPSUMMON_TIMED_DESPAWN, ActorLifetimeMs);
        if (!actor)
            continue;
        actor->SetPhaseMask(scene.phase, true);
        scene.homes[side] = actor->GetPosition();
        actor->SetReactState(REACT_PASSIVE);
        actor->SetImmuneToAll(true);
        actor->ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE);
        actor->SetUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
        actor->SetDisplayId(display);
        actor->SetNativeDisplayId(display);
        actor->SetName(battler.name);
        actor->SetMaxHealth(static_cast<uint32>(std::max(1, battler.maxHp)));
        actor->SetHealth(static_cast<uint32>(std::max(1, battler.hp)));
        float scale = 1.0f;
        float hover = 0.0f;
        sBattlemonOverworld->ComputeNudge(battler.formId, scale, hover, BattlemonStats::HeightMul(battler.ind));
        if (raid && side == 4)
            scale = bossScale;
        actor->SetObjectScale(scale);
        actor->StopMoving();
        scene.actors[side] = actor->GetGUID();
        scene.displays[side] = display;
    }
}

void BattlemonBattles::Leave(Player* player)
{
    if (player)
        CancelPlayer(player->GetGUID());
}

bool BattlemonBattles::SceneValid(ObjectGuid owner) const
{
    auto it = _scenes.find(owner);
    if (it == _scenes.end())
        return true;
    Scene const& scene = it->second;
    if (!scene.phase)
        return false;
    for (ObjectGuid guid : scene.participants)
    {
        if (guid.IsEmpty())
            continue;
        Player* player = ObjectAccessor::FindPlayer(guid);
        if (!player || player->GetMapId() != scene.map || player->GetInstanceId() != scene.instance
            || player->GetPhaseMask() != scene.phase
            || player->GetDistance(scene.origin) > (scene.range > 0.0f ? scene.range : _distance))
            return false;
    }
    return true;
}

// After a move lands the next action waits this long, so the attacker is back in place, the hit has played and the
// HP bar has drained before the other Pokemon moves; without it the two attacks of a turn overlapped.
constexpr uint32 ActionSettleMs = 900;

float BattlemonBattles::SpeedFactor(ObjectGuid player)
{
    static constexpr float factors[] = { 1.0f, 0.65f, 0.4f };
    return factors[std::clamp(sBattlemonMgr->GetOption(player.GetCounter(), "battlespeed"), 0, 2)];
}

void BattlemonBattles::Animate(ObjectGuid owner, uint8 side, uint8 targetIndex, std::string const& move)
{
    if (_nativeSpellVisuals && AnimateNative(owner, side, targetIndex, move))
        return;
    auto it = _scenes.find(owner);
    if (it == _scenes.end() || side >= SceneActors || targetIndex >= SceneActors)
        return;
    Scene& scene = it->second;
    uint64 const now = Now();
    uint64 const at = std::max(now, scene.animationAt);
    auto plan = BattlemonEffects::Plans.find(move);
    static std::vector<BattlemonEffects::Action> const fallback = {{1, 0, 0, 1100, false, false}};
    auto const& actions = plan == BattlemonEffects::Plans.end() ? fallback : plan->second;
    uint32 duration = 1100;
    for (auto const& action : actions)
        duration = std::max(duration, action.delay + action.duration);
    scene.animationAt = at + static_cast<uint64>((duration + ActionSettleMs) * SpeedFactor(owner));
    ObjectGuid const actorGuid = scene.actors[side];
    Position const home = scene.homes[side];
    Position const target = scene.homes[targetIndex];
    uint32 const mapId = scene.map;
    uint32 const instance = scene.instance;
    auto resolve = [this, owner, side, actorGuid, mapId, instance]() -> Creature*
    {
        auto current = _scenes.find(owner);
        if (current == _scenes.end() || current->second.actors[side] != actorGuid)
            return nullptr;
        Map* map = sMapMgr->FindMap(mapId, instance);
        return map ? map->GetCreature(actorGuid) : nullptr;
    };
    for (auto const& action : actions)
    {
        uint64 const delay = at - now + action.delay;
        if (action.kind == 0)
        {
            _scheduler.Schedule(std::chrono::milliseconds(delay),
                [this, resolve, owner, home, target, action](TaskContext)
            {
                Creature* actor = resolve();
                Player* player = ObjectAccessor::FindPlayer(owner);
                if (!actor || !player || !sCreatureDisplayInfoStore.LookupEntry(action.display))
                    return;
                Position origin = action.target || action.inverted ? target : home;
                Position endpoint = action.inverted ? home : target;
                origin.m_positionZ += 1.25f;
                origin.SetOrientation(std::atan2(endpoint.GetPositionY() - origin.GetPositionY(),
                    endpoint.GetPositionX() - origin.GetPositionX()));
                Creature* effect = player->SummonCreature(_actorEntry, origin,
                    TEMPSUMMON_TIMED_DESPAWN, action.duration);
                if (!effect)
                    return;
                effect->SetPhaseMask(actor->GetPhaseMask(), true);
                effect->SetReactState(REACT_PASSIVE);
                effect->SetImmuneToAll(true);
                effect->ReplaceAllNpcFlags(UNIT_NPC_FLAG_NONE);
                effect->SetUnitFlag(UNIT_FLAG_NOT_SELECTABLE);
                effect->SetDisplayId(action.display);
                effect->SetNativeDisplayId(action.display);
                effect->SetObjectScale(1.0f);
                effect->SetName("");
                _scenes.at(owner).effects.push_back(effect->GetGUID());
            });
            continue;
        }
        _scheduler.Schedule(std::chrono::milliseconds(delay), [resolve, home, target, action](TaskContext)
        {
            if (Creature* actor = resolve())
            {
                actor->HandleEmoteCommand(EMOTE_ONESHOT_ATTACK1H);
                Position forward = home;
                float const fraction = action.kind == 2 ? 0.3f : 0.12f;
                forward.m_positionX += (target.GetPositionX() - home.GetPositionX()) * fraction;
                forward.m_positionY += (target.GetPositionY() - home.GetPositionY()) * fraction;
                if (action.kind == 3)
                    actor->GetMotionMaster()->MoveJump(home, 1.0f, 5.0f, MotionStomp);
                else if (action.kind == 1)
                    actor->GetMotionMaster()->MoveJump(forward, 6.0f, 3.0f, MotionAdvance);
                else
                    actor->GetMotionMaster()->MovePoint(MotionAdvance, forward, FORCED_MOVEMENT_RUN, 6.0f, false);
            }
        });
        _scheduler.Schedule(std::chrono::milliseconds(delay + action.duration / 2),
            [resolve, home](TaskContext)
        {
            if (Creature* actor = resolve())
                actor->GetMotionMaster()->MovePoint(MotionReturn, home, FORCED_MOVEMENT_RUN, 6.0f, false);
        });
        _scheduler.Schedule(std::chrono::milliseconds(delay + action.duration),
            [resolve, home](TaskContext)
        {
            if (Creature* actor = resolve())
                actor->SetFacingTo(home.GetOrientation());
        });
    }
}

bool BattlemonBattles::AnimateNative(ObjectGuid owner, uint8 side, uint8 targetIndex, std::string const& move)
{
    auto it = _scenes.find(owner);
    if (it == _scenes.end() || side >= SceneActors || targetIndex >= SceneActors || !SceneValid(owner))
        return false;
    BattlemonMoveDef const* definition = sBattlemonMgr->GetMove(move);
    auto const profile = BattlemonNativeEffects::Select(move, definition ? definition->type : "NORMAL",
        definition ? definition->category : "Physical");
    SpellEntry const* spell = sSpellStore.LookupEntry(profile.spell);
    if (!spell || !spell->SpellVisual[0] || !sSpellVisualStore.LookupEntry(spell->SpellVisual[0]))
        return false;

    Scene& scene = it->second;
    uint8 const targetSide = profile.self ? side : targetIndex;
    ObjectGuid const actorGuid = scene.actors[side];
    ObjectGuid const targetGuid = scene.actors[targetSide];
    Position const home = scene.homes[side];
    Position const destination = scene.homes[targetSide];
    uint32 const mapId = scene.map;
    uint32 const instance = scene.instance;
    auto resolve = [this, owner, side, targetSide, actorGuid, targetGuid, mapId, instance]()
        -> std::pair<Creature*, Creature*>
    {
        auto current = _scenes.find(owner);
        if (current == _scenes.end() || current->second.actors[side] != actorGuid
            || current->second.actors[targetSide] != targetGuid || !SceneValid(owner))
            return {nullptr, nullptr};
        Map* map = sMapMgr->FindMap(mapId, instance);
        if (!map)
            return {nullptr, nullptr};
        return {map->GetCreature(actorGuid), map->GetCreature(targetGuid)};
    };
    auto [actor, target] = resolve();
    if (!actor || !target)
        return false;
    uint32 const flight = spell->Speed > 0.0f && !profile.self
        ? static_cast<uint32>(std::clamp(actor->GetDistance(target) / spell->Speed * 1000.0f, 0.0f, 1200.0f)) : 0;
    uint64 const now = Now();
    uint64 const delay = std::max(now, scene.animationAt) - now;
    uint32 const finish = profile.windup + (profile.repeats - 1) * profile.interval + flight + 450;
    scene.animationAt = now + delay + static_cast<uint64>((finish + ActionSettleMs) * SpeedFactor(owner));
    uint8 const firstCast = ++scene.visualCast;
    scene.visualCast += static_cast<uint8>(profile.repeats - 1);

    _scheduler.Schedule(std::chrono::milliseconds(delay), [resolve, home, destination, profile, firstCast](TaskContext)
    {
        auto [caster, victim] = resolve();
        if (!caster || !victim)
            return;
        caster->SetFacingTo(home.GetOrientation());
        if (profile.lunge && !profile.self)
        {
            Position forward = home;
            forward.m_positionX += (destination.GetPositionX() - home.GetPositionX()) * 0.32f;
            forward.m_positionY += (destination.GetPositionY() - home.GetPositionY()) * 0.32f;
            caster->GetMotionMaster()->MovePoint(MotionAdvance, forward, FORCED_MOVEMENT_RUN, 14.0f, false);
        }
        SendNativeVisual(caster, victim, profile.spell, firstCast, profile.windup, false);
    });
    for (uint32 pulse = 0; pulse < profile.repeats; ++pulse)
    {
        uint64 const launch = delay + profile.windup + pulse * profile.interval;
        _scheduler.Schedule(std::chrono::milliseconds(launch), [resolve, profile, firstCast, pulse](TaskContext)
        {
            auto [caster, victim] = resolve();
            if (!caster || !victim)
                return;
            if (profile.lunge)
                caster->HandleEmoteCommand(EMOTE_ONESHOT_ATTACK1H);
            SendNativeVisual(caster, victim, profile.spell, static_cast<uint8>(firstCast + pulse), 0, true);
        });
        if (!profile.self)
            _scheduler.Schedule(std::chrono::milliseconds(launch + flight), [resolve](TaskContext)
            {
                auto [caster, victim] = resolve();
                if (caster && victim)
                    victim->HandleEmoteCommand(EMOTE_ONESHOT_WOUND);
            });
    }
    if (profile.lunge)
        _scheduler.Schedule(std::chrono::milliseconds(delay + profile.windup + 120), [resolve, home](TaskContext)
        {
            auto [caster, victim] = resolve();
            if (caster && victim)
                caster->GetMotionMaster()->MovePoint(MotionReturn, home, FORCED_MOVEMENT_RUN, 14.0f, false);
        });
    _scheduler.Schedule(std::chrono::milliseconds(delay + finish - 20), [resolve, home](TaskContext)
    {
        auto [caster, victim] = resolve();
        if (caster && victim)
            caster->SetFacingTo(home.GetOrientation());
    });
    return true;
}

// First broken bound in `duel` (HP, stages, PP, who is out), or "" when the state is sane.
std::string BattlemonBattles::SimProblem(Duel const& duel)
{
    for (uint8 side = 0; side < 2; ++side)
    {
        if (!duel.doubles && duel.active[side] >= duel.teams[side].size())
            return Acore::StringFormat("side {} active index {} out of range", side, duel.active[side]);
        for (BattlemonBattler const& b : duel.teams[side])
        {
            if (b.maxHp <= 0 || b.hp < 0 || b.hp > b.maxHp)
                return Acore::StringFormat("{} has HP {}/{}", b.name, b.hp, b.maxHp);
            for (int8 stage : b.stages)
                if (stage < -6 || stage > 6)
                    return Acore::StringFormat("{} has a stat stage of {}", b.name, stage);
            for (BattlemonSlot const& slot : b.moves)
                if (slot.def && (slot.pp < 0 || slot.pp > slot.maxPp))
                    return Acore::StringFormat("{} has {} PP {}/{}", b.name, slot.def->name, slot.pp, slot.maxPp);
        }
    }
    return "";
}

std::vector<std::string> BattlemonBattles::Simulate(uint32 count, bool doubles, uint32 level, bool verbose)
{
    constexpr uint32 MaxSteps = 1000;
    auto describe = [](std::vector<BattlemonBattler> const& team)
    {
        std::string out;
        for (BattlemonBattler const& b : team)
        {
            out += (out.empty() ? "" : "; ") + b.name + "/" + b.ability + (b.heldItem.empty() ? "" : "@" + b.heldItem) + " [";
            for (size_t i = 0; i < b.moves.size(); ++i)
                out += (i ? "," : "") + (b.moves[i].def ? b.moves[i].def->internalName : std::string("?"));
            out += "]";
        }
        return out;
    };
    std::array<uint32, 3> results = {}; // draw, side A, side B
    uint64 steps = 0;
    uint32 played = 0;
    std::vector<std::string> problems;
    for (uint32 n = 1; n <= count; ++n)
    {
        Duel duel;
        duel.id = _nextId++;
        duel.sim = true;
        duel.simVerbose = verbose;
        duel.bots = {true, true};
        duel.doubles = doubles;
        for (uint8 side = 0; side < 2; ++side)
            duel.teams[side] = sBattlemonMgr->BuildFuzzTeam(_teamSize, level);
        if (duel.teams[0].size() < (doubles ? 2u : 1u) || duel.teams[1].size() < (doubles ? 2u : 1u))
            continue;
        std::string const teams = describe(duel.teams[0]) + " VS " + describe(duel.teams[1]);
        // Logged first so a crash can be traced to the battle that caused it.
        LOG_INFO("module", "Battlemon fuzz {}: {}", n, teams);
        duel.deadline = std::numeric_limits<uint64>::max();
        uint64 const id = duel.id;
        Duel& d = _duels.emplace(id, std::move(duel)).first->second;
        for (uint8 s = 0; s < 2; ++s)
            for (BattlemonBattler& member : d.teams[s])
                member.side = s;
        _simWinner = -1;
        _simTail.clear();
        std::string problem;
        uint32 step = 0;
        try
        {
            if (d.doubles)
                StartDoubles(d);
            else
            {
                BmCtx context{nullptr, sBattlemonMgr, &d.field, false};
                context.teams[0] = &d.teams[0];
                context.teams[1] = &d.teams[1];
                context.output = [this, &d](std::string const& text) { Broadcast(d, "LOG\t" + text); };
                BmOnSwitchIn(context, d.teams[0][0], d.teams[1][0]);
                BmOnSwitchIn(context, d.teams[1][0], d.teams[0][0]);
            }
            for (auto it = _duels.find(id); it != _duels.end(); it = _duels.find(id))
            {
                uint32 const before = it->second.revision;
                for (uint8 side = 0; side < 2; ++side)
                {
                    it = _duels.find(id);
                    if (it == _duels.end())
                        break;
                    if (it->second.doubles)
                        BotChooseDoubles(it->second, side);
                    else
                        BotChoose(it->second, side);
                }
                it = _duels.find(id);
                if (it == _duels.end())
                    break;
                problem = SimProblem(it->second);
                if (problem.empty() && it->second.revision == before)
                {
                    Duel const& stuck = it->second;
                    problem = "stuck: no side could act;";
                    for (uint8 side = 0; side < 2; ++side)
                    {
                        std::vector<int> outs;
                        if (stuck.doubles)
                            for (int8 index : stuck.slots[side])
                                outs.push_back(index);
                        else
                            outs.push_back(stuck.active[side]);
                        for (int index : outs)
                        {
                            if (index < 0)
                                continue;
                            BattlemonBattler const& b = stuck.teams[side][index];
                            problem += Acore::StringFormat(" {}:{} hp {} forced {} action {} charging {} recharge {} "
                                "locked '{}' choice '{}' pp", side ? "B" : "A", b.name, b.hp,
                                stuck.doubles ? stuck.forcedPos[side][0] || stuck.forcedPos[side][1] : stuck.forced[side],
                                static_cast<int>(stuck.actions[side].kind), b.charging, b.mustRecharge, b.lockedMove,
                                b.choiceMove);
                            for (BattlemonSlot const& slot : b.moves)
                                problem += Acore::StringFormat(" {}", slot.pp);
                            problem += ";";
                        }
                    }
                }
                if (problem.empty() && ++step >= MaxSteps)
                    problem = Acore::StringFormat("no winner after {} steps", MaxSteps);
                if (!problem.empty())
                    break;
            }
        }
        catch (std::exception const& e)
        {
            problem = std::string("exception: ") + e.what();
        }
        if (_duels.count(id))
            Finish(id, -1, "Fuzzer stopped the battle.");
        ++played;
        steps += step;
        ++results[_simWinner + 1];
        if (problem.empty())
            continue;
        std::string tail;
        for (std::string const& line : _simTail)
            tail += (tail.empty() ? "" : " | ") + line;
        LOG_ERROR("module", "Battlemon fuzz {} FAILED: {} -- {} -- last log: {}", n, problem, teams, tail);
        problems.push_back(Acore::StringFormat("#{} {} (last: {})", n, problem,
            _simTail.empty() ? std::string("-") : _simTail.back()));
    }
    std::vector<std::string> report;
    report.push_back(Acore::StringFormat("Battlemon fuzz: {} {} battles at level {}: side A won {}, side B {}, draws {}, "
        "{:.1f} steps on average, {} problems.", played, doubles ? "double" : "single", level, results[1], results[2],
        results[0], played ? static_cast<double>(steps) / played : 0.0, problems.size()));
    for (size_t i = 0; i < problems.size() && i < 15; ++i)
        report.push_back(problems[i]);
    if (!problems.empty())
        report.push_back("Teams and the last log lines of each problem are in the server log (\"Battlemon fuzz\").");
    return report;
}
