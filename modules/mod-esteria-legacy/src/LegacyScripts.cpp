#include "LegacyMgr.h"

#include "AccountScript.h"
#include "AuctionHouseMgr.h"
#include "AuctionHouseScript.h"
#include "CharacterCache.h"
#include "Chat.h"
#include "CommandScript.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Formulas.h"
#include "GameTime.h"
#include "Creature.h"
#include "LootMgr.h"
#include "Map.h"
#include "Player.h"
#include "PlayerScript.h"
#include "QuestDef.h"
#include "SpellMgr.h"
#include "Random.h"
#include "UnitScript.h"
#include "WorldPacket.h"
#include "World.h"
#include "WorldScript.h"
#include "WorldSession.h"
#include "SpellInfo.h"

#include <mutex>
#include <unordered_map>

/*
 * Client protocol (Addons/EsteriaLegacy), addon whispers to oneself:
 *   client -> server "ELGC\t..."            server -> client "ELGS\t..."
 *     HI                window loaded          N\t<id>\t<tree>\t<branch>\t<tier>\t<max>\t<cost>\t<req>\t<aff>\t<icon>\t<name>\t<desc>
 *     B\t<node>          learn one rank         NE\t<count>            end of node list
 *     P\t<tree>          respec 0 main, 1 PvP   T\t<id>:<rank>,...     talents (chunked), TE ends them
 *                                              S\t<xp>\t<rank>\t<rankXp>\t<nextXp>\t<spent>\t<dailyXp>\t<dailyCap>\t<respecMain>\t<respecPvp>
 *                                              X\t<gained>   R\t<rank>   B\t<node>\t<rank>   P\t<tree>
 *                                              E\t<code>\t<node>  (code = LegacyBuyResult, 100 nothing to reset, 101 gold)
 *                                              F\t<a0>,...,<a8>\t<tier1>\t<tier2>   Branch Affinity (slot 8 = PvP) and gates
 *                                              C\t<branch>\t<amount>  affinity gained   AU\t<branch>\t<tier>  gate opened
 *
 * Theme activity (phase 4), affinity per event; each point also pays Legacy.ThemeXpPerAffinity Legacy XP:
 *   Warfare      elite kill 3, dungeon/world boss 25, honorable kill 5 (also PvP Affinity 5)
 *   Exploration  new area discovered 5, flight path learned 10
 *   Artisanry    profession skill point 2           Survival  fishing / cooking / first aid skill point 2
 *   Commerce     reputation gained / 10 (min 1), auction sold 1 per gold (max 50, credited offline too)
 *   Companionship mount or companion learned 15, once per account per spell
 *   Infamy       friendly-faction NPC killed 10 (guard 20), pickpocket 3
 *   Gray targets give nothing.
 *
 * Character select (wowdecomp Addons/EsteriaLegacy in GlueXML, natives in WoW/Common/ComponentCore/EsteriaLegacyGlue):
 *   CMSG_CHAR_ENUM footer   u16 node + 'LGB1'       learn one rank of that node for the account
 *   SMSG_CHAR_ENUM tail     text + u32 length + 'LGE1'   the N/NE/T/TE/S/F lines above, then the B or E line
 *                                                        answering the footer, '\n'-separated
 */
using namespace Acore::ChatCommands;

namespace
{
    constexpr uint32 SKILL_POINT_AFFINITY = 2;

    bool Gray(Player const* player, uint8 targetLevel)
    {
        return targetLevel <= Acore::XP::GetGrayLevel(player->GetLevel());
    }

    void CreditKill(Player* killer, Creature* killed)
    {
        if (!killer || !killed || killed->IsCritter() || killed->GetOwnerGUID() || Gray(killer, killed->GetLevel()))
            return;
        // Murder: Infamy until the crime system lands (LEGACY.md). Hostile-to-you NPCs are ordinary Warfare.
        if (killed->IsFriendlyTo(killer))
        {
            sLegacyMgr->Credit(killer, LEGACY_INFAMY, killed->IsGuard() ? 20 : 10);
            return;
        }
        if (killed->isWorldBoss() || killed->IsDungeonBoss())
            sLegacyMgr->Credit(killer, LEGACY_WARFARE, 25);
        else if (killed->isElite())
            sLegacyMgr->Credit(killer, LEGACY_WARFARE, 3);
    }

