//! MSVC 6's printf engine (_output, 0x0064f8f6), for every format the game
//! writes: its `__lookuptable` state machine, its flags and sizes (`h`,
//! `l`, `w`, `I64`), `%s %S %c %C %Z %d %i %u %o %x %X %p %n %e %E %f %g
//! %G`, and its floating-point text (_cfltcvt 0x0064e1da, _fltout2
//! 0x00654561, _fptostr 0x006544ea): the exact decimal digits rounded half
//! up at 17 significant digits, then to the conversion's, three-digit
//! exponents, an unsigned zero and `1#INF`, `1#QNAN`, `1#IND`, `1#SNAN`.
//!
//! The arguments are a list of `Arg`, which the engine takes 32-bit word by
//! word as the original's varargs: a double is two words (low half first),
//! and a conversion that takes a word of a different kind reads it as that
//! kind (an integer read as a string is a null string). A pointer argument
//! read as a number reads 0, since pointers have no original 32-bit
//! address here.

use std::cell::Cell;

use super::streams::{CrtFile, put_byte};
use super::strings::{_ctype, is_decimal_digit, lower_ascii};

crate::literal!(
	/// The parser's classes of the characters from ' ' to 'x' (low
	/// nibbles), and its next states by state and class (high nibbles).
	pub __lookuptable: [u8; 0x59] = [
		0x06, 0x00, 0x00, 0x06, 0x00, 0x01, 0x00, 0x00, 0x10, 0x00, 0x03, 0x06, 0x00, 0x06, 0x02, 0x10,
		0x04, 0x45, 0x45, 0x45, 0x05, 0x05, 0x05, 0x05, 0x05, 0x35, 0x30, 0x00, 0x50, 0x00, 0x00, 0x00,
		0x00, 0x20, 0x28, 0x38, 0x50, 0x58, 0x07, 0x08, 0x00, 0x37, 0x30, 0x30, 0x57, 0x50, 0x07, 0x00,
		0x00, 0x20, 0x20, 0x08, 0x00, 0x00, 0x00, 0x00, 0x08, 0x60, 0x68, 0x60, 0x60, 0x60, 0x60, 0x00,
		0x00, 0x70, 0x70, 0x78, 0x78, 0x78, 0x78, 0x08, 0x07, 0x08, 0x00, 0x00, 0x07, 0x00, 0x08, 0x08,
		0x08, 0x00, 0x00, 0x08, 0x00, 0x08, 0x00, 0x07, 0x08,
	]
);
crate::string!(pub str_null = b"(null)");
crate::literal!(pub str_wnull: [u16; 7] = [0x28, 0x6e, 0x75, 0x6c, 0x6c, 0x29, 0]);
crate::string!(pub str_e000 = b"e+000");
crate::string!(pub str_qnan = b"1#QNAN");
crate::string!(pub str_inf = b"1#INF");
crate::string!(pub str_ind = b"1#IND");
crate::string!(pub str_snan = b"1#SNAN");

/// An ANSI_STRING or UNICODE_STRING for `%Z`: its length in bytes, its
/// capacity, and its buffer.
#[derive(Clone, Copy, Debug)]
pub struct Counted<'a> {
	pub length: u16,
	pub maximum: u16,
	pub buffer: Option<&'a [u8]>,
}

