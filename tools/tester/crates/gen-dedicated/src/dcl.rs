//! dcl.py: the overrides suite's test of PKWARE's Data Compression Library
//! (civ3/dcl/dcl.cpp): implode, explode and the CRC-32 that their callbacks run, the
//! overrides that overrides.toml marks `test = "dcl"`.
//!
//! They stream their data through the caller's callbacks, which random states of their
//! arguments would not feed with anything a decompressor can decode, so the test runs them
//! over data instead: every compressed saved game and scenario of the installs and their
//! Civ3XInf.dat, and the checkout's saves, explode over each and implode over what it
//! decompresses to; data made for their edge cases, among them empty and one-byte inputs,
//! incompressible data, long runs, repetitions at the largest distance of each dictionary
//! and of the longest length; streams encoded from random literals and repetitions in every
//! mode and dictionary size, through every code; and corrupt ones: truncated, with bad
//! headers, with random bytes after a valid header. Each is a state of a pair of tests, the
//! hand-written functions and the recompiled ones, each against the original under Unicorn:
//! the output, the return codes, the work buffer and the frames are compared.
//!
//! The data is in the BIG region, whose tests run in driver processes of their own: the
//! stream (STREAM), the call log (LOG), the work buffer (WORK, of the random bytes operator
//! new leaves, which the state writes as the original reads them, at alignments of 0 to 3),
//! the input (IN) and the output after it.
//!
//! The callbacks are guest functions like the game's (0x00607250): cdecl (buffer, &size,
//! param), where param is the stream, and like the game's they keep the count of bytes in
//! their param's argument slot and run the CRC-32 over the buffer with it, which they keep
//! in the stream. The read callback copies at most `chunk` bytes a call (0: as many as
//! asked), so that the reads come in every size; the write callback keeps what fits in the
//! output and counts all. Each call appends to the call log the callback's tag and the
//! arguments with *size, and goes on with an FNV-1a hash of them, so that a call with another
//! argument, or one more or less, fails the state. A local of the library's is logged as a
//! stack address, not where it is (heap.stack_masked). The hand-written tests' callbacks call
//! the hand-written crc32, the recompiled tests' the recompiled one.

use crate::common::*;
use crate::corpus;
use civ3_gen::build::par_map;
use civ3_gen::gen_funcs::{copy_snippet, globals_init, label};
use civ3_gen::harness::*;
use civ3_gen::lines;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::State;
use civ3_gen::templates as t;
use civ3_gen::util::OrdMap;
use civ3_gen_core::registry::{Dedicated, Gen, Module};
use civ3_gen_stubs::consts::{FNV_BASIS, FNV_PRIME};
use civ3_gen_stubs::marks::heap::stack_masked;
use std::sync::Arc;

pub const NAMES: [&str; 3] = ["crc32", "implode", "explode"];

// The library's codes and results (civ3/include/civ3/dcl/dcl.h).
const BINARY: i64 = 0;
const ASCII: i64 = 1;
const DICT_SIZES: [(i64, i64); 3] = [(4, 0x400), (5, 0x800), (6, 0x1000)];
const END_LENGTH: i64 = 519; // the length that ends the data
const MAX_LENGTH: i64 = 518;

// The stream's fields, which the callbacks keep: the next input byte and how many are left,
// the most a read gives (0: as many as asked), the next output byte and the room left, every
// byte written, the numbers of reads and writes, the CRCs of the bytes read and written,
// implode's mode and dictionary size (the arguments point to them), and the call log's count,
// hash, next entry and end.
const S_IN: i64 = 0;
const S_IN_LEFT: i64 = 4;
const S_CHUNK: i64 = 8;
const S_OUT: i64 = 0xC;
const S_OUT_LEFT: i64 = 0x10;
const S_OUT_TOTAL: i64 = 0x14;
const S_READS: i64 = 0x18;
const S_WRITES: i64 = 0x1C;
const S_CRC_IN: i64 = 0x20;
const S_CRC_OUT: i64 = 0x24;
const S_MODE: i64 = 0x28;
const S_DICT: i64 = 0x2C;
const S_LOG_COUNT: i64 = 0x30;
const S_LOG_HASH: i64 = 0x34;
const S_LOG_PTR: i64 = 0x38;
const S_LOG_END: i64 = 0x3C;
const STREAM: i64 = BIG;
const LOG: i64 = BIG + 0x100;
const LOG_SIZE: i64 = 0x4000;
const WORK: i64 = BIG + 0x8000;
const IN: i64 = BIG + 0x20000;
// Callback tags in the call log.
const TAG_READ: i64 = 0xD1;
const TAG_WRITE: i64 = 0xD2;

// The edge cases' read sizes: as asked, and some that split the library's reads (explode's
// first read must give more than its 4-byte header).
const EDGE_CHUNKS: [i64; 6] = [0, 1, 5, 0x7FF, 0x801, 0xFFF];
// implode's arguments that are not valid: modes, and dictionary sizes.
const BAD_MODES: [i64; 4] = [2, 0xFF, 0x100, M32];
const BAD_DICTS: [i64; 6] = [0, 0x200, 0x401, 0xFFF, 0x2000, M32];
const RANDOM_STATES: usize = 64;
// Unicorn's (translation blocks) and the lifted code's (seconds) limits: implode runs about a
// second a megabyte under Unicorn, a few hundred million blocks for the largest save.
const LIMITS: (i64, i64) = (0x80000000, 600);

