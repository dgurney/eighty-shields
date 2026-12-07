//! The MSVC 6 C runtime's pieces whose behaviour the game's state, files or
//! text show: rand, qsort's order, the printf engine, scanf's primitives,
//! C-locale string comparisons and number conversions, and streams with
//! Windows text mode.

pub mod format;
pub mod qsort;
pub mod rand;
pub mod scan;
pub mod streams;
pub mod strings;

pub use format::{Arg, sprintf};
pub use qsort::qsort;
pub use rand::Rand;
pub use streams::CrtFile;
