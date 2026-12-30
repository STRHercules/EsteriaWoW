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
 *   ESTPET\tbox\t<id>   -> the list again | err\t<reason>; the pet goes into a Pet Crate
 *   ESTPET\torder\t<attack|follow|stay>, for the second pet alone; it follows the pet bar as well
 *   ESTPET\tsheet\t<id> -> sheet\t<id>\t<spell,...>, genes\t... (PetGenes.cpp) and history\t... (PetHistory.cpp)
 *   open                 the player has cast Pet Bank: show the window
 * PetBar.cpp, PetGenes.cpp, PetCodex.cpp and PetCrate.cpp add theirs; all of them arrive in HandleRequest.
 *
 * A boxed pet stays in those two tables, and pet_crate names the item it is in. So the pet exists once whatever happens
 * to the item: a copy of a crate would be empty, and the pet of a lost one goes back to the account that last held it.
 */

#include "Chat.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "EsteriaPets.h"
#include "Item.h"
#include "ItemIdentity.h"
#include "ObjectMgr.h"
#include "Pet.h"
#include "PetBankRules.h"
#include "PetRules.h"
#include "Player.h"
#include "ScriptMgr.h"
#include "SpellScript.h"
#include "SpellScriptLoader.h"
#include "StringConvert.h"
#include "Tokenize.h"
#include "World.h"
#include "WorldPacket.h"
#include "WorldSession.h"