/// An argument of a format, as the caller passes it.
#[derive(Clone, Copy, Debug)]
pub enum Arg<'a> {
	/// An int, an unsigned, a char or an enum: a word.
	Int(u32),
	/// A double: two words.
	Double(f64),
	/// A `char*` (None for null).
	Text(Option<&'a [u8]>),
	/// A `wchar_t*` (None for null).
	Wide(Option<&'a [u16]>),
	/// An ANSI_STRING* or UNICODE_STRING*.
	Counted(Option<&'a Counted<'a>>),
	/// An `int*` or `short*`, which `%n` writes the count to.
	Count(&'a Cell<u32>),
}

impl From<i32> for Arg<'_> {
	fn from(v: i32) -> Self {
		Arg::Int(v as u32)
	}
}
impl From<u32> for Arg<'_> {
	fn from(v: u32) -> Self {
		Arg::Int(v)
	}
}
impl From<f64> for Arg<'_> {
	fn from(v: f64) -> Self {
		Arg::Double(v)
	}
}
impl<'a> From<&'a [u8]> for Arg<'a> {
	fn from(v: &'a [u8]) -> Self {
		Arg::Text(Some(v))
	}
}
impl<'a, const N: usize> From<&'a [u8; N]> for Arg<'a> {
	fn from(v: &'a [u8; N]) -> Self {
		Arg::Text(Some(v))
	}
}
impl<'a, const N: usize> From<&'a crate::FixedString<N>> for Arg<'a> {
	fn from(v: &'a crate::FixedString<N>) -> Self {
		Arg::Text(Some(v.view()))
	}
}

/// The arguments as the engine takes them: a word at a time.
pub struct Arguments<'a> {
	args: &'a [Arg<'a>],
	next: usize,
	high: Option<u32>,
	line: Option<&'a [u8]>,
}

impl<'a> Arguments<'a> {
	pub fn new(args: &'a [Arg<'a>]) -> Self {
		Self {
			args,
			next: 0,
			high: None,
			line: None,
		}
	}

	/// The words of a line that is its own format: Direct IP's
	/// fprintf(stream, line) passes no arguments, and the words after its
	/// format argument are the line's own bytes, its NUL included.
	pub fn from_line(line: &'a [u8]) -> Self {
		Self {
			args: &[],
			next: 0,
			high: None,
			line: Some(line),
		}
	}

	fn take(&mut self) -> Option<Arg<'a>> {
		let arg = *self.args.get(self.next)?;
		self.next += 1;
		Some(arg)
	}

	// The next word as an argument of its own: a double's high half after
	// its low half.
	fn word(&mut self) -> Arg<'a> {
		if let Some(high) = self.high.take() {
			return Arg::Int(high);
		}
		match self.take() {
			Some(Arg::Double(d)) => {
				let bits = d.to_bits();
				self.high = Some((bits >> 32) as u32);
				Arg::Int(bits as u32)
			}
			Some(arg) => arg,
			None => Arg::Int(0),
		}
	}

	fn line_word(&mut self) -> Option<u32> {
		let line = self.line.filter(|line| !line.is_empty())?;
		let n = line.len().min(4);
		let mut bytes = [0; 4];
		bytes[..n].copy_from_slice(&line[..n]);
		self.line = Some(&line[n..]);
		Some(u32::from_le_bytes(bytes))
	}

	pub fn integer(&mut self) -> u32 {
		if let Some(word) = self.line_word() {
			return word;
		}
		match self.word() {
			Arg::Int(v) => v,
			_ => 0,
		}
	}

	pub fn wide_integer(&mut self) -> u64 {
		let low = self.integer();
		u64::from(low) | u64::from(self.integer()) << 32
	}

	// The memory a pointer argument points to, as bytes.
	fn pointer(&mut self) -> Option<Vec<u8>> {
		if self.line_word().is_some() {
			return None;
		}
		match self.word() {
			Arg::Text(text) => text.map(<[u8]>::to_vec),
			Arg::Wide(text) => {
				text.map(|units| units.iter().flat_map(|u| u.to_le_bytes()).collect())
			}
			Arg::Counted(counted) => counted.map(|c| {
				let mut bytes = c.length.to_le_bytes().to_vec();
				bytes.extend_from_slice(&c.maximum.to_le_bytes());
				bytes.extend_from_slice(&[0; 4]);
				bytes
			}),
			Arg::Count(count) => Some(count.get().to_le_bytes().to_vec()),
			Arg::Int(_) | Arg::Double(_) => None,
		}
	}

	fn counted(&mut self) -> Option<Counted<'a>> {
		if self.line_word().is_some() {
			return None;
		}
		match self.word() {
			Arg::Counted(counted) => counted.copied(),
			_ => None,
		}
	}

	fn destination(&mut self) -> Option<&'a Cell<u32>> {
		match self.word() {
			Arg::Count(count) => Some(count),
			_ => None,
		}
	}

	fn address(&mut self) -> u32 {
		self.integer()
	}
}

