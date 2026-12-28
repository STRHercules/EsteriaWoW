/*
 * mod-classless-wildcard
 * Copyright (C) 2026 Dustin Hendrickson
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 */

// Saved builds: what a Classless Hero bought, spent and placed, kept by name and
// switched as one step. A swap refunds and buys through the same rules as doing
// it by hand, so it can neither make nor lose essence.

#include "BotStatPoints.h"
#include "Battleground.h"
#include "Chat.h"
#include "ClasslessMgr.h"
#include "DatabaseEnv.h"
#include "Player.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "StringConvert.h"
#include "StringFormat.h"
#include "Timer.h"
#include "Tokenize.h"
#include "Util.h"
#include "WorldSession.h"
#include <algorithm>
#include <charconv>

using namespace ClasslessWildcard;

namespace
{
    constexpr uint8  MAX_BUILDS = 5;
    constexpr size_t MAX_NAME = 24;             // letters
    constexpr size_t MAX_CODE_ENTRIES = 400;    // of each kind; the largest real build is far below it
    constexpr uint32 SWAP_WAIT = 3 * IN_MILLISECONDS;
    constexpr std::string_view CODE_TAG = "ESB1";

    enum EntryKind : uint32
    {
        ENTRY_ABILITY = 0,
        ENTRY_TALENT = 1,
        ENTRY_BUTTON = 2,
        ENTRY_LATE_ABILITY = 3,
        ENTRY_LATE_TALENT = 4
    };

    bool Fail(std::string* err, std::string text)
    {
        if (err)
            *err = std::move(text);
        return false;
    }

    void Say(Player* player, std::string const& text)
    {
        ChatHandler(player->GetSession()).SendSysMessage("|cff00ccff[Classless]|r " + text);
    }

    // The name travels inside '|', ';' and ':' separated records.
    std::string CleanName(std::string const& name)
    {
        std::wstring wide;
        if (!Utf8toWStr(name, wide))
            return "";
        std::wstring out;
        for (wchar_t c : wide)
            if (c >= 32 && c != L'|' && c != L';' && c != L':' && out.size() < MAX_NAME && !(out.empty() && c == L' '))
                out += c;
        while (!out.empty() && out.back() == L' ')
            out.pop_back();
        std::string clean;
        return WStrToUtf8(out, clean) ? clean : "";
    }

    std::string FreeName(std::map<uint8, SavedBuild> const& builds, std::string const& wish)
    {
        auto taken = [&](std::string const& name)
        {
            return std::any_of(builds.begin(), builds.end(), [&](auto const& b) { return b.second.name == name; });
        };
        std::string name = wish;
        for (uint32 n = 2; taken(name); ++n)
            name = Acore::StringFormat("{} {}", wish, n);
        return name;
    }

    uint8 FreeSlot(std::map<uint8, SavedBuild> const& builds)
    {
        for (uint8 slot = 1; slot <= MAX_BUILDS; ++slot)
            if (!builds.count(slot))
                return slot;
        return 0;
    }

    std::string Base36(uint32 value)
    {
        char text[8];
        return std::string(text, std::to_chars(text, text + sizeof(text), value, 36).ptr);
    }

    // "a.b.c" in base 36. False when anything in it is not a number.
    bool ReadNumbers(std::string_view text, std::vector<uint32>& out)
    {
        for (std::string_view token : Acore::Tokenize(text, '.', false))
        {
            uint32 value = 0;
            auto const [end, bad] = std::from_chars(token.data(), token.data() + token.size(), value, 36);
            if (bad != std::errc() || end != token.data() + token.size() || out.size() >= MAX_CODE_ENTRIES)
                return false;
            out.push_back(value);
        }
        return true;
    }

