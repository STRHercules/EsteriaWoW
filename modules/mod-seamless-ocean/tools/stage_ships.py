"""The ship game's data: cannon and ship spells, sailing materials, the Retail-model hulls and their vehicles, the
Sailing achievements and titles. Server SQL and the dev client's data.

  python tools/stage_ships.py sql        # data/sql/db-world/seamless_ships_dbc.sql (reads housing-stage, ac-database)
  python tools/stage_ships.py plan       # what install would add to the client
  python tools/stage_ships.py install    # WoW closed: registry overlay revision + Patch-<32 Z>SeamlessShips.MPQ

Hulls on Retail art load natively: CreatureModelData names retail\\<fdid>.m2 and the original Retail files (model, skin,
textures; read from the local install on T:) ride in the archive under the CASC cache keys the client reads before the
CDN (EsteriaRetail\\wow-<build>\\<locale>\\<fdid>.bin, as Great Sea places). Nothing is converted.

Client:
- A registry overlay revision (Data/Retail/RetailCasc.ini tables=) adding SPELLS, the two material items and the
  hulls' CreatureModelData / CreatureDisplayInfo rows.
- Patch-<32 Z>SeamlessShips.MPQ: Vehicle / VehicleSeat / Achievement / Achievement_Category / CharTitles rebuilt
  from the copies the client reads today (Limousine's vehicles, Skate's achievements) plus ours, and the Retail files.
  It outranks those archives: rerun this install after make_test_map.py, limousine or stage_skate.py installs.
Undo: delete the archive, copy the RetailCasc.ini backup install prints back.
Apply order on the server: seamless_ship_vehicles.sql, seamless_ships.sql, seamless_ships_dbc.sql,
seamless_ships_game.sql (world) and db-characters/seamless_ships_game.sql.
"""

from __future__ import annotations

import hashlib
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path
from typing import NamedTuple

HERE = Path(__file__).resolve().parent
MODULES = HERE.parents[1]
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(MODULES / "mod-battlemon/tools"))
import make_ship_registry as registry_tool  # noqa: E402
import make_test_map as m  # noqa: E402
import stage_achievements as battlemon  # noqa: E402  (patch order and archive reader)

lib = m.lib
f2u = lib.f2u
CLIENT_DATA = m.CLIENT_DATA
ARCHIVE = "Patch-" + "Z" * 32 + "SeamlessShips.MPQ"
SQL_FILE = HERE.parent / "data/sql/db-world/seamless_ships_dbc.sql"
MASK = registry_tool.NAME_MASK
MINUS_ONE = 0xFFFFFFFF
CASC_VENDOR = str(m.REPO / "RaceGuide/sources/Converter")
RETAIL_INSTALL = os.environ.get("ESTERIA_RETAIL", r"T:\World of Warcraft")

# ------------------------------------------------------------------------------------------------ ids
# Keep in step with src/SeamlessShips.cpp / SeamlessShips.h.
TIMBER, DOUBLOON = 961051, 961052
TIMBER_DISPLAY, DOUBLOON_DISPLAY = 21102, 32278  # Simple Wood, INV_Misc_Coin_09
CATEGORY, CATEGORY_NAME = 15302, "Sailing"
TITLES = {180: (145, "%s the Circumnavigator"), 181: (146, "%s, Terror of the Seas"),
          182: (147, "%s the Dread Pirate"), 183: (148, "Admiral %s")}  # id: (bit, name)

CONTROL_VEHICLE = m.CONTROL_VEHICLE  # steam tank: driver controls and vehicle UI
PASSENGER_VEHICLE = 472              # icebreaker frigate: its seats are the passenger template
FIRST_EXTRA_SEAT = 914630


class Art(NamedTuple):
    display: int     # CreatureModelData and CreatureDisplayInfo id
    fdid: int        # Retail model FileDataID
    scale: float     # CreatureDisplayInfo scale; seat offsets below are in scaled yards
    deck: float      # deck height above the model origin, model units (measured; shortcut: tune in game)
    name: str


ARTS = [
    Art(3630001, 1542609, 0.6, 10.5, "Kul Tiran sloop"),
    Art(3630002, 1452787, 0.6, 3.5, "Nightborne sloop"),
    Art(3630003, 1496557, 0.55, 5.75, "Alliance battleship"),
    Art(3630004, 1521101, 0.55, 8.5, "Forsaken ship"),
    Art(3630005, 1447830, 0.55, 6.0, "Pirate ship"),
]


class NewHull(NamedTuple):
    vehicle: int     # Vehicle id; its driver seat gets the same VehicleSeat id
    entry: int       # creature (SeamlessShips.h Hulls)
    art: int         # ARTS display
    turn: float      # rad/s, matches Hulls turnRate
    layout: str      # sloop: 5 passengers, cannons in seats 6-7; galleon: deck in seat 1, cannons in seats 2-7
    zoom: tuple[float, float, float]  # camera on entering, closest, farthest (yd), every seat of the hull
    deck_vehicle: int = 0
    helm: tuple[float, float, float] | None = None  # set for a model that faces astern: its helm, other seats turn


HULLS = [
    NewHull(914620, 9610009, 3630001, 1.8, "sloop", (35.0, 8.0, 100.0)),
    NewHull(914621, 9610010, 3630002, 1.8, "sloop", (35.0, 8.0, 100.0)),
    NewHull(914622, 9610011, 3630003, 0.9, "galleon", (60.0, 15.0, 160.0), 914624,  # deck 9610026
            (-19.0, 0.0, 6.62)),
    NewHull(914623, 9610012, 3630004, 0.9, "galleon", (60.0, 15.0, 160.0), 914625),  # deck 9610027
]

