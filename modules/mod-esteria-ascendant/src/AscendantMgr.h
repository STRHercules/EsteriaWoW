#ifndef ESTERIA_ASCENDANT_MGR_H
#define ESTERIA_ASCENDANT_MGR_H

#include "AscendantRules.h"
#include "DataMap.h"
#include "DatabaseEnvFwd.h"
#include "Define.h"
#include "ObjectGuid.h"

#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

class Creature;
class Player;

namespace Ascendant
{
    // tools/stage_ascendant.py; the whole range is reserved for this module
    enum Spells : uint32
    {
        SPELL_FIRST          = 930000,
        SPELL_BLEED          = 930000,
        SPELL_SUNDER         = 930001,
        SPELL_STRIKE         = 930002,
        SPELL_EXECUTE        = 930003,
        SPELL_TEMPO          = 930004,
        SPELL_SLOW           = 930005,
        SPELL_STANCE         = 930006,
        SPELL_EAGLE_EYE      = 930007,
        SPELL_MOMENTUM       = 930008,
        SPELL_GUARD          = 930009,
        SPELL_WEAKEN         = 930010,
        SPELL_VENOM          = 930011,
        SPELL_KNOCKDOWN      = 930012,
        SPELL_DISARM         = 930013,
        SPELL_PIN            = 930014,
        SPELL_SPEED          = 930015,
        SPELL_FOCUS          = 930016,
        SPELL_WARD           = 930017,
        SPELL_FLEET_HAND     = 930018,
        SPELL_STEADY         = 930019,
        SPELL_BLOCK_VALUE    = 930020,
        SPELL_SADDLE         = 930021,      // these three are cast by mod-esteria-mounts
        SPELL_WATER_STRIDER  = 930022,
        SPELL_DEEP_BREATH    = 930023,
        SPELL_LAST           = 930099
    };

    // tools/stage_ascendant.py makes these too
    enum Recognition : uint32
    {
        ITEM_CACHE           = 930000,
        ENCHANT_GLOW         = 9301,        // client only: a name and a golden glow
        ACHIEVEMENT_FIVE     = 9782,        // five skills at 100
        ACHIEVEMENT_250      = 9783,
        LEVEL_ACHIEVEMENT    = 100,
        LEVEL_250            = 250,
        LEVEL_VISUALS        = 500,
        LEVEL_ANNOUNCE       = 1000
    };

    struct Skill
    {
        uint16 id = 0;
        Kind kind = KIND_WEAPON;
        uint16 cap = 0;
        uint16 sort = 0;
        std::string name;
        std::string icon;
        uint32 achievement = 0;     // for level 100; its reward is the skill's title
    };

    struct BonusItem
    {
        uint16 skill = 0;
        Effect effect = MAX_EFFECT;
        uint32 item = 0;
        bool rare = false;
    };

    struct Progress
    {
        uint64 xp = 0;
        uint32 respecs = 0;
        uint32 respecDay = 0;       // 0 = never reset
        uint32 day = 0;
        uint32 dayXp = 0;
        uint32 claimed = 0;         // rewards up to this level were sent; never goes back
        bool dirty = false;
        // below: not saved
        bool active = false;        // the skill is at its final cap right now
        FxTable fx{};
        uint32 itemDay = 0;
        uint32 items = 0;           // bonus items handed out on itemDay
        uint32 rares = 0;
        uint32 pendingXp = 0;       // gained since the last message to the window
    };

    // One combat effect decided during a hit and carried out on the player's next update: nothing is damaged, cast on
    // or killed inside another hit's processing.
    struct Pending
    {
        Effect effect = MAX_EFFECT;
        ObjectGuid target;
        float amount = 0.0f;
        uint16 skill = 0;           // whose tree it comes from
        uint32 school = 1;          // SpellSchoolMask of the hit it copies
    };

