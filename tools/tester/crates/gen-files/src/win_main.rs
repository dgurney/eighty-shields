//! WinMain (civ3/game/win_main.cpp) and what it sets up: the command line it reads, the
//! preferences' keys it reads, jgl's object, and the units' art.
//!
//! - win-command-args: the command line (GetCommandLineA's stub answers it, from
//!   marks::win_main), with a network game's switches or none, and the part after the program's
//!   name, which the C runtime passes and WinMain does not read; win-command-line, the command line
//!   alone, for a global whose value is the loader's 0;
//! - win-prefs:<keys>: the keys of the preferences that WinMain (`main`) or the AI's flavours'
//!   reader (`flavors`) reads, each with a value now and then, in the INI file's table (the stdio
//!   world's profile, whose entries they take): a global's kind whose global the function
//!   writes before it reads it (its value 0, the loader's: the instance's lock, the flavours'
//!   relation type);
//! - win-jgl: jgl's object, with the slots WinMain calls;
//! - win-dim-jgl: jgl's object whose IsRGB565 (slot 0xb4) the dimmed tables ask, which answers 0
//!   (jgl_is_rgb565: every jgl surface is RGB555, jgl/include/jgl/surface.h, SurfaceFormat);
//! - win-unit-art, win-screen-rect: the units' art at its global, and the screen's rectangle;
//! - win-art-list: the units' art's lists before WinMain makes them: none, as the loader leaves
//!   them (its only caller runs once, at the start), and allocations that hold (the lists'
//!   pushes write through them unchecked);
//! - loader-zeros:<global>:<size>: a global's bytes as the loader leaves them, zeros, as the
//!   C runtime's static constructors find them; static-object:<global>:<size>, the same, and the
//!   global's address (ecx), for the constructor of a class that only that global is of.

use crate::{d, ljust};
use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::{Placed, Where};
use civ3_gen_checks::ranges;
use civ3_gen_core::registry::{KindDecl, Loop, Module};
use civ3_gen_stubs::files_stubs::{FS_PROFILE, NPROFILE, PROFILE_ENTRY, PROFILE_KEY, PROFILE_VALUE};
use civ3_gen_stubs::marks::win_main::COMMAND_LINE;
use civ3_gen_world::cx::Cx;

// The command lines: the platform's (the program alone), and a network game's switches as a
// launcher or a user gives them, with a value carried over where a '+' follows a switch's name.
const LINES: [&[u8]; 8] = [
    b"\"C:\\Civ3\\Conquests\\Civ3Conquests.exe\"",
    b"\"C:\\Civ3\\Conquests\\Civ3Conquests.exe\" +host",
    b"Civ3Conquests.exe +connect 192.168.1.20 +name Bob",
    b"Civ3Conquests.exe +name \"Anne Bonny\" +room \"Lobby 2\" +type 3",
    b"Civ3Conquests.exe +type 12 +name Zed+host",
    b"Civ3Conquests.exe +name Ann +room+type 7",
    b"Civ3Conquests.exe +connect \"10.0.0.1\"",
    b"Civ3Conquests.exe +unknown x +name \"\"",
];

// The keys and the values they are given.
const MAIN_KEYS: [(&[u8], &[&[u8]]); 9] = [
    (b"Video Mode", &[b"0", b"1024", b"1152", b"1280", b"1600", b"800", b"1919"]),
    (b"KeepRes", &[b"0", b"1"]),
    (b"QuickStart", &[b"0", b"1"]),
    (b"NoSound", &[b"0", b"1"]),
    (b"Refresh", &[b"0", b"60", b"85"]),
    (b"Yumbo", &[b"0", b"907", b"906"]),
    (b"NoForceFeedback", &[b"0", b"1"]),
    (b"NoAIPatrol", &[b"0", b"1"]),
    (b"Voice Quality", &[b"0", b"1", b"2"]),
];
const FLAVOR_KEYS: [(&[u8], &[&[u8]]); 3] = [
    (b"FlavorRelationType", &[b"-1", b"0", b"2", b"4", b"5", b"9"]),
    (b"FlavorRelationPortion", &[b"0", b"90", b"100", b"37", b"-5"]),
    (b"FlavorTechBasePortion", &[b"0", b"30", b"100", b"7"]),
];

