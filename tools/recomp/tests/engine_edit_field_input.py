"""The edit field's states for its paint, input and making in the overrides
suite (civ3/ui/edit_field.cpp, edit_field_paint.cpp, edit_field_input.cpp;
docs/re/engine-controls.md, "The edit field's methods").

- edit-field-memory: the memory its constructor is given (a member of a
  screen, or a block of the heap), of random bytes;
- edit-field-made: a field as its constructor, or its creation, leaves it:
  its vtable, its text's buffer (or none) and its scroll bar's and timer's
  construction, for its destructor and its creation;
- edit-field-parent: the window its creation is given (a form with flags
  of 0 or 0x1000), or none;
- edit-field-shown: a field its creation made and the player typed into: in
  a shown form of controls (the field among them, the focus on one of
  them), its text of its limit's (the screens' names, a save's, the file
  browser's 0x104, the group's 10), its caret, selection and first
  character shown in its text, its colours, frame and padding as the
  interface's defaults give them, its modifiers and flags, its blink, its
  surface's fonts and jgl surface (one line high, or several), and its
  scroll bar (shown where its lines are more than it shows, its range
  theirs and its position in it);
- edit-field-defaults: the window system's state that the field reads (the
  windows that hold the input: none, the field, or another window);
- edit-field-x, edit-field-y: a point in its jgl surface, or past its edges
  (a drag that left it);
- edit-field-wrapped, edit-field-wrapped-count: the starts of its lines (in
  its text, ascending, the first its start) and their count, as its wrap
  gives them (edit-field-wrapped-or-none: or none, as the hit test's
  callers but the arrows give it);
- edit-field-at: an offset into its text;
- edit-field-lines-out, edit-field-out: the locals its callers give its
  wrap and caret's point for their results;
- edit-field-character, edit-field-character-key: a character as the
  window's routing gives it (signed, or 0 for a key without one) and the
  last key (with Shift's 0x10000, Ctrl's 0x20000 and Alt's 0x40000): the
  letters and digits, a space, accented letters, the control characters of
  Ctrl and Backspace, Ctrl+C, Ctrl+V and Ctrl+X, the numeric keypad's keys;
- edit-field-key: a key: those the field takes and others, with or without
  the modifiers.

The clipboard's texts are its import stubs' (imports, below).
"""

from __future__ import annotations

import struct

from . import drawing, engine_check_box_form, engine_fonts, engine_picker_shown
from .state import Sparse

M32 = 0xFFFFFFFF
SIZE = 0x19A4
SCROLL = 0x574
LIMITS = (0x1F, 0x3F, 10, 0x104, 0x20)
# The tester's mark of the field's surfaces, whose line height the stub of
# surface_line_height then gives from +0x2c (gen_overrides).
LINE_MARK = 0x4C494E45
WORDS = b"Leonardo da Vinci of the Roman Empire, a name the player typed and then some more words "

KINDS = {"edit-field-memory": 1, "edit-field-made": 3, "edit-field-parent": 3, "edit-field-shown": 9,
         "edit-field-defaults": 3, "edit-field-x": 5, "edit-field-y": 5, "edit-field-wrapped": 1, "edit-field-wrapped-or-none": 2,
         "edit-field-wrapped-count": 1, "edit-field-at": 3, "edit-field-lines-out": 1, "edit-field-out": 1,
         "edit-field-character": 8, "edit-field-character-key": 1, "edit-field-key": 12}
ORDER = list(KINDS)
_GUESTS = (("thiscall0", None), ("thiscall1", None), ("thiscall2", None), ("thiscall4", None), ("cdecl1", None),
           ("cdecl2", None)) + tuple(
    (g, None) for g in drawing.GUEST_NAMES + engine_fonts.NAMES)
GUESTS = {k: _GUESTS for k in KINDS}


def d(v: int) -> bytes:
    return struct.pack("<I", v & M32)


def _vtable(lay, st, guests, slots):
    from .ui import vtable_of
    return vtable_of(lay, st, slots, guests)


def _parent(rng, lay, st, places, guests, ctx, edge=None):
    """A form the field is made in: shown, its flags 0 or 0x1000 (the file
    browser's window), its controls' list (filled once the field is)."""
    if "edit-field-parent" in ctx:
        return ctx["edit-field-parent"]
    a = lay.place(0x574, 0)
    st.write(a, d(_vtable(lay, st, guests, {0x124: "thiscall0", 0xF0: "thiscall1", 0x130: "thiscall1"})))
    st.write(a + 0x9C, d(rng.choice((0, 0x1000)) if edge is None else (0, 0x1000, 0)[edge]))
    st.write(a + 0xA0, d(rng.choice((1, 3, 5))))
    st.write(a + 0x130, d(0))
    ctx["edit-field-parent"] = a
    return a


