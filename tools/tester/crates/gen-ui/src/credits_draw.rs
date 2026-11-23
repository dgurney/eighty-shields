//! The credits' frames and input (civ3/ui/credits.cpp, civ3/include/civ3/ui/credits.h).
//!
//! - credits-shown: the global credits as its run (credits_run, 0x004f8a00) leaves it while it shows: its
//!   surface (0x274), its sprites as the loading (0x004f77b0) makes them (the background's, the Bink and Miles
//!   logos', whose trimmed sizes the lines "$bink" and "$mss" centre, and the fourth, which nothing makes:
//!   none), its stage (1 to 4 as the draw steps through them; 0 too for the paint, which the window's opening
//!   calls before the run sets 1, 0x004f8a2b to 0x004f8a55), the times of its start and of the fade's last
//!   step, the fade's share (1 until the fade, then 1 down in sixteenths, 0x004f8a35 and 0x004f85e8), its
//!   entries (none from the game's file, which has no #XCREDIT; a few, each two lines and a picture, from a
//!   file that has), the entry shown first, its lines of text (#CREDITS's, at most 0x200, the stack's size;
//!   some empty, "$bink" and "$mss"), the lines' height (the font's, 0x004f7709), the scroll's top (from 0x54
//!   down past the last line, by an eighth of a line a paint), its button (0x59c; its slot 8 closes it) and
//!   the clock (marks::spaceship::CLOCK, which the timer's stub gives, on by 0 or 1 ms a read).
//! - credits-button: the id of a button its slot 0xd4 is called with: its one button's, 0 (button_create,
//!   0x004f7703).
//! - credits-key: a key its slot 0x8c is called with: Escape and Return often, as the credits end at them.
//! - credits-run: the global credits as its run (credits_run) finds it: as its constructor leaves it, or
//!   another run before (what the run writes first is left to the fill), with its vtable's close (8) and refresh (0x124),
//!   its button's open (4); and the test's clock (marks::spaceship::CLOCK), its step a read (WAIT_STEP),
//!   and the wait's model (WAIT_MODEL: the jump or the early wake, marks::waits), as the run waits out the
//!   original's spin between its ticks (docs/ARCHITECTURE.md, "Spins waited out"). The set-up and the
//!   loading are stubs (credits_set_up, credits_load), and so are the drains; the refresh, which paints the
//!   frame and so ends the fade in the original (credits_draw, 0x004f8609), makes the credits done now and
//!   then (credits_refresh), which ends the run.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::engine_choice_draw::surface_bytes;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_stubs::answers;
use civ3_gen_stubs::consts::{TEXT_LEFT, TEXT_LINES, TEXT_LINE_AT};
use civ3_gen_stubs::guest::{g, l, rl, Guest};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_stubs::marks::spaceship::CLOCK;
use civ3_gen_stubs::marks::waits::{EARLY_WAKE, JUMP, WAIT_MODEL, WAIT_STEP};
use civ3_gen_stubs::tables::{Contribution, ImportStub};
use civ3_gen_world::cx::Cx;

// credits.h's fields.
const SIZE: usize = 0x23F8;
const SURFACE: usize = 0x274;
const SPRITES: usize = 0x574;
const STEP_TIME: usize = 0x588;
const STAGE: usize = 0x58C;
const ALPHA: usize = 0x590;
const DONE: usize = 0x594;
const ENTRIES: usize = 0x598;
const BUTTON: usize = 0x59C;
const TOP: usize = 0xC70;
const COUNT: usize = 0xC74;
const STACK: usize = 0xC78;
const LINE_HEIGHT: usize = 0x1488;
const STARTED: usize = 0x1490;
const ENTRY_SHOWN: usize = 0x1494;
const BACKGROUND: usize = 0x1498;
const SCROLL_FONT: usize = 0x1A38;
// An entry's lines, picture and next.
const ENTRY_SIZE: i64 = 0xB0;
const ENTRY_SECOND: i64 = 0x40;
const ENTRY_SPRITE: i64 = 0x80;
const ENTRY_NEXT: i64 = 0xAC;
// The stack's lines at most, and the scroll's first top.
const LINES_MOST: i64 = 0x200;
const FIRST_TOP: i64 = 0x54;
const SCREEN_H: i64 = 0x300;
// The pictures' stage: its wait, an entry's time and the crossfade's end (ms).
const FIRST_WAIT: i64 = 0x800;
const ENTRY_TIME: i64 = 0x1400;
const CROSSFADE_END: i64 = 0x1C00;

