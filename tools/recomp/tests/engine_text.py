"""Script substitutions in states made by the engine's parameter setters.

The syntax is file input: the text reader accepts custom script sections
without validating tokens. These cases include every token and selector,
invalid token indices that return an error, French elision, and dropdowns
whose selected choice exists. Each parameter buffer starts as loader zeros
and receives a short setter's text; the complete buffers are initialized
because parameter save/restore copies them whole.
"""

from __future__ import annotations

import struct

from . import templates as T
from .harness import DATA, ESP0, Sparse

M32 = 0xFFFFFFFF
PICKER_ANSWER = DATA + 0x170
ROOM = 0x800

# Files can spell all of these. Short NUMBER and HEX consume one character
# after their name: ':' through 'C' address slots 10 through 19; NUM also
# accepts 'A' through 'J'. Unknown names use the first digit they contain.
CASES = [b"", b"plain text", b"$$", b"before $$ after", b"$0", b"$STRING9", b"$UNKNOWN0 tail",
         b"$NUMBER0", b"$NUMBERC", b"$NUM0", b"$NUM9", b"$NUMA", b"$NUMJ", b"$HEX0", b"$HEXC",
         b"$NUMBERZ", b"$NUMZ", b"$HEXZ", b"$LINK0", b"$LINK9", b"$LINKZ", b"$LINK<Archer=9>",
         b"$DROPDOWN0", b"$DROPLINK0", b"$DROPDOWNZ", b"x" * 260 + b"$DROPDOWN0",
         b"$<M:a:b>", b"$<F:a:b:c>", b"$<N:a:b:c>", b"$<M2:a:b>", b"$<F2:a:b:c:d>",
         b"$<N2:a:b:c:d:e:f>", b"$<M:a:b:c:d:e>", b"$<0:a:b:c>", b"$<1:a:b>",
         b"$<F:0>", b"$< N2 :a:b:c:d:e:f>", b"$<Z:a:b>tail", b"$<M", b"$BAD",
         b"$<M:a:b:c>$<#0:a:b:c>", b"$<#0:a:b>", b"$<#0:a:b:c>", b"$<#0:a:b:c:d>",
         b"$<#0:a:b:c:d:e:f>", b"dehors de Athene, le Empire et la eau; De homme, Le arbre, La ecole",
         b"before $0 and $NUMBER1 after", b"$0:$0:$LINK1:$NUMA", b"$<M:0>", b"$<F:9>"]

KINDS = {"snippet-source": len(CASES), "snippet-output": 1, "snippet-state": 6,
         "snippet-slot": 10, "snippet-number-slot": 15, "snippet-text": 5, "snippet-link-text": 5,
         "snippet-integer": 6, "snippet-link-id": 4, "snippet-gender": 1, "snippet-plural": 1, "snippet-list": 2,
         "snippet-line": 5, "snippet-digit-text": 6, "snippet-link-slot": 2, "snippet-list-slot": 1}
ORDER = ["snippet-source", "snippet-state", "snippet-slot", "snippet-number-slot", "snippet-text",
         "snippet-link-text", "snippet-link-slot", "snippet-list-slot", "snippet-integer", "snippet-link-id", "snippet-gender", "snippet-plural", "snippet-list",
         "snippet-output", "snippet-line", "snippet-digit-text"]
GUESTS = {}

ARRAYS = {"entered_text": 0xa000, "text_param_colors": 0x28, "text_param_plurals": 0x28,
          "text_param_numbers": 0x50, "text_param_links": 0xa50, "text_param_choices": 0x50,
          "text_param_lists": 0x50, "text_param_saved_strings": 0xa000,
          "text_param_saved_genders": 0x28, "text_param_saved_plurals": 0x28,
          "text_param_saved_numbers": 0x50, "text_param_saved_choices": 0x50,
          "text_param_saved_links": 0xa50}


def d(value):
    return struct.pack("<I", value & M32)


