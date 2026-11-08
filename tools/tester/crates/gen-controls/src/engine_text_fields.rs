//! engine_text_fields.py: the text reader's fields and buffers, the key indexes' objects and the string
//! pool, as the game makes them (civ3/engine/text_fields.cpp).
//!
//! A reader's line is what read_line leaves: at most 0x1fe bytes, trimmed, of the game's text files'
//! comma-separated records; `next` is where the field reads before have left it, the line's start, after
//! a comma or at its end. The buffers are the heap's blocks of the size init gave (0x200, the global
//! reader's, or a caller's), with the heap's header before each, which the trimming of an empty field
//! reads. The string pool is text_buffer's arena as string_pool_reset leaves it (labels_load gives it
//! 0xc320 bytes, then copies the label file's lines into it), or as its constructor leaves it.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::*;
use civ3_gen_world::cx::Cx;

use crate::ui_parts::begin;

const BUFFER: i64 = 0x200;
const LINE_MAX: usize = 0x1FE;
// The bytes before a heap block: its header's last bytes, none a space.
const HEADER: [u8; 4] = [0x11, 0x02, 0x00, 0x00];

/// Records of the game's text files: what a reader's fields are.
fn lines() -> [Vec<u8>; 11] {
    [
        b"Warriors,1,1,1,10,0,0x10,%0101".to_vec(),
        b"  spaced , fields ,, trailing,".to_vec(),
        b"0,-1,2147483647,-2147483648,4294967295".to_vec(),
        b"$1F,0x7fff,%11111111,%2,abc,12abc".to_vec(),
        b"one".to_vec(),
        b"".to_vec(),
        b",".to_vec(),
        b",,,".to_vec(),
        b"a,".repeat(100),
        b"\t tab\t,\x0bvt\x0c,\r".to_vec(),
        vec![b'x'; LINE_MAX],
    ]
}

// The popup script's keywords (script_keywords), as its lines start.
const SCRIPT_LINES: [&[u8]; 16] = [
    b"caption=Hello", b"CAPTION Hello", b"xs=200", b"x =10", b"ys 12", b"ok_text=OK", b"cancel_text =No", b"itemlist", b"unknown line", b"", b"  text", b"col 3", b"button=1",
    b"comment ; x", b"x", b"y",
];

/// `ctx["text-pool"]`: the pool's buffer and size.
struct Pool(i64, i64);

fn place_sparse(cx: &mut Cx, data: &Sparse) -> R<i64> {
    let at = place(cx, data.len() as i64)?;
    cx.st.write_sparse(at, data);
    Ok(at)
}

/// A heap block of `size` bytes after its header, holding `data` then what the heap left there.
fn block(cx: &mut Cx, size: i64, data: &[u8]) -> R<i64> {
    let header = HEADER.len() as i64;
    let at = place(cx, size + header)? + header;
    cx.st.write(at - header, &HEADER);
    let mut bytes = data.to_vec();
    bytes.extend_from_slice(&cx.rng.randbytes(size as usize - data.len()));
    cx.st.write(at, &bytes);
    Ok(at)
}

fn line(cx: &mut Cx, edge: Option<usize>) -> Vec<u8> {
    let all = lines();
    if let Some(e) = edge {
        if e < all.len() {
            return all[e].clone();
        }
    }
    if cx.rng.random() < 0.5 {
        return cx.rng.choice_ref(&all).clone();
    }
    let mut parts: Vec<Vec<u8>> = Vec::new();
    for _ in 0..cx.rng.randrange(1, 12) {
        let kind = cx.rng.randrange_to(5);
        parts.push(match kind {
            0 => cx.rng.randrange(-1000, 100000).to_string().into_bytes(),
            1 => {
                let mut part = b"%".to_vec();
                for _ in 0..cx.rng.randrange(1, 32) {
                    part.push(cx.rng.choice(b"01"));
                }
                part
            }
            2 => {
                let mut part = vec![b' '; cx.rng.randrange_to(3) as usize];
                for _ in 0..cx.rng.randrange_to(12) {
                    part.push(cx.rng.choice(b"abcXYZ _.'"));
                }
                part.extend(vec![b' '; cx.rng.randrange_to(3) as usize]);
                part
            }
            3 => {
                let bits = cx.rng.choice(&[8, 16, 32]);
                format!("0x{:x}", cx.rng.getrandbits(bits)).into_bytes()
            }
            _ => Vec::new(),
        });
    }
    let joined = parts.join(&b","[..]);
    let cut = &joined[..joined.len().min(LINE_MAX)];
    let is_strip = |c: &u8| b" \t\r\n\x0b\x0c".contains(c);
    let start = cut.iter().position(|c| !is_strip(c)).unwrap_or(cut.len());
    let end = cut.iter().rposition(|c| !is_strip(c)).map_or(start, |e| e + 1);
    cut[start..end].to_vec()
}

