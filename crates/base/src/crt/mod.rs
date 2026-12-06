//! The MSVC 6 C runtime's pieces whose behaviour the game's state, files or
//! text show: rand, qsort's order, the printf engine, scanf's primitives,
//! the C-locale character classes and number conversions, strncpy's
//! overlapping copies, the streams with Windows text mode and the file
//! operations, and the error exits.
//!
//! The runtime's heap (malloc, free, new[] with its count header) has no
//! counterpart here: Rust owns its values, and the
//! objects the original allocates live in arenas (`crate::arena`), zeroed
//! where the original's zeroed heap leaves them unset.

pub mod fileops;
pub mod format;
pub mod helpers;
pub mod host;
pub mod qsort;
pub mod rand;
pub mod scan;
pub mod streams;
pub mod string;
pub mod strings;

pub use format::{Arg, sprintf};
pub use qsort::qsort;
pub use rand::Rand;
pub use streams::CrtFile;
