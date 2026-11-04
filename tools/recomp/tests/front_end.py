"""The front end for the overrides suite (ui.py registers its kinds;
civ3/ui/front_end.cpp, civ3/ui/civilopedia.cpp, docs/re/interface.md, "The
front end" and "The Civilopedia"):

- world-setup: the world setup screen: its vtable's run (0x110) and
  redraw (0x124), its two buttons and the seed's text field (shown, 4;
  hidden, 8; and others), the seed's text and the choices.
- player-setup: the player setup screen: its vtable, controls and the
  scenario's civilizations' list (none).
- civilopedia: the Civilopedia: its vtable's run (0x110) and redraw
  (0x124), the entry shown, the kinds' tables of entries, the history's
  step, whether it opened, and its entries (a vtable whose 0x14 leaves a
  page, a key of KEYS, a kind and its page); and for the three, the
  picture that pcx_read's stub gives (hall_of_fame.HOF_IMAGE); and its two
  scroll bars' vtables (8).
- pedia-row, pedia-kind: an index of the kinds' tables of entries (their
  rows, 8 each, and the 0x11 kinds), which a link looks up: the game's
  links name only those.
- setup-leaders, setup-human-leader: a scenario's LEAD record (one, as the
  player setup reads only the human's: whether it has its own name, the
  name, its gender and its difficulty, -2 for any) and the human's index
  among them, none (-1) or the first.
- main-loop: quit_game, mostly 0 (now and then 1, a quit before the loop
  shows the menu again), and the times the player backs out of a new
  game's set-up (gen_overrides.GAME_QUIT_MARK), none to three more, so that
  the main loop of a quick start and the world setup's loop end as the
  game's do; and the game's popup (get_popup_form's stub's,
  city_turn.POPUP_FORM), in which the loop shows its messages (its text,
  0x170, and its showing's slot, 0x184); and where a pending join is
  (gen_overrides.GAME_JOIN_AT), which the session's run ends.
- title-art: the popups' background surface that the title's art set
  last (popup_13dc's, none or popup_background_surface), and the picture
  that pcx_read's stub gives the art's surface.
- pedia-key: one of KEYS, or another.
- pedia-file: the file the Civilopedia read last, so that its reading
  returns early: Text\\Civilopedia.txt's hundreds of concepts would fill
  the tester's heap. The golden master's menus and interface sessions
  check the whole reading, by the pages it draws.
- pedia-<kind>: the scenario's records that the Civilopedia's reading
  makes entries of, as many as a scenario file with the fewest has (14
  terrains, as the game's), with their count (COUNTS), each with a name and
  a key or none, at their sizes and offsets.
"""

from __future__ import annotations

import random
import struct

from . import ranges, real_biq
from .harness import Sparse

M32 = 0xFFFFFFFF

# The records' sizes and their names' and keys' offsets.
# The text files' key indexes (text.py's): how many, their size and count.
TEXT_INDEXES, TEXT_INDEX_SIZE, TEXT_INDEX_COUNT = 4, 0x124, 0x108
RECORDS = {"pedia-techs": (0x74, 4, 0x24), "pedia-buildings": (0x110, 0x44, 0x64), "pedia-goods": (0x5c, 4, 0x1c),
           "pedia-units": (0x138, 8, 0x28), "pedia-jobs": (0x74, 4, 0x24), "pedia-terrains": (0xf0, 0xc, 0x2c),
           "pedia-governments": (0x1e8, 0x2c, 0x6c), "pedia-civilizations": (0x974, 0x9c, 0x54)}
LEAD_SIZE = 0x6c
# The install's Civilopedia.txt (Conquests\Text), which civilopedia_read's
# states read where pedia_text found it: a link to it under the build's data
# folder (whose path has no white space, for the driver) and its size, put
# at BIG + PEDIA_AT by the driver; and its name in the file system.
PEDIA: dict[str, tuple[str, int] | None] = {"texts": None}
PEDIA_AT, PEDIA_TEXTS = 0x200000, b"c.txt"


def pedia_text(game_dir: str, data_dir: str | None):
    """Finds the install's Civilopedia.txt for the reading's states."""
    import os
    path = os.path.join(game_dir, "Conquests", "Text", "Civilopedia.txt")
    if not data_dir or not os.path.isfile(path):
        return
    link = os.path.join(data_dir, "civilopedia.txt")
    if not os.path.islink(link) or os.readlink(link) != os.path.abspath(path):
        if os.path.lexists(link):
            os.unlink(link)
        os.symlink(os.path.abspath(path), link)
    PEDIA["texts"] = (link, os.path.getsize(path))
