//! The overrides suite's test of the engine's FLC decoder (civ3/engine/flc.cpp): the
//! overrides that overrides.toml marks `test = "flc"`.
//!
//! The decoder works on objects of the rest of the engine through their methods: the mapped
//! file that holds the FLC, jgl's sprites that the frames decode into, the palettes that the
//! colour chunks load, and the player that the FLC sets up after open. Random states of the
//! functions' arguments would make none of them, so the test builds a world in the BIG region:
//! the FLC, its file's bytes, guest objects whose vtables hold guest functions for those
//! methods, and the stubs of the game functions the decoder calls that would need the rest of
//! the engine (the mapped file's constructor, the palette's constructor and destructor, the
//! player's constructor and its setup after open, which here gives the player the world's sprite
//! and cache, and the sprite's copy from the cache); operator new and delete are the other
//! tests' stubs, which allocate from the world's heap. The mapped file (which the text test
//! tests) maps the world's file, which a file system (gen-world's files) holds. The jgl sprite's
//! `written`, which the handlers call after writing the pixels, goes on with an FNV-1a hash of
//! the sprite's pixels in the call log, and the jgl palette's SetRGB with one of the entries, so
//! that the pixels and the palette are compared after every chunk.
//!
//! Each state is a script of calls that a driver runs: the FLC's constructor, open, decode_frame
//! and close, and writes of dwords between them (the objects the FLC owns for close, another
//! player). After each call it notes the result and a hash of the FLC or of the player the call
//! played, and masks ecx and edx to the parts of them that the function keeps (its `keeps`). The
//! states are:
//! - every FLC of the installs, each content once, opened and decoded frame by frame, every
//!   direction through its ring frame back to its first, each a test of its own;
//! - FLCs made for the edge cases: every chunk type (DELTA_FLC's line skips, last bytes, copies
//!   and fills, also of -128 words, BYTE_RUN's copies, repeats and empty packets, COLOR_256 and
//!   COLOR_64 packets of 256 entries and with skips, BLACK, FLI_COPY, DELTA_FLI and unknown types,
//!   frames inside frames), Civ3's files and others, which get a header of the decoder's own, odd
//!   widths, direction masks, open's flags and palette modes (the palette list empty or not, with
//!   an arena or its virtual base's), its failures (the file not found, not FLC, not 8 bits, each
//!   allocation that it checks failing), open without a path, decode_frame's directions and frames
//!   out of range and -1, a target sprite, another player, the player's cache and close with the
//!   objects the FLC owns;
//! - files cut short after a frame, which the index and the decoder read past (empty frames follow
//!   the cut, so that they end). Not made: FLCs that no install has and the decoder runs into the
//!   ground on, a header without directions or frames (decode_frame divides by zero) and chunks or
//!   counts that are wrong (README.md, "Reachable states").
//!
//! The comparisons are those of the rest of the suite: the hand-written functions and the
//! recompiled ones, each against the originals from the same states; the memory,
//! which holds the call log, and the frames below the driver. The palette loader copies with SSE2
//! only when the CPU-info library has set its flag. That library is dropped
//! (civ3/libs/cpu_info.cpp), so the states leave the flag at 0, as the game does.

use crate::common::*;
use crate::corpus;
use civ3_gen::gen_funcs::{copy_snippet, globals_init};
use civ3_gen::harness::*;
use civ3_gen::lines;
use civ3_gen::random::Random;
use civ3_gen::state::State;
use civ3_gen_core::generate::import_slots;
use civ3_gen_core::registry::{Dedicated, Gen, Module};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::{LOG_COUNT, LOG_END, LOG_HASH, LOG_PTR};
use civ3_gen_stubs::files_stubs::FS_PTR;
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Places;
use civ3_gen_world::files::one_file;
use std::collections::HashMap;
use std::sync::Arc;

pub const NAMES: [&str; 16] = [
    "flc_construct", "flc_close", "flc_load", "flc_index", "flc_open", "flc_next_frame", "flc_decode_frame", "flc_chunk", "flc_color", "flc_delta_flc", "flc_black", "flc_byte_run",
    "flc_fli_copy", "flc_delta_fli", "flc_destruct", "flc_delete",
];
// The functions the driver calls; it reaches the others through them.
const DRIVEN: [&str; 6] = ["flc_construct", "flc_open", "flc_decode_frame", "flc_close", "flc_destruct", "flc_delete"];

// The world, at the start of BIG: the fields the stubs and guest objects read. The next palette
// of the pool that the palette list makes, the jgl palette that the palettes' slot 0 makes, and
// the jgl sprite and the cache that the player gets.
pub const W_POOL: i64 = BIG + 0x1c;
pub const W_JGL_PALETTE: i64 = BIG + 0x20;
const W_SPRITE: i64 = BIG + 0x24;
const W_CACHE: i64 = BIG + 0x28;
// The jgl palette that the palette's constructor gives a palette: none, as the game's does. The
// pcx test, which shares the stub, sets one (pcx).
pub const FLC_WORLD_MARK: i64 = 0x20000160;
pub const W_CONSTRUCTED_JGL: i64 = 0x20000164;
pub const FLC_WORLD_MAGIC: i64 = 0x464c4357;
// The objects: the FLC, another player, a target sprite, the jgl sprites (vtable, pixels, width,
// height), the jgl palette (vtable, entries), a palette with its jgl palette made, the objects the
// FLC can own, the vtables, the palettes' pool, the cache's sprites, the list's vbtable and virtual
// base, an arena and its buffer.
const FLC_AT: i64 = BIG + 0x100;
const PLAYER_AT: i64 = BIG + 0x200;
const TARGET_AT: i64 = BIG + 0x280;
const JGL_MAIN: i64 = BIG + 0x300;
const JGL_TARGET: i64 = BIG + 0x320;
const JGL_PAL: i64 = BIG + 0x340;
const PALETTE_AT: i64 = BIG + 0x360;
const OWNED_AT: i64 = BIG + 0x3c0; // four objects of a vtable each
const VTABLES: i64 = BIG + 0x400; // 0x40 bytes each
const POOL: i64 = BIG + 0x800; // palettes of 0x58 bytes
const POOL_COUNT: i64 = 16;
const CACHE: i64 = BIG + 0x1000; // 32 sprites of 0x2c bytes
const LIST_BASE: i64 = BIG + 0x1600; // the vbtable, and the virtual base (its vtable and arena)
const ARENA_AT: i64 = BIG + 0x1700;
const ARENA_BUFFER: i64 = BIG + 0x1800;
const ARENA_SIZE: i64 = 0x800;
const NODES: i64 = BIG + 0x2000; // the list's nodes and items, when it has some
// The path the FLC is opened by, whole the name of the file system's file.
const PATH: i64 = BIG + 0x3000;
const PATH_NAME: &[u8] = b"Art\\Test.flc";
const SCRIPT: i64 = BIG + 0x4000;
const LOG_AREA: i64 = BIG + 0x10000;
const LOG_AREA_SIZE: i64 = 0x10000;
const PAL_STORE: i64 = BIG + 0x20000; // the jgl palette's entries
// The file system, with the file the mapped file maps (files::one_file).
const FS_AT: i64 = BIG + 0x20400;
const PIX_MAIN: i64 = BIG + 0x21000; // 0x20000 bytes each, past the largest frame
const PIX_TARGET: i64 = BIG + 0x41000;
const QUEUE: i64 = BIG + 0x61000; // the queue of results of the generic stubs (MessageBoxA)
const IN: i64 = BIG + 0x80000; // the file's bytes
// The heap of the generic stubs of operator new and malloc (the palette list's nodes), past the
// largest file.
const HEAP: i64 = BIG + 0x600000;
const HEAP_END: i64 = BIG + 0x1000000;
// The vtables' places, by object.
const VT_SPRITE: i64 = VTABLES;
const VT_PAL: i64 = VTABLES + 0x40;
pub const VT_PALETTE: i64 = VTABLES + 0x80;
const VT_FILE: i64 = VTABLES + 0xC0;
const VT_OWNED: i64 = VTABLES + 0x100;
const VT_LIST: i64 = VTABLES + 0x140;

