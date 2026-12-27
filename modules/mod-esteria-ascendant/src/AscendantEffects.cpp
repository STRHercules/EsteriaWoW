#include "AscendantMgr.h"

#include "Chat.h"
#include "CombatManager.h"
#include "Creature.h"
#include "Formulas.h"
#include "GameObject.h"
#include "GameTime.h"
#include "Group.h"
#include "Item.h"
#include "ItemIdentity.h"
#include "ItemTemplate.h"
#include "LootMgr.h"
#include "ObjectAccessor.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "PlayerScript.h"
#include "Random.h"
#include "Spell.h"
#include "SpellAuraEffects.h"
#include "SpellAuras.h"
#include "SpellInfo.h"
#include "SpellMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "UnitScript.h"
#include "WorldSession.h"

/*
 * What earns Ascendant XP and what learned nodes do. Rules:
 *   - Proc damage is a share of the hit that caused it, so weapon speed changes nothing, and the numbers in
 *     ascendant_node add up to the budget directly (5% chance x 30% of the hit = 1.5% damage).
 *   - Effects of a hit are queued and run on the player's next update.
 *   - Ascendant damage neither earns XP nor causes another Ascendant effect, and extra items never roll again.
 *   - Combat effects need a creature nobody controls and the PvE context (LegacyMgr::Context).
 *   - The main hand's tree works for melee, the ranged weapon's for shots, and a shield adds its own. With a staff in
 *     hand spells count as staff hits, for XP at half value.
 */
using namespace Ascendant;

namespace
{
    constexpr uint32 EXECUTE_COOLDOWN_MS = 20 * IN_MILLISECONDS;
    constexpr uint32 TEMPO_COOLDOWN_MS = 45 * IN_MILLISECONDS;
    constexpr uint32 TEMPO_MS = 8 * IN_MILLISECONDS;
    constexpr uint32 FOCUS_COOLDOWN_MS = 45 * IN_MILLISECONDS;
    constexpr uint32 MANA_COOLDOWN_MS = 10 * IN_MILLISECONDS;
    constexpr uint32 MOMENTUM_MS = 8 * IN_MILLISECONDS;
    constexpr uint32 SLOW_MS = 4 * IN_MILLISECONDS;
    constexpr uint32 BLEED_TICKS = 3;                   // SPELL_BLEED: 6 seconds, one tick every 2
    constexpr uint32 VENOM_TICKS = 6;                   // SPELL_VENOM: 6 seconds, one tick every second
    constexpr float STAGGER_SLOW = 30.0f;
    constexpr int32 LOW_HEALTH_PCT = 35;                // where LOW_SHIELD steps in
    constexpr float EXECUTE_STRIKE = 1.5f;              // weapon damage against what Execute may not kill
    constexpr float SECOND_TARGET_RANGE = 8.0f;
    constexpr uint32 SPELL_RECENTLY_BANDAGED = 11196;
    constexpr char const* LEDGER_KEY = "ascendant";

    // Who did how much to a creature, kept on the creature: its attackers share its map, so no lock is needed.
    struct Ledger : public DataMap::Base
    {
        struct Share
        {
            uint64 total = 0;                           // all of the player's own damage
            std::map<uint16, uint64> weapons;           // the part done with each tracked weapon skill
            uint32 blocks = 0;                          // its attacks caught with a shield
        };
        std::unordered_map<ObjectGuid, Share> players;
    };

    uint32 NowMs()
    {
        return uint32(GameTime::GetGameTimeMS().count());
    }

    bool Before(uint32 now, uint32 until)
    {
        return int32(until - now) > 0;
    }

    bool Ours(SpellInfo const* spell)
    {
        return spell && spell->Id >= SPELL_FIRST && spell->Id <= SPELL_LAST;
    }

    // Fired with the ranged weapon. A wand's shot is a magic spell that repeats.
    bool Shot(SpellInfo const* spell)
    {
        return spell && (spell->DmgClass == SPELL_DAMAGE_CLASS_RANGED || spell->HasAttribute(SPELL_ATTR2_AUTO_REPEAT));
    }

    bool WeaponSpell(SpellInfo const* spell)
    {
        return Shot(spell) || (spell && spell->DmgClass == SPELL_DAMAGE_CLASS_MELEE);
    }

    // A creature nobody controls
    Creature* Wild(Unit* unit)
    {
        Creature* creature = unit ? unit->ToCreature() : nullptr;
        return creature && !creature->IsControlledByPlayer() && !creature->GetCharmerOrOwnerGUID().IsPlayer() ?
            creature : nullptr;
    }

    bool Boss(Creature const* creature)
    {
        return creature->isWorldBoss() || creature->IsDungeonBoss();
    }

    // The tracked weapon skill in that hand, 0 for none. A fishing pole counts as no weapon.
    uint16 WeaponSkill(Player const* player, WeaponAttackType type)
    {
        if (player->IsInFeralForm())
            return 0;
        Item* weapon = player->GetWeaponForAttack(type, true);
        uint16 id = weapon ? uint16(weapon->GetSkill()) : 0;
        // Bare hands, not a broken or disarmed weapon
        if (type == BASE_ATTACK && !weapon && !player->GetItemByPos(INVENTORY_SLOT_BAG_0, EQUIPMENT_SLOT_MAINHAND))
            id = SKILL_UNARMED;
        Skill const* skill = id ? sAscendantMgr->GetSkill(id) : nullptr;
        return skill && skill->kind == KIND_WEAPON ? id : 0;
    }

    // The tree at work: the main-hand weapon's for melee, the ranged weapon's for shots
    uint16 TreeSkill(Player const* player, bool ranged)
    {
        return WeaponSkill(player, ranged ? RANGED_ATTACK : BASE_ATTACK);
    }

    // SKILL_SHIELD while a shield is worn. Player::GetShield also returns books and orbs.
    uint16 ShieldSkill(Player const* player)
    {
        Item const* shield = player->IsInFeralForm() ? nullptr : player->GetShield(true);
        return shield && shield->GetTemplate()->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD ? SKILL_SHIELD : 0;
    }

    // The tree a hit belongs to, 0 for none
    uint16 HitSkill(Player const* player, SpellInfo const* spell, WeaponAttackType type)
    {
        if (!spell || WeaponSpell(spell))
            return WeaponSkill(player, type);
        uint16 const melee = TreeSkill(player, false);
        return melee == SKILL_STAVES ? melee : 0;
    }

    uint32 HitSchool(Player const* player, SpellInfo const* spell)
    {
        if (!spell)
            return SPELL_SCHOOL_MASK_NORMAL;
        if (spell->HasAttribute(SPELL_ATTR2_AUTO_REPEAT))
            if (Item const* wand = player->GetWeaponForAttack(RANGED_ATTACK, true);
                wand && wand->GetTemplate()->SubClass == ITEM_SUBCLASS_WEAPON_WAND)
                return 1u << wand->GetTemplate()->Damage[0].DamageType;
        return spell->GetSchoolMask();
    }

    bool Roll(Fx const* fx)
    {
        return fx && fx->amount > 0.0f && roll_chance_f(fx->amount);
    }

    bool IsCommon(ItemTemplate const* proto, uint32 quality = ITEM_QUALITY_NORMAL)
    {
        return proto && proto->Quality <= quality && !proto->MaxCount &&
            (proto->Class == ITEM_CLASS_TRADE_GOODS || proto->Class == ITEM_CLASS_GEM);
    }

    // ---------------------------------------------------------------------------------------------- weapon hits