    class LegacyAuctions final : public AuctionHouseScript
    {
    public:
        LegacyAuctions() : AuctionHouseScript("EsteriaLegacyAuctions", { AUCTIONHOUSEHOOK_ON_AUCTION_SUCCESSFUL }) { }

        void OnAuctionSuccessful(AuctionHouseObject* /*ah*/, AuctionEntry* entry) override
        {
            if (!entry || !entry->owner || !entry->bid)
                return;
            if (uint32 const accountId = sCharacterCache->GetCharacterAccountIdByGuid(entry->owner))
                sLegacyMgr->CreditAccount(accountId, LEGACY_COMMERCE, std::clamp<uint32>(entry->bid / GOLD, 1, 50));
        }
    };

    constexpr uint32 GLUE_LEARN_MAGIC = 0x3142474C;   // "LGB1"
    constexpr uint32 GLUE_BLOB_MAGIC = 0x3145474C;    // "LGE1"
    constexpr size_t GLUE_BLOB_MAX = 60000;

    class LegacyGlue final : public AccountScript
    {
    public:
        LegacyGlue() : AccountScript("EsteriaLegacyGlue", { ACCOUNTHOOK_ON_CHAR_ENUM_REQUEST,
            ACCOUNTHOOK_ON_BEFORE_SEND_CHAR_ENUM }) { }

        void OnCharEnumRequest(WorldSession* session, WorldPacket& recvData) override
        {
            if (!session || session->IsBot() || recvData.size() < 6)
                return;
            size_t const end = recvData.size();
            uint32 const magic = recvData.read<uint32>(end - 4);
            if (magic != GLUE_LEARN_MAGIC)
                return;
            uint16 const nodeId = recvData.read<uint16>(end - 6);
            recvData.rpos(end);
            sLegacyMgr->GlueLearn(session->GetAccountId(), nodeId);
        }

        void OnBeforeSendCharEnum(WorldSession* session, WorldPacket& data) override
        {
            if (!session || session->IsBot())
                return;
            // shortcut: right after a logout the account's last save may still be queued, so this can show a few
            // seconds-old XP; the next list refresh is current.
            std::string const blob = sLegacyMgr->GlueBlob(session->GetAccountId());
            if (blob.empty() || blob.size() > GLUE_BLOB_MAX)
                return;
            data.append(reinterpret_cast<uint8 const*>(blob.data()), blob.size());
            data << uint32(blob.size()) << GLUE_BLOB_MAGIC;
        }
    };

    class LegacyWorld final : public WorldScript
    {
    public:
        LegacyWorld() : WorldScript("EsteriaLegacyWorld", { WORLDHOOK_ON_AFTER_CONFIG_LOAD, WORLDHOOK_ON_STARTUP }) { }

        void OnAfterConfigLoad(bool /*reload*/) override
        {
            sLegacyMgr->LoadConfig();
        }

        void OnStartup() override
        {
            sLegacyMgr->LoadNodes();
        }
    };

