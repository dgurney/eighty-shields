//! The overrides suite's kinds for the C runtime's formatted output
//! (civ3/crt/output.cpp): printf formats of MSVC 6's syntax with the arguments that
//! go with them.
//!
//! A test's printf- kinds share one format per state (printf_case): the format
//! string, its arguments (as the dwords of a va_list, which the printf-varargs kind
//! puts on the stack and printf-va-list in the data region). The first states go
//! through the formats the game passes, then edge cases of the syntax; the others
//! are random, with every conversion, flag, width, precision and size, '*', integers
//! at their limits and doubles at the edges of each conversion's rounding,
//! infinities, NaNs and denormals.

use crate::cx::Ctx;
use crate::world::{pick_cum, write_words};
use civ3_gen::args::Val;
use civ3_gen::harness::GenError;
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{M32, State};
use civ3_gen::util::ldexp;

const M64: u64 = u64::MAX;

/// write_multi_char's counts, a field's width less its text's length: none, a few,
/// the widest field's (the image's format strings' widest is %32S's) and negative
/// ones, of texts longer than their width (the recorded games' to -28).
pub const WRITE_COUNT_EDGES: [i64; 8] = [0, 1, 2, 3, 0x10, 32, M32, (-28i64) & M32];

/// A random value of the numeric kinds: write-count.
pub fn numeric(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.2 {
        return rng.choice(&WRITE_COUNT_EDGES);
    }
    rng.randrange(-28, 33) & M32
}

// Doubles at the edges of the conversions' rounding: halves at each digit, around
// the 17 significant digits that MSVC 6 keeps, powers of ten where %g changes
// style, the limits of the range, denormals, infinities and NaNs (no signalling
// ones: QEMU's fld does not quiet them, the tester's README).
pub const EDGE_DOUBLES: [f64; 68] = [
    0.0, -0.0, 0.5, -0.5, 1.5, 2.5, 0.05, 0.15, 0.25, 0.35, 0.45, 0.005, 9.5, 99.5, 999.95, 0.95,
    0.000123456, 1e-5, 1e-4, 9.9999999e-5, 0.0001, 123456.5, 999999.5, 1234567.0, 9999995.0,
    123456789.0, 1e15, 1e16, 1e17, 1e21, 1e22, 1e23, 9007199254740992.0, 9223372036854775808.0,
    18446744073709551616.0, 1.0 / 3.0, 2.0 / 3.0,
    123.456, -123.456, 0.1, 0.2, 0.3, 1.0, -1.0, 10.0, 100.0, 12345678901234567890.0,
    9007199254740993.0, 0.30000000000000004, 1.0000000000000002, 0.9999999999999999,
    5e-324, -5e-324, 2.2250738585072014e-308, 2.225073858507201e-308, 1.7976931348623157e308,
    -1.7976931348623157e308, 1e308, 1e-307, 1e-310, 4.9406564584124654e-320,
    f64::INFINITY, f64::NEG_INFINITY, 31.4159, 2.71828, 65.5, 0.0625, 3.0517578125e-05,
];
pub const NAN_BITS: [u64; 5] = [0x7FF8000000000000, 0xFFF8000000000000, 0x7FF8000000000001, 0xFFFC000000000000, 0x7FFFFFFFFFFFFFFF];

/// EDGE_DOUBLES' bits and the NaNs.
const DOUBLE_BITS: [u64; EDGE_DOUBLES.len() + NAN_BITS.len()] = {
    let mut out = [0; EDGE_DOUBLES.len() + NAN_BITS.len()];
    let mut k = 0;
    while k < EDGE_DOUBLES.len() {
        out[k] = EDGE_DOUBLES[k].to_bits();
        k += 1;
    }
    while k < out.len() {
        out[k] = NAN_BITS[k - EDGE_DOUBLES.len()];
        k += 1;
    }
    out
};

/// `10.0 ** k` for k from -12 to 11, which are these (Python's pow gives the nearest
/// double of each); a table, as `powi` multiplies and rounds differently.
const POWERS_OF_TEN: [f64; 24] = [
    1e-12, 1e-11, 1e-10, 1e-9, 1e-8, 1e-7, 1e-6, 1e-5, 1e-4, 1e-3, 1e-2, 1e-1, 1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7,
    1e8, 1e9, 1e10, 1e11,
];