/// A sprite of the drawing world's, of `w` by `h` trimmed.
fn sprite(cx: &mut Cx, w: i64, h: i64) -> R<i64> {
    let at = drawing::value_int(cx, "drawing-sprite", None)?;
    cx.st.write(at + 0x10, &words(&[w, h]));
    Ok(at)
}

/// A text of at most `most` bytes, as a line of the credits' file gives it (the loading splits an entry's
/// line at its semicolons).
fn text(cx: &mut Cx, most: usize) -> Vec<u8> {
    let t: &[u8] = cx.rng.choice(&[&b"Sid Meier"[..], b"Jeffery Briggs", b"LEAD ARTIST", b"", b"Producer & Designer", b"Soren Johnson"]);
    t[..t.len().min(most)].to_vec()
}

/// The entries, a list by their next (the loading's, 0x004f7b2a to 0x004f7c4f): each its two lines, its picture
/// (a sprite) and the next, the last none.
fn entries(cx: &mut Cx, n: i64) -> R<i64> {
    let mut next = 0;
    for _ in 0..n {
        let e = place(cx, ENTRY_SIZE)?;
        let mut first = text(cx, 0x3F);
        first.resize(0x40, 0);
        let mut second = text(cx, 0x3F);
        second.resize(0x40, 0);
        cx.st.write(e, &first);
        cx.st.write(e + ENTRY_SECOND, &second);
        let s = drawing::value_int(cx, "drawing-sprite", None)?;
        let bytes = read(cx, s, 0x2C);
        cx.st.write(e + ENTRY_SPRITE, &bytes);
        cx.st.write(e + ENTRY_NEXT, &d(next));
        next = e;
    }
    Ok(next)
}

/// The clock now, which the timer's stub gives: anywhere, near its start or near its wrap.
fn clock(cx: &mut Cx) -> i64 {
    let now = match cx.rng.randrange_to(4) {
        0 => cx.rng.randrange(0, 0x3000),
        1 => 0x1_0000_0000 - cx.rng.randrange(1, 0x3000),
        _ => cx.rng.getrandbits(32),
    };
    cx.st.write(CLOCK, &d(now));
    now
}

/// The time into the shown entry (the draw's t, 0x004f7e96 to 0x004f7eb8) at the clock's first read: before
/// the first entry's wait ends (none), its fade in, held, the crossfade, the next entry's start, or past it
/// after a stall. An entry after the first starts at 0x800 at least, as the draw moves on to it only past
/// 0x1c00 of the one before.
fn into_entry(cx: &mut Cx, shown: i64) -> i64 {
    let r = cx.rng.random();
    let edges = [0x7F, 0x80, 0x81, 0x7FF, 0x800, 0x13FF, 0x1400, CROSSFADE_END - 0x81, CROSSFADE_END - 0x80, CROSSFADE_END, CROSSFADE_END + 1];
    let t = if r < 0.15 {
        cx.rng.choice(&edges)
    } else if r < 0.3 && shown == 0 {
        -cx.rng.randrange(0, FIRST_WAIT + 1)
    } else if r < 0.45 && shown == 0 {
        cx.rng.randrange(1, 0x800)
    } else if r < 0.65 {
        cx.rng.randrange(0x800, ENTRY_TIME)
    } else if r < 0.85 {
        cx.rng.randrange(ENTRY_TIME, CROSSFADE_END + 1)
    } else if r < 0.97 {
        cx.rng.randrange(CROSSFADE_END + 1, CROSSFADE_END + 0x200)
    } else {
        cx.rng.randrange(CROSSFADE_END + 0x200, 0x8000)
    };
    if shown > 0 { t.max(0x800) } else { t }
}

