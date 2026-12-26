"""Plays imported quests on the disposable realm as a real 3.3.5 session: accept, do, hand in.

  python disposable.py play [region ...] [--quests 1,2] [--race 1] [--class 1] [--clients 8] [--limit 50]

Runs inside the realm's own network (disposable.py starts it there). It speaks the client's protocol: the server decides
what is offered, credited and rewarded. A game master's commands only move the character and strike targets down; an item
that did not drop after TRIES kills, or a prerequisite that failed its own test, is given by command and noted in `how`.
Results: <work>/play/<name>.json, one row per quest: passed, or the step that failed.
"""
import argparse
import hashlib
import hmac
import json
import multiprocessing
import os
import queue
import re
import socket
import sqlite3
import struct
import time
import zlib
from collections import Counter, defaultdict
from pathlib import Path

WORK = Path(os.environ.get("PLAY_WORK", "/work"))
TRIES = 8
UNIT, OBJECT = 3, 5
OPENING = {1: 1804, 5: 3365, 10: 6247, 12: 6477, 13: 6478, 14: 8386, 2: 2366, 3: 2575}  # kind of lock -> the spell a client casts at it
ENTRY, HEALTH, NPC_FLAGS, QUEST_LOG = 3, 0x18, 0x52, 0x9E


def session_key(account: str) -> bytes:
    """The disposable realm's own accounts; no login server takes part."""
    return hashlib.sha1(account.encode()).digest() + hashlib.sha1(account[::-1].encode()).digest()


class Arc4:
    def __init__(self, key: bytes):
        s, j = list(range(256)), 0
        for i in range(256):
            j = (j + s[i] + key[i % len(key)]) & 255
            s[i], s[j] = s[j], s[i]
        self.s, self.i, self.j = s, 0, 0
        self.crypt(bytes(1024))

    def crypt(self, data: bytes) -> bytes:
        s, out = self.s, bytearray()
        for b in data:
            self.i = (self.i + 1) & 255
            self.j = (self.j + s[self.i]) & 255
            s[self.i], s[self.j] = s[self.j], s[self.i]
            out.append(b ^ s[(s[self.i] + s[self.j]) & 255])
        return bytes(out)


class Reader:
    def __init__(self, data: bytes):
        self.d, self.p = data, 0

    def get(self, form: str):
        v = struct.unpack_from("<" + form, self.d, self.p)
        self.p += struct.calcsize("<" + form)
        return v if len(v) > 1 else v[0]

    def text(self) -> str:
        end = self.d.index(0, self.p)
        out, self.p = self.d[self.p:end].decode(errors="replace"), end + 1
        return out

    def guid(self) -> int:
        mask, out = self.get("B"), 0
        for i in range(8):
            if mask >> i & 1:
                out |= self.get("B") << 8 * i
        return out


def packed(guid: int) -> bytes:
    raw = guid.to_bytes(8, "little")
    return bytes([sum(1 << i for i, b in enumerate(raw) if b)]) + bytes(b for b in raw if b)