    void WriteBuild(CharacterDatabaseTransaction trans, uint32 guid, uint8 slot, SavedBuild const& b, bool active)
    {
        trans->Append("DELETE FROM cw_char_build_entries WHERE guid = {} AND slot = {}", guid, uint32(slot));
        std::string name = b.name;
        CharacterDatabase.EscapeString(name);
        trans->Append("REPLACE INTO cw_char_builds (guid, slot, name, active, level, used, stat_str, stat_agi, "
            "stat_sta, stat_int, stat_spi, display_power, archetype) "
            "VALUES ({}, {}, '{}', {}, {}, {}, {}, {}, {}, {}, {}, {}, {})",
            guid, uint32(slot), name, active ? 1 : 0, uint32(b.level), b.used ? 1 : 0,
            b.stats[0], b.stats[1], b.stats[2], b.stats[3], b.stats[4], uint32(b.power), b.archetype);

        std::string rows;
        auto add = [&](EntryKind kind, uint32 id, uint32 value)
        {
            rows += Acore::StringFormat("{}({}, {}, {}, {}, {})", rows.empty() ? "" : ", ",
                guid, uint32(slot), uint32(kind), id, value);
        };
        for (uint32 id : b.abilities)
            add(ENTRY_ABILITY, id, 0);
        for (auto const& [id, rank] : b.talents)
            add(ENTRY_TALENT, id, rank);
        for (auto const& [button, packed] : b.buttons)
            add(ENTRY_BUTTON, button, packed);
        for (uint32 id : b.lateAbilities)
            add(ENTRY_LATE_ABILITY, id, 0);
        for (auto const& [id, rank] : b.lateTalents)
            add(ENTRY_LATE_TALENT, id, rank);
        if (!rows.empty())
            trans->Append("INSERT INTO cw_char_build_entries (guid, slot, kind, id, value) VALUES " + rows);
    }

    // The saved rank, or the one that replaced it on the levels gained since.
    // A rank that was already outgrown when it was stored was chosen on purpose.
    uint32 CurrentRank(Player* player, uint32 spellId, uint8 savedLevel)
    {
        for (uint32 next = sSpellMgr->GetNextSpellInChain(spellId); next; next = sSpellMgr->GetNextSpellInChain(next))
        {
            SpellInfo const* info = sSpellMgr->GetSpellInfo(next);
            if (!info || info->SpellLevel <= savedLevel || !player->HasSpell(next))
                break;
            spellId = next;
        }
        return spellId;
    }
}

void ClasslessMgr::LoadBuilds(Player* player)
{
    CharState& st = GetState(player);
    if (st.mode != Mode::Classless || st.exempt)
        return;

    uint32 const guid = player->GetGUID().GetCounter();
    if (!st.buildsLoaded)
    {
        st.buildsLoaded = true;
        if (QueryResult result = CharacterDatabase.Query("SELECT slot, name, active, level, used, stat_str, "
            "stat_agi, stat_sta, stat_int, stat_spi, display_power, archetype FROM cw_char_builds "
            "WHERE guid = {}", guid))
            do
            {
                Field* f = result->Fetch();
                uint8 const slot = f[0].Get<uint8>();
                SavedBuild& b = st.builds[slot];
                b.name = f[1].Get<std::string>();
                if (f[2].Get<uint8>())
                    st.activeBuild = slot;
                b.level = f[3].Get<uint8>();
                b.used = f[4].Get<uint8>() != 0;
                for (uint8 i = 0; i < 5; ++i)
                    b.stats[i] = f[5 + i].Get<uint32>();
                b.power = f[10].Get<uint8>();
                b.archetype = f[11].Get<uint32>();
            } while (result->NextRow());

        if (QueryResult result = CharacterDatabase.Query(
            "SELECT slot, kind, id, value FROM cw_char_build_entries WHERE guid = {}", guid))
            do
            {
                Field* f = result->Fetch();
                auto const build = st.builds.find(f[0].Get<uint8>());
                if (build == st.builds.end())
                    continue;
                SavedBuild& b = build->second;
                uint32 const id = f[2].Get<uint32>();
                uint32 const value = f[3].Get<uint32>();
                switch (f[1].Get<uint8>())
                {
                    case ENTRY_ABILITY:      b.abilities.insert(id); break;
                    case ENTRY_TALENT:       b.talents[id] = uint8(value); break;
                    case ENTRY_BUTTON:       b.buttons[uint8(id)] = value; break;
                    case ENTRY_LATE_ABILITY: b.lateAbilities.insert(id); break;
                    case ENTRY_LATE_TALENT:  b.lateTalents[id] = uint8(value); break;
                    default: break;
                }
            } while (result->NextRow());
    }

    if (st.builds.empty())
        st.builds[1].name = "Build 1";
    else if (st.builds.count(st.activeBuild))
        return;
    st.activeBuild = st.builds.begin()->first;
    CaptureBuild(player, st.builds[st.activeBuild]);
    SaveBuild(player, st.activeBuild);
}