/// A double's bits: EDGE_DOUBLES and the NaNs by edge, else random ones of every
/// magnitude, values that round at a digit, and any bits but a signalling NaN's.
pub fn double_bits(rng: &mut Random, edge: Option<usize>) -> u64 {
    if let Some(e) = edge {
        return DOUBLE_BITS[e % DOUBLE_BITS.len()];
    }
    let r = rng.random();
    if r < 0.25 {
        return rng.choice(&DOUBLE_BITS);
    }
    let sign = |s: i64| s as f64;
    if r < 0.45 {
        // A half at some digit, or just either side of it.
        let digits = rng.randrange(1, 9);
        let whole = rng.randrange_to(10i64.pow(digits as u32));
        let v = (whole as f64 + 0.5) * POWERS_OF_TEN[(rng.randrange(-12, 12) + 12) as usize];
        let b = (v * sign(rng.choice(&[1, -1]))).to_bits();
        let by = rng.choice(&[0, 0, 1, -1]);
        return (b as i128 + by as i128) as u64 & M64;
    }
    if r < 0.7 {
        let mantissa = 1.0 + rng.random();
        let v = ldexp(mantissa, rng.randrange(-1074, 1024));
        return (v * sign(rng.choice(&[1, -1]))).to_bits();
    }
    if r < 0.85 {
        return rng.uniform(-1e6, 1e6).to_bits();
    }
    let mut b = rng.getrandbits_u64(64);
    if b & 0x7FF0000000000000 == 0x7FF0000000000000 && b & 0x000FFFFFFFFFFFFF != 0 {
        b |= 0x0008000000000000;
    }
    b
}

/// The formats the game passes (the literals in the exe and in its text files), each
/// with the arguments' kinds: i an int, s a string, c a character, u an unsigned int,
/// q an int64, f a double. (The game passes the two texts with "% o" no argument:
/// their conversion takes the caller's next dword, which the state gives as an int.)
/// After them, edge cases of the syntax: formats that end inside a conversion, lone
/// and repeated parts, flags in every order, '*' widths and precisions (w and p, small
/// ones: a fixed double of a precision of 512, the most, overruns _output's buffer,
/// and a width of a billion never ends), the sizes, and characters that are no
/// conversion.
pub const PRINTF_CASES: [(&[u8], &[u8]); 75] = [
    (b"%d", b"i"), (b"%s", b"s"), (b"%s: %d", b"si"), (b"%s %s", b"ss"), (b"+%d", b"i"),
    (b"%s: $LINK<%s=%d>", b"ssi"), (b"%d / %d", b"ii"), (b"%d.%02d%c", b"iic"), (b"%I64u", b"q"),
    (b"%d.%02d", b"ii"), (b"%5.1f", b"f"), (b"{%d}", b"i"), (b"%lu", b"u"), (b"%ld wants to contact us", b"i"),
    (b"X%08lxX", b"u"), (b"%d%%", b"i"), (b"%02x", b"u"), (b"%03d", b"i"), (b"%s=", b"s"),
    (b"\\Player_%d\\%s", b"is"), (b"%d.%d.%d.%d", b"iiii"), (b"%s %s (%s)", b"sss"),
    (b"^%d%% %s", b"is"), (b"Our %s defeated %s near %s.", b"sss"), (b"30-50% of surface", b"i"),
    (b"% of world population:", b"i"), (b"%s(%s)", b"ss"), (b"%s|%d", b"si"), (b"MODE %s +b *!*@%s", b"ss"),
    (b"", b""), (b"%", b""), (b"%5", b""), (b"%-", b""), (b"%.", b""), (b"%.*", b"p"), (b"%I", b""), (b"%I6", b""),
    (b"%I64", b""), (b"%I6d", b"i"), (b"%l", b""), (b"%h", b""), (b"%%", b""), (b"%y%d%y", b"i"),
    (b"%-+ #05d", b"i"), (b"%+-d|%0-5d|% d|% +d", b"iiii"), (b"%*d|%-*d", b"wiwi"), (b"%.*s", b"ps"),
    (b"%*.*f", b"wpf"), (b"%#x %#X %#o %#o", b"iiii"), (b"%#.0f %#g %#e", b"fff"), (b"%.0e %.0f %.0g", b"fff"),
    (b"%p %08p %-12p", b"iii"), (b"%hd %hu %hx", b"iii"), (b"%I64d %I64x %I64o", b"qqq"), (b"%c%C%lc%wc", b"iiii"),
    (b"%S %ls %ws %hs", b"SSSs"), (b"%Z %wZ", b"ZY"), (b"%n%hn", b"nn"), (b"%e %E %g %G %f", b"fffff"),
    (b"%.20f %.17e %.30g", b"fff"), (b"%5%|%-5%", b""), (b"%3c|%-3c", b"ii"), (b"%.3s|%10.3s", b"ss"),
    (b"%010.3f|%+.2e|% g", b"fff"), (b"%#.3g|%#g|%g", b"fff"), (b"%u %u", b"ii"), (b"%x%X", b"ii"),
    (b"%i", b"i"), (b"%-08d|%08.3d", b"ii"), (b"%.0d|%.0x", b"ii"), (b"%lld %Lf", b"if"), (b"%w", b""),
    (b"%hc %hC", b"ii"), (b"\x81%d", b"i"), (b"%\x81d", b"i"),
];
pub const PRINTF_EDGES: i64 = PRINTF_CASES.len() as i64;