// The dates' calendar (prefs_read_fdt, civ3/game/scenario_load.cpp): its four numbers and
// others.
const FDT_KEYS: [(&[u8], &[&[u8]]); 1] = [(b"FDTPrefs", &[b"3152", b"7594", b"3", b"9461", b"0", b"12", b"-1"])];

// jgl's slots that WinMain calls (win_main.cpp's JglSlot), and their callbacks.
const JGL_SLOTS: [(i64, &str); 7] = [
    (0x10, "thiscall0"),
    (0x20, "jgl_hwnd"),
    (0x24, "jgl_instance"),
    (0x58, "jgl_set_mode3"),
    (0x5c, "jgl_set_mode5"),
    (0x60, "jgl_set_mode4"),
    (0xb4, "jgl_is_rgb565"),
];
const UNIT_ART_SIZE: i64 = 0x8c;
const SIZES: [(i64, i64); 4] = [(1024, 768), (1152, 864), (1280, 1024), (1600, 1200)];
const REMARK_LINES: [&[u8]; 8] = [
    b"",
    b"Civ3Conquests.exe /X /Ra /R9",
    b"/R0",
    b"/R2 ",
    b"/R1x",
    b"/R2:MAIN /R3:network",
    b"/R1:MA /R2:nope",
    b"/R3:net /R1:",
];

struct RemarkGroups {
    main: i64,
    net: i64,
}

struct RemarkEnabled {
    hi: i64,
}

struct RemarkAdd {
    index: i64,
}

struct RemarkCall {
    level: i64,
    format: i64,
    arg0: i64,
    arg1: i64,
}

