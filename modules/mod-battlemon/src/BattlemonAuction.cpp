#include "BattlemonAuction.h"
#include "BattlemonFollower.h"
#include "BattlemonMgr.h"
#include "BattlemonTradeRules.h"

#include "CharacterCache.h"
#include "Chat.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Log.h"
#include "Mail.h"
#include "ObjectAccessor.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringFormat.h"

#include <algorithm>
#include <cstdlib>

namespace Rules = BattlemonAuctionRules;

namespace
{
uint32 Now()
{
    return static_cast<uint32>(GameTime::GetGameTime().count());
}

std::vector<std::string> SplitTabs(std::string const& s)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (true)
    {
        size_t const tab = s.find('\t', start);
        out.push_back(s.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
        if (tab == std::string::npos)
            return out;
        start = tab + 1;
    }
}

uint32 Num(std::vector<std::string> const& parts, size_t i)
{
    return i < parts.size() ? static_cast<uint32>(std::strtoul(parts[i].c_str(), nullptr, 10)) : 0;
}

Player* Online(uint32 guid)
{
    return guid ? ObjectAccessor::FindConnectedPlayer(ObjectGuid::Create<HighGuid::Player>(guid)) : nullptr;
}

std::string CharName(uint32 guid)
{
    std::string name;
    sCharacterCache->GetCharacterNameByGuid(ObjectGuid::Create<HighGuid::Player>(guid), name);
    return name.empty() ? "Someone" : name;
}

void Chat(uint32 guid, std::string const& text)
{
    if (Player* player = Online(guid))
        if (player->GetSession())
            ChatHandler(player->GetSession()).SendSysMessage("|cffe8c46bBattlemon Auction House:|r " + text);
}

void Sync(uint32 guid)
{
    if (Player* player = Online(guid))
        sBattlemonMgr->SyncCollection(player);
}

std::string Money(uint32 copper)
{
    std::string out;
    if (copper >= 10000)
        out += std::to_string(copper / 10000) + "g ";
    if (copper % 10000 >= 100)
        out += std::to_string(copper % 10000 / 100) + "s ";
    if (copper % 100 || out.empty())
        out += std::to_string(copper % 100) + "c ";
    out.pop_back();
    return out;
}

std::string MonName(uint32 formId)
{
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(formId);
    return form ? form->name : "a Pokemon";
}

std::string SpeciesName(uint32 speciesId)
{
    BattlemonSpecies const* species = sBattlemonMgr->GetSpecies(speciesId);
    return species ? species->name : "a Pokemon";
}

// Fills the browsing fields of a listing or offer from the Pokemon's row.
template <typename T>
void Describe(T& out, BattlemonOwned const& row)
{
    out.mon = { row.speciesId, row.formId, row.level, row.shiny };
    out.gender = row.gender;
    out.name = MonName(row.formId);
}
}

BattlemonAuction* BattlemonAuction::instance()
{
    static BattlemonAuction inst;
    return &inst;
}