# The make_test_map.py hulls' vehicles: their seats get the same seat zoom in our archive (client only: the
# server ignores camera fields). Only the seats of our own ids: the passenger seats they borrow from stock vehicles
# keep the stock range. Rowboats and the canoe keep it too.
OLD_HULL_ZOOM = {914600: (30.0, 8.0, 80.0), 914604: (30.0, 8.0, 80.0),
                 914606: (50.0, 15.0, 130.0), 914607: (50.0, 15.0, 130.0)}

# VehicleSeat: the seat's own camera range. ENABLE_VEHICLE_ZOOM (Flags 0x01000000) caps the camera at 50 yd
# (CGCamera::UpdateMotion); FlagsB 0x400 instead applies CameraEnteringZoom/SeatZoomMin/SeatZoomMax (columns
# 55-57) uncapped (CGUnit_C vehicle camera setup, wowdecomp UnitVehicle_C.cpp).
SEAT_FLAG_VEHICLE_ZOOM = 0x01000000
SEATB_ZOOM = 0x400 | 0x800 | 0x4000 | 0x8000  # use seat zoom, preferred distance, min, max


def zoom_seat(row: list[int], zoom: tuple[float, float, float]) -> list[int]:
    row[1] &= ~SEAT_FLAG_VEHICLE_ZOOM
    row[45] |= SEATB_ZOOM
    row[55:58] = [f2u(z) for z in zoom]
    return row


def rezoom_old_hulls(veh: lib.Dbc, seat: lib.Dbc) -> list[int]:
    changed = []
    for vid, zoom in OLD_HULL_ZOOM.items():
        for sid in [s for s in veh.get(vid)[6:14] if s >= m.SHIP_VEHICLE]:  # stock seats are shared: leave them
            i = next(n for n, r in enumerate(seat.rows) if r[0] == sid)
            seat.rows[i] = zoom_seat(list(seat.rows[i]), zoom)
            changed.append(sid)
    return changed

# ------------------------------------------------------------------------------------------------ spells
# Spell.dbc 3.3.5 field indices
CATEGORY_F, ATTR, STANCES, STANCES_NOT, TARGETS = 1, 4, 12, 14, 17
CAST_TIME, RECOVERY, CATEGORY_RECOVERY, AURA_INTERRUPT, DURATION = 28, 29, 30, 32, 40
POWER, MANA, RANGE, SPEED = 41, 42, 46, 47
EFFECT, DIE, BASE_POINTS, TARGET_A, TARGET_B, RADIUS, AURA, TRIGGER = 71, 74, 80, 86, 89, 92, 95, 116
EFFECT_ARRAYS = (71, 74, 77, 80, 83, 86, 89, 92, 95, 98, 101, 104, 107, 110, 113, 116, 119)
CLASS_MASK, VISUAL, ICON_F, ACTIVE_ICON = 122, 131, 133, 134
NAME_F, RANK_F, DESCRIPTION, TOOLTIP = 136, 153, 170, 187
START_RECOVERY, START_CATEGORY, MANA_PCT, FAMILY, FAMILY_FLAGS, DAMAGE_MULT = 205, 206, 204, 208, 209, 216
DUMMY, APPLY_AURA = 3, 6
AURA_DUMMY, MOD_INCREASE_SPEED, MOD_DECREASE_SPEED = 4, 31, 33
TARGET_UNIT_CASTER, TARGET_UNIT_TARGET_ENEMY, TARGET_UNIT_TARGET_ANY = 1, 6, 25
RANGE_SELF, RANGE_100, INFINITE, EIGHT_SECONDS = 1, 135, 21, 31
ATTR0_CANT_CANCEL = 0x80000000

DONOR_SHOT, DONOR_CLICK, DONOR_AURA = 70021, 46598, 2983  # Gunship Cannon Fire, Ride Vehicle Hardcoded, Sprint


class Spell(NamedTuple):
    id: int
    donor: int
    name: str
    icon: int
    description: str
    tooltip: str = ""
    recovery: int = 0        # ms
    target: int = TARGET_UNIT_TARGET_ANY
    range: int = RANGE_100
    aura: int = 0            # APPLY_AURA spells: the aura; else the effect is DUMMY
    points: int = 0          # aura value
    duration: int = 0


