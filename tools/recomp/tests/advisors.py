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

from . import files
from .harness import Sparse

M32 = 0xFFFFFFFF

KINDS = {"advisor-form": 1, "advisor-words": 11, "quip-advisor": 48}
ORDER = ["advisor-form", "advisor-words", "quip-advisor"]
GUESTS = {"advisor-form": (("thiscall0", None), ("thiscall1", None), ("thiscall4", None), ("advisor_kind", None),
                           ("art_size", None))}

FORM_SIZE = 0x28E00
# The buttons the screens show or hide.
BUTTONS = (0x1800, 0x1ED4, 0x22E8, 0x3604, 0x38F0, 0x4D1C, 0x53F0, 0x59D0, 0x60A4, 0x6778, 0x6E4C, 0x7520, 0x81CC)
# Bytes the screens test.
WORDS_SIZE, WORDS_KIND, WORDS_SAID = 0x720, 0x104, 0x708
WORDS_LAST = (5, 6, 4, 1, 6, 3)
SHOWN_PLAYER, MILITARY_ROWS, MILITARY_MAP, CULTURE_SPRITES = 0x35C4, 0x5B8, 0x3600, 0x5C3C
CULTURE_MAP = 0x5C40
MODE, COMPARED, COMPARED_FLAGS = 0x5D4, 0x5D8, (0x5F8, 0x37F1)
CHECK_BOXES, CHECKED = ((0x4698, 6), (0x6E10, 3)), 0x600
# The advisors' sections of the labels' file, and its name (labels_file's).
LABEL_SECTIONS = (b"TRADE_ADVISOR", b"TRADE_ADVISOR_BUTTONS", b"SOREN_ADVISOR", b"SOREN_ADVISOR_BUTTONS",
                  b"CULTURE_ADVISOR", b"CULTURE_ADVISOR_BUTTONS", b"DOMESTIC_ADVISOR", b"MILITARY_ADVISOR",
                  b"MILITARY_ADVISOR_BUTTONS", b"FOREIGN_ADVISOR", b"FOREIGN_ADVISOR_BUTTONS")
LABELS_PATH = b"text\\Labels.txt"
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


def form(rng: random.Random, lay, st, guests: dict[str, int], places: dict[str, int]) -> int:
    from . import invariants
    data = Sparse(FORM_SIZE)
    # The labels' file (labels_file, text\Labels.txt) with the advisors'
    # sections, which their screens read their texts from, in the game's
    # folder (gen_overrides.SEARCH_FOLDERS), as the one file of a file
    # system of the files.py stubs (files.FS_PTR).
    labels = b"".join(b"#" + name + b"\r\n" + b"".join(b"L%d\r\n" % k for k in range(0x38))
                      for name in LABEL_SECTIONS)
    text = place(lay, st, labels)
    st.write(files.FS_PTR, d(place(lay, st, files.one_file(LABELS_PATH, text, len(labels), True))))
    # The players' contact with each other, which the military and foreign
    # advisors list the players by: both ways, as the game keeps it.
    if "players" in places:
        m = invariants.contacts(rng, lambda: 0)
        for p in range(invariants.PLAYERS):
            st.write(places["players"] + invariants.PLAYER_SIZE * p + invariants.PLAYER_CONTACT,
                     b"".join(d(v) for v in m[p]))
    data[0:4] = d(table(lay, st, {0x124: guests["thiscall0"], 0x170: guests["advisor_kind"]}))
    button = table(lay, st, {0x4: guests["thiscall1"], 0x8: guests["thiscall0"], 0x124: guests["thiscall0"]})
    for at in BUTTONS:
        data[at:at + 4] = d(button)
    for at in FLAGS:
        data[at] = rng.randrange(2)
    # The military advisor's list of rows (a std::vector of 0x1c-byte rows,
    # each a text, two numbers and a flag, which its show erases): empty,
    # with its storage or none yet, or of a few rows of empty texts.
    n = rng.choice((0, 0, 1, 3))
    rows = 0 if not n and rng.random() < 0.5 else place(lay, st, b"".join(
        bytes(0x10) + d(rng.randrange(-1, 40)) + d(rng.randrange(-1, 40)) + bytes([rng.randrange(2), 0, 0, 0])
        for _ in range(max(n, 1))))
    data[MILITARY_ROWS:MILITARY_ROWS + 0x10] = d(0) + d(rows) + d(rows + 0x1C * n if rows else 0) + \
        d(rows + 0x1C * max(n, 1) if rows else 0)
    # The military advisor's map (0x3600), whose redraw of its tiles
    # (0x00585b20) walks its tile buffer (0x844): here none, which the
    # redraw skips.
    data[MILITARY_MAP:MILITARY_MAP + 4] = d(place(lay, st, bytes(0x848)))
    # And the culture advisor's (0x5c40), the same.
    data[CULTURE_MAP:CULTURE_MAP + 4] = d(place(lay, st, bytes(0x848)))
    # The culture advisor's sprites of its button (0x5c3c, three of 0x2c
    # bytes, their widths and heights at 0x18), which its show gives the
    # button.
    sprites = Sparse(3 * 0x2C)
    for k in range(3):
        sprites[0x2C * k:0x2C * k + 0x2C] = bytes(0x18) + d(0xFD) + d(0x24) + bytes(0xC)
    data[CULTURE_SPRITES:CULTURE_SPRITES + 4] = d(place(lay, st, sprites))
    # The picture that pcx_read's stub gives its art (hall_of_fame.HOF_IMAGE):
    # its width and height (slots 0xd8 and 0xdc), of a size from ART_SIZE.
    from . import gen_overrides, hall_of_fame
    image = table(lay, st, {0xD8: guests["art_size"], 0xDC: guests["art_size"]})
    st.write(hall_of_fame.HOF_IMAGE, d(place(lay, st, d(image) + bytes(0x3C))))
    st.write(gen_overrides.ART_SIZE, d(rng.choice((22, 50, 100, 200))))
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
    # Whether each of its check boxes is checked: the six's, then the three's.
    for k in range(9):
        data[CHECKED + k] = rng.randrange(2)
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
    # Each advisor's count of the words it said, which its advice counts on
    # and sets back to 0 past its last (0x0042ce80): 0 up to that last.
    for k, last in enumerate(WORDS_LAST):
        data[WORDS_SAID + 4 * k:WORDS_SAID + 4 * k + 4] = d(rng.randrange(last + 1))
    return place(lay, st, data)


