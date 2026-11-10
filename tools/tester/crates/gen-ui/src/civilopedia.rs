//! The Civilopedia's form and its entries (civ3/ui/civilopedia_form.cpp, civilopedia_entry.cpp,
//! civilopedia_section.cpp).
//!
//! - pedia-form: the game's one Civilopedia, at its global: its vtable's close (0x114) and redraw
//!   (0x124), its surface, fonts and art, its buttons' slots, the surface of the screen's size that its
//!   reading fills, the history, and its entries: the 17 sections' heads, each with its list box, and
//!   entries of every kind among them, in any order, as the reading's sort leaves them by name. Each
//!   kind's table of entries has the sections' heads by number. The entry shown is any of them, or none.
//! - pedia-entry, pedia-section: an entry of them that is no head, and a head; pedia-page-entry: an
//!   entry whose texts are read or not yet (-1), with the texts' file in the stdio world.
//! - pedia-index: an entry's place; pedia-chosen: a head shown, and a row of its list chosen: the one
//!   chosen before, or another.
//! - pedia-x, pedia-y, pedia-style, pedia-icon-form: where a page draws an entry, how (the styles its
//!   callers pass, 0 to 6), and the form a small picture is drawn on (the Civilopedia: every caller
//!   passes the form it draws on).
//! - pedia-form-x, pedia-form-y: the pointer, on and around the alphabet; pedia-key-code, pedia-button:
//!   a key and a button's id (the second page's only with an entry shown, as the button is hidden
//!   without one; Return's and Escape's -1 and -2).
//! - pedia-list, pedia-list-rect, pedia-list-capacity: a head's list box, where it goes and how many
//!   rows it takes (no more than its values' array holds, where it has one).
//! - pedia-text-file, pedia-text-key, pedia-reader, pedia-out: a text file of sections in the stdio
//!   world, a section's key (or one it has not), a text reader constructed and set up, and where the
//!   paragraphs' array and count go.
//! - pedia-section-memory, pedia-section-number, pedia-form-memory, pedia-form-surface: what the
//!   constructors are given, and the form by its surface's part.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::{begin, font, list_box_bytes_of, Row};
use civ3_gen_controls::engine_controls::{mouse_x, mouse_y, MOUSE_WHY};
use civ3_gen_core::registry::{KindDecl, Module, ReachedArg};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::engine_regions::{self, Regions};
use civ3_gen_engine::{drawing, engine_menus, engine_surface_text};
use civ3_gen_units::{place as place_bytes, place_sparse};
use civ3_gen_world::cx::Cx;

use crate::advisor_tree::{art, form_surface};
use crate::interface_art::text_file;

const FORM_SIZE: usize = 0x917C;
const ENTRY_SIZE: usize = 0x12C;
const SECTION_SIZE: usize = 0x820;
// A head's list box: the list box's class with a value of each row (TaggedListBox), its form and its
// list's part.
const LIST: usize = 0x138;
const LIST_SHAPE: (usize, usize, usize) = (0x6E8, 0x74, 0x5EC);
const SECTIONS: usize = 0x11;
// Each section's own kind and the kinds it lists (civilopedia_read's table).
const SECTION_KINDS: [(i64, i64); SECTIONS] = [
    (0xF, 0x2000), (0xD, 0x1000), (0xD, 0x40), (0xD, 0x400), (0xD, 0x800), (0xD, 0x20), (0xD, 0x10), (0xD, 0x200), (0xD, 0x80),
    (0xD, 0x100), (0xD, 0x4000), (0xD, 1), (0xD, 0x1FFF), (0xE, 2), (0xE, 4), (0xE, 8), (0xE, 0xE),
];
const NAMES: [&[u8]; 10] =
    [b"Alphabet", b"The Wheel", b"the republic", b"zebra", b"Bronze Working", b"\xc9cole", b"Monarchy", b"Yurt", b"T", b"A long name of an entry that is cut to fit"];