void ClasslessMgr::SaveBuild(Player* player, uint8 slot)
{
    CharState& st = GetState(player);
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    WriteBuild(trans, player->GetGUID().GetCounter(), slot, st.builds[slot], slot == st.activeBuild);
    CharacterDatabase.CommitTransaction(trans);
}

void ClasslessMgr::CaptureBuild(Player* player, SavedBuild& b)
{
    CharState& st = GetState(player);
    b.level = player->GetLevel();
    b.power = st.displayPower;
    b.archetype = st.archetype;
    b.stats = st.statAlloc;

    b.abilities.clear();
    for (auto const& [firstSpell, owned] : st.abilities)
    {
        if (owned.source == GrantSource::Picked)
            b.abilities.insert(firstSpell);
        b.lateAbilities.erase(firstSpell);
    }
    b.talents.clear();
    for (auto const& [talentId, rank] : st.talents)
    {
        b.talents[talentId] = rank;
        if (auto late = b.lateTalents.find(talentId); late != b.lateTalents.end() && late->second <= rank)
            b.lateTalents.erase(late);
    }

    b.used = true;
    b.buttons.clear();
    for (uint8 i = 0; i < MAX_ACTION_BUTTONS; ++i)
        if (ActionButton const* button = player->GetActionButton(i))
            b.buttons[i] = button->packedData;
}

