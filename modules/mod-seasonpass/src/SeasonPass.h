/*
 * mod-seasonpass v4 — gemeinsame Schnittstelle zwischen Kern (SeasonPass.cpp),
 * Saison-Erweiterung (SeasonPassSeason.cpp).
 */

#ifndef MOD_SEASONPASS_H
#define MOD_SEASONPASS_H

#include "Define.h"
#include "progression_events.h"

#include <string>

class Player;

namespace SeasonPass
{
    // --- vom Kern (SeasonPass.cpp) bereitgestellt ---
    void   AddPoints(Player* player, uint32 amount, char const* reason);
    bool   IsTracked(Player* player);
    uint32 GetSeason();
    uint32 GetTier(Player* player);
    void   SendSync(Player* player);

    // The Dream Path speaks English only; GetLang always answers 1 (the old German texts are never chosen).
    uint8  GetLang(Player* player);

    // Where Dreamshards drop outside the Dream Path itself; amounts are the SeasonPass.Shards.* settings.
    enum ShardSource : uint8
    {
        SHARDS_DAILY_QUEST,
        SHARDS_WEEKLY_QUEST,
        SHARDS_BATTLEGROUND_WIN,
        SHARDS_BATTLEGROUND_LOSS,
        SHARDS_ARENA_WIN,
        SHARDS_DUNGEON_BOSS,
        SHARDS_RAID_BOSS,
        SHARDS_MANASTORM,
        SHARD_SOURCES
    };
    void   GiveShards(Player* player, ShardSource source); // does nothing for bots and offline (null) players

    // Season currency and the Hero set token (tools/dream_path.py)
    uint32 const ITEM_DREAMSHARD = 900200;
    uint32 const ITEM_SIGIL      = 900201;
uint32 const ITEM_DREAM_CRATE = 3450102; // keep in step with tools/dream_path.py
    // Hero set pieces: 9002S0 + slot, set S 1-4, slot 0-3 (weapon, head, shoulders, chest)
    inline bool IsHeroSetPiece(uint32 entry)
    {
        return entry >= 900210 && entry <= 900243 && entry % 10 <= 3;
    }

    // Zufallskisten (tier 1-3), Kistenfieber-Pity inklusive
    void   GiveDreamCrate(Player* player); // one Dream Crate item (mod-esteria-crates opens it)

    // Wochen-Mutator (Open-World-Affix): kind 0=Quest 1=Elite 2=Rare 3=PvP/Duell
    // 4=XP 5=Kistenchance 6=Wochenziel-Punkte 7=Entdeckungen; value in Prozent
    uint8       ActiveMutatorKind();
    uint32      ActiveMutatorValue();
    std::string ActiveMutatorName(Player* player);

    // Traumsturm (15-Minuten-Zufallsevent, Punkte x3)
    bool StormActive();

    // --- von der Saison-Erweiterung (SeasonPassSeason.cpp) bereitgestellt ---
    enum WeeklyType : uint8
    {
        WK_KILLS     = 0,
        WK_ELITE     = 1,
        WK_BOSS      = 2,
        WK_QUESTS    = 3,
        WK_LEVELUPS  = 4,
        WK_PVPKILLS  = 5,
        WK_DUELWINS  = 6,
        WK_RARES     = 7,
        WK_POINTS    = 8,
        WK_DISCOVER  = 9,
        WK_ZONEKILLS = 10,
        WK_BOUNTY    = 11,
        WK_WORLDBOSS = 12
    };

    enum AchKind : uint8
    {
        ACH_BOSS     = 0,
        ACH_BOUNTY   = 1,
        ACH_RUNE     = 2,  // the runes are gone; kept so the kinds keep their numbers
        ACH_WEEKLY   = 3,
        ACH_DUEL     = 4,
        ACH_RARE     = 5,
        ACH_DUNGEON  = 6,
        ACH_TIER     = 7,  // Hoechststand
        ACH_PRESTIGE = 8,  // Hoechststand
        ACH_STREAK   = 9,  // Hoechststand
        ACH_DISCOVER = 10,
        ACH_HARDCORE = 11, // Hardcore-Herausforderung bestanden
        ACH_SUPPLY   = 12, // Versorgungsauftraege
        ACH_CHEST    = 13  // Traumkisten geoeffnet
    };

    void WeeklyProgress(Player* player, WeeklyType type, uint32 value);
    void HandleDungeonEvent(Progression::DungeonEvent const& event);
    void AchProgress(Player* player, AchKind kind, uint32 value);
    bool RerollWeekly(Player* player, uint32 slot); // Traumtausch: 1x pro Woche
    bool TeleportTo(Player* player, uint32 destId); // 999 = aktiver Weltboss

    void SendWeeklySync(Player* player);
    void SendWeeklyStatus(Player* player);
    void SendEventSync(Player* player);
    void SendAchSync(Player* player);

    uint32      ActiveEventZone();
    std::string ActiveEventZoneName(Player* player);

    bool OnWorldBossKilled(Player* player, uint32 entry);

    // Kleiner Uebersetzungshelfer fuer Spielernachrichten
    inline char const* T(Player* player, char const* de, char const* en)
    {
        return GetLang(player) == 1 ? en : de;
    }
}

#endif // MOD_SEASONPASS_H
