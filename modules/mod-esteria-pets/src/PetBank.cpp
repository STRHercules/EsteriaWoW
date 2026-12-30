/*
 * Account pet bank: any number of tamed pets, shared by every character of an account and reachable from anywhere.
 *
 * A banked pet stays in character_pet under the same id, with owner 0 and slot PET_SAVE_IN_ACCOUNT_BANK, so no
 * character's saving, stable or deletion can touch it. account_pet says whose it is and the level it has reached.
 *
 * The EsteriaPets addon talks over addon whispers to self:
 *   ESTPET\tlist        -> list, one pet\t... each (see SendPet), done
 *   ESTPET\tstore\t<id> -> the list again | err\t<reason>
 *   ESTPET\ttake\t<id>  -> the list again | err\t<reason>
 *   ESTPET\tpair\t<id>  -> the list again | err\t<reason>; takes it out as the second pet, beside the first
 *   ESTPET\torder\t<attack|follow|stay|passive|defensive|aggressive or nothing> -> order\t<its stance now>;
 *                          an order for the second pet alone
 *   ESTPET\tsheet\t<id> -> sheet\t<id>\t<spell,...> and genes\t... (PetGenes.cpp)
 * PetGenes.cpp and PetCodex.cpp add theirs; all of them arrive in HandleRequest.
 */

#include "Chat.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "EsteriaPets.h"
#include "ObjectMgr.h"
#include "Pet.h"
#include "PetBankRules.h"
#include "PetRules.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "StringConvert.h"
#include "Tokenize.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <unordered_map>
#include <vector>

constexpr char PREFIX[] = "ESTPET\t";

void EsteriaPets::Send(Player* player, std::string const& body)
{
    WorldPacket data;
    ChatHandler::BuildChatPacket(data, CHAT_MSG_WHISPER, LANG_ADDON, player, player, PREFIX + body);
    player->GetSession()->SendPacket(&data);
}

void EsteriaPets::DescribeCreature(Player* player, uint32 entry)
{
    WorldPacket query(CMSG_CREATURE_QUERY, 4 + 8);
    query << entry << ObjectGuid::Empty;
    player->GetSession()->HandleCreatureQueryOpcode(query);
}

namespace
{
    using EsteriaPets::Send;
    using PetInfo = PetStable::PetInfo;
    using PetBankRules::Progress;

    constexpr uint32 CALL_PET = 883;
    constexpr std::size_t CHUNK = 180; // keeps each reply inside the client's 255 byte addon message

    struct AccountPets
    {
        std::map<uint32, PetInfo> banked;               // pet number -> pet, at the level it has reached
        std::unordered_map<uint32, Progress> reached;   // pets out of the bank that have been in it
    };

    // Loaded when an account first opens the bank and right from then on, since every change goes through here.
    // Requests run on the world thread but query callbacks can run on map threads, hence the lock.
    std::mutex lock;
    std::unordered_map<uint32, AccountPets> accounts;

    void Error(Player* player, std::string const& reason)
    {
        Send(player, "err\t" + reason);
    }

    // Calls visit(pet, place) for each tamed pet this character has: A active or dismissed, P second, S in the stable.
    template <typename Visitor>
    void ForEachOwn(Player* player, Visitor const& visit)
    {
        PetStable const* stable = player->GetPetStable();
        if (!stable)
            return;
        if (stable->CurrentPet && stable->CurrentPet->Type == HUNTER_PET)
        {
            PetInfo info = *stable->CurrentPet;
            Pet* pet = player->GetPet();
            if (pet && pet->GetCharmInfo()->GetPetNumber() == info.PetNumber)
                pet->FillPetInfo(&info);
            visit(info, 'A');
        }
        for (PetInfo const& pet : stable->UnslottedPets)
            if (pet.Type == HUNTER_PET)
                visit(pet, 'A');
        if (stable->SecondPet)
        {
            PetInfo info = *stable->SecondPet;
            if (Pet* pet = player->GetSecondPet())
                pet->FillPetInfo(&info);
            visit(info, 'P');
        }
        for (Optional<PetInfo> const& pet : stable->StabledPets)
            if (pet && pet->Type == HUNTER_PET)
                visit(*pet, 'S');
    }