SPELLS = [
    Spell(962005, DONOR_SHOT, "Ship's Hold", 202, "Open the ship's hold: stow and take cargo, patch the hull, "
          "salvage wreckage and strike or fly your colours.", recovery=1000, target=TARGET_UNIT_CASTER,
          range=RANGE_SELF),
    Spell(962010, DONOR_SHOT, "Aimed Cannon", 3761, "Fire a built-in hull gun at your target. Ships without hull guns use the nearest unmanned cannon.", recovery=3000),
    Spell(962011, DONOR_SHOT, "Broadside", 5796, "Fire built-in guns and unmanned cannons at targets off either side within 100 yards.",
          recovery=12000, target=TARGET_UNIT_CASTER, range=RANGE_SELF),
    Spell(962012, DONOR_SHOT, "Chain Shot", 1696, "Fire chained balls into the target's rigging: half damage and "
          "slows it by 50% for 8 sec.", recovery=15000),
    Spell(962013, DONOR_AURA, "Chained", 1696, "Rigging fouled by chain shot.", "Speed reduced by 50%.",
          target=TARGET_UNIT_TARGET_ENEMY, aura=MOD_DECREASE_SPEED, points=-50, duration=EIGHT_SECONDS),
    Spell(962014, DONOR_AURA, "Ship's Colours", 3390, "This ship flies its colours: open to ship combat.",
          "Open to ship combat.", target=TARGET_UNIT_CASTER, range=RANGE_SELF, aura=AURA_DUMMY, duration=INFINITE),
    Spell(962015, DONOR_SHOT, "Pirate Shot", 5826, "A pirate gun's shot."),
    Spell(962016, DONOR_AURA, "Rigging", 2837, "Upgraded rigging.", "Speed increased by $s1%.",
          target=TARGET_UNIT_CASTER, range=RANGE_SELF, aura=MOD_INCREASE_SPEED, points=5, duration=INFINITE),
    Spell(962017, DONOR_SHOT, "Fire Cannon", 3761, "Fire this cannon at your target.", recovery=2500),
    Spell(962018, DONOR_SHOT, "Grapeshot", 2147, "A spread of shot: hits everything within 10 yards of the target, "
          "cutting through crews and sea creatures.", recovery=10000),
    Spell(962019, DONOR_CLICK, "Board", 332, "Board the ship.", range=RANGE_SELF),
    Spell(962020, DONOR_SHOT, "Cannon Shot", 3761, "A broadside cannon's shot."),
]


def spell_row(db: lib.Dbc, donor: list[int], s: Spell) -> list[int]:
    row = list(donor)
    row[0] = s.id
    for field in (CATEGORY_F, CATEGORY_RECOVERY, POWER, MANA, MANA_PCT, FAMILY, ACTIVE_ICON, STANCES, STANCES + 1,
                  STANCES_NOT, STANCES_NOT + 1, TARGETS, START_RECOVERY, START_CATEGORY, AURA_INTERRUPT):
        row[field] = 0
    row[CLASS_MASK:CLASS_MASK + 9] = [0] * 9
    row[FAMILY_FLAGS:FAMILY_FLAGS + 3] = [0] * 3
    for i in (1, 2):  # one effect
        for base in EFFECT_ARRAYS:
            row[base + i] = 0
    row[ATTR] &= ~ATTR0_CANT_CANCEL
    row[CAST_TIME], row[RECOVERY], row[RANGE], row[ICON_F] = 1, s.recovery, s.range, s.icon
    row[TARGET_A], row[TARGET_B], row[RADIUS], row[TRIGGER] = s.target, 0, 0, 0
    if s.aura:
        assert row[EFFECT] == APPLY_AURA, s
        row[AURA], row[DIE], row[BASE_POINTS] = s.aura, 1, (s.points - 1) & MINUS_ONE  # value = points + 1d1
        row[DURATION], row[VISUAL] = s.duration, 0
    else:
        row[EFFECT], row[AURA], row[DIE], row[BASE_POINTS], row[DURATION] = DUMMY, 0, 0, 0, 0
        if s.id in (962012, 962017, 962018, 962020):
            row[VISUAL] = 962020
        elif s.id == 962010 or s.donor != DONOR_SHOT or s.target == TARGET_UNIT_CASTER:
            row[VISUAL], row[SPEED] = 0, 0  # only aimed shots keep the cannon-ball missile
    row[DAMAGE_MULT:DAMAGE_MULT + 3] = [f2u(1.0)] * 3
    lib.set_loc(db, row, NAME_F, s.name, MASK)
    lib.set_loc(db, row, RANK_F, "", MASK - 2)
    lib.set_loc(db, row, DESCRIPTION, s.description, MASK)
    lib.set_loc(db, row, TOOLTIP, s.tooltip, MASK)
    return row


def spell_rows(db: lib.Dbc, donors: lib.Dbc) -> list[list[int]]:
    return [spell_row(db, donors.get(s.donor), s) for s in SPELLS]


