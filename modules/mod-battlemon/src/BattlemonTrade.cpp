#include "BattlemonTrade.h"
#include "BattlemonBall.h"
#include "BattlemonChat.h"
#include "BattlemonTuning.h"
#include "BattlemonFollower.h"
#include "BattlemonMgr.h"
#include "BattlemonTradeRules.h"

#include "Chat.h"
#include "Config.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Log.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "StringFormat.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace Rules = BattlemonTradeRules;

namespace
{
constexpr uint32 INVITE_SECONDS = 60;  // an unanswered invitation
constexpr uint32 IDLE_SECONDS = 300;   // an accepted trade nobody touches

uint32 Now()
{
    return static_cast<uint32>(GameTime::GetGameTime().count());
}

void Chat(Player* player, std::string const& text)
{
    if (player && player->GetSession())
        ChatHandler(player->GetSession()).SendSysMessage(BATTLEMON_CHAT_TAG + text);
}

std::string FormName(BattlemonOwned const& row)
{
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(row.formId);
    return form ? form->name : "a Pokémon";
}
}

BattlemonTrade* BattlemonTrade::instance()
{
    static BattlemonTrade inst;
    return &inst;
}

void BattlemonTrade::LoadConfig()
{
    _enabled = BattlemonTuning::Option<bool>("Battlemon.Trade.Enable", true);
    _remote = BattlemonTuning::Option<bool>("Battlemon.Trade.Remote", true);
    _distance = std::clamp(BattlemonTuning::Option<float>("Battlemon.Trade.Distance", 40.0f), 1.0f, 500.0f);
    _wonder = BattlemonTuning::Option<bool>("Battlemon.Trade.Wonder", true);
    _wonderWait = std::min<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Trade.WonderWait", 10), 600);
    _wonderSeed = std::min<uint32>(BattlemonTuning::Option<uint32>("Battlemon.Trade.WonderSeed", 200), 5000);
}

std::shared_ptr<BattlemonTrade::Session> BattlemonTrade::Find(ObjectGuid guid)
{
    std::lock_guard<std::mutex> guard(_lock);
    auto it = _sessions.find(guid);
    return it == _sessions.end() ? nullptr : it->second;
}

bool BattlemonTrade::InRange(Player* a, Player* b) const
{
    return _remote || (a->GetMapId() == b->GetMapId() && a->IsWithinDist(b, _distance));
}

// Both sides get their own view: whose Pokemon is "mine" and who has confirmed.
void BattlemonTrade::Send(Session const& live)
{
    Session s;
    {
        std::lock_guard<std::mutex> guard(_lock);
        s = live;
    }
    for (int i = 0; i < 2; ++i)
    {
        Player* me = ObjectAccessor::FindPlayer(s.side[i]);
        Player* them = ObjectAccessor::FindPlayer(s.side[1 - i]);
        if (!me || !them)
            continue;
        sBattlemonMgr->SendAddonDirect(me, Acore::StringFormat("BM\tTRADE\t{}\t{}\t{}", them->GetName(),
                                                                s.confirmed[i] ? 1 : 0, s.confirmed[1 - i] ? 1 : 0));
        for (int mine = 1; mine >= 0; --mine)
        {
            uint32 const id = s.offer[mine ? i : 1 - i];
            BattlemonOwned const row = id ? sBattlemonMgr->LoadOwnedById(id) : BattlemonOwned();
            std::string line = Acore::StringFormat("BM\tTRADEMON\t{}", mine ? "M" : "T");
            if (row.id)
                line += Acore::StringFormat("\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", row.formId, row.level,
                                            row.shiny ? 1 : 0, row.gender, row.move[0], row.move[1], row.move[2],
                                            row.move[3], FormName(row));
            sBattlemonMgr->SendAddonDirect(me, line);
        }
    }
}