#[derive(Clone, Copy, PartialEq)]
enum Fun {
    Implode,
    Explode,
}

impl Fun {
    fn name(self) -> &'static str {
        match self {
            Fun::Implode => "implode",
            Fun::Explode => "explode",
        }
    }

    fn work_size(self) -> usize {
        match self {
            Fun::Implode => 0x8DD8,
            Fun::Explode => 0x3134,
        }
    }
}

/// The codes, from the image's tables (explode's copies; implode's are the same): each code's
/// bits go least significant first.
pub struct Tables {
    ascii_bits: Vec<u8>,
    ascii_codes: Vec<u16>,
    len_bits: Vec<u8>,
    len_codes: Vec<u8>,
    ex_len_bits: Vec<u8>,
    len_base: Vec<u16>,
    dist_bits: Vec<u8>,
    dist_codes: Vec<u8>,
}

fn words(b: &[u8]) -> Vec<u16> {
    b.chunks_exact(2).map(|w| u16::from_le_bytes([w[0], w[1]])).collect()
}

impl Tables {
    fn of(read: impl Fn(&str) -> Vec<u8>) -> Tables {
        Tables {
            ascii_bits: read("explode_ascii_bits"),
            ascii_codes: words(&read("explode_ascii_codes")),
            len_bits: read("explode_len_bits"),
            len_codes: read("explode_len_codes"),
            ex_len_bits: read("explode_ex_len_bits"),
            len_base: words(&read("explode_len_base")),
            dist_bits: read("explode_dist_bits"),
            dist_codes: read("explode_dist_codes"),
        }
    }

    fn length_group(&self, length: i64) -> usize {
        (0..16).filter(|k| self.len_base[*k] as i64 <= length - 2).max().unwrap()
    }
}

#[derive(Default)]
struct BitWriter {
    out: Vec<u8>,
    acc: u64,
    n: u32,
}

impl BitWriter {
    fn put(&mut self, value: i64, bits: u32) {
        self.acc |= (value as u64 & ((1u64 << bits) - 1)) << self.n;
        self.n += bits;
        while self.n >= 8 {
            self.out.push(self.acc as u8);
            self.acc >>= 8;
            self.n -= 8;
        }
    }
}

/// ("lit", byte) or ("rep", length, distance); a length of END_LENGTH has no distance and
/// ends the data.
#[derive(Clone, Copy)]
enum Op {
    Lit(i64),
    Rep(i64, i64),
}

const END: Op = Op::Rep(END_LENGTH, 0);

/// A compressed stream: the header, then the ops; no op ends the data otherwise. Encodes what
/// implode's codes allow (a distance up to 0x100 after a length of 2, up to 64 << dict_bits
/// after the others), whatever the data before it.
fn encode(t: &Tables, mode: i64, dict_bits: i64, ops: &[Op]) -> Vec<u8> {
    let mut w = BitWriter::default();
    for op in ops {
        match *op {
            Op::Lit(b) => {
                w.put(0, 1);
                if mode == ASCII {
                    w.put(t.ascii_codes[b as usize] as i64, t.ascii_bits[b as usize] as u32);
                } else {
                    w.put(b, 8);
                }
            }
            Op::Rep(length, dist) => {
                let k = t.length_group(length);
                w.put(1, 1);
                w.put(t.len_codes[k] as i64, t.len_bits[k] as u32);
                w.put(length - 2 - t.len_base[k] as i64, t.ex_len_bits[k] as u32);
                if length != END_LENGTH {
                    let shift = if length == 2 { 2 } else { dict_bits };
                    let d = dist - 1;
                    let c = (d >> shift) as usize;
                    w.put(t.dist_codes[c] as i64, t.dist_bits[c] as u32);
                    w.put(d, shift as u32);
                }
            }
        }
    }
    let mut out = vec![mode as u8, dict_bits as u8];
    out.append(&mut w.out);
    if w.n != 0 {
        out.push(w.acc as u8);
    }
    out
}

const NO_CODE: u16 = u16::MAX;

/// A prefix code's table by (bits, code), flat as a file's decoding asks it for each bit it
/// reads. Of equal codes the last counts, as in Python's dict.
fn code_table(n: usize, code: impl Fn(usize) -> (usize, usize)) -> Vec<u16> {
    let mut table = vec![NO_CODE; 17 << 16];
    for k in 0..n {
        let (bits, c) = code(k);
        table[bits << 16 | c] = k as u16;
    }
    table
}

struct Decoder<'a> {
    data: &'a [u8],
    pos: usize,
    acc: u64,
    n: u32,
}

