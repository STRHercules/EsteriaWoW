"""python test_place_server.py -- needs no client, probe or Docker."""
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

os.environ.setdefault("ESTERIA_CLIENT", "unused")
import place_server as ps  # noqa: E402


class PlaceServerTests(unittest.TestCase):
    def test_packed_ini_is_offline_and_finds_the_mask(self):
        with tempfile.TemporaryDirectory() as directory:
            data, work = Path(directory) / "client/Data", Path(directory) / "work"
            (data / "Retail/Registries").mkdir(parents=True)
            work.mkdir()
            (data / "Retail/ForeverCasc.ini").write_text(
                "mode=online\npath=Cache\nproduct=wowf\nbuild=abc\ncdn=def\nlocale=2\ncache=C\nplaces=Registries/p.csv\n")
            (data / "Retail/Registries/p.csv").write_text("# x;y\nSea;1;0;0;1;0;0;0;0;Registries/z.mask\n")
            with mock.patch.object(ps, "CLIENT_DATA", data):
                ini = dict(ln.split("=", 1) for ln in ps.packed_ini(work, True).read_text().splitlines())
                with self.assertRaises(SystemExit):
                    ps.packed_ini(data, True)
            self.assertEqual(ini, {"mode": "files", "product": "wowf", "build": "abc", "locale": "2",
                                   "path": data.resolve().as_posix(), "places": "forever-places.csv"})
            mask = (work / "forever-places.csv").read_text().splitlines()[1].split(";")[9]
            self.assertEqual(Path(mask), (data / "Retail/Registries/z.mask").resolve())

    def test_export_takes_only_the_named_tiles(self):
        with tempfile.TemporaryDirectory() as directory, mock.patch.object(ps, "export_part") as part:
            ps.export(Path(directory), "1468:38,13", "1466:13,17")
            self.assertEqual([c.args[1:] for c in part.call_args_list],
                             [(1466, [(13, 17)], True), (1468, [(38, 13)], False)])
            with self.assertRaises(SystemExit):
                ps.export(Path(directory), "1:2,3")


if __name__ == "__main__":
    unittest.main()