bool BattlemonAuction::Load()
{
    if (_loaded)
        return _ready;
    _loaded = true;
    // Gold is taken and mailed against these tables, so nothing runs until both exist.
    _ready = CharacterDatabase.Query("SHOW TABLES LIKE 'battlemon_auction'")
        && CharacterDatabase.Query("SHOW TABLES LIKE 'battlemon_auction_offer'");
    if (!_ready)
    {
        LOG_ERROR("module", "Battlemon: the auction house tables are missing; apply "
                            "data/sql/db-characters/base/2026_11_26_04_battlemon_auction.sql. The house stays closed.");
        return false;
    }
    if (QueryResult r = CharacterDatabase.Query("SELECT COALESCE(MAX(id), 0) FROM battlemon_auction"))
        _nextListing = r->Fetch()[0].Get<uint32>() + 1;
    if (QueryResult r = CharacterDatabase.Query("SELECT COALESCE(MAX(id), 0) FROM battlemon_auction_offer"))
        _nextOffer = r->Fetch()[0].Get<uint32>() + 1;

    if (QueryResult r = CharacterDatabase.Query(
            "SELECT id, kind, seller_guid, owned_id, price, expires_at, want_species, want_level, want_shiny, want_form "
            "FROM battlemon_auction WHERE state = {}", uint32(Rules::STATE_ACTIVE)))
    {
        do
        {
            Field* f = r->Fetch();
            Listing l;
            l.id = f[0].Get<uint32>();
            l.kind = f[1].Get<uint8>();
            l.seller = f[2].Get<uint32>();
            l.ownedId = f[3].Get<uint32>();
            l.price = f[4].Get<uint32>();
            l.expiresAt = f[5].Get<uint32>();
            l.want = { f[6].Get<uint32>(), f[7].Get<uint32>(), f[8].Get<uint8>(), f[9].Get<uint32>() };
            if (l.ownedId)
                Describe(l, sBattlemonMgr->LoadOwnedById(l.ownedId));
            _listings[l.id] = l;
        } while (r->NextRow());
    }
    if (QueryResult r = CharacterDatabase.Query(
            "SELECT id, auction_id, guid, owned_id FROM battlemon_auction_offer WHERE state = {}",
            uint32(Rules::STATE_ACTIVE)))
    {
        do
        {
            Field* f = r->Fetch();
            Offer o;
            o.id = f[0].Get<uint32>();
            o.auctionId = f[1].Get<uint32>();
            o.guid = f[2].Get<uint32>();
            o.ownedId = f[3].Get<uint32>();
            Describe(o, sBattlemonMgr->LoadOwnedById(o.ownedId));
            _offers[o.id] = o;
        } while (r->NextRow());
    }
    LOG_INFO("module", "Battlemon: auction house loaded {} listings and {} offers.", _listings.size(), _offers.size());
    return true;
}

uint32 BattlemonAuction::OpenListings(uint32 guid) const
{
    return static_cast<uint32>(std::count_if(_listings.begin(), _listings.end(),
        [guid](auto const& e) { return e.second.seller == guid; }));
}

uint32 BattlemonAuction::OpenOffers(uint32 guid) const
{
    return static_cast<uint32>(std::count_if(_offers.begin(), _offers.end(),
        [guid](auto const& e) { return e.second.guid == guid; }));
}

bool BattlemonAuction::CheckWant(Rules::Want const& want) const
{
    if (!Rules::ValidWant(want) || !sBattlemonMgr->GetSpecies(want.species))
        return false;
    if (!want.form)
        return true;
    BattlemonForm const* form = sBattlemonMgr->GetBattlemonForm(want.form);
    return form && form->speciesId == want.species;
}

std::string BattlemonAuction::WantText(Rules::Want const& want) const
{
    std::string text = want.form ? MonName(want.form) : SpeciesName(want.species);
    if (want.shiny == Rules::SHINY_YES)
        text = "shiny " + text;
    else if (want.shiny == Rules::SHINY_NO)
        text = "non-shiny " + text;
    if (want.minLevel > 1)
        text += Acore::StringFormat(" (Lv.{}+)", want.minLevel);
    return text;
}

// The same refusals as sealing a Pokemon or taking it to the Day Care: it must be the caller's, out of the party,
// and never their last one (BattlemonTradeRules).
bool BattlemonAuction::Escrowable(Player* player, uint32 ownedId, Listing& describe, std::string& why)
{
    uint32 const guid = player->GetGUID().GetCounter();
    // Ownership comes from the database row, never from the number the client sent.
    BattlemonOwned const row = sBattlemonMgr->LoadOwnedById(ownedId);
    if (!row.id || row.guid != guid)
    {
        why = "That Pokemon is not yours.";
        return false;
    }
    for (uint8 slot = 1; slot <= 6; ++slot)
        if (sBattlemonMgr->PartyOwnedId(guid, slot) == ownedId)
        {
            why = "Take it out of your party first.";
            return false;
        }
    uint32 const owned = static_cast<uint32>(sBattlemonMgr->LoadOwned(guid).size());
    if (BattlemonTradeRules::Validate(owned, true, 1, false) != BattlemonTradeRules::Check::Ok)
    {
        why = "You cannot give up your last Pokemon.";
        return false;
    }
    Describe(describe, row);
    return true;
}

