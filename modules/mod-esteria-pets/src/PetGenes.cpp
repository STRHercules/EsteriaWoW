/*
 * Taming, individual values and training.
 *
 * Every wild tameable creature has six values from 0 to 31, rolled when someone first studies or tames it and gone when
 * it respawns. A tamed pet keeps them and gains effort from kills, which its owner turns into trained ranks. Together
 * they are at most 15% in one stat, given by two hidden passives. pet_genes holds them.
 *
 * Messages (see PetBank.cpp):
 *   ESTPET\ttrain\t<id>\t<stat> -> genes | err\t<reason>     one rank
 *   ESTPET\tuntrain\t<id>       -> genes | err\t<reason>     all ranks back, for gold
 *   genes\t<id>\t<value,...>\t<rank,...>\t<percent,...>\t<effort>\t<ranks earned>\t<effort for the next>\t<out 0/1>
 */

#include "AllCreatureScript.h"
#include "Chat.h"
#include "DatabaseEnv.h"
#include "EsteriaPets.h"
#include "Formulas.h"
#include "Pet.h"
#include "PetRules.h"
#include "Player.h"
#include "Random.h"
#include "ScriptMgr.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "WorldSession.h"

namespace
{
    using namespace PetRules;

    constexpr char KEY[] = "EsteriaPetGenes";

    // On a pet that is out, where it is what counts until the pet is dismissed, and on wild creatures once rolled.
    struct PetGenes : DataMap::Base
    {
        Genes genes;
    };

    void Keep(Creature* creature, Genes const& genes)
    {
        creature->CustomData.GetDefault<PetGenes>(KEY)->genes = genes;
    }

    Genes& WildGenes(Creature* creature)
    {
        if (!creature->CustomData.Get<PetGenes>(KEY))
        {
            Genes genes;
            genes.values = RollValues(uint64(rand32()) << 32 | rand32());
            Keep(creature, genes);
        }
        return creature->CustomData.Get<PetGenes>(KEY)->genes;
    }

    template <typename Value>
    std::string Joined(Value const& value)
    {
        std::string text;
        for (uint32 stat = 0; stat < STATS; ++stat)
            text += (stat ? "," : "") + std::to_string(uint32(value(stat)));
        return text;
    }

    void Save(uint32 number, Genes const& genes)
    {
        CharacterDatabase.Execute("REPLACE INTO pet_genes (pet_id, health, attack, armor, resistance, speed, recovery, "
            "trained_health, trained_attack, trained_armor, trained_resistance, trained_speed, trained_recovery, "
            "effort) VALUES ({}, {}, {}, {})", number,
            Joined([&](uint32 stat) { return genes.values[stat]; }),
            Joined([&](uint32 stat) { return genes.trained[stat]; }), genes.effort);
    }

    Genes Read(uint32 number, Field* fields)
    {
        Genes genes;
        if (!fields || fields[0].IsNull())
        {
            genes.values = RollValues(number);
            return genes;
        }
        for (uint32 stat = 0; stat < STATS; ++stat)
        {
            genes.values[stat] = std::min<uint8>(BEST_VALUE, fields[stat].Get<uint8>());
            genes.trained[stat] = std::min<uint8>(MAX_RANK, fields[STATS + stat].Get<uint8>());
        }
        genes.effort = fields[2 * STATS].Get<uint32>();
        return genes;
    }

