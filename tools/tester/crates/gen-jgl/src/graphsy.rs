//! jgl.dll's library object, graphsy (jgl/include/jgl/graphsy.h, vtable 0x100685f8), and what
//! its window, procedure, pumps, display modes and Present work on, as the game leaves them.
//!
//! - jgl-graphsy: the object, in one of the stages of its life (`Stage`). The export
//!   (0x1003b290) makes it of jgl's heap, which gives new blocks zeroed (jgl/crt.cpp,
//!   docs/re/departures.md, "jgl.dll's new blocks"), and its
//!   constructor (0x1003b2e0) sets its vtable and its +0x12c to +0x148 to 0, but not +0x13c,
//!   which nothing sets. The exe's loader (0x00620310) then gives it Init (slot 0x04,
//!   0x1003b400), which sets its module (GetModuleHandleA(NULL), the exe's 0x400000) and the
//!   exe's screen surface first, then the window, the HLE's first (win32::WINDOW), the screen's
//!   size (GetSystemMetrics, at least 1024 by 768: platform/src/display.cpp, init), 8 bits and the
//!   window's DC, or none of those where the window is not made. WinMain (0x0056bf90) then sets
//!   the mode once: slot 0x58 or 0x5c, which change it (slot 0x64) to 16 bits of the size asked,
//!   saving the desktop's at +0x04 as EnumDisplaySettingsA(ENUM_CURRENT_SETTINGS) writes a
//!   record that declares no DEVMODEA's size, the heap's 0 (the HLE's 124 bytes, declaring
//!   124: hle/src/user32.cpp, write_devmode); or, with "KeepRes" and a "Video Mode", slot 0x60,
//!   which keeps the display's mode and takes that mode's size (1024 by 768, 1152 by 864, 1280
//!   by 1024 or 1600 by 1200) and 16 bits, +0x04 left as the heap gave it. Each movie
//!   (0x004e26a0, 0x004e2820) switches to 640 by 480 (slot 0x6c), which saves the mode at +0x98
//!   so first, and back (slot 0x70). Shutdown (slot 0x08) clears the window, the screen and the
//!   module. Its vtable holds the copies of the slots jgl's own code calls through it (SLOTS),
//!   and 0 in the others, which nothing under test calls. Its parameter names the stages a
//!   function's callers give it:
//!   - none: the game's (Initialised, ModeSet, MovieSaved, ModeKept): the window's, the
//!     display's, Present's and the pumps' callers, after Init;
//!   - `made`: Init's, from the loader, before any other slot;
//!   - `initialised`: WinMain's setting of the mode, once after Init;
//!   - `moded`: a movie's switch (ModeSet, ModeKept, and a later movie's MovieSaved);
//!   - `switched`: the switch back, after a switch that succeeded (MovieSaved);
//!   - `ending`: Shutdown's, from engine_shutdown (civ3/engine/startup.cpp) after an Init that
//!     failed or any of the game's stages;
//!   - `shut`: the deletion's, from Release (engine_release_jgl) after Shutdown, or after an
//!     Init that failed.
//! - jgl-graphsy-memory: the block the export's constructor is given, as the heap gives it;
//!   jgl-graphsy-member: its +0x04, which the constructor gives its member's (0x1003c720).
//! - jgl-screen: the exe's screen surface (window_screen_surface, 0x00cad030) before Init makes
//!   its jgl surface: its slot 0 makes it (jgl_screen_make), slot 8 releases it; its +0x04 null.
//!   In the graphsy kinds' stages after Init, the same with its jgl surface at +0x04, whose
//!   slots Present calls (the DC held, the bounds' RECT at its +0x54, (0, 0, width, height) as
//!   Init's or a mode's make gave it, the palette set).
//! - jgl-event-sink: the exe's event sink (civ3/engine/event_sink.cpp), which Init keeps at
//!   0x10070f3c: its fourteen slots (jgl::sink_slot), of which the window procedure returns the
//!   hit test's.
//! - jgl-window: the game's window, the HLE's first (win32::WINDOW), which the procedure and its
//!   handlers are given: no other window has the class.
//! - jgl-message, jgl-wparam, jgl-lparam: a window message, each of those the procedure handles
//!   apart and a few it leaves to Windows, with the wparam and lparam that Windows gives with it
//!   (`params`, which the hook sets of the message).
//! - jgl-changer: WM_PALETTECHANGED's wparam, the window that changed the palette: the game's
//!   own, which realizes it, or another. jgl-activated: WM_ACTIVATE's lparam, the window that
//!   lost or gains the activation, another or none.
//! - jgl-virtual-key: a key's virtual-key code (1 to 254), those of the numeric keypad (0x60 to
//!   0x6f), whose characters the key handler discards, and their neighbours among the edges.
//! - jgl-palette-holder: an exe palette (palette_primary, palette_secondary: civ3/engine/flc.h's
//!   PaletteLayout, 0x58 bytes), which the global palette's set is given (0x005fc140's call of
//!   slot 0xc0): its slot 0 makes its jgl palette (palette_make, 0x005fc000, which returns 0);
//!   its +0x04 a jgl palette, or null before its first make. jgl-palette-holder-made: the same
//!   with its jgl palette made, as Present finds the global's, after the set of the global
//!   palette that precedes the first frame.
//! - jgl-display-modes, jgl-display-records: the display's modes and their DEVMODEA records,
//!   the static arrays that slot 0x68 fills (0x10070ef4, 0x10070f1c), as their initialisers
//!   leave them (0x1003b120, 0x1003b1c0: none, room for none, growing by 1): slot 0x68 runs at
//!   most once in a game, from WinMain's one setting of the mode, so it always finds them so.
//!   jgl-display-records-listed: as that listing leaves them, for slot 0x64 (which its callers
//!   call only with a mode they found listed): records of 148 bytes, as jgl declares them, as
//!   many as there is room for (growth 1 grows each append by one).
//! - jgl-mode-index: slot 0x64's index, one of the listed records (the hook's).
//! - jgl-mode-width, jgl-mode-height: WinMain's size for slots 0x58 and 0x5c: the default 1024
//!   by 768, or with "KeepRes" the desktop's (GetSystemMetrics), at least 1024 by 768 and at most
//!   0x2000 each; the hook pairs most with a size the display lists. jgl-classic-width and
//!   jgl-classic-height: slot 0x60's, a "Video Mode" size (the hook's).
//! - jgl-refresh: slot 0x5c's refresh rate, the ini file's "Refresh" (0x00585b00 reads any
//!   integer), which WinMain passes where it is not 0.
//! - jgl-dc: a DC global (the fonts' measuring context, 0x10070f34): none (before slot 0xb8, after
//!   slot 0xbc), or one of the HLE's GDI handles.
//! - jgl-deletable: a jgl object that graphsy slots 0x88 to 0x94 delete: the exe's releases
//!   (0x0062b710 and the others) call them only on an object they made; its slot 0 is its
//!   deleting destructor (jgl_object_delete).
//! - jgl-present-rect: Present's area, the engine's (window_present_rectangle, 0x00606780, its
//!   only caller, whose callers all pass a RECT: civ3/engine/event_sink.cpp, window_tooltip.cpp,
//!   window_pointer.cpp, window_helpers.cpp, window_redraw.cpp, and the recompiled 0x00602540,
//!   0x00606aa0, 0x00606b70, 0x00609bd0, 0x00609bf0 and 0x00609d60, of a local or the engine's
//!   dirty RECTs), which the frame's border can take past the screen's edges, empty or not.
//! - jgl-mouse-x, jgl-mouse-y, jgl-wheel, jgl-mouse-keys: the mouse's messages' point, wheel
//!   delta and keys (`client`, `wheel`, `mouse_keys`), whose parameter names the button whose
//!   press or release the message is.
//! - jgl-hpalette: the global palette's Windows palette (0x10070f44), none or a handle; with
//!   `made`, as the window's palette messages find it after the global palette's set.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::{image_place, GenError, GenResult};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{CopyRule, Hook, KindDecl, Module, Phase};
use civ3_gen_world::cx::Cx;