void BattlemonAuction::Handle(Player* player, std::string const& arg)
{
    if (!player || !sBattlemonMgr->ShouldHandle(player))
        return;
    std::vector<std::string> const p = SplitTabs(arg);
    std::string const& verb = p[0];
    std::string reply;
    {
        std::lock_guard<std::mutex> guard(_lock);
        if (!Load())
            reply = "The Auction House is not open on this server.";
        else if (verb != "LIST" && !sBattlemonMgr->CanBoxAction(player))
            return; // CanBoxAction has told them why
        else if (verb == "SELL")
            reply = List(player, Rules::KIND_SALE, Num(p, 1), Num(p, 2), Rules::Want());
        else if (verb == "TRADE")
            reply = List(player, Rules::KIND_TRADE, Num(p, 1), 0,
                         { Num(p, 2), Num(p, 3), static_cast<uint8>(Num(p, 4)), Num(p, 5) });
        else if (verb == "BOUNTY")
            reply = List(player, Rules::KIND_BOUNTY, 0, Num(p, 5),
                         { Num(p, 1), Num(p, 2), static_cast<uint8>(Num(p, 3)), Num(p, 4) });
        else if (verb == "BUY")
            reply = Buy(player, Num(p, 1));
        else if (verb == "OFFER")
            reply = MakeOffer(player, Num(p, 1), Num(p, 2));
        else if (verb == "WITHDRAW")
            reply = Withdraw(player, Num(p, 1));
        else if (verb == "ACCEPT")
            reply = Accept(player, Num(p, 1));
        else if (verb == "FULFIL")
            reply = Fulfil(player, Num(p, 1), Num(p, 2));
        else if (verb == "CANCEL")
            reply = Cancel(player, Num(p, 1));
    }
    if (!reply.empty())
        sBattlemonMgr->SendAddonDirect(player, "BM\tAHMSG\t" + reply);

    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> guard(_lock);
        if (_ready)
            lines = ListLines(player->GetGUID().GetCounter());
    }
    for (std::string const& line : lines)
        sBattlemonMgr->SendAddonDirect(player, line);
}

std::string BattlemonAuction::List(Player* player, uint8 kind, uint32 ownedId, uint32 price, Rules::Want const& want)
{
    uint32 const guid = player->GetGUID().GetCounter();
    if (OpenListings(guid) >= Rules::MAX_LISTINGS)
        return Acore::StringFormat("You already have {} listings up. Cancel one or wait for one to end.",
                                   Rules::MAX_LISTINGS);
    if (kind != Rules::KIND_TRADE && !Rules::ValidPrice(price))
        return "Set a price between 1 copper and 100,000 gold.";
    if (kind != Rules::KIND_SALE && !CheckWant(want))
        return "Name the Pokemon you want: a species, and if you like a level, shiny or form.";

    uint32 const now = Now();
    Listing l;
    l.id = _nextListing++;
    l.kind = kind;
    l.seller = guid;
    l.price = kind == Rules::KIND_TRADE ? 0 : price;
    l.expiresAt = now + Rules::DURATION;
    l.want = kind == Rules::KIND_SALE ? Rules::Want() : want;

    if (kind == Rules::KIND_BOUNTY)
    {
        if (!player->HasEnoughMoney(price))
            return "You do not have " + Money(price) + " for that reward.";
        // The reward leaves the purse and the bounty appears in one transaction; a crash before it commits
        // leaves both as they were.
        player->ModifyMoney(-static_cast<int32>(price));
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        player->SaveGoldToDB(trans);
        trans->Append("INSERT INTO battlemon_auction (id, kind, seller_guid, price, want_species, want_level, want_shiny, "
                      "want_form, created_at, expires_at) VALUES ({}, {}, {}, {}, {}, {}, {}, {}, {}, {})",
                      l.id, uint32(kind), guid, price, want.species, want.minLevel, uint32(want.shiny), want.form,
                      now, l.expiresAt);
        // Gold saves are prepared statements that only exist on the async connection.
        sBattlemonMgr->CommitThen(player, trans, [](Player*) {});
        _listings[l.id] = l;
        return "Bounty posted for " + WantText(want) + ": " + Money(price) + " reward.";
    }

    std::string why;
    if (!Escrowable(player, ownedId, l, why))
        return why;
    l.ownedId = ownedId;
    // The listing only appears if the Pokemon really went into escrow: a trade finishing on another thread at the
    // same moment hands it to the partner instead, and then neither statement does anything.
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = 0 WHERE id = {} AND guid = {}", ownedId, guid);
    trans->Append("INSERT INTO battlemon_auction (id, kind, seller_guid, owned_id, price, want_species, want_level, "
                  "want_shiny, want_form, created_at, expires_at) SELECT {}, {}, {}, {}, {}, {}, {}, {}, {}, {}, {} "
                  "FROM battlemon_owned WHERE id = {} AND guid = 0",
                  l.id, uint32(kind), guid, ownedId, l.price, l.want.species, l.want.minLevel, uint32(l.want.shiny),
                  l.want.form, now, l.expiresAt, ownedId);
    CharacterDatabase.DirectCommitTransaction(trans);
    if (!CharacterDatabase.Query("SELECT 1 FROM battlemon_auction WHERE id = {}", l.id))
        return "That Pokemon is no longer yours.";

    _listings[l.id] = l;
    if (sBattlemonFollower->Chosen(player) == ownedId)
        sBattlemonFollower->Choose(player, 0);
    sBattlemonMgr->SyncCollection(player);
    return kind == Rules::KIND_SALE ? l.name + " is up for " + Money(price) + "."
                                    : l.name + " is up for trade. You want " + WantText(want) + ".";
}