pub const INT_EDGES: [i64; 18] = [
    0, 1, M32, 0x7FFFFFFF, 0x80000000, 0xFFFF, 0x8000, 0x7FFF, 0x10000, 255, 256, 9, 10, 99, 100, 0xFFFF8000, 1234567890, 42,
];
pub const INT64_EDGES: [u64; 9] = [
    0, 1, M64, 1 << 63, (1 << 63) - 1, 0xFFFFFFFF, 1 << 32, 10_000_000_000_000_000_000, 12345678901234567890,
];

pub fn int_value(rng: &mut Random) -> i64 {
    let r = rng.random();
    if r < 0.3 {
        return rng.choice(&INT_EDGES);
    }
    if r < 0.6 {
        return rng.randrange(-1000, 1000) & M32;
    }
    let bits = rng.choice(&[8, 16, 24, 32]);
    rng.getrandbits(bits)
}

/// `text_value`, appended to `out`.
pub fn text_value(rng: &mut Random, n: i64, out: &mut Vec<u8>) {
    for _ in 0..n {
        out.push(rng.choice(b"abcdefghij KLMNOPQ012345.-%\xe9\x80"));
    }
}

/// A format with the data it needs in place: `fmt` its address, `words` the dwords of
/// its arguments.
#[derive(Default, Clone)]
pub struct Case {
    pub fmt: i64,
    pub words: Vec<i64>,
}

/// Places `data` with `room` bytes after it, which the driver fills, at `align`.
pub fn place(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &[u8], align: i64, room: i64) -> Result<i64, GenError> {
    let a = lay.place(rng, data.len() as i64 + room, align)?;
    if !data.is_empty() {
        st.write(a, data);
    }
    Ok(a)
}

/// `place` at an alignment of the state's.
pub fn place_any(rng: &mut Random, lay: &mut Layout, st: &mut State, data: &[u8]) -> Result<i64, GenError> {
    let align = rng.randrange_to(4);
    place(rng, lay, st, data, align, 0)
}

/// Appends an argument of `kind` (the formats' letters, and S a wide string, Z and Y
/// counted strings, n a %n target) to `words`.
pub fn printf_arg(rng: &mut Random, lay: &mut Layout, st: &mut State, kind: u8, words: &mut Vec<i64>) -> Result<(), GenError> {
    match kind {
        b'i' | b'u' => words.push(int_value(rng)),
        b'c' => words.push(rng.randrange(0x20, 0x7F)),
        b'q' => {
            let v = if rng.random() < 0.4 { rng.choice(&INT64_EDGES) } else { rng.getrandbits_u64(64) };
            words.extend([(v & M32 as u64) as i64, (v >> 32) as i64]);
        }
        b'f' => {
            let b = double_bits(rng, None);
            words.extend([(b & M32 as u64) as i64, (b >> 32) as i64]);
        }
        b'n' => words.push(place(rng, lay, st, b"", 0, 4)?),
        b's' | b'S' => {
            if rng.random() < 0.08 {
                words.push(0);
                return Ok(());
            }
            let n = rng.choice(&[0, 1, 3, 8, 20, 40]);
            let mut data = Vec::with_capacity(2 * n as usize + 2);
            if kind == b's' {
                text_value(rng, n, &mut data);
                data.push(0);
                words.push(place_any(rng, lay, st, &data)?);
            } else {
                for _ in 0..n {
                    let u = if rng.random() < 0.9 { rng.randrange(0x20, 0x100) } else { rng.randrange(0x100, 0x10000) };
                    data.extend_from_slice(&(u as u16).to_le_bytes());
                }
                data.extend_from_slice(&[0, 0]);
                let align = rng.randrange_to(2) * 2;
                words.push(place(rng, lay, st, &data, align, 0)?);
            }
        }
        // A counted string: {Length, MaximumLength, Buffer}, wide for Y.
        _ => {
            let r = rng.random();
            if r < 0.1 {
                words.push(0);
                return Ok(());
            }
            let n = rng.choice(&[0, 1, 5, 12]);
            let mut chars = Vec::with_capacity(n as usize);
            text_value(rng, n, &mut chars);
            let mut data = Vec::with_capacity(2 * n as usize + 2);
            if kind == b'Z' {
                data.extend_from_slice(&chars);
            } else {
                for c in chars {
                    data.extend_from_slice(&[c, 0]);
                }
            }
            let len = data.len() as i64;
            data.extend_from_slice(&[0, 0]);
            let buf = if r < 0.2 { 0 } else { place(rng, lay, st, &data, 0, 0)? };
            let mut head = [0u8; 8];
            civ3_gen::pack::pack_into("<HHI", &mut head, 0, &[len, len + 2, buf]);
            words.push(place(rng, lay, st, &head, 0, 0)?);
        }
    }
    Ok(())
}

