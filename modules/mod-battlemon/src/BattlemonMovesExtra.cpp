// The rest of the move catalog, shared by the wild, singles and doubles engines: copying moves (Transform, Mimic,
// Sketch), counting and multi-turn moves (Rollout, Bide, Beat Up, Triple Kick, Last Resort), room and field effects
// (Magic Room, Wonder Room, Pledges, Healing Wish), move-type changers (Judgment, Ion Deluge, Electrify) and the
// smaller rules (Foresight, Smack Down, semi-invulnerable targets, crash damage, Fusion moves, Throat Chop...).
//
// BattlemonBattle.cpp and BattlemonField.cpp call in at fixed points: resolving the move, failing early, accuracy,
// hitting a semi-invulnerable target, per-hit power, applying the effect, after the action, end of round and switch-in.

#include "BattlemonBattle.h"
#include "BattlemonHeldItems.h"
#include "BattlemonMega.h"
#include "BattlemonMgr.h"
#include "BattlemonStats.h"

#include "Random.h"

#include <algorithm>
#include <cstring>

namespace
{
bool Has(std::string const& text, char const* part)
{
    return text.find(part) != std::string::npos;
}

BmSideState& SideOf(BmCtx& ctx, BattlemonBattler const& b)
{
    return ctx.enc->sides[b.side & 1];
}

std::string ItemName(BmCtx& ctx, std::string const& item)
{
    BattlemonItemDef const* def = ctx.mgr ? ctx.mgr->GetItem(item) : nullptr;
    return def ? def->name : item;
}

bool Alive(BattlemonBattler const* b)
{
    return b && !b->fainted && b->hp > 0;
}

bool Fail(BmCtx& ctx)
{
    BmMsg(ctx, "But it failed!");
    return true;
}

// Battlers that oppose `user`: the doubles actives on the other side, else the target when it is a foe.
std::vector<BattlemonBattler*> Foes(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler& target)
{
    std::vector<BattlemonBattler*> out;
    if (ctx.enc)
        for (BattlemonBattler* b : ctx.enc->actives)
            if (Alive(b) && b->side != user.side)
                out.push_back(b);
    if (out.empty() && target.side != user.side && Alive(&target))
        out.push_back(&target);
    return out;
}

// Where a semi-invulnerable battler is: 's'ky, 'g'round, 'w'ater, or 'o'ther (Shadow Force); 0 when it is not.
char Hideout(BmCtx& ctx, BattlemonBattler const& b)
{
    if (!b.semiInvuln)
        return 0;
    BattlemonMoveDef const* def = ctx.mgr ? ctx.mgr->GetMove(b.chargeMove) : nullptr;
    std::string const c = def ? def->functionCode : "";
    if (Has(c, "InSky"))
        return 's';
    if (Has(c, "Underground"))
        return 'g';
    if (Has(c, "Underwater"))
        return 'w';
    return 'o';
}

void SaveStats(BattlemonBattler& b)
{
    if (b.statsSaved)
        return;
    uint32 const s[5] = { b.atk, b.def, b.spa, b.spd, b.spe };
    std::copy(s, s + 5, b.statsOrigin);
    b.statsSaved = true;
}

void SetTypes(BattlemonBattler& b, std::string const& t1, std::string const& t2)
{
    b.typeOverridden = true;
    b.typeOverride1 = t1;
    b.typeOverride2 = t2 == t1 ? "" : t2;
}

// The move slot that holds `move` (by function code), or -1.
int SlotWithCode(BattlemonBattler const& b, std::string const& code)
{
    for (size_t i = 0; i < b.moves.size(); ++i)
        if (b.moves[i].def && b.moves[i].def->functionCode == code)
            return static_cast<int>(i);
    return -1;
}

bool Knows(BattlemonBattler const& b, std::string const& move)
{
    for (BattlemonSlot const& s : b.moves)
        if (s.def && s.def->internalName == move)
            return true;
    return false;
}

// Moves that cannot be copied by Mimic / Sketch or repeated by Instruct.
bool Uncopyable(BattlemonMoveDef const& def)
{
    static char const* const NO[] = { "STRUGGLE", "SKETCH", "MIMIC", "TRANSFORM", "CHATTER", "METRONOME", "INSTRUCT",
                                      "BIDE", "FOCUSPUNCH", "BEAKBLAST", "SHELLTRAP", "OUTRAGE", "THRASH", "PETALDANCE",
                                      "UPROAR", "ROLLOUT", "ICEBALL", "SKYDROP" };
    for (char const* n : NO)
        if (def.internalName == n)
            return true;
    return BmIsTwoTurnMove(def) || BmIsRechargeMove(def);
}

std::string TerrainMove(BmTerrain t)
{
    switch (t)
    {
        case BmTerrain::Electric: return "THUNDERBOLT";
        case BmTerrain::Grassy: return "ENERGYBALL";
        case BmTerrain::Misty: return "MOONBLAST";
        case BmTerrain::Psychic: return "PSYCHIC";
        default: return "TRIATTACK";
    }
}

std::string TerrainType(BmTerrain t)
{
    switch (t)
    {
        case BmTerrain::Electric: return "ELECTRIC";
        case BmTerrain::Grassy: return "GRASS";
        case BmTerrain::Misty: return "FAIRY";
        case BmTerrain::Psychic: return "PSYCHIC";
        default: return "NORMAL";
    }
}

// Natural Gift: the type and power each berry gives it (Gen 6+ powers).
struct GiftBerry
{
    char const* berry;
    char const* type;
    int32 power;
};
constexpr GiftBerry GIFT[] = {
    {"CHERIBERRY", "FIRE", 80}, {"CHESTOBERRY", "WATER", 80}, {"PECHABERRY", "ELECTRIC", 80},
    {"RAWSTBERRY", "GRASS", 80}, {"ASPEARBERRY", "ICE", 80}, {"LEPPABERRY", "FIGHTING", 80},
    {"ORANBERRY", "POISON", 80}, {"PERSIMBERRY", "GROUND", 80}, {"LUMBERRY", "FLYING", 80},
    {"SITRUSBERRY", "PSYCHIC", 80}, {"FIGYBERRY", "BUG", 80}, {"WIKIBERRY", "ROCK", 80},
    {"MAGOBERRY", "GHOST", 80}, {"AGUAVBERRY", "DRAGON", 80}, {"IAPAPABERRY", "DARK", 80},
    {"RAZZBERRY", "STEEL", 80}, {"BLUKBERRY", "FIRE", 90}, {"NANABBERRY", "WATER", 90},
    {"WEPEARBERRY", "ELECTRIC", 90}, {"PINAPBERRY", "GRASS", 90}, {"POMEGBERRY", "ICE", 90},
    {"KELPSYBERRY", "FIGHTING", 90}, {"QUALOTBERRY", "POISON", 90}, {"HONDEWBERRY", "GROUND", 90},
    {"GREPABERRY", "FLYING", 90}, {"TAMATOBERRY", "PSYCHIC", 90}, {"OCCABERRY", "FIRE", 80},
    {"PASSHOBERRY", "WATER", 80}, {"WACANBERRY", "ELECTRIC", 80}, {"RINDOBERRY", "GRASS", 80},
    {"YACHEBERRY", "ICE", 80}, {"CHOPLEBERRY", "FIGHTING", 80}, {"KEBIABERRY", "POISON", 80},
    {"SHUCABERRY", "GROUND", 80}, {"COBABERRY", "FLYING", 80}, {"PAYAPABERRY", "PSYCHIC", 80},
    {"TANGABERRY", "BUG", 80}, {"CHARTIBERRY", "ROCK", 80}, {"KASIBBERRY", "GHOST", 80},
    {"HABANBERRY", "DRAGON", 80}, {"COLBURBERRY", "DARK", 80}, {"BABIRIBERRY", "STEEL", 80},
    {"CHILANBERRY", "NORMAL", 80}, {"ROSELIBERRY", "FAIRY", 80}, {"LIECHIBERRY", "GRASS", 100},
    {"GANLONBERRY", "ICE", 100}, {"SALACBERRY", "FIGHTING", 100}, {"PETAYABERRY", "POISON", 100},
    {"APICOTBERRY", "GROUND", 100}, {"LANSATBERRY", "FLYING", 100}, {"STARFBERRY", "PSYCHIC", 100},
    {"ENIGMABERRY", "BUG", 100}, {"MICLEBERRY", "ROCK", 100}, {"CUSTAPBERRY", "GHOST", 100},
    {"JABOCABERRY", "DRAGON", 100}, {"ROWAPBERRY", "DARK", 100}, {"KEEBERRY", "FAIRY", 100},
    {"MARANGABERRY", "DARK", 100},
};

GiftBerry const* Gift(std::string const& item)
{
    for (GiftBerry const& g : GIFT)
        if (item == g.berry)
            return &g;
    return nullptr;
}

// The move `b` chose this round, or null (not known, or it is switching: plannedMove "-").
BattlemonMoveDef const* Planned(BmCtx& ctx, BattlemonBattler const& b)
{
    return ctx.mgr && !b.plannedMove.empty() && b.plannedMove != "-" ? ctx.mgr->GetMove(b.plannedMove) : nullptr;
}

bool Damaging(BattlemonMoveDef const& m)
{
    return m.power > 0 && m.category != "Status";
}

bool IsPledge(std::string const& move)
{
    return move == "FIREPLEDGE" || move == "WATERPLEDGE" || move == "GRASSPLEDGE";
}

// The type of two Pledges used together.
std::string PledgeType(std::string const& a, std::string const& b)
{
    bool const fire = a == "FIREPLEDGE" || b == "FIREPLEDGE";
    bool const water = a == "WATERPLEDGE" || b == "WATERPLEDGE";
    bool const grass = a == "GRASSPLEDGE" || b == "GRASSPLEDGE";
    if (fire && grass)
        return "FIRE";
    if (water && fire)
        return "WATER";
    return grass && water ? "GRASS" : "";
}
} // namespace

