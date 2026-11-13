//! The strings of the vectors' range errors (civ3/game/cxx_string.cpp), MSVC 6's std::string
//! (cxx_string.h): its allocator byte, text, length and capacity. Every call of their methods is
//! in a range error (vector_out_of_range and its copies, 0x004edbe0, 0x004f72e0, 0x005771d0 and
//! 0x0058c250), which builds the message "invalid vector<T> subscript" (0x006841e8) as these
//! leave it:
//!
//! - range-error-text-empty: the text's string as the range error makes it before its _Grow (the
//!   three dwords 0, at 0x0058c286 to 0x0058c295);
//! - range-error-text: the same after it, with the literal in a block of its own;
//! - range-error-message-unset: the out_of_range's string before its _Tidy(0), which the
//!   exception's constructor leaves unset (0x0064a918 writes 0 to 0xb of the object): unwritten;
//! - range-error-message: the same after it, empty.
//!
//! The allocator byte, an empty class's, is any byte.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_world::cx::Cx;

use crate::{le_words, place, place_sparse};

const TEXT: &[u8] = b"invalid vector<T> subscript";
// _Copy's capacity of it: its length with the low five bits set.
const CAPACITY: i64 = TEXT.len() as i64 | 0x1f;

fn string(cx: &mut Cx, text: i64, size: i64, capacity: i64) -> Result<i64, GenError> {
    let allocator = cx.rng.randrange_to(256);
    place(cx, &le_words([allocator, text, size, capacity]))
}

fn value(cx: &mut Cx, k: &Kind, _edge: Option<usize>) -> Result<Val, GenError> {
    // _Copy allocates by operator new unchecked (0x00426a2c): only running out of memory fails it.
    cx.ctx.allocations_hold = true;
    Ok(Val::Int(match k.base {
        "range-error-text" => {
            // The sharers' count, 0, then the text, its NUL and the rest of the capacity unwritten.
            let mut block = Sparse::new(CAPACITY as usize + 2);
            block.put(1, TEXT);
            block.put(0, &[0]);
            block.put(TEXT.len() + 1, &[0]);
            let block = place_sparse(cx, &block)?;
            string(cx, block + 1, TEXT.len() as i64, CAPACITY)?
        }
        "range-error-message-unset" => {
            // Its allocator byte the text's, which the range error copies (0x0058c2f0).
            let mut s = Sparse::new(0x10);
            s.put(0, &[cx.rng.randrange_to(256) as u8]);
            place_sparse(cx, &s)?
        }
        _ => string(cx, 0, 0, 0)?,
    }))
}

pub fn module() -> Module {
    Module {
        name: "strings",
        slot: Some("tile_rules"),
        kinds: vec![
            KindDecl::new("range-error-text-empty", 1),
            KindDecl::new("range-error-text", 1),
            KindDecl::new("range-error-message-unset", 1),
            KindDecl::new("range-error-message", 1),
        ],
        looping: Some(Loop::First(&[])),
        value: Some(value),
        ..Module::default()
    }
}

