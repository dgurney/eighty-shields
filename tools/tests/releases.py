#!/usr/bin/env python3
"""Checks that hand-written code does not branch on the release (#259).

    tools/tests/releases.py <repository>

No game rule differs between the Steam and GOG releases, so a hand-written
function body that tests the release can only be reproducing how a compiler
arranged code or memory (AGENTS.md, "Ground rules"). The differences that
remain live in the typed views' layouts (civ3/include/civ3/game/, with
civ3::off() and `#ifdef CIV3_RELEASE_GOG` inside a Layout) and in
civ3/overrides.toml, which gives each function and global the releases that
have it. So under civ3/, outside civ3/include/civ3/view.h and
civ3/include/civ3/game/, no code may name civ3::detail::release_is_gog,
CIV3_RELEASE_STEAM or CIV3_RELEASE_GOG, or call off().

ALLOWED lists the reviewed exceptions, each with why it stays: frame slots
that the original reads where nothing set them, whose places differ between
the releases (each tied to its stack audit site, docs/re/stack-sites.md), and
the engine's and the C runtime's functions whose two releases' bodies call
different functions. An entry is the file and the line's code, without its
indentation and comment; one that matches nothing any more is reported too,
so that the list shrinks as the code does (remove the entry once its callee
is hand-written).

Exits 1 with the offending lines, 0 if there are none.
"""

from __future__ import annotations

import os
import re
import sys

