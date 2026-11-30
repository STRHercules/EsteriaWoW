#ifndef BATTLEMON_OVERWORLD_H
#define BATTLEMON_OVERWORLD_H

#include "BattlemonWild.h"
#include "Define.h"
#include "ObjectGuid.h"

#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

class Creature;
class Player;

// Keep in sync with tools/patch_dbc_csv.py
namespace BattlemonOverworldIds
{
    constexpr uint32 ModelNormalBase = 2252000; // + formId
    constexpr uint32 ModelShinyBase = 2272000;  // + formId
    constexpr uint32 DisplayNormalBase = 50000; // + formId
    constexpr uint32 DisplayShinyBase = 70000;  // + formId; 60000 is reserved by Broken/Sethrak
    // One creature_template per form so the nameplate is not "Cow".
    constexpr uint32 FormEntryBase = 1000000; // + formId; 70100 is a live creature entry
    constexpr uint32 CreatureEntry = 60000;
    constexpr uint32 PikachuFormId = 37; // species 25, empty variant
    // The capture orb thrown from the overworld (first id after the battle effects' 310000-310999). Until the model
    // is installed in CreatureDisplayInfo the throw still works, without the flying orb.
    constexpr uint32 CaptureOrbDisplay = 311000;
    // The orb's own creature template (no script; 2026_11_27_00_battlemon_capture_orb.sql). Not CreatureEntry: that
    // template's script gives everything summoned from it a Pokemon's look.
    constexpr uint32 CaptureOrbEntry = 60001;
    // The extra wild spots in sparse zones and near-shore water (tools/gen_wild_spawns.py): a critter template, so
    // they morph like any critter.
    constexpr uint32 WildSpotEntry = 60002;

    inline uint32 FormEntry(uint32 formId)
    {
        return formId ? FormEntryBase + formId : 0;
    }

    inline bool IsFormEntry(uint32 entry)
    {
        return entry > FormEntryBase && entry < FormEntryBase + 10000;
    }
}

class BattlemonOverworld
{
public:
    static BattlemonOverworld* instance();

    void LoadConfig();
    void LoadSpeciesMetrics();

    bool IsEnabled() const { return _enabled; }
    bool MorphCritters() const { return _morphCritters; }
    uint32 RefreshMinSeconds() const { return _refreshMinSeconds; }
    uint32 RefreshMaxSeconds() const { return _refreshMaxSeconds; }
    uint32 FormPool() const { return _formPoolSize; }
    uint32 NudgeOverrideCount() const { return static_cast<uint32>(_nudges.size()); }

    static uint32 DisplayId(uint32 formId, bool shiny);
    static bool ParseDisplay(uint32 displayId, uint32& formId, bool& shiny);
    // heightMul: the individual's size (BattlemonStats::HeightMul), 1 for the species average.
    void ComputeNudge(uint32 formId, float& scale, float& hover, float heightMul = 1.0f) const;
    // A wild sprite's size scalar (0-255, bell curve) from its guid and form: the same Pokemon keeps its size, and
    // the battle and the catch use it (BattlemonStats::Individual::heightScalar).
    static uint8 WildSize(ObjectGuid guid, uint32 formId);
    // Share the same form-specific size and hover with trainer companions.
    // scaleOverride > 0 and hoverOverride >= 0 replace the computed size and hover (followers are smaller).
    void ApplyNudge(Creature* creature, uint32 formId, float scaleOverride = 0.0f, float hoverOverride = -1.0f,
                    float heightMul = 1.0f);

    // Right-click / .bmo spawn. Sends BM\tWILD\tformId\tshiny through
    // BattlemonMgr::HandleAddon. Battlemon uses that form and skips the
    // addon Fight cooldown.
    void StartLinkedWild(Player* player, uint32 formId, bool shiny, ObjectGuid source = ObjectGuid::Empty);

    bool TryStartFromCreature(Player* player, Creature* creature);
    // heightMul < 0: a wild sprite, sized by WildSize from its own guid.
    void ApplyLook(Creature* creature, uint32 formId, bool shiny, float scaleOverride = 0.0f,
                   float hoverOverride = -1.0f, float heightMul = 1.0f);
    // Re-apply entry/display for an already-morphed overworld sprite (fixes stuck cubes).
    void RefreshLook(Creature* creature);

    bool TryMorphCritter(Creature* creature);
    void TickCreature(Creature* creature, uint32 diff);
    void ForgetCreature(Creature* creature);
    void Touch(Creature* creature);

