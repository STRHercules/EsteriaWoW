"""Does the world behave: a real session fights with its own swings, watches who wanders and patrols, and waits for the dead to come back.

  python disposable.py live --name live      # all regions, on the private realm (see playtest.py)
"""
import argparse
import json
import math
import random
import sqlite3
import struct
import time
from collections import Counter, defaultdict

from playtest import HEALTH, UNIT, WORK, Player, Reader, Session

FIGHTS, WALKS = 5, 5  # per region
LEVEL = 0x36  # UNIT_FIELD_LEVEL


class Swings(Session):
    """Counts who hits whom."""
    hits: Counter

    def handle(self, name: str, data: bytes) -> None:
        if name == "SMSG_ATTACKERSTATEUPDATE":
            r = Reader(data)
            r.get("I")
            attacker, victim = r.guid(), r.guid()
            self.hits[attacker, victim] += 1
        elif name == "SMSG_MONSTER_MOVE":
            self.walked.add(Reader(data).guid())
        super().handle(name, data)


class Place:
    """The part of the book Player needs."""

    def __init__(self, db: sqlite3.Connection):
        self.locks: dict = {}
        self.db = db


def fight(s: Swings, p: Player, guid: int) -> str:
    """'' when the creature takes our swings, answers them, dies and can be looted."""
    s.command(f".character level {s.name} {s.things[guid]['fields'].get(LEVEL, 80)}", 0.5)  # a fair fight: at 80 most die of one swing
    if not (thing := s.things.get(guid)):
        return "it is gone"
    at = thing["at"]
    s.command(f".go xyz {at[0] - 1.5:.3f} {at[1]:.3f} {at[2] + 0.3:.3f} {s.map} 0", 0.5)
    s.at = (at[0] - 1.5, at[1], at[2])
    s.hits.clear()
    s.send("CMSG_SET_SELECTION", struct.pack("<Q", guid))
    s.send("CMSG_ATTACKSWING", struct.pack("<Q", guid))
    s.wait(test=lambda: s.hits[s.me, guid] and s.hits[guid, s.me], seconds=12)
    if not s.hits[s.me, guid]:
        return "our swings do not land"
    if not s.hits[guid, s.me]:
        return "it does not fight back" if s.things.get(guid, {"fields": {}})["fields"].get(HEALTH) else "it dies of the first swing"
    left = s.things[guid]["fields"].get(HEALTH, 0) if guid in s.things else 0
    if left > 2:
        s.command(f".damage {left - 1}", 0.3)
    dead = lambda: guid not in s.things or not s.things[guid]["fields"].get(HEALTH, 0)  # noqa: E731
    if not s.wait(test=dead, seconds=15):
        return "it does not die"
    s.seen.clear()
    s.send("CMSG_LOOT", struct.pack("<Q", guid))
    got = s.wait("SMSG_LOOT_RESPONSE", seconds=2)
    s.send("CMSG_LOOT_RELEASE", struct.pack("<Q", guid))
    return "" if got else "no answer to looting"


def main() -> None:
    a = argparse.ArgumentParser()
    a.add_argument("regions", nargs="*")
    a.add_argument("--tag", required=True)
    a.add_argument("--clients", default="1")
    a.add_argument("--race", type=int, default=1)
    a.add_argument("--name", default="live")
    a = a.parse_args()
    db = sqlite3.connect(WORK / "esteria.sqlite")
    codes = json.loads((WORK / "opcodes.json").read_text())
    friends = {r[0] for r in db.execute("SELECT faction FROM creature_template WHERE npcflag>0")}
    pick = random.Random(335)
    spots = defaultdict(lambda: defaultdict(list))
    for region, entry, faction, kind, flags, npc, move, back, *at in db.execute(
            "SELECT c._region,t.entry,t.faction,t.type,t.unit_flags,t.npcflag,c.MovementType,c.spawntimesecs,c.map,c.position_x,c.position_y,c.position_z "
            "FROM creature c JOIN creature_template t ON t.entry=c.id WHERE t.entry<>15999001 AND c.phaseMask=1 AND t.type NOT IN (8,10,11)"):
        if faction not in friends and not npc and not flags & 0x2000302 and kind != 0 and back <= 300:
            spots[region]["fight"].append((entry, back, tuple(at)))
        if move:
            spots[region]["patrol" if move == 2 else "wander"].append((entry, back, tuple(at)))
    s = Swings.__new__(Swings)
    s.hits, s.walked = Counter(), set()
    s.__init__(f"{a.tag}X0", codes, "world-test-server")
    s.name = "P" + "".join(chr(97 + 10 * (i % 2) + int(d)) for i, d in enumerate(a.tag[1:] + "00"))
    s.enter(s.name, a.race, 1)
    s.wait(seconds=3)
    s.command(".gps", 2)
    if any("language" in t for t in s.said):
        s.lang = 8 - s.lang
    for c in (".character level 80", ".cheat god on", ".gm off"):
        s.command(c, 1)
    p, out = Player(s, Place(db)), []
    for region in a.regions or sorted(spots):
        dead = []
        for entry, back, at in pick.sample(spots[region]["fight"], min(FIGHTS * 4, len(spots[region]["fight"]))):
            if len(dead) >= FIGHTS or not (guid := p.reach(UNIT, entry, [at])):
                continue
            home = s.things[guid]["at"]
            why = fight(s, p, guid)
            out.append(dict(region=region, test="fight", entry=entry, why=why))
            dead.append((entry, back, at, home, time.time()))
        for kind in ("wander", "patrol"):
            seen = 0
            for entry, _back, at in pick.sample(spots[region][kind], min(WALKS * 3, len(spots[region][kind]))):
                if seen >= WALKS or not (guid := p.reach(UNIT, entry, [at])):
                    continue
                seen += 1
                s.walked.clear()
                s.wait(test=lambda: guid in s.walked, seconds=25)  # noqa: B023
                out.append(dict(region=region, test=kind, entry=entry, why="" if guid in s.walked else "stood still for 25 s"))
        for entry, back, at, _home, since in dead:
            left = since + back + 45 - time.time()
            s.go((at[0], at[1] + 3, *at[2:]))
            came = s.wait(test=lambda: any(math.dist(s.things[g]["at"], at[1:]) < 40 for g in s.near(UNIT, entry, True)), seconds=max(5, left))  # noqa: B023
            out.append(dict(region=region, test="respawn", entry=entry, why="" if came else f"not back after {back + 45} s"))
        for test in ("fight", "wander", "patrol", "respawn"):
            mine = [r for r in out if r["region"] == region and r["test"] == test]
            print(f"{region}: {test} {sum(not r['why'] for r in mine)}/{len(mine)}", [(r["entry"], r["why"]) for r in mine if r["why"]], flush=True)
    (WORK / "play" / f"{a.name}.json").write_text(json.dumps(out, indent=1))


if __name__ == "__main__":
    main()
