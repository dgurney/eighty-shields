//! Reference test vectors for the printf engine: each line of `printf.txt`
//! is a format, the count (- for none), the arguments, and the expected
//! result, bytes (for a count, the buffer's first count + 1 bytes, which
//! start as 0x7f) and what %n wrote to a word that starts as 0xaaaa5555.

use std::cell::Cell;

use super::*;

fn unescape(s: &str) -> Vec<u8> {
	let b = s.as_bytes();
	let mut out = Vec::new();
	let mut i = 0;
	while i < b.len() {
		if b[i] == b'\\' && b.get(i + 1) == Some(&b'x') {
			out.push(u8::from_str_radix(&s[i + 2..i + 4], 16).unwrap());
			i += 4;
		} else if b[i] == b'\\' {
			out.push(b[i + 1]);
			i += 2;
		} else {
			out.push(b[i]);
			i += 1;
		}
	}
	out
}

fn unhex(s: &str) -> Vec<u8> {
	if s == "!" {
		return Vec::new();
	}
	(0..s.len())
		.step_by(2)
		.map(|i| u8::from_str_radix(&s[i..i + 2], 16).unwrap())
		.collect()
}

enum Spec {
	Int(u32),
	Double(u64),
	Text(Option<Vec<u8>>),
	Wide(Option<Vec<u16>>),
	Counted(Option<(u16, u16, Vec<u8>)>),
	Count,
}

fn spec(token: &str) -> Spec {
	let (kind, value) = token.split_at(2);
	match kind {
		"i:" => Spec::Int(u32::from_str_radix(value, 16).unwrap()),
		"d:" => Spec::Double(u64::from_str_radix(value, 16).unwrap()),
		"s:" => Spec::Text((value != "-").then(|| unescape(value))),
		"w:" => Spec::Wide((value != "-").then(|| {
			if value == "!" {
				return Vec::new();
			}
			(0..value.len())
				.step_by(4)
				.map(|i| u16::from_str_radix(&value[i..i + 4], 16).unwrap())
				.collect()
		})),
		"z:" => Spec::Counted((value != "-").then(|| {
			let mut parts = value.split(',');
			let length = parts.next().unwrap().parse().unwrap();
			let maximum = parts.next().unwrap().parse().unwrap();
			let mut bytes = unhex(parts.next().unwrap());
			bytes.extend_from_slice(&[0, 0]);
			(length, maximum, bytes)
		})),
		"n:" => Spec::Count,
		_ => panic!("argument {token}"),
	}
}

#[test]
fn every_case_as_the_cpp_engine() {
	let mut failures = Vec::new();
	let vectors = include_str!("printf.txt");
	for line in vectors.lines() {
		let fields: Vec<&str> = line.split('\t').collect();
		let format = unescape(fields[0]);
		let specs: Vec<Spec> = fields[2]
			.split(' ')
			.filter(|t| !t.is_empty())
			.map(spec)
			.collect();
		let expected_ret: u32 = fields[3].parse().unwrap();
		let expected = unescape(fields[4]);
		let expected_slot = u32::from_str_radix(fields[5], 16).unwrap();

		let slot = Cell::new(0xaaaa_5555u32);
		let counted: Vec<Option<Counted>> = specs
			.iter()
			.map(|s| match s {
				Spec::Counted(Some((length, maximum, bytes))) => Some(Counted {
					length: *length,
					maximum: *maximum,
					buffer: Some(bytes),
				}),
				_ => None,
			})
			.collect();
		let args: Vec<Arg> = specs
			.iter()
			.zip(&counted)
			.map(|(s, c)| match s {
				Spec::Int(v) => Arg::Int(*v),
				Spec::Double(bits) => Arg::Double(f64::from_bits(*bits)),
				Spec::Text(text) => Arg::Text(text.as_deref()),
				Spec::Wide(text) => Arg::Wide(text.as_deref()),
				Spec::Counted(_) => Arg::Counted(c.as_ref()),
				Spec::Count => Arg::Count(&slot),
			})
			.collect();
		let (ret, out) = if fields[1] == "-" {
			let mut out = Vec::new();
			let ret = format_into(&mut out, &format, &mut Arguments::new(&args));
			(ret, out)
		} else {
			let count: u32 = fields[1].parse().unwrap();
			let mut buffer = vec![0x7fu8; count as usize + 1];
			let ret = vsnprintf(&mut buffer, count, &format, &mut Arguments::new(&args));
			(ret, buffer)
		};
		// Where %n ended the format, the reference buffer was read to its NUL.
		let out = if fields[1] == "-" && ret == u32::MAX {
			crate::text::until_nul(&out).to_vec()
		} else {
			out
		};
		if ret != expected_ret || out != expected || slot.get() != expected_slot {
			failures.push(format!(
				"{line}\n  got {ret} {:?} {:08x}",
				String::from_utf8_lossy(&out),
				slot.get()
			));
		}
	}
	assert!(
		failures.is_empty(),
		"{} of {} cases differ:\n{}",
		failures.len(),
		vectors.lines().count(),
		failures.join("\n")
	);
}

#[test]
fn sprintf_gives_the_text() {
	let name = crate::FixedString::<8>::from_text(b"Rome");
	assert_eq!(
		sprintf(
			b"%s has %d citizens (%.1f%%)",
			&[(&name).into(), 7.into(), 12.25.into()]
		),
		b"Rome has 7 citizens (12.3%)"
	);
	assert_eq!(sprintf(b"%s", &[Arg::Text(None)]), b"(null)");
	assert_eq!(sprintf(b"%e", &[1e300.into()]), b"1.000000e+300");
}

#[test]
fn a_line_is_its_own_arguments() {
	// The line's first word is "x %d" read as a number.
	let mut out = Vec::new();
	let line = b"x %d y\0";
	let ret = format_into(&mut out, b"x %d y", &mut Arguments::from_line(line));
	assert_eq!(ret as usize, out.len());
	assert_eq!(
		out,
		format!("x {} y", u32::from_le_bytes(*b"x %d") as i32).as_bytes()
	);
	// A string argument from the line is a null string; past the line's
	// words, zero.
	let mut out = Vec::new();
	format_into(
		&mut out,
		b"%s %d %d %d",
		&mut Arguments::from_line(b"%s %d %d %d\0"),
	);
	assert_eq!(
		out,
		format!(
			"(null) {} {} 0",
			u32::from_le_bytes(*b"d %d") as i32,
			u32::from_le_bytes(*b" %d\0") as i32
		)
		.as_bytes()
	);
}
