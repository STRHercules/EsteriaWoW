#include "BattlemonBattles.h"
#include "BattlemonBattle.h"
#include "BattlemonDoublesRules.h"
#include "BattlemonMgr.h"

#include "ObjectAccessor.h"
#include "Player.h"
#include "Random.h"
#include "StringFormat.h"
#include "WorldSession.h"

#include <limits>
#include <algorithm>

// Double battles between trainers (a player and an NPC trainer, a playerbot or another player). The rules of the
// moves live in BattlemonDoubles.cpp; this is the duel around them: who is out, what each side has chosen, the order
// the choices are carried out in, replacements, the bots and what the players are told.

namespace Rules = BattlemonDoublesRules;

namespace
{
constexpr int8 Empty = -1;

bool IsBot(Player* player)
{
    return player && player->GetSession() && player->GetSession()->IsBot();
}

std::string TagFor(bool own, uint8 pos)
{
    return std::string(own ? "P" : "E") + (pos == 1 ? "2" : "");
}

char const* FieldWord(BattlemonEncounter const& field)
{
    switch (field.terrain)
    {
        case BmTerrain::Electric: return "Electric Terrain";
        case BmTerrain::Grassy: return "Grassy Terrain";
        case BmTerrain::Misty: return "Misty Terrain";
        case BmTerrain::Psychic: return "Psychic Terrain";
        default: return "";
    }
}
} // namespace

// Points the field's four slots at the battlers that are out.
void BattlemonBattles::BindActives(Duel& duel)
{
    for (uint8 side = 0; side < 2; ++side)
        for (uint8 pos = 0; pos < 2; ++pos)
        {
            int8 const index = duel.slots[side][pos];
            duel.field.actives[side * 2 + pos] = index == Empty ? nullptr : &duel.teams[side][index];
        }
}

void BattlemonBattles::InitDoublesContext(Duel& duel, BmCtx& context)
{
    context.output = [this, &duel](std::string const& text) { Broadcast(duel, "LOG\t" + text); };
    context.animation = [this, &duel, &context, owner = duel.players[0]](bool playerSide, std::string const& moveName)
    {
        uint8 const actor = context.animActor >= 0 ? static_cast<uint8>(context.animActor) : (playerSide ? 0 : 2);
        uint8 const target = context.animTarget >= 0 ? static_cast<uint8>(context.animTarget) : (playerSide ? 2 : 0);
        Animate(owner, actor, target, moveName);
        auto scene = _scenes.find(owner);
        uint64 const until = scene == _scenes.end() ? Now() : scene->second.animationAt;
        for (ObjectGuid participant : duel.players)
            SetPlayback(participant, until);
    };
}

void BattlemonBattles::StartDoubles(Duel& duel)
{
    for (uint8 side = 0; side < 2; ++side)
    {
        duel.slots[side] = {0, 1};
        // A second Pokemon that is down already cannot start: look for the next conscious one.
        for (uint8 pos = 0; pos < 2; ++pos)
            if (duel.teams[side][duel.slots[side][pos]].hp <= 0 || duel.teams[side][duel.slots[side][pos]].fainted)
                duel.slots[side][pos] = Empty;
    }
    BindActives(duel);
    BmCtx context{nullptr, sBattlemonMgr, &duel.field, false};
    context.teams[0] = &duel.teams[0];
    context.teams[1] = &duel.teams[1];
    InitDoublesContext(duel, context);
    Broadcast(duel, "DOUBLES\t1");
    // The fastest Pokemon enters first.
    std::vector<int> order;
    for (int slot = 0; slot < 4; ++slot)
        if (duel.field.actives[slot])
            order.push_back(slot);
    std::sort(order.begin(), order.end(), [&duel](int a, int b)
    {
        return BmOrderSpeed(*duel.field.actives[a], duel.field) > BmOrderSpeed(*duel.field.actives[b], duel.field);
    });
    for (int slot : order)
        BmOnSwitchInDoubles(context, *duel.field.actives[slot]);
    Publish(duel);
}

// How many team members could still be sent in: conscious and not out.
int BattlemonBattles::ReservesDoubles(Duel const& duel, uint8 side) const
{
    int count = 0;
    for (uint8 i = 0; i < duel.teams[side].size(); ++i)
        if (duel.teams[side][i].hp > 0 && !duel.teams[side][i].fainted && duel.slots[side][0] != static_cast<int8>(i)
            && duel.slots[side][1] != static_cast<int8>(i))
            ++count;
    return count;
}

