"""Package missing nautical housing assets and their dependencies under the active Retail scope."""
import sys
from pathlib import Path
import stage_ships as ships
sys.path.insert(0, str(ships.MODULES / "mod-esteria-housing/tools"))
import retail_decor

MODELS = [6372825,4496829,2341255,6431407,1323065,987248,987255,6390453,6435783,7301003]


def pack(out):
    cf = ships.client_files()
    st = ships.casc()
    files, seen = {}, set()
    todo = list(MODELS)
    while todo:
        fdid = todo.pop()
        if fdid in seen:
            continue
        seen.add(fdid)
        name = ships.retail_key(fdid)
        if cf.has(name):
            data = cf.read(name)
        else:
            data = st.read_file_id(fdid)
            assert data, fdid
            files[name] = data
        if fdid in MODELS:
            print(fdid, name, data[:4])
            assert data[:4] == b"MD21"
        todo.extend(f for f, kind in retail_decor.references(data))
    print(len(seen), "referenced files,",len(files),"missing from MPQs")
    if files:
        assert not out.exists()
        storm = ships.lib.storm()
        storm.create_archive(out, files)
        handle = ships.lib.open_ro(out)
        for name, data in files.items():
            assert storm.read(handle, name) == data
        print("readback passed", out.stat().st_size)


if __name__ == "__main__":
    pack(Path(sys.argv[1]))
