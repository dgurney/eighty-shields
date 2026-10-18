"""Reduce a Ghidra export (tools/ghidra/ExportForRecomp.java) to the metadata
the recompiler needs, so the build does not depend on Ghidra. The MD5 of the
analysed binary is recorded so the recompiler can refuse any other file.

    python -m recomp.trim_ghidra re/exports/Civ3Conquests.exe.json game_steam/Conquests/Civ3Conquests.exe \
        tools/recomp/data/steam/Civ3Conquests.exe.json
"""

import hashlib
import json
import sys


def main(src: str, binary: str, dst: str) -> None:
    d = json.load(open(src))
    out = {
        "program": d["program"],
        "md5": hashlib.md5(open(binary, "rb").read()).hexdigest(),
        "functions": [
            {k: v for k, v in (("entry", f["entry"]),
                               ("name", None if f["name"].startswith(("FUN_", "thunk_FUN_")) else f["name"]),
                               ("noreturn", f["noreturn"] or None)) if v is not None}
            for f in d["functions"]
        ],
        "computed": [c for c in d["computed"] if c["kind"] == "jump" and c["targets"]],
    }
    with open(dst, "w") as f:
        json.dump(out, f, separators=(",", ":"))
        f.write("\n")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