// First team member that could replace someone: conscious and not already out.
int BattlemonBattles::BenchDoubles(Duel const& duel, uint8 side) const
{
    for (uint8 i = 0; i < duel.teams[side].size(); ++i)
    {
        if (duel.teams[side][i].hp <= 0 || duel.teams[side][i].fainted)
            continue;
        if (duel.slots[side][0] == static_cast<int8>(i) || duel.slots[side][1] == static_cast<int8>(i))
            continue;
        return i;
    }
    return -1;
}

void BattlemonBattles::SwitchDoubles(Duel& duel, uint8 side, uint8 pos, uint8 index)
{
    int8 const old = duel.slots[side][pos];
    if (old != Empty)
        BmOnSwitchOut(duel.teams[side][old]);
    duel.slots[side][pos] = static_cast<int8>(index);
    duel.forcedPos[side][pos] = false;
    BindActives(duel);
    BmCtx context{nullptr, sBattlemonMgr, &duel.field, false};
    context.teams[0] = &duel.teams[0];
    context.teams[1] = &duel.teams[1];
    InitDoublesContext(duel, context);
    BattlemonBattler& incoming = duel.teams[side][index];
    Broadcast(duel, "LOG\tGo, " + incoming.name + "!");
    BmOnSwitchInDoubles(context, incoming);
    BmApplyBaton(context, duel.batonPos[side][pos], incoming);
}

bool BattlemonBattles::AllChosenDoubles(Duel const& duel) const
{
    for (uint8 side = 0; side < 2; ++side)
        for (uint8 pos = 0; pos < 2; ++pos)
        {
            int8 const index = duel.slots[side][pos];
            if (index == Empty)
                continue;
            BattlemonBattler const& b = duel.teams[side][index];
            if (b.hp > 0 && !b.fainted && !duel.picks[side][pos].set)
                return false;
        }
    return true;
}

// Whether `side` still has to answer: a replacement, or a move for a Pokemon that is out.
bool BattlemonBattles::OwesDoubles(Duel const& duel, uint8 side) const
{
    bool const anyForced = duel.forcedPos[0][0] || duel.forcedPos[0][1] || duel.forcedPos[1][0] || duel.forcedPos[1][1];
    if (anyForced)
        return duel.forcedPos[side][0] || duel.forcedPos[side][1];
    for (uint8 pos = 0; pos < 2; ++pos)
    {
        int8 const index = duel.slots[side][pos];
        if (index == Empty)
            continue;
        BattlemonBattler const& b = duel.teams[side][index];
        if (b.hp > 0 && !b.fainted && !duel.picks[side][pos].set)
            return true;
    }
    return false;
}

void BattlemonBattles::SubmitDoubles(Player* player, uint32 revision, uint8 pos, DoublesAction action)
{
    auto const it = _byPlayer.find(player->GetGUID());
    if (it == _byPlayer.end())
        return;
    Duel& duel = _duels.at(it->second);
    if (!duel.doubles)
        return;
    SubmitDoublesSide(duel, duel.players[0] == player->GetGUID() ? 0 : 1, revision, pos, action);
}

