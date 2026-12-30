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

#include "ItemIdentity.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Item.h"
#include "ItemHistoryRules.h"
#include "Log.h"
#include "PetDefines.h"
#include "Player.h"
#include "SharedDefines.h"
#include "Timer.h"
#include <algorithm>
#include <mutex>

ItemIdentityMgr* ItemIdentityMgr::instance()
{
    static ItemIdentityMgr instance;
    return &instance;
}

bool ItemIdentityMgr::CanHaveIdentity(ItemTemplate const& proto, int32 randomPropertyId)
{
    return (proto.Class == ITEM_CLASS_WEAPON || proto.Class == ITEM_CLASS_ARMOR) && proto.GetMaxStackSize() == 1 &&
        randomPropertyId >= 0;
}

void ItemIdentityMgr::LoadFromDB()
{
    uint32 const oldMSTime = getMSTime();

    // Item guids are only reused after a restart, so releasing the lost ones here covers every way an item can be
    // deleted, bulk SQL included.
    CharacterDatabase.DirectExecute("UPDATE item_identity ii LEFT JOIN item_instance i ON i.guid = ii.item_guid "
        "SET ii.item_guid = NULL WHERE ii.item_guid IS NOT NULL AND i.guid IS NULL");

    std::unique_lock guard(_lock);
    _identities.clear();
    _byItem.clear();
    _lastSerial.clear();
    _nextId = 1;

    QueryResult result = CharacterDatabase.Query("SELECT id, item_guid, item_entry, creator_guid, creator_name, "
        "created_at, serial, label, name, description, look_entry, flags, title_id, engraving_id, "
        "effect_id FROM item_identity");
    if (!result)
    {
        LOG_INFO("server.loading", ">> Loaded 0 item identities.");
        return;
    }

    do
    {
        Field* fields = result->Fetch();
        ItemIdentity identity;
        identity.Id = fields[0].Get<uint32>();
        identity.ItemGuid = fields[1].IsNull() ? 0 : fields[1].Get<uint32>();
        identity.ItemEntry = fields[2].Get<uint32>();
        identity.CreatorGuid = fields[3].Get<uint32>();
        identity.CreatorName = fields[4].Get<std::string>();
        identity.CreatedAt = fields[5].Get<uint32>();
        identity.Serial = fields[6].Get<uint32>();
        identity.Label = ItemLabel(fields[7].Get<uint8>());
        identity.Name = fields[8].Get<std::string>();
        identity.Description = fields[9].Get<std::string>();
        identity.LookEntry = fields[10].Get<uint32>();
        identity.Flags = fields[11].Get<uint8>();
        identity.TitleId = fields[12].Get<uint8>();
        identity.EngravingId = fields[13].Get<uint8>();
        identity.EffectId = fields[14].Get<uint8>();

        _nextId = std::max(_nextId, identity.Id + 1);
        uint32& lastSerial = _lastSerial[identity.ItemEntry];
        lastSerial = std::max(lastSerial, identity.Serial);
        if (identity.ItemGuid)
            _byItem[identity.ItemGuid] = identity.Id;
        uint32 const id = identity.Id;
        _identities[id] = std::move(identity);
    } while (result->NextRow());

    LOG_INFO("server.loading", ">> Loaded {} item identities in {} ms", _identities.size(),
        GetMSTimeDiffToNow(oldMSTime));
}

Optional<ItemIdentity> ItemIdentityMgr::Get(uint32 id) const
{
    std::shared_lock guard(_lock);
    auto const itr = _identities.find(id);
    if (itr == _identities.end())
        return std::nullopt;
    return itr->second;
}

uint32 ItemIdentityMgr::GetLook(uint32 id) const
{
    std::shared_lock guard(_lock);
    auto const itr = _identities.find(id);
    return itr == _identities.end() ? 0 : itr->second.LookEntry;
}

uint8 ItemIdentityMgr::GetEffect(uint32 id) const
{
    std::shared_lock guard(_lock);
    auto const itr = _identities.find(id);
    return itr == _identities.end() ? 0 : itr->second.EffectId;
}

