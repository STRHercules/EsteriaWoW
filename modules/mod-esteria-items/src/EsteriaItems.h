/*
 * What a maker, or a customer through a commission, may put on a crafted item. See EsteriaItems.cpp.
 */

#ifndef _ESTERIA_ITEMS_H_
#define _ESTERIA_ITEMS_H_

#include "Define.h"
#include <string>
#include <vector>

class Item;
class Player;
class WorldPacket;
class WorldSession;
struct ItemTemplate;

namespace EsteriaItems
{
    // Shown by the addon, keep in step with EsteriaItems.lua.
    enum Result : uint8
    {
        RESULT_OK           = 0,
        RESULT_NOT_ALLOWED  = 1,
        RESULT_BAD_NAME     = 2,
        RESULT_BAD_TEXT     = 3,
        RESULT_BAD_WORD     = 4,
        RESULT_BAD_LOOK     = 5,
        RESULT_NO_DUST      = 6,
        RESULT_BUSY         = 7
    };

    /// Whether what a recipe makes gets an identity, and so can carry a name, a description and a look.
    bool CanPersonalize(ItemTemplate const& proto);

    /// The name, description and look (0 for the item's own) themselves; not who may write them or who pays.
    /// The look comes from `owner`'s appearances.
    Result CheckRequest(Player& owner, ItemTemplate const& proto, uint32 look, std::string const& name,
        std::string const& description);

    /// `owner`'s appearances that fit the item, best first.
    std::vector<ItemTemplate const*> FindLooks(Player& owner, ItemTemplate const& proto, std::string search);

    /// In Relic Dust.
    uint32 GetPrice();

    /// Worn, in the bags or in digital storage.
    std::vector<Item*> GetCarriedItems(Player& player);

    /// Item history and familiarity, see ItemFamiliarity.cpp.
    void OnBloodDuelWin(Player& winner, Player const& loser);
    void HandleFamiliarity(WorldSession& session, Player& player, uint8 action, WorldPacket& packet);
}

#endif