void BattlemonBattles::SubmitDoublesSide(Duel& duel, uint8 side, uint32 revision, uint8 pos, DoublesAction action)
{
    Player* player = ObjectAccessor::FindPlayer(duel.players[side]);
    if (IsPlaybackBusy(duel.players[0]) || (player && IsPlaybackBusy(player->GetGUID())))
        return;
    if (Now() >= duel.deadline)
    {
        Send(player, "ERROR\tThe turn deadline has passed.");
        return;
    }
    if (!DuelValid(duel))
    {
        Finish(duel.id, -1, "Duelists must remain nearby and outside WoW combat.");
        return;
    }
    if (revision != duel.revision)
    {
        Send(player, "ERROR\tThat turn has already changed. Waiting for the current state.");
        Publish(duel);
        return;
    }
    bool const replacing = duel.forcedPos[0][0] || duel.forcedPos[0][1] || duel.forcedPos[1][0] || duel.forcedPos[1][1];
    if (replacing && (!duel.forcedPos[side][pos] || action.kind != ActionKind::Switch))
    {
        Send(player, "ERROR\tChoose a conscious replacement before the next round.");
        return;
    }
    if (duel.picks[side][pos].set && !replacing)
        return;
    int8 const activeIndex = duel.slots[side][pos];
    auto reservedBySibling = [&](uint8 index) {
        return duel.picks[side][1 - pos].set && duel.picks[side][1 - pos].kind == ActionKind::Switch
            && duel.picks[side][1 - pos].index == index;
    };
    if (action.kind == ActionKind::Switch)
    {
        if (action.index >= duel.teams[side].size() || duel.teams[side][action.index].hp <= 0
            || duel.teams[side][action.index].fainted || duel.slots[side][0] == static_cast<int8>(action.index)
            || duel.slots[side][1] == static_cast<int8>(action.index) || reservedBySibling(action.index))
        {
            Send(player, "ERROR\tThat Pokemon cannot switch in.");
            return;
        }
        // A switch by choice can be blocked by a trap from either foe.
        if (!replacing && activeIndex != Empty)
        {
            BattlemonBattler const& self = duel.teams[side][activeIndex];
            std::vector<BattlemonBattler const*> foes;
            for (uint8 p = 0; p < 2; ++p)
                if (duel.slots[1 - side][p] != Empty)
                    foes.push_back(&duel.teams[1 - side][duel.slots[1 - side][p]]);
            std::string why;
            if (self.hp > 0 && !self.fainted && !BmCanSwitch(self, foes, &why))
            {
                Send(player, "ERROR\t" + why);
                return;
            }
        }
        if (replacing)
        {
            SwitchDoubles(duel, side, pos, action.index);
            // Done once every owed replacement has been made.
            ++duel.revision;
            duel.deadline = Now() + _turnSeconds * 1000;
            duel.botAt = Now() + _botThinkMs;
            Publish(duel);
            return;
        }
    }
    else
    {
        if (activeIndex == Empty || duel.teams[side][activeIndex].hp <= 0 || duel.teams[side][activeIndex].fainted)
            return;
        BattlemonBattler const& active = duel.teams[side][activeIndex];
        if (action.kind == ActionKind::Move)
        {
            if (action.index >= active.moves.size() || !active.moves[action.index].def
                || (!active.charging && !active.mustRecharge && active.lockedMove.empty() && active.moves[action.index].pp <= 0))
            {
                Send(player, "ERROR\tThat move has no PP or is unavailable.");
                return;
            }
            if (!BmMoveAllowed(active, active.moves[action.index]))
            {
                Send(player, "ERROR\tLocked into " + active.choiceMove + " by its Choice item.");
                return;
            }
            // A target the move cannot take (itself with an attack, nobody for a single-target move) is refused.
            Rules::Aim const aim = Rules::AimOf(active.moves[action.index].def->target);
            int const own = side * 2 + pos;
            if (Rules::NeedsTarget(aim) && action.target >= 0 && action.target == own && aim != Rules::Aim::ChosenOrSelf)
            {
                Send(player, "ERROR\tChoose another Pokemon as the target.");
                return;
            }
        }
        else if (action.kind == ActionKind::Struggle)
        {
            if (std::any_of(active.moves.begin(), active.moves.end(), [](BattlemonSlot const& move)
                { return move.def && move.pp > 0; }))
            {
                Send(player, "ERROR\tUse an available move before Struggle.");
                return;
            }
        }
        else if (action.kind == ActionKind::Item)
        {
            // The bag is open against trainers and wild Pokemon, never against another player (as in the games).
            if ((duel.trainer.IsEmpty() && !duel.wild) || side != 0 || !player
                || action.index >= duel.teams[side].size())
            {
                Send(player, "ERROR\tItems can't be used in this battle.");
                return;
            }
            BmCtx check{nullptr, sBattlemonMgr, &duel.field, false};
            BattlemonBattler self = active;
            BattlemonBattler target = duel.teams[side][action.index];
            std::string const why = sBattlemonMgr->BattleItem(player, player->GetGUID().GetCounter(), action.item,
                self, static_cast<int8>(action.index) == activeIndex ? &self : &target, check, false,
                [](std::string const&) {});
            if (!why.empty())
            {
                Send(player, "ERROR\t" + why);
                return;
            }
        }
        else if (action.kind == ActionKind::Ball)
        {
            // One ball a turn, at a wild Pokemon still standing.
            int8 const foeIndex = duel.slots[1][action.target - 2];
            BattlemonItemDef const* ball = sBattlemonMgr->GetItem(action.item);
            if (!duel.wild || side != 0 || !player || foeIndex == Empty || duel.teams[1][foeIndex].hp <= 0)
            {
                Send(player, "ERROR\tThere's nothing to throw a ball at.");
                return;
            }
            if (!ball || ball->battleUse != "OnFoe" || !sBattlemonMgr->BagCount(player->GetGUID().GetCounter(), action.item))
            {
                Send(player, "ERROR\tYou have none of that ball.");
                return;
            }
            if (duel.picks[side][1 - pos].set && duel.picks[side][1 - pos].kind == ActionKind::Ball)
            {
                Send(player, "ERROR\tOnly one ball can be thrown each turn.");
                return;
            }
        }
        else
            return;
    }
    duel.picks[side][pos] = {true, action.kind, action.index, action.target, action.item};
    if (duel.slots[side][pos] != Empty)
        duel.teams[side][duel.slots[side][pos]].megaWanted = action.mega && action.kind == ActionKind::Move
            && player && sBattlemonMgr->HasKeyStone(player->GetGUID().GetCounter());
    Send(player, "WAIT");
    if (AllChosenDoubles(duel))
        ResolveDoubles(duel);
    else
        Publish(duel);
}

