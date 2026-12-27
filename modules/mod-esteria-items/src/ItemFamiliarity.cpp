/*
 * Item history and familiarity: which deeds count for which worn items, and what their owner picks with what the item
 * has earned. The counters are the core's (ItemHistoryMgr), the lists and thresholds are in ItemHistoryRules.h.
 *
 * CMSG_ESTERIA_ITEM_ACTION: action(u8), then
 *   Familiar: nothing
 *   Choices:  identity(u32)
 *   Choose:   identity(u32) kind(u8) choice(u8, 0 none)
 *   Hide:     identity(u32) hidden(u8)
 * SMSG_ESTERIA_ITEM_RESULT: action(u8), then
 *   Familiar: count(u8), count * [identity(u32) item(u32) familiarity(u32) next tier at(u32, 0 at the last)
 *             tier(cstring)]
 *   Choices:  identity(u32) Relic Dust per engraving(u32) kills(u32) bosses(u32) blood duels(u32) hidden(u8) count(u8),
 *             count * [kind(u8) choice(u8) state(u8: 0 locked, 1 open, 2 chosen) text(cstring) needs(cstring)]
 *   others:   identity(u32) result(u8)
 */

#include "Battleground.h"
#include "Chat.h"
#include "Config.h"
#include "Creature.h"
#include "DatabaseEnv.h"
#include "EsteriaItems.h"
#include "Formulas.h"
#include "GameTime.h"
#include "Item.h"
#include "ItemHistory.h"
#include "ItemIdentity.h"
#include "KillRewarder.h"
#include "Map.h"
#include "Opcodes.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringFormat.h"
#include "WorldPacket.h"
#include "WorldSession.h"
#include "item_salvage.h"
#include "item_upgrade.h"
#include <algorithm>
#include <mutex>
#include <set>
#include <tuple>

using namespace EsteriaItems;

namespace
{
    enum Action : uint8
    {
        ACTION_FAMILIAR = 5,
        ACTION_CHOICES  = 6,
        ACTION_CHOOSE   = 7,
        ACTION_HIDE     = 8
    };

    enum ChoiceState : uint8
    {
        STATE_LOCKED = 0,
        STATE_OPEN   = 1,
        STATE_CHOSEN = 2
    };

    constexpr std::size_t MaxListed = 60;

    // Read on startup and config reload.
    bool Enabled = true;
    uint32 DailyCap = 1000;
    uint32 EngraveDust = 25;
    float Power = 0.0f;         // percent, for a Legend

    // Which accounts already counted for whom today, as in the duel rankings. Forgotten on a restart.
    std::mutex VictimsLock;     // maps update on several threads
    uint32 VictimsDay = 0;
    std::set<std::tuple<ItemDeed, uint32 /*winner*/, uint32 /*loser's account*/>> Victims;

    std::string GetFullName(Item const& item, ItemIdentity const& identity)
    {
        return identity.Name.empty() ? item.GetTemplate()->Name1 : identity.Name;
    }

    std::string DescribeTier(ItemTier tier)
    {
        std::string text = ItemTiers[uint8(tier)].Name;
        if (tier == ItemTier::Legend && Power > 0.0f)
            text += Acore::StringFormat(", +{:g}% of its own stats", Power);
        return text;
    }

    // Skill decides there, not how long someone has had their gear.
    bool IsRankedFight(Player& player)
    {
        if (player.duel && player.duel->Type == DuelType::Blood && player.duel->State != DUEL_STATE_COMPLETED)
            return true;

        BattlegroundMap* map = player.GetMap()->ToBattlegroundMap();
        return map && map->GetBG() && map->GetBG()->isRated();
    }

