"""Does a creature of the imported continents meet two players of different levels at the level of each (mod-esteria-worldscale)?

  python disposable.py boot <worldserver with the module>
  python disposable.py scale --clients 2

Both stand at the same creature. Checked: the level and health each sees, what share of it their hits take, how hard it
hits them, a level gained in its sight, its experience and gold, and that a Northrend creature stays as it is. Last, a ring
from a quest must grow with the level of its owner (grow.py).
"""
import argparse
import json
import sqlite3
import struct
from collections import Counter, defaultdict
from statistics import mean

from livetest import LEVEL, Place
from playtest import HEALTH, UNIT, WORK, Player, Reader, Session

MAXHEALTH, STAMINA, COINS, LOW, HIGH = 0x20, 0x56, 0x94 + 0x1709, 20, 80  # places in UpdateFields.h


class Fighter(Session):
    def handle(self, name: str, data: bytes) -> None:
        if name == "SMSG_ATTACKERSTATEUPDATE":
            r = Reader(data)
            r.get("I")
            self.blows[r.guid(), r.guid()].append(r.get("I"))
        elif name in ("SMSG_SPELLNONMELEEDAMAGELOG", "SMSG_PERIODICAURALOG"):  # procs and bleeds
            r = Reader(data)
            victim, attacker, _spell, first = r.guid(), r.guid(), r.get("I"), r.get("I")
            self.other[attacker, victim] += first if name[5] == "S" else r.get("II")[1]
        elif name == "SMSG_LOG_XPGAIN":
            r = Reader(data)
            r.get("Q")
            self.gained.append(r.get("I"))
        super().handle(name, data)

    def sees(self, guid: int, field: int) -> int:
        return self.things.get(guid, {"fields": {}})["fields"].get(field, 0)


def join(tag: str, n: int, codes: dict, level: int) -> Fighter:
    s = Fighter.__new__(Fighter)
    s.blows, s.other, s.gained = defaultdict(list), Counter(), []
    s.__init__(f"{tag}X{n}", codes, "world-test-server")
    s.name = "P" + "".join(chr(97 + 10 * (i % 2) + int(d)) for i, d in enumerate(tag[1:] + f"0{n}"))
    s.enter(s.name, 1, 1)
    s.wait(seconds=3)
    s.command(".gps", 2)
    if any("language" in t for t in s.said):
        s.lang = 8 - s.lang
    for c in (f".character level {s.name} {level}", ".maxskill", ".cheat god on", ".gm off"):
        s.command(c, 1)
    return s


def both(pair: list[Fighter], test, seconds: float) -> bool:
    """Lets both sessions live until `test` holds."""
    for _ in range(int(seconds * 5)):
        for s in pair:
            s.wait(seconds=0.1)
        if test():
            return True
    return False


def swing(pair: list[Fighter], who: list[Fighter], guid: int, blows: int) -> None:
    for s in who:
        s.send("CMSG_SET_SELECTION", struct.pack("<Q", guid))
        s.send("CMSG_ATTACKSWING", struct.pack("<Q", guid))
    for _ in range(5):
        if both(pair, lambda: all(len(s.blows[s.me, guid]) >= blows for s in who), 6):
            break
        for s in who:  # it walked to somebody else: stand before it again
            if not s.blows[s.me, guid] and guid in s.things:
                x, y, z = s.things[guid]["at"][:3]
                s.command(f".go xyz {x - 1.5:.3f} {y:.3f} {z + 0.3:.3f} {s.map} 0", 0.5)
                s.send("CMSG_ATTACKSWING", struct.pack("<Q", guid))
    for s in who:
        s.send("CMSG_ATTACKSTOP")


