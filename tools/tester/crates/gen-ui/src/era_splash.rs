//! The splash of a new era (civ3/ui/era_splash.cpp).
//!
//! - era-splash: the global era_splash as its showing leaves it: its vtable (close, 8; run, 0x110;
//!   end, 0x114; refresh, 0x124), its surface (0x274), its two pictures (0x574 and 0x578), each a
//!   sprite or none, its text, the era, the times of its opening and of the fade's last step, whether
//!   the fade ended, the era's picture's share (alpha, 1 down in sixteenths), its choices (a radio
//!   list at 0x694) and its buttons (0xd30 and 0x1404); and for the functions that take a choice or
//!   show it, the screen player's world (a phase player's, city_turn::phase_world).
//! - era-splash-surface: the same splash's surface part (0x274), where its slot 0xc is called.
//! - era-splash-choice: the choice its callback is called with: the science advisor (0) or not (1).

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_checks::real_biq;
use civ3_gen_stubs::marks::interface_art::{RESOLVE_MAGIC, RESOLVE_MARK, RESOLVE_NAME, RESOLVE_PATH};
use civ3_gen_units::place_sparse;
use civ3_gen_cities::city_turn::{phase_world, PHASE_GUESTS};
use civ3_gen_controls::engine_check_box::{box_guests, make_at, RADIO_BASE, RADIO_FORM, RADIO_SIZE};
use civ3_gen_controls::engine_choice_draw::surface_bytes;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_world::cx::Cx;

use crate::front_end::picture;
use crate::governor::popup_frame_art;
use crate::interface_art::text_file;

// era_splash.h's fields.
const SURFACE: usize = 0x274;
const NEXT_PICTURE: usize = 0x574;
const PICTURE: usize = 0x578;
const TEXT: usize = 0x57C;
const ERA: usize = 0x680;
const LAST_STEP: usize = 0x684;
const OPENED: usize = 0x688;
const FADED: usize = 0x68C;
const ALPHA: usize = 0x690;
const CHOICES: i64 = 0x694;
const BUTTONS: [usize; 2] = [0xD30, 0x1404];
const SIZE: usize = 0x1404 + 0x6D4;
// An ERAS record (biq/era.h) and its Civilopedia entry.
const ERA_SIZE: usize = 0x10C;
const ERA_ENTRY: usize = 0x44;
// The one file of the icons and the script, a name the tester's file system has.
const ICONS_PATH: &[u8] = b"t\\icons.txt";

/// The functions that take a choice or show the splash, which read the screen player's world.
const PLAYER_READERS: &[&str] = &["era_splash_key", "era_splash_command", "era_splash_answer", "era_splash_show"];

/// The functions that frame its surface.
const FRAMED: &[&str] = &["era_splash_draw", "era_splash_show"];

/// The screen player's world: a phase player's, the screen's.
fn screen_player(cx: &mut Cx, edge: Option<usize>) -> R<()> {
    if !PLAYER_READERS.contains(&cx.ctx.function.as_str()) {
        return Ok(());
    }
    // A civilization's: the screen player is never the barbarians.
    cx.ctx.civ_world = true;
    phase_world(cx, edge)?;
    let id = cx.ctx.phase_id.expect("phase_world sets its player");
    cx.st.write32(cx.places["screen_player"], id);
    cx.ctx.screen_player = Some(id);
    Ok(())
}