    // Brings the bonus of everything worn up to date. Runs whenever something it depends on may have changed; a new
    // value for the setting reaches a player at the next of those.
    void RefreshPower(Player& player)
    {
        // While a character loads, its gear is not counted yet.
        if (!player.IsInWorld())
            return;

        float const power = Enabled && !IsRankedFight(player) ? Power : 0.0f;
        uint32 const health = player.GetHealth();
        uint32 const mana = player.GetPower(POWER_MANA);
        bool changed = false;
        for (uint8 slot = EQUIPMENT_SLOT_START; slot < EQUIPMENT_SLOT_END; ++slot)
        {
            Item* item = player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item)
                continue;

            bool const isLegend = power > 0.0f && sItemHistoryMgr->GetOwnerTier(*item) == ItemTier::Legend;
            float const wanted = isLegend ? power : 0.0f;
            if (item->GetFamiliarPower() == wanted)
                continue;

            // A broken item's stats are off already.
            bool const isCounted = !item->IsBroken();
            if (isCounted)
                player._ApplyItemBonuses(item->GetTemplate(), slot, false);
            item->SetFamiliarPower(wanted);
            if (isCounted)
                player._ApplyItemBonuses(item->GetTemplate(), slot, true);
            changed = true;
        }
        if (!changed)
            return;

