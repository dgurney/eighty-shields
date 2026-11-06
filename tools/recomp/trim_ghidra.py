"""Reduce a Ghidra export (tools/ghidra/ExportForRecomp.java) to the metadata
the recompiler needs, so the build does not depend on Ghidra. The MD5 of the
analysed binary is recorded so the recompiler can refuse any other file.

    python -m recomp.trim_ghidra re/exports/Civ3Conquests.exe.json game_gog/Conquests/Civ3Conquests.exe \
        tools/recomp/data/Civ3Conquests.exe.json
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
    write(out, dst)


def write(meta: dict, dst: str) -> None:
    """The metadata with one function or jump table per line, so that
    branches that each add entries merge without conflicts."""
    def lines(key: str) -> str:
        return ",\n".join(json.dumps(e, separators=(",", ":")) for e in meta[key])
    head = json.dumps({k: v for k, v in meta.items() if k not in ("functions", "computed")}, separators=(",", ":"))
    with open(dst, "w") as f:
        f.write(head[:-1] + ',\n"functions":[\n' + lines("functions") + '\n],\n"computed":[\n'
                + lines("computed") + "\n]}\n")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], sys.argv[3])