/// A line of #CREDITS: mostly a name or a title, some empty, the logos' now and then.
fn line(cx: &mut Cx) -> R<i64> {
    let r = cx.rng.random();
    let t: Vec<u8> = if r < 0.3 {
        Vec::new()
    } else if r < 0.4 {
        b"$bink".to_vec()
    } else if r < 0.5 {
        b"$mss".to_vec()
    } else if r < 0.55 {
        cx.rng.choice(&[&b"$bin"[..], b"$binks", b"$ms", b"$mssx"]).to_vec()
    } else {
        text(cx, 0x40)
    };
    string(cx, &t)
}

/// The shown credits.
fn shown(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["credits"];
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0")])?));
    // Its surface, whose jgl surface also resets its clip (slot 0xc4), as the scroll's end asks (0x004f8953).
    let surface = surface_bytes(cx, None)?;
    let jgl = i64::from(u32::from_le_bytes(surface[4..8].try_into().unwrap()));
    let t = table(cx, &drawing::surface_slots_with(&[(0xC4, "drawing_ok0")]))?;
    cx.st.write(jgl, &d(t));
    data.put(SURFACE, &surface);
    let background = drawing::value_int(cx, "drawing-sprite", None)?;
    let bink = sprite(cx, 0x40, 0x40)?;
    let mss_width = cx.rng.choice(&[0x40, 0x3C]);
    let mss = sprite(cx, mss_width, 0x40)?;
    data.put(SPRITES, &words(&[background, bink, mss, 0]));
    let bytes = read(cx, background, 0x2C);
    data.put(BACKGROUND, &bytes);
    data.put(BUTTON, &d(table(cx, &[(0x8, "thiscall0")])?));
    let paint = cx.ctx.function == "credits_paint";
    let stage = match edge {
        Some(e) => [1, 2, 3, 4, if paint { 0 } else { 1 }][e],
        None if paint => cx.rng.choice(&[0, 1, 1, 2, 3, 3, 3, 4, 4]),
        None => cx.rng.choice(&[1, 1, 1, 1, 2, 3, 3, 3, 4, 4]),
    };
    let now = clock(cx);
    // The lines and their height, the font's (24 points' at the loading, 0x004f76c9 to 0x004f7709).
    let count = cx.rng.choice(&[0, 1, 5, 40, 346, LINES_MOST]);
    let mut stack = vec![0i64; LINES_MOST as usize];
    for slot in stack.iter_mut().take(count as usize) {
        *slot = line(cx)?;
    }
    let lh = cx.rng.randrange(12, 41);
    // The scroll's top: where the lines show, or past the last (the fade's, and the scroll's last paint).
    let past = SCREEN_H + count * lh;
    let top = match stage {
        3 if cx.rng.random() < 0.6 => cx.rng.randrange(FIRST_TOP, past.max(FIRST_TOP + 1)),
        3 | 4 => {
            if cx.rng.random() < 0.3 {
                past + cx.rng.choice(&[-1, 0, 1, lh - 1, lh])
            } else {
                past + cx.rng.randrange(0, 4 * lh)
            }
        }
        _ => {
            let any = cx.rng.randrange(FIRST_TOP, SCREEN_H);
            cx.rng.choice(&[FIRST_TOP, FIRST_TOP + lh / 8, any])
        }
    };
    // The entries, and the one shown first.
    let n = cx.rng.choice(&[0, 0, 1, 2, 3, 5]);
    let entries = entries(cx, n)?;
    let entry_shown = if n > 0 { cx.rng.randrange_to(n) } else { 0 };
    let started = if stage == 1 {
        now - FIRST_WAIT - entry_shown * ENTRY_TIME - into_entry(cx, entry_shown)
    } else {
        now - cx.rng.randrange(0, 0x40000)
    };
    // The fade: its share 1 until it starts, then a sixteenth less a step; its last step's time.
    let alpha = if stage == 4 { cx.rng.randrange(1, 17) as f32 / 16.0 } else { 1.0 };
    let (within, after) = (cx.rng.randrange(0, 0x50), cx.rng.randrange(0x51, 0x400));
    let since_step = cx.rng.choice(&[0, 0x4F, 0x50, 0x51, within, after]);
    data.put(STEP_TIME, &d((now - since_step) & 0xFFFF_FFFF));
    data.put(STAGE, &d(stage));
    data.put(ALPHA, &alpha.to_le_bytes());
    data.put(DONE, &[0]);
    data.put(ENTRIES, &d(entries));
    data.put(TOP, &d(top));
    data.put(COUNT, &d(count));
    data.put(STACK, &words(&stack));
    data.put(LINE_HEIGHT, &d(lh));
    data.put(STARTED, &d(started & 0xFFFF_FFFF));
    data.put(ENTRY_SHOWN, &d(entry_shown));
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// The credits as their run finds them, and the test's clock, step and wait.
fn run(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["credits"];
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x124, "credits_refresh")])?));
    data.put(BUTTON, &d(table(cx, &[(0x4, "thiscall1")])?));
    // Done and the last tick's time are the fill's: the run writes them before it reads them (0x004f8a1b,
    // 0x004f8a80).
    cx.st.write_sparse(at, &data);
    clock(cx);
    // The clock's step a read: 1 ms mostly, as a polling loop reads it; now and then more, as a slower
    // machine or a stall between two reads gives, up to past the tick's 50 ms, where the first read after
    // a tick already gives the next.
    let step = match edge {
        Some(e) => [1, 1, 7, 0x33][e],
        None if cx.rng.random() < 0.5 => 1,
        None => cx.rng.choice(&[2, 3, 5, 7, 13, 17, 25, 49, 50, 51, 52, 0x80]),
    };
    cx.st.write(WAIT_STEP, &d(step));
    let model = match edge {
        Some(e) => [JUMP, EARLY_WAKE, EARLY_WAKE, JUMP][e],
        None => cx.rng.choice(&[JUMP, EARLY_WAKE]),
    };
    cx.st.write(WAIT_MODEL, &d(model));
    Ok(at)
}