/// A random conversion specification and the kinds of its arguments.
pub fn printf_conversion(rng: &mut Random) -> (Vec<u8>, Vec<u8>) {
    const CONVERSIONS: &[u8; 20] = b"disuxXcfeEgGpnoCSZ%y";
    // The weights 20, 4, 15, 4, 4, 2, 3, 4, 2, 1, 3, 1, 2, 1, 2, 1, 1, 1, 1, 1.
    const CONVERSION_CUM: [f64; 20] = [
        20.0, 24.0, 39.0, 43.0, 47.0, 49.0, 52.0, 56.0, 58.0, 59.0, 62.0, 63.0, 65.0, 66.0, 68.0, 69.0, 70.0, 71.0, 72.0, 73.0,
    ];
    const SIZES: [&[u8]; 6] = [b"", b"h", b"l", b"w", b"I64", b"L"];
    // The weights 30, 3, 5, 1, 2, 1.
    const SIZE_CUM: [f64; 6] = [30.0, 33.0, 38.0, 39.0, 41.0, 42.0];
    let mut kinds = Vec::new();
    let mut spec = vec![b'%'];
    let flags = rng.choice(&[0usize, 0, 0, 1, 1, 2, 3, 5]);
    let picked = rng.sample_indices(5, flags);
    spec.extend(picked.into_iter().map(|k| b"-+ #0"[k]));
    let conv = CONVERSIONS[pick_cum(rng, &CONVERSION_CUM)];
    let floating = b"feEgG".contains(&conv);
    let r = rng.random();
    if r < 0.15 {
        spec.push(b'*');
        kinds.push(b'w');
    } else if r < 0.5 {
        let width = rng.choice(&[0, 1, 2, 3, 5, 8, 10, 12, 20, 40]);
        spec.extend_from_slice(width.to_string().as_bytes());
    }
    let r = rng.random();
    if r < 0.15 {
        spec.extend_from_slice(b".*");
        kinds.push(b'p');
    } else if r < 0.5 {
        spec.push(b'.');
        if rng.random() < 0.9 {
            let precision = rng.choice(&[0, 1, 2, 3, 5, 6, 10, 15, 16, 17, 18, 20, 30, 60]);
            spec.extend_from_slice(precision.to_string().as_bytes());
        }
    }
    let size = SIZES[pick_cum(rng, &SIZE_CUM)];
    if b"diuxXop".contains(&conv) && size == b"I64" {
        kinds.push(b'q');
    } else if b"diuxXopcC".contains(&conv) {
        kinds.push(b'i');
    } else if floating {
        kinds.push(b'f');
    } else if conv == b'n' {
        kinds.push(b'n');
    } else if conv == b's' || conv == b'S' {
        let wide = conv == b'S' && size != b"h" || conv == b's' && (size == b"l" || size == b"w");
        kinds.push(if wide { b'S' } else { b's' });
    } else if conv == b'Z' {
        kinds.push(if size == b"w" { b'Y' } else { b'Z' });
    }
    spec.extend_from_slice(size);
    spec.push(conv);
    (spec, kinds)
}

/// The most a random format may print: sprintf's buffer (buffer:0x400 in
/// overrides.toml), which the game's formats never overrun.
pub const PRINTF_MOST: i64 = 0x400;

/// The most a conversion of printf_conversion's prints: its width or its digits, a
/// fixed double's up to 309 of them before the point, and its precision after it, 40
/// for a '*' width or precision (their values in printf_case are smaller) and the
/// strings' 40 characters.
pub fn printf_most(spec: &[u8]) -> i64 {
    let (mut total, mut number) = (0, 0);
    for c in spec {
        match c {
            b'*' => number = number * 100 + 40,
            b'0'..=b'9' => number = number * 10 + (c - b'0') as i64,
            _ => {
                total += number;
                number = 0;
            }
        }
    }
    total + number + if spec.last() == Some(&b'f') { 330 } else { 40 }
}