// The flags of a conversion.
const FL_SIGN: u32 = 0x1;
const FL_SIGNSP: u32 = 0x2;
const FL_LEFT: u32 = 0x4;
const FL_LEADZERO: u32 = 0x8;
const FL_LONG: u32 = 0x10;
const FL_SHORT: u32 = 0x20;
const FL_SIGNED: u32 = 0x40;
const FL_ALTERNATE: u32 = 0x80;
const FL_NEGATIVE: u32 = 0x100;
const FL_FORCEOCTAL: u32 = 0x200;
const FL_WIDECHAR: u32 = 0x800;
const FL_I64: u32 = 0x8000;

// The parser's states.
const NORMAL: u32 = 0;
const PERCENT: u32 = 1;
const FLAG: u32 = 2;
const WIDTH: u32 = 3;
const DOT: u32 = 4;
const PRECIS: u32 = 5;
const SIZE: u32 = 6;
const TYPE: u32 = 7;

struct Out<F> {
	put: F,
	charsout: u32,
}

impl<F: FnMut(u8) -> bool> Out<F> {
	fn write_char(&mut self, ch: u8) {
		if self.charsout != u32::MAX {
			self.charsout = if (self.put)(ch) {
				self.charsout + 1
			} else {
				u32::MAX
			};
		}
	}
	fn pad(&mut self, ch: u8, mut n: u32) {
		while (n as i32) > 0 && self.charsout != u32::MAX {
			self.write_char(ch);
			n -= 1;
		}
	}
	fn write(&mut self, data: &[u8], mut n: u32) {
		let mut at = 0;
		while (n as i32) > 0 && self.charsout != u32::MAX {
			self.write_char(data.get(at).copied().unwrap_or(0));
			at += 1;
			n -= 1;
		}
	}
}

fn byte(s: &[u8], at: usize) -> u8 {
	s.get(at).copied().unwrap_or(0)
}

fn sx8(v: u8) -> u32 {
	v as i8 as i32 as u32
}

fn sx16(v: u16) -> u32 {
	v as i16 as i32 as u32
}