    // Calls use(player, genes) with what the database has.
    template <typename Use>
    void Load(WorldSession* session, uint32 number, Use use)
    {
        session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
            "SELECT {} FROM pet_genes g WHERE g.pet_id = {}", EsteriaPets::GENES_COLUMNS, number))
            .WithCallback([session, number, use](QueryResult result)
            {
                if (Player* player = session->GetPlayer())
                    use(player, Read(number, result ? result->Fetch() : nullptr));
            }));
    }

    using EsteriaPets::Out;

    void ApplyBonuses(Pet* pet, Genes const& genes)
    {
        for (uint32 i = 0; i < std::size(BONUS_SPELLS); ++i)
        {
            SpellInfo const* info = sSpellMgr->GetSpellInfo(BONUS_SPELLS[i]);
            if (!info)
                return;
            int32 amounts[MAX_SPELL_EFFECTS];
            for (uint32 effect = 0; effect < MAX_SPELL_EFFECTS; ++effect)
            {
                uint32 const stat = i * MAX_SPELL_EFFECTS + effect;
                // Resistance is magic damage taken.
                amounts[effect] = int32(Percent(genes, stat)) * (stat == RESISTANCE ? -1 : 1);
            }
            pet->RemoveAurasDueToSpell(info->Id);
            if (Aura* aura = Aura::TryRefreshStackOrCreate(info, MAX_EFFECT_MASK, pet, pet, amounts))
                aura->ApplyForTargets();
        }
    }

    // Gives the pets that are out what they were born with and have learned, unless they have that already.
    void LoadBonuses(Player* player)
    {
        for (Pet* pet : player->GetPets())
        {
            uint32 const number = pet->GetCharmInfo()->GetPetNumber();
            if (pet->getPetType() != HUNTER_PET || !number || pet->CustomData.Get<PetGenes>(KEY))
                continue;
            Load(player->GetSession(), number, [number](Player* player, Genes const& genes)
            {
                Pet* pet = Out(player, number);
                if (!pet || pet->CustomData.Get<PetGenes>(KEY))
                    return;
                Keep(pet, genes);
                ApplyBonuses(pet, genes);
            });
        }
    }

    std::string Text(Genes const& genes)
    {
        return Acore::StringFormat("{}\t{}\t{}", Joined([&](uint32 stat) { return genes.values[stat]; }),
            Joined([&](uint32 stat) { return genes.trained[stat]; }),
            Joined([&](uint32 stat) { return Percent(genes, stat); }));
    }

    void SendGenes(Player* player, uint32 number, Genes const& genes, bool out)
    {
        uint32 const earned = Earned(genes.effort);
        EsteriaPets::Send(player, Acore::StringFormat("genes\t{}\t{}\t{}\t{}\t{}\t{}", number, Text(genes),
            genes.effort, earned,
            earned < MAX_RANKS ? EffortFor(earned + 1) : 0, out ? 1 : 0));
    }

    void GainEffort(Player* player, Pet* pet, Creature* victim)
    {
        PetGenes* kept = pet->CustomData.Get<PetGenes>(KEY);
        if (!kept || !pet->IsAlive()) // not loaded yet, a bot's, or a demon
            return;
        Genes& genes = kept->genes;
        uint32 const before = Earned(genes.effort);
        if (before >= MAX_RANKS)
            return;
        genes.effort += victim->isWorldBoss() || victim->IsDungeonBoss() ? 25 : victim->isElite() ? 3 : 1;
        uint32 const number = pet->GetCharmInfo()->GetPetNumber();
        Save(number, genes);
        if (Earned(genes.effort) > before)
        {
            ChatHandler(player->GetSession()).PSendSysMessage(
                "{} has learned enough to train a stat. Open your Pet Bank.", pet->GetName());
            SendGenes(player, number, genes, true);
        }
    }

    void GainEffort(Player* player, Creature* victim)
    {
        // A pet's kill comes without a creature when it killed a player, and without a player for a creature's totem.
        if (!player || !victim || victim->IsCritter() || victim->GetOwnerGUID() ||
            victim->GetLevel() <= Acore::XP::GetGrayLevel(player->GetLevel()))
            return;
        for (Pet* pet : player->GetPets())
            GainEffort(player, pet, victim);
    }
}

char const* const EsteriaPets::GENES_COLUMNS = "g.health, g.attack, g.armor, g.resistance, g.speed, g.recovery, "
    "g.trained_health, g.trained_attack, g.trained_armor, g.trained_resistance, g.trained_speed, g.trained_recovery, "
    "g.effort";

std::string EsteriaPets::GenesText(uint32 petNumber, Field* fields)
{
    return Text(Read(petNumber, fields));
}

Pet* EsteriaPets::Out(Player* player, uint32 petNumber)
{
    for (Pet* pet : player->GetPets())
        if (pet->getPetType() == HUNTER_PET && pet->GetCharmInfo() &&
            (petNumber ? pet->GetCharmInfo()->GetPetNumber() == petNumber : !pet->IsSecond()))
            return pet;
    return nullptr;
}

void EsteriaPets::SendGenes(Player* player, uint32 petNumber)
{
    if (Pet* pet = Out(player, petNumber))
        if (PetGenes* kept = pet->CustomData.Get<PetGenes>(KEY))
            return ::SendGenes(player, petNumber, kept->genes, true);
    Load(player->GetSession(), petNumber, [petNumber](Player* player, Genes const& genes)
    {
        ::SendGenes(player, petNumber, genes, Out(player, petNumber) != nullptr);
    });
}

void EsteriaPets::Train(Player* player, uint32 petNumber, uint32 stat)
{
    Pet* pet = petNumber ? Out(player, petNumber) : nullptr;
    PetGenes* kept = pet ? pet->CustomData.Get<PetGenes>(KEY) : nullptr;
    if (!kept)
        return Send(player, "err\tYour pet has to be with you to train.");
    if (!CanTrain(kept->genes, stat))
        return Send(player, "err\tYour pet can't train that any further yet.");
    ++kept->genes.trained[stat];
    Save(petNumber, kept->genes);
    ApplyBonuses(pet, kept->genes);
    ::SendGenes(player, petNumber, kept->genes, true);
}

