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
- pedia-key: one of KEYS, or another.
- pedia-file: the file the Civilopedia read last, so that its reading
  returns early: Text\\Civilopedia.txt's hundreds of concepts would fill
  the tester's heap. The golden master's menus and interface sessions
  check the whole reading, by the pages it draws.
- pedia-<kind>: the scenario's records that the Civilopedia's reading
  makes entries of, three of each (14 terrains, as the game's) with a name
  and a key or none, at their sizes and offsets.
"""

from __future__ import annotations

import random

from .harness import Sparse

M32 = 0xFFFFFFFF

# The records' sizes and their names' and keys' offsets.
RECORDS = {"pedia-techs": (0x74, 4, 0x24), "pedia-buildings": (0x110, 0x44, 0x64), "pedia-goods": (0x5c, 4, 0x1c),
           "pedia-units": (0x138, 8, 0x28), "pedia-jobs": (0x74, 4, 0x24), "pedia-terrains": (0xf0, 4, 0x2c),
           "pedia-governments": (0x1e8, 0x2c, 0x6c)}
KINDS = {"world-setup": 5, "player-setup": 5, "civilopedia": 5, "pedia-key": 5, "pedia-file": 5} | {k: 5 for k in RECORDS}
ORDER = list(KINDS)
GUESTS = {"world-setup": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("art_size", None)),
          "player-setup": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None), ("art_size", None)),
          "civilopedia": (("thiscall0", None), ("thiscall3", None), ("art_size", None))}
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


def world_setup(rng: random.Random, lay, st, guests) -> int:
    picture(rng, lay, st, guests)
    data = Sparse(0x3d40)
    data[0:4] = d(table(lay, st, {0x110: guests["thiscall3"], 0x124: guests["thiscall0"]}))
    control = controls(lay, st, guests)
    for at in (0x120c, 0x2bb0, 0x3284):
        data[at:at + 4] = d(control)
    data[0x2b40:0x2b44] = d(place(lay, st, rng.choice((b"0\0", b"1234\0", b"abc\0", b"\0", b"007\0"))))
    data[0x3c10:0x3c14] = d(rng.choice((0, 2, 4, 5, 7)))
    for at in range(0x3c14, 0x3c2c, 4):
        data[at:at + 4] = d(rng.choice((-1, 0, 1, 2, 3, 5)))
    data[0x3c30:0x3c34] = d(rng.choice((-1, 0, 1)))
    return place(lay, st, data)


def player_setup(rng: random.Random, lay, st, guests) -> int:
    picture(rng, lay, st, guests)
    data = Sparse(0x6ca40)
    data[0:4] = d(table(lay, st, {0x110: guests["thiscall3"], 0x124: guests["thiscall0"]}))
    control = controls(lay, st, guests)
    for at in (0x1010, 0x16e4, 0x1db8, 0x248c):
        data[at:at + 4] = d(control)
    for at in (0xf20, 0xf24):
        data[at:at + 4] = d(rng.choice((0x66, 0x11, 0)))
    return place(lay, st, data)


def civilopedia(rng: random.Random, lay, st, guests, places) -> int:
    picture(rng, lay, st, guests)
    # Its scroll bars, in place: their vtables' 8 that shows them.
    bar = table(lay, st, {0x8: guests["thiscall0"]})
    for g in ("civilopedia_text_scroll", "civilopedia_list_scroll"):
        st.write(places[g], d(bar))
    data = Sparse(0x9200)
    data[0:4] = d(table(lay, st, {0x110: guests["thiscall3"], 0x124: guests["thiscall0"]}))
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
    # The history: a step, a next one or none.
    if rng.random() < 0.6:
        steps = [lay.place(0x10, 0) for _ in range(rng.choice((1, 2)))]
        for i, a in enumerate(steps):
            st.write(a, d(steps[i - 1] if i else 0) + d(steps[i + 1] if i + 1 < len(steps) else 0)
                     + d(rng.randrange(-1, 3)) + d(rng.randrange(3)))
        data[0x6628:0x662c] = d(steps[0])
    data[0x68e4] = rng.randrange(2)
    # The files it read last: those pedia-file gives, which its reading
    # keeps.
    data[0x574:0x574 + 5] = b"none\0"
    data[0x9074:0x9074 + 5] = b"none\0"
    return place(lay, st, data)


def records(rng: random.Random, lay, st, base: str) -> int:
    size, name_at, key_at = RECORDS[base]
    # The terrains are the game's 14, which the count of the entries
    # assumes (it makes those up to 17).
    n = 14 if base == "pedia-terrains" else 3
    data = Sparse(size * n)
    for k in range(n):
        name = rng.choice((b"Bronze Working", b"Warrior", b"x"))
        data[size * k + name_at:size * k + name_at + len(name) + 1] = name + b"\0"
        if rng.random() < 0.7:
            key = rng.choice(KEYS)
            data[size * k + key_at:size * k + key_at + len(key) + 1] = key + b"\0"
        if base == "pedia-units":
            data[size * k + 0xa0:size * k + 0xa4] = d(rng.choice((-1, -1, 0)))
    return place(lay, st, data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "world-setup":
        return world_setup(rng, lay, st, guests)
    if base == "player-setup":
        return player_setup(rng, lay, st, guests)
    if base == "civilopedia":
        return civilopedia(rng, lay, st, guests, places)
    if base == "pedia-key":
        return place(lay, st, rng.choice(KEYS + (b"NONE",)) + b"\0")
    if base == "pedia-file":
        return place(lay, st, b"none\0")
    if base in RECORDS:
        return records(rng, lay, st, base)
    raise ValueError(base)