// Correlated (lo, hi) pairs produced by remark_parse_command_line (0x0058a940):
// global /R<0-3> sets both words to level * 0x55555555; named /R<0-3>:MAIN and
// /R<0-3>:NetWork modify only bits 0..4 of the low word.
const REMARK_ENABLED_PAIRS: [(i64, i64); 8] = [
    (0x0000_0000, 0x0000_0000),
    (0x0000_0001, 0x0000_0000),
    (0x0000_000c, 0x0000_0000),
    (0x0000_000e, 0x0000_0000),
    (0x5555_5555, 0x5555_5555),
    (0x5555_555c, 0x5555_5555),
    (0xaaaa_aaaa, 0xaaaa_aaaa),
    (0xffff_ffff, 0xffff_ffff),
];

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> Result<Val, GenError> {
    let param = k.text.split_once(':').map_or("", |p| p.1);
    Ok(Val::Int(match k.base {
        "win-command-line" => {
            // The command line alone, for a global the function writes before anything
            // reads it, whose value is the loader's 0.
            let line = match edge {
                Some(e) => LINES[e],
                None => cx.rng.choice(&LINES),
            };
            let a = crate::string(cx.rng, cx.lay, cx.st, line)?;
            cx.st.write32(COMMAND_LINE, a);
            0
        }
        "win-command-args" => {
            let line = match edge {
                Some(e) => LINES[e],
                None => cx.rng.choice(&LINES),
            };
            let a = crate::string(cx.rng, cx.lay, cx.st, line)?;
            cx.st.write32(COMMAND_LINE, a);
            // After the program's name, as the C runtime's start-up passes it.
            let name_end = if line[0] == b'"' {
                line[1..].iter().position(|c| *c == b'"').map_or(line.len(), |p| p + 2)
            } else {
                line.iter().position(|c| *c == b' ').unwrap_or(line.len())
            };
            let skip = line[name_end..].iter().take_while(|c| **c == b' ').count();
            a + (name_end + skip) as i64
        }
        "win-prefs" => {
            let keys: &[(&[u8], &[&[u8]])] = match param {
                "flavors" => &FLAVOR_KEYS,
                "fdt" => &FDT_KEYS,
                _ => &MAIN_KEYS,
            };
            let w = cx.world.as_deref_mut().expect("the preferences' kind has the stdio world");
            let fs = w.fs;
            let picked = cx.rng.sample_indices(keys.len(), (NPROFILE as usize).min(keys.len()));
            for (slot, i) in picked.into_iter().enumerate() {
                let at = fs + FS_PROFILE + slot as i64 * PROFILE_ENTRY;
                let (key, values) = keys[i];
                if edge.is_none() && cx.rng.random() < 0.2 {
                    continue;
                }
                let v = cx.rng.choice(values);
                cx.st.write(at, &ljust(key, PROFILE_KEY));
                cx.st.write(at + PROFILE_KEY, &ljust(v, PROFILE_VALUE));
            }
            0
        }
        "win-jgl" | "win-dim-jgl" => {
            let slots: &[(i64, &str)] = if k.base == "win-jgl" { &JGL_SLOTS } else { &[(0xb4, "jgl_is_rgb565")] };
            let size = slots.iter().map(|s| s.0).max().unwrap() + 4;
            let vtable = cx.lay.place(cx.rng, size, 0)?;
            for (slot, name) in slots {
                cx.st.write32(vtable + slot, cx.guests[*name].entry());
            }
            // The tables' allocation, which the game writes through unchecked.
            cx.ctx.allocations_hold = true;
            let jgl = cx.lay.place(cx.rng, 4, 0)?;
            cx.st.write(jgl, &d(vtable));
            jgl
        }
        "win-unit-art" => {
            let art = cx.places["unit_art"];
            cx.st.write_zeros(art, UNIT_ART_SIZE);
            art
        }
        "win-screen-rect" => {
            let (w, h) = match edge {
                Some(e) => SIZES[e],
                None => cx.rng.choice(&SIZES),
            };
            let a = cx.lay.place(cx.rng, 16, 0)?;
            cx.st.write(a, &[d(0), d(0), d(w), d(h)].concat());
            a
        }
        "win-art-list" => {
            cx.ctx.allocations_hold = true;
            0
        }
        "loader-zeros" | "static-object" => {
            // A global as the loader leaves it, which a static constructor finds: the C
            // runtime's table runs each of them once, before WinMain and anything else
            // writes it. The global's first dword is loader-zeros' 0.
            let (name, size) = param.split_once(':').expect("loader-zeros:<global>:<size>");
            let size = i64::from_str_radix(size.trim_start_matches("0x"), 16).expect("loader-zeros' size in hex");
            let at = cx.places[name];
            cx.st.write_zeros(at, size);
            ranges::reached(cx.st, Where::Address(at), Placed("static-on-loader-zeros"), size);
            ranges::reached(cx.st, Where::Name(format!("g:{name}")), Placed("static-on-loader-zeros"), 4);
            if k.base == "static-object" { at } else { 0 }
        }
        "remark-command-line" => {
            let line = match edge {
                Some(e) => REMARK_LINES[e],
                None => cx.rng.choice(&REMARK_LINES),
            };
            crate::string(cx.rng, cx.lay, cx.st, line)?
        }
        "remark-groups" => {
            // Image initializes remark_group_count (0x0072d6c4) to 1 with "MAIN" in slot 0;
            // static constructor mp_layer_log_initialize (0x00499810, before remark_groups_initialize
            // at 0x0058a870) registers "NetWork" (0x0058aaf4..0x0058aafc) before any call to
            // remark_parse_command_line, remark, or remark_print, so count is always 2.
            let main = crate::string(cx.rng, cx.lay, cx.st, b"MAIN")?;
            let net = crate::string(cx.rng, cx.lay, cx.st, b"NetWork")?;
            let names = cx.places["remark_group_names"];
            cx.st.write32(names, main);
            cx.st.write32(names + 4, net);
            cx.st.write32(cx.places["remark_group_main"], main);
            cx.ctx.set(RemarkGroups { main, net });
            2
        }
        "remark-add-format" => {
            // Both reachable callers of remark (0x0058a8df, 0x0058ab44) pass str_adding_remark_group (0x0072d754).
            cx.places["str_adding_remark_group"]
        }
        "remark-add-index" => {
            // remark_groups_initialize passes (0, MAIN); remark_group_add passes (1, NetWork).
            let index = match edge {
                Some(0) => 0,
                Some(_) => 1,
                None => cx.rng.choice(&[0, 1]),
            };
            cx.ctx.set(RemarkAdd { index });
            index
        }
        "remark-add-name" => {
            let g = cx.ctx.get::<RemarkGroups>().expect("remark-add-name needs remark-groups");
            let idx = cx.ctx.get::<RemarkAdd>().expect("remark-add-name needs remark-add-index").index;
            if idx == 0 { g.main } else { g.net }
        }
        "remark-call-group" => {
            // Caller-correlated (group, level, format, arg0, arg1) tuples for remark_print:
            //   0, 1: remark (0x0058a92b) from remark_groups_initialize / remark_group_add
            //   2:    mp_layer_remark (0x0049b323 -> 0x0049992b) null-format level-3 query
            //   3, 4: mp_layer_remark formatted logs at levels 1, 2, 3 (0x0049b125, 0x0049b3b7)
            let g = cx.ctx.get::<RemarkGroups>().expect("remark-call-group needs remark-groups");
            let (main, net) = (g.main, g.net);
            let which = match edge {
                Some(e) => e,
                None => cx.rng.randrange_to(5) as usize,
            };
            let (group, call) = match which {
                0 => (main, RemarkCall { level: 1, format: cx.places["str_adding_remark_group"], arg0: 0, arg1: main }),
                1 => (main, RemarkCall { level: 1, format: cx.places["str_adding_remark_group"], arg0: 1, arg1: net }),
                2 => (net, RemarkCall { level: 3, format: 0, arg0: 0, arg1: 0 }),
                3 => {
                    let fmt = crate::string(cx.rng, cx.lay, cx.st, b"MessageQ.size() = %d")?;
                    (net, RemarkCall { level: 1, format: fmt, arg0: cx.rng.randrange_to(16), arg1: 0 })
                }
                _ => {
                    let fmt = crate::string(cx.rng, cx.lay, cx.st, b"NetQ: %d/%d")?;
                    let level = cx.rng.choice(&[2, 3]);
                    (net, RemarkCall { level, format: fmt, arg0: cx.rng.randrange_to(16), arg1: cx.rng.randrange_to(16) })
                }
            };
            cx.ctx.set(call);
            group
        }
        "remark-call-level" => cx.ctx.get::<RemarkCall>().expect("remark-call-level needs remark-call-group").level,
        "remark-call-format" => cx.ctx.get::<RemarkCall>().expect("remark-call-format needs remark-call-group").format,
        "remark-call-arg0" => cx.ctx.get::<RemarkCall>().expect("remark-call-arg0 needs remark-call-group").arg0,
        "remark-call-arg1" => cx.ctx.get::<RemarkCall>().expect("remark-call-arg1 needs remark-call-group").arg1,
        "remark-enabled-lo" => {
            let (lo, hi) = match edge {
                Some(e) => REMARK_ENABLED_PAIRS[e],
                None => *cx.rng.choice_ref(&REMARK_ENABLED_PAIRS),
            };
            cx.ctx.set(RemarkEnabled { hi });
            lo
        }
        "remark-enabled-hi" => cx.ctx.get::<RemarkEnabled>().expect("remark-enabled-hi needs remark-enabled-lo").hi,
        _ => unreachable!("{}", k.base),
    }))
}

