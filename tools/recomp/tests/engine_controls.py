"""Reachable engine geometry and hit-region tables for the overrides suite.

Regions are appended by surface markup and popup layout (0x005fe8d0,
0x00610df0), through region_map_add (0x0060f150). They may overlap; the
last one wins. Queries come from mouse coordinates, on or off a region.
The table's count matches its allocated array, as add/grow leave it.
"""

from __future__ import annotations

import struct

KINDS = {"engine-regions": 8, "engine-region-x": 1, "engine-region-y": 1,
         "engine-rect": 8, "engine-rect-x": 1, "engine-rect-y": 1,
         "engine-output": 2, "engine-rect-output": 2,
         "engine-output-required": 1, "engine-rect-output-required": 1,
         "engine-region-id": 6, "engine-region-detail": 2}
KINDS |= {"engine-scrollbar": 6, "engine-scroll-position": 6,
          "engine-regions-cleared": 8, "engine-regions-adding": 8, "engine-regions-growing": 8, "engine-region-entry": 4, "engine-region-delete-flags": 1}
ORDER = ["engine-regions-cleared", "engine-regions-adding", "engine-regions-growing", "engine-regions", "engine-rect", "engine-region-x", "engine-region-y",
         "engine-rect-x", "engine-rect-y", "engine-output", "engine-rect-output"]