/// A reader's bytes with a line to read fields from.
fn reader_fields(cx: &mut Cx, edge: Option<usize>) -> R<Sparse> {
    let text = line(cx, edge);
    let mut bytes = text.clone();
    bytes.push(0);
    let at_line = block(cx, BUFFER, &bytes)?;
    let at_field = block(cx, BUFFER, b"")?;
    let offset = if edge.is_some() {
        0
    } else {
        let mut offsets = vec![0];
        offsets.extend(text.iter().enumerate().filter(|(_, c)| **c == b',').map(|(k, _)| k as i64 + 1));
        offsets.push(text.len() as i64);
        cx.rng.choice(&offsets)
    };
    let mut data = Sparse::new(0x21C);
    data.put(0, &cx.rng.randbytes(4));
    let stale = cx.rng.getrandbits(32);
    data.put(0x20C, &words(&[at_line + offset, stale, at_line, at_field]));
    Ok(data)
}

/// A pool's bytes: `<I4B5I`, of its vtable, four zero bytes and five words.
fn pool_bytes(vtable: i64, fields: [i64; 5]) -> Sparse {
    let mut data = Sparse::new(0x1C);
    data.put(0, &d(vtable));
    data.put(4, &[0; 4]);
    data.put(8, &words(&fields));
    data
}

/// text_buffer's bytes: a pool as reset leaves it with the label file's lines after "-Nil-".
fn pool(cx: &mut Cx, edge: Option<usize>) -> R<Sparse> {
    // labels_load's size. Only the part from `next` on is placed (what the copies write), as the data
    // region has no room for the whole buffer; the rest is only compared with, never read.
    let size = 0xC320;
    let used = if edge == Some(0) { 6 } else { 6 + cx.rng.randrange(0, size - 0x400) };
    let region = place(cx, 0x400)?;
    let buffer = region - used;
    Ok(pool_bytes(cx.places["string_pool_vtable"], [buffer, buffer + used, size, size - used, 1]))
}

