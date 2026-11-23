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
            let main = crate::string(cx.rng, cx.lay, cx.st, b"MAIN")?;
            let net = crate::string(cx.rng, cx.lay, cx.st, b"NetWork")?;
            let names = cx.places["remark_group_names"];
            let n = match edge {
                Some(e) => e as i64,
                None => cx.rng.choice(&[0, 1, 2]),
            };
            if n >= 1 {
                cx.st.write32(names, main);
            }
            if n >= 2 {
                cx.st.write32(names + 4, net);
            }
            cx.st.write32(cx.places["remark_group_main"], main);
            cx.ctx.set(RemarkGroups { main, net });
            n
        }
        "remark-group" => {
            let (main, net) = cx.ctx.get::<RemarkGroups>().map_or((0, 0), |g| (g.main, g.net));
            let other = crate::string(cx.rng, cx.lay, cx.st, b"Other")?;
            match edge {
                Some(0) => main,
                Some(1) => net,
                Some(_) => other,
                None => cx.rng.choice(&[main, net, other]),
            }
        }
        "remark-enabled-lo" => match edge {
            Some(0) => 0,
            Some(1) => 0x5555_5555,
            Some(_) => 0x0e,
            None => cx.rng.choice(&[0, 0x5555_5555, 0x0e]),
        },
        "remark-enabled-hi" => match edge {
            Some(0) => 0,
            Some(_) => 0x5555_5555,
            None => cx.rng.choice(&[0, 0x5555_5555]),
        },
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
            KindDecl::new("remark-groups", 3),
            KindDecl::new("remark-group", 3),
            KindDecl::new("remark-enabled-lo", 3),
            KindDecl::new("remark-enabled-hi", 2),
        ],
        looping: Some(Loop::First(&["remark-groups"])),
        value: Some(value),
        ..Module::default()
    }
}