std::string BattlemonAuction::Buy(Player* player, uint32 auctionId)
{
    auto it = _listings.find(auctionId);
    if (it == _listings.end() || it->second.kind != Rules::KIND_SALE)
        return "That listing is gone.";
    Listing const l = it->second;
    uint32 const guid = player->GetGUID().GetCounter();
    if (l.seller == guid)
        return "That is your own listing.";
    if (!player->HasEnoughMoney(l.price))
        return "You need " + Money(l.price) + ".";

    // The listing leaves memory first, under the lock, so a second click or a second buyer finds it gone. The
    // purse, the Pokemon and the listing then change in one transaction, and the seller's gold is queued in the
    // same row (payee_guid, paid = 0) for PayOut to mail.
    _listings.erase(it);
    player->ModifyMoney(-static_cast<int32>(l.price));
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    player->SaveGoldToDB(trans);
    trans->Append("UPDATE battlemon_owned SET guid = {}, box = 0 WHERE id = {} AND guid = 0", guid, l.ownedId);
    trans->Append("UPDATE battlemon_auction SET state = {}, buyer_guid = {}, payee_guid = {}, closed_at = {} "
                  "WHERE id = {} AND state = {}", uint32(Rules::STATE_DONE), guid, l.seller, Now(), l.id,
                  uint32(Rules::STATE_ACTIVE));
    sBattlemonMgr->CommitThen(player, trans, [](Player* p) { sBattlemonMgr->SyncCollection(p); });
    _payoutsDue = true;
    Chat(l.seller, Acore::StringFormat("{} bought your {} for {}. The gold is on its way by mail.",
                                       player->GetName(), l.name, Money(l.price)));
    return "You bought " + l.name + " for " + Money(l.price) + ". It is in your storage.";
}

