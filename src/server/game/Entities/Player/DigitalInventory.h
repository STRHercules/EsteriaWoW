/*
 * Copyright (C) 2016+ AzerothCore <www.azerothcore.org>, released under GNU AGPL v3 license.
 */

#ifndef ESTERIA_DIGITAL_INVENTORY_H
#define ESTERIA_DIGITAL_INVENTORY_H

#include "DatabaseEnvFwd.h"
#include "Define.h"
#include <chrono>
#include <map>
#include <set>
#include <string>
#include <vector>

class Item;
class Player;
class WorldPacket;

// These are virtual locations. Never return these items from slot-based inventory APIs.
class AC_GAME_API DigitalInventory
{
public:
    enum Scope : uint8
    {
        Carried, Bank
    };

    enum Action : uint8
    {
        Browse, Deposit, DepositAll, Withdraw, Split, Merge, Expand, Favorite, Activate, Use, Equip, Sell, SetTag, Unlock
    };

    // Guild bank (scope 2): tab sizes, expansion and prices ride on the same opcode as inventory snapshots.
    static void HandleGuild(Player& owner, WorldPacket& packet);

    explicit DigitalInventory(Player& owner, Scope scope = Carried) : _owner(owner), _scope(scope) { }
    ~DigitalInventory();
    static void LoadConfig();
    void Load(PreparedQueryResult metadata, PreparedQueryResult items);
    void Save(CharacterDatabaseTransaction trans);
    void Handle(WorldPacket& packet);
    void Update(uint32 diff);
    void ScheduleDeposit() { _scan = true; }
    // An item that just reached the bags stays there long enough to be dragged, equipped or confirmed.
    void HoldInBags(Item const* item);
    // An item being used or targeted by a cast must keep its slot until that is done.
    void Pin(Item const* item);
    // Bags are only a staging area: frees one carried slot by moving a depositable item (never `keep`) into storage.
    bool MakeRoom(Item const* keep = nullptr);
    // Limited-lifetime items keep counting down, and expire, while stored.
    void UpdateDurations(uint32 seconds, bool realTimeOnly);
    bool Active() const { return _active; }
    bool NearlyFull() const { return _items.size() * 5 >= size_t(_capacity) * 4; }
    uint32 Count(uint32 entry, Item const* skip = nullptr) const;
    uint32 CountLimit(uint32 category, Item const* skip) const;
    bool HasTool(uint32 category) const;
    uint32 Consume(uint32 entry, uint32 count);
    // Destroys one held item, whole stack; false when it is not here. The caller's save persists it.
    bool Destroy(uint32 guid);
    // Takes an item created outside the bags (e.g. a reward when the bags are full); the caller's save persists it.
    bool Store(Item* item);
    bool Failed() const { return _failed; }
    void DisconnectOnPersistenceFailure(char const* reason);
    // An optional caller-owned transaction commits item consumption and its reward together.
    bool Persist(CharacterDatabaseTransaction transaction = nullptr);
    // Account bank only: lazy synchronous load, and moving items out of the stock bank slots.
    void LoadBank();
    bool MigrateLegacyBank();
    bool Unlocked() const { return _unlocked; }
    // Player shops: what is held here, and taking one out (it leaves with its whole virtual stack; the player save persists it).
    std::vector<Item*> Items() const;
    Item* TakeForShop(uint32 guid);

private:
    struct StoredItem
    {
        Item* item;
        bool favorite = false;
        bool dirty = true;
        std::string tag;
        bool split = false;
    };

    bool CanDeposit(Item const* item) const;
    bool DepositItem(Item* item);
    Item* WithdrawItem(uint32 guid, bool makeRoom = true);
    bool CanAct() const;
    std::set<uint32> ActionItems() const;
    void Changed();
    void Send(uint32 request, uint8 status, std::string const& message);
    void MergeStacks(bool manual);
    bool DepositFrom(uint32 guid);
    bool WithdrawTo(uint32 guid);
    uint32 UpgradePrice() const;
    uint32 UpgradeSlots() const;
    Item* CloneStack(Item* source, uint32 count);
    void PerformItemAction(uint8 action, Item* item, uint64 target);

    // This reference points only to the containing Player, never to another player's lifetime.
    Player& _owner;
    Scope _scope;
    std::map<uint32, StoredItem> _items;
    std::vector<Item*> _deleted;
    std::vector<uint32> _removedInventory;
    std::vector<uint32> _removedStorage;
    std::map<uint32, uint32> _pinned;
    std::map<uint32, uint32> _fresh;
    uint32 _capacity = 256;
    uint32 _revision = 1;
    uint32 _sentRevision = 0;
    uint32 _elapsed = 0;
    uint32 _offset = 0;
    uint32 _pageSize = 20;
    uint32 _lastRequest = 0;
    uint32 _requestsInWindow = 0;
    std::chrono::steady_clock::time_point _requestWindow = std::chrono::steady_clock::now();
    uint8 _category = 0;
    bool _specialTabs = false;
    uint8 _sort = 0;
    std::string _search;
    bool _loaded = false;
    bool _active = false;
    bool _dirty = false;
    bool _timersDirty = false;
    bool _scan = false;
    bool _resend = false;
    bool _failed = false;
    bool _unlocked = false;
    bool _bankLoadAttempted = false;
};

#endif