PEDIA_ROWS, PEDIA_KINDS = (0, 1, 2, 7), (0, 1, 6, 0xd, 0x10)
# NewGame's world seed's name (game.h), 10 bytes.
NEW_GAME_SEED_NAME = 0x1BC
KINDS = {"world-setup": 5, "player-setup": 5, "civilopedia": 5, "pedia-key": 5, "pedia-file": 5,
         "pedia-row": len(PEDIA_ROWS), "pedia-kind": len(PEDIA_KINDS), "setup-leaders": 2,
         "setup-human-leader": 2, "main-loop": 2, "title-art": 2} | {k: 5 for k in RECORDS}
ORDER = list(KINDS)
GUESTS = {"world-setup": (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall3", None),
                          ("art_size", None)),
          "player-setup": (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall3", None),
                           ("art_size", None)),
          "civilopedia": (("thiscall0", None), ("thiscall2", None), ("thiscall3", None), ("art_size", None)),
          "pedia-civilizations": (("civilization_name", None),),
          "title-art": (("art_size", None),),
          "main-loop": (("thiscall0", None), ("thiscall1", None), ("popup_text", None))}
KEYS = (b"TECH_Bronze_Working", b"PRTO_Warrior", b"GCON_Cities", b"BLDG_Palace")


def d(v: int) -> bytes:
    return (v & M32).to_bytes(4, "little")


def place(lay, st, data) -> int:
    a = lay.place(len(data), 0)
    st.write(a, data)
    return a


def table(lay, st, slots: dict[int, int]) -> int:
    data = Sparse(max(slots) + 4)
    for at, v in slots.items():
        data[at:at + 4] = d(v)
    return place(lay, st, data)


def controls(lay, st, guests) -> int:
    return table(lay, st, {0x4: guests["thiscall1"], 0x8: guests["thiscall0"], 0xf0: guests["thiscall1"],
                           0x124: guests["thiscall0"]})


def picture(rng: random.Random, lay, st, guests) -> None:
    """The picture that pcx_read's stub gives the art (hall_of_fame.HOF_IMAGE):
    its width and height (slots 0xd8 and 0xdc), of a size from ART_SIZE."""
    from . import gen_overrides, hall_of_fame
    image = table(lay, st, {0xD8: guests["art_size"], 0xDC: guests["art_size"]})
    st.write(hall_of_fame.HOF_IMAGE, d(place(lay, st, d(image) + bytes(0x3C))))
    st.write(gen_overrides.ART_SIZE, d(rng.choice((0, 22, 50, 300, 800))))


def surfaces(rng: random.Random, lay, st, guests, data, offsets) -> None:
    """The screen's own surfaces (surface.h), which its constructor made
    and its art fills: without a jgl surface (+4) as constructed, or with
    the one an earlier showing left, whose fill (slot 0x44) a callback is.
    surface_init's stub makes none, so this is what the fill finds."""
    for at in offsets:
        jgl = 0 if rng.random() < 0.5 else place(lay, st, d(table(lay, st, {0x44: guests["thiscall2"]})))
        data[at + 4:at + 8] = d(jgl)


def world_setup(rng: random.Random, lay, st, guests) -> int:
    picture(rng, lay, st, guests)
    data = Sparse(0x3d40)
    data[0:4] = d(table(lay, st, {0x110: guests["window_run"], 0x124: guests["thiscall0"]}))
    control = controls(lay, st, guests)
    for at in (0x120c, 0x2bb0, 0x3284):
        data[at:at + 4] = d(control)
    data[0x2b40:0x2b44] = d(place(lay, st, rng.choice((b"0\0", b"1234\0", b"abc\0", b"\0", b"007\0"))))
    data[0x3c10:0x3c14] = d(rng.choice((0, 2, 4, 5, 7)))
    for at in range(0x3c14, 0x3c2c, 4):
        data[at:at + 4] = d(rng.choice((-1, 0, 1, 2, 3, 5)))
    data[0x3c30:0x3c34] = d(rng.choice((-1, 0, 1)))
    surfaces(rng, lay, st, guests, data, (0x3958,))
    return place(lay, st, data)


