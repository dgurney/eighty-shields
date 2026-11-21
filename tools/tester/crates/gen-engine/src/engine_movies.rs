//! Short, valid Bink streams and buffers for the engine's movie loop.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::DATA;
use civ3_gen::pack::pack_into;
use civ3_gen_core::registry::Module;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_world::cx::Cx;

use crate::common::*;
use crate::drawing;

const WORLD_MARK: i64 = DATA + 0x160;
const WORLD_PTR: i64 = DATA + 0x164;
const MAGIC: i64 = 0x4D4F5649;

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    drawing::world(cx)?;
    match base {
        "engine-movie-memory" => {
            let a = place(cx, 0x1C)?;
            let bytes = cx.rng.randbytes(0x1C);
            cx.st.write(a, &bytes);
            int(a)
        }
        "engine-movie-player" | "engine-movie-live" => {
            let live = base == "engine-movie-live";
            let m = place(cx, 0x400)?;
            let mut data = vec![0u8; 0x400];
            let frames = cx.rng.choice(&[1, 2, 3]);
            let current = cx.rng.randrange(1, frames + 1);
            pack_into("<IIII", &mut data, 0, &[8, 8, frames, current]);
            pack_into("<I", &mut data, 0x1C, &[(edge == Some(2)) as i64]);
            cx.st.write(m, &data);
            let b = place(cx, 0x100)?;
            let pixels = place(cx, 8 * 8 * 4)?;
            let bytes = cx.rng.randbytes(8 * 8 * 4);
            cx.st.write(pixels, &bytes);
            let mut data = vec![0u8; 0x100];
            pack_into("<IIIIIII", &mut data, 0, &[8, 8, 8, 8, 3, pixels, 8 * 4]);
            cx.st.write(b, &data);
            let world = place(cx, 28)?;
            let (waits, skips, locks) = (cx.rng.randrange_to(3), cx.rng.randrange_to(2), cx.rng.randrange_to(2));
            cx.st.write(world, &words(&[MAGIC, if edge != Some(0) { m } else { 0 }, if edge != Some(1) { b } else { 0 }, waits, skips, locks, 0]));
            cx.st.write(WORLD_MARK, &words(&[MAGIC, world]));
            let a = place(cx, 0x1C)?;
            let opened = live || cx.rng.randrange_to(3) != 0;
            let buffered = live || opened && cx.rng.randrange_to(2) != 0;
            let window = if edge == Some(3) && !live { 0 } else { 0x100 };
            cx.st.write(a, &words(&[0, if opened { m } else { 0 }, if buffered { b } else { 0 }, window, 0, 0, 0]));
            int(a)
        }
        _ => panic!("engine_movies: no kind {base}"),
    }
}

fn imports() -> Vec<(String, Guest)> {
    let zero = || answers::one_of(&[0], "the movie operation has no result");
    let boolean = || answers::one_of(&[0, 1], "the movie operation's success flag");
    let pointer = || answers::pointer("the opened movie or movie buffer, or failure", true);
    let mut out: Vec<(String, Guest)> = Vec::new();
    for (name, n) in [
        ("BinkSetIOSize", 1), ("BinkSetSoundSystem", 2), ("BinkOpenDirectSound", 1), ("BinkClose", 1), ("BinkBufferClose", 1), ("BinkDoFrame", 1),
        ("BinkCopyToBuffer", 7), ("BinkBufferBlit", 3),
    ] {
        out.push((format!("_{name}@{}", n * 4), g(n, l(&["xor eax, eax", &format!("ret {}", n * 4)])).returns(zero())));
    }
    let world = format!("mov ecx, dword ptr [{WORLD_PTR:#x}]");
    out.push(("_BinkOpen@8".to_owned(), g(2, l(&[&world, "mov eax, dword ptr [ecx+4]", "ret 8"])).returns(pointer())));
    out.push(("_BinkBufferOpen@16".to_owned(), g(4, l(&[&world, "mov eax, dword ptr [ecx+8]", "ret 16"])).returns(pointer())));
    out.push(("_BinkBufferLock@4".to_owned(), g(1, l(&[&world, "mov eax, dword ptr [ecx+20]", "ret 4"])).returns(boolean())));
    for (name, n) in [("BinkBufferSetOffset", 3), ("BinkBufferUnlock", 1)] {
        out.push((format!("_{name}@{}", n * 4), g(n, l(&["mov eax, 1", &format!("ret {}", n * 4)])).returns(boolean())));
    }
    out.push((
        "_BinkWait@4".to_owned(),
        g(1, l(&[&world, "cmp dword ptr [ecx+12], 0", "je 1f", "dec dword ptr [ecx+12]", "mov eax, 1", "ret 4", "1:", "xor eax, eax", "ret 4"])).returns(boolean()),
    ));
    out.push((
        "_BinkNextFrame@4".to_owned(),
        g(1, l(&[
            "mov ecx, dword ptr [esp+4]", "mov eax, dword ptr [ecx+0xc]", "cmp eax, dword ptr [ecx+8]", "jb 1f", "xor eax, eax", "1:", "inc eax",
            "mov dword ptr [ecx+0xc], eax", "xor eax, eax", "ret 4",
        ])).returns(zero()),
    ));
    out.push(("_BinkGetRects@8".to_owned(), g(2, l(&["mov eax, 1", "ret 8"])).returns(boolean())));
    out.push(("ShowCursor".to_owned(), g(1, l(&["xor eax, eax", "ret 4"])).returns(answers::span(-(1 << 31), (1 << 31) - 1, "the cursor display counter"))));
    out
}

/// The pumps: in a movie's world the keyboard's lets go of a key the movie swallowed; in the rounds'
/// world (marks::rounds) each takes the person's input of its kind where it waits, as the window
/// procedure's handlers take it (the end screens' runs, gen-ui's end_screens).
fn stubs() -> Vec<(String, Guest)> {
    use civ3_gen_stubs::marks::rounds::{take, CLICK, KEY};
    let mut keyboard = take(KEY);
    keyboard.extend(l(&[
        &format!("cmp dword ptr [{WORLD_MARK:#x}], {MAGIC:#x}"), "jne 1f", &format!("mov eax, dword ptr [{WORLD_PTR:#x}]"), "cmp dword ptr [eax+16], 0", "je 1f",
        "mov byte ptr [{key_swallowed}], 0", "1:", "ret",
    ]));
    let mut mouse = take(CLICK);
    mouse.push("ret".to_owned());
    vec![("pump_keyboard".to_owned(), g(0, keyboard).game()), ("pump_mouse".to_owned(), g(0, mouse).game())]
}

pub fn module() -> Module {
    let kinds = ["engine-movie-memory", "engine-movie-player", "engine-movie-live"].iter().map(|b| kind(b, 4, drawing::GUEST_NAMES)).collect();
    let mut m = crate::common::module("engine_movies", kinds, |cx, k: &Kind, edge| {
        hold_allocations(cx);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.engine_movies", game_stubs: stubs(), import_stubs: imports(), ..Contribution::default() });
    m
}