    // pet  number  place  entry  level  reached level  experience %  happiness 1-3  alive  exotic  talent tree  family
    //      species  name
    void SendPet(Player* player, PetInfo const& pet, char place, uint8 reachedLevel)
    {
        CreatureTemplate const* creature = sObjectMgr->GetCreatureTemplate(pet.CreatureId);
        if (!creature)
            return;
        CreatureFamilyEntry const* family = sCreatureFamilyStore.LookupEntry(creature->family);
        float needed = sObjectMgr->GetXPForLevel(pet.Level) * sWorld->getRate(RATE_XP_PET_NEXT_LEVEL);
        uint32 percent = needed > 0.0f ? std::min<uint32>(99, uint32(pet.Experience * 100.0f / needed)) : 0;
        uint32 happiness = std::min<uint32>(3, pet.Happiness / HAPPINESS_LEVEL_SIZE + 1);
        Send(player, Acore::StringFormat("pet\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", pet.PetNumber,
            place, pet.CreatureId, pet.Level, std::max(reachedLevel, pet.Level), percent, happiness, pet.Health ? 1 : 0,
            creature->IsExotic() ? 1 : 0, family ? family->petTalentType : -1,
            family ? family->Name[player->GetSession()->GetSessionDbcLocale()] : "", creature->Name, pet.Name));
    }

    void SendList(Player* player, AccountPets const& pets)
    {
        Send(player, "list");
        ForEachOwn(player, [&](PetInfo const& pet, char place)
        {
            auto reached = pets.reached.find(pet.PetNumber);
            SendPet(player, pet, place, reached == pets.reached.end() ? pet.Level : reached->second.level);
        });
        for (auto const& [number, pet] : pets.banked)
            SendPet(player, pet, 'B', pet.Level);
        Send(player, "done");
    }

    AccountPets ReadAccount(QueryResult result)
    {
        AccountPets pets;
        if (!result)
            return pets;
        do
        {
            Field* fields = result->Fetch();
            uint32 number = fields[0].Get<uint32>();
            Progress reached{ uint8(fields[1].Get<uint16>()), fields[2].Get<uint32>() };
            if (fields[3].Get<uint32>())
            {
                pets.reached[number] = reached;
                continue;
            }
            PetInfo& pet = pets.banked[number];
            pet.PetNumber = number;
            pet.Level = reached.level;
            pet.Experience = reached.experience;
            pet.CreatureId = fields[4].Get<uint32>();
            pet.DisplayId = fields[5].Get<uint32>();
            pet.ReactState = ReactStates(fields[6].Get<uint8>());
            pet.Name = fields[7].Get<std::string>();
            pet.WasRenamed = fields[8].Get<bool>();
            pet.Health = fields[9].Get<uint32>();
            pet.Mana = fields[10].Get<uint32>();
            pet.Happiness = fields[11].Get<uint32>();
            pet.ActionBar = fields[12].Get<std::string>();
            pet.LastSaveTime = fields[13].Get<uint32>();
            pet.CreatedBySpellId = fields[14].Get<uint32>();
            pet.Type = HUNTER_PET;
        } while (result->NextRow());
        return pets;
    }