/// The credits as their set-up finds them: a zeroed or prior object with the close button's vtable (slot 8).
fn setup(cx: &mut Cx) -> R<i64> {
    let at = cx.places["credits"];
    let mut data = Sparse::new(SIZE);
    data.put(BUTTON, &d(table(cx, &[(0x8, "thiscall0")])?));
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// The credits as their loading finds them: previously loaded stack lines, sprites and entries that
/// credits_free clears, the scroll font set up by credits_set_up, a PCX image surface (or null when a
/// read leaves no jgl surface), and #XCREDIT / #CREDITS lines for the text reader stub.
fn load(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let at = cx.places["credits"];
    let mut data = Sparse::new(SIZE);
    let old_count = cx.rng.choice(&[0, 1, 3]);
    let mut stack = vec![0i64; LINES_MOST as usize];
    for slot in stack.iter_mut().take(old_count as usize) {
        *slot = place(cx, 0x20)?;
    }
    data.put(COUNT, &d(old_count));
    data.put(STACK, &words(&stack));
    let mut old_sprites = [0i64; 4];
    // credits_construct clears slot 3 (0x004f755a) and credits_load populates only slots 0..3.
    for s in &mut old_sprites[..3] {
        if cx.rng.random() < 0.5 {
            let o = place(cx, 0x2C)?;
            let vt = table(cx, &[(0, "thiscall1")])?;
            cx.st.write(o, &d(vt));
            *s = o;
        }
    }
    data.put(SPRITES, &words(&old_sprites));
    let old_entries = cx.rng.randrange_to(3);
    data.put(ENTRIES, &d(entries(cx, old_entries)?));
    let font = place(cx, 0x20)?;
    data.put(SCROLL_FONT, &d(font));
    cx.st.write_sparse(at, &data);

    // PCX read result image (HOF_IMAGE): a jgl surface with width/height slots, or 0 to exercise the null check.
    let has_img = match edge {
        Some(0) => false,
        Some(_) => true,
        None => cx.rng.random() < 0.8,
    };
    if has_img {
        let jgl = place(cx, 4)?;
        let vt = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height")])?;
        cx.st.write(jgl, &d(vt));
        cx.st.write(HOF_IMAGE, &d(jgl));
        cx.ctx.pcx_reads_hold = cx.rng.random() < 0.85;
    } else {
        cx.st.write(HOF_IMAGE, &d(0));
        cx.ctx.pcx_reads_hold = false;
    }

    // Lines for #XCREDIT (0..3 entries, ending with "", "#", missing 1st ';', or missing 2nd ';')
    // followed by #CREDITS lines ending with "#". Always append a spare "#" so if #XCREDIT fails to open,
    // #CREDITS still terminates cleanly.
    let mut lines: Vec<&[u8]> = Vec::new();
    let x_count = match edge {
        Some(0) => 0,
        Some(1) => 1,
        Some(2) => 2,
        Some(_) => 3,
        None => cx.rng.randrange_to(4),
    };
    let sample_x: [&[u8]; 4] = [
        b"Sid Meier;Director;sid.pcx",
        b"Jeff Briggs;Lead Designer;jeff.pcx",
        b"Soren Johnson;Lead Programmer;soren.pcx",
        b"Alex Mantzaris;Programmer;alex.pcx",
    ];
    for k in 0..x_count as usize {
        lines.push(sample_x[k % sample_x.len()]);
    }
    let x_end: &[u8] = match edge {
        Some(0) => b"",
        Some(1) => b"#",
        Some(2) => b"no_semicolon_here",
        Some(3) => b"only_one;semicolon",
        _ => cx.rng.choice(&[&b""[..], b"#", b"no_semicolon", b"one;semi"]),
    };
    lines.push(x_end);
    if x_end != b"#" {
        // #XCREDIT stops at x_end without reading past it; #CREDITS then reads what follows.
        lines.push(b"#");
    }
    let c_count = match edge {
        Some(0) => 0,
        Some(_) => 3,
        None => cx.rng.randrange_to(6),
    };
    let sample_c: [&[u8]; 5] = [b"Sid Meier", b"", b"$bink", b"$mss", b"Jeffery Briggs"];
    for _ in 0..c_count {
        lines.push(cx.rng.choice(&sample_c));
    }
    lines.push(b"#");
    lines.push(b"#");

    let raw: Vec<u8> = lines.iter().flat_map(|s| [*s, &[0]].concat()).collect();
    let buf = place(cx, raw.len() as i64)?;
    cx.st.write(buf, &raw);
    cx.st.write(TEXT_LINES, &d(buf));
    cx.st.write(TEXT_LEFT, &d(lines.len() as i64));
    let line_buf = place(cx, 0x200)?;
    cx.st.write(line_buf, &[0]);
    cx.st.write(TEXT_LINE_AT, &d(line_buf));
    cx.st.write(cx.places["prefs_value"], &d(line_buf));
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "credits-shown" => int(shown(cx, edge)?),
        "credits-run" => int(run(cx, edge)?),
        "credits-setup" => int(setup(cx)?),
        "credits-load" => int(load(cx, edge)?),
        "credits-button" => int(0),
        "credits-key" => {
            // Escape and Return, which end the credits, often; else any key, now and then with a modifier's bits
            // above it (key-code's).
            let key = match edge {
                Some(e) => [0x1B, 0x0D, 0x41, 0x1001B][e],
                None if cx.rng.random() < 0.35 => 0x1B,
                None if cx.rng.random() < 0.3 => 0x0D,
                None => cx.rng.choice(&[0x20, 0x41, 0x5A, 0x70, 0x25, 0x1001B, 0x2000D]),
            };
            int(key)
        }
        _ => unreachable!(),
    }
}