impl Decoder<'_> {
    fn get(&mut self, bits: u32) -> Option<i64> {
        while self.n < bits {
            let b = *self.data.get(self.pos)?;
            self.acc |= (b as u64) << self.n;
            self.pos += 1;
            self.n += 8;
        }
        let v = self.acc & ((1u64 << bits) - 1);
        self.acc >>= bits;
        self.n -= bits;
        Some(v as i64)
    }

    fn prefix(&mut self, table: &[u16]) -> Option<usize> {
        let mut v = 0;
        for bits in 1..=16 {
            v |= self.get(1)? << (bits - 1);
            let k = table[(bits as usize) << 16 | v as usize];
            if k != NO_CODE {
                return Some(k as usize);
            }
        }
        None
    }
}

/// The tables `decode` looks codes up in.
pub struct Codes {
    lengths: Vec<u16>,
    dists: Vec<u16>,
    asciis: Vec<u16>,
}

impl Codes {
    fn of(t: &Tables) -> Codes {
        Codes {
            lengths: code_table(16, |k| (t.len_bits[k] as usize, t.len_codes[k] as usize)),
            dists: code_table(64, |k| (t.dist_bits[k] as usize, t.dist_codes[k] as usize)),
            asciis: code_table(256, |b| (t.ascii_bits[b] as usize, t.ascii_codes[b] as usize & ((1usize << t.ascii_bits[b]) - 1))),
        }
    }
}

/// What explode makes of a valid stream, or None if it is not one (it ends early, or a
/// repetition reaches before the start).
fn decode(t: &Tables, c: &Codes, data: &[u8]) -> Option<Vec<u8>> {
    if data.len() < 3 || !matches!(data[0] as i64, BINARY | ASCII) || !DICT_SIZES.iter().any(|d| d.0 == data[1] as i64) {
        return None;
    }
    let (mode, dict_bits) = (data[0] as i64, data[1] as u32);
    let mut d = Decoder { data, pos: 2, acc: 0, n: 0 };
    let mut out = Vec::new();
    loop {
        if d.get(1)? == 0 {
            out.push(if mode == BINARY { d.get(8)? as u8 } else { d.prefix(&c.asciis)? as u8 });
            continue;
        }
        let k = d.prefix(&c.lengths)?;
        let length = t.len_base[k] as i64 + d.get(t.ex_len_bits[k] as u32)? + 2;
        if length == END_LENGTH {
            return Some(out);
        }
        let shift = if length == 2 { 2 } else { dict_bits };
        let high = d.prefix(&c.dists)? as i64;
        let dist = (high << shift | d.get(shift)?) as usize + 1;
        if dist > out.len() {
            return None;
        }
        for _ in 0..length {
            out.push(out[out.len() - dist]);
        }
    }
}

// The data.

/// Words of a small vocabulary, now and then with bytes from 0x80 up: repetitions of every
/// length, and the ASCII mode's short codes.
fn text(rng: &mut Random, n: usize) -> Vec<u8> {
    const LETTERS: &[u8; 18] = b"etaoinshrdlucmfwyp";
    let words: Vec<Vec<u8>> = (0..40)
        .map(|_| {
            let k = rng.randrange(1, 9);
            (0..k).map(|_| rng.choice(LETTERS)).collect()
        })
        .collect();
    let mut out = Vec::new();
    while out.len() < n {
        let word = rng.choice_ref(&words);
        out.extend_from_slice(word);
        let high = [rng.randrange(0x80, 0x100) as u8];
        let ends: [&[u8]; 5] = [b" ", b" ", b"\r\n", b", ", &high];
        out.extend_from_slice(rng.choice(&ends));
    }
    out.truncate(n);
    out
}

/// Random bytes, runs and copies of what came before at every distance up to beyond the
/// largest dictionary, of every length up to beyond the longest repetition.
fn mixed(rng: &mut Random, n: usize) -> Vec<u8> {
    let k = rng.randrange(1, 8);
    let mut out = rng.randbytes(k as usize);
    while out.len() < n {
        let r = rng.random();
        if r < 0.3 {
            let k = rng.randrange(1, 40);
            rng.randbytes_into(k as usize, &mut out);
        } else if r < 0.4 {
            let b = rng.randrange_to(256) as u8;
            let far = rng.randrange(4, 0x300);
            let count = rng.choice(&[2, 3, far]);
            out.resize(out.len() + count as usize, b);
        } else {
            let (a, b) = (rng.randrange(1, 0x80), rng.randrange(1, 0x1200));
            let dist = rng.choice(&[1, 2, 3, 4, 0x80, 0x81, 0xFF, 0x100, 0x101, a, b, 0x400, 0x401, 0x800, 0x801, 0x1000, 0x1001]);
            let dist = (out.len() as i64).min(dist) as usize;
            let (a, b) = (rng.randrange(2, 0x40), rng.randrange(2, 0x300));
            let length = rng.choice(&[2, 3, 4, 7, 8, 9, 10, 11, 12, 0x203, 0x204, 0x205, a, b]);
            for _ in 0..length {
                out.push(out[out.len() - dist]);
            }
        }
    }
    out.truncate(n);
    out
}

/// Random blocks of `dist` bytes, each followed by pieces of itself at exactly that distance:
/// the largest distance a dictionary of that size reaches (and one beyond, with dist + 1).
fn far_repeats(rng: &mut Random, dist: i64, n: usize) -> Vec<u8> {
    let mut out = Vec::new();
    while out.len() < n {
        let block = rng.randbytes(dist as usize);
        out.extend_from_slice(&block);
        for _ in 0..4 {
            let length = dist.min(rng.choice(&[2, 3, 8, 11, 0x204]));
            let k = rng.randrange(0, dist - length + 1);
            out.extend_from_slice(&block[k as usize..(k + length) as usize]);
            let m = rng.randrange(1, 4);
            rng.randbytes_into(m as usize, &mut out);
        }
    }
    out.truncate(n);
    out
}

