//! engine_surface_text.py: fonts and bounded text spans passed to the surface adapters.
//!
//! `drawing-run-lists` needs engine_picker's picker, whose crate sits above this one: that crate
//! registers the kind with `run_lists`.

use civ3_gen::args::{Kind, Val};
use civ3_gen::pack::{pack, pack_into};
use civ3_gen::state::{Sparse, M32};
use civ3_gen::toml;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::LOG_HASH;
use civ3_gen_stubs::guest::{cat, g, l, rl, Guest};
use civ3_gen_stubs::marks::ui::drawing::observe_rectangles;
use civ3_gen_stubs::marks::ui::engine_text::PICKER_ANSWER;
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::text;
use std::collections::HashMap;
use std::path::Path;
use std::sync::OnceLock;

use crate::common::*;
use crate::{drawing, engine_fonts};

const SURFACE_NAMES: &[&str] = &["surface_no_delegate", "form_surface_delegate", "surface_text_hook"];
// A drawn text's x, y, width or height (drawing-coordinate): what the text drawing's callers
// compute from a form's or window's place and size, offsets and measured widths, unchecked, or
// the constants they pass (0 to 0x400).
const COORDINATE_EDGES: [i64; 8] = [0, 1, -1, 0x400, 1023, 767, -0x80000000, 0x7FFFFFFF];
// Where a text's pointer is in what the games pass, before it: a city's name (cities[]+0x1e0)
// is the farthest in; and after it, the rest of a city (0x544 bytes): unwritten, no other
// object's.
const TEXT_PAD: i64 = 0x200;
const TEXT_TAIL: i64 = 0x400;
// The adapters the text flows call with a line's count, less than the text's strlen
// (text_flow.cpp, wrapped).
const PARTIAL_COUNTS: [&str; 3] = ["surface_draw_text", "surface_draw_text_centered", "surface_draw_text_right"];

/// The module's guests: drawing's, the fonts' and its own.
pub fn guests() -> Vec<&'static str> {
    let mut names = engine_fonts::guests();
    names.extend_from_slice(SURFACE_NAMES);
    names
}

/// The stack input (s<n>) that takes the text's count, of the functions in civ3/overrides.toml
/// with a drawing-text-count.
fn count_slot(function: &str) -> Option<&'static str> {
    static SLOTS: OnceLock<HashMap<String, &'static str>> = OnceLock::new();
    let slots = SLOTS.get_or_init(|| {
        let root = match std::env::var_os("CIV3_REPO") {
            Some(r) => r.into(),
            None => Path::new(env!("CARGO_MANIFEST_DIR")).ancestors().nth(4).unwrap().to_owned(),
        };
        let table = toml::parse(&std::fs::read_to_string(std::path::PathBuf::from(root).join("civ3/overrides.toml")).unwrap());
        let mut out = HashMap::new();
        for (name, e) in &table.items {
            let Some(args) = e.as_table().and_then(|e| e.get("args")).and_then(|a| a.as_array()) else { continue };
            let stack: Vec<&str> = args.iter().map(|a| a.as_str().unwrap()).filter(|a| !(a.starts_with("ecx=") || a.starts_with("edx=") || a.starts_with("eax="))).collect();
            if let Some(k) = stack.iter().position(|a| *a == "drawing-text-count") {
                out.insert(name.clone(), &*Box::leak(format!("s{k}").into_boxed_str()));
            }
        }
        out
    });
    slots.get(function).copied()
}