const KEYS: [&[u8]; 4] = [b"TECH_Bronze_Working", b"PRTO_Warrior", b"GCON_Cities", b"BLDG_Palace"];
const TEXT_PATH: &[u8] = b"t\\pedia.txt";
const TEXT_KEYS: [&[u8]; 6] = [b"GCON_Cities", b"DESC_GCON_Cities", b"PRTO_Warrior", b"TECH_Empty", b"TECH_Long", b"GCON_None"];
const ENTRY_SLOTS: Slots = &[(0x0, "thiscall1"), (0x4, "thiscall0"), (0x8, "thiscall0"), (0xC, "thiscall2"), (0x10, "thiscall3"), (0x14, "thiscall0")];

#[derive(Clone)]
struct Pedia {
    form: i64,
    // Each entry's address and kind, in the entries' order, and the heads' places by number.
    entries: Vec<(i64, i64)>,
    heads: Vec<i64>,
}

/// The texts' file: sections whose lines start paragraphs ('^') or go on, ending at an empty line, at
/// the next section or at the file's end.
fn texts() -> Vec<u8> {
    let mut out = Vec::new();
    out.extend_from_slice(b"; the Civilopedia\r\n#GCON_Cities\r\nCities\r\n^A city is where\r\nyour people live.\r\n^\r\n^It grows\r\nwith food\r\nand time.\r\n\r\n");
    out.extend_from_slice(b"#DESC_GCON_Cities\r\n^^More of cities.\r\nMuch more.\r\n#PRTO_Warrior\r\nplain first\r\nplain second\r\n^then a paragraph\r\n");
    out.extend_from_slice(b"#TECH_Empty\r\n\r\n#TECH_Bronze_Working\r\n^One line.\r\n#DESC_TECH_Bronze_Working\r\n");
    // A line longer than the reader takes at once (0x1fe bytes), as the game's file has: read in parts.
    out.extend_from_slice(b"#TECH_Long\r\n^A history\r\n");
    for k in 0..70 {
        out.extend_from_slice(format!("word{k} and ").as_bytes());
    }
    out.extend_from_slice(b"its end.\r\n^\r\n#BLDG_Palace\r\n^Last\r\nlines");
    out
}

/// A text's paragraphs as an entry holds them once read: an array of strings, or none.
fn paragraphs(cx: &mut Cx) -> R<(i64, i64)> {
    let n: i64 = cx.rng.choice(&[0, 0, 1, 3]);
    if n == 0 {
        return Ok((0, 0));
    }
    let mut lines = Vec::new();
    for _ in 0..n {
        let line: &[u8] = cx.rng.choice(&[&b"^A paragraph of the text."[..], b"A plain line.", b"^", b"^{Bold} and $LINK<a link=GCON_Cities>."]);
        lines.push(string(cx, line)?);
    }
    Ok((place_bytes(cx, &words(&lines))?, n))
}

fn links(cx: &mut Cx, count: i64) -> R<i64> {
    let n = cx.rng.choice(&[0, 1, 3, 9]);
    let mut next = 0;
    for _ in 0..n {
        let stale = cx.rng.getrandbits(32);
        let to = cx.rng.randrange_to(count);
        next = place_bytes(cx, &words(&[stale, next, to, stale]))?;
    }
    Ok(next)
}

fn name_field(text: &[u8]) -> Vec<u8> {
    let mut bytes = text.to_vec();
    bytes.truncate(0x3F);
    bytes.resize(0x40, 0);
    bytes
}