# ------------------------------------------------------------------------------------------------ achievements
# id, supercedes, title, description, points, icon, title reward  (ids match the enum in src/SeamlessShips.cpp)
ACHIEVEMENTS = [
    (9700, 0, "Sea Legs", "Whistle up a ship of your own.", 10, 580, 0),
    (9701, 0, "Longboat Captain", "Buy a Longboat at a Shipwright.", 10, 2759, 0),
    (9702, 9701, "Sloop Captain", "Buy a Sloop at a Shipwright.", 10, 2759, 0),
    (9703, 9702, "Tier IV Captain", "Unlock Tier IV hulls at a Shipwright.", 20, 2759, 0),
    (9704, 9703, "Tier V Captain", "Unlock Tier V hulls at a Shipwright.", 25, 2759, 0),
    (9705, 0, "Shipshape Collection", "Sail every hull a Shipwright builds.", 25, 2578, 0),
    (9706, 0, "Weighing Anchor", "Sail 1,000 yards.", 5, 580, 0),
    (9707, 9706, "Coastal Hopper", "Sail 10,000 yards.", 10, 580, 0),
    (9708, 9707, "Blue Water Sailor", "Sail 50,000 yards.", 10, 2578, 0),
    (9709, 9708, "Old Salt", "Sail 100,000 yards.", 20, 2578, 0),
    (9710, 9709, "Ocean Crosser", "Sail 500,000 yards.", 25, 2759, 0),
    (9711, 9710, "Circumnavigator", "Sail 1,000,000 yards.", 50, 2759, 180),
    (9712, 0, "The Seven Seas", "Sail seven of the open seas.", 20, 2578, 0),
    (9713, 0, "Chart Maker", "Sail from one sea into the next 100 times.", 10, 2759, 0),
    (9714, 0, "Ferryman", "Sail 10,000 yards with a passenger aboard.", 10, 4145, 0),
    (9715, 0, "All Hands on Deck", "Sail with every seat of your ship taken.", 10, 4145, 0),
    (9716, 0, "Laden to the Gunwales", "Fill your ship's hold.", 10, 2764, 0),
    (9717, 0, "Refit", "Buy a ship upgrade.", 5, 2764, 0),
    (9718, 9717, "Master Shipwright", "Raise one upgrade of a hull to its highest rank.", 10, 2764, 0),
    (9719, 9718, "Pride of the Fleet", "Raise every Tier V hull upgrade to its highest rank.", 25, 2764, 0),
    (9720, 0, "Run Out the Guns", "Mount a cannon on your ship.", 5, 3761, 0),
    (9721, 9720, "Ship of the Line", "Mount six cannons on a Tier V ship.", 20, 3761, 0),
    (9722, 0, "Gunner's Mate", "Fire 100 shots from your ship.", 5, 3761, 0),
    (9723, 0, "Master Gunner", "Fire 500 shots from cannons on other captains' ships.", 10, 351, 0),
    (9724, 9722, "Thunder of the Guns", "Fire 5,000 shots from your ship.", 25, 5796, 0),
    (9725, 0, "Shot and Shell", "Kill 50 creatures with cannon fire.", 10, 2147, 0),
    (9726, 9725, "Broadside Butcher", "Kill 500 creatures with cannon fire.", 20, 2147, 0),
    (9727, 0, "Pirate Hunter", "Sink a pirate ship.", 10, 5826, 0),
    (9728, 9727, "Scourge of Pirates", "Sink 10 pirate ships.", 10, 5826, 0),
    (9729, 9728, "Bane of the Black Flag", "Sink 50 pirate ships.", 20, 5826, 0),
    (9730, 9729, "Terror of the Seas", "Sink 250 pirate ships.", 50, 5826, 181),
    (9731, 0, "Pieces of Eight", "Loot 100 Pirate Doubloons.", 10, 3328, 0),
    (9732, 0, "Patch and Pray", "Patch your hull with timber 25 times.", 10, 2764, 0),
    (9733, 0, "Show Your Colours", "Open your ship to ship combat.", 5, 3390, 0),
    (9734, 0, "First Blood at Sea", "Sink another player's ship.", 10, 3390, 0),
    (9735, 9734, "Privateer", "Sink 10 players' ships.", 20, 3390, 0),
    (9736, 9735, "The Dread Pirate", "Sink 100 players' ships.", 50, 3390, 182),
    (9737, 0, "Davy Jones' Locker", "Have your ship sunk.", 5, 1696, 0),
    (9738, 0, "Salvage Rights", "Salvage cargo from a wreck.", 10, 202, 0),
    (9739, 0, "Admiral", "Complete Tier V Captain, Old Salt, The Seven Seas, Bane of the Black Flag, Thunder of the "
     "Guns, Pride of the Fleet and Privateer.", 50, 4145, 183),
]
assert [a[0] for a in ACHIEVEMENTS] == list(range(9700, 9740))


def achievement_rows(db: lib.Dbc) -> list[list[int]]:
    rows = []
    for order, (aid, prev, title, desc, points, icon, reward) in enumerate(ACHIEVEMENTS, 1):
        r = [0] * 62
        r[0], r[1], r[2], r[3] = aid, MINUS_ONE, MINUS_ONE, prev
        lib.set_loc(db, r, 4, title, MASK)
        lib.set_loc(db, r, 21, desc, MASK)
        r[38], r[39], r[40], r[42] = CATEGORY, points, order, icon
        lib.set_loc(db, r, 43, f'Title Reward: {TITLES[reward][1].replace("%s", "").strip(", ")}' if reward else "",
                    MASK)
        rows.append(r)
    return rows


def category_row(db: lib.Dbc) -> list[int]:
    r = [0] * 20
    r[0], r[1] = CATEGORY, MINUS_ONE
    lib.set_loc(db, r, 2, CATEGORY_NAME, MASK)
    r[19] = 13  # after Skate (12)
    return r


def title_rows(db: lib.Dbc) -> list[list[int]]:
    rows = []
    for tid, (bit, name) in TITLES.items():
        r = [0] * 37
        r[0] = tid
        lib.set_loc(db, r, 2, name, MASK)
        lib.set_loc(db, r, 19, name, MASK)
        r[36] = bit
        rows.append(r)
    return rows


# ------------------------------------------------------------------------------------------------ hull art

def casc():
    sys.path.insert(0, CASC_VENDOR)
    from wotlkconv.casc import CascStorage
    return CascStorage.open(RETAIL_INSTALL, product="wow")


def chunks(b: bytes):
    i = 0
    while i + 8 <= len(b):
        n = struct.unpack_from("<I", b, i + 4)[0]
        yield b[i:i + 4].decode("latin-1"), b[i + 8:i + 8 + n]
        i += 8 + n


class Shape(NamedTuple):
    files: list[int]                       # the model, its skins and textures
    box: tuple[float, ...]                 # min x/y/z, max x/y/z, model units
    beam: float                            # half beam at or below the deck, model units


