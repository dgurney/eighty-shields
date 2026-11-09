//! Packing integers by little-endian format strings (`<IH`), with nothing allocated
//! for a format. Values wrap to their field's width.

/// Iterates a little-endian format's fields as (kind, byte size).
fn fields(fmt: &str) -> impl Iterator<Item = (u8, usize)> + '_ {
    let bytes = fmt.as_bytes();
    let mut at = usize::from(bytes.first() == Some(&b'<'));
    let mut left = 0usize;
    let mut kind = 0u8;
    std::iter::from_fn(move || {
        if left == 0 {
            let mut count = 0usize;
            let mut digits = false;
            while at < bytes.len() && bytes[at].is_ascii_digit() {
                count = 10 * count + (bytes[at] - b'0') as usize;
                digits = true;
                at += 1;
            }
            kind = *bytes.get(at)?;
            at += 1;
            left = if digits { count } else { 1 };
            if left == 0 {
                return Some((kind, 0));
            }
        }
        left -= 1;
        let size = match kind {
            b'B' | b'b' | b'x' | b'c' | b's' => 1,
            b'H' | b'h' => 2,
            b'I' | b'i' | b'f' => 4,
            b'Q' | b'q' | b'd' => 8,
            _ => panic!("no struct format {}", kind as char),
        };
        Some((kind, size))
    })
}

/// A little-endian format's size in bytes.
pub fn calcsize(fmt: &str) -> usize {
    fields(fmt).map(|(_, n)| n).sum()
}

/// Packs integers into `buf` at `at`.
pub fn pack_into(fmt: &str, buf: &mut [u8], at: usize, values: &[i64]) {
    let mut at = at;
    let mut next = values.iter();
    for (kind, size) in fields(fmt) {
        assert!(!matches!(kind, b'f' | b'd' | b's' | b'c'), "pack_into takes integers");
        if kind != b'x' {
            let v = *next.next().expect("pack: too few values");
            buf[at..at + size].copy_from_slice(&v.to_le_bytes()[..size]);
        }
        at += size;
    }
    assert!(next.next().is_none(), "pack: too many values");
}

/// The packed integers, in a new buffer.
pub fn pack(fmt: &str, values: &[i64]) -> Vec<u8> {
    let mut out = vec![0; calcsize(fmt)];
    pack_into(fmt, &mut out, 0, values);
    out
}

/// One integer field at `at`.
pub fn unpack1(fmt: &str, data: &[u8], at: usize) -> i64 {
    let (kind, size) = fields(fmt).next().expect("an empty format");
    let mut word = [0u8; 8];
    word[..size].copy_from_slice(&data[at..at + size]);
    let v = i64::from_le_bytes(word);
    match kind {
        b'b' => v as i8 as i64,
        b'h' => v as i16 as i64,
        b'i' => v as i32 as i64,
        _ => v,
    }
}

impl crate::state::Sparse {
    /// Packs integers at `at`, which sets those bytes.
    pub fn pack_into(&mut self, fmt: &str, at: usize, values: &[i64]) {
        let n = calcsize(fmt);
        pack_into(fmt, &mut self.data, at, values);
        self.set[at..at + n].fill(1);
    }

    /// One integer field at `at`: its bytes must be set.
    pub fn unpack1(&self, fmt: &str, at: usize) -> i64 {
        let n = calcsize(fmt);
        unpack1(fmt, self.get(at, at + n), 0)
    }
}

impl crate::state::State {
    /// Writes packed integers, packed in place.
    pub fn write_packed(&mut self, addr: i64, fmt: &str, values: &[i64]) {
        let n = calcsize(fmt);
        pack_into(fmt, self.reserve(addr, n), 0, values);
    }
}

/// `count` choices of `population`, each packed in `size` bytes, with each choice's
/// rejections.
pub fn choice_bytes(rng: &mut crate::random::Random, size: usize, population: &[i64], count: usize) -> Vec<u8> {
    let mut out = Vec::with_capacity(size * count);
    for _ in 0..count {
        out.extend_from_slice(&rng.choice(population).to_le_bytes()[..size]);
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn formats() {
        assert_eq!(calcsize("<IiH"), 10);
        assert_eq!(calcsize("<4i"), 16);
        assert_eq!(pack("<IHb", &[0x01020304, -1, -2]), [4, 3, 2, 1, 0xFF, 0xFF, 0xFE]);
        assert_eq!(pack("<2i", &[1, -1]), [1, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF]);
        assert_eq!(unpack1("<i", &[0xFF; 4], 0), -1);
        assert_eq!(unpack1("<I", &[0xFF; 4], 0), 0xFFFFFFFF);
        assert_eq!(unpack1("<H", &[1, 2, 3], 1), 0x0302);
    }
}