bool ClasslessMgr::SwapBuild(Player* player, uint8 slot, std::string* err)
{
    LoadBuilds(player);
    CharState& st = GetState(player);
    if (st.mode != Mode::Classless || st.exempt)
        return Fail(err, "Saved builds are for the Classless path.");
    if (!st.builds.count(slot))
        return Fail(err, "There is no such build.");
    if (!player->IsAlive())
        return Fail(err, "You cannot change builds while dead.");
    if (player->IsInCombat())
        return Fail(err, "You cannot change builds in combat.");
    if (player->InBattleground() || player->InArena() || player->duel)
        return Fail(err, "You cannot change builds in a battleground, an arena or a duel.");
    if (player->IsNonMeleeSpellCast(false) || player->IsInFlight() || player->IsBeingTeleported())
        return Fail(err, "You cannot change builds right now.");
    if (st.lastBuildSwap && GetMSTimeDiffToNow(st.lastBuildSwap) < SWAP_WAIT)
        return Fail(err, "Wait a moment before changing builds again.");
    st.lastBuildSwap = getMSTime();

    uint8 const previous = st.activeBuild;
    CaptureBuild(player, st.builds[previous]);
    SavedBuild const want = st.builds[slot];
    std::vector<std::string> missing;
    {
        GrantGuard hold(_holdWrites);
        GrantGuard bulk(_bulkCorrections);
        GrantGuard noReveal(_revealSuppress);
        GrantGuard quiet(_quiet);

        // Cleared first, or the client answers every unlearned spell by emptying its button here.
        player->SendActionButtons(2);

        // ---- out with what the other build does not have ----
        std::vector<uint32> drop;
        for (auto const& [talentId, rank] : st.talents)
            if (auto keep = want.talents.find(talentId); keep == want.talents.end() || rank > keep->second)
                drop.push_back(talentId);
        for (uint32 talentId : drop)
            if (TalentPoolEntry const* t = GetTalent(talentId))
            {
                uint8 const ranks = st.talents[talentId];
                RemoveTalentInternal(player, *t);
                if (!t->freeEntry)
                    st.talentEssence += cfg.talentFlatCost ? cfg.talentCostPerRank : cfg.talentCostPerRank * ranks;
            }
        drop.clear();
        for (auto const& [firstSpell, owned] : st.abilities)
            if (owned.source == GrantSource::Picked && !want.abilities.count(firstSpell))
                drop.push_back(firstSpell);
        for (uint32 firstSpell : drop)
            if (AbilityEntry const* e = GetAbility(firstSpell))
            {
                RemoveAbilityInternal(player, *e);
                st.abilityEssence += AbilityCost(*e);
            }
        PruneCompanions(player);

        // ---- in with what it does ----
        auto gotAbility = [&](uint32 firstSpell)
        {
            auto owned = st.abilities.find(firstSpell);
            if (owned != st.abilities.end())
            {
                if (owned->second.source == GrantSource::Picked)
                    return true;
                // Something else brought it already. It was bought in this build, so it is bought again:
                // that keeps the build what it was. Without the essence, having it is enough.
                AbilityEntry const* e = GetAbility(firstSpell);
                if (e && st.abilityEssence >= AbilityCost(*e))
                {
                    st.abilityEssence -= AbilityCost(*e);
                    owned->second.source = GrantSource::Picked;
                }
                return true;
            }
            AbilityEntry const* e = GetAbility(firstSpell);
            return e && !OwnsChoiceSibling(st, e->choiceGroup, e->coaEntry) && BuyAbility(player, firstSpell, nullptr);
        };
        auto gotTalent = [&](uint32 talentId, uint8 rank)
        {
            TalentPoolEntry const* t = GetTalent(talentId);
            if (!t || (!st.talents.count(talentId) && OwnsChoiceSibling(st, t->choiceGroup, t->coaEntry)))
                return false;
            for (;;)
            {
                auto owned = st.talents.find(talentId);
                if (owned != st.talents.end() && owned->second >= std::min(rank, t->maxRank))
                    return true;
                if (!BuyTalentRank(player, talentId, nullptr))
                    return false;
            }
        };
        // Again and again until nothing more fits: one piece may need another.
        auto buyAll = [&](std::set<uint32>& abilities, std::map<uint32, uint8>& talents)
        {
            for (bool progress = true; progress;)
            {
                size_t const left = abilities.size() + talents.size();
                std::erase_if(abilities, gotAbility);
                std::erase_if(talents, [&](auto const& t) { return gotTalent(t.first, t.second); });
                progress = abilities.size() + talents.size() < left;
            }
        };
        std::set<uint32> abilities = want.abilities;
        std::map<uint32, uint8> talents = want.talents;
        buyAll(abilities, talents);
        // A build that was in use comes back whole, for the same price, even where a
        // piece predates the requirement it has today. A pasted one keeps to the rules,
        // and so does a Hero below the level it was saved at.
        if (want.used && player->GetLevel() >= want.level)
        {
            std::erase_if(abilities, [&](uint32 firstSpell)
            {
                AbilityEntry const* e = GetAbility(firstSpell);
                if (!e || !e->enabled || OwnsChoiceSibling(st, e->choiceGroup, e->coaEntry)
                    || st.abilityEssence < AbilityCost(*e))
                    return false;
                st.abilityEssence -= AbilityCost(*e);
                GrantAbilityInternal(player, *e, GrantSource::Picked);
                return true;
            });
            std::erase_if(talents, [&](auto const& piece)
            {
                TalentPoolEntry const* t = GetTalent(piece.first);
                auto owned = st.talents.find(piece.first);
                uint8 const has = owned != st.talents.end() ? owned->second : 0;
                if (!t || !t->enabled || has >= t->maxRank
                    || (!has && OwnsChoiceSibling(st, t->choiceGroup, t->coaEntry)))
                    return false;
                uint8 const rank = std::min(piece.second, t->maxRank);
                uint32 const ranks = cfg.talentFlatCost ? (has ? 0 : 1) : rank - has;
                uint32 const cost = t->freeEntry ? 0 : cfg.talentCostPerRank * ranks;
                if (st.talentEssence < cost)
                    return false;
                st.talentEssence -= cost;
                GrantTalentRankInternal(player, *t, rank);
                return true;
            });
        }
        abilities.insert(want.lateAbilities.begin(), want.lateAbilities.end());
        for (auto const& [talentId, rank] : want.lateTalents)
            talents[talentId] = std::max(talents[talentId], rank);
        buyAll(abilities, talents);

        // What a kept talent or ability hands over for free may have gone out as
        // something the other build had bought.
        std::vector<uint32> owedLines;
        for (auto const& [talentId, rank] : st.talents)
            if (TalentPoolEntry const* t = GetTalent(talentId))
                for (uint32 firstSpell : t->abilityLines)
                    if (!st.abilities.count(firstSpell))
                        owedLines.push_back(firstSpell);
        for (uint32 firstSpell : owedLines)
            if (AbilityEntry const* e = GetAbility(firstSpell))
                GrantAbilityInternal(player, *e, GrantSource::Talent, false, false);
        SyncRequiredForms(player);
        PruneCompanions(player);

        st.activeBuild = slot;
        st.archetype = want.archetype;
        if (player->GetLevel() > want.level)
            FollowArchetype(player);                // what it would have bought on the levels in between

        uint32 total = 0;
        for (uint32 points : want.stats)
            total += points;
        uint32 const budget = StatBudget(player);
        st.statAlloc = total <= budget ? want.stats : SpreadStatPoints({}, want.stats, budget);
        ApplyStatMods(player);

        st.displayPower = want.power;
        if (want.power == 255)
            player->InitDataForForm();              // back to the bar the class or form uses
        ApplyDisplayPower(player);
        SyncSpellbookTabs(player, true);
        GrantRuneforging(player);                   // the sweep above can take a recipe with it

        // ---- the bars ----
        for (uint8 i = 0; i < MAX_ACTION_BUTTONS; ++i)
        {
            ActionButton const* old = player->GetActionButton(i);
            uint32 packed = old ? old->packedData : 0;
            if (want.used)
            {
                auto saved = want.buttons.find(i);
                packed = saved == want.buttons.end() ? 0 : saved->second;
            }
            uint32 action = ACTION_BUTTON_ACTION(packed);
            uint8 const type = ACTION_BUTTON_TYPE(packed);
            if (packed && type == ACTION_BUTTON_SPELL)
                action = CurrentRank(player, action, want.used ? want.level : player->GetLevel());
            if (!packed || !player->addActionButton(i, action, type))
                player->removeActionButton(i);
        }
        player->SendActionButtons(1);

        SavedBuild& now = st.builds[slot];
        now.lateAbilities = abilities;
        now.lateTalents = talents;
        CaptureBuild(player, now);
        for (uint32 firstSpell : now.lateAbilities)
            missing.push_back(SpellNameOf(firstSpell));
        for (auto const& [talentId, rank] : now.lateTalents)
            if (TalentPoolEntry const* t = GetTalent(talentId))
                missing.push_back(SpellNameOf(t->rankSpells[0]));
    }

    // Everything in one piece: a crash leaves either the old build or the new one.
    uint32 const guid = player->GetGUID().GetCounter();
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    player->SaveToDB(trans, false, false);
    trans->Append("UPDATE cw_char_state SET ability_essence = {}, talent_essence = {}, stat_str = {}, stat_agi = {}, "
        "stat_sta = {}, stat_int = {}, stat_spi = {}, display_power = {}, archetype = {} WHERE guid = {}",
        st.abilityEssence, st.talentEssence, st.statAlloc[0], st.statAlloc[1], st.statAlloc[2], st.statAlloc[3],
        st.statAlloc[4], uint32(st.displayPower), st.archetype, guid);
    trans->Append("DELETE FROM cw_char_abilities WHERE guid = {}", guid);
    for (auto const& [firstSpell, owned] : st.abilities)
        trans->Append("INSERT INTO cw_char_abilities (guid, first_spell, source, locked) VALUES ({}, {}, {}, {})",
            guid, firstSpell, uint32(owned.source), owned.locked ? 1 : 0);
    trans->Append("DELETE FROM cw_char_talents WHERE guid = {}", guid);
    for (auto const& [talentId, rank] : st.talents)
        trans->Append("INSERT INTO cw_char_talents (guid, talent_id, talent_rank) VALUES ({}, {}, {})",
            guid, talentId, uint32(rank));
    if (previous != slot)
        WriteBuild(trans, guid, previous, st.builds[previous], false);
    WriteBuild(trans, guid, slot, st.builds[slot], true);
    CharacterDatabase.CommitTransaction(trans);

    PushSpellCorrections(player);
    Say(player, Acore::StringFormat("You now use |cffffff00{}|r. AE left: |cff00ff00{}|r, TE left: |cff00ff00{}|r.",
        st.builds[slot].name, st.abilityEssence, st.talentEssence));
    if (!missing.empty())
    {
        std::string list;
        for (size_t i = 0; i < missing.size() && i < 8; ++i)
            list += (i ? ", " : "") + missing[i];
        if (missing.size() > 8)
            list += Acore::StringFormat(" and {} more", missing.size() - 8);
        Say(player, Acore::StringFormat("Not bought yet: {}. The build remembers them; choose it again once your level "
            "and essence allow.", list));
    }
    return true;
}