std::string BattlemonAuction::MakeOffer(Player* player, uint32 auctionId, uint32 ownedId)
{
    auto it = _listings.find(auctionId);
    if (it == _listings.end() || it->second.kind != Rules::KIND_TRADE)
        return "That listing is gone.";
    uint32 const guid = player->GetGUID().GetCounter();
    if (it->second.seller == guid)
        return "That is your own listing.";
    if (OpenOffers(guid) >= Rules::MAX_OFFERS)
        return Acore::StringFormat("You already have {} offers out. Withdraw one first.", Rules::MAX_OFFERS);
    Listing probe;
    std::string why;
    if (!Escrowable(player, ownedId, probe, why))
        return why;
    if (!Rules::Matches(it->second.want, probe.mon))
        return "They want " + WantText(it->second.want) + ".";

    Offer o;
    o.id = _nextOffer++;
    o.auctionId = auctionId;
    o.guid = guid;
    o.ownedId = ownedId;
    o.mon = probe.mon;
    o.gender = probe.gender;
    o.name = probe.name;
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = 0 WHERE id = {} AND guid = {}", ownedId, guid);
    trans->Append("INSERT INTO battlemon_auction_offer (id, auction_id, guid, owned_id, created_at) "
                  "SELECT {}, {}, {}, {}, {} FROM battlemon_owned WHERE id = {} AND guid = 0",
                  o.id, auctionId, guid, ownedId, Now(), ownedId);
    CharacterDatabase.DirectCommitTransaction(trans);
    if (!CharacterDatabase.Query("SELECT 1 FROM battlemon_auction_offer WHERE id = {}", o.id))
        return "That Pokemon is no longer yours.";

    _offers[o.id] = o;
    if (sBattlemonFollower->Chosen(player) == ownedId)
        sBattlemonFollower->Choose(player, 0);
    sBattlemonMgr->SyncCollection(player);
    Chat(it->second.seller, Acore::StringFormat("{} offered {} for your {}.", player->GetName(), o.name,
                                                it->second.name));
    return "You offered " + o.name + " for " + it->second.name + ". It is held until they answer or you withdraw.";
}

std::string BattlemonAuction::Withdraw(Player* player, uint32 offerId)
{
    auto it = _offers.find(offerId);
    uint32 const guid = player->GetGUID().GetCounter();
    if (it == _offers.end() || it->second.guid != guid)
        return "That offer is gone.";
    Offer const o = it->second;
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = {} WHERE id = {} AND guid = 0", guid, o.ownedId);
    trans->Append("UPDATE battlemon_auction_offer SET state = {} WHERE id = {}", uint32(Rules::STATE_CANCELLED), o.id);
    CharacterDatabase.DirectCommitTransaction(trans);
    _offers.erase(it);
    sBattlemonMgr->SyncCollection(player);
    return o.name + " is back in your storage.";
}

std::string BattlemonAuction::Accept(Player* player, uint32 offerId)
{
    auto oit = _offers.find(offerId);
    uint32 const guid = player->GetGUID().GetCounter();
    auto lit = oit == _offers.end() ? _listings.end() : _listings.find(oit->second.auctionId);
    if (lit == _listings.end() || lit->second.seller != guid)
        return "That offer is gone.";
    Offer const chosen = oit->second;
    Listing const l = lit->second;

    // Both Pokemon are in escrow (guid 0) and only this house moves them, so the swap and the return of every
    // other offer are one transaction with nothing left to race.
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = {}, box = 0 WHERE id = {} AND guid = 0", chosen.guid, l.ownedId);
    trans->Append("UPDATE battlemon_owned SET guid = {}, box = 0 WHERE id = {} AND guid = 0", guid, chosen.ownedId);
    trans->Append("UPDATE battlemon_auction_offer SET state = {} WHERE id = {}", uint32(Rules::STATE_DONE), chosen.id);
    std::vector<Offer> returned;
    for (auto const& e : _offers)
        if (e.second.auctionId == l.id && e.second.id != chosen.id)
        {
            returned.push_back(e.second);
            trans->Append("UPDATE battlemon_owned SET guid = {} WHERE id = {} AND guid = 0", e.second.guid,
                          e.second.ownedId);
            trans->Append("UPDATE battlemon_auction_offer SET state = {} WHERE id = {}",
                          uint32(Rules::STATE_CANCELLED), e.second.id);
        }
    trans->Append("UPDATE battlemon_auction SET state = {}, buyer_guid = {}, closed_at = {} WHERE id = {}",
                  uint32(Rules::STATE_DONE), chosen.guid, Now(), l.id);
    CharacterDatabase.DirectCommitTransaction(trans);

    _listings.erase(lit);
    for (auto it = _offers.begin(); it != _offers.end();)
        it = it->second.auctionId == l.id ? _offers.erase(it) : std::next(it);
    sBattlemonMgr->SyncCollection(player);
    Sync(chosen.guid);
    Chat(chosen.guid, Acore::StringFormat("{} accepted your {} for their {}. It is in your storage.",
                                          player->GetName(), chosen.name, l.name));
    for (Offer const& o : returned)
    {
        Sync(o.guid);
        Chat(o.guid, Acore::StringFormat("{} traded their {} to someone else. Your {} is back in your storage.",
                                         player->GetName(), l.name, o.name));
    }
    return "Traded your " + l.name + " for " + chosen.name + ". It is in your storage.";
}

