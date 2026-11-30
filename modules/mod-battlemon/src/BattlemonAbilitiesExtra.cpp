// Abilities added in the parity rounds: in-battle form changes (Zen Mode, Schooling, Shields Down, Stance Change,
// Power Construct, Ice Face, Zero to Hero, Tera Shift, Hunger Switch, Forecast, Multitype), field-wide abilities
// (Neutralizing Gas, Unnerve, the Ruin quartet, Fairy / Dark Aura), Protosynthesis / Quark Drive, end-of-round
// abilities (Moody, Bad Dreams, Harvest, Cud Chew), reactions to a move (Dancer, Opportunist, Pickpocket, Magician,
// Emergency Exit, Gulp Missile, Toxic Chain...) and the held items that react to being hit (Air Balloon, Red Card,
// Eject Button, Weakness Policy, Shell Bell, King's Rock).

#include "BattlemonBattle.h"
#include "BattlemonHeldItems.h"
#include "BattlemonMgr.h"
#include "BattlemonStats.h"

#include "Random.h"

#include <algorithm>

namespace
{
bool Alive(BattlemonBattler const& b)
{
    return !b.fainted && b.hp > 0;
}

std::string Species(BattlemonBattler const& b)
{
    return b.species ? b.species->internalName : "";
}

void Take(BattlemonBattler& b)
{
    BmNoteConsumed(b, b.heldItem);
    b.heldItem.clear();
}

std::string ItemName(BmCtx& ctx, std::string const& item)
{
    BattlemonItemDef const* def = ctx.mgr ? ctx.mgr->GetItem(item) : nullptr;
    return def ? def->name : item;
}

// A form with its own base stats (HP, Atk, Def, SpA, SpD, Spe). The stats it had are kept and come back when it
// leaves the field (BmClearExtraVolatiles); HP only changes for Power Construct.
void ChangeForm(BmCtx& ctx, BattlemonBattler& b, uint32 const (&base)[6], char const* t1, char const* t2,
                std::string const& text)
{
    using namespace BattlemonStats;
    if (!b.statsSaved)
    {
        uint32 const s[5] = { b.atk, b.def, b.spa, b.spd, b.spe };
        std::copy(s, s + 5, b.statsOrigin);
        b.statsSaved = true;
    }
    uint32* const out[5] = { &b.atk, &b.def, &b.spa, &b.spd, &b.spe };
    for (uint8 i = 0; i < 5; ++i)
        *out[i] = Calc(base[i + 1], b.level, b.ind, static_cast<uint8>(i + 1));
    if (t1)
    {
        b.typeOverridden = true;
        b.typeOverride1 = t1;
        b.typeOverride2 = t2 ? t2 : "";
    }
    b.formChanged = true;
    BmMsg(ctx, text);
}

void RevertForm(BmCtx& ctx, BattlemonBattler& b, std::string const& text)
{
    if (!b.formChanged)
        return;
    if (b.statsSaved)
    {
        b.atk = b.statsOrigin[0];
        b.def = b.statsOrigin[1];
        b.spa = b.statsOrigin[2];
        b.spd = b.statsOrigin[3];
        b.spe = b.statsOrigin[4];
        b.statsSaved = false;
    }
    b.typeOverridden = false;
    b.typeOverride1.clear();
    b.typeOverride2.clear();
    b.formChanged = false;
    BmMsg(ctx, text);
}

// HP-threshold forms: Zen Mode and Shields Down at half HP, Schooling above a quarter, Power Construct at half.
void FormCheck(BmCtx& ctx, BattlemonBattler& b)
{
    if (!Alive(b))
        return;
    bool const low = b.hp * 2 <= b.maxHp;
    if (BmHasAbility(b, "ZENMODE"))
    {
        bool const galar = BmType1(b) == "ICE" || (b.species && b.species->type1 == "ICE");
        static uint32 const ZEN[6] = { 105, 30, 105, 140, 105, 55 };
        static uint32 const GALAR_ZEN[6] = { 105, 160, 55, 30, 55, 135 };
        if (low && !b.formChanged)
            ChangeForm(ctx, b, galar ? GALAR_ZEN : ZEN, galar ? "ICE" : "FIRE", galar ? "FIRE" : "PSYCHIC",
                       b.name + " triggered Zen Mode!");
        else if (!low && b.formChanged)
            RevertForm(ctx, b, b.name + "'s Zen Mode ended!");
    }
    if (BmHasAbility(b, "SCHOOLING"))
    {
        static uint32 const SCHOOL[6] = { 45, 140, 130, 140, 135, 30 };
        bool const school = b.level >= 20 && b.hp * 4 > b.maxHp;
        if (school && !b.formChanged)
            ChangeForm(ctx, b, SCHOOL, nullptr, nullptr, b.name + " formed a school!");
        else if (!school && b.formChanged)
            RevertForm(ctx, b, b.name + " stopped schooling!");
    }
    if (BmHasAbility(b, "SHIELDSDOWN"))
    {
        static uint32 const CORE[6] = { 60, 100, 60, 100, 60, 120 };
        if (low && !b.formChanged)
            ChangeForm(ctx, b, CORE, nullptr, nullptr, b.name + "'s shields went down!");
        else if (!low && b.formChanged)
            RevertForm(ctx, b, b.name + "'s shields went up!");
    }
    if (BmHasAbility(b, "POWERCONSTRUCT") && low && !b.formChanged)
    {
        static uint32 const COMPLETE[6] = { 216, 100, 121, 91, 95, 85 };
        int32 const newMax = static_cast<int32>(BattlemonStats::Calc(COMPLETE[0], b.level, b.ind, 0));
        if (newMax > b.maxHp)
        {
            b.hp += newMax - b.maxHp;
            b.maxHp = newMax;
        }
        ChangeForm(ctx, b, COMPLETE, nullptr, nullptr, b.name + " transformed into its Complete Forme!");
    }
}

// Protosynthesis in sun and Quark Drive on Electric Terrain boost the holder's highest stat.
void ParadoxCheck(BmCtx& ctx, BattlemonBattler& b)
{
    if (!ctx.enc || !Alive(b))
        return;
    bool const proto = BmHasAbility(b, "PROTOSYNTHESIS");
    bool const quark = BmHasAbility(b, "QUARKDRIVE");
    if (!proto && !quark)
    {
        b.paradoxStat = -1;
        return;
    }
    bool const on = proto ? ctx.enc->weather == BmWeather::Sun : ctx.enc->terrain == BmTerrain::Electric;
    if (!on && b.paradoxStat < 0 && BmHeld(b) == "BOOSTERENERGY")
    {
        Take(b);
        b.paradoxItem = true;
        BmMsg(ctx, b.name + " used its Booster Energy to activate its " + (proto ? "Protosynthesis!" : "Quark Drive!"));
    }
    if ((on || b.paradoxItem) && b.paradoxStat < 0)
    {
        uint32 const s[5] = { b.atk, b.def, b.spa, b.spd, b.spe };
        b.paradoxStat = static_cast<int8>(std::max_element(s, s + 5) - s);
        char const* names[] = { "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
        BmMsg(ctx, b.name + "'s " + (proto ? "Protosynthesis" : "Quark Drive") + " heightened its "
                       + names[b.paradoxStat] + "!");
    }
    else if (!on && b.paradoxStat >= 0 && !b.paradoxItem)
    {
        b.paradoxStat = -1;
        BmMsg(ctx, "The effects of " + b.name + "'s " + (proto ? "Protosynthesis" : "Quark Drive") + " wore off!");
    }
}

void WeatherTypes(BmCtx& ctx, BattlemonBattler& b)
{
    if (!ctx.enc)
        return;
    bool const forecast = BmHasAbility(b, "FORECAST") && Species(b) == "CASTFORM";
    bool const mimicry = BmHasAbility(b, "MIMICRY");
    if (!forecast && !mimicry)
        return;
    char const* t = nullptr;
    if (forecast)
    {
        t = "NORMAL";
        switch (ctx.enc->weather)
        {
            case BmWeather::Sun: t = "FIRE"; break;
            case BmWeather::Rain: t = "WATER"; break;
            case BmWeather::Hail: t = "ICE"; break;
            default: break;
        }
    }
    else
    {
        // Mimicry follows the terrain, and goes back to its own types without one.
        switch (ctx.enc->terrain)
        {
            case BmTerrain::Electric: t = "ELECTRIC"; break;
            case BmTerrain::Grassy: t = "GRASS"; break;
            case BmTerrain::Misty: t = "FAIRY"; break;
            case BmTerrain::Psychic: t = "PSYCHIC"; break;
            default: break;
        }
        if (!t)
        {
            if (b.formChanged)
            {
                b.typeOverridden = false;
                b.formChanged = false;
                BmMsg(ctx, b.name + " returned to its original type!");
            }
            return;
        }
    }
    if (BmType1(b) == t && BmType2(b).empty())
        return;
    b.typeOverridden = true;
    b.typeOverride1 = t;
    b.typeOverride2.clear();
    b.formChanged = true;
    BmMsg(ctx, b.name + " transformed!");
}

bool IsWindMove(std::string const& move)
{
    static char const* const WIND[] = { "GUST", "WHIRLWIND", "TWISTER", "AIRCUTTER", "HURRICANE", "TAILWIND",
                                        "PETALBLIZZARD", "SANDSTORM", "BLIZZARD", "ICYWIND", "HEATWAVE", "FAIRYWIND",
                                        "BLEAKWINDSTORM", "WILDBOLTSTORM", "SANDSEARSTORM", "SPRINGTIDESTORM" };
    for (char const* w : WIND)
        if (move == w)
            return true;
    return false;
}

thread_local bool g_dancing = false;
} // namespace

void BmAbilityBeforeMove(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move)
{
    if (!BmHasAbility(user, "STANCECHANGE"))
        return;
    static uint32 const BLADE[6] = { 60, 140, 50, 140, 50, 60 };
    bool const damaging = move.category != "Status" && move.power > 0;
    if (damaging && !user.formChanged)
        ChangeForm(ctx, user, BLADE, nullptr, nullptr, user.name + " changed to Blade Forme!");
    else if (move.internalName == "KINGSSHIELD" && user.formChanged)
        RevertForm(ctx, user, user.name + " changed to Shield Forme!");
}

bool BmIceFaceBlocks(BmCtx& ctx, BattlemonBattler& target, BattlemonMoveDef const& move)
{
    if (!BmHasAbility(target, "ICEFACE") || target.iceFaceBroken || move.category != "Physical")
        return false;
    target.iceFaceBroken = true;
    static uint32 const NOICE[6] = { 75, 80, 70, 65, 50, 130 };
    BmMsg(ctx, target.name + "'s Ice Face took the hit!");
    ChangeForm(ctx, target, NOICE, nullptr, nullptr, target.name + " transformed into its Noice Face!");
    return true;
}

void BmEndIllusion(BmCtx* ctx, BattlemonBattler& b)
{
    if (!b.illusion)
        return;
    b.illusion = false;
    b.name = b.realName;
    b.sprite = b.realSprite;
    b.backSprite = b.realBackSprite;
    b.formId = b.realFormId;
    b.form = b.realForm;
    if (ctx)
        BmMsg(*ctx, b.name + "'s illusion wore off!");
}

void BmOnSwitchOutExtra(BattlemonBattler& leaving)
{
    if (BmHasAbility(leaving, "ZEROTOHERO"))
        leaving.heroForm = true;
    BmEndIllusion(nullptr, leaving);
    leaving.commanding = false;
}

void BmAbilitySwitchInExtra(BmCtx& ctx, BattlemonBattler& incoming, BattlemonBattler& foe)
{
    bool const foeUp = Alive(foe) && &foe != &incoming;
    // Neutralizing Gas and Unnerve work through flags on the battlers they affect (refreshed every round).
    if (foeUp && BmHasAbility(foe, "NEUTRALIZINGGAS"))
        incoming.gassed = true;
    if (foeUp && (BmHasAbility(foe, "UNNERVE") || BmHasAbility(foe, "ASONECHILLINGNEIGH")
                  || BmHasAbility(foe, "ASONEGRIMNEIGH")))
        incoming.nervous = true;
    if (BmHasAbility(incoming, "NEUTRALIZINGGAS") && foeUp)
    {
        foe.gassed = true;
        BmMsg(ctx, "Neutralizing gas filled the area!");
    }
    if (BmHasAbility(incoming, "UNNERVE") && foeUp)
    {
        foe.nervous = true;
        BmMsg(ctx, foe.name + " is too nervous to eat Berries!");
    }
    // The primal weathers stand in as permanent rain and sun.
    if (BmHasAbility(incoming, "PRIMORDIALSEA"))
        BmSetWeather(ctx, BmWeather::Rain, 255, &incoming);
    if (BmHasAbility(incoming, "DESOLATELAND"))
        BmSetWeather(ctx, BmWeather::Sun, 255, &incoming);
    if (BmHasAbility(incoming, "DELTASTREAM") && ctx.enc)
    {
        BmSetWeather(ctx, BmWeather::None, 0, nullptr);
        ctx.enc->strongWinds = true;
        BmMsg(ctx, "Mysterious strong winds are protecting Flying-type Pokemon!");
    }
    if (BmHasAbility(incoming, "IMPOSTER") && foeUp)
        BmTransform(ctx, incoming, foe);
    // Illusion: it comes in looking like the last Pokemon of its team still able to fight.
    if (BmHasAbility(incoming, "ILLUSION") && !incoming.illusion)
        if (std::vector<BattlemonBattler>* team = BmTeam(ctx, incoming.side))
            for (auto it = team->rbegin(); it != team->rend(); ++it)
            {
                if (&*it == &incoming || !Alive(*it) || !it->speciesId)
                    continue;
                if (it->speciesId == incoming.speciesId)
                    break;
                incoming.illusion = true;
                incoming.realName = incoming.name;
                incoming.realSprite = incoming.sprite;
                incoming.realBackSprite = incoming.backSprite;
                incoming.realFormId = incoming.formId;
                incoming.realForm = incoming.form;
                incoming.name = it->name;
                incoming.sprite = it->sprite;
                incoming.backSprite = it->backSprite;
                incoming.formId = it->formId;
                incoming.form = it->form;
                break;
            }
    if (BmHasAbility(incoming, "SUPERSWEETSYRUP") && foeUp)
    {
        BmMsg(ctx, "A supersweet aroma is wafting from " + incoming.name + "!");
        BmChangeStage(ctx, foe, &incoming, BmStat::Eva, -1, false);
    }
    if (ctx.enc)
        if (BattlemonBattler* mate = BmAlly(*ctx.enc, incoming); mate && Alive(*mate))
        {
            BattlemonBattler* tatsugiri = BmHasAbility(incoming, "COMMANDER") ? &incoming
                : BmHasAbility(*mate, "COMMANDER") ? mate : nullptr;
            BattlemonBattler* dondozo = tatsugiri == &incoming ? mate : &incoming;
            if (tatsugiri && !tatsugiri->commanding && dondozo->species
                && dondozo->species->internalName == "DONDOZO")
            {
                tatsugiri->commanding = true;
                BmMsg(ctx, tatsugiri->name + " was swallowed by " + dondozo->name + " and became " + dondozo->name
                               + "'s commander!");
                for (BmStat stat : { BmStat::Atk, BmStat::Def, BmStat::Spa, BmStat::Spd, BmStat::Spe })
                    BmChangeStage(ctx, *dondozo, dondozo, stat, 2, true);
            }
            if (BmHasAbility(incoming, "HOSPITALITY") && mate->hp < mate->maxHp)
            {
                mate->hp = std::min(mate->maxHp, mate->hp + std::max(1, mate->maxHp / 4));
                BmMsg(ctx, mate->name + " drank down all the matcha that " + incoming.name + " made!");
            }
            if (BmHasAbility(incoming, "CURIOUSMEDICINE"))
            {
                std::fill(std::begin(mate->stages), std::end(mate->stages), int8(0));
                BmMsg(ctx, mate->name + "'s stat changes were removed!");
            }
            if (BmHasAbility(incoming, "COSTAR"))
            {
                std::copy(mate->stages, mate->stages + 7, incoming.stages);
                BmMsg(ctx, incoming.name + " copied " + mate->name + "'s stat changes!");
            }
        }
    if (BmHasAbility(incoming, "SUPREMEOVERLORD"))
    {
        incoming.fallenAllies = 0;
        if (std::vector<BattlemonBattler>* team = BmTeam(ctx, incoming.side))
            for (BattlemonBattler const& m : *team)
                if (&m != &incoming && (m.fainted || m.hp <= 0))
                    incoming.fallenAllies = static_cast<uint8>(std::min(5, incoming.fallenAllies + 1));
        if (incoming.fallenAllies)
            BmMsg(ctx, incoming.name + " gained strength from the fallen!");
    }
    if (BmHasAbility(incoming, "ZEROTOHERO") && incoming.heroForm)
    {
        static uint32 const HERO[6] = { 100, 160, 97, 106, 87, 100 };
        ChangeForm(ctx, incoming, HERO, nullptr, nullptr, incoming.name + " underwent a heroic transformation!");
    }
    if (BmHasAbility(incoming, "TERASHIFT") && !incoming.formChanged)
    {
        static uint32 const TERASTAL[6] = { 95, 95, 110, 105, 110, 85 };
        ChangeForm(ctx, incoming, TERASTAL, nullptr, nullptr, incoming.name + " transformed into its Terastal Form!");
    }
    if (BmHasAbility(incoming, "MULTITYPE") || BmHasAbility(incoming, "RKSSYSTEM"))
    {
        std::string const t = BattlemonHeldItems::ItemType(incoming.heldItem);
        if (!t.empty())
        {
            incoming.typeOverridden = true;
            incoming.typeOverride1 = t;
            incoming.typeOverride2.clear();
        }
    }
    if (BmHasAbility(incoming, "ICEFACE") && incoming.iceFaceBroken && ctx.enc && ctx.enc->weather == BmWeather::Hail)
        incoming.iceFaceBroken = false;
    if (BmHasAbility(incoming, "ICEFACE") && incoming.iceFaceBroken)
    {
        static uint32 const NOICE[6] = { 75, 80, 70, 65, 50, 130 };
        ChangeForm(ctx, incoming, NOICE, nullptr, nullptr, incoming.name + " is in its Noice Face.");
    }
    WeatherTypes(ctx, incoming);
    FormCheck(ctx, incoming);
    ParadoxCheck(ctx, incoming);
    if (BmHeld(incoming) == "AIRBALLOON")
        BmMsg(ctx, incoming.name + " floats in the air with its Air Balloon!");
    static char const* const AURA[][2] = { { "FAIRYAURA", " is radiating a fairy aura!" },
                                           { "DARKAURA", " is radiating a dark aura!" },
                                           { "AURABREAK", " reversed all other Pokemon's auras!" },
                                           { "COMATOSE", " is drowsing!" },
                                           { "TABLETSOFRUIN", "'s Tablets of Ruin weakened the Attack of all surrounding Pokemon!" },
                                           { "VESSELOFRUIN", "'s Vessel of Ruin weakened the Sp. Atk of all surrounding Pokemon!" },
                                           { "SWORDOFRUIN", "'s Sword of Ruin weakened the Defense of all surrounding Pokemon!" },
                                           { "BEADSOFRUIN", "'s Beads of Ruin weakened the Sp. Def of all surrounding Pokemon!" } };
    for (auto const& a : AURA)
        if (BmHasAbility(incoming, a[0]))
            BmMsg(ctx, incoming.name + a[1]);
}

float BmExtraDamageMul(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target,
                       BattlemonMoveDef const& move)
{
    float m = 1.f;
    bool const physical = move.category == "Physical";
    bool const special = move.category == "Special";
    if (BmHasAbility(user, "ANALYTIC") && target.actedThisTurn && &user != &target)
        m *= 1.3f;
    if (BmHasAbility(user, "RIVALRY") && (user.gender == 'M' || user.gender == 'F')
        && (target.gender == 'M' || target.gender == 'F'))
        m *= user.gender == target.gender ? 1.25f : 0.75f;
    if (BmHasAbility(user, "STAKEOUT") && target.firstTurn && !user.firstTurn)
        m *= 2.f;
    if (BmHasAbility(user, "SUPREMEOVERLORD"))
        m *= 1.f + 0.1f * user.fallenAllies;
    if (BmHasAbility(user, "ROCKYPAYLOAD") && move.type == "ROCK")
        m *= 1.5f;
    // Fairy Aura / Dark Aura on either battler; Aura Break turns them into a penalty.
    bool const breaker = BmHasAbility(user, "AURABREAK") || BmHasAbility(target, "AURABREAK");
    if ((move.type == "FAIRY" && (BmHasAbility(user, "FAIRYAURA") || BmHasAbility(target, "FAIRYAURA")))
        || (move.type == "DARK" && (BmHasAbility(user, "DARKAURA") || BmHasAbility(target, "DARKAURA"))))
        m *= breaker ? 0.75f : 4.f / 3.f;
    // The Ruin abilities weaken everyone else: the holder's foes defend worse, or attack worse into it.
    if ((physical && BmHasAbility(user, "SWORDOFRUIN")) || (special && BmHasAbility(user, "BEADSOFRUIN")))
        m *= 4.f / 3.f;
    if ((physical && BmHasAbility(target, "TABLETSOFRUIN")) || (special && BmHasAbility(target, "VESSELOFRUIN")))
        m *= 0.75f;
    if ((physical && user.paradoxStat == 0) || (special && user.paradoxStat == 2))
        m *= 1.3f;
    if ((physical && target.paradoxStat == 1) || (special && target.paradoxStat == 3))
        m /= 1.3f;
    bool const sun = ctx.enc && ctx.enc->weather == BmWeather::Sun && !BmWeatherSuppressed(*ctx.enc, user, target);
    if (sun && physical && BmHasAbility(user, "FLOWERGIFT"))
        m *= 1.5f;
    if (sun && special && BmHasAbility(target, "FLOWERGIFT"))
        m /= 1.5f;
    if (physical && BmHasAbility(target, "GRASSPELT") && ctx.enc && ctx.enc->terrain == BmTerrain::Grassy)
        m /= 1.5f;
    if (target.glaiveRush)
        m *= 2.f;
    if (BmHeld(user) == "PUNCHINGGLOVE" && (BmMoveHasFlag(move, "Punch") || BmMoveHasFlag(move, "Punching")))
        m *= 1.1f;
    if (BmHeld(user) == "METRONOME" && user.lastMove == move.internalName)
        m *= std::min(2.f, 1.f + 0.2f * (user.streak + 1));
    return m;
}

void BmAfterMoveUsed(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                     int32 damage, float eff, int8 const* userStagesBefore)
{
    bool const foe = &user != &target;
    // Opportunist copies the stat boosts its foe just gave itself.
    if (foe && userStagesBefore && Alive(target) && BmHasAbility(target, "OPPORTUNIST"))
        for (int i = 0; i < 7; ++i)
            if (user.stages[i] > userStagesBefore[i])
                BmChangeStage(ctx, target, &target, static_cast<BmStat>(i),
                              static_cast<int8>(user.stages[i] - userStagesBefore[i]), true);
    // Mirror Herb copies them once, then is used up.
    if (foe && userStagesBefore && Alive(target) && BmHeld(target) == "MIRRORHERB")
    {
        bool copied = false;
        for (int i = 0; i < 7; ++i)
            if (user.stages[i] > userStagesBefore[i])
            {
                if (!copied)
                    BmMsg(ctx, target.name + " used its Mirror Herb to mirror its opponent's stat changes!");
                copied = true;
                BmChangeStage(ctx, target, &target, static_cast<BmStat>(i),
                              static_cast<int8>(user.stages[i] - userStagesBefore[i]), true);
            }
        if (copied)
            Take(target);
    }
    // Relic Song switches Meloetta between Aria and Pirouette Forme.
    if (move.internalName == "RELICSONG" && Species(user) == "MELOETTA" && Alive(user) && !user.transformed)
    {
        static uint32 const PIROUETTE[6] = { 100, 128, 90, 77, 77, 128 };
        static uint32 const ARIA[6] = { 100, 77, 77, 128, 128, 90 };
        if (user.formChanged)
            RevertForm(ctx, user, user.name + " transformed!");
        else
        {
            bool const pirouette = user.form && user.form->name.find("Pirouette") != std::string::npos;
            ChangeForm(ctx, user, pirouette ? ARIA : PIROUETTE, "NORMAL", pirouette ? "PSYCHIC" : "FIGHTING",
                       user.name + " transformed!");
        }
    }
    if (move.internalName == "SURF" || move.internalName == "DIVE")
        if (BmHasAbility(user, "GULPMISSILE") && !user.gulp)
            user.gulp = true;

    if (damage > 0 && foe)
    {
        bool const contact = BmMoveHasFlag(move, "Contact") && !BmHasAbility(user, "LONGREACH")
            && BmHeld(user) != "PROTECTIVEPADS";
        if (contact && target.beakBlast && Alive(user))
            BmTryStatus(ctx, user, &target, BmStatus::BRN, true);
        // Battle Bond (Gen 9): a knockout raises Attack, Sp. Atk and Speed once a battle.
        if (!Alive(target) && Alive(user) && BmHasAbility(user, "BATTLEBOND") && !user.battleBond)
        {
            user.battleBond = true;
            BmMsg(ctx, user.name + " became fully charged due to its bond with its Trainer!");
            for (BmStat stat : { BmStat::Atk, BmStat::Spa, BmStat::Spe })
                BmChangeStage(ctx, user, &user, stat, 1, true);
        }
        if (BmHeld(user) == "SHELLBELL" && Alive(user) && user.hp < user.maxHp && !user.healBlock)
        {
            user.hp = std::min(user.maxHp, user.hp + std::max(1, damage / 8));
            BmMsg(ctx, user.name + " restored a little HP using its Shell Bell!");
        }
        if (BmHeld(target) == "AIRBALLOON")
        {
            Take(target);
            BmMsg(ctx, target.name + "'s Air Balloon popped!");
        }
        if (target.gulp && Alive(user))
        {
            target.gulp = false;
            if (!BmHasAbility(user, "MAGICGUARD"))
                BmApplyDamage(ctx, user, std::max(1, user.maxHp / 4), nullptr, nullptr);
            BmMsg(ctx, target.name + " spat out its catch!");
            BmChangeStage(ctx, user, &target, BmStat::Def, -1, false);
        }
        if (Alive(target))
        {
            if (eff > 1.f && BmHeld(target) == "WEAKNESSPOLICY")
            {
                Take(target);
                BmMsg(ctx, target.name + "'s Weakness Policy activated!");
                BmChangeStage(ctx, target, &target, BmStat::Atk, 2, true);
                BmChangeStage(ctx, target, &target, BmStat::Spa, 2, true);
            }
            if (move.type == "FIRE" && BmHasAbility(target, "THERMALEXCHANGE"))
                BmChangeStage(ctx, target, &target, BmStat::Atk, 1, true);
            if (BmHasAbility(target, "WINDPOWER") && IsWindMove(move.internalName))
            {
                target.charged = true;
                BmMsg(ctx, "Being hit by " + move.name + " charged " + target.name + " with power!");
            }
            if ((BmHeld(user) == "KINGSROCK" || BmHasAbility(user, "STENCH")) && !target.flinch && urand(1, 100) <= 10
                && !BmHasAbility(target, "INNERFOCUS"))
                target.flinch = true;
            if (BmHasAbility(user, "TOXICCHAIN") && urand(1, 100) <= 30)
                BmTryStatus(ctx, target, &user, BmStatus::TOX, true);
            // Pickpocket and Magician take an item the other side holds.
            if (contact && BmHasAbility(target, "PICKPOCKET") && target.heldItem.empty() && !user.heldItem.empty()
                && !BmHasAbility(user, "STICKYHOLD"))
            {
                target.heldItem = user.heldItem;
                user.heldItem.clear();
                target.itemMoved = user.itemMoved = true;
                BmMsg(ctx, target.name + " stole " + user.name + "'s " + ItemName(ctx, target.heldItem) + "!");
            }
            // Emergency Exit and Wimp Out leave once a hit takes them to half HP or below.
            bool const crossedHalf = (target.hp + damage) * 2 > target.maxHp && target.hp * 2 <= target.maxHp;
            if (crossedHalf && !ctx.dragged && (BmHasAbility(target, "EMERGENCYEXIT") || BmHasAbility(target, "WIMPOUT")))
            {
                BmMsg(ctx, target.name + " retreated!");
                ctx.dragged = &target;
            }
            if (BmHeld(target) == "EJECTBUTTON" && !ctx.dragged)
            {
                Take(target);
                BmMsg(ctx, target.name + " is switched out with the Eject Button!");
                ctx.dragged = &target;
            }
            else if (BmHeld(target) == "REDCARD" && !ctx.dragged && Alive(user) && user.side != target.side)
            {
                Take(target);
                BmMsg(ctx, target.name + " held up its Red Card against " + user.name + "!");
                ctx.dragged = &user;
            }
            FormCheck(ctx, target);
        }
        if (BmHasAbility(user, "MAGICIAN") && user.heldItem.empty() && !target.heldItem.empty() && Alive(user)
            && !BmHasAbility(target, "STICKYHOLD"))
        {
            user.heldItem = target.heldItem;
            target.heldItem.clear();
            target.itemMoved = user.itemMoved = true;
            BmMsg(ctx, user.name + " stole " + target.name + "'s " + ItemName(ctx, user.heldItem) + "!");
        }
        FormCheck(ctx, user);
    }

    // Dancer: another battler's dance is copied straight away.
    if (BmMoveHasFlag(move, "Dance") && foe && !g_dancing && Alive(target) && BmHasAbility(target, "DANCER"))
    {
        g_dancing = true;
        BmMsg(ctx, target.name + " joined in the dance!");
        BmCallMove(ctx, target, user, move);
        g_dancing = false;
    }
}

void BmAbilityEndOfRoundExtra(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& other)
{
    if (!ctx.enc || !Alive(b))
        return;
    bool const otherUp = Alive(other) && &other != &b;
    b.gassed = otherUp && BmHasAbility(other, "NEUTRALIZINGGAS");
    b.nervous = otherUp && BmHasAbility(other, "UNNERVE");

    // shortcut: Symbiosis passes the item at the end of the round the ally used its own up, not the instant it did.
    if (BmHasAbility(b, "SYMBIOSIS") && !b.heldItem.empty())
        if (BattlemonBattler* mate = BmAlly(*ctx.enc, b); mate && Alive(*mate) && mate->heldItem.empty()
            && !mate->consumedItem.empty() && !mate->symbiosisGot)
        {
            mate->heldItem = b.heldItem;
            mate->itemMoved = true;
            mate->symbiosisGot = true;
            b.itemMoved = true;
            b.heldItem.clear();
            BmMsg(ctx, b.name + " shared its " + mate->heldItem + " with " + mate->name + "!");
        }

    if (BmHasAbility(b, "MOODY"))
    {
        std::vector<int> up, down;
        for (int i = 0; i < 5; ++i)
        {
            if (b.stages[i] < 6)
                up.push_back(i);
            if (b.stages[i] > -6)
                down.push_back(i);
        }
        int const raised = up.empty() ? -1 : up[urand(0, static_cast<uint32>(up.size() - 1))];
        if (raised >= 0)
            BmChangeStage(ctx, b, &b, static_cast<BmStat>(raised), 2, true);
        down.erase(std::remove(down.begin(), down.end(), raised), down.end());
        if (!down.empty())
            BmChangeStage(ctx, b, &b, static_cast<BmStat>(down[urand(0, static_cast<uint32>(down.size() - 1))]), -1, true);
    }
    if (BmHasAbility(b, "BADDREAMS") && otherUp && other.status == BmStatus::SLP && !BmHasAbility(other, "MAGICGUARD"))
    {
        BmApplyDamage(ctx, other, std::max(1, other.maxHp / 8), nullptr, nullptr);
        BmMsg(ctx, other.name + " is tormented by " + b.name + "'s Bad Dreams!");
    }
    bool const sun = ctx.enc->weather == BmWeather::Sun && !BmWeatherSuppressed(*ctx.enc, b, other);
    if (BmHasAbility(b, "HARVEST") && b.heldItem.empty() && BattlemonHeldItems::IsBerryItem(b.consumedItem)
        && (sun || urand(0, 1)))
    {
        b.heldItem = b.consumedItem;
        b.consumedItem.clear();
        BmMsg(ctx, b.name + " harvested one " + ItemName(ctx, b.heldItem) + "!");
    }
    if (b.cudChew && --b.cudChew == 0 && BattlemonHeldItems::IsBerryItem(b.consumedItem))
    {
        // Cud Chew eats the same berry again a round later, as if its condition were met.
        BattlemonHeldItems::BerryUse const use = BattlemonHeldItems::Berry(b.consumedItem, 1, b.maxHp,
            static_cast<uint8>(b.status), b.confuseTurns > 0, false);
        BmMsg(ctx, b.name + " chewed its " + ItemName(ctx, b.consumedItem) + " again!");
        if (use.heal && !b.healBlock)
            b.hp = std::min(b.maxHp, b.hp + use.heal);
        if (use.cure)
            b.status = BmStatus::None;
        if (use.stat >= 0 && use.stat < 7)
            BmChangeStage(ctx, b, &b, static_cast<BmStat>(use.stat), 1, true);
    }
    if (BmHasAbility(b, "HUNGERSWITCH"))
    {
        b.formChanged = !b.formChanged;
        BmMsg(ctx, b.name + (b.formChanged ? " transformed into its Hangry Mode!" : " transformed into its Full Belly Mode!"));
    }
    if (BmHasAbility(b, "ICEFACE") && b.iceFaceBroken && ctx.enc->weather == BmWeather::Hail)
    {
        b.iceFaceBroken = false;
        RevertForm(ctx, b, b.name + "'s Ice Face was restored by the hail!");
    }
    WeatherTypes(ctx, b);
    FormCheck(ctx, b);
    ParadoxCheck(ctx, b);
}
