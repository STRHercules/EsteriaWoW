#!/usr/bin/env python3
"""Convert the Pixelmon cries into the client addon's Cries folder, one MP3 per species id (Cries/<id>.mp3).

    python tools/build_cries.py <pixelmon sounds/pixelmon dir> <client Interface/AddOns/Battlemon dir> [--check]

The species list comes from housing_dev_world.battlemon_species through the ac-database container. A cry file is
matched by its name with everything but letters and digits removed ("Mr. Mime" -> mrmime, "Ho-Oh" -> hooh, Nidoran
by the internal name's FEMALE / MALE). Regional and other form cries (farfetchd-galar) are left out: forms use the
species cry. The audio is Pixelmon's and stays out of git: only this tool is committed (as with the casino art).
--check reports matches and misses without writing.
"""
import os
import re
import subprocess
import sys
from pathlib import Path


def norm(text):
    return re.sub(r'[^a-z0-9]', '', text.lower())


def species():
    out = subprocess.run(['docker', 'exec', '-i', 'ac-database', 'sh', '-c',
                          'MYSQL_PWD="$MYSQL_ROOT_PASSWORD" exec mysql -uroot -NB --default-character-set=utf8mb4 '
                          'housing_dev_world'],
                         input='SELECT id, internal_name, name, IFNULL(evolutions, "") FROM battlemon_species ORDER BY id;',
                         capture_output=True, text=True, encoding='utf-8', check=True).stdout
    return [line.split('\t') for line in out.splitlines() if line.count('\t') == 3]


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    source, addon = Path(sys.argv[1]), Path(sys.argv[2])
    check = '--check' in sys.argv
    files = {norm(p.stem): p for p in source.glob('*.ogg') if '-' not in p.stem or p.stem in ('ho-oh', 'jangmo-o')}
    target = addon / 'Cries'
    if not check:
        target.mkdir(parents=True, exist_ok=True)
    rows = species()
    own = {}
    for sid, internal, name, _ in rows:
        # A species with gendered cries (bulbasaurm / bulbasaurf) uses the male one.
        candidates = [norm(name), norm(internal), norm(name) + 'm', norm(internal) + 'm']
        if internal.upper().startswith('NIDORAN'):
            candidates.insert(0, 'nidoranfemale' if internal.upper().startswith('NIDORANF') else 'nidoranmale')
        own[sid] = next((files[c] for c in candidates if c in files), None)
    # Pixelmon has no cry for some species: they borrow the nearest of their evolution family's (Wartortle sounds
    # like Squirtle), searched both ways along the evolutions column ("WARTORTLE,Level,16,...").
    by_internal = {internal.upper(): sid for sid, internal, _, _ in rows}
    links = {sid: set() for sid, _, _, _ in rows}
    for sid, _, _, evolutions in rows:
        for target_name in evolutions.split(',')[0::3]:
            other = by_internal.get(target_name.strip().upper())
            if other:
                links[sid].add(other)
                links[other].add(sid)
    made, borrowed, missing = 0, 0, []
    for sid, internal, name, _ in rows:
        src, seen, frontier = own[sid], {sid}, [sid]
        while not src and frontier:
            frontier = [n for f in frontier for n in links[f] if n not in seen]
            seen.update(frontier)
            src = next((own[n] for n in sorted(frontier, key=int) if own[n]), None)
            borrowed += 1 if src else 0
        if not src:
            missing.append(name)
            continue
        made += 1
        if check:
            continue
        out = target / f'{int(sid)}.mp3'
        if out.exists() and out.stat().st_mtime >= src.stat().st_mtime:
            continue
        subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', str(src), '-ac', '1', '-ar', '22050', '-b:a', '64k',
                        str(out)], check=True)
    print(f'{made} cries {"matched" if check else "in " + str(target)} ({borrowed} from their family); '
          f'{len(missing)} species without one')
    if missing:
        print('missing: ' + ', '.join(missing[:40]) + (' ...' if len(missing) > 40 else ''))


if __name__ == '__main__':
    main()