fn splash(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = cx.places["era_splash"];
    if cx.ctx.get::<Made>().is_some() {
        return Ok(a);
    }
    cx.ctx.set(Made);
    screen_player(cx, edge)?;
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x114, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(SURFACE, &surface_bytes(cx, None)?);
    // The popups' frame, which its surface is framed with.
    if FRAMED.contains(&cx.ctx.function.as_str()) {
        popup_frame_art(cx)?;
    }
    // The pictures: its showing makes both or neither (the era's entry missing), and either may be one a
    // failed copy left without a surface; the drawing's sprites have their deleting destructor at 0.
    let pictures = edge.unwrap_or_else(|| usize::from(cx.rng.random() < 0.8)) != 0;
    for at in [NEXT_PICTURE, PICTURE] {
        let sprite = if pictures { drawing::value_int(cx, "drawing-sprite", None)? } else { 0 };
        data.put(at, &d(sprite));
    }
    let text: &[u8] = cx.rng.choice(&[&b"A new era dawns.\0"[..], b"\0", b"The Middle Ages\0"]);
    data.put(TEXT, text);
    data.put(ERA, &d(cx.rng.randrange_to(4)));
    // timeGetTime's at its opening and at the fade's last step, around the stub's answers.
    for at in [LAST_STEP, OPENED] {
        data.put(at, &d(cx.rng.choice(&[0, 1, 0x50, 0x7D0, 0x7D1, 0x1388, 0x7FFF_FFFF, -1])));
    }
    data.put(FADED, &d(cx.rng.randrange_to(2)));
    // The share starts at 1 and its tick takes a sixteenth a step, back to 1 at 0.
    let share = cx.rng.randrange(1, 17) as f32 / 16.0;
    data.put(ALPHA, &share.to_le_bytes());
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0xf0, "thiscall1"), (0x124, "thiscall0")])?;
    for at in BUTTONS {
        data.put(at, &d(control));
    }
    cx.st.write_sparse(a, &data);
    make_at(cx, a + CHOICES, None, RADIO_SIZE, RADIO_FORM, RADIO_BASE)?;
    if cx.ctx.function == "era_splash_show" {
        // The list's attach (its part's slot 4) and the form's show (4) and draw (8), which the showing
        // calls; and the picture pcx_read's stub reads into its surface.
        let list = a + CHOICES;
        let part = table(cx, &[(0x4, "thiscall4")])?;
        cx.st.write32(list + RADIO_BASE, part);
        let form = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
        cx.st.write32(list + RADIO_FORM, form);
        picture(cx)?;
        show_world(cx)?;
    }
    Ok(a)
}

/// What the showing reads: the scenario's eras (the install's first scenario's), Text\PediaIcons.txt
/// with their splashes' entries (now and then one missing, which the showing reports or, for the next
/// era, takes the era's picture for) and the script's two texts of a new era (now and then missing,
/// which leaves the key as the text). Both are one file of the stdio world, which the resolver gives
/// the icons' name for and the script's name names.
fn show_world(cx: &mut Cx) -> R<()> {
    let records = real_biq::first_file_records("ERAS");
    let n = records.len().max(1);
    let mut eras = Sparse::new(ERA_SIZE * n);
    let mut text = b"; the eras' splashes\r\n".to_vec();
    for k in 0..n {
        // The record as the reader leaves it: none of its length unread (0), then the file's bytes.
        let mut record = vec![0; 4];
        record.extend_from_slice(records.get(k).map_or(&b"Ancient Times"[..], |r| &r[..]));
        record.resize(ERA_SIZE, 0);
        eras.put(ERA_SIZE * k, &record);
        let entry = &record[ERA_ENTRY..ERA_ENTRY + 32];
        let entry = &entry[..entry.iter().position(|b| *b == 0).unwrap_or(32)];
        if cx.rng.random() < 0.15 {
            continue;
        }
        text.extend_from_slice(b"#ERA_SPLASH_");
        text.extend_from_slice(entry);
        text.extend_from_slice(b"\r\nArt\\Civilopedia\\Icons\\Eras\\splash.pcx\r\n");
    }
    let at = place_sparse(cx, &eras)?;
    cx.st.write32(cx.places["scenario_eras"], at);
    cx.st.write32(cx.places["scenario_era_count"], n as i64);
    for k in [1, 2] {
        if cx.rng.random() < 0.9 {
            text.extend_from_slice(format!("#TECH_NEW_ERA{k}\r\nThe $LEADER0 of the $WORD1 enters a new era.\r\n").as_bytes());
        }
    }
    let path = string(cx, ICONS_PATH)?;
    cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
    cx.st.write(RESOLVE_NAME, &d(cx.places["str_pedia_icons"]));
    cx.st.write(RESOLVE_PATH, &d(path));
    // The script's name, which the resolver gives back as it is.
    cx.st.write32(cx.places["script_file"], path);
    text_file(cx, ICONS_PATH, &text)
}

/// Whether this state made the splash.
struct Made;

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "era-splash" => int(splash(cx, edge)?),
        "era-splash-surface" => int(splash(cx, edge)? + SURFACE as i64),
        "era-splash-choice" => {
            splash(cx, None)?;
            int(edge_or_randrange(cx, edge, 2) as i64)
        }
        _ => unreachable!(),
    }
}

fn kinds() -> Vec<KindDecl> {
    let phase: Vec<&'static str> = PHASE_GUESTS.iter().map(|g| g.0).collect();
    let names = common::distinct(&[&box_guests()[..], &["window_run", "thiscall1", "thiscall4", "art_size"], &phase[..]].concat());
    vec![
        kind("era-splash", 2, &names).wide(),
        kind("era-splash-surface", 2, &names).wide(),
        kind("era-splash-choice", 2, &names).wide(),
    ]
}

pub fn module() -> Module {
    common::module("era_splash", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
