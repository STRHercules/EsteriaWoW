"""Ship spells and the Ship's Whistle item for the client registry overlay and the server.

The sail settings are vehicle action-bar spells (creature_template_spell of every hull, seamless_ships.sql):
  962001 Furl Sails  aura: speed -100%, removes Half Sail
  962002 Half Sail   aura: speed -50%, removes Furl Sails
  962003 Full Sail   removes both
  962004 Ship's Whistle: the item's on-use spell; never cast (item_seamless_ship_whistle handles the use)
  962021 Ship Hearth: reusable return to the deployed deck (item_seamless_ship_hearth, item 961053).
Item 961050 Ship's Whistle gets an Item.dbc row so the client shows its icon before the item cache fills.

New client rows go to a copy of the current registry overlay (Data/Retail/RetailCasc.ini tables=); the client adds
them on top of its base DBCs. The server gets the spells as spell_dbc rows. Run install with WoW closed.

  python make_ship_registry.py plan
  python make_ship_registry.py install     # new registry revision + ../data/sql/db-world/seamless_ship_spells.sql

Undo: point tables= in RetailCasc.ini back at the revision install printed.
"""

from __future__ import annotations

import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import make_test_map as m  # noqa: E402

lib = m.lib
RETAIL = m.CLIENT_DATA / "Retail"
INI = RETAIL / "RetailCasc.ini"
SQL_FILE = m.HERE.parent / "data" / "sql" / "db-world" / "seamless_ship_spells.sql"
HEARTH_ITEM, HEARTH_DISPLAY, HEARTH_SPELL = 961053, 6418, 962021
WHISTLE_ITEM = 961050   # client item ids above ~5M fail to load (registry Item.dbc)
WHISTLE_DISPLAY = 30959  # the orphan / Huffer's whistle
NAME_MASK = 16712190     # the stock Name/Description Lang_Mask

# 3.3.5 Spell.dbc field indices
CAST_TIME, RECOVERY, DURATION, RANGE, ITEM_CLASS = 28, 29, 40, 46, 68
EFFECT, BASE_POINTS, TARGET_A, AURA, TRIGGER = 71, 80, 86, 95, 116
DAMAGE_MULT, ICON, NAME, DESCRIPTION, TOOLTIP, SCHOOL = 216, 133, 136, 170, 187, 225
APPLY_AURA, DUMMY, REMOVE_AURA = 6, 3, 164
MOD_DECREASE_SPEED = 33  # all move types: a water-walking ship uses its run speed
TARGET_UNIT_CASTER = 1
INSTANT, INFINITE, SELF_RANGE = 1, 21, 1
ICON_TURTLE, ICON_GALE, ICON_WINDFURY = 1588, 2837, 1397

FURL, HALF, FULL, WHISTLE_SPELL = 962001, 962002, 962003, 962004

# (id, name, icon, description, aura tooltip, effects as (effect, aura, base points, trigger spell))
SPELLS = [
    (FURL, "Furl Sails", ICON_TURTLE, "Furl the sails and drift to a stop.", "Sails furled.",
     [(APPLY_AURA, MOD_DECREASE_SPEED, -100, 0), (REMOVE_AURA, 0, 0, HALF)]),
    (HALF, "Half Sail", ICON_GALE, "Sail at half speed.", "Half sail: speed reduced by 50%.",
     [(APPLY_AURA, MOD_DECREASE_SPEED, -50, 0), (REMOVE_AURA, 0, 0, FURL)]),
    (FULL, "Full Sail", ICON_WINDFURY, "Set every sail and sail at full speed.", "",
     [(REMOVE_AURA, 0, 0, FURL), (REMOVE_AURA, 0, 0, HALF)]),
    (HEARTH_SPELL, "Ship Hearth", 189,
     "Return to the deck of your summoned ship.", "", [(DUMMY, 0, 0, 0)]),
    (WHISTLE_SPELL, "Ship's Whistle", ICON_WINDFURY,
     "Calls your ship to you in deep water or at a dock. Use again to send it away.", "",
     [(DUMMY, 0, 0, 0)]),
]