std::vector<BattlemonBattler>* BmTeam(BmCtx& ctx, uint8 side)
{
    if (ctx.teams[side & 1])
        return ctx.teams[side & 1];
    if ((side & 1) == 0 && ctx.enc && !ctx.enc->party.empty())
        return &ctx.enc->party;
    return nullptr;
}

std::string const& BmHeld(BattlemonBattler const& b)
{
    static std::string const none;
    if (b.embargo || b.magicRoomed || BmHasAbility(b, "KLUTZ"))
        return none;
    return b.heldItem;
}

void BmNoteConsumed(BattlemonBattler& b, std::string const& item)
{
    if (item.empty())
        return;
    b.consumedItem = item;
    if (BattlemonHeldItems::IsBerryItem(item))
    {
        b.ateBerry = true;
        if (BmHasAbility(b, "CUDCHEW"))
            b.cudChew = 2;
    }
}

bool BmTransform(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target)
{
    if (user.transformed || target.transformed || target.substitute > 0 || !Alive(&target) || target.illusion)
        return false;
    SaveStats(user);
    if (user.movesOrigin.empty())
        user.movesOrigin = user.moves;
    user.atk = target.atk;
    user.def = target.def;
    user.spa = target.spa;
    user.spd = target.spd;
    user.spe = target.spe;
    std::copy(target.stages, target.stages + 7, user.stages);
    SetTypes(user, BmType1(target), BmType2(target));
    user.ability = target.ability;
    user.weightShift = (target.species ? target.species->weight : 1.f) - (user.species ? user.species->weight : 1.f);
    user.moves = target.moves;
    for (BattlemonSlot& s : user.moves)
        s.pp = s.maxPp = s.def ? std::min(5, s.def->pp) : 0;
    user.transformed = true;
    user.choiceMove.clear();
    BmMsg(ctx, user.name + " transformed into " + target.name + "!");
    return true;
}

void BmClearExtraVolatiles(BattlemonBattler& b)
{
    // Transform and Mimic end when it leaves; a Sketch was written into movesOrigin as well, so it stays.
    if (!b.movesOrigin.empty())
    {
        for (size_t i = 0; i < b.movesOrigin.size(); ++i)
            if (i >= b.moves.size() || b.moves[i].def != b.movesOrigin[i].def)
            {
                if (i < b.moves.size())
                    b.moves[i] = b.movesOrigin[i];
                else
                    b.moves.push_back(b.movesOrigin[i]);
            }
        b.moves.resize(b.movesOrigin.size());
        b.movesOrigin.clear();
    }
    if (b.statsSaved)
    {
        b.atk = b.statsOrigin[0];
        b.def = b.statsOrigin[1];
        b.spa = b.statsOrigin[2];
        b.spd = b.statsOrigin[3];
        b.spe = b.statsOrigin[4];
        b.statsSaved = false;
    }
    if (b.transformed || b.formChanged)
    {
        b.typeOverridden = false;
        b.typeOverride1.clear();
        b.typeOverride2.clear();
    }
    b.transformed = false;
    b.formChanged = false;
    b.usedMoves = 0;
    b.rollout = 0;
    b.curled = false;
    b.bideTurns = 0;
    b.bideDamage = 0;
    b.foresight = 0;
    b.smackedDown = false;
    b.healBlock = 0;
    b.embargo = 0;
    b.imprison = false;
    b.throatChop = 0;
    b.powdered = false;
    b.electrified = false;
    b.snatching = false;
    b.cursed = false;
    b.tarShot = false;
    b.noRetreat = false;
    b.addedType.clear();
    b.statsRaised = false;
    b.statsLowered = false;
    b.paradoxStat = -1;
    b.paradoxItem = false;
    b.gulp = false;
    b.glaiveRush = false;
    b.saltCure = false;
    b.syrupBomb = 0;
    b.gassed = false;
    b.nervous = false;
    b.quickFirst = false;
    b.beakBlast = false;
    b.grudge = false;
    b.rage = false;
    b.uproar = 0;
    b.skyDropped = false;
}

namespace
{
void MegaEvolve(BmCtx& ctx, BattlemonBattler& b, BattlemonMega::Entry const& m, BattlemonBattler* foe)
{
    ctx.enc->sides[b.side & 1].megaUsed = true;
    std::string const stone = *m.stone ? ItemName(ctx, m.stone) : "Key Stone";
    BmMsg(ctx, b.name + "'s " + stone + " is reacting!");
    b.mega = true;
    b.preMegaFormId = b.formId;
    // The battle model follows the form (BattlemonBattles::ShowSceneN, the HUD portraits).
    if (BattlemonForm const* form = ctx.mgr->FindForm(b.speciesId, m.form))
    {
        b.formId = form->id;
        b.form = form;
        b.sprite = form->sprite;
        b.backSprite = form->backSprite;
    }
    uint32* const out[5] = { &b.atk, &b.def, &b.spa, &b.spd, &b.spe };
    for (uint8 i = 0; i < 5; ++i)
        *out[i] = BattlemonStats::Calc(m.stats[i + 1], b.level, b.ind, static_cast<uint8>(i + 1));
    b.megaType1 = m.type1;
    b.megaType2 = m.type2;
    b.ability = b.megaAbility = m.ability;
    BmMsg(ctx, b.name + " has Mega Evolved into " + m.form + "!");
    // Its new ability arrives as if it had just come in (Drought, Intimidate...), without the hazards.
    BattlemonBattler* other = foe;
    if (!other && ctx.enc)
        for (BattlemonBattler* x : ctx.enc->actives)
            if (!other && Alive(x) && x->side != b.side)
                other = x;
    if (other && Alive(other))
        BmOnSwitchIn(ctx, b, *other, false);
}
} // namespace

void BmRoundStart(BmCtx& ctx, BattlemonBattler& b, BattlemonMoveDef const* move, BattlemonBattler* foe)
{
    if (b.fainted || b.hp <= 0)
        return;
    b.plannedMove = move ? move->internalName : "-";
    if (!move)
        return;
    // Regional forms (Galarian Slowbro...) have no Mega Evolution.
    std::string const formName = b.form ? b.form->name : "";
    bool const regional = formName.rfind("Alolan ", 0) == 0 || formName.rfind("Galarian ", 0) == 0
        || formName.rfind("Hisuian ", 0) == 0 || formName.rfind("Paldean ", 0) == 0;
    bool const asked = !b.manualMega || b.megaWanted;
    b.megaWanted = false;
    if (asked && !b.mega && !b.transformed && !regional && b.species && ctx.enc && ctx.mgr
        && !ctx.enc->sides[b.side & 1].megaUsed)
        if (BattlemonMega::Entry const* m = BattlemonMega::Find(b.species->internalName, b.heldItem,
                [&b](char const* needed) { return Knows(b, needed); }))
            MegaEvolve(ctx, b, *m, foe);
    if (move->functionCode == "BurnAttackerBeforeUserActs")
    {
        b.beakBlast = true;
        BmMsg(ctx, b.name + " started heating up its beak!");
    }
    if (BmHeld(b) == "QUICKCLAW" && urand(1, 100) <= 20)
    {
        b.quickFirst = true;
        BmMsg(ctx, b.name + "'s Quick Claw let it move first!");
    }
    else if (BmHasAbility(b, "QUICKDRAW") && Damaging(*move) && urand(1, 100) <= 30)
    {
        b.quickFirst = true;
        BmMsg(ctx, b.name + "'s Quick Draw let it move first!");
    }
}

