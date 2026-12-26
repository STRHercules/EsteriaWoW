"""Can a player start, do and finish each imported quest? What fails is disabled with its reason; what followed it is
joined to what came before it, so that one missing step does not end a storyline.

  python quests.py      # after transform.py; writes `disables` rows and the quest_state table (region, state, reason)

States: ready; simplified (it can be finished, but Retail asked for more than Esteria shows); blocked (disabled).
"""
import sqlite3
import struct
from collections import Counter, defaultdict

from snapshot import WORK
from transform import DBC, SCHEMA, defaults

ATTACKABLE = 7  # a neutral faction: can be fought, never starts it
BLOCKING_FLAGS = 0x2 | 0x80 | 0x100 | 0x2000000  # not attackable, not attackable 1, immune to players, not selectable
FRIENDLY = 0x1 | 0x2 | 0x4  # players, Alliance and Horde: one side on Esteria
QUEST_REWARDED, QUEST_TAKEN = 8, 9
BACK = 180  # seconds
NONE, COMPLETE, TAKEN, REWARDED = 1, 2, 8, 64  # a player's stage in a quest, as condition 47 masks it


def friendly_factions(live: sqlite3.Connection) -> set[int]:
    out = set()
    paths = [DBC / "FactionTemplate.dbc", *sorted((DBC / "cont").glob("FactionTemplate.dbc1*"))]
    for path in paths:
        data = path.read_bytes()
        _m, count, fields, size, _s = struct.unpack_from("<4s4I", data)
        for i in range(count):
            r = struct.unpack_from(f"<{fields}I", data, 20 + i * size)
            if r[4] & FRIENDLY or r[3] & 6:
                out.add(r[0])
    return out


def hostile_factions() -> set[int]:
    """Attack players on sight. Fighting only the other of the two old sides does not count: Esteria has one."""
    out = set()
    for path in [DBC / "FactionTemplate.dbc", *sorted((DBC / "cont").glob("FactionTemplate.dbc1*"))]:
        data = path.read_bytes()
        _m, count, fields, size, _s = struct.unpack_from("<4s4I", data)
        for i in range(count):
            r = struct.unpack_from(f"<{fields}I", data, 20 + i * size)
            if r[5] & 1 or r[5] & 6 == 6:
                out.add(r[0])
    return out


def hiding_spells() -> set[int]:
    """Spells that make the one who has them invisible or stealthed."""
    out = set()
    for path in [DBC / "Spell.dbc", *sorted((DBC / "cont").glob("Spell.dbc1*"))]:
        data = path.read_bytes()
        _m, count, _fields, size, _s = struct.unpack_from("<4s4I", data)
        for i in range(count):
            at = 20 + i * size
            if {16, 18} & set(struct.unpack_from("<3I", data, at + 4 * 95)):
                out.add(struct.unpack_from("<I", data, at)[0])
    return out