def spell_row(db: lib.Dbc, spell) -> list[int]:
    sid, name, icon, description, tooltip, effects = spell
    row = [0] * 234
    row[0] = sid
    row[CAST_TIME], row[RANGE], row[ITEM_CLASS], row[SCHOOL] = INSTANT, SELF_RANGE, -1, 1
    row[ICON] = icon
    if sid == HEARTH_SPELL:
        row[CAST_TIME], row[31] = 7, 31  # 8690 Hearthstone: 10 seconds, interruptible
    if sid not in (WHISTLE_SPELL, HEARTH_SPELL):
        row[RECOVERY] = 1000
    if any(e[0] == APPLY_AURA for e in effects):
        row[DURATION] = INFINITE
    for i, (effect, aura, points, trigger) in enumerate(effects):
        row[EFFECT + i], row[AURA + i], row[BASE_POINTS + i] = effect, aura, points
        row[TARGET_A + i], row[TRIGGER + i] = TARGET_UNIT_CASTER, trigger
    for i in range(3):
        row[DAMAGE_MULT + i] = lib.f2u(1.0)
    lib.set_loc(db, row, NAME, name, NAME_MASK)
    lib.set_loc(db, row, DESCRIPTION, description, NAME_MASK)
    lib.set_loc(db, row, TOOLTIP, tooltip, NAME_MASK)
    lib.set_loc(db, row, NAME + 17, "", NAME_MASK - 2)  # rank text
    return [v & 0xFFFFFFFF for v in row]  # stored unsigned, as read from a DBC


def current_registry() -> tuple[Path, str]:
    config = INI.read_bytes().decode("utf-8")
    tables = next(line.split("=", 1)[1] for line in config.splitlines() if line.startswith("tables="))
    return RETAIL / tables, config


def free_ids() -> None:
    cf = m.client_files()
    taken = [s[0] for s in SPELLS if m.client_dbc(cf, "Spell").get(s[0])]
    items = m.client_dbc(cf, "Item")
    taken += [i for i in (WHISTLE_ITEM, HEARTH_ITEM) if items.get(i)]
    server = m.server_dbc("Spell")
    taken += [s[0] for s in SPELLS if server.get(s[0])]
    if taken:
        raise SystemExit(f"ids already in base data: {taken}")


def main() -> None:
    action = sys.argv[1] if len(sys.argv) > 1 else "plan"
    registry, config = current_registry()
    spell = lib.Dbc((registry / "spell.dbc").read_bytes())
    item = lib.Dbc((registry / "item.dbc").read_bytes())
    ours = {s[0] for s in SPELLS}
    spell.rows = [r for r in spell.rows if r[0] not in ours]  # rebuilding over an earlier install of ours
    item.rows = [r for r in item.rows if r[0] not in (WHISTLE_ITEM, HEARTH_ITEM)]
    free_ids()
    spell_rows = [spell_row(spell, s) for s in SPELLS]
    spell.rows.extend(spell_rows)
    item.rows.append([HEARTH_ITEM, 15, 0, -1, -1, HEARTH_DISPLAY, 0, 0])
    item.rows.append([WHISTLE_ITEM, 15, 0, -1, -1, WHISTLE_DISPLAY, 0, 0])  # misc junk, no equip slot
    data = {"spell.dbc": spell.to_bytes(), "item.dbc": item.to_bytes()}
    revision = "seamless-ships-" + hashlib.sha256(data["spell.dbc"] + data["item.dbc"]).hexdigest()[:12]
    print(f"registry {registry.name} -> {revision}: spells {sorted(ours)}, items {WHISTLE_ITEM}, {HEARTH_ITEM}")
    if action != "install":
        return

    running = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
    if "wow.exe" in running or "wowclient" in running:
        raise SystemExit("Close WoW first: the client holds its registry open.")
    target = RETAIL / "Registries" / revision
    if not target.exists():
        shutil.copytree(registry, target)
        for name, blob in data.items():
            (target / name).write_bytes(blob)
    assert lib.Dbc((target / "spell.dbc").read_bytes()).get(FURL) == spell_rows[0], "read-back failed"
    lines = [f"tables=Registries/{revision}" if line.startswith("tables=") else line
             for line in config.splitlines()]
    INI.write_bytes(("\r\n".join(lines) + "\r\n").encode("utf-8"))  # the client's ini is CRLF

    cols = m.db_columns("spell_dbc")
    sql = "".join(m.insert_sql("spell_dbc", cols, spell, r) for r in spell_rows)
    SQL_FILE.write_text("-- Ship sail spells and the whistle's spell (generated by tools/make_ship_registry.py).\n"
                        + sql, encoding="utf-8", newline="\n")
    print(f"installed {target.name} (was {registry.name}), wrote {SQL_FILE}")


if __name__ == "__main__":
    main()