void BattlemonBattles::ResolveDoubles(Duel& duel)
{
    BindActives(duel);
    BmCtx context{nullptr, sBattlemonMgr, &duel.field, false};
    context.teams[0] = &duel.teams[0];
    context.teams[1] = &duel.teams[1];
    InitDoublesContext(duel, context);
    BattlemonEncounter& enc = duel.field;
    enc.actNext = enc.actLast = enc.allySwap = -1;

    struct Entry
    {
        int slot;
        Duel::Pick pick;
        Rules::OrderKey key;
    };
    // The same fallback attack the single battles use when a Pokemon has no PP left.
    BattlemonSlot struggle;
    BattlemonMoveDef fallback;
    struggle.def = sBattlemonMgr->GetMove("STRUGGLE");
    if (!struggle.def)
    {
        fallback.internalName = "STRUGGLE";
        fallback.name = "Struggle";
        fallback.type = "NORMAL";
        fallback.category = "Physical";
        fallback.power = 50;
        fallback.accuracy = 100;
        fallback.target = "NearOther";
        fallback.functionCode = "RecoilQuarterOfDamageDealt";
        struggle.def = &fallback;
    }
    struggle.pp = struggle.maxPp = 1;

    std::vector<Entry> entries;
    for (uint8 side = 0; side < 2; ++side)
        for (uint8 pos = 0; pos < 2; ++pos)
        {
            Duel::Pick const& pick = duel.picks[side][pos];
            int const slot = side * 2 + pos;
            if (!pick.set || !enc.actives[slot] || enc.actives[slot]->fainted || enc.actives[slot]->hp <= 0)
                continue;
            BattlemonBattler& actor = *enc.actives[slot];
            BattlemonSlot* move = pick.kind == ActionKind::Move ? &actor.moves[pick.index]
                : pick.kind == ActionKind::Struggle ? &struggle : nullptr;
            BmRoundStart(context, actor, move ? move->def : nullptr);
            entries.push_back({slot, pick, BmDoublesKey(context, slot, move)});
        }
    std::sort(entries.begin(), entries.end(), [](Entry const& a, Entry const& b) { return Rules::Before(a.key, b.key); });

    std::array<bool, 2> uturned = {};
    std::array<std::array<bool, 2>, 2> wantsSwitch = {};
    for (size_t i = 0; i < entries.size(); ++i)
    {
        Entry const entry = entries[i];
        uint8 const side = static_cast<uint8>(entry.slot / 2);
        uint8 const pos = static_cast<uint8>(entry.slot % 2);
        if (entry.pick.kind == ActionKind::Switch)
        {
            SwitchDoubles(duel, side, pos, entry.pick.index);
            continue;
        }
        if (entry.pick.kind == ActionKind::Item || entry.pick.kind == ActionKind::Ball)
        {
            Player* user = ObjectAccessor::FindPlayer(duel.players[side]);
            BattlemonBattler* out = enc.actives[entry.slot];
            uint32 const owner = user ? user->GetGUID().GetCounter() : 0;
            if (user && out && entry.pick.kind == ActionKind::Item && entry.pick.index < duel.teams[side].size())
            {
                std::string const why = sBattlemonMgr->BattleItem(user, owner, entry.pick.item, *out,
                    &duel.teams[side][entry.pick.index], context, true, context.output);
                if (!why.empty())
                    Broadcast(duel, "LOG\t" + why); // the bag changed since it was chosen
            }
            int8 const foeIndex = entry.pick.kind == ActionKind::Ball ? duel.slots[1][entry.pick.target - 2] : Empty;
            if (user && foeIndex != Empty && duel.teams[1][foeIndex].hp > 0)
            {
                BattlemonBattler& foe = duel.teams[1][foeIndex];
                bool caught = false;
                std::string why;
                if (!sBattlemonMgr->ThrowAt(user, owner, entry.pick.item, foe,
                        sBattlemonMgr->StandingCatchOdds(foe, entry.pick.item,
                            sBattlemonMgr->MakeBallContext(user, duel.revision > 0 ? duel.revision - 1 : 0, false, out)),
                        caught, why, context.output,
                        [this, &duel](uint32 ms) { HoldPlayback(duel, ms); }))
                    Broadcast(duel, "LOG\t" + why);
                else if (caught)
                {
                    // It leaves the field; the wild side has no reserves, so its place empties after the round.
                    foe.caught = true;
                    foe.hp = 0;
                    foe.fainted = true;
                }
            }
            continue; // the new HP and the emptied place go out with the end-of-round Publish
        }
        BattlemonBattler* actor = enc.actives[entry.slot];
        if (!actor || actor->fainted || actor->hp <= 0)
            continue;
        BattlemonSlot* move = entry.pick.kind == ActionKind::Move ? &actor->moves[entry.pick.index] : &struggle;
        context.uturn = false;
        context.dragged = nullptr;
        context.batonPass = false;
        BmDoublesRunMove(context, entry.slot, move, entry.pick.target);
        if (context.uturn && actor->hp > 0)
        {
            wantsSwitch[side][pos] = true;
            if (context.batonPass)
                duel.batonPos[side][pos] = BmCaptureBaton(*actor);
        }
        // Roar, Dragon Tail and friends: the target is replaced by a random reserve at once and loses its action.
        if (context.dragged && context.dragged->hp > 0 && !context.dragged->fainted)
        {
            for (uint8 s = 0; s < 2; ++s)
                for (uint8 p = 0; p < 2; ++p)
                {
                    int8 const index = duel.slots[s][p];
                    if (index == Empty || &duel.teams[s][index] != context.dragged)
                        continue;
                    std::vector<uint8> bench;
                    for (uint8 i = 0; i < duel.teams[s].size(); ++i)
                        if (duel.teams[s][i].hp > 0 && !duel.teams[s][i].fainted && duel.slots[s][0] != static_cast<int8>(i)
                            && duel.slots[s][1] != static_cast<int8>(i))
                            bench.push_back(i);
                    if (bench.empty())
                    {
                        if (move->def && move->def->power <= 0)
                            Broadcast(duel, "LOG\tBut it failed!");
                        continue;
                    }
                    Broadcast(duel, "LOG\t" + context.dragged->name + " was dragged out!");
                    SwitchDoubles(duel, s, p, bench[urand(0, static_cast<uint32>(bench.size() - 1))]);
                    // Its pending action belonged to the Pokemon that left.
                    for (size_t j = i + 1; j < entries.size(); ++j)
                        if (entries[j].slot == s * 2 + p)
                        {
                            entries.erase(entries.begin() + static_cast<long>(j));
                            break;
                        }
                }
            context.dragged = nullptr;
        }

        // After You and Quash change who goes next; Ally Switch trades two battlers' places.
        if (enc.actNext >= 0 || enc.actLast >= 0)
        {
            int const slot = enc.actNext >= 0 ? enc.actNext : enc.actLast;
            for (size_t j = i + 1; j < entries.size(); ++j)
                if (entries[j].slot == slot)
                {
                    Entry moved = entries[j];
                    entries.erase(entries.begin() + static_cast<long>(j));
                    entries.insert(enc.actNext >= 0 ? entries.begin() + static_cast<long>(i) + 1 : entries.end(), moved);
                    break;
                }
            enc.actNext = enc.actLast = -1;
        }
        if (enc.allySwap >= 0)
        {
            uint8 const swapSide = static_cast<uint8>(enc.allySwap / 2);
            std::swap(duel.slots[swapSide][0], duel.slots[swapSide][1]);
            std::swap(wantsSwitch[swapSide][0], wantsSwitch[swapSide][1]);
            BindActives(duel);
            for (size_t j = i + 1; j < entries.size(); ++j)
                if (entries[j].slot / 2 == swapSide)
                    entries[j].slot ^= 1; // each pending choice follows its Pokemon
            enc.allySwap = -1;
        }
    }
    (void)uturned;

    BmDoublesEndOfRound(context);
    BindActives(duel);
    // A Pokemon that used U-turn or Volt Switch gets to pick who replaces it, while reserves last: two
    // switchers and one reserve leave the second one in place.
    for (uint8 side = 0; side < 2; ++side)
    {
        int reserves = ReservesDoubles(duel, side);
        for (uint8 pos = 0; pos < 2; ++pos)
        {
            if (wantsSwitch[side][pos] && duel.slots[side][pos] != Empty && !duel.forcedPos[side][pos] && reserves > 0)
            {
                duel.forcedPos[side][pos] = true;
                --reserves;
            }
            else if (!duel.forcedPos[side][pos])
                duel.batonPos[side][pos] = BmBatonState(); // nobody to pass to; it must not reach a later switch-in
        }
    }
    AfterTurnDoubles(duel);
}

