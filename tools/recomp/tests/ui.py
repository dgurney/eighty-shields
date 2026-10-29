"""The interface's objects, for the overrides suite's states (gen_overrides.py;
civ3/ui/, docs/re/interface.md): popups with their text's list and their
list of choices.

Kinds (README.md, "overrides"):

- popup-texts: a popup (ecx) of random bytes, as far as its text's list
  (0x1448 bytes), whose list (at 0x1418) is a name list as its constructor
  leaves it, empty or with a few lines, as the scenario list's are
  (scenario_list.constructed, nodes), with the name lists' vtable of
  copies (the global name_list_vtable's slist-vtable);
- popup-choices: a popup's list of choices (popup_choices, ecx): random
  bytes, its vbtable, whose third entry gives its virtual base inside it,
  and its kind at 0x204: each kind that popup_add_choice tells apart and a
  few that it takes none of;
- popup-object: a popup (ecx) of random bytes, as its constructor finds
  the memory, whose list of choices has a vbtable as popup-choices', which
  the members' constructors (stubs) would have set;
- context-menu: a context menu (ecx) of random bytes but its vtable (its
  modal loop menu_run, which chooses an item from the queue, and its
  release of the input), its jgl surface (none now and then) with its
  width and height from the queue, its style, parent and owner, null or
  not, and its items: none, a few, all but one or all of its 256 slots
  used, each with a short text, a distinct id and its flags, the rest free
  (an id of -1) but in an edge state where none is, its counts, sizes and
  whether it is to be laid out anew;
- popup-show: a popup (ecx) as it is shown: random bytes but its vtable
  (callbacks at the slots popup_show calls), its OK and Cancel buttons'
  vtables, its jgl surface, its frame (itself, or a form with its jgl
  surface, style and rectangle), its choices' buttons of an earlier
  showing (with vtables of callbacks), its fonts and its buttons' (the font
  table's, font), its owner (none, or an object whose modal loop is a
  callback), its flags, its picture and the OK and Cancel buttons' (none,
  or sprites with their sizes, all three or some), its texts and
  tooltips (none, or strings of the heap), its choices' list (its kind, the
  counts of its lines and buttons, its two virtual bases, the first's
  vtable a callback's), the hook of its choices (none, or a callback), and
  its list of the choices' buttons' names (none to three, scenario_list's);
- game-popup: the game's popup form (ecx): random bytes but its vtable's
  slot 0x184 (a callback), its flags (not now or not), its texts' list
  (none to three lines, scenario_list's), its choices' list's first base
  inside it, whether it has an advisor and is centred, its advisor (0 to
  5, or 6 for none) and mood (0 to 3), and its head's vtable's slots 4
  and 0x128 (callbacks);
- button-tooltip: a button (ecx) of random bytes but its tooltip, none or
  a string of the heap, which the setter frees;
- ui-font (a global): a font of the font table, as the start-up sets
  the globals that hold one;
- menu-text: an item's text, written to, with or without a '|' and an '&'
  (before a space, another '&' or a letter, its key), or none.
"""

from __future__ import annotations

import random
import struct

from . import scenario_list

M32 = 0xFFFFFFFF
POPUP_SIZE = 0x2134
TEXTS = 0x1418
CHOICES = 0x1468
CHOICES_SIZE = 0x880
# The kinds of the choices' list: its list box (2), the four of text lines,
# and others, which take no choice.
CHOICE_KINDS = (2, 1, 4, 8, 16, 0, 3, 17, 0x80000001)

MENU_SIZE = 0x21A0
MENU_ITEMS, MENU_ITEM_SIZE, MENU_CAPACITY = 0x578, 0x1C, 0x100
# The menus' edge states: their used slots, and whether a slot has the id
# -1, which a separator needs.
MENU_EDGES = ((0, True), (1, True), (5, True), (255, True), (256, True), (3, False))
MENU_TEXTS = (b"Plain", b"&File", b"Save|Ctrl+S", b"a&&b", b"x& y", b"|after", b"bar|", b"Ex&it|Alt+Q", b"&")