void EsteriaPets::ResetTraining(Player* player, uint32 petNumber)
{
    Pet* pet = petNumber ? Out(player, petNumber) : nullptr;
    PetGenes* kept = pet ? pet->CustomData.Get<PetGenes>(KEY) : nullptr;
    if (!kept)
        return Send(player, "err\tYour pet has to be with you to train.");
    if (!Trained(kept->genes))
        return Send(player, "err\tYour pet has nothing to forget.");
    uint32 const cost = pet->GetLevel() * GOLD;
    if (!player->HasEnoughMoney(cost))
        return Send(player, "err\tYou don't have enough money.");
    player->ModifyMoney(-int32(cost));
    kept->genes.trained = {};
    Save(petNumber, kept->genes);
    ApplyBonuses(pet, kept->genes);
    ::SendGenes(player, petNumber, kept->genes, true);
}

// 930200, 930210 ...: Tame Dragon and the others. spell_hun_tame_beast does the rest of the checks.
class spell_esteria_tame : public SpellScript
{
    PrepareSpellScript(spell_esteria_tame);

    SpellCastResult CheckCast()
    {
        Unit* target = GetExplTargetUnit();
        Creature* creature = target ? target->ToCreature() : nullptr;
        // Dragons and dragonkin are one creature type.
        if (creature && creature->GetCreatureTemplate()->IsTameableKind() &&
            KindOfFamily(creature->GetCreatureTemplate()->family) != KindOfSpell(GetSpellInfo()->Id))
            return SPELL_FAILED_BAD_TARGETS;
        return SPELL_CAST_OK;
    }

    // The core angers the target of Tame Beast alone.
    void Anger()
    {
        Creature* target = GetHitCreature();
        if (target && target->CanHaveThreatList())
            target->AddThreat(GetCaster(), 10.0f);
    }

    void Register() override
    {
        OnCheckCast += SpellCheckCastFn(spell_esteria_tame::CheckCast);
        AfterHit += SpellHitFn(spell_esteria_tame::Anger);
    }
};

// 13481 and 930201, 930211 ...: what the taming ends in. The new pet gets the wild creature's values. The core tames it
// for those without a pet; for everyone else the new one goes into the bank.
class spell_esteria_tame_done : public SpellScript
{
    PrepareSpellScript(spell_esteria_tame_done);

    void Remember(SpellMissInfo /*missInfo*/)
    {
        Creature* target = GetHitCreature();
        Player* player = GetCaster()->ToPlayer();
        if (!target || !player || player->GetSession()->IsBot())
            return;
        PetStable const* stable = player->GetPetStable();
        _intoBank = player->GetPetGUID() || (stable && (stable->CurrentPet || stable->GetUnslottedHunterPet()));
        _entry = target->GetEntry();
        _genes.values = WildGenes(target).values;
    }

    void Inherit()
    {
        if (!_entry)
            return;
        Player* player = GetCaster()->ToPlayer();
        uint32 number = 0;
        if (_intoBank)
        {
            Creature* target = GetHitCreature();
            if (!target || !target->IsAlive() || !player->IsClass(CLASS_HUNTER, CLASS_CONTEXT_PET))
                return;
            std::string const name = target->GetName();
            number = EsteriaPets::TameIntoBank(player, target, GetSpellInfo()->Id);
            if (!number)
                return;
            ChatHandler(player->GetSession()).PSendSysMessage("{} is tamed and waits in your Pet Bank.", name);
        }
        else
        {
            Pet* pet = Out(player, 0);
            if (!pet || pet->GetEntry() != _entry)
                return;
            pet->LoadTemplateImmunities(0); // as when it is called later; the wild creature may have had some
            Keep(pet, _genes);
            ApplyBonuses(pet, _genes);
            number = pet->GetCharmInfo()->GetPetNumber();
        }
        Save(number, _genes);
        EsteriaPets::StartHistory(player, number);
        EsteriaPets::Record(player, _entry);
    }

    void Register() override
    {
        BeforeHit += BeforeSpellHitFn(spell_esteria_tame_done::Remember);
        AfterHit += SpellHitFn(spell_esteria_tame_done::Inherit);
    }

    uint32 _entry = 0;
    bool _intoBank = false;
    Genes _genes;
};

// 1462 and 930202, 930212 ...: Beast Lore and the others show the values and fill the Pet Codex.
class spell_esteria_lore : public SpellScript
{
    PrepareSpellScript(spell_esteria_lore);