use crate::win32::{GDI_BASE, SINK_SLOTS, WINDOW};

pub const SIZE: i64 = 0x14c;
const VTABLE_SIZE: i64 = 0x158;
const MODE_LIST_VTABLE: i64 = 0x100685f0;
const MODE_RECORDS_VTABLE: i64 = 0x100685f4;
/// The DEVMODEA that jgl declares (0x94), and the 124 bytes that the HLE writes of one that
/// declares no DEVMODEA's size.
const DEVMODE: usize = 0x94;
const DEVMODE_FILLED: usize = 124;
const DESKTOP_MODE: usize = 0x4;
const SAVED_MODE: usize = 0x98;
const WIDTH: usize = 0x12c;
const HEIGHT: usize = 0x130;
const BITS: usize = 0x134;
const WINDOW_DC: usize = 0x138;
const INSTANCE: usize = 0x140;
const WINDOW_FIELD: usize = 0x144;
const SCREEN: usize = 0x148;
/// What jgl's heap gives a new block's bytes.
const FILL: u8 = 0;
/// The exe's module, which GetModuleHandleA(NULL) gives.
const EXE: i64 = 0x400000;

/// The slots of graphsy's vtable that jgl's own code calls through it, and the copies they hold
/// (registry::CopyRule's names).
const SLOTS: [(i64, &str); 10] = [
    (0x00, "copy:graphsy_delete"),
    (0x58, "copy:graphsy_set_mode"),
    (0x5c, "copy:graphsy_set_mode_refresh"),
    (0x60, "copy:graphsy_keep_mode"),
    (0x64, "copy:graphsy_change_mode"),
    (0x68, "copy:graphsy_modes"),
    (0x128, "copy:graphsy_pump_message"),
    (0x138, "copy:graphsy_pump_char"),
    // The display's bits and IsRGB565, which a surface's create and its constructor and tints
    // ask through the graphsy global (0x10001868, 0x100016dd, 0x100041e5).
    (0xb0, "copy:graphsy_bits"),
    (0xb4, "copy:is_rgb565"),
];
const COPIED: [&str; 10] = [
    "graphsy_delete",
    "graphsy_set_mode",
    "graphsy_set_mode_refresh",
    "graphsy_keep_mode",
    "graphsy_change_mode",
    "graphsy_modes",
    "graphsy_pump_message",
    "graphsy_pump_char",
    "graphsy_bits",
    "is_rgb565",
];