void BmResolveExtra(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target, BattlemonMoveDef& m)
{
    std::string const& c = m.functionCode;
    BattlemonEncounter const* enc = ctx.enc;
    char const where = Hideout(ctx, target);
    bool const grassy = enc && enc->terrain == BmTerrain::Grassy && BmGrounded(target, *enc);

    if (c == "TypeDependsOnUserPlate" || c == "TypeDependsOnUserMemory" || c == "TypeDependsOnUserDrive")
    {
        std::string const t = BattlemonHeldItems::ItemType(BmHeld(user));
        if (!t.empty())
            m.type = t;
    }
    else if (c == "TypeDependsOnUserMorpekoFormRaiseUserSpeed1")
        m.type = user.formChanged ? "DARK" : "ELECTRIC";
    else if (c == "MultiTurnAttackPowersUpEachTurn")
        m.power = (m.power << std::min<uint8>(user.rollout, 4)) * (user.curled ? 2 : 1);
    else if ((c == "DoublePowerIfTargetInSky" || c == "FlinchTargetDoublePowerIfTargetInSky") && where == 's')
        m.power *= 2;
    else if (c == "DoublePowerIfTargetUnderground")
        m.power = m.power * (where == 'g' ? 2 : 1) / (grassy ? 2 : 1);
    else if (c == "RandomPowerDoublePowerIfTargetUnderground")
    {
        // Magnitude 4-10.
        uint32 const r = urand(1, 100);
        m.power = r <= 5 ? 10 : r <= 15 ? 30 : r <= 35 ? 50 : r <= 65 ? 70 : r <= 85 ? 90 : r <= 95 ? 110 : 150;
        m.power = m.power * (where == 'g' ? 2 : 1) / (grassy ? 2 : 1);
    }
    else if (c == "LowerTargetSpeed1WeakerInGrassyTerrain" && grassy)
        m.power /= 2;
    else if ((c == "DoublePowerIfTargetUnderwater" || c == "BindTargetDoublePowerIfTargetUnderwater") && where == 'w')
        m.power *= 2;
    else if (c == "DoublePowerAfterFusionBolt" && enc && enc->lastMoveThisRound == "FUSIONBOLT")
        m.power *= 2;
    else if (c == "DoublePowerAfterFusionFlare" && enc && enc->lastMoveThisRound == "FUSIONFLARE")
        m.power *= 2;
    else if (c == "DoublePowerInElectricTerrain" && enc && enc->terrain == BmTerrain::Electric && BmGrounded(target, *enc))
        m.power *= 2;
    else if (c == "DoublePowerIfUserLastMoveFailed" && user.lastMoveFailed)
        m.power *= 2;
    else if (c == "DoublePowerIfUserStatsLoweredThisTurn" && user.statsLowered)
        m.power *= 2;
    else if (c == "HitsAllFoesAndPowersUpInPsychicTerrain" && enc && enc->terrain == BmTerrain::Psychic
             && BmGrounded(user, *enc))
        m.power = m.power * 3 / 2;
    else if (c == "LowerTargetDefense1PowersUpInGravity" && enc && enc->gravity)
        m.power = m.power * 3 / 2;
    else if (c == "UserFaintsPowersUpInMistyTerrainExplosive" && enc && enc->terrain == BmTerrain::Misty
             && BmGrounded(user, *enc))
        m.power = m.power * 3 / 2;
    else if (c == "TypeAndPowerDependOnTerrain" && enc && enc->terrain != BmTerrain::None && BmGrounded(user, *enc))
    {
        m.power *= 2;
        m.type = TerrainType(enc->terrain);
    }
    else if (c == "PowerHigherWithLessPP")
    {
        // Trump Card: the PP left after this use.
        int32 left = 4;
        for (BattlemonSlot const& s : user.moves)
            if (s.def && s.def->internalName == m.internalName)
                left = s.pp;
        m.power = left >= 4 ? 40 : left == 3 ? 50 : left == 2 ? 60 : left == 1 ? 80 : 200;
    }
    else if (c == "CategoryDependsOnHigherDamageIgnoreTargetAbility" || c == "CategoryDependsOnHigherDamagePoisonTarget")
        m.category = user.atk * BmStageMul(user.stages[0]) > user.spa * BmStageMul(user.stages[2]) ? "Physical"
                                                                                                    : "Special";
    else if (c == "RandomlyDamageOrHealTarget")
    {
        // Present: 40 / 80 / 120 power, or (20%) a heal for the target.
        uint32 const r = urand(1, 100);
        m.power = r <= 40 ? 40 : r <= 70 ? 80 : r <= 80 ? 120 : 0;
    }
    else if (IsPledge(m.internalName) && enc && !enc->pledge[user.side & 1].empty()
             && enc->pledge[user.side & 1] != m.internalName)
    {
        m.power = 150;
        m.type = PledgeType(m.internalName, enc->pledge[user.side & 1]);
    }

    // ---- Gen 9 and Let's Go moves
    else if (c == "PoisonTargetDoublePowerIfTargetPoisoned"
             && (target.status == BmStatus::PSN || target.status == BmStatus::TOX))
        m.power *= 2;
    else if (c == "BurnTargetDoublePowerIfTargetStatusProblem"
             && (target.status != BmStatus::None || BmHasAbility(target, "COMATOSE")))
        m.power *= 2;
    else if (c == "RandomlyDoublePower" && urand(1, 100) <= 30)
        m.power *= 2;
    else if (c == "PowerHigherWithTargetHPMax100")
        m.power = std::max(1, 100 * target.hp / std::max(1, target.maxHp));
    else if (c == "IncreasePowerInElectricTerrain" && enc && enc->terrain == BmTerrain::Electric)
        m.power = m.power * 3 / 2;
    else if (c == "PowerHigherWithUserTimesHit")
        m.power = 50 + 50 * std::min<int32>(user.timesHit, 6);
    else if (c == "PowerHigherWithFaintedAllies")
    {
        int32 fallen = 0;
        if (std::vector<BattlemonBattler>* team = BmTeam(ctx, user.side))
            for (BattlemonBattler const& member : *team)
                if (&member != &user && member.ownedId != user.ownedId && (member.fainted || member.hp <= 0))
                    ++fallen;
        m.power = 50 + 50 * std::min<int32>(fallen, 100);
    }
    else if (c == "TypeDependsOnUserOgerponForm")
    {
        std::string const form = user.form ? user.form->name : "";
        m.type = form.find("Wellspring") != std::string::npos ? "WATER"
            : form.find("Hearthflame") != std::string::npos ? "FIRE"
            : form.find("Cornerstone") != std::string::npos ? "ROCK" : "GRASS";
    }
    else if (c == "RemoveScreensTypeDependsOnUserForm")
        m.type = BmHasType(user, "FIRE") ? "FIRE" : BmHasType(user, "WATER") ? "WATER"
            : BmHasType(user, "FIGHTING") ? "FIGHTING" : "NORMAL";
    else if (c == "StruggleRecoil")
        m.type.clear(); // typeless: neutral on everything, no STAB
    else if (c == "DoublePowerIfAllyFaintedLastTurn" && enc && enc->sides[user.side & 1].faintedLastRound)
        m.power *= 2;
    else if (c == "UsedAfterAllyRoundWithDoublePower" && enc && enc->roundUsed[user.side & 1])
        m.power *= 2; // shortcut: an ally's Round doubles it, but it is not moved up to act right after
    else if (c == "TypeAndPowerDependOnUserBerry")
        if (GiftBerry const* g = Gift(BmHeld(user)))
        {
            m.type = g->type;
            m.power = g->power;
        }

    if (user.electrified)
        m.type = "ELECTRIC";
    else if (enc && enc->ionDeluge && m.type == "NORMAL")
        m.type = "ELECTRIC";
}

bool BmExtraFailsEarly(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move)
{
    BmAbilityBeforeMove(ctx, user, move);
    std::string const& c = move.functionCode;
    if (Has(c, "UnusableInGravity") && ctx.enc && ctx.enc->gravity)
    {
        BmMsg(ctx, user.name + " can't use " + move.name + " because of gravity!");
        return true;
    }
    if (user.healBlock && (Has(c, "HealUser") || Has(c, "HealTarget") || c == "HealUserPositionNextTurn"
                           || c == "StartHealUserEachTurn" || c == "StartHealUserEachTurnTrapUserInBattle"))
    {
        BmMsg(ctx, user.name + " can't use " + move.name + " because of Heal Block!");
        return true;
    }
    if (user.throatChop && BmMoveHasFlag(move, "Sound"))
    {
        BmMsg(ctx, user.name + " can't use " + move.name + " because of Throat Chop!");
        return true;
    }
    if (user.powdered && move.type == "FIRE")
    {
        BmMsg(ctx, "When the flame touched the powder on " + user.name + ", it exploded!");
        if (!BmHasAbility(user, "MAGICGUARD"))
            BmApplyDamage(ctx, user, std::max(1, user.maxHp / 4), nullptr, nullptr);
        return true;
    }
    for (BattlemonBattler* foe : Foes(ctx, user, target))
        if (foe->imprison && Knows(*foe, move.internalName))
        {
            BmMsg(ctx, user.name + " can't use its sealed " + move.name + "!");
            return true;
        }
    if (c == "FailsIfUserHasUnusedMove")
    {
        // Last Resort: every other move it knows must have been used since it came in.
        bool other = false;
        for (size_t i = 0; i < user.moves.size(); ++i)
        {
            BattlemonMoveDef const* d = user.moves[i].def;
            if (!d || d->internalName == move.internalName)
                continue;
            other = true;
            if (!(user.usedMoves >> i & 1))
                return true;
        }
        return !other;
    }
    if (c == "UsedAfterUserTakesPhysicalDamage" && !(user.lastHitPhysical && user.lastHitDamage > 0))
    {
        BmMsg(ctx, user.name + "'s shell trap didn't work!");
        return true;
    }
    if (c == "UserLosesFireType" && !BmHasType(user, "FIRE"))
        return true;
    if (c == "UserLosesElectricType" && !BmHasType(user, "ELECTRIC"))
        return true;
    // Upper Hand and Thunderclap need a target that has not moved yet (the engine cannot see its chosen move).
    if (c == "FlinchTargetFailsIfTargetActed" && target.actedThisTurn)
        return true;
    if (c == "RaiseUserAtkSpAtkSpd2LoseHalfOfTotalHP" && user.hp <= user.maxHp / 2)
        return true;
    if (c == "UserMakeSubstituteSwitchOut" && (user.hp <= user.maxHp / 2 || user.substitute > 0))
        return true;
    if (c == "FailsUnlessTargetSharesTypeWithUser")
    {
        bool shared = false;
        for (std::string const& t : { BmType1(user), BmType2(user), user.addedType })
            shared = shared || (!t.empty() && BmHasType(target, t.c_str()));
        if (!shared)
            return true;
    }
    if (c == "FailsIfUserNotConsumedBerry" && !user.ateBerry)
        return true;
    if (c == "HealUserByHalfOfDamageDoneIfTargetAsleep" && target.status != BmStatus::SLP
        && !BmHasAbility(target, "COMATOSE"))
        return true;
    if (c == "FlinchTargetFailsIfUserNotAsleep" && user.status != BmStatus::SLP && !BmHasAbility(user, "COMATOSE"))
        return true;
    if (c == "TransformUserIntoTarget" && (user.transformed || target.transformed))
        return true;
    if (c == "TypeAndPowerDependOnUserBerry" && (!Gift(BmHeld(user)) || user.nervous))
        return true;
    if (c == "LowerTargetSpAtk2IfCanAttract"
        && !((user.gender == 'M' && target.gender == 'F') || (user.gender == 'F' && target.gender == 'M')))
        return true;
    if (c == "SetUserTypesToResistLastAttack" && (!ctx.mgr || !ctx.mgr->GetMove(target.lastMove)))
        return true;
    if (c == "UseMoveTargetIsAboutToUse")
    {
        BattlemonMoveDef const* next = Planned(ctx, target);
        if (target.actedThisTurn || !next || !Damaging(*next) || BmCallBanned(next->internalName)
            || next->functionCode == "UseMoveTargetIsAboutToUse")
            return true;
    }
    if (c == "FlinchTargetFailsIfTargetActed")
    {
        // Upper Hand only works against a priority attack that is still coming.
        BattlemonMoveDef const* next = Planned(ctx, target);
        if (!target.plannedMove.empty() && (!next || !Damaging(*next) || next->priority <= 0))
            return true;
    }
    return false;
}