    // Alpha and Boss world Pokemon (Legends-style): 0 normal, 1 Alpha (red, about twice the size, higher level),
    // 2 Boss (a few fixed spots, three times the size, perfect IVs, back a few hours after it is beaten).
    // 3 is a raid legendary (BattlemonRaids): its own look and size, never refreshed while the raid is up.
    enum Rank : uint8 { RANK_NORMAL = 0, RANK_ALPHA = 1, RANK_BOSS = 2, RANK_RAID = 3 };
    uint8 RankOf(ObjectGuid guid) const;
    // A beaten or caught world Pokemon: a Boss spot rests for BossRespawnHours.
    void OnDefeated(Creature* creature);

private:
    struct Tracked
    {
        uint32 remainingMs = 0;
        ObjectGuid::LowType spawnId = 0;
        uint32 formId = 0;
    };

    BattlemonOverworld() = default;

    struct NudgeOverride
    {
        bool hasScale = false;
        bool hasHover = false;
        float scale = 1.0f;
        float hover = 0.0f;
    };

    void MorphCreature(Creature* creature, uint32 avoidFormId);
    void ParseNudges(std::string const& raw);
    void EnsurePool();
    uint32 PickFormIdAvoiding(uint32 avoidFormId, uint32 zoneId, uint32 level,
                              BattlemonWild::Habitat habitat = BattlemonWild::Habitat::ANY);
    uint32 RollLevel(uint32 zoneId) const;
    uint32 RandomRefreshMs() const;
    uint32 LastFormForSpawn(ObjectGuid::LowType spawnId) const;
    bool IsBossSpot(ObjectGuid::LowType spawnId) const;
    float RankScale(ObjectGuid guid) const;
    void DismissHorde(Creature* leader);
    void SummonHorde(Creature* leader, uint32 formId, uint32 level);

    bool _enabled = true;
    bool _morphCritters = false;
    uint32 _refreshMinSeconds = 480;
    uint32 _refreshMaxSeconds = 900;
    uint32 _interactHoldSeconds = 900;
    // 0 = roll the full catalog. Non-zero caps distinct forms (debug only).
    uint32 _formPoolSize = 0;

    float _scale = 1.5f;
    float _hover = 0.0f;
    // True scale: a Pokemon's height in metres next to a human male of HumanMeters whose model stands HumanYards
    // tall, kept between MinMeters and MaxMeters so tiny ones stay clickable and giants fit the world. Every
    // Pokemon model is built 1 yard tall (tools/pixelmon/m2.py).
    bool _trueScale = true;
    float _humanMeters = 1.80f;
    float _humanYards = 2.03f;
    float _minMeters = 0.3f;
    float _maxMeters = 6.0f;
    bool _scaleFromHeight = true;
    float _scaleAtMeters = 1.0f;
    float _scaleMin = 0.7f;
    float _scaleMax = 1.75f;
    float _hoverFlying = 1.25f;
    float _hoverLevitate = 1.0f;
    float _hoverGhost = 0.4f;

    float _alphaChance = 1.0f;     // percent of world Pokemon that are Alphas
    float _alphaScale = 2.0f;
    uint32 _alphaLevels = 10;
    uint32 _alphaAura = 22518;     // "Glowy (Red)": an endless dummy aura that tints the model red
    uint32 _bossSpotEvery = 200;   // one spawn in this many is a Boss spot (0: no Bosses)
    float _bossScale = 3.0f;
    uint32 _bossLevels = 20;
    uint32 _bossAura = 0;
    uint32 _bossRespawnHours = 3;
    float _hordeChance = 2.5f;     // percent of land Pokemon that come as a pack of the same species
    uint32 _hordeMin = 3;          // pack size, the first one included
    uint32 _hordeMax = 5;

    std::unordered_map<ObjectGuid, uint8> _rank;
    std::unordered_map<ObjectGuid::LowType, uint32> _bossDownUntil; // spawn id -> unix time it may be a Boss again
    std::unordered_map<ObjectGuid, std::vector<ObjectGuid>> _hordes;  // leader -> the rest of its pack

    std::unordered_map<uint32, NudgeOverride> _nudges;
    std::unordered_map<uint32, float> _heightBySpecies;

    mutable std::mutex _lock;
    std::unordered_map<ObjectGuid, Tracked> _tracked;
    std::unordered_map<ObjectGuid::LowType, uint32> _lastFormBySpawnId;
    std::vector<uint32> _pool;
};

#define sBattlemonOverworld BattlemonOverworld::instance()

#endif