bool ClasslessMgr::NewBuild(Player* player, uint8 from, std::string* err)
{
    LoadBuilds(player);
    CharState& st = GetState(player);
    uint8 const slot = FreeSlot(st.builds);
    if (st.mode != Mode::Classless || st.exempt || (from && !st.builds.count(from)))
        return Fail(err, "There is no such build.");
    if (!slot)
        return Fail(err, Acore::StringFormat("You can keep {} builds. Delete one first.", uint32(MAX_BUILDS)));

    SavedBuild build;
    if (from)
    {
        if (from == st.activeBuild)
            CaptureBuild(player, st.builds[from]);
        build = st.builds[from];
    }
    build.name = FreeName(st.builds, from ? "Copy" : "New build");
    if (!from)
        build.level = player->GetLevel();
    st.builds[slot] = build;
    SaveBuild(player, slot);
    return true;
}

bool ClasslessMgr::RenameBuild(Player* player, uint8 slot, std::string const& name, std::string* err)
{
    LoadBuilds(player);
    CharState& st = GetState(player);
    auto build = st.builds.find(slot);
    if (st.mode != Mode::Classless || build == st.builds.end())
        return Fail(err, "There is no such build.");
    std::string const clean = CleanName(name);
    if (clean.empty())
        return Fail(err, "That name cannot be used.");
    build->second.name = clean;
    std::string escaped = clean;
    CharacterDatabase.EscapeString(escaped);
    CharacterDatabase.Execute("UPDATE cw_char_builds SET name = '{}' WHERE guid = {} AND slot = {}",
        escaped, player->GetGUID().GetCounter(), uint32(slot));
    return true;
}

