"""The recompiler's metadata of the game's binaries: data/ holds the
trimmed Ghidra metadata of Civ3Conquests.exe and jgl.dll (trim_ghidra.py),
each recorded with the MD5 of the file it was made from. CMakeLists.txt
checks the install's Civ3Conquests.exe the same way.
"""

from __future__ import annotations

import json
import os

from .pe import Image

DATA = os.path.join(os.path.dirname(__file__), "data")


def metadata_for(img: Image) -> dict:
    """The metadata of a game binary; ValueError if it is not the file the
    metadata was made from."""
    name = os.path.basename(img.path)
    path = os.path.join(DATA, name + ".json")
    if os.path.exists(path):
        meta = json.load(open(path))
        if meta["md5"] == img.md5:
            return meta
    raise ValueError(f"{img.path} (MD5 {img.md5}) is not the {name} of Civilization III Complete "
                     f"(GOG, Conquests 1.22) that tools/recomp/data has metadata for")