void BattlemonTrade::Close(std::shared_ptr<Session> const& s, std::string const& why)
{
    {
        std::lock_guard<std::mutex> guard(_lock);
        for (ObjectGuid const& guid : s->side)
        {
            auto it = _sessions.find(guid);
            if (it != _sessions.end() && it->second == s)
                _sessions.erase(it);
        }
    }
    for (ObjectGuid const& guid : s->side)
        if (Player* player = ObjectAccessor::FindPlayer(guid))
        {
            sBattlemonMgr->SendAddonDirect(player, "BM\tTRADEEND\t" + why);
            Chat(player, "Pokémon trade: " + why);
        }
}

void BattlemonTrade::OnLogout(Player* player)
{
    {
        std::lock_guard<std::mutex> guard(_lock);
        _wonderQueue.erase(std::remove_if(_wonderQueue.begin(), _wonderQueue.end(),
                                          [&](WonderEntry const& w) { return w.player == player->GetGUID(); }),
                           _wonderQueue.end());
    }
    if (auto s = Find(player->GetGUID()))
        Close(s, player->GetName() + " left.");
}

void BattlemonTrade::Expire()
{
    std::vector<std::shared_ptr<Session>> stale;
    {
        std::lock_guard<std::mutex> guard(_lock);
        uint32 const now = Now();
        for (auto const& entry : _sessions)
        {
            Session const& s = *entry.second;
            bool const gone = !ObjectAccessor::FindPlayer(s.side[0]) || !ObjectAccessor::FindPlayer(s.side[1]);
            if ((gone || now - s.touched > (s.accepted ? IDLE_SECONDS : INVITE_SECONDS))
                && std::find(stale.begin(), stale.end(), entry.second) == stale.end())
                stale.push_back(entry.second);
        }
    }
    for (auto const& s : stale)
        Close(s, "The trade timed out.");

    // The catalog is loaded by now (this first runs a tick after startup).
    if (_wonder && !_seedChecked)
    {
        _seedChecked = true;
        SeedStash();
    }
    // Wonder trades nobody paired with in time get their Pokemon from the reserve.
    std::vector<WonderEntry> due;
    {
        std::lock_guard<std::mutex> guard(_lock);
        uint32 const now = Now();
        auto it = std::stable_partition(_wonderQueue.begin(), _wonderQueue.end(),
                                        [&](WonderEntry const& w) { return now - w.since < _wonderWait; });
        due.assign(it, _wonderQueue.end());
        _wonderQueue.erase(it, _wonderQueue.end());
    }
    for (WonderEntry const& w : due)
        if (Player* player = ObjectAccessor::FindPlayer(w.player))
            WonderStash(player, w.ownedId);
}