# The reviewed exceptions: (file under the repository, code, why). A code of
# None allows the whole file.
ALLOWED: list[tuple[str, str | None, str]] = [
    ("civ3/test/view_test.cpp", None,
     "the views' tests: they check off() itself in both releases, and say which they ran"),
    # Frame slots the original reads where nothing set them.
    ("civ3/game/city.cpp",
     "constexpr uint32_t allocator_at = civ3::off(0x15, 0x19), zero = civ3::off(0x14, 0x18);",
     "the vector's allocator is a byte of an unset local that the city's constructor copies into the city "
     "(stack audit: Steam city_base_construct+1bd at -21, GOG city_base_construct+1ae at -25, don't-care), "
     "which the tester compares; the fill's local is placed with it"),
    ("civ3/game/map_terrain.cpp",
     "constexpr uint32_t depth = off(0x1c, 0x28), grow_depth = off(0x4c, 0x50);",
     "grow_region reads back words its own last call left at its frame's end (stack audit: Steam "
     "sub_005fdf10+125 at -31, GOG sub_005ee470+129 at -31, don't-care), so the region's calls stay at the "
     "original's depths, which keep the calls between from reaching them"),
    ("civ3/game/map_placement.cpp",
     "uint32_t landmasses = rc::rd32(c.mem, c.esp - off(0x1c, 0x2c));",
     "without GOOD records the resources' step frees what its unset local holds (stack audit static "
     "candidates: Steam 0x006021ea at -28, GOG 0x005f251f at -44)"),
    ("civ3/game/ai_city_sites.cpp",
     "int32_t food = Field<int32_t>(c.mem, c.esp - off(0x40, 0x3c));",
     "a site's details take the last tile's yields from unset locals where no tile reached them (stack "
     "audit static candidates: Steam 0x00445066 at -64, GOG 0x00443294 at -60)"),
    ("civ3/game/ai_city_sites.cpp",
     "int32_t shields = Field<int32_t>(c.mem, c.esp - off(0x44, 0x40));",
     "as food's (Steam 0x00445070 at -68, GOG 0x0044329e at -64)"),
    ("civ3/game/ai_city_sites.cpp",
     "int32_t commerce = Field<int32_t>(c.mem, c.esp - off(4, 0x20));",
     "as food's (Steam 0x00445077 at -4, GOG 0x004432a5 at -32)"),
    # Calls whose callees leave or read what their frames held: with one
    # depth for both releases, the overrides suite fails in one of them.
    ("civ3/game/ai_units.cpp",
     "if (holder != -1 && holder != u.owner() && !direct_at<confirm_war>(c, off(0x3c, 0x40), u, holder, false)) return 0;",
     "the confirmation's popup on the stack puts a field that may be unset into object_arena as it is "
     "destroyed (GOG's unit_ai_bombard_value and the AI's moves that call it fail at Steam's depth)"),
    ("civ3/game/ai_fleet.cpp", "constexpr uint32_t depth = off(0x38, 0x3c);",
     "the air bombard's, as confirm_war's (unit_ai_air_bombard fails in both releases with one depth)"),
    ("civ3/game/unit_air.cpp", "constexpr uint32_t depth = off(0x10, 0xc);",
     "the rebase's and the precision strike's, as confirm_war's (Steam's unit_ai_air_bombard, which rebases, "
     "fails with one depth)"),
    ("civ3/game/espionage_missions.cpp", "constexpr uint32_t depth = civ3::off(0x14, 0xc);",
     "as confirm_war's: the level's popup leaves bytes of its frame in object_arena (Steam's thefts fail at "
     "GOG's depth)"),
    ("civ3/game/espionage_missions.cpp", "constexpr uint32_t depth = civ3::off(0x26f0, 0x26e8);",
     "the sabotage's, as the thefts'"),
    ("civ3/game/espionage_missions.cpp",
     "const gaddr<int32_t> cost{c.esp - civ3::off(0x26d8, 0x26d0)}, chance{c.esp - civ3::off(0x26dc, 0x26d4)};",
     "the sabotage's cost and chance, in its frame with the popup"),
    ("civ3/game/ai_city_sites.cpp", "constexpr uint32_t depth = off(0x4c, 0x44);",
     "the settler's escorts' query may leave its bytes unset, which the move then reads where the original's "
     "frame has them (Steam's unit_ai_move_settler fails with one layout)"),
    ("civ3/game/ai_city_sites.cpp",
     "const gaddr<int32_t> dx(c.esp - 0x14), dy(c.esp - 0x10), length(c.esp - off(0x2c, 0x30));",
     "the settler's path length, in the same frame"),
    ("civ3/game/ai_city_sites.cpp",
     "const gaddr<uint8_t> hold(c.esp - off(0x39, 0x31)), proceed(c.esp - off(0x3a, 0x32));",
     "the settler's query bytes"),
    ("civ3/game/new_game.cpp", "constexpr uint32_t setup_depth = civ3::off(0x6cc20, 0x6cc1c);",
     "the new game's setup: at GOG's depth Steam's game_set_up traps on a call through a slot a callee "
     "left unset"),
    ("civ3/game/new_game.cpp", "constexpr uint32_t screen_civ_at = civ3::off(0x6cc10, 0x6cc0c);",
     "the setup's screen civilization, in the same frame"),
    ("civ3/game/player_turn.cpp", "constexpr uint32_t offer_amount_at = civ3::off(0xa0, 0xb4);",
     "an AI's offer may leave the amount unset, which then goes into the network's pending deal from the "
     "original's slot (GOG's player_begin_turn fails at Steam's place)"),
    ("civ3/game/biq/scenario_file.cpp", "constexpr uint32_t load_at = civ3::off(0x900, 0x904);",
     "the scenario's load sequence: at Steam's depth GOG's scenario_load_sequence runs past the tester's "
     "time in some states"),
    # Functions whose releases' bodies differ.
    ("civ3/crt/heap.cpp", "#ifdef CIV3_RELEASE_STEAM",
     "the releases link different builds of the C runtime: Steam's small-block heap against GOG's process "
     "heap, which place blocks, and so the addresses the game reads, apart"),
    ("civ3/game/paths.cpp", "#ifdef CIV3_RELEASE_STEAM",
     "Steam's folders are relative to the Conquests folder, GOG's the install's from the registry "
     "(docs/re/gog.md, 3.1)"),
    ("civ3/engine/files.cpp", "#ifdef CIV3_RELEASE_STEAM",
     "the text reader's open: a key of 0x4f bytes or more runs past its buffer into Steam's locals and "
     "GOG's return address and arguments; and Steam's string and search functions call its string "
     "wrappers, which GOG lacks"),
    ("civ3/engine/surface.cpp", "#ifdef CIV3_RELEASE_STEAM",
     "each release's surface calls functions the other's compiler inlined (Steam's palette_list_add, "
     "palette_delete and the base's constructor, GOG's palette_list_template_add), which the pcx test "
     "stubs by release"),
    ("civ3/engine/pcx.cpp", "#ifdef CIV3_RELEASE_STEAM",
     "Steam's decoders call the surface's and the palettes' methods that GOG's compiler inlined"),
    ("civ3/engine/flc.cpp", "#ifdef CIV3_RELEASE_STEAM",
     "Steam's decoder calls the palettes' methods and the palette list's add, which GOG's compiler "
     "inlined, and GOG's the list's nodes' and items' constructors, which Steam's lacks"),
]