    void LoadAndSendList(Player* player)
    {
        WorldSession* session = player->GetSession();
        uint32 account = session->GetAccountId();
        session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
            "SELECT a.pet_id, a.level, a.experience, p.owner, p.entry, p.modelid, p.Reactstate, p.name, p.renamed, "
            "p.curhealth, p.curmana, p.curhappiness, p.abdata, p.savetime, p.CreatedBySpell "
            "FROM account_pet a JOIN character_pet p ON p.id = a.pet_id WHERE a.account = {}", account))
            .WithCallback([session, account](QueryResult result)
            {
                std::lock_guard<std::mutex> guard(lock);
                // A second request may have been answered, and pets moved, while this one was waiting.
                auto pets = accounts.find(account);
                if (pets == accounts.end())
                    pets = accounts.emplace(account, ReadAccount(result)).first;
                if (Player* player = session->GetPlayer())
                    SendList(player, pets->second);
            }));
    }

    // The bank works anywhere, but not where swapping pets would be an advantage or the pet can't be moved safely.
    char const* Refusal(Player* player)
    {
        if (!player->IsAlive())
            return "You can't do that while dead.";
        if (player->IsInCombat())
            return "You can't do that in combat.";
        if (player->InBattleground())
            return "You can't do that in a battleground or arena.";
        if (player->IsInFlight() || player->IsBeingTeleported() || player->GetCharmGUID())
            return "You can't do that right now.";
        return nullptr;
    }

    bool Store(Player* player, AccountPets& pets, uint32 number)
    {
        bool own = false;
        ForEachOwn(player, [&](PetInfo const& pet, char) { own |= pet.PetNumber == number; });
        if (!own)
            return false;

        PetStable& stable = *player->GetPetStable();
        if (stable.CurrentPet && stable.CurrentPet->PetNumber == number)
        {
            Pet* pet = player->GetPet();
            if (pet && pet->GetCharmInfo()->GetPetNumber() != number)
                return false;
            player->RemovePet(pet, PET_SAVE_NOT_IN_SLOT); // saves it and moves it to the unslotted pets
            if (player->GetTemporaryUnsummonedPetNumber() == number)
                player->SetTemporaryUnsummonedPetNumber(0);
        }

        Optional<PetInfo> info = stable.TakeUnslotted(number);
        if (stable.SecondPet && stable.SecondPet->PetNumber == number)
        {
            if (Pet* pet = player->GetSecondPet())
                player->RemovePet(pet, PET_SAVE_AS_SECOND); // saves it
            info = std::move(stable.SecondPet);
            stable.SecondPet.reset();
        }
        for (Optional<PetInfo>& stabled : stable.StabledPets)
            if (stabled && stabled->PetNumber == number)
            {
                info = std::move(stabled);
                stabled.reset();
            }
        if (!info)
            return false;

        Progress progress{ info->Level, info->Experience };
        if (auto reached = pets.reached.find(number); reached != pets.reached.end())
        {
            progress = PetBankRules::Further(progress, reached->second);
            pets.reached.erase(reached);
        }
        info->Level = progress.level;
        info->Experience = progress.experience;

        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append("REPLACE INTO account_pet (pet_id, account, level, experience) VALUES ({}, {}, {}, {})", number,
            player->GetSession()->GetAccountId(), progress.level, progress.experience);
        trans->Append("UPDATE character_pet SET owner = 0, slot = {} WHERE id = {}", uint32(PET_SAVE_IN_ACCOUNT_BANK),
            number);
        CharacterDatabase.CommitTransaction(trans);
        pets.banked[number] = std::move(*info);
        return true;
    }

    // Out of the bank, no further than this character's level.
    PetInfo Withdraw(Player* player, AccountPets& pets, uint32 number)
    {
        PetInfo info = std::move(pets.banked.extract(number).mapped());
        Progress const reached{ info.Level, info.Experience };
        Progress const shown = PetBankRules::CappedTo(reached, player->GetLevel());
        pets.reached[number] = reached;
        info.Level = shown.level;
        info.Experience = shown.experience;
        return info;
    }

    void SaveOwner(Player* player, PetInfo const& pet, PetSaveMode slot)
    {
        CharacterDatabase.Execute("UPDATE character_pet SET owner = {}, slot = {}, level = {}, exp = {} WHERE id = {}",
            player->GetGUID().GetCounter(), uint32(slot), pet.Level, pet.Experience, pet.PetNumber);
    }

    char const* Take(Player* player, AccountPets& pets, uint32 number, bool second)
    {
        auto found = pets.banked.find(number);
        if (found == pets.banked.end())
            return "That pet is not in the bank.";
        // mod-classless-wildcard sends the beast of a Hero without it away within seconds, with no way to call it back.
        if (!player->HasSpell(CALL_PET))
            return "You need to know Call Pet to take a pet out.";
        CreatureTemplate const* creature = sObjectMgr->GetCreatureTemplate(found->second.CreatureId);
        if (!creature || !creature->CanBeTamedPet(player->CanTameExoticPets()))
            return "You are unable to control exotic creatures.";
        if (player->IsPetNeedBeTemporaryUnsummoned())
            return "Dismount first.";
        Pet* out = player->GetPet();
        if (out && out->getPetType() != HUNTER_PET)
            return "Dismiss your summoned pet first.";
        if (second && !out)
            return "Call your first pet, then bring a second one.";

        // One tamed pet in each place: whichever this character has there goes into the bank.
        char const wanted = second ? 'P' : 'A';
        std::vector<uint32> active;
        ForEachOwn(player, [&](PetInfo const& pet, char place)
        {
            if (place == wanted)
                active.push_back(pet.PetNumber);
        });
        for (uint32 other : active)
            if (!Store(player, pets, other))
                return "Your current pet can't be stored right now.";

        PetInfo info = Withdraw(player, pets, number);
        if (second)
        {
            SaveOwner(player, info, PET_SAVE_AS_SECOND);
            bool const alive = info.Health;
            player->GetPetStable()->SecondPet = std::move(info);
            player->SummonSecondPet();
            if (player->GetSecondPet())
                return nullptr;
            return alive ? "Your second pet could not appear here. It comes when you next call the first." :
                "Your second pet is dead. Use Revive Pet.";
        }
        PetInfo const saved = info;
        player->GetOrInitPetStable().UnslottedPets.push_back(std::move(info));

        Pet* pet = new Pet(player, HUNTER_PET);
        bool summoned = pet->LoadPetFromDB(player, 0, number, false);
        if (!summoned)
            delete pet; // it stays with the character as a dismissed pet
        SaveOwner(player, saved, summoned ? PET_SAVE_AS_CURRENT : PET_SAVE_NOT_IN_SLOT);
        return summoned ? nullptr : "Your pet is with you, but could not appear here. Use Call Pet.";
    }

    void SendSheet(Player* player, AccountPets const& pets, uint32 number)
    {
        auto banked = pets.banked.find(number);
        uint32 creature = banked == pets.banked.end() ? 0 : banked->second.CreatureId;
        ForEachOwn(player, [&](PetInfo const& pet, char)
        {
            if (pet.PetNumber == number)
                creature = pet.CreatureId;
        });
        if (!creature)
            return;
        WorldSession* session = player->GetSession();
        EsteriaPets::DescribeCreature(player, creature);
        EsteriaPets::SendGenes(player, number);
        session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
            "SELECT spell FROM pet_spell WHERE guid = {} AND active <> {} ORDER BY spell", number, uint32(ACT_PASSIVE)))
            .WithCallback([session, number](QueryResult result)
            {
                Player* player = session->GetPlayer();
                if (!player)
                    return;
                std::string spells;
                if (result)
                    do
                        spells += (spells.empty() ? "" : ",") + std::to_string((*result)[0].Get<uint32>());
                    while (spells.size() < CHUNK && result->NextRow());
                Send(player, "sheet\t" + std::to_string(number) + "\t" + spells);
            }));
    }

    // The pet bar is the first pet's, so the second has its own buttons and /pet2.
    void Order(Player* player, std::string_view order)
    {
        static std::unordered_map<std::string_view, std::pair<ActiveStates, uint32>> const orders =
        {
            { "attack",     { ACT_COMMAND,  COMMAND_ATTACK } },
            { "follow",     { ACT_COMMAND,  COMMAND_FOLLOW } },
            { "stay",       { ACT_COMMAND,  COMMAND_STAY } },
            { "passive",    { ACT_REACTION, REACT_PASSIVE } },
            { "defensive",  { ACT_REACTION, REACT_DEFENSIVE } },
            { "aggressive", { ACT_REACTION, REACT_AGGRESSIVE } }
        };
        Pet* pet = player->GetSecondPet();
        if (!pet)
            return;
        if (auto found = orders.find(order); found != orders.end() && pet->IsAlive())
        {
            auto const [flag, action] = found->second;
            player->GetSession()->HandlePetActionHelper(pet, pet->GetGUID(), action, flag, player->GetTarget());
        }
        Send(player, pet->HasReactState(REACT_PASSIVE) ? "order\tpassive" :
            pet->HasReactState(REACT_AGGRESSIVE) ? "order\taggressive" : "order\tdefensive");
    }

    void HandleRequest(Player* player, std::string_view body)
    {
        std::vector<std::string_view> args = Acore::Tokenize(body, '\t', true);
        if (args.empty())
            return;
        uint32 number = args.size() > 1 ? Acore::StringTo<uint32>(args[1]).value_or(0) : 0;

        if (EsteriaPets::HandleCodexRequest(player, args))
            return;
        if (args[0] == "train")
            return EsteriaPets::Train(player, number, args.size() > 2 ?
                Acore::StringTo<uint32>(args[2]).value_or(PetRules::STATS) : PetRules::STATS);
        if (args[0] == "untrain")
            return EsteriaPets::ResetTraining(player, number);

        if (args[0] == "order")
            return Order(player, args.size() > 1 ? args[1] : "");

        std::lock_guard<std::mutex> guard(lock);
        auto pets = accounts.find(player->GetSession()->GetAccountId());
        if (pets == accounts.end())
            return LoadAndSendList(player);
        if (args[0] == "sheet")
            return SendSheet(player, pets->second, number);
        if (args[0] == "store" || args[0] == "take" || args[0] == "pair")
        {
            char const* refusal = Refusal(player);
            if (!refusal && args[0] != "store")
                refusal = Take(player, pets->second, number, args[0] == "pair");
            else if (!refusal && !Store(player, pets->second, number))
                refusal = "That pet can't be stored.";
            if (refusal)
                Error(player, refusal);
        }
        SendList(player, pets->second);
    }
}