/// A state: the function, its input, its size, the chunk, and implode's arguments.
struct Case {
    fun: Fun,
    data: Input,
    chunk: i64,
    mode: i64,
    dict_size: i64,
}

fn inline(fun: Fun, data: &[u8], chunk: i64, mode: i64, dict_size: i64) -> Case {
    Case { fun, data: Input::of(data), chunk, mode, dict_size }
}

/// The edge cases of implode.
fn implode_edges(rng: &mut Random) -> Vec<Case> {
    let mut out = Vec::new();
    let datas: Vec<Vec<u8>> = vec![
        Vec::new(),
        vec![0],
        vec![0xFF],
        b"ab".to_vec(),
        b"aaa".to_vec(),
        b"abcabcab".to_vec(),
        text(rng, 0xFFF),
        text(rng, 0x1000),
        text(rng, 0x1001),
        text(rng, 0x3205),
        vec![0; 0x3000],
        b"ab".repeat(0x1801),
        rng.randbytes(0x3000),
        mixed(rng, 0x5000),
        (0..=255u8).collect::<Vec<u8>>().repeat(0x30),
        [&[0u8; 0x204][..], &[1], &[0u8; 0x205]].concat(),
    ];
    for (_, size) in DICT_SIZES {
        for mode in [BINARY, ASCII] {
            for (k, data) in datas.iter().enumerate() {
                out.push(inline(Fun::Implode, data, if k > 5 { EDGE_CHUNKS[k % EDGE_CHUNKS.len()] } else { 0 }, mode, size));
            }
            out.push(inline(Fun::Implode, &far_repeats(rng, size, 0x4000), 0, mode, size));
            out.push(inline(Fun::Implode, &far_repeats(rng, size + 1, 0x4000), 0, mode, size));
            out.push(inline(Fun::Implode, &far_repeats(rng, 0x100, 0x2000), 0, mode, size));
        }
    }
    for mode in BAD_MODES {
        out.push(inline(Fun::Implode, b"abc", 0, mode, 0x1000));
    }
    for size in BAD_DICTS {
        out.push(inline(Fun::Implode, b"abc", 0, BINARY, size));
        out.push(inline(Fun::Implode, b"abc", 0, BAD_MODES[0], size));
    }
    out
}

/// n random ops through every code: literals of every byte, lengths of every group with their
/// extra bits' extremes, distances of every code, within the output so far unless `far`.
fn random_ops(rng: &mut Random, t: &Tables, dict_bits: i64, n: i64, far: bool) -> Vec<Op> {
    let mut ops = Vec::with_capacity(n as usize + 1);
    let mut out = 0;
    for _ in 0..n {
        if rng.random() < 0.4 || out == 0 && !far {
            ops.push(Op::Lit(rng.randrange_to(256)));
            out += 1;
            continue;
        }
        let k = rng.randrange_to(16) as usize;
        let span = 1i64 << t.ex_len_bits[k];
        let some = rng.randrange_to(span);
        let extra = rng.choice(&[0, span - 1, some]);
        let length = (t.len_base[k] as i64 + extra + 2).min(MAX_LENGTH);
        let most = if length == 2 { 0x100 } else { 64 << dict_bits };
        let reach = if far { most } else { most.min(out) };
        let (a, b) = (rng.randrange(1, reach + 1), rng.randrange(1, reach.min(0x40) + 1));
        let dist = rng.choice(&[1, reach, a, b]);
        ops.push(Op::Rep(length, dist));
        out += length;
    }
    ops
}

fn with_end(mut ops: Vec<Op>) -> Vec<Op> {
    ops.push(END);
    ops
}