    struct State
    {
        std::map<uint16, Progress> skills;
        RankMap ranks;
        std::unordered_map<uint16, uint64> accountBest;     // the account's other characters
        bool ranksDirty = false;

        // Below: not saved, but kept while the server runs, so a relog resets neither a cooldown nor a count.
        uint32 executeReady = 0;
        uint32 riposteReady = 0;
        uint32 retaliateReady = 0;
        uint32 tempoReady = 0;
        uint32 focusReady = 0;
        uint32 manaReady = 0;
        uint32 knockdownReady = 0;
        uint32 wardReady = 0;
        uint32 combo = 0;                                   // hits since the last Combo Finish
        uint32 craftDay = 0;
        std::unordered_map<uint32, uint32> crafts;          // recipe -> times made on craftDay

        // Below: belongs to the Player object, reset at login.
        bool weapons = false;                               // any weapon track is active
        bool pve = false;                                   // combat effects work where the player stands
        bool yields = false;
        uint32 timer = 0;
        uint32 stoneskinUntil = 0;
        uint32 requestWindow = 0;
        uint32 requests = 0;
        bool visuals = true;                                // the player's choice, for level 500
        uint32 burstAt = 0;
        float critMelee = 0.0f;                             // what is applied to the character right now
        float critRanged = 0.0f;
        int32 critSpell = 0;                                // these three as combat rating
        int32 hitRanged = 0;
        int32 block = 0;
        ObjectGuid bobber;
        ObjectGuid lure;
        ObjectGuid picked;                                  // the box being unlocked, empty for a chest or a door
        ObjectGuid made;                                    // what the craft in progress just put in the bags
        std::pair<ObjectGuid, uint32> broken;               // last item broken down for materials, and its count then
        std::vector<Pending> pending;
    };

    class Mgr
    {
    public:
        static Mgr* instance();

        void LoadConfig();
        void LoadWorld();
        // GM reload: definitions again, and every known character's effects from them
        void Reload();

        [[nodiscard]] bool Enabled() const { return _enabled; }
        [[nodiscard]] bool CombatEffects() const { return _enabled && _combatEffects; }
        [[nodiscard]] bool YieldEffects() const { return _enabled && _yieldEffects; }

        // nullptr for bots, while the system is off, and before login finished. Only from the player's own thread.
        [[nodiscard]] State* Get(Player const* player) const;
        // An active track's progress, or nullptr
        [[nodiscard]] Progress* Active(State* state, uint16 skill) const;
        // The skill's owned effect, or nullptr when the track is not active or has no such node
        [[nodiscard]] Fx const* Find(State* state, uint16 skill, Effect effect) const;
        [[nodiscard]] Skill const* GetSkill(uint16 skill) const;
        // What is compared with the track's cap: the pure skill, or the character level for Shield, which has no skill
        [[nodiscard]] static uint16 SkillValue(Player const* player, uint16 skill);
        [[nodiscard]] std::map<uint16, Skill> const& Skills() const { return _skills; }
        [[nodiscard]] NodeMap const& Nodes() const { return _nodes; }
        [[nodiscard]] bool Exempt(uint32 creatureEntry) const { return _exempt.contains(creatureEntry); }
        [[nodiscard]] bool Explosive(uint32 spell) const { return _explosives.contains(spell); }
        // The perfect cut of a gem recipe, 0 for none
        [[nodiscard]] uint32 PerfectCut(uint32 recipe) const;
        // ItemRandomProperties id by amount of that stat, nullptr when Masterwork cannot raise it
        [[nodiscard]] std::map<uint32, uint32> const* Masterworks(uint32 stat) const;
        [[nodiscard]] float MastercraftChance() const { return _mastercraft; }
        [[nodiscard]] uint32 LevelOf(Progress const& progress) const { return _curve.Level(progress.xp); }
        [[nodiscard]] uint32 PointsOf(State const& state, uint16 skill) const;

