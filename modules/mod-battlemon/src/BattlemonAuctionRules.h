#ifndef BATTLEMON_AUCTION_RULES_H
#define BATTLEMON_AUCTION_RULES_H

// The rules of the Battlemon Auction House, apart from the networking and the database. Header-only and free of
// core types so tests/test_auctionrules.cpp can compile it on its own.

#include <cstdint>

namespace BattlemonAuctionRules
{
// battlemon_auction.kind
enum Kind : uint8_t
{
    KIND_SALE = 1,   // a Pokemon for gold
    KIND_TRADE = 2,  // a Pokemon for an offered Pokemon that matches `want`
    KIND_BOUNTY = 3  // gold (held by the house) for a Pokemon that matches `want`
};

// battlemon_auction.state and battlemon_auction_offer.state
enum State : uint8_t
{
    STATE_ACTIVE = 0,
    STATE_DONE = 1,      // sold / traded / fulfilled; an offer: accepted
    STATE_EXPIRED = 2,
    STATE_CANCELLED = 3  // an offer: withdrawn, or returned when its listing closed
};

// battlemon_auction.want_shiny
enum Shiny : uint8_t
{
    SHINY_ANY = 0,
    SHINY_YES = 1,
    SHINY_NO = 2
};

constexpr uint32_t DURATION = 48 * 3600;          // seconds a listing stays up
constexpr uint32_t MAX_LISTINGS = 10;             // open listings per trainer, all kinds together
constexpr uint32_t MAX_OFFERS = 10;               // open offers per trainer
constexpr uint32_t MAX_PRICE = 1000000000;        // 100,000 gold in copper: one mail carries it, int32 holds it
constexpr uint32_t MAX_WANT_LEVEL = 100; // not MAX_LEVEL: the core defines that as a macro

struct Want
{
    uint32_t species = 0;  // required
    uint32_t minLevel = 0; // 0 or 1 = any level
    uint8_t shiny = SHINY_ANY;
    uint32_t form = 0;     // battlemon_forms.id, 0 = any form of the species
};

struct Mon
{
    uint32_t species = 0;
    uint32_t form = 0;
    uint32_t level = 1;
    bool shiny = false;
};

inline bool ValidPrice(uint64_t copper)
{
    return copper >= 1 && copper <= MAX_PRICE;
}

inline bool ValidWant(Want const& w)
{
    return w.species != 0 && w.minLevel <= MAX_WANT_LEVEL && w.shiny <= SHINY_NO;
}

inline bool Matches(Want const& w, Mon const& m)
{
    if (!ValidWant(w) || m.species != w.species || m.level < w.minLevel)
        return false;
    if ((w.shiny == SHINY_YES && !m.shiny) || (w.shiny == SHINY_NO && m.shiny))
        return false;
    return !w.form || w.form == m.form;
}

// `now` past `expiresAt` (both unix seconds). A listing expires on the second it reaches its end.
inline bool Expired(uint32_t expiresAt, uint32_t now)
{
    return now >= expiresAt;
}

// Who is paid when a listing closes, and what each side gets. Only bounties and sales carry gold.
enum class Payout : uint8_t
{
    None,        // trades, and sales that close unsold (the Pokemon goes back, no gold moved)
    Lister,      // a sale was bought: the seller is paid
    Completer,   // a bounty was fulfilled: whoever handed over the Pokemon is paid
    ListerRefund // a bounty closed unfulfilled: the poster gets the reward back
};

inline Payout PayoutFor(uint8_t kind, uint8_t state)
{
    if (kind == KIND_SALE)
        return state == STATE_DONE ? Payout::Lister : Payout::None;
    if (kind == KIND_BOUNTY)
    {
        if (state == STATE_DONE)
            return Payout::Completer;
        if (state == STATE_EXPIRED || state == STATE_CANCELLED)
            return Payout::ListerRefund;
    }
    return Payout::None;
}
} // namespace BattlemonAuctionRules

#endif