def player_setup(rng: random.Random, lay, st, guests) -> int:
    picture(rng, lay, st, guests)
    data = Sparse(0x6ca40)
    data[0:4] = d(table(lay, st, {0x110: guests["window_run"], 0x124: guests["thiscall0"]}))
    control = controls(lay, st, guests)
    for at in (0x1010, 0x16e4, 0x1db8, 0x248c):
        data[at:at + 4] = d(control)
    for at in (0xf20, 0xf24):
        data[at:at + 4] = d(rng.choice((0x66, 0x11, 0)))
    surfaces(rng, lay, st, guests, data, (0x778, 0x2b60))
    # Its list of the scenario's civilizations and their count (0x6ca2c and
    # 0x6ca30), which the art's load deletes and makes anew: none yet.
    data[0x6CA2C:0x6CA34] = bytes(8)
    return place(lay, st, data)


def civilopedia(rng: random.Random, lay, st, guests, places) -> int:
    picture(rng, lay, st, guests)
    # The text files' key indexes (text_indexes, four of 0x124 bytes): none
    # made, their counts 0, so that the reading of the Civilopedia's text
    # seeks its keys line by line.
    if "text_indexes" in places:
        for k in range(TEXT_INDEXES):
            st.write(places["text_indexes"] + TEXT_INDEX_SIZE * k + TEXT_INDEX_COUNT, d(0))
    # Its scroll bars, in place: their vtables' 8 that shows them.
    bar = table(lay, st, {0x8: guests["thiscall0"]})
    for g in ("civilopedia_text_scroll", "civilopedia_list_scroll"):
        st.write(places[g], d(bar))
    data = Sparse(0x9200)
    data[0:4] = d(table(lay, st, {0x110: guests["window_run"], 0x124: guests["thiscall0"]}))
    # Its arrows' sprites (back, next and up: 0x3480, 0x3504 and 0x3588, 0x2c
    # bytes apart), whose sizes (0x18) its buttons are laid out by and a
    # failed cut leaves as they were: none yet, or as the art cuts them.
    for at, size in ((0x3480, (0x10, 0x18)), (0x3504, (0x10, 0x18)), (0x3588, (0x18, 0x10))):
        for k in range(3):
            w, h = size if rng.random() < 0.6 else (0, 0)
            data[at + 0x2C * k + 0x18:at + 0x2C * k + 0x20] = d(w) + d(h)
    count = rng.choice((0, 1, 3, 5))
    entry_vtable = table(lay, st, {0x8: guests["thiscall0"], 0x14: guests["thiscall0"]})
    entries = Sparse(4 * (count + 1))
    for k in range(count + 1):
        e = Sparse(0x134)
        e[0:4] = d(entry_vtable)
        key = rng.choice(KEYS)
        e[0x44:0x44 + len(key) + 1] = key + b"\0"
        e[0x10c:0x110] = d(rng.choice((0, 5, 6, 0xd, 0xe, 0xf, 0x10)))
        e[0x130] = rng.choice((0, 1, 0xff))
        e[0x131] = rng.randrange(2)
        entries[4 * k:4 * k + 4] = d(place(lay, st, e))
    data[0x9070:0x9074] = d(count)
    data[0x9178:0x917c] = d(place(lay, st, entries))
    data[0x360c:0x3610] = d(rng.choice((-1, 0, count)))
    for k in range(0x11):
        data[0x3618 + 4 * k:0x361c + 4 * k] = d(place(lay, st, b"".join(d(rng.randrange(-1, 4)) for _ in range(8))))
    # The history: a step, or a next one too. It is never none once the
    # Civilopedia was opened (the first entry shown makes it, closing it
    # keeps it), and an entry shown in a shown one walks it unchecked
    # (window_shown's stub answers either way).
    steps = [lay.place(0x10, 0) for _ in range(rng.choice((1, 2)))]
    for i, a in enumerate(steps):
        st.write(a, d(steps[i - 1] if i else 0) + d(steps[i + 1] if i + 1 < len(steps) else 0)
                 + d(rng.randrange(-1, 3)) + d(rng.randrange(3)))
    data[0x6628:0x662c] = d(steps[0])
    data[0x68e4] = rng.randrange(2)
    # Its surface (0x662c), which its reading sets up and fills: its jgl
    # surface, whose fill (slot 0x44) is a callback, as the first opening's
    # set-up left it.
    jgl = place(lay, st, d(table(lay, st, {0x44: guests["thiscall2"]})) + bytes(0x3C))
    data[0x662C + 4:0x662C + 8] = d(jgl)
    # The files it read last: those pedia-file gives, which its reading
    # keeps.
    data[0x574:0x574 + 5] = b"none\0"
    data[0x9074:0x9074 + 5] = b"none\0"
    return place(lay, st, data)


