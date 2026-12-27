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

#include "ItemHistory.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "GameTime.h"
#include "Item.h"
#include "ItemIdentity.h"
#include "Log.h"
#include "Player.h"
#include "Timer.h"
#include <algorithm>
#include <mutex>

uint32 ItemHistory::GetFamiliarity(uint32 owner) const
{
    auto const itr = Owners.find(owner);
    return itr == Owners.end() ? 0 : itr->second.Familiarity;
}

bool ItemHistory::IsKnown() const
{
    return std::any_of(Owners.begin(), Owners.end(), [](auto const& owner)
    {
        return GetItemTier(owner.second.Familiarity) >= ItemTier::Known;
    });
}

std::vector<std::string> ItemHistory::GetOwnerNames(std::size_t most) const
{
    std::vector<ItemOwner const*> shown;
    for (auto const& [guid, owner] : Owners)
        if (!owner.Hidden)
            shown.push_back(&owner);
    std::sort(shown.begin(), shown.end(), [](ItemOwner const* a, ItemOwner const* b)
    {
        return a->FirstOwned != b->FirstOwned ? a->FirstOwned < b->FirstOwned : a->Name < b->Name;
    });

    std::vector<std::string> names;
    for (std::size_t i = shown.size() > most ? shown.size() - most : 0; i < shown.size(); ++i)
        names.push_back(shown[i]->Name);
    return names;
}

ItemHistoryMgr* ItemHistoryMgr::instance()
{
    static ItemHistoryMgr instance;
    return &instance;
}

void ItemHistoryMgr::LoadFromDB()
{
    uint32 const oldMSTime = getMSTime();

    std::unique_lock guard(_lock);
    _histories.clear();
    _unsaved.clear();

    if (QueryResult result = CharacterDatabase.Query(
        "SELECT identity_id, kills, bosses, blood_duels FROM item_history"))
        do
        {
            Field const* fields = result->Fetch();
            ItemHistory& history = _histories[fields[0].Get<uint32>()];
            history.Kills = fields[1].Get<uint32>();
            history.Bosses = fields[2].Get<uint32>();
            history.BloodDuels = fields[3].Get<uint32>();
        } while (result->NextRow());

    if (QueryResult result = CharacterDatabase.Query(
        "SELECT identity_id, owner_guid, owner_name, first_owned, familiarity, hidden FROM item_owner"))
        do
        {
            Field const* fields = result->Fetch();
            ItemOwner& owner = _histories[fields[0].Get<uint32>()].Owners[fields[1].Get<uint32>()];
            owner.Name = fields[2].Get<std::string>();
            owner.FirstOwned = fields[3].Get<uint32>();
            owner.Familiarity = fields[4].Get<uint32>();
            owner.Hidden = fields[5].Get<uint8>() != 0;
        } while (result->NextRow());

    LOG_INFO("server.loading", ">> Loaded {} item histories in {} ms", _histories.size(),
        GetMSTimeDiffToNow(oldMSTime));
}

Optional<ItemHistory> ItemHistoryMgr::Get(uint32 id) const
{
    std::shared_lock guard(_lock);
    auto const itr = _histories.find(id);
    if (itr == _histories.end())
        return std::nullopt;
    return itr->second;
}

ItemOwner& ItemHistoryMgr::Touch(ItemHistory& history, uint32 id, Player const& player)
{
    uint32 const guid = player.GetGUID().GetCounter();
    auto const [itr, isNew] = history.Owners.try_emplace(guid);
    if (isNew)
    {
        itr->second.Name = player.GetName();
        itr->second.FirstOwned = uint32(GameTime::GetGameTime().count());
    }
    _unsaved[guid].insert(id);
    return itr->second;
}

void ItemHistoryMgr::AddOwner(uint32 id, Player const& owner)
{
    std::unique_lock guard(_lock);
    ItemHistory& history = _histories[id];
    if (!history.Owners.contains(owner.GetGUID().GetCounter()))
        Touch(history, id, owner);
}

ItemTier ItemHistoryMgr::Credit(uint32 id, Player const& player, ItemDeed deed, uint32 dailyCap)
{
    uint32 const today = uint32(GameTime::GetGameTime().count() / DAY);
    std::unique_lock guard(_lock);
    ItemHistory& history = _histories[id];
    ItemOwner& owner = Touch(history, id, player);
    switch (deed)
    {
        case ItemDeed::Kill:
            ++history.Kills;
            break;
        case ItemDeed::Boss:
            ++history.Bosses;
            break;
        case ItemDeed::BloodDuel:
            ++history.BloodDuels;
            break;
    }

    if (history.Day != today)
    {
        history.Day = today;
        history.EarnedToday = 0;
    }
    uint32 const points = GetDeedPoints(deed, history.EarnedToday, dailyCap);
    history.EarnedToday += points;

    ItemTier const before = GetItemTier(owner.Familiarity);
    owner.Familiarity += points;
    ItemTier const after = GetItemTier(owner.Familiarity);
    return after > before ? after : ItemTier::None;
}

bool ItemHistoryMgr::SetHidden(uint32 id, Player const& player, bool hidden)
{
    std::unique_lock guard(_lock);
    auto const itr = _histories.find(id);
    if (itr == _histories.end() || !itr->second.Owners.contains(player.GetGUID().GetCounter()))
        return false;

    Touch(itr->second, id, player).Hidden = hidden;
    return true;
}

ItemTier ItemHistoryMgr::GetOwnerTier(Item const& item) const
{
    std::shared_lock guard(_lock);
    auto const itr = _histories.find(item.GetIdentityId());
    return itr == _histories.end() ? ItemTier::None :
        GetItemTier(itr->second.GetFamiliarity(item.GetOwnerGUID().GetCounter()));
}

uint32 ItemHistoryMgr::GetEffectEnchant(Item const& item) const
{
    uint32 const id = item.GetIdentityId();
    ItemChoice const* effect = id ? FindItemChoice(ItemChoiceKind::Effect, sItemIdentityMgr->GetEffect(id)) : nullptr;
    if (!effect || !sSpellItemEnchantmentStore.LookupEntry(effect->Value))
        return 0;

    return GetOwnerTier(item) >= effect->Tier ? effect->Value : 0;
}

void ItemHistoryMgr::Save(uint32 owner, CharacterDatabaseTransaction trans)
{
    std::unique_lock guard(_lock);
    auto const unsaved = _unsaved.extract(owner);
    if (!unsaved)
        return;

    for (uint32 const id : unsaved.mapped())
    {
        ItemHistory const& history = _histories.at(id);
        CharacterDatabasePreparedStatement* stmt = CharacterDatabase.GetPreparedStatement(CHAR_REP_ITEM_HISTORY);
        stmt->SetData(0, id);
        stmt->SetData(1, history.Kills);
        stmt->SetData(2, history.Bosses);
        stmt->SetData(3, history.BloodDuels);
        trans->Append(stmt);

        ItemOwner const& entry = history.Owners.at(owner);
        stmt = CharacterDatabase.GetPreparedStatement(CHAR_REP_ITEM_OWNER);
        stmt->SetData(0, id);
        stmt->SetData(1, owner);
        stmt->SetData(2, entry.Name);
        stmt->SetData(3, entry.FirstOwned);
        stmt->SetData(4, entry.Familiarity);
        stmt->SetData(5, uint8(entry.Hidden));
        trans->Append(stmt);
    }
}
