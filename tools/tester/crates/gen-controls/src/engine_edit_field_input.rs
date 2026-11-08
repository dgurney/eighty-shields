//! engine_edit_field_input.py: the edit field's states for its paint, input and making
//! (civ3/ui/edit_field.cpp, edit_field_paint.cpp, edit_field_input.cpp).
//!
//! - edit-field-memory: the memory its constructor is given (a member of a screen, or a block of the
//!   heap), of random bytes;
//! - edit-field-made: a field as its constructor, or its creation, leaves it: its vtable, its text's
//!   buffer (or none) and its scroll bar's and timer's construction, for its destructor and its creation;
//! - edit-field-parent: the window its creation is given (a form with flags of 0 or 0x1000), or none;
//! - edit-field-shown: a field its creation made and the player typed into: in a shown form of controls
//!   (the field among them, the focus on one of them), its text of its limit's (the screens' names, a
//!   save's, the file browser's 0x104, the group's 10), its caret, selection and first character shown
//!   in its text, its colours, frame and padding as the interface's defaults give them, its modifiers
//!   and flags, its blink, its surface's fonts and jgl surface (one line high, or several), and its
//!   scroll bar (shown where its lines are more than it shows, its range theirs and its position in it);
//! - edit-field-defaults: the window system's state that the field reads (the windows that hold the
//!   input: none, the field, or another window);
//! - edit-field-x, edit-field-y: a point in its jgl surface, or past its edges (a drag that left it);
//! - edit-field-wrapped, edit-field-wrapped-count: the starts of its lines (in its text, ascending, the
//!   first its start) and their count, as its wrap gives them (edit-field-wrapped-or-none: or none, as
//!   the hit test's callers but the arrows give it);
//! - edit-field-at: an offset into its text;
//! - edit-field-lines-out, edit-field-out: the locals its callers give its wrap and caret's point for
//!   their results;
//! - edit-field-character, edit-field-character-key: a character as the window's routing gives it
//!   (signed, or 0 for a key without one) and the last key (with Shift's 0x10000, Ctrl's 0x20000 and
//!   Alt's 0x40000): the letters and digits, a space, accented letters, the control characters of Ctrl
//!   and Backspace, Ctrl+C, Ctrl+V and Ctrl+X, the numeric keypad's keys;
//! - edit-field-key: a key: those the field takes and others, with or without the modifiers.
//!
//! The clipboard's texts are its import stubs' (imports, below).

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::pack;
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_engine::{drawing, engine_fonts};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{cat, g, l, rl, Guest};
use civ3_gen_stubs::helpers::alloc;
use civ3_gen_stubs::marks::ui::engine_edit_field_input::LINE_MARK;
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::ui_parts::{begin, join};
use crate::{engine_check_box_form, engine_control_parts, engine_picker_shown};

const SIZE: i64 = 0x19A4;
const SCROLL: usize = 0x574;
const LIMITS: [i64; 5] = [0x1F, 0x3F, 10, 0x104, 0x20];
const WORDS: &[u8] = b"Leonardo da Vinci of the Roman Empire, a name the player typed and then some more words ";

