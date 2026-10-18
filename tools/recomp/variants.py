"""The releases of the game the recompiler has metadata for. Each has a folder
in data/ (steam, gog) with the trimmed Ghidra metadata of its
Civ3Conquests.exe and jgl.dll; a binary's metadata is the one recorded with
its MD5. CMakeLists.txt selects the release the same way.
"""

from __future__ import annotations

import json
import os

from .pe import Image

DATA = os.path.join(os.path.dirname(__file__), "data")


def releases() -> list[str]:
    return sorted(d for d in os.listdir(DATA) if os.path.isdir(os.path.join(DATA, d)))


def metadata_for(img: Image) -> tuple[str, dict]:
    """(release, metadata) for a game binary; ValueError if no release has it."""
    name = os.path.basename(img.path)
    for rel in releases():
        path = os.path.join(DATA, rel, name + ".json")
        if os.path.exists(path):
            meta = json.load(open(path))
            if meta["md5"] == img.md5:
                return rel, meta
    raise ValueError(f"{img.path} (MD5 {img.md5}) is not the {name} of a supported release "
                     f"({', '.join(releases())}: Civilization III Complete, Conquests 1.22)")