void BattlemonTrade::Handle(Player* player, std::string const& arg)
{
    if (!player)
        return;
    if (!_enabled)
    {
        sBattlemonMgr->Msg(player, "Trading is turned off on this server.");
        return;
    }
    if (!sBattlemonMgr->ShouldHandle(player))
        return;

    size_t const tab = arg.find('\t');
    std::string const verb = arg.substr(0, tab);
    std::string const rest = tab == std::string::npos ? std::string() : arg.substr(tab + 1);
    std::shared_ptr<Session> s = Find(player->GetGUID());

    if (verb == "WONDER" || verb == "WONDERCANCEL")
    {
        HandleWonder(player, verb, rest, s != nullptr);
        return;
    }
    if (verb == "INVITE")
    {
        if (!sBattlemonMgr->CanBoxAction(player))
            return;
        if (s)
        {
            sBattlemonMgr->Msg(player, "You are already in a trade.");
            return;
        }
        Player* target = ObjectAccessor::FindPlayerByName(rest);
        if (!target || target == player || !sBattlemonMgr->ShouldHandle(target))
        {
            sBattlemonMgr->Msg(player, "No trainer called " + rest + " is online.");
            return;
        }
        if (Find(target->GetGUID()))
        {
            sBattlemonMgr->Msg(player, target->GetName() + " is busy.");
            return;
        }
        if (!InRange(player, target))
        {
            sBattlemonMgr->Msg(player, "Stand within " + std::to_string(static_cast<uint32>(_distance))
                                           + " yards of " + target->GetName() + " to trade.");
            return;
        }
        auto fresh = std::make_shared<Session>();
        fresh->side[0] = player->GetGUID();
        fresh->side[1] = target->GetGUID();
        fresh->touched = Now();
        {
            std::lock_guard<std::mutex> guard(_lock);
            _sessions[fresh->side[0]] = fresh;
            _sessions[fresh->side[1]] = fresh;
        }
        sBattlemonMgr->Msg(player, "Trade request sent to " + target->GetName() + ".");
        sBattlemonMgr->SendAddonDirect(target, "BM\tTRADEINVITE\t" + player->GetName());
        Chat(target, player->GetName() + " wants to trade Pokémon. Open the Battlemon addon (/bm trade) to answer.");
        return;
    }

    if (!s)
    {
        if (verb != "CANCEL" && verb != "DECLINE")
            sBattlemonMgr->Msg(player, "You are not in a trade.");
        return;
    }
    int const me = s->side[0] == player->GetGUID() ? 0 : 1;
    Player* other = ObjectAccessor::FindPlayer(s->side[1 - me]);
    // The other trainer's thread changes these fields, so they are only read under the lock.
    auto accepted = [&]() { std::lock_guard<std::mutex> guard(_lock); return s->accepted; };

    if (verb == "DECLINE" || verb == "CANCEL")
    {
        Close(s, verb == "DECLINE" ? player->GetName() + " declined." : "Trade cancelled.");
        return;
    }
    if (!other)
    {
        Close(s, "The other trainer is gone.");
        return;
    }
    if (verb == "STATE")
    {
        if (accepted())
            Send(*s);
        return;
    }
    if (verb == "ACCEPT")
    {
        if (me != 1 || accepted() || !sBattlemonMgr->CanBoxAction(player))
            return;
        if (!InRange(player, other))
        {
            sBattlemonMgr->Msg(player, "You are too far from " + other->GetName() + " to trade.");
            return;
        }
        {
            std::lock_guard<std::mutex> guard(_lock);
            s->accepted = true;
            s->touched = Now();
        }
        Send(*s);
        return;
    }
    if (!accepted())
        return;

    if (verb == "OFFER")
    {
        uint32 const ownedId = static_cast<uint32>(std::strtoul(rest.c_str(), nullptr, 10));
        if (ownedId)
        {
            // The database decides whose Pokemon this is, not the number the client sent.
            BattlemonOwned const row = sBattlemonMgr->LoadOwnedById(ownedId);
            if (!row.id || row.guid != player->GetGUID().GetCounter())
            {
                sBattlemonMgr->Msg(player, "That Pokemon is not yours to trade.");
                return;
            }
        }
        {
            std::lock_guard<std::mutex> guard(_lock);
            if (s->committing)
                return;
            s->offer[me] = ownedId;
            s->confirmed[0] = s->confirmed[1] = false; // any change voids both confirmations
            s->touched = Now();
        }
        Send(*s);
        return;
    }
    if (verb == "CONFIRM")
    {
        bool both = false;
        {
            std::lock_guard<std::mutex> guard(_lock);
            if ((!s->offer[0] && !s->offer[1]) || s->committing)
                return;
            s->confirmed[me] = true;
            s->touched = Now();
            both = s->confirmed[0] && s->confirmed[1];
            s->committing = both;
        }
        if (!both)
        {
            Send(*s);
            return;
        }
        Commit(s, ObjectAccessor::FindPlayer(s->side[0]), ObjectAccessor::FindPlayer(s->side[1]));
    }
}

