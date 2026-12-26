#ifndef ESTERIA_MOUNT_BOND_MGR_H
#define ESTERIA_MOUNT_BOND_MGR_H

#include "AscendantRules.h"
#include "DataMap.h"
#include "Define.h"
#include "MountRules.h"

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>

class Player;
class Spell;
class SpellInfo;

namespace MountBonds
{
    struct Bond
    {
        uint32 xp = 0;
        std::string name;
        uint32 respecs = 0;
        uint32 respecDay = 0;                       // 0 = never reset
        Ascendant::RankMap ranks;
        std::set<uint32> places;                    // zones it has travelled in
        std::set<uint32> newPlaces;                 // not in the database yet
        bool dirty = false;
        bool ranksDirty = false;
        Ascendant::FxTable fx{};                    // not saved
    };

    struct Account
    {
        std::map<uint32, Bond> bonds;               // by mount spell
    };

    // Belongs to the Player object
    struct Rider : public DataMap::Base
    {
        std::shared_ptr<Account> account;
        uint32 aura = 0;                            // spell of the mount being ridden, 0 on foot
        uint32 mount = 0;                           // the learned mount spell that owns the bond, 0 for none
        uint32 lastCast = 0;                        // some mounts are learned as a spell that casts another one
        Travel travel;
        uint32 timer = 0;
        uint32 rank = 0;                            // index into RIDING_RANKS
        std::map<Ascendant::Effect, Ascendant::Fx> fx;  // Riding Expertise and the bond together, while mounted
        int32 fall = 0;                             // what the passive auras hold right now
        int32 swim = 0;
        bool water = false;
        bool breath = false;
        uint32 startUntil = 0;                      // Swift Start
        uint32 leftMount = 0;                       // what to get back on after gathering
        uint32 leftAt = 0;
        float leftFx = 0.0f;                        // Working Saddle's ranks when it was left
        uint32 remountAt = 0;
        bool listening = false;                     // the Mounts page asked for data
        uint32 requestWindow = 0;
        uint32 requests = 0;
    };

    class Mgr
    {
    public:
        static Mgr* instance();

        void LoadConfig();
        void LoadWorld();

        // nullptr for bots, while the system is off, and before login finished. Only from the player's own thread.
        [[nodiscard]] Rider* Get(Player const* player) const;

        void OnLogin(Player* player);
        void Save(Player* player);
        void Update(Player* player, uint32 diff);
        void OnCast(Player* player, Spell const* spell);
        void HandleClient(Player* player, std::string const& body);

        // Fraction of this spell's cast time that goes away; 0 for anything that is no mount
        [[nodiscard]] float CastReduction(Player const* player, SpellInfo const* spell) const;
        [[nodiscard]] bool ShrugsOffDaze(Player const* player) const;
        [[nodiscard]] float StartBonus(Player const* player) const;

        [[nodiscard]] uint32 LevelOf(Bond const& bond) const;
        void GiveXp(Player* player, Rider& rider, uint32 mount, uint32 amount);

    private:
        [[nodiscard]] uint16 TreeOf(uint32 mount) const;
        [[nodiscard]] uint32 Identify(Player const* player, Rider const& rider, uint32 aura) const;
        [[nodiscard]] uint32 FreePoints(uint32 mount, Bond const& bond) const;
        [[nodiscard]] uint32 RespecCopper(Bond const& bond) const;
        void Load(uint32 accountId, Account& account) const;
        void Rebuild(uint32 mount, Bond& bond) const;

        void MountUp(Player* player, Rider& rider, uint32 aura);
        void Dismount(Player* player, Rider& rider);
        void Remount(Player* player, Rider& rider);
        // Once a second and after every purchase: effects, passive auras and the rank's speed
        void Refresh(Player* player, Rider& rider);
        void Ride(Player* player, Rider& rider);

        Ascendant::Result Buy(Player* player, Rider& rider, uint32 mount, uint16 node, uint32 rank);
        Ascendant::Result Respec(Player* player, Rider& rider, uint32 mount);

        static void Send(Player* player, std::string const& body);
        void SendAll(Player* player, Rider& rider) const;
        void SendRiding(Player* player) const;
        void SendBond(Player* player, uint32 mount, Bond const& bond, bool ranks) const;

        bool _enabled = false;
        float _rate = 1.0f;
        Ascendant::Curve _curve;

        // written at startup only
        std::map<uint16, std::string> _trees;
        Ascendant::NodeMap _nodes;                  // Node::skill is the tree
        std::unordered_map<uint32, uint16> _mounts; // every mount spell and its tree

        // Kept until the server stops: a quick change of character must not read the database before the last save
        // reached it. shortcut: one entry per account played since the start, evict old ones if that ever matters.
        std::mutex _lock;
        std::unordered_map<uint32, std::shared_ptr<Account>> _accounts;
    };
}

#define sMountBonds MountBonds::Mgr::instance()

#endif