    void OnHit(Player* player, State& state, Creature* victim, uint32 damage, uint16 skill, uint32 school)
    {
        uint32 const now = NowMs();
        uint32 const left = victim->GetHealth() - damage;
        bool const boss = Boss(victim);
        auto find = [&](Effect effect) { return sAscendantMgr->Find(&state, skill, effect); };
        auto queue = [&](Effect effect, float amount)
        {
            state.pending.push_back({ effect, victim->GetGUID(), amount, skill, school });
        };
        // "param% chance", for amount% of the hit or for the node's own amount
        auto share = [&](Effect effect)
        {
            Fx const* fx = find(effect);
            if (!fx || !roll_chance_f(fx->param))
                return false;
            queue(effect, damage * fx->amount / 100.0f);
            return true;
        };
        auto apply = [&](Effect effect)
        {
            Fx const* fx = find(effect);
            if (!fx || !roll_chance_f(fx->param))
                return false;
            queue(effect, fx->amount);
            return true;
        };
        auto ready = [now](uint32& until, uint32 cooldown, bool triggered)
        {
            if (triggered)
                until = now + cooldown;
        };

        bool guard = share(STRIKE);
        guard |= share(STAGGER);
        share(BLEED);
        share(VENOM);

        if (Fx const* fx = find(PIERCE))
        {
            float chance = fx->param;
            if (Fx const* sweep = find(MOMENTUM_SWEEP), *stacks = find(MOMENTUM);
                sweep && stacks && player->GetAuraCount(SPELL_MOMENTUM) >= uint32(stacks->param))
                chance += sweep->amount;
            if (find(OPENER_SWEEP) && victim->IsFullHealth())
                chance = 100.0f;
            if (roll_chance_f(chance))
            {
                queue(PIERCE, damage * fx->amount / 100.0f);
                if (Fx const* stun = find(KNOCKDOWN); stun && !boss && !Before(now, state.knockdownReady))
                {
                    state.knockdownReady = now + uint32(stun->param * IN_MILLISECONDS);
                    queue(KNOCKDOWN, stun->amount);
                }
            }
        }

        if (Fx const* fx = find(COMBO))
        {
            Fx const* sooner = find(COMBO_COUNT);
            if (++state.combo >= uint32(sooner ? sooner->amount : fx->param))
            {
                state.combo = 0;
                queue(STRIKE, damage * fx->amount / 100.0f);
            }
        }

        if (Fx const* fx = find(EXECUTE);
            fx && !Before(now, state.executeReady) && !boss && !sAscendantMgr->Exempt(victim->GetEntry()))
        {
            Fx const* window = find(EXECUTE_WINDOW);
            float const below = fx->param + (window ? window->amount : 0.0f);
            if (left * 100.0f < victim->GetMaxHealth() * below && Roll(fx))
            {
                Fx const* faster = find(EXECUTE_COOLDOWN);
                state.executeReady = now + (faster ? uint32(faster->amount * IN_MILLISECONDS) : EXECUTE_COOLDOWN_MS);
                queue(EXECUTE, 0.0f);
            }
        }

        apply(SUNDER);
        apply(WEAKEN);
        if (!boss)
        {
            if (apply(SLOW))
            {
                guard = true;
                if (Fx const* fx = find(SPEED_AFTER))
                    queue(SPEED_AFTER, fx->amount);
            }
            apply(DISARM);
            apply(PIN);
        }
        if (!Before(now, state.tempoReady))
            ready(state.tempoReady, TEMPO_COOLDOWN_MS, apply(TEMPO));
        if (!Before(now, state.focusReady))
            ready(state.focusReady, FOCUS_COOLDOWN_MS, apply(FOCUS));
        if (player->GetMaxPower(POWER_MANA) && !Before(now, state.manaReady))
            ready(state.manaReady, MANA_COOLDOWN_MS, apply(MANA_RETURN));
        if (find(MOMENTUM))
            queue(MOMENTUM, 1.0f);
        if (Fx const* fx = guard ? find(GUARD_AFTER) : nullptr)
            queue(GUARD_AFTER, fx->amount);
    }

    // The hit that kills: what moves on to the next enemy
    void OnKill(Player* player, State& state, Creature* victim, uint16 skill)
    {
        if (Fx const* fx = sAscendantMgr->Find(&state, skill, KILL_CLEAVE))
            state.pending.push_back({ KILL_CLEAVE, victim->GetGUID(), fx->amount, skill });
        if (sAscendantMgr->Find(&state, skill, VENOM_SPREAD))
            if (AuraEffect const* venom = victim->GetAuraEffect(SPELL_VENOM, EFFECT_0, player->GetGUID()))
                state.pending.push_back({ VENOM_SPREAD, victim->GetGUID(), float(venom->GetAmount()), skill });
    }

    void Deal(Player* player, Unit* victim, uint32 damage, uint32 spellId, uint32 school = SPELL_SCHOOL_MASK_NORMAL,
        bool absorb = true)
    {
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(spellId);
        SpellSchoolMask const mask = SpellSchoolMask(school);
        if (!spell || !damage || victim->IsImmunedToDamageOrSchool(mask))
            return;
        uint32 absorbed = 0;
        if (absorb)
        {
            DamageInfo info(player, victim, damage, spell, mask, SPELL_DIRECT_DAMAGE);
            Unit::CalcAbsorbResist(info);
            damage = info.GetDamage();
            absorbed = info.GetAbsorb();
        }
        player->SendSpellNonMeleeDamageLog(victim, spell, damage, mask, absorbed, 0, false, 0);
        Unit::DealDamage(player, victim, damage, nullptr, SPELL_DIRECT_DAMAGE, mask, spell, false);
    }

    void WeaponStrike(Player* player, Unit* victim, float factor, uint32 spellId)
    {
        uint32 const damage = uint32(player->CalculateDamage(BASE_ATTACK, false, true) * factor);
        Deal(player, victim, Unit::CalcArmorReducedDamage(player, victim, damage, nullptr, 0, BASE_ATTACK), spellId);
    }

    void CastWith(Player* player, Unit* target, uint32 spellId, int32 amount)
    {
        player->CastCustomSpell(target, spellId, &amount, nullptr, nullptr, true);
    }

    // ... with a length of its own
    void CastFor(Player* player, Unit* target, uint32 spellId, int32 amount, float milliseconds)
    {
        CastWith(player, target, spellId, amount);
        if (Aura* aura = target->GetAura(spellId, player->GetGUID()))
        {
            aura->SetMaxDuration(int32(milliseconds));
            aura->SetDuration(aura->GetMaxDuration());
        }
    }

    void Execute(Player* player, Creature* victim)
    {
        // Death Touch: creatures immune to it are immune here
        SpellInfo const* instakill = sSpellMgr->GetSpellInfo(5);
        bool const heavy = victim->isElite() || victim->GetLevel() > player->GetLevel() ||
            victim->GetMap()->IsDungeon() || (instakill && victim->IsImmunedToSpellEffect(instakill, 0, player));
        if (heavy)
            WeaponStrike(player, victim, EXECUTE_STRIKE, SPELL_EXECUTE);
        else
            Deal(player, victim, victim->GetHealth(), SPELL_EXECUTE, SPELL_SCHOOL_MASK_NORMAL, false);
    }

    // Enemies next to the target that already fight the player: an effect never pulls anything new.
    std::vector<Unit*> NearTarget(Player* player, Unit* victim, std::size_t limit)
    {
        std::vector<Unit*> found;
        for (auto const& [guid, reference] : player->GetCombatManager().GetPvECombatRefs())
        {
            Unit* other = reference->GetOther(player);
            if (other != victim && Wild(other) && other->IsAlive() && player->IsValidAttackTarget(other) &&
                other->IsWithinDist(victim, SECOND_TARGET_RANGE))
                found.push_back(other);
            if (found.size() >= limit)
                break;
        }
        return found;
    }