/// The edge cases of explode: (data, chunk).
fn explode_edges(rng: &mut Random, t: &Tables) -> Vec<(Vec<u8>, i64)> {
    let mut cases: Vec<(Vec<u8>, i64)> = Vec::new();
    for (dict_bits, _) in DICT_SIZES {
        for mode in [BINARY, ASCII] {
            let stream = encode(t, mode, dict_bits, &with_end(random_ops(rng, t, dict_bits, 300, false)));
            let mut every: Vec<Op> = (0..256).map(Op::Lit).collect();
            for k in 0..16 {
                let top = (1i64 << t.ex_len_bits[k]) - 1;
                // A set of 0 and the top: 0 comes first.
                let extras: &[i64] = if top == 0 { &[0] } else { &[0, top] };
                for e in extras {
                    let length = t.len_base[k] as i64 + e + 2;
                    if length <= 518 {
                        every.push(Op::Rep(length, 1 + (k as i64 * 37 + e) % 0x100));
                    }
                }
            }
            every.extend((0..64).map(|k: i64| Op::Rep(3, (k << dict_bits) + 1)));
            every.extend((0..64).map(|k: i64| Op::Rep(2, (k << 2) + 4)));
            cases.push((encode(t, mode, dict_bits, &[END]), 0));
            cases.push((encode(t, mode, dict_bits, &with_end(every)), 0));
            for chunk in [0, 5, 7, 0x7FF, 1] {
                cases.push((stream.clone(), chunk));
            }
            cases.push((stream[..stream.len() - 1].to_vec(), 0));
            cases.push((stream[..stream.len() - 2].to_vec(), 0));
            cases.push((stream[..stream.len() - 3].to_vec(), 0));
            cases.push((stream[..stream.len() / 2].to_vec(), 0));
            let mut more = stream.clone();
            rng.randbytes_into(8, &mut more);
            cases.push((more, 0));
            let mut more = stream[..3].to_vec();
            rng.randbytes_into(0x400, &mut more);
            cases.push((more, 0));
            // A long output: several of the 0x1000-byte writes.
            let mut long = vec![Op::Lit(1)];
            long.extend(std::iter::repeat_n(Op::Rep(MAX_LENGTH, 1), 200));
            cases.push((encode(t, mode, dict_bits, &with_end(long)), 0));
            // Repetitions from before the start, in the dictionary the work buffer holds.
            cases.push((encode(t, mode, dict_bits, &with_end(random_ops(rng, t, dict_bits, 100, true))), 0));
        }
    }
    for data in [&b""[..], b"\x00", b"\x00\x06", b"\x00\x06\x00\x00", b"\x00\x06\x00\x00\x00"] {
        cases.push((data.to_vec(), 0));
    }
    let good = encode(t, BINARY, 6, &with_end(random_ops(rng, t, 6, 50, false)));
    for mode in [2, 0x80, 0xFF] {
        let mut c = good.clone();
        c[0] = mode;
        cases.push((c, 0));
    }
    for dict_bits in [0, 3, 7, 0xFF] {
        let mut c = good.clone();
        c[1] = dict_bits;
        cases.push((c.clone(), 0));
        c[0] = 2;
        cases.push((c, 0));
    }
    cases
}

fn random_implode(rng: &mut Random) -> Case {
    let (a, b, c) = (rng.randrange_to(0x10), rng.randrange_to(0x2000), rng.randrange_to(0x8000));
    let n = rng.choice(&[a, b, c]) as usize;
    let data = if rng.random() < 0.9 {
        if rng.choice(&[true, false]) { text(rng, n) } else { mixed(rng, n) }
    } else {
        rng.randbytes(n)
    };
    let mode = rng.choice(&[BINARY, ASCII]);
    let size = rng.choice(&[0x400, 0x800, 0x1000]);
    let some = rng.randrange(1, 0x1800);
    let chunk = rng.choice(&[0, 0, 0, some]);
    inline(Fun::Implode, &data, chunk, mode, size)
}

fn random_explode(rng: &mut Random, t: &Tables) -> Case {
    let mode = rng.choice(&[BINARY, ASCII]);
    let dict_bits = rng.choice(&[4, 5, 6]);
    let n = rng.randrange(1, 2000);
    let far = rng.random() < 0.1;
    let mut ops = random_ops(rng, t, dict_bits, n, far);
    if rng.random() < 0.9 {
        ops.push(END);
    }
    let mut data = encode(t, mode, dict_bits, &ops);
    let r = rng.random();
    if r < 0.1 {
        let k = rng.randrange_to(data.len() as i64 + 1);
        data.truncate(k as usize);
    } else if r < 0.2 {
        let k = rng.randrange(2, data.len() as i64) as usize;
        data[k] ^= 1 << rng.randrange_to(8);
    }
    let some = rng.randrange(5, 0x1000);
    let chunk = rng.choice(&[0, 0, 0, some]);
    inline(Fun::Explode, &data, chunk, BINARY, 0x1000)
}

// The saves and scenarios, and Civ3XInf.dat, the one other compressed file, which the game
// decompresses to Extras\Jaimo.zip. A compressed one has a DCL header: binary or ASCII, a
// dictionary of 4 to 6 bits.
fn corpus_wanted(p: &str) -> bool {
    [".sav", ".bic", ".biq", ".bix", "civ3xinf.dat"].iter().any(|e| p.ends_with(e))
}

fn corpus_keep(d: &[u8]) -> bool {
    d.len() > 2 && d[0] < 2 && (4..=6).contains(&d[1])
}

// Guest code.

/// log_value of what `load` leaves in eax: appends it to the call log of the stream in ecx
/// and goes on with its hash; it keeps every register but eax and edx.
fn log_eax(load: Vec<String>) -> Vec<String> {
    let mut out = load;
    out.extend(lines![
        format!("inc dword ptr [ecx+{S_LOG_COUNT}]"),
        format!("mov edx, dword ptr [ecx+{S_LOG_HASH}]"),
        "xor edx, eax",
        format!("imul edx, edx, {FNV_PRIME:#x}"),
        format!("mov dword ptr [ecx+{S_LOG_HASH}], edx"),
        format!("mov edx, dword ptr [ecx+{S_LOG_PTR}]"),
        format!("cmp edx, dword ptr [ecx+{S_LOG_END}]"),
        "jae 9f",
        "mov dword ptr [edx], eax",
        format!("add dword ptr [ecx+{S_LOG_PTR}], 4"),
        "9:"
    ]);
    out
}