/// The exe's screen surface's slots that graphsy calls, and its jgl surface's that Present calls
/// (jgl::screen_slot, jgl::present_slot).
const SCREEN_SLOTS: [(i64, &str); 2] = [(0x00, "jgl_screen_make"), (0x08, "jgl_screen_release")];
const SURFACE_SLOTS: [(i64, &str); 4] = [
    (0x28, "jgl_surface_hold_dc"),
    (0x2c, "jgl_surface_release_dc"),
    (0xd4, "jgl_surface_bounds"),
    (0xec, "jgl_surface_set_palette"),
];
const SURFACE_VTABLE_SIZE: i64 = 0xf0;
const SURFACE_BOUNDS: usize = 0x54;
/// The jgl surface's size (jgl/graphsy.cpp's surface_size).
const SURFACE_SIZE: i64 = 0x4d4;

const GRAPHSY_GUESTS: &[(&str, Option<i64>)] = &[
    ("jgl_screen_make", None),
    ("jgl_screen_release", None),
    ("jgl_surface_hold_dc", None),
    ("jgl_surface_release_dc", None),
    ("jgl_surface_bounds", None),
    ("jgl_surface_set_palette", None),
];
const SCREEN_GUESTS: &[(&str, Option<i64>)] = &[("jgl_screen_make", None), ("jgl_screen_release", None)];
const SINK_GUESTS: &[(&str, Option<i64>)] = &[
    ("jgl_sink_size", None),
    ("jgl_sink_paint", None),
    ("jgl_sink_hit_test", None),
    ("jgl_sink_key", None),
    ("jgl_sink_character", None),
    ("jgl_sink_mouse_move", None),
    ("jgl_sink_wheel", None),
    ("jgl_sink_left_down", None),
    ("jgl_sink_left_up", None),
    ("jgl_sink_right_down", None),
    ("jgl_sink_right_up", None),
    ("jgl_sink_activate", None),
    ("jgl_sink_timer", None),
    ("jgl_sink_network", None),
];
const HOLDER_GUESTS: &[(&str, Option<i64>)] = &[("jgl_palette_make", None)];
const DELETABLE_GUESTS: &[(&str, Option<i64>)] = &[("jgl_object_delete", None)];

/// The stages of jgl-graphsy (the module's doc).
#[derive(Clone, Copy, PartialEq)]
enum Stage {
    Made,
    InitFailed,
    Initialised,
    ModeSet,
    MovieSaved,
    ModeKept,
    ShutDown,
}
const STAGES: i64 = 7;

fn stages(text: &str) -> &'static [Stage] {
    use Stage::*;
    match text.split_once(':').map_or("", |(_, p)| p) {
        "" => &[Initialised, ModeSet, MovieSaved, ModeKept],
        "made" => &[Made],
        "initialised" => &[Initialised],
        "moded" => &[ModeSet, ModeKept, MovieSaved],
        "switched" => &[MovieSaved],
        "ending" => &[InitFailed, Initialised, ModeSet, MovieSaved, ModeKept],
        "shut" => &[ShutDown, InitFailed],
        p => panic!("no jgl-graphsy stages {p}"),
    }
}

/// The display's sizes of the HLE's modes (platform/src/display.cpp, init) at least WinMain's 1024 by
/// 768, which the stub of EnumDisplaySettingsA lists (win32::SIZES).
const SIZES: [(i64, i64); 6] = [(1024, 768), (1152, 864), (1280, 1024), (1600, 1200), (1920, 1080), (2560, 1440)];
/// WinMain's "Video Mode" sizes.
const CLASSIC: [(i64, i64); 4] = [(1024, 768), (1152, 864), (1280, 1024), (1600, 1200)];
/// The refresh rates that the stub lists (win32::FREQUENCIES), and others an ini file can ask.
const REFRESH: [i64; 8] = [60, 72, 75, 85, 1, 50, 100, 0x7fffffff];

fn d(v: i64) -> [u8; 4] {
    (v as u32).to_le_bytes()
}

