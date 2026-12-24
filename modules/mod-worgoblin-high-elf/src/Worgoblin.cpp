#include "worgoblin_loader.h"
#include "Entities/Player/BrokenRacialEffects.h"
#include "Chat.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuras.h"
#include "SpellAuraEffects.h"
#include "SpellScript.h"
#include "Config.h"

enum Spells
{
    BEST_DEALS_ANYWHERE = 69044,
};

enum WorgenRiding
{
    SPELL_APPRENTICE_RIDING  = 33388,
    SPELL_JOURNEYMAN_RIDING  = 33391,
    SPELL_RW_APPR_MALE       = 87840,
    SPELL_RW_APPR_FEMALE     = 87841,
    SPELL_RW_JOURN_MALE      = 110010,
    SPELL_RW_JOURN_FEMALE    = 110011,
    SPELL_RW_DRAKKIN_APPRENTICE = 110050,
    SPELL_RW_DRAKKIN_JOURNEYMAN = 110051,
    SPELL_RW_WORGEN_APPRENTICE = 110052,
    SPELL_RW_WORGEN_JOURNEYMAN = 110053,
    SPELL_RW_BLOODMAGE       = 800175, // the Blood Mage skill, always 100%
    RETAIL_FORM_WORGEN_HUMAN = 2, // Player::GetActiveRetailForm()
};

enum BrokenRacials : uint32
{
    SPELL_BROKEN_SALVAGER       = 110001,
    SPELL_BROKEN_KROKUL_CUNNING = 110002,
    SPELL_BROKEN_FEL_SCARRED    = 110003,
    SPELL_BROKEN_ECHO_NAARU     = 110004,
};

class worgoblin : public PlayerScript {

public:
    worgoblin() : PlayerScript("worgoblin") { }

    void OnPlayerLogin(Player* player) override
    {
        RepairBrokenRacials(player);

        if (sConfigMgr->GetOption<bool>("Announce.enable", true))
            ChatHandler(player->GetSession()).SendSysMessage("This server is running the Worgoblin and High Elf modules.");
    }

    void OnPlayerGetReputationPriceDiscount(Player const* player, FactionTemplateEntry const* factionTemplate, float& discount) override
    {
        if (!factionTemplate || !factionTemplate->faction)
            return;

        if (player->HasSpell(BEST_DEALS_ANYWHERE))
            discount *= 0.8;
    }

    void OnPlayerBeforeDurabilityRepair(Player* player, ObjectGuid /*npcGUID*/, ObjectGuid /*itemGUID*/,
        float& discountMod, uint8 /*guildBank*/) override
    {
        if (player->getRace() == RACE_BROKEN_PLAYER)
            discountMod = Acore::BrokenRacialEffects::ApplySalvagerRepairDiscount(discountMod);
    }

private:
    void RepairBrokenRacials(Player* player) const
    {
        if (player->getRace() != RACE_BROKEN_PLAYER)
            return;

        uint32 const staleRacials[] = { 20549, 20550, 20551, 20552 };
        for (uint32 spell : staleRacials)
            if (player->HasSpell(spell))
                player->removeSpell(spell, SPEC_MASK_ALL, false);

        uint32 const brokenRacials[] = {
            SPELL_BROKEN_SALVAGER,
            SPELL_BROKEN_KROKUL_CUNNING,
            SPELL_BROKEN_FEL_SCARRED,
            SPELL_BROKEN_ECHO_NAARU,
        };
        for (uint32 spell : brokenRacials)
            if (!player->HasSpell(spell))
                player->learnSpell(spell);
    }
};

class spell_rocket_barrage : public SpellScript
{
    PrepareSpellScript(spell_rocket_barrage);

    void HandleDamage(SpellEffIndex /*effIndex*/)
    {
        Unit* caster = GetCaster();
        if (!caster)
            return;

        int32 basePoints = 0 + caster->GetLevel() * 2;
        basePoints += caster->SpellBaseDamageBonusDone(GetSpellInfo()->GetSchoolMask()) * 0.429; //BM=0.429 here, don't ask me how.
        basePoints += caster->GetTotalAttackPowerValue(caster->getClass() != CLASS_HUNTER ? BASE_ATTACK : RANGED_ATTACK) * 0.25; // 0.25=BonusCoefficient, hardcoding it here
        SetEffectValue(basePoints);
    }