// After the round: fainted Pokemon need replacing (or leave their place empty), and a side with nobody left loses.
void BattlemonBattles::AfterTurnDoubles(Duel& duel)
{
    std::array<bool, 2> defeated = {};
    for (uint8 side = 0; side < 2; ++side)
    {
        // Reserves that could still be sent in, one per fainted position at most; a U-turner already owed one has
        // claimed its reserve.
        int available = ReservesDoubles(duel, side);
        for (uint8 pos = 0; pos < 2; ++pos)
            if (duel.forcedPos[side][pos])
                --available;
        for (uint8 pos = 0; pos < 2; ++pos)
        {
            int8 const index = duel.slots[side][pos];
            if (index == Empty)
                continue;
            BattlemonBattler& b = duel.teams[side][index];
            if (b.hp > 0 && !b.fainted)
                continue;
            b.fainted = true;
            if (duel.forcedPos[side][pos])
                continue;
            if (available > 0)
            {
                duel.forcedPos[side][pos] = true;
                --available;
            }
            else
                duel.slots[side][pos] = Empty;
        }
        bool anyLeft = duel.forcedPos[side][0] || duel.forcedPos[side][1];
        for (uint8 pos = 0; pos < 2; ++pos)
            if (duel.slots[side][pos] != Empty && duel.teams[side][duel.slots[side][pos]].hp > 0)
                anyLeft = true;
        defeated[side] = !anyLeft;
    }
    BindActives(duel);
    if (defeated[0] || defeated[1])
    {
        Publish(duel);
        Finish(duel.id, defeated[0] && defeated[1] ? -1 : (defeated[0] ? 1 : 0), "Battle finished.");
        return;
    }
    duel.picks = {};
    ++duel.revision;
    uint64 const ready = std::max(Now(), PlaybackAt(duel.players[0]));
    duel.deadline = ready + _turnSeconds * 1000;
    duel.botAt = ready + _botThinkMs;
    Publish(duel);
}

