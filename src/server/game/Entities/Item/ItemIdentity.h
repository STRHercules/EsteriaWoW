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

#ifndef _ITEM_IDENTITY_H
#define _ITEM_IDENTITY_H

#include "DatabaseEnvFwd.h"
#include "Define.h"
#include "Optional.h"
#include <shared_mutex>
#include <string>
#include <unordered_map>

class Item;
class Player;
enum class ItemChoiceKind : uint8;
struct ItemTemplate;

enum class ItemLabel : uint8
{
    None        = 0,
    Mastercraft = 1
};

enum ItemIdentityFlags : uint8
{
    ITEM_IDENTITY_PERSONALIZED  = 0x1,  // the maker has used their one chance
    ITEM_IDENTITY_CHANGED_HANDS = 0x2,  // someone other than the maker has owned it
    ITEM_IDENTITY_DONATED       = 0x4   // destroyed for the museum, which shows this row
};

enum class ItemIdentityEvent : uint8
{
    Personalized = 1,
    Reported     = 2,
    Cleared      = 3,
    Donated      = 4
};

struct ItemIdentity
{
    uint32 Id = 0;
    uint32 ItemGuid = 0;            // 0 once the item is gone; the identity itself is never deleted
    uint32 ItemEntry = 0;
    uint32 CreatorGuid = 0;         // 0 when nobody recorded who made it
    std::string CreatorName;        // as it was when the item was made
    uint32 CreatedAt = 0;
    uint32 Serial = 0;              // nth of its entry made on this realm, 0 when it was found instead
    ItemLabel Label = ItemLabel::None;
    std::string Name;
    std::string Description;
    uint32 LookEntry = 0;           // the item whose appearance it wears, 0 for its own
    uint8 Flags = 0;                // ItemIdentityFlags
    uint8 TitleId = 0;              // these three from the lists in ItemHistoryRules.h
    uint8 EngravingId = 0;
    uint8 EffectId = 0;

    [[nodiscard]] bool MayBePersonalizedBy(uint32 playerGuid) const
    {
        return CreatorGuid && CreatorGuid == playerGuid && !Flags;
    }
};

// A permanent ID for one physical item. Item guids are reused after a restart and some systems recreate an item under
// a new guid, so neither can name an item for good. The ID travels in ITEM_FIELD_PROPERTY_SEED, which the client gets
// with every item it is shown and which only random-suffix items use; those can't have an identity.
class ItemIdentityMgr
{
public:
    static ItemIdentityMgr* instance();

    static bool CanHaveIdentity(ItemTemplate const& proto, int32 randomPropertyId);

    // Must run before any item is loaded or created.
    void LoadFromDB();

    [[nodiscard]] Optional<ItemIdentity> Get(uint32 id) const;
    [[nodiscard]] uint32 GetLook(uint32 id) const;
    [[nodiscard]] uint8 GetEffect(uint32 id) const;

    // Puts the stored identity, if any, on an item just loaded from the database.
    void Attach(Item& item);

    // Gives a freshly crafted item its identity.
    void CreateForCraft(Item& item, Player const& crafter);

    // Gives an epic or better item its identity the first time it does something worth remembering.
    void CreateForDeed(Item& item);

    // Gives a Pet Crate the ID its pet is stored under. No maker and no date: the crate's own tooltip says it all.
    uint32 CreateForPetCrate(Item& crate, CharacterDatabaseTransaction trans);

    void SetLabel(Item const& item, ItemLabel label);

    // A title, engraving or effect the owner has earned, 0 for none.
    void SetChoice(uint32 id, ItemChoiceKind kind, uint8 choice, CharacterDatabaseTransaction trans);

    // The maker's one chance, already checked for content. False when it is used up or the item has had another owner.
    bool Personalize(uint32 id, Player const& maker, std::string const& name, std::string const& description,
        uint32 lookEntry, CharacterDatabaseTransaction trans);

    // Takes the maker's words off for good; the item, its look and its signature stay.
    bool ClearText(uint32 id);

    // Marks an item its owner gives to the museum; the caller destroys the item in the same transaction.
    void Donate(uint32 id, CharacterDatabaseTransaction trans);

    // Who wrote, reported, cleared or donated what. Account and character are 0 for the console.
    static void LogEvent(ItemIdentity const& identity, ItemIdentityEvent event, uint32 accountId, uint32 playerGuid,
        CharacterDatabaseTransaction trans = nullptr);

    // Called whenever the item row is written, in the same transaction: follows the item to a new guid and notices
    // when it leaves its maker.
    void OnItemSave(Item const& item, CharacterDatabaseTransaction trans);

private:
    void Create(Item& item, ItemIdentity identity, bool isMade);
    static CharacterDatabasePreparedStatement* BuildSave(ItemIdentity const& identity);

    // shortcut: every identity stays in memory, roughly 200 bytes each; load on demand past a million
    std::unordered_map<uint32 /*id*/, ItemIdentity> _identities;
    std::unordered_map<uint32 /*item guid*/, uint32 /*id*/> _byItem;
    std::unordered_map<uint32 /*entry*/, uint32> _lastSerial;
    uint32 _nextId = 1;
    mutable std::shared_mutex _lock;    // maps update on several threads
};

#define sItemIdentityMgr ItemIdentityMgr::instance()

#endif