    class LegacyPlayer final : public PlayerScript
    {
    public:
        LegacyPlayer() : PlayerScript("EsteriaLegacyPlayer", {
            PLAYERHOOK_ON_LOGIN,
            PLAYERHOOK_ON_LOGOUT,
            PLAYERHOOK_ON_SAVE,
            PLAYERHOOK_ON_GIVE_EXP,
            PLAYERHOOK_ON_QUEST_COMPUTE_EXP,
            PLAYERHOOK_ON_LEVEL_CHANGED,
            PLAYERHOOK_ON_GIVE_REPUTATION,
            PLAYERHOOK_ON_BEFORE_LOOT_MONEY,
            PLAYERHOOK_ON_GET_REPUTATION_PRICE_DISCOUNT,
            PLAYERHOOK_ON_BEFORE_DURABILITY_REPAIR,
            PLAYERHOOK_ON_UPDATE_GATHERING_SKILL,
            PLAYERHOOK_ON_UPDATE_CRAFTING_SKILL,
            PLAYERHOOK_ON_BEFORE_SEND_CHAT_MESSAGE,
            PLAYERHOOK_ON_CREATURE_KILL,
            PLAYERHOOK_ON_CREATURE_KILLED_BY_PET,
            PLAYERHOOK_ON_PVP_KILL,
            PLAYERHOOK_CAN_AREA_EXPLORE_AND_OUTDOOR,
            PLAYERHOOK_ON_LEARN_TAXI_NODE,
            PLAYERHOOK_ON_UPDATE_SKILL,
            PLAYERHOOK_ON_LEARN_SPELL,
            PLAYERHOOK_ON_UPDATE
        }) { }

        // The combat set follows the player's context on its own (Mod asks on every hit); speed is cached by the core,
        // so a context change recomputes it, and the window is told which set is on.
        void OnPlayerUpdate(Player* player, uint32 diff) override
        {
            if (!sLegacyMgr->Tracks(player))
                return;
            uint32 const guid = player->GetGUID().GetCounter();
            {
                std::lock_guard<std::mutex> guard(_hookLock);
                Watch& w = _contexts[guid];
                if (w.timer > diff)
                {
                    w.timer -= diff;
                    return;
                }
                w.timer = 1000;
                LegacyContext const now = LegacyMgr::Context(player);
                if (now == w.context)
                    return;
                w.context = now;
            }
            player->UpdateSpeed(MOVE_RUN, true);
            sLegacyMgr->SendContext(player, LegacyMgr::Context(player));
        }

        void OnPlayerCreatureKill(Player* killer, Creature* killed) override { CreditKill(killer, killed); }
        void OnPlayerCreatureKilledByPet(Player* owner, Creature* killed) override { CreditKill(owner, killed); }

        void OnPlayerPVPKill(Player* killer, Player* killed) override
        {
            if (!killer || !killed || killer == killed || Gray(killer, killed->GetLevel()) ||
                killer->GetSession()->GetAccountId() == killed->GetSession()->GetAccountId())
                return;
            if (float const pct = sLegacyMgr->Mod(killer, "pvp_kill_heal_pct"); pct > 0.0f && killer->IsAlive())
                killer->ModifyHealth(int32(killer->GetMaxHealth() * std::min(pct, 100.0f) / 100.0f));
            // shortcut: remembers only the last victim per killer; killing two alts in turn still pays, upgrade to a
            // per-victim window if that shows up.
            {
                std::lock_guard<std::mutex> guard(_hookLock);
                auto& last = _lastVictim[killer->GetGUID().GetCounter()];
                uint32 const now = uint32(GameTime::GetGameTime().count());
                if (last.first == killed->GetGUID().GetCounter() && now - last.second < 10 * MINUTE)
                    return;
                last = { killed->GetGUID().GetCounter(), now };
            }
            sLegacyMgr->Credit(killer, LEGACY_WARFARE, 5);
            sLegacyMgr->Credit(killer, LEGACY_PVP_AFFINITY,
                uint32(5.0f * (1.0f + sLegacyMgr->Mod(killer, "pvp_affinity_pct") / 100.0f) + 0.5f));
        }

        // Runs just before the core marks the current area explored, so "not yet explored" here means a discovery.
        bool OnPlayerCanAreaExploreAndOutdoor(Player* player) override
        {
            AreaTableEntry const* area = sAreaTableStore.LookupEntry(player->GetAreaId());
            if (!area || area->exploreFlag / 32 >= PLAYER_EXPLORED_ZONES_SIZE)
                return true;
            uint32 const bit = 1u << (area->exploreFlag % 32);
            if (player->GetUInt32Value(PLAYER_EXPLORED_ZONES_1 + area->exploreFlag / 32) & bit)
                return true;
            // another script may still refuse the exploration; never pay the same area twice in a row
            {
                std::lock_guard<std::mutex> guard(_hookLock);
                uint32& last = _lastExplored[player->GetGUID().GetCounter()];
                if (last == area->ID)
                    return true;
                last = area->ID;
            }
            sLegacyMgr->Credit(player, LEGACY_EXPLORATION, 5);
            return true;
        }

