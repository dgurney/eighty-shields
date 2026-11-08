//! engine_edit_field.py: the edit field's and the text field group's states
//! (civ3/ui/edit_field.cpp).
//!
//! - edit-field: an edit field (0x19a4 bytes) as its creation and its text's setter leave it: its
//!   vtable's redraw, its buffer of its limit and a byte (or none, before its creation gives it one), a
//!   text that fits, its caret's blink and the first line it shows;
//! - edit-field-limit: the limits the game's callers give (the screens' names, 0x1f and 0x3f, a save's
//!   name, the leader's), or the field's own;
//! - edit-field-offset, edit-field-lines, edit-field-line-count: an offset into the field's text and
//!   the starts of its lines, as its wrap gives them (pointers into its text, the first its start), and
//!   their count;
//! - text-field-group: the group of up to ten labelled fields that a popup's script gives (its parts,
//!   labels and limits), and an index of one of them.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_world::cx::Cx;
use std::collections::BTreeSet;

use crate::ui_parts::begin;

const SIZE: i64 = 0x19A4;
const GROUP_SIZE: i64 = 0x88;
const LIMITS: [i64; 5] = [0x1F, 0x3F, 1, 8, 0x104];
const WORDS: &[u8] = b"Leonardo da Vinci of the Roman Empire, a name the player typed ";

/// The `ctx` keys of the kinds.
#[derive(Default)]
struct Keys {
    /// `ctx["edit-field"]`: its address, buffer, text's length and limit.
    field: (i64, i64, i64, i64),
    line_count: i64,
    group_count: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

/// `(WORDS * 5)[:n]`.
fn repeated(words: &[u8], n: usize) -> Vec<u8> {
    words.iter().copied().cycle().take(n).collect()
}

/// `text + b"\0" + rng.randbytes(limit - n)`: what follows the text is what earlier, longer texts left.
fn text_and_rest(cx: &mut Cx, words: &[u8], n: i64, limit: i64) -> Vec<u8> {
    let mut bytes = repeated(words, n as usize);
    bytes.push(0);
    bytes.extend_from_slice(&cx.rng.randbytes((limit - n) as usize));
    bytes
}

fn edit_field(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = place(cx, SIZE)?;
    let mut obj = Sparse::new(SIZE as usize);
    obj.put(0, &d(table(cx, &[(0x124, "thiscall0")])?));
    let e = edge_or_randrange(cx, edge, 6);
    let limit = wrapped_or_choice(cx, edge, &LIMITS);
    let (mut buffer, mut n) = (0, 0);
    if e != 5 {
        buffer = place(cx, limit + 1)?;
        n = match edge {
            Some(_) => [0, limit, 1][e % 3],
            None => cx.rng.randrange_to(limit + 1),
        };
        let bytes = text_and_rest(cx, WORDS, n, limit);
        cx.st.write(buffer, &bytes);
    }
    obj.put(0x1934, &d(buffer));
    obj.put(0x193C, &d(limit));
    obj.put(0x1970, &d(cx.rng.randrange_to(2)));
    cx.st.write_sparse(a, &obj);
    keys(cx).field = (a, buffer, n, limit);
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "edit-field" => int(edit_field(cx, edge)?),
        "edit-field-limit" => {
            let own = keys(cx).field.3;
            int(edge_or_choice(cx, edge, &[own, 0x1F, 0x3F, 1, 0x104, (own - 1).max(1)]))
        }
        "edit-field-offset" => {
            let n = keys(cx).field.2;
            let e = edge_or_randrange(cx, edge, 3);
            let inside = cx.rng.randrange_to(n + 1);
            int([0, n, inside][e])
        }
        "edit-field-lines" => {
            let (a, buffer, n, _) = keys(cx).field;
            let starts: Vec<i64> = if buffer != 0 {
                let mut set = BTreeSet::from([0]);
                for _ in 0..cx.rng.randrange_to(4) {
                    set.insert(cx.rng.randrange_to(n + 1));
                }
                set.into_iter().collect()
            } else {
                vec![0]
            };
            let at = place(cx, 4 * starts.len() as i64)?;
            let bytes: Vec<i64> = starts.iter().map(|s| buffer + s).collect();
            cx.st.write(at, &words(&bytes));
            keys(cx).line_count = starts.len() as i64;
            // The first line it shows, one of them.
            cx.st.write(a + 0xB00, &d(cx.rng.randrange_to(starts.len() as i64)));
            int(at)
        }
        "edit-field-line-count" => int(keys(cx).line_count),
        "text-field-group" => {
            let a = place(cx, GROUP_SIZE)?;
            let mut obj = Sparse::new(GROUP_SIZE as usize);
            // Its fields are made all at once (0x0061f610), after its labels are given; a made
            // group's fields are placed up to their text alone (the accessor reads nothing else), at
            // most four for room.
            let made = match edge {
                Some(e) => e == 1 || e == 3,
                None => cx.rng.random() < 0.5,
            };
            let count = match edge {
                Some(e) => [0, 1, 10, 4][e],
                None => cx.rng.randrange_to(if made { 5 } else { 11 }),
            };
            for k in 0..10usize {
                let mut part = 0;
                if (k as i64) < count && made {
                    part = place(cx, 0x1938)?;
                    let mut text = 0;
                    if cx.rng.random() < 0.9 {
                        text = place(cx, 0x20)?;
                        let mut bytes = WORDS[..cx.rng.randrange_to(0x1F) as usize].to_vec();
                        bytes.push(0);
                        cx.st.write(text, &bytes);
                    }
                    cx.st.write(part + 0x1934, &d(text));
                }
                obj.put(4 + 4 * k, &d(part));
                let mut label = 0;
                if (k as i64) < count && cx.rng.random() < 0.8 {
                    label = place(cx, 0x10)?;
                    cx.st.write(label, b"Name:\0");
                }
                obj.put(0x2C + 4 * k, &d(label));
                obj.put(0x54 + 4 * k, &d(cx.rng.choice(&[10, 0x1F])));
            }
            cx.st.write_sparse(a, &obj);
            keys(cx).group_count = count;
            int(a)
        }
        "text-field-group-index" => {
            let count = keys(cx).group_count.max(1);
            let e = edge_or_randrange(cx, edge, 3);
            let inside = cx.rng.randrange_to(count);
            int([0, count - 1, inside][e])
        }
        _ => panic!("engine_edit_field: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let g: &[&'static str] = &["thiscall0"];
    vec![
        kind("edit-field", 6, g),
        kind("edit-field-limit", 6, g),
        kind("edit-field-offset", 3, g),
        kind("edit-field-lines", 1, g),
        kind("edit-field-line-count", 1, g),
        kind("text-field-group", 4, g),
        kind("text-field-group-index", 3, g),
    ]
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_edit_field", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