fn entry(cx: &Cx, name: &str) -> i64 {
    cx.guests[name].entry()
}

fn pick<T: Copy>(cx: &mut Cx, edge: Option<usize>, values: &[T]) -> T {
    match edge {
        Some(e) => values[e % values.len()],
        None => cx.rng.choice(values),
    }
}

/// A table of the slots' guests, of `size` bytes, its other dwords 0.
fn table(cx: &mut Cx, size: i64, slots: &[(i64, &str)]) -> Result<i64, GenError> {
    let mut data = vec![0u8; size as usize];
    for (offset, name) in slots {
        data[*offset as usize..*offset as usize + 4].copy_from_slice(&d(entry(cx, name)));
    }
    let at = cx.lay.place(cx.rng, size, 4)?;
    cx.st.write(at, &data);
    Ok(at)
}

/// A DEVMODEA record as the HLE's EnumDisplaySettingsA writes it (hle/src/user32.cpp,
/// write_devmode): `size` bytes, zeros but its name, version, size, fields and mode.
fn record(size: usize, bits: i64, width: i64, height: i64, frequency: i64) -> Vec<u8> {
    let mut bytes = vec![0u8; size];
    bytes[..21].copy_from_slice(b"Civ3 Remaster Display");
    bytes[32..34].copy_from_slice(&0x0401u16.to_le_bytes());
    bytes[36..38].copy_from_slice(&(size as u16).to_le_bytes());
    bytes[40..44].copy_from_slice(&d(0x5c0000));
    bytes[104..108].copy_from_slice(&d(bits));
    bytes[108..112].copy_from_slice(&d(width));
    bytes[112..116].copy_from_slice(&d(height));
    bytes[120..124].copy_from_slice(&d(frequency));
    bytes
}

/// The exe's screen surface, with its jgl surface of the size where Init made it.
fn screen(cx: &mut Cx, size: Option<(i64, i64)>) -> Result<i64, GenError> {
    let jgl_at = match size {
        None => 0,
        Some((width, height)) => {
            let vtable = table(cx, SURFACE_VTABLE_SIZE, &SURFACE_SLOTS)?;
            let mut jgl = Sparse::new(SURFACE_SIZE as usize);
            jgl.put_u32(0, vtable);
            for (k, v) in [0, 0, width, height].iter().enumerate() {
                jgl.put_u32(SURFACE_BOUNDS + 4 * k, *v);
            }
            let at = cx.lay.place(cx.rng, SURFACE_SIZE, 4)?;
            cx.st.write_sparse(at, &jgl);
            at
        }
    };
    let vtable = table(cx, 0x0c, &SCREEN_SLOTS)?;
    let at = cx.lay.place(cx.rng, 8, 4)?;
    cx.st.write(at, &[d(vtable), d(jgl_at)].concat());
    Ok(at)
}

/// The screen's size that Init takes: the HLE display's mode, at least 1024 by 768.
fn desktop(cx: &mut Cx) -> (i64, i64) {
    if cx.rng.randrange_to(4) == 0 {
        (cx.rng.randint(1024, 0x2000), cx.rng.randint(768, 0x2000))
    } else {
        cx.rng.choice(&SIZES)
    }
}