bool BmHitsSemiInvulnerable(BmCtx& ctx, BattlemonBattler const& user, BattlemonMoveDef const& move,
                            BattlemonBattler const& target)
{
    if (BmHasAbility(user, "NOGUARD") || BmHasAbility(target, "NOGUARD") || user.lockOn)
        return true;
    std::string const& c = move.functionCode;
    switch (Hideout(ctx, target))
    {
        case 's': return Has(c, "TargetInSky");
        case 'g': return Has(c, "Underground") && !Has(c, "TwoTurnAttack");
        case 'w': return Has(c, "Underwater") && !Has(c, "TwoTurnAttack");
        default: return false;
    }
}

void BmExtraAccuracy(BmCtx& ctx, BattlemonBattler const& user, BattlemonBattler const& target,
                     BattlemonMoveDef const& move, int32& acc)
{
    std::string const& c = move.functionCode;
    if (target.glaiveRush)
    {
        acc = 0; // Glaive Rush leaves the user wide open
        return;
    }
    if (ctx.enc && !BmWeatherSuppressed(*ctx.enc, user, target) && BmHeld(user) != "UTILITYUMBRELLA")
    {
        BmWeather const w = ctx.enc->weather;
        if (Has(c, "AlwaysHitsInRain") && w == BmWeather::Rain)
            acc = 0;
        else if (Has(c, "AlwaysHitsInRain") && w == BmWeather::Sun)
            acc = std::min(acc, 50);
        else if (Has(c, "AlwaysHitsInHail") && w == BmWeather::Hail)
            acc = 0;
    }
    if (acc <= 0)
        return;
    bool const status = move.category == "Status" || move.power <= 0;
    if (status && BmHasAbility(target, "WONDERSKIN") && user.side != target.side)
        acc = std::min(acc, 50);
    std::string const& item = BmHeld(user);
    if (item == "WIDELENS")
        acc = acc * 11 / 10;
    else if (item == "ZOOMLENS" && target.actedThisTurn)
        acc = acc * 6 / 5;
    if (BmHeld(target) == "BRIGHTPOWDER")
        acc = acc * 9 / 10;
}

void BmMoveMissed(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move)
{
    if (Has(move.functionCode, "CrashDamageIfFails") && Alive(&user) && !BmHasAbility(user, "MAGICGUARD"))
    {
        BmMsg(ctx, user.name + " kept going and crashed!");
        BmApplyDamage(ctx, user, std::max(1, user.maxHp / 2), nullptr, nullptr);
    }
    if (move.functionCode == "MultiTurnAttackPowersUpEachTurn")
    {
        user.rollout = 0;
        user.lockedMove.clear();
    }
    if (BmHeld(user) == "BLUNDERPOLICY" && Alive(&user))
    {
        BmNoteConsumed(user, user.heldItem);
        user.heldItem.clear();
        BmMsg(ctx, user.name + "'s Blunder Policy raised its Speed!");
        BmChangeStage(ctx, user, &user, BmStat::Spe, 2, true);
    }
}

std::vector<int32> BmHitPowers(BmCtx& ctx, BattlemonBattler const& user, BattlemonMoveDef const& move)
{
    std::vector<int32> out;
    std::string const& c = move.functionCode;
    if (c == "HitOncePerUserTeamMember")
    {
        // Beat Up: every healthy team member without a status strikes, at 5 + its base Attack / 10.
        if (std::vector<BattlemonBattler>* team = BmTeam(ctx, user.side))
            for (BattlemonBattler const& m : *team)
                if ((&m == &user || m.ownedId == user.ownedId) ? user.status == BmStatus::None
                                                               : Alive(&m) && m.status == BmStatus::None)
                    out.push_back(5 + static_cast<int32>((m.species ? m.species->atk : 50) / 10));
        if (out.empty())
            out.push_back(5 + static_cast<int32>((user.species ? user.species->atk : 50) / 10));
    }
    else if (c == "HitThreeTimesPowersUpWithEachHit")
        out = { move.power, move.power * 2, move.power * 3 };
    else if (BmHasAbility(user, "PARENTALBOND") && move.power > 0 && move.category != "Status" && BmHitCount(move) == 1
             && !BmIsOHKOMove(move))
        out = { move.power, std::max(1, move.power / 4) }; // the second, smaller hit
    return out;
}

bool BmBideTurn(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move)
{
    if (move.functionCode != "MultiTurnAttackBideThenReturnDoubleDamage")
        return false;
    if (!user.bideTurns)
    {
        user.bideTurns = 2;
        user.bideDamage = 0;
        user.lockedMove = move.internalName;
        BmMsg(ctx, user.name + " is storing energy!");
        return true;
    }
    if (--user.bideTurns)
    {
        BmMsg(ctx, user.name + " is storing energy!");
        return true;
    }
    user.lockedMove.clear();
    BmMsg(ctx, user.name + " unleashed its energy!");
    int32 const dmg = user.bideDamage * 2;
    user.bideDamage = 0;
    if (dmg <= 0 || !Alive(&target))
        return Fail(ctx);
    BmApplyDamage(ctx, target, dmg, &user, &move);
    return true;
}

bool BmSnatched(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move)
{
    bool const self = move.target == "User" || move.target == "UserSide" || move.target == "UserAndAllies";
    if (!self || move.functionCode == "StealAndUseBeneficialStatusMove")
        return false;
    std::vector<BattlemonBattler*> candidates = Foes(ctx, user, target);
    if (ctx.enc)
        if (BattlemonBattler* mate = BmAlly(*ctx.enc, user))
            candidates.push_back(mate);
    for (BattlemonBattler* thief : candidates)
        if (thief && thief != &user && thief->snatching && Alive(thief))
        {
            thief->snatching = false;
            BmMsg(ctx, thief->name + " snatched " + user.name + "'s move!");
            BmApplyFunctionCode(ctx, *thief, user, move, 0, false, false);
            return true;
        }
    return false;
}

