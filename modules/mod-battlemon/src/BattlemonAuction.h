#ifndef BATTLEMON_AUCTION_H
#define BATTLEMON_AUCTION_H

#include "BattlemonAuctionRules.h"
#include "Define.h"

#include <map>
#include <mutex>
#include <string>
#include <unordered_set>
#include <vector>

class Player;

// The Battlemon Auction House: Pokemon for gold (sale), Pokemon for a Pokemon that matches a wish (trade, with
// offers the lister picks from), and gold for a Pokemon that matches a wish (bounty).
//
// Escrow is the convention the sealed balls and the Day Care already use: a listed or offered Pokemon keeps its
// battlemon_owned row with guid = 0, so it is in nobody's collection and cannot battle, trade, seal or be released;
// battlemon_auction / battlemon_auction_offer remember whose it is. A bounty's gold is taken when it is posted.
// Pokemon are delivered by writing the new owner into battlemon_owned, which works whether they are online or not;
// gold is delivered by mail (a payout queue: battlemon_auction.payee_guid with paid = 0, mailed from the world thread).
//
// Requests (addon -> server): AUCTION <LIST | SELL id copper | TRADE id species level shiny form |
// BOUNTY species level shiny form copper | BUY auction | OFFER auction id | WITHDRAW offer | ACCEPT offer |
// FULFIL auction id | CANCEL auction>.
class BattlemonAuction
{
public:
    static BattlemonAuction* instance();

    void Handle(Player* player, std::string const& arg);
    // Expires listings and mails the gold that is owed. World thread only (mail touches online mailboxes).
    void Update();

private:
    struct Listing
    {
        uint32 id = 0;
        uint8 kind = 0;
        uint32 seller = 0;
        uint32 ownedId = 0; // the escrowed Pokemon (sale, trade); 0 for a bounty
        uint32 price = 0;   // copper: the sale price or the bounty reward
        uint32 expiresAt = 0;
        BattlemonAuctionRules::Want want;
        BattlemonAuctionRules::Mon mon; // the escrowed Pokemon, for browsing
        char gender = 'N';
        std::string name;
    };

    struct Offer
    {
        uint32 id = 0;
        uint32 auctionId = 0;
        uint32 guid = 0;
        uint32 ownedId = 0;
        BattlemonAuctionRules::Mon mon;
        char gender = 'N';
        std::string name;
    };

    BattlemonAuction() = default;

    // Everything below runs with _lock held.
    bool Load();
    std::string List(Player* player, uint8 kind, uint32 ownedId, uint32 price, BattlemonAuctionRules::Want const& want);
    std::string Buy(Player* player, uint32 auctionId);
    std::string MakeOffer(Player* player, uint32 auctionId, uint32 ownedId);
    std::string Withdraw(Player* player, uint32 offerId);
    std::string Accept(Player* player, uint32 offerId);
    std::string Fulfil(Player* player, uint32 auctionId, uint32 ownedId);
    std::string Cancel(Player* player, uint32 auctionId);
    void Close(Listing const& listing, uint8 state);
    void PayOut();
    bool Escrowable(Player* player, uint32 ownedId, Listing& describe, std::string& why);
    bool CheckWant(BattlemonAuctionRules::Want const& want) const;
    std::string WantText(BattlemonAuctionRules::Want const& want) const;
    uint32 OpenListings(uint32 guid) const;
    uint32 OpenOffers(uint32 guid) const;
    std::vector<std::string> ListLines(uint32 guid) const;

    std::mutex _lock;
    bool _loaded = false;
    bool _ready = false;       // both tables exist; nothing that moves gold runs without them
    bool _payoutsDue = true;   // re-checked until a scan finds nothing unpaid
    uint32 _nextListing = 1;   // ids are handed out here so a listing is known before its insert commits
    uint32 _nextOffer = 1;
    std::map<uint32, Listing> _listings;
    std::map<uint32, Offer> _offers;
    std::unordered_set<uint32> _mailed; // payouts sent this run whose paid = 1 may not have committed yet
};

#define sBattlemonAuction BattlemonAuction::instance()

#endif