/// The draw's clock: CLOCK, on by 0 or 1 ms a read (the queue's); and ShowCursor's hide, whose count the
/// queue gives as 0 (shown still) or -1 (hidden), which ends the draw's loop.
fn imports() -> Vec<(String, Vec<(String, ImportStub)>)> {
    let clock = ["and eax, 1".to_owned(), format!("add eax, dword ptr [{CLOCK:#x}]"), format!("mov dword ptr [{CLOCK:#x}], eax"), "ret".to_owned()];
    let clock: Vec<&str> = clock.iter().map(String::as_str).collect();
    let cursor = || {
        ImportStub::Fixed(
            g(1, rl(&["and eax, 1", "dec eax", "ret 4"])).returns(answers::span(-1, 0, "ShowCursor(FALSE): the display count after it, which the draw hides to below 0")),
        )
    };
    let mut out: Vec<(String, Vec<(String, ImportStub)>)> = ["credits_draw", "credits_paint"]
        .iter()
        .map(|f| (f.to_string(), vec![("timeGetTime".to_owned(), ImportStub::Fixed(g(0, rl(&clock)))), ("ShowCursor".to_owned(), cursor())]))
        .collect();
    // The run's: a clock that each read moves on by the state's step, left out of the call log, as the
    // number of reads is what the wait changes (the clock's cell is compared); and the pointer shown at
    // its end, whose count after it is 0 where the fade hid it (to -1, credits_draw's loop) and 1 where a
    // key or the button ended the credits first, so the loop shows it once.
    let stepped = [format!("mov eax, dword ptr [{CLOCK:#x}]"), format!("add eax, dword ptr [{WAIT_STEP:#x}]"), format!("mov dword ptr [{CLOCK:#x}], eax"), "ret".to_owned()];
    let stepped: Vec<&str> = stepped.iter().map(String::as_str).collect();
    let shown = ImportStub::Fixed(
        g(1, rl(&["and eax, 1", "ret 4"])).returns(answers::span(0, 1, "ShowCursor(TRUE): the display count after it, from -1 (hidden by the fade) or 0")),
    );
    out.push(("credits_run".to_owned(), vec![("timeGetTime".to_owned(), ImportStub::Fixed(g(0, l(&stepped)).unrecorded())), ("ShowCursor".to_owned(), shown)]));
    out
}