void BattlemonTrade::Commit(std::shared_ptr<Session> const& s, Player* a, Player* b)
{
    auto reopen = [&](std::string const& why)
    {
        {
            std::lock_guard<std::mutex> guard(_lock);
            s->confirmed[0] = s->confirmed[1] = false;
            s->committing = false;
        }
        for (Player* p : { a, b })
            if (p)
                sBattlemonMgr->Msg(p, why);
        Send(*s);
    };

    if (!a || !b)
    {
        Close(s, "The other trainer is gone.");
        return;
    }
    // Everything is checked again now: a lot can change between agreeing and the last click.
    if (!sBattlemonMgr->CanBoxAction(a) || !sBattlemonMgr->CanBoxAction(b))
    {
        reopen("Both trainers must be out of battle to finish the trade.");
        return;
    }
    if (!InRange(a, b))
    {
        reopen("The trainers are too far apart.");
        return;
    }

    Player* const who[2] = { a, b };
    uint32 guid[2] = { a->GetGUID().GetCounter(), b->GetGUID().GetCounter() };
    uint32 id[2];
    {
        std::lock_guard<std::mutex> guard(_lock);
        id[0] = s->offer[0];
        id[1] = s->offer[1];
    }
    BattlemonOwned row[2];
    for (int i = 0; i < 2; ++i)
    {
        if (!id[i])
            continue;
        row[i] = sBattlemonMgr->LoadOwnedById(id[i]);
        if (!row[i].id || row[i].guid != guid[i])
        {
            Close(s, "A Pokémon in the trade is no longer available.");
            return;
        }
    }
    uint32 const owned[2] = { static_cast<uint32>(sBattlemonMgr->LoadOwned(guid[0]).size()),
                              static_cast<uint32>(sBattlemonMgr->LoadOwned(guid[1]).size()) };
    Rules::Check const check = Rules::Validate(owned[0], id[0] != 0, owned[1], id[1] != 0);
    if (check != Rules::Check::Ok)
    {
        reopen(check == Rules::Check::NothingOffered ? "Put a Pokémon up first."
                                                     : "A trainer cannot give away their last Pokémon.");
        return;
    }

    if (!MoveOwners(guid, id))
    {
        Close(s, "The trade could not be completed. Nothing changed.");
        return;
    }
    CharacterDatabase.Execute(
        "INSERT INTO battlemon_trade_log (guid_a, owned_a, guid_b, owned_b) VALUES ({}, {}, {}, {})", guid[0], id[0],
        guid[1], id[1]);
    for (int i = 0; i < 2; ++i)
    {
        if (id[1 - i])
            Chat(who[i], "You received " + FormName(row[1 - i]) + " from " + who[1 - i]->GetName() + "!");
        Arrived(who[i], id[i], row[i], id[1 - i]);
    }
    Close(s, "Trade complete!");
}

bool BattlemonTrade::MoveOwners(uint32 const (&guid)[2], uint32 const (&id)[2])
{
    // One statement changes both owners or neither: it only runs while every offered Pokemon still belongs to
    // the side offering it.
    std::string cases, conds, ids;
    uint32 expected = 0;
    for (int i = 0; i < 2; ++i)
    {
        if (!id[i])
            continue;
        cases += Acore::StringFormat(" WHEN {} THEN {}", id[i], guid[1 - i]);
        conds += Acore::StringFormat("{}(id = {} AND guid = {})", expected ? " OR " : "", id[i], guid[i]);
        ids += Acore::StringFormat("{}{}", expected ? "," : "", id[i]);
        ++expected;
    }
    CharacterDatabase.DirectExecute(
        "UPDATE battlemon_owned SET guid = CASE id{} END WHERE id IN ({}) AND "
        "(SELECT c FROM (SELECT COUNT(*) AS c FROM battlemon_owned WHERE {}) AS t) = {}",
        cases, ids, conds, expected);

    bool done = true;
    if (QueryResult result = CharacterDatabase.Query("SELECT id, guid FROM battlemon_owned WHERE id IN ({})", ids))
    {
        do
        {
            Field* f = result->Fetch();
            for (int i = 0; i < 2; ++i)
                if (id[i] && f[0].Get<uint32>() == id[i] && f[1].Get<uint32>() != guid[1 - i])
                    done = false;
        } while (result->NextRow());
    }
    else
        done = false;
    return done;
}