/// The format's text, a byte at a time to `put` (false where it fails,
/// which ends the format): the bytes written, or u32::MAX where a write
/// failed or `%n` had no destination.
pub fn render(format: &[u8], args: &mut Arguments<'_>, put: impl FnMut(u8) -> bool) -> u32 {
	let lookup = __lookuptable.get();
	let mut out = Out { put, charsout: 0 };
	let mut conversion: Vec<u8> = Vec::new();
	let mut text: Vec<u8> = Vec::new();
	let mut prefix = [0u8; 2];
	let mut state = NORMAL;
	let (mut flags, mut fldwidth, mut precision, mut prefixlen, mut hexadd, mut textlen) =
		(0u32, 0u32, 0u32, 0u32, 0u32, 0u32);
	let (mut capexp, mut no_output, mut bufferiswide) = (false, false, false);
	let mut at = 0;

	loop {
		let mut ch = byte(format, at);
		at += 1;
		if ch == 0 || (out.charsout as i32) < 0 {
			break;
		}
		// The character's class (by the table's low nibble, 0 outside ' '
		// to 'x'), then the next state (the high nibble of the entry for
		// the class and the state).
		let sch = ch as i8;
		let class = if (b' ' as i8..=b'x' as i8).contains(&sch) {
			u32::from(lookup[(sch - b' ' as i8) as usize] & 0xf)
		} else {
			0
		};
		state = ((lookup[(state + class * 8) as usize] as i8) >> 4) as u32;
		let mut normal = false;
		match state {
			NORMAL => normal = true,
			PERCENT => {
				precision = u32::MAX;
				(capexp, no_output, bufferiswide) = (false, false, false);
				(fldwidth, prefixlen, flags) = (0, 0, 0);
				continue;
			}
			FLAG => {
				flags |= match ch {
					b' ' => FL_SIGNSP,
					b'#' => FL_ALTERNATE,
					b'+' => FL_SIGN,
					b'-' => FL_LEFT,
					b'0' => FL_LEADZERO,
					_ => 0,
				};
				continue;
			}
			WIDTH => {
				if ch == b'*' {
					// A negative width is a '-' flag.
					fldwidth = args.integer();
					if (fldwidth as i32) < 0 {
						flags |= FL_LEFT;
						fldwidth = fldwidth.wrapping_neg();
					}
				} else {
					fldwidth = fldwidth
						.wrapping_mul(10)
						.wrapping_add(sx8(ch))
						.wrapping_sub(u32::from(b'0'));
				}
				continue;
			}
			DOT => {
				precision = 0;
				continue;
			}
			PRECIS => {
				if ch == b'*' {
					// A negative precision is none.
					precision = args.integer();
					if (precision as i32) < 0 {
						precision = u32::MAX;
					}
				} else {
					precision = precision
						.wrapping_mul(10)
						.wrapping_add(sx8(ch))
						.wrapping_sub(u32::from(b'0'));
				}
				continue;
			}
			SIZE => {
				match ch {
					b'I' => {
						if byte(format, at) == b'6' && byte(format, at + 1) == b'4' {
							at += 2;
							flags |= FL_I64;
							continue;
						}
						// A lone I is an ordinary character.
						state = NORMAL;
						normal = true;
					}
					b'h' => flags |= FL_SHORT,
					b'l' => flags |= FL_LONG,
					b'w' => flags |= FL_WIDECHAR,
					_ => {}
				}
				if !normal {
					continue;
				}
			}
			TYPE => {}
			_ => continue,
		}

		if normal {
			bufferiswide = false;
			if _ctype.get()[1 + ch as usize] & 0x8000 != 0 {
				// A lead byte: it and the next character are written as
				// they are.
				out.write_char(ch);
				ch = byte(format, at);
				at += 1;
			}
			out.write_char(ch);
			continue;
		}

		// A conversion.
		match ch {
			b'S' | b's' => {
				if ch == b'S' && flags & (FL_SHORT | FL_LONG | FL_WIDECHAR) == 0 {
					flags |= FL_WIDECHAR;
				}
				// At most `precision` characters, up to the terminator.
				let mut max = if precision == u32::MAX {
					0x7fff_ffff
				} else {
					precision
				};
				let pointed = args.pointer();
				if flags & (FL_LONG | FL_WIDECHAR) != 0 {
					text = pointed.unwrap_or_else(|| {
						str_wnull
							.get()
							.iter()
							.flat_map(|u| u.to_le_bytes())
							.collect()
					});
					bufferiswide = true;
					let mut n = 0;
					while max != 0 && (byte(&text, 2 * n) != 0 || byte(&text, 2 * n + 1) != 0) {
						max -= 1;
						n += 1;
					}
					textlen = n as u32;
				} else {
					text = pointed.unwrap_or_else(|| str_null.get().to_vec());
					let mut n = 0;
					while max != 0 && byte(&text, n) != 0 {
						max -= 1;
						n += 1;
					}
					textlen = n as u32;
				}
			}
			b'C' | b'c' => {
				if ch == b'C' && flags & (FL_SHORT | FL_LONG | FL_WIDECHAR) == 0 {
					flags |= FL_WIDECHAR;
				}
				if flags & (FL_LONG | FL_WIDECHAR) != 0 {
					// wctomb in the C locale (0x006547a7): the byte below
					// 0x100, else nothing.
					let wc = args.integer() & 0xffff;
					if wc < 0x100 {
						conversion = vec![wc as u8];
						textlen = 1;
					} else {
						textlen = u32::MAX;
						no_output = true;
					}
				} else {
					conversion = vec![args.integer() as u8];
					textlen = 1;
				}
				text = conversion.clone();
			}
			b'Z' => {
				// A counted string (ANSI_STRING or UNICODE_STRING: lengths,
				// then the buffer).
				match args.counted() {
					Some(Counted {
						length,
						buffer: Some(buffer),
						..
					}) => {
						text = buffer.to_vec();
						if flags & FL_WIDECHAR != 0 {
							textlen = sx16(length) >> 1;
							bufferiswide = true;
						} else {
							bufferiswide = false;
							textlen = sx16(length);
						}
					}
					_ => {
						text = str_null.get().to_vec();
						textlen = text.len() as u32;
					}
				}
			}
			b'E' | b'G' | b'e' | b'f' | b'g' => {
				if ch == b'E' || ch == b'G' {
					capexp = true;
					ch += b'a' - b'A';
				}
				flags |= FL_SIGNED;
				if (precision as i32) < 0 {
					precision = 6;
				} else if precision == 0 && ch == b'g' {
					precision = 1;
				}
				conversion = float_text(args.wide_integer(), ch, precision as i32, capexp);
				let alternate = flags & FL_ALTERNATE != 0;
				if alternate && precision == 0 {
					force_point(&mut conversion);
				}
				if ch == b'g' && !alternate {
					crop_zeros(&mut conversion);
				}
				text = conversion.clone();
				textlen = text.len() as u32;
				if textlen != 0 && text[0] == b'-' {
					flags |= FL_NEGATIVE;
					text.remove(0);
					textlen -= 1;
				}
			}
			b'n' => {
				// The characters written so far, to the int (or with h the
				// short) the argument points to; nothing is written.
				let Some(count) = args.destination() else {
					return u32::MAX;
				};
				if flags & FL_SHORT != 0 {
					count.set(count.get() & 0xffff_0000 | out.charsout & 0xffff);
				} else {
					count.set(out.charsout);
				}
				no_output = true;
				continue;
			}
			b'p' | b'X' | b'x' | b'o' | b'd' | b'i' | b'u' => {
				let mut radix = 10u32;
				if ch == b'p' {
					precision = 8;
				}
				if matches!(ch, b'p' | b'X' | b'x') {
					hexadd = if ch == b'x' { 0x27 } else { 7 };
					radix = 16;
					if flags & FL_ALTERNATE != 0 {
						// 0x or 0X.
						prefix = [b'0', (hexadd + 0x51) as u8];
						prefixlen = 2;
					}
				} else if ch == b'o' {
					radix = 8;
					if flags & FL_ALTERNATE != 0 {
						flags |= FL_FORCEOCTAL;
					}
				} else if ch != b'u' {
					flags |= FL_SIGNED;
				}
				let mut v: u64 = if ch == b'p' {
					u64::from(args.address())
				} else if flags & FL_I64 != 0 {
					args.wide_integer()
				} else if flags & FL_SHORT != 0 {
					let a = args.integer();
					if flags & FL_SIGNED != 0 {
						a as i16 as i64 as u64
					} else {
						u64::from(a & 0xffff)
					}
				} else if flags & FL_SIGNED != 0 {
					args.integer() as i32 as i64 as u64
				} else {
					u64::from(args.integer())
				};
				if flags & FL_SIGNED != 0 && (v as i64) < 0 {
					v = v.wrapping_neg();
					flags |= FL_NEGATIVE;
				}
				// A precision drops the 0 flag.
				if (precision as i32) < 0 {
					precision = 1;
				} else {
					flags &= !FL_LEADZERO;
				}
				if v == 0 {
					prefixlen = 0;
				}
				conversion = digits(v, radix);
				if radix == 16 && hexadd == 7 {
					conversion.make_ascii_uppercase();
				}
				if precision as usize > conversion.len() {
					let zeros = precision as usize - conversion.len();
					conversion.splice(0..0, std::iter::repeat_n(b'0', zeros));
				}
				if flags & FL_FORCEOCTAL != 0 && conversion.first() != Some(&b'0') {
					conversion.insert(0, b'0');
				}
				text = conversion.clone();
				textlen = text.len() as u32;
			}
			// Any other type keeps the text of the conversion before it.
			_ => {}
		}

		// The conversion's text, with its sign or prefix and padded to the
		// width.
		if !no_output {
			if flags & FL_SIGNED != 0 {
				let sign = if flags & FL_NEGATIVE != 0 {
					b'-'
				} else if flags & FL_SIGN != 0 {
					b'+'
				} else if flags & FL_SIGNSP != 0 {
					b' '
				} else {
					0
				};
				if sign != 0 {
					prefix[0] = sign;
					prefixlen = 1;
				}
			}
			let padding = fldwidth.wrapping_sub(prefixlen).wrapping_sub(textlen);
			if flags & (FL_LEFT | FL_LEADZERO) == 0 {
				out.pad(b' ', padding);
			}
			out.write(&prefix, prefixlen);
			if flags & FL_LEADZERO != 0 && flags & FL_LEFT == 0 {
				out.pad(b'0', padding);
			}
			if bufferiswide && (textlen as i32) > 0 {
				// Each wide character as the byte wctomb makes of it in the
				// C locale, up to the first from 0x100 on, which it makes
				// none of (0x006547a7, which compares the character's 16
				// bits).
				for k in 0..textlen as usize {
					let wc = u16::from_le_bytes([byte(&text, 2 * k), byte(&text, 2 * k + 1)]);
					if wc >= 0x100 {
						break;
					}
					out.write_char(wc as u8);
				}
			} else {
				out.write(&text, textlen);
			}
			if flags & FL_LEFT != 0 {
				out.pad(b' ', padding);
			}
		}
	}
	out.charsout
}