std::string BattlemonAuction::Fulfil(Player* player, uint32 auctionId, uint32 ownedId)
{
    auto it = _listings.find(auctionId);
    if (it == _listings.end() || it->second.kind != Rules::KIND_BOUNTY)
        return "That bounty is gone.";
    Listing const l = it->second;
    uint32 const guid = player->GetGUID().GetCounter();
    if (l.seller == guid)
        return "That is your own bounty.";
    Listing probe;
    std::string why;
    if (!Escrowable(player, ownedId, probe, why))
        return why;
    if (!Rules::Matches(l.want, probe.mon))
        return "They want " + WantText(l.want) + ".";

    // The Pokemon goes straight to the poster (offline or not); the bounty closes and queues the reward for this
    // trainer only if that hand-over happened.
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("UPDATE battlemon_owned SET guid = {}, box = 0 WHERE id = {} AND guid = {}", l.seller, ownedId, guid);
    trans->Append("UPDATE battlemon_auction SET state = {}, buyer_guid = {}, payee_guid = {}, owned_id = {}, "
                  "closed_at = {} WHERE id = {} AND state = {} AND "
                  "(SELECT guid FROM battlemon_owned WHERE id = {}) = {}",
                  uint32(Rules::STATE_DONE), guid, guid, ownedId, Now(), l.id, uint32(Rules::STATE_ACTIVE), ownedId,
                  l.seller);
    CharacterDatabase.DirectCommitTransaction(trans);
    QueryResult done = CharacterDatabase.Query("SELECT state FROM battlemon_auction WHERE id = {}", l.id);
    if (!done || done->Fetch()[0].Get<uint8>() != Rules::STATE_DONE)
        return "That Pokemon is no longer yours.";

    _listings.erase(it);
    _payoutsDue = true;
    if (sBattlemonFollower->Chosen(player) == ownedId)
        sBattlemonFollower->Choose(player, 0);
    sBattlemonMgr->SyncCollection(player);
    Sync(l.seller);
    Chat(l.seller, Acore::StringFormat("{} fulfilled your bounty: {} is in your storage.", player->GetName(),
                                       probe.name));
    return "Bounty fulfilled. " + Money(l.price) + " is on its way by mail.";
}

std::string BattlemonAuction::Cancel(Player* player, uint32 auctionId)
{
    auto it = _listings.find(auctionId);
    if (it == _listings.end() || it->second.seller != player->GetGUID().GetCounter())
        return "That listing is gone.";
    Listing const l = it->second;
    Close(l, Rules::STATE_CANCELLED);
    return l.kind == Rules::KIND_BOUNTY ? "Bounty cancelled. The reward is on its way back by mail."
                                        : "Listing cancelled. " + l.name + " is back in your storage.";
}