class Session:
    def __init__(self, account: str, codes: dict[str, int], host: str, port: int = 8085):
        self.account, self.codes, self.names = account, codes, {v: k for k, v in codes.items()}
        self.sock = socket.create_connection((host, port), 20)
        self.sock.settimeout(0.05)
        self.buffer, self.first, self.out, self.into, self.head = b"", b"", None, None, None
        self.things: dict[int, dict] = {}
        self.bag: dict[int, int] = {}  # item -> how many were in the bags when the last one came
        self.me, self.map, self.at, self.moved, self.lang = 0, 0, (0, 0, 0), 0, 7
        self.seen: list[tuple[str, Reader]] = []
        self.said: list[str] = []
        self.trouble = ""
        self.login()

    # ---- the wire
    def send(self, name: str, data: bytes = b"") -> None:
        head = struct.pack(">H", len(data) + 4) + struct.pack("<I", self.codes[name])
        self.sock.sendall((self.out.crypt(head) if self.out else head) + data)

    def receive(self) -> list[tuple[str, bytes]]:
        try:
            got = self.sock.recv(1 << 18)
            if not got:
                raise ConnectionError("the server closed the connection")
            self.buffer += got
        except TimeoutError:
            pass
        out = []
        while True:
            if self.head is None:
                while len(self.first) < (5 if self.first and self.first[0] & 0x80 else 4) and self.buffer:
                    self.first += self.into.crypt(self.buffer[:1]) if self.into else self.buffer[:1]
                    self.buffer = self.buffer[1:]
                first = self.first
                if len(first) < (5 if first and first[0] & 0x80 else 4):
                    break
                self.first = b""
                size = (first[0] & 0x7F) << 16 | first[1] << 8 | first[2] if len(first) == 5 else first[0] << 8 | first[1]
                self.head = (size - 2, struct.unpack("<H", first[-2:])[0])
            size, code = self.head
            if len(self.buffer) < size:
                break
            out.append((self.names.get(code, str(code)), self.buffer[:size]))
            self.buffer, self.head = self.buffer[size:], None
        return out

    def wait(self, *names: str, seconds: float = 5, test=None):
        """Works through what arrives until one of `names` comes (or `test` holds). None when time is up."""
        end = time.time() + seconds
        while True:
            if test and (got := test()):
                return got
            for i, (name, r) in enumerate(self.seen):
                if name in names:
                    del self.seen[:i + 1]
                    return name, r
            self.seen.clear()
            if time.time() > end:
                return None
            for name, data in self.receive():
                self.handle(name, data)

    def handle(self, name: str, data: bytes) -> None:
        r = Reader(data)
        if name == "SMSG_COMPRESSED_UPDATE_OBJECT":
            self.update(Reader(zlib.decompress(data[4:])))
        elif name == "SMSG_UPDATE_OBJECT":
            self.update(r)
        elif name == "SMSG_DESTROY_OBJECT":
            self.things.pop(r.get("Q"), None)
        elif name == "SMSG_MONSTER_MOVE":
            if t := self.things.get(r.guid()):
                r.get("B")
                t["at"] = r.get("fff")
        elif name == "SMSG_TIME_SYNC_REQ":
            self.send("CMSG_TIME_SYNC_RESP", struct.pack("<II", r.get("I"), int(time.time() * 1000) & 0xFFFFFFFF))
        elif name == "MSG_MOVE_TELEPORT_ACK":
            guid, count = r.guid(), r.get("I")
            if guid == self.me:
                self.send("MSG_MOVE_TELEPORT_ACK", packed(guid) + struct.pack("<II", count, 0))
                self.moved += 1
        elif name == "SMSG_NEW_WORLD":
            self.map = r.get("I")
            self.things.clear()
            self.send("MSG_MOVE_WORLDPORT_ACK")
            self.moved += 1
        elif name == "SMSG_ITEM_PUSH_RESULT" and r.get("Q") == self.me:
            entry, *_rest, held = r.get("IIIBIIIIII")[5:]
            self.bag[entry] = held
        elif name == "SMSG_NOTIFICATION":
            self.said.append(r.text())
        elif name == "SMSG_MESSAGECHAT" and data[0] == 0:
            self.said.append(re.sub(r"[^\x20-\x7e]+", " ", data[17:].decode(errors="replace")).strip())
        self.seen.append((name, r))

    # ---- what the client knows about the world
    def update(self, r: Reader) -> None:
        for _ in range(r.get("I")):
            kind = r.get("B")
            if kind == 4:
                for _ in range(r.get("I")):
                    self.things.pop(r.guid(), None)
                continue
            guid = r.guid()
            thing = self.things.setdefault(guid, {"fields": {}, "at": None, "type": 0}) if kind in (2, 3) else self.things.get(guid, {"fields": {}, "at": None, "type": 0})
            if kind in (2, 3):
                thing["fields"], thing["type"] = {}, r.get("B")
            if kind in (1, 2, 3):
                self.movement(r, thing)
            if kind != 1:
                words = r.get("B")
                mask = int.from_bytes(r.d[r.p:r.p + 4 * words], "little")
                r.p += 4 * words
                for i in range(32 * words):
                    if mask >> i & 1:
                        thing["fields"][i] = r.get("I")

    @staticmethod
    def movement(r: Reader, thing: dict) -> None:
        flags = r.get("H")
        if flags & 0x20:
            move, extra, _t = r.get("IHI")
            thing["at"] = r.get("ffff")[:3]
            if move & 0x200:
                r.guid()
                r.get("ffffIB")
                if extra & 0x400:
                    r.get("I")
            if move & 0x2200000 or extra & 0x20:
                r.get("f")
            r.get("I")
            if move & 0x1000:
                r.get("ffff")
            if move & 0x4000000:
                r.get("f")
            r.get("9f")
            if move & 0x8000000:
                spline = r.get("I")
                if spline & 0x20000:
                    r.get("f")
                elif spline & 0x10000:
                    r.get("Q")
                elif spline & 0x8000:
                    r.get("fff")
                r.get("IIIfffI")
                nodes = r.get("I")
                r.p += 12 * nodes
                r.get("Bfff")
        elif flags & 0x100:
            r.guid()
            thing["at"] = r.get("fff")
            r.get("5f")
        elif flags & 0x40:
            thing["at"] = r.get("ffff")[:3]
        for bit, form in ((0x8, "I"), (0x10, "I"), (0x4, None), (0x2, "I"), (0x80, "If"), (0x200, "q")):
            if flags & bit:
                r.get(form) if form else r.guid()

    def near(self, kind: int, entry: int, alive=True) -> list[int]:
        me = self.at
        found = [(sum((a - b) ** 2 for a, b in zip(t["at"], me)), g) for g, t in self.things.items()
                 if t["type"] == kind and t["at"] and t["fields"].get(ENTRY) == entry and (kind != UNIT or not alive or t["fields"].get(HEALTH, 0))]
        return [g for _d, g in sorted(found)]

    def log(self) -> dict[int, tuple[int, list[int], int]]:
        """quest -> (state, four counts, slot) as the quest log shows it."""
        f, out = self.things.get(self.me, {}).get("fields", {}), {}
        for slot in range(25):
            at = QUEST_LOG + 5 * slot
            if quest := f.get(at, 0):
                a, b = f.get(at + 2, 0), f.get(at + 3, 0)
                out[quest] = (f.get(at + 1, 0), [a & 0xFFFF, a >> 16, b & 0xFFFF, b >> 16], slot)
        return out

    # ---- entering the world
    def login(self) -> None:
        name, r = self.wait("SMSG_AUTH_CHALLENGE", seconds=20)
        _one, seed = r.get("I4s")
        mine, key = os.urandom(4), session_key(self.account)
        digest = hashlib.sha1(self.account.encode() + bytes(4) + mine + seed + key).digest()
        self.send("CMSG_AUTH_SESSION", struct.pack("<II", 12340, 0) + self.account.encode() + b"\0" + struct.pack("<I", 0) + mine +
                  struct.pack("<IIIQ", 0, 0, 1, 0) + digest + struct.pack("<I", 0))
        self.out = Arc4(hmac.new(bytes.fromhex("C2B3723CC6AED9B5343C53EE2F4367CE"), key, "sha1").digest())
        self.into = Arc4(hmac.new(bytes.fromhex("CC98AE04E897EACA12DDC09342915357"), key, "sha1").digest())
        got = self.wait("SMSG_AUTH_RESPONSE", seconds=20)
        if not got or got[1].get("B") != 12:
            raise ConnectionError(f"login refused: {got and got[1].d.hex()}")

    def characters(self) -> dict[str, int]:
        self.send("CMSG_CHAR_ENUM")
        r, out = self.wait("SMSG_CHAR_ENUM", seconds=20)[1], {}
        if r.get("B"):
            guid = r.get("Q")
            out[r.text()] = guid  # an account of its own per character
        return out

    def enter(self, name: str, race: int, klass: int) -> None:
        have = self.characters()
        if name not in have:
            self.send("CMSG_CHAR_CREATE", name.encode() + b"\0" + bytes([race, klass, 0, 0, 0, 0, 0, 0, 0]))
            got = self.wait("SMSG_CHAR_CREATE", seconds=20)
            if not got or got[1].get("B") != 0x2F:
                raise RuntimeError(f"character refused (race {race}, class {klass}): {got and got[1].d.hex()}")
            have = self.characters()
        self.me = have[name]
        self.send("CMSG_PLAYER_LOGIN", struct.pack("<Q", self.me))
        got = self.wait("SMSG_LOGIN_VERIFY_WORLD", seconds=60)
        if not got:
            raise RuntimeError("never entered the world")
        self.map, *at = got[1].get("Ifff")
        self.at = tuple(at)
        self.wait(test=lambda: self.me in self.things, seconds=30)

    def leave(self) -> None:
        self.send("CMSG_LOGOUT_REQUEST")
        if not self.wait("SMSG_LOGOUT_COMPLETE", seconds=30):
            raise ConnectionError("not allowed to log out")

    def command(self, text: str, seconds: float = 0.3) -> list[str]:
        self.said.clear()
        self.send("CMSG_MESSAGECHAT", struct.pack("<II", 1, self.lang) + text.encode() + b"\0")
        self.wait(test=lambda: self.said, seconds=seconds)
        return list(self.said)

    def go(self, where: tuple) -> bool:
        map_id, x, y, z = where
        if map_id == self.map and sum((a - b) ** 2 for a, b in zip(self.at, (x, y, z))) < 4:
            return True
        before = self.moved
        self.command(f".go xyz {x:.3f} {y:.3f} {z:.3f} {map_id}", 0)
        if not self.wait(test=lambda: self.moved > before, seconds=8):
            self.trouble = f"no way to {map_id} {x:.0f} {y:.0f} {z:.0f}: {' / '.join(self.said[-2:]) or 'no answer'}"
            return False
        self.at = (x, y, z)
        return True