// The digits of a value in a radix, lowercase; none for 0.
fn digits(mut v: u64, radix: u32) -> Vec<u8> {
	let mut out = Vec::new();
	while v != 0 {
		let d = (v % u64::from(radix)) as u8;
		out.push(if d < 10 { b'0' + d } else { b'a' + d - 10 });
		v /= u64::from(radix);
	}
	out.reverse();
	out
}

/// A double's decimal digits as _fltout2 gives them: the value is
/// 0.mantissa times 10 to decpt; or an infinity's or NaN's text.
struct Decimal {
	negative: bool,
	decpt: i32,
	mantissa: Vec<u8>,
}

fn fltout(bits: u64) -> Decimal {
	let negative = bits >> 63 != 0;
	let exponent = (bits >> 52 & 0x7ff) as u32;
	let fraction = bits & ((1 << 52) - 1);
	if exponent == 0x7ff {
		// The extended value __dtold makes: the integer bit, then the
		// fraction, which $I10_OUTPUT tells apart as an infinity, the
		// indefinite (negative, the quiet bit alone), a quiet or a
		// signalling NaN.
		let high = 0x8000_0000u32 | (fraction >> 21) as u32;
		let low = (fraction << 11) as u32;
		let text = if (high == 0x8000_0000 && low == 0) || high & 0x4000_0000 != 0 {
			if !negative || high != 0xc000_0000 {
				if high == 0x8000_0000 && low == 0 {
					str_inf.get()
				} else {
					str_qnan.get()
				}
			} else if low != 0 {
				str_qnan.get()
			} else {
				str_ind.get()
			}
		} else {
			str_snan.get()
		};
		return Decimal {
			negative,
			decpt: 1,
			mantissa: text.to_vec(),
		};
	}
	if exponent == 0 && fraction == 0 {
		// __dtold's zero has no sign.
		return Decimal {
			negative: false,
			decpt: 0,
			mantissa: b"0".to_vec(),
		};
	}
	// The exact decimal digits (a double has at most 767 significant
	// ones): "d.ddd...e<exponent>".
	let exact = format!("{:.780e}", f64::from_bits(bits).abs());
	let (mantissa, exponent) = exact.split_once('e').unwrap();
	let all: Vec<u8> = mantissa.bytes().filter(u8::is_ascii_digit).collect();
	let mut d = Decimal {
		negative,
		decpt: exponent.parse::<i32>().unwrap() + 1,
		mantissa: all[..17].to_vec(),
	};
	if all[17] >= b'5' {
		match d.mantissa.iter().rposition(|&digit| digit != b'9') {
			Some(k) => {
				d.mantissa[k] += 1;
				d.mantissa[k + 1..].fill(b'0');
			}
			None => {
				d.mantissa = b"1".to_vec();
				d.decpt += 1;
			}
		}
	}
	while d.mantissa.len() > 1 && d.mantissa.last() == Some(&b'0') {
		d.mantissa.pop();
	}
	d
}

