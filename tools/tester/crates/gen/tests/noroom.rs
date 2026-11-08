//! A state that `NoRoom` ends is made again from the numbers drawn after it,
//! with Sparse runs, zeros and files on the wire: what no suite ported so far
//! reaches. The expected values are Python's:
//!
//!     def c(rng, st):
//!         st.write(0x20000100, rng.randbytes(5))
//!         if rng.random() < 0.5:
//!             raise NoRoom("full")
//!         s = Sparse(16)
//!         s[2:4] = b"\1\2"
//!         s.pack_into("<I", 8, rng.getrandbits(32))
//!         st.write(0x20000200, s)
//!         st.write32(0x20000300, -1)
//!         st.write_zeros(0x20000400, 0x20)
//!         st.write_file(0x20000500, "a/b")
//!     g = StateGen([c])
//!     rng = random.Random("noroom")
//!     for k in range(32): hash write_state of g.make(rng, k)
//!     then rng.getrandbits(32)

use civ3_gen::harness::{GenError, StateGen};
use civ3_gen::pyrandom::Random;
use civ3_gen::state::{Sparse, State};
use sha2::{Digest, Sha256};
use std::sync::Arc;

#[test]
fn as_python() {
    let c: civ3_gen::harness::Con = Arc::new(|rng, st| {
        let b = rng.randbytes(5);
        st.write(0x20000100, &b);
        if rng.random() < 0.5 {
            return Err(GenError::NoRoom("full".to_owned()));
        }
        let mut s = Sparse::new(16);
        s.put(2, &[1, 2]);
        s.pack_into("<I", 8, &[rng.getrandbits(32)]);
        st.write_sparse(0x20000200, &s);
        st.write32(0x20000300, -1);
        st.write_zeros(0x20000400, 0x20);
        st.write_file(0x20000500, "a/b");
        Ok(())
    });
    let g = StateGen::new(vec![c]);
    let mut rng = Random::from_str("noroom");
    let mut st = State::default();
    let mut h = Sha256::new();
    let mut wire = Vec::new();
    for k in 0..32 {
        g.make(&mut rng, k, &mut st).unwrap();
        wire.clear();
        st.encode(&mut wire);
        h.update(&wire);
    }
    let hex: String = h.finalize().iter().map(|b| format!("{b:02x}")).collect();
    assert_eq!(hex, "ac8d1c2d697215c99113a1c98a52b95312706579d758138ec8d0ef1083be8f01");
    assert_eq!(rng.getrandbits(32), 2810035977);
}
