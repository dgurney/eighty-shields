"""The context menu's states for the overrides suite (civ3/ui/context_menu_items.cpp,
docs/re/engine-controls.md, "The context menu").

- menu-object: a menu (ecx) as its constructor and its adds leave it: the
  form's part of random bytes but its vtable, its items in use from the
  first slot on (add_item fills slot `count`, add_separator the next), each
  with its text and what follows its '|' (copies of the heap), a distinct
  id, its flags (shown, disabled, a separator's, checked, with an icon) and
  its icon and colour; the free slots as the constructor (all zero but the
  id -1) or a clear (its icon, colour and key left) leaves them; its counts,
  sizes, chosen item, owner and hook, its icons' scale (1, which only the
  constructor sets) and its drawing hooks;
- menu-memory: the memory a menu is constructed in;
- menu-id: an id of the menu's items, the first's or last's, or one no
  item has (also -1, which a free slot has);
- menu-index: an index of the menu's slots in use, -1 or one past them;
- menu-icon: an icon's sprite (its size before cutting at +0x10 and
  +0x14), or none;
- menu-color: a colour of add_item_and_set_color's callers;
- menu-owner: the window a menu is made for, or none;
- menu-delete-flags: a deleting destructor's flags (bit 0: free it);
- menu-window: a window whose modal loop ends (its slot 0x114) and that
  closes (window_close, a stub);
- menu-surface: a menu-object's surface part (+0x274);
- menu-slot: a slot of the menu, any (measure measures each) or one in use;
- menu-measure-text: a text as add_item gives measure it;
- menu-item-text: a text as add_item_and_set_color's callers give it;
- menu-font, menu-default-font: font_14 (none before the first menu is
  made) and default_font, fonts of jgl;
- check-box-images: check_box_images, the three check box sprites: the
  engine's (engine_check_box_sprites, cut from jackal.pcx at start-up as
  32 by 32 pictures, or never cut where jgl is absent), or the front end's
  of 16 by 16 (check_box_sprites, 0x00b3e858), which it points them to.
"""

from __future__ import annotations

import struct

from .state import Sparse

M32 = 0xFFFFFFFF
SIZE = 0x21B4
ITEMS, ITEM, CAPACITY = 0x578, 0x1C, 0x100
USED, DISABLED, SEPARATOR, CHECKED, ICON = 0x1, 0x2, 0x4, 0x8, 0x10
# The menus' edge states: their slots in use, whether a free slot follows
# (none where all 256 are in use), and whether the free slots are as a clear
# leaves them (their icons and colours stale).
EDGES = ((0, False), (1, False), (5, True), (255, True), (256, False), (3, True))
TEXTS = (b"Plain", b"Save", b"Exit", b"Open file", b"x", b"")
AFTERS = (b"Ctrl+S", b"Alt+Q", b"F1", b"")
# add_item_and_set_color's callers (the main screen's unit menu,
# 0x004e8850) push their items' marks, 0 or 1 (the draw's other colours).
COLORS = (0, 1)

KINDS = {"menu-object": len(EDGES), "menu-surface": len(EDGES), "menu-memory": 1, "menu-slot": 3,
         "menu-measure-text": 5, "menu-item-text": 5, "menu-font": 2, "menu-default-font": 1, "menu-id": 4, "menu-index": 4, "menu-icon": 3,
         "menu-color": len(COLORS), "menu-owner": 2, "menu-delete-flags": 2, "menu-window": 1,
         "check-box-images": 3}
ORDER = list(KINDS)
GUESTS = {"menu-object": (("thiscall0", None),), "menu-surface": (("thiscall0", None),),
          "menu-window": (("thiscall0", None),)}
from . import engine_fonts as _fonts
GUESTS["menu-font"] = GUESTS["menu-default-font"] = _fonts.GUESTS["engine-font"]
# add_item's texts as measure gets them, their '|' put back: plain, with
# what follows a '|', with the '&' of their key, and a lone '|'.
MEASURED = (b"Plain", b"Save|Ctrl+S", b"Ex&it|Alt+Q", b"|after", b"bar|")


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def heap_string(lay, st, s: bytes) -> int:
    a = lay.place(len(s) + 1, 0)
    st.write(a, s + b"\0")
    return a


def icon(rng, lay, st) -> int:
    """A sprite as an icon of an item: its size before cutting (+0x10,
    +0x14) and as cut (+0x18, +0x1c), the pictures of the advisors' and the
    map's menus being small."""
    w, h = rng.randrange(8, 49), rng.randrange(8, 49)
    a = lay.place(0x2C, 0)
    st.write(a + 0x10, d(w) + d(h) + d(w) + d(h))
    return a