/// _fptostr: `digits` characters of the mantissa, '0' past its end, the next
/// one rounding them half up, which carries through '9's and can make one
/// digit more, a place more before the point.
fn fptostr(d: &mut Decimal, digits: i32) -> Vec<u8> {
	let mut out = vec![b'0'];
	let mut next = 0;
	for _ in 0..digits.max(0) {
		out.push(if next < d.mantissa.len() {
			next += 1;
			d.mantissa[next - 1]
		} else {
			b'0'
		});
	}
	if digits >= 0 && next < d.mantissa.len() && d.mantissa[next] > b'4' {
		let mut k = out.len() - 1;
		while out[k] == b'9' {
			out[k] = b'0';
			k -= 1;
		}
		out[k] += 1;
	}
	if out[0] == b'1' {
		d.decpt += 1;
		return out;
	}
	out.remove(0);
	out
}

/// _cftoe2 (0x0064df89): the first digit, then the point and `after`
/// digits where `ndec` is above 0, and the exponent of three digits.
fn exponent_form(d: &Decimal, digits: &[u8], ndec: i32, after: i32, caps: bool) -> Vec<u8> {
	let mut out = Vec::new();
	if d.negative {
		out.push(b'-');
	}
	out.push(digits[0]);
	if ndec > 0 {
		out.push(b'.');
		let end = digits.len().min(1 + after.max(0) as usize);
		out.extend_from_slice(&digits[1..end]);
	}
	let mut e = [if caps { b'E' } else { b'e' }, b'+', b'0', b'0', b'0'];
	if d.mantissa[0] != b'0' {
		let mut x = d.decpt - 1;
		if x < 0 {
			x = -x;
			e[1] = b'-';
		}
		e[2] = b'0' + (x / 100) as u8;
		e[3] = b'0' + (x / 10 % 10) as u8;
		e[4] = b'0' + (x % 10) as u8;
	}
	out.extend_from_slice(&e);
	out
}

