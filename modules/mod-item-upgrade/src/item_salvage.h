/*
 * Salvage: destroys a piece of gear, or an engineer's device, for part of its recipe's materials, or for Relic Dust.
 * Without binding nothing else takes gear out of the economy, so it opens with Esteria.Items.FreeTrade.
 *
 * The museum takes crafted items for good and shows what is known about them to everyone. It is always open.
 */

#ifndef _ITEM_SALVAGE_H_
#define _ITEM_SALVAGE_H_

#include "Define.h"
#include "SharedDefines.h"
#include <algorithm>
#include <unordered_map>

class Creature;
class Player;

namespace ItemSalvage
{
    constexpr uint32 RelicDustEntry = 951080; // past about 4 million the client refuses to start
    constexpr uint32 MinReturnPct = 25;
    constexpr uint32 MaxReturnPct = 40;

    typedef std::unordered_map<uint32, uint32> Materials; // item entry -> count

    /// Whole units returned out of `count`. `roll` (0-99) decides the remainder, so the average is exactly `pct`.
    constexpr uint32 ReturnedUnits(uint32 count, uint32 pct, uint32 roll)
    {
        return (count * pct + roll) / 100;
    }

    constexpr uint32 RelicDust(uint32 quality, uint32 itemLevel)
    {
        switch (quality)
        {
            case ITEM_QUALITY_UNCOMMON:
                return std::max(1u, itemLevel / 40);
            case ITEM_QUALITY_RARE:
                return std::max(2u, itemLevel / 20);
            case ITEM_QUALITY_EPIC:
                return std::max(4u, itemLevel / 10);
            default:
                return 0;
        }
    }

    /// Keeps only what every recipe for the same item uses, so the return never exceeds the cheapest way to make it.
    inline void KeepCommon(Materials& kept, Materials const& recipe)
    {
        for (auto itr = kept.begin(); itr != kept.end();)
        {
            auto const other = recipe.find(itr->first);
            if (other == recipe.end())
            {
                itr = kept.erase(itr);
                continue;
            }

            itr->second = std::min(itr->second, other->second);
            ++itr;
        }
    }

    void Load();
    bool IsOpen();
    bool ShowList(Player* player, Creature* creature, uint32 page);
    void Salvage(Player* player, uint32 itemGuid);

    bool ShowDonations(Player* player, Creature* creature, uint32 page);
    void Donate(Player* player, uint32 itemGuid);
    bool ShowMuseum(Player* player, Creature* creature, uint32 page);
    void ShowExhibit(Player* player, uint32 identityId);

    /// Gossip senders at the item upgrade NPC, above the ones it uses itself.
    constexpr uint32 SenderPage = 131;
    constexpr uint32 SenderSalvage = 132;
    constexpr uint32 SenderDonations = 133;
    constexpr uint32 SenderDonate = 134;
    constexpr uint32 SenderMuseum = 135;
    constexpr uint32 SenderExhibit = 136;
}

#endif
