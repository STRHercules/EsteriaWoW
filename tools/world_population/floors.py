"""Runs floorprobe (the server's own collision and navmesh code) over many points.

  python floors.py build     # compile in the builder container's /tmp, keep the binary in the work folder
"""
import subprocess
import sys
from pathlib import Path

from snapshot import HERE, WORK
from terrain import tile_of

BUILDER, IMAGE, DATA = "housing-build", "housing-build:base", "esteriawow_ac-client-data"
COMPILE = r"""cd /azerothcore/build
I=$(python3 -c '
import json, re
c = next(c for c in json.load(open("compile_commands.json")) if c["file"].endswith("Collision/Maps/MapTree.cpp"))
print(" ".join(t for t in re.split(r"\s+(?=-)", c["command"]) if re.match(r"-(I|m)", t)))')
clang++ $I -DHAVE_SSE2 -DENABLE_VMAP_CHECKS -std=c++20 -O2 /tmp/floorprobe.cpp -o /tmp/floorprobe \
  -Wl,--start-group src/common/libcommon.a deps/recastnavigation/Detour/libDetour.a deps/g3dlite/libg3dlib.a \
  $(find deps -name 'lib*.a') -Wl,--end-group -lpthread -lz -lssl -lcrypto \
  $(ls /usr/lib/x86_64-linux-gnu/libboost_*.so | grep -E 'filesystem|system|program_options|iostreams|regex|locale')
"""


def build() -> None:
    subprocess.run(["docker", "cp", str(HERE / "floorprobe.cpp"), f"{BUILDER}:/tmp/"], check=True)
    subprocess.run(["docker", "exec", BUILDER, "bash", "-c", COMPILE], check=True)
    subprocess.run(["docker", "cp", f"{BUILDER}:/tmp/floorprobe", str(WORK)], check=True)


def probe(points: list[tuple[int, float, float, float]]) -> list[tuple[float | None, float | None]]:
    """(building floor under z + 2, distance to the walkable mesh) per (map, x, y, z); None where there is none."""
    order = sorted(range(len(points)), key=lambda i: (points[i][0], tile_of(*points[i][1:3])))
    text = "".join("%d %.4f %.4f %.4f\n" % points[i] for i in order)
    run = subprocess.run(["docker", "run", "--rm", "-i", "-v", f"{DATA}:/data:ro", "-v", f"{WORK}:/work:ro", IMAGE,
                          "/work/floorprobe", "/data"], input=text.encode(), capture_output=True)
    lines = run.stdout.decode().split("\n")[:-1]
    if run.returncode or len(lines) != len(points):
        raise RuntimeError(f"floorprobe: exit {run.returncode}, {len(lines)} of {len(points)}: {run.stderr[-600:]}")
    out: list = [None] * len(points)
    for i, line in zip(order, lines):
        out[i] = tuple(None if v == "-" else float(v) for v in line.split())
    return out


if __name__ == "__main__":
    if sys.argv[1:] == ["build"]:
        build()
    else:
        raise SystemExit(__doc__)