void ItemIdentityMgr::Attach(Item& item)
{
    uint32 id = 0;
    bool entryChanged = false;
    {
        std::shared_lock guard(_lock);
        auto const itr = _byItem.find(item.GetGUID().GetCounter());
        if (itr != _byItem.end())
        {
            id = itr->second;
            // A wrapped gift has the paper's entry for the time being.
            entryChanged = !item.IsWrapped() && _identities.at(id).ItemEntry != item.GetEntry();
        }
    }
    item.SetIdentityId(id);

    // A faction change swaps some items for the other side's version.
    if (entryChanged)
    {
        std::unique_lock guard(_lock);
        ItemIdentity& identity = _identities.at(id);
        identity.ItemEntry = item.GetEntry();
        CharacterDatabase.Execute(BuildSave(identity));
    }
}

void ItemIdentityMgr::CreateForCraft(Item& item, Player const& crafter)
{
    ItemTemplate const* proto = item.GetTemplate();
    if (GetItemQualityRank(proto->Quality) < ITEM_QUALITY_RARE || item.GetIdentityId() ||
        !CanHaveIdentity(*proto, item.GetItemRandomPropertyId()))
        return;

    ItemIdentity identity;
    identity.CreatorGuid = crafter.GetGUID().GetCounter();
    identity.CreatorName = crafter.GetName();
    Create(item, std::move(identity), true);
}

void ItemIdentityMgr::CreateForDeed(Item& item)
{
    ItemTemplate const* proto = item.GetTemplate();
    if (GetItemQualityRank(proto->Quality) >= ITEM_QUALITY_EPIC && !item.GetIdentityId() &&
        CanHaveIdentity(*proto, item.GetItemRandomPropertyId()))
        Create(item, ItemIdentity(), false);
}

void ItemIdentityMgr::Create(Item& item, ItemIdentity identity, bool isMade)
{
    identity.ItemGuid = item.GetGUID().GetCounter();
    identity.ItemEntry = item.GetEntry();
    identity.CreatedAt = uint32(GameTime::GetGameTime().count());
    {
        std::unique_lock guard(_lock);
        identity.Id = _nextId++;
        if (isMade)
            identity.Serial = ++_lastSerial[identity.ItemEntry];
        _byItem[identity.ItemGuid] = identity.Id;
        _identities[identity.Id] = identity;
    }
    item.SetIdentityId(identity.Id);

    // Not left to the item's own save: the item can move on (improved bank) before that, and the ID must stay taken.
    CharacterDatabase.Execute(BuildSave(identity));
}

uint32 ItemIdentityMgr::CreateForPetCrate(Item& crate, CharacterDatabaseTransaction trans)
{
    ItemIdentity identity;
    identity.ItemGuid = crate.GetGUID().GetCounter();
    identity.ItemEntry = crate.GetEntry();
    std::unique_lock guard(_lock);
    identity.Id = _nextId++;
    _byItem[identity.ItemGuid] = identity.Id;
    _identities[identity.Id] = identity;
    crate.SetIdentityId(identity.Id);
    trans->Append(BuildSave(identity));
    return identity.Id;
}

void ItemIdentityMgr::SetLabel(Item const& item, ItemLabel label)
{
    std::unique_lock guard(_lock);
    auto const itr = _identities.find(item.GetIdentityId());
    if (itr == _identities.end())
        return;

    itr->second.Label = label;
    CharacterDatabase.Execute(BuildSave(itr->second));
}

void ItemIdentityMgr::SetChoice(uint32 id, ItemChoiceKind kind, uint8 choice, CharacterDatabaseTransaction trans)
{
    std::unique_lock guard(_lock);
    auto const itr = _identities.find(id);
    if (itr == _identities.end())
        return;

    ItemIdentity& identity = itr->second;
    switch (kind)
    {
        case ItemChoiceKind::Title:
            identity.TitleId = choice;
            break;
        case ItemChoiceKind::Engraving:
            identity.EngravingId = choice;
            break;
        case ItemChoiceKind::Effect:
            identity.EffectId = choice;
            break;
    }
    trans->Append(BuildSave(identity));
}

bool ItemIdentityMgr::Personalize(uint32 id, Player const& maker, std::string const& name,
    std::string const& description, uint32 lookEntry, CharacterDatabaseTransaction trans)
{
    std::unique_lock guard(_lock);
    auto const itr = _identities.find(id);
    if (itr == _identities.end() || !itr->second.MayBePersonalizedBy(maker.GetGUID().GetCounter()))
        return false;

    ItemIdentity& identity = itr->second;
    identity.Name = name;
    identity.Description = description;
    identity.LookEntry = lookEntry;
    identity.Flags |= ITEM_IDENTITY_PERSONALIZED;
    trans->Append(BuildSave(identity));
    return true;
}