void BattlemonTrade::Arrived(Player* who, uint32 gave, BattlemonOwned const& gaveRow, uint32 got)
{
    uint32 const guid = who->GetGUID().GetCounter();
    uint32 party[6];
    for (uint8 slot = 1; slot <= 6; ++slot)
        party[slot - 1] = sBattlemonMgr->PartyOwnedId(guid, slot);
    uint32 before[6];
    std::copy(party, party + 6, before);
    // The newcomer takes the traded Pokemon's party slot; a Pokemon from the box, or one received as a gift,
    // goes to the box.
    Rules::NewParty(party, gave, got);
    if (!std::equal(before, before + 6, party))
    {
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append("DELETE FROM battlemon_party WHERE guid = {}", guid);
        for (uint8 slot = 0; slot < 6; ++slot)
            if (party[slot])
                trans->Append("INSERT INTO battlemon_party (guid, slot, owned_id) VALUES ({}, {}, {})", guid, slot + 1,
                              party[slot]);
        CharacterDatabase.CommitTransaction(trans);
    }

    if (gave && sBattlemonFollower->Chosen(who) == gave)
        sBattlemonFollower->Choose(who, 0); // it is no longer theirs to walk behind them
    sBattlemonMgr->SyncCollection(who);
    // The Pokemon that arrived may evolve because of the trade (Kadabra, a King's Rock holder...).
    if (got)
    {
        BattlemonSpecies const* given = gave ? sBattlemonMgr->GetSpecies(gaveRow.speciesId) : nullptr;
        sBattlemonMgr->QueueEvolution(who, got, static_cast<int>(BattlemonEvolution::Trigger::Trade),
                                      given ? given->internalName : "");
        sBattlemonMgr->SendEvolveOffer(who);
    }
}

// Wonder Trade -------------------------------------------------------------------------------------------------

bool BattlemonTrade::WonderAllowed(Player* player, uint32 ownedId)
{
    if (!sBattlemonMgr->CanBoxAction(player))
        return false;
    uint32 const guid = player->GetGUID().GetCounter();
    // The database decides whose Pokemon this is, not the number the client sent. Eggs live in battlemon_egg, so
    // no egg can be put up.
    BattlemonOwned const row = ownedId ? sBattlemonMgr->LoadOwnedById(ownedId) : BattlemonOwned();
    if (!row.id || row.guid != guid)
    {
        sBattlemonMgr->Msg(player, "That Pokemon is not yours to trade.");
        return false;
    }
    // A Wonder Trade is always one for one, so this only stops a trainer with nothing; kept to share the trade rule.
    uint32 const owned = static_cast<uint32>(sBattlemonMgr->LoadOwned(guid).size());
    if (Rules::Validate(owned, true, 1, true) != Rules::Check::Ok)
    {
        sBattlemonMgr->Msg(player, "A trainer cannot give away their last Pokémon.");
        return false;
    }
    return true;
}