bool ClasslessMgr::DeleteBuild(Player* player, uint8 slot, std::string* err)
{
    LoadBuilds(player);
    CharState& st = GetState(player);
    if (st.mode != Mode::Classless || !st.builds.count(slot))
        return Fail(err, "There is no such build.");
    if (slot == st.activeBuild)
        return Fail(err, "That is the build you are using. Change to another one first.");
    st.builds.erase(slot);
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    uint32 const guid = player->GetGUID().GetCounter();
    trans->Append("DELETE FROM cw_char_builds WHERE guid = {} AND slot = {}", guid, uint32(slot));
    trans->Append("DELETE FROM cw_char_build_entries WHERE guid = {} AND slot = {}", guid, uint32(slot));
    CharacterDatabase.CommitTransaction(trans);
    return true;
}

// ESB1-abilities-talent.rank pairs-five stats.resource bar-E, numbers in base 36.
// Action bars stay out: macros and items are the owner's own.
std::string ClasslessMgr::BuildCode(Player* player, uint8 slot, std::string* err)
{
    LoadBuilds(player);
    CharState& st = GetState(player);
    auto build = st.builds.find(slot);
    if (st.mode != Mode::Classless || build == st.builds.end())
    {
        Fail(err, "There is no such build.");
        return "";
    }
    if (slot == st.activeBuild)
        CaptureBuild(player, build->second);
    SavedBuild const& b = build->second;

    std::set<uint32> abilities = b.abilities;
    abilities.insert(b.lateAbilities.begin(), b.lateAbilities.end());
    std::map<uint32, uint8> talents = b.talents;
    for (auto const& [talentId, rank] : b.lateTalents)
        talents[talentId] = std::max(talents[talentId], rank);

    std::string code(CODE_TAG);
    char sep = '-';
    auto add = [&](uint32 value)
    {
        code += sep + Base36(value);
        sep = '.';
    };
    if (abilities.empty())
        code += '-';
    for (uint32 id : abilities)
        add(id);
    sep = '-';
    if (talents.empty())
        code += '-';
    for (auto const& [talentId, rank] : talents)
    {
        add(talentId);
        add(rank);
    }
    sep = '-';
    for (uint32 points : b.stats)
        add(points);
    add(b.power);
    return code + "-E";
}

