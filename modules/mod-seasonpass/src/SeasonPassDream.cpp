/*
 * Dream Crate prizes that need code (the crate itself is mod-esteria-crates; dances are mod-esteria-emotes):
 *
 *   Experience Potion   the item casts a one-hour aura (+100% kill and quest experience). Drinking another while it
 *                       runs adds an hour instead of resetting it. The aura is positive, so it keeps its time while
 *                       the player is offline (Player::_LoadAuras).
 *   Unlock tokens       teach a random wing or spell emote the character does not know yet, or unlock a random
 *                       Incarnation look for the account. With nothing left to unlock the token stays in the bags.
 */
#include "SeasonPass.h"

#include "Chat.h"
#include "Incarnations.h"
#include "Item.h"
#include "ItemScript.h"
#include "Player.h"
#include "Random.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include <algorithm>
#include <array>

#include <limits>

namespace
{
    constexpr uint32 SPELL_DREAM_XP = 900250;
    constexpr int32 POTION_MS = HOUR * IN_MILLISECONDS;

    void Tell(Player* player, std::string const& text)
    {
        ChatHandler(player->GetSession()).SendSysMessage("|cffFFD700[Dream Crate]|r " + text);
    }

    void UseUp(Player* player, Item* item)
    {
        uint32 count = 1;
        player->DestroyItemCount(item, count, true);
    }

    class item_dream_xp_potion : public ItemScript
    {
    public:
        item_dream_xp_potion() : ItemScript("item_dream_xp_potion") { }

        bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
        {
            Aura* aura = player->GetAura(SPELL_DREAM_XP);
            if (!aura)
                return false; // the item's own spell applies the first hour
            int32 const duration = int32(std::min<int64>(int64(aura->GetDuration()) + POTION_MS,
                std::numeric_limits<int32>::max()));
            aura->SetMaxDuration(duration);
            aura->SetDuration(duration);
            UseUp(player, item);
            ChatHandler(player->GetSession()).PSendSysMessage(
                "|cffFFD700[Dream Path]|r Double experience extended: |cff00FF00{} minutes|r left.",
                duration / MINUTE / IN_MILLISECONDS);
            return true;
        }
    };

    // Staff signs among the spell emotes (The Architect, Zach, Closed, For Sale, ...): never handed to players.
    // Keep in step with STAFF_EMOTES in the client's EsteriaSpellEmotes.lua.
    constexpr std::array<uint32, 9> STAFF_EMOTES = {
        9500157, 9500180, 9500190, 9500191, 9500192, 9500194, 9500200, 9500201, 9500202 };

    std::vector<uint32> UnknownSpells(Player* player, uint32 first, uint32 last)
    {
        std::vector<uint32> open;
        for (uint32 spell = first; spell <= last; ++spell)
            if (sSpellMgr->GetSpellInfo(spell) && !player->HasSpell(spell) &&
                std::find(STAFF_EMOTES.begin(), STAFF_EMOTES.end(), spell) == STAFF_EMOTES.end())
                open.push_back(spell);
        return open;
    }

    constexpr uint32 WINGS[] = { 970200, 970576 };
    constexpr uint32 SPELL_EMOTES[] = { 9500103, 9500210 };

    // Teaches a random spell in [first, last] the character does not know yet.
    class item_dream_spell_token : public ItemScript
    {
    public:
        item_dream_spell_token(char const* name, uint32 first, uint32 last, char const* what)
            : ItemScript(name), _first(first), _last(last), _what(what) { }

        bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
        {
            std::vector<uint32> const open = UnknownSpells(player, _first, _last);
            if (open.empty())
            {
                Tell(player, std::string("You already know every ") + _what + ". Keep the token for a friend.");
                return true;
            }
            uint32 const spell = open[urand(0, open.size() - 1)];
            UseUp(player, item);
            player->learnSpell(spell);
            Tell(player, std::string("|cff00FF00New ") + _what + " unlocked:|r " +
                sSpellMgr->GetSpellInfo(spell)->SpellName[0]);
            return true;
        }

    private:
        uint32 _first, _last;
        char const* _what;
    };

    class item_dream_incarnation_token : public ItemScript
    {
    public:
        item_dream_incarnation_token() : ItemScript("item_dream_incarnation_token") { }

        bool OnUse(Player* player, Item* item, SpellCastTargets const& /*targets*/) override
        {
            std::string const name = Incarnations::UnlockRandom(player);
            if (name.empty())
            {
                Tell(player, "Your account owns every Incarnation look. Keep the token for a friend.");
                return true;
            }
            UseUp(player, item);
            Tell(player, "|cff00FF00New Incarnation look unlocked:|r " + name + " (Collections, Incarnations).");
            return true;
        }
    };
}

// Used by mod-esteria-crates: whether this unlock token (by its item script) has nothing left to give this player.
bool IsDreamTokenUsedUp(Player* player, std::string const& script)
{
    if (script == "item_dream_wing_token")
        return UnknownSpells(player, WINGS[0], WINGS[1]).empty();
    if (script == "item_dream_emote_token")
        return UnknownSpells(player, SPELL_EMOTES[0], SPELL_EMOTES[1]).empty();
    return script == "item_dream_incarnation_token" && Incarnations::OwnsAll(player);
}

void AddSC_SeasonPassDream()
{
    new item_dream_xp_potion();
    new item_dream_spell_token("item_dream_wing_token", WINGS[0], WINGS[1], "wing");
    new item_dream_spell_token("item_dream_emote_token", SPELL_EMOTES[0], SPELL_EMOTES[1], "spell emote");
    new item_dream_incarnation_token();
}