bool BmApplyExtraMove(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target, BattlemonMoveDef const& move,
                      int32 damage, bool targetFainted)
{
    if (!ctx.enc)
        return false;
    BattlemonEncounter& enc = *ctx.enc;
    std::string const& c = move.functionCode;
    bool const targetUp = !targetFainted && Alive(&target);
    BmSideState& mine = SideOf(ctx, user);
    BmSideState& theirs = SideOf(ctx, target);

    // ---- 2026-11-26 round: the last moves of the catalog
    if (c == "BurnAttackerBeforeUserActs" || c == "DoublePowerIfAllyFaintedLastTurn" || c == "CannotBeRedirected"
        || c == "HitTwoToFiveTimesOrThreeForAshGreninja" || c == "TwoTurnAttackInvulnerableInSkyTargetCannotAct")
        return true;
    if (c == "UsedAfterAllyRoundWithDoublePower")
    {
        enc.roundUsed[user.side & 1] = true;
        return true;
    }
    if (c == "TypeAndPowerDependOnUserBerry")
    {
        BmNoteConsumed(user, user.heldItem);
        user.heldItem.clear();
        return true;
    }
    if (c == "AllBattlersConsumeBerry")
    {
        // Teatime: everybody out eats its berry at once, whatever its condition.
        std::vector<BattlemonBattler*> eaters;
        for (BattlemonBattler* b : enc.actives)
            if (b)
                eaters.push_back(b);
        if (eaters.empty())
            eaters = { &user, &target };
        bool any = false;
        for (BattlemonBattler* b : eaters)
        {
            if (!Alive(b) || !BattlemonHeldItems::IsBerryItem(BmHeld(*b)) || b->nervous || b->semiInvuln)
                continue;
            any = true;
            BattlemonHeldItems::BerryUse const use = BattlemonHeldItems::Berry(b->heldItem, 1, b->maxHp,
                static_cast<uint8>(b->status), b->confuseTurns > 0, false);
            BmMsg(ctx, b->name + " ate its " + ItemName(ctx, b->heldItem) + "!");
            if (use.heal && !b->healBlock)
                b->hp = std::min(b->maxHp, b->hp + use.heal);
            if (use.cure)
                b->status = BmStatus::None;
            if (use.stat >= 0 && use.stat < 7)
                BmChangeStage(ctx, *b, b, static_cast<BmStat>(use.stat), 1, true);
            BmNoteConsumed(*b, b->heldItem);
            b->heldItem.clear();
        }
        return any || Fail(ctx);
    }
    if (c == "MultiTurnAttackPreventSleeping")
    {
        if (!user.uproar)
        {
            user.uproar = 3;
            enc.uproar = 3;
            BmMsg(ctx, user.name + " caused an uproar!");
            for (BattlemonBattler* b : { &user, &target })
                if (b->status == BmStatus::SLP && !BmHasAbility(*b, "SOUNDPROOF"))
                {
                    b->status = BmStatus::None;
                    b->statusTurns = 0;
                    BmMsg(ctx, b->name + " woke up in the uproar!");
                }
        }
        return true;
    }
    if (c == "SetAttackerMovePPTo0IfUserFaints")
    {
        user.grudge = true;
        BmMsg(ctx, user.name + " wants its target to bear a grudge!");
        return true;
    }
    if (c == "StartRaiseUserAtk1WhenDamaged")
    {
        user.rage = true;
        return true;
    }
    if (c == "SetUserTypesToResistLastAttack")
    {
        BattlemonMoveDef const* last = ctx.mgr ? ctx.mgr->GetMove(target.lastMove) : nullptr;
        static char const* const TYPES[] = { "NORMAL", "FIRE", "WATER", "ELECTRIC", "GRASS", "ICE", "FIGHTING",
                                             "POISON", "GROUND", "FLYING", "PSYCHIC", "BUG", "ROCK", "GHOST",
                                             "DRAGON", "DARK", "STEEL", "FAIRY" };
        std::vector<std::string> resist;
        for (char const* t : TYPES)
            if (last && ctx.mgr->TypeChartMul(last->type, t) < 1.f && !(BmType1(user) == t && BmType2(user).empty()))
                resist.push_back(t);
        if (resist.empty())
            return Fail(ctx);
        std::string const pick = resist[urand(0, static_cast<uint32>(resist.size() - 1))];
        SetTypes(user, pick, "");
        BmMsg(ctx, user.name + "'s type changed to " + pick + "!");
        return true;
    }
    if (c == "UseMoveTargetIsAboutToUse")
    {
        BattlemonMoveDef const* next = Planned(ctx, target);
        if (!next)
            return Fail(ctx);
        BattlemonMoveDef boosted = *next;
        boosted.power = boosted.power * 3 / 2;
        BmCallMove(ctx, user, target, boosted);
        return true;
    }

    // ---- Gen 9 and Let's Go moves
    if (c == "ConfuseTargetIfTargetStatsRaisedThisTurn")
    {
        if (targetUp && target.statsRaised && !target.confuseTurns && !BmHasAbility(target, "OWNTEMPO"))
        {
            target.confuseTurns = static_cast<uint8>(urand(2, 5));
            BmMsg(ctx, target.name + " became confused!");
        }
        return true;
    }
    if (c == "PoisonParalyzeOrSleepTarget")
    {
        if (targetUp)
        {
            BmStatus const pick[3] = { BmStatus::PSN, BmStatus::PAR, BmStatus::SLP };
            BmTryStatus(ctx, target, &user, pick[urand(0, 2)], true);
        }
        return true;
    }
    if (c == "LowerTargetDefense1FlinchTargetTripleArrows")
    {
        // Triple Arrows rolls its two effects separately: 50% Defense drop, 30% flinch.
        if (targetUp && urand(1, 100) <= 50)
            BmChangeStage(ctx, target, &user, BmStat::Def, -1, false);
        if (targetUp && urand(1, 100) <= 30 && !BmHasAbility(target, "INNERFOCUS"))
            target.flinch = true;
        return true;
    }
    if (c == "HealUserByHalfOfDamageDoneBurnTarget")
    {
        if (damage > 0 && !user.healBlock && user.hp < user.maxHp)
        {
            user.hp = std::min(user.maxHp, user.hp + std::max(1, damage / 2));
            BmMsg(ctx, user.name + " restored HP!");
        }
        if (targetUp && urand(1, 100) <= 20)
            BmTryStatus(ctx, target, &user, BmStatus::BRN, true);
        return true;
    }
    if (c == "PoisonTargetRemoveUserBindingAndEntryHazards")
    {
        if (targetUp)
            BmTryStatus(ctx, target, &user, BmStatus::PSN, true);
        BattlemonMoveDef spin = move;
        spin.functionCode = "RemoveUserBindingAndEntryHazards";
        BmApplyFieldMove(ctx, user, target, spin, damage, targetFainted);
        return true;
    }
    if (c == "StartWeakenPhysicalDamageAgainstUserSideDamagingMove" || c == "StartWeakenSpecialDamageAgainstUserSideDamagingMove")
    {
        bool const reflect = c == "StartWeakenPhysicalDamageAgainstUserSideDamagingMove";
        uint8& turns = reflect ? mine.reflect : mine.lightScreen;
        if (!turns)
        {
            turns = BmHeld(user) == "LIGHTCLAY" ? 8 : 5;
            BmMsg(ctx, reflect ? "Reflect made the team stronger against physical moves!"
                               : "Light Screen made the team stronger against special moves!");
        }
        return true;
    }
    if (c == "AddSpikesToFoeSideDamagingMove" || c == "AddStealthRocksToFoeSideDamagingMove")
    {
        if (damage <= 0)
            return true;
        if (c == "AddSpikesToFoeSideDamagingMove" && theirs.spikes < 3)
        {
            ++theirs.spikes;
            BmMsg(ctx, "Spikes were scattered on the ground all around the opposing team!");
        }
        else if (c == "AddStealthRocksToFoeSideDamagingMove" && !theirs.stealthRock)
        {
            theirs.stealthRock = true;
            BmMsg(ctx, "Pointed stones float in the air around the opposing team!");
        }
        return true;
    }
    if (c == "StartHailWeatherSwitchOutUser")
    {
        ctx.uturn = true; // Chilly Reception: snow, then the user leaves (the weather is the generic code below)
        ctx.uturnBy = &user;
        return false;
    }
    if (c == "SetUserAndAllyAbilityToTargetAbility")
    {
        if (!targetUp || target.ability.empty() || BmHasAbility(user, target.ability.c_str()))
            return Fail(ctx);
        user.ability = target.ability;
        BmMsg(ctx, user.name + " copied " + target.name + "'s " + target.ability + "!");
        if (BattlemonBattler* mate = BmAlly(enc, user); mate && Alive(mate))
            mate->ability = target.ability;
        return true;
    }
    if (c == "RaiseAllyCriticalHitRate")
    {
        BattlemonBattler* mate = BmAlly(enc, user);
        if (!mate || !Alive(mate) || mate->focusEnergy)
            return Fail(ctx);
        mate->focusEnergy = true;
        BmMsg(ctx, mate->name + " is getting pumped!");
        return true;
    }
    if (c == "RaiseUserAtkSpAtkSpd2LoseHalfOfTotalHP")
    {
        BmApplyDamage(ctx, user, user.maxHp / 2, nullptr, nullptr);
        return false; // the stat rises are a stat code
    }
    if (c == "UserVulnerableUntilNextAction")
    {
        if (damage > 0)
            user.glaiveRush = true;
        return true;
    }
    if (c == "RemoveTerrainDamagingMove")
    {
        if (damage > 0 && enc.terrain != BmTerrain::None)
        {
            enc.terrain = BmTerrain::None;
            enc.terrainTurns = 0;
            BmMsg(ctx, "The terrain returned to normal!");
        }
        return true;
    }
    if (c == "DisableTargetHealingMoves2Turns")
    {
        if (targetUp && damage > 0 && !target.healBlock)
        {
            target.healBlock = 2;
            BmMsg(ctx, target.name + " was prevented from healing!");
        }
        return true;
    }
    if (c == "RevivePokemonHalfHP")
    {
        std::vector<BattlemonBattler>* team = BmTeam(ctx, user.side);
        if (team)
            for (BattlemonBattler& member : *team)
                if (&member != &user && member.ownedId != user.ownedId && (member.fainted || member.hp <= 0))
                {
                    member.fainted = false;
                    member.hp = std::max(1, member.maxHp / 2);
                    member.status = BmStatus::None;
                    BmMsg(ctx, member.name + " was revived and is ready to fight again!");
                    return true;
                }
        return Fail(ctx);
    }
    if (c == "StartSaltCureTarget")
    {
        if (targetUp && damage > 0 && !target.saltCure)
        {
            target.saltCure = true;
            BmMsg(ctx, target.name + " is being salt cured!");
        }
        return true;
    }
    if (c == "UserMakeSubstituteSwitchOut")
    {
        // Shed Tail: half the user's HP becomes a substitute that the next Pokemon inherits (and nothing else).
        BmApplyDamage(ctx, user, user.maxHp / 2, nullptr, nullptr);
        std::fill(std::begin(user.stages), std::end(user.stages), int8(0));
        user.focusEnergy = false;
        user.substitute = std::max(1, user.maxHp / 4);
        BmMsg(ctx, user.name + " shed its tail to create a decoy!");
        ctx.uturn = true;
        ctx.uturnBy = &user;
        ctx.batonPass = true;
        return true;
    }
    if (c == "StartLowerTargetSpeed1EachTurn")
    {
        if (targetUp && damage > 0 && !target.syrupBomb)
        {
            target.syrupBomb = 3;
            BmMsg(ctx, target.name + " got covered in sticky candy syrup!");
        }
        return true;
    }
    if (c == "RaiseUserSpAtkSpDef1CureStatus")
    {
        if (user.status != BmStatus::None)
        {
            user.status = BmStatus::None;
            user.statusTurns = 0;
            BmMsg(ctx, user.name + "'s status returned to normal!");
        }
        return false;
    }
    if (c == "RaiseUserAtkSpd1RemoveHazardsAndSubstitutes")
    {
        for (BmSideState& s : enc.sides)
        {
            s.stealthRock = s.stickyWeb = false;
            s.spikes = s.toxicSpikes = 0;
        }
        user.substitute = target.substitute = 0;
        for (BattlemonBattler* b : enc.actives)
            if (b)
                b->substitute = 0;
        BmMsg(ctx, "Tidying up complete!");
        return false;
    }
    if (c == "RemoveScreensTypeDependsOnUserForm" || c == "IncreasePowerIfSuperEffective" || c == "IncreasePowerInSun"
        || c == "IncreasePowerInElectricTerrain" || c == "RandomlyDoublePower" || c == "PowerHigherWithTargetHPMax100"
        || c == "PowerHigherWithUserTimesHit" || c == "PowerHigherWithFaintedAllies" || c == "TypeDependsOnUserOgerponForm"
        || c == "StruggleRecoil" || c == "HitTenTimes")
        return true; // all done before or during the damage

    // ---- copying
    if (c == "TransformUserIntoTarget")
        return BmTransform(ctx, user, target) || Fail(ctx);
    if (c == "ReplaceMoveThisBattleWithTargetLastMoveUsed" || c == "ReplaceMoveWithTargetLastMoveUsed")
    {
        bool const sketch = c == "ReplaceMoveWithTargetLastMoveUsed";
        int const slot = SlotWithCode(user, c);
        BattlemonMoveDef const* copy = ctx.mgr ? ctx.mgr->GetMove(target.lastMove) : nullptr;
        if (slot < 0 || !copy || Uncopyable(*copy) || Knows(user, copy->internalName) || user.transformed)
            return Fail(ctx);
        if (!sketch && user.movesOrigin.empty())
            user.movesOrigin = user.moves;
        BattlemonSlot& s = user.moves[slot];
        s.def = copy;
        s.maxPp = sketch ? copy->pp : std::min(5, copy->pp);
        s.pp = s.maxPp;
        // A Sketch is for good: write it into the moves it goes back to as well (PersistBattler saves those).
        if (sketch && slot < static_cast<int>(user.movesOrigin.size()))
            user.movesOrigin[slot] = s;
        BmMsg(ctx, user.name + (sketch ? " sketched " : " learned ") + copy->name + "!");
        return true;
    }

    // ---- multi-turn, counting, random
    if (c == "MultiTurnAttackBideThenReturnDoubleDamage" || c == "HitOncePerUserTeamMember"
        || c == "HitThreeTimesPowersUpWithEachHit" || c == "MultiTurnAttackPowersUpEachTurn")
        return true;
    if (c == "RandomlyDamageOrHealTarget")
    {
        if (damage > 0 || move.power > 0)
            return true;
        if (target.hp >= target.maxHp || target.healBlock)
        {
            BmMsg(ctx, target.name + " can't receive the gift!");
            return true;
        }
        target.hp = std::min(target.maxHp, target.hp + std::max(1, target.maxHp / 4));
        BmMsg(ctx, target.name + " regained health!");
        return true;
    }
    if (c == "StealAndUseBeneficialStatusMove")
    {
        user.snatching = true;
        BmMsg(ctx, user.name + " waits for a target to make a move!");
        return true;
    }
    if (c == "TargetUsesItsLastUsedMoveAgain")
    {
        BattlemonMoveDef const* again = ctx.mgr ? ctx.mgr->GetMove(target.lastMove) : nullptr;
        if (!targetUp || !again || Uncopyable(*again) || &target == &user)
            return Fail(ctx);
        BattlemonBattler* victim = nullptr;
        if (target.side != user.side)
            victim = &user;
        else
            for (BattlemonBattler* b : Foes(ctx, target, target))
                victim = victim ? victim : b;
        if (!victim)
            return Fail(ctx);
        BmMsg(ctx, target.name + " followed " + user.name + "'s instructions!");
        BmCallMove(ctx, target, *victim, *again);
        return true;
    }
    if (c == "UseMoveDependingOnEnvironment")
    {
        BattlemonMoveDef const* def = ctx.mgr ? ctx.mgr->GetMove(TerrainMove(enc.terrain)) : nullptr;
        if (!def)
            return Fail(ctx);
        BmMsg(ctx, "Nature Power turned into " + def->name + "!");
        BmCallMove(ctx, user, target, *def);
        return true;
    }
    if (c == "UseRandomMoveFromUserParty")
    {
        // Assist: a move from one of the other team members.
        std::vector<BattlemonMoveDef const*> pool;
        if (std::vector<BattlemonBattler>* team = BmTeam(ctx, user.side))
            for (BattlemonBattler const& m : *team)
                if (&m != &user && m.ownedId != user.ownedId)
                    for (BattlemonSlot const& s : m.moves)
                        if (s.def && !BmCallBanned(s.def->internalName) && !BmIsTwoTurnMove(*s.def))
                            pool.push_back(s.def);
        if (pool.empty())
            return Fail(ctx);
        BmCallMove(ctx, user, target, *pool[urand(0, static_cast<uint32>(pool.size() - 1))]);
        return true;
    }
    if (c == "EffectDependsOnEnvironment")
    {
        // Secret Power's added effect follows the terrain.
        if (!targetUp || damage <= 0)
            return true;
        switch (enc.terrain)
        {
            case BmTerrain::Grassy: BmTryStatus(ctx, target, &user, BmStatus::SLP, true); break;
            case BmTerrain::Misty: BmChangeStage(ctx, target, &user, BmStat::Spa, -1, false); break;
            case BmTerrain::Psychic: BmChangeStage(ctx, target, &user, BmStat::Spe, -1, false); break;
            default: BmTryStatus(ctx, target, &user, BmStatus::PAR, true); break;
        }
        return true;
    }
    if (c == "ParalyzeBurnOrFreezeTarget")
    {
        if (targetUp)
        {
            BmStatus const pick[3] = { BmStatus::PAR, BmStatus::BRN, BmStatus::FRZ };
            BmTryStatus(ctx, target, &user, pick[urand(0, 2)], true);
        }
        return true;
    }
    if (c == "BurnTargetIfTargetStatsRaisedThisTurn")
    {
        if (targetUp && target.statsRaised)
            BmTryStatus(ctx, target, &user, BmStatus::BRN, true);
        return true;
    }

    // ---- rooms and field
    auto flagRoom = [&](bool on) {
        user.magicRoomed = target.magicRoomed = on;
        for (BattlemonBattler* b : enc.actives)
            if (b)
                b->magicRoomed = on;
    };
    if (c == "StartNegateHeldItems")
    {
        enc.magicRoom = enc.magicRoom ? 0 : 5;
        flagRoom(enc.magicRoom > 0);
        BmMsg(ctx, enc.magicRoom ? "It created a bizarre area in which Pokemon's held items lose their effects!"
                                 : "The area returned to normal!");
        return true;
    }
    if (c == "StartSwapAllBattlersBaseDefensiveStats")
    {
        enc.wonderRoom = enc.wonderRoom ? 0 : 5;
        BmMsg(ctx, enc.wonderRoom ? "It created a bizarre area in which Defense and Sp. Def stats are swapped!"
                                  : "Wonder Room wore off, and Defense and Sp. Def stats returned to normal!");
        return true;
    }
    if (c == "NormalMovesBecomeElectric")
    {
        enc.ionDeluge = true;
        BmMsg(ctx, "A deluge of ions showers the battlefield!");
        return true;
    }
    if (c == "TargetMovesBecomeElectric")
    {
        if (!targetUp)
            return Fail(ctx);
        target.electrified = true;
        BmMsg(ctx, target.name + "'s moves have been electrified!");
        return true;
    }
    if (c == "StartPreventCriticalHitsAgainstUserSide")
    {
        if (mine.luckyChant)
            return Fail(ctx);
        mine.luckyChant = 5;
        BmMsg(ctx, "The Lucky Chant shielded the team from critical hits!");
        return true;
    }
    if (c == "SwapSideEffects")
    {
        // Court Change trades hazards, screens and the like, but not Wish or Future Sight.
        BmSideState& a = enc.sides[0];
        BmSideState& b = enc.sides[1];
        std::swap(a.stealthRock, b.stealthRock);
        std::swap(a.stickyWeb, b.stickyWeb);
        std::swap(a.spikes, b.spikes);
        std::swap(a.toxicSpikes, b.toxicSpikes);
        std::swap(a.reflect, b.reflect);
        std::swap(a.lightScreen, b.lightScreen);
        std::swap(a.auroraVeil, b.auroraVeil);
        std::swap(a.tailwind, b.tailwind);
        std::swap(a.mist, b.mist);
        std::swap(a.safeguard, b.safeguard);
        std::swap(a.seaOfFire, b.seaOfFire);
        std::swap(a.rainbow, b.rainbow);
        std::swap(a.swamp, b.swamp);
        std::swap(a.luckyChant, b.luckyChant);
        BmMsg(ctx, user.name + " swapped the battle effects affecting each side of the field!");
        return true;
    }
    if (c == "LowerTargetEvasion1RemoveSideEffects")
    {
        // Defog also clears the target's screens and every hazard; the evasion drop is a stat code.
        theirs.reflect = theirs.lightScreen = theirs.auroraVeil = theirs.safeguard = theirs.mist = 0;
        for (BmSideState& s : enc.sides)
        {
            s.stealthRock = s.stickyWeb = false;
            s.spikes = s.toxicSpikes = 0;
        }
        return false;
    }
    if (IsPledge(move.internalName))
    {
        std::string& waiting = enc.pledge[user.side & 1];
        if (!waiting.empty() && waiting != move.internalName)
        {
            std::string const type = PledgeType(move.internalName, waiting);
            waiting.clear();
            if (type == "FIRE")
            {
                theirs.seaOfFire = 4;
                BmMsg(ctx, "A sea of fire enveloped the opposing team!");
            }
            else if (type == "WATER")
            {
                mine.rainbow = 4;
                BmMsg(ctx, "A rainbow appeared in the sky on the team's side!");
            }
            else if (type == "GRASS")
            {
                theirs.swamp = 4;
                BmMsg(ctx, "A swamp enveloped the opposing team!");
            }
        }
        else
            waiting = move.internalName;
        return true;
    }
    if (c == "UserFaintsHealAndCureReplacement" || c == "UserFaintsHealAndCureReplacementRestorePP")
    {
        bool other = false;
        if (std::vector<BattlemonBattler>* team = BmTeam(ctx, user.side))
            for (BattlemonBattler const& m : *team)
                other = other || (&m != &user && m.ownedId != user.ownedId && Alive(&m));
        else
            other = true;
        if (!other)
            return Fail(ctx);
        mine.healingWish = c == "UserFaintsHealAndCureReplacement" ? 1 : 2;
        user.hp = 0;
        user.fainted = true;
        return true;
    }
    if (c == "UserFaintsLowerTargetAtkSpAtk2")
    {
        // Memento: the stat drops are a stat code; the user goes down either way.
        user.hp = 0;
        user.fainted = true;
        return false;
    }

    // ---- lasting effects on one battler
    if (c == "DisableTargetHealingMoves")
    {
        if (!targetUp || target.healBlock)
            return Fail(ctx);
        target.healBlock = 5;
        BmMsg(ctx, target.name + " was prevented from healing!");
        return true;
    }
    if (c == "StartTargetCannotUseItem")
    {
        if (!targetUp || target.embargo)
            return Fail(ctx);
        target.embargo = 5;
        BmMsg(ctx, target.name + " can't use items anymore!");
        return true;
    }
    if (c == "DisableTargetMovesKnownByUser")
    {
        if (user.imprison)
            return Fail(ctx);
        user.imprison = true;
        BmMsg(ctx, user.name + " sealed any moves its target shares with it!");
        return true;
    }
    if (c == "TargetNextFireMoveDamagesTarget")
    {
        if (!targetUp)
            return Fail(ctx);
        target.powdered = true;
        BmMsg(ctx, target.name + " is covered in powder!");
        return true;
    }
    if (c == "StartNegateTargetEvasionStatStageAndGhostImmunity" || c == "StartNegateTargetEvasionStatStageAndDarkImmunity")
    {
        target.foresight = c == "StartNegateTargetEvasionStatStageAndGhostImmunity" ? 1 : 2;
        BmMsg(ctx, target.name + " was identified!");
        return true;
    }
    if (c == "HitsTargetInSkyGroundsTarget")
    {
        if (!targetUp || damage <= 0)
            return true;
        bool const airborne = BmHasType(target, "FLYING") || BmHasAbility(target, "LEVITATE") || target.magnetRise
            || Hideout(ctx, target) == 's' || target.heldItem == "AIRBALLOON";
        target.smackedDown = true;
        target.magnetRise = 0;
        if (Hideout(ctx, target) == 's')
        {
            target.charging = target.semiInvuln = false;
            target.chargeMove.clear();
        }
        if (airborne)
            BmMsg(ctx, target.name + " fell straight down!");
        return true;
    }
    if (c == "StartTargetAirborneAndAlwaysHitByMoves")
    {
        if (!targetUp || target.smackedDown || target.ingrain)
            return Fail(ctx);
        target.magnetRise = 3;
        BmMsg(ctx, target.name + " was hurled into the air!");
        return true;
    }
    if (c == "DisableTargetSoundMoves")
    {
        if (targetUp && damage > 0)
            target.throatChop = 3;
        return true;
    }
    if (c == "UserLosesFireType" || c == "UserLosesElectricType")
    {
        // Burn Up and Double Shock: the user loses that type for the rest of the battle.
        if (damage <= 0)
            return true;
        std::string const lost = c == "UserLosesFireType" ? "FIRE" : "ELECTRIC";
        std::string t1 = BmType1(user);
        std::string t2 = BmType2(user);
        if (t1 == lost)
        {
            t1 = t2 == lost ? std::string() : t2;
            t2.clear();
        }
        else if (t2 == lost)
            t2.clear();
        SetTypes(user, t1, t2);
        BmMsg(ctx, user.name + (lost == "FIRE" ? " burned itself out!" : " used up all its electricity!"));
        return true;
    }
    if (c == "CurseTargetOrLowerUserSpd1RaiseUserAtkDef1")
    {
        if (!BmHasType(user, "GHOST"))
            return false; // the stat changes are stat codes
        if (!targetUp || target.cursed)
            return Fail(ctx);
        BmApplyDamage(ctx, user, std::max(1, user.maxHp / 2), nullptr, nullptr);
        target.cursed = true;
        BmMsg(ctx, user.name + " cut its own HP and laid a curse on " + target.name + "!");
        return true;
    }
    if (c == "AddGhostTypeToTarget" || c == "AddGrassTypeToTarget")
    {
        std::string const type = c == "AddGhostTypeToTarget" ? "GHOST" : "GRASS";
        if (!targetUp || BmHasType(target, type.c_str()))
            return Fail(ctx);
        target.addedType = type;
        BmMsg(ctx, type + " type was added to " + target.name + "!");
        return true;
    }
    if (c == "SetTargetTypesToWater" || c == "SetTargetTypesToPsychic")
    {
        std::string const type = c == "SetTargetTypesToWater" ? "WATER" : "PSYCHIC";
        if (!targetUp || (BmType1(target) == type && BmType2(target).empty()))
            return Fail(ctx);
        SetTypes(target, type, "");
        BmMsg(ctx, target.name + " transformed into the " + type + " type!");
        return true;
    }
    if (c == "SetUserTypesToUserMoveType")
    {
        std::string const type = !user.moves.empty() && user.moves[0].def ? user.moves[0].def->type : "";
        if (type.empty() || BmHasType(user, type.c_str()))
            return Fail(ctx);
        SetTypes(user, type, "");
        BmMsg(ctx, user.name + "'s type changed to " + type + "!");
        return true;
    }
    if (c == "SetUserTypesToTargetTypes")
    {
        if (!targetUp || BmType1(target).empty())
            return Fail(ctx);
        SetTypes(user, BmType1(target), BmType2(target));
        BmMsg(ctx, user.name + "'s type became the same as " + target.name + "'s!");
        return true;
    }
    if (c == "SetUserTypesBasedOnEnvironment")
    {
        std::string const type = TerrainType(enc.terrain);
        if (BmType1(user) == type && BmType2(user).empty())
            return Fail(ctx);
        SetTypes(user, type, "");
        BmMsg(ctx, user.name + "'s type changed to " + type + "!");
        return true;
    }
    if (c == "NegateTargetAbilityIfTargetActed")
    {
        if (targetUp && damage > 0 && target.actedThisTurn && !target.abilitySuppressed)
        {
            target.abilitySuppressed = true;
            BmMsg(ctx, target.name + "'s ability was suppressed!");
        }
        return true;
    }

    // ---- these add to a stat code, which runs after them
    if (c == "RaiseUserDefense1CurlUpUser")
        user.curled = true;
    if (c == "RaiseUserMainStats1TrapUserInBattle")
    {
        if (user.noRetreat)
            return Fail(ctx);
        user.noRetreat = true;
        user.noEscape = 255;
    }
    if (c == "HealUserByTargetAttackLowerTargetAttack1" && targetUp)
    {
        int32 const heal = static_cast<int32>(target.atk * BmStageMul(target.stages[0]));
        if (user.hp < user.maxHp && !user.healBlock)
        {
            user.hp = std::min(user.maxHp, user.hp + std::max(1, heal));
            BmMsg(ctx, user.name + " restored HP!");
        }
    }
    if (c == "UserConsumeBerryRaiseDefense2")
    {
        if (!BattlemonHeldItems::IsBerryItem(BmHeld(user)))
            return Fail(ctx);
        BmMsg(ctx, user.name + " ate its " + ItemName(ctx, user.heldItem) + "!");
        BmNoteConsumed(user, user.heldItem);
        user.heldItem.clear();
    }
    if (c == "RaiseUserAtkSpAtk1Or2InSun" && !BmWeatherSuppressed(enc, user, target) && enc.weather == BmWeather::Sun)
    {
        BmChangeStage(ctx, user, &user, BmStat::Atk, 2, true);
        BmChangeStage(ctx, user, &user, BmStat::Spa, 2, true);
        return true;
    }
    if (c == "RestoreUserConsumedItem")
    {
        if (!user.heldItem.empty() || user.consumedItem.empty())
            return Fail(ctx);
        user.heldItem = user.consumedItem;
        user.consumedItem.clear();
        BmMsg(ctx, user.name + " found one " + ItemName(ctx, user.heldItem) + "!");
        return true;
    }
    return false;
}