bool ItemIdentityMgr::ClearText(uint32 id)
{
    std::unique_lock guard(_lock);
    auto const itr = _identities.find(id);
    if (itr == _identities.end())
        return false;

    itr->second.Name.clear();
    itr->second.Description.clear();
    CharacterDatabase.Execute(BuildSave(itr->second));
    return true;
}

void ItemIdentityMgr::Donate(uint32 id, CharacterDatabaseTransaction trans)
{
    std::unique_lock guard(_lock);
    auto const itr = _identities.find(id);
    if (itr == _identities.end())
        return;

    itr->second.Flags |= ITEM_IDENTITY_DONATED;
    trans->Append(BuildSave(itr->second));
}

void ItemIdentityMgr::LogEvent(ItemIdentity const& identity, ItemIdentityEvent event, uint32 accountId,
    uint32 playerGuid, CharacterDatabaseTransaction trans)
{
    CharacterDatabasePreparedStatement* stmt = CharacterDatabase.GetPreparedStatement(CHAR_INS_ITEM_IDENTITY_LOG);
    stmt->SetData(0, identity.Id);
    stmt->SetData(1, uint8(event));
    stmt->SetData(2, uint32(GameTime::GetGameTime().count()));
    stmt->SetData(3, accountId);
    stmt->SetData(4, playerGuid);
    stmt->SetData(5, identity.Name);
    stmt->SetData(6, identity.Description);
    CharacterDatabase.ExecuteOrAppend(trans, stmt);
}

void ItemIdentityMgr::OnItemSave(Item const& item, CharacterDatabaseTransaction trans)
{
    uint32 const id = item.GetIdentityId();
    if (!id)
        return;

    uint32 const itemGuid = item.GetGUID().GetCounter();
    uint32 const owner = item.GetOwnerGUID().GetCounter();  // 0 in a guild bank or the account bank
    std::unique_lock guard(_lock);
    auto const itr = _identities.find(id);
    if (itr == _identities.end())
        return;

    ItemIdentity& identity = itr->second;

    // The pet in a crate belongs to whoever last held the crate: that is who gets it back if the crate is ever lost.
    if (identity.ItemEntry == ITEM_PET_CRATE && owner)
        trans->Append("UPDATE account_pet p JOIN pet_crate c ON c.pet_id = p.pet_id JOIN characters o ON o.guid = {} "
            "SET p.account = o.account WHERE c.crate = {}", owner, id);

    bool const moved = identity.ItemGuid != itemGuid;
    bool const handedOver = owner && identity.CreatorGuid && owner != identity.CreatorGuid &&
        !(identity.Flags & ITEM_IDENTITY_CHANGED_HANDS);
    if (!moved && !handedOver)
        return;

    if (moved)
    {
        _byItem.erase(identity.ItemGuid);
        _byItem[itemGuid] = id;
        identity.ItemGuid = itemGuid;
    }
    if (handedOver)
        identity.Flags |= ITEM_IDENTITY_CHANGED_HANDS;
    trans->Append(BuildSave(identity));
}

CharacterDatabasePreparedStatement* ItemIdentityMgr::BuildSave(ItemIdentity const& identity)
{
    CharacterDatabasePreparedStatement* stmt = CharacterDatabase.GetPreparedStatement(CHAR_REP_ITEM_IDENTITY);
    stmt->SetData(0, identity.Id);
    if (identity.ItemGuid)
        stmt->SetData(1, identity.ItemGuid);
    else
        stmt->SetData(1, nullptr);
    stmt->SetData(2, identity.ItemEntry);
    stmt->SetData(3, identity.CreatorGuid);
    stmt->SetData(4, identity.CreatorName);
    stmt->SetData(5, identity.CreatedAt);
    stmt->SetData(6, identity.Serial);
    stmt->SetData(7, uint8(identity.Label));
    stmt->SetData(8, identity.Name);
    stmt->SetData(9, identity.Description);
    stmt->SetData(10, identity.LookEntry);
    stmt->SetData(11, identity.Flags);
    stmt->SetData(12, identity.TitleId);
    stmt->SetData(13, identity.EngravingId);
    stmt->SetData(14, identity.EffectId);
    return stmt;
}
