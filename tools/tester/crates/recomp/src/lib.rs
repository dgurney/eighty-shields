//! The static recompiler: Civ3Conquests.exe's and jgl.dll's x86 to C++, and the
//! reports made from its analyses (docs/ARCHITECTURE.md). The `recomp` binary is
//! its command line; the tester calls it in-process:
//!
//! - [`testlift::discover`] gives one binary's [`cfg::Program`];
//! - [`testlift::lift_tests`] lifts assembled snippets from a
//!   [`testlift::LiftRequest`] and gives [`testlift::Lifted`], the warnings with
//!   the mnemonics of their flag reads and the functions by entry. It runs on the
//!   caller's rayon pool: `pool.install(|| lift_tests(...))` sets how many threads.
//! - [`registers::analyze`], [`frame`], [`overrides`] and [`libraries`] are the
//!   analyses themselves.
//!
//! Paths of the checkout are from where this crate was built;
//! `CIV3R_RECOMP_ROOT` names another (util::repo_root).

pub mod args;
pub mod audit;
pub mod cache;
pub mod cfg;
pub mod emit;
pub mod evidence;
pub mod frame;
pub mod heap_audit;
pub mod kept;
pub mod keys;
pub mod libraries;
pub mod lift;
pub mod metadata;
pub mod module;
pub mod overrides;
pub mod pe;
pub mod ranges;
pub mod reached;
pub mod registers;
pub mod report;
pub mod scratch;
pub mod seal;
pub mod stack;
pub mod stamp;
pub mod sync;
pub mod testlift;
pub mod unique;
pub mod util;
pub mod value;
pub mod value_coverage;

/// `recomp dump <file>`: any of the recompiler's binary files as text.
pub fn dump_file(path: &str) -> util::Res<String> {
    let data = util::read_file(path)?;
    if data.starts_with(metadata::MAGIC) {
        let seal = seal::split(seal::Kind::Meta, &data)?.1;
        return Ok(metadata::Metadata::decode(&data)?.to_text() + &seal_text(seal));
    }
    if data.starts_with(value::MAGIC) {
        return Ok(value::to_text(&value::Value::decode(&data)?));
    }
    if let Some(text) = ranges::dump(&data) {
        return text;
    }
    Err(util::RecompileError(format!(
        "{path} is not a binary file of the recompiler"
    )))
}

/// A seal as `recomp dump` prints it (seal.rs).
pub fn seal_text(seal: Option<seal::Seal>) -> String {
    match seal {
        Some(s) => format!("seal: {} version {} sha256 {}\n", s.generator, s.version, s.sha256),
        None => "seal: none\n".to_owned(),
    }
}