/// _cftof2 (0x0064e0a0): the digits with the point after the first `decpt`
/// of them, or after a 0 where there are none before it, then the zeros
/// between it and the first digit: all of them for %g, at most `ndec` for
/// %f.
fn fixed_form(d: &Decimal, mut digits: Vec<u8>, ndec: i32, g: bool) -> Vec<u8> {
	let mut at = d.decpt.max(0) as usize;
	if d.decpt <= 0 {
		digits.insert(0, b'0');
		at = 1;
	}
	if ndec > 0 {
		digits.insert(at.min(digits.len()), b'.');
		if d.decpt < 0 {
			let zeros = if g || -d.decpt <= ndec {
				-d.decpt
			} else {
				ndec
			};
			let at = (at + 1).min(digits.len());
			digits.splice(at..at, std::iter::repeat_n(b'0', zeros as usize));
		}
	}
	if d.negative {
		digits.insert(0, b'-');
	}
	digits
}

/// _cfltcvt's text of the double `bits` for the conversion `ch` ('e', 'f'
/// or 'g') of `ndec` digits.
fn float_text(bits: u64, ch: u8, ndec: i32, caps: bool) -> Vec<u8> {
	let mut d = fltout(bits);
	match ch {
		b'e' => {
			let digits = fptostr(&mut d, ndec.wrapping_add(1));
			exponent_form(&d, &digits, ndec, ndec, caps)
		}
		b'f' => {
			let count = d.decpt.wrapping_add(ndec);
			let digits = fptostr(&mut d, count);
			fixed_form(&d, digits, ndec, false)
		}
		_ => {
			let magnitude = d.decpt - 1;
			let mut digits = fptostr(&mut d, ndec);
			if d.decpt - 1 < -4 || d.decpt > ndec {
				return exponent_form(&d, &digits, ndec, ndec - 1, caps);
			}
			// Rounded up to a place more: one digit fewer.
			if magnitude < d.decpt - 1 {
				digits.pop();
			}
			fixed_form(&d, digits, ndec, true)
		}
	}
}

