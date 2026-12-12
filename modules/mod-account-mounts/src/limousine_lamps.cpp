/*
 * Lionheart Limousine (spell 914700): its roof lanterns glow at night.
 *
 * The model's lantern glow uses replaceable textures, so the mount has two displays that differ only in them:
 * day 914700 (dark) and night 914701 (lit). Mounting and every tick of the spell's periodic dummy (effect 2) put
 * the display matching the server's hour, which is the time of day the client shows.
 * Data: tools/limousine/install_limousine.py.
 */

#include "GameTime.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellAuraEffects.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "Timer.h"

enum LimousineDisplays
{
    DISPLAY_LIMOUSINE_DAY   = 914700,
    DISPLAY_LIMOUSINE_NIGHT = 914701
};

enum LimousineHours
{
    HOUR_NIGHT_STARTS = 20,
    HOUR_NIGHT_ENDS   = 6
};

class spell_lionheart_limousine_lamps : public AuraScript
{
    PrepareAuraScript(spell_lionheart_limousine_lamps);

    static uint32 DisplayForNow()
    {
        int const hour = Acore::Time::TimeBreakdown(GameTime::GetGameTime().count()).tm_hour;
        return hour >= HOUR_NIGHT_STARTS || hour < HOUR_NIGHT_ENDS ? DISPLAY_LIMOUSINE_NIGHT : DISPLAY_LIMOUSINE_DAY;
    }

    void UpdateLamps()
    {
        Unit* target = GetTarget();
        if (!target || !target->IsMounted())
            return;

        uint32 const display = DisplayForNow();
        if (target->GetMountID() != display)
            target->SetUInt32Value(UNIT_FIELD_MOUNTDISPLAYID, display);
    }

    void AfterApply(AuraEffect const* /*aurEff*/, AuraEffectHandleModes /*mode*/)
    {
        UpdateLamps();
    }

    void HandlePeriodic(AuraEffect const* /*aurEff*/)
    {
        UpdateLamps();
    }

    void Register() override
    {
        AfterEffectApply += AuraEffectApplyFn(spell_lionheart_limousine_lamps::AfterApply, EFFECT_0,
            SPELL_AURA_MOUNTED, AURA_EFFECT_HANDLE_REAL);
        OnEffectPeriodic += AuraEffectPeriodicFn(spell_lionheart_limousine_lamps::HandlePeriodic, EFFECT_2,
            SPELL_AURA_PERIODIC_DUMMY);
    }
};

void AddLimousineLampsScripts()
{
    RegisterSpellScript(spell_lionheart_limousine_lamps);
}