def main() -> None:
    a = argparse.ArgumentParser()
    a.add_argument("--tag", required=True)
    a.add_argument("--clients", default="2")
    a = a.parse_args()
    db, live = sqlite3.connect(WORK / "esteria.sqlite"), sqlite3.connect(WORK / "live.sqlite")
    codes, bad = json.loads((WORK / "opcodes.json").read_text()), []
    low, high = pair = [join(a.tag, 0, codes, LOW), join(a.tag, 1, codes, HIGH)]

    def check(what: str, fine: bool, seen: object) -> None:
        print("ok  " if fine else "FAIL", what, seen, flush=True)
        if not fine:
            bad.append(what)

    def meet(entry: int, spots: list[tuple]) -> int:
        guid = Player(low, Place(db)).reach(UNIT, entry, spots)
        if guid:
            high.go((low.map, *low.things[guid]["at"]))
            both(pair, lambda: guid in high.things, 5)
        return guid if guid in high.things else 0

    spots = defaultdict(list)
    for entry, name, rank, *at in db.execute(
            "SELECT t.entry,t.name,t.rank,c.map,c.position_x,c.position_y,c.position_z FROM creature c JOIN creature_template t ON t.entry=c.id "
            "WHERE t.rank IN (0,1) AND t.type=7 AND t.npcflag=0 AND t.unit_flags & 0x2000302=0 AND t.minlevel>=68 AND t.exp=2 AND c.phaseMask=1 "
            "AND t.faction IN (14,16) AND c.MovementType=0 AND c._region IN ('Pandaria','Draenor','Broken Isles') AND t.entry NOT IN (SELECT entry FROM creature_template_addon WHERE auras<>'') ORDER BY t.entry % 97, t.entry"):
        spots[entry, name, rank].append(tuple(at))
    def alone(at: tuple) -> bool:
        """Nobody near who would join in or fight it."""
        return not db.execute("SELECT 1 FROM creature c JOIN creature_template t ON t.entry=c.id WHERE c.map=? AND c.position_x BETWEEN ? AND ? AND c.position_y "
                              "BETWEEN ? AND ? AND (t.faction NOT IN (14,16) OR c.MovementType=2) LIMIT 1", (at[0], at[1] - 50, at[1] + 50, at[2] - 50, at[2] + 50)).fetchone()
    used = set()
    def fresh() -> None:
        for s in pair:  # one may have died, and the dead neither fight nor dress
            s.send("CMSG_SET_SELECTION", struct.pack("<Q", 0))
            for c in (f".revive {s.name}", ".cheat god on", ".combatstop"):
                s.command(c, 0.5)
    for rank in (0, 0, 0, 1, 1):
        fresh()
        tried = []
        for k in (k for k in spots if k[2] == rank and k not in used):
            if quiet := [p for p in spots[k] if alone(p)]:
                spots[k] = quiet
                tried.append(k)
            if len(tried) == 12:
                break
        entry, guid = next(((k, g) for k in tried if (g := meet(k[0], spots[k]))), (tried[0], 0))
        print("--", entry, flush=True)
        used |= set(tried[:tried.index(entry) + 1])
        if not guid:
            check("a creature to test with", False, len(tried))
            continue
        for s, level in ((low, LOW), (high, HIGH)):
            check(f"level seen at {level}", s.sees(guid, LEVEL) == level, s.sees(guid, LEVEL))
        full = {s: s.sees(guid, MAXHEALTH) for s in pair}
        check("health seen", 0 < full[low] < full[high] / 5, list(full.values()))
        for s in pair:
            s.command(f".go xyz {s.things[guid]['at'][0] - 1.5:.3f} {s.things[guid]['at'][1]:.3f} {s.things[guid]['at'][2] + 0.3:.3f} {s.map} 0", 0.5)
        for s in pair:  # one after the other, then what each took is known
            other = pair[s is low]
            s.blows.clear(), s.other.clear(), other.blows.clear(), other.other.clear()
            before = s.sees(guid, HEALTH)
            swing(pair, [s], guid, 6)
            both(pair, lambda: False, 2.5)
            dealt, lost = sum(s.blows[s.me, guid]) + s.other[s.me, guid], before - s.sees(guid, HEALTH)
            stray = sum(s.blows[other.me, guid]) + s.other[other.me, guid]
            check(f"health lost is the damage shown ({LOW if s is low else HIGH})", dealt and not stray and abs(lost - dealt) <= max(4, 0.02 * full[s]),
                  (dealt, lost, full[s], s.blows[s.me, guid], s.other[s.me, guid], stray))
        shares = [s.sees(guid, HEALTH) / full[s] for s in pair]
        check("both see the same share of health", abs(shares[0] - shares[1]) < 0.02, [round(x, 3) for x in shares])
        for s in pair:  # nobody dies, so it can take its time to turn to each of them
            s.blows.clear()
        hits = {}
        for s in pair:
            s.command(".cheat god off", 0.3)
            s.command(".modify hp 60000", 0.3)
            if not s.sees(guid, HEALTH):
                continue
            other, stood = pair[s is low], pair[s is low].at
            other.go((other.map, stood[0] + 250, stood[1], stood[2] + 40))  # it turns to the one who is left
            for _ in range(3):
                s.go((s.map, *s.things[guid]["at"])) if guid in s.things else None
                swing(pair, [s], guid, 1)
                if both(pair, lambda: len(s.blows[guid, s.me]) >= 5 or s.other[guid, s.me], 15):  # noqa: B023
                    break
            other.go((other.map, *stood))
            both(pair, lambda: guid in other.things, 8)  # noqa: B023
            s.command(".cheat god on", 0.3)
            hits[s] = [d for d in s.blows[guid, s.me] if d] or [s.other[guid, s.me]] * (s.other[guid, s.me] > 0)
        if all(hits.get(s) for s in pair):
            check("it hits the low one far softer", mean(hits[low]) < mean(hits[high]) / 4, [round(mean(hits[s])) for s in pair])
        else:
            check("it hits both", False, [len(hits.get(s, ())) for s in pair])
        low.command(f".character level {low.name} 30", 0.5)
        both(pair, lambda: low.sees(guid, LEVEL) == 30, 5)
        check("a level gained in its sight", (low.sees(guid, LEVEL), high.sees(guid, LEVEL)) == (30, HIGH) and low.sees(guid, MAXHEALTH) > full[low],
              (low.sees(guid, LEVEL), high.sees(guid, LEVEL), low.sees(guid, MAXHEALTH)))
        low.command(f".character level {low.name} {LOW}", 0.5)
        high.go((high.map, high.at[0] + 900, high.at[1], high.at[2] + 60))  # out of reach: the kill is the low one's alone
        low.gained.clear()
        for _ in range(30):
            swing([low], [low], guid, 1)
            if low.gained or not low.sees(guid, HEALTH):
                break
            low.command(f".damage {max(1, low.sees(guid, HEALTH) - 1)}", 0.3)
        low.wait(test=lambda: low.gained, seconds=3)
        check("experience at 20", bool(low.gained) and low.gained[0] < 145 * 2 * 20, low.gained)
        least, most = db.execute("SELECT mingold,maxgold FROM creature_template WHERE entry=?", (entry[0],)).fetchone()
        if least:
            had = low.sees(low.me, COINS)
            low.send("CMSG_LOOT", struct.pack("<Q", guid))
            low.wait("SMSG_LOOT_RESPONSE", seconds=3)
            low.send("CMSG_LOOT_MONEY", b"")
            low.wait(test=lambda: low.sees(low.me, COINS) != had, seconds=3)
            low.send("CMSG_LOOT_RELEASE", struct.pack("<Q", guid))
            check("gold at 20 is a small part", 0 < low.sees(low.me, COINS) - had < most / 4, (low.sees(low.me, COINS) - had, least, most))
    where = [(23661, 571, 1700.4, -4244.6, 245.3), (23662, 571, 1603.6, -4183.4, 272.6)]
    for entry, *at in where:
        if guid := meet(entry, [tuple(at)]):
            seen = [(s.sees(guid, LEVEL), s.sees(guid, MAXHEALTH)) for s in pair]
            check("a Northrend creature is the same for both", seen[0] == seen[1] and seen[0][0] >= 70, (entry, seen))
            break
    else:
        check("a Northrend creature found", False, len(where))
    ring, *stats = db.execute("SELECT i.entry," + ",".join(f"s.StatID_{i},s.Bonus_{i}" for i in range(1, 11)) + " FROM item_template i JOIN "
                                    "scalingstatdistribution_dbc s ON s.ID=i.ScalingStatDistribution WHERE i.InventoryType=11 AND s.StatID_1=7 AND s.Bonus_1>0 ORDER BY i.entry").fetchone()
    pace = {20: 8, 50: 18, 80: 73}  # of ScalingStatValues.dbc, the column for rings
    low.command(f".reset items all {low.name}", 1)
    fresh()
    for level in (LOW, 50, HIGH):
        low.command(f".character level {low.name} {level}", 1)
        low.wait(seconds=2)
        bare = low.sees(low.me, STAMINA)
        low.command(f".additem {ring}", 1)
        for slot in range(23, 39):  # wherever in the backpack it went
            low.send("CMSG_AUTOEQUIP_ITEM", bytes([255, slot]))
        low.wait(test=lambda: low.sees(low.me, STAMINA) != bare, seconds=3)  # noqa: B023
        want = pace[level] * stats[1] // 10_000
        check(f"a quest ring at {level}", abs(low.sees(low.me, STAMINA) - bare - want) <= 1, (ring, low.sees(low.me, STAMINA) - bare, want))
        low.command(f".reset items all {low.name}", 1)
    print("RESULT", "all fine" if not bad else f"{len(bad)} failed: {bad}")


if __name__ == "__main__":
    main()
