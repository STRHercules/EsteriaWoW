// Standalone check for src/BattlemonAuctionRules.h; tests/test_auctionrules.py compiles and runs it.
#include "BattlemonAuctionRules.h"

#include <cstdio>

using namespace BattlemonAuctionRules;

#define CHECK(x)                                             \
    do                                                       \
    {                                                        \
        if (!(x))                                            \
        {                                                    \
            std::printf("FAIL line %d: %s\n", __LINE__, #x); \
            return 1;                                        \
        }                                                    \
    } while (0)

int main()
{
    // Prices: at least a copper, at most what one mail and an int32 carry.
    CHECK(!ValidPrice(0));
    CHECK(ValidPrice(1));
    CHECK(ValidPrice(MAX_PRICE));
    CHECK(!ValidPrice(uint64_t(MAX_PRICE) + 1));
    CHECK(MAX_PRICE <= 2147483647u);

    // A wish needs a species; level and shiny must be in range.
    Want any;
    CHECK(!ValidWant(any));
    Want pikachu;
    pikachu.species = 25;
    CHECK(ValidWant(pikachu));
    Want bad = pikachu;
    bad.shiny = 3;
    CHECK(!ValidWant(bad));
    bad = pikachu;
    bad.minLevel = 101;
    CHECK(!ValidWant(bad));

    Mon const lowPika { 25, 25, 5, false };
    Mon const shinyPika { 25, 25, 40, true };
    Mon const capPika { 25, 9001, 40, false };
    Mon const raichu { 26, 26, 50, false };

    // Species alone: any Pikachu of any level, shiny or not, any form.
    CHECK(Matches(pikachu, lowPika));
    CHECK(Matches(pikachu, shinyPika));
    CHECK(Matches(pikachu, capPika));
    CHECK(!Matches(pikachu, raichu));      // its evolution is not what was asked for
    CHECK(!Matches(any, lowPika));         // an empty wish matches nothing

    // Level is a floor.
    Want lv30 = pikachu;
    lv30.minLevel = 30;
    CHECK(!Matches(lv30, lowPika));
    CHECK(Matches(lv30, shinyPika));
    CHECK(Matches(lv30, Mon { 25, 25, 30, false })); // exactly the floor counts

    // Shiny: yes, no, or either.
    Want shiny = pikachu;
    shiny.shiny = SHINY_YES;
    CHECK(Matches(shiny, shinyPika));
    CHECK(!Matches(shiny, capPika));
    Want plain = pikachu;
    plain.shiny = SHINY_NO;
    CHECK(!Matches(plain, shinyPika));
    CHECK(Matches(plain, capPika));

    // A form, when named, must be that form.
    Want cap = pikachu;
    cap.form = 9001;
    CHECK(Matches(cap, capPika));
    CHECK(!Matches(cap, lowPika));

    // Expiry happens on the second the listing reaches its end.
    CHECK(!Expired(1000, 999));
    CHECK(Expired(1000, 1000));
    CHECK(Expired(1000, 5000));
    CHECK(DURATION == 48u * 3600u);

    // Who gets gold when a listing closes.
    CHECK(PayoutFor(KIND_SALE, STATE_DONE) == Payout::Lister);
    CHECK(PayoutFor(KIND_SALE, STATE_EXPIRED) == Payout::None);     // the Pokemon goes back, no gold moved
    CHECK(PayoutFor(KIND_SALE, STATE_CANCELLED) == Payout::None);
    CHECK(PayoutFor(KIND_TRADE, STATE_DONE) == Payout::None);       // Pokemon for Pokemon
    CHECK(PayoutFor(KIND_TRADE, STATE_EXPIRED) == Payout::None);
    CHECK(PayoutFor(KIND_BOUNTY, STATE_DONE) == Payout::Completer);
    CHECK(PayoutFor(KIND_BOUNTY, STATE_EXPIRED) == Payout::ListerRefund);
    CHECK(PayoutFor(KIND_BOUNTY, STATE_CANCELLED) == Payout::ListerRefund);
    CHECK(PayoutFor(KIND_BOUNTY, STATE_ACTIVE) == Payout::None);    // nothing is owed while it is open
    CHECK(PayoutFor(KIND_SALE, STATE_ACTIVE) == Payout::None);
    std::puts("ok");
    return 0;
}
