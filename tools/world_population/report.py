"""Writes COVERAGE.md: per region what was found, converted, played and left out, and how each kind of gap could be closed.

  python report.py      # after build.sh and the playtests; numbers come from the build and <work>/play/region-*.json
"""
import json
import re
import sqlite3
from collections import Counter, defaultdict

from snapshot import HERE, WORK, region_file
from transform import REGIONS

FIX = (  # pattern of a reason -> what would close the gap
    (r"drops nowhere|does not exist", "Name who carries the item (a donor with that loot, or by hand)."),
    (r"stands nowhere|stand nowhere", "A donor with that spawn. In Retail most of these appear by script or phase: rebuild with SmartAI summons."),
    (r"no donor says who (gives|ends)|nobody in the world ends|giver stands", "Name the giver or ender; mostly quests Retail starts by itself (map pop-ups) or in a scenario."),
    (r"waits for an event|no script gives", "Write the event with SmartAI, or turn it into a visit."),
    (r"cannot be used", "Make the object usable: a goober with a SmartAI credit."),
    (r"its chain never starts", "Close the gap of the quest it follows."),
    (r"asks for .*(pet battle)", "Mod-battlemon could take these; needs its own credit hook."),
    (r"asks for", "The client of 3.3.5 has no such objective: rewrite as kill, collect or visit by hand."),
    (r"place .* to reach", "Give the place by hand; Retail publishes no marker for it."),
    (r"shows 4 and 6", "Split the quest in two, or join targets by a common credit."),
    (r"under the ground|no ground here|outside the terrain", "The cave or building has no collision in Esteria's map: export it with the maps, then import again."),
    (r"garrison plots", "Belongs to mod-esteria-garrison; left alone on purpose."),
    (r"lift or ship", "Needs a transport of its own (path, map objects)."),
    (r"vehicle", "Needs a vehicle record in the client and server tables."),
    (r"flight or teleport", "Needs taxi paths on the sea maps."),
    (r"phase", "Other phases of the same place. Rebuild as a separate stage of the story if wanted."),
    (r"script|spell|effect only|step list|line of speech", "Rewrite the behaviour with a spell and SmartAI actions 3.3.5 has."),
)


def fix(reason: str) -> str:
    return next((text for pattern, text in FIX if re.search(pattern, reason)), "")


def general(reason: str) -> str:
    return re.sub(r"\s+", " ", re.sub(r"\([^()]*(\([^()]*\))?[^()]*\)", "", re.sub(r"-?\d+", "N", reason))).strip()


