/*
 * Shares cosmetics between the characters of an account: mounts, companion pets, wings and spell emotes (spells),
 * and the special hearthstones and the Skateboard (items). Unlocks are kept in account_collectible, so they outlive
 * the character that earned them. Backpacks, weapon looks, dances and Incarnation looks are account-wide already.
 */
#include "Chat.h"
#include "Config.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellMgr.h"
#include <algorithm>
#include <array>
#include <set>         // Required for std::set             -- might be redundant
#include <sstream>     // Required for std::istringstream   -- might be redundant
#include <string>      // Required for std::string          -- might be redundant

namespace
{
    enum CollectibleType : uint8 { COLLECTIBLE_SPELL = 0, COLLECTIBLE_ITEM = 1 };

    // Dark Portal, Lunar Elder's, Noble Gardener's and Preyseeker's hearthstones; the Skateboard
    constexpr std::array<uint32, 5> SHARED_ITEMS = { 1002337, 1002338, 1002339, 1002340, 914800 };

    // Set while a login hands out the account's spells, so they are not written back one by one.
    thread_local bool sharing = false;

    bool IsMount(uint32 spellId)
    {
        SpellEntry const* spell = sSpellStore.LookupEntry(spellId);
        if (!spell)
            return false;
        // A self-mount with no creature display belongs to that character's body/racial.
        for (uint8 effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
            if (spell->Effect[effect] == SPELL_EFFECT_APPLY_AURA
                && spell->EffectApplyAuraName[effect] == SPELL_AURA_MOUNTED
                && spell->EffectMiscValue[effect] != 0)
                return true;
        return false;
    }

    bool IsCosmetic(uint32 spellId)
    {
        // Wings and spell emotes: keep in step with the Dream Crate tokens in SeasonPassDream.cpp.
        if ((spellId >= 970200 && spellId <= 970576) || (spellId >= 9500103 && spellId <= 9500210))
            return true;
        auto const bounds = sSpellMgr->GetSkillLineAbilityMapBounds(spellId);
        return std::any_of(bounds.first, bounds.second,
            [](auto const& ability) { return ability.second->SkillLine == SKILL_COMPANIONS; });
    }

    void Remember(uint32 account, CollectibleType type, std::set<uint32> const& ids)
    {
        if (ids.empty())
            return;
        std::string values;
        for (uint32 id : ids)
            values += Acore::StringFormat("{}({},{},{})", values.empty() ? "" : ",", account, uint8(type), id);
        CharacterDatabase.Execute(
            "INSERT IGNORE INTO `account_collectible` (`account`, `type`, `id`) VALUES " + values);
    }

    // Every way of getting an item ends up here: the bags, bank and storage are checked at login and logout.
    void RememberItems(Player* player)
    {
        std::set<uint32> owned;
        for (uint32 entry : SHARED_ITEMS)
            if (player->HasItemCount(entry, 1, true))
                owned.insert(entry);
        Remember(player->GetSession()->GetAccountId(), COLLECTIBLE_ITEM, owned);
    }
}

class AccountMounts : public PlayerScript
{
    bool limitrace; // Boolean to hold limit race option
    std::set<uint32> excludedSpellIds; // Set to hold the Spell IDs to be excluded

public:
    AccountMounts() : PlayerScript("AccountMounts", {
        PLAYERHOOK_ON_LOGIN,
        PLAYERHOOK_ON_LOGOUT,
        PLAYERHOOK_ON_LEARN_SPELL
    })
    {
        // Retrieve limitrace option from the config file
        limitrace = sConfigMgr->GetOption<bool>("Account.Mounts.LimitRace", false);
        // Retrieve the string of excluded Spell IDs from the config file
        std::string excludedSpellsStr = sConfigMgr->GetOption<std::string>("Account.Mounts.ExcludedSpellIDs", "");
        // Proceed only if the configuration is not "0" or empty, indicating exclusions are specified
        if (excludedSpellsStr != "0" && !excludedSpellsStr.empty())
        {
            std::istringstream spellStream(excludedSpellsStr);
            std::string spellIdStr;
            while (std::getline(spellStream, spellIdStr, ','))
            {
                uint32 spellId = static_cast<uint32>(std::stoul(spellIdStr));
                if (spellId != 0) // Ensure the spell ID is not 0, as 0 is used to indicate no exclusions
                    excludedSpellIds.insert(spellId); // Add the Spell ID to the set of exclusions
            }
        }
    }

    void OnPlayerLogin(Player* pPlayer) override
    {
        if (!sConfigMgr->GetOption<bool>("Account.Mounts.Enable", true))
            return;

        if (sConfigMgr->GetOption<bool>("Account.Mounts.Announce", false))
            ChatHandler(pPlayer->GetSession()).SendSysMessage(
                "This server is running the |cff4CFF00AccountMounts |rmodule.");

        uint32 const account = pPlayer->GetSession()->GetAccountId();
        std::set<uint32> remembered, items, fresh;
        if (QueryResult result = CharacterDatabase.Query(
            "SELECT `type`, `id` FROM `account_collectible` WHERE `account`={}", account))
            do
            {
                Field* fields = result->Fetch();
                (fields[0].Get<uint8>() == COLLECTIBLE_ITEM ? items : remembered).insert(fields[1].Get<uint32>());
            } while (result->NextRow());

        std::set<uint32> spells;
        for (uint32 spell : remembered)
            if (Shares(spell))
                spells.insert(spell);

        // Spells learned before the table existed
        if (QueryResult result = CharacterDatabase.Query("SELECT DISTINCT s.`spell`, c.`race` FROM `characters` c "
            "JOIN `character_spell` s ON s.`guid`=c.`guid` WHERE c.`account`={}", account))
            do
            {
                Field* fields = result->Fetch();
                uint32 const spell = fields[0].Get<uint32>();
                if (Shares(spell))
                {
                    spells.insert(spell);
                    if (!remembered.contains(spell))
                        fresh.insert(spell);
                }
                else if (limitrace && IsMount(spell) && !excludedSpellIds.contains(spell)
                    && Player::TeamIdForRace(fields[1].Get<uint8>()) == Player::TeamIdForRace(pPlayer->getRace()))
                    spells.insert(spell);
            } while (result->NextRow());
        Remember(account, COLLECTIBLE_SPELL, fresh);

        sharing = true;
        for (uint32 spell : spells)
            pPlayer->learnSpell(spell);
        sharing = false;

        RememberItems(pPlayer);
        for (uint32 entry : SHARED_ITEMS)
            if (items.contains(entry) && !pPlayer->HasItemCount(entry, 1, true))
                pPlayer->AddItem(entry, 1); // with full bags the next login tries again
    }

    void OnPlayerLogout(Player* player) override
    {
        if (sConfigMgr->GetOption<bool>("Account.Mounts.Enable", true))
            RememberItems(player);
    }

    void OnPlayerLearnSpell(Player* player, uint32 spellId) override
    {
        if (!sharing && Shares(spellId) && sConfigMgr->GetOption<bool>("Account.Mounts.Enable", true))
            Remember(player->GetSession()->GetAccountId(), COLLECTIBLE_SPELL, { spellId });
    }

private:
    // Spells every character of the account gets. With LimitRace, mounts depend on who learned them, so they are
    // shared from the characters instead of the account's list.
    bool Shares(uint32 spellId) const
    {
        return !excludedSpellIds.contains(spellId) && (IsCosmetic(spellId) || (!limitrace && IsMount(spellId)));
    }
};

void AddAccountMountsScripts()
{
    new AccountMounts();
}