    void RunPending(Player* player, State& state)
    {
        std::vector<Pending> const pending = std::exchange(state.pending, {});
        for (Pending const& entry : pending)
        {
            if (!player->IsAlive())
                return;
            auto find = [&](Effect effect) { return sAscendantMgr->Find(&state, entry.skill, effect); };
            Fx const* more = find(LONGER);
            float const longer = more ? more->amount * IN_MILLISECONDS : 0.0f;
            int32 const amount = std::lround(entry.amount);

            // on the player
            switch (entry.effect)
            {
                case TEMPO:
                    CastFor(player, player, SPELL_TEMPO, amount, TEMPO_MS + longer);
                    continue;
                case MOMENTUM:
                    CastFor(player, player, SPELL_MOMENTUM, amount, MOMENTUM_MS + longer);
                    continue;
                case GUARD_AFTER:                       // the aura keeps tenths of a percent, see GuardPct
                    if (Fx const* fx = find(GUARD_AFTER))
                        CastFor(player, player, SPELL_GUARD, std::lround(entry.amount * 10.0f),
                            fx->param * IN_MILLISECONDS);
                    continue;
                case SPEED_AFTER:                       // profession trees name their own seconds
                    if (Fx const* fx = find(SPEED_AFTER); fx && fx->param > 0.0f)
                        CastFor(player, player, SPELL_SPEED, amount, fx->param * IN_MILLISECONDS);
                    else
                        CastWith(player, player, SPELL_SPEED, amount);
                    continue;
                case BANDAGE_CLEANSE:
                    if (Unit* patient = ObjectAccessor::GetUnit(*player, entry.target))
                        patient->RemoveAurasWithMechanic(uint64(1) << MECHANIC_BLEED);
                    continue;
                case FOCUS:
                    CastWith(player, player, SPELL_FOCUS, amount);
                    continue;
                case MANA_RETURN:
                    player->ModifyPower(POWER_MANA, int32(player->GetMaxPower(POWER_MANA) * entry.amount / 100.0f));
                    continue;
                default:
                    break;
            }

            Creature* victim = Wild(ObjectAccessor::GetUnit(*player, entry.target));
            if (!victim)
                continue;
            // from a creature that just died to the next one
            if (entry.effect == KILL_CLEAVE || entry.effect == VENOM_SPREAD)
            {
                for (Unit* other : NearTarget(player, victim, 1))
                    if (entry.effect == KILL_CLEAVE)
                        WeaponStrike(player, other, entry.amount / 100.0f, SPELL_STRIKE);
                    else
                        CastFor(player, other, SPELL_VENOM, amount, VENOM_TICKS * IN_MILLISECONDS + longer);
                continue;
            }

            if (!victim->IsAlive() || victim->IsInEvadeMode() || !player->IsValidAttackTarget(victim))
                continue;
            // slows what a counter, a disarm or a root just hit
            auto slowAfter = [&](float milliseconds)
            {
                if (Fx const* slow = find(SLOW_AFTER); slow && victim->IsAlive() && !Boss(victim))
                    CastFor(player, victim, SPELL_SLOW, -std::lround(slow->amount), milliseconds);
            };
            switch (entry.effect)
            {
                case STRIKE:
                    Deal(player, victim, uint32(entry.amount), SPELL_STRIKE, entry.school);
                    break;
                case STAGGER:
                    Deal(player, victim, uint32(entry.amount), SPELL_STRIKE, entry.school);
                    if (victim->IsAlive() && !Boss(victim))
                        CastWith(player, victim, SPELL_SLOW, -std::lround(STAGGER_SLOW));
                    break;
                case BLEED:
                    if (int32 const tick = std::lround(entry.amount / BLEED_TICKS); tick > 0)
                        CastWith(player, victim, SPELL_BLEED, tick);
                    break;
                case VENOM:
                    if (int32 const tick = std::lround(entry.amount / VENOM_TICKS); tick > 0)
                        CastFor(player, victim, SPELL_VENOM, tick, VENOM_TICKS * IN_MILLISECONDS + longer);
                    break;
                case PIERCE:
                {
                    Fx const* bleeds = find(PIERCE_BLEED);
                    for (Unit* other : NearTarget(player, victim, Roll(find(PIERCE_SECOND)) ? 2 : 1))
                    {
                        Deal(player, other, uint32(entry.amount), SPELL_STRIKE, entry.school);
                        int32 const tick = bleeds ?
                            std::lround(entry.amount * bleeds->amount / 100.0f / BLEED_TICKS) : 0;
                        if (tick > 0 && other->IsAlive())
                            CastWith(player, other, SPELL_BLEED, tick);
                    }
                    break;
                }
                case KNOCKDOWN:
                    CastFor(player, victim, SPELL_KNOCKDOWN, 1, entry.amount * IN_MILLISECONDS);
                    break;
                case EXECUTE:
                    Execute(player, victim);
                    break;
                case SUNDER:
                {
                    CastWith(player, victim, SPELL_SUNDER, -amount);
                    if (find(SUNDER_SPREAD))
                        for (Unit* other : NearTarget(player, victim, 1))
                            CastWith(player, other, SPELL_SUNDER, -amount);
                    break;
                }
                case WEAKEN:                            // tenths of a percent, see GuardPct
                    CastWith(player, victim, SPELL_WEAKEN, std::lround(entry.amount * 10.0f));
                    break;
                case SLOW:
                    CastFor(player, victim, SPELL_SLOW, -amount, SLOW_MS + longer);
                    break;
                case DISARM:
                    CastFor(player, victim, SPELL_DISARM, 1, entry.amount * IN_MILLISECONDS);
                    slowAfter(SLOW_MS);
                    break;
                case PIN:
                    CastFor(player, victim, SPELL_PIN, 1, entry.amount * IN_MILLISECONDS);
                    slowAfter(entry.amount * IN_MILLISECONDS + SLOW_MS);
                    break;
                case RIPOSTE:
                    if (!player->IsWithinMeleeRange(victim))
                        break;
                    WeaponStrike(player, victim, entry.amount / 100.0f, SPELL_STRIKE);
                    slowAfter(SLOW_MS);
                    break;
                default:
                    break;
            }
        }
    }

    // Bonuses that live on the character: brought in line with the weapon in hand, the tree and the place each second.
    void SyncStats(Player* player, State& state)
    {
        uint16 const melee = state.pve ? TreeSkill(player, false) : 0;
        uint16 const ranged = state.pve ? TreeSkill(player, true) : 0;
        uint16 const shield = ShieldSkill(player);
        auto amount = [&state](uint16 skill, Effect effect)
        {
            Fx const* fx = sAscendantMgr->Find(&state, skill, effect);
            return fx ? fx->amount : 0.0f;
        };
        auto crit = [player](float& applied, float want, std::initializer_list<BaseModGroup> groups)
        {
            if (applied == want)
                return;
            for (BaseModGroup group : groups)
            {
                if (applied != 0.0f)
                    player->HandleBaseModFlatValue(group, applied, false);
                if (want != 0.0f)
                    player->HandleBaseModFlatValue(group, want, true);
            }
            applied = want;
        };
        crit(state.critMelee, amount(melee, CRIT_PCT), { CRIT_PERCENTAGE, OFFHAND_CRIT_PERCENTAGE });
        crit(state.critRanged, amount(ranged, CRIT_PCT), { RANGED_CRIT_PERCENTAGE });

        // Chances the character sheet builds from combat rating
        auto rating = [player](int32& applied, CombatRating type, float pct)
        {
            int32 const want = pct > 0.0f ? int32(std::lround(pct / player->GetRatingMultiplier(type))) : 0;
            if (applied == want)
                return;
            player->ApplyRatingMod(type, applied, false);
            player->ApplyRatingMod(type, want, true);
            applied = want;
        };
        rating(state.critSpell, CR_CRIT_SPELL, melee == SKILL_STAVES ? amount(melee, CRIT_PCT) : 0.0f);
        rating(state.hitRanged, CR_HIT_RANGED, amount(ranged, HIT_PCT));
        rating(state.block, CR_BLOCK, state.pve ? amount(shield, BLOCK_PCT) : 0.0f);

        // Listens to dodges, parries and blocks. Blocks also earn the shield's XP, so it stays on without PvE effects.
        bool const stance = amount(melee, Ascendant::RIPOSTE) > 0.0f || amount(melee, SPEED_AFTER) > 0.0f ||
            amount(melee, DODGE_TEMPO) > 0.0f || sAscendantMgr->Active(&state, shield);
        if (stance != player->HasAura(SPELL_STANCE))
        {
            if (stance)
                player->CastSpell(player, SPELL_STANCE, true);
            else
                player->RemoveAurasDueToSpell(SPELL_STANCE);
        }

        auto passive = [player](uint32 spellId, float want)
        {
            int32 const value = std::lround(want);
            AuraEffect const* now = player->GetAuraEffect(spellId, EFFECT_0);
            if ((now ? now->GetAmount() : 0) == value)
                return;
            player->RemoveAurasDueToSpell(spellId);
            if (value)
                CastWith(player, player, spellId, value);
        };
        passive(SPELL_EAGLE_EYE, amount(ranged, RANGE));
        passive(SPELL_FLEET_HAND, amount(ranged, MOVE_SPEED));
        passive(SPELL_STEADY, amount(melee, PUSHBACK));
        passive(SPELL_BLOCK_VALUE, state.pve ? amount(shield, BLOCK_VALUE) : 0.0f);

        if (!state.pve || !player->IsAlive() || !player->IsInCombat() || !player->HealthBelowPct(LOW_HEALTH_PCT))
            return;
        for (uint16 const skill : { melee, shield })
            if (Fx const* fx = sAscendantMgr->Find(&state, skill, LOW_SHIELD); fx && !Before(NowMs(), state.wardReady))
            {
                state.wardReady = NowMs() + uint32(fx->param * IN_MILLISECONDS);
                CastWith(player, player, SPELL_WARD, int32(player->GetMaxHealth() * fx->amount / 100.0f));
            }
    }