/// A printf format and its arguments (module doc), in place. A random format prints
/// at most PRINTF_MOST bytes (printf_most).
pub fn printf_case(rng: &mut Random, lay: &mut Layout, st: &mut State, edge: Option<i64>) -> Result<Case, GenError> {
    let mut case = Case::default();
    let mut made_fmt;
    let mut made_kinds;
    let (fmt, kinds): (&[u8], &[u8]) = if let Some(e) = edge {
        PRINTF_CASES[e.rem_euclid(PRINTF_EDGES) as usize]
    } else if rng.random() < 0.25 {
        rng.choice(&PRINTF_CASES)
    } else {
        made_fmt = Vec::new();
        made_kinds = Vec::new();
        let mut most = 0;
        for _ in 0..rng.choice(&[1, 1, 2, 3, 5, 8]) {
            let mut text = Vec::new();
            if rng.random() < 0.4 {
                let n = rng.randrange(1, 6);
                let mut raw = Vec::with_capacity(n as usize);
                text_value(rng, n, &mut raw);
                for c in raw {
                    text.push(c);
                    if c == b'%' {
                        text.push(c);
                    }
                }
            }
            let (spec, k) = printf_conversion(rng);
            let cost = text.len() as i64 + printf_most(&spec);
            if most + cost >= PRINTF_MOST {
                break;
            }
            most += cost;
            made_fmt.extend_from_slice(&text);
            made_fmt.extend_from_slice(&spec);
            made_kinds.extend_from_slice(&k);
        }
        (&made_fmt[..], &made_kinds[..])
    };
    for k in kinds {
        match k {
            // A '*' width or precision: small, now and then negative.
            b'w' => case.words.push(rng.choice(&[0, 1, 5, 10, 20, M32, (-5i64) & M32, (-20i64) & M32])),
            b'p' => case.words.push(rng.choice(&[0, 1, 3, 6, 17, 30, M32, (-2i64) & M32])),
            _ => printf_arg(rng, lay, st, *k, &mut case.words)?,
        }
    }
    let mut text = Vec::with_capacity(fmt.len() + 1);
    text.extend_from_slice(fmt);
    text.push(0);
    case.fmt = place_any(rng, lay, st, &text)?;
    Ok(case)
}

/// The kinds of arguments that this module places (value()), with their numbers of
/// edge cases.
pub const KINDS: [(&str, i64); 4] = [("printf-format", PRINTF_EDGES), ("printf-varargs", 1), ("printf-va-list", 1), ("va-pointer", 1)];
/// Those that are lists of stack dwords.
pub const LISTS: [&str; 1] = ["printf-varargs"];

/// A value of one of KINDS: an address of what it places, or for LISTS the dwords
/// themselves. `index` is the state's in its edge states, else None; `ctx` holds the
/// state's printf case.
pub fn value(rng: &mut Random, lay: &mut Layout, st: &mut State, base: &str, index: Option<i64>, ctx: &mut Ctx) -> Result<Val, GenError> {
    if base.starts_with("printf-") {
        if ctx.printf.is_none() {
            ctx.printf = Some(printf_case(rng, lay, st, index.map(|i| i.rem_euclid(PRINTF_EDGES)))?);
        }
        let case = ctx.printf.as_ref().unwrap();
        return Ok(match base {
            "printf-format" => Val::Int(case.fmt),
            "printf-varargs" => Val::Words(case.words.clone()),
            // Room after the arguments: a malformed format reads on.
            _ => {
                let a = lay.place(rng, 4 * case.words.len() as i64 + 0x20, 0)?;
                if !case.words.is_empty() {
                    write_words(st, a, &case.words);
                }
                Val::Int(a)
            }
        });
    }
    // va-pointer: a va_list's place, pointing into arguments: the numbers a format's
    // caller pushed, small ones and others.
    let mut args = [0i64; 0x10];
    for w in &mut args {
        let small = rng.randrange(-9, 100) & M32;
        let any = rng.getrandbits(32);
        *w = rng.choice(&[small, any]);
    }
    let block = lay.place(rng, 0x40, 0)?;
    write_words(st, block, &args);
    let at = block + 4 * rng.randrange_to(12);
    let a = lay.place(rng, 4, 0)?;
    st.write_le(a, at, 4);
    Ok(Val::Int(a))
}