void BattlemonBattles::PublishDoubles(Duel& duel)
{
    BindActives(duel);
    for (uint8 side = 0; side < 2; ++side)
    {
        Player* player = ObjectAccessor::FindPlayer(duel.players[side]);
        if (!player || IsBot(player))
            continue;
        for (uint8 relative = 0; relative < 2; ++relative)
        {
            uint8 const index = relative == 0 ? side : 1 - side;
            for (uint8 pos = 0; pos < 2; ++pos)
            {
                std::string const tag = TagFor(relative == 0, pos);
                int8 const at = duel.slots[index][pos];
                if (at == Empty)
                {
                    Send(player, "EMPTY\t" + tag);
                    continue;
                }
                BattlemonBattler const& active = duel.teams[index][at];
                std::string const encoded = sBattlemonMgr->FormatBattlerState(active, relative == 0 ? 'P' : 'E');
                Send(player, tag + encoded.substr(4)); // "BM\t" + "P" + rest: swap the single-letter tag for ours
                Send(player, "AIL\t" + tag + "\t" + BmStatusCode(active.status));
            }
        }
        Send(player, "TEAMCLEAR");
        for (uint8 i = 0; i < duel.teams[side].size(); ++i)
        {
            BattlemonBattler const& battler = duel.teams[side][i];
            int flag = 0;
            for (uint8 pos = 0; pos < 2; ++pos)
                if (duel.slots[side][pos] == static_cast<int8>(i))
                    flag = pos + 1;
            Send(player, Acore::StringFormat("TEAM\t{}\t{}\t{}\t{}\t{}\t{}", i + 1, battler.name, battler.level, battler.hp,
                                             battler.maxHp, flag));
        }
        // How each of the player's Pokemon's moves is aimed, so the addon knows when to ask for a target:
        // T pick a battler, S a battler or itself, A the ally, N nothing to pick.
        for (uint8 pos = 0; pos < 2; ++pos)
        {
            int8 const at = duel.slots[side][pos];
            if (at == Empty)
                continue;
            std::string line = Acore::StringFormat("MTGT\t{}", pos + 1);
            for (BattlemonSlot const& move : duel.teams[side][at].moves)
            {
                Rules::Aim const aim = move.def ? Rules::AimOf(move.def->target) : Rules::Aim::Field;
                line += aim == Rules::Aim::Chosen ? "\tT" : aim == Rules::Aim::ChosenOrSelf ? "\tS"
                    : aim == Rules::Aim::Ally ? "\tA" : "\tN";
            }
            Send(player, line);
        }
        Send(player, "WEATHER\t" + BmWeatherCode(duel.field.weather));
        std::string field = FieldWord(duel.field);
        if (duel.field.trickRoom)
            field += field.empty() ? "Trick Room" : ", Trick Room";
        if (duel.field.gravity)
            field += field.empty() ? "Gravity" : ", Gravity";
        Send(player, "FIELD\t" + field);
        uint64 const ready = std::max(Now(), PlaybackAt(player->GetGUID()));
        uint64 const remaining = duel.deadline > ready ? (duel.deadline - ready + 999) / 1000 : 0;
        bool const anyForced = duel.forcedPos[0][0] || duel.forcedPos[0][1] || duel.forcedPos[1][0] || duel.forcedPos[1][1];
        bool const mineForced = duel.forcedPos[side][0] || duel.forcedPos[side][1];
        unsigned need = 0;
        std::string phase = "WAIT";
        if (mineForced)
        {
            phase = "SWITCH";
            need = (duel.forcedPos[side][0] ? 1u : 0u) | (duel.forcedPos[side][1] ? 2u : 0u);
        }
        else if (!anyForced)
            for (uint8 pos = 0; pos < 2; ++pos)
            {
                int8 const at = duel.slots[side][pos];
                if (at != Empty && duel.teams[side][at].hp > 0 && !duel.teams[side][at].fainted && !duel.picks[side][pos].set)
                    need |= 1u << pos;
            }
        if (phase != "SWITCH")
            phase = need ? "CHOOSE" : "WAIT";
        Send(player, Acore::StringFormat("NEED\t{}", need));
        Send(player, Acore::StringFormat("TURN\t{}\t{}\t{}", duel.revision, phase, remaining));
    }
    if (Player* owner = ObjectAccessor::FindPlayer(duel.players[0]))
    {
        std::array<BattlemonBattler const*, SceneActors> shown = {};
        for (int slot = 0; slot < 4; ++slot)
            shown[slot] = duel.field.actives[slot];
        ShowSceneN(owner, shown, SceneLayout::Doubles);
    }
}

