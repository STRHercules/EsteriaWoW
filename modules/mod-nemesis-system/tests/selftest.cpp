// Self-test for ranks and roaming bosses. Not part of the module: it kills creatures and must never run on a real realm.
// Copy it into src/, call AddSC_nemesis_selftest() from nemesis_system_loader.cpp, build, and start that worldserver on a
// copy of the world database with NemesisSystem.RankUpCooldownSeconds = 0. CAP in the environment is the rank to stop at
// and must equal NemesisSystem.NpcMaxRank. Results are the SELFTEST lines in the server output, about 30 seconds in.
#include "CreatureScript.h"
#include "Creature.h"
#include "DBCStores.h"
#include "DatabaseEnv.h"
#include "Map.h"
#include "MapMgr.h"
#include "ObjectMgr.h"
#include "ScriptedCreature.h"
#include "SpellAuras.h"
#include "SpellMgr.h"
#include "TemporarySummon.h"
#include "Unit.h"
#include "World.h"
#include "WorldScript.h"
#include <cstdlib>
#include <map>

static uint32 T = 0, Phase = 0, Fails = 0;
static ObjectGuid Killer, Boss; static Map* M; static uint32 BaseHp; static float BaseScale;
#define SAY(...) LOG_ERROR("server.loading", "SELFTEST " __VA_ARGS__)
#define CHECK(c, what) do { bool ok = (c); if (!ok) ++Fails; SAY("{} {}", ok ? "ok  " : "FAIL", what); } while (0)

static uint32 RankOf(Unit* u) { uint32 found = 0, n = 0; for (uint32 r = 1; r <= 19; ++r) if (u->HasAura(9500210 + r)) { found = r; ++n; } return n > 1 ? 99 : found; }

static float Swing(Creature* c) { float a = 0, b = 0; c->CalculateMinMaxDamage(BASE_ATTACK, false, true, a, b, 0); return b; }
static float Bolt(Creature* c, Unit* t, uint32 spell) { SpellInfo const* i = sSpellMgr->GetSpellInfo(spell); SpellNonMeleeDamage d(c, t, i, SPELL_SCHOOL_MASK_HOLY); c->CalculateSpellDamageTaken(&d, 10000, i); return float(d.damage + d.absorb + d.resist); }