    // How much less damage this creature deals to the player, from every tree at work together
    float GuardPct(Player const* player, State* state, Unit const* attacker)
    {
        if (!state->weapons || !state->pve)
            return 0.0f;
        uint16 const melee = TreeSkill(player, false);
        float pct = 0.0f;
        for (uint16 const skill : { melee, ShieldSkill(player) })
            if (Fx const* fx = sAscendantMgr->Find(state, skill, GUARD_PCT))
                pct += fx->amount;
        if (AuraEffect const* guard = player->GetAuraEffect(SPELL_GUARD, EFFECT_0))
            pct += guard->GetAmount() / 10.0f;
        if (AuraEffect const* weak = attacker->GetAuraEffect(SPELL_WEAKEN, EFFECT_0, player->GetGUID()))
            pct += weak->GetAmount() / 10.0f;
        if (Fx const* fx = sAscendantMgr->Find(state, melee, MOMENTUM_GUARD), *full =
            sAscendantMgr->Find(state, melee, MOMENTUM);
            fx && full && player->GetAuraCount(SPELL_MOMENTUM) >= uint32(full->param))
            pct += fx->amount;
        return std::min(pct, MAX_GUARD_PCT);
    }

    bool Mines(SpellInfo const* spell)
    {
        for (SpellEffectInfo const& effect : spell->Effects)
            if (effect.Effect == SPELL_EFFECT_OPEN_LOCK && effect.MiscValue == LOCKTYPE_MINING)
                return true;
        return false;
    }

    // Damage between the player and a wild creature, before it is applied
    float DamageFactor(Unit* target, Unit* attacker, SpellInfo const* spell)
    {
        if (!target || !attacker || Ours(spell))
            return 1.0f;
        if (Player* player = attacker->ToPlayer())
        {
            State* state = sAscendantMgr->Get(player);
            if (!state || !state->pve || !Wild(target))
                return 1.0f;
            if (spell && sAscendantMgr->Explosive(spell->Id))
            {
                Fx const* blast = sAscendantMgr->Find(state, SKILL_ENGINEERING, EXPLOSIVE_PCT);
                return blast ? 1.0f + blast->amount / 100.0f : 1.0f;
            }
            if (!state->weapons)
                return 1.0f;
            // the off hand gains from the main hand's tree
            uint16 const skill = HitSkill(player, spell, Shot(spell) ? RANGED_ATTACK : BASE_ATTACK);
            Progress const* progress = sAscendantMgr->Active(state, skill);
            if (!progress)
                return 1.0f;
            FxTable const& fx = progress->fx;
            float pct = fx[DAMAGE_PCT].amount;
            if (fx[DISTANCE_PCT].on && !player->IsWithinDist(target, fx[DISTANCE_PCT].param))
                pct += fx[DISTANCE_PCT].amount;
            if (fx[OPENER_PCT].on && target->IsFullHealth())
                pct += fx[OPENER_PCT].amount;
            if (fx[BEHIND_PCT].on && !target->HasInArc(float(M_PI), player))
                pct += fx[BEHIND_PCT].amount;
            if (fx[STILL_PCT].on && !player->isMoving())
                pct += fx[STILL_PCT].amount;
            if (fx[MOMENTUM].on && fx[MOMENTUM].param > 0.0f)
                pct += fx[MOMENTUM].amount *
                    std::min(1.0f, player->GetAuraCount(SPELL_MOMENTUM) / fx[MOMENTUM].param);
            return 1.0f + pct / 100.0f;
        }
        if (Player* player = target->ToPlayer())
        {
            State* state = sAscendantMgr->Get(player);
            if (!state || !Wild(attacker))
                return 1.0f;
            float const factor = 1.0f - GuardPct(player, state, attacker) / 100.0f;
            Fx const* fx = state->yields ? sAscendantMgr->Find(state, SKILL_MINING, STONESKIN) : nullptr;
            if (!fx)
                return factor;
            Spell const* cast = player->GetCurrentSpell(CURRENT_GENERIC_SPELL);
            if (Before(NowMs(), state->stoneskinUntil) || (cast && Mines(cast->GetSpellInfo())))
                return factor * (1.0f - std::min(fx->amount, 50.0f) / 100.0f);
            return factor;
        }
        return 1.0f;
    }

    // ------------------------------------------------------------------------------------------------- the kill

    float KillValue(Creature const* creature)
    {
        if (creature->isWorldBoss())
            return 1500.0f;
        if (creature->IsDungeonBoss())
            return creature->GetMap()->IsRaid() ? 1500.0f : 500.0f;
        uint32 const rank = creature->GetCreatureTemplate()->rank;
        if (rank == CREATURE_ELITE_RARE || rank == CREATURE_ELITE_RAREELITE)
            return 250.0f;
        return creature->isElite() ? 60.0f : 30.0f;
    }

    uint32 GroupNear(Player* player, Creature const* creature)
    {
        Group* group = player->GetGroup();
        if (!group)
            return 1;
        uint32 members = 0;
        for (GroupReference* itr = group->GetFirstMember(); itr; itr = itr->next())
            if (Player* member = itr->GetSource(); member && member->IsAtGroupRewardDistance(creature))
                ++members;
        return std::max<uint32>(1, members);
    }

    void PayKill(Creature* creature)
    {
        Ledger* ledger = creature->CustomData.Get<Ledger>(LEDGER_KEY);
        if (!ledger || ledger->players.empty())
            return;
        auto const players = std::exchange(ledger->players, {});     // the same object respawns
        if (creature->IsCritter() || !Wild(creature) ||
            creature->GetCreatureTemplate()->HasFlagsExtra(CREATURE_FLAG_EXTRA_NO_SKILL_GAINS))
            return;
        for (auto const& [guid, share] : players)
        {
            Player* player = ObjectAccessor::GetPlayer(*creature, guid);
            State* state = sAscendantMgr->Get(player);
            if (!state || creature->GetLevel() <= Acore::XP::GetGrayLevel(player->GetLevel()))
                continue;
            uint32 const group = GroupNear(player, creature);
            for (auto const& [skill, damage] : share.weapons)
                sAscendantMgr->Award(player, *state, skill, KillValue(creature) *
                    KillShare(damage, share.total, group, creature->GetMaxHealth()));
            if (share.blocks)
                sAscendantMgr->Award(player, *state, SKILL_SHIELD, KillValue(creature) * BlockShare(share.blocks));
        }
    }

    // ------------------------------------------------------------------------------------------- yields and crafts

    void Rest(Player* player, Fx const* fx)
    {
        if (!fx || player->IsInCombat() || !player->IsAlive())
            return;
        player->ModifyHealth(int32(player->GetMaxHealth() * fx->amount / 100.0f));
        if (player->GetMaxPower(POWER_MANA))
            player->ModifyPower(POWER_MANA, int32(player->GetMaxPower(POWER_MANA) * fx->amount / 100.0f));
    }