/// The `ctx` keys of the kinds.
#[derive(Default)]
struct Keys {
    text_length: i64,
    /// `"text_flow" in ctx`: x, y, width, used and the held text.
    flow: Option<(i64, i64, i64, i64, &'static [u8])>,
    /// `ctx.pop("run-surface", False)`.
    run_surface: bool,
    markup_length: i64,
    scan_length: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

fn callbacks() -> Vec<(String, Guest)> {
    vec![
        // The surface's slot 4, the surface it stands for: none for the engine's own
        // (0x005f9930), the form for a form's (0x00416080).
        ("surface_no_delegate".to_owned(), g(0, l(&["xor eax, eax", "ret"])).this().returns(answers::one_of(&[0], "the engine's surface stands for no other"))),
        ("form_surface_delegate".to_owned(), g(0, l(&["lea eax, [ecx-0x274]", "ret"])).this().returns(answers::pointer("a form's surface stands for its form", false))),
        // The surface's text hook (+0x0c), cdecl (text, x, y, length): what it returns other
        // than 0 the text drawing returns instead of drawing.
        ("surface_text_hook".to_owned(), g(4, rl(&["ret"])).returns(answers::span(-(1 << 31), (1 << 31) - 1, "the drawn text's x, or 0 to draw it"))),
    ]
}

/// A surface's links' or drop-downs' spots (a table at 0x0b4 or 0x254) as its reset (to `reset`
/// entries, surface_reset_links' 0x50 and surface_reset_dropdowns' 10) and adds leave them: up
/// to `most` of the `added`, the table grown by tens past its reset's.
fn spots(cx: &mut Cx, added: i64, most: i64, reset: i64) -> R<[u8; 0x60]> {
    let count = added.min(most);
    let capacity = reset.max((count + 9) / 10 * 10);
    let mut entries = 0;
    if capacity != 0 {
        let block = place(cx, 4 + 0x20 * capacity)?;
        entries = block + 4;
        cx.st.write(block, &d(capacity));
        let mut data = vec![0u8; (0x20 * capacity) as usize];
        for i in 0..capacity as usize {
            pack_into("<I", &mut data, 0x20 * i, &[cx.places["region_entry_vtable"]]);
        }
        for i in 0..count as usize {
            let (x, y) = (cx.rng.randrange(-256, 1025), cx.rng.randrange(-256, 769));
            let (w, h) = (cx.rng.randrange_to(257), cx.rng.randrange_to(257));
            let detail = cx.rng.randrange_to(2);
            let id = cx.rng.randrange(-1, 40);
            pack_into("<4iIi", &mut data, 0x20 * i + 4, &[x, y, x + w, y + h, detail, id]);
        }
        cx.st.write(entries, &data);
    }
    let mut regions = [0u8; 0x60];
    pack_into("<Iii", &mut regions, 0, &[cx.places["region_map_vtable"], -1, -1]);
    pack_into("<i", &mut regions, 0x18, &[-1]);
    pack_into("<I", &mut regions, 0x48, &[5]);
    pack_into("<IiiI", &mut regions, 0x50, &[entries, capacity, count, 1000]);
    Ok(regions)
}

/// A text the text adapters' callers pass with its strlen, never none: every direct call
/// measures it first (repne scasb), and the others pass a buffer or a local. It goes at the end
/// of a block of its own, as a name in a record would (TEXT_PAD), so the bytes before it are no
/// other object's.
fn text_value(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, 6);
    let mut s = if e < 4 {
        // The tuple's random text is drawn whichever it takes.
        let random = text(cx.rng, 0x100);
        match e {
            0 => Vec::new(),
            1 => b"Rome".to_vec(),
            2 => random,
            _ => b"Monarchy {Bronze Working}".to_vec(),
        }
    } else {
        let n = cx.rng.randrange(1, 65);
        text(cx.rng, n)
    };
    for b in &mut s {
        if *b == 0 {
            *b = b'x';
        }
    }
    let block = place(cx, TEXT_PAD + s.len() as i64 + 1 + TEXT_TAIL)?;
    let length = s.len() as i64;
    s.push(0);
    cx.st.write(block + TEXT_PAD, &s);
    if length != 0 {
        // The games' were all a city's or a difficulty's name; the callers' others are the text
        // buffer's (0x00cab2d8) and their own, longer than a name's field.
        reached_bytes(cx, block + TEXT_PAD, "the callers' texts are their buffers' (0x00cab2d8), not only names", length + 1);
    }
    keys(cx).text_length = length;
    Ok(block + TEXT_PAD)
}

pub fn value_int(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<i64> {
    value(cx, base, edge).map(|v| v.int())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "drawing-text" => int(text_value(cx, edge)?),
        "drawing-text-count" => {
            // strlen of the text, which every caller passes (or its own count, which its callers
            // gave as strlen), or a wrapped line's count, less.
            let n = keys(cx).text_length;
            if n != 0 && edge.is_none() && PARTIAL_COUNTS.contains(&cx.ctx.function.as_str()) && cx.rng.randrange_to(4) == 0 {
                return int(cx.rng.randrange(1, n));
            }
            if n == 0 {
                if let Some(slot) = count_slot(&cx.ctx.function) {
                    reached(cx, slot, "the callers measure texts the game's files and formats give, an empty label among them");
                }
            }
            int(n)
        }
        "drawing-label-or-null" => {
            // A label text_buffer_check_ptr gives: none for a pointer past the text buffer.
            if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(8) == 0 {
                reached(cx, "s1", "text_buffer_check_ptr (0x0060f6a0), whose result all eight callers pass, gives none for a label past the text buffer");
                return int(0);
            }
            int(text_value(cx, None)?)
        }
        // The callers pass a local's or an object's rectangle (lea), never none.
        "drawing-text-rect" => drawing::value(cx, "drawing-rect-or-null", Some(2)),
        "drawing-coordinate" => {
            if let Some(e) = edge {
                return int(COORDINATE_EDGES[e] & M32);
            }
            let r = cx.rng.random();
            let v = if r < 0.85 { cx.rng.randrange(-64, 1100) } else { cx.rng.getrandbits(32) - (1 << 31) };
            int(v & M32)
        }
        "drawing-flow-state" | "drawing-flow-buffer" => {
            if keys(cx).flow.is_none() {
                let used = cx.rng.choice(&[0, 32]);
                let (x, y) = (cx.rng.randrange(-16, 17), cx.rng.randrange(-16, 17));
                let width = if edge == Some(0) { 0 } else { cx.rng.choice(&[12, 40, 64, 300]) };
                let held: &'static [u8] = if used != 0 && edge != Some(0) { b"held\0" } else { b"\0" };
                keys(cx).flow = Some((x, y, width, used, held));
            }
            let (x, y, width, used, held) = keys(cx).flow.unwrap();
            if base == "drawing-flow-state" {
                return Ok(Val::Bytes(whole(&words(&[x, y, width, used]))));
            }
            let mut result = Sparse::new(0x43C);
            result.put(0, held);
            Ok(Val::Bytes(result))
        }
        "drawing-flow-rect" => {
            // A rectangle narrow enough for some texts to wrap, or wide.
            let a = place(cx, 16)?;
            let (left, top) = (cx.rng.randrange(-8, 200), cx.rng.randrange(-8, 200));
            let width = cx.rng.choice(&[12, 40, 64, 300]);
            let height = cx.rng.choice(&[16, 64, 200]);
            cx.st.write(a, &words(&[left, top, left + width, top + height]));
            int(a)
        }
        "drawing-flow-surface" => {
            let a = value_int(cx, "drawing-markup-surface", edge)?;
            let indent = cx.rng.choice(&[0, 8]);
            cx.st.write(a + 0x14, &words(&[indent, indent]));
            int(a)
        }
        "drawing-markup-surface" => {
            let a = value_int(cx, "drawing-text-surface", edge)?;
            let wrapped = cx.rng.randrange_to(2);
            cx.st.write(a + 0x40, &d(wrapped));
            if cx.rng.randrange_to(2) != 0 {
                let arrow = drawing::value_int(cx, "drawing-sprite", Some(2))?;
                cx.st.write(a + 0x54, &d(arrow));
            }
            // The engine's surface's vtable as far as the drawing reads it, and its spots as
            // surface_init's reset leaves them, none added yet (run_surface adds some).
            write_table(cx, a, &[(0x10, "surface_no_delegate")])?;
            if !std::mem::take(&mut keys(cx).run_surface) {
                let links = spots(cx, 0, 0x28, 0x50)?;
                cx.st.write(a + 0xB4, &links);
                let drops = spots(cx, 0, 20, 10)?;
                cx.st.write(a + 0x254, &drops);
            }
            int(a)
        }
        "drawing-run-surface" => int(run_surface(cx, edge)?),
        "drawing-plain-length" => {
            let n = keys(cx).markup_length;
            int(if edge == Some(0) { n } else { cx.rng.randrange_to(n + 1) })
        }
        "drawing-text-surface" => {
            engine_fonts::world(cx, 4)?;
            let a = drawing::value_int(cx, "drawing-surface-live", edge)?;
            for i in 0..4 {
                let font = if edge != Some(0) { engine_fonts::font_live(cx)? } else { 0 };
                cx.st.write(a + 0x5C + i * 4, &d(font));
            }
            int(a)
        }
        "drawing-markup-text" | "drawing-run-text" => {
            const TEXTS: [&[u8]; 12] = [
                b"", b"ordinary words and spaces", b"{bold} [italic]", b"$LINK<label=target>", b"$DROPDOWN0choice~", b"$DROPLINK1choice~", b"literal $$ {{ [[ ]] }} ~~ end",
                b"$DROPLINK1choice=target>~", b"$DROPLINK1choice=target>~long initialized tail", b"{first [second] third} and last", b"dollar $unknown command",
                b"\tcolumn one\tcolumn two",
            ];
            // Not the label whose skip at its `=` passes the text's end: the original then reads
            // on past it (docs/re/departures.md, "Drop-down labels that run past the text"), and
            // stops where the bytes after it give a mark, or faults. Nor none: every caller
            // draws a run of one byte or more (the adapters return before a count of 0). And a
            // link to a numbered target, as $LINKn expands one (process_text_snippet).
            const RUN_TEXTS: [&[u8]; 11] = [
                b"ordinary words and spaces", b"{bold} [italic]", b"$LINK<label=target>", b"$DROPDOWN0choice~", b"$DROPLINK1choice~", b"literal $$ {{ [[ ]] }} ~~ end",
                b"$DROPLINK1choice=target>~long initialized tail", b"{first [second] third} and last", b"dollar $unknown command", b"\tcolumn one\tcolumn two",
                b"see $LINK<Bronze Working=17> first",
            ];
            let t = if base == "drawing-run-text" { cx.rng.choice(&RUN_TEXTS) } else { cx.rng.choice(&TEXTS) };
            let a = string(cx, t)?;
            keys(cx).markup_length = t.len() as i64;
            int(a)
        }
        "drawing-markup-length" => int(keys(cx).markup_length),
        "drawing-text-available" => {
            let a = place(cx, 4)?;
            let v = cx.rng.choice(&[-1, 0, 1, 7, 8, 16, 24, 64, 320]);
            cx.st.write(a, &d(v));
            int(a)
        }
        "drawing-text-lines" => {
            let n = 4 * (keys(cx).markup_length + 1);
            let a = place(cx, n)?;
            cx.st.write(a, &vec![0u8; n as usize]);
            int(if edge == Some(0) { 0 } else { a })
        }
        "drawing-text-line-count" => {
            let a = place(cx, 4)?;
            cx.st.write(a, &d(0));
            int(if edge == Some(0) { 0 } else { a })
        }
        "drawing-scan-text" => {
            const TEXTS: [&[u8]; 16] = [
                b"", b"ordinary text", b"{bold} [italic]", b"$LINK<target>", b"~choice=label", b"}}]]{{[[", b"[italic]", b"]closed", b"}closed", b"=link", b"a{", b"a}", b"a[", b"a]", b"a$",
                b"a~=",
            ];
            let t = wrapped_or_choice(cx, edge, &TEXTS);
            let a = string(cx, t)?;
            keys(cx).scan_length = t.len() as i64;
            int(a)
        }
        "drawing-scan-count" => {
            let n = keys(cx).scan_length;
            let a = place(cx, 4)?;
            let v = if edge.is_some() { n } else { cx.rng.randrange_to(n + 1) };
            cx.st.write(a, &d(v));
            int(a)
        }
        _ => panic!("engine_surface_text: no kind {base}"),
    }
}

/// `drawing-run-lists`: the text's drop-down lists (text_param_lists): mostly none, or a picker
/// at the index the texts' drop-downs name (0 and 1). `picker` is engine_picker's
/// `picker(rng, lay, st, None, places, guests, ctx, True)`.
pub fn run_lists(cx: &mut Cx, picker: fn(&mut Cx) -> R<i64>) -> R<Val> {
    cx.lay.compact = true;
    let mut lists = whole(&[0; 0x50]);
    for k in [0, 1] {
        if cx.rng.random() < 0.4 {
            lists.put(8 * k, &d(picker(cx)?));
            // Its choice's name, which picker_selected_text's stub gives.
            let name = place(cx, 8)?;
            let chosen: &[u8] = cx.rng.choice(&[&b"Rome\0"[..], b"x\0", b"Regent\0"]);
            cx.st.write(name, chosen);
            cx.st.write(PICKER_ANSWER, &d(name));
        }
    }
    Ok(Val::Bytes(lists))
}

fn colour(cx: &mut Cx, shadow: bool) -> i64 {
    let r = cx.rng.random();
    if shadow && r < 0.3 {
        return -1;
    }
    if shadow && r < 0.4 {
        return 0xFF;
    }
    if r < 0.7 {
        return cx.rng.choice(&[0, 1, 0x50, 0xFF]);
    }
    0x80000000 | cx.rng.randrange_to(0x10000)
}

/// A text surface as the text's drawing finds it: the markup surface's, or one of a form (its
/// surface at 0x274, which stands for the form); the state the last run left (a style, a
/// drop-down it ended at the end of, the drop-down's index or the constructor's -1; none in a
/// link's tag or a drop-down's label, which a line's run can end in too, but whose next marks
/// the texts here skip past their end), the links and drop-downs drawn since their reset, its
/// styles' fonts, colours (by index, or RGB with bit 31; -1 for the first style's), shadows
/// (none, 0xff, by index or RGB) and offsets, and its text hook or none.
fn run_surface(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let e = edge_or_randrange(cx, edge, 8);
    cx.lay.compact = true;
    keys(cx).run_surface = true;
    let mut a = value_int(cx, "drawing-markup-surface", None)?;
    if e & 1 != 0 {
        let form = place(cx, 0x274 + 0x2B8)?;
        // The surface's bytes, with the fields the kinds under it wrote after them
        // (read_written takes a single write).
        let mut surface = read(cx, a, 0x2B8);
        for k in [0x40, 0x54, 0x5C, 0x60, 0x64, 0x68] {
            let field = read(cx, a + k as i64, 4);
            surface[k..k + 4].copy_from_slice(&field);
        }
        cx.st.write(form + 0x274, &surface);
        a = form + 0x274;
        write_table(cx, a, &[(0x10, "form_surface_delegate")])?;
    }
    cx.st.write(a + 0x40, &d(if e == 6 { 0 } else { 1 }));
    let style = cx.rng.choice(&[0, 0, 1, 2, 3]);
    cx.st.write(a + 0x30, &d(style));
    // A drop-down left at its end has the index of the digit its text gave (the texts' are 0
    // and 1).
    let ended = cx.rng.randrange_to(4) == 0;
    cx.st.write(a + 0x50, &d(if ended { 2 } else { 0 }));
    let index = if ended {
        cx.rng.randrange_to(2)
    } else {
        let any = cx.rng.randrange_to(10);
        cx.rng.choice(&[-1, 0, 1, any])
    };
    cx.st.write(a + 0x44, &d(index));
    let links = cx.rng.choice(&[0, 0, 1, 3, 39, 40, 41]);
    cx.st.write(a + 0xB0, &d(links));
    let added = if cx.rng.randrange_to(2) != 0 { links } else { cx.rng.randrange_to(links + 1) };
    let table_of_links = spots(cx, added, 0x28, 0x50)?;
    cx.st.write(a + 0xB4, &table_of_links);
    let added = cx.rng.choice(&[0, 1, 9, 19, 20, 21]);
    let drops = spots(cx, added, 20, 10)?;
    cx.st.write(a + 0x254, &drops);
    cx.st.write(a + 0x2B4, &d(added));
    for i in 1..4 {
        let font = if cx.rng.randrange_to(3) != 0 { engine_fonts::font_live(cx)? } else { 0 };
        if font != 0 {
            // Its metrics, the font table's sizes': its extra height (-1 for its line height)
            // and its baseline.
            let extra = cx.rng.choice(&[-1, -1, 0, 3]);
            let height = cx.rng.choice(&[16, 20, 28]);
            let baseline = cx.rng.choice(&[10, 12, 14, 22]);
            let mut bytes = pack("<ii", &[extra, height]);
            bytes.extend_from_slice(&d(baseline));
            cx.st.write(font + 8, &bytes);
        }
        cx.st.write(a + 0x5C + 4 * i, &d(font));
    }
    for i in 0..4 {
        let v = if i != 0 && cx.rng.randrange_to(2) != 0 { -1 } else { colour(cx, false) };
        cx.st.write(a + 0x6C + 4 * i, &d(v));
        let v = colour(cx, true);
        cx.st.write(a + 0x7C + 4 * i, &d(v));
        let v = cx.rng.choice(&[2, 2, 1, -1, 0]);
        cx.st.write(a + 0x8C + 4 * i, &d(v));
        let v = cx.rng.choice(&[2, 2, 1, -1, 0]);
        cx.st.write(a + 0x9C + 4 * i, &d(v));
    }
    let hook = if cx.rng.random() < 0.15 { entry(cx, "surface_text_hook") } else { 0 };
    cx.st.write(a + 0x0C, &d(hook));
    // The jgl surface's bits, which decide whether 0xff is a shadow, and jgl's screen format, by
    // which an RGB colour is converted.
    let jgl = word(cx, a + 4);
    if jgl != 0 {
        let fmt = word(cx, jgl + 0x18);
        let bits = cx.rng.choice(&[8, 16, 16]);
        let flag = cx.rng.randrange_to(2);
        cx.st.write(fmt, &words(&[bits, flag]));
    }
    let w = drawing::world(cx)?;
    let flag = cx.rng.randrange_to(2);
    cx.st.write(w.format + 4, &d(flag));
    Ok(a)
}

fn stubs() -> Vec<(String, Guest)> {
    // The adapter must select the requested font before reaching the renderer. The log also
    // observes these fields, which the renderer reads indirectly.
    let mut fonts = l(&["push eax", "push edx", &format!("mov edx, dword ptr [{LOG_HASH:#x}]")]);
    for i in 0..3 {
        fonts.extend(l(&[&format!("mov eax, dword ptr [ecx+{}]", 0x5C + i * 4), "xor edx, eax", "imul edx, edx, 0x1000193"]));
    }
    fonts.extend(l(&[&format!("mov dword ptr [{LOG_HASH:#x}], edx"), "pop edx", "pop eax"]));
    [("surface_text_width_n", 2), ("surface_draw_text_in_rect", 3), ("surface_draw_wrapped_text", 4), ("surface_draw_text_fit", 4), ("surface_draw_text_fit_in_rect", 2)]
        .into_iter()
        .map(|(name, n)| {
            let rectangles = if name.ends_with("in_rect") { observe_rectangles(&[1]) } else { Vec::new() };
            let body = cat(&[&fonts, &rectangles, &rl(&[&format!("ret {}", 4 * n)])]);
            (name.to_owned(), g(n, body).this().game().returns(answers::span(-(1 << 31), (1 << 31) - 1, "the resulting signed drawing position or width")))
        })
        .collect()
}

fn kinds() -> Vec<KindDecl> {
    let names = guests();
    const KINDS: [(&str, i64); 21] = [
        ("drawing-text-surface", 4), ("drawing-scan-text", 16), ("drawing-scan-count", 4), ("drawing-markup-surface", 4), ("drawing-markup-text", 4), ("drawing-markup-length", 4),
        ("drawing-text-available", 4), ("drawing-text-lines", 4), ("drawing-text-line-count", 4), ("drawing-flow-surface", 4), ("drawing-flow-state", 4), ("drawing-flow-buffer", 4),
        ("drawing-flow-rect", 4), ("drawing-run-surface", 8), ("drawing-plain-length", 4), ("drawing-run-text", 4), ("drawing-text", 4), ("drawing-text-count", 1),
        ("drawing-label-or-null", 2), ("drawing-text-rect", 1), ("drawing-coordinate", COORDINATE_EDGES.len() as i64),
    ];
    KINDS.iter().map(|(b, e)| kind(b, *e, &names)).collect()
}

pub fn module() -> Module {
    let mut m = crate::common::module("engine_surface_text", kinds(), |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_surface_text", game_stubs: stubs(), callbacks: callbacks(), ..Contribution::default() });
    m
}