def _controls(rng, lay, st, parent, field, guests, focused=False):
    """The parent's controls, the field and up to three others, the cursor
    (the focus) on one of them; a node's control at +4, its next at +0xc,
    the last's the first."""
    others = [lay.place(0x574, 0) for _ in range(rng.randrange(4))]
    for o in others:
        st.write(o, d(_vtable(lay, st, guests, {0xF0: "thiscall1", 0x12C: "thiscall0"})))
        st.write(o + 0x9C, d(0))
        st.write(o + 0xA0, d(rng.choice((1, 5, 0))))
        st.write(o + 0x130, d(parent))
    items = others[:]
    items.insert(rng.randrange(len(items) + 1), field)
    nodes = [lay.place(0x10, 0) for _ in items]
    for k, (n, item) in enumerate(zip(nodes, items)):
        st.write(n, d(0) + d(item) + d(nodes[k - 1]) + d(nodes[(k + 1) % len(nodes)]))
    index = items.index(field) if focused else rng.randrange(len(items))
    st.write(parent + 0x134, d(0) + d(nodes[0]) + d(nodes[index]) + d(len(items)) + d(index) + d(0))


def _scroll(rng, lay, st, places, guests, ctx, a, obj, height, field_rows, text):
    """Its scroll bar's form: its vtable (its open, close and refresh), its
    style (shown or not), its parent the field, its jgl surface's width, and
    its range and position."""
    s = SCROLL
    obj[s:s + 4] = d(_vtable(lay, st, guests, {4: "thiscall1", 8: "thiscall0", 0x124: "thiscall0"}))
    obj[s + 0x9C:s + 0xA0] = d(0)
    obj[s + 0x130:s + 0x134] = d(a)
    jgl = lay.place(0x24, 0)
    width = rng.choice((12, 16, 18))
    st.write(jgl, d(drawing.table(lay, st, guests, {0xD8: "drawing_width", 0xDC: "drawing_height"})) + d(0) + d(0)
             + d(width) + d(height))
    obj[s + 0x278:s + 0x27C] = d(jgl)
    # The tester's mark, for its position's stub (gen_overrides).
    obj[s + 0x298:s + 0x29C] = d(LINE_MARK)
    lines = ctx["edit-field-line-total"]
    shown = field_rows > 1 and lines > field_rows and (rng.random() < 0.9 or "edit-field-scrolled" in ctx) \
        or rng.random() < 0.05
    obj[s + 0xA0:s + 0xA4] = d(1 if shown else rng.choice((0, 4)))
    # Its range: its lines past its rows where it is shown for them, else
    # empty, as the paint leaves it (its position then 0).
    top = lines - field_rows + 1 if shown and lines > field_rows else 0
    position = ctx.get("edit-field-scrolled", rng.randrange(max(top, 0) + 1))
    obj[s + 0x580:s + 0x590] = d(0) + d(top) + d(0) + d(position)
    ctx["edit-field-first-line"] = position


def _starts(text: bytes, rows: int) -> list[int]:
    """Where the wrap's stub starts its lines (gen_overrides): every 4 +
    (the text's length & 15) characters; one line for a field of one line,
    whose methods wrap nothing."""
    if rows <= 1:
        return [0]
    step = 4 + (len(text) & 0xF)
    return [0] + list(range(step, len(text), step))[:0x3FF]