        void OnPlayerLearnTaxiNode(Player const* player, uint32 /*nodeId*/) override
        {
            // the hook hands over a const player; crediting only sends packets to it
            sLegacyMgr->Credit(const_cast<Player*>(player), LEGACY_EXPLORATION, 10);
        }

        void OnPlayerUpdateSkill(Player* player, uint32 skillId, uint32 value, uint32 /*max*/, uint32 /*step*/,
            uint32 newValue) override
        {
            if (newValue <= value)
                return;
            uint32 const points = (newValue - value) * SKILL_POINT_AFFINITY;
            if (skillId == SKILL_FISHING || skillId == SKILL_COOKING || skillId == SKILL_FIRST_AID)
                sLegacyMgr->Credit(player, LEGACY_SURVIVAL, points);
            else if (SkillLineEntry const* line = sSkillLineStore.LookupEntry(skillId);
                line && line->categoryId == SKILL_CATEGORY_PROFESSION)
                sLegacyMgr->Credit(player, LEGACY_ARTISANRY, points);
        }

        void OnPlayerLearnSpell(Player* player, uint32 spellId) override
        {
            if (!sLegacyMgr->Tracks(player))
                return;
            bool collectible = false;
            auto bounds = sSpellMgr->GetSkillLineAbilityMapBounds(spellId);
            for (auto it = bounds.first; it != bounds.second; ++it)
                collectible |= it->second->SkillLine == SKILL_MOUNTS || it->second->SkillLine == SKILL_COMPANIONS;
            if (!collectible)
                return;
            // Account-wide mounts teach every alt the same spells at login: pay each collectible once per account.
            sLegacyMgr->CreditOnce(player, LEGACY_COMPANIONSHIP, 15, LEGACY_MILESTONE_COLLECTION, spellId);
        }

        // The window's requests: an addon whisper to oneself, "ELGC\t<body>".
        void OnPlayerBeforeSendChatMessage(Player* player, uint32& /*type*/, uint32& lang, std::string& msg) override
        {
            static constexpr std::string_view prefix = "ELGC\t";
            if (player && lang == LANG_ADDON && msg.size() > prefix.size() && msg.compare(0, prefix.size(), prefix) == 0)
                sLegacyMgr->HandleClient(player, msg.substr(prefix.size()));
        }

        void OnPlayerLogin(Player* player) override
        {
            sLegacyMgr->OnLogin(player);
            player->UpdateSpeed(MOVE_RUN, true);
        }

        void OnPlayerSave(Player* player) override
        {
            if (sLegacyMgr->Tracks(player))
                sLegacyMgr->Save(player->GetSession()->GetAccountId());
        }

        // Kills reach this hook at every level; quests and exploration only below the cap.
        void OnPlayerGiveXP(Player* player, uint32& amount, Unit* victim, uint8 xpSource) override
        {
            // The Legacy share is taken before Legacy's own XP bonuses, so the two never feed each other.
            sLegacyMgr->OnNormalXp(player, amount);

            float pct = sLegacyMgr->Mod(player, "xp_all_pct");
            switch (xpSource)
            {
                case XPSOURCE_KILL:
                    pct += sLegacyMgr->Mod(player, "xp_kill_pct");
                    if (Creature const* creature = victim ? victim->ToCreature() : nullptr)
                        if (creature->isElite())
                            pct += sLegacyMgr->Mod(player, "xp_elite_pct");
                    if (player->GetMap()->IsDungeon())
                        pct += sLegacyMgr->Mod(player, "xp_dungeon_pct");
                    break;
                case XPSOURCE_QUEST:
                case XPSOURCE_QUEST_DF:
                    pct += sLegacyMgr->Mod(player, "xp_quest_pct");
                    break;
                case XPSOURCE_EXPLORE:
                    pct += sLegacyMgr->Mod(player, "xp_explore_pct");
                    break;
                default:
                    break;
            }
            if (pct > 0.0f)
                amount += uint32(amount * pct / 100.0f);
        }