pub fn module() -> Module {
    Module {
        name: "win_main",
        kinds: vec![
            KindDecl::new("win-command-args", LINES.len() as i64),
            KindDecl::new("win-command-line", LINES.len() as i64),
            KindDecl::new("win-prefs", 1).param().files(),
            KindDecl::new("win-jgl", 1).guests(&[
                ("thiscall0", None),
                ("jgl_hwnd", None),
                ("jgl_instance", None),
                ("jgl_set_mode3", None),
                ("jgl_set_mode5", None),
                ("jgl_set_mode4", None),
                ("jgl_is_rgb565", None),
            ]),
            KindDecl::new("win-dim-jgl", 1).guests(&[("jgl_is_rgb565", None)]).wide(),
            KindDecl::new("win-unit-art", 1),
            KindDecl::new("win-screen-rect", SIZES.len() as i64),
            KindDecl::new("win-art-list", 1),
            KindDecl::new("loader-zeros", 1).param(),
            KindDecl::new("static-object", 1).param(),
            KindDecl::new("remark-command-line", REMARK_LINES.len() as i64),
            KindDecl::new("remark-groups", 1),
            KindDecl::new("remark-add-format", 1),
            KindDecl::new("remark-add-index", 2),
            KindDecl::new("remark-add-name", 1),
            KindDecl::new("remark-call-group", 5),
            KindDecl::new("remark-call-level", 1),
            KindDecl::new("remark-call-format", 1),
            KindDecl::new("remark-call-arg0", 1),
            KindDecl::new("remark-call-arg1", 1),
            KindDecl::new("remark-enabled-lo", REMARK_ENABLED_PAIRS.len() as i64),
            KindDecl::new("remark-enabled-hi", 1),
        ],
        looping: Some(Loop::First(&["remark-groups", "remark-enabled-lo"])),
        value: Some(value),
        ..Module::default()
    }
}