/// The Civilopedia, made once a state.
fn pedia(cx: &mut Cx) -> R<Pedia> {
    if let Some(p) = cx.ctx.get::<Pedia>() {
        return Ok(p.clone());
    }
    hold_allocations(cx);
    drawing::world(cx)?;
    let form = cx.places["civilopedia"];
    art(cx)?;
    // The entries' kinds: the heads, one of each kind that a section lists (a head's page with a letter
    // chosen reads the last entry it lists, which the original takes for granted: 0x004d620b), and more
    // of any, the invalid entry's among them.
    let mut kinds: Vec<(i64, Option<usize>)> = (0..SECTIONS).map(|n| (SECTION_KINDS[n].0, Some(n))).collect();
    kinds.extend((0..=0xC).map(|k| (k, None)));
    let others = cx.rng.choice(&[1, 6, 20]);
    for _ in 0..others {
        kinds.push((cx.rng.choice(&[0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0xA, 0xB, 0xC, 0x10]), None));
    }
    cx.rng.shuffle(&mut kinds);
    let count = kinds.len() as i64;
    let vtable = table(cx, ENTRY_SLOTS)?;
    let mut entries = Vec::new();
    let mut heads = vec![0; SECTIONS];
    let mut names: Vec<&'static [u8]> = Vec::new();
    let mut listed = vec![false; kinds.len()];
    for (i, (kind, number)) in kinds.iter().enumerate() {
        let mut e = Sparse::new(if number.is_some() { SECTION_SIZE } else { ENTRY_SIZE });
        e.put(0, &d(vtable));
        let name: &'static [u8] = cx.rng.choice(&NAMES);
        names.push(name);
        e.put(4, &name_field(name));
        let key = if i < KEYS.len() { KEYS[i].to_vec() } else { format!("KEY_{i}").into_bytes() };
        e.put(0x44, &name_field(&key));
        for at in [0x84, 0xC4] {
            let icon: &[u8] = cx.rng.choice(&[&b""[..], b"art\\civilopedia\\icons\\x.pcx"]);
            e.put(at, &name_field(icon));
        }
        e.put(0x104, &[u8::from(cx.rng.random() < 0.3), 0, 0, 0]);
        let (description, description_count) = paragraphs(cx)?;
        let (text, text_count) = paragraphs(cx)?;
        let record = match number {
            Some(n) => *n as i64,
            None => cx.rng.randrange_to(4),
        };
        e.put(0x108, &words(&[i as i64, *kind, record, description, description_count, text, text_count, links(cx, count)?, 0]));
        if let Some(n) = number {
            heads[*n] = i as i64;
            e.put(0x12C, &d(SECTION_KINDS[*n].1));
            let paged = cx.rng.random() < 0.5;
            listed[i] = cx.rng.random() < 0.5;
            e.put(0x130, &[cx.rng.choice(&[b'A', b'B', b'M', b'T', b'Z', b'[']), u8::from(paged), u8::from(listed[i]), 0]);
            e.put(0x134, &d(cx.rng.choice(&[-1, -1, 0, 3])));
        }
        entries.push((e, *kind));
    }
    // The heads' list boxes: of the entries each lists, where its list is made.
    let mut placed = Vec::new();
    for (i, (mut e, kind)) in entries.into_iter().enumerate() {
        if let Some(n) = heads.iter().position(|h| *h == i as i64) {
            let listed = listed[i];
            // Its rows, once made; before, the one row that its first add leaves the rows' cursor on,
            // which list_box_add's stub does not add.
            let rows: Vec<Row> = if listed {
                kinds.iter().enumerate().filter(|(j, (k, _))| *j != i && SECTION_KINDS[n].1 & (1 << k) != 0).map(|(j, _)| (j as i64, names[j], 1)).collect()
            } else {
                vec![(0, names[0], 1)]
            };
            let slots: Slots = &[(0x4, "thiscall1"), (0x8, "thiscall0")];
            let list = list_box_bytes_of(cx, None, Some(rows), slots, LIST_SHAPE)?;
            for (at, bytes) in list.runs() {
                e.put(LIST + at, bytes);
            }
            let capacity = if listed { count } else { 0 };
            let values = if listed { place(cx, 4 * count)? } else { 0 };
            e.put(LIST + 0x60, &words(&[values, 0, capacity, form]));
            // Its look, the clear's or as its page's first drawing left it.
            e.put(LIST + 8, &[u8::from(listed), 0, 0, 0]);
        }
        placed.push((place_sparse(cx, &e)?, kind));
    }
    let entries = placed;
    let table_of = place_bytes(cx, &words(&entries.iter().map(|e| e.0).collect::<Vec<_>>()))?;

    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x100, "thiscall2"), (0x104, "thiscall1"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    // What a head's list box reads of its parent: nothing held (0x94), and its window's flags.
    data.put(0x94, &d(0));
    data.put(0x9C, &d(cx.rng.choice(&[0, 0x1000])));
    for k in 0..7 {
        data.put(0x2D2C + 4 * k, &d(font(cx)?));
    }
    // Its art, cut or not yet: backgrounds, boxes, bars, the history's arrows, the description's
    // button and the arrows.
    for (at, n, w, h) in [(0x2D48, 8, 0x2A5, 0x2DE), (0x2EA8, 8, 0x85, 0xCA), (0x3008, 17, 0x1B0, 0x20), (0x32F4, 6, 0x10, 0x18), (0x33FC, 3, 0x66, 0x11), (0x3480, 6, 0x10, 0x18), (0x3588, 3, 0x18, 0x10)] {
        for k in 0..n {
            let (w, h) = if cx.rng.random() < 0.8 { (w, h) } else { (0, 0) };
            data.put(at + 0x2C * k, &engine_menus::sprite(w, h, 0));
        }
    }
    let shown = match cx.rng.randrange_to(4) {
        0 => -1,
        1 => heads[0],
        _ => cx.rng.randrange_to(count),
    };
    data.put(0x360C, &d(shown));
    data.put(0x3610, &[cx.rng.choice(&[0xFF, 0xFF, b'A', b'K', b'Z']), 0, 0, 0]);
    data.put(0x3614, &d(cx.rng.choice(&[-1, -1, 0, 1, 0xFF])));
    // The kinds' tables of their records' entries, and the heads by number.
    for k in 0..SECTIONS {
        let rows: Vec<i64> = if k == 0xD { heads.clone() } else { (0..8).map(|_| cx.rng.randrange(-1, count)).collect() };
        data.put(0x3618 + 4 * k, &d(place_bytes(cx, &words(&rows))?));
    }
    let button = table(cx, &[(0x8, "thiscall0"), (0x124, "thiscall0"), (0x170, "thiscall0")])?;
    for at in [0x365C, 0x3D30, 0x4404, 0x4AD8, 0x51AC, 0x5880, 0x5F54] {
        data.put(at, &d(button));
    }
    // The history: the step it is at, with or without steps either way.
    let steps: Vec<i64> = (0..3).map(|_| place(cx, 0x10)).collect::<R<_>>()?;
    let (first, last) = (cx.rng.randrange_to(2) as usize, cx.rng.randrange(1, 3) as usize);
    for k in first..=last {
        let previous = if k > first { steps[k - 1] } else { 0 };
        let next = if k < last { steps[k + 1] } else { 0 };
        let page = cx.rng.choice(&[0, 0, b'C' as i64, b'S' as i64]);
        cx.st.write(steps[k], &words(&[previous, next, cx.rng.randrange(-1, count), page]));
    }
    data.put(0x6628, &d(steps[cx.rng.randrange(first as i64, last as i64 + 1) as usize]));
    let pixels = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
    data.put(0x662C, &read(cx, pixels, 0x2B8));
    data.put(0x68E4, &[cx.rng.randrange_to(2) as u8, 0, 0, 0]);
    data.put(0x9068, &words(&[cx.rng.randrange_to(9), cx.rng.randrange_to(9), count]));
    data.put(0x9074, &name_field(TEXT_PATH));
    data.put(0x9178, &d(table_of));
    cx.st.write_sparse(form, &data);
    form_surface(cx, form + 0x274)?;
    // The links of the page's text, the surface's regions.
    let regions = engine_regions::regions(cx, None, Regions::Plain)?;
    let bytes = read(cx, regions, 0x60);
    cx.st.write(form + 0x274 + 0xB4, &bytes);
    let p = Pedia { form, entries, heads };
    cx.ctx.set(p.clone());
    Ok(p)
}