class Quests:
    def __init__(self, db: sqlite3.Connection, live: sqlite3.Connection):
        self.db, self.live = db, live
        db.row_factory = sqlite3.Row
        self.all = {r["ID"]: dict(r) | dict(a) for r in db.execute("SELECT * FROM quest_template")
                    for a in db.execute("SELECT * FROM quest_template_addon WHERE ID=?", (r["ID"],))}
        self.on_live = {r[0] for r in live.execute("SELECT ID FROM quest_template")}
        ids = lambda sql, source=db: {r[0] for r in source.execute(sql)}  # noqa: E731
        self.spawned = {k: ids(f"SELECT DISTINCT id FROM {k}") | ids(f"SELECT DISTINCT id FROM {k}", live) for k in ("creature", "gameobject")}
        scripts = [dict(r) for r in db.execute("SELECT * FROM smart_scripts")]
        self.spawned["creature"] |= {s["action_param1"] for s in scripts if s["action_type"] == 12}
        self.spawned["gameobject"] |= {s["action_param1"] for s in scripts if s["action_type"] == 50}
        self.credited = {s["action_param1"] for s in scripts if s["action_type"] == 33}
        self.explored = {s["action_param1"] for s in scripts if s["action_type"] in (15, 26)}
        self.given = {s["action_param1"] for s in scripts if s["action_type"] == 56}
        self.creatures = {r["entry"]: dict(r) for r in db.execute("SELECT * FROM creature_template")}
        for r in self.creatures.values():
            if r["entry"] in self.spawned["creature"]:
                self.credited |= {r["KillCredit1"], r["KillCredit2"]} - {0}
        self.objects = {r["entry"]: dict(r) for r in db.execute("SELECT * FROM gameobject_template")}
        self.items = {r["entry"]: dict(r) for r in db.execute("SELECT entry,name,startquest FROM item_template")}
        self.live_items = ids("SELECT entry FROM item_template", live)
        self.sources = self.item_sources()
        self.friendly, self.blocked, self.simple, self.pacified = friendly_factions(live), {}, defaultdict(list), set()
        self.helpers, self.hunted = defaultdict(list), {}
        self.starts, self.ends = defaultdict(set), defaultdict(set)
        for kind in ("creature", "gameobject"):
            for table, into in ((f"{kind}_queststarter", self.starts), (f"{kind}_questender", self.ends)):
                for r in db.execute(f"SELECT id,quest FROM {table}"):
                    into[r["quest"]].add((kind, r["id"]))

    def item_sources(self) -> set[int]:
        """Items a player can get somewhere: loot of what stands in the world, shops, scripts."""
        db, out = self.db, set(self.given)
        refs = defaultdict(set)
        for r in db.execute("SELECT Entry,Item,Reference FROM reference_loot_template"):
            refs[r["Entry"]].add((r["Item"], r["Reference"]))
        for r in self.live.execute("SELECT Entry,Item FROM reference_loot_template"):
            refs[r[0]].add((r[1], 0))

        def take(table: str, entries: set[int]) -> None:
            todo = [(r["Item"], r["Reference"]) for r in db.execute(f"SELECT Entry,Item,Reference FROM {table}") if r["Entry"] in entries]
            seen = set()
            while todo:
                item, ref = todo.pop()
                if ref and ref not in seen:
                    seen.add(ref)
                    todo += refs[ref]
                elif not ref:
                    out.add(item)
        alive = [r for e, r in self.creatures.items() if e in self.spawned["creature"]]
        take("creature_loot_template", {r["lootid"] for r in alive})
        take("skinning_loot_template", {r["skinloot"] for r in alive})
        take("gameobject_loot_template", {r["Data1"] for e, r in self.objects.items() if e in self.spawned["gameobject"] and r["type"] in (3, 25)})
        out |= {r["item"] for r in db.execute("SELECT entry,item FROM npc_vendor") if r["entry"] in self.spawned["creature"]}
        return out | {r[0] for table in ("creature_loot_template", "gameobject_loot_template") for r in self.live.execute(f"SELECT Item FROM {table}")}

    def block(self, quest: int, reason: str) -> None:
        self.blocked.setdefault(quest, reason)

    def objectives(self) -> None:
        for q, r in self.all.items():
            given = {r["StartItem"], *(r[f"ItemDrop{i}"] for i in range(1, 5))}
            asked = False
            for i in range(1, 5):
                target = r[f"RequiredNpcOrGo{i}"]
                if not target:
                    continue
                asked = True
                if target > 0:
                    self.hunted[target] = max(self.hunted.get(target, 0), r[f"RequiredNpcOrGoCount{i}"])
                if target < 0:
                    if -target not in self.spawned["gameobject"]:
                        self.block(q, f"object {-target} to use stands nowhere")
                    elif -target in self.objects and self.objects[-target]["type"] not in (3, 10, 22) and -target not in self.credited:
                        self.block(q, f"object {-target} ({self.objects[-target]['name']}) cannot be used")
                elif target in self.credited:
                    continue
                elif target not in self.spawned["creature"]:
                    self.block(q, f"creature {target} ({self.creatures.get(target, {}).get('name', '?')}) stands nowhere and nothing gives its credit")
                elif target in self.creatures:
                    c = self.creatures[target]
                    if c["faction"] in self.friendly:
                        self.helpers[target].append((q, r[f"RequiredNpcOrGoCount{i}"]))
                    else:
                        if c["unit_flags"] & BLOCKING_FLAGS:
                            self.pacified.add(target)
            for i in range(1, 7):
                item = r[f"RequiredItemId{i}"]
                if not item:
                    continue
                asked = True
                if item not in self.items and item not in self.live_items:
                    self.block(q, f"item {item} does not exist")
                elif item not in self.sources and item not in given:
                    self.block(q, f"item {item} ({self.items.get(item, {}).get('name', '?')}) drops nowhere")
            if r["SpecialFlags"] & 2:
                asked = True
                if q not in self.explored:
                    self.block(q, "waits for an event no script gives")
            if r["RequiredPlayerKills"]:
                self.block(q, "asks for player kills")
            if not asked:
                self.simple[q].append("delivery")

    def people(self) -> None:
        by_item = {r["startquest"] for r in self.items.values() if r["startquest"] and r["entry"] in self.sources}
        here = lambda who: any(e in self.spawned[k] for k, e in who)  # noqa: E731
        for q in self.all:
            if not here(self.ends[q]):
                self.block(q, "nobody in the world ends it" if self.ends[q] else "no donor says who ends it")
        more = True
        while more:  # a quest that only another one hands on ends with that one
            more, offered = False, {r["RewardNextQuest"] for q, r in self.all.items() if q not in self.blocked}
            for q in self.all.keys() - offered - by_item - self.blocked.keys():
                if not here(self.starts[q]):
                    self.block(q, "its giver stands nowhere" if self.starts[q] else "no donor says who gives it")
                    more = True

    def chains(self) -> int:
        """Drops prerequisites that cannot be met and hands on those of the blocked quests. Returns the joins made."""
        joined, known = 0, lambda q: q in self.all or q in self.on_live  # noqa: E731

        def before(q: int) -> int:
            seen = set()
            while q in self.blocked and q not in seen:
                seen.add(q)
                q = abs(self.all[q]["PrevQuestID"])
            return q if known(q) and q not in self.blocked else 0
        waits = defaultdict(set)
        for q, r in self.all.items():
            if known(abs(r["NextQuestID"])):
                waits[abs(r["NextQuestID"])].add(q)
        for q, r in self.all.items():
            prev = r["PrevQuestID"]
            if prev and (abs(prev) in self.blocked or not known(abs(prev))):
                r["PrevQuestID"] = before(abs(prev)) if abs(prev) in self.blocked else 0
                r["PrevQuestID"] = 0 if r["PrevQuestID"] == q else r["PrevQuestID"]
                joined += 1
            if waits[q] and waits[q] <= self.blocked.keys():
                r["PrevQuestID"] = r["PrevQuestID"] or next((p for w in sorted(waits[q]) if (p := before(w)) and p != q), 0)
                joined += 1
            for column in ("NextQuestID", "RewardNextQuest", "BreadcrumbForQuestId"):
                if r[column] and (not known(abs(r[column])) or abs(r[column]) in self.blocked):
                    r[column] = 0
            if q in self.blocked:
                r["NextQuestID"] = r["ExclusiveGroup"] = 0
        for rowid, q in self.db.execute(f"SELECT rowid,ConditionValue1 FROM conditions WHERE SourceTypeOrReferenceId=19 AND ConditionTypeOrReference={QUEST_REWARDED} "
                                        "AND NegativeCondition=0").fetchall():
            if q in self.blocked:
                self.db.execute("DELETE FROM conditions WHERE rowid=?", (rowid,))
                joined += 1
        return joined

    def loops(self) -> int:
        """Opens chains that lead back to themselves, by either kind of link, at the lowest-level, first-numbered quest. Returns how many."""
        opened = 0
        while True:
            before, stuck = self.before(), self.all.keys() - self.reach() - self.blocked.keys()
            for q in sorted(stuck):
                path, x = [], q
                while x is not None and x not in path:
                    path.append(x)
                    x = min(before[x] & stuck, default=None)
                if x is not None:
                    break
            else:
                return opened
            ring = path[path.index(x):]
            first = min(ring, key=lambda i: (self.all[i]["MinLevel"], self.all[i]["QuestLevel"], i))
            last = self.all[ring[(ring.index(first) + 1) % len(ring)]]
            if abs(self.all[first]["PrevQuestID"]) == last["ID"]:
                self.all[first]["PrevQuestID"] = 0
            if abs(last["NextQuestID"]) == first:
                last["NextQuestID"] = 0
            opened += 1

    def unveil(self) -> int:
        """Whoever a quest needs is visible: Retail showed them by phase, or to who had the quest."""
        need = {e for who in (self.starts, self.ends) for q, people in who.items() if q not in self.blocked for kind, e in people if kind == "creature"}
        need |= {r[f"RequiredNpcOrGo{i}"] for q, r in self.all.items() if q not in self.blocked for i in range(1, 5)}
        # mod-battlemon turns every critter into a wild Pokemon; those a quest needs become beasts, which it leaves alone
        for (e,) in self.db.execute("SELECT entry FROM creature_template WHERE type=8 AND (KillCredit1>0 OR KillCredit2>0 OR lootid IN (SELECT Entry FROM creature_loot_template WHERE QuestRequired=1) "
                                    "OR entry IN (SELECT entryorguid FROM smart_scripts WHERE source_type=0 AND action_type IN (15,26,33,56)))").fetchall():
            need.add(e)
        self.db.executemany("UPDATE creature_template SET type=1 WHERE type=8 AND entry=?", [(e,) for e in need if e > 0])
        hiding, n = hiding_spells(), 0
        spawn = {r["guid"]: r["id"] for r in self.db.execute("SELECT guid,id FROM creature")}
        for table, key in (("creature_template_addon", "entry"), ("creature_addon", "guid")):
            for r in self.db.execute(f"SELECT {key} k,auras FROM {table} WHERE IFNULL(auras,'')<>''").fetchall():
                auras = str(r["auras"]).split()
                left = [a for a in auras if int(a) not in hiding]
                if left != auras and (spawn.get(r["k"]) if key == "guid" else r["k"]) in need:
                    self.db.execute(f"UPDATE {table} SET auras=? WHERE {key}=?", (" ".join(left), r["k"]))
                    n += 1
        return n

    def help(self) -> None:
        """Friends are spoken to, not killed. With several wanted, each goes away for a while after being spoken to,
        unless too few stand in the world: then the same one counts again."""
        db = self.db
        columns = [c[1] for c in db.execute("PRAGMA table_info(smart_scripts)")]
        rules = [c[1] for c in db.execute("PRAGMA table_info(conditions)")]
        stand = dict(db.execute("SELECT id,COUNT(*) FROM creature GROUP BY id").fetchall())
        for e, wanted in sorted(self.helpers.items()):
            wanted = [(q, n) for q, n in wanted if q not in self.blocked]
            if not wanted:
                continue
            c = self.creatures[e]
            leaves = 1 < max(n for _q, n in wanted) <= stand.get(e, 0) and not c["npcflag"] & 0x3F82
            rows = [dict(id=950, link=951 if leaves else 0, event_type=64, event_param1=1, action_type=33, action_param1=e, target_type=7,
                         comment="Stand-in: speaking to them is the objective")]
            if leaves:
                rows.append(dict(id=951, event_type=61, action_type=41, action_param1=1000, action_param2=20, target_type=1, comment="Stand-in: helped, leaves for a while"))
            for r in rows:
                r = defaults("smart_scripts") | r | dict(entryorguid=e, source_type=0, event_chance=100, _region=c["_region"])
                db.execute(f"INSERT OR REPLACE INTO smart_scripts ({','.join(columns)}) VALUES ({','.join('?' * len(columns))})", [r[k] for k in columns])
            for n, (q, _need) in enumerate(wanted):
                r = defaults("conditions") | dict(SourceTypeOrReferenceId=22, SourceGroup=951, SourceEntry=e, SourceId=0, ElseGroup=n, ConditionTypeOrReference=QUEST_TAKEN,
                                                  ConditionValue1=q, Comment="world_population: only for who has the quest", _region=c["_region"])
                db.execute(f"INSERT OR REPLACE INTO conditions ({','.join(rules)}) VALUES ({','.join('?' * len(rules))})", [r[k] for k in rules])
            db.execute(f"UPDATE creature_template SET npcflag=npcflag|1,AIName='SmartAI',ScriptName='',unit_flags=unit_flags & ~{0x2000000} WHERE entry=?", (e,))
            db.execute(f"UPDATE creature SET unit_flags=unit_flags & ~{0x2000000} WHERE id=?", (e,))

    def before(self) -> dict[int, set[int]]:
        """quest -> the quests of which the core wants ANY one rewarded first: its own prerequisite and all that name it as next."""
        out = defaultdict(set)
        for q, r in self.all.items():
            if r["PrevQuestID"]:
                out[q].add(abs(r["PrevQuestID"]))
            if r["NextQuestID"] and q not in self.blocked:
                out[abs(r["NextQuestID"])].add(q)
        return out

    def shown(self) -> dict[tuple, list[list]]:
        """(kind, entry) -> the ways to be shown to a player, each a list of rules that all have to hold.
        Retail's phases are rules on quests here; whoever is not in the result is always there."""
        groups, ruled = defaultdict(lambda: defaultdict(list)), defaultdict(set)
        for r in self.db.execute("SELECT rowid,* FROM conditions WHERE SourceTypeOrReferenceId=30"):
            who = ("creature", "gameobject")[r["SourceGroup"]], r["SourceEntry"]
            groups[who][r["SourceId"], r["ElseGroup"]].append(r)
            ruled[who].add(r["SourceId"])
        for kind, entry in list(groups):  # one spawn without a rule, and they are always there
            if 0 not in ruled[kind, entry] and self.db.execute(f"SELECT COUNT(*) FROM {kind} WHERE id=?", (entry,)).fetchone()[0] > len(ruled[kind, entry]):
                del groups[kind, entry]
        return {who: list(ways.values()) for who, ways in groups.items()}

    def past(self) -> dict[int, set[int]]:
        """quest -> the quests that are certainly handed in before it can be taken."""
        before, out = self.before(), {}

        def walk(q: int, seen: tuple = ()) -> set[int]:
            if q not in out:
                if q in seen or len(before[q]) != 1:
                    return set()
                p = next(iter(before[q]))
                out[q] = {p} | walk(p, (*seen, q))
            return out[q]
        return {q: walk(q) for q in self.all}

    def hidden(self) -> int:
        """Lifts the phase of givers and enders nobody could ever see: it waits for a blocked quest, or for the quest itself. Returns how many."""
        lifted = 0
        while True:
            shown, got, more = self.shown(), set(self.on_live), True
            chain, before, past = self.reach(), self.before(), self.past()
            goals = {q: [("creature", r[f"RequiredNpcOrGo{i}"]) for i in range(1, 5) if ("creature", r[f"RequiredNpcOrGo{i}"]) in shown] for q, r in self.all.items()}

            def holds(r, q: int, stage: int) -> bool:  # a rule, for a player who is at `stage` of quest q
                c, p, mask = r["ConditionTypeOrReference"], r["ConditionValue1"], r["ConditionValue2"]
                if c not in (8, 9, 14, 28, 47, 48):
                    return True
                at = stage if p == q else REWARDED if p in past[q] else 0  # noqa: B023
                if not at:  # some other quest: a wish for progress there has to be possible, everything else is up to the player
                    wants = c in (8, 9, 28, 48) or (c == 47 and not mask & NONE)
                    return bool(r["NegativeCondition"]) or not wants or p in got or p in chain and not (c == 8 or (c == 47 and not mask & (TAKEN | COMPLETE)))  # noqa: B023
                if c == 48:
                    true = at == TAKEN or (at == COMPLETE and r["ConditionValue3"] > 0)
                else:
                    true = bool(at & {8: REWARDED, 9: TAKEN, 14: NONE, 28: COMPLETE, 47: mask}[c])
                return true != bool(r["NegativeCondition"])

            def sees(who: tuple, q: int, stage: int) -> bool:
                return who not in shown or any(all(holds(r, q, stage) for r in rows) for rows in shown[who])  # noqa: B023
            while more:
                more = False
                for q in chain - got:
                    if (not self.starts[q] or any(sees(w, q, NONE) for w in self.starts[q])) and any(sees(w, q, COMPLETE) for w in self.ends[q]) and all(sees(w, q, TAKEN) for w in goals[q]) and \
                            (not before[q] or before[q] & got):
                        got.add(q)
                        more = True
            for q in sorted(chain - got):
                if before[q] and not before[q] & got:
                    continue  # its forerunner comes first
                blind = [w for end, people in ((NONE, self.starts[q]), (COMPLETE, self.ends[q])) if people and not any(sees(w, q, end) for w in people) for w in people]
                blind += [w for w in goals[q] if not sees(w, q, TAKEN)]
                if blind:
                    self.db.executemany("DELETE FROM conditions WHERE rowid=?", [(r["rowid"],) for w in blind for rows in shown.get(w, ()) for r in rows])
                    lifted += len(set(blind))
                    break
            else:
                self.db.execute("DROP TABLE IF EXISTS quest_stage")
                self.db.execute("CREATE TABLE quest_stage (quest INTEGER, after INTEGER)")  # for playtest.py: whom this quest needs appears after that one
                for q in chain:
                    for people in (self.starts[q], self.ends[q], goals[q]):
                        ways = [{r["ConditionValue1"] for r in rows if not r["NegativeCondition"] and r["ConditionTypeOrReference"] in (8, 47) and
                                 (r["ConditionTypeOrReference"] == 8 or not r["ConditionValue2"] & NONE)} for w in people for rows in shown.get(w, [()])]
                        self.db.executemany("INSERT INTO quest_stage VALUES (?,?)", [(q, a) for a in min(ways, key=len, default=()) if a != q])
                return lifted

    def reach(self) -> set[int]:
        """Quests whose chain leads back to one without a prerequisite."""
        groups = defaultdict(set)
        for q, r in self.all.items():
            if r["ExclusiveGroup"] < 0:
                groups[r["ExclusiveGroup"]].add(q)
        before, got, more = self.before(), set(), True

        def met(prev: int) -> bool:
            if prev in self.on_live:
                return True
            g = self.all[prev]["ExclusiveGroup"] if prev in self.all else 0
            return prev in got and (g >= 0 or groups[g] - self.blocked.keys() <= got)
        while more:
            more = False
            for q in self.all:
                if q not in got and q not in self.blocked and (not before[q] or any(met(p) for p in before[q])):
                    got.add(q)
                    more = True
        return got

    def givers(self) -> int:
        """Whoever gives or ends a quest does not attack: Retail had the player in disguise, or in another phase."""
        hostile, kill, n = hostile_factions(), {r[f"RequiredNpcOrGo{i}"] for r in self.all.values() for i in range(1, 5)}, 0
        for who in (self.starts, self.ends):
            for q, people in who.items():
                for kind, e in people:
                    c = self.creatures.get(e) if kind == "creature" and q not in self.blocked else None
                    if c and c["faction"] in hostile:
                        c["faction"] = ATTACKABLE if e in kill else 35
                        self.db.execute("UPDATE creature_template SET faction=? WHERE entry=?", (c["faction"], e))
                        n += 1
        return n

    def merge(self) -> int:
        """The core counts a target for the first slot that names it only: a second slot could never fill."""
        merged = 0
        for q, r in self.all.items():
            for kind, slots, number in (("RequiredNpcOrGo", 4, "RequiredNpcOrGoCount"), ("RequiredItemId", 6, "RequiredItemCount")):
                seen = set()
                for i in range(1, slots + 1):
                    if r[f"{kind}{i}"] and r[f"{kind}{i}"] in seen:
                        r[f"{kind}{i}"] = r[f"{number}{i}"] = 0
                        self.db.execute(f"UPDATE quest_template SET {kind}{i}=0,{number}{i}=0 WHERE ID=?", (q,))
                        merged += 1
                    seen.add(r[f"{kind}{i}"])
        return merged

    def unhide(self) -> int:
        """Nothing a quest needs may vanish because another step of that quest was done first; Retail had a phase of its own for that."""
        gone = []
        for r in self.db.execute("SELECT rowid,* FROM conditions WHERE SourceTypeOrReferenceId=30 AND ConditionTypeOrReference=48 AND NegativeCondition=(ConditionValue3>0)").fetchall():
            quest, who = self.all.get(r["ConditionValue1"]), r["SourceEntry"]
            c = self.creatures.get(who, {})
            targets = {-who} if r["SourceGroup"] else {who, c.get("KillCredit1"), c.get("KillCredit2")} - {0, None}
            slots = {i for i in range(4) if quest and quest[f"RequiredNpcOrGo{i + 1}"] in targets}
            if slots and r["ConditionValue2"] not in slots:
                gone.append((r["rowid"],))
        self.db.executemany("DELETE FROM conditions WHERE rowid=?", gone)
        return len(gone)

    def run(self) -> None:
        merged, steps = self.merge(), self.unhide()
        self.objectives()
        self.people()
        joined = self.chains()
        opened = self.loops()
        got, before = self.reach(), self.before()
        for q in sorted(self.all.keys() - got - self.blocked.keys()):  # an "all of these" group that waits for its own follow-up
            for prev in before[q] & got & self.all.keys():
                self.all[prev]["ExclusiveGroup"] = 0
                opened += 1
        for q in self.all.keys() - self.reach() - self.blocked.keys():
            self.block(q, f"its chain never starts (after quest {abs(self.all[q]['PrevQuestID'])})")
        self.chains()
        for q, r in self.all.items():  # the core stops offering a quest once the one it names as next was taken
            after = self.all.get(r["RewardNextQuest"])
            if after and abs(after["PrevQuestID"]) != q and abs(r["NextQuestID"]) != after["ID"]:
                if after["PrevQuestID"] == 0 and not self.starts[after["ID"]]:
                    after["PrevQuestID"] = q  # offered by the hand-in of this one alone
                else:
                    r["RewardNextQuest"] = 0
        peaceful, seen, phases = self.givers(), self.unveil(), self.hidden()
        db = self.db
        for q, r in self.all.items():
            db.execute("UPDATE quest_template_addon SET PrevQuestID=?,NextQuestID=?,ExclusiveGroup=?,BreadcrumbForQuestId=? WHERE ID=?",
                       (r["PrevQuestID"], r["NextQuestID"], r["ExclusiveGroup"], r["BreadcrumbForQuestId"], q))
            db.execute("UPDATE quest_template SET RewardNextQuest=? WHERE ID=?", (r["RewardNextQuest"], q))
        for e in self.pacified:
            db.execute(f"UPDATE creature_template SET faction={ATTACKABLE},unit_flags=unit_flags & ~{BLOCKING_FLAGS} WHERE entry=?", (e,))
            db.execute(f"UPDATE creature SET unit_flags=unit_flags & ~{BLOCKING_FLAGS} WHERE id=?", (e,))
        self.help()
        counts = dict(db.execute("SELECT id,COUNT(*) FROM creature GROUP BY id").fetchall())
        carriers = defaultdict(set)
        for e, c in self.creatures.items():
            for target in (e, c["KillCredit1"], c["KillCredit2"]):
                carriers[target].add(e)
        for target, need in self.hunted.items():  # more wanted than stand in the world: they come back at once
            if 0 < sum(counts.get(e, 0) for e in carriers[target]) < need:
                db.executemany("UPDATE creature SET spawntimesecs=20 WHERE id=?", [(e,) for e in sorted(carriers[target])])
        quick = self.waited_for()
        self.shared()
        self.simplified()
        columns = [*SCHEMA["disables"]["columns"], "_region"]
        db.execute("DROP TABLE IF EXISTS disables")
        db.execute(f"CREATE TABLE disables ({','.join(columns)}, PRIMARY KEY (sourceType,entry))")
        db.execute("DROP TABLE IF EXISTS quest_state")
        db.execute("CREATE TABLE quest_state (quest INTEGER PRIMARY KEY, title, region, state, reason)")
        for q, r in sorted(self.all.items()):
            state = "blocked" if q in self.blocked else "simplified" if self.simple.get(q) else "ready"
            reason = self.blocked.get(q) or "; ".join(self.simple.get(q, ()))
            db.execute("INSERT INTO quest_state VALUES (?,?,?,?,?)", (q, r["LogTitle"], r["_region"], state, reason))
            if q in self.blocked:
                row = defaults("disables") | dict(sourceType=1, entry=q, comment=f"world_population: {reason}"[:255], _region=r["_region"])
                db.execute(f"INSERT INTO disables VALUES ({','.join('?' * len(columns))})", [row[c] for c in columns])
        db.commit()
        print({"quests": len(self.all), "joined": joined, "loops opened": opened, "repeated targets": merged, "steps no longer hidden": steps, "made attackable": len(self.pacified), "helped by speaking": len(self.helpers), "hostile givers calmed": peaceful, "made visible": seen, "phases lifted": phases, "sooner back": quick, **Counter(
            r[0] for r in db.execute("SELECT state FROM quest_state"))})

    def waited_for(self) -> int:
        """Quest targets, item carriers and quest objects come back within three minutes: Retail shows each player their own, here all share one."""
        wanted = "SELECT CASE WHEN {0} THEN RequiredNpcOrGo{1} ELSE -RequiredNpcOrGo{1} END FROM quest_template JOIN quest_state0 ON quest=ID WHERE RequiredNpcOrGo{1}{2}0"
        self.db.execute("CREATE TEMP TABLE IF NOT EXISTS quest_state0 (quest INTEGER PRIMARY KEY)")
        self.db.execute("DELETE FROM quest_state0")
        self.db.executemany("INSERT INTO quest_state0 VALUES (?)", [(q,) for q in self.all if q not in self.blocked])
        people = " UNION ".join(wanted.format(1, i, ">") for i in range(1, 5))
        things = " UNION ".join(wanted.format(0, i, "<") for i in range(1, 5))
        n = self.db.execute(f"UPDATE creature SET spawntimesecs={BACK} WHERE spawntimesecs>{BACK} AND id IN (SELECT entry FROM creature_template WHERE entry IN ({people}) OR "
                            f"KillCredit1 IN ({people}) OR KillCredit2 IN ({people}) OR lootid IN (SELECT Entry FROM creature_loot_template WHERE QuestRequired=1))").rowcount
        return n + self.db.execute(f"UPDATE gameobject SET spawntimesecs={BACK} WHERE spawntimesecs>{BACK} AND id IN (SELECT entry FROM gameobject_template WHERE entry IN ({things}) OR "
                                   "(type=3 AND Data1 IN (SELECT Entry FROM gameobject_loot_template WHERE QuestRequired=1)))").rowcount

    def shared(self) -> None:
        """An object that names one quest gives nothing to players on another: where several need it, it names none."""
        wants = " UNION ".join(f"SELECT ID AS quest, -RequiredNpcOrGo{i} AS entry FROM quest_template WHERE RequiredNpcOrGo{i}<0" for i in range(1, 5))
        self.db.execute(f"UPDATE gameobject_template SET Data1=0 WHERE type=10 AND Data1>0 AND EXISTS (SELECT 1 FROM ({wants}) w WHERE w.entry=gameobject_template.entry AND w.quest<>Data1)")

    def simplified(self) -> None:
        """Fewer objectives than Retail's, or one reached by walking to a marker, means the quest lost something."""
        counts: Counter = Counter()
        for donor in ("tdb_1210", "forever"):
            dump = sqlite3.connect(WORK / "dumps" / f"{donor}.sqlite")
            for q, n in dump.execute("SELECT QuestID,COUNT(*) FROM quest_objectives WHERE NOT Flags & 4 GROUP BY 1"):
                counts.setdefault(q, n)
        given = {a: {(r[0], r[1]) for r in self.db.execute("SELECT action_type,action_param1 FROM smart_scripts WHERE action_type IN (15,33,56) "
                                                          f"AND comment {a} 'Stand-in%'")} for a in ("LIKE", "NOT LIKE")}
        marker = given["LIKE"] - given["NOT LIKE"]
        for q, r in self.all.items():
            here = sum(bool(r[f"RequiredNpcOrGo{i}"]) for i in range(1, 5)) + sum(bool(r[f"RequiredItemId{i}"]) for i in range(1, 7)) + bool(r["SpecialFlags"] & 2)
            was = counts.get(q, 0)
            walks = sum((33, r[f"RequiredNpcOrGo{i}"]) in marker for i in range(1, 5)) + sum((56, r[f"RequiredItemId{i}"]) in marker for i in range(1, 7)) + ((15, q) in marker)
            self.simple[q] = [f"{was - here} of Retail's {was} objectives left out"] * (was > here) + [f"{walks} done by reaching Retail's map marker or by speaking to somebody"] * (walks > 0)


if __name__ == "__main__":
    Quests(sqlite3.connect(WORK / "esteria.sqlite"), sqlite3.connect(WORK / "live.sqlite")).run()