def main() -> None:
    db = sqlite3.connect(WORK / "esteria.sqlite")
    ask = lambda sql, *a: db.execute(sql, a).fetchall()  # noqa: E731
    played = {}
    for path in sorted((WORK / "play").glob("region-*.json")):
        for r in json.loads(path.read_text()):
            played.setdefault(r["quest"], []).append(r)
    out = ["# Coverage", "", "Made by `report.py`.", "",
           "**Quests.** Ready: every objective as in Retail. Simplified: finishable, but an objective is met by speaking or by reaching Retail's map marker, or some "
           "were dropped. Blocked: disabled, with a reason. Played: accepted, done and handed in over the network by a real session on the private realm.", "",
           "| Region | Ready | Simplified | Blocked | Played through | Failed in play |", "|---|--:|--:|--:|--:|--:|"]
    total = Counter()
    states = defaultdict(Counter)
    for region, state, n in ask("SELECT region,state,COUNT(*) FROM quest_state GROUP BY 1,2"):
        states[region][state] = n
    everyone = [t for tries in played.values() for t in tries if t["passed"]]
    out[4:4] = [f"The passed quests were done by {len({t['race'] for t in everyone})} races of both factions, Esteria's own included; "
                f"{sum('logged out and in before handing in' in t['how'] for t in everyone):,} of {len(everyone):,} with a logout in between.", ""] if everyone else []
    region_of = dict(ask("SELECT quest,region FROM quest_state"))
    ok, bad = Counter(), Counter()
    for q, tries in played.items():
        if q in region_of:
            (ok if any(t["passed"] for t in tries) else bad)[region_of[q]] += 1
    for r in REGIONS:
        s, n = states[r["name"]], r["name"]
        row = [s["ready"], s["simplified"], s["blocked"], ok[n], bad[n]]
        total.update(dict(enumerate(row)))
        out.append(f"| {n} | " + " | ".join(f"{v:,}" for v in row) + " |")
    out.append("| **All** | " + " | ".join(f"**{total[i]:,}**" for i in range(5)) + " |")
    out += ["", "**World.** Found: rows in the main donor's export plus what the other donors added. Placed: in the world after every check.", "",
            "| Region | Creatures found | placed | kinds | Objects found | placed | Merchants | Gathering nodes | Patrols |", "|---|--:|--:|--:|--:|--:|--:|--:|--:|"]
    for r in REGIONS:
        found = Counter()
        for stage in ("packs", "fill"):
            if region_file(stage, r["name"]).is_file():
                p = sqlite3.connect(region_file(stage, r["name"]))
                for t in ("creature", "gameobject"):
                    if p.execute("SELECT 1 FROM sqlite_master WHERE name=?", (t,)).fetchone():
                        found[t] += p.execute(f"SELECT COUNT(*) FROM {t}").fetchone()[0]
        one = lambda sql: ask(sql, r["name"])[0][0]  # noqa: E731,B023
        out.append(f"| {r['name']} | {found['creature']:,} | {one('SELECT COUNT(*) FROM creature WHERE _region=?'):,} | {one('SELECT COUNT(DISTINCT id) FROM creature WHERE _region=?'):,} | "
                   f"{found['gameobject']:,} | {one('SELECT COUNT(*) FROM gameobject WHERE _region=?'):,} | "
                   f"{one('SELECT COUNT(*) FROM creature_template WHERE npcflag&128 AND _region=?'):,} | "
                   f"{one('SELECT COUNT(*) FROM gameobject g JOIN gameobject_template t ON t.entry=g.id WHERE t.type=3 AND t.Data1 AND g._region=?'):,} | "
                   f"{one('SELECT COUNT(*) FROM creature WHERE MovementType=2 AND _region=?'):,} |")
    empty = [r["name"] for r in json.loads((HERE / "regions.json").read_text(encoding="utf-8"))["regions"] if not (r.get("whe") or r.get("no_pack"))]
    if empty:
        out += ["", f"**Without any content in any donor:** {', '.join(empty)}. The land exists in Esteria; none of the donors has a usable spawn on it. (Harandar is in `draconic`, but Esteria took its land out of the sea.)"]
    out += ["", "## Blocked quests", "", "| Reason | Quests | What would close it |", "|---|--:|---|"]
    for reason, n in Counter(general(r[0]) for r in ask("SELECT reason FROM quest_state WHERE state='blocked'")).most_common():
        out.append(f"| {reason} | {n} | {fix(reason)} |")
    out += ["", "## Quests known to a donor and not imported", "", "| Reason | Quests | What would close it |", "|---|--:|---|"]
    missing = Counter(general(r[0]) for r in ask("SELECT reason FROM issue WHERE kind='missing quest'"))
    for reason, n in missing.most_common(25):
        out.append(f"| {reason} | {n} | {fix(reason)} |")
    out += ["", "## Failed in play", "", "| Reason | Quests |", "|---|--:|"]
    for reason, n in Counter(general(t[-1]["why"]) for t in played.values() if not any(x["passed"] for x in t)).most_common(20):
        out.append(f"| {reason} | {n} |")
    out += ["", "## Creatures, objects and scripts left out", "", "| What | Reason | Rows | What would close it |", "|---|---|--:|---|"]
    for (kind, reason), n in Counter((k, general(r)) for k, r in ask("SELECT kind,reason FROM issue WHERE kind<>'missing quest'")).most_common(40):
        out.append(f"| {kind} | {reason} | {n:,} | {fix(reason)} |")
    (HERE / "COVERAGE.md").write_text("\n".join(out) + "\n", encoding="utf-8", newline="\n")
    listing = [f"{q}\t{region}\t{title}\t{reason}" for q, title, region, reason in ask("SELECT quest,title,region,reason FROM quest_state WHERE state='blocked' ORDER BY region,quest")]
    (HERE / "blocked_quests.tsv").write_text("quest\tregion\ttitle\treason\n" + "\n".join(listing) + "\n", encoding="utf-8", newline="\n")
    print("\n".join(out[6:24]))


if __name__ == "__main__":
    main()