void BmExtraAfterAction(BmCtx& ctx, BattlemonBattler& user, BattlemonMoveDef const& move)
{
    for (size_t i = 0; i < user.moves.size() && i < 8; ++i)
        if (user.moves[i].def && user.moves[i].def->internalName == move.internalName)
            user.usedMoves |= static_cast<uint8>(1u << i);
    if (ctx.enc)
        ctx.enc->lastMoveThisRound = move.internalName;
    std::string const& c = move.functionCode;
    if (c == "MultiTurnAttackPowersUpEachTurn")
    {
        // Rollout and Ice Ball keep rolling for five turns, ending early on a miss.
        if (user.lastMoveFailed || user.fainted || ++user.rollout >= 5)
        {
            user.rollout = 0;
            user.lockedMove.clear();
        }
        else
            user.lockedMove = move.internalName;
    }
    if (c == "MultiTurnAttackPreventSleeping" && user.uproar)
    {
        if (--user.uproar == 0 || user.fainted)
        {
            user.uproar = 0;
            user.lockedMove.clear();
            BmMsg(ctx, user.name + " calmed down.");
        }
        else
            user.lockedMove = move.internalName;
    }
    if (c == "StruggleRecoil" && Alive(&user) && !BmHasAbility(user, "MAGICGUARD"))
    {
        BmApplyDamage(ctx, user, std::max(1, user.maxHp / 4), nullptr, nullptr);
        BmMsg(ctx, user.name + " is damaged by recoil!");
    }
    if (c == "UserFaintsPowersUpInMistyTerrainExplosive" && !user.fainted)
    {
        user.hp = 0;
        user.fainted = true;
        BmMsg(ctx, user.name + " exploded!");
    }
    if (BmHeld(user) == "THROATSPRAY" && BmMoveHasFlag(move, "Sound") && !user.lastMoveFailed && Alive(&user))
    {
        BmNoteConsumed(user, user.heldItem);
        user.heldItem.clear();
        BmMsg(ctx, user.name + "'s Throat Spray raised its Sp. Atk!");
        BmChangeStage(ctx, user, &user, BmStat::Spa, 1, true);
    }
    if (c == "StartSlowerBattlersActFirst" && ctx.enc && ctx.enc->trickRoom && BmHeld(user) == "ROOMSERVICE")
    {
        BmNoteConsumed(user, user.heldItem);
        user.heldItem.clear();
        BmChangeStage(ctx, user, &user, BmStat::Spe, -1, true);
    }
}

