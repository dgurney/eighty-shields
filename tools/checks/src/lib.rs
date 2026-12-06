#![forbid(unsafe_code)]
//! The repository's own rules, checked by this crate's tests, which scan
//! the repository it is in (`cargo test -p civ3-checks`): no JSON in the
//! tooling (`json_ban`), and no state of the game in statics (`statics`).
//! Each rule's scanner also has tests of its own on files made for them.
//! The scans read plain text and need nothing built.

pub mod files;
pub mod json_ban;
pub mod statics;