bool ClasslessMgr::PasteBuild(Player* player, std::string_view code, std::string* err)
{
    LoadBuilds(player);
    CharState& st = GetState(player);
    if (st.mode != Mode::Classless || st.exempt)
        return Fail(err, "Saved builds are for the Classless path.");
    uint8 const slot = FreeSlot(st.builds);
    if (!slot)
        return Fail(err, Acore::StringFormat("You can keep {} builds. Delete one first.", uint32(MAX_BUILDS)));

    std::vector<std::string_view> const parts = Acore::Tokenize(code, '-', true);
    std::vector<uint32> abilities, talents, rest;
    if (parts.size() != 5 || parts[0] != CODE_TAG || parts[4] != "E" || !ReadNumbers(parts[1], abilities)
        || !ReadNumbers(parts[2], talents) || talents.size() % 2 || !ReadNumbers(parts[3], rest) || rest.size() != 6)
        return Fail(err, "That is not a complete build code.");

    SavedBuild build;
    uint32 unknown = 0;
    for (uint32 id : abilities)
        if (GetAbility(id))
            build.abilities.insert(id);
        else
            ++unknown;
    for (size_t i = 0; i < talents.size(); i += 2)
        if (TalentPoolEntry const* t = GetTalent(talents[i]); t && talents[i + 1])
            build.talents[talents[i]] = uint8(std::min<uint32>(talents[i + 1], t->maxRank));
        else
            ++unknown;
    // No Hero has this many points. It keeps the sums below far from overflowing.
    for (uint8 i = 0; i < 5; ++i)
        build.stats[i] = std::min<uint32>(rest[i], 10000);
    if (rest[5] == POWER_MANA || rest[5] == POWER_RAGE || rest[5] == POWER_ENERGY)
        build.power = uint8(rest[5]);
    build.level = player->GetLevel();
    build.name = FreeName(st.builds, "Pasted build");
    st.builds[slot] = build;
    SaveBuild(player, slot);
    Say(player, Acore::StringFormat("Added |cffffff00{}|r: {} abilities and {} talents{}. Choose it to use it.",
        build.name, build.abilities.size(), build.talents.size(),
        unknown ? Acore::StringFormat(", {} left out because this realm does not have them", unknown) : ""));
    return true;
}
