/*
 * Salvage: destroys a piece of gear, or an engineer's device, for part of its recipe's materials, or for Relic Dust.
 * Without binding nothing else takes gear out of the economy, so it opens with Esteria.Items.FreeTrade.
 *
 * The museum takes crafted items for good and shows what is known about them to everyone. It is always open.
 *
 * Players reach both through the EsteriaCurator addon; see npc_esteria_curator.cpp.
 */

#ifndef _ITEM_SALVAGE_H_
#define _ITEM_SALVAGE_H_

#include "Define.h"
#include "SharedDefines.h"
#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

class Item;
class Player;

namespace ItemSalvage
{
    constexpr uint32 RelicDustEntry = 951080; // past about 4 million the client refuses to start
    constexpr uint32 MinReturnPct = 25;
    constexpr uint32 MaxReturnPct = 40;
    constexpr uint32 CuratorDustPct = 110;  // of the dust the same item gives away from the Curator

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

    struct Exhibit
    {
        uint32 IdentityId = 0;
        uint32 DonorGuid = 0;
    };

    void Load();
    bool IsOpen();

    /// Bags and digital storage.
    std::vector<Item*> GetSalvageable(Player& player);
    std::vector<Item*> GetDonatable(Player& player);

    /// 0 for a crafted item, which returns materials instead.
    uint32 GetDust(Item const& item);

    /// Both return why not, or nothing when done.
    std::string Salvage(Player& player, uint32 itemGuid, bool atCurator, Materials& returned);
    std::string Donate(Player& player, uint32 itemGuid);

    /// Newest first.
    std::vector<Exhibit> GetExhibits(std::size_t first, std::size_t count, std::size_t& total);
}

#endif
