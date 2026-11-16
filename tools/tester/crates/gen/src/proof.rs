//! Streaming generator equivalence evidence; no pool of generated states.

use crate::harness::Test;
use crate::random::Random;
use crate::state::{State, Where};
use sha2::{Digest, Sha256};
use std::path::PathBuf;

pub struct Proof {
    path: PathBuf,
    hash: Sha256,
    bytes: Vec<u8>,
    count: u64,
}

impl Proof {
    pub fn new(t: &Test, seed: i64) -> Option<Proof> {
        let dir = std::env::var_os("CIV3R_STATE_PROOF")?;
        std::fs::create_dir_all(&dir).expect("create state proof directory");
        let key = format!("{}\0{}\0{}\0{}\0{seed}", t.tid, t.suite, t.group, t.desc);
        let tag = format!("{:x}", Sha256::digest(key.as_bytes()));
        let mut hash = Sha256::new();
        hash.update(key.as_bytes());
        Some(Proof { path: PathBuf::from(dir).join(tag), hash, bytes: Vec::new(), count: 0 })
    }

    pub fn state(&mut self, s: &State, rng: &Random) {
        self.bytes.clear();
        s.encode(&mut self.bytes);
        rng.proof(&mut self.bytes);
        // The wire carries execution inputs; ownership and validation findings
        // also have to agree when changing a world's representation.
        for (where_, n, why) in &s.reached {
            match where_ {
                Where::Address(a) => self.bytes.extend_from_slice(format!("address {a}").as_bytes()),
                Where::Name(k) => self.bytes.extend_from_slice(format!("name {k}").as_bytes()),
            }
            self.bytes.extend_from_slice(format!("\0{n}\0{why}\0").as_bytes());
        }
        self.bytes.extend_from_slice(format!("{:?}\0{:?}\0{:?}\0{:?}", s.parts, s.typed_parts, s.objects, s.ranges).as_bytes());
        for f in &s.files {
            if let Some(bytes) = &f.bytes {
                self.bytes.extend_from_slice(&(bytes.len() as u64).to_le_bytes());
                self.hash.update(bytes);
            }
        }
        self.hash.update((self.bytes.len() as u64).to_le_bytes());
        self.hash.update(&self.bytes);
        self.count += 1;
    }
}

impl Drop for Proof {
    fn drop(&mut self) {
        let text = format!("{} {:x}\n", self.count, self.hash.clone().finalize());
        // Repeated planted runs may finish together; each publishes a complete
        // receipt, never a partially written one.
        let tmp = self.path.with_extension(std::process::id().to_string());
        std::fs::write(&tmp, text).expect("write state proof");
        std::fs::rename(tmp, &self.path).expect("publish state proof");
    }
}