# The quip's frame's city, below its entry's esp: the hand-written code's
# (advisors.cpp's advisor_quip, city_at), and the original's, whose frame
# is 4 bytes deeper; both hold the same city.
QUIP_CITY = (0x48, 0x4C)


# Lines of a quip's section of its text file, as the game's have them: a
# quip mostly after a '#', which the reading skips, some with the names it
# fills in, and an empty one now and then.
QUIP_LINES = (b"#Our people grow restless.", b"#$LEADER0 sends greetings.", b"#Good news from $CITY0!",
              b"The treasury is full.", b"#", b"")
QUIP_HEADS = (b"#advisor Domestic Angry", b"#advisor Military Happy", b"#advisor Science Sad")


def quip_lines(rng: random.Random, lay, st, places: dict[str, int]) -> None:
    """The section the global text reader's stub reads (gen_overrides.TEXT_LINES):
    its lines and how many, and the reader's line, which prefs_value
    points to in the game."""
    from .gen_overrides import TEXT_LEFT, TEXT_LINE_AT, TEXT_LINES
    lines = [rng.choice(QUIP_HEADS) for _ in range(rng.randrange(4))]
    lines += [rng.choice(QUIP_LINES) for _ in range(rng.randrange(1, 12))]
    data = b"".join(x + b"\0" for x in lines)
    at = lay.place(len(data), 0)
    st.write(at, data)
    st.write(TEXT_LINES, d(at))
    st.write(TEXT_LEFT, d(len(lines)))
    line = lay.place(0x200, 0)
    st.write(line, b"\0")
    st.write(TEXT_LINE_AT, d(line))
    st.write(places["prefs_value"], d(line))


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int], ctx: dict) -> int:
    if base == "advisor-form":
        return form(rng, lay, st, guests, places)
    if base == "advisor-words":
        # The players' military units (player.h, 0x190), which the foreign
        # advisor's words weigh against each other: a game's few to many.
        from . import invariants
        for p in range(32):
            st.write(places["players"] + invariants.PLAYER_SIZE * p + 0x190, d(rng.choice((0, 1, 4, 12, 40, 150))))
        if ctx.get("function") == "foreign_advisor_word":
            # Give the text-reader stub real section lines, so its
            # inlined parsing and condition handling can run.
            quip_lines(rng, lay, st, places)
        return words(rng, lay, st, edge)
    if base == "quip-advisor":
        from . import city_queries
        from .gen_overrides import ESP0
        from .templates import ESP_SHIFT
        q = ctx.get("city-query")
        if q is None:
            raise RuntimeError("a quip-advisor needs a trader-screen before it")
        city = 0 if rng.random() < 0.4 else rng.choice(q["cities"])
        for below in QUIP_CITY:
            st.write(ESP0 - ESP_SHIFT - below, d(city))
        advisor = edge % 6 if edge is not None else rng.randrange(6)
        if advisor == 2 and q["n"]:
            # A scenario's nuclear-weapons wonder, which the military
            # advisor has a quip for (BLDG's wonder flag 0x100).
            building = q["buildings_at"]
            flags = city_queries.unit_queries.read32(st, building + 0xF8)
            st.write(building + 0xF8, d(flags | 0x100))
            flags = city_queries.unit_queries.read32(st, building + 0xF0)
            st.write(building + 0xF0, d(flags & ~8 | 4))
        quip_lines(rng, lay, st, places)
        return advisor
    raise ValueError(base)