def menu(rng, lay, st, edge, guests, ctx) -> int:
    used, stale = EDGES[edge] if edge is not None else (rng.choice((0, 1, 2, 3, 8, 40)), rng.random() < 0.5)
    a = lay.place(SIZE, 0)
    obj = Sparse(SIZE)
    vt = lay.place(0x118, 0)
    table = Sparse(0x118)
    for slot in (0x10, 0x114):
        table[slot:slot + 4] = d(guests["thiscall0"])
    st.write(vt, table)
    obj[0:4] = d(vt)
    ids = []
    rows = 0
    # Pools of the items' texts and icons: the data region holds no 256 of
    # each, and the functions only read them (the stubs of free log what
    # they free).
    texts = [heap_string(lay, st, t) for t in TEXTS]
    afters = [heap_string(lay, st, t) for t in AFTERS]
    icons = [icon(rng, lay, st) for _ in range(3)]
    for k in range(CAPACITY):
        at = ITEMS + ITEM * k
        if k < used:
            item_id = k + 1 if rng.random() < 0.7 else rng.randrange(0x100, 0x10000)
            while item_id in ids:
                item_id += 1
            ids.append(item_id)
            if rng.random() < 0.15:
                # A separator: add_separator gives it no text.
                flags = USED | SEPARATOR
                text = after = key = sprite = 0
                color = 0
            else:
                flags = USED
                if rng.random() < 0.2:
                    flags = 0           # hidden by context_menu_hide
                if rng.random() < 0.2:
                    flags |= DISABLED
                if rng.random() < 0.3:
                    flags |= CHECKED
                text = rng.choice(texts)
                after = rng.choice(afters) if rng.random() < 0.4 else 0
                key = text if rng.random() < 0.5 else 0
                sprite = 0
                if rng.random() < 0.3:
                    flags |= ICON
                    sprite = rng.choice(icons)
                color = rng.choice(COLORS)
            rows += flags & USED
            item = d(text) + d(after) + d(item_id) + d(flags) + d(key) + d(sprite) + d(color)
        else:
            sprite = rng.choice(icons) if stale and rng.random() < 0.2 else 0
            item = d(0) + d(0) + d(M32) + d(0) + d(0) + d(sprite) + d(rng.choice(COLORS) if stale else 0)
        obj[at:at + ITEM] = item
    ctx["menu-ids"] = ids
    ctx["menu-used"] = used
    obj[0x2178:0x2184] = d(0) + d(rng.choice((0, 1))) + d(0 if rng.random() < 0.6 else guests["thiscall0"])
    obj[0x2184:0x2188] = d(used)
    obj[0x2188:0x218C] = d(rng.choice((0, 1, 40, 41, 300)))
    obj[0x218C:0x2190] = d(rng.choice((0, 8, 20)))
    obj[0x2190:0x2194] = d(rng.choice((-1, rng.randrange(used))) if used else -1)
    obj[0x2194:0x2198] = d(rows)
    obj[0x2198:0x219C] = d(0 if rng.random() < 0.4 else lay.place(0x274, 0))
    obj[0x219C:0x21A0] = bytes((rng.choice((0, 1)), 0, 0, 0))
    obj[0x21A0:0x21AC] = d(1) + d(1) + d(1)
    obj[0x21AC:0x21B4] = d(0) + d(0)
    st.write(a, obj)
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "menu-object":
        return menu(rng, lay, st, edge, guests, ctx)
    if base == "menu-surface":
        # The menu's surface part, whose vtable's deleting destructor
        # (0x0061b780) is called with it.
        return menu(rng, lay, st, edge, guests, ctx) + 0x274
    if base == "menu-slot":
        # measure's slots, every one of them in turn, and the slots of the
        # items that check and set_state found.
        used = ctx["menu-used"]
        e = edge if edge is not None else rng.randrange(3)
        if e == 0 or not used:
            return rng.randrange(CAPACITY) if e != 2 else CAPACITY - 1
        return rng.randrange(used) if e == 1 else used - 1
    if base == "menu-item-text":
        # add_item_and_set_color's callers (0x004e8850) pass temp_str, an
        # item's name and the count after it, never null.
        return heap_string(lay, st, (b"Settler (3)", b"Worker", b"Ex&it|Alt+Q", b"Warrior (12)", b"a")[edge]
                           if edge is not None else rng.choice((b"Settler (3)", b"Worker", b"Warrior (12)")))
    if base == "menu-measure-text":
        return heap_string(lay, st, MEASURED[edge] if edge is not None else rng.choice(MEASURED))
    if base == "menu-default-font":
        # default_font: the font the engine's start-up makes.
        from . import engine_fonts
        return engine_fonts.font(rng, lay, st, guests)
    if base == "menu-font":
        # font_14: none before the first menu is made, the default font's
        # after (context_menu_create, measure).
        from . import engine_fonts
        e = edge if edge is not None else rng.randrange(4)
        return 0 if e == 0 else engine_fonts.font(rng, lay, st, guests)
    if base == "menu-memory":
        a = lay.place(SIZE, 0)
        st.write(a, rng.randbytes(SIZE))
        return a
    if base == "menu-id":
        ids = ctx["menu-ids"]
        e = edge if edge is not None else rng.randrange(4)
        if e < 2 and ids:
            return ids[0 if e == 0 else -1] & M32
        if e == 3:
            return M32
        missing = 1
        while missing in ids:
            missing += 1
        return missing
    if base == "menu-index":
        used = ctx["menu-used"]
        e = edge if edge is not None else rng.randrange(4)
        if e == 0 and used:
            return rng.randrange(used)
        if e == 1 and used:
            return used - 1
        return (M32 if e == 2 else used) & M32
    if base == "menu-icon":
        e = edge if edge is not None else rng.randrange(3)
        return 0 if e == 0 else icon(rng, lay, st)
    if base == "menu-color":
        return COLORS[edge] if edge is not None else rng.choice(COLORS)
    if base == "menu-owner":
        e = edge if edge is not None else rng.randrange(2)
        return 0 if e == 0 else lay.place(0x274, 0)
    if base == "menu-delete-flags":
        return edge if edge is not None else rng.randrange(2)
    if base == "menu-window":
        a = lay.place(0x274, 0)
        vt = lay.place(0x118, 0)
        st.write(vt + 0x114, d(guests["thiscall0"]))
        st.write(a, d(vt))
        return a
    if base == "check-box-images":
        size = (0x20, 0, 0x10)[edge] if edge is not None else rng.choice((0x20, 0x20, 0x10, 0))
        data = Sparse(12)
        for k in range(3):
            a = lay.place(0x2C, 0)
            st.write(a + 0x10, d(size) * 4)
            data[4 * k:4 * k + 4] = d(a)
        return data
    raise AssertionError(base)