class esteria_pet_bank_playerscript : public PlayerScript
{
public:
    esteria_pet_bank_playerscript() : PlayerScript("esteria_pet_bank_playerscript",
        { PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT, PLAYERHOOK_ON_DELETE }) { }

    bool OnPlayerCanUseChat(Player* player, uint32 type, uint32 language, std::string& msg, Player* receiver) override
    {
        if (language != LANG_ADDON || type != CHAT_MSG_WHISPER || receiver != player)
            return true;
        std::string_view view = msg;
        if (view.substr(0, sizeof(PREFIX) - 1) != PREFIX)
            return true;
        HandleRequest(player, view.substr(sizeof(PREFIX) - 1));
        return false;
    }

    // Pets belong to the account, so they outlive a character the player deletes. Direct: the core reads and deletes
    // the character's pets right after this.
    void OnPlayerDelete(ObjectGuid guid, uint32 accountId) override
    {
        std::lock_guard<std::mutex> guard(lock);
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append("INSERT INTO account_pet (pet_id, account, level, experience) "
            "SELECT id, {}, level, exp FROM character_pet p WHERE p.owner = {} AND p.PetType = {} "
            "ON DUPLICATE KEY UPDATE experience = IF(p.level > account_pet.level, p.exp, account_pet.experience), "
            "account_pet.level = GREATEST(account_pet.level, p.level)", accountId, guid.GetCounter(),
            uint32(HUNTER_PET));
        trans->Append("UPDATE character_pet SET owner = 0, slot = {} WHERE owner = {} AND PetType = {}",
            uint32(PET_SAVE_IN_ACCOUNT_BANK), guid.GetCounter(), uint32(HUNTER_PET));
        CharacterDatabase.DirectCommitTransaction(trans);
        accounts.erase(accountId); // read again when the bank is next opened
    }
};

class esteria_pet_bank_worldscript : public WorldScript
{
public:
    esteria_pet_bank_worldscript() : WorldScript("esteria_pet_bank_worldscript", { WORLDHOOK_ON_STARTUP }) { }

    // Pet ids restart at the highest one in use, so a released pet's row must not wait for the next pet with its id.
    void OnStartup() override
    {
        CharacterDatabase.DirectExecute(
            "DELETE a FROM account_pet a LEFT JOIN character_pet p ON p.id = a.pet_id WHERE p.id IS NULL");
    }
};

void AddSC_esteria_pet_bank()
{
    new esteria_pet_bank_playerscript();
    new esteria_pet_bank_worldscript();
}