class Player:
    """Does quests with a Session; `book` is the imported world as SQLite."""

    def __init__(self, session: Session, book: "Book"):
        self.s, self.book = session, book
        self.how: list[str] = []

    def reach(self, kind: int, entry: int, spots: list[tuple], alive=True, limit: int = 6) -> int:
        """Goes from spawn to spawn until the wanted one is in sight; returns its GUID or 0."""
        for spot in spots[:limit]:
            if not self.s.go(spot):
                continue
            found = self.s.wait(test=lambda: self.s.near(kind, entry, alive), seconds=3)
            if found:
                at = self.s.things[found[0]]["at"]
                if sum((a - b) ** 2 for a, b in zip(at, self.s.at)) > 9:
                    self.s.go((spot[0], *at))
                return found[0]
        return 0

    def talk(self, guid: int) -> tuple[set[int], list[int]]:
        """Speaks to a person or object. Returns the quests shown and the gossip options."""
        s = self.s
        thing = s.things.get(guid)
        if not thing:
            return set(), []
        s.seen.clear()
        if thing["type"] == OBJECT:
            s.send("CMSG_GAMEOBJ_USE", struct.pack("<Q", guid))
        else:
            s.send("CMSG_GOSSIP_HELLO" if thing["fields"].get(NPC_FLAGS, 0) & 1 else "CMSG_QUESTGIVER_HELLO", struct.pack("<Q", guid))
        got = s.wait("SMSG_GOSSIP_MESSAGE", "SMSG_QUESTGIVER_QUEST_LIST", "SMSG_QUESTGIVER_QUEST_DETAILS", "SMSG_QUESTGIVER_REQUEST_ITEMS",
                     "SMSG_QUESTGIVER_OFFER_REWARD", seconds=2)
        if not got:
            return set(), []
        name, r = got
        r.get("Q")
        if name == "SMSG_QUESTGIVER_QUEST_DETAILS":
            r.get("Q")
        if name not in ("SMSG_GOSSIP_MESSAGE", "SMSG_QUESTGIVER_QUEST_LIST"):
            return {r.get("I")}, []
        options = []
        if name == "SMSG_GOSSIP_MESSAGE":
            self.menu, _text, count = r.get("III")
            for _ in range(count):
                options.append(r.get("IBBI")[0])
                r.text(), r.text()
            count = r.get("I")
        else:
            r.text(), r.get("II")
            count = r.get("B")
        quests = set()
        for _ in range(count):
            quests.add(r.get("IIiIB")[0])
            r.text()
        return quests, options

    def strike(self, guid: int) -> bool:
        s = self.s
        s.send("CMSG_SET_SELECTION", struct.pack("<Q", guid))
        dead = lambda: not s.things.get(guid, {"fields": {}})["fields"].get(HEALTH, 0)  # noqa: E731
        for _ in range(3):  # not .die: that deals the creature's own health, a scratch to one that is scaled up to the player
            s.command(".damage 100000000", 0)
            if s.wait(test=dead, seconds=1):
                return True
        return False

    def use(self, guid: int) -> None:
        """A click on an object: the client casts the spell its lock asks for, or simply uses it."""
        entry = self.s.things[guid]["fields"].get(ENTRY)
        spell = next((OPENING[k] for k in self.book.locks.get(entry, ()) if k in OPENING), 0)
        if spell:
            self.s.send("CMSG_CAST_SPELL", struct.pack("<BIBI", 1, spell, 0, 0x800) + packed(guid))
        else:
            self.s.send("CMSG_GAMEOBJ_USE", struct.pack("<Q", guid))

    def choose(self, guid: int, options: list[int], enough, depth: int = 12) -> bool:
        """Tries every line of a conversation, menus inside menus included."""
        s = self.s
        for option in options:
            s.seen.clear()
            s.send("CMSG_GOSSIP_SELECT_OPTION", struct.pack("<QII", guid, self.menu, option))
            got = s.wait("SMSG_GOSSIP_MESSAGE", seconds=1, test=enough)
            if got is True:
                return True
            if got and depth:
                r = got[1]
                r.get("Q")
                self.menu, _text, count = r.get("III")
                deeper = []
                for _ in range(count):
                    deeper.append(r.get("IBBI")[0])
                    r.text(), r.text()
                if deeper and self.choose(guid, deeper, enough, depth - 1):
                    return True
            if option != options[-1]:
                self.talk(guid)
        return enough()

    def loot(self, guid: int, item: int, chest: bool) -> None:
        s = self.s
        s.seen.clear()
        if chest:
            self.use(guid)
        else:
            s.send("CMSG_LOOT", struct.pack("<Q", guid))
        got = s.wait("SMSG_LOOT_RESPONSE", seconds=8 if chest else 2)
        if not got:
            return
        r = got[1]
        r.get("QB")
        if len(r.d) < 14:
            return
        _gold, count = r.get("IB")
        for _ in range(count):
            slot, entry = r.get("BI")
            r.get("IIIIB")
            if entry == item:
                s.send("CMSG_AUTOSTORE_LOOT_ITEM", bytes([slot]))
        s.send("CMSG_LOOT_RELEASE", struct.pack("<Q", guid))
        s.wait(seconds=0.2)

    def offered(self, quest: int, who: list[tuple]) -> int:
        """The GUID of somebody who offers the quest."""
        seen, shown = False, set()
        for kind, entry in who:
            guid = self.reach(kind, entry, self.book.spots(kind, entry))
            seen |= bool(guid)
            for _ in range(2 if guid else 0):  # the first answer can be the window that the last hand-in opened by itself
                shown = self.talk(guid)[0]
                if quest in shown:
                    return guid
        self.why = f"the giver does not offer it, only {sorted(shown)}" if seen else "the giver was not found"
        return 0

    def play(self, quest: int) -> str:
        """'' when passed, else what failed."""
        s, b, self.how, self.why = self.s, self.book, [], ""
        q = b.quests[quest]
        for before in b.needs(quest, b.done[s.account]) + b.conditions(quest, b.done[s.account]):
            for step in ("add", "complete", "reward"):
                s.command(f".quest {step} {before}", 0.2)
            b.done[s.account].add(before)
            self.how.append(f"prerequisite {before} by command")
        group = q["ExclusiveGroup"]
        if group > 0 and any(b.quests[p]["ExclusiveGroup"] == group for p in b.done[s.account] if p in b.quests):
            for other in [p for p in b.done[s.account] if p in b.quests and b.quests[p]["ExclusiveGroup"] == group]:
                s.command(f".quest remove {other}", 0.2)
                b.done[s.account].discard(other)
        guid = self.offered(quest, b.people(quest, "starter"))
        if not guid:
            return self.why
        s.send("CMSG_QUESTGIVER_ACCEPT_QUEST", struct.pack("<QII", guid, quest, 0))
        if not s.wait(test=lambda: quest in s.log(), seconds=3):
            return "accepted, but not in the quest log"
        fail = self.objectives(quest, q)
        if fail:
            s.send("CMSG_QUESTLOG_REMOVE_QUEST", bytes([s.log()[quest][2]]) if quest in s.log() else b"\xff")
            return fail
        if self.relog:
            before = s.log()[quest][:2]
            for c in (".gm on", ".combatstop"):  # nobody may log out in a fight
                s.command(c, 0.5)
            s.leave()
            s.things.clear()
            s.enter(*self.relog)
            s.wait(seconds=2)
            for c in (".gm off", ".cheat god on"):
                s.command(c, 0.5)
            if s.log().get(quest, (None, None))[:2] != before:
                return f"progress lost by logging out: {before} became {s.log().get(quest)}"
            self.how.append("logged out and in before handing in")
        ender = 0
        for kind, entry in b.people(quest, "ender"):
            if ender := self.reach(kind, entry, b.spots(kind, entry)):
                break
        if not ender:
            return "the one who ends it was not found"
        self.talk(ender)
        s.send("CMSG_QUESTGIVER_COMPLETE_QUEST", struct.pack("<QI", ender, quest))
        s.wait("SMSG_QUESTGIVER_OFFER_REWARD", "SMSG_QUESTGIVER_REQUEST_ITEMS", seconds=2)
        s.seen.clear()
        s.send("CMSG_QUESTGIVER_CHOOSE_REWARD", struct.pack("<QII", ender, quest, 0))
        if not s.wait("SMSG_QUESTGIVER_QUEST_COMPLETE", seconds=3):
            return "complete, but the reward was refused"
        b.done[s.account].add(quest)
        return ""

    def objectives(self, quest: int, q: dict) -> str:
        s, b = self.s, self.book
        complete = lambda: quest in s.log() and s.log()[quest][0] & 1  # noqa: E731
        for i in sorted(range(4), key=lambda i: b.late.get((quest, q[f"RequiredNpcOrGo{i + 1}"]), 0)):
            target, need = q[f"RequiredNpcOrGo{i + 1}"], q[f"RequiredNpcOrGoCount{i + 1}"]
            if target:
                have = lambda: s.log().get(quest, (0, [0] * 4, 0))[1][i] if not complete() else need  # noqa: E731,B023
                if not self.credit(quest, target, need, have):
                    return f"objective {i + 1} ({target}): {have()} of {need}; tried {', '.join(self.tried) or 'nothing'}"
        for i in range(1, 7):
            item, need = q[f"RequiredItemId{i}"], q[f"RequiredItemCount{i}"]
            if item and not complete():
                self.collect(item, need, complete)
        if q["SpecialFlags"] & 2 and not complete():
            for spot in b.explore.get(quest, []):
                s.go(spot)
                if s.wait(test=complete, seconds=4):
                    break
        return "" if s.wait(test=complete, seconds=2) else "all steps done, but the server does not call it complete"

    def credit(self, quest: int, target: int, need: int, have) -> bool:
        s, b, self.tried = self.s, self.book, []
        kind = OBJECT if target < 0 else UNIT
        for way, entry, spots in b.credit(target):
            self.tried.append(way)
            quiet, last = 0, have()
            tries = [*spots[:need * 3 + 3], None] * max(5, 3 * need // len(spots)) if way == "kill" and spots else (spots * need)[:need * 3 + 3]
            for spot in tries if way != "escort" else ():
                if have() >= need:
                    return True
                if not spot:  # everybody is dead: wait for them, unless nothing has come of it five times
                    quiet, last = (0 if have() > last else quiet + 1), have()
                    if quiet == 5:
                        break
                    s.wait(seconds=30)
                    continue
                guid = self.reach(OBJECT if way == "use" else UNIT, entry, [spot], way != "near")
                was = have()
                if way == "near":
                    if not s.wait(test=lambda: have() > was, seconds=2):  # noqa: B023
                        s.go((spot[0], spot[1] + 6, *spot[2:]))  # the core looks at who moves
                        s.wait(test=lambda: have() > was, seconds=3)  # noqa: B023
                elif not guid:
                    continue
                elif way == "kill":
                    self.strike(guid)
                elif way == "spell":
                    for spell in b.hits[entry, target][:3]:
                        s.send("CMSG_SET_SELECTION", struct.pack("<Q", guid))
                        s.command(f".cast {spell} triggered", 0)
                        if s.wait(test=lambda: have() > was, seconds=2):  # noqa: B023
                            break
                    self.how.append("spell cast by command")
                elif way == "use":
                    self.use(guid)
                    s.wait(test=lambda: have() > was, seconds=6)  # noqa: B023
                else:
                    _quests, options = self.talk(guid)
                    if have() == was and options:
                        self.choose(guid, options, lambda: have() > was)  # noqa: B023
                s.wait(test=lambda: have() > was, seconds=2)  # noqa: B023
        return have() >= need

    def collect(self, item: int, need: int, complete) -> None:
        s, b = self.s, self.book
        got = 0
        s.bag.pop(item, None)  # each new one tells the total again
        enough = lambda: complete() or s.bag.get(item, 0) >= need  # noqa: E731
        for way, entry, spots in b.sources(item):
            for spot in spots[:need * 3 + TRIES]:
                if enough():
                    return
                guid = self.reach(OBJECT if way == "chest" else UNIT, entry, [spot])
                if not guid:
                    continue
                if way == "talk":
                    got += 1
                    _quests, options = self.talk(guid)
                    self.choose(guid, options, enough)
                    break
                if way == "corpse":
                    self.strike(guid)
                    if (t := s.things.get(guid)) and t["at"]:
                        s.go((spot[0], *t["at"]))
                self.loot(guid, item, way == "chest")
                got += 1
                if got >= need * 3 + TRIES:
                    break
        if not s.wait(test=enough, seconds=0.5):
            s.command(f".additem {item} {need}", 0.3)
            self.how.append(f"item {item} by command after {got} tries")


class Book:
    def __init__(self, path: Path):
        db = self.db = sqlite3.connect(path, check_same_thread=False)
        db.row_factory = sqlite3.Row
        self.quests = {r["ID"]: dict(r) | dict(a) for r in db.execute("SELECT * FROM quest_template") for a in db.execute("SELECT * FROM quest_template_addon WHERE ID=?", (r["ID"],))}
        self.state = {r["quest"]: dict(r) for r in db.execute("SELECT * FROM quest_state")}
        self.where: dict[tuple, list] = defaultdict(list)
        self.by_guid = {}
        for kind, table in ((UNIT, "creature"), (OBJECT, "gameobject")):
            for r in db.execute(f"SELECT guid,id,map,position_x,position_y,position_z FROM {table} ORDER BY guid"):
                self.where[kind, r["id"]].append(tuple(r)[2:])
                self.by_guid[kind, r["guid"]] = (r["id"], tuple(r)[2:])
        self.ends = {e: defaultdict(list) for e in ("starter", "ender")}
        for kind, table in ((UNIT, "creature"), (OBJECT, "gameobject")):
            for e, into in self.ends.items():
                for r in db.execute(f"SELECT id,quest FROM {table}_quest{e} ORDER BY id"):
                    into[r["quest"]].append((kind, r["id"]))
        self.gives, self.explore = defaultdict(list), defaultdict(list)
        # who shows up only after another objective of the same quest has got so far
        self.late = {(r[0], r[1]): r[2] for r in db.execute("SELECT ConditionValue1,SourceEntry,MAX(ConditionValue3) FROM conditions WHERE SourceTypeOrReferenceId=30 AND "
                                                            "ConditionTypeOrReference=48 AND NegativeCondition=0 GROUP BY 1,2")}
        self.carriers, self.hits = defaultdict(list), defaultdict(list)
        self.scripts(db)
        for r in db.execute("SELECT entry,KillCredit1,KillCredit2 FROM creature_template"):
            for c in {r["KillCredit1"], r["KillCredit2"]} - {0}:
                self.gives[c].append(("kill", r["entry"], self.where[UNIT, r["entry"]]))
        shared = defaultdict(list)
        for r in db.execute("SELECT Entry,Item,Reference FROM reference_loot_template"):
            shared[r["Entry"]].append((r["Item"], r["Reference"]))

        def inside(item: int, ref: int, depth: int = 0):
            if not ref:
                yield item
            elif depth < 5:
                for i, f in shared[ref]:
                    yield from inside(i, f, depth + 1)
        for r in db.execute("SELECT t.entry,l.Item,l.Reference FROM gameobject_loot_template l JOIN gameobject_template t ON t.Data1=l.Entry AND t.type=3 ORDER BY t.entry"):
            for item in inside(r["Item"], r["Reference"]):
                self.carriers[item].append(("chest", r["entry"], self.where[OBJECT, r["entry"]]))
        for r in db.execute("SELECT t.entry,l.Item,l.Reference FROM creature_loot_template l JOIN creature_template t ON t.lootid=l.Entry ORDER BY l.Chance DESC,t.entry"):
            for item in inside(r["Item"], r["Reference"]):
                self.carriers[item].append(("corpse", r["entry"], self.where[UNIT, r["entry"]]))
        kinds = {int(k): v for k, v in json.loads((WORK / "locks.json").read_text()).items()}
        self.locks = {r["entry"]: kinds.get(r["lock"], []) for r in db.execute("SELECT entry,CASE type WHEN 3 THEN Data0 WHEN 10 THEN Data0 WHEN 2 THEN Data0 ELSE 0 END lock FROM gameobject_template")}
        self.done: dict[str, set[int]] = defaultdict(set)
        self.leads, self.groups, self.rules = defaultdict(list), defaultdict(list), defaultdict(lambda: defaultdict(set))
        for r in db.execute("SELECT SourceEntry,ElseGroup,ConditionValue1 FROM conditions WHERE SourceTypeOrReferenceId=19 AND ConditionTypeOrReference=8 AND NegativeCondition=0"):
            self.rules[r["SourceEntry"]][r["ElseGroup"]].add(r["ConditionValue1"])
        self.stage = defaultdict(set)
        if db.execute("SELECT 1 FROM sqlite_master WHERE name='quest_stage'").fetchone():
            for q, after in db.execute("SELECT quest,after FROM quest_stage"):
                self.stage[q].add(after)
        for q, r in self.quests.items():
            if self.state[q]["state"] != "blocked":
                if r["NextQuestID"]:
                    self.leads[abs(r["NextQuestID"])].append(q)
                if r["ExclusiveGroup"] < 0:
                    self.groups[r["ExclusiveGroup"]].append(q)

    def scripts(self, db) -> None:
        rows = [dict(r) for r in db.execute("SELECT * FROM smart_scripts")]
        before = {(r["entryorguid"], r["source_type"], r["link"]): r for r in rows if r["link"]}
        for r in rows:
            if r["action_type"] not in (33, 15, 26, 56) or r["source_type"] != 0:
                continue
            first = r
            while first["event_type"] == 61 and (up := before.get((first["entryorguid"], 0, first["id"]))):
                first = up
            entry, spots = r["entryorguid"], self.where[UNIT, r["entryorguid"]]
            if entry < 0:
                entry, spot = self.by_guid.get((UNIT, -entry), (0, None))
                spots = [spot] if spot else []
            way = {64: "talk", 62: "talk", 6: "kill", 10: "near", 26: "near", 40: "escort", 58: "escort", 65: "escort", 8: "spell", 31: "spell"}.get(first["event_type"], "talk")
            if r["action_type"] == 56:
                if way == "talk":
                    self.carriers[r["action_param1"]].append((way, entry, spots))
            elif r["action_type"] == 33:
                if way == "spell" and first["event_type"] == 8:
                    self.hits[entry, r["action_param1"]].append(first["event_param1"])
                if any(w[:2] == (way, entry) for w in self.gives[r["action_param1"]]) and way == "spell":
                    continue
                self.gives[r["action_param1"]].append((way, entry, spots))
            else:
                self.explore[r["action_param1"]] += spots

    def spots(self, kind: int, entry: int) -> list[tuple]:
        return self.where[kind, entry]

    def people(self, quest: int, end: str) -> list[tuple]:
        return self.ends[end][quest]

    def conditions(self, quest: int, done: set[int]) -> list[int]:
        """The same from the conditions table: one ElseGroup has to hold."""
        ways = self.rules.get(quest, {})
        return sorted((self.stage[quest] | (set() if not ways or any(w <= done for w in ways.values()) else ways[min(ways)])) - done)

    def before(self, quest: int) -> list[int]:
        """The core wants ANY one of these rewarded first."""
        prev = abs(self.quests[quest]["PrevQuestID"])
        return ([prev] if prev else []) + self.leads[quest]

    def needs(self, quest: int, done: set[int] = frozenset()) -> list[int]:
        """One way to open the quest, the whole "all of these" group included; empty when it is open."""
        ways = [[p] + [q for q in self.groups.get(self.quests[p]["ExclusiveGroup"] if p in self.quests else 0, ()) if q != p] for p in self.before(quest)]
        return [] if not ways or any(set(w) <= done for w in ways) else [p for p in ways[0] if p not in done]

    def credit(self, target: int) -> list[tuple]:
        if target < 0:
            return [("use", -target, self.where[OBJECT, -target])]
        ways = [w for w in self.gives[target] if w[2]]
        return ways or ([("kill", target, self.where[UNIT, target])] if self.where[UNIT, target] else [])

    def sources(self, item: int) -> list[tuple]:
        return [c for c in self.carriers[item] if c[2]][:3]


def ordered(book: Book, quests: set[int]) -> list[list[int]]:
    """Whole chains, each in the order it is played."""
    root: dict[int, int] = {q: q for q in quests}

    def find(q: int) -> int:
        while root[q] != q:
            root[q] = root[root[q]]
            q = root[q]
        return q
    first = {q: {p for w in book.before(q) for p in (w, *book.groups.get(book.quests[w]["ExclusiveGroup"] if w in book.quests else 0, ()))} for q in quests}
    for q in quests:
        first[q] |= book.stage[q] | {p for way in book.rules.get(q, {}).values() for p in way}
        if (after := book.quests[q]["RewardNextQuest"]) in quests:
            first[after].add(q)
        if (g := book.quests[q]["ExclusiveGroup"]) > 0:
            root[find(q)] = find(min(p for p in quests if book.quests[p]["ExclusiveGroup"] == g))
    for q in quests:
        for p in first[q]:
            if p in root:
                root[find(q)] = find(p)
    depth: dict[int, int] = {}

    def deep(q: int, seen=()) -> int:
        if q not in depth:
            depth[q] = 0 if q in seen else 1 + max([deep(p, (*seen, q)) for p in first[q] if p in quests and p != q], default=0)
        return depth[q]
    chains = defaultdict(list)
    for q in sorted(quests, key=lambda q: (deep(q), q)):
        chains[find(q)].append(q)
    return sorted(chains.values(), key=lambda c: (-len(c), c[0]))


def main() -> None:
    p = argparse.ArgumentParser()
    p.add_argument("regions", nargs="*")
    p.add_argument("--quests", default="")
    p.add_argument("--race", default="1", help="one, or several with commas: each client takes the next")
    p.add_argument("--klass", type=int, default=1)
    p.add_argument("--clients", type=int, default=1)
    p.add_argument("--limit", type=int, default=0)
    p.add_argument("--tag", required=True, help="new for each run, so that every character starts with no quest done")
    p.add_argument("--name", default="play")
    p.add_argument("--relog", action="store_true", help="logs out and in again before each quest is handed in")
    p.add_argument("--host", default="world-test-server")
    a = p.parse_args()
    codes = json.loads((WORK / "opcodes.json").read_text())
    book = Book(WORK / "esteria.sqlite")
    chosen = {int(q) for q in a.quests.split(",") if q} or {
        q for q, s in book.state.items() if s["state"] != "blocked" and (not a.regions or s["region"] in a.regions)}
    chains = ordered(book, chosen)
    if a.limit:
        chains = chains[:a.limit]
    done = multiprocessing.Queue()

    def lane(n: int, lanes: list[list[int]], again: int) -> None:
        number = n + again * a.clients  # new accounts too: characters() reads one character
        account, todo, tries = f"{a.tag}X{number}", list(lanes[n]), 0
        races = [int(r) for r in a.race.split(",")]
        race = races[n % len(races)]
        while todo and tries < 5:
            try:
                s = Session(account, codes, a.host)
                who = "P" + "".join(chr(97 + 10 * (i % 2) + int(d)) for i, d in enumerate(f"{a.tag[1:]}{number:02}")), race, a.klass
                s.enter(*who)
                s.wait(seconds=3)
                for _ in range(10):  # Common, or Orcish where the server refuses it
                    s.command(".gps", 0)
                    s.wait(test=lambda: any("doors" in t or "language" in t for t in s.said), seconds=10)
                    if any("doors" in t for t in s.said):
                        break
                    if any("language" in t for t in s.said):
                        s.lang = 8 - s.lang
                else:
                    raise RuntimeError(f"no command is answered: {s.said[-2:]}")
                seasons = (".event start 1", ".event start 12") if n == 0 else ()  # Midsummer and Hallow's End have quests here
                for c in (".gm off", ".character level 80", ".cheat god on", f".reset items all {who[0]}", *seasons):
                    s.command(c, 1)
                player, count = Player(s, book), 0
                player.relog = who if a.relog else ()
                while todo:
                    quest, begin = todo[0], time.time()
                    s.trouble = ""
                    try:
                        why = player.play(quest)
                    except (LookupError, ValueError, AttributeError, TypeError) as error:
                        why = f"the tester failed: {type(error).__name__} {error} in line {error.__traceback__.tb_next.tb_lineno}"
                    if why and s.trouble:
                        why += f" ({s.trouble})"
                    todo.pop(0)
                    count += 1
                    done.put(dict(quest=quest, title=book.state[quest]["title"], region=book.state[quest]["region"], race=race, passed=not why, why=why,
                                  how=player.how, seconds=round(time.time() - begin, 1)))
                    if count % 8 == 0:
                        s.command(f".reset items all {who[0]}", 0.2)
                s.leave()
            except (ConnectionError, OSError, struct.error, RuntimeError, LookupError, ValueError, AttributeError, TypeError, zlib.error) as error:
                tries += 1
                print(f"client {n}: {type(error).__name__} {error}", f"at quest {todo[0] if todo else '-'}", flush=True)
                time.sleep(5)
        for quest in todo:
            done.put(dict(quest=quest, title=book.state[quest]["title"], region=book.state[quest]["region"], race=race, passed=False, why="not played: the client was cut off", how=[], seconds=0))
    def play_all(chains: list[list[int]], clients: int, again: int) -> list[dict]:
        lanes: list[list[int]] = [[] for _ in range(clients)]
        for c in chains:
            min(lanes, key=len).extend(c)
        lanes = [x for x in lanes if x]
        workers = [multiprocessing.Process(target=lane, args=(n, lanes, again)) for n in range(len(lanes))]
        for w in workers:
            w.start()
            time.sleep(0.5)  # a crowd logging in at once is not what is tested
        results, total = [], sum(map(len, lanes))
        while len(results) < total:
            try:
                results.append(done.get(timeout=60))
            except queue.Empty:
                if not any(w.is_alive() for w in workers):
                    break
                continue
            if len(results) % 100 == 0:
                print(len(results), "of", total, "played,", sum(r["passed"] for r in results), "passed", flush=True)
        return results
    results = play_all(chains, a.clients, 0)
    # Once more with few clients and new characters: twenty at once in a cold region wait longer than the tester does.
    if failed := {r["quest"] for r in results if not r["passed"]}:
        print("first round", len(results) - len(failed), "of", len(results), flush=True)
        second = {r["quest"]: r | {"how": ["second try", *r["how"]]} for r in play_all(ordered(book, failed), min(4, a.clients), 1)}
        results = [second.get(r["quest"], r) for r in results]
    (WORK / "play").mkdir(exist_ok=True)
    (WORK / "play" / f"{a.name}.json").write_text(json.dumps(sorted(results, key=lambda r: r["quest"]), indent=1))
    print("played", len(results), "passed", sum(r["passed"] for r in results), Counter(re.sub(r"\d+", "N", r["why"]) for r in results if not r["passed"]).most_common(12))


if __name__ == "__main__":
    main()