# The release, named in code: the flag, the macros and off().
FORBIDDEN = re.compile(r"\brelease_is_gog\b|\bCIV3_RELEASE_(?:STEAM|GOG)\b|(?<![\w.>])off\(")


def code_of(line: str) -> tuple[str, str]:
    """The line without its // comment and its surrounding white space, and
    the same with the insides of its string and character literals left
    out, which the patterns search."""
    quote = None
    i = 0
    bare = []
    while i < len(line):
        ch = line[i]
        if quote:
            if ch == "\\":
                i += 1
            elif ch == quote:
                quote = None
                bare.append(ch)
        elif line.startswith("//", i):
            return line[:i].strip(), "".join(bare).strip()
        else:
            bare.append(ch)
            if ch in "\"'":
                quote = ch
        i += 1
    return line.strip(), "".join(bare).strip()


def exempt(rel: str) -> bool:
    """Whether `rel` may name the release: the views' header and the
    layouts."""
    return rel == "civ3/include/civ3/view.h" or rel.startswith("civ3/include/civ3/game/")


def main(argv: list[str]) -> int:
    if len(argv) != 2:
        print(__doc__.split("\n\n")[1], file=sys.stderr)
        return 2
    root = os.path.abspath(argv[1])
    used = [0] * len(ALLOWED)
    bad = []
    for d, dirs, files in os.walk(os.path.join(root, "civ3")):
        dirs.sort()
        for f in sorted(files):
            if not f.endswith((".cpp", ".h")):
                continue
            path = os.path.join(d, f)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            if exempt(rel):
                continue
            in_block = False
            with open(path, encoding="utf-8") as fh:
                for n, line in enumerate(fh, 1):
                    stripped = line.strip()
                    # A /* */ comment, which the code here never puts after
                    # code on a line.
                    if in_block:
                        in_block = "*/" not in stripped
                        continue
                    if stripped.startswith("/*"):
                        in_block = "*/" not in stripped
                        continue
                    code, bare = code_of(line)
                    if not FORBIDDEN.search(bare):
                        continue
                    k = next((k for k, (file, allowed, _) in enumerate(ALLOWED)
                              if file == rel and allowed in (None, code)), None)
                    if k is None:
                        bad.append(f"{rel}:{n}: {code}")
                    else:
                        used[k] += 1
    stale = [f"{file}: {code if code is not None else '(the whole file)'}"
             for (file, code, _), n in zip(ALLOWED, used) if not n]
    if bad:
        print("Hand-written code names the release outside the typed views' layouts (tools/tests/releases.py):",
              file=sys.stderr)
        for b in bad:
            print(f"  {b}", file=sys.stderr)
        print("A difference between the releases belongs in a layout (civ3/include/civ3/game/, off()) or in "
              "civ3/overrides.toml; a function body uses one value for both (AGENTS.md).", file=sys.stderr)
    if stale:
        print("Allowed exceptions that match no code any more; remove them from ALLOWED:", file=sys.stderr)
        for s in stale:
            print(f"  {s}", file=sys.stderr)
    return 1 if bad or stale else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