def shape(st, art: Art) -> Shape:
    """The model's own files (all-hardcoded textures, no skeleton or animation files on these ships) and its size."""
    model = st.read_file_id(art.fdid)
    found = dict(chunks(model))
    md21 = found["MD21"]
    assert "SKID" not in found and "AFID" not in found, f"{art.name}: has a skeleton or animation files"
    ntex, otex = struct.unpack_from("<II", md21, 0x50)
    assert all(struct.unpack_from("<I", md21, otex + 16 * i)[0] == 0 for i in range(ntex)), \
        f"{art.name}: a texture is not hardcoded; its display needs texture variations"
    nvert, overt = struct.unpack_from("<II", md21, 0x3C)
    pos = [struct.unpack_from("<3f", md21, overt + 48 * i) for i in range(nvert)]
    box = tuple(min(p[k] for p in pos) for k in range(3)) + tuple(max(p[k] for p in pos) for k in range(3))
    beam = max(abs(p[1]) for p in pos if p[2] <= art.deck + 0.5)
    files = [art.fdid]
    for tag in ("SFID", "TXID"):
        c = found.get(tag, b"")
        files += [v for v in struct.unpack_from(f"<{len(c) // 4}I", c) if v]
    return Shape(files, box, beam)


def seat_offsets(art: Art, s: Shape, layout: str) -> tuple[list[tuple[float, float, float]], list]:
    """Hull seat offsets (seat 0 the helm) in scaled yards, and the galleon deck's own 8 seats (relative to the deck,
    which sits in hull seat 1). Models face +x. shortcut: placed from the bounds; tune each seat in game."""
    k = art.scale
    cx, half, beam, deck = (s.box[0] + s.box[3]) / 2 * k, (s.box[3] - s.box[0]) / 2 * k, s.beam * k, art.deck * k
    helm = (cx - 0.7 * half, 0.0, deck)
    if layout == "sloop":
        crew = [(cx - 0.35 * half, 0.4 * beam), (cx - 0.35 * half, -0.4 * beam), (cx, 0.4 * beam),
                (cx, -0.4 * beam), (cx + 0.35 * half, 0.0)]
        guns = [(cx + 0.1 * half, 0.8 * beam), (cx + 0.1 * half, -0.8 * beam)]
        return [helm] + [(x, y, deck) for x, y in crew + guns], []
    guns = [(cx + dx * half, side * 0.85 * beam) for dx in (0.0, 0.35, -0.35) for side in (1, -1)]
    deck_seats = [(dx * half, side * 0.35 * beam, 0.0) for dx in (-0.5, -0.17, 0.17, 0.5) for side in (1, -1)]
    return [helm, (cx, 0.0, deck)] + [(x, y, deck) for x, y in guns], deck_seats


def model_rows(cmd: lib.Dbc, cdi: lib.Dbc, shapes: dict[int, Shape], arts=ARTS) -> tuple[list, list]:
    """CreatureModelData / CreatureDisplayInfo rows: copies of the Vrykul longboat's (display 23278) on Retail art."""
    base_display = cdi.get(23278)
    base_model = cmd.get(base_display[1])
    mrows, drows = [], []
    for art in arts:
        s = shapes[art.display]
        mrow = list(base_model)
        mrow[0], mrow[2] = art.display, cmd.add_str(f"retail\\{art.fdid}.m2")
        mrow[14], mrow[15] = f2u(2 * s.beam), f2u(s.box[5])  # collision width / height
        mrow[17:23] = [f2u(v) for v in s.box]
        mrows.append(mrow)
        drow = list(base_display)
        drow[0], drow[1], drow[4] = art.display, art.display, f2u(art.scale)
        drow[6:10] = [0, 0, 0, 0]  # hardcoded textures: no variations; no portrait
        drows.append(drow)
    return mrows, drows


def vehicle_rows(veh: lib.Dbc, seat: lib.Dbc, shapes: dict[int, Shape], *, arts=ARTS,
                 hulls=HULLS, first=FIRST_EXTRA_SEAT, layout_fn=seat_offsets) -> tuple[list, list]:
    """Vehicle rows (hulls: steam tank controls; galleon decks: uncontrolled) and their seats, placed by offset from
    the model origin (AttachmentID -1)."""
    ctrl, model = veh.get(CONTROL_VEHICLE), veh.get(PASSENGER_VEHICLE)
    driver, passenger = seat.get(ctrl[6]), seat.get(model[7])
    arts = {a.display: a for a in arts}
    vrows, srows, next_seat = [], [], first

    def place(template, sid, offset, zoom):
        r = zoom_seat(list(template), zoom)
        r[0], r[2] = sid, MINUS_ONE
        r[3:6] = [f2u(v) for v in offset]
        srows.append(r)
        return sid

    for hull in hulls:
        art = arts[hull.art]
        offsets, deck_offsets = layout_fn(art, shapes[art.display], hull.layout)
        if hull.helm:  # the deck's own seats lie the same either way round
            offsets = [hull.helm] + [(-x, y, z) for x, y, z in offsets[1:]]
        helm = list(passenger)
        for i in (1, 41, 44, 45):  # Flags (CAN_CONTROL...), VehicleAbilityDisplay, UiSkin, FlagsB
            helm[i] = driver[i]
        ids = [place(helm, hull.vehicle, offsets[0], hull.zoom)]
        for offset in offsets[1:]:
            ids.append(place(passenger, next_seat, offset, hull.zoom))
            next_seat += 1
        assert len(ids) <= 8, hull
        vrow = list(ctrl)
        vrow[0], vrow[2] = hull.vehicle, f2u(hull.turn)
        vrow[6:14] = ids + [0] * (8 - len(ids))
        for i in (14, 17, 33):  # mouse-look pitch, camera pitch/yaw offsets
            vrow[i] = model[i]
        vrow[15] = vrow[16] = f2u(0.0)  # never fade the hull around the camera (make_test_map.py hull_rows)
        vrows.append(vrow)
        if hull.deck_vehicle:
            deck_ids = []
            for offset in deck_offsets:
                deck_ids.append(place(passenger, next_seat, offset, hull.zoom))
                next_seat += 1
            drow = list(model)
            drow[0] = hull.deck_vehicle
            drow[6:14] = deck_ids
            drow[15] = drow[16] = f2u(0.0)
            vrows.append(drow)
    for r in vrows:
        if veh.get(r[0]) is not None:
            raise SystemExit(f"Vehicle {r[0]} already exists; pick other ids")
    for r in srows:
        if seat.get(r[0]) is not None:
            raise SystemExit(f"VehicleSeat {r[0]} already exists; pick other ids")
    return vrows, srows