fn log_value(value: &str) -> Vec<String> {
    log_eax(vec![format!("mov eax, {value}")])
}

/// After the callback's four pushes: logs its tag, the buffer, &size (STACK_ARGUMENT for a
/// local of the library's) and size.
fn log_call(tag: i64) -> Vec<String> {
    let mut out = lines!["mov ecx, dword ptr [esp+28]"];
    out.extend(log_value(&format!("{tag:#x}")));
    out.extend(log_value("dword ptr [esp+20]"));
    out.extend(log_eax(stack_masked("mov eax, dword ptr [esp+24]")));
    out.push("mov eax, dword ptr [esp+24]".to_owned());
    out.extend(log_value("dword ptr [eax]"));
    out
}

fn read_callback(name: &str, crc: &str) -> Snip {
    let mut l = lines![format!("{name}:"), "push ebx", "push esi", "push edi", "push ebp"];
    l.extend(log_call(TAG_READ));
    l.extend(lines![
        "mov ebx, dword ptr [esp+28]",
        "mov ecx, dword ptr [esp+24]",
        "mov ecx, dword ptr [ecx]",
        format!("mov eax, dword ptr [ebx+{S_CHUNK}]"),
        "test eax, eax",
        "jz 1f",
        "cmp ecx, eax",
        "jbe 1f",
        "mov ecx, eax",
        "1:",
        format!("mov eax, dword ptr [ebx+{S_IN_LEFT}]"),
        "cmp ecx, eax",
        "jbe 2f",
        "mov ecx, eax",
        "2:",
        format!("mov esi, dword ptr [ebx+{S_IN}]"),
        "mov edi, dword ptr [esp+20]",
        format!("add dword ptr [ebx+{S_IN}], ecx"),
        format!("sub dword ptr [ebx+{S_IN_LEFT}], ecx"),
        format!("inc dword ptr [ebx+{S_READS}]"),
        // The count in the param's slot, as the game's callback keeps it.
        "mov dword ptr [esp+28], ecx",
        "rep movsb",
        format!("lea eax, [ebx+{S_CRC_IN}]"),
        "push eax",
        "lea eax, [esp+32]",
        "push eax",
        "push dword ptr [esp+28]",
        format!("call {crc}"),
        "add esp, 12",
        format!("mov dword ptr [ebx+{S_CRC_IN}], eax"),
        "mov eax, dword ptr [esp+28]",
        "pop ebp",
        "pop edi",
        "pop esi",
        "pop ebx",
        "ret"
    ]);
    Snippet::named(l, name).share()
}

fn write_callback(name: &str, crc: &str) -> Snip {
    let mut l = lines![format!("{name}:"), "push ebx", "push esi", "push edi", "push ebp"];
    l.extend(log_call(TAG_WRITE));
    l.extend(lines![
        "mov ebx, dword ptr [esp+28]",
        format!("inc dword ptr [ebx+{S_WRITES}]"),
        "mov ecx, dword ptr [esp+24]",
        "mov ecx, dword ptr [ecx]",
        format!("add dword ptr [ebx+{S_OUT_TOTAL}], ecx"),
        // The count in the param's slot, as the game's callback keeps it.
        "mov dword ptr [esp+28], ecx",
        format!("mov eax, dword ptr [ebx+{S_OUT_LEFT}]"),
        "cmp ecx, eax",
        "jbe 1f",
        "mov ecx, eax",
        "1:",
        "mov esi, dword ptr [esp+20]",
        format!("mov edi, dword ptr [ebx+{S_OUT}]"),
        format!("add dword ptr [ebx+{S_OUT}], ecx"),
        format!("sub dword ptr [ebx+{S_OUT_LEFT}], ecx"),
        "rep movsb",
        format!("lea eax, [ebx+{S_CRC_OUT}]"),
        "push eax",
        "lea eax, [esp+32]",
        "push eax",
        "push dword ptr [esp+28]",
        format!("call {crc}"),
        "add esp, 12",
        format!("mov dword ptr [ebx+{S_CRC_OUT}], eax"),
        "mov eax, dword ptr [esp+28]",
        "pop ebp",
        "pop edi",
        "pop esi",
        "pop ebx",
        "ret"
    ]);
    Snippet::named(l, name).share()
}

// The states.

/// Stack argument k (from 1) at the called function's entry.
fn arg_addr(k: i64) -> i64 {
    ESP0 - t::ESP_SHIFT + 4 * k
}