/// _forcdecpt (0x0064de2a): a point after the first character and the digits
/// after it, where the text has none ('#' with no digits after the point).
fn force_point(s: &mut Vec<u8>) {
	let mut k = 0;
	if lower_ascii(byte(s, 0)) != b'e' {
		k += 1;
		while k < s.len() && is_decimal_digit(i32::from(s[k])) {
			k += 1;
		}
	}
	s.insert(k.min(s.len()), b'.');
}

/// _cropzeros (0x0064de84): the zeros at the end of the digits after the
/// point, and the point where none are left, before any exponent (%g
/// without '#').
fn crop_zeros(s: &mut Vec<u8>) {
	let Some(point) = s.iter().position(|&c| c == b'.') else {
		return;
	};
	let mut stop = point + 1;
	while stop < s.len() && s[stop] != b'e' && s[stop] != b'E' {
		stop += 1;
	}
	let mut last = stop - 1;
	while s[last] == b'0' {
		last -= 1;
	}
	if last == point {
		last -= 1;
	}
	s.drain(last + 1..stop);
}

/// sprintf with the MSVC 6 runtime's text: the bytes it writes (no NUL),
/// as many as it wrote before a `%n` without a destination.
pub fn sprintf(format: &[u8], args: &[Arg<'_>]) -> Vec<u8> {
	let mut out = Vec::new();
	format_into(&mut out, format, &mut Arguments::new(args));
	out
}

/// The format's bytes appended to `out`: their count, or u32::MAX.
pub fn format_into(out: &mut Vec<u8>, format: &[u8], args: &mut Arguments<'_>) -> u32 {
	render(format, args, |ch| {
		out.push(ch);
		true
	})
}

/// _vsnprintf (0x0064c042) into `buffer`, `count` bytes at most: the bytes
/// written, or u32::MAX where they did not fit; a NUL after them where
/// there is room.
pub fn vsnprintf(buffer: &mut [u8], count: u32, format: &[u8], args: &mut Arguments<'_>) -> u32 {
	let mut count = count.min(buffer.len() as u32);
	let mut at = 0;
	let written = render(format, args, |ch| {
		if count == 0 {
			return false;
		}
		count -= 1;
		buffer[at] = ch;
		at += 1;
		true
	});
	if count != 0 {
		buffer[at] = 0;
	}
	written
}

/// fprintf (0x0064b0dc).
pub fn fprintf(file: &mut CrtFile, format: &[u8], args: &[Arg<'_>]) -> u32 {
	render(format, &mut Arguments::new(args), |ch| put_byte(file, ch))
}

/// Direct IP's fprintf(stream, line): the line is the format, and the
/// conversions read their words from the line's own bytes.
pub fn print_line_format(file: &mut CrtFile, line: &[u8]) -> u32 {
	let line = crate::text::until_nul(line);
	let mut words = line.to_vec();
	words.push(0);
	render(line, &mut Arguments::from_line(&words), |ch| {
		put_byte(file, ch)
	})
}

#[cfg(test)]
mod tests;