/// The `ctx` keys of the kinds.
#[derive(Default)]
struct Keys {
    /// `ctx["edit-field-parent"]`, 0 for not yet.
    parent: i64,
    /// `ctx["edit-field-shown"]`, 0 for not yet.
    shown: i64,
    /// `ctx["edit-field-scrolled"]`: a field the wheel scrolled, whose position is 1.
    scrolled: bool,
    line_total: i64,
    /// `ctx["edit-field-text"]`'s length.
    text_length: i64,
    starts: Vec<i64>,
    size: (i64, i64),
    /// `ctx.get("edit-field-wrapped-count", ...)`.
    wrapped_count: Option<i64>,
    /// `ctx.get("edit-field-character-key", 0x41)`.
    character_key: Option<i64>,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// A form the field is made in: shown, its flags 0 or 0x1000 (the file browser's window), its
/// controls' list (filled once the field is).
fn parent(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if keys(cx).parent != 0 {
        return Ok(keys(cx).parent);
    }
    let a = place(cx, 0x574)?;
    write_table(cx, a, &[(0x124, "thiscall0"), (0xF0, "thiscall1"), (0x130, "thiscall1")])?;
    let flags = match edge {
        None => cx.rng.choice(&[0, 0x1000]),
        Some(e) => [0, 0x1000, 0][e],
    };
    cx.st.write(a + 0x9C, &d(flags));
    cx.st.write(a + 0xA0, &d(cx.rng.choice(&[1, 3, 5])));
    cx.st.write(a + 0x130, &d(0));
    keys(cx).parent = a;
    Ok(a)
}

/// The parent's controls, the field and up to three others, the cursor (the focus) on one of them; a
/// node's control at +4, its next at +0xc, the last's the first.
fn controls(cx: &mut Cx, owner: i64, field: i64, focused: bool) -> R<()> {
    let count = cx.rng.randrange_to(4);
    let mut others = Vec::with_capacity(count as usize);
    for _ in 0..count {
        others.push(place(cx, 0x574)?);
    }
    for o in &others {
        write_table(cx, *o, &[(0xF0, "thiscall1"), (0x12C, "thiscall0")])?;
        cx.st.write(o + 0x9C, &d(0));
        cx.st.write(o + 0xA0, &d(cx.rng.choice(&[1, 5, 0])));
        cx.st.write(o + 0x130, &d(owner));
    }
    let mut items = others;
    let at = cx.rng.randrange_to(items.len() as i64 + 1) as usize;
    items.insert(at, field);
    let n = items.len();
    let mut nodes = Vec::with_capacity(n);
    for _ in 0..n {
        nodes.push(place(cx, 0x10)?);
    }
    for k in 0..n {
        cx.st.write(nodes[k], &words(&[0, items[k], nodes[(k + n - 1) % n], nodes[(k + 1) % n]]));
    }
    let index = if focused { at } else { cx.rng.randrange_to(n as i64) as usize };
    cx.st.write(owner + 0x134, &words(&[0, nodes[0], nodes[index], n as i64, index as i64, 0]));
    Ok(())
}

/// Its scroll bar's form: its vtable (its open, close and refresh), its style (shown or not), its
/// parent the field, its jgl surface's width, and its range and position.
fn scroll(cx: &mut Cx, a: i64, obj: &mut Sparse, height: i64, field_rows: i64) -> R<()> {
    let s = SCROLL;
    obj.put(s, &d(table(cx, &[(4, "thiscall1"), (8, "thiscall0"), (0x124, "thiscall0")])?));
    obj.put(s + 0x9C, &d(0));
    obj.put(s + 0x130, &d(a));
    let jgl = place(cx, 0x24)?;
    let width = cx.rng.choice(&[12, 16, 18]);
    let t = table(cx, &[(0xD8, "drawing_width"), (0xDC, "drawing_height")])?;
    cx.st.write(jgl, &words(&[t, 0, 0, width, height]));
    obj.put(s + 0x278, &d(jgl));
    // The tester's mark, for its position's stub (gen_overrides).
    obj.put(s + 0x298, &d(LINE_MARK));
    let lines = keys(cx).line_total;
    let scrolled = keys(cx).scrolled;
    let shown = field_rows > 1 && lines > field_rows && (cx.rng.random() < 0.9 || scrolled) || cx.rng.random() < 0.05;
    let style = if shown { 1 } else { cx.rng.choice(&[0, 4]) };
    obj.put(s + 0xA0, &d(style));
    // Its range: its lines past its rows where it is shown for them, else empty, as the paint leaves
    // it (its position then 0).
    let top = if shown && lines > field_rows { lines - field_rows + 1 } else { 0 };
    // Python's `ctx.get`'s default is drawn whether or not it is used.
    let drawn = cx.rng.randrange_to(top.max(0) + 1);
    let position = if scrolled { 1 } else { drawn };
    obj.put(s + 0x580, &words(&[0, top, 0, position]));
    Ok(())
}

/// Where the wrap's stub starts its lines (gen_overrides): every 4 + (the text's length & 15)
/// characters; one line for a field of one line, whose methods wrap nothing.
fn starts_of(n: i64, rows: i64) -> Vec<i64> {
    if rows <= 1 {
        return vec![0];
    }
    let step = 4 + (n & 0xF);
    let mut out = vec![0];
    out.extend((step..n).step_by(step as usize).take(0x3FF));
    out
}

fn shown(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if keys(cx).shown != 0 {
        return Ok(keys(cx).shown);
    }
    drawing::world(cx)?;
    engine_fonts::world(cx, 4)?;
    let a = place(cx, SIZE)?;
    let mut obj = Sparse::new(SIZE as usize);
    let e = edge_or_randrange(cx, edge, 8);
    obj.put(0, &d(table(cx, &[(0x10, "thiscall0"), (0xF0, "thiscall1"), (0x124, "thiscall0")])?));
    let owner = parent(cx, None)?;
    obj.put(0x9C, &d(cx.rng.choice(&[0x2020, 0x102020])));
    obj.put(0xA0, &d(cx.rng.choice(&[1, 3])));
    obj.put(0x130, &d(owner));
    // Its limit, its text (empty, full, or between) and the buffer's bytes after it, which earlier,
    // longer texts left.
    let scrolled = e == 8;
    let mut limit = wrapped_or_choice(cx, edge, &LIMITS);
    if scrolled {
        limit = cx.rng.choice(&[0x3F, 0x104]);
    }
    let n = if scrolled {
        cx.rng.randrange(60, limit + 1)
    } else if edge.is_some() {
        let (x, y, z) = (cx.rng.randrange_to(limit + 1), cx.rng.randrange_to(limit + 1), cx.rng.randrange_to(limit + 1));
        [0, limit, 1, x, limit, y, 0, z][e]
    } else {
        let between = cx.rng.randrange_to(limit + 1);
        cx.rng.choice(&[0, limit, between])
    };
    // A block of the heap (its limit's setter's), after its header's last byte, 0, which Ctrl+Right
    // in an empty text reads (and overwrites).
    let block = place(cx, limit + 2)?;
    let buffer = block + 1;
    let mut bytes = vec![0u8];
    bytes.extend(WORDS.iter().copied().cycle().take(n as usize));
    bytes.push(0);
    bytes.extend_from_slice(&cx.rng.randbytes((limit - n) as usize));
    cx.st.write(block, &bytes);
    obj.put(0x1934, &d(buffer));
    obj.put(0x193C, &d(limit));
    // Its flags: Tab out of its parent (the group's fields), and its text as asterisks (the group's
    // fields where its list part has flag 0x1000, whose limits are below 0x100: a longer text runs
    // past the original's local of 0x100 bytes into its return address). The group makes its fields a
    // line high (text_field_make: its line height and gap less the gap), so a masked field has one line.
    // One line, or several (the field's height in lines of its font's).
    let multi = match edge {
        Some(_) => e == 4 || e == 6 || e == 8,
        None => cx.rng.random() < 0.3,
    };
    let line = cx.rng.randrange(10, 24);
    let mut height = if multi { cx.rng.randrange(line * 2, line * 6) } else { cx.rng.randrange(line, line * 2) };
    if scrolled {
        height = cx.rng.randrange(line * 2, line * 3);
    }
    let width = cx.rng.randrange(40, 400);
    let field_rows = height.div_euclid(line).max(1);
    let starts = starts_of(n, field_rows);
    keys(cx).line_total = starts.len() as i64;
    let mut caret = cx.rng.randrange_to(n + 1);
    let mut selection = if cx.rng.random() < 0.5 { caret } else { cx.rng.randrange_to(n + 1) };
    let first = if !multi && cx.rng.random() < 0.6 { cx.rng.randrange_to(caret + 1) } else { 0 };
    let mut changed = cx.rng.randrange_to(2);
    if scrolled {
        // A field of two lines that the mouse's wheel scrolled a line past its caret's (0x006259e0),
        // with a selection on that line, unchanged since its paint, which the paint does not scroll
        // back (docs/re/departures.md, "The edit field's selection, scrolled out of view").
        let step = starts[1];
        caret = cx.rng.randrange_to(step);
        selection = (caret + 1 + cx.rng.randrange_to(step - 1)).rem_euclid(step);
        changed = 0;
        keys(cx).scrolled = true;
    }
    let mut colors = [0; 2];
    for c in &mut colors {
        let some = cx.rng.randrange_to(0x100);
        *c = cx.rng.choice(&[-1, some]);
    }
    let fields = [
        changed,
        limit,
        first,
        cx.rng.randrange_to(0x100),
        colors[0],
        colors[1],
        cx.rng.randrange_to(0x100),
        cx.rng.randrange_to(0x100),
        cx.rng.choice(&[0, 1, 2]),
        cx.rng.choice(&[0, 2, 4]),
        cx.rng.randrange_to(4),
        if limit < 0x100 && !multi { cx.rng.randrange_to(4) } else { cx.rng.randrange_to(2) },
        selection,
        caret,
        cx.rng.randrange_to(2),
    ];
    obj.put(0x1938, &pack("<iIiiiiiiiiIIiii", &fields));
    // Its caret's timer as its creation configured it (engine_windows).
    obj.put(0x1974, &engine_control_parts::timer(cx, "engine-timer-caret")?);
    scroll(cx, a, &mut obj, height, field_rows)?;
    cx.st.write_sparse(a, &obj);
    // Its surface: a text surface without markup whose jgl surface is the field's size, with the
    // paint's start and end of a clip.
    engine_check_box_form::surface_at(cx, a + 0x274)?;
    let surface = engine_picker_shown::jgl_surface(cx, width, height)?;
    let jgl = word(cx, surface + 4);
    drawing::world(cx)?;
    write_table(cx, jgl, &drawing::surface_slots_with(&[(0xC4, "thiscall0"), (0xD0, "drawing_get_clip")]))?;
    cx.st.write(a + 0x278, &d(jgl));
    cx.st.write(a + 0x2B4, &d(0));
    cx.st.write(a + 0x274 + 0x24, &d(LINE_MARK));
    cx.st.write(a + 0x274 + 0x2C, &d(line));
    for k in 0..4 {
        let font = if k == 0 { engine_fonts::font_live(cx)? } else { 0 };
        cx.st.write(a + 0x274 + 0x5C + 4 * k, &d(font));
    }
    controls(cx, owner, a, scrolled)?;
    let k = keys(cx);
    k.shown = a;
    k.text_length = n;
    k.starts = starts.iter().map(|s| buffer + s).collect();
    k.size = (width, height);
    Ok(a)
}

fn made(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = place(cx, SIZE)?;
    let mut obj = Sparse::new(SIZE as usize);
    obj.put(0, &d(table(cx, &[(0x124, "thiscall0")])?));
    let e = edge_or_randrange(cx, edge, 3);
    let mut buffer = 0;
    if e != 0 {
        let limit = cx.rng.choice(&LIMITS);
        buffer = place(cx, limit + 1)?;
        let n = cx.rng.randrange_to(limit + 1);
        let mut bytes: Vec<u8> = WORDS.iter().copied().cycle().take(n as usize).collect();
        bytes.push(0);
        bytes.extend_from_slice(&cx.rng.randbytes((limit - n) as usize));
        cx.st.write(buffer, &bytes);
        obj.put(0x193C, &d(limit));
    }
    obj.put(0x1934, &d(buffer));
    obj.put(0x1938, &[0; 0x3C]);
    cx.st.write_sparse(a, &obj);
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "edit-field-memory" => {
            let a = place(cx, SIZE)?;
            let bytes = cx.rng.randbytes(SIZE as usize);
            cx.st.write(a, &bytes);
            return int(a);
        }
        "edit-field-made" => return int(made(cx, edge)?),
        "edit-field-parent" => {
            if edge == Some(2) || edge.is_none() && cx.rng.random() < 0.1 {
                return int(0);
            }
            return int(parent(cx, edge)?);
        }
        "edit-field-shown" => return int(shown(cx, edge)?),
        _ => {}
    }
    let a = shown(cx, None)?;
    let n = keys(cx).text_length;
    let (width, height) = keys(cx).size;
    match base {
        "edit-field-defaults" => {
            let mut data = whole(&[0; 0xA4]);
            let e = edge_or_randrange(cx, edge, 3);
            let other = keys(cx).parent;
            let choices = [(0, 0), (a, 0), (other, a), (0, a), (other, 0)];
            let held = match edge {
                Some(_) => choices[e],
                None => cx.rng.choice(&choices),
            };
            data.put(0x68, &words(&[held.0, held.1]));
            Ok(Val::Bytes(data))
        }
        "edit-field-x" | "edit-field-y" => {
            let size = if base == "edit-field-x" { width } else { height };
            let e = edge_or_randrange(cx, edge, 5);
            let v = match edge {
                None => {
                    let inside = cx.rng.randrange_to(size);
                    let before = cx.rng.randrange(-30, 0);
                    let past = size + cx.rng.randrange_to(30);
                    cx.rng.choice(&[0, inside, size - 1, before, past])
                }
                Some(_) => {
                    let inside = cx.rng.randrange_to(size.max(1));
                    [0, inside, size - 1, -5, size + 7][e]
                }
            };
            int(v & M32)
        }
        "edit-field-wrapped" | "edit-field-wrapped-or-none" => {
            if base == "edit-field-wrapped-or-none" && (edge == Some(1) || edge.is_none() && cx.rng.random() < 0.3) {
                keys(cx).wrapped_count = Some(1);
                return int(0);
            }
            let starts = keys(cx).starts.clone();
            let at = place(cx, 4 * starts.len() as i64)?;
            cx.st.write(at, &words(&starts));
            keys(cx).wrapped_count = Some(starts.len() as i64);
            int(at)
        }
        "edit-field-wrapped-count" => {
            let k = keys(cx);
            int(k.wrapped_count.unwrap_or(k.starts.len() as i64))
        }
        "edit-field-at" => {
            let e = edge_or_randrange(cx, edge, 3);
            let inside = cx.rng.randrange_to(n + 1);
            int([0, n, inside][e])
        }
        // Room for a line a character (the callers' locals are 0x400 lines).
        "edit-field-lines-out" => int(place(cx, 4 * (n + 2))?),
        "edit-field-out" => int(place(cx, 4)?),
        "edit-field-character" => {
            let e = edge_or_randrange(cx, edge, 8);
            // Ctrl's control characters with their keys, Backspace's, the typed characters with
            // theirs, the keypad's keys without one.
            let pairs = [
                (3, 0x20043),
                (0x16, 0x20056),
                (0x18, 0x20058),
                (8, 8),
                (cx.rng.choice(&[0x41, 0x7A, 0x20, 0x35]), cx.rng.choice(&[0x41, 0x10041, 0x20, 0x35])),
                (0, cx.rng.choice(&[0x60, 0x65, 0x69, 0x6A, 0x6B, 0x6C, 0x6D, 0x6E, 0x6F, 0x25, 0x20025])),
                (cx.rng.choice(&[-23, -128, 0x7F, 0x1B, 0xD]), cx.rng.choice(&[0xDE, 0x1B, 0xD, 0x40041])),
                (cx.rng.choice(&[0x61, 0x2E]), cx.rng.choice(&[0x20041, 0x2003C])),
            ];
            let (ch, key) = match edge {
                Some(_) => pairs[e],
                None => cx.rng.choice(&pairs),
            };
            keys(cx).character_key = Some(key);
            int(ch & M32)
        }
        "edit-field-character-key" => int(keys(cx).character_key.unwrap_or(0x41)),
        "edit-field-key" => {
            let key = edge_or_choice(cx, edge, &[8, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x2E, 9, 0x6A, 0x63, 0x41]);
            let flags = cx.rng.choice(&[0, 0, 0x10000, 0x20000, 0x30000, 0x40000]);
            int(key | flags)
        }
        _ => panic!("engine_edit_field_input: no kind {base}"),
    }
}