        void OnPlayerGiveReputation(Player* player, int32 /*factionID*/, float& amount, ReputationSource /*source*/) override
        {
            if (amount < 0.0f)   // reputation lost (a friendly NPC murdered)
            {
                if (float const pct = std::min(sLegacyMgr->Mod(player, "rep_loss_pct"), 90.0f); pct > 0.0f)
                    amount *= 1.0f - pct / 100.0f;
                return;
            }
            if (amount == 0.0f)
                return;
            sLegacyMgr->Credit(player, LEGACY_COMMERCE, std::max<uint32>(1, uint32(amount / 10.0f)));
            amount *= 1.0f + sLegacyMgr->Mod(player, "rep_gain_pct") / 100.0f;
        }

        void OnPlayerBeforeLootMoney(Player* player, Loot* loot) override
        {
            if (!loot)
                return;
            float pct = sLegacyMgr->Mod(player, "gold_loot_pct");
            if (loot->loot_type == LOOT_PICKPOCKETING && loot->gold)
            {
                sLegacyMgr->Credit(player, LEGACY_INFAMY, 3);
                pct += sLegacyMgr->Mod(player, "pickpocket_gold_pct");
            }
            if (pct > 0.0f)
                loot->gold += uint32(loot->gold * pct / 100.0f);
        }

        // Covers vendor purchases, repairs, flights and training.
        void OnPlayerGetReputationPriceDiscount(Player const* player, FactionTemplateEntry const* /*faction*/,
            float& discount) override
        {
            if (float const pct = sLegacyMgr->Mod(player, "vendor_discount_pct"); pct > 0.0f)
                discount *= std::max(0.0f, 1.0f - pct / 100.0f);
        }

        void OnPlayerBeforeDurabilityRepair(Player* player, ObjectGuid /*npc*/, ObjectGuid /*item*/,
            float& discountMod, uint8 /*guildBank*/) override
        {
            if (float const pct = sLegacyMgr->Mod(player, "repair_discount_pct"); pct > 0.0f)
                discountMod *= std::max(0.0f, 1.0f - pct / 100.0f);
        }

        void OnPlayerUpdateGatheringSkill(Player* player, uint32 /*skill*/, uint32 /*current*/, uint32 /*gray*/,
            uint32 /*green*/, uint32 /*yellow*/, uint32& gain) override
        {
            if (gain && roll_chance_f(sLegacyMgr->Mod(player, "gather_skill_chance") +
                sLegacyMgr->Mod(player, "skill_chance_all")))
                ++gain;
        }

        void OnPlayerUpdateCraftingSkill(Player* player, SkillLineAbilityEntry const* skill,
            uint32 /*current*/, uint32& gain) override
        {
            float chance = sLegacyMgr->Mod(player, "craft_skill_chance") + sLegacyMgr->Mod(player, "skill_chance_all");
            if (skill && (skill->SkillLine == SKILL_COOKING || skill->SkillLine == SKILL_FIRST_AID))
                chance += sLegacyMgr->Mod(player, "survival_skill_chance");
            if (gain && roll_chance_f(chance))
                ++gain;
        }

        // At the cap a quest pays money instead of XP and never reaches OnPlayerGiveXP; credit what it would give.
        void OnPlayerQuestComputeXP(Player* player, Quest const* /*quest*/, uint32& xpValue) override
        {
            if (player->GetLevel() >= sWorld->getIntConfig(CONFIG_MAX_PLAYER_LEVEL))
                sLegacyMgr->OnNormalXp(player, xpValue);
        }

