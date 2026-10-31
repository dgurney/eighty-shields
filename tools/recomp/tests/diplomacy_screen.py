"""The diplomacy screen for the overrides suite (ui.py registers its kind;
civ3/ui/diplomacy_form.cpp, docs/re/interface.md, "The diplomacy screen"):

- diplomacy-form: the screen (diplomacy_form.h): its vtable's close (slot
  0x170) and refresh (0x124), the other party (one of the first players),
  whether they meet, the outcome, the mode, the trade's state and its
  flags; the offers of both sides to the other (lists of offers: a
  deleting destructor, a kind, an item, an amount, the next and previous),
  the player's choices (a list of the same); and the lists of what each side can trade: the categories
  (their names), whether each is opened and expanded, their items (12
  bytes) and counts, the first rows shown and the selected ones; the run
  of its window (0x110) and the chat's field (a vtable at 0x2070), whether
  it is open and the meetings counted; and the game's popup form.
- diplomacy-offers: a list of offers a deal brings (as above), or none.
- diplomacy-civs: the civilizations (RACE records), of which the AI's words
  read the text each has in Text\diplomacy.txt (or none, -1).
"""

from __future__ import annotations

import random

from .harness import Sparse

M32 = 0xFFFFFFFF

KINDS = {"diplomacy-form": 5, "diplomacy-offers": 5, "diplomacy-civs": 5}
ORDER = ["diplomacy-form", "diplomacy-offers", "diplomacy-civs"]
GUESTS = {"diplomacy-form": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None)),
          "diplomacy-offers": (("thiscall1", None),)}

FORM_SIZE = 0x2100
OTHER, MEETING, OUTCOME, MODE = 0xE98, 0xEA8, 0xEAC, 0xED8
THEIR_OFFERS, OUR_OFFERS, CHOICES, CHAT = 0xF80, 0x1180, 0x1380, 0x2070
OPEN, MEETINGS = 0xEA7, 0xE9C
# The bytes and dwords the methods test.
FLAGS = (0xEE9, 0xEFC, 0xEFD, 0xEFE, 0xEFF, 0xF00, 0xF01, 0xF02)
TRADE_STATE, UNKNOWN_1390 = 0xEEC, 0x1390
SELECTED, FIRST_SHOWN = (0xEB4, 0xEB8), (0xEC4, 0xEC8)
EXPANDED, OUR_OPEN, THEIR_OPEN = 0xF03, 0xF0E, 0xF19
OUR_COUNTS, THEIR_COUNTS, CATEGORIES, ITEMS = 0xF24, 0xF50, 0x139C, 0x13A0
CIV_SIZE, CIV_DIPLOMACY_TEXT = 0x974, 0x968
# The items of each category: the treaties, a player's (alliances,
# embargoes, contact), the maps, the resources, gold, the technologies, the
# cities and the units, as many as the assembly writes of each.
ITEM_COUNTS = (3, 32, 32, 2, 32, 64, 64, 2, 128, 0x200, 0x2000)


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


def offer_list(rng: random.Random, lay, st, guests: dict[str, int]) -> bytes:
    """A list (16 bytes: a count at 4, the first and last items at 8 and
    0xc) of up to three offers (0x18 bytes: a deleting destructor, a kind
    of the 11 categories at 4, an item at 8, an amount at 0xc, the next and
    previous at 0x10 and 0x14)."""
    item_vtable = table(lay, st, {0: guests["thiscall1"]})
    n = rng.choice((0, 0, 1, 2, 3))
    places = [lay.place(0x18, 0) for _ in range(n)]
    for k, a in enumerate(places):
        data = Sparse(0x18)
        data[0:4] = d(item_vtable)
        data[4:8] = d(rng.choice((0, 0, 1, 3, 5, 7, 7, 8, 10)))
        data[8:0xC] = d(rng.choice((0, 0, 1, 2)))
        data[0xC:0x10] = d(rng.choice((0, 10, 1000)))
        data[0x10:0x14] = d(places[k + 1] if k + 1 < n else 0)
        data[0x14:0x18] = d(places[k - 1] if k else 0)
        st.write(a, data)
    first = places[0] if places else 0
    last = places[-1] if places else 0
    return d(0) + d(n) + d(first) + d(last)