        sItemUpgrade->RefreshWeaponSpeed(&player);      // the lines above put the weapon's own speed back
        if (player.IsAlive())       // and may have cut these for a moment
        {
            player.SetHealth(std::min(health, player.GetMaxHealth()));
            player.SetPower(POWER_MANA, std::min(mana, player.GetMaxPower(POWER_MANA)));
        }
    }

    void Announce(Player& player, Item const& item, uint32 id, ItemTier tier)
    {
        Optional<ItemIdentity> const identity = sItemIdentityMgr->Get(id);
        if (!identity)
            return;

        std::string const name = GetFullName(item, *identity);
        ChatHandler(player.GetSession()).PSendSysMessage("{} is now {} to you.", name, DescribeTier(tier));
        if (tier != ItemTier::Legend)
            return;

        Optional<ItemHistory> const history = sItemHistoryMgr->Get(id);
        auto const owner = history->Owners.find(player.GetGUID().GetCounter());
        bool const isHidden = owner != history->Owners.end() && owner->second.Hidden;
        ChatHandler(nullptr).SendWorldText("{} has become a Legend{}.", name,
            isHidden ? "" : " in the hands of " + player.GetName());
    }

    bool TakesPart(Player const& player)
    {
        return Enabled && !player.GetSession()->IsBot() && !player.IsGameMaster();
    }

    // Weapons take credit for kills, everything worn for bosses and duels.
    void CreditItems(Player& player, ItemDeed deed)
    {
        if (!TakesPart(player))
            return;

        bool const isKill = deed == ItemDeed::Kill;
        bool isLegend = false;
        for (uint8 slot = isKill ? EQUIPMENT_SLOT_MAINHAND : EQUIPMENT_SLOT_START;
            slot < (isKill ? EQUIPMENT_SLOT_RANGED + 1 : EQUIPMENT_SLOT_END); ++slot)
        {
            Item* item = player.GetItemByPos(INVENTORY_SLOT_BAG_0, slot);
            if (!item || (isKill && item->GetTemplate()->Class != ITEM_CLASS_WEAPON))
                continue;
            if (!isKill)
                sItemIdentityMgr->CreateForDeed(*item);

            uint32 const id = item->GetIdentityId();
            if (!id)
                continue;
            ItemTier const tier = sItemHistoryMgr->Credit(id, player, deed, DailyCap);
            if (tier != ItemTier::None)
                Announce(player, *item, id, tier);
            isLegend |= tier == ItemTier::Legend;
        }
        if (isLegend)
            RefreshPower(player);
    }

    bool IsGrayTo(Player const& player, Unit const& victim)
    {
        return victim.GetLevelAgainst(&player) <= Acore::XP::GetGrayLevel(player.GetLevel());
    }

    void CreditCreature(Player& player, Creature const& victim)
    {
        if (!player.IsAlive() || IsGrayTo(player, victim) || victim.IsPet() || victim.IsTotem() || victim.IsCritter() ||
            victim.GetCharmerOrOwnerGUID().IsPlayer() ||
            victim.GetCreatureTemplate()->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_XP))
            return;

        // Encounters often summon their boss; other summons could be called up without end.
        if (victim.isWorldBoss() || victim.IsDungeonBoss())
            CreditItems(player, ItemDeed::Boss);
        else if (!victim.IsSummon())
            CreditItems(player, ItemDeed::Kill);
    }

    bool IsFirstToday(ItemDeed deed, Player const& winner, Player const& loser)
    {
        uint32 const today = uint32(GameTime::GetGameTime().count() / DAY);
        std::lock_guard guard(VictimsLock);
        if (VictimsDay != today)
        {
            VictimsDay = today;
            Victims.clear();
        }
        return Victims.emplace(deed, winner.GetGUID().GetCounter(), loser.GetSession()->GetAccountId()).second;
    }

    Item* FindOwn(Player& player, uint32 id)
    {
        for (Item* item : GetCarriedItems(player))
            if (id && item->GetIdentityId() == id && item->GetOwnerGUID() == player.GetGUID() && !item->IsWrapped())
                return item;
        return nullptr;
    }

    // Glows only show on weapons.
    bool Fits(Item const& item, ItemChoiceKind kind)
    {
        return kind != ItemChoiceKind::Effect || item.GetTemplate()->Class == ITEM_CLASS_WEAPON;
    }

    uint8 GetChosen(ItemIdentity const& identity, ItemChoiceKind kind)
    {
        switch (kind)
        {
            case ItemChoiceKind::Title:
                return identity.TitleId;
            case ItemChoiceKind::Engraving:
                return identity.EngravingId;
            case ItemChoiceKind::Effect:
                return identity.EffectId;
        }
        return 0;
    }

    std::string DescribeNeeds(ItemChoice const& choice)
    {
        std::string needs = ItemTiers[uint8(choice.Tier)].Name;
        if (choice.Needs.Kills)
            needs += Acore::StringFormat(", {} kills", choice.Needs.Kills);
        if (choice.Needs.Bosses)
            needs += Acore::StringFormat(", {} bosses", choice.Needs.Bosses);
        if (choice.Needs.BloodDuels)
            needs += Acore::StringFormat(", {} ranked Blood Duel wins", choice.Needs.BloodDuels);
        return needs;
    }

    uint32 GetEngravePrice()
    {
        return ItemSalvage::IsOpen() ? EngraveDust : 0;
    }

    void SendFamiliar(WorldSession& session, Player& player)
    {
        WorldPacket data(SMSG_ESTERIA_ITEM_RESULT, 200);
        data << uint8(ACTION_FAMILIAR);
        std::size_t const countPos = data.wpos();
        uint8 count = 0;
        data << count;
        if (Enabled)
            for (Item const* item : GetCarriedItems(player))
            {
                uint32 const id = item->GetIdentityId();
                if (!id || item->GetOwnerGUID() != player.GetGUID() || item->IsWrapped())
                    continue;

                Optional<ItemHistory> const history = sItemHistoryMgr->Get(id);
                uint32 const points = history ? history->GetFamiliarity(player.GetGUID().GetCounter()) : 0;
                std::size_t const tier = uint8(GetItemTier(points));
                data << id << item->GetEntry() << points
                    << uint32(tier + 1 < std::size(ItemTiers) ? ItemTiers[tier + 1].Points : 0)
                    << DescribeTier(ItemTier(tier));
                if (++count == MaxListed)
                    break;
            }
        data.put<uint8>(countPos, count);
        session.SendPacket(&data);
    }

    void SendChoices(WorldSession& session, Player& player, uint32 id)
    {
        Item const* item = Enabled ? FindOwn(player, id) : nullptr;
        Optional<ItemIdentity> const identity = item ? sItemIdentityMgr->Get(id) : std::nullopt;
        if (!identity)
            return;

        ItemHistory const history = sItemHistoryMgr->Get(id).value_or(ItemHistory());
        uint32 const guid = player.GetGUID().GetCounter();
        uint32 const points = history.GetFamiliarity(guid);
        auto const owner = history.Owners.find(guid);

        WorldPacket data(SMSG_ESTERIA_ITEM_RESULT, 1000);
        data << uint8(ACTION_CHOICES) << id << GetEngravePrice() << history.Kills << history.Bosses
            << history.BloodDuels << uint8(owner != history.Owners.end() && owner->second.Hidden);
        std::size_t const countPos = data.wpos();
        uint8 count = 0;
        data << count;
        for (ItemChoiceKind const kind : { ItemChoiceKind::Title, ItemChoiceKind::Engraving, ItemChoiceKind::Effect })
            if (Fits(*item, kind))
                for (ItemChoice const& choice : GetItemChoices(kind))
                {
                    ChoiceState const state = GetChosen(*identity, kind) == choice.Id ? STATE_CHOSEN :
                        IsItemChoiceOpen(choice, points, history) ? STATE_OPEN : STATE_LOCKED;
                    data << uint8(kind) << choice.Id << uint8(state) << choice.Text << DescribeNeeds(choice);
                    ++count;
                }
        data.put<uint8>(countPos, count);
        session.SendPacket(&data);
    }

    Result Choose(Player& player, uint32 id, ItemChoiceKind kind, uint8 wanted)
    {
        Item* item = Enabled ? FindOwn(player, id) : nullptr;
        Optional<ItemIdentity> const identity = item ? sItemIdentityMgr->Get(id) : std::nullopt;
        if (!identity || !Fits(*item, kind))
            return RESULT_NOT_ALLOWED;
        // Its buyer could be looking at it, and dust in an open trade window could not be taken.
        if (player.GetTradeData() || player.GetDigitalInventory().Failed())
            return RESULT_BUSY;

        ItemChoice const* choice = FindItemChoice(kind, wanted);
        ItemHistory const history = sItemHistoryMgr->Get(id).value_or(ItemHistory());
        uint32 const points = history.GetFamiliarity(player.GetGUID().GetCounter());
        // Taking something off needs only as much familiarity as putting the least of its kind on.
        if (wanted ? !choice || !IsItemChoiceOpen(*choice, points, history) :
            GetItemTier(points) < GetItemChoices(kind).front().Tier)
            return RESULT_NOT_ALLOWED;
        if (GetChosen(*identity, kind) == wanted)
            return RESULT_OK;

        uint32 const price = wanted && kind == ItemChoiceKind::Engraving ? GetEngravePrice() : 0;
        if (price && !player.HasItemCount(ItemSalvage::RelicDustEntry, price))
            return RESULT_NO_DUST;

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        sItemIdentityMgr->SetChoice(id, kind, wanted, trans);
        if (price)
        {
            player.DestroyItemCount(ItemSalvage::RelicDustEntry, price, true);
            player.SaveInventoryAndGoldToDB(trans);
        }
        CharacterDatabase.CommitTransaction(trans);

        if (kind == ItemChoiceKind::Effect && item->IsEquipped())
            player.SetVisibleItemSlot(item->GetSlot(), item);
        return RESULT_OK;
    }

    class esteria_item_familiarity_player : public PlayerScript
    {
    public:
        esteria_item_familiarity_player() : PlayerScript("esteria_item_familiarity_player",
            { PLAYERHOOK_ON_REWARD_KILL_REWARDER, PLAYERHOOK_ON_PVP_KILL, PLAYERHOOK_ON_EQUIP,
              PLAYERHOOK_ON_MAP_CHANGED, PLAYERHOOK_ON_DUEL_START, PLAYERHOOK_ON_DUEL_END }) { }

        // Runs once for everyone the kill counts for, whoever or whatever struck the last blow.
        void OnPlayerRewardKillRewarder(Player* player, KillRewarder* rewarder, bool /*isDungeon*/,
            float& /*rate*/) override
        {
            if (Creature const* victim = rewarder->GetVictim()->ToCreature())
                CreditCreature(*player, *victim);
        }

        void OnPlayerPVPKill(Player* killer, Player* killed) override
        {
            if (killer != killed && !IsGrayTo(*killer, *killed) && TakesPart(*killer) &&
                IsFirstToday(ItemDeed::Kill, *killer, *killed))
                CreditItems(*killer, ItemDeed::Kill);
        }

        void OnPlayerEquip(Player* player, Item* item, uint8 /*bag*/, uint8 /*slot*/, bool /*update*/) override
        {
            if (uint32 const id = item->GetIdentityId(); id && TakesPart(*player))
                sItemHistoryMgr->AddOwner(id, *player);
            // A new owner's gear still has the last one's bonus.
            RefreshPower(*player);
        }

        // Also the first map after a login.
        void OnPlayerMapChanged(Player* player) override
        {
            RefreshPower(*player);
        }

        void OnPlayerDuelStart(Player* player, Player* opponent) override
        {
            RefreshPower(*player);
            RefreshPower(*opponent);
        }

        void OnPlayerDuelEnd(Player* winner, Player* loser, DuelCompleteType /*type*/) override
        {
            RefreshPower(*winner);
            RefreshPower(*loser);
        }
    };

    class esteria_item_familiarity_world : public WorldScript
    {
    public:
        esteria_item_familiarity_world() : WorldScript("esteria_item_familiarity_world",
            { WORLDHOOK_ON_AFTER_CONFIG_LOAD }) { }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            Enabled = sConfigMgr->GetOption<bool>("EsteriaItems.Familiarity.Enable", true);
            DailyCap = sConfigMgr->GetOption<uint32>("EsteriaItems.Familiarity.DailyCap", 1000);
            EngraveDust = sConfigMgr->GetOption<uint32>("EsteriaItems.Familiarity.EngraveDust", 25);
            Power = std::clamp(sConfigMgr->GetOption<float>("EsteriaItems.Familiarity.Power", 0.0f), 0.0f,
                MaxFamiliarPower);
        }
    };
}