#include <algorithm>
#include <map>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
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

    // Loaded at login and right from then on, since every change goes through here.
    // Requests run on the world thread but query callbacks can run on map threads, hence the lock.
    std::mutex lock;
    std::unordered_map<uint32, AccountPets> accounts;
    std::unordered_set<uint32> bankOwners;  // accounts that have ever had a pet in the bank, of those that logged in

    // For the ways an item changes hands without being saved, a won auction's mail for one; see OnItemSave.
    constexpr char CRATES_FOLLOW_HOLDERS[] = "UPDATE account_pet p JOIN pet_crate c ON c.pet_id = p.pet_id "
        "JOIN item_identity d ON d.id = c.crate JOIN item_instance i ON i.guid = d.item_guid "
        "JOIN characters o ON o.guid = i.owner_guid SET p.account = o.account WHERE p.account <> o.account";

    void Error(Player* player, std::string const& reason)
    {
        Send(player, "err\t" + reason);
    }

    bool KnowsTame(Player const* player)
    {
        return std::any_of(PetRules::TAME.begin(), PetRules::TAME.end(),
            [player](uint32 spell) { return player->HasSpell(spell); });
    }

    void UpdateBankSpell(Player* player, bool hasBanked)
    {
        bool const has = PetBankRules::HasBank(KnowsTame(player), hasBanked);
        if (has && !player->HasSpell(PetRules::PET_BANK))
            player->learnSpell(PetRules::PET_BANK);
        else if (!has && player->HasSpell(PetRules::PET_BANK))
            player->removeSpell(PetRules::PET_BANK, SPEC_MASK_ALL, false);
    }

    // The account has a pet in the bank now. The caller holds the lock.
    void KeepBank(Player* player)
    {
        uint32 const account = player->GetSession()->GetAccountId();
        if (bankOwners.insert(account).second)
            CharacterDatabase.Execute("INSERT IGNORE INTO account_pet_bank (account) VALUES ({})", account);
        UpdateBankSpell(player, true);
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

    constexpr char SELECT_PETS[] =
        "SELECT a.pet_id, a.level, a.experience, p.owner, p.entry, p.modelid, p.Reactstate, p.name, p.renamed, "
        "p.curhealth, p.curmana, p.curhappiness, p.abdata, p.savetime, p.CreatedBySpell "
        "FROM account_pet a JOIN character_pet p ON p.id = a.pet_id LEFT JOIN pet_crate c ON c.pet_id = a.pet_id "
        "WHERE ";

    void LoadAccount(Player* player, bool sendList)
    {
        WorldSession* session = player->GetSession();
        uint32 account = session->GetAccountId();
        session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
            "{} a.account = {} AND c.crate IS NULL", SELECT_PETS, account))
            .WithCallback([session, account, sendList](QueryResult result)
            {
                std::lock_guard<std::mutex> guard(lock);
                // A second request may have been answered, and pets moved, while this one was waiting.
                auto pets = accounts.find(account);
                if (pets == accounts.end())
                    pets = accounts.emplace(account, ReadAccount(result)).first;
                if (Player* player = sendList ? session->GetPlayer() : nullptr)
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
            if (pet)
                EsteriaPets::SaveHistory(pet);
            player->RemovePet(pet, PET_SAVE_NOT_IN_SLOT); // saves it and moves it to the unslotted pets
            if (player->GetTemporaryUnsummonedPetNumber() == number)
                player->SetTemporaryUnsummonedPetNumber(0);
        }

        Optional<PetInfo> info = stable.TakeUnslotted(number);
        if (stable.SecondPet && stable.SecondPet->PetNumber == number)
        {
            if (Pet* pet = player->GetSecondPet())
            {
                EsteriaPets::SaveHistory(pet);
                player->RemovePet(pet, PET_SAVE_AS_SECOND); // saves it
            }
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
        KeepBank(player);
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
        if (!KnowsTame(player))
            return "You need to know a Tame ability to take a pet out.";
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

    char const* Box(Player* player, AccountPets& pets, uint32 number)
    {
        ItemPosCountVec dest;
        if (player->CanStoreNewItem(NULL_BAG, NULL_SLOT, dest, ITEM_PET_CRATE, 1) != EQUIP_ERR_OK)
            return "You need a free bag slot for the crate.";
        if (!pets.banked.count(number) && !Store(player, pets, number))
            return "That pet can't be boxed.";
        Item* crate = player->StoreNewItem(dest, ITEM_PET_CRATE, true);
        if (!crate)
            return "That pet can't be boxed.";

        // The item and the pet's move into it are saved together or not at all.
        CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
        trans->Append("INSERT INTO pet_crate (pet_id, crate) VALUES ({}, {})", number,
            sItemIdentityMgr->CreateForPetCrate(*crate, trans));
        trans->Append(EsteriaPets::EnsureHistorySql(player, number));
        player->SaveInventoryAndGoldToDB(trans);
        CharacterDatabase.CommitTransaction(trans);
        pets.banked.erase(number);
        player->SendNewItem(crate, 1, true, false);
        return nullptr;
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
        EsteriaPets::SendHistory(player, number);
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

    // /pet2, for macros that send the two pets different ways. The pet bar orders both, see HandlePetAction.
    void Order(Player* player, std::string_view order)
    {
        static std::unordered_map<std::string_view, uint32> const orders =
        {
            { "attack", COMMAND_ATTACK }, { "follow", COMMAND_FOLLOW }, { "stay", COMMAND_STAY }
        };
        Pet* pet = player->GetSecondPet();
        if (auto found = orders.find(order); found != orders.end() && pet && pet->IsAlive())
            player->GetSession()->HandlePetActionHelper(pet, pet->GetGUID(), found->second, ACT_COMMAND,
                player->GetTarget());
    }

    void HandleRequest(Player* player, std::string_view body)
    {
        std::vector<std::string_view> args = Acore::Tokenize(body, '\t', true);
        if (args.empty())
            return;
        uint32 number = args.size() > 1 ? Acore::StringTo<uint32>(args[1]).value_or(0) : 0;

        if (EsteriaPets::HandleCodexRequest(player, args) || EsteriaPets::HandleBarRequest(player, args))
            return;
        if (args[0] == "train")
            return EsteriaPets::Train(player, number, args.size() > 2 ?
                Acore::StringTo<uint32>(args[2]).value_or(PetRules::STATS) : PetRules::STATS);
        if (args[0] == "untrain")
            return EsteriaPets::ResetTraining(player, number);

        if (args[0] == "order")
            return Order(player, args.size() > 1 ? args[1] : "");
        if (args[0] == "crate")
            return EsteriaPets::SendCrate(player, number);

        std::lock_guard<std::mutex> guard(lock);
        auto pets = accounts.find(player->GetSession()->GetAccountId());
        if (pets == accounts.end())
            return LoadAccount(player, true);
        if (args[0] == "sheet")
            return SendSheet(player, pets->second, number);
        if (args[0] == "store" || args[0] == "take" || args[0] == "pair" || args[0] == "box")
        {
            char const* refusal = Refusal(player);
            // A dead first pet put away leaves the living second one out.
            if (Pet* pet = player->GetPet(); !refusal && (args[0] == "store" || args[0] == "box") && pet &&
                pet->GetCharmInfo()->GetPetNumber() == number)
                player->PromoteSecondPet();
            if (!refusal && args[0] == "box")
                refusal = Box(player, pets->second, number);
            else if (!refusal && args[0] != "store")
                refusal = Take(player, pets->second, number, args[0] == "pair");
            else if (!refusal && !Store(player, pets->second, number))
                refusal = "That pet can't be stored.";
            if (refusal)
                Error(player, refusal);
        }
        SendList(player, pets->second);
    }
}

uint32 EsteriaPets::TameIntoBank(Player* player, Creature* creature, uint32 spell)
{
    Pet* pet = player->CreateTamedPetFrom(creature, spell, true);
    if (!pet)
        return 0;
    creature->DespawnOrUnsummon();
    pet->SetOwnerGUID(player->GetGUID()); // or it isn't saved
    pet->InitTalentForLevel();
    PetInfo info;
    pet->FillPetInfo(&info);
    uint32 const account = player->GetSession()->GetAccountId();

    // Saved with the player as owner first: OnStartup finishes the move should the server stop in between.
    pet->SavePetToDB(PET_SAVE_IN_ACCOUNT_BANK);
    CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
    trans->Append("REPLACE INTO account_pet (pet_id, account, level, experience) VALUES ({}, {}, {}, {})",
        info.PetNumber, account, info.Level, info.Experience);
    trans->Append("UPDATE character_pet SET owner = 0 WHERE id = {}", info.PetNumber);
    CharacterDatabase.CommitTransaction(trans);
    pet->CleanupsBeforeDelete();
    delete pet;

    uint32 const number = info.PetNumber;
    std::lock_guard<std::mutex> guard(lock);
    if (auto pets = accounts.find(account); pets != accounts.end())
        pets->second.banked[number] = std::move(info);
    KeepBank(player);
    return number;
}

void EsteriaPets::Unbox(Player* player, Item* crate)
{
    if (char const* refusal = Refusal(player))
        return ChatHandler(player->GetSession()).SendNotification(refusal);
    WorldSession* session = player->GetSession();
    uint32 const id = crate->GetIdentityId();
    session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat("{} c.crate = {}",
        SELECT_PETS, id)).WithCallback([session, id, guid = crate->GetGUID()](QueryResult result)
        {
            // The crate may have gone elsewhere while the answer was on its way.
            Player* player = session->GetPlayer();
            Item* crate = player ? player->GetItemByGuid(guid) : nullptr;
            if (!crate || crate->GetEntry() != ITEM_PET_CRATE || crate->GetIdentityId() != id)
                return;
            // Emptied behind the trade window, the other side would pay for nothing. IsInTrade is only set on accept.
            if (TradeData* trade = player->GetTradeData(); trade && trade->HasItem(guid))
                return ChatHandler(session).SendNotification("Take the crate out of the trade first.");

            std::lock_guard<std::mutex> guard(lock);
            uint32 const account = session->GetAccountId();
            AccountPets inside = ReadAccount(result);
            CharacterDatabaseTransaction trans = CharacterDatabase.BeginTransaction();
            for (auto const& [number, pet] : inside.banked)
            {
                trans->Append("DELETE FROM pet_crate WHERE pet_id = {} AND crate = {}", number, id);
                trans->Append("UPDATE account_pet SET account = {} WHERE pet_id = {}", account, number);
                trans->Append("UPDATE pet_history SET owners = owners + (keeper <> {}), keeper = {} WHERE pet_id = {}",
                    account, account, number);
            }
            player->DestroyItem(crate->GetBagSlot(), crate->GetSlot(), true);
            player->SaveInventoryAndGoldToDB(trans);
            CharacterDatabase.CommitTransaction(trans);

            if (inside.banked.empty())
                return ChatHandler(session).SendSysMessage("The crate was empty.");
            auto pets = accounts.find(account);
            for (auto& [number, pet] : inside.banked)
            {
                ChatHandler(session).PSendSysMessage("{} is yours now and waits in your Pet Bank.", pet.Name);
                if (pets != accounts.end())
                    pets->second.banked[number] = std::move(pet);
            }
            KeepBank(player);
            if (pets != accounts.end())
                SendList(player, pets->second);
        }));
}