# The scenario's count of each kind's records (a global the read sums
# entries by) and its section, whose counts in the install's scenario files
# are the real ones.
COUNTS = {"pedia-techs": ("scenario_tech_count", "TECH"), "pedia-buildings": ("scenario_building_count", "BLDG"),
          "pedia-goods": ("scenario_good_count", "GOOD"), "pedia-units": ("scenario_unit_type_count", "PRTO"),
          "pedia-jobs": ("scenario_worker_job_count", "TFRM"),
          "pedia-governments": ("scenario_government_count", "GOVT"),
          "pedia-civilizations": ("scenario_civilization_count", "RACE")}


def records(rng: random.Random, lay, st, base: str, guests, places: dict[str, int]) -> int:
    size, name_at, key_at = RECORDS[base]
    # The terrains are the game's 14, which the count of the entries
    # assumes (it makes those up to 17). The others are as many as one of
    # the scenario files with the fewest has (the reading's work grows
    # with them), and their count says so.
    if base == "pedia-terrains":
        n = 14
    else:
        name, tag = COUNTS[base]
        n = rng.choice(sorted(set(real_biq.counts(tag)))[:2] or [3])
        st.write(places[name], d(n))
    data = Sparse(size * n)
    if base == "pedia-civilizations":
        vtable = place(lay, st, bytes(0xc) + d(guests["civilization_name"]))
    terrains = real_biq.first_file_records("TERR")
    for k in range(n):
        # A terrain record whole, conquests.biq's k'th as its reader leaves it
        # (real_biq.terrain), which the Civilopedia's terrain entry copies,
        # its resources' bits its own.
        real = real_biq.terrain(terrains[k]) if base == "pedia-terrains" and k < len(terrains) else None
        if real:
            rec, bits = real
            struct.pack_into("<III", rec, 0, 0, 0, place(lay, st, bits) if bits else 0)
            data[size * k:size * (k + 1)] = bytes(rec)
        name = rng.choice((b"Bronze Working", b"Warrior", b"x"))
        data[size * k + name_at:size * k + name_at + len(name) + 1] = name + b"\0"
        # A key, or none (empty), which the reading takes the invalid entry
        # of the record for.
        key = rng.choice(KEYS) if rng.random() < 0.7 else b""
        data[size * k + key_at:size * k + key_at + len(key) + 1] = key + b"\0"
        if base == "pedia-units":
            data[size * k + 0xa0:size * k + 0xa4] = d(rng.choice((-1, -1, 0)))
        if base == "pedia-civilizations":
            # The reader skips the barbarian record, then asks each
            # civilization's name through slot 0xc. A world containing
            # only the barbarians never exercises either entry kind.
            data[size * k:size * k + 4] = d(vtable)
    return place(lay, st, data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "world-setup":
        # The world seed's name (conquests.ini's WorldSeedName, game.h's
        # NewGame seed_name), which the screen shows with a seed: none, or a
        # short one.
        if "new_game" in places:
            name = rng.choice((b"", b"", b"Pangaea", b"1234"))
            st.write(places["new_game"] + NEW_GAME_SEED_NAME, name.ljust(10, b"\0"))
        return world_setup(rng, lay, st, guests)
    if base == "player-setup":
        return player_setup(rng, lay, st, guests)
    if base == "civilopedia":
        # Its history's steps are allocated unchecked: the game would crash
        # on a failed allocation.
        ctx["allocations-hold"] = True
        return civilopedia(rng, lay, st, guests, places)
    if base == "setup-leaders":
        lead = Sparse(LEAD_SIZE)
        lead[4:8] = d(edge if edge is not None else rng.randrange(2))
        name = rng.choice((b"Abraham Lincoln", b"x", b""))
        lead[0xc:0xc + len(name) + 1] = name + b"\0"
        lead[0x38:0x3c] = d(rng.randrange(2))
        lead[0x40:0x44] = d(rng.choice((-2, -2, 0, 3, 7)))
        return place(lay, st, lead)
    if base == "setup-human-leader":
        return (-1, 0)[edge if edge is not None else rng.randrange(2)] & M32
    if base == "main-loop":
        from . import city_turn, files, gen_overrides, ui
        ranges.reached(st, "s0", "prepare_start passes loaded=1 after successfully loading a saved game (turn_loop.cpp)")
        ranges.reached(st, "g:new_game+4", "the preferences screen can turn the credits/menu music bit 8 off")
        ranges.reached(st, "g:mp_join_direct", "two adjacent bool bytes: direct join at byte 0, pending join at byte 1")
        form = ui.game_popup(rng, lay, st, None, places, guests)
        st.write(form, d(ui.vtable_of(lay, st, {0x170: "popup_text", 0x184: "thiscall0"}, guests)))
        st.write(city_turn.POPUP_FORM, d(form))
        st.write(gen_overrides.GAME_QUIT_AT, d(places["quit_game"]))
        st.write(gen_overrides.GAME_JOIN_AT, d(places["mp_join_pending"]))
        st.write(gen_overrides.GAME_QUIT_MARK, d(gen_overrides.GAME_QUIT_MAGIC + rng.randrange(4)))
        # WinMain's GameSpy Arcade +name/+room/+type options fill these
        # zero-initialized globals before a pending join copies them.
        for name, address, text in (("mp_join_name", 0xB42724, b"Player"),
                                    ("mp_join_address", 0xB42828, b"Civilization game")):
            st.write(places.get(name, address), text.ljust(0x104, b"\0"))
        st.write(places.get("mp_join_type", 0xB4292C), d(0))
        # These preferences select real startup paths absent from the
        # general INI world's keys: the default-rules choice and opening
        # sound on entry to multiplayer (docs/re/interface.md, The menu).
        profile = city_turn.read32(st, files.FS_PTR) + files.FS_PROFILE
        if rng.random() < 0.5:
            st.write(profile, b"GrandChoice\0".ljust(files.PROFILE_KEY, b"\0")
                     + b"3419\0".ljust(files.PROFILE_VALUE, b"\0"))
        if rng.random() < 0.5:
            st.write(profile + files.PROFILE_ENTRY, b"NoSound\0".ljust(files.PROFILE_KEY, b"\0")
                     + b"1\0".ljust(files.PROFILE_VALUE, b"\0"))
        return edge if edge is not None else int(rng.random() < 0.2)
    if base == "title-art":
        picture(rng, lay, st, guests)
        e = edge if edge is not None else rng.randrange(2)
        return places["popup_background_surface"] if e else 0
    if base == "pedia-row":
        return PEDIA_ROWS[edge] if edge is not None else rng.randrange(8)
    if base == "pedia-kind":
        return PEDIA_KINDS[edge] if edge is not None else rng.randrange(0x11)
    if base == "pedia-key":
        return place(lay, st, rng.choice(KEYS + (b"NONE",)) + b"\0")
    if base == "pedia-file":
        # The texts' file, then the icons': the ones it read last (none),
        # which its reading keeps, or the install's Civilopedia (PEDIA, at
        # the test's run, never committed) and another, which it reads.
        if "pedia-read" not in ctx:
            # Few states read it: a reading looks each concept up through
            # the whole file, hundreds of millions of Unicorn's blocks.
            e = edge if edge is not None else rng.choices(range(KINDS[base]), (60, 1, 10, 10, 10))[0]
            if e == 1 and edge is not None and rng.random() >= 0.05:
                e = 0
            ctx["pedia-read"] = e == 1 and PEDIA["texts"] is not None
            if ctx["pedia-read"]:
                from . import files
                from .harness import BIG
                path, size = PEDIA["texts"]
                st.write_file(BIG + PEDIA_AT, path)
                fs = bytearray(files.one_file(PEDIA_TEXTS, BIG + PEDIA_AT, size, True))
                st.write(files.FS_PTR, d(place(lay, st, bytes(fs))))
            return place(lay, st, (PEDIA_TEXTS if ctx["pedia-read"] else b"none") + b"\0")
        return place(lay, st, (b"i.txt" if ctx["pedia-read"] else b"none") + b"\0")
    if base in RECORDS:
        return records(rng, lay, st, base, guests, places)
    raise ValueError(base)