/// A state that calls the case's function over its data.
fn setup(rng: &mut Random, st: &mut State, c: &Case, read: i64, write: i64) {
    let work = WORK + rng.randrange_to(4);
    // The stale bytes operator new leaves in the work buffer are the state's, not the
    // fill's: the original reads them where the game's does, past the input in implode's
    // window and before the output in explode's, and its outcome depends on them as the
    // game's does.
    let stale = rng.randbytes(c.fun.work_size());
    st.write(work, &stale);
    let size = c.data.len() as i64;
    let out = (IN + size + 0x1000) & !0xFFF;
    assert!(out + 0x1000 <= BIG + BIG_SIZE, "dcl: {size:#x} bytes of input leave no room for the output");
    match &c.data {
        Input::File(..) => c.data.write(st, IN),
        Input::Bytes(b) if !b.is_empty() => c.data.write(st, IN),
        Input::Bytes(_) => {}
    }
    let (crc_in, crc_out) = (rng.getrandbits(32), rng.getrandbits(32));
    w32(st, STREAM, &[IN, size, c.chunk, out, BIG + BIG_SIZE - out, 0, 0, 0, crc_in, crc_out, c.mode, c.dict_size, 0, FNV_BASIS, LOG, LOG + LOG_SIZE]);
    if c.fun == Fun::Implode {
        w32(st, arg_addr(1), &[read, write, work, STREAM, STREAM + S_MODE, STREAM + S_DICT]);
    } else {
        w32(st, arg_addr(1), &[read, write, work, STREAM]);
    }
}

/// The DCL's tests, of the hand-written functions and of the recompiled ones, if
/// overrides.toml lists them for this test: the game's places and sizes of the named globals
/// give the tables, which the copies read at their relocated places.
fn dcl_tests(core: &mut Gen) -> Vec<Test> {
    let by_name = by_name(core, "dcl", &NAMES);
    if by_name.is_empty() {
        return Vec::new();
    }
    let vas: Vec<i64> = NAMES.iter().map(|n| by_name[*n].entry as i64).collect();
    let implode = &by_name["implode"];
    let p = core.prepare(&vas, &implode.name, &implode.globals, &[]).unwrap_or_else(|w| panic!("dcl waits on {w:?}"));
    assert!(p.imports.is_empty() && !p.copied.iter().any(|f| core.infos[f].has_x87), "dcl: the library calls imports or uses the x87, which its test does not set up");
    let img = &core.prog.img;
    let size_of = |n: &str| core.names.sizes.get(&n.to_owned()).copied().unwrap_or(4);
    let mut init: OrdMap<i64, Vec<u8>> = OrdMap::default();
    for (n, a) in core.names.globals.iter() {
        if n.starts_with("dcl_") || n.starts_with("implode_") || n.starts_with("explode_") {
            init.insert(game_place(*a), img.read(*a, size_of(n)).to_vec());
        }
    }
    for (a, d) in core.init_of(&p.copied) {
        init.insert(a, d);
    }
    let tables = Tables::of(|n| img.read(core.names.globals.get(&n.to_owned()).copied().unwrap(), size_of(n)).to_vec());

    // The hand-written functions' copies, whose entries the lifted side replaces with them,
    // and the callbacks of each side.
    let mut own: Vec<Snip> = Vec::new();
    for (n, va) in NAMES.iter().zip(&vas) {
        let s = copy_snippet(EXE, *va, &core.infos[va], &format!("D_{n}"), "O").share();
        core.hand_written.insert(s.name.clone(), format!("civ3_tested_{n}"));
        own.push(s);
    }
    let sides: Vec<(&str, Snip, Snip)> = [("hand-written", own[0].name.clone()), ("recompiled", label(EXE, vas[0], "O"))]
        .into_iter()
        .map(|(who, crc)| {
            let tag = who.replace('-', "_");
            (who, read_callback(&format!("DCL_read_{tag}"), &crc), write_callback(&format!("DCL_write_{tag}"), &crc))
        })
        .collect();
    let target_of = |side: usize, f: Fun| -> Snip {
        let k = 1 + (f == Fun::Explode) as usize;
        if side == 0 { own[k].clone() } else { core.copies[&vas[k]].clone() }
    };

    let mut rng = Random::from_str("dcl");
    let mut groups: Vec<(Fun, String, Arc<Vec<Case>>)> = Vec::new();
    let mut edges = implode_edges(&mut rng);
    edges.extend((0..RANDOM_STATES).map(|_| random_implode(&mut rng)));
    groups.push((Fun::Implode, "edge cases".to_owned(), Arc::new(edges)));
    let mut edges: Vec<Case> = explode_edges(&mut rng, &tables).into_iter().map(|(d, ch)| inline(Fun::Explode, &d, ch, BINARY, 0x1000)).collect();
    edges.extend((0..RANDOM_STATES).map(|_| random_explode(&mut rng, &tables)));
    groups.push((Fun::Explode, "edge cases".to_owned(), Arc::new(edges)));

    let files = corpus::scan(&core.corpus, corpus_wanted, corpus_keep);
    let codes = Codes::of(&tables);
    let jobs = std::thread::available_parallelism().map_or(1, |n| n.get());
    let plain = par_map(files.len(), jobs, |k| decode(&tables, &codes, &files[k].data));
    let dir = core.data_dir.join("dcl");
    for (f, plain) in files.iter().zip(plain) {
        let name = corpus::basename(&f.path).to_owned();
        let key = f.hex();
        let packed: Arc<str> = Arc::from(dir.join(format!("{key}.dcl")).to_str().unwrap());
        let case = Case { fun: Fun::Explode, data: Input::File(packed, f.data.clone()), chunk: 0, mode: BINARY, dict_size: 0x1000 };
        groups.push((Fun::Explode, name.clone(), Arc::new(vec![case])));
        let Some(plain) = plain else {
            eprintln!("dcl: {} does not decompress, so only explode runs over it", f.path);
            continue;
        };
        let raw: Arc<str> = Arc::from(dir.join(format!("{key}.raw")).to_str().unwrap());
        let dict_size = DICT_SIZES.iter().find(|d| d.0 == f.data[1] as i64).unwrap().1;
        let case = Case { fun: Fun::Implode, data: Input::File(raw, Arc::from(plain)), chunk: 0, mode: f.data[0] as i64, dict_size };
        groups.push((Fun::Implode, name, Arc::new(vec![case])));
    }

    // ecx and edx as gen_overrides compares them: all of them with `frame`, else the parts
    // each function's `keeps` lists.
    let masks = |fun: Fun| -> Masks {
        let (a, b) = kept_bits(&by_name[fun.name()]);
        [(ECX as i64, a), (EDX as i64, b)].into_iter().filter(|(_, m)| *m != M32).collect()
    };
    let init = globals_init(init.items);
    let mut tests = Vec::new();
    for (fun, desc, cases) in groups {
        for (side, (who, read, write)) in sides.iter().enumerate() {
            let (read, write) = (read.clone(), write.clone());
            let target = target_of(side, fun);
            let ret = format!("R_DCL_{}_{}", fun.name(), tests.len());
            let mut deps = vec![target.clone()];
            if side == 0 {
                deps.extend(own.iter().cloned());
            }
            deps.extend(p.closure.iter().map(|f| core.copies[f].clone()));
            deps.push(read.clone());
            deps.push(write.clone());
            let snip = caller(&target.name, &ret, deps);
            let nstates = cases.len();
            let cases = cases.clone();
            let make: IndexedCon = Arc::new(move |rng, st, index| {
                setup(rng, st, &cases[index], read.entry(), write.entry());
                Ok(())
            });
            let maker = Arc::new(StateGen { cons: vec![init.clone()], x87: None, df: false, indexed: vec![make] });
            let mut test = dedicated_test(snip, "dcl", format!("{who} {} {desc}", fun.name()), maker, nstates, ret, &p, format!("overrides:dcl:{}:{desc}", fun.name()), &core.keeps, LIMITS);
            test.gpr_masks = masks(fun);
            tests.push(test);
        }
    }
    // The longest first, so that the driver processes share them out evenly.
    tests.sort_by_key(|t| if t.desc.contains("edge cases") { -(t.nstates as i64) } else { 0 });
    tests
}