# ------------------------------------------------------------------------------------------------ server SQL

def sql_text(value: str) -> str:
    return "'" + value.replace("\\", "\\\\").replace("'", "''") + "'"


def query(sql: str) -> str:
    return subprocess.run(["docker", "exec", m.DB_CONTAINER, "sh", "-c",
                           f'mysql -uroot -p"$MYSQL_ROOT_PASSWORD" -N {m.WORLD_DB} -e "{sql}"'],
                          capture_output=True, text=True, check=True).stdout


def check_server_free() -> None:
    first, last = ARTS[0].display, ARTS[-1].display
    for table, column in (("creaturemodeldata_dbc", "ID"), ("creaturedisplayinfo_dbc", "ID"),
                          ("creature_model_info", "DisplayID")):
        taken = query(f"SELECT {column} FROM {table} WHERE {column} BETWEEN {first} AND {last}").split()
        if taken:
            print(f"note: {table} has our ids {taken} (an earlier apply; this file replaces them)")


def server_sql(shapes: dict[int, Shape]) -> str:
    sspell = m.server_dbc("Spell")
    for s in SPELLS:
        if sspell.get(s.id):
            raise SystemExit(f"server Spell.dbc already has {s.id}")
    for name, ours in (("Achievement", [a[0] for a in ACHIEVEMENTS]), ("Achievement_Category", [CATEGORY]),
                       ("CharTitles", list(TITLES)), ("CreatureModelData", [a.display for a in ARTS]),
                       ("CreatureDisplayInfo", [a.display for a in ARTS])):
        if set(ours) & m.server_dbc(name).ids():
            raise SystemExit(f"server {name}.dbc already has {sorted(set(ours) & m.server_dbc(name).ids())}")
    bits = {r[36] for r in m.server_dbc("CharTitles").rows} & {b for b, _ in TITLES.values()}
    if bits:
        raise SystemExit(f"server title bits already used: {sorted(bits)}")
    check_server_free()
    out = ["-- Ship game DBC rows (generated by tools/stage_ships.py sql). World DB; apply after seamless_ships.sql.\n"]
    out += [m.insert_sql("spell_dbc", m.db_columns("spell_dbc"), sspell, r) for r in spell_rows(sspell, sspell)]
    sveh, sseat = m.server_dbc("Vehicle"), m.server_dbc("VehicleSeat")
    vrows, srows = vehicle_rows(sveh, sseat, shapes)
    out += [m.insert_sql("vehicleseat_dbc", m.db_columns("vehicleseat_dbc"), sseat, r) for r in srows]
    out += [m.insert_sql("vehicle_dbc", m.db_columns("vehicle_dbc"), sveh, r) for r in vrows]
    cmd, cdi = m.server_dbc("CreatureModelData"), m.server_dbc("CreatureDisplayInfo")
    mrows, drows = model_rows(cmd, cdi, shapes)
    out += [m.insert_sql("creaturemodeldata_dbc", m.db_columns("creaturemodeldata_dbc"), cmd, r) for r in mrows]
    out += [m.insert_sql("creaturedisplayinfo_dbc", m.db_columns("creaturedisplayinfo_dbc"), cdi, r) for r in drows]
    info = []
    for art in ARTS:
        reach = round(shapes[art.display].beam * art.scale, 2)  # shots count from the ship's side
        info.append(f"({art.display}, {reach}, {reach}, 2, 0, 0)")
    out.append(f"DELETE FROM `creature_model_info` WHERE `DisplayID` BETWEEN {ARTS[0].display} AND "
               f"{ARTS[-1].display};\nINSERT INTO `creature_model_info` (`DisplayID`, `BoundingRadius`, "
               "`CombatReach`, `Gender`, `DisplayID_Other_Gender`, `VerifiedBuild`) VALUES\n"
               + ",\n".join(info) + ";\n")
    out.append(f"DELETE FROM `achievement_category_dbc` WHERE `ID` = {CATEGORY};\n"
               "INSERT INTO `achievement_category_dbc` (`ID`, `Parent`, `Name_Lang_enUS`, `Name_Lang_Mask`, "
               f"`Ui_Order`) VALUES ({CATEGORY}, -1, '{CATEGORY_NAME}', {MASK}, 13);\n")
    values = [f"({aid}, -1, -1, {prev}, {sql_text(title)}, {MASK}, {sql_text(desc)}, {MASK}, {CATEGORY}, {points}, "
              f"{order}, 0, {icon}, {MASK}, 0, 0)"
              for order, (aid, prev, title, desc, points, icon, _) in enumerate(ACHIEVEMENTS, 1)]
    out.append(f"DELETE FROM `achievement_dbc` WHERE `ID` BETWEEN {ACHIEVEMENTS[0][0]} AND {ACHIEVEMENTS[-1][0]};\n"
               "INSERT INTO `achievement_dbc` (`ID`, `Faction`, `Instance_Id`, `Supercedes`, `Title_Lang_enUS`, "
               "`Title_Lang_Mask`, `Description_Lang_enUS`, `Description_Lang_Mask`, `Category`, `Points`, "
               "`Ui_Order`, `Flags`, `IconID`, `Reward_Lang_Mask`, `Minimum_Criteria`, `Shares_Criteria`) VALUES\n"
               + ",\n".join(values) + ";\n")
    out.append(f"DELETE FROM `chartitles_dbc` WHERE `ID` IN ({', '.join(str(t) for t in TITLES)});\n"
               "INSERT INTO `chartitles_dbc` (`ID`, `Condition_ID`, `Name_Lang_enUS`, `Name_Lang_Mask`, "
               "`Name1_Lang_enUS`, `Name1_Lang_Mask`, `Mask_ID`) VALUES\n"
               + ",\n".join(f"({t}, 0, {sql_text(n)}, {MASK}, {sql_text(n)}, {MASK}, {bit})"
                            for t, (bit, n) in TITLES.items()) + ";\n")
    rewards = [(a[0], a[6]) for a in ACHIEVEMENTS if a[6]]
    out.append(f"DELETE FROM `achievement_reward` WHERE `ID` IN ({', '.join(str(a) for a, _ in rewards)});\n"
               "INSERT INTO `achievement_reward` (`ID`, `TitleA`, `TitleH`, `ItemID`, `Sender`, `Subject`, `Body`, "
               "`MailTemplateID`) VALUES\n"
               + ",\n".join(f"({a}, {t}, {t}, 0, 0, '', '', 0)" for a, t in rewards) + ";\n")
    return "".join(out)


