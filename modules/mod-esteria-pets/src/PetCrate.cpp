/*
 * Pet Crates: the item a pet is boxed in (PetBank.cpp does the moving) and what its tooltip tells.
 *
 * Messages (see PetBank.cpp). The number is the crate's item identity, which the client has in the item's link:
 *   ESTPET\tcrate\t<crate> -> crate\t<crate>\t<level>\t<name>\t<creature>\t<family>\t<exotic 0/1>\t<value,...>\t
 *                                <rank,...>\t<percent,...>
 *                             past\t<crate>\t<first owner>\t...    as history in PetHistory.cpp
 *                           | crate\t<crate>    an empty one
 */

#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "EsteriaPets.h"
#include "ObjectMgr.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "WorldSession.h"

void EsteriaPets::SendCrate(Player* player, uint32 crate)
{
    WorldSession* session = player->GetSession();
    session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
        "SELECT a.pet_id, a.level, p.name, p.entry, {}, {} FROM pet_crate c JOIN account_pet a ON a.pet_id = c.pet_id "
        "JOIN character_pet p ON p.id = c.pet_id JOIN pet_history h ON h.pet_id = c.pet_id "
        "LEFT JOIN pet_genes g ON g.pet_id = c.pet_id WHERE c.crate = {}", HISTORY_COLUMNS, GENES_COLUMNS, crate))
        .WithCallback([session, crate](QueryResult result)
        {
            Player* player = session->GetPlayer();
            if (!player)
                return;
            constexpr uint32 history = 4, genes = history + 16; // where their columns begin
            Field* fields = result ? result->Fetch() : nullptr;
            CreatureTemplate const* creature =
                fields ? sObjectMgr->GetCreatureTemplate(fields[3].Get<uint32>()) : nullptr;
            if (!creature)
                return Send(player, "crate\t" + std::to_string(crate));
            CreatureFamilyEntry const* family = sCreatureFamilyStore.LookupEntry(creature->family);
            Send(player, Acore::StringFormat("crate\t{}\t{}\t{}\t{}\t{}\t{}\t{}", crate, fields[1].Get<uint16>(),
                fields[2].Get<std::string>(), creature->Name,
                family ? family->Name[session->GetSessionDbcLocale()] : "", creature->IsExotic() ? 1 : 0,
                GenesText(fields[0].Get<uint32>(), fields + genes)));
            Send(player, "past\t" + std::to_string(crate) + "\t" + HistoryText(fields + history));
        }));
}

// 930294: what a Pet Crate does when used.
class spell_esteria_unbox_pet : public SpellScript
{
    PrepareSpellScript(spell_esteria_unbox_pet);

    void Open()
    {
        Player* player = GetCaster()->ToPlayer();
        if (Item* crate = GetCastItem(); crate && player)
            EsteriaPets::Unbox(player, crate);
    }

    void Register() override
    {
        AfterCast += SpellCastFn(spell_esteria_unbox_pet::Open);
    }
};

void AddSC_esteria_pet_crate()
{
    RegisterSpellScript(spell_esteria_unbox_pet);
}