/// jgl-graphsy (the module's doc).
fn graphsy(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<i64, GenError> {
    let stage = pick(cx, edge, stages(k.text));
    let mut data = Sparse::new(SIZE as usize);
    data.put(0, &[FILL; SIZE as usize]);
    data.put_u32(0, table(cx, VTABLE_SIZE, &SLOTS)?);
    for at in [WIDTH, HEIGHT, BITS, WINDOW_DC, INSTANCE, WINDOW_FIELD, SCREEN] {
        data.put_u32(at, 0);
    }
    if stage != Stage::Made {
        data.put_u32(INSTANCE, EXE);
    }
    if stage == Stage::InitFailed {
        data.put_u32(SCREEN, screen(cx, None)?);
    }
    if !matches!(stage, Stage::Made | Stage::InitFailed) {
        let (width, height) = desktop(cx);
        let (mut w, mut h, mut bits) = (width, height, 8);
        match stage {
            Stage::ModeSet | Stage::MovieSaved | Stage::ShutDown => {
                (w, h) = cx.rng.choice(&SIZES);
                bits = 16;
                // The desktop's mode that slot 0x64 saved, as the HLE describes the current one.
                data.put(DESKTOP_MODE, &record(DEVMODE_FILLED, 32, width, height, 60));
            }
            Stage::ModeKept => {
                (w, h) = cx.rng.choice(&CLASSIC);
                bits = 16;
            }
            _ => {}
        }
        if stage == Stage::MovieSaved {
            // The game's mode, which a movie's switch saved.
            data.put(SAVED_MODE, &record(DEVMODE_FILLED, bits, w, h, 60));
        }
        data.put_u32(WIDTH, w);
        data.put_u32(HEIGHT, h);
        data.put_u32(BITS, bits);
        data.put_u32(WINDOW_DC, GDI_BASE + 4 * cx.rng.randint(0x10, 0x400));
        if stage != Stage::ShutDown {
            data.put_u32(WINDOW_FIELD, WINDOW);
            data.put_u32(SCREEN, screen(cx, Some((w, h)))?);
        } else {
            data.put_u32(INSTANCE, 0);
        }
    }
    let at = cx.lay.place(cx.rng, SIZE, 4)?;
    cx.st.write_sparse(at, &data);
    Ok(at)
}

/// A growing array as its initialiser leaves it.
fn array(vtable: i64) -> Sparse {
    let mut data = Sparse::new(0x14);
    data.put_u32(0, image_place(vtable));
    for at in [4, 8, 0xc] {
        data.put_u32(at, 0);
    }
    data.put_u32(0x10, 1);
    data
}

/// The display's modes as the HLE lists them (platform/src/display.cpp, init): the classic sizes and
/// the desktop's, each in 16 and 32 bits, at 60 Hz, the desktop's but where it is a classic size.
fn hle_modes(desktop: (i64, i64)) -> Vec<(i64, i64, i64)> {
    let mut out: Vec<(i64, i64, i64)> = Vec::new();
    for (width, height) in [(640, 480), (800, 600), (1024, 768), (1152, 864), (1280, 1024), (1600, 1200), desktop] {
        for bits in [16, 32] {
            if !out.contains(&(width, height, bits)) {
                out.push((width, height, bits));
            }
        }
    }
    out
}

/// The DEVMODEA records' array as slot 0x68's listing leaves it, of the HLE's modes.
fn listed_records(cx: &mut Cx, edge: Option<usize>) -> Result<Sparse, GenError> {
    let desktop = match edge {
        Some(0) => (1024, 768),
        Some(_) => (1920, 1080),
        None => desktop(cx),
    };
    let modes = hle_modes(desktop);
    let count = modes.len() as i64;
    let mut bytes = Vec::with_capacity(modes.len() * DEVMODE);
    for (width, height, bits) in modes {
        bytes.extend(record(DEVMODE, bits, width, height, 60));
    }
    let at = cx.lay.place(cx.rng, bytes.len() as i64, 4)?;
    cx.st.write(at, &bytes);
    let mut data = array(MODE_RECORDS_VTABLE);
    data.put_u32(4, at);
    data.put_u32(8, count);
    data.put_u32(0xc, count);
    Ok(data)
}

/// The messages the window procedure (0x1003c730) handles apart, and a few it leaves to Windows
/// (WM_DESTROY, WM_DEADCHAR, WM_MBUTTONDOWN).
const MESSAGES: [i64; 26] = [
    0x0005, 0x0006, 0x000f, 0x004a, 0x0084, 0x0100, 0x0101, 0x0102, 0x0104, 0x0105, 0x0112, 0x0200, 0x0201, 0x0202,
    0x0203, 0x0204, 0x0205, 0x0206, 0x020a, 0x0218, 0x030f, 0x0311, 0x0401, 0x0002, 0x0103, 0x0207,
];

/// The keys' edges: the keypad's first and last, the keys beside them, Enter and A.
const KEY_EDGES: [i64; 6] = [0x60, 0x6f, 0x5f, 0x70, 0x0d, 0x41];

/// Another window's handle.
fn other_window(cx: &mut Cx) -> i64 {
    WINDOW + 4 * cx.rng.randint(1, 0x400)
}

/// A point of the window's client area: Windows gives the mouse's messages one (the window takes
/// no capture), and the HLE the screen's point clamped to the display's mode (hle/src/user32.cpp,
/// on_button and on_motion; display.cpp, window_to_screen), less the window's place, which is the
/// screen's top left.
fn client(cx: &mut Cx) -> (i64, i64) {
    let (width, height) = if cx.rng.randrange_to(4) == 0 { (0x2000, 0x2000) } else { cx.rng.choice(&SIZES) };
    (cx.rng.randrange_to(width), cx.rng.randrange_to(height))
}

fn client_point(cx: &mut Cx) -> i64 {
    let (x, y) = client(cx);
    y << 16 | x
}

/// A point's lparam: its x in the low word, its y in the high one, each signed.
fn point(cx: &mut Cx) -> i64 {
    let (x, y) = match cx.rng.randrange_to(4) {
        0 => (cx.rng.randint(-0x8000, 0x7fff), cx.rng.randint(-0x8000, 0x7fff)),
        _ => (cx.rng.randint(-8, 2568), cx.rng.randint(-8, 1448)),
    };
    (y & 0xffff) << 16 | (x & 0xffff)
}

/// A key's lparam: its repeat count, scan code, whether it is extended, the context, whether it
/// was down and whether it is now released.
fn key_data(cx: &mut Cx, up: bool) -> i64 {
    let repeat = if cx.rng.randrange_to(4) == 0 { cx.rng.randint(2, 0xffff) } else { 1 };
    let scan = cx.rng.randint(1, 0x7f);
    let extended = cx.rng.randrange_to(2);
    let context = cx.rng.randrange_to(2);
    let previous = if up { 1 } else { cx.rng.randrange_to(2) };
    repeat | scan << 16 | extended << 24 | context << 29 | previous << 30 | i64::from(up) << 31
}

/// The wparam and lparam that Windows gives with the message (its documentation's), and the
/// engine's own timers' (WM_USER + 1: the timer's id).
fn params(cx: &mut Cx, message: i64) -> (i64, i64) {
    match message {
        0x0005 => (cx.rng.randint(0, 4), cx.rng.randint(0, 0xffff) << 16 | cx.rng.randint(0, 0xffff)),
        0x0006 => {
            let other = if cx.rng.randrange_to(2) == 0 { 0 } else { other_window(cx) };
            (cx.rng.randint(0, 1) << 16 | cx.rng.randint(0, 2), other)
        }
        0x004a => {
            let data = cx.lay.place(cx.rng, 12, 4).unwrap_or(0);
            (other_window(cx), data)
        }
        0x0084 => (0, point(cx)),
        0x0100 | 0x0104 => {
            let pad = cx.rng.randrange_to(3) == 0;
            (if pad { cx.rng.randint(0x60, 0x6f) } else { cx.rng.randint(1, 0xfe) }, key_data(cx, false))
        }
        0x0101 | 0x0105 => (cx.rng.randint(1, 0xfe), key_data(cx, true)),
        0x0102 | 0x0103 => (cx.rng.randint(0, 0xff), key_data(cx, false)),
        0x0112 => {
            let command = cx.rng.choice(&[0xf140, 0xf170, 0xf020, 0xf030, 0xf060, 0xf100, 0xf120, 0xf010]);
            (command, if cx.rng.randrange_to(2) == 0 { 0 } else { point(cx) })
        }
        0x0200..=0x0207 => (cx.rng.getrandbits(7), client_point(cx)),
        0x020a => {
            let delta = wheel(cx, None);
            ((delta & 0xffff) << 16 | cx.rng.getrandbits(7), client_point(cx))
        }
        0x0218 => (cx.rng.choice(&[0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0xa, 0x12, 0x8013]), 0),
        0x0311 => (if cx.rng.randrange_to(2) == 0 { WINDOW } else { other_window(cx) }, 0),
        0x0401 => (cx.rng.randint(1, 0x40), 0),
        _ => (0, 0),
    }
}

/// A wheel's delta: Windows' signed word, the HLE's notches of 120 (on_wheel).
fn wheel(cx: &mut Cx, edge: Option<usize>) -> i64 {
    match edge {
        Some(e) => [120, -120, 240, -360, 1, -1, 0x7fff, -0x8000][e],
        None if cx.rng.randrange_to(4) == 0 => cx.rng.randint(-0x8000, 0x7fff),
        None => 120 * cx.rng.choice(&[1, -1, 2, -2, 3, -3]),
    }
}

/// The mouse's keys of a message (MK_LBUTTON, MK_RBUTTON, MK_SHIFT, MK_CONTROL, MK_MBUTTON,
/// MK_XBUTTON1 and MK_XBUTTON2: the HLE's key_mask gives the first five): a button's own bit is
/// set at its press and clear at its release.
fn mouse_keys(cx: &mut Cx, k: &Kind) -> i64 {
    let keys = cx.rng.getrandbits(7);
    match k.text.split_once(':').map_or("", |(_, p)| p) {
        "" => keys,
        "left-down" => keys | 1,
        "left-up" => keys & !1,
        "right-down" => keys | 2,
        "right-up" => keys & !2,
        p => panic!("no jgl-mouse-keys of {p}"),
    }
}

/// The hook: the window procedure's wparam and lparam of its message; WinMain's height of its
/// width, mostly a size the display lists; slot 0x64's index into the listed records.
fn hook(p: &mut Phase) -> GenResult {
    let at = |p: &Phase, base: &str| p.args.iter().position(|(_, k)| k.base == base);
    if let (Some(m), Some(w), Some(l)) = (at(p, "jgl-message"), at(p, "jgl-wparam"), at(p, "jgl-lparam")) {
        let (wparam, lparam) = params(p.cx, p.vals[m].int());
        p.vals[w] = Val::Int(wparam & 0xffffffff);
        p.vals[l] = Val::Int(lparam & 0xffffffff);
    }
    if let (Some(w), Some(h)) = (at(p, "jgl-mode-width"), at(p, "jgl-mode-height")) {
        if p.cx.rng.randrange_to(4) != 0 {
            let (x, y) = p.cx.rng.choice(&SIZES);
            p.vals[w] = Val::Int(x);
            p.vals[h] = Val::Int(y);
        }
    }
    if let (Some(w), Some(h)) = (at(p, "jgl-classic-width"), at(p, "jgl-classic-height")) {
        let (x, y) = if p.edge { CLASSIC[p.index.rem_euclid(CLASSIC.len() as i64) as usize] } else { p.cx.rng.choice(&CLASSIC) };
        p.vals[w] = Val::Int(x);
        p.vals[h] = Val::Int(y);
    }
    if let (Some(i), Some(r)) = (at(p, "jgl-mode-index"), at(p, "jgl-display-records-listed")) {
        // The 16-bit modes of at least 1024 by 768, which WinMain asks slots 0x58 and 0x5c for:
        // the HLE's list's 4, 6, 8 and 10, and 12 for a desktop of its own size.
        let Val::Bytes(records) = &p.vals[r] else { unreachable!("the listed records are a global's bytes") };
        let count = records.get_u32(8);
        let wanted: Vec<i64> = (4..count).step_by(2).collect();
        p.vals[i] = Val::Int(if p.edge { wanted[p.index.rem_euclid(wanted.len() as i64) as usize] } else { p.cx.rng.choice(&wanted) });
    }
    Ok(())
}

fn hooked(_: &str, bases: &[&'static str]) -> bool {
    bases.iter().any(|b| matches!(*b, "jgl-message" | "jgl-mode-width" | "jgl-classic-width" | "jgl-mode-index"))
}

/// jgl-present-rect: a RECT of the screen's coordinates, empty or past its edges at times.
fn present_rect(cx: &mut Cx) -> Result<i64, GenError> {
    let side = |cx: &mut Cx, hi: i64| {
        let a = cx.rng.randint(-2, hi + 2);
        let b = cx.rng.randint(-2, hi + 2);
        if cx.rng.randrange_to(8) == 0 { (a.max(b), a.min(b)) } else { (a.min(b), a.max(b)) }
    };
    let (left, right) = side(cx, 2560);
    let (top, bottom) = side(cx, 1440);
    let at = cx.lay.place(cx.rng, 16, 4)?;
    cx.st.write(at, &[d(left), d(top), d(right), d(bottom)].concat());
    Ok(at)
}

/// An exe palette, with its jgl palette made or not.
fn holder(cx: &mut Cx, made: bool) -> Result<i64, GenError> {
    let vtable = table(cx, 8, &[(0, "jgl_palette_make")])?;
    let palette = if made { cx.lay.place(cx.rng, crate::palette::SIZE, 4)? } else { 0 };
    let at = cx.lay.place(cx.rng, 0x58, 4)?;
    cx.st.write(at, &[d(vtable), d(palette)].concat());
    Ok(at)
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    Ok(match k.base {
        "jgl-graphsy" => Val::Int(graphsy(cx, k, edge)?),
        "jgl-graphsy-memory" | "jgl-graphsy-member" => {
            let at = cx.lay.place(cx.rng, SIZE, 4)?;
            cx.st.write(at, &[FILL; SIZE as usize]);
            Val::Int(if k.base == "jgl-graphsy-member" { at + 4 } else { at })
        }
        "jgl-screen" => Val::Int(screen(cx, None)?),
        "jgl-event-sink" => {
            let mut slots: Vec<(i64, &str)> = SINK_SLOTS.iter().map(|(o, n, _)| (*o, *n)).collect();
            slots.push((0x08, "jgl_sink_hit_test"));
            let vtable = table(cx, 0x38, &slots)?;
            let at = cx.lay.place(cx.rng, 4, 4)?;
            cx.st.write(at, &d(vtable));
            Val::Int(at)
        }
        "jgl-window" => Val::Int(WINDOW),
        "jgl-changer" => Val::Int(if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(2) == 0 { WINDOW } else { other_window(cx) }),
        "jgl-activated" => Val::Int(if edge == Some(0) || edge.is_none() && cx.rng.randrange_to(2) == 0 { 0 } else { other_window(cx) }),
        "jgl-virtual-key" => Val::Int(match edge {
            Some(e) => KEY_EDGES[e],
            None if cx.rng.randrange_to(3) == 0 => cx.rng.randint(0x60, 0x6f),
            None => cx.rng.randint(1, 254),
        }),
        "jgl-message" => Val::Int(pick(cx, edge, &MESSAGES)),
        // The hook's.
        "jgl-wparam" | "jgl-lparam" | "jgl-mode-index" | "jgl-classic-width" | "jgl-classic-height" => Val::Int(0),
        "jgl-palette-holder" => {
            let made = edge != Some(0) && cx.rng.randrange_to(4) != 0;
            Val::Int(holder(cx, made)?)
        }
        "jgl-palette-holder-made" => Val::Int(holder(cx, true)?),
        // Slot 0x68's appends copy into the block operator new gives unchecked (0x1003b64e,
        // 0x1003b66b, 0x1003b749): it crashes where jgl's heap has no room, which the game's
        // states never come near, so the allocations hold.
        "jgl-display-modes" | "jgl-display-records" => {
            cx.ctx.allocations_hold = true;
            Val::Bytes(array(if k.base == "jgl-display-modes" { MODE_LIST_VTABLE } else { MODE_RECORDS_VTABLE }))
        }
        "jgl-display-records-listed" => Val::Bytes(listed_records(cx, edge)?),
        "jgl-mode-width" => Val::Int(pick(cx, edge, &[1024, 0x2000, 1025, 4096])),
        "jgl-mode-height" => Val::Int(pick(cx, edge, &[768, 0x2000, 769, 2160])),
        "jgl-refresh" => Val::Int(pick(cx, edge, &REFRESH)),
        "jgl-dc" => Val::Int(match edge {
            Some(0) => 0,
            Some(_) => GDI_BASE + 0x40,
            None if cx.rng.randrange_to(4) == 0 => 0,
            None => GDI_BASE + 4 * cx.rng.randint(0x10, 0x400),
        }),
        "jgl-deletable" => {
            let vtable = table(cx, 4, &[(0, "jgl_object_delete")])?;
            let at = cx.lay.place(cx.rng, 8, 4)?;
            cx.st.write(at, &d(vtable));
            Val::Int(at)
        }
        "jgl-present-rect" => Val::Int(present_rect(cx)?),
        "jgl-mouse-x" | "jgl-mouse-y" => {
            let (x, y) = client(cx);
            Val::Int(if k.base == "jgl-mouse-x" { x } else { y })
        }
        "jgl-wheel" => Val::Int(wheel(cx, edge) & 0xffffffff),
        "jgl-mouse-keys" => Val::Int(mouse_keys(cx, k)),
        // A Windows palette: none, or one of the HLE's GDI handles (new_object), after its stock
        // objects; with `made`, one.
        "jgl-hpalette" => Val::Int(if !k.text.ends_with(":made") && (edge == Some(0) || edge.is_none() && cx.rng.randrange_to(4) == 0) {
            0
        } else {
            GDI_BASE + 4 * cx.rng.randint(4, 0x400)
        }),
        other => unreachable!("no jgl graphsy kind {other}"),
    })
}

pub fn module() -> Module {
    Module {
        name: "jgl_graphsy",
        slot: Some("jgl"),
        kinds: vec![
            KindDecl::new("jgl-graphsy", STAGES).param().guests(GRAPHSY_GUESTS),
            KindDecl::new("jgl-graphsy-memory", 1),
            KindDecl::new("jgl-graphsy-member", 1),
            KindDecl::new("jgl-screen", 1).guests(SCREEN_GUESTS),
            KindDecl::new("jgl-event-sink", 1).guests(SINK_GUESTS),
            KindDecl::new("jgl-window", 1),
            KindDecl::new("jgl-changer", 2),
            KindDecl::new("jgl-activated", 2),
            KindDecl::new("jgl-virtual-key", KEY_EDGES.len() as i64),
            KindDecl::new("jgl-message", MESSAGES.len() as i64),
            KindDecl::new("jgl-wparam", 1),
            KindDecl::new("jgl-lparam", 1),
            KindDecl::new("jgl-palette-holder", 2).guests(HOLDER_GUESTS),
            KindDecl::new("jgl-palette-holder-made", 1).guests(HOLDER_GUESTS),
            KindDecl::new("jgl-display-modes", 1),
            KindDecl::new("jgl-display-records", 1),
            KindDecl::new("jgl-display-records-listed", 2),
            KindDecl::new("jgl-mode-index", 1),
            KindDecl::new("jgl-mode-width", 4),
            KindDecl::new("jgl-mode-height", 4),
            KindDecl::new("jgl-classic-width", CLASSIC.len() as i64),
            KindDecl::new("jgl-classic-height", 1),
            KindDecl::new("jgl-refresh", REFRESH.len() as i64),
            KindDecl::new("jgl-dc", 2),
            KindDecl::new("jgl-deletable", 1).guests(DELETABLE_GUESTS),
            KindDecl::new("jgl-present-rect", 1),
            KindDecl::new("jgl-mouse-x", 1),
            KindDecl::new("jgl-mouse-y", 1),
            KindDecl::new("jgl-wheel", 8),
            KindDecl::new("jgl-mouse-keys", 1).param(),
            KindDecl::new("jgl-hpalette", 2).param(),
        ],
        value: Some(value),
        hooks: vec![Hook { slot: "jgl", when: hooked, run: hook }],
        copies: vec![CopyRule { slot: "jgl_graphsy", names: &COPIED, bases: &["jgl-graphsy"] }],
        stubs: Some(crate::win32::contribution),
        ..Module::default()
    }
}