        void OnPlayerLevelChanged(Player* player, uint8 oldLevel) override
        {
            sLegacyMgr->OnLevelChanged(player, oldLevel);
        }

        void OnPlayerLogout(Player* player) override
        {
            {
                std::lock_guard<std::mutex> guard(_hookLock);
                _lastExplored.erase(player->GetGUID().GetCounter());
                _lastVictim.erase(player->GetGUID().GetCounter());
                _contexts.erase(player->GetGUID().GetCounter());
            }
            sLegacyMgr->OnLogout(player);
        }

    private:
        // player hooks run on several map threads at once
        std::mutex _hookLock;
        std::unordered_map<uint32, uint32> _lastExplored;
        std::unordered_map<uint32, std::pair<uint32, uint32>> _lastVictim;
        struct Watch { uint32 timer = 0; LegacyContext context = LegacyContext::Off; };
        std::unordered_map<uint32, Watch> _contexts;
    };

    // Combat talents: main-tree PvE talents work against creatures, the PvP tree against players and their pets.
    // Mod already returns 0 for the set the player's context has off.
    bool Versus(Unit const* other) { return other && other->IsControlledByPlayer(); }

    float DamageMultiplier(Unit const* target, Unit const* attacker)
    {
        if (!target || !attacker || target == attacker)
            return 1.0f;
        float mul = 1.0f;
        bool const pvp = Versus(target) && Versus(attacker);
        if (Player const* by = attacker->GetCharmerOrOwnerPlayerOrPlayerItself())
            if (float const pct = sLegacyMgr->Mod(by, pvp ? "pvp_damage_pct" : "pve_damage_pct"); pct > 0.0f)
                mul *= 1.0f + pct / 100.0f;
        if (Player const* to = target->ToPlayer())
            if (float const pct = std::min(sLegacyMgr->Mod(to, pvp ? "pvp_damage_taken_pct" : "pve_damage_taken_pct"),
                90.0f); pct > 0.0f)
                mul *= 1.0f - pct / 100.0f;
        return mul;
    }

    class LegacyUnit final : public UnitScript
    {
    public:
        LegacyUnit() : UnitScript("EsteriaLegacyUnit", true, { UNITHOOK_MODIFY_RUN_SPEED_RATE,
            UNITHOOK_MODIFY_MELEE_DAMAGE, UNITHOOK_MODIFY_SPELL_DAMAGE_TAKEN, UNITHOOK_MODIFY_PERIODIC_DAMAGE_AURAS_TICK,
            UNITHOOK_MODIFY_HEAL_RECEIVED }) { }

        void ModifyMeleeDamage(Unit* target, Unit* attacker, uint32& damage) override
        {
            damage = uint32(damage * DamageMultiplier(target, attacker));
        }

        void ModifySpellDamageTaken(Unit* target, Unit* attacker, int32& damage, SpellInfo const* /*spell*/) override
        {
            if (damage > 0)
                damage = int32(damage * DamageMultiplier(target, attacker));
        }

        void ModifyPeriodicDamageAurasTick(Unit* target, Unit* attacker, uint32& damage, SpellInfo const* /*spell*/) override
        {
            damage = uint32(damage * DamageMultiplier(target, attacker));
        }

        // Healing done: the healer's context picks the set (only one of the two keys is ever on).
        void ModifyHealReceived(Unit* /*target*/, Unit* healer, uint32& heal, SpellInfo const* /*spell*/) override
        {
            Player const* by = healer ? healer->GetCharmerOrOwnerPlayerOrPlayerItself() : nullptr;
            if (!by)
                return;
            if (float const pct = sLegacyMgr->Mod(by, "pve_healing_pct") + sLegacyMgr->Mod(by, "pvp_healing_pct"); pct > 0.0f)
                heal = uint32(heal * (1.0f + pct / 100.0f));
        }