struct SelfTest : WorldScript
{
    SelfTest() : WorldScript("NemesisSelfTest", { WORLDHOOK_ON_UPDATE }) { }
    void OnUpdate(uint32 diff) override
    {
        T += diff;
        if (Phase == 0 && T > 15000) { Phase = 1; Ranks(); }
        else if (Phase == 1 && T > 25000) { Phase = 2; AfterDeath(); }
        else if (Phase == 2 && T > 30000) { Phase = 3; Roster(); }
        else if (Phase >= 3 && T > 30000 + (Phase - 2) * 120000 && Phase < 18) { ++Phase; Where(); }
    }
    void Ranks()
    {
        M = sMapMgr->CreateBaseMap(0);
        std::vector<ObjectGuid::LowType> spots;
        for (auto const& [id, d] : sObjectMgr->GetAllCreatureData())
            if (d.mapid == 0 && d.posX > -10100 && d.posX < -8900 && d.posY > -1300 && d.posY < 700) M->LoadGrid(d.posX, d.posY);
        Creature* killer = nullptr;
        for (auto const& [id, c] : M->GetCreatureBySpawnIdStore()) if (c->GetEntry() == 118 && c->IsAlive()) { killer = c; break; }
        if (!killer) { CHECK(false, "found a killer"); return; }
        killer->setActive(true); Killer = killer->GetGUID(); BaseHp = killer->GetMaxHealth(); BaseScale = killer->GetObjectScale();
        std::vector<Creature*> v;
        for (auto const& [id, c] : M->GetCreatureBySpawnIdStore())
            if (c != killer && c->IsAlive() && !c->IsCritter() && !c->IsTrigger() && !killer->IsFriendlyTo(c) && c->GetLevel() + 5 >= killer->GetLevel() && c->GetEntry() != 118) v.push_back(c);
        SAY("killer level {} hp {} scale {} dmg {:.1f}, {} possible victims", killer->GetLevel(), BaseHp, BaseScale, killer->GetWeaponDamageRange(BASE_ATTACK, MAXDAMAGE), v.size());
        
        for (int i = 0; i < 10; ++i) if (Creature* s = M->SummonCreature(299, killer->GetPosition())) { s->SetLevel(10); Unit::Kill(killer, s); }
        CHECK(RankOf(killer) == 0, "ten summoned victims give no rank");
        for (int i = 0; i < 8; ++i) { Unit::Kill(killer, v[0]); v[0]->Respawn(true); }
        CHECK(RankOf(killer) == 0, "the same victim eight times gives no rank");
        float const swing0 = Swing(killer), bolt0 = Bolt(killer, v.back(), 585), cleave0 = Bolt(killer, v.back(), 15496);
        SAY("base spell {} weapon ability {} victim alive {}", bolt0, cleave0, v.back()->IsAlive());
        size_t next = 1; uint32 kills = 1; uint32 const cap = getenv("CAP") ? atoi(getenv("CAP")) : 6;
        while (next < v.size() && kills < cap * 5 + 15)
        {
            Unit::Kill(killer, v[next++]); ++kills;
            if (kills == 5)
            {
                for (size_t i = 0; i < 5; ++i) { v[i]->Respawn(true); Unit::Kill(killer, v[i]); }
                CHECK(RankOf(killer) == 1, "victims that respawn do not count again");
            }
            uint32 const want = std::min(kills / 5, cap), got = RankOf(killer);
            if (kills % 5 == 0 || got != want)
                CHECK(got == want, Acore::StringFormat("after {} kills rank {} (want {}), hp x{:.2f}, swing x{:.2f}, spell x{:.2f}, weapon ability x{:.2f}, scale x{:.2f}", kills, got, want, float(killer->GetMaxHealth()) / BaseHp, Swing(killer) / swing0, Bolt(killer, v.back(), 585) / bolt0, Bolt(killer, v.back(), 15496) / cleave0, killer->GetObjectScale() / BaseScale));
        }
        CHECK(RankOf(killer) == cap, "stops at the cap");
        Swing0 = swing0; Unit::Kill(nullptr, killer);
    }
    float Swing0 = 0;
    void AfterDeath()
    {
        Creature* k = M->GetCreature(Killer);
        if (!k) { CHECK(false, "killer still there"); return; }
        CHECK(!k->IsAlive() && RankOf(k) == 0, "death removes the rank aura");
        k->Respawn(true);
        CHECK(Swing(k) <= Swing0 * 1.2f, "respawns with plain damage");
        CHECK(RankOf(k) == 0 && k->GetMaxHealth() <= BaseHp * 1.2f && k->GetObjectScale() == BaseScale, Acore::StringFormat("respawns plain: hp {} (was {}), scale {}", k->GetMaxHealth(), BaseHp, k->GetObjectScale()));
    }
    void Roster()
    {
        QueryResult r = WorldDatabase.Query("SELECT b.entry, b.source, b.is_group, b.name FROM roaming_boss b");
        std::map<uint32, std::vector<CreatureData const*>> pts;
        for (auto const& [id, d] : sObjectMgr->GetAllCreatureData()) pts[d.id].push_back(&d);
        uint32 n = 0, out = 0, tried = 0;
        do
        {
            Field* f = r->Fetch(); uint32 e = f[0].Get<uint32>(); auto& p = pts[f[1].Get<uint32>()]; uint32 o = 0, t = 0; std::string info;
            for (size_t i = 0; i < p.size(); i += std::max<size_t>(1, p.size() / 4))
            {
                Creature* c = sMapMgr->CreateBaseMap(p[i]->mapid)->SummonCreature(e, Position(p[i]->posX, p[i]->posY, p[i]->posZ, 0));
                if (!c) continue;
                ++t; if (c->IsOutdoors()) ++o;
                if (info.empty())
                {
                    AreaTableEntry const* z = sAreaTableStore.LookupEntry(c->GetZoneId());
                    info = Acore::StringFormat("lvl {} hp {} dmg {:.0f} swing scale {:.1f} zone {}", c->GetLevel(), c->GetMaxHealth(), c->GetWeaponDamageRange(BASE_ATTACK, MAXDAMAGE), c->GetObjectScale(), z ? z->area_name[0] : "?");
                    if (!c->HasAura(f[2].Get<bool>() ? 31951 : 31309)) { ++Fails; info += " NOAURA"; }
                    if (c->GetFaction() != 14) { ++Fails; info += " FACTION"; }
                    if (n == 0) Unit::Kill(nullptr, c);
                }
                if (n) c->DespawnOrUnsummon();
            }
            SAY("boss {} {} {} outdoors {}/{} {}", e, f[3].Get<std::string>(), f[2].Get<bool>() ? "GROUP" : "solo", o, t, info);
            ++n; out += o; tried += t;
        } while (r->NextRow());
        SAY("bosses {} outdoors {}/{}", n, out, tried);
        auto& p = pts[1188]; if (Creature* c = M->SummonCreature(9991006, Position(p[0]->posX, p[0]->posY, p[0]->posZ, 0))) { c->setActive(true); Boss = c->GetGUID(); }
        CHECK(Fails == 0, "all checks");
    }
    void Where()
    {

        if (Creature* c = M->GetCreature(Boss)) SAY("Kolgrum at {:.0f} {:.0f} {:.0f} moving {} alive {}", c->GetPositionX(), c->GetPositionY(), c->GetPositionZ(), c->isMoving(), c->IsAlive());
    }
};
void AddSC_nemesis_selftest() { new SelfTest(); }