// The script: operations of OP_SIZE bytes, (op, object in ecx, four arguments, the object whose
// bytes the note hashes).
const OP_SET: i64 = 1;
const OP_CONSTRUCT: i64 = 2;
const OP_OPEN: i64 = 3;
const OP_DECODE: i64 = 4;
const OP_CLOSE: i64 = 5;
const OP_DESTRUCT: i64 = 6;
const OP_DELETE: i64 = 7;
const OP_SIZE: i64 = 28;
const SCRIPT_MAX: i64 = (LOG_AREA - SCRIPT) / OP_SIZE;

const FLC_SIZE: i64 = 0x84;
pub const PALETTE_SIZE: i64 = 0x58;
const SPRITE_SIZE: i64 = 0x2c;
const FRAME: u16 = 0xF1FA;
const CIV3: u32 = 0xF1F1F2F2;
const MAGIC: u16 = 0xAF12;
const COLOR_256: u16 = 4;
const DELTA_FLC: u16 = 7;
const COLOR_64: u16 = 11;
const DELTA_FLI: u16 = 12;
const BLACK: u16 = 13;
const BYTE_RUN: u16 = 15;
const FLI_COPY: u16 = 16;
// open's flags and palette modes (civ3/include/civ3/engine/flc.h).
const COPY: i64 = 4;
const CACHED: i64 = 2;
const OWN_PALETTE: i64 = 1;
const FROM_LIST: i64 = 2;
// The original's (translation blocks) and the lifted code's (seconds) limits: the largest FLCs have
// hundreds of frames.
const LIMITS: (i64, i64) = (0x80000000, 60);

// The files.

fn chunk(typ: u16, data: &[u8]) -> Vec<u8> {
    let mut out = (6 + data.len() as u32).to_le_bytes().to_vec();
    out.extend_from_slice(&typ.to_le_bytes());
    out.extend_from_slice(data);
    out
}

fn frame(chunks: &[Vec<u8>]) -> Vec<u8> {
    let body = chunks.concat();
    let mut out = (16 + body.len() as u32).to_le_bytes().to_vec();
    out.extend_from_slice(&FRAME.to_le_bytes());
    out.extend_from_slice(&(chunks.len() as u16).to_le_bytes());
    out.extend_from_slice(&[0; 8]);
    out.extend_from_slice(&body);
    out
}

fn flc_file(width: i64, height: i64, frames: &[Vec<u8>], directions: i64, per_direction: i64, creator: u32, mask: u32) -> Vec<u8> {
    let mut h = vec![0u8; 0x80];
    let mut put16 = |at: usize, v: i64| h[at..at + 2].copy_from_slice(&(v as u16).to_le_bytes());
    put16(4, MAGIC as i64);
    put16(6, frames.len() as i64 - 1);
    put16(8, width);
    put16(10, height);
    put16(12, 8);
    put16(0x60, directions);
    put16(0x62, per_direction);
    put16(0x68, width);
    put16(0x6a, height);
    h[0x1a..0x1e].copy_from_slice(&creator.to_le_bytes());
    h[0x50..0x54].copy_from_slice(&0x80u32.to_le_bytes());
    h[0x54..0x58].copy_from_slice(&(0x80 + frames[0].len() as u32).to_le_bytes());
    h[0x58..0x5c].copy_from_slice(&0x1cu32.to_le_bytes());
    h[0x70..0x74].copy_from_slice(&mask.to_le_bytes());
    let mut data = h;
    for f in frames {
        data.extend_from_slice(f);
    }
    let n = data.len() as u32;
    data[..4].copy_from_slice(&n.to_le_bytes());
    data
}

/// A palette chunk: packets of (entries to skip, their RGB bytes, of up to 256 entries, 256
/// written as 0).
fn color(packets: &[(u8, Vec<u8>)], typ: u16) -> Vec<u8> {
    let mut out = (packets.len() as u16).to_le_bytes().to_vec();
    for (skip, rgb) in packets {
        out.push(*skip);
        out.push((rgb.len() / 3) as u8);
        out.extend_from_slice(rgb);
    }
    chunk(typ, &out)
}

enum Packet {
    Copy(Vec<u16>),
    Fill(u16, i64),
}

/// A DELTA_FLC line: (lines to skip before it, its last byte, packets of (pixels to skip, ...)).
type Line = (i64, Option<u8>, Vec<(u8, Packet)>);

fn delta_flc(lines: &[Line]) -> Vec<u8> {
    let mut out = (lines.len() as u16).to_le_bytes().to_vec();
    for (skip, last, packets) in lines {
        if *skip != 0 {
            out.extend_from_slice(&((-*skip) as u16).to_le_bytes());
        }
        if let Some(last) = last {
            out.extend_from_slice(&(0x8000 | *last as u16).to_le_bytes());
        }
        out.extend_from_slice(&(packets.len() as u16).to_le_bytes());
        for (px, p) in packets {
            out.push(*px);
            match p {
                Packet::Copy(words) => {
                    out.push(words.len() as u8);
                    for w in words {
                        out.extend_from_slice(&w.to_le_bytes());
                    }
                }
                Packet::Fill(word, n) => {
                    out.push((-*n) as u8);
                    out.extend_from_slice(&word.to_le_bytes());
                }
            }
        }
    }
    chunk(DELTA_FLC, &out)
}

