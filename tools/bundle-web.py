#!/usr/bin/env python3
"""Build a private, self-contained static site in target/web."""
import gzip
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
TARGET = "wasm32-unknown-emscripten"
PACK_SIZE = 2 * 1024 * 1024
ASSETS = {
    ".amb", ".bic", ".biq", ".bix", ".bik", ".dat", ".flc", ".ini",
    ".mb", ".mid", ".mp3", ".pcx", ".ttf", ".txt", ".wav",
}
DATA_DIRS = {"art", "conquests", "extras", "scenarios", "sounds", "text"}
SCENARIO_FILES = (
    "Austria.biq",
    "Austria/Art/Units/Hussar/HussarVictory.wav",
    "Critical Mass.biq",
    "Giant World.biq",
)


def assets(game):
    # Only game data. In particular, keep the player's saves, preferences,
    # high scores, screenshots and logs off the server. Units have INIs too.
    files = [(f"Conquests/Scenarios/{name}", ROOT / "scenarios" / name) for name in SCENARIO_FILES]
    bundled = {name.lower() for name, _ in files}
    for path in game.rglob("*"):
        ext = path.suffix.lower()
        if ext not in ASSETS or path.is_symlink() or not path.is_file():
            continue
        name = path.relative_to(game).as_posix()
        parts = name.lower().split("/")
        if parts[0] in ("conquests", "civ3ptw"):
            parts = parts[1:]
        if "saves" in parts or any(part.startswith(".") for part in parts):
            continue
        if len(parts) == 1:
            if ext in (".ini", ".txt") and parts[0] != "jackal.txt":
                continue
        elif parts[0] not in DATA_DIRS:
            continue
        if name.lower() not in bundled:
            files.append((name, path))
    return sorted(files)


def package(game, site):
    # Group neighbours so that opening a screen takes a few ordinary GETs.
    # A large file gets its own pack. No Range or Content-Encoding required.
    packs = site / "assets"
    packs.mkdir()
    with (site / "assets.txt").open("w", encoding="utf-8", newline="\n") as index:
        def write_pack(data, entries):
            packed = gzip.compress(data, compresslevel=1, mtime=0)
            filename = hashlib.sha256(packed).hexdigest() + ".bin"
            (packs / filename).write_bytes(packed)
            print(filename, file=index)
            for name, size in entries:
                print(size, name, file=index)
            print(file=index)

        data = bytearray()
        entries = []
        for name, path in assets(game):
            content = path.read_bytes()
            if entries and len(data) + len(content) > PACK_SIZE:
                write_pack(data, entries)
                data.clear()
                entries.clear()
            data.extend(content)
            entries.append((name, len(content)))
        if entries:
            write_pack(data, entries)


def main():
    game = Path(os.environ.get("CIV3_DIR", ROOT / "game_gog")).resolve()
    if not (game / "Conquests/conquests.biq").is_file():
        raise SystemExit(f"No Conquests/conquests.biq in {game}. Set CIV3_DIR to your install.")
    target = Path(os.environ.get("CARGO_TARGET_DIR", ROOT / "target")).resolve()
    subprocess.run([
        "cargo", "build", "--release", "--locked", "-p", "civ3-main",
        "--no-default-features", "--features", "sdl3-from-source",
        "--target", TARGET, "--target-dir", target,
    ], cwd=ROOT, check=True)
    output = target / "web"
    with tempfile.TemporaryDirectory(dir=target) as tmp:
        site = Path(tmp) / "web"
        site.mkdir()
        for file in ("EightyShields.js", "EightyShields.wasm"):
            shutil.copyfile(target / TARGET / "release" / file, site / file)
        for file in ("index.html", "player.js"):
            shutil.copyfile(ROOT / "platform/web" / file, site / file)
        package(game, site)
        if output.exists():
            output.rename(Path(tmp) / "previous")
        site.rename(output)
    print(f"Serve {output} privately. It contains your game files.")


if __name__ == "__main__":
    main()