// The clipboard's texts that its paste can read: none, a word, and one longer than the limits of
// most of the game's fields.
const CLIPBOARD_TEXTS: [&[u8]; 3] = [b"", b"pasted", b"a longer text from the clipboard than a name takes"];

/// Code that writes `text` and its NUL at eax, keeping every register.
fn put_text(text: &[u8]) -> Vec<String> {
    let mut out: Vec<String> = text.iter().enumerate().map(|(k, ch)| format!("mov byte ptr [eax+{k}], {ch}")).collect();
    out.push(format!("mov byte ptr [eax+{}], 0", text.len()));
    out
}

/// The Win32 calls of the edit field's character, which the platform answers (hle/src/user32.cpp,
/// k32_memory.cpp): the clipboard opens or not, gives a block of its text or none; a block is had or
/// not, and locks (a block's handle is its address) or not; MessageBeep beeps.
fn imports() -> Vec<(String, Guest)> {
    let boolean = || answers::one_of(&[0, 1], "the clipboard opens or not");
    let mut out: Vec<(String, Guest)> = vec![
        ("OpenClipboard".to_owned(), g(1, rl(&["and eax, 1", "ret 4"])).returns(boolean())),
        ("CloseClipboard".to_owned(), g(0, rl(&["and eax, 1", "ret"])).returns(boolean())),
        ("EmptyClipboard".to_owned(), g(0, rl(&["and eax, 1", "ret"])).returns(boolean())),
        ("MessageBeep".to_owned(), g(1, rl(&["and eax, 1", "ret 4"])).returns(boolean())),
    ];
    // A block of GlobalAlloc's size from the tester's heap, or none.
    out.push((
        "GlobalAlloc".to_owned(),
        g(2, cat(&[&rl(&["test al, 7", "jz 1f", "push ecx", "push edx", "mov ecx, dword ptr [esp+16]"]), &alloc(false), &l(&["pop edx", "pop ecx", "jmp 2f", "1:", "xor eax, eax", "2:", "ret 8"])]))
            .returns(answers::pointer("a block of the heap", true)),
    ));
    // A block's address (its handle), or none where it does not lock.
    out.push((
        "GlobalLock".to_owned(),
        g(1, rl(&["test al, 7", "jz 1f", "mov eax, dword ptr [esp+4]", "jmp 2f", "1:", "xor eax, eax", "2:", "ret 4"])).returns(answers::pointer("the block locked", true)),
    ));
    out.push(("GlobalUnlock".to_owned(), g(1, rl(&["and eax, 1", "ret 4"])).returns(boolean())));
    out.push((
        "SetClipboardData".to_owned(),
        g(2, rl(&["test al, 7", "jz 1f", "mov eax, dword ptr [esp+8]", "jmp 2f", "1:", "xor eax, eax", "2:", "ret 8"])).returns(answers::pointer("the block given", true)),
    ));
    // A block of one of the clipboard's texts, or none (no text there).
    let mut body = l(&["and eax, 3", "push ecx", "push edx", "push ebx", "mov ebx, eax", "test ebx, ebx", "jz 9f", "mov ecx, 0x40"]);
    body.extend(alloc(false));
    body.extend(l(&["test eax, eax", "jz 9f"]));
    for (k, text) in CLIPBOARD_TEXTS.iter().enumerate() {
        let last = k == CLIPBOARD_TEXTS.len() - 1;
        if !last {
            body.push(format!("cmp bl, {}", k + 1));
            body.push(format!("jne {}f", k + 11));
        }
        body.extend(put_text(text));
        body.push("jmp 8f".to_owned());
        if !last {
            body.push(format!("{}:", k + 11));
        }
    }
    body.extend(l(&["9:", "xor eax, eax", "8:", "pop ebx", "pop edx", "pop ecx", "ret 4"]));
    out.push(("GetClipboardData".to_owned(), g(1, cat(&[&rl(&[]), &body])).returns(answers::pointer("a block of the clipboard's text", true))));
    out
}

fn kinds() -> Vec<KindDecl> {
    let g = join(&[&["thiscall0", "thiscall1", "thiscall2", "thiscall4", "cdecl1", "cdecl2"], drawing::GUEST_NAMES, engine_fonts::NAMES]);
    vec![
        kind("edit-field-memory", 1, &g),
        kind("edit-field-made", 3, &g),
        kind("edit-field-parent", 3, &g),
        kind("edit-field-shown", 9, &g).wide(),
        kind("edit-field-defaults", 3, &g),
        kind("edit-field-x", 5, &g),
        kind("edit-field-y", 5, &g),
        kind("edit-field-wrapped", 1, &g),
        kind("edit-field-wrapped-or-none", 2, &g),
        kind("edit-field-wrapped-count", 1, &g),
        kind("edit-field-at", 3, &g),
        kind("edit-field-lines-out", 1, &g),
        kind("edit-field-out", 1, &g),
        kind("edit-field-character", 8, &g),
        kind("edit-field-character-key", 1, &g),
        kind("edit-field-key", 12, &g),
    ]
}

pub fn module() -> Module {
    let mut m = civ3_gen_engine::common::module("engine_edit_field_input", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_edit_field_input", import_stubs: imports(), ..Contribution::default() });
    m
}