    void OnGather(Player* player, State& state, uint16 skill, uint32 required)
    {
        Skill const* track = sAscendantMgr->GetSkill(skill);
        if (!track || track->kind != KIND_GATHERING || !sAscendantMgr->Active(&state, skill))
            return;
        bool const lock = skill == SKILL_LOCKPICKING;
        bool const box = lock && state.picked;
        sAscendantMgr->Award(player, state, skill, lock ? LockXp(box ? 15 : 60, required) :
            GatherXp(player->GetLootGUID().IsCreature() ? 25 : 60, required));
        if (!state.yields)
            return;

        auto find = [&](Effect effect) { return sAscendantMgr->Find(&state, skill, effect); };
        auto bonus = [&](Effect effect)
        {
            if (Roll(find(effect)))
                sAscendantMgr->GiveBonus(player, state, skill, effect);
        };
        if (Fx const* fx = find(STONESKIN))
            state.stoneskinUntil = NowMs() + uint32(fx->param * IN_MILLISECONDS);
        if (Fx const* fx = state.pve ? find(SPEED_AFTER) : nullptr)
            state.pending.push_back({ SPEED_AFTER, player->GetGUID(), fx->amount, skill });
        Rest(player, find(REST_PCT));
        if (required < 300)
            return;
        bonus(BONUS_ITEM);
        bonus(SECOND_ITEM);
        if (lock)
        {
            bonus(box ? BOX_ITEM : CHEST_ITEM);
            bonus(box ? BOX_RARE : CHEST_RARE);
        }
        if (required >= 350)
        {
            bonus(RARE_ITEM);
            bonus(TROPHY);
        }
    }

    // The trees that gain when an item of this kind is broken down: whoever gathered it and whoever uses the result
    std::vector<uint16> SalvageSkills(ItemTemplate const* proto)
    {
        if (proto->HasFlag(ITEM_FLAG_IS_PROSPECTABLE))
            return { SKILL_MINING, SKILL_JEWELCRAFTING };
        if (proto->HasFlag(ITEM_FLAG_IS_MILLABLE))
            return { SKILL_HERBALISM, SKILL_INSCRIPTION };
        if (proto->DisenchantID && !proto->HasFlag(ITEM_FLAG_HAS_LOOT))
            return { SKILL_ENCHANTING };
        return {};
    }

    // Prospecting, milling and disenchanting, when their loot opens: the gathering hook only sees the first two, and
    // only on realms that let them raise the skill.
    void OnBreak(Player* player, State& state, Item const* item)
    {
        std::pair<ObjectGuid, uint32> const now(item->GetGUID(), item->GetCount());
        if (std::exchange(state.broken, now) == now)            // the same loot opened again
            return;
        ItemTemplate const* proto = item->GetTemplate();
        std::vector<uint16> const skills = SalvageSkills(proto);
        if (skills.empty())
            return;
        uint32 const required = skills.back() == SKILL_ENCHANTING ? proto->RequiredDisenchantSkill :
            proto->RequiredSkillRank;
        sAscendantMgr->Award(player, state, skills.back(), GatherXp(10, required));
        if (!state.yields || required < 300)
            return;
        for (uint16 const skill : skills)
            if (Roll(sAscendantMgr->Find(&state, skill, SALVAGE_RARE)))
                sAscendantMgr->GiveBonus(player, state, skill, SALVAGE_RARE);
    }

    void OnCatch(Player* player, State& state, uint32 zoneSkill)
    {
        if (!sAscendantMgr->Active(&state, SKILL_FISHING))
            return;
        GameObject* bobber = ObjectAccessor::GetGameObject(*player, player->GetGuidValue(UNIT_FIELD_CHANNEL_OBJECT));
        bool const pool = bobber && bobber->LookupFishingHoleAround(20.0f + CONTACT_DISTANCE);
        float const xp = GatherXp(40, zoneSkill) * (pool ? 1.5f : 1.0f);
        sAscendantMgr->Award(player, state, SKILL_FISHING, xp);
        if (!state.yields || xp <= 0.0f)
            return;
        if (Roll(sAscendantMgr->Find(&state, SKILL_FISHING, BONUS_ITEM)))
            sAscendantMgr->GiveBonus(player, state, SKILL_FISHING, BONUS_ITEM);
        if (Roll(sAscendantMgr->Find(&state, SKILL_FISHING, SECOND_ITEM)))
            sAscendantMgr->GiveBonus(player, state, SKILL_FISHING, SECOND_ITEM);
        if (pool && Roll(sAscendantMgr->Find(&state, SKILL_FISHING, RARE_ITEM)))
            sAscendantMgr->GiveBonus(player, state, SKILL_FISHING, RARE_ITEM);
    }

    bool LockNeeds(uint32 lockId, uint32 type)
    {
        if (LockEntry const* lock = sLockStore.LookupEntry(lockId))
            for (uint8 i = 0; i < MAX_LOCK_CASE; ++i)
                if (lock->Type[i] == LOCK_KEY_SKILL && lock->Index[i] == type)
                    return true;
        return false;
    }

    void OnLoot(Player* player, State& state, Item* item, uint32 count, ObjectGuid source)
    {
        ItemTemplate const* proto = item->GetTemplate();
        auto more = [&](uint16 skill, Effect effect, uint32 extra)
        {
            if (Roll(sAscendantMgr->Find(&state, skill, effect)))
                sAscendantMgr->GiveItem(player, state, skill, proto->ItemId, extra, false);
        };
        auto gathered = [&](uint32 skill, uint32 good)
        {
            if (!IsCommon(proto))
                return;
            more(uint16(skill), YIELD_PCT, 1);
            if (proto->SubClass != good)
                return;
            if (Fx const* fx = sAscendantMgr->Find(&state, uint16(skill), DOUBLE_YIELD))
                more(uint16(skill), DOUBLE_YIELD, uint32(fx->param));
            more(uint16(skill), SECOND_YIELD, count);
        };
        auto unlocked = [&]()
        {
            if (IsCommon(proto) || (proto->Class == ITEM_CLASS_CONSUMABLE && proto->Quality <= ITEM_QUALITY_NORMAL))
                more(SKILL_LOCKPICKING, YIELD_PCT, 1);
        };

        if (source.IsItem())
        {
            Item const* from = player->GetItemByGuid(source);
            if (!from)
                return;
            if (LockNeeds(from->GetTemplate()->LockID, LOCKTYPE_PICKLOCK))
                unlocked();
            else if (IsCommon(proto, ITEM_QUALITY_UNCOMMON))
                for (uint16 const skill : SalvageSkills(from->GetTemplate()))
                    more(skill, SALVAGE_PCT, 1);
            return;
        }
        if (source.IsCreature())
        {
            Creature const* creature = ObjectAccessor::GetCreature(*player, source);
            if (!creature)
                return;
            if (creature->loot.loot_type == LOOT_SKINNING)
            {
                uint32 const skill = creature->GetCreatureTemplate()->GetRequiredLootSkill();
                gathered(skill, skill == SKILL_MINING ? ITEM_SUBCLASS_METAL_STONE :
                    skill == SKILL_HERBALISM ? ITEM_SUBCLASS_HERB : ITEM_SUBCLASS_LEATHER);
            }
            else if (creature->GetCreatureTemplate()->type == CREATURE_TYPE_HUMANOID && IsCommon(proto) &&
                proto->SubClass == ITEM_SUBCLASS_CLOTH)
                more(SKILL_TAILORING, CLOTH_PCT, 1);
            return;
        }
        GameObjectTemplate const* object = source.IsGameObject() ?
            sObjectMgr->GetGameObjectTemplate(source.GetEntry()) : nullptr;
        if (!object)
            return;
        if (object->type == GAMEOBJECT_TYPE_FISHINGNODE || object->type == GAMEOBJECT_TYPE_FISHINGHOLE)
        {
            // raw fish is a consumable or a trade good
            if (proto->Quality > ITEM_QUALITY_NORMAL ||
                (proto->Class != ITEM_CLASS_TRADE_GOODS && proto->Class != ITEM_CLASS_CONSUMABLE))
                return;
            more(SKILL_FISHING, YIELD_PCT, 1);
            if (Fx const* fx = sAscendantMgr->Find(&state, SKILL_FISHING, DOUBLE_YIELD))
                more(SKILL_FISHING, DOUBLE_YIELD, uint32(fx->param));
            if (object->type == GAMEOBJECT_TYPE_FISHINGHOLE)
                more(SKILL_FISHING, POOL_PCT, 1);
        }
        else if (object->type == GAMEOBJECT_TYPE_CHEST)
        {
            if (LockNeeds(object->GetLockId(), LOCKTYPE_MINING))
                gathered(SKILL_MINING, ITEM_SUBCLASS_METAL_STONE);
            else if (LockNeeds(object->GetLockId(), LOCKTYPE_HERBALISM))
                gathered(SKILL_HERBALISM, ITEM_SUBCLASS_HERB);
            else if (LockNeeds(object->GetLockId(), LOCKTYPE_PICKLOCK))
                unlocked();
        }
    }

