//! Reference test vectors for the printf engine: each line of `printf.txt`
//! is a format, the count (- for none), the arguments, and the expected
//! result and bytes (for a count, the buffer's first count + 1 bytes, which
//! start as 0x7f).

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

enum Spec {
	Int(u32),
	Double(u64),
	Text(Option<Vec<u8>>),
	Wide(Option<Vec<u16>>),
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

		let args: Vec<Arg> = specs
			.iter()
			.map(|s| match s {
				Spec::Int(v) => Arg::Int(*v),
				Spec::Double(bits) => Arg::Double(f64::from_bits(*bits)),
				Spec::Text(text) => Arg::Text(text.as_deref()),
				Spec::Wide(text) => Arg::Wide(text.as_deref()),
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
		if ret != expected_ret || out != expected {
			failures.push(format!(
				"{line}\n  got {ret} {:?}",
				String::from_utf8_lossy(&out),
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