enum Run {
    Repeat(u8, u8),
    Copy(Vec<u8>),
}

/// A BYTE_RUN chunk: rows of packets, (n, byte) repeated or bytes copied.
fn byte_run(rows: &[Vec<Run>]) -> Vec<u8> {
    let mut out = Vec::new();
    for row in rows {
        out.push(row.len() as u8);
        for p in row {
            match p {
                Run::Copy(b) => {
                    out.push((b.len() as i64).wrapping_neg() as u8);
                    out.extend_from_slice(b);
                }
                Run::Repeat(n, b) => {
                    out.push(*n);
                    out.push(*b);
                }
            }
        }
    }
    chunk(BYTE_RUN, &out)
}

/// `byte_run([[(n, byte)]] * h)`.
fn flat_run(n: u8, byte: u8, h: i64) -> Vec<u8> {
    let rows: Vec<Vec<Run>> = (0..h).map(|_| vec![Run::Repeat(n, byte)]).collect();
    byte_run(&rows)
}

/// Packets within the 256 entries (past them, the loader writes past its buffer).
fn rand_color(rng: &mut Random, typ: u16) -> Vec<u8> {
    let mut packets = Vec::new();
    let mut at = 0;
    while at < 256 && packets.len() < 6 {
        let skip = if rng.random() < 0.3 { rng.randrange(0, 256 - at) } else { rng.randrange(0, 4) };
        if at + skip >= 256 {
            break;
        }
        let n = rng.randrange(1, 257 - (at + skip).min(255));
        packets.push((skip as u8, rng.randbytes(3 * n as usize)));
        at += skip + n;
    }
    if packets.is_empty() {
        packets.push((0, rng.randbytes(3 * 256)));
    }
    color(&packets, typ)
}

/// Lines within the frame: skips, the last byte of odd widths, copies and fills of words.
fn rand_delta(rng: &mut Random, w: i64, h: i64) -> Vec<u8> {
    let mut lines: Vec<Line> = Vec::new();
    let mut y = 0;
    while y < h && lines.len() < 8 {
        let some = rng.randrange(0, h - y);
        let skip = rng.choice(&[0, 0, 1, some]);
        if y + skip >= h {
            break;
        }
        y += skip;
        let last = if w & 1 != 0 && rng.random() < 0.5 { Some(rng.randrange_to(256) as u8) } else { None };
        let mut packets = Vec::new();
        let mut x = 0;
        while packets.len() < 6 {
            let px = rng.randrange(0, 4);
            let room = (w - x - px).div_euclid(2);
            if room <= 0 {
                break;
            }
            let n = rng.randrange(1, 2.max(room.min(127) + 1));
            if rng.random() < 0.5 {
                packets.push((px as u8, Packet::Copy((0..n).map(|_| rng.randrange_to(0x10000) as u16).collect())));
            } else {
                packets.push((px as u8, Packet::Fill(rng.randrange_to(0x10000) as u16, n)));
            }
            x += px + 2 * n;
        }
        lines.push((skip, last, packets));
        y += 1;
    }
    delta_flc(&lines)
}

fn rand_byte_run(rng: &mut Random, w: i64, h: i64) -> Vec<u8> {
    let mut rows = Vec::new();
    for _ in 0..h {
        let mut row = Vec::new();
        let mut x = 0;
        while x < w {
            let n = (w - x).min(rng.randrange(1, 128));
            if rng.random() < 0.1 {
                row.push(Run::Repeat(0, rng.randrange_to(256) as u8)); // an empty packet
            }
            if rng.random() < 0.5 {
                row.push(Run::Repeat(n as u8, rng.randrange_to(256) as u8));
            } else {
                row.push(Run::Copy(rng.randbytes(n as usize)));
            }
            x += n;
        }
        rows.push(row);
    }
    byte_run(&rows)
}

/// One of each chunk the decoder knows, and others.
fn edge_chunks(rng: &mut Random, w: i64, h: i64) -> Vec<Vec<u8>> {
    let mut out = vec![rand_color(rng, COLOR_256), rand_color(rng, COLOR_64)];
    out.push(color(&[(0, rng.randbytes(768))], COLOR_256));
    let (a, b) = (rng.randbytes(9), rng.randbytes(3));
    out.push(color(&[(5, a), (0, b)], COLOR_64));
    out.push(rand_delta(rng, w, h));
    let flat = rng.randrange_to(256) as u8;
    out.push(flat_run(w as u8, flat, h));
    out.push(rand_byte_run(rng, w, h));
    out.push(chunk(FLI_COPY, &rng.randbytes((w * h) as usize)));
    out.push(chunk(BLACK, b""));
    out.push(chunk(DELTA_FLI, &rng.randbytes(40)));
    out.push(chunk(0x12, &rng.randbytes(20)));
    out.push(chunk(3, b""));
    out.push(chunk(0xCDCD, &rng.randbytes(8)));
    let mut lines: Vec<Line> = vec![
        (0, None, vec![(0, Packet::Fill(0x1234, 128)), (1, Packet::Fill(0xABCD, 3)), (0, Packet::Copy(vec![1, 2]))]),
        (3.min(h - 2), if w & 1 != 0 { Some(0x77) } else { None }, Vec::new()),
        (0, None, vec![(255, Packet::Copy(vec![7])), (0, Packet::Fill(9, 1))]),
    ];
    lines.truncate(1.max(3.min(h - 1)) as usize);
    out.push(delta_flc(&lines));
    out
}

/// A file of every chunk spread over its frames, each direction with its ring frame.
fn edge_flc(rng: &mut Random, w: i64, h: i64, directions: i64, per: i64, creator: u32, mask: u32, nested: bool) -> Vec<u8> {
    let pool = edge_chunks(rng, w, h);
    let mut frames = Vec::new();
    for d in 0..directions {
        for f in 0..per + 1 {
            let k = rng.randrange(0, 4);
            let mut chunks: Vec<Vec<u8>> = Vec::with_capacity(k as usize + 2);
            if f == 0 {
                chunks.push(flat_run(w as u8, (d * 16 + 1) as u8, h));
            }
            for j in 0..k {
                chunks.push(pool[((d * 7 + f * 3 + j) as usize) % pool.len()].clone());
            }
            if nested && rng.random() < 0.3 {
                chunks.push(frame(&[rand_delta(rng, w, h), chunk(BLACK, b"")]));
            }
            frames.push(frame(&chunks));
        }
    }
    flc_file(w, h, &frames, directions, per, creator, mask)
}