def form(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int]) -> int:
    from . import city_turn
    data = Sparse(FORM_SIZE)
    data[0:4] = d(table(lay, st, {0x110: guests["thiscall3"], 0x124: guests["thiscall0"],
                                  0x170: guests["thiscall1"]}))
    data[CHAT:CHAT + 4] = d(table(lay, st, {0x4: guests["thiscall1"], 0x8: guests["thiscall0"],
                                            0x124: guests["thiscall0"]}))
    # The game's popup form, whose refusal of a meeting it shows.
    st.write(city_turn.POPUP_FORM, d(place(lay, st, Sparse(0x2140))))
    data[OPEN] = rng.choice((0, 0, 1))
    data[MEETINGS:MEETINGS + 4] = d(rng.randrange(3))
    other = rng.choice((1, 2, 3)) if edge is None else edge % 4
    data[OTHER:OTHER + 4] = d(other)
    data[MEETING] = rng.randrange(2)
    data[OUTCOME:OUTCOME + 4] = d(rng.choice((0, 1, 4, 5, 2)))
    data[MODE:MODE + 4] = d(edge if edge is not None else rng.choice((1, 2, 3, 4, 0)))
    data[TRADE_STATE:TRADE_STATE + 4] = d(rng.choice((0, 1, 1, 2)))
    data[UNKNOWN_1390:UNKNOWN_1390 + 4] = d(rng.choice((0, 5)))
    for at in FLAGS:
        data[at] = rng.randrange(2)
    for k in range(32):
        for base in (THEIR_OFFERS, OUR_OFFERS):
            at = base + 0x10 * k
            data[at:at + 0x10] = offer_list(rng, lay, st, guests) if k == other else d(0) * 4
    data[CHOICES:CHOICES + 0x10] = offer_list(rng, lay, st, guests)
    # The lists of what each side can trade.
    for at in SELECTED + FIRST_SHOWN:
        data[at:at + 4] = d(rng.choice((0, 0, 1, 3)))
    for k in range(11):
        data[EXPANDED + k] = rng.randrange(2)
        data[OUR_OPEN + k] = rng.choice((0, 1, 1))
        data[THEIR_OPEN + k] = rng.choice((0, 1, 1))
        for at in (OUR_COUNTS, THEIR_COUNTS):
            data[at + 4 * k:at + 4 * k + 4] = d(rng.choice((0, 1, 2, 4)))
    names = Sparse(12 * 11)
    for k in range(11):
        names[12 * k:12 * k + 4] = d(place(lay, st, rng.choice((b"Gold\0", b"Maps\0", b"\0"))))
    data[CATEGORIES:CATEGORIES + 4] = d(place(lay, st, names))
    for k in range(11):
        n = ITEM_COUNTS[k]
        items = Sparse(12 * n)
        for j in range(min(n, 6)):
            items[12 * j:12 * j + 4] = d(rng.randrange(4))
            for b in range(4, 8):
                items[12 * j + b] = rng.choice((0, 1, 1))
            items[12 * j + 8] = rng.randrange(4)
        data[ITEMS + 4 * k:ITEMS + 4 * k + 4] = d(place(lay, st, items))
    return place(lay, st, data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "diplomacy-form":
        return form(rng, lay, st, edge, guests)
    if base == "diplomacy-civs":
        civs = Sparse(CIV_SIZE * 32)
        for k in range(32):
            at = CIV_SIZE * k + CIV_DIPLOMACY_TEXT
            civs[at:at + 4] = d(rng.choice((-1, 0, 1, 2)))
        return place(lay, st, civs)
    if base == "diplomacy-offers":
        # The offers a deal brings to the screen, or none.
        if edge == 0 or rng.random() < 0.3:
            return 0
        return place(lay, st, offer_list(rng, lay, st, guests))
    raise ValueError(base)