void BattlemonTrade::HandleWonder(Player* player, std::string const& verb, std::string const& rest, bool inTrade)
{
    ObjectGuid const me = player->GetGUID();
    if (verb == "WONDERCANCEL")
    {
        bool removed = false;
        {
            std::lock_guard<std::mutex> guard(_lock);
            auto it = std::remove_if(_wonderQueue.begin(), _wonderQueue.end(),
                                     [&](WonderEntry const& w) { return w.player == me; });
            removed = it != _wonderQueue.end();
            _wonderQueue.erase(it, _wonderQueue.end());
        }
        if (removed)
            sBattlemonMgr->SendAddonDirect(player, "BM\tWONDER\tEND\tWonder Trade cancelled.");
        return;
    }
    if (!_wonder)
    {
        sBattlemonMgr->Msg(player, "Wonder Trade is turned off on this server.");
        return;
    }
    if (inTrade)
    {
        sBattlemonMgr->Msg(player, "Finish your trade first.");
        return;
    }
    uint32 const ownedId = static_cast<uint32>(std::strtoul(rest.c_str(), nullptr, 10));
    if (!WonderAllowed(player, ownedId))
        return;

    bool waiting = false;
    WonderEntry partner;
    {
        std::lock_guard<std::mutex> guard(_lock);
        waiting = std::any_of(_wonderQueue.begin(), _wonderQueue.end(),
                              [&](WonderEntry const& w) { return w.player == me; });
        if (!waiting && !_wonderQueue.empty())
        {
            partner = _wonderQueue.front(); // the one who has waited longest
            _wonderQueue.erase(_wonderQueue.begin());
        }
        else if (!waiting)
            _wonderQueue.push_back({ me, ownedId, Now() });
    }
    if (waiting)
    {
        sBattlemonMgr->Msg(player, "You are already waiting for a Wonder Trade.");
        return;
    }
    if (!partner.ownedId)
    {
        sBattlemonMgr->SendAddonDirect(player, "BM\tWONDER\tWAIT\t" + std::to_string(ownedId));
        return;
    }
    if (Player* other = ObjectAccessor::FindPlayer(partner.player))
        WonderSwap(player, ownedId, other, partner.ownedId);
    else
        WonderStash(player, ownedId);
}

void BattlemonTrade::WonderSwap(Player* a, uint32 idA, Player* b, uint32 idB)
{
    if (!WonderAllowed(b, idB)) // they started a battle, or traded it away, while waiting
    {
        sBattlemonMgr->SendAddonDirect(b, "BM\tWONDER\tEND\tYour Wonder Trade was cancelled.");
        WonderStash(a, idA);
        return;
    }
    uint32 const guid[2] = { a->GetGUID().GetCounter(), b->GetGUID().GetCounter() };
    uint32 const id[2] = { idA, idB };
    BattlemonOwned const row[2] = { sBattlemonMgr->LoadOwnedById(idA), sBattlemonMgr->LoadOwnedById(idB) };
    if (!MoveOwners(guid, id))
    {
        for (Player* p : { a, b })
            sBattlemonMgr->SendAddonDirect(p, "BM\tWONDER\tEND\tThe Wonder Trade could not be completed. Nothing "
                                              "changed.");
        return;
    }
    CharacterDatabase.Execute(
        "INSERT INTO battlemon_trade_log (guid_a, owned_a, guid_b, owned_b) VALUES ({}, {}, {}, {})", guid[0], idA,
        guid[1], idB);
    WonderDone(a, row[1], b->GetName());
    WonderDone(b, row[0], a->GetName());
    Arrived(a, idA, row[0], idB);
    Arrived(b, idB, row[1], idA);
}

void BattlemonTrade::WonderStash(Player* player, uint32 ownedId)
{
    if (!WonderAllowed(player, ownedId))
    {
        sBattlemonMgr->SendAddonDirect(player, "BM\tWONDER\tEND\tWonder Trade cancelled.");
        return;
    }
    uint32 const guid = player->GetGUID().GetCounter();
    // Never hand a trainer back something they put in themselves. A stash row whose Pokemon is not at guid 0 is a
    // leftover from an interrupted trade and is skipped.
    // shortcut: ORDER BY RAND() reads the whole stash; fine into the hundreds of thousands, seek by random id beyond.
    QueryResult pick = CharacterDatabase.Query(
        "SELECT s.owned_id FROM battlemon_wonder_stash s JOIN battlemon_owned o ON o.id = s.owned_id AND o.guid = 0 "
        "WHERE s.given_by <> {} ORDER BY RAND() LIMIT 1", guid);
    if (!pick)
    {
        sBattlemonMgr->SendAddonDirect(player, "BM\tWONDER\tEND\tThe Wonder Trade reserve is empty. Try again later.");
        return;
    }
    uint32 const stashId = pick->Fetch()[0].Get<uint32>();
    BattlemonOwned const gave = sBattlemonMgr->LoadOwnedById(ownedId);
    BattlemonOwned const got = sBattlemonMgr->LoadOwnedById(stashId);
    // The offered Pokemon is listed first, so a crash between the two steps cannot leave it in nobody's hands.
    CharacterDatabase.DirectExecute(
        "REPLACE INTO battlemon_wonder_stash (owned_id, given_by, added_at) VALUES ({}, {}, {})", ownedId, guid, Now());
    uint32 const guids[2] = { guid, 0 };
    uint32 const ids[2] = { ownedId, stashId };
    if (!MoveOwners(guids, ids))
    {
        CharacterDatabase.DirectExecute("DELETE FROM battlemon_wonder_stash WHERE owned_id = {}", ownedId);
        sBattlemonMgr->SendAddonDirect(player, "BM\tWONDER\tEND\tThe Wonder Trade could not be completed. Nothing "
                                               "changed.");
        return;
    }
    CharacterDatabase.DirectExecute("DELETE FROM battlemon_wonder_stash WHERE owned_id = {}", stashId);
    CharacterDatabase.Execute(
        "INSERT INTO battlemon_trade_log (guid_a, owned_a, guid_b, owned_b) VALUES ({}, {}, 0, {})", guid, ownedId,
        stashId);
    WonderDone(player, got, "");
    Arrived(player, ownedId, gave, stashId);
}