/// The entry shown, for the kinds that choose it after the form is made.
fn set_shown(cx: &mut Cx, p: &Pedia, index: i64) {
    cx.st.write(p.form + 0x360C, &d(index));
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "pedia-form" => {
            let p = pedia(cx)?;
            // The entry shown: one of each kind, the invalid entry's too, or none.
            if let Some(e) = edge {
                let shown = p.entries.iter().position(|entry| entry.1 == e as i64).map_or(-1, |i| i as i64);
                set_shown(cx, &p, shown);
            }
            int(p.form)
        }
        "pedia-form-surface" => int(pedia(cx)?.form + 0x274),
        "pedia-entry" | "pedia-page-entry" => {
            let p = pedia(cx)?;
            let plain: Vec<(i64, i64)> = p.entries.iter().copied().filter(|e| !(0xD..=0xF).contains(&e.1)).collect();
            let (at, _) = cx.rng.choice(&plain);
            if base == "pedia-page-entry" {
                // Its texts read, or not yet: its own section of the file, and its description's.
                text_file(cx, TEXT_PATH, &texts())?;
                let key: &[u8] = cx.rng.choice(&TEXT_KEYS[..5]);
                cx.st.write(at + 0x44, &name_field(key));
                for (lines, count) in [(0x114, 0x118), (0x11C, 0x120)] {
                    if edge == Some(0) || cx.rng.random() < 0.5 {
                        cx.st.write(at + lines, &d(0));
                        cx.st.write(at + count, &d(-1));
                    }
                }
            }
            int(at)
        }
        "pedia-section" => {
            let p = pedia(cx)?;
            let number = edge_or_randrange(cx, edge, SECTIONS as i64);
            int(p.entries[p.heads[number] as usize].0)
        }
        "pedia-index" => {
            let p = pedia(cx)?;
            int(cx.rng.randrange_to(p.entries.len() as i64))
        }
        "pedia-chosen" => {
            let p = pedia(cx)?;
            let head = p.heads[cx.rng.randrange_to(SECTIONS as i64) as usize];
            set_shown(cx, &p, head);
            let id = cx.rng.randrange_to(p.entries.len() as i64);
            let before = if edge == Some(0) || cx.rng.random() < 0.3 { id } else { cx.rng.choice(&[-1, 0, 1]) };
            cx.st.write(p.entries[head as usize].0 + 0x134, &d(before));
            int(id)
        }
        "pedia-x" => int(cx.rng.randrange(0, 0x2A5)),
        "pedia-y" => int(cx.rng.randrange(0, 0x2DE)),
        "pedia-style" => int(edge_or_randrange(cx, edge, 7) as i64),
        "pedia-icon-form" => int(pedia(cx)?.form),
        "pedia-form-x" => int(match edge {
            Some(e) => [0x224, 0x273, 0x223, 0x274, 0x238, 0x24C, 0x260, 0x100][e % 8],
            None if cx.rng.random() < 0.5 => cx.rng.randrange(0x224, 0x274),
            None => cx.rng.randrange(0, 0x2A5),
        }),
        "pedia-form-y" => int(match edge {
            Some(e) => [0x180, 0x25F, 0x17F, 0x260, 0x1A0, 0x240, 0x241, 0x30][e % 8],
            None if cx.rng.random() < 0.5 => cx.rng.randrange(0x180, 0x260),
            None => cx.rng.randrange(0, 0x2DE),
        }),
        "pedia-key-code" => int(wrapped_or_choice(cx, edge, &[0x1B, 0x25, 0x26, 0x27, 0x64, 0x66, 0x68, 0x41, 0x1A, 0x69])),
        "pedia-button" => {
            let p = pedia(cx)?;
            let shown = signed(cx, p.form + 0x360C);
            let ids: &[i64] = if shown == -1 { &[0, 1, 2, 3, 4, 5, -1, -2] } else { &[0, 1, 2, 3, 4, 5, 6, -1, -2] };
            int(wrapped_or_choice(cx, edge, ids))
        }
        "pedia-list" => {
            let p = pedia(cx)?;
            int(p.entries[p.heads[cx.rng.randrange_to(SECTIONS as i64) as usize] as usize].0 + LIST as i64)
        }
        "pedia-list-rect" => int(rect(cx, [0x36, 0x77, 0x1D9, 0x2B1])?),
        "pedia-list-capacity" => {
            let p = pedia(cx)?;
            int(p.entries.len() as i64)
        }
        "pedia-text-file" => {
            text_file(cx, TEXT_PATH, &texts())?;
            // The scenario's own file, which has a section or not, or the game's.
            let path: &[u8] = if cx.rng.random() < 0.8 { TEXT_PATH } else { b"t\\none.txt" };
            int(string(cx, path)?)
        }
        "pedia-text-key" => {
            let key: &[u8] = wrapped_or_choice(cx, edge, &TEXT_KEYS);
            int(string(cx, key)?)
        }
        "pedia-reader" => {
            // As text_reader_construct and text_reader_init leave one: no file open, its two buffers.
            let mut data = Sparse::new(0x21C);
            data.put(0, &d(cx.places["text_reader_vtable"]));
            data.put(4, &cx.rng.randbytes(0x208));
            // Its buffers, blocks of the heap: what it left in them, after its header, which trimming
            // an empty line reads.
            let mut buffers = [0; 2];
            for b in &mut buffers {
                let at = place(cx, 0x408)?;
                cx.st.write(at, &words(&[0x411, 0]));
                let stale = cx.rng.randbytes(0x400);
                cx.st.write(at + 8, &stale);
                *b = at + 8;
            }
            let [line, field] = buffers;
            let stale = cx.rng.getrandbits(32);
            data.put(0x20C, &words(&[stale, 0, line, field]));
            int(place_sparse(cx, &data)?)
        }
        "pedia-out" => int(place_bytes(cx, &d(-1))?),
        "pedia-section-memory" => int(place(cx, SECTION_SIZE as i64)?),
        "pedia-section-number" => int(edge_or_randrange(cx, edge, SECTIONS as i64) as i64),
        "pedia-form-memory" => int(place(cx, FORM_SIZE as i64)?),
        _ => panic!("civilopedia: no kind {base}"),
    }
}