void EsteriaItems::OnBloodDuelWin(Player& winner, Player const& loser)
{
    if (TakesPart(winner) && IsFirstToday(ItemDeed::BloodDuel, winner, loser))
        CreditItems(winner, ItemDeed::BloodDuel);
}

// A packet that is too short throws, which the session logs and skips.
void EsteriaItems::HandleFamiliarity(WorldSession& session, Player& player, uint8 action, WorldPacket& packet)
{
    if (action == ACTION_FAMILIAR)
        return SendFamiliar(session, player);

    uint32 id = 0;
    packet >> id;
    if (action == ACTION_CHOICES)
        return SendChoices(session, player, id);

    Result result = RESULT_NOT_ALLOWED;
    if (action == ACTION_CHOOSE)
    {
        uint8 kind = 0;
        uint8 choice = 0;
        packet >> kind >> choice;
        if (kind >= uint8(ItemChoiceKind::Title) && kind <= uint8(ItemChoiceKind::Effect))
            result = Choose(player, id, ItemChoiceKind(kind), choice);
    }
    else if (action == ACTION_HIDE)
    {
        uint8 hidden = 0;
        packet >> hidden;
        if (sItemHistoryMgr->SetHidden(id, player, hidden != 0))
            result = RESULT_OK;
    }
    else
        return;

    WorldPacket data(SMSG_ESTERIA_ITEM_RESULT, 6);
    data << action << id << uint8(result);
    session.SendPacket(&data);
}

void AddSC_esteria_item_familiarity()
{
    new esteria_item_familiarity_player();
    new esteria_item_familiarity_world();
}
