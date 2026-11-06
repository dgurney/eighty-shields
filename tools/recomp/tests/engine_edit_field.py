"""The edit field's and the text field group's states for the overrides
suite (civ3/ui/edit_field.cpp, docs/re/engine-controls.md, "The edit
field" and "The text field group").

- edit-field: an edit field (0x19a4 bytes) as its creation and its text's
  setter leave it: its vtable's redraw, its buffer of its limit and a byte
  (or none, before its creation gives it one), a text that fits, its
  caret's blink and the first line it shows;
- edit-field-limit: the limits the game's callers give (the screens'
  names, 0x1f and 0x3f, a save's name, the leader's), or the field's own;
- edit-field-offset, edit-field-lines, edit-field-line-count: an offset
  into the field's text and the starts of its lines, as its wrap gives
  them (pointers into its text, the first its start), and their count;
- text-field-group: the group of up to ten labelled fields that a popup's
  script gives (its parts, labels and limits), and an index of one of them.
"""

from __future__ import annotations

import struct

from .state import Sparse

M32 = 0xFFFFFFFF
SIZE = 0x19A4
GROUP_SIZE = 0x88
LIMITS = (0x1F, 0x3F, 1, 8, 0x104)
WORDS = b"Leonardo da Vinci of the Roman Empire, a name the player typed "

KINDS = {"edit-field": 6, "edit-field-limit": 6, "edit-field-offset": 3, "edit-field-lines": 1,
         "edit-field-line-count": 1, "text-field-group": 4, "text-field-group-index": 3}
ORDER = list(KINDS)
GUESTS = {k: (("thiscall0", None),) for k in KINDS}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def edit_field(rng, lay, st, edge, guests, ctx) -> int:
    from .ui import vtable_of
    a = lay.place(SIZE, 0)
    obj = Sparse(SIZE)
    obj[0:4] = d(vtable_of(lay, st, {0x124: "thiscall0"}, guests))
    e = edge if edge is not None else rng.randrange(6)
    limit = LIMITS[e % len(LIMITS)] if edge is not None else rng.choice(LIMITS)
    buffer, n = 0, 0
    if e != 5:
        buffer = lay.place(limit + 1, 0)
        n = (0, limit, 1)[e % 3] if edge is not None else rng.randrange(limit + 1)
        text = (WORDS * 5)[:n]
        # What follows the text is what earlier, longer texts left.
        st.write(buffer, text + b"\0" + rng.randbytes(limit - n))
    obj[0x1934:0x1938] = d(buffer)
    obj[0x193C:0x1940] = d(limit)
    obj[0x1970:0x1974] = d(rng.randrange(2))
    st.write(a, obj)
    ctx["edit-field"] = (a, buffer, n, limit)
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "edit-field":
        return edit_field(rng, lay, st, edge, guests, ctx)
    if base == "edit-field-limit":
        own = ctx["edit-field"][3]
        choices = (own, 0x1F, 0x3F, 1, 0x104, max(own - 1, 1))
        return choices[edge] if edge is not None else rng.choice(choices)
    if base == "edit-field-offset":
        n = ctx["edit-field"][2]
        e = edge if edge is not None else rng.randrange(3)
        return (0, n, rng.randrange(n + 1))[e]
    if base == "edit-field-lines":
        a, buffer, n, _ = ctx["edit-field"]
        starts = sorted({0} | {rng.randrange(n + 1) for _ in range(rng.randrange(4))}) if buffer else [0]
        at = lay.place(4 * len(starts), 0)
        st.write(at, b"".join(d(buffer + s) for s in starts))
        ctx["edit-field-line-count"] = len(starts)
        # The first line it shows, one of them.
        st.write(a + 0xB00, d(rng.randrange(len(starts))))
        return at
    if base == "edit-field-line-count":
        return ctx["edit-field-line-count"]
    if base == "text-field-group":
        a = lay.place(GROUP_SIZE, 0)
        obj = Sparse(GROUP_SIZE)
        # Its fields are made all at once (0x0061f610), after its labels
        # are given; a made group's fields are placed up to their text
        # alone (the accessor reads nothing else), at most four for room.
        made = edge in (1, 3) if edge is not None else rng.random() < 0.5
        count = (0, 1, 10, 4)[edge] if edge is not None else rng.randrange(5 if made else 11)
        for k in range(10):
            part = 0
            if k < count and made:
                part = lay.place(0x1938, 0)
                text = 0
                if rng.random() < 0.9:
                    text = lay.place(0x20, 0)
                    st.write(text, WORDS[:rng.randrange(0x1F)] + b"\0")
                st.write(part + 0x1934, d(text))
            obj[4 + 4 * k:8 + 4 * k] = d(part)
            label = 0
            if k < count and rng.random() < 0.8:
                label = lay.place(0x10, 0)
                st.write(label, b"Name:\0")
            obj[0x2C + 4 * k:0x30 + 4 * k] = d(label)
            obj[0x54 + 4 * k:0x58 + 4 * k] = d(rng.choice((10, 0x1F)))
        st.write(a, obj)
        ctx["text-field-group-count"] = count
        return a
    if base == "text-field-group-index":
        count = max(ctx["text-field-group-count"], 1)
        e = edge if edge is not None else rng.randrange(3)
        return (0, count - 1, rng.randrange(count))[e]
    raise AssertionError(base)