def shown(rng, lay, st, edge, places, guests, ctx) -> int:
    if "edit-field-shown" in ctx:
        return ctx["edit-field-shown"]
    drawing.world(rng, lay, st, guests, places, ctx)
    engine_fonts.world(rng, lay, st, guests, places, ctx)
    a = lay.place(SIZE, 0)
    obj = Sparse(SIZE)
    e = edge if edge is not None else rng.randrange(8)
    obj[0:4] = d(_vtable(lay, st, guests, {0x10: "thiscall0", 0xF0: "thiscall1", 0x124: "thiscall0"}))
    parent = _parent(rng, lay, st, places, guests, ctx)
    obj[0x9C:0xA0] = d(rng.choice((0x2020, 0x102020)))
    obj[0xA0:0xA4] = d(rng.choice((1, 3)))
    obj[0x130:0x134] = d(parent)
    # Its limit, its text (empty, full, or between) and the buffer's bytes
    # after it, which earlier, longer texts left.
    scrolled = e == 8
    limit = LIMITS[e % len(LIMITS)] if edge is not None else rng.choice(LIMITS)
    if scrolled:
        limit = rng.choice((0x3F, 0x104))
    if scrolled:
        n = rng.randrange(60, limit + 1)
    elif edge is not None:
        n = (0, limit, 1, rng.randrange(limit + 1), limit, rng.randrange(limit + 1), 0, rng.randrange(limit + 1))[e]
    else:
        n = rng.choice((0, limit, rng.randrange(limit + 1)))
    text = (WORDS * 5)[:n]
    # A block of the heap (its limit's setter's), after its header's last
    # byte, 0, which Ctrl+Right in an empty text reads (and overwrites).
    block = lay.place(limit + 2, 0)
    buffer = block + 1
    st.write(block, b"\0" + text + b"\0" + rng.randbytes(limit - n))
    obj[0x1934:0x1938] = d(buffer)
    obj[0x193C:0x1940] = d(limit)
    # Its flags: Tab out of its parent (the group's fields), and its text as
    # asterisks (the group's fields where its list part has flag 0x1000,
    # whose limits are below 0x100: a longer text runs past the original's
    # local of 0x100 bytes into its return address). The group makes its
    # fields a line high (text_field_make: its line height and gap less the
    # gap), so a masked field has one line.
    # One line, or several (the field's height in lines of its font's).
    multi = e in (4, 6, 8) if edge is not None else rng.random() < 0.3
    line = rng.randrange(10, 24)
    height = rng.randrange(line * 2, line * 6) if multi else rng.randrange(line, line * 2)
    if scrolled:
        height = rng.randrange(line * 2, line * 3)
    width = rng.randrange(40, 400)
    field_rows = max(height // line, 1)
    starts = _starts(text, field_rows)
    ctx["edit-field-line-total"] = len(starts)
    caret = rng.randrange(n + 1)
    selection = caret if rng.random() < 0.5 else rng.randrange(n + 1)
    first = rng.randrange(caret + 1) if not multi and rng.random() < 0.6 else 0
    changed = rng.randrange(2)
    if scrolled:
        # A field of two lines that the mouse's wheel scrolled a line past
        # its caret's (0x006259e0), with a selection on that line, unchanged
        # since its paint, which the paint does not scroll back
        # (docs/re/engine-controls.md, "The edit field's paint").
        step = starts[1]
        caret = rng.randrange(step)
        selection = (caret + 1 + rng.randrange(step - 1)) % step
        changed = 0
        ctx["edit-field-scrolled"] = 1
    colors = [rng.choice((-1, rng.randrange(0x100))) for _ in range(2)]
    obj[0x1938:0x1974] = struct.pack(
        "<iIiiiiiiiiIIiii", changed, limit, first, rng.randrange(0x100), colors[0], colors[1],
        rng.randrange(0x100), rng.randrange(0x100), rng.choice((0, 1, 2)), rng.choice((0, 2, 4)),
        rng.randrange(4), rng.randrange(4) if limit < 0x100 and not multi else rng.randrange(2), selection, caret,
        rng.randrange(2))
    # Its caret's timer as its creation configured it (engine_windows).
    from . import engine_control_parts
    obj[0x1974:0x19A4] = engine_control_parts._timer(rng, lay, st, None, places, guests, ctx, "engine-timer-caret")
    _scroll(rng, lay, st, places, guests, ctx, a, obj, height, field_rows, text)
    st.write(a, obj)
    # Its surface: a text surface without markup whose jgl surface is the
    # field's size, with the paint's start and end of a clip.
    engine_check_box_form._surface_at(rng, lay, st, a + 0x274, places, guests, ctx)
    surface = engine_picker_shown._jgl_surface(rng, lay, st, places, guests, ctx, width, height)
    jgl = st.read_word32(surface + 4)
    w = drawing.world(rng, lay, st, guests, places, ctx)
    st.write(jgl, d(drawing.table(lay, st, guests, w["surface_slots"] | {0xC4: "thiscall0", 0xD0: "drawing_get_clip"})))
    st.write(a + 0x278, d(jgl))
    st.write(a + 0x2B4, d(0))
    st.write(a + 0x274 + 0x24, d(LINE_MARK))
    st.write(a + 0x274 + 0x2C, d(line))
    for k in range(4):
        st.write(a + 0x274 + 0x5C + 4 * k, d(engine_fonts.font(rng, lay, st, guests, force_live=True) if k == 0 else 0))
    _controls(rng, lay, st, parent, a, guests, focused=scrolled)
    ctx["edit-field-shown"] = a
    ctx["edit-field-text"] = (buffer, text, limit)
    ctx["edit-field-starts"] = [buffer + s for s in starts]
    ctx["edit-field-size"] = (width, height)
    return a


def made(rng, lay, st, edge, places, guests, ctx) -> int:
    from .ui import vtable_of
    a = lay.place(SIZE, 0)
    obj = Sparse(SIZE)
    obj[0:4] = d(vtable_of(lay, st, {0x124: "thiscall0"}, guests))
    e = edge if edge is not None else rng.randrange(3)
    buffer = 0
    if e != 0:
        limit = rng.choice(LIMITS)
        buffer = lay.place(limit + 1, 0)
        n = rng.randrange(limit + 1)
        st.write(buffer, (WORDS * 5)[:n] + b"\0" + rng.randbytes(limit - n))
        obj[0x193C:0x1940] = d(limit)
    obj[0x1934:0x1938] = d(buffer)
    obj[0x1938:0x1974] = struct.pack("<iIiiiiiiiiIIiii", *([0] * 15))
    st.write(a, obj)
    return a


def value(rng, lay, st, base, edge, places, guests, ctx):
    if base == "edit-field-memory":
        a = lay.place(SIZE, 0)
        st.write(a, rng.randbytes(SIZE))
        return a
    if base == "edit-field-made":
        return made(rng, lay, st, edge, places, guests, ctx)
    if base == "edit-field-parent":
        if edge == 2 or edge is None and rng.random() < 0.1:
            return 0
        return _parent(rng, lay, st, places, guests, ctx, edge)
    if base == "edit-field-shown":
        return shown(rng, lay, st, edge, places, guests, ctx)
    a = shown(rng, lay, st, None, places, guests, ctx)
    buffer, text, limit = ctx["edit-field-text"]
    width, height = ctx["edit-field-size"]
    if base == "edit-field-defaults":
        data = Sparse(0xA4)
        data[0:0xA4] = bytes(0xA4)
        e = edge if edge is not None else rng.randrange(3)
        other = ctx["edit-field-parent"]
        choices = ((0, 0), (a, 0), (other, a), (0, a), (other, 0))
        held = choices[e] if edge is not None else rng.choice(choices)
        data[0x68:0x70] = d(held[0]) + d(held[1])
        return data
    if base in ("edit-field-x", "edit-field-y"):
        size = width if base == "edit-field-x" else height
        e = edge if edge is not None else rng.randrange(5)
        v = rng.choice((0, rng.randrange(size), size - 1, rng.randrange(-30, 0), size + rng.randrange(30))) \
            if edge is None else (0, rng.randrange(max(size, 1)), size - 1, -5, size + 7)[e]
        return v & M32
    if base in ("edit-field-wrapped", "edit-field-wrapped-or-none"):
        if base == "edit-field-wrapped-or-none" and (edge == 1 or edge is None and rng.random() < 0.3):
            ctx["edit-field-wrapped-count"] = 1
            return 0
        starts = ctx["edit-field-starts"]
        at = lay.place(4 * len(starts), 0)
        st.write(at, b"".join(d(s) for s in starts))
        ctx["edit-field-wrapped-count"] = len(starts)
        return at
    if base == "edit-field-wrapped-count":
        return ctx.get("edit-field-wrapped-count", len(ctx["edit-field-starts"]))
    if base == "edit-field-at":
        e = edge if edge is not None else rng.randrange(3)
        return (0, len(text), rng.randrange(len(text) + 1))[e]
    if base == "edit-field-lines-out":
        # Room for a line a character (the callers' locals are 0x400 lines).
        return lay.place(4 * (len(text) + 2), 0)
    if base == "edit-field-out":
        return lay.place(4, 0)
    if base == "edit-field-character":
        e = edge if edge is not None else rng.randrange(8)
        # Ctrl's control characters with their keys, Backspace's, the
        # typed characters with theirs, the keypad's keys without one.
        pairs = ((3, 0x20043), (0x16, 0x20056), (0x18, 0x20058), (8, 8),
                 (rng.choice((0x41, 0x7A, 0x20, 0x35)), rng.choice((0x41, 0x10041, 0x20, 0x35))),
                 (0, rng.choice((0x60, 0x65, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x25, 0x20025))),
                 (rng.choice((-23, -128, 0x7F, 0x1B, 0xD)), rng.choice((0xDE, 0x1B, 0xD, 0x40041))),
                 (rng.choice((0x61, 0x2E)), rng.choice((0x20041, 0x2003C))))
        ch, key = pairs[e] if edge is not None else rng.choice(pairs)
        ctx["edit-field-character-key"] = key
        return ch & M32
    if base == "edit-field-character-key":
        return ctx.get("edit-field-character-key", 0x41)
    if base == "edit-field-key":
        keys = (8, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2E, 9, 0x6A, 0x63, 0x41)
        key = keys[edge] if edge is not None else rng.choice(keys)
        flags = rng.choice((0, 0, 0x10000, 0x20000, 0x30000, 0x40000))
        return key | flags
    raise AssertionError(base)


# The clipboard's texts that its paste can read: none, a word, and one longer
# than the limits of most of the game's fields.
CLIPBOARD_TEXTS = (b"", b"pasted", b"a longer text from the clipboard than a name takes")


def _put_text(text: bytes) -> tuple[str, ...]:
    """Code that writes `text` and its NUL at eax, keeping every register."""
    out = []
    for k, ch in enumerate(text + b"\0"):
        out.append(f"mov byte ptr [eax+{k}], {ch}")
    return tuple(out)


def imports():
    """The Win32 calls of the edit field's character, which the platform
    answers (hle/src/user32.cpp, k32_memory.cpp): the clipboard opens or
    not, gives a block of its text or none; a block is had or not, and
    locks (a block's handle is its address) or not; MessageBeep beeps."""
    from .gen_overrides import Guest, RESULT, alloc
    from . import answers
    boolean = answers.one_of(0, 1, why="the clipboard opens or not")
    out = {}
    out["OpenClipboard"] = Guest(1, RESULT + ("and eax, 1", "ret 4"), returns=boolean)
    out["CloseClipboard"] = Guest(0, RESULT + ("and eax, 1", "ret"), returns=boolean)
    out["EmptyClipboard"] = Guest(0, RESULT + ("and eax, 1", "ret"), returns=boolean)
    out["MessageBeep"] = Guest(1, RESULT + ("and eax, 1", "ret 4"), returns=boolean)
    # A block of GlobalAlloc's size from the tester's heap, or none.
    out["GlobalAlloc"] = Guest(2, RESULT + ("test al, 7", "jz 1f", "push ecx", "push edx",
                                            "mov ecx, dword ptr [esp+16]") + alloc(False)
                               + ("pop edx", "pop ecx", "jmp 2f", "1:", "xor eax, eax", "2:", "ret 8"),
                               returns=answers.pointer("a block of the heap", null=True))
    # A block's address (its handle), or none where it does not lock.
    out["GlobalLock"] = Guest(1, RESULT + ("test al, 7", "jz 1f", "mov eax, dword ptr [esp+4]", "jmp 2f", "1:",
                                           "xor eax, eax", "2:", "ret 4"),
                              returns=answers.pointer("the block locked", null=True))
    out["GlobalUnlock"] = Guest(1, RESULT + ("and eax, 1", "ret 4"), returns=boolean)
    out["SetClipboardData"] = Guest(2, RESULT + ("test al, 7", "jz 1f", "mov eax, dword ptr [esp+8]", "jmp 2f", "1:",
                                                 "xor eax, eax", "2:", "ret 8"),
                                    returns=answers.pointer("the block given", null=True))
    # A block of one of the clipboard's texts, or none (no text there).
    body = ["and eax, 3", "push ecx", "push edx", "push ebx", "mov ebx, eax", "test ebx, ebx", "jz 9f",
            "mov ecx, 0x40"] + list(alloc(False)) + ["test eax, eax", "jz 9f"]
    for k, text in enumerate(CLIPBOARD_TEXTS):
        if k < len(CLIPBOARD_TEXTS) - 1:
            body += [f"cmp bl, {k + 1}", f"jne {k + 11}f"]
        body += list(_put_text(text)) + ["jmp 8f"]
        if k < len(CLIPBOARD_TEXTS) - 1:
            body.append(f"{k + 11}:")
    body += ["9:", "xor eax, eax", "8:", "pop ebx", "pop edx", "pop ecx", "ret 4"]
    out["GetClipboardData"] = Guest(1, RESULT + tuple(body),
                                    returns=answers.pointer("a block of the clipboard's text", null=True))
    return out
