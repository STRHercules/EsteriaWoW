#ifndef ESTERIA_PETS_H
#define ESTERIA_PETS_H

#include "DatabaseEnvFwd.h"
#include "Define.h"

#include <string>
#include <string_view>
#include <vector>

class Creature;
class Item;
class Pet;
class Player;

// What the module's files share. The messages to and from the addon are described at the top of each file.
namespace EsteriaPets
{
    // PetBank.cpp
    void Send(Player* player, std::string const& body);

    // The client can't show a creature it has not met and does not ask about it, so tell it.
    void DescribeCreature(Player* player, uint32 entry);

    // For a player with pets already: the creature becomes a pet in the account's bank. Returns its number, 0 if it
    // could not be tamed.
    uint32 TameIntoBank(Player* player, Creature* creature, uint32 spell);

    // PetGenes.cpp; the caller has checked that the pet is this account's
    void SendGenes(Player* player, uint32 petNumber);
    void Train(Player* player, uint32 petNumber, uint32 stat);
    void ResetTraining(Player* player, uint32 petNumber);

    // The tamed pet with this number, if this player has it out. 0 is the first pet, whichever that is.
    Pet* Out(Player* player, uint32 petNumber);

    // "<value,...>\t<rank,...>\t<percent,...>" from the fields of these columns, all null for a pet without a row
    extern char const* const GENES_COLUMNS;
    std::string GenesText(uint32 petNumber, Field* fields);

    // PetCodex.cpp
    bool HandleCodexRequest(Player* player, std::vector<std::string_view> const& args);
    void Record(Player* player, uint32 entry);

    // PetBar.cpp
    bool HandleBarRequest(Player* player, std::vector<std::string_view> const& args);

    // PetHistory.cpp
    void StartHistory(Player* player, uint32 petNumber);        // this player has just tamed it
    void TrackHistory(Player* player);                          // counts for the pets that are out from now on
    void SaveHistory(Pet* pet, CharacterDatabaseTransaction trans = nullptr);
    void SendHistory(Player* player, uint32 petNumber);
    std::string EnsureHistorySql(Player* player, uint32 petNumber); // a pet from before histories gets an empty one

    // The columns of pet_history the addon wants, for a query that calls the table h, and its answer from the first of
    // them on.
    extern char const* const HISTORY_COLUMNS;
    std::string HistoryText(Field* fields);

    // The pet in this crate, one of the player's items, goes into the player's bank and the crate is gone.
    void Unbox(Player* player, Item* crate);

    // PetCrate.cpp
    void SendCrate(Player* player, uint32 crate);
}

#endif
