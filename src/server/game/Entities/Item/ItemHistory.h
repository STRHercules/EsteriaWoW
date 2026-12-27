/*
 * This file is part of the AzerothCore Project. See AUTHORS file for Copyright information
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the
 * Free Software Foundation; either version 2 of the License, or (at your
 * option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but WITHOUT
 * ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or
 * FITNESS FOR A PARTICULAR PURPOSE. See the GNU General Public License for
 * more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#ifndef _ITEM_HISTORY_H
#define _ITEM_HISTORY_H

#include "DatabaseEnvFwd.h"
#include "Define.h"
#include "ItemHistoryRules.h"
#include "Optional.h"
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Item;
class Player;

struct ItemOwner
{
    std::string Name;           // as it was when they first wore it
    uint32 FirstOwned = 0;
    uint32 Familiarity = 0;     // kept when they part with it, and there again when they get it back
    bool Hidden = false;        // from the list others see
};

struct ItemHistory : ItemDeeds
{
    std::unordered_map<uint32 /*character guid*/, ItemOwner> Owners;

    // The day's limit. shortcut: forgotten on a restart; store it if realm restarts ever get frequent enough to matter
    uint32 Day = 0;
    uint32 EarnedToday = 0;

    [[nodiscard]] uint32 GetFamiliarity(uint32 owner) const;
    // Whether anyone has come far enough with it for its history to show.
    [[nodiscard]] bool IsKnown() const;
    // Who wore it, newest last, without the hidden ones.
    [[nodiscard]] std::vector<std::string> GetOwnerNames(std::size_t most) const;
};

// What an item with an identity (ItemIdentityMgr) went through. The deeds belong to the item and survive every sale;
// familiarity belongs to the item and one owner. Counted in memory and written with the character that earned it.
class ItemHistoryMgr
{
public:
    static ItemHistoryMgr* instance();

    void LoadFromDB();

    [[nodiscard]] Optional<ItemHistory> Get(uint32 id) const;

    // Puts whoever wears it on the owner list.
    void AddOwner(uint32 id, Player const& owner);

    // Returns the tier the owner just reached, or None.
    ItemTier Credit(uint32 id, Player const& owner, ItemDeed deed, uint32 dailyCap);

    // False when they never wore it.
    bool SetHidden(uint32 id, Player const& owner, bool hidden);

    // How far its present owner has come with it.
    [[nodiscard]] ItemTier GetOwnerTier(Item const& item) const;

    // The enchantment whose glow the item shows, 0 for its own: only while its owner has the tier for it.
    [[nodiscard]] uint32 GetEffectEnchant(Item const& item) const;

    // Part of the character's own save.
    void Save(uint32 owner, CharacterDatabaseTransaction trans);

private:
    ItemOwner& Touch(ItemHistory& history, uint32 id, Player const& owner);

    // shortcut: every history stays in memory, like the identities; load on demand past a million
    std::unordered_map<uint32 /*identity*/, ItemHistory> _histories;
    std::unordered_map<uint32 /*character guid*/, std::unordered_set<uint32 /*identity*/>> _unsaved;
    mutable std::shared_mutex _lock;    // maps update on several threads
};

#define sItemHistoryMgr ItemHistoryMgr::instance()

#endif
