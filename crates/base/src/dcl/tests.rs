//! Reference test vectors for DCL implode/explode on generated inputs:
//! `dcl.txt` has each implode's result, its output's size and FNV-1a 64
//! (and the bytes of a small one), and the explode of that output, of
//! mutants of it, and of noise with each header.

use super::*;
use crate::hash::{FNV_BASIS, fnv1a64};

struct TestIo<'a> {
	input: &'a [u8],
	at: usize,
	chunk: usize,
	out: Vec<u8>,
	writes: usize,
}

impl<'a> TestIo<'a> {
	fn new(input: &'a [u8], chunk: usize) -> Self {
		Self {
			input,
			at: 0,
			chunk,
			out: Vec::new(),
			writes: 0,
		}
	}
}

impl Io for TestIo<'_> {
	fn read(&mut self, buffer: &mut [u8]) -> u32 {
		let mut n = buffer.len().min(self.input.len() - self.at);
		if self.chunk != 0 {
			n = n.min(self.chunk);
		}
		buffer[..n].copy_from_slice(&self.input[self.at..self.at + n]);
		self.at += n;
		n as u32
	}
	fn write(&mut self, buffer: &[u8]) {
		self.out.extend_from_slice(buffer);
		self.writes += 1;
	}
}

fn generate(kind: u32, n: usize, seed: u32) -> Vec<u8> {
	let mut seed = seed;
	let mut next = || {
		seed = seed.wrapping_mul(214_013).wrapping_add(2_531_011);
		seed >> 16 & 0x7fff
	};
	let words: [&[u8]; 11] = [
		b"the ", b"city ", b"of ", b"Rome ", b"builds ", b"a ", b"granary", b"\r\n", b"Temple ",
		b"and ", b"walls ",
	];
	match kind {
		0 => (0..n).map(|_| next() as u8).collect(),
		1 => vec![0; n],
		2 => {
			let mut v = Vec::with_capacity(n);
			while v.len() < n {
				let word = words[(next() % 11) as usize];
				let take = word.len().min(n - v.len());
				v.extend_from_slice(&word[..take]);
			}
			v
		}
		3 => (0..n)
			.map(|_| {
				if next() % 4 == 0 {
					next() as u8
				} else {
					b'a' + (next() % 3) as u8
				}
			})
			.collect(),
		_ => (0..n).map(|k| ((k / 7) % 251) as u8).collect(),
	}
}

fn fnv(bytes: &[u8]) -> String {
	format!("{:016x}", fnv1a64(bytes, FNV_BASIS))
}

fn hex(bytes: &[u8]) -> String {
	bytes.iter().map(|b| format!("{b:02x}")).collect()
}

#[test]
fn implode_and_explode_as_the_cpp_library() {
	let lines: Vec<&str> = include_str!("dcl.txt").lines().collect();
	let mut at = 0;
	let mut seed = 99;
	while lines[at].starts_with('I') {
		let w: Vec<&str> = lines[at].split(' ').collect();
		let (kind, n, mode, dict, chunk) = (
			w[1].parse().unwrap(),
			w[2].parse().unwrap(),
			w[3].parse().unwrap(),
			w[4].parse().unwrap(),
			w[5].parse().unwrap(),
		);
		let input = generate(kind, n, seed);
		seed += 1;
		let mut io = TestIo::new(&input, chunk);
		let mut work = ImplodeWork::new();
		let r = implode(&mut io, &mut work, mode, dict);
		let mut got = format!(
			"I {kind} {n} {mode} {dict} {chunk} {r} {} {} {}",
			io.out.len(),
			fnv(&io.out),
			io.writes
		);
		if io.out.len() <= 64 {
			got += &format!(
				" {}",
				if io.out.is_empty() {
					"!".to_string()
				} else {
					hex(&io.out)
				}
			);
		}
		assert_eq!(got, lines[at]);
		at += 1;

		let compressed = io.out;
		let mut back = TestIo::new(&compressed, chunk);
		let e = explode(&mut back, &mut ExplodeWork::new());
		let got = format!(
			"E {e} {} {} {}",
			back.out.len(),
			fnv(&back.out),
			u8::from(back.out == input)
		);
		assert_eq!(got, lines[at], "explode of {}", lines[at - 1]);
		at += 1;

		for m in 0..3u32 {
			if compressed.len() <= 16 {
				break;
			}
			let mut mutant = compressed.clone();
			let mut ms = m * 7919 + compressed.len() as u32;
			let mut next = || {
				ms = ms.wrapping_mul(214_013).wrapping_add(2_531_011);
				ms >> 16 & 0x7fff
			};
			let mut got = String::from("M");
			for _ in 0..=m {
				let at = 3 + next() as usize % (mutant.len() - 3);
				let x = (1 + next() % 255) as u8;
				mutant[at] ^= x;
				got += &format!(" {at}:{x}");
			}
			let mut io = TestIo::new(&mutant, 0);
			let e = explode(&mut io, &mut ExplodeWork::new());
			got += &format!(" = {e} {} {} {}", io.out.len(), fnv(&io.out), io.writes);
			assert_eq!(got, lines[at]);
			at += 1;
		}
	}

	let mut gseed = 7u32;
	let mut gnext = || {
		gseed = gseed.wrapping_mul(214_013).wrapping_add(2_531_011);
		gseed >> 16 & 0x7fff
	};
	for k in 0..120u32 {
		let n = 3 + (gnext() % 3000) as usize;
		let mut data: Vec<u8> = (0..n).map(|_| gnext() as u8).collect();
		data[0] = (k % 3) as u8;
		data[1] = (3 + k % 5) as u8;
		let chunk = if k % 4 == 0 {
			0
		} else {
			1 + (gnext() % 900) as usize
		};
		let mut io = TestIo::new(&data, chunk);
		let e = explode(&mut io, &mut ExplodeWork::new());
		let got = format!(
			"G {k} {n} {chunk} {e} {} {} {}",
			io.out.len(),
			fnv(&io.out),
			io.writes
		);
		assert_eq!(got, lines[at]);
		at += 1;
	}

	let text = generate(2, 1000, 5);
	let crc = crc32(&text, 0xffff_ffff);
	let crc2 = crc32(&text[..10], crc);
	assert_eq!(format!("C {crc:08x} {crc2:08x}"), lines[at]);
	assert_eq!(at + 1, lines.len());
}

#[test]
fn crc_without_inversions() {
	// The reflected table's CRC-32 of "123456789" from !0, before the usual
	// final inversion.
	assert_eq!(!crc32(b"123456789", 0xffff_ffff), 0xcbf4_3926);
	assert_eq!(crc32(b"", 5), 5);
}
