"""The advisors' screens for the overrides suite (ui.py registers its kind;
civ3/ui/advisors.cpp, docs/re/interface.md, "The advisors"):

- advisor-form: an advisor's form: its vtable's refresh (0x124) and slot
  0x170 (which advisor it is, what the queue gives), its buttons' (show at
  4 with 0, hide at 8, refresh at 0x124) at the places the screens read
  them, the bytes they test, the player the military advisor shows, and
  the foreign advisor's players and check boxes;
- advisor-words: what the advisors say (AdvisorWords): the foreign
  advisor's next word's kind on the diplomacy screen (one edge each), its
  words and counts;
- quip-advisor: the advisor whose quip is drawn (0 to 5), as the quip's
  test calls it directly, with the city the quip saw last, which it reads
  from its frame before it sets it: none, or a city of the world
  (city_turn's trader-screen) that an earlier quip left there.
"""

from __future__ import annotations

import random

from .harness import Sparse

M32 = 0xFFFFFFFF

KINDS = {"advisor-form": 1, "advisor-words": 11, "quip-advisor": 6}
ORDER = ["advisor-form", "advisor-words", "quip-advisor"]
GUESTS = {"advisor-form": (("thiscall0", None), ("thiscall1", None), ("thiscall4", None), ("advisor_kind", None))}

FORM_SIZE = 0x28E00
# The buttons the screens show or hide.
BUTTONS = (0x1800, 0x1ED4, 0x22E8, 0x3604, 0x38F0, 0x4D1C, 0x53F0, 0x59D0, 0x60A4, 0x6778, 0x6E4C, 0x7520, 0x81CC)
# Bytes the screens test.
WORDS_SIZE, WORDS_KIND, WORDS_SAID = 0x720, 0x104, 0x708
SHOWN_PLAYER = 0x35C4
MODE, COMPARED, COMPARED_FLAGS = 0x5D4, 0x5D8, (0x5F8, 0x37F1)
CHECK_BOXES = ((0x4698, 6), (0x6E10, 3))
FLAGS = (0x22E5, 0x57C, 0x31C9, 0x37F0, 0x7C04, 0x28D35)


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


def form(rng: random.Random, lay, st, guests: dict[str, int]) -> int:
    data = Sparse(FORM_SIZE)
    data[0:4] = d(table(lay, st, {0x124: guests["thiscall0"], 0x170: guests["advisor_kind"]}))
    button = table(lay, st, {0x4: guests["thiscall1"], 0x8: guests["thiscall0"], 0x124: guests["thiscall0"]})
    for at in BUTTONS:
        data[at:at + 4] = d(button)
    for at in FLAGS:
        data[at] = rng.randrange(2)
    # The player the military advisor shows, or none.
    data[SHOWN_PLAYER:SHOWN_PLAYER + 4] = d(rng.choice((-1, -1, 0, 1, 2, 5)))
    # The foreign advisor's mode, its players compared and their flags, and
    # its check boxes: each a virtual base whose vbtable's 4 and 8 give two
    # windows of a button's slots inside it.
    data[MODE:MODE + 4] = d(rng.choice((0, 1, 2)))
    for k in range(8):
        data[COMPARED + 4 * k:COMPARED + 4 * k + 4] = d(rng.choice((-1, -1, 0, 1, 2, 3, 5)))
    for at in COMPARED_FLAGS:
        for k in range(8):
            data[at + k] = rng.randrange(2)
    # The window at 8 is made by its slot 4, with four arguments.
    vbtable = place(lay, st, d(0) + d(0x10) + d(0x20))
    window = table(lay, st, {0x4: guests["thiscall4"]})
    for at, n in CHECK_BOXES:
        for k in range(n):
            box = at + 0x694 * k
            data[box:box + 4] = d(vbtable)
            data[box + 0x10:box + 0x14] = d(button)
            data[box + 0x20:box + 0x24] = d(window)
    return place(lay, st, data)


def words(rng: random.Random, lay, st, edge: int | None) -> int:
    data = Sparse(WORDS_SIZE)
    data[WORDS_KIND:WORDS_KIND + 4] = d(edge if edge is not None else rng.randrange(11))
    for k in range(6):
        data[WORDS_SAID + 4 * k:WORDS_SAID + 4 * k + 4] = d(rng.randrange(8))
    return place(lay, st, data)


# The quip's frame's city, below its entry's esp: Steam's original's and
# the hand-written code's (advisors.cpp's advisor_quip, city_at), and GOG's
# original's, whose frame is 4 bytes deeper; both hold the same city.
QUIP_CITY = (0x48, 0x4C)


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "advisor-form":
        return form(rng, lay, st, guests)
    if base == "advisor-words":
        return words(rng, lay, st, edge)
    if base == "quip-advisor":
        from .gen_overrides import ESP0
        from .templates import ESP_SHIFT
        q = ctx.get("city-query")
        if q is None:
            raise RuntimeError("a quip-advisor needs a trader-screen before it")
        city = 0 if rng.random() < 0.4 else rng.choice(q["cities"])
        for below in QUIP_CITY:
            st.write(ESP0 - ESP_SHIFT - below, d(city))
        return edge if edge is not None else rng.randrange(6)
    raise ValueError(base)