// 930293: Pet Bank.
class spell_esteria_pet_bank : public SpellScript
{
    PrepareSpellScript(spell_esteria_pet_bank);

    void Open()
    {
        if (Player* player = GetCaster()->ToPlayer())
            Send(player, "open");
    }

    void Register() override
    {
        AfterCast += SpellCastFn(spell_esteria_pet_bank::Open);
    }
};

class esteria_pet_bank_playerscript : public PlayerScript
{
public:
    esteria_pet_bank_playerscript() : PlayerScript("esteria_pet_bank_playerscript",
        { PLAYERHOOK_CAN_PLAYER_USE_PRIVATE_CHAT, PLAYERHOOK_ON_DELETE, PLAYERHOOK_ON_LOGIN,
          PLAYERHOOK_ON_LEARN_SPELL, PLAYERHOOK_ON_FORGOT_SPELL }) { }

    void OnPlayerLogin(Player* player) override
    {
        WorldSession* session = player->GetSession();
        if (session->IsBot())
            return;
        uint32 const account = session->GetAccountId();
        {
            std::lock_guard<std::mutex> guard(lock);
            accounts.erase(account);
        }
        LoadAccount(player, false);
        session->GetQueryProcessor().AddCallback(CharacterDatabase.AsyncQuery(Acore::StringFormat(
            "SELECT 1 FROM account_pet_bank WHERE account = {}", account))
            .WithCallback([session, account](QueryResult result)
            {
                std::lock_guard<std::mutex> guard(lock);
                if (result)
                    bankOwners.insert(account);
                if (Player* player = session->GetPlayer())
                    UpdateBankSpell(player, bankOwners.count(account));
            }));
    }