    constexpr float MASTERCRAFT_LINE_PCT = 3.0f;    // what the Masterwork node adds, for crafters without it

    // The gear a Masterwork specialization speaks of: the param of masterwork_a, _b and _plus
    bool OfKind(ItemTemplate const* proto, uint32 kind)
    {
        bool const armor = proto->Class == ITEM_CLASS_ARMOR;
        bool const shield = armor && proto->SubClass == ITEM_SUBCLASS_ARMOR_SHIELD;
        switch (kind)
        {
            case 1: return armor && !shield;
            case 2: return proto->Class == ITEM_CLASS_WEAPON || shield;
            case 3: return armor && proto->SubClass == ITEM_SUBCLASS_ARMOR_LEATHER;
            case 4: return armor && proto->SubClass == ITEM_SUBCLASS_ARMOR_MAIL;
            case 5: return armor && proto->SubClass == ITEM_SUBCLASS_ARMOR_CLOTH;
            default: return false;
        }
    }

    // One more line of stats on freshly made gear, as a random property: that field is empty on crafted items and
    // travels with the item through mail, trade and auctions. On gear with an identity (rare or better) it is called a
    // Mastercraft and every crafter has a chance at it; the nodes add to that chance and to the line.
    void Masterwork(Player* player, State& state, uint16 skill, Item* item)
    {
        ItemTemplate const* proto = item->GetTemplate();
        Fx const* fx = state.yields && sAscendantMgr->Active(&state, skill) ?
            sAscendantMgr->Find(&state, skill, MASTERWORK) : nullptr;
        bool const mastercraft = item->GetIdentityId() != 0;
        if ((!fx && !mastercraft) || (proto->Class != ITEM_CLASS_WEAPON && proto->Class != ITEM_CLASS_ARMOR) ||
            proto->RandomProperty || proto->RandomSuffix || item->GetItemRandomPropertyId())
            return;
        float chance = mastercraft ? sAscendantMgr->MastercraftChance() : 0.0f;
        float pct = fx ? fx->param : MASTERCRAFT_LINE_PCT;
        if (fx)
        {
            chance += fx->amount;
            for (Effect const effect : { MASTERWORK_A, MASTERWORK_B })
                if (Fx const* more = sAscendantMgr->Find(&state, skill, effect);
                    more && OfKind(proto, uint32(more->param)))
                    chance += more->amount;
        }
        if (!roll_chance_f(chance))
            return;
        if (Fx const* more = fx ? sAscendantMgr->Find(&state, skill, MASTERWORK_PLUS) : nullptr;
            more && OfKind(proto, uint32(more->param)))
            pct += more->amount;

        std::vector<StatLine> lines;
        for (uint32 i = 0; i < std::min<uint32>(proto->StatsCount, MAX_ITEM_PROTO_STATS); ++i)
            lines.push_back({ proto->ItemStat[i].ItemStatType, proto->ItemStat[i].ItemStatValue });
        StatLine const line = MasterworkLine(lines, pct,
            [](uint32 stat) { return sAscendantMgr->Masterworks(stat) != nullptr; });
        if (!line.value)
            return;
        auto const& amounts = *sAscendantMgr->Masterworks(line.stat);
        auto step = amounts.upper_bound(uint32(line.value));    // the largest step that is not above it
        if (step != amounts.begin())
            --step;
        item->SetItemRandomProperties(int32(step->second));
        if (mastercraft)
            sItemIdentityMgr->SetLabel(*item, ItemLabel::Mastercraft);
        ChatHandler(player->GetSession()).PSendSysMessage("{}! Your {} turned out better than its pattern.",
            mastercraft ? "Mastercraft" : "Masterwork", proto->Name1);
    }

    void OnCraft(Player* player, State& state, SkillLineAbilityEntry const* ability)
    {
        Item* made = player->GetItemByGuid(std::exchange(state.made, ObjectGuid::Empty));
        uint16 const skill = uint16(ability->SkillLine);
        SpellInfo const* spell = sSpellMgr->GetSpellInfo(ability->Spell);
        uint32 const perfect = spell ? sAscendantMgr->PerfectCut(spell->Id) : 0;
        // Only what this recipe makes: something else may have been created since the last craft.
        auto const makes = [&](SpellEffectInfo const& effect) { return effect.ItemType == made->GetEntry(); };
        if (made && (!spell || (made->GetEntry() != perfect &&
            std::none_of(spell->Effects.begin(), spell->Effects.end(), makes))))
            made = nullptr;
        // Before the checks below: a Mastercraft does not take an Ascendant tree.
        if (made)
            Masterwork(player, state, skill, made);

        Skill const* track = sAscendantMgr->GetSkill(skill);
        if (!track || track->kind != KIND_CRAFTING || !sAscendantMgr->Active(&state, skill))
            return;
        if (uint32 const today = uint32(GameTime::GetGameTime().count() / DAY); state.craftDay != today)
        {
            state.craftDay = today;
            state.crafts.clear();
        }
        uint32 const nth = ++state.crafts[ability->Spell];
        uint32 const xp = CraftXp(ability->TrivialSkillLineRankHigh, nth);
        sAscendantMgr->Award(player, state, skill, xp);

        if (!spell || !state.yields)
            return;
        auto find = [&](Effect effect) { return sAscendantMgr->Find(&state, skill, effect); };
        auto more = [&](Effect effect, uint32 item, uint32 count)
        {
            return Roll(find(effect)) && sAscendantMgr->GiveItem(player, state, skill, item, count, false);
        };

        std::vector<uint32> reagents;
        for (uint8 i = 0; i < MAX_SPELL_REAGENTS; ++i)
            if (spell->Reagent[i] > 0 && spell->ReagentCount[i] > 0 &&
                IsCommon(sObjectMgr->GetItemTemplate(spell->Reagent[i])))
                reagents.push_back(uint32(spell->Reagent[i]));
        if (!reagents.empty())
            more(REAGENT_PCT, reagents[urand(0, reagents.size() - 1)], 1);
        if (xp && Roll(find(CRAFT_RARE)))
            sAscendantMgr->GiveBonus(player, state, skill, CRAFT_RARE);
        Rest(player, find(REST_PCT));

        if (!made)
            return;

        ItemTemplate const* proto = made->GetTemplate();
        bool const gem = proto->Class == ITEM_CLASS_GEM;
        // class * 100 + subclass; for gems and glyphs the subclass is only the color or the class
        uint32 const group = proto->Class * 100 + (gem || proto->Class == ITEM_CLASS_GLYPH ? 0 : proto->SubClass);
        if (proto->Quality <= (gem ? ITEM_QUALITY_UNCOMMON : ITEM_QUALITY_RARE))
            for (Effect const effect : { MADE_A, MADE_B, MADE_C, MADE_TWICE })
                if (Fx const* fx = find(effect); fx && uint32(fx->param) == group)
                    more(effect, proto->ItemId, effect == MADE_TWICE ? 2 : 1);
        if (gem && proto->Quality == ITEM_QUALITY_RARE)
            more(GEM_RARE, proto->ItemId, 1);
        if (skill == SKILL_ALCHEMY && std::string_view(spell->SpellName[0]).starts_with("Transmute"))
        {
            if (IsCommon(proto, ITEM_QUALITY_UNCOMMON))
                more(TRANSMUTE_PCT, proto->ItemId, 1);
            if (Roll(find(TRANSMUTE_RARE)))
                sAscendantMgr->GiveBonus(player, state, skill, TRANSMUTE_RARE);
        }
        // last: this may take away the gem it looks at
        if (perfect && made->GetEntry() != perfect && more(PERFECT_PCT, perfect, 1))
            player->DestroyItemCount(proto->ItemId, 1, true);
    }