ORDER += ["engine-scrollbar", "engine-scroll-position", "engine-region-entry", "engine-region-delete-flags"]
ORDER += ["engine-output-required", "engine-rect-output-required", "engine-region-id", "engine-region-detail"]
GUESTS = {"engine-scrollbar": (("thiscall0", None),)}


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "engine-region-id":
        ids = (-1, 0, 1, 7, 15, 38)
        return ids[edge if edge is not None else rng.randrange(len(ids))] & 0xffffffff
    if base == "engine-region-detail":
        return edge if edge is not None else rng.randrange(2)
    if base in ("engine-output-required", "engine-rect-output-required"):
        size = 16 if base == "engine-rect-output-required" else 4
        address = lay.place(size, 0)
        st.write(address, rng.randbytes(size))
        return address
    if base == "engine-region-delete-flags":
        return ctx["engine-region-delete-flags"]
    if base == "engine-region-entry":
        flags = 3
        count = 3 if flags & 2 else 1
        block = lay.place(4 + count * 32 if flags & 2 else 32, 0)
        obj = block + 4 if flags & 2 else block
        if flags & 2:
            st.write(block, struct.pack("<I", count))
        for i in range(count):
            text = b"engine tooltip\0"
            tooltip = lay.place(len(text), 0) if rng.randrange(2) else 0
            if tooltip:
                st.write(tooltip, text)
            entry = bytearray(32)
            struct.pack_into("<I", entry, 0, places["region_entry_vtable"])
            struct.pack_into("<4iIII", entry, 4, 10, 20, 30, 40, 0, 1, tooltip)
            st.write(obj + i * 32, entry)
        ctx["engine-region-delete-flags"] = flags
        return obj
    if base == "engine-scrollbar":
        # List boxes set bounds (0, rows-1); preferences set (0,127).
        # Empty and single-row lists also reach reversed/equal bounds.
        which = edge if edge is not None else rng.randrange(6)
        low, high, reversed_ = ((0, 127, 0), (-1, 0, 1), (0, 0, 1),
                                (0, 1, 0), (0, 4, 0), (0, 127, 0))[which]
        vt = lay.place(0x128, 0)
        st.write(vt, bytes(0x128))
        st.write(vt + 0x124, struct.pack("<I", guests["thiscall0"]))
        parent = lay.place(0x574, 0)
        st.write(parent, bytes(0x574))
        st.write(parent, struct.pack("<I", vt))
        obj = lay.place(0x13c0, 0)
        data = bytearray(0x13c0)
        struct.pack_into("<I", data, 0, vt)
        struct.pack_into("<I", data, 0x130, parent)
        struct.pack_into("<6i", data, 0x57c, -1 if which % 2 else 0,
                         low, high, reversed_, rng.randint(low, high), 0)
        struct.pack_into("<i", data, 0x59c, -1)
        struct.pack_into("<i", data, 0x5a0, 1)
        struct.pack_into("<i", data, 0x5c0, (10, 20)[which % 2])
        st.write(obj, data)
        ctx["engine-scroll-bounds"] = low, high
        return obj
    if base == "engine-scroll-position":
        low, high = ctx["engine-scroll-bounds"]
        positions = (low - 1, low, (low + high) // 2, high, high + 1, 0)
        return (positions[edge] if edge is not None else rng.choice(positions)) & 0xffffffff
    cleared = base == "engine-regions-cleared"
    if cleared:
        base = "engine-regions"
    adding = base == "engine-regions-adding"
    if adding:
        base = "engine-regions"
    growing = base == "engine-regions-growing"
    if growing:
        ctx["allocations-hold"] = True
        base = "engine-regions"
    if base == "engine-regions":
        rects = [(10, 20, 30, 40), (50, 60, 70, 80)]
        queries = ((15, 25), (15, 25), (9, 25), (70, 70), (55, 59), (55, 80), (15, 25), (15, 25))
        if edge is not None:
            if edge == 0:
                rects = []
            elif edge == 1:
                rects = rects[:1]
            elif edge == 6:
                rects[1] = (12, 22, 28, 38)
            query = queries[edge]
        else:
            rects = []
            for _ in range(rng.randrange(7)):
                x, y = rng.randrange(-256, 1025), rng.randrange(-256, 769)
                rects.append((x, y, x + rng.randrange(257), y + rng.randrange(257)))
            query = (rng.randrange(-256, 1025), rng.randrange(-256, 769))
            if rects and rng.randrange(2):
                x, y, _, _ = rng.choice(rects)
                query = (x, y)
        if growing and rects:
            while len(rects) < 10:
                i = len(rects)
                rects.append((10 * i, 20, 10 * i + 8, 40))
        block = lay.place(4 + 0x20 * 10, 0) if rects else 0
        entries = block + 4 if block else 0
        if adding and not entries:
            ctx["allocations-hold"] = True
        if entries:
            st.write(block, struct.pack("<I", 10))
            allocated = bytearray(0x20 * 10)
            for i in range(10):
                struct.pack_into("<I", allocated, 0x20 * i, places["region_entry_vtable"])
            st.write(entries, allocated)
        for i, rect in enumerate(rects):
            # Only rectangle, detail and id are read; the constructor's
            # null tooltip is kept, with no dependency on allocator fill.
            entry = bytearray(0x20)
            struct.pack_into("<I", entry, 0, places["region_entry_vtable"])
            struct.pack_into("<4iII", entry, 4, *rect, rng.randrange(2), rng.choice((-1, 0, 1, 7, 15, 38)) & 0xffffffff)
            st.write(entries + 0x20 * i, entry)
        obj = lay.place(0x60, 0)
        data = bytearray(0x60)
        struct.pack_into("<I", data, 0, places["region_map_vtable"])
        struct.pack_into("<ii", data, 4, -1, -1)
        struct.pack_into("<i", data, 0x18, -1)
        struct.pack_into("<I", data, 0x48, 5)
        struct.pack_into("<IiiI", data, 0x50, entries, 10 if rects else 0, len(rects), 1000)
        if cleared:
            struct.pack_into("<I", data, 0x50, 0)
        st.write(obj, data)
        ctx["engine-region-query"] = query
        return obj
    if base in ("engine-region-x", "engine-region-y"):
        return ctx["engine-region-query"][base.endswith("-y")] & 0xffffffff
    if base == "engine-rect":
        rect = (10, 20, 30, 40)
        points = ((15, 25), (9, 25), (30, 25), (15, 19), (15, 40), (10, 20), (29, 39), (15, 25))
        if edge is not None:
            point = points[edge]
            if edge == 7:
                rect = (10, 20, 10, 40)
        else:
            x, y = rng.randrange(-256, 1025), rng.randrange(-256, 769)
            w, h = rng.randrange(257), rng.randrange(257)
            rect = (x, y, x + w, y + h)
            point = rng.choice(((x, y), (x - 1, y), (x + w, y), (x, y - 1), (x, y + h),
                                (x + w // 2, y + h // 2)))
        obj = lay.place(16, 0)
        st.write(obj, struct.pack("<4i", *rect))
        ctx["engine-rect-query"] = point
        return obj
    if base in ("engine-rect-x", "engine-rect-y"):
        return ctx["engine-rect-query"][base.endswith("-y")] & 0xffffffff
    if base in ("engine-output", "engine-rect-output"):
        if edge == 0 or edge is None and rng.randrange(4) == 0:
            return 0
        size = 16 if base == "engine-rect-output" else 4
        obj = lay.place(size, 0)
        st.write(obj, rng.randbytes(size))
        return obj
    raise AssertionError(base)


def _signed(value):
    value &= 0xffffffff
    return value - 0x100000000 if value & 0x80000000 else value


_MOUSE_X = (lambda value: -257 <= _signed(value) <= 1280,
            "captured pointer dispatch at0x605890..0x605e40 forwards translated client coordinates; "
            "window_to_client subtracts the window origin without clipping, including positions outside its rectangle")
_MOUSE_Y = (lambda value: -257 <= _signed(value) <= 1024, _MOUSE_X[1])
REACHED_ARGS = {
    **{(name, where): reason
       for name in ("rect_contains", "region_map_at", "region_map_at_rect")
       for where, reason in (("s0", _MOUSE_X), ("s1", _MOUSE_Y))},
    ("region_map_add", "s0"): (lambda value: value == 0xffffffff or 0 <= value <= 38,
        "surface_render_text_run passes hypertext_count-1 at0x5fed8d/0x5feed9; "
        "LINK increments the counter and adds only below40, while a first DROPLINK may leave count0"),
    ("region_map_add", "s2"): (lambda value: -256 <= _signed(value) <= 1024,
        "surface_render_text_run0x5fed8d/0x5feed9 passes the current text pen x without a clamp; "
        "centered and right-aligned text can start left of its rectangle"),
    ("region_map_add", "s3"): (lambda value: -256 <= _signed(value) <= 768,
        "the text renderer passes its computed pen y at0x5fed8d/0x5feed9; "
        "vertical alignment subtracts text height without clipping the resulting coordinate"),
    ("region_map_add", "s4"): (lambda value: 0 <= value <= 1024,
        "0x5fed8d/0x5feed9 pass the measured text advance, including empty labels, "
        "and city-form0x418ce9 passes right-left from its layout rectangle without a size clamp"),
    ("region_map_add", "s5"): (lambda value: 0 <= value <= 768,
        "0x418ce9 passes bottom-top of the layout rectangle without rejecting an empty rectangle; "
        "the markup calls pass the selected font's computed line height"),
    ("region_map_reset", "s0"): (lambda value: value in (1, 4, 10, 16, 80),
        "0x614ade passes the popup choice count, with no further cap; "
        "popup_show skips the choice control only when its count is zero"),
    ("scroll_bar_set_position", "s0"): (lambda value: -2 <= _signed(value) <= 128,
        "preferences forwards saved music/effects volume to the sliders at0x5882e0; "
        "sound_set_up obtains those signed values from INI without clamping (docs/re/engine-audio.md)"),
    ("scroll_bar_set_range", "s1"): (lambda value: value in (-1, 0, 0xffffffff),
        "list_box_attach/list_box_refresh's scroll_ranges passes rows.count()-1, "
        "including an empty list with its vertical scrollbar;0x62407e also directly passes0/0 "
        "(civ3/ui/list_box.cpp)"),
}