// Ends a listing nobody completed: the Pokemon and every offer go home, a bounty's reward is queued for mail.
void BattlemonAuction::Close(Listing const& l, uint8 state)
{
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    if (l.ownedId)
        trans->Append("UPDATE battlemon_owned SET guid = {} WHERE id = {} AND guid = 0", l.seller, l.ownedId);
    std::vector<Offer> returned;
    for (auto const& e : _offers)
        if (e.second.auctionId == l.id)
        {
            returned.push_back(e.second);
            trans->Append("UPDATE battlemon_owned SET guid = {} WHERE id = {} AND guid = 0", e.second.guid,
                          e.second.ownedId);
            trans->Append("UPDATE battlemon_auction_offer SET state = {} WHERE id = {}",
                          uint32(Rules::STATE_CANCELLED), e.second.id);
        }
    bool const refund = Rules::PayoutFor(l.kind, state) == Rules::Payout::ListerRefund;
    trans->Append("UPDATE battlemon_auction SET state = {}, payee_guid = {}, closed_at = {} WHERE id = {} AND state = {}",
                  uint32(state), refund ? l.seller : 0, Now(), l.id, uint32(Rules::STATE_ACTIVE));
    CharacterDatabase.DirectCommitTransaction(trans);

    _listings.erase(l.id);
    for (Offer const& o : returned)
    {
        _offers.erase(o.id);
        Sync(o.guid);
        Chat(o.guid, Acore::StringFormat("The listing for {} ended. Your {} is back in your storage.", l.name, o.name));
    }
    _payoutsDue = _payoutsDue || refund;
    Sync(l.seller);
    if (state == Rules::STATE_EXPIRED)
        Chat(l.seller, l.kind == Rules::KIND_BOUNTY
            ? "Your bounty for " + WantText(l.want) + " expired. The reward is on its way back by mail."
            : "Your listing for " + l.name + " expired. It is back in your storage.");
}

void BattlemonAuction::Update()
{
    std::lock_guard<std::mutex> guard(_lock);
    if (!Load())
        return;
    uint32 const now = Now();
    std::vector<Listing> expired;
    for (auto const& e : _listings)
        if (Rules::Expired(e.second.expiresAt, now))
            expired.push_back(e.second);
    for (Listing const& l : expired)
        Close(l, Rules::STATE_EXPIRED);
    PayOut();
}

// Mails every reward and sale price still owed. The mail and paid = 1 commit together, and _mailed keeps a payout
// whose commit is still queued from being sent twice. A restart re-reads the table, so nothing owed is ever lost.
void BattlemonAuction::PayOut()
{
    if (!_payoutsDue)
        return;
    QueryResult r = CharacterDatabase.Query(
        "SELECT a.id, a.kind, a.state, a.payee_guid, a.price, a.want_species, COALESCE(o.form_id, 0) "
        "FROM battlemon_auction a LEFT JOIN battlemon_owned o ON o.id = a.owned_id "
        "WHERE a.paid = 0 AND a.payee_guid <> 0 LIMIT 50");
    // Nothing visible yet may still mean a purchase whose commit is queued; Buy sets the flag again after it.
    _payoutsDue = r != nullptr;
    if (!r)
        return;
    do
    {
        Field* f = r->Fetch();
        uint32 const id = f[0].Get<uint32>();
        if (_mailed.count(id))
            continue;
        uint8 const kind = f[1].Get<uint8>();
        uint8 const state = f[2].Get<uint8>();
        uint32 const payee = f[3].Get<uint32>();
        uint32 const price = f[4].Get<uint32>();
        std::string const what = kind == Rules::KIND_SALE ? MonName(f[6].Get<uint32>()) : SpeciesName(f[5].Get<uint32>());
        std::string subject, body;
        switch (Rules::PayoutFor(kind, state))
        {
            case Rules::Payout::Lister:
                subject = "Battlemon auction: sold";
                body = "Your " + what + " sold. Here is the gold.";
                break;
            case Rules::Payout::Completer:
                subject = "Battlemon bounty reward";
                body = "Thank you for the " + what + ". Here is the reward.";
                break;
            case Rules::Payout::ListerRefund:
                subject = "Battlemon bounty returned";
                body = "Nobody brought you a " + what + ". Here is your reward back.";
                break;
            default:
                LOG_ERROR("module", "Battlemon: auction {} (kind {}, state {}) owes gold it should not; skipped.",
                          id, uint32(kind), uint32(state));
                _mailed.insert(id);
                continue;
        }
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        MailDraft(subject, body).AddMoney(price).SendMailTo(trans, MailReceiver(payee),
                                                            MailSender(MAIL_NORMAL, 0, MAIL_STATIONERY_AUCTION));
        trans->Append("UPDATE battlemon_auction SET paid = 1 WHERE id = {}", id);
        CharacterDatabase.CommitTransaction(trans);
        _mailed.insert(id);
    } while (r->NextRow());
}