# ------------------------------------------------------------------------------------------------ client

def cannon_visual(table: lib.Dbc) -> list[int]:
    # Keep the shared donor intact. Only mounted shots use the brass cannon's forward attachment.
    row = list(table.get(14789))
    # Raw attachment IDs, with no randomized gunship motion script.
    row[0], row[8], row[10], row[16], row[21] = 962020, 5073, 19, 20, 0
    row[13] |= 0x200
    return row


LIVE_TABLES = ["SpellVisual.dbc", "Vehicle.dbc", "VehicleSeat.dbc", "Achievement.dbc", "Achievement_Category.dbc", "CharTitles.dbc"]


def client_tables() -> dict[str, tuple[str, lib.Dbc]]:
    """The copies the client reads today (highest-priority archive holding each), our own archive left out."""
    battlemon.DBCS, battlemon.ARCHIVE = LIVE_TABLES, ARCHIVE
    storm = battlemon.icons.cars_mount_pack.Storm(battlemon.icons.STORM_DLL)
    copies = battlemon.client_copies(storm)
    live = copies.pop("_live")
    errors = {path: c for path, c in copies.items() if "error" in c}
    if errors or set(live) != set(LIVE_TABLES):
        raise SystemExit(f"cannot read the client tables: {errors or sorted(set(LIVE_TABLES) - set(live))}")
    for name, (path, _) in live.items():
        theirs = Path(path).name.lower()
        if theirs.startswith("patch-") and Path(path).parent == CLIENT_DATA and theirs > ARCHIVE.lower():
            raise SystemExit(f"{path} outranks {ARCHIVE} for {name}")
    return {name: (path, lib.Dbc(data)) for name, (path, data) in live.items()}


def client_files() -> lib.ClientFiles:
    """make_test_map.client_files() without our archive too: install deletes and rebuilds it, so it must not be open."""
    cf = lib.ClientFiles(CLIENT_DATA, m.HERE)
    ignored = {m.PATCH.name.lower(), ("Patch-" + "Z" * 32 + "Limousine.MPQ").lower(), ARCHIVE.lower()}
    cf.archives = [a for a in cf.archives if a.name.lower() not in ignored]
    return cf.open()


def with_ours(table: lib.Dbc, rows: list[list[int]], what: str) -> lib.Dbc:
    taken = {r[0] for r in rows} & table.ids()
    if taken:
        raise SystemExit(f"{what} ids already in the client's data: {sorted(taken)}")
    if what == "CharTitles":
        bits = {r[36] for r in table.rows} & {r[36] for r in rows}
        if bits:
            raise SystemExit(f"title bits already used: {sorted(bits)}")
    table.rows.extend(rows)
    return table


def retail_key(fdid: int) -> str:
    _, config = registry_tool.current_registry()
    settings = dict(line.split("=", 1) for line in config.splitlines() if "=" in line)
    return f"EsteriaRetail\\wow-{settings['build']}\\{settings['locale']}\\{fdid}.bin"