        // shortcut: Player::EnvironmentalDamage (falls, lava, slime, drowning, fatigue) is the only spell-less player
        // self-damage, so it is told apart here without a core hook; the combat log still prints the unreduced amount.
        uint32 DealDamage(Unit* attacker, Unit* victim, uint32 damage, DamageEffectType type) override
        {
            if (type != SELF_DAMAGE || attacker != victim || damage >= victim->GetMaxHealth())   // falling into the void still kills
                return damage;
            if (Player const* player = victim->ToPlayer())
                if (float const pct = std::min(sLegacyMgr->Mod(player, "env_damage_pct"), 90.0f); pct > 0.0f)
                    damage = uint32(damage * (1.0f - pct / 100.0f));
            return damage;
        }

        // Mounted run speed is ground mount speed.
        void ModifyRunSpeedRate(Unit const* unit, float& speed) override
        {
            Player const* player = unit->ToPlayer();
            if (!player)
                return;
            float pct = sLegacyMgr->Mod(player, "pvp_speed_pct");
            if (player->IsMounted())
                pct += sLegacyMgr->Mod(player, "mount_speed_pct") + sLegacyMgr->Mod(player, "pvp_mount_speed_pct");
            if (pct > 0.0f)
                speed *= 1.0f + pct / 100.0f;
        }
    };

    class LegacyCommands final : public CommandScript
    {
    public:
        LegacyCommands() : CommandScript("esteria_legacy_commandscript") { }

        ChatCommandTable GetCommands() const override
        {
            static ChatCommandTable legacyTable =
            {
                { "tree",   HandleTree,   SEC_PLAYER,        Console::No },
                { "buy",    HandleBuy,    SEC_PLAYER,        Console::No },
                { "respec", HandleRespec, SEC_PLAYER,        Console::No },
                { "info",  HandleInfo,  SEC_GAMEMASTER,    Console::No },
                { "addxp", HandleAddXp, SEC_GAMEMASTER,    Console::No },
                { "reset", HandleReset, SEC_ADMINISTRATOR, Console::No },
            };
            static ChatCommandTable root =
            {
                { "legacy", legacyTable },
            };
            return root;
        }

        static Player* Target(ChatHandler* handler)
        {
            Player* target = handler->getSelectedPlayerOrSelf();
            if (!sLegacyMgr->Tracks(target))
            {
                handler->SendSysMessage("Legacy is off, or the target is a bot.");
                return nullptr;
            }
            return target;
        }

        static Player* Self(ChatHandler* handler)
        {
            Player* self = handler->GetPlayer();
            if (!sLegacyMgr->Tracks(self))
            {
                handler->SendSysMessage("Legacy is not available right now.");
                return nullptr;
            }
            return self;
        }

        static bool HandleTree(ChatHandler* handler)
        {
            Player* self = Self(handler);
            LegacyAccount account;
            if (!self || !sLegacyMgr->Snapshot(self->GetSession()->GetAccountId(), account))
                return false;
            uint32 const rank = sLegacyMgr->RankForXp(account.xp);
            uint32 const spent = sLegacyMgr->PointsSpent(account);
            handler->PSendSysMessage("Legacy Rank {} ({} / {} XP). Points: {} available, {} spent.", rank, account.xp,
                sLegacyMgr->XpForRank(rank + 1), rank > spent ? rank - spent : 0, spent);
            for (auto const& [id, node] : sLegacyMgr->Nodes())
            {
                uint8 const have = account.talents.contains(id) ? account.talents.at(id) : 0;
                handler->PSendSysMessage("  [{}] {} {}/{} (tier {}): {}", id, node.name, have, node.maxRank, node.tier,
                    node.description);
            }
            handler->SendSysMessage("Buy a rank with .legacy buy <id>. Reset a tree with .legacy respec main|pvp.");
            return true;
        }