void BattlemonBattles::BotChooseDoubles(Duel& duel, uint8 side)
{
    if (!duel.bots[side])
        return;
    Player* bot = ObjectAccessor::FindPlayer(duel.players[side]);
    if (!bot && !duel.sim && !duel.wild && (side != 1 || duel.trainer.IsEmpty()))
        return;
    for (uint8 pos = 0; pos < 2; ++pos)
    {
        auto it = _duels.find(duel.id);
        if (it == _duels.end())
            return;
        if (duel.forcedPos[side][pos])
        {
            int const replacement = BenchDoubles(duel, side);
            if (replacement >= 0)
                SubmitDoublesSide(duel, side, duel.revision, pos, {ActionKind::Switch, static_cast<uint8>(replacement), -1});
            continue;
        }
        if (duel.forcedPos[0][0] || duel.forcedPos[0][1] || duel.forcedPos[1][0] || duel.forcedPos[1][1])
            continue;
        int8 const at = duel.slots[side][pos];
        if (at == Empty || duel.picks[side][pos].set)
            continue;
        BattlemonBattler const& actor = duel.teams[side][at];
        if (actor.hp <= 0 || actor.fainted)
            continue;
        int bestMove = -1;
        int bestTarget = -1;
        // A spread move that hurts the partner more than the foes scores below zero, and may be the only move a
        // Choice item allows; it must still win over Struggle, which is refused while a move is usable.
        float bestScore = std::numeric_limits<float>::lowest();
        for (uint8 i = 0; i < actor.moves.size(); ++i)
        {
            BattlemonSlot const& slot = actor.moves[i];
            if (!slot.def || (slot.pp <= 0 && !actor.charging && !actor.mustRecharge)
                || !BmMoveAllowed(actor, slot))
                continue;
            BattlemonMoveDef const& move = *slot.def;
            Rules::Aim const aim = Rules::AimOf(move.target);
            auto damageScore = [&](BattlemonBattler const& target) {
                float const effect = sBattlemonMgr->TypeChartMul(move.type, BmType1(target))
                    * (BmType2(target).empty() ? 1.0f : sBattlemonMgr->TypeChartMul(move.type, BmType2(target)));
                float score = std::max(0, move.power) * effect * (BmHasType(actor, move.type.c_str()) ? 1.5f : 1.0f);
                // Finishing a Pokemon off is worth more than chipping a healthy one.
                if (target.hp < target.maxHp / 3)
                    score *= 1.25f;
                return score * (move.accuracy <= 0 ? 1.0f : move.accuracy / 100.0f);
            };
            // Candidate (target slot, score) pairs for this move.
            std::vector<std::pair<int, float>> options;
            int const own = side * 2 + pos;
            int const foeSide = 1 - side;
            if (aim == Rules::Aim::Chosen)
            {
                for (uint8 q = 0; q < 2; ++q)
                    if (duel.slots[foeSide][q] != Empty && duel.teams[foeSide][duel.slots[foeSide][q]].hp > 0)
                        options.push_back({foeSide * 2 + q, move.power ? damageScore(duel.teams[foeSide][duel.slots[foeSide][q]])
                            : (duel.teams[foeSide][duel.slots[foeSide][q]].status == BmStatus::None ? 25.0f : 5.0f)});
            }
            else if (aim == Rules::Aim::AllFoes || aim == Rules::Aim::AllOthers)
            {
                float total = 0.0f;
                for (uint8 q = 0; q < 2; ++q)
                    if (duel.slots[foeSide][q] != Empty && duel.teams[foeSide][duel.slots[foeSide][q]].hp > 0)
                        total += damageScore(duel.teams[foeSide][duel.slots[foeSide][q]]) * 0.75f;
                if (aim == Rules::Aim::AllOthers)
                    if (int8 const mate = duel.slots[side][1 - pos]; mate != Empty && duel.teams[side][mate].hp > 0)
                        total -= damageScore(duel.teams[side][mate]) * 0.75f;
                options.push_back({-1, move.power ? total : 20.0f});
            }
            else if (aim == Rules::Aim::Ally || aim == Rules::Aim::ChosenOrSelf)
            {
                // Support moves: only worth using on a hurt ally.
                int8 const mate = duel.slots[side][1 - pos];
                float const need = mate != Empty ? 1.0f - static_cast<float>(duel.teams[side][mate].hp) / std::max(1, duel.teams[side][mate].maxHp) : 0.0f;
                options.push_back({aim == Rules::Aim::Ally && mate != Empty ? side * 2 + (1 - pos) : own, 10.0f + 40.0f * need});
            }
            else
            {
                float score = move.power ? damageScore(duel.teams[foeSide][0 <= duel.slots[foeSide][0] ? duel.slots[foeSide][0]
                    : std::max<int8>(0, duel.slots[foeSide][1])]) : 22.0f;
                if (actor.hp < actor.maxHp / 2 && move.functionCode.find("HealUser") != std::string::npos)
                    score += 60.0f;
                options.push_back({-1, score});
            }
            for (auto const& option : options)
            {
                float score = option.second + frand(0.0f, 12.0f);
                if (score > bestScore)
                {
                    bestScore = score;
                    bestMove = i;
                    bestTarget = option.first;
                }
            }
        }
        if (bestMove < 0)
            SubmitDoublesSide(duel, side, duel.revision, pos, {ActionKind::Struggle, 0, -1});
        else
            SubmitDoublesSide(duel, side, duel.revision, pos, {ActionKind::Move, static_cast<uint8>(bestMove), static_cast<int8>(bestTarget)});
        if (_duels.find(duel.id) == _duels.end())
            return;
    }
}
