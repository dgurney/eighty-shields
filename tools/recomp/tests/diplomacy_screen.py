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
- diplomacy-civ: the player whom the screen opens with: none (-1, the
  player chooses) or another civilization of the world, mostly its AI,
  as the places that open it pass (never the screen's player nor the
  barbarians);
- diplomacy-no-audience: whether the screen opens without an audience
  asked: always for none (-1) before it, which only the player's own
  command passes, else either;
- diplomacy-other: the other party of the open screen, of such a world:
  mostly its AI, else another civilization.

The screen's player is the trader-screen of a players' world (city_turn.py),
whose AI is mostly the other party; the world's civilizations have the text
each has in Text\\diplomacy.txt (or none, -1), which the AI's words read.
"""

from __future__ import annotations

import random

from .harness import Sparse

M32 = 0xFFFFFFFF

KINDS = {"diplomacy-form": 5, "diplomacy-offers": 5, "diplomacy-civ": 3, "diplomacy-other": 2,
         "diplomacy-no-audience": 2}
ORDER = ["diplomacy-form", "diplomacy-offers", "diplomacy-civ", "diplomacy-other", "diplomacy-no-audience"]
GUESTS = {"diplomacy-form": (("thiscall0", None), ("thiscall1", None), ("thiscall3", None)),
          "diplomacy-offers": (("thiscall1", None),)}

# Up to the end of its chat's text field (a field of 0x1970 bytes at CHAT).
FORM_SIZE = 0x39E0
OTHER, MEETING, OUTCOME, MODE = 0xE98, 0xEA8, 0xEAC, 0xED8
THEIR_OFFERS, OUR_OFFERS, CHOICES, CHAT = 0xF80, 0x1180, 0x1380, 0x2070
OPEN, MEETINGS = 0xEA7, 0xE9C
SURFACE, SURFACE_FONT = 0x274, 0x5C
CHAT_TEXT, CHAT_LENGTH = 0x1934, 0x193C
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
        kind = rng.choice((0, 0, 1, 3, 5, 7, 7, 8, 10))
        data[4:8] = d(kind)
        # One of its category's items, which the form's lists have.
        data[8:0xC] = d(rng.choice((0, 0, 1, 2)) % ITEM_COUNTS[kind])
        data[0xC:0x10] = d(rng.choice((0, 10, 1000)))
        data[0x10:0x14] = d(places[k + 1] if k + 1 < n else 0)
        data[0x14:0x18] = d(places[k - 1] if k else 0)
        st.write(a, data)
    first = places[0] if places else 0
    last = places[-1] if places else 0
    return d(0) + d(n) + d(first) + d(last)


# The words of a section of Text\diplomacy.txt, as the game's have them.
WORDS = (b'"Greetings."', b'"I, $AI0, greet you."', b'"We have nothing to discuss."', b'"Leave us in peace."',
         b'"Our people love peace, but are skilled in the arts of war."', b'')
# The head's lines, by the section's script_line_condition (1 to 4).
HEAD = (b"#civ", b"#power", b"#mood", b"#random")
SECTION_LINES = 96


def section(rng: random.Random, lay, st, places: dict[str, int]):
    """The section of Text\\diplomacy.txt that the AI's words read, as the
    global text reader's stub gives it (gen_overrides.TEXT_LINES): its head
    (#civ, #power and #mood, 0 or 1, and #random, the lines of a group),
    each now and then left out, then its words, as many as the groups of
    the most lines that the head can pick need; and the reader's line,
    which prefs_value points to in the game."""
    from .gen_overrides import TEXT_LEFT, TEXT_LINE_AT, TEXT_LINES
    head = [h + b" " + str(rng.choice((0, 1)) if h != b"#random" else rng.choice((0, 1, 2, 3))).encode()
            for h in HEAD if rng.random() < 0.8]
    rng.shuffle(head)
    lines = head + [rng.choice(WORDS) for _ in range(SECTION_LINES)]
    # Now and then fewer, which the reads past them find at the file's end.
    if rng.random() < 0.1:
        lines = lines[:rng.randrange(len(head) + 1, len(lines))]
    st.write(TEXT_LINES, d(place(lay, st, b"".join(x + b"\0" for x in lines))))
    st.write(TEXT_LEFT, d(len(lines)))
    line = lay.place(0x200, 0)
    st.write(line, b"\0")
    st.write(TEXT_LINE_AT, d(line))
    st.write(places["prefs_value"], d(line))


def form(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int], ctx: dict,
         places: dict[str, int]) -> int:
    from . import city_turn
    data = Sparse(FORM_SIZE)
    data[0:4] = d(table(lay, st, {0x110: guests["window_run"], 0x124: guests["thiscall0"],
                                  0x170: guests["thiscall1"]}))
    data[CHAT:CHAT + 4] = d(table(lay, st, {0x4: guests["thiscall1"], 0x8: guests["thiscall0"],
                                            0x124: guests["thiscall0"]}))
    # The chat's text and the most characters it takes, which the screen
    # made it with.
    chat_text = lay.place(0x100, 0)
    st.write(chat_text, rng.choice((b"\0", b"Hello\0")))
    data[CHAT + CHAT_TEXT:CHAT + CHAT_TEXT + 4] = d(chat_text)
    data[CHAT + CHAT_LENGTH:CHAT + CHAT_LENGTH + 4] = d(rng.choice((0x3F, 0xFF)))
    # Its surface's font, which the screen sets before it draws, whose line
    # height the lists divide by.
    from . import ui
    data[SURFACE + SURFACE_FONT:SURFACE + SURFACE_FONT + 4] = d(ui.font(rng, lay, st))
    if "screen-player" in ctx:
        section(rng, lay, st, places)
    # The game's popup form, whose refusal of a meeting it shows.
    st.write(city_turn.POPUP_FORM, d(place(lay, st, Sparse(0x2140))))
    data[OPEN] = rng.choice((0, 0, 1))
    data[MEETINGS:MEETINGS + 4] = d(rng.randrange(3))
    if "screen-player" in ctx:
        # The other party of a players' world (city_turn's trader-screen):
        # mostly its AI, whose world is the fullest, else another
        # civilization; never the screen's player nor the barbarians.
        me, ai = ctx["screen-player"], ctx["phase-id"]
        others = [ai] + [j for j in range(1, 4) if j not in (me, ai)]
        other = others[edge % len(others)] if edge is not None else ai if rng.random() < 0.6 else rng.choice(others)
        # The text each of the world's civilizations (two RACE records) has
        # in Text\diplomacy.txt, which the AI's words read, or none (-1).
        from .unit_queries import read32
        civs = read32(st, places["scenario_civilizations"])
        for k in range(2):
            st.write(civs + CIV_SIZE * k + CIV_DIPLOMACY_TEXT, d(rng.choice((-1, 0, 1, 2))))
    else:
        other = rng.choice((1, 2, 3)) if edge is None else edge % 4
    data[OTHER:OTHER + 4] = d(other)
    # The players' flags of each other (player.h, 0x11e4: 0 from the
    # constructor, which a hotseat game's deals set), and the scenario's
    # technologies' flags (TECH's 0x68), which what each side can trade
    # asks, where the world leaves them unset.
    from . import invariants
    mem = invariants.Memory(st.writes)
    for p in range(32):
        at = places["players"] + invariants.PLAYER_SIZE * p + 0x11E4
        if mem.read(at, 32) is None:
            st.write(at, bytes(1 if rng.random() < 0.05 else 0 for _ in range(32)))
    techs, count = mem.read(places["scenario_techs"], 4), mem.read(places["scenario_tech_count"], 4)
    if techs is not None and count is not None:
        techs, count = int.from_bytes(techs, "little"), int.from_bytes(count, "little", signed=True)
        for t in range(max(0, min(count, 128))):
            if mem.read(techs + 0x74 * t + 0x68, 4) is None:
                st.write(techs + 0x74 * t + 0x68, d(sum(1 << b for b in range(32) if rng.random() < 0.08)))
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
    names = Sparse(12 * 11)
    for k in range(11):
        names[12 * k:12 * k + 4] = d(place(lay, st, rng.choice((b"Gold\0", b"Maps\0", b"\0"))))
    data[CATEGORIES:CATEGORIES + 4] = d(place(lay, st, names))
    # Each category's items (12 bytes: their object, ours and theirs to
    # trade at 4 and 6, tradeable by us and them at 5 and 7, the bits of
    # the sides that offered them at 8), and the counts of each side's that
    # it has and has not offered, as the assembly counts them, which the
    # list's drawing walks the items until it has shown.
    # The resources' items are the world's GOOD records, by their index (the
    # sides' spare copies of each are by it too): the assembly marks none
    # past them.
    from . import invariants
    goods = invariants.Memory(st.writes).read(places["scenario_good_count"], 4)
    goods = int.from_bytes(goods, "little") if goods is not None else 6
    for k in range(11):
        n = ITEM_COUNTS[k]
        items = Sparse(12 * n)
        ours = theirs = 0
        for j in range(min(n, 6)):
            items[12 * j:12 * j + 4] = d(rng.randrange(4))
            for b in range(4, 8):
                items[12 * j + b] = rng.choice((0, 1, 1)) if k not in (5, 6) or j < goods else 0
            offered = rng.choice((0, 0, 1, 2, 3))
            items[12 * j + 8:12 * j + 12] = d(offered)
            ours += items[12 * j + 4] != 0 and not offered & 2
            theirs += items[12 * j + 6] != 0 and not offered & 1
        data[ITEMS + 4 * k:ITEMS + 4 * k + 4] = d(place(lay, st, items))
        data[OUR_COUNTS + 4 * k:OUR_COUNTS + 4 * k + 4] = d(ours)
        data[THEIR_COUNTS + 4 * k:THEIR_COUNTS + 4 * k + 4] = d(theirs)
    return place(lay, st, data)


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "diplomacy-form":
        return form(rng, lay, st, edge, guests, ctx, places)
    if base in ("diplomacy-civ", "diplomacy-other"):
        if "screen-player" not in ctx:
            raise RuntimeError(f"a {base} needs a trader-screen before it")
        me, ai = ctx["screen-player"], ctx["phase-id"]
        others = [j for j in range(1, 4) if j not in (me, ai)]
        cases = [ai, others[0]] if base == "diplomacy-other" else [M32, ai, others[0]]
        if edge is not None:
            ctx["diplomacy-civ"] = cases[edge]
            return cases[edge]
        if base == "diplomacy-civ" and rng.random() < 0.3:
            ctx["diplomacy-civ"] = M32
        else:
            ctx["diplomacy-civ"] = ai if rng.random() < 0.6 else rng.choice(others)
        return ctx["diplomacy-civ"]
    if base == "diplomacy-no-audience":
        if ctx.get("diplomacy-civ") == M32:
            return 1
        return edge if edge is not None else rng.randrange(2)
    if base == "diplomacy-offers":
        # The offers a deal brings to the screen, or none.
        if edge == 0 or rng.random() < 0.3:
            return 0
        return place(lay, st, offer_list(rng, lay, st, guests))
    raise ValueError(base)
