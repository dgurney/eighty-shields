"""Temporary, for as long as the Python tester reads JSON: writes kept.json from
kept.toml and <binary>.json from <binary>.meta, the files the recompiler
(tools/tester/crates/recomp) keeps. Goes with the rest of tools/recomp.

    python3 tools/recomp/python_data.py
"""

import json
import os
import tomllib

from trim_ghidra import write

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data")


def kept():
    with open(os.path.join(DATA, "kept.toml"), "rb") as f:
        out = tomllib.load(f)
    # A function to a line, as audit.py wrote it.
    lines = [f" {json.dumps(k)}: {json.dumps(v)}" if isinstance(v, str) else
             f" {json.dumps(k)}: {{\n" + ",\n".join(f"  {json.dumps(n)}: {json.dumps(e)}" for n, e in v.items())
             + "\n }" for k, v in out.items()]
    with open(os.path.join(DATA, "kept.json"), "w") as f:
        f.write("{\n" + ",\n".join(lines) + "\n}\n")


def metadata(name):
    """The layout is in the recompiler's metadata.rs."""
    with open(os.path.join(DATA, name + ".meta"), "rb") as f:
        data = f.read()
    at = 36

    def uleb():
        nonlocal at
        v = shift = 0
        while True:
            b = data[at]
            at += 1
            v |= (b & 0x7F) << shift
            shift += 7
            if not b & 0x80:
                return v

    def text():
        nonlocal at
        n = uleb()
        at += n
        return data[at - n:at].decode()

    meta = {"program": text(), "md5": data[4:36].decode().strip(), "functions": [], "computed": []}
    for _ in range(uleb()):
        f = {"entry": f"{uleb():#x}"}
        flags = data[at]
        at += 1
        if flags & 1:
            f["name"] = text()
        if flags & 2:
            f["noreturn"] = True
        meta["functions"].append(f)
    for _ in range(uleb()):
        c = {"at": f"{uleb():#x}", "kind": "jump"}
        c["targets"] = [f"{uleb():#x}" for _ in range(uleb())]
        meta["computed"].append(c)
    write(meta, os.path.join(DATA, name + ".json"))


if __name__ == "__main__":
    kept()
    for binary in ("Civ3Conquests.exe", "jgl.dll"):
        metadata(binary)