fn signed32(v: i64) -> i64 {
    v as u32 as i32 as i64
}

/// The arguments that real games reach and the golden master's sessions don't pass, each with what
/// passes it.
fn reached_args() -> Vec<ReachedArg> {
    fn row(function: &'static str, input: &'static str, test: fn(i64) -> bool, why: &'static str) -> ReachedArg {
        ReachedArg { function, input, test, why }
    }
    // A place on the Civilopedia's window.
    fn form_x(v: i64) -> bool {
        (0..0x2A5).contains(&signed32(v))
    }
    fn form_y(v: i64) -> bool {
        (0..0x2DE).contains(&signed32(v))
    }
    fn position(v: i64) -> bool {
        signed32(v) >= 0
    }
    fn bar(v: i64) -> bool {
        [0, 1].contains(&v)
    }
    fn place(v: i64) -> bool {
        signed32(v) >= 0
    }
    const LINK: &str = "the pages pass the places they lay out as they go, unchecked: a running y in a register and an x of its own (0x004cec5b, 0x004cfc35, 0x004d0a0a, 0x004d41cb, 0x004d4e52), the tech's page its boxes' (0x004d1a5c): any place on the form";
    const ICON: &str = "an entry's small picture is drawn where its callers compute: civilopedia_entry_draw_link passes its own place on (0x004cdc15), a head's list each row's left and top (civ3/ui/list_box_draw.cpp, the row_draw call), a tech's page and the demographics screen places of their own: any place on a form";
    const ROW: &str = "list_box_draw_row passes its row's rectangle's left and top (civ3/ui/list_box_draw.cpp, the row_draw call): a place in the list's window, which is the head's page's";
    const BARS: &str = "the ids civilopedia_show gives the form's two scroll bars (civ3/ui/civilopedia.cpp, scroll_bar_create): 0 and 1";
    const SCROLLED: &str = "a scroll bar tells its parent its position (slot 0xe4 or 0xe8, scroll_bar_input.cpp's tell), which scroll_bar_set_position keeps in the range the page gave it, from 0 to as many rows or columns as there are past what it shows: a count of the game's, which nothing bounds here";
    const KEY: &str = "window_key_down (0x00605f10) gives slot 0x8c any key the host sends (on_key, hle/src/user32.cpp) with engine_sink_key's bits of shift, control and alt";
    const BUTTON: &str = "the ids civilopedia_paint gives the form's seven buttons, 0 to 6 (0x004cc193..0x004cc5a5), and Return's and Escape's -1 and -2 (window_key_down, 0x00605f10)";
    const INDEX: &str = "window_route_left_down passes the index of the link pressed, a region of the surface's links (civ3/engine/window_routing.cpp): the text's markup adds a link only below 40 (surface_render_text_run, 0x005fed8d), and a page one more while the count is no more than 40 (civilopedia_page.h, add_link)";
    fn link(v: i64) -> bool {
        (0..=0x28).contains(&v)
    }
    const TARGET: &str = "window_route_left_down passes the pressed link's target (civ3/engine/window_routing.cpp), which the text's $LINK gives as a number read from the texts' file, or a page as an entry's place: civilopedia_show_entry bounds it (0x004cbc20)";
    const COUNT: &str = "the Civilopedia's count of entries, which the head's page passes (0x004d637a): the 20 that civilopedia_read adds (17 heads and three terrains) and the scenario's records' counts, which their readers take from the file";
    let mut out = vec![
        row("civilopedia_scrolled", "s0", bar, BARS),
        row("civilopedia_scrolled", "s1", position, SCROLLED),
        row("window_scroll_tracked", "s0", bar, BARS),
        row("window_scroll_tracked", "s1", position, SCROLLED),
        row("civilopedia_key", "s1", |v| (1..=0xff).contains(&(v & 0xfff8_ffff)), KEY),
        row("civilopedia_button", "s0", |v| (-2..=6).contains(&signed32(v)), BUTTON),
        row("civilopedia_follow", "s0", link, INDEX),
        row("civilopedia_follow_key", "s0", link, INDEX),
        row("civilopedia_follow", "s1", place, TARGET),
        row("tagged_list_box_set_up", "s1", |v| signed32(v) >= 20, COUNT),
        row("civilopedia_entry_draw_link", "s0", form_x, LINK),
        row("civilopedia_entry_draw_link", "s1", form_y, LINK),
        row("civilopedia_section_draw_row", "s3", form_x, ROW),
        row("civilopedia_section_draw_row", "s4", form_y, ROW),
    ];
    for function in ["civilopedia_click", "civilopedia_move"] {
        out.push(row(function, "s0", mouse_x, MOUSE_WHY));
        out.push(row(function, "s1", mouse_y, MOUSE_WHY));
    }
    for function in ["civilopedia_concept_icon", "civilopedia_section_icon"] {
        out.push(row(function, "s0", form_x, ICON));
        out.push(row(function, "s1", form_y, ICON));
    }
    out
}