/// `struct.pack("<iI4B4I", 0, arena_vtable, 0, 0, 0, 0, 0, 0, 0, 0)`.
fn empty_arena(cx: &Cx) -> Vec<u8> {
    let mut bytes = words(&[0, cx.places["arena_vtable"]]);
    bytes.extend_from_slice(&[0; 20]);
    bytes
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "text-reader-buffers" => {
            // Constructed (no buffers), after init, or after init whose second allocation failed; no
            // file open (its callers close it first, or never opened one).
            let shape = match edge {
                Some(e) => e,
                None => cx.rng.choice(&[0, 1, 1, 2]),
            };
            let at_line = if shape != 0 { block(cx, BUFFER, b"")? } else { 0 };
            let at_field = if shape == 1 { block(cx, BUFFER, b"")? } else { 0 };
            let mut data = Sparse::new(0x21C);
            data.put(0, &d(cx.places["text_reader_vtable"]));
            data.put(4, &cx.rng.randbytes(0x208));
            let stale = cx.rng.getrandbits(32);
            data.put(0x20C, &words(&[stale, 0, at_line, at_field]));
            int(place_sparse(cx, &data)?)
        }
        "text-reader-size" => {
            // The callers' sizes: the global reader's 0x200 and the screens' 0x400 and 0x1000; the
            // heap failing at the first or the second.
            let size = match edge {
                Some(e) => [0x200, 0x200, 0x200, 0x1000][e],
                None => cx.rng.choice(&[0x200, 0x400, 0x1000]),
            };
            if let Some(e @ (1 | 2)) = edge {
                cx.ctx.allocation_limit = Some(e as i64 - 1);
            }
            int(size)
        }
        "text-reader-fields" => {
            let data = reader_fields(cx, edge)?;
            int(place_sparse(cx, &data)?)
        }
        "text-reader-global" => Ok(Val::Bytes(reader_fields(cx, edge)?)),
        "text-reader-closed" => {
            // The global reader at exit: its buffers, and closed (its stream 0).
            let mut data = Sparse::new(0x21C);
            data.put(0, &cx.rng.randbytes(4));
            data.put(4, &cx.rng.randbytes(0x208));
            let at_line = if edge != Some(1) { block(cx, 0x200, b"")? } else { 0 };
            let at_field = if edge != Some(1) { block(cx, 0x200, b"")? } else { 0 };
            let stale = cx.rng.getrandbits(32);
            data.put(0x20C, &words(&[stale, 0, at_line, at_field]));
            Ok(Val::Bytes(data))
        }
        "text-index-empty" => {
            // As its constructor leaves it: the arena without a buffer.
            let mut data = Sparse::new(0x124);
            data.put(0, &d(cx.places["text_index_vtable"]));
            data.put(4, &[0]);
            data.put(5, &cx.rng.randbytes(0x103));
            data.put(0x108, &empty_arena(cx));
            int(place_sparse(cx, &data)?)
        }
        "text-indexes-empty" => {
            let mut data = Sparse::new(0x490);
            for k in 0..4 {
                let at = 0x124 * k;
                data.put(at, &d(cx.places["text_index_vtable"]));
                data.put(at + 4, &[0]);
                data.put(at + 0x108, &empty_arena(cx));
            }
            Ok(Val::Bytes(data))
        }
        "text-string-pool" => Ok(Val::Bytes(pool(cx, edge)?)),
        "text-string-pool-object" | "text-string-pool-filled" => {
            // Constructed (no buffer) or as reset leaves it; the strings are added to and looked up
            // in a pool reset has filled.
            let filled = if base == "text-string-pool-filled" {
                true
            } else {
                match edge {
                    Some(e) => e != 0,
                    None => cx.rng.random() < 0.8,
                }
            };
            let data = if filled { pool(cx, edge.map(|e| e % 2))? } else { pool_bytes(cx.places["string_pool_vtable"], [0; 5]) };
            let address = place_sparse(cx, &data)?;
            cx.ctx.set(Pool(data.get_u32(8), data.get_u32(0x10)));
            int(address)
        }
        "text-pool-string" => {
            let text = match edge {
                Some(0) => Vec::new(),
                Some(1) => b"-Nil-".to_vec(),
                Some(2) => vec![b'x'; LINE_MAX],
                Some(_) => b"Label text".to_vec(),
                None => line(cx, None),
            };
            int(string(cx, &text)?)
        }
        "text-pool-pointer" => {
            // A label's address: in the pool's buffer mostly; the callers' values are not otherwise
            // bounded, so also its start, below it, at and past its end, and none.
            let (buffer, size) = cx.ctx.get::<Pool>().map_or((0, 0), |p| (p.0, p.1));
            let inside = if size != 0 { buffer + cx.rng.randrange(1, size + 1) } else { 1 };
            let choices = [buffer, buffer + 6, buffer + size, buffer + size + 1, 0, inside, (buffer - 1).max(0)];
            if let Some(e) = edge {
                return int(choices[e] & M32);
            }
            let v = if size != 0 && cx.rng.random() < 0.8 { buffer + cx.rng.randrange_to(size + 1) } else { cx.rng.choice(&choices) };
            int(v & M32)
        }
        "text-labels-block" => {
            // labels_load's array of 0x362 labels, or none yet.
            if edge == Some(1) || edge.is_none() && cx.rng.random() < 0.2 {
                return Ok(Val::Bytes(Sparse::new(4)));
            }
            let at = block(cx, 0xD88, b"")?;
            Ok(Val::Bytes(whole(&d(at))))
        }
        "text-label-count" => Ok(Val::Bytes(whole(&d(if edge != Some(1) { 0x362 } else { 0 })))),
        "text-script-cursor" => {
            // The address of a pointer to a popup script line's rest: both callers pass a local's
            // (0x004d7810, 0x00610df0).
            let text = edge_or_choice(cx, edge, &SCRIPT_LINES);
            let mut bytes = vec![0x11];
            bytes.extend_from_slice(text);
            let at = string(cx, &bytes)? + 1;
            let pointer = place(cx, 4)?;
            cx.st.write(pointer, &d(at));
            int(pointer)
        }
        _ => panic!("engine_text_fields: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    const KINDS: [(&str, i64); 15] = [
        ("text-reader-buffers", 3), ("text-reader-size", 4), ("text-reader-fields", 8), ("text-reader-global", 8), ("text-reader-closed", 2), ("text-index-empty", 1),
        ("text-indexes-empty", 1), ("text-string-pool", 2), ("text-string-pool-object", 4), ("text-string-pool-filled", 3), ("text-pool-string", 4), ("text-pool-pointer", 7),
        ("text-labels-block", 2), ("text-label-count", 2), ("text-script-cursor", 7),
    ];
    KINDS.iter().map(|(b, e)| KindDecl::new(b, *e)).collect()
}

pub fn module() -> Module {
    civ3_gen_engine::common::module("engine_text_fields", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
