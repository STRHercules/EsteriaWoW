"""Write the TM / HM item SQL from src/BattlemonTms.h.

    python tools/gen_tm_items.py

Names each machine after its move ("TM26 Earthquake"), rewrites its description to the move's, and puts every
machine in the shop (HMs and the early TMs cheaper). The move names come from battlemon_moves inside the SQL itself,
so the script needs no database.
"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEADER = ROOT / 'src' / 'BattlemonTms.h'
OUT = ROOT / 'data' / 'sql' / 'db-world' / 'base' / '2026_11_25_10_battlemon_tms.sql'


def machines():
    return re.findall(r'\{"((?:TM|HM)\d+)", "([A-Z0-9]+)"\}', HEADER.read_text(encoding='utf-8'))


def cost(item):
    number = int(item[2:])
    if item.startswith('HM'):
        return 300
    return 400 if number <= 50 else 600


def main():
    rows = machines()
    assert len(rows) == 106, len(rows)
    lines = [
        '-- TMs and HMs (acore_world), written by tools/gen_tm_items.py from src/BattlemonTms.h: each machine is',
        '-- named after the move it teaches, takes that move\'s description, and is sold in the shop. Machines are',
        '-- never used up. Safe to run repeatedly.',
        '',
    ]
    for item, move in rows:
        lines.append(f"UPDATE `battlemon_items` i JOIN `battlemon_moves` m ON m.`internal_name` = '{move}'")
        lines.append(f"  SET i.`name` = CONCAT('{item} ', m.`name`), i.`name_plural` = CONCAT('{item} ', m.`name`),")
        lines.append("    i.`description` = CONCAT('Teaches ', m.`name`, '. ', COALESCE(m.`description`, ''))")
        lines.append(f"  WHERE i.`internal_name` = '{item}';")
    lines.append('')
    lines.append("DELETE FROM `battlemon_shop` WHERE `item_internal_name` REGEXP '^(TM|HM)[0-9]+$';")
    values = ',\n'.join(f"('{item}', {cost(item)}, {1900 + i})" for i, (item, _) in enumerate(rows))
    lines.append('INSERT INTO `battlemon_shop` (`item_internal_name`, `cost`, `sort_order`) VALUES')
    lines.append(values + ';')
    OUT.write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')
    print(f'wrote {OUT.relative_to(ROOT)} ({len(rows)} machines)')


if __name__ == '__main__':
    main()
