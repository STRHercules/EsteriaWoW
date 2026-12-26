import struct
import unittest

from running_wild_toggle import with_toggle


def table(*rows):
    return struct.pack("<4s4I", b"WDBC", len(rows), 3, 12, 1) + b"".join(struct.pack("<3I", *r) for r in rows) + b"\0"


class RunningWildToggle(unittest.TestCase):
    def test_only_running_wild_gets_an_active_icon(self):
        before = table((1, 7, 0), (110052, 9, 0), (110053, 9, 0))
        after = table((1, 7, 0), (110052, 9, 9), (110053, 9, 9))
        self.assertEqual(with_toggle(before, 1, 2), after)
        self.assertEqual(with_toggle(after, 1, 2), after)

    def test_missing_row_stops(self):
        with self.assertRaises(SystemExit):
            with_toggle(table((110052, 9, 0)), 1, 2)


if __name__ == "__main__":
    unittest.main()