void BmExtraEndOfRound(BmCtx& ctx, BattlemonBattler& b, BattlemonBattler& other)
{
    if (b.skyDropped)
    {
        bool carried = other.charging && other.chargeMove == "SKYDROP" && Alive(&other);
        if (ctx.enc)
            for (BattlemonBattler* x : ctx.enc->actives)
                carried = carried || (x && x->charging && x->chargeMove == "SKYDROP" && Alive(x));
        b.skyDropped = carried;
    }
    bool const magic = BmHasAbility(b, "MAGICGUARD");
    BmSideState& side = SideOf(ctx, b);
    if (side.seaOfFire && !BmHasType(b, "FIRE") && !magic && Alive(&b))
    {
        BmApplyDamage(ctx, b, std::max(1, b.maxHp / 8), nullptr, nullptr);
        BmMsg(ctx, b.name + " is hurt by the sea of fire!");
    }
    if (b.saltCure && !magic && Alive(&b))
    {
        int32 const div = BmHasType(b, "WATER") || BmHasType(b, "STEEL") ? 4 : 8;
        BmApplyDamage(ctx, b, std::max(1, b.maxHp / div), nullptr, nullptr);
        BmMsg(ctx, b.name + " is hurt by Salt Cure!");
    }
    if (b.syrupBomb && Alive(&b))
    {
        --b.syrupBomb;
        BmChangeStage(ctx, b, nullptr, BmStat::Spe, -1, false);
    }
    if (b.cursed && !magic && Alive(&b))
    {
        BmApplyDamage(ctx, b, std::max(1, b.maxHp / 4), nullptr, nullptr);
        BmMsg(ctx, b.name + " is afflicted by the curse!");
    }
    std::string const& item = BmHeld(b);
    if (Alive(&b) && b.status == BmStatus::None && (item == "FLAMEORB" || item == "TOXICORB"))
        BmTryStatus(ctx, b, nullptr, item == "FLAMEORB" ? BmStatus::BRN : BmStatus::TOX, true);
    if (Alive(&b) && item == "STICKYBARB" && !magic)
    {
        BmApplyDamage(ctx, b, std::max(1, b.maxHp / 8), nullptr, nullptr);
        BmMsg(ctx, b.name + " is hurt by its Sticky Barb!");
    }
    if (Alive(&b) && item == "MENTALHERB" && (b.infatuated || b.taunt || b.encore || b.torment || b.disable || b.healBlock))
    {
        b.infatuated = b.torment = false;
        b.taunt = b.encore = b.disable = b.healBlock = 0;
        b.disabledMove.clear();
        BmNoteConsumed(b, b.heldItem);
        b.heldItem.clear();
        BmMsg(ctx, b.name + " used its Mental Herb to come back to its senses!");
    }
    if (b.healBlock && --b.healBlock == 0)
        BmMsg(ctx, b.name + "'s Heal Block wore off!");
    if (b.embargo && --b.embargo == 0)
        BmMsg(ctx, b.name + " can use items again!");
    if (b.throatChop)
        --b.throatChop;
    b.powdered = b.electrified = b.snatching = false;
    b.statsRaised = b.statsLowered = false;
}