def build_client(st, shapes: dict[int, Shape]):
    live = client_tables()
    veh, seat = live["Vehicle.dbc"][1], live["VehicleSeat.dbc"][1]
    vrows, srows = vehicle_rows(veh, seat, shapes)
    rezoomed = rezoom_old_hulls(veh, seat)
    ach, cat, titles = (live[n][1] for n in ("Achievement.dbc", "Achievement_Category.dbc", "CharTitles.dbc"))
    visual = live["SpellVisual.dbc"][1]
    tables = {"SpellVisual": with_ours(visual, [cannon_visual(visual)], "SpellVisual"),
              "Vehicle": with_ours(veh, vrows, "Vehicle"), "VehicleSeat": with_ours(seat, srows, "VehicleSeat"),
              "Achievement": with_ours(ach, achievement_rows(ach), "Achievement"),
              "Achievement_Category": with_ours(cat, [category_row(cat)], "Achievement_Category"),
              "CharTitles": with_ours(titles, title_rows(titles), "CharTitles")}
    files = {f"DBFilesClient\\{n}.dbc": t.to_bytes() for n, t in tables.items()}
    fdids = sorted({f for s in shapes.values() for f in s.files})
    for fdid in fdids:
        files[retail_key(fdid)] = st.read_file_id(fdid)

    registry, config = registry_tool.current_registry()
    names = ("spell", "item", "creaturemodeldata", "creaturedisplayinfo")
    reg = {n: lib.Dbc((registry / f"{n}.dbc").read_bytes()) for n in names}
    ours = {"spell": {s.id for s in SPELLS}, "item": {TIMBER, DOUBLOON},
            "creaturemodeldata": {a.display for a in ARTS}, "creaturedisplayinfo": {a.display for a in ARTS}}
    for n, t in reg.items():
        t.rows = [r for r in t.rows if r[0] not in ours[n]]  # ours from an earlier install: rebuilt below
    cf = client_files()
    for n, dbc in (("spell", "Spell"), ("item", "Item"), ("creaturemodeldata", "CreatureModelData"),
                   ("creaturedisplayinfo", "CreatureDisplayInfo")):
        taken = ours[n] & (m.client_dbc(cf, dbc).ids() | reg[n].ids())
        if taken:
            raise SystemExit(f"client {dbc}.dbc already has {sorted(taken)}")
    base_spell = m.client_dbc(cf, "Spell")
    reg["spell"].rows += spell_rows(reg["spell"], base_spell)
    reg["item"].rows += [[TIMBER, 7, 11, MINUS_ONE, 2, TIMBER_DISPLAY, 0, 0],      # trade goods, other: wood
                         [DOUBLOON, 15, 0, MINUS_ONE, 1, DOUBLOON_DISPLAY, 0, 0]]  # misc: metal
    # The base tables hold the longboat rows the hull rows copy.
    cmd, cdi = m.client_dbc(cf, "CreatureModelData"), m.client_dbc(cf, "CreatureDisplayInfo")
    mrows, drows = model_rows(cmd, cdi, shapes)
    for r in mrows:
        r[2] = reg["creaturemodeldata"].add_str(cmd.text(r[2]))  # strings move into the registry table
    reg["creaturemodeldata"].rows += mrows
    reg["creaturedisplayinfo"].rows += drows
    blobs = {f"{n}.dbc": t.to_bytes() for n, t in reg.items()}
    revision = "seamless-ships-game-" + hashlib.sha256(b"".join(blobs.values())).hexdigest()[:12]
    print(f"vehicles from {live['Vehicle.dbc'][0]}, achievements from {live['Achievement.dbc'][0]}")
    print("hull vehicles: " + ", ".join(f"{r[0]} seats {[x for x in r[6:14] if x]}" for r in vrows))
    print(f"seat zoom on existing hull seats {rezoomed}")
    print(f"{len(fdids)} Retail files, {sum(len(files[retail_key(f)]) for f in fdids) / 2**20:.1f} MiB")
    print(f"registry {registry.name} -> {revision}; {ARCHIVE} with {len(files)} files")
    return files, registry, config, blobs, revision


def install(files, registry, config, blobs, revision) -> None:
    running = subprocess.run(["tasklist"], capture_output=True, text=True).stdout.lower()
    if "wow.exe" in running or "wowclient" in running:
        raise SystemExit("Close WoW first: the client holds its archives and registry open.")
    backup = CLIENT_DATA.parent / "_backups" / f"seamless-ships-{time.strftime('%Y%m%d-%H%M%S')}"
    backup.mkdir(parents=True)
    shutil.copy2(registry_tool.INI, backup / "RetailCasc.ini")
    archive = CLIENT_DATA / ARCHIVE
    if archive.exists():
        shutil.copy2(archive, backup / ARCHIVE)
        archive.unlink()  # ours: rebuilt from what lies underneath
    storm = lib.storm()
    storm.create_archive(archive, files)
    handle = lib.open_ro(archive)
    for name, data in files.items():
        assert storm.read(handle, name) == data, f"archive read-back failed: {name}"
    target = registry_tool.RETAIL / "Registries" / revision
    if not target.exists():
        shutil.copytree(registry, target)
        for name, blob in blobs.items():
            (target / name).write_bytes(blob)
    assert lib.Dbc((target / "spell.dbc").read_bytes()).get(SPELLS[0].id), "registry read-back failed"
    lines = [f"tables=Registries/{revision}" if line.startswith("tables=") else line for line in config.splitlines()]
    registry_tool.INI.write_bytes(("\r\n".join(lines) + "\r\n").encode("utf-8"))  # the client's ini is CRLF
    print(f"installed {ARCHIVE} and registry {revision} (was {registry.name}); backup in {backup}")


def main() -> None:
    if len(sys.argv) != 2 or sys.argv[1] not in ("sql", "plan", "install"):
        raise SystemExit(__doc__)
    st = casc()
    shapes = {a.display: shape(st, a) for a in ARTS}
    for a in ARTS:
        s = shapes[a.display]
        print(f"{a.name}: {len(s.files)} files, length {(s.box[3] - s.box[0]) * a.scale:.1f} yd, "
              f"beam {2 * s.beam * a.scale:.1f} yd, deck {a.deck * a.scale:.1f} yd")
    if sys.argv[1] == "sql":
        SQL_FILE.write_text(server_sql(shapes), encoding="utf-8", newline="\n")
        print(f"wrote {SQL_FILE}")
        return
    built = build_client(st, shapes)
    if sys.argv[1] == "install":
        install(*built)


if __name__ == "__main__":
    main()