        static bool HandleBuy(ChatHandler* handler, uint16 nodeId)
        {
            Player* self = Self(handler);
            if (!self)
                return false;
            switch (sLegacyMgr->Buy(self, nodeId))
            {
                case LegacyBuyResult::Ok:
                {
                    auto const& node = sLegacyMgr->Nodes().at(nodeId);
                    handler->PSendSysMessage("Learned {} for every character on your account.", node.name);
                    return true;
                }
                case LegacyBuyResult::NoNode:        handler->SendSysMessage("There is no Legacy talent with that id."); break;
                case LegacyBuyResult::MaxRank:       handler->SendSysMessage("That talent is already at its highest rank."); break;
                case LegacyBuyResult::NeedsNode:     handler->SendSysMessage("Learn the talent it builds on first."); break;
                case LegacyBuyResult::NeedsTier:     handler->SendSysMessage("Spend more points in that branch to reach this tier."); break;
                case LegacyBuyResult::NeedsAffinity: handler->SendSysMessage("That talent needs more branch activity first."); break;
                case LegacyBuyResult::NoPoints:      handler->SendSysMessage("You have no Legacy Points to spend."); break;
                case LegacyBuyResult::Unloaded:      handler->SendSysMessage("Legacy is not available right now."); break;
            }
            return false;
        }

        static bool HandleRespec(ChatHandler* handler, std::string treeName, Optional<std::string> confirm)
        {
            Player* self = Self(handler);
            if (!self)
                return false;
            LegacyTree tree;
            if (treeName == "main")
                tree = LegacyTree::Main;
            else if (treeName == "pvp")
                tree = LegacyTree::PvP;
            else
            {
                handler->SendSysMessage("Usage: .legacy respec main|pvp [confirm]");
                return false;
            }
            uint32 const cost = sLegacyMgr->RespecCost(self, tree);
            if (!confirm || *confirm != "confirm")
            {
                handler->PSendSysMessage("Resetting your {} Legacy tree refunds every point in it and costs {} gold. "
                    "Type .legacy respec {} confirm to do it.", treeName, cost / GOLD, treeName);
                return true;
            }
            if (!self->HasEnoughMoney(cost))
            {
                handler->PSendSysMessage("You need {} gold to reset that tree.", cost / GOLD);
                return false;
            }
            if (!sLegacyMgr->Respec(self, tree))
            {
                handler->SendSysMessage("That tree has no talents to reset.");
                return false;
            }
            handler->PSendSysMessage("Your {} Legacy tree was reset for {} gold.", treeName, cost / GOLD);
            return true;
        }

        static bool HandleInfo(ChatHandler* handler)
        {
            Player* target = Target(handler);
            if (!target)
                return false;
            uint32 const accountId = target->GetSession()->GetAccountId();
            LegacyAccount account;
            if (!sLegacyMgr->Snapshot(accountId, account))
            {
                handler->SendSysMessage("No Legacy data is loaded for that account.");
                return false;
            }
            uint32 const rank = sLegacyMgr->RankForXp(account.xp);
            handler->PSendSysMessage("Legacy of account {}: Rank {}, {} / {} XP to next rank, {} XP earned today "
                "(capped), {} characters online, {} points spent.", accountId, rank, account.xp, sLegacyMgr->XpForRank(rank + 1),
                account.dailyXp, account.refs, sLegacyMgr->PointsSpent(account));
            return true;
        }

        static bool HandleAddXp(ChatHandler* handler, uint32 amount)
        {
            Player* target = Target(handler);
            if (!target)
                return false;
            uint64 const added = sLegacyMgr->GrantXp(target, amount, false);
            handler->PSendSysMessage("Added {} Legacy XP to {}'s account.", added, target->GetName());
            return true;
        }

        static bool HandleReset(ChatHandler* handler)
        {
            Player* target = Target(handler);
            if (!target)
                return false;
            sLegacyMgr->Reset(target->GetSession()->GetAccountId());
            handler->PSendSysMessage("Reset all Legacy progress for {}'s account.", target->GetName());
            return true;
        }
    };
}

void AddSC_esteria_legacy()
{
    new LegacyWorld();
    new LegacyAuctions();
    new LegacyGlue();
    new LegacyPlayer();
    new LegacyUnit();
    new LegacyCommands();
}
