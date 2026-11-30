#include "BattlemonFollower.h"
#include "BattlemonForms.h"
#include "BattlemonMgr.h"
#include "BattlemonSql.h"

#include "DatabaseEnv.h"
#include "Player.h"
#include "StringFormat.h"

#include <mutex>
#include <unordered_map>
#include <vector>

// Form changes outside battle (Party > MORE > FORM, the FORM command): Rotom with the Rotom Catalog, Giratina with the
// Griseous Orb, Shaymin with the Gracidea, the Forces of Nature with the Reveal Glass, Zygarde with the Zygarde Cube,
// Hoopa with the Prison Bottle, Oricorio with nectar (used up), Deoxys and Furfrou freely, and the fusions: Kyurem with
// Reshiram or Zekrom (DNA Splicers), Necrozma with Solgaleo or Lunala (N-Solarizer / N-Lunarizer), Calyrex with
// Glastrier or Spectrier (Reins of Unity). A fused partner leaves the collection (guid 0, characters.battlemon_fusion)
// and comes back when they separate. Each press moves to the next form the trainer can reach, then back to the base.
// The forms fight as themselves: BattlemonForms::STATS gives their types, stats and abilities (FormSpecies).

namespace
{
std::vector<BattlemonForms::Change const*> ChangesOf(uint32 speciesId)
{
    std::vector<BattlemonForms::Change const*> out;
    for (BattlemonForms::Change const& c : BattlemonForms::CHANGES)
        if (c.species == speciesId)
            out.push_back(&c);
    return out;
}
}

BattlemonSpecies const* BattlemonMgr::FormSpecies(uint32 formId, BattlemonSpecies const* base) const
{
    BattlemonForms::Stats const* fs = base ? BattlemonForms::FindStats(formId) : nullptr;
    if (!fs)
        return base;
    static std::mutex lock;
    static std::unordered_map<uint32, BattlemonSpecies> made;
    std::lock_guard<std::mutex> guard(lock);
    auto it = made.find(formId);
    if (it == made.end() || it->second.id != base->id)
    {
        BattlemonSpecies s = *base;
        s.type1 = fs->type1;
        s.type2 = fs->type2;
        s.hp = fs->stats[0];
        s.atk = fs->stats[1];
        s.def = fs->stats[2];
        s.spa = fs->stats[3];
        s.spd = fs->stats[4];
        s.spe = fs->stats[5];
        s.ability1 = fs->ability1;
        s.ability2 = fs->ability2;
        s.hiddenAbility = fs->hidden;
        it = made.insert_or_assign(formId, std::move(s)).first;
    }
    return &it->second; // entries are never erased, so the pointer stays good
}

bool BattlemonMgr::CanChangeForm(uint32 speciesId) const
{
    return ChangesOf(speciesId).size() > 1;
}

void BattlemonMgr::ChangeForm(Player* player, uint32 ownedId)
{
    if (!CanBoxAction(player))
        return;
    uint32 const guid = player->GetGUID().GetCounter();
    BattlemonOwned const row = LoadOwnedById(ownedId);
    if (!row.id || row.guid != guid)
    {
        SendAddon(player, "BM\tMSG\tChoose one of your Pokémon.");
        return;
    }
    std::vector<BattlemonForms::Change const*> const changes = ChangesOf(row.speciesId);
    if (changes.size() < 2)
    {
        SendAddon(player, "BM\tMSG\tThat Pokémon has no other form to take.");
        return;
    }
    size_t at = 0;
    for (size_t i = 0; i < changes.size(); ++i)
        if (changes[i]->formId == row.formId)
            at = i;

    // A fusion first lets its partner go.
    uint32 partner = 0;
    if (QueryResult result = CharacterDatabase.Query("SELECT partner_id FROM battlemon_fusion WHERE owned_id = {}",
                                                     ownedId))
        partner = result->Fetch()[0].Get<uint32>();

    // The next form it can reach: its item in the bag, a partner of the right species in the boxes; the base form
    // always (a fusion separates there).
    BattlemonForms::Change const* next = nullptr;
    uint32 newPartner = 0;
    for (size_t step = 1; step <= changes.size() && !next; ++step)
    {
        BattlemonForms::Change const* c = changes[(at + step) % changes.size()];
        if (*c->item && !BagCount(guid, c->item))
            continue;
        if (c->partner)
        {
            for (BattlemonOwned const& boxed : LoadBoxed(guid))
                if (boxed.speciesId == c->partner && boxed.id != ownedId)
                {
                    newPartner = boxed.id;
                    break;
                }
            if (!newPartner)
                continue;
        }
        next = c;
    }
    if (!next || next->formId == row.formId)
    {
        SendAddon(player, "BM\tMSG\tNothing happened. It needs its key item in your bag (or a partner in your boxes).");
        return;
    }
    BattlemonForm const* form = GetBattlemonForm(next->formId);
    if (!form)
        return;
    if (next->consumes && !BagTake(guid, next->item, 1))
        return;

    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    if (partner)
    {
        trans->Append("UPDATE battlemon_owned SET guid = {}, box = 0 WHERE id = {} AND guid = 0", guid, partner);
        trans->Append("DELETE FROM battlemon_fusion WHERE owned_id = {}", ownedId);
    }
    if (newPartner)
    {
        trans->Append("UPDATE battlemon_owned SET guid = 0 WHERE id = {} AND guid = {}", newPartner, guid);
        trans->Append("INSERT INTO battlemon_fusion (owned_id, partner_id) VALUES ({}, {})", ownedId, newPartner);
    }
    trans->Append("UPDATE battlemon_owned SET form_id = {}, sprite = {} WHERE id = {}", form->id, SqlQuote(form->sprite),
                  ownedId);
    CharacterDatabase.DirectCommitTransaction(trans);

    std::string const was = !row.nickname.empty() ? row.nickname
        : GetBattlemonForm(row.formId) ? GetBattlemonForm(row.formId)->name : "Your Pokémon";
    std::string text = was + " changed into " + form->name + "!";
    if (partner && !newPartner)
        text = was + " separated! Its partner is back in your boxes.";
    else if (newPartner)
        text = was + " fused with its partner and became " + form->name + "!";
    if (sBattlemonFollower->Chosen(player) == ownedId)
        sBattlemonFollower->Choose(player, ownedId); // the follower takes the new look
    SyncCollection(player);
    SendBag(player, guid);
    SendAddon(player, "BM\tMSG\t" + text);
}