/// The refresh (slot 0x124) in the run's ticks: the frame painted, where the fade's end makes the credits
/// done (credits_draw, 0x004f8609), as do a key and the button under the drains after it; here a quarter
/// of the refreshes, by the queue.
fn callbacks() -> Vec<(String, Guest)> {
    vec![("credits_refresh".to_owned(), g(0, rl(&["test al, 3", "jnz 1f", "mov byte ptr [ecx+0x594], 1", "1:", "ret"])).this())]
}

fn kinds() -> Vec<KindDecl> {
    let names = common::distinct(&[&["thiscall0", "thiscall1"][..], drawing::GUEST_NAMES].concat());
    let run = common::distinct(&[&["thiscall0", "thiscall1", "credits_refresh"][..], drawing::GUEST_NAMES].concat());
    let load_names = common::distinct(&[&["thiscall1", "surface_width", "surface_height"][..], drawing::GUEST_NAMES].concat());
    vec![
        kind("credits-shown", 5, &names).wide(),
        KindDecl::new("credits-button", 1),
        KindDecl::new("credits-key", 4),
        kind("credits-run", 4, &run),
        kind("credits-setup", 1, &["thiscall0"]),
        kind("credits-load", 4, &load_names).wide(),
    ]
}

pub fn module() -> Module {
    let mut m = common::module("credits_draw", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.credits_draw", test_import_stubs: imports(), callbacks: callbacks(), ..Contribution::default() });
    m
}