    // A freshly cast bobber: its splash comes FISHING_BOBBER_READY_TIME before it expires, so expire sooner.
    void HurryBobber(Player* player, State& state)
    {
        Fx const* fx = state.yields ? sAscendantMgr->Find(&state, SKILL_FISHING, QUICK_BITE) : nullptr;
        if (!fx)
            return;
        ObjectGuid const guid = player->GetGuidValue(UNIT_FIELD_CHANNEL_OBJECT);
        if (guid == state.bobber)
            return;
        state.bobber = guid;
        GameObject* bobber = guid.IsGameObject() ? ObjectAccessor::GetGameObject(*player, guid) : nullptr;
        if (!bobber || bobber->GetGoType() != GAMEOBJECT_TYPE_FISHINGNODE)
            return;
        int32 const left = int32(bobber->GetRespawnTime() - GameTime::GetGameTime().count());
        int32 const sooner = std::max<int32>(FISHING_BOBBER_READY_TIME + 1, left - int32(fx->amount));
        if (sooner < left)
            bobber->SetRespawnTime(sooner);
    }

    void StretchLure(Player* player, State& state)
    {
        ObjectGuid const guid = std::exchange(state.lure, ObjectGuid::Empty);
        Fx const* fx = guid && state.yields ? sAscendantMgr->Find(&state, SKILL_FISHING, LURE_TIME) : nullptr;
        Item* pole = fx ? player->GetItemByGuid(guid) : nullptr;
        if (!pole || !pole->IsEquipped())
            return;
        if (uint32 const duration = pole->GetEnchantmentDuration(TEMP_ENCHANTMENT_SLOT))
            player->AddEnchantmentDuration(pole, TEMP_ENCHANTMENT_SLOT,
                uint32(duration * (1.0f + fx->amount / 100.0f)));
    }

    // --------------------------------------------------------------------------------------------------- scripts

    class AscendantActivity final : public PlayerScript
    {
    public:
        AscendantActivity() : PlayerScript("EsteriaAscendantActivity", {
            PLAYERHOOK_ON_DAMAGE_DEALT,
            PLAYERHOOK_ON_UPDATE,
            PLAYERHOOK_ON_UPDATE_GATHERING_SKILL,
            PLAYERHOOK_ON_UPDATE_CRAFTING_SKILL,
            PLAYERHOOK_ON_UPDATE_FISHING_SKILL,
            PLAYERHOOK_ON_BEFORE_SEND_LOOT,
            PLAYERHOOK_ON_LOOT_ITEM,
            PLAYERHOOK_ON_CREATE_ITEM,
            PLAYERHOOK_ON_BEFORE_DURABILITY_REPAIR,
            PLAYERHOOK_ON_SPELL_CAST
        }) { }

        void OnPlayerDamageDealt(Player* player, Unit* victim, uint32 damage, WeaponAttackType attackType,
            DamageEffectType damageType, SpellInfo const* spell) override
        {
            State* state = sAscendantMgr->Get(player);
            if (!state || !state->weapons || Ours(spell))
                return;
            Creature* creature = Wild(victim);
            if (!creature)
                return;
            uint16 const skill = HitSkill(player, spell, attackType);
            Ledger::Share& share = creature->CustomData.GetDefault<Ledger>(LEDGER_KEY)->players[player->GetGUID()];
            share.total += damage;
            if (!sAscendantMgr->Active(state, skill))
                return;
            share.weapons[skill] += !spell || WeaponSpell(spell) ? damage : damage / 2;
            if (!state->pve || damageType == DOT || attackType == OFF_ATTACK)
                return;
            if (damage < victim->GetHealth())
                OnHit(player, *state, creature, damage, skill, HitSchool(player, spell));
            else
                OnKill(player, *state, creature, skill);
        }

        void OnPlayerUpdate(Player* player, uint32 diff) override
        {
            State* state = sAscendantMgr->Get(player);
            if (!state)
                return;
            if (!state->pending.empty())
                RunPending(player, *state);
            HurryBobber(player, *state);
            if (state->lure)
                StretchLure(player, *state);
            if (state->timer > diff)
            {
                state->timer -= diff;
                return;
            }
            state->timer = IN_MILLISECONDS;
            sAscendantMgr->Tick(player, *state);
            SyncStats(player, *state);
        }

        // Fires at the cap too, and once per node. gray is 100 above what the node needs.
        void OnPlayerUpdateGatheringSkill(Player* player, uint32 skill, uint32 /*current*/, uint32 gray,
            uint32 /*green*/, uint32 /*yellow*/, uint32& /*gain*/) override
        {
            if (State* state = sAscendantMgr->Get(player))
                OnGather(player, *state, uint16(skill), gray > 100 ? gray - 100 : 0);
        }

        void OnPlayerUpdateCraftingSkill(Player* player, SkillLineAbilityEntry const* ability, uint32 /*current*/,
            uint32& /*gain*/) override
        {
            if (State* state = sAscendantMgr->Get(player); state && ability)
                OnCraft(player, *state, ability);
        }

        bool OnPlayerUpdateFishingSkill(Player* player, int32 /*skill*/, int32 zoneSkill, int32 chance,
            int32 roll) override
        {
            if (State* state = sAscendantMgr->Get(player); state && chance >= roll)
                OnCatch(player, *state, uint32(std::max(0, zoneSkill)));
            return true;
        }

        void OnPlayerBeforeSendLoot(Player* player, ObjectGuid source, Loot* loot) override
        {
            if (loot->loot_type != LOOT_PROSPECTING && loot->loot_type != LOOT_MILLING &&
                loot->loot_type != LOOT_DISENCHANTING)
                return;
            State* state = sAscendantMgr->Get(player);
            if (Item const* item = state ? player->GetItemByGuid(source) : nullptr)
                OnBreak(player, *state, item);
        }

        // Runs right before the crafting hook, which knows the recipe but not the item.
        void OnPlayerCreateItem(Player* player, Item* item, uint32 /*count*/) override
        {
            if (State* state = sAscendantMgr->Get(player); state && item)
                state->made = item->GetGUID();
        }

        void OnPlayerBeforeDurabilityRepair(Player* player, ObjectGuid /*npc*/, ObjectGuid /*item*/, float& discount,
            uint8 /*guildBank*/) override
        {
            State* state = sAscendantMgr->Get(player);
            if (!state || !state->yields)
                return;
            float best = 0.0f;          // the best of the trees, not their sum
            for (auto const& [id, progress] : state->skills)
                if (progress.active)
                    best = std::max(best, progress.fx[REPAIR_PCT].amount);
            discount *= 1.0f - std::min(best, 50.0f) / 100.0f;
        }

        void OnPlayerLootItem(Player* player, Item* item, uint32 count, ObjectGuid source) override
        {
            if (State* state = sAscendantMgr->Get(player); state && state->yields && item)
                OnLoot(player, *state, item, count, source);
        }

        void OnPlayerSpellCast(Player* player, Spell* spell, bool /*skipCheck*/) override
        {
            State* state = sAscendantMgr->Get(player);
            if (!state)
                return;
            Item const* target = spell->m_targets.GetItemTarget();
            if (spell->GetSpellInfo()->HasEffect(SPELL_EFFECT_OPEN_LOCK))
                state->picked = target ? target->GetGUID() : ObjectGuid::Empty;
            // A lure on a fishing pole: its enchantment exists once the cast is through, the next update stretches it.
            if (!sAscendantMgr->Find(state, SKILL_FISHING, LURE_TIME))
                return;
            if (target && target->GetTemplate()->Class == ITEM_CLASS_WEAPON &&
                target->GetTemplate()->SubClass == ITEM_SUBCLASS_WEAPON_FISHING_POLE &&
                spell->GetSpellInfo()->HasEffect(SPELL_EFFECT_ENCHANT_ITEM_TEMPORARY))
                state->lure = target->GetGUID();
        }
    };

    class AscendantUnits final : public UnitScript
    {
    public:
        AscendantUnits() : UnitScript("EsteriaAscendantUnits", true, {
            UNITHOOK_MODIFY_MELEE_DAMAGE,
            UNITHOOK_MODIFY_SPELL_DAMAGE_TAKEN,
            UNITHOOK_ON_BEFORE_ROLL_MELEE_OUTCOME_AGAINST,
            UNITHOOK_ON_AURA_APPLY,
            UNITHOOK_MODIFY_HEAL_RECEIVED,
            UNITHOOK_ON_UNIT_ENTER_EVADE_MODE,
            UNITHOOK_ON_UNIT_DEATH
        }) { }