void BattlemonTrade::WonderDone(Player* player, BattlemonOwned const& got, std::string const& from)
{
    BattlemonBall::Origin const origin = sBattlemonMgr->LoadOrigin(got.id);
    sBattlemonMgr->SendAddonDirect(player, Acore::StringFormat(
        "BM\tWONDER\tDONE\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", from, got.formId, got.level, got.shiny ? 1 : 0,
        got.gender, got.move[0], got.move[1], got.move[2], got.move[3], FormName(got), origin.otName));
    Chat(player, "Wonder Trade: you received " + FormName(got)
                     + (from.empty() ? " from the Wonder Trade reserve!" : " from " + from + "!"));
}

// The reserve starts with a wide spread of species and levels, never a legendary or mythical. It is seeded once,
// while empty; after that only trades change it.
void BattlemonTrade::SeedStash()
{
    if (!_wonderSeed || CharacterDatabase.Query("SELECT 1 FROM battlemon_wonder_stash LIMIT 1"))
        return;
    BattlemonMgr& mgr = *sBattlemonMgr;
    std::vector<uint32> candidates;
    for (std::vector<uint32> const* pool : { &mgr._normalFormIds, &mgr._starterFormIds })
        for (uint32 formId : *pool)
            if (BattlemonForm const* form = mgr.GetBattlemonForm(formId))
                if (mgr.SpawnClass(form->speciesId) != 2) // 2 = legendary or mythical (kLegendarySpecies)
                    candidates.push_back(formId);
    std::sort(candidates.begin(), candidates.end());
    if (candidates.empty())
    {
        LOG_WARN("module", "Battlemon: Wonder Trade reserve not seeded, the catalog has no forms yet.");
        return;
    }
    uint32 const now = Now();
    uint32 made = 0;
    for (size_t i = 0; i < _wonderSeed; ++i)
    {
        BattlemonForm const* form =
            mgr.GetBattlemonForm(candidates[Rules::SeedPick(i, _wonderSeed, candidates.size())]);
        uint32 const id = form ? mgr.AdminGiveMon(0, *form, Rules::SeedLevel(i, 5, 60), false) : 0;
        if (!id)
            continue;
        CharacterDatabase.DirectExecute(
            "UPDATE battlemon_owned SET ot_name = 'Wonder Trade', met_how = {} WHERE id = {}",
            uint32(BattlemonBall::MET_GIFT), id);
        CharacterDatabase.DirectExecute(
            "INSERT IGNORE INTO battlemon_wonder_stash (owned_id, given_by, added_at) VALUES ({}, 0, {})", id, now);
        ++made;
    }
    LOG_INFO("module", "Battlemon: seeded the Wonder Trade reserve with {} Pokemon from {} forms.", made,
             candidates.size());
}
