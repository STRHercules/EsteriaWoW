#ifndef BATTLEMON_TRADE_H
#define BATTLEMON_TRADE_H

#include "Define.h"
#include "ObjectGuid.h"

#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class Player;
struct BattlemonOwned;

// Pokemon-for-Pokemon trading between two online players, in range or remotely. The server owns the whole
// exchange: invite, accept, each side's offer, a confirmation from both, then one all-or-nothing database update.
// Changing an offer cancels both confirmations, so nobody can swap what was agreed after the fact.
// Requests (addon -> server): TRADE <INVITE name | ACCEPT | DECLINE | CANCEL | OFFER ownedId | CONFIRM | STATE>.
//
// Wonder Trade: TRADE WONDER ownedId puts a Pokemon up for a random one. Two trainers wonder-trading at the same time
// swap; a trainer nobody pairs with within Battlemon.Trade.WonderWait seconds gets one from the reserve stash
// (battlemon_wonder_stash) and theirs goes in. TRADE WONDERCANCEL withdraws while waiting.
// Replies: BM WONDER WAIT ownedId | BM WONDER DONE <from> <form> <level> <shiny> <gender> <move1-4> <name> <ot>
// (from is the other trainer's name, empty for the stash) | BM WONDER END reason.
class BattlemonTrade
{
public:
    static BattlemonTrade* instance();

    void LoadConfig();
    void Handle(Player* player, std::string const& arg);
    void OnLogout(Player* player);
    // Drops invitations and trades nobody is answering; called every few seconds.
    void Expire();

private:
    struct Session
    {
        ObjectGuid side[2];       // [0] invited [1]
        bool accepted = false;
        uint32 offer[2] = {0, 0}; // battlemon_owned.id each side puts up, 0 = nothing
        bool confirmed[2] = {false, false};
        bool committing = false;  // set once both have confirmed, so a repeated click cannot start a second commit
        uint32 touched = 0;       // unix seconds of the last change
    };

    struct WonderEntry
    {
        ObjectGuid player;
        uint32 ownedId = 0;
        uint32 since = 0; // unix seconds it was put up
    };

    BattlemonTrade() = default;

    std::shared_ptr<Session> Find(ObjectGuid guid);
    bool InRange(Player* a, Player* b) const;
    void Send(Session const& s);
    void Close(std::shared_ptr<Session> const& s, std::string const& why);
    void Commit(std::shared_ptr<Session> const& s, Player* a, Player* b);
    // Gives id[i] (owned by guid[i], 0 for none) to guid[1 - i] in one statement, all or nothing. True if it happened.
    bool MoveOwners(uint32 const (&guid)[2], uint32 const (&id)[2]);
    // What happens to a trainer after a trade: their party slot, follower, collection and any trade evolution.
    void Arrived(Player* who, uint32 gave, BattlemonOwned const& gaveRow, uint32 got);

    void HandleWonder(Player* player, std::string const& verb, std::string const& rest, bool inTrade);
    bool WonderAllowed(Player* player, uint32 ownedId);
    void WonderSwap(Player* a, uint32 idA, Player* b, uint32 idB);
    void WonderStash(Player* player, uint32 ownedId);
    void WonderDone(Player* player, BattlemonOwned const& got, std::string const& from);
    void SeedStash();

    bool _enabled = true;
    bool _remote = true;
    float _distance = 40.0f;
    bool _wonder = true;
    uint32 _wonderWait = 10;
    uint32 _wonderSeed = 200;
    bool _seedChecked = false;

    std::mutex _lock;
    std::unordered_map<ObjectGuid, std::shared_ptr<Session>> _sessions; // both sides point at the same Session
    std::vector<WonderEntry> _wonderQueue;                             // under _lock
};

#define sBattlemonTrade BattlemonTrade::instance()

#endif