        void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override
        {
            if (float const factor = DamageFactor(target, attacker, nullptr); factor != 1.0f)
                damage = uint32(damage * factor + 0.5f);
        }

        void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* spell) override
        {
            if (damage <= 0)
                return;
            if (float const factor = DamageFactor(target, attacker, spell); factor != 1.0f)
                damage = int32(damage * factor + 0.5f);
        }

        // chances are in hundredths of a percent
        void OnBeforeRollMeleeOutcomeAgainst(Unit const* attacker, Unit const* victim, WeaponAttackType attackType,
            int32& /*attackerMaxSkill*/, int32& /*victimMaxSkill*/, int32& /*attackerSkill*/, int32& /*victimSkill*/,
            int32& /*crit*/, int32& miss, int32& dodge, int32& parry, int32& /*block*/) override
        {
            auto amount = [](Player const* player, Unit const* other, Effect effect)
            {
                State* state = sAscendantMgr->Get(player);
                if (!state || !state->weapons || !state->pve || other->IsControlledByPlayer())
                    return 0;
                Fx const* fx = sAscendantMgr->Find(state, TreeSkill(player, false), effect);
                return fx ? int32(fx->amount * 100.0f) : 0;
            };
            if (Player const* player = attacker->ToPlayer(); player && attackType != RANGED_ATTACK)
                miss = std::max(0, miss - amount(player, victim, HIT_PCT));
            else if (Player const* defender = victim->ToPlayer())
            {
                if (dodge > 0)
                    dodge += amount(defender, attacker, DODGE_PCT);
                if (parry > 0)
                    parry += amount(defender, attacker, PARRY_PCT);
            }
        }

        void OnAuraApply(Unit* unit, Aura* aura) override
        {
            if (!sAscendantMgr->Enabled() || !aura->GetCasterGUID().IsPlayer())
                return;
            Unit* caster = aura->GetCaster();
            Player* player = caster ? caster->ToPlayer() : nullptr;
            State* state = sAscendantMgr->Get(player);
            if (!state || !state->yields || player->GetSession()->PlayerLoading())
                return;
            uint32 const id = aura->GetId();
            SpellInfo const* spell = aura->GetSpellInfo();
            if (spell->Mechanic == MECHANIC_BANDAGE && state->pve)
                for (Effect const effect : { BANDAGE_CLEANSE, SPEED_AFTER })
                    if (Fx const* fx = sAscendantMgr->Find(state, SKILL_FIRST_AID, effect))
                        state->pending.push_back({ effect, unit->GetGUID(), fx->amount, SKILL_FIRST_AID });
            if (unit != player)
                return;
            if (id == SPELL_RECENTLY_BANDAGED)
            {
                Fx const* fx = state->pve ? sAscendantMgr->Find(state, SKILL_FIRST_AID, BANDAGE_COOLDOWN) : nullptr;
                if (fx && spell->GetMaxDuration() > 0)
                {
                    aura->SetMaxDuration(std::max<int32>(IN_MILLISECONDS,
                        spell->GetMaxDuration() - int32(fx->amount * IN_MILLISECONDS)));
                    aura->SetDuration(aura->GetMaxDuration());
                }
                return;
            }

            uint16 const skill =
                sSpellMgr->IsSpellMemberOfSpellGroup(id, SPELL_GROUP_ELIXIR_BATTLE) ||
                sSpellMgr->IsSpellMemberOfSpellGroup(id, SPELL_GROUP_ELIXIR_GUARDIAN) ? SKILL_ALCHEMY :
                spell->GetSpellSpecific() == SPELL_SPECIFIC_SCROLL ? SKILL_INSCRIPTION :
                std::string_view(spell->SpellName[0]) == "Well Fed" ? SKILL_COOKING : 0;
            Fx const* fx = skill ? sAscendantMgr->Find(state, skill, AURA_TIME) : nullptr;
            if (!fx)
                return;
            // From the spell's own duration (doubled by Mixology), so using the same thing again adds nothing.
            int32 base = spell->GetMaxDuration();
            if (base <= 0)
                return;
            if (aura->GetMaxDuration() >= base * 2)
                base *= 2;
            int32 const longer = int32(base * (1.0f + fx->amount / 100.0f));
            if (aura->GetMaxDuration() < longer)
            {
                aura->SetMaxDuration(longer);
                aura->SetDuration(longer);
            }
        }

        void ModifyHealReceived(Unit* target, Unit* healer, uint32& heal, SpellInfo const* spell) override
        {
            if (!spell || spell->Mechanic != MECHANIC_BANDAGE || !healer)
                return;
            State* state = sAscendantMgr->Get(healer->ToPlayer());
            if (!state || !state->yields || !state->pve)
                return;
            float pct = 0.0f;
            for (Effect const effect : { BANDAGE_PCT, target == healer ? BANDAGE_SELF : BANDAGE_OTHERS })
                if (Fx const* fx = sAscendantMgr->Find(state, SKILL_FIRST_AID, effect))
                    pct += fx->amount;
            heal = uint32(heal * (1.0f + pct / 100.0f));
        }

        void OnUnitEnterEvadeMode(Unit* unit, uint8 /*reason*/) override
        {
            if (Ledger* ledger = unit->CustomData.Get<Ledger>(LEDGER_KEY))
                ledger->players.clear();
        }

        void OnUnitDeath(Unit* unit, Unit* /*killer*/) override
        {
            if (Creature* creature = unit->ToCreature(); creature && sAscendantMgr->Enabled())
                PayKill(creature);
        }
    };

    // SPELL_STANCE, a hidden passive: spell_proc lets only dodges, parries and blocks of melee attacks through.
    class aura_ascendant_stance : public AuraScript
    {
        PrepareAuraScript(aura_ascendant_stance);

        void HandleProc(AuraEffect const* /*effect*/, ProcEventInfo& eventInfo)
        {
            PreventDefaultAction();
            Player* player = GetTarget()->ToPlayer();
            State* state = sAscendantMgr->Get(player);
            Creature* attacker = Wild(eventInfo.GetActor());
            if (!state || !state->weapons || !attacker)
                return;

            uint32 const now = NowMs();
            uint32 const hit = eventInfo.GetHitMask();
            uint16 const melee = TreeSkill(player, false);
            uint16 const shield = hit & PROC_HIT_BLOCK ? ShieldSkill(player) : 0;
            auto queue = [&](uint16 skill, Effect effect, float amount)
            {
                state->pending.push_back({ effect, attacker->GetGUID(), amount, skill });
            };
            auto counter = [&](uint16 skill, uint32& until)
            {
                Fx const* fx = sAscendantMgr->Find(state, skill, RIPOSTE);
                if (!fx || Before(now, until))
                    return;
                until = now + uint32(fx->param * IN_MILLISECONDS);
                queue(skill, RIPOSTE, fx->amount);
            };

            if (sAscendantMgr->Active(state, shield))
                ++attacker->CustomData.GetDefault<Ledger>(LEDGER_KEY)->players[player->GetGUID()].blocks;
            if (!state->pve)
                return;
            if (shield)
            {
                counter(shield, state->retaliateReady);
                if (Fx const* fx = sAscendantMgr->Find(state, shield, GUARD_AFTER))
                    queue(shield, GUARD_AFTER, fx->amount);
            }
            if (hit & PROC_HIT_PARRY)
                counter(melee, state->riposteReady);
            if (hit & PROC_HIT_DODGE)
            {
                if (Fx const* fx = sAscendantMgr->Find(state, melee, SPEED_AFTER))
                    queue(melee, SPEED_AFTER, fx->amount);
                Fx const* tempo = sAscendantMgr->Find(state, melee, TEMPO);
                if (tempo && sAscendantMgr->Find(state, melee, DODGE_TEMPO) && !Before(now, state->tempoReady))
                {
                    state->tempoReady = now + TEMPO_COOLDOWN_MS;
                    queue(melee, TEMPO, tempo->amount);
                }
            }
        }

        void Register() override
        {
            OnEffectProc += AuraEffectProcFn(aura_ascendant_stance::HandleProc, EFFECT_0, SPELL_AURA_DUMMY);
        }
    };
}

void AddSC_esteria_ascendant_effects()
{
    new AscendantActivity();
    new AscendantUnits();
    RegisterSpellScript(aura_ascendant_stance);
}