# The flags of a shown popup's edge states: none, quiet, a Cancel button,
# hidden, no OK, its buttons hidden, not now, without its hook, and a mix.
SHOW_FLAGS = (0, 0x8000, 0x40, 0x100, 0x10000, 0x80000, 0x4000, 0x400040, 0x1A00840)
# Its vtable's slots that popup_show calls, with the callbacks' arguments.
SHOW_SLOTS = {0x4: "thiscall1", 0x8: "thiscall0", 0x58: "thiscall0", 0x110: "thiscall3", 0x124: "thiscall0",
              0x170: "thiscall0", 0x174: "thiscall0", 0x184: "thiscall0_ok", 0x18C: "thiscall0", 0x190: "thiscall0",
              0x198: "thiscall3", 0x19C: "thiscall0"}

KINDS = {"popup-texts": 3, "popup-choices": len(CHOICE_KINDS), "popup-object": 1, "context-menu": len(MENU_EDGES),
         "menu-text": len(MENU_TEXTS) + 1, "popup-show": len(SHOW_FLAGS), "ui-font": 1,
         "button-tooltip": 2, "game-popup": 4}
ORDER = ["popup-texts", "popup-choices", "popup-object", "context-menu", "menu-text", "popup-show", "ui-font", "button-tooltip", "game-popup"]
GUESTS = {"context-menu": (("menu_run", None), ("thiscall0", None)),
          "game-popup": (("thiscall0", None), ("thiscall1", None)),
          "popup-show": (("thiscall0", None), ("thiscall0_ok", None), ("thiscall1", None), ("thiscall3", None),
                         ("cdecl2", None))}
# The kinds whose lists the name lists' copies are in.
COPYING = {"popup-texts"}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def vbtable(rng: random.Random, lay, st, size: int) -> int:
    """A vbtable of a class with its vbtable at +4 and a virtual base inside
    its `size` bytes: its third entry, the one the code reads, the base's
    offset from the vbtable's place."""
    base = rng.randrange(0x40, size - 0x40, 4)
    t = lay.place(12, 0)
    st.write(t, d(0) + d(rng.getrandbits(32)) + d(base - 4))
    return t


def texts(rng: random.Random, lay, st, places: dict[str, int], edge: int | None) -> int:
    obj = bytearray(rng.randbytes(TEXTS + scenario_list.LIST_SIZE))
    b = scenario_list.constructed(rng, places)
    n = [0, 1, 3][edge] if edge is not None else rng.choice((0, 1, 2, 3, 4))
    names = [bytes(rng.choice(b"abcXYZ ^") for _ in range(rng.randrange(1, 9))) for _ in range(n)]
    scenario_list.nodes(rng, lay, st, places, [(k, name, 0) for k, name in enumerate(names)], b)
    obj[TEXTS:TEXTS + scenario_list.LIST_SIZE] = b
    a = lay.place(len(obj), 0)
    st.write(a, bytes(obj))
    return a


def choices(rng: random.Random, lay, st, edge: int | None) -> int:
    size = 0x220
    a = lay.place(size, 0)
    obj = bytearray(rng.randbytes(size))
    obj[4:8] = d(vbtable(rng, lay, st, size))
    kind = CHOICE_KINDS[edge] if edge is not None else rng.choice(CHOICE_KINDS)
    obj[0x204:0x208] = d(kind)
    st.write(a, bytes(obj))
    return a


def popup(rng: random.Random, lay, st) -> int:
    a = lay.place(POPUP_SIZE, 0)
    obj = bytearray(rng.randbytes(POPUP_SIZE))
    obj[CHOICES + 4:CHOICES + 8] = d(vbtable(rng, lay, st, CHOICES_SIZE))
    st.write(a, bytes(obj))
    return a


