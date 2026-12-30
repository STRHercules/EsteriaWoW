#ifndef ESTERIA_PETS_H
#define ESTERIA_PETS_H

#include "Define.h"

#include <string>
#include <string_view>
#include <vector>

class Player;

// What the module's files share. The messages to and from the addon are described at the top of each file.
namespace EsteriaPets
{
    // PetBank.cpp
    void Send(Player* player, std::string const& body);

    // The client can't show a creature it has not met and does not ask about it, so tell it.
    void DescribeCreature(Player* player, uint32 entry);

    // PetGenes.cpp; the caller has checked that the pet is this account's
    void SendGenes(Player* player, uint32 petNumber);
    void Train(Player* player, uint32 petNumber, uint32 stat);
    void ResetTraining(Player* player, uint32 petNumber);

    // PetCodex.cpp
    bool HandleCodexRequest(Player* player, std::vector<std::string_view> const& args);
    void Record(Player* player, uint32 entry);
}

#endif