    void Register() override
    {
        OnEffectLaunchTarget += SpellEffectFn(spell_rocket_barrage::HandleDamage, EFFECT_0, SPELL_EFFECT_SCHOOL_DAMAGE);
    }
};

class spell_broken_echo_of_the_naaru : public AuraScript
{
    PrepareAuraScript(spell_broken_echo_of_the_naaru);

    void HandleApply(AuraEffect const* aurEff, AuraEffectHandleModes /*mode*/)
    {
        Player* player = GetTarget()->ToPlayer();
        if (!player || player->getRace() != RACE_BROKEN_PLAYER)
            return;

        const_cast<AuraEffect*>(aurEff)->SetAmount(Acore::BrokenRacialEffects::EchoHealPerTick(player->GetMaxHealth()));
    }

    void Register() override
    {
        OnEffectApply += AuraEffectApplyFn(spell_broken_echo_of_the_naaru::HandleApply,
            EFFECT_0, SPELL_AURA_PERIODIC_HEAL, AURA_EFFECT_HANDLE_REAL);
    }
};

class player_worgen_running_wild : public PlayerScript
{
public:
    player_worgen_running_wild() : PlayerScript("player_worgen_running_wild") { }

    void OnPlayerLogin(Player* player) override { HandleWorgen(player); }
    void OnPlayerLevelChanged(Player* player, uint8 /*oldLevel*/) override { HandleWorgen(player); }
    void OnPlayerLearnSpell(Player* player, uint32 spellId) override
    {
        if (spellId == SPELL_APPRENTICE_RIDING || spellId == SPELL_JOURNEYMAN_RIDING || spellId == SPELL_RW_BLOODMAGE)
            HandleWorgen(player);
    }
    void OnPlayerForgotSpell(Player* player, uint32 spellId) override
    {
        if (spellId == SPELL_RW_BLOODMAGE)
            HandleWorgen(player);
    }

private:
    void HandleWorgen(Player* player)
    {
        if (player->getRace() != RACE_WORGEN
            && (player->getRace() != RACE_DRAKKIN_ALLIANCE || player->getGender() != GENDER_MALE))
            return;

        // Worgen have Running Wild from level 1, as in retail: the fast rank at 40 or with the
        // Blood Mage skill, no riding skill needed.
        if (player->getRace() == RACE_WORGEN)
        {
            for (uint32 old : { SPELL_RW_APPR_MALE, SPELL_RW_APPR_FEMALE, SPELL_RW_JOURN_MALE, SPELL_RW_JOURN_FEMALE,
                                SPELL_RW_DRAKKIN_APPRENTICE, SPELL_RW_DRAKKIN_JOURNEYMAN })
                if (player->HasSpell(old))
                    player->removeSpell(old, SPEC_MASK_ALL, false);

            bool const fast = player->GetLevel() >= 40 || player->HasSpell(SPELL_RW_BLOODMAGE);
            uint32 const want = fast ? SPELL_RW_WORGEN_JOURNEYMAN : SPELL_RW_WORGEN_APPRENTICE;
            uint32 const other = fast ? SPELL_RW_WORGEN_APPRENTICE : SPELL_RW_WORGEN_JOURNEYMAN;
            if (player->HasSpell(other))
                player->removeSpell(other, SPEC_MASK_ALL, false);
            if (!player->HasSpell(want))
                player->learnSpell(want);
            return;
        }

        // riding-skill spells don't reliably show up on AC for DKs, so give them the fast RW at creation
        if (player->getClass() == CLASS_DEATH_KNIGHT)
        {
            uint32 rwSpell    = GetRWSpell(player, true);
            uint32 otherSpell = GetRWSpell(player, false);

            if (player->HasSpell(otherSpell))
                player->removeSpell(otherSpell, SPEC_MASK_ALL, false);

            if (!player->HasSpell(rwSpell))
                player->learnSpell(rwSpell);

            return;
        }

        uint8 level = player->GetLevel();

        if (sConfigMgr->GetOption<bool>("Worgoblin.RunningWild.FreeApprentice", true)
            && level >= 20 && !player->HasSpell(SPELL_APPRENTICE_RIDING))
            player->learnSpell(SPELL_APPRENTICE_RIDING);

        if (sConfigMgr->GetOption<bool>("Worgoblin.RunningWild.FreeJourneyman", true)
            && level >= 40 && !player->HasSpell(SPELL_JOURNEYMAN_RIDING))
            player->learnSpell(SPELL_JOURNEYMAN_RIDING);

        // The donor's wolf-mount Running Wild has no client spell and no animation; the no-mount form replaces it.
        if (player->getRace() == RACE_WORGEN)
            for (uint32 old : { SPELL_RW_APPR_MALE, SPELL_RW_APPR_FEMALE, SPELL_RW_JOURN_MALE, SPELL_RW_JOURN_FEMALE })
                if (player->HasSpell(old))
                    player->removeSpell(old, SPEC_MASK_ALL, false);

        SyncRunningWild(player);
    }

