//! What the wire carries of a state, its lookups of its own writes and the packed
//! bytes generators put in it (TesterOverrides in unit.py).

use civ3_gen::pack::{choice_bytes, pack};
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State, X87};
use std::panic::{AssertUnwindSafe, catch_unwind};

#[test]
fn wire_bytes() {
    // Python's seed of 9 + (1 << 90) and register of 1 << 70 reach the wire as 9 and
    // 0; the fields' types here hold no more than those.
    let mut st = State::default();
    st.seed = 9;
    st.regs = [-1, 0, 1, 15, 16, 0xFFFFFFFF, 0, 8];
    st.eflags = 0x202;
    st.x87 = Some(X87 { cw: 0x27F, sw: 0, tag: 0xFFFF, regs: [0, 1, 2, 3, 4, 5, 6, 7] });
    st.write_file(0x21000000, "/tmp/ä.bin");
    st.write_zeros(0x22000000, 0x123);
    let sizes = [0usize, 1, 65535, 65536, 65537, 200000, 7];
    for n in sizes {
        st.write(0x23000000 + n as i64, &vec![b'x'; n]);
    }
    let mut expected = b"S 9 ffffffffffffffff 0 1 f 10 ffffffff 0 8 202\n".to_vec();
    expected.extend_from_slice(b"X 27f 0 ffff 0 1 2 3 4 5 6 7\n");
    expected.extend_from_slice("F 21000000 /tmp/ä.bin\n0 22000000 123\n".as_bytes());
    for n in sizes {
        expected.extend_from_slice(format!("W {:x} {n:x}\n", 0x23000000 + n).as_bytes());
        expected.extend(std::iter::repeat_n(b'x', n));
    }
    let mut out = Vec::new();
    st.encode(&mut out);
    assert_eq!(out, expected);
}

#[test]
fn written_lookup() {
    let mut st = State::default();
    let mut rng = Random::from_int(1);
    let mut writes: Vec<(i64, Vec<u8>)> = Vec::new();
    for k in 0..100 {
        let at = rng.randrange(0xFF0, 0x1010);
        let n = rng.randrange_to(20) as usize;
        let data = rng.randbytes(n);
        st.write(at, &data);
        writes.push((at, data));
        for addr in 0xFF0..0x1020i64 {
            for size in [0usize, 1, 4, 8] {
                let end = addr + size as i64;
                let expected = writes.iter().rev().find(|(a, d)| *a <= addr && end <= a + d.len() as i64).map(|(a, d)| {
                    let off = (addr - a) as usize;
                    d[off..off + size].to_vec()
                });
                assert_eq!(st.read_written(addr, size).map(<[u8]>::to_vec), expected, "{k} {addr:#x} {size}");
                if size == 4 {
                    let word = expected.map(|b| u32::from_le_bytes([b[0], b[1], b[2], b[3]]) as i64);
                    assert_eq!(st.read_word32(addr), word);
                }
            }
        }
    }
}

// A value out of its field's range wraps here rather than raising struct.error (pack.rs),
// and a negative offset is no usize: Python's cases of those have no counterpart.
#[test]
fn sparse_packed_bytes_and_mask() {
    let mut sparse = Sparse::new(12);
    sparse.pack_into("<Ih", 3, &[0xFEDCBA98, -123]);
    let packed = pack("<Ih", &[0xFEDCBA98, -123]);
    let runs = |s: &Sparse| -> Vec<(usize, Vec<u8>)> { s.runs().map(|(at, d)| (at, d.to_vec())).collect() };
    assert_eq!(runs(&sparse), [(3, packed.clone())]);
    assert_eq!(sparse.unpack1("<I", 3), 0xFEDCBA98);
    assert_eq!(sparse.unpack1("<h", 7), -123);
    assert!(catch_unwind(|| sparse.get(2, 9).to_vec()).is_err(), "a byte not set is the driver's");
    for offset in [11, 13] {
        let mut copy = sparse.clone();
        let raised = catch_unwind(AssertUnwindSafe(|| copy.pack_into("<I", offset, &[7])));
        assert!(raised.is_err(), "the object ends before {offset} + 4");
        assert_eq!(runs(&copy), [(3, packed.clone())]);
    }
    sparse.pack_into("", 12, &[]);
    assert_eq!(runs(&sparse), [(3, packed)]);
}

// The bytes and the draws of a batch are those of one choice after another. A count of
// -1, which Python takes as none, is no usize.
#[test]
fn batched_choices_preserve_bytes_and_draws() {
    let float_bits = |v: f32| v.to_bits() as i64;
    let formats: [(usize, Vec<i64>); 6] = [
        (1, vec![-128, -1, 0, 1, 127]),
        (1, b"abcXYZ".iter().map(|b| *b as i64).collect()),
        (2, vec![-32768, 0, 0, 1, 32767]),
        (4, vec![0, 0xFFFFFFFF]),
        (4, vec![0, 0, 0, 1, 3, 10, 40]),
        (4, vec![float_bits(0.0), float_bits(1.25), float_bits(-100.5)]),
    ];
    for seed in [Random::from_int(1), Random::from_str("choice batches")] {
        let (mut a, mut b) = (seed.clone(), seed);
        for (size, population) in &formats {
            for count in [0usize, 1, 2, 32, 608] {
                let mut expected = Vec::new();
                for _ in 0..count {
                    expected.extend_from_slice(&a.choice(population).to_le_bytes()[..*size]);
                }
                assert_eq!(choice_bytes(&mut b, *size, population, count), expected);
                assert_eq!(a.getrandbits_u64(64), b.getrandbits_u64(64));
            }
        }
    }
}