    SpellCastResult CheckCast()
    {
        Unit* target = GetExplTargetUnit();
        Creature* creature = target ? target->ToCreature() : nullptr;
        Kind const kind = KindOfSpell(GetSpellInfo()->Id);
        if (kind != BEAST && (!creature || KindOfFamily(creature->GetCreatureTemplate()->family) != kind))
            return SPELL_FAILED_BAD_TARGETS;
        return SPELL_CAST_OK;
    }

    void Study()
    {
        Player* player = GetCaster()->ToPlayer();
        Creature* target = GetHitCreature();
        if (!player || !target || !target->GetCreatureTemplate()->CanBeTamedPet(true))
            return;
        bool const wild = !target->IsPet() && !target->GetOwnerGUID();
        PetGenes* kept = target->CustomData.Get<PetGenes>(KEY);
        if (!wild && !kept)
            return;
        Genes const& genes = wild ? WildGenes(target) : kept->genes;
        ChatHandler(player->GetSession()).PSendSysMessage(
            "{}, of {}: Health {}, Attack {}, Armor {}, Resistance {}, Speed {}, Recovery {}.", target->GetName(),
            BEST_VALUE, genes.values[HEALTH], genes.values[ATTACK], genes.values[ARMOR], genes.values[RESISTANCE],
            genes.values[SPEED], genes.values[RECOVERY]);
        if (wild)
            EsteriaPets::Record(player, target->GetEntry());
    }

    void Register() override
    {
        OnCheckCast += SpellCheckCastFn(spell_esteria_lore::CheckCast);
        AfterHit += SpellHitFn(spell_esteria_lore::Study);
    }
};

class esteria_pet_genes_creaturescript : public AllCreatureScript
{
public:
    esteria_pet_genes_creaturescript() : AllCreatureScript("esteria_pet_genes_creaturescript") { }

    // Spawning and respawning pass here, so nobody can study a creature, wait and tame the same one again.
    void OnCreatureSelectLevel(CreatureTemplate const* cinfo, Creature* creature) override
    {
        if (!creature->IsPet() && cinfo->type_flags & CREATURE_TYPE_FLAG_TAMEABLE)
            creature->CustomData.Erase(KEY);
    }
};

class esteria_pet_genes_playerscript : public PlayerScript
{
public:
    esteria_pet_genes_playerscript() : PlayerScript("esteria_pet_genes_playerscript",
        { PLAYERHOOK_ON_AFTER_GUARDIAN_INIT_STATS_FOR_LEVEL, PLAYERHOOK_ON_CREATURE_KILL,
          PLAYERHOOK_ON_CREATURE_KILLED_BY_PET, PLAYERHOOK_ON_FORGOT_SPELL }) { }

    // Called, tamed, given and starting pets all pass here, some before they are the player's: look a moment later.
    void OnPlayerAfterGuardianInitStatsForLevel(Player* player, Guardian* guardian) override
    {
        if (guardian->IsPet() && guardian->ToPet()->getPetType() == HUNTER_PET && !player->GetSession()->IsBot())
            player->m_Events.AddEventAtOffset([player]()
            {
                player->SummonSecondPet();
                LoadBonuses(player);
                EsteriaPets::TrackHistory(player);
            }, 1ms);
    }

    void OnPlayerCreatureKill(Player* player, Creature* victim) override { GainEffort(player, victim); }

    void OnPlayerCreatureKilledByPet(Player* player, Creature* victim) override { GainEffort(player, victim); }

    // My Build hands out Lore along with Tame but takes back only what it lists itself.
    void OnPlayerForgotSpell(Player* player, uint32 spell) override
    {
        if (Kind const kind = KindOfSpell(spell); kind != BEAST && spell == TAME[kind])
            player->removeSpell(spell + 2, SPEC_MASK_ALL, false);
    }
};

class esteria_pet_genes_worldscript : public WorldScript
{
public:
    esteria_pet_genes_worldscript() : WorldScript("esteria_pet_genes_worldscript", { WORLDHOOK_ON_STARTUP }) { }

    // As for account_pet: a released pet's values must not wait for the next pet with its id.
    void OnStartup() override
    {
        CharacterDatabase.DirectExecute(
            "DELETE g FROM pet_genes g LEFT JOIN character_pet p ON p.id = g.pet_id WHERE p.id IS NULL");
    }
};

void AddSC_esteria_pet_genes()
{
    RegisterSpellScript(spell_esteria_tame);
    RegisterSpellScript(spell_esteria_tame_done);
    RegisterSpellScript(spell_esteria_lore);
    new esteria_pet_genes_creaturescript();
    new esteria_pet_genes_playerscript();
    new esteria_pet_genes_worldscript();
}
