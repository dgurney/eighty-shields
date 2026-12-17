#!/usr/bin/env python3
"""Build a private, self-contained static site and optionally run it locally."""
import argparse
from functools import partial
import gzip
import hashlib
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from itertools import groupby
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
from threading import Thread
import webbrowser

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
    return sorted(files, key=lambda file: (pack_group(file), file[0]))


def pack_group(file):
    # A screen or unit often uses files from all three editions. Keep its
    # overrides and defaults together, without pulling in unrelated units.
    name, _ = file
    parts = name.lower().split("/")[:-1]
    if parts and parts[0] in ("conquests", "civ3ptw"):
        parts = parts[1:]
    return parts


def package(game, site):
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

        for group, files in groupby(assets(game), key=pack_group):
            # A unit loads its animations and sounds in one go. Let larger
            # sets stay in one request while still bounding custom packs.
            limit = 2 * PACK_SIZE if group[-3:-1] == ["art", "units"] else PACK_SIZE
            data = bytearray()
            entries = []
            for name, path in files:
                content = path.read_bytes()
                if entries and len(data) + len(content) > limit:
                    write_pack(data, entries)
                    data.clear()
                    entries.clear()
                data.extend(content)
                entries.append((name, len(content)))
            write_pack(data, entries)


def serve(site):
    # Keep the origin stable so the browser can find its saves across runs.
    address = ("127.0.0.1", 8000)
    url = f"http://localhost:{address[1]}/"
    handler = partial(SimpleHTTPRequestHandler, directory=site)
    try:
        server = ThreadingHTTPServer(address, handler)
    except OSError as error:
        raise SystemExit(f"Cannot serve {url}: {error}") from error

    def open_browser():
        if not webbrowser.open(url):
            print(f"Could not open the default browser. Open {url} manually.", flush=True)

    with server:
        print(f"Serving {url} (Ctrl+C to stop).", flush=True)
        Thread(target=open_browser, daemon=True).start()
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--run", action="store_true", help="serve locally and open the default browser")
    args = parser.parse_args()
    game = Path(os.environ.get("CIV3_DIR", ROOT / "game_gog")).resolve()
    if not (game / "Conquests/conquests.biq").is_file():
        raise SystemExit(f"No Conquests/conquests.biq in {game}. Set CIV3_DIR to your install.")
    target = Path(os.environ.get("CARGO_TARGET_DIR", ROOT / "target")).resolve()
    build = [
        "build", "--release", "--locked", "-p", "civ3-main",
        "--no-default-features", "--features", "sdl3-from-source",
        "--target", TARGET, "--target-dir", target,
    ]
    cargo = ["cargo"]
    if args.run:
        cargo = [
            "bash", "-c",
            'repo=$PWD; source tools/tests/heavy-build.sh; heavy_cargo "$@"',
            "bundle-web.py",
        ]
    subprocess.run([*cargo, *build], cwd=ROOT, check=True)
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
    if args.run:
        serve(output)
    else:
        print(f"Serve {output} privately. It contains your game files.")


if __name__ == "__main__":
    main()
