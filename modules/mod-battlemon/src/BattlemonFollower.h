#ifndef BATTLEMON_FOLLOWER_H
#define BATTLEMON_FOLLOWER_H

#include "Define.h"
#include "ObjectGuid.h"

#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>

class Player;

// A chosen Pokemon walks behind its trainer. It is a cosmetic summoned creature (the Pokemon's own overworld
// creature template, owned by the player, passive and untargetable); the Pokemon itself is untouched.
// It hides while mounted, on a taxi, in a battleground, in a Battlemon battle or duel, and on map changes,
// and comes back by itself afterwards. The choice is stored in battlemon_follower.
class BattlemonFollower
{
public:
    static BattlemonFollower* instance();

    void LoadConfig();

    // ownedId 0 = stop following. Returns false (and tells the player) when the Pokemon cannot follow.
    bool Choose(Player* player, uint32 ownedId);
    // The chosen battlemon_owned.id, 0 when none.
    uint32 Chosen(Player* player);

    void OnLogin(Player* player);
    void OnLogout(Player* player);
    void Despawn(Player* player);
    // Called from PlayerScript::OnPlayerUpdate; does real work about once a second.
    void Tick(Player* player, uint32 diff);

    // Follower titles ("Pikachu" over "<Zach's Follower>"). The line under a creature's name comes from its template,
    // which every client caches by entry, so each followed Pokemon (and each form it evolves into) gets a template of
    // its own from a pool loaded at startup (world.creature_template 1100000+, see the follower-titles SQL). A slot is
    // claimed once, named before its creature exists, and never reused, so no client ever caches a stale name.
    // A traded Pokemon (or a renamed owner) claims a new slot; the old one is retired.
    // Called at startup once the world database is up: names the slots claimed in earlier sessions.
    void LoadTitles();

    static constexpr uint32 TitlePoolBase = 1100000;
    static constexpr uint32 TitlePoolSize = 4096;
    static bool IsTitleEntry(uint32 entry) { return entry >= TitlePoolBase && entry < TitlePoolBase + TitlePoolSize; }

private:
    struct State
    {
        uint32 ownedId = 0;
        ObjectGuid actor;
        uint32 timerMs = 0;
        uint32 summonCooldownMs = 0;
        uint32 generation = 0; // the config the actor was made under; a reload makes a new one
    };

    BattlemonFollower() = default;

    bool ShouldShow(Player* player) const;
    ObjectGuid Summon(Player* player, uint32 ownedId);
    void DespawnActor(Player* player, ObjectGuid actor);

    // The distance between trainer and follower centres: at least _distance, and enough for both bodies plus a gap.
    float FollowDistance(Player* player, float followerScale) const;

    bool _enabled = true;
    float _distance = 2.0f;   // minimum yards between the trainer and the follower's centre
    float _scale = 0.5f;      // follower size as a fraction of the same Pokemon's wild size
    float _maxScale = 1.3f;   // no follower grows beyond this scale (a player model is about 2 yards tall)
    float _maxHover = 0.0f;   // followers stay on the ground: the sprites have no wing-flap animation to sell a hover
    float _angle = 2.356f;    // radians from the trainer's facing: pi = straight behind, 3pi/4 = behind-left
    bool _debug = false;      // Battlemon.Follower.Debug: log the follower distance every second
    uint32 _generation = 1;

    std::mutex _lock;
    std::unordered_map<ObjectGuid, State> _states;

    // The titled template for this Pokemon in its current form; 0 when the pool is full (it then follows untitled).
    uint32 TitledEntry(Player* player, uint32 ownedId, uint32 formId);
    static bool NameTemplate(uint32 entry, std::string const& name, std::string const& title);

    std::mutex _titleLock;
    std::unordered_map<uint64, std::pair<uint32, std::string>> _titles; // (ownedId << 32 | formId) -> entry, title
    uint32 _nextTitle = TitlePoolBase;
};

#define sBattlemonFollower BattlemonFollower::instance()

#endif