// Guest code.

/// Code that appends eax to the call log and goes on with its hash; it keeps every register
/// but edx.
pub fn log_eax() -> Vec<String> {
    lines![
        format!("inc dword ptr [{LOG_COUNT:#x}]"),
        format!("mov edx, dword ptr [{LOG_HASH:#x}]"),
        "xor edx, eax",
        format!("imul edx, edx, {FNV_PRIME:#x}"),
        format!("mov dword ptr [{LOG_HASH:#x}], edx"),
        format!("mov edx, dword ptr [{LOG_PTR:#x}]"),
        format!("cmp edx, dword ptr [{LOG_END:#x}]"),
        "jae 9f",
        "mov dword ptr [edx], eax",
        format!("add dword ptr [{LOG_PTR:#x}], 4"),
        "9:"
    ]
}

/// The guest functions of the world's objects: (name, Guest, the vtable slot it fills, the
/// vtable). Each call is recorded, but not eax and edx, which are scratch at a call.
fn guests() -> Vec<(&'static str, Guest, i64, i64)> {
    let mut sprite_written = lines!["push esi", "push ebx", "mov ebx, dword ptr [ecx+8]", "imul ebx, dword ptr [ecx+12]", "push dword ptr [ecx+4]", "pop edx"];
    sprite_written.extend(hash_bytes("edx", "ebx"));
    sprite_written.extend(log_eax());
    sprite_written.extend(lines!["pop ebx", "pop esi", "ret 4"]);
    let pal_get = lines!["push esi", "push edi", "mov esi, dword ptr [ecx+4]", "mov edi, dword ptr [esp+12]", "mov ecx, 0xc0", "rep movsd", "pop edi", "pop esi", "ret 12"];
    let mut pal_set = lines!["push esi", "push edi", "push ebx", "mov edi, dword ptr [ecx+4]", "mov esi, dword ptr [esp+16]", "mov ecx, 0xc0", "rep movsd", "mov ebx, 0x300", "mov edx, edi", "sub edx, 0x300"];
    pal_set.extend(hash_bytes("edx", "ebx"));
    pal_set.extend(log_eax());
    pal_set.extend(lines!["pop ebx", "pop edi", "pop esi", "ret 12"]);
    let deleting = lines!["mov eax, ecx", "ret 4"];
    vec![
        ("sprite_pixels", g(0, lines!["mov eax, dword ptr [ecx+4]", "ret"]).this(), 0x20, VT_SPRITE),
        ("sprite_written", g(1, sprite_written).this(), 0x24, VT_SPRITE),
        ("sprite_width", g(0, lines!["mov eax, dword ptr [ecx+8]", "ret"]).this(), 0x30, VT_SPRITE),
        ("sprite_height", g(0, lines!["mov eax, dword ptr [ecx+12]", "ret"]).this(), 0x34, VT_SPRITE),
        ("pal_get", g(3, pal_get).this(), 0x10, VT_PAL),
        ("pal_set", g(3, pal_set).this(), 0x14, VT_PAL),
        ("palette_make", g(0, palette_make_body()).this(), 0x00, VT_PALETTE),
        ("file_delete", g(1, deleting.clone()).this(), 0x00, VT_FILE),
        ("owned_delete", g(1, deleting.clone()).this(), 0x00, VT_OWNED),
        ("owned_delete3", g(1, deleting).this(), 0x0c, VT_OWNED),
        ("list_fill", g(1, list_fill_body()).this(), 0x00, VT_LIST),
    ]
}

/// pcx's are the same.
pub fn palette_make_body() -> Vec<String> {
    lines!["cmp dword ptr [ecx+4], 0", "jne 1f", format!("mov eax, dword ptr [{W_JGL_PALETTE:#x}]"), "mov dword ptr [ecx+4], eax", "1:", "ret"]
}

pub fn list_fill_body() -> Vec<String> {
    lines![format!("mov eax, dword ptr [{W_POOL:#x}]"), format!("add dword ptr [{W_POOL:#x}], {PALETTE_SIZE}"), "mov dword ptr [ecx+0x1c], eax", "ret 4"]
}

