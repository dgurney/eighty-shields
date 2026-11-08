//! engine_drawing_helpers.py: bounded buffers for drawing helpers; the signed counts include
//! no-write cases.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::Module;
use civ3_gen_world::cx::Cx;

use crate::common::*;

/// The `ctx` keys of the kinds.
#[derive(Default)]
struct Keys {
    swap_second: i64,
    search_last: i64,
    fill_count: i64,
}

fn keys<'a>(cx: &'a mut Cx) -> &'a mut Keys {
    cx.ctx.get_or_insert_with(Keys::default)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "drawing-hook-defaults" => {
            // The defaults are borrowed notification objects; this copy never calls them.
            let obj = place(cx, 4)?;
            cx.st.write(obj, &[0; 4]);
            let mut list = [0; 38];
            for v in &mut list {
                *v = cx.rng.choice(&[0, obj]);
            }
            Ok(Val::Bytes(whole(&words(&list))))
        }
        "drawing-number" => {
            const TEXTS: [&[u8]; 22] = [
                b"", b"0", b"1", b"-1", b"0B101010", b"0b1111111111111111111111111111111111111", b"0Xff42", b"0x123456789ABCDEF0", b"0D-123",
                b"0d9999999999999999999999999", b"0-42", b"0+42", b"  -24tail", b"0q15", b"012345", b"0x", b"0B12", b"abc", b"abcdef", b"101010", b"12345", b"\xe9",
            ];
            let text = wrapped_or_choice(cx, edge, &TEXTS);
            int(string(cx, text)?)
        }
        "drawing-swap-first" => {
            // The sole caller swaps its two distinct adjacent argument slots.
            let a = place(cx, 8)?;
            let bytes = cx.rng.randbytes(8);
            cx.st.write(a, &bytes);
            keys(cx).swap_second = a + 4;
            int(a)
        }
        "drawing-swap-second" => int(keys(cx).swap_second),
        "drawing-search-first" => {
            let text: &[u8] = cx.rng.choice(&[&b"a"[..], b"abc", b"a b c", b"[[tag]]", b"a====b", b" a "]);
            let a = string(cx, text)?;
            keys(cx).search_last = a + text.len() as i64;
            int(if edge == Some(0) { 0 } else { a })
        }
        "drawing-search-last" => int(if edge == Some(0) { 0 } else { keys(cx).search_last }),
        "drawing-fill-destination" => {
            let a = place(cx, 256)?;
            let bytes = cx.rng.randbytes(256);
            cx.st.write(a, &bytes);
            keys(cx).fill_count = cx.rng.choice(&[0, 1, 2, 3, 4, 7, 8, 31, 32, 63, 64, 0x80000000, 0x80000001, 0xFFFFFFFF]);
            int(a)
        }
        "drawing-fill-count" => int(keys(cx).fill_count),
        _ => panic!("engine_drawing_helpers: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = [
        "drawing-number", "drawing-swap-first", "drawing-swap-second", "drawing-search-first", "drawing-search-last", "drawing-fill-destination", "drawing-fill-count",
        "drawing-hook-defaults",
    ].iter().map(|b| kind(b, 4, &[])).collect();
    crate::common::module("engine_drawing_helpers", kinds, |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    })
}