    uint32 GetRWSpell(Player* player, bool journeyman) const
    {
        // Worgen use the same no-mount form as the Drakkin (their retail model carries the self-mount animations), with
        // spells of their own.
        if (player->getRace() == RACE_WORGEN)
            return journeyman ? SPELL_RW_WORGEN_JOURNEYMAN : SPELL_RW_WORGEN_APPRENTICE;
        if (player->getRace() == RACE_DRAKKIN_ALLIANCE)
            return journeyman ? SPELL_RW_DRAKKIN_JOURNEYMAN : SPELL_RW_DRAKKIN_APPRENTICE;

        bool isMale = player->getGender() == GENDER_MALE;
        if (journeyman)
            return isMale ? SPELL_RW_JOURN_MALE : SPELL_RW_JOURN_FEMALE;
        return isMale ? SPELL_RW_APPR_MALE : SPELL_RW_APPR_FEMALE;
    }

    void SyncRunningWild(Player* player)
    {
        // Only reached for non-DKs, so these HasSpell checks are trustworthy here.
        bool hasJourneyman = player->HasSpell(SPELL_JOURNEYMAN_RIDING);
        bool hasApprentice = player->HasSpell(SPELL_APPRENTICE_RIDING);

        if (!hasJourneyman && !hasApprentice)
            return; // no riding skill yet, nothing to sync

        uint32 wantSpell  = GetRWSpell(player, hasJourneyman);
        uint32 otherSpell = GetRWSpell(player, !hasJourneyman);

        if (player->HasSpell(wantSpell) && !player->HasSpell(otherSpell))
            return; // already correct

        if (player->HasSpell(otherSpell))
            player->removeSpell(otherSpell, SPEC_MASK_ALL, false);

        if (!player->HasSpell(wantSpell))
            player->learnSpell(wantSpell);
    }
};

class spell_drakkin_running_wild : public SpellScript
{
    PrepareSpellScript(spell_drakkin_running_wild);

    SpellCastResult CheckForm()
    {
        Player* player = GetCaster()->ToPlayer();
        if (!player || (player->getRace() == RACE_DRAKKIN_ALLIANCE ? player->getGender() != GENDER_MALE : player->getRace() != RACE_WORGEN))
            return SPELL_FAILED_SPELL_UNAVAILABLE;

        if (player->GetShapeshiftForm() != FORM_NONE || player->getTransForm())
            return SPELL_FAILED_NOT_SHAPESHIFT;

        bool journeyman = GetSpellInfo()->Id == SPELL_RW_DRAKKIN_JOURNEYMAN || GetSpellInfo()->Id == SPELL_RW_WORGEN_JOURNEYMAN;
        uint16 riding = player->GetBaseSkillValue(SKILL_RIDING);
        if (player->getRace() != RACE_WORGEN && riding < (journeyman ? 150 : 75))
            return SPELL_FAILED_MIN_SKILL;

        return SPELL_CAST_OK;
    }

    void SheatheWeapons()
    {
        if (GetCaster()->HasAura(GetSpellInfo()->Id))
            GetCaster()->SetSheath(SHEATH_STATE_UNARMED);

        // Only the wolf model has the all-fours animations: a Worgen in Gilnean form drops to it first.
        Player* player = GetCaster()->ToPlayer();
        if (player && player->getRace() == RACE_WORGEN && player->GetActiveRetailForm() == RETAIL_FORM_WORGEN_HUMAN)
            player->ToggleRetailForm();
    }

    void Register() override
    {
        OnCheckCast += SpellCheckCastFn(spell_drakkin_running_wild::CheckForm);
        AfterCast += SpellCastFn(spell_drakkin_running_wild::SheatheWeapons);
    }
};

void Add_Worgoblin()
{
    new worgoblin();
    RegisterSpellScript(spell_rocket_barrage);
    RegisterSpellScript(spell_broken_echo_of_the_naaru);
    new player_worgen_running_wild();
    RegisterSpellScript(spell_drakkin_running_wild);
}