/// The palette's constructor and destructor, which pcx's tests share.
pub fn palette_stubs() -> [(&'static str, Guest); 2] {
    let mut construct = lines![
        "mov dword ptr [ecx], {palette_vtable}",
        "xor eax, eax",
        format!("cmp dword ptr [{FLC_WORLD_MARK:#x}], {FLC_WORLD_MAGIC:#x}"),
        "jne 8f",
        format!("mov dword ptr [ecx], {VT_PALETTE:#x}"),
        format!("mov eax, dword ptr [{W_CONSTRUCTED_JGL:#x}]"),
        "8:",
        "mov dword ptr [ecx+4], eax"
    ];
    for k in 0..5 {
        construct.push(format!("mov dword ptr [ecx+{}], -1", 8 + k * 16));
        construct.push(format!("mov dword ptr [ecx+{}], 0", 12 + k * 16));
        construct.push(format!("mov word ptr [ecx+{}], 0", 16 + k * 16));
        construct.push(format!("mov dword ptr [ecx+{}], 0", 20 + k * 16));
    }
    construct.extend(lines!["mov eax, ecx", "ret"]);
    [("palette_construct", g(0, construct).this().game().returns(answers::this(""))), ("palette_destruct", g(0, l(&["ret"])).this().game())]
}

/// The game functions that the test stubs, by their overrides.toml names.
///
/// Not operator new and delete: the other tests' stubs of them are the ones hand-written code
/// calls (civ3_operator_new), which a stub of this test's own could not take the place of for its
/// tests alone, nor in the copies, which they share (generate). The world gives them its heap
/// instead (setup).
fn stubs() -> Vec<(&'static str, Guest)> {
    let mut attach = lines![
        // The decoder's dedicated worlds supply its sprite/cache in BIG. Other callers can see
        // the allocation-failure result without any BIG mapping.
        format!("cmp dword ptr [{FLC_WORLD_MARK:#x}], {FLC_WORLD_MAGIC:#x}"),
        "jne 89f",
        "mov eax, dword ptr [esp+4]",
        "mov dword ptr [ecx+4], eax",
        format!("mov eax, dword ptr [{W_SPRITE:#x}]"),
        "mov dword ptr [ecx+12], eax",
        "xor eax, eax",
        "cmp dword ptr [esp+8], 0",
        "je 1f",
        format!("mov eax, dword ptr [{W_CACHE:#x}]"),
        "1:",
        "mov dword ptr [ecx+0x34], eax",
        "xor eax, eax",
        "mov dword ptr [ecx+0x38], eax",
        "mov dword ptr [ecx+0x3c], eax",
        "mov dword ptr [ecx+0x40], -1",
        "ret 8",
        "89:"
    ];
    for off in [4, 0xc, 0x10, 0x14, 0x18, 0x1c, 0x20, 0x24, 0x28, 0x2c, 0x34, 0x38, 0x3c] {
        attach.push(format!("mov dword ptr [ecx+{off}], 0"));
    }
    attach.extend(lines!["mov dword ptr [ecx+0x40], -1", "mov eax, 4", "ret 8"]);
    let [construct, destruct] = palette_stubs();
    vec![
        construct,
        ("flc_player_construct", g(0, l(&["mov eax, ecx", "ret"])).this().game().returns(answers::this(""))),
        ("flc_player_attach", g(2, attach).this().game().returns(answers::status("0, 7 or 0x10 (an interface error)"))),
        ("sprite_copy", g(1, l(&["mov eax, ecx", "ret 4"])).this().game().returns(answers::this(""))),
        destruct,
    ]
}

/// `stubs()`, as the suite's game stubs.
pub fn contribution() -> Contribution {
    Contribution { module: "flc", game_stubs: stubs().into_iter().map(|(n, s)| (n.to_owned(), s)).collect(), ..Contribution::default() }
}

/// The driver at label `name`: it runs the script at SCRIPT, calling targets[fn] for the
/// operations, and notes each call (FLC_note) with its index, its result and a hash of the
/// operation's object (FLC_hash). Of ecx and edx, which the last call's go on to the end, it keeps
/// the bits kept[fn]. It returns the number of operations.
fn driver(name: &str, targets: &HashMap<&str, String>, kept: &HashMap<&str, (i64, i64, i64)>) -> Snip {
    let mut l = lines![
        format!("{name}:"),
        "push ebx",
        "push esi",
        "push edi",
        "push ebp",
        format!("mov esi, {SCRIPT:#x}"),
        "xor ebp, ebp",
        "10:",
        "mov eax, dword ptr [esi]",
        format!("cmp eax, {OP_SET}"),
        "jne 11f",
        "mov ecx, dword ptr [esi+4]",
        "mov edx, dword ptr [esi+8]",
        "mov dword ptr [ecx], edx",
        "jmp 18f",
        "11:"
    ];
    for (op, f, nargs) in [(OP_CONSTRUCT, "flc_construct", 0), (OP_OPEN, "flc_open", 4), (OP_DECODE, "flc_decode_frame", 4), (OP_CLOSE, "flc_close", 0),
                           (OP_DESTRUCT, "flc_destruct", 0), (OP_DELETE, "flc_delete", 1)] {
        l.push(format!("cmp eax, {op}"));
        l.push(format!("jne {}f", 20 + op));
        for k in (0..nargs).rev() {
            l.push(format!("push dword ptr [esi+{}]", 8 + 4 * k));
        }
        l.push("mov ecx, dword ptr [esi+4]".to_owned());
        l.push(format!("call {}", targets[f]));
        mask_lines(&mut l, kept[f]);
        l.push("jmp 17f".to_owned());
        l.push(format!("{}:", 20 + op));
    }
    l.extend(lines![
        "jmp 19f",
        "17:",
        "push eax",
        format!("push {FLC_SIZE:#x}"),
        "push dword ptr [esi+24]",
        "call FLC_hash",
        "add esp, 8",
        "pop ecx",
        "push eax",
        "push ecx",
        "push ebp",
        "call FLC_note",
        "add esp, 12",
        "18:",
        format!("add esi, {OP_SIZE}"),
        "inc ebp",
        "jmp 10b",
        "19:",
        "mov eax, ebp",
        "pop ebp",
        "pop edi",
        "pop esi",
        "pop ebx",
        "ret"
    ]);
    Snippet::named(l, name).share()
}

// The states.

#[derive(Default)]
struct Script {
    ops: Vec<u8>,
}

impl Script {
    fn op(mut self, code: i64, obj: i64, args: [i64; 4], watch: i64) -> Script {
        push32(&mut self.ops, &[code, obj]);
        push32(&mut self.ops, &args);
        push32(&mut self.ops, &[watch]);
        self
    }

    fn set(self, addr: i64, value: i64) -> Script {
        self.op(OP_SET, addr, [value, 0, 0, 0], FLC_AT)
    }

    fn construct(self) -> Script {
        self.op(OP_CONSTRUCT, FLC_AT, [0; 4], FLC_AT)
    }

    fn open(self, path: i64, flags: i64, palette: i64, mode: i64) -> Script {
        self.op(OP_OPEN, FLC_AT, [path, flags, palette, mode], FLC_AT)
    }

    fn open_plain(self) -> Script {
        self.open(PATH, 0, PALETTE_AT, 0)
    }

    fn decode(self, direction: i64, frame_: i64, player: i64, target: i64) -> Script {
        self.op(OP_DECODE, FLC_AT, [direction, frame_, player, target], player)
    }

    fn close(self) -> Script {
        self.op(OP_CLOSE, FLC_AT, [0; 4], FLC_AT)
    }

    /// The FLC's end, as its owners' destructors and delete take it (open or closed).
    fn destruct(self) -> Script {
        self.op(OP_DESTRUCT, FLC_AT, [0; 4], FLC_AT)
    }

    /// Its deleting destructor with `flags`: 1 frees it (the stubs' free, which logs it).
    fn delete(self, flags: i64) -> Script {
        self.op(OP_DELETE, FLC_AT, [flags, 0, 0, 0], FLC_AT)
    }

    /// Every direction's frames, then its first again through the ring frame.
    fn play(mut self, directions: i64, per: i64, mask: u32, player: i64, target: i64) -> Script {
        let ds: Vec<i64> = if mask != 0 { (0..32).filter(|d| mask >> d & 1 != 0).take(directions as usize).collect() } else { (0..directions).collect() };
        for d in ds {
            for f in 0..per {
                self = self.decode(d, f, player, if f == 0 { target } else { 0 });
            }
            self = self.decode(d, 0, player, 0);
        }
        self
    }

    fn bytes(mut self) -> Arc<[u8]> {
        let n = self.ops.len() as i64 / OP_SIZE;
        assert!(n < SCRIPT_MAX, "flc: a script of {n} operations is too long");
        self.ops.resize(self.ops.len() + OP_SIZE as usize, 0);
        Arc::from(self.ops)
    }
}

/// A state: the file, the script, the sprites' sizes and the world's settings: whether the file
/// opens, how many blocks the heap gives (operator new's and malloc's, the generic stubs') before
/// they fail, the palette list (its nodes and whether it has an arena), and the bytes after the
/// file.
struct Case {
    data: Input,
    script: Arc<[u8]>,
    width: i64,
    height: i64,
    target: (i64, i64),
    opens: bool,
    news_left: i64,
    list_nodes: i64,
    list_arena: bool,
    after: Vec<u8>,
}

impl Case {
    fn new(data: Input, script: Script, width: i64, height: i64) -> Case {
        Case { data, script: script.bytes(), width, height, target: (8, 8), opens: true, news_left: M32, list_nodes: 0, list_arena: false, after: Vec::new() }
    }
}

/// What a state's setup finds ready: the places and the guests' slots.
struct World {
    mapped_file_vtable: i64,
    palette_list: i64,
    list_palette: i64,
    file_delete: Snip,
    slots: Vec<(i64, Snip)>,
}

/// Writes `case`'s world into the state.
fn setup(rng: &mut Random, st: &mut State, case: &Case, w: &World) {
    w32(st, FLC_WORLD_MARK, &[FLC_WORLD_MAGIC, 0]);
    case.data.write(st, IN);
    if !case.after.is_empty() {
        st.write(IN + case.data.len() as i64, &case.after);
    }
    st.write(FS_AT, &one_file(PATH_NAME, IN, case.data.len() as i64, case.opens, false, false));
    w32(st, FS_PTR, &[FS_AT]);
    // The objects that the notes hash whole (driver: FLC_hash) start with the bytes an
    // allocation leaves, which the code sets or never reads but the hash does (the FLC's padding
    // at 0x80, the bytes of a player's sprite that the attach leaves): the state's, not the fill,
    // so that the notes do not change with it.
    for obj in [FLC_AT, PLAYER_AT, TARGET_AT] {
        let b = rng.randbytes(FLC_SIZE as usize);
        st.write(obj, &b);
    }
    // The jgl sprites' pixels, which the notes hash whole too, where a frame writes only those it
    // changes: cleared, as a new sprite's are.
    st.write_zeros(PIX_MAIN, case.width * case.height);
    st.write_zeros(PIX_TARGET, case.target.0 * case.target.1);
    // The jgl palette's colours, which GetRGB gives the decoder and SetRGB's note hashes back,
    // where a colour chunk changes some: the colours an earlier palette left, which no decision
    // reads.
    let b = rng.randbytes(0x300);
    st.write(PAL_STORE, &b);
    // The mapped file's vtable, whose slot 0 the FLC's close calls.
    w32(st, w.mapped_file_vtable, &[w.file_delete.entry()]);
    w32(st, W_POOL, &[POOL]);
    w32(st, W_JGL_PALETTE, &[JGL_PAL, JGL_MAIN, CACHE, 0]);
    let (tw, th) = case.target;
    w32(st, JGL_MAIN, &[VT_SPRITE, PIX_MAIN, case.width, case.height]);
    w32(st, JGL_TARGET, &[VT_SPRITE, PIX_TARGET, tw, th]);
    w32(st, JGL_PAL, &[VT_PAL, PAL_STORE]);
    w32(st, PALETTE_AT, &[VT_PALETTE, JGL_PAL]);
    w32(st, OWNED_AT, &[VT_OWNED, VT_OWNED, VT_OWNED, VT_OWNED]);
    w32(st, TARGET_AT + 4, &[JGL_TARGET]);
    // Another player of the FLC, which decodes into the target's jgl sprite.
    w32(st, PLAYER_AT + 4, &[FLC_AT]);
    w32(st, PLAYER_AT + 0xc, &[JGL_TARGET]);
    w32(st, PLAYER_AT + 0x34, &[0, 0, 0, M32]);
    for k in 0..32 {
        w32(st, CACHE + k * SPRITE_SIZE + 4, &[JGL_TARGET]);
    }
    for k in 0..POOL_COUNT {
        w32(st, POOL + k * PALETTE_SIZE, &[VT_PALETTE, 0]);
    }
    for (a, s) in &w.slots {
        w32(st, *a, &[s.entry()]);
    }
    // The palette list: its virtual base after its vbtable, whose second entry is the base's
    // offset from the list's vbptr.
    let lst = w.palette_list;
    let base = LIST_BASE + 0x10;
    w32(st, LIST_BASE, &[0, base - (lst + 4)]);
    let first = rng.getrandbits(32);
    let arena = if case.list_arena && rng.random() < 0.5 { ARENA_AT } else { 0 };
    w32(st, base, &[first, arena]);
    let first = rng.getrandbits(32);
    w32(st, ARENA_AT, &[first, 0, ARENA_BUFFER, ARENA_BUFFER, ARENA_SIZE, ARENA_SIZE]);
    let count = case.list_nodes;
    let node = |k: i64| NODES + 0x40 * k.rem_euclid(count);
    for k in 0..count {
        let r = rng.getrandbits(32);
        w32(st, node(k), &[r, k, NODES + 0x40 * k + 0x20, node(k + 1), node(k - 1)]);
    }
    let head = if count != 0 { node(0) } else { rng.getrandbits(32) };
    let tail = if count != 0 { node(count - 1) } else { 0 };
    let last = rng.getrandbits(32);
    w32(st, lst, &[VT_LIST, LIST_BASE, head, tail, count, count - 1, if case.list_arena { ARENA_AT } else { 0 }, last]);
    let other = rng.getrandbits(32);
    w32(st, w.list_palette, &[rng.choice(&[POOL, other])]);
    let mut path = PATH_NAME.to_vec();
    path.push(0);
    st.write(PATH, &path);
    st.write_shared(SCRIPT, case.script.clone());
    // The generic stubs' thread, heap, call log and queue of results.
    generic_stubs(st, (HEAP, HEAP_END), case.news_left, (LOG_AREA, LOG_AREA_SIZE), QUEUE);
}

fn u16_at(d: &[u8], at: usize) -> i64 {
    u16::from_le_bytes([d[at], d[at + 1]]) as i64
}

fn u32_at(d: &[u8], at: usize) -> u32 {
    u32::from_le_bytes(d[at..at + 4].try_into().unwrap())
}

/// (width, height, directions, frames a direction, mask) as the decoder has them after load: a
/// file of another creator than Civ3 gets one direction of all its frames.
fn header_of(data: &[u8]) -> (i64, i64, i64, i64, u32) {
    let (width, height) = (u16_at(data, 8), u16_at(data, 10));
    if u32_at(data, 0x1a) != CIV3 {
        return (width, height, 1, u16_at(data, 6), 0);
    }
    (width, height, u16_at(data, 0x60), u16_at(data, 0x62), u32_at(data, 0x70))
}

/// An FLC of the installs, decoded frame by frame: with a copy of its bytes or its view, now and
/// then with the player's cache, as its hash picks.
fn corpus_case(f: &corpus::Entry, dir: &std::path::Path) -> Case {
    let (width, height, directions, per, mask) = header_of(&f.data);
    let pick = f.sha1[0] as i64;
    let flags = (if pick & 1 != 0 { COPY } else { 0 }) | (if pick & 6 == 6 { CACHED } else { 0 });
    let s = Script::default().construct().open(PATH, flags, PALETTE_AT, 0).decode(0, -1, FLC_AT, 0).play(directions, per, mask, FLC_AT, 0).close().decode(0, 1, FLC_AT, 0);
    let link: Arc<str> = Arc::from(dir.join(format!("{}.flc", f.hex())).to_str().unwrap());
    Case::new(Input::File(link, f.data.clone()), s, width, height)
}

fn standard(directions: i64, per: i64, mask: u32, flags: i64, target: i64, player: i64, mode: i64, palette: i64) -> Script {
    let mut s = Script::default().construct().open(PATH, flags, palette, mode).decode(0, -1, player, 0).play(directions, per, mask, player, target);
    // Out of range: past the directions and frames, which wrap around; a negative direction only
    // with a mask, as without one it wraps to a negative index, before the directions' table.
    // Frame -1 does not wrap the direction around.
    for (d, f) in [(directions + 1, 7), (-1, 2), (0, per + 3), (directions - 1, -1), (5, 1), (0, per - 1), (0, 0)] {
        if d >= 0 || mask != 0 {
            s = s.decode(d, f, player, if f < 0 { target } else { 0 });
        }
    }
    s.close().decode(0, 0, player, 0)
}

/// The edge cases.
fn edge_cases(rng: &mut Random) -> Vec<Case> {
    let mut cases = Vec::new();
    // Every chunk, over sizes and creators, with and without a mask, and open's flags.
    for (w, h) in [(16, 8), (13, 7), (2, 1), (40, 3)] {
        for (creator, mask, directions) in [(CIV3, 0, 3), (CIV3, 0b1011, 3), (CIV3, 0x80000001, 2), (0, 0, 1), (0x30314C46, 0, 1)] {
            let per = 4;
            let data = edge_flc(rng, w, h, directions, per, creator, mask, w == 16);
            let (directions, per) = if creator != CIV3 { (1, u16_at(&data, 6)) } else { (directions, per) };
            let data = Input::of(&data);
            for flags in [0, COPY, CACHED, COPY | CACHED] {
                cases.push(Case::new(data.clone(), standard(directions, per, mask, flags, 0, FLC_AT, 0, PALETTE_AT), w, h));
            }
            cases.push(Case { target: (w, h), ..Case::new(data.clone(), standard(directions, per, mask, 0, TARGET_AT, FLC_AT, 0, PALETTE_AT), w, h) });
            cases.push(Case { target: (w, h), ..Case::new(data.clone(), standard(directions, per, mask, CACHED, 0, PLAYER_AT, 0, PALETTE_AT), w, h) });
        }
    }
    let raw = edge_flc(rng, 16, 8, 2, 3, CIV3, 0, false);
    let data = Input::of(&raw);
    // The palette modes.
    for mode in 0..4 {
        for palette in [PALETTE_AT, 0] {
            let lists: &[(i64, bool)] = if mode == 2 { &[(0, false), (0, true), (2, false), (3, true)] } else { &[(0, false)] };
            for (nodes, arena) in lists {
                cases.push(Case { list_nodes: *nodes, list_arena: *arena, ..Case::new(data.clone(), standard(2, 3, 0, 0, 0, FLC_AT, mode, palette), 16, 8) });
            }
        }
    }
    let s = Script::default().construct().open(PATH, 0, 0, OWN_PALETTE).open(PATH, 0, 0, OWN_PALETTE).open(PATH, 0, 0, FROM_LIST).open(PATH, 0, 0, FROM_LIST).play(2, 3, 0, FLC_AT, 0).close().destruct();
    cases.push(Case { list_nodes: 1, ..Case::new(data.clone(), s, 16, 8) });
    let open_decode_close = || Script::default().construct().open_plain().decode(0, 0, FLC_AT, 0).close();
    // open's failures, and open without a path.
    cases.push(Case { opens: false, ..Case::new(data.clone(), open_decode_close(), 16, 8) });
    // The allocations open checks: not the mapped file's block (the first), whose open goes on
    // with none, nor the directions' and the frames' tables (after the file's copy, and the own
    // palette's in mode 1), as index clears the frames' table unchecked and the allocations after
    // a failed one fail too; the game would crash where one of those failed.
    for k in 0..6 {
        for mode in [0, 1] {
            if k == 0 || k == 2 + mode || k == 3 + mode {
                continue;
            }
            let s = Script::default().construct().open(PATH, COPY, if mode != 0 { 0 } else { PALETTE_AT }, mode).decode(0, 0, FLC_AT, 0).close();
            cases.push(Case { news_left: k, ..Case::new(data.clone(), s, 16, 8) });
        }
    }
    let mut bad = raw.clone();
    bad[4..6].copy_from_slice(b"\x13\xaf");
    cases.push(Case::new(Input::of(&bad), open_decode_close(), 16, 8));
    let mut bad = raw.clone();
    bad[0xc..0xe].copy_from_slice(b"\x10\x00");
    cases.push(Case::new(Input::of(&bad), open_decode_close(), 16, 8));
    let s = Script::default().construct().open(0, 0, PALETTE_AT, 0).open_plain().open(0, CACHED, PALETTE_AT, 0).play(2, 3, 0, FLC_AT, 0).close().open(0, 0, PALETTE_AT, 0);
    cases.push(Case::new(data.clone(), s, 16, 8));
    let s = Script::default().construct().open_plain().play(2, 3, 0, FLC_AT, 0).open(PATH, COPY, PALETTE_AT, 0).play(2, 3, 0, FLC_AT, 0).destruct();
    cases.push(Case::new(data.clone(), s, 16, 8));
    // close with the objects the FLC owns.
    let mut s = Script::default().construct().open(PATH, 0, 0, OWN_PALETTE);
    for (off, obj) in [(0x5c, OWNED_AT), (0x60, OWNED_AT + 4), (0x64, POOL + 8 * PALETTE_SIZE), (0x68, POOL + 9 * PALETTE_SIZE), (0x6c, OWNED_AT + 8), (0x70, OWNED_AT + 12)] {
        s = s.set(FLC_AT + off, obj);
    }
    cases.push(Case::new(data.clone(), s.close().close().delete(0).construct().open_plain().delete(1), 16, 8));
    // Files cut short after a frame: the index and the decoder go on into empty frames. (Cut
    // inside a frame, the chunk sizes lead anywhere.)
    let mut ends = vec![0x80usize];
    while *ends.last().unwrap() < raw.len() {
        let at = *ends.last().unwrap();
        ends.push(at + u32_at(&raw, at) as usize);
    }
    let after = frame(&[]).repeat(64);
    for k in [1, 3, 5, 7] {
        cases.push(Case { after: after.clone(), ..Case::new(Input::of(&raw[..ends[k]]), standard(2, 3, 0, 0, 0, FLC_AT, 0, PALETTE_AT), 16, 8) });
    }
    cases
}

fn corpus_wanted(p: &str) -> bool {
    p.ends_with(".flc")
}

fn corpus_keep(d: &[u8]) -> bool {
    d.len() >= 0x80 && u16_at(d, 4) == MAGIC as i64
}

/// The FLC decoder's tests, of the hand-written functions and of the recompiled ones, if
/// overrides.toml lists them for this test: the copies use the named globals at their relocated
/// places.
fn flc_tests(core: &mut Gen) -> Vec<Test> {
    let by_name = by_name(core, "flc", &NAMES);
    if by_name.is_empty() {
        return Vec::new();
    }
    let own: Vec<(i64, String, Guest)> = stubs().into_iter().map(|(n, s)| (*core.names.entries.get(&n.to_owned()).unwrap() as i64, n.to_owned(), s)).collect();
    let vas: Vec<i64> = DRIVEN.iter().map(|n| by_name[*n].entry as i64).collect();
    let p = core.prepare(&vas, "flc", &[], &own);
    let deps = core.closure_copies(&p.closure, &vas);
    assert!(!p.copied.iter().any(|f| core.infos[f].has_x87), "flc: the decoder uses the x87, which its test does not set up");
    let init = globals_init(init_with_taken(core, &p, &[]));
    let at: &Places = &core.globals_at.clone();
    let slots = import_slots(core.slots_of(&p));
    let mut objects: Vec<Snip> = Vec::new();
    let mut world_slots: Vec<(i64, Snip)> = Vec::new();
    for (n, s, slot, vtable) in guests() {
        let snip = core.guest(&format!("FLC_{n}"), &s);
        world_slots.push((vtable + slot, snip.clone()));
        objects.push(snip);
    }
    let helpers = [core.guest("FLC_note", &g(3, l(&["ret"]))), core.guest("FLC_hash", &g(2, hash_guest_body()).unrecorded())];

    // The bits of ecx and edx that each driven function keeps.
    let kept: HashMap<&str, (i64, i64, i64)> = DRIVEN.iter().map(|n| (*n, kept_bits(&by_name[*n]))).collect();
    let mut own_copies: Vec<Snip> = Vec::new();
    for (n, va) in DRIVEN.iter().zip(&vas) {
        let s = copy_snippet(EXE, *va, &core.infos[va], &format!("F_{n}"), "O").share();
        core.hand_written.insert(s.name.clone(), format!("civ3_tested_{n}"));
        own_copies.push(s);
    }
    let hand: HashMap<&str, String> = DRIVEN.iter().zip(&own_copies).map(|(n, s)| (*n, s.name.clone())).collect();
    let rec: HashMap<&str, String> = DRIVEN.iter().zip(&vas).map(|(n, va)| (*n, core.root_copy(*va).name.clone())).collect();
    let sides = [("hand-written", driver("FLC_drive_hand_written", &hand, &kept), own_copies), ("recompiled", driver("FLC_drive_recompiled", &rec, &kept), Vec::new())];

    let mut rng = Random::from_str("flc:gog");
    let mut cases: Vec<(String, Arc<Vec<Case>>)> = vec![("edge cases".to_owned(), Arc::new(edge_cases(&mut rng)))];
    let dir = core.data_dir.join("flc");
    for f in corpus::scan(&core.corpus, corpus_wanted, corpus_keep) {
        cases.push((f.name.clone(), Arc::new(vec![corpus_case(&f, &dir)])));
    }
    let world = Arc::new(World {
        mapped_file_vtable: at["mapped_file_vtable"],
        palette_list: at["palette_list"],
        list_palette: at["flc_list_palette"],
        file_delete: world_slots.iter().find(|s| s.1.name == "FLC_file_delete").unwrap().1.clone(),
        slots: world_slots,
    });
    let mut tests = Vec::new();
    for (desc, cs) in &cases {
        for (who, drv, extra) in &sides {
            let ret = format!("R_FLC_{}", tests.len());
            let mut d = vec![drv.clone()];
            d.extend(extra.iter().cloned());
            d.extend(deps.iter().cloned());
            d.extend(p.stub_of.iter().map(|(_, s)| s.clone()));
            d.extend(objects.iter().cloned());
            d.extend(helpers.iter().cloned());
            let snip = caller(&drv.name, &ret, d);
            let (cs2, w) = (cs.clone(), world.clone());
            let make: IndexedCon = Arc::new(move |rng, st, index| {
                setup(rng, st, &cs2[index], &w);
                Ok(())
            });
            let maker = Arc::new(StateGen { cons: vec![init.clone(), slots.clone()], x87: None, df: false, indexed: vec![make] });
            tests.push(dedicated_test(snip, "flc", format!("{who} {desc}"), maker, cs.len(), ret, &p, format!("overrides:flc:{desc}"), &core.keeps, LIMITS));
        }
    }
    // The longest first, so that the driver processes share them out evenly.
    tests.sort_by_key(|t| -(t.nstates as i64));
    tests
}

pub fn module() -> Module {
    Module {
        name: "flc",
        dedicated: vec![Dedicated { group: "flc", names: &NAMES, make: flc_tests }],
        stubs: Some(contribution),
        ..Module::default()
    }
}