pub fn module() -> Module {
    let guests = common::distinct(&[&["thiscall0", "thiscall1", "thiscall2", "thiscall3", "cdecl1", "art_size"][..], &engine_surface_text::guests()].concat());
    let kinds = vec![
        kind("pedia-form", 0x12, &guests).wide(),
        kind("pedia-form-surface", 1, &guests).wide(),
        kind("pedia-entry", 1, &guests).wide(),
        kind("pedia-page-entry", 2, &guests).wide().files(),
        kind("pedia-section", SECTIONS as i64, &guests).wide(),
        kind("pedia-index", 1, &guests).wide(),
        kind("pedia-chosen", 2, &guests).wide(),
        KindDecl::new("pedia-x", 1),
        KindDecl::new("pedia-y", 1),
        KindDecl::new("pedia-style", 7),
        kind("pedia-icon-form", 1, &guests).wide(),
        KindDecl::new("pedia-form-x", 8),
        KindDecl::new("pedia-form-y", 8),
        KindDecl::new("pedia-key-code", 10),
        kind("pedia-button", 9, &guests).wide(),
        kind("pedia-list", 1, &guests).wide(),
        KindDecl::new("pedia-list-rect", 1),
        kind("pedia-list-capacity", 1, &guests).wide(),
        KindDecl::new("pedia-text-file", 1).files(),
        KindDecl::new("pedia-text-key", TEXT_KEYS.len() as i64),
        KindDecl::new("pedia-reader", 1),
        KindDecl::new("pedia-out", 1),
        KindDecl::new("pedia-section-memory", 1),
        KindDecl::new("pedia-section-number", SECTIONS as i64),
        KindDecl::new("pedia-form-memory", 1).wide(),
    ];
    let mut m = common::module("civilopedia", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.reached_args = reached_args();
    m
}