// BM AHCLEAR, then one AH line per open listing, one AHOFFER line per offer the caller made or received, one AHDONE
// line per listing of theirs that closed in the last week (what was delivered where), and BM AHEND.
std::vector<std::string> BattlemonAuction::ListLines(uint32 guid) const
{
    std::vector<std::string> lines { "BM\tAHCLEAR" };
    uint32 const now = Now();
    // shortcut: every open listing is sent, newest first, capped at 300; page it if the house ever outgrows that.
    uint32 sent = 0;
    for (auto it = _listings.rbegin(); it != _listings.rend() && sent < 300; ++it, ++sent)
    {
        Listing const& l = it->second;
        uint32 const offers = static_cast<uint32>(std::count_if(_offers.begin(), _offers.end(),
            [&l](auto const& e) { return e.second.auctionId == l.id; }));
        lines.push_back(Acore::StringFormat(
            "BM\tAH\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", l.id, uint32(l.kind),
            CharName(l.seller), l.seller == guid ? 1 : 0, l.price, l.expiresAt > now ? l.expiresAt - now : 0,
            l.mon.form, l.mon.level, l.mon.shiny ? 1 : 0, std::string(1, l.gender), l.want.species, l.want.minLevel,
            uint32(l.want.shiny), l.want.form, offers, l.name));
    }
    for (auto const& e : _offers)
    {
        Offer const& o = e.second;
        auto lit = _listings.find(o.auctionId);
        if (o.guid != guid && (lit == _listings.end() || lit->second.seller != guid))
            continue;
        lines.push_back(Acore::StringFormat("BM\tAHOFFER\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", o.id, o.auctionId,
                                            CharName(o.guid), o.guid == guid ? 1 : 0, o.mon.form, o.mon.level,
                                            o.mon.shiny ? 1 : 0, std::string(1, o.gender), o.name));
    }
    if (QueryResult r = CharacterDatabase.Query(
            "SELECT a.id, a.kind, a.state, a.seller_guid, a.price, a.paid, a.want_species, COALESCE(o.form_id, 0) "
            "FROM battlemon_auction a LEFT JOIN battlemon_owned o ON o.id = a.owned_id "
            "WHERE a.state <> {} AND (a.seller_guid = {} OR a.buyer_guid = {}) AND a.closed_at > {} "
            "ORDER BY a.closed_at DESC LIMIT 30",
            uint32(Rules::STATE_ACTIVE), guid, guid, now > 7 * 86400 ? now - 7 * 86400 : 0))
    {
        do
        {
            Field* f = r->Fetch();
            lines.push_back(Acore::StringFormat("BM\tAHDONE\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", f[0].Get<uint32>(),
                                                uint32(f[1].Get<uint8>()), uint32(f[2].Get<uint8>()),
                                                f[3].Get<uint32>() == guid ? "S" : "B", f[4].Get<uint32>(),
                                                uint32(f[5].Get<uint8>()), f[6].Get<uint32>(), f[7].Get<uint32>()));
        } while (r->NextRow());
    }
    lines.push_back(Acore::StringFormat("BM\tAHEND\t{}", sent));
    return lines;
}

class BattlemonAuctionWorldScript : public WorldScript
{
public:
    BattlemonAuctionWorldScript() : WorldScript("BattlemonAuctionWorldScript", { WORLDHOOK_ON_UPDATE }) { }

    void OnUpdate(uint32 diff) override
    {
        _ms += diff;
        if (_ms < 10000)
            return;
        _ms = 0;
        sBattlemonAuction->Update();
    }

private:
    uint32 _ms = 0;
};

void AddSC_battlemon_auction()
{
    new BattlemonAuctionWorldScript();
}