def menu(rng: random.Random, lay, st, edge: int | None, guests: dict[str, int]) -> int:
    used, free = MENU_EDGES[edge] if edge is not None else (rng.choice((0, 1, 2, 3, 8, 40)), rng.random() < 0.95)
    a = lay.place(MENU_SIZE, 0)
    obj = bytearray(rng.randbytes(MENU_SIZE))
    vtable = lay.place(0x114, 0)
    st.write(vtable, b"".join(d(guests["menu_run"] if 4 * k == 0x110 else guests["thiscall0"] if 4 * k == 0x10
                                else rng.getrandbits(32)) for k in range(0x114 // 4)))
    obj[0:4] = d(vtable)
    surface = 0
    if rng.random() < 0.9:
        sv = lay.place(0xE0, 0)
        st.write(sv, b"".join(d(guests["thiscall0"] if 4 * k in (0xD8, 0xDC) else rng.getrandbits(32))
                              for k in range(0xE0 // 4)))
        surface = lay.place(8, 0)
        st.write(surface, d(sv) + d(rng.getrandbits(32)))
    obj[0x278:0x27C] = d(surface)
    obj[0x130:0x134] = d(0 if rng.random() < 0.5 else rng.getrandbits(32) | 1)
    obj[0x574:0x578] = d(rng.choice((0, 2, 0xFFFFFFFD, 0xFFFFFFFF)))
    texts = [lay.place(8, 0) for _ in range(min(used, 8))]
    for t in texts:
        st.write(t, bytes(rng.choice(b"abcXYZ") for _ in range(7)) + b"\0")
    for k in range(MENU_CAPACITY):
        at = MENU_ITEMS + MENU_ITEM_SIZE * k
        if k < used:
            item = d(texts[k % len(texts)]) + d(rng.choice((0, rng.getrandbits(32)))) + d(k + 1) \
                + d(rng.choice((1, 3, 5, 7))) + rng.randbytes(12)
        else:
            item = d(0) + rng.randbytes(4) + d(-1 if free and (k == used or rng.random() < 0.9) else k + 0x1000) \
                + rng.randbytes(16)
        obj[at:at + MENU_ITEM_SIZE] = item
    obj[0x2184:0x2188] = d(used)
    obj[0x2188:0x218C] = d(rng.choice((0, 1, 40, 41, 300)))
    obj[0x218C:0x2190] = d(rng.choice((0, 8, 20)))
    obj[0x2194:0x2198] = d(rng.choice((used, 0, used + 1)))
    obj[0x2198:0x219C] = d(0 if rng.random() < 0.4 else rng.getrandbits(32) | 1)
    obj[0x219C] = rng.choice((0, 1))
    st.write(a, bytes(obj))
    return a


def menu_text(rng: random.Random, lay, st, edge: int | None) -> int:
    e = edge if edge is not None else rng.randrange(len(MENU_TEXTS) + 1)
    if e == len(MENU_TEXTS):
        return 0
    s = MENU_TEXTS[e]
    a = lay.place(len(s) + 1, rng.randrange(4))
    st.write(a, s + b"\0")
    return a


def vtable_of(rng: random.Random, lay, st, slots: dict[int, str], guests: dict[str, int]) -> int:
    """A vtable whose `slots` are those callbacks, random words elsewhere."""
    n = max(slots) // 4 + 1
    t = lay.place(4 * n, 0)
    st.write(t, b"".join(d(guests[slots[4 * k]] if 4 * k in slots else rng.getrandbits(32)) for k in range(n)))
    return t


def font(rng: random.Random, lay, st) -> int:
    """A font of the font table (font_table_get), as far as the interface
    reads it: its jgl font at +4 (a font object of 0x24 bytes, docs/re/jgl.md,
    2.7, which jgl clears where it destroys one, so none now and then), and
    the metrics jgl writes into it, the ascent at +8, the height at +0xc and
    the descent at +0x10 (the line height the ascent and descent, or the
    height where the ascent is negative)."""
    jgl_font = lay.place(0x24, 0)
    st.write(jgl_font, rng.randbytes(0x24))
    ascent = rng.choice((rng.randrange(6, 34), -1))
    a = lay.place(0x14, 0)
    st.write(a, d(rng.getrandbits(32)) + d(jgl_font if rng.random() < 0.9 else 0) + d(ascent)
             + d(rng.randrange(6, 43)) + d(rng.randrange(1, 9)))
    return a


def sprite(rng: random.Random, lay, st) -> int:
    """A sprite, a picture of a popup or a button, as far as the interface
    reads it: its width at +0x18 and its height at +0x1c."""
    a = lay.place(0x20, 0)
    st.write(a, rng.randbytes(0x18) + d(rng.randrange(1, 200)) + d(rng.randrange(1, 100)))
    return a


def maybe(rng: random.Random, chance: float, make) -> int:
    """None, or what `make` makes."""
    return make() if rng.random() < chance else 0


def show(rng: random.Random, lay, st, edge: int | None, places: dict[str, int], guests: dict[str, int]) -> int:
    a = lay.place(POPUP_SIZE, 0)
    obj = bytearray(rng.randbytes(POPUP_SIZE))
    obj[0:4] = d(vtable_of(rng, lay, st, SHOW_SLOTS, guests))
    button_slots = {0x4: "thiscall1", 0x8: "thiscall0", 0x124: "thiscall0", 0x170: "thiscall0"}
    for at in (0x5DC, 0xCB0):
        obj[at:at + 4] = d(vtable_of(rng, lay, st, button_slots, guests))
        obj[at + 0x130:at + 0x134] = d(rng.choice((0, rng.getrandbits(32) | 1)))
    def jgl_surface() -> int:
        sv = vtable_of(rng, lay, st, {0xD8: "thiscall0", 0xDC: "thiscall0"}, guests)
        surface = lay.place(8, 0)
        st.write(surface, d(sv) + d(0))
        return surface if rng.random() < 0.9 else 0

    obj[0x278:0x27C] = d(jgl_surface())
    obj[0x0A0:0x0A4] = d(rng.choice((0, 2, rng.getrandbits(32))))
    if rng.random() < 0.3:
        owner = lay.place(0x20, 0)
        st.write(owner, d(vtable_of(rng, lay, st, {0x110: "thiscall3"}, guests)) + rng.randbytes(0x1C))
    else:
        owner = 0
    obj[0x590:0x594] = d(owner)
    # Its frame: itself, or another form it is drawn in, with its jgl
    # surface, style and rectangle.
    if rng.random() < 0.85:
        frame = a
    else:
        frame = lay.place(0x274 + 0x2B8, 0)
        f = bytearray(rng.randbytes(0x274 + 0x2B8))
        f[0x278:0x27C] = d(jgl_surface())
        f[0x0A0:0x0A4] = d(rng.choice((0, 2)))
        st.write(frame, bytes(f))
    obj[0x5BC:0x5C0] = d(frame)
    # The buttons of its choices of an earlier showing, which a showing
    # that makes none draws: buttons whose vtables' slots are callbacks.
    for k in range(8):
        btn = lay.place(0x10, 0)
        st.write(btn, d(vtable_of(rng, lay, st, {0x4: "thiscall1", 0x8: "thiscall0"}, guests)) + rng.randbytes(12))
        obj[0x1388 + 4 * k:0x138C + 4 * k] = d(btn)
    obj[0x5C8:0x5CC] = d(0)
    flags = SHOW_FLAGS[edge] if edge is not None else rng.getrandbits(32) & rng.choice((0x1FF0FFF, 0x4140, 0))
    obj[0x1F80:0x1F84] = d(flags)
    obj[0x13D4:0x13D8] = d(maybe(rng, 0.3, lambda: sprite(rng, lay, st)))
    for at in (0x2090, 0x209C):
        whole = rng.random() < 0.3
        for k in range(3):
            obj[at + 4 * k:at + 4 * k + 4] = d(maybe(rng, 1.0 if whole else 0.2, lambda: sprite(rng, lay, st)))
    for at in (0x2120, 0x2124, 0x2128, 0x212C):
        text = 0
        if rng.random() < 0.3:
            text = lay.place(6, 0)
            st.write(text, b"Abcde\0")
        obj[at:at + 4] = d(text)
    # Its fonts and its buttons', as the start-up sets them: the font
    # table's, the first of each always (surface_set_font takes none for an
    # error), the others now and then none.
    for at in (0x1FE8, 0x1FEC, 0x1FF0, 0x1FF4, 0x2044, 0x2048, 0x204C):
        first = at in (0x1FE8, 0x2044)
        obj[at:at + 4] = d(maybe(rng, 1.0 if first else 0.8, lambda: font(rng, lay, st)))
    for at in range(0x1F88, 0x1FD0, 4):
        obj[at:at + 4] = d(rng.choice((0, 1, 2, 30, -5)))
    obj[0x1FD0:0x1FD4] = d(rng.choice((0x1000, -40, 0, 70)))
    obj[0x1FD4:0x1FD8] = d(rng.choice((0x1000, -40, 0, 70)))
    obj[0x1464:0x1468] = d(rng.choice((-1, 0, 3)))
    # The choices' list: its kind, and its bases, the first with a vtable
    # whose slot 4 is a callback, the second with its lines' count.
    obj[0x1468 + 0x204:0x1468 + 0x208] = d(rng.choice(CHOICE_KINDS + (-1,)))
    t = lay.place(12, 0)
    first, second = 0x600, 0x700
    st.write(t, d(0) + d(first - 4) + d(second - 4))
    obj[0x146C:0x1470] = d(t)
    obj[0x1468 + first:0x1468 + first + 4] = d(vtable_of(rng, lay, st, {0x4: "thiscall1"}, guests))
    obj[0x1468 + second + 0xD0:0x1468 + second + 0xD4] = d(rng.choice((0, 1, 3)))
    obj[0x1468 + 0xA0 + 0x88:0x1468 + 0xA0 + 0x8C] = d(rng.choice((0, 1, 2)))
    obj[0x1F18:0x1F1C] = d(guests["cdecl2"] if rng.random() < 0.5 else 0)
    b = scenario_list.constructed(rng, places)
    n = rng.choice((0, 0, 1, 2, 3))
    scenario_list.nodes(rng, lay, st, places, [(k, b"Choice", 0) for k in range(n)], b)
    obj[0x13E8:0x13E8 + scenario_list.LIST_SIZE] = b
    st.write(a, bytes(obj))
    return a


def game_popup(rng: random.Random, lay, st, edge: int | None, places: dict[str, int], guests: dict[str, int]) -> int:
    a = lay.place(0x26B4, 0)
    obj = bytearray(rng.randbytes(0x26B4))
    obj[0:4] = d(vtable_of(rng, lay, st, {0x184: "thiscall0"}, guests))
    # The edge states: not now, or with an advisor, centred, or neither.
    e = edge if edge is not None else rng.randrange(4)
    obj[0x1F80:0x1F84] = d((0x4000 if e == 0 else 0) | rng.getrandbits(32) & 0x00FF3FFF)
    b = scenario_list.constructed(rng, places)
    n = rng.choice((0, 1, 2, 3))
    scenario_list.nodes(rng, lay, st, places, [(k, b"Line of text", 0) for k in range(n)], b)
    obj[0x1418:0x1418 + scenario_list.LIST_SIZE] = b
    t = lay.place(12, 0)
    st.write(t, d(0) + d(0x200 - 4) + d(0x300 - 4))
    obj[0x146C:0x1470] = d(t)
    obj[0x2134] = 1 if e == 1 else 0 if e else rng.randrange(2)
    obj[0x2135] = 1 if e == 2 else 0 if e else rng.randrange(2)
    obj[0x2138:0x213C] = d(vtable_of(rng, lay, st, {0x4: "thiscall1", 0x128: "thiscall0"}, guests))
    obj[0x26AC:0x26B0] = d(rng.randrange(7))
    obj[0x26B0:0x26B4] = d(rng.randrange(4))
    st.write(a, bytes(obj))
    return a


def value(rng: random.Random, lay, st, base: str, edge: int | None, places: dict[str, int],
          guests: dict[str, int]) -> int:
    """A value of one of KINDS."""
    if base == "popup-texts":
        return texts(rng, lay, st, places, edge)
    if base == "popup-choices":
        return choices(rng, lay, st, edge)
    if base == "popup-object":
        return popup(rng, lay, st)
    if base == "context-menu":
        return menu(rng, lay, st, edge, guests)
    if base == "menu-text":
        return menu_text(rng, lay, st, edge)
    if base == "popup-show":
        return show(rng, lay, st, edge, places, guests)
    if base == "ui-font":
        return font(rng, lay, st)
    if base == "game-popup":
        return game_popup(rng, lay, st, edge, places, guests)
    if base == "button-tooltip":
        a = lay.place(0x6D4, 0)
        obj = bytearray(rng.randbytes(0x6D4))
        tip = 0
        if (edge if edge is not None else rng.randrange(2)):
            tip = lay.place(8, 0)
            st.write(tip, b"Tooltip\0")
        obj[0x5F8:0x5FC] = d(tip)
        st.write(a, bytes(obj))
        return a
    raise RuntimeError(base)