def string(lay, st, text):
    at = lay.place(len(text) + 1, 0)
    st.write(at, text + b"\0")
    return at


def parameters(rng, lay, st, places, ctx):
    if "snippet-parameters" in ctx:
        return
    ctx["snippet-parameters"] = True
    for name, size in ARRAYS.items():
        if name in places:
            st.write(places[name], bytes(size))
    for name in ("text_param_default_gender", "text_param_saved_gender"):
        if name in places:
            st.write(places[name], d(rng.randrange(3)))
    for name in ("text_param_default_plural", "text_param_saved_plural"):
        if name in places:
            st.write(places[name], d(rng.randrange(2)))
    if "language" in places:
        st.write(places["language"], d(rng.randrange(2)))
    for slot in range(15):
        number = rng.choice((0, 1, 2, -1, -2147483648, 2147483647))
        for name in ("text_param_numbers", "text_param_saved_numbers"):
            if name in places:
                st.write(places[name] + slot * 4, d(number))
    for slot in range(10):
        text = (b"male:female:neuter" if slot == 0 else b"first:second" if slot == 9 else b"Athens")
        for name in ("entered_text", "text_param_saved_strings"):
            if name in places:
                st.write(places[name] + slot * 0x1000, text + b"\0")
        for name in ("text_param_colors", "text_param_saved_genders"):
            if name in places:
                st.write(places[name] + slot * 4, d(rng.randrange(3)))
        for name in ("text_param_plurals", "text_param_saved_plurals"):
            if name in places:
                st.write(places[name] + slot * 4, d(rng.randrange(2)))
        for name in ("text_param_links", "text_param_saved_links"):
            if name in places:
                target = rng.choice((-1, 0, 1, 9))
                if slot < 2:
                    # A BIQ building name is 32 bytes (0x004dd420 passes
                    # its name to this setter). Save then Restore puts
                    # these bytes into integer slots10..19 as well.
                    link_name = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcde" if slot == 0 else b"Archer"
                    st.write(places[name] + slot * 0x108, link_name + b"\0")
                    st.write(places[name] + slot * 0x108 + 0x104, d(target))
    if "text_param_numbers" in places:
        link_bytes = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcde\0".ljust(40, b"\0")
        # Slots0..14 may have been set again after Restore. The five
        # higher slots can only retain the restored link-name bytes.
        st.write(places["text_param_numbers"] + 15 * 4, link_bytes[20:40])
    # Each popup row has its id at 0x580, text at 0x578 and a sentinel
    # id of -1 in the next row (context_menu_find, 0x0061af00).
    popup = lay.place(0x21b0, 0)
    data = Sparse(0x21b0)
    for i in range(256):
        data.pack_into("<i", 0x580 + i * 0x1c, -1)
    for i, text in enumerate((b"First", b"Second", b"Third")):
        data.pack_into("<I", 0x578 + i * 0x1c, string(lay, st, text))
        data.pack_into("<i", 0x580 + i * 0x1c, i)
    st.write(popup, data)

    # A picker of the screens' (engine_picker.py) as far as
    # snippet_picker_text reads it: its choices in its drop list (flags 0),
    # whose list part's rows hold its chosen id's, named "Selected".
    picker = lay.place(0x34BC, 0)
    st.write(picker + 5, b"\0")
    st.write(picker + 0x1C, d(0))
    vbtable = lay.place(12, 0)
    st.write(vbtable, d(-4) + d(0x64) + d(0x5DC))
    st.write(picker + 0x2DBC, d(vbtable))
    node, item = lay.place(0x1C, 0), lay.place(0x18, 0)
    st.write(item, d(places["name_item_vbtable"]) + d(string(lay, st, b"Selected")) + d(0) + d(0)
             + d(places["name_item_vtable"]) + d(0))
    st.write(node, d(places["name_node_vbtable"]) + d(0) + d(item) + d(node) + d(node)
             + d(places["name_node_vtable"]) + d(0))
    st.write(picker + 0x2DBC + 0x5DC + 0xC0 + 8, d(node) + d(node) + d(1) + d(0))
    if "text_param_lists" in places:
        st.write(places["text_param_lists"], struct.pack("<II", picker, 0))
    ctx["snippet-picker"] = picker
    # The reused local may contain a prior call's valid gender. It is
    # initialized as state so the fill check cannot choose the outcome.
    st.write(ESP0 - T.ESP_SHIFT - 0x148, d(rng.randrange(3)))


