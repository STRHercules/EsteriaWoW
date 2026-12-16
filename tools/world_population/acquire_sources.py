"""Acquire pinned world population donors into an isolated cache; never execute SQL."""
import argparse
import hashlib
import json
from pathlib import Path
import urllib.parse
import urllib.request

ROOT = Path(__file__).resolve().parent
MANIFEST = ROOT / "sources.json"


def valid(path, size, blob=None):
    if not path.is_file() or path.stat().st_size != size:
        return False
    if not blob:
        return True  # release sizes are checked; upstream digest may not be published
    digest = hashlib.sha1(f"blob {size}\0".encode())
    with path.open("rb") as source:
        for block in iter(lambda: source.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest() == blob


def jobs(manifest):
    for source in manifest["git_sources"]:
        for package in source["packages"]:
            for file in package["files"]:
                path = file["path"]
                url = ("https://raw.githubusercontent.com/" + source["repository"] + "/"
                       + source["commit"] + "/" + urllib.parse.quote(path, safe="/"))
                yield source["id"], package["name"], path, url, file["bytes"], file["git_blob"]
    for source in manifest["release_sources"]:
        filename = source["filename"]
        url = ("https://github.com/" + source["repository"] + "/releases/download/"
               + urllib.parse.quote(source["tag"], safe="") + "/" + urllib.parse.quote(filename))
        yield source["id"], "release", filename, url, source["bytes"], None


def acquire(path, url, size, blob):
    if valid(path, size, blob):
        return "cached"
    path.parent.mkdir(parents=True, exist_ok=True)
    partial = path.with_name(path.name + ".part")
    request = urllib.request.Request(url, headers={"User-Agent": "EsteriaPopulationAudit/1"})
    try:
        with urllib.request.urlopen(request, timeout=90) as response, partial.open("wb") as output:
            total = 0
            for block in iter(lambda: response.read(1024 * 1024), b""):
                total += len(block)
                if total > size:
                    raise ValueError("download exceeded pinned size")
                output.write(block)
        if not valid(partial, size, blob):
            raise ValueError("download failed size or git blob verification")
        partial.replace(path)
    finally:
        partial.unlink(missing_ok=True)
    return "downloaded"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", action="append", help="Repeatable source ID")
    parser.add_argument("--package", action="append", help="Repeatable package name")
    parser.add_argument("--download", action="store_true", help="Download; otherwise audit only")
    args = parser.parse_args()
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    selected = [j for j in jobs(manifest) if (not args.source or j[0] in args.source)
                and (not args.package or j[1] in args.package)]
    if not selected:
        parser.error("no matching files")
    total = sum(j[4] for j in selected)
    print(f"{len(selected)} selected files; {total:,} expected bytes")
    failures = missing = available = 0
    for source, package, relative, url, size, blob in selected:
        path = ROOT / "cache" / source / relative
        try:
            if args.download:
                status = acquire(path, url, size, blob)
                available += 1
            elif valid(path, size, blob):
                status = "verified"
                available += 1
            else:
                status = "missing or invalid"
                missing += 1
            print(f"{status}: {source}/{relative}")
        except (OSError, ValueError) as exc:
            failures += 1
            print(f"FAILED: {source}/{relative}: {exc}")
    print(f"Available: {available}; missing: {missing}; failed: {failures}")
    return 1 if failures else 0


if __name__ == "__main__":
    raise SystemExit(main())
