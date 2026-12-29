# Reputation tokens

Reputation belongs to the account, and what an account has earned can be put into a token that is traded, mailed or sold.

- **One balance per account.** `account_reputation` holds what was earned on top of a character's starting reputation.
  The migration keeps the highest value of an account's characters for each faction. Hidden factions (profession
  specializations) stay with the character. The code is `src/server/game/Reputation/AccountReputation.*`.
- **Banked reputation.** Gains past Exalted keep counting and are shown on the reputation page.
- **Making a token.** Character window, Reputation, *Make token*: 100, 500, 1,000, 5,000 or 10,000. Only earned
  reputation can leave, and never below Neutral. Ranks drop with it, so vendors can lock again.
  The Oracles and the Frenzyheart have no tokens: changing sides sets either to Honored for free.
- **Using a token** adds exactly its amount, with no bonus or spillover, to the whole account.
- **Nothing is created or lost.** The balance and the item are saved in one transaction, and balances are saved as
  changes rather than totals. A token's faction and amount are its item template; its maker is the item's creator.
- **Bots** use their account's standing but never change it, and cannot make or use tokens.

Limits: faction changes and offline GM quest completion still edit `character_reputation`, which shared factions ignore.
Wanted points and warrants stay with the character.

Install: `data/sql/updates/pending_db_characters/rev_20261229100000000_account_reputation.sql`, then
`data/sql/db-world/esteria_reputation.sql` in this module. Clients need the items too: `tools/client_items.py`.

Tests: `python modules/mod-esteria-reputation/tests/reputation_mysql.py` and `AccountReputationTest` in the unit tests.