pub fn module() -> Module {
    Module {
        name: "dcl",
        dedicated: vec![Dedicated { group: "dcl", names: &NAMES, make: dcl_tests }],
        ..Module::default()
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn expand(ops: &[Op]) -> Vec<u8> {
        let mut out = Vec::new();
        for op in ops {
            match op {
                Op::Lit(b) => out.push(*b as u8),
                Op::Rep(n, dist) => {
                    for _ in 0..*n {
                        out.push(out[out.len() - *dist as usize]);
                    }
                }
            }
        }
        out
    }

    // The dcl test's streams: what encode() writes, decode() reads back, here with codes of
    // fixed lengths in the place of the image's.
    #[test]
    fn dcl_streams() {
        let t = Tables {
            ascii_bits: vec![8; 256],
            ascii_codes: (0..256).collect(),
            len_bits: vec![4; 16],
            len_codes: (0..16).collect(),
            ex_len_bits: [[0u8; 8].as_slice(), &[1, 2, 3, 4, 5, 6, 7, 8]].concat(),
            len_base: vec![0, 1, 2, 3, 4, 5, 6, 7, 8, 10, 14, 22, 38, 70, 134, 262],
            dist_bits: vec![6; 64],
            dist_codes: (0..64).collect(),
        };
        let c = Codes::of(&t);
        let mut ops = vec![Op::Lit(0x41), Op::Lit(0xFF), Op::Rep(2, 1), Op::Rep(3, 4), Op::Rep(518, 2)];
        ops.extend((0..256).map(Op::Lit));
        ops.extend([Op::Rep(9, 0x100), Op::Rep(2, 0x100)]);
        let want = expand(&ops);
        for mode in [BINARY, ASCII] {
            for bits in [4, 5, 6] {
                let mut ended: Vec<Op> = ops.iter().map(|o| match o { Op::Lit(b) => Op::Lit(*b), Op::Rep(n, d) => Op::Rep(*n, *d) }).collect();
                ended.push(END);
                let data = encode(&t, mode, bits, &ended);
                assert_eq!(data[..2], [mode as u8, bits as u8]);
                assert_eq!(decode(&t, &c, &data), Some(want.clone()));
                // It ends early.
                assert_eq!(decode(&t, &c, &data[..data.len() - 1]), None);
                assert_eq!(decode(&t, &c, &encode(&t, mode, bits, &ops)), None);
            }
        }
        // A repetition from before the start, and a header of no mode.
        assert_eq!(decode(&t, &c, &encode(&t, BINARY, 6, &[Op::Lit(1), Op::Rep(3, 2), END])), None);
        assert_eq!(decode(&t, &c, b"\x02\x06\x00\x00"), None);
    }
}