    void OnPlayerLearnSpell(Player* player, uint32 spell) override { TameChanged(player, spell); }

    void OnPlayerForgotSpell(Player* player, uint32 spell) override { TameChanged(player, spell); }

    // Not while loading: OnPlayerLogin looks then.
    static void TameChanged(Player* player, uint32 spell)
    {
        if (!PetRules::IsTame(spell) || !player->IsInWorld() || player->GetSession()->IsBot())
            return;
        std::lock_guard<std::mutex> guard(lock);
        UpdateBankSpell(player, bankOwners.count(player->GetSession()->GetAccountId()));
    }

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
        trans->Append("INSERT IGNORE INTO account_pet_bank (account) "
            "SELECT account FROM account_pet WHERE account = {} LIMIT 1", accountId);
        trans->Append("{} AND i.owner_guid = {}", CRATES_FOLLOW_HOLDERS, guid.GetCounter());
        CharacterDatabase.DirectCommitTransaction(trans);
        accounts.erase(accountId); // read again when the bank is next opened
    }
};

class esteria_pet_bank_worldscript : public WorldScript
{
public:
    esteria_pet_bank_worldscript() : WorldScript("esteria_pet_bank_worldscript", { WORLDHOOK_ON_STARTUP }) { }

    void OnStartup() override
    {
        // Pet ids restart at the highest one in use, so a released pet's rows must not wait for the next one
        CharacterDatabase.DirectExecute(
            "DELETE a FROM account_pet a LEFT JOIN character_pet p ON p.id = a.pet_id WHERE p.id IS NULL");
        CharacterDatabase.DirectExecute(
            "DELETE c FROM pet_crate c LEFT JOIN character_pet p ON p.id = c.pet_id WHERE p.id IS NULL");

        // Tamed into the bank just as the server stopped, see TameIntoBank.
        CharacterDatabase.DirectExecute("INSERT IGNORE INTO account_pet (pet_id, account, level, experience) "
            "SELECT p.id, o.account, p.level, p.exp FROM character_pet p JOIN characters o ON o.guid = p.owner "
            "WHERE p.slot = {}", uint32(PET_SAVE_IN_ACCOUNT_BANK));
        CharacterDatabase.DirectExecute("UPDATE character_pet p JOIN account_pet a ON a.pet_id = p.id SET p.owner = 0 "
            "WHERE p.slot = {}", uint32(PET_SAVE_IN_ACCOUNT_BANK));

        // A crate that no longer exists anywhere (its character was deleted, its mail ran out, its guild disbanded)
        // gives its pet back to the account that last held it. Items in mod-improved-bank have no item_instance row.
        CharacterDatabase.DirectExecute(CRATES_FOLLOW_HOLDERS);
        CharacterDatabase.DirectExecute("DELETE c FROM pet_crate c "
            "LEFT JOIN item_identity i ON i.id = c.crate AND i.item_guid IS NOT NULL "
            "LEFT JOIN mod_improved_bank b ON b.identityId = c.crate WHERE i.id IS NULL AND b.identityId IS NULL");
        CharacterDatabase.DirectExecute(
            "INSERT IGNORE INTO account_pet_bank (account) SELECT DISTINCT account FROM account_pet");
    }
};

void AddSC_esteria_pet_bank()
{
    RegisterSpellScript(spell_esteria_pet_bank);
    new esteria_pet_bank_playerscript();
    new esteria_pet_bank_worldscript();
}