void BmExtraFieldEndOfRound(BmCtx& ctx, BattlemonBattler& a, BattlemonBattler& b)
{
    BattlemonEncounter& enc = *ctx.enc;
    enc.ionDeluge = false;
    enc.pledge[0].clear();
    enc.pledge[1].clear();
    enc.lastMoveThisRound.clear();
    for (BmSideState& s : enc.sides)
    {
        s.faintedLastRound = s.faintedThisRound;
        s.faintedThisRound = false;
    }
    if (enc.uproar)
        --enc.uproar;
    auto tick = [&](uint8& turns, char const* text) {
        if (turns && --turns == 0)
            BmMsg(ctx, text);
    };
    for (BmSideState& s : enc.sides)
    {
        tick(s.seaOfFire, "The sea of fire disappeared!");
        tick(s.rainbow, "The rainbow disappeared!");
        tick(s.swamp, "The swamp disappeared!");
        tick(s.luckyChant, "The Lucky Chant wore off!");
    }
    tick(enc.wonderRoom, "Wonder Room wore off, and Defense and Sp. Def stats returned to normal!");
    if (enc.magicRoom && --enc.magicRoom == 0)
    {
        BmMsg(ctx, "Magic Room wore off, and held items' effects returned to normal!");
        a.magicRoomed = b.magicRoomed = false;
        for (BattlemonBattler* x : enc.actives)
            if (x)
                x->magicRoomed = false;
    }
}

void BmExtraSwitchIn(BmCtx& ctx, BattlemonBattler& incoming)
{
    if (!ctx.enc)
        return;
    incoming.magicRoomed = ctx.enc->magicRoom > 0;
    BmSideState& side = SideOf(ctx, incoming);
    if (side.healingWish && Alive(&incoming))
    {
        incoming.hp = incoming.maxHp;
        incoming.status = BmStatus::None;
        incoming.statusTurns = 0;
        if (side.healingWish == 2)
            for (BattlemonSlot& s : incoming.moves)
                s.pp = s.maxPp;
        BmMsg(ctx, side.healingWish == 2 ? incoming.name + " became cloaked in mystical moonlight!"
                                         : "The healing wish came true for " + incoming.name + "!");
        side.healingWish = 0;
    }
}

void BmProtectContact(BmCtx& ctx, BattlemonBattler& user, BattlemonBattler& target)
{
    std::string const& shield = target.lastMove;
    if (shield == "SPIKYSHIELD" && !BmHasAbility(user, "MAGICGUARD"))
    {
        BmApplyDamage(ctx, user, std::max(1, user.maxHp / 8), nullptr, nullptr);
        BmMsg(ctx, user.name + " was hurt by the Spiky Shield!");
    }
    else if (shield == "KINGSSHIELD")
        BmChangeStage(ctx, user, &target, BmStat::Atk, -1, false);
    else if (shield == "BANEFULBUNKER")
        BmTryStatus(ctx, user, &target, BmStatus::PSN, true);
    else if (shield == "OBSTRUCT")
        BmChangeStage(ctx, user, &target, BmStat::Def, -2, false);
    else if (shield == "BURNINGBULWARK")
        BmTryStatus(ctx, user, &target, BmStatus::BRN, true);
    else if (shield == "SILKTRAP")
        BmChangeStage(ctx, user, &target, BmStat::Spe, -1, false);
}