def parameter_value(rng, lay, st, base, edge, places, guests, ctx):
    parameters(rng, lay, st, places, ctx)
    if base == "snippet-source":
        text = CASES[edge] if edge is not None else rng.choice(CASES)
        # Gender variants use all of a parameter's alternatives.
        if b"$<F:9>" == text:
            st.write(places["entered_text"] + 9 * 0x1000, b"a:b:c\0")
        return string(lay, st, text)
    if base == "snippet-state":
        return rng.randrange(3)
    if base == "snippet-output":
        at = lay.place(ROOM, 0)
        st.write(at, b"\0")
        return at
    if base == "snippet-line":
        texts = (b"", b"x", b"line", b"x" * 511, b"line\n")
        text = texts[edge] if edge is not None else rng.choice(texts)
        at = lay.place(ROOM, 0)
        st.write(at, text + b"\0")
        return at
    if base == "snippet-digit-text":
        texts = (b"", b"letters", b"0", b"prefix9suffix", b"x" * 511 + b"1", b"\xff4")
        return string(lay, st, texts[edge] if edge is not None else rng.choice(texts))
    if base in ("snippet-slot", "snippet-number-slot"):
        count = 10 if base == "snippet-slot" else 15
        return edge % count if edge is not None else rng.randrange(count)
    if base == "snippet-link-slot":
        return edge % 2 if edge is not None else rng.randrange(2)
    if base == "snippet-list-slot":
        return 0
    if base in ("snippet-text", "snippet-link-text"):
        texts = (b"", b"Athens", b"a:b:c", b"Archer", b"x" * (259 if base == "snippet-link-text" else 511))
        text = texts[edge] if edge is not None else rng.choice(texts)
        return string(lay, st, text)
    if base == "snippet-integer":
        numbers = (0, 1, 2, -1, -2147483648, 2147483647)
        return (numbers[edge] if edge is not None else rng.getrandbits(32)) & M32
    if base == "snippet-link-id":
        ids = (-1, 0, 1, 9)
        return (ids[edge] if edge is not None else rng.choice(ids)) & M32
    if base in ("snippet-gender", "snippet-plural"):
        # All 915 calls inherit the grammar selected by the name getter.
        return M32
    if base == "snippet-list":
        return ctx["snippet-picker"]
    raise ValueError(base)

# A paragraph list stages these fields before its list template fills an
# item. Arena-backed lists release their entire arena; heap-backed lists
# free each item's string separately.
KINDS |= {"text-list-stage": 4, "text-list-item": 1}
ORDER += ["text-list-stage", "text-list-item"]


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "text-list-stage":
        arena = 0
        if edge in (2, 3) or edge is None and rng.randrange(2):
            buffer = lay.place(0x400, 0)
            st.write(buffer, bytes(0x400))
            arena = lay.place(0x18, 0)
            st.write(arena, d(0) + d(1) + d(buffer) + d(buffer) + d(0x400) + d(0x400))
        text = 0 if edge == 0 else string(lay, st, rng.choice((b"", b"Athens", b"a paragraph")))
        stage = lay.place(0x28, 0)
        st.write(stage, bytes(0x18) + d(arena) + d(0) + d(text) + d(0))
        item = lay.place(0x10, 0)
        st.write(item, d(0) + d(0) + d(text) + d(0))
        ctx["text-list-item"] = item
        return stage
    if base == "text-list-item":
        return ctx["text-list-item"]
    return parameter_value(rng, lay, st, base, edge, places, guests, ctx)