        void OnLogin(Player* player);
        void OnLogout(Player* player);
        void OnDelete(CharacterDatabaseTransaction trans, uint32 guid);
        void Save(Player const* player);
        // Once a second: tracks that opened or closed, and the XP gained since the last message
        void Tick(Player* player, State& state);

        void Award(Player* player, State& state, uint16 skill, float base);
        // Hands out count of an item, by mail when the bags are full. False when a daily limit is reached.
        bool GiveItem(Player* player, State& state, uint16 skill, uint32 item, uint32 count, bool rare);
        // One random row of ascendant_bonus_item for the effect
        void GiveBonus(Player* player, State& state, uint16 skill, Effect effect);

        Result Buy(Player* player, uint16 node, uint8 wantedRank);
        [[nodiscard]] uint32 RespecCopper(Progress const& progress) const;
        Result Respec(Player* player, uint16 skill, bool free);
        // Notes one paid (or the free first) reset, for the next price
        void CountRespec(Progress& progress) const;
        // RESULT_BUSY where trees may not be changed
        [[nodiscard]] Result Busy(Player* player) const;

        // GM: sets the XP to at least 0; both also refund a tree that no longer fits
        void SetXp(Player* player, uint16 skill, uint64 xp);
        void Reset(Player* player, uint16 skill);
        [[nodiscard]] uint64 XpForLevel(uint32 level) const { return _curve.Total(level); }

        void HandleClient(Player* player, std::string const& body);

    private:
        struct Handle : public DataMap::Base { std::shared_ptr<State> state; };

        [[nodiscard]] static State* Loaded(Player const* player);
        void Load(uint32 guid, uint32 account, State& state);
        // Into trans when there is one, which the caller commits
        void Write(uint32 guid, State& state, CharacterDatabaseTransaction trans = nullptr);
        // Mail, achievements and titles the skill's level has earned and the player does not have yet
        void Recognize(Player* player, State& state, uint16 skill);
        // The golden glow on weapons whose skill is at level 500
        void Glow(Player* player, State const& state) const;
        void Rebuild(State& state, uint16 skill) const;
        bool Refund(State& state, uint16 skill) const;

        static void Send(Player* player, std::string body);
        void SendSkill(Player* player, State const& state, uint16 skill) const;
        void SendRanks(Player* player, State const& state, uint16 skill) const;
        void SendAll(Player* player, State const& state) const;
        void SendTree(Player* player, State const& state, uint16 skill) const;
        // Another player's skills, under the same rules as inspecting
        void SendInspection(Player* player, uint32 guid) const;

        bool _enabled = false;
        bool _combatEffects = true;
        bool _yieldEffects = true;
        std::array<float, MAX_KIND> _rates{ 1.0f, 1.0f, 1.0f, 1.0f };
        uint32 _softCap = 25000;
        uint32 _overPct = 25;
        float _catchUp = 2.0f;
        float _mastercraft = 3.0f;
        uint32 _itemsPerDay = 40;
        uint32 _respecBase = 10;
        uint32 _respecMax = 1000;
        uint32 _respecDecay = 7;
        uint32 _legacyXp = 250;
        Curve _curve;

        // written at startup and by Reload, both outside map updates
        std::map<uint16, Skill> _skills;
        NodeMap _nodes;
        std::vector<Milestone> _milestones;
        std::vector<BonusItem> _bonusItems;
        std::unordered_set<uint32> _exempt;
        std::unordered_set<uint32> _explosives;             // spells of Engineering's explosives
        std::unordered_map<uint32, uint32> _perfectCuts;
        std::map<uint32, std::map<uint32, uint32>> _masterworks;

        // Kept until the server stops: a quick relog must not read the database before the last save reached it.
        // shortcut: one small entry per character played since the start, evict old ones if that ever matters.
        std::mutex _lock;
        std::unordered_map<uint32, std::shared_ptr<State>> _states;
    };
}

#define sAscendantMgr Ascendant::Mgr::instance()

#endif
