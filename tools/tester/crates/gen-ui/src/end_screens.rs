//! The end of the game's screens (civ3/ui/rank_view.cpp, civ3/ui/victory_screen.cpp), which the end
//! (game_end) constructs on its frame.
//!
//! - rank-view: the Historical Ranking as its set-up leaves it while its phases run: its vtables, its
//!   surface, its sprites with their sizes (the background no larger than the screen, the banner's two
//!   of the art's 0x124 by 0x22), the warrior's four FLCs open (21 frames each, as the install's are, or
//!   a few other counts) with their players, and its state: the phase, its start (timeGetTime's) and
//!   whether it is done, the bulb last sounded, the sounds played, the close box's hover; the screen
//!   player's score, which its rank is of, around the bulbs' bounds, and the bulbs' sound, with its
//!   sound object or none; and timeGetTime's answer for the draw (marks::spaceship::CLOCK), the phase's
//!   start plus a time of the phase.
//! - rank-view-surface: the same, its surface part's place (0x274), where its slot 0xc is called.
//! - rank-view-new: the ranking as the end constructs it, before its run: its form, sprites, FLCs and
//!   players as their constructors leave them, its vtable's refresh (rank_view_refresh: a phase ends,
//!   now and then Escape ends them all) and present, the bytes of the end's frame that its set-up does
//!   not set where its window fails (a closed flag the frame happens to hold: nonzero for the run,
//!   whose phases would wait on a window that is not there), and the screen's size.
//! - rank-elapsed: the ms since the phase began, around each phase's times; where its FLCs' frames
//!   are not divided by (the strike's before and after its frames, the result's after them), now and
//!   then an FLC that did not open.
//! - rank-x, rank-y: a pointer by the close box (0x3b8, 0x2ce and the exit box's size).
//! - victory-screen-new: the victory screen as the end constructs it (its form and sprites), its
//!   vtable's refresh (victory_screen_refresh: a click or a key ends its run) and present, in a
//!   players' world (city_turn's phase world, the screen player its player, now and then with more
//!   players, up to 31, than the eight leaders the screen places); the map's seed; what its set-up
//!   reads: the screen's size, the scenario's civilizations' Civilopedia entries and
//!   Text\PediaIcons.txt with the leaders' moods' entries (now and then one missing, which ends the
//!   game), the pictures' reads (marks::interface_art::RESOLVE_MARK).
//! - victory-screen-set: the same with its kind and winner as its run sets them, for its set-up: the
//!   screen player's victory of each kind, or another's win, a defeat (7) or a retirement (6).
//! - victory-end-kind, victory-winner: the end's kind (Game::EndKind) and winner, the screen player
//!   or another player of the world.
//! - victory-screen-drawn: the screen as its set-up and paints leave it: its kind and winner as for
//!   its set-up, the leaders in their places (the screen player in 0, others of the world, -1 for an
//!   empty place), their pictures' and the bubble's sizes, the remark and its speaker, its lines and
//!   bubble's place, the surface's lines of the last wrap, its times, the close box's hover; jgl's
//!   display format; and timeGetTime's answer (CLOCK) around the remark's times, half of them at a new
//!   remark's.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_cities::city_turn::{diplomacy_world, phase_world, victory_civilizations, PHASE_GUESTS};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_stubs::guest::{g, l, Guest};
use civ3_gen_stubs::marks::interface_art::{RESOLVE_MAGIC, RESOLVE_MARK, RESOLVE_NAME, RESOLVE_PATH};
use civ3_gen_stubs::marks::spaceship::CLOCK;
use civ3_gen_stubs::tables::{Contribution, ImportStub};
use civ3_gen_world::cx::Cx;

use crate::interface_art::text_file;

// end_screens.h's fields: the form's surface, then the ranking's.
const SURFACE: usize = 0x274;
const SPRITE: usize = 0x2C;
const RANK_SIZE: usize = 0xB98;
const BACKGROUND: usize = 0x574;
const BANNERS: usize = 0x5A0;
const BULBS: usize = 0x5F8;
const FLCS: usize = 0x860;
const FLC_SIZE: usize = 0x84;
const FLC_PLAYERS: usize = 0xA70;
const FLC_PLAYER_SIZE: usize = 0x44;
const PHASE_DONE: usize = 0xB80;
const CLOSED: usize = 0xB81;
const SOUNDED: usize = 0xB82;
const PHASE_STARTED: usize = 0xB88;
const PHASE: usize = 0xB8C;
const RANK_HOVERED: usize = 0xB90;
const BULB_SOUNDED: usize = 0xB94;
// A surface's (pcx.h) lines, which its wrap counts.
const SURFACE_LINES: usize = 0x1C;
// The victory screen's.
const VICTORY_SIZE: usize = 0x8FC;
const WINNER: usize = 0x574;
const KIND: usize = 0x578;
const DONE: usize = 0x57C;
const LAST_CHANGE: usize = 0x580;
const LEADER_COUNT: usize = 0x588;
const LEADERS: usize = 0x58C;
const REMARK: usize = 0x5AC;
const SPEAKER: usize = 0x6AC;
const VICTORY_HOVERED: usize = 0x6B0;
const REMARK_LINES: usize = 0x6B4;
const PICTURE: usize = 0x6C0;
const LEADER_PICTURES: usize = 0x6EC;
const LOVED: usize = 0x84C;
const BUBBLE_BOTTOM: usize = 0x878;
const BUBBLE_MIDDLE: usize = 0x8A4;
const BUBBLE_TOP: usize = 0x8D0;
// A sprite's size, an FLC's (flc.h) data, frame tables, flags, file and header, and a header's frames
// of a direction; an FLC player's FLC, sprite and direction.
const SPRITE_WIDTH: usize = 0x18;
const FLC_DATA: usize = 0x44;
const FLC_DIRECTIONS: usize = 0x48;
const FLC_FRAMES: usize = 0x4C;
const FLC_FILE: usize = 0x54;
const FLC_HEADER: usize = 0x58;
const PLAYER_FLC: usize = 0x4;
const PLAYER_SPRITE: usize = 0x8;
const PLAYER_DIRECTION: usize = 0x40;
// A player's (player.h) id, race, score, contact and treaties by other, and who ended it.
const PLAYER_SIZE: i64 = 0x20E4;
const PLAYER_ID: i64 = 0x1C;
const PLAYER_RACE: i64 = 0x20;
const PLAYER_CONTACT: i64 = 0xEB0;
const PLAYER_TREATIES: i64 = 0xF30;
const PLAYER_SCORE: i64 = 0x4C;
const PLAYER_DESTROYED_BY: i64 = 0x11B5;
const GAME_PLAYER_BITS: i64 = 0x68;
const GAME_LAST_PLAYER: i64 = 0x144;
const MAP_SEED: i64 = 0x1EC;
// A RACE record's size and its Civilopedia entry (biq/civilization.h).
const CIV_SIZE: i64 = 0x974;
const CIV_CIVILOPEDIA: i64 = 0x54;
// The interface's sound the bulbs play (0x29) and a sound proxy's inner sound (audio.h).
const BULB_SOUND: i64 = 0x29;
const SOUND_SIZE: i64 = 0x6C;
const SOUND_INNER: i64 = 0x40;
// The moods' keys of Text\PediaIcons.txt (overrides.toml's str_loved_ and the others).
const MOODS: [&[u8]; 9] = [b"LOVED_", b"ANGRY_", b"SHAPP_", b"ILOVE_", b"HURTN_", b"SKISS_", b"LHURT_", b"LKISS_", b"HAPPY_"];
// The one file of the icons, a name the tester's file system has.
const ICONS_PATH: &[u8] = b"t\\icons.txt";

/// The functions whose timeGetTime this module's stub answers (CLOCK).
const TIMED: &[&str] = &["rank_view_draw", "victory_screen_draw"];

/// The callbacks of the screens' runs: their refresh (slot 0x124), as the loop's paint and the person's
/// input leave them: the ranking's phase ends, now and then by Escape (bit 8 of the queue's answer), and
/// the victory screen's run ends.
fn callbacks() -> Vec<(String, Guest)> {
    let rank = [
        "test eax, 0x100".to_owned(),
        "jz 1f".to_owned(),
        format!("mov byte ptr [ecx+{CLOSED:#x}], 1"),
        "1:".to_owned(),
        format!("mov byte ptr [ecx+{PHASE_DONE:#x}], 1"),
        "ret".to_owned(),
    ];
    let rank: Vec<&str> = rank.iter().map(String::as_str).collect();
    let victory = [format!("mov dword ptr [ecx+{DONE:#x}], 1"), "ret".to_owned()];
    let victory: Vec<&str> = victory.iter().map(String::as_str).collect();
    vec![
        ("rank_view_refresh".to_owned(), g(0, civ3_gen_stubs::guest::rl(&rank)).this()),
        ("victory_screen_refresh".to_owned(), g(0, l(&victory)).this()),
        // A read image's pixel format (its slot 0xe4): the dwords after its vtable.
        ("image_format".to_owned(), g(0, l(&["lea eax, [ecx+4]", "ret"])).this()),
        // jgl's display format (its slot 0xb4), which the remark's fading colour is made for: RGB565 (1) or
        // 555 (0), as the display has either, by the object's first dword after its vtable.
        ("victory_jgl_format".to_owned(), g(0, l(&["mov eax, dword ptr [ecx+4]", "and eax, 1", "ret"])).this().unrecorded()),
    ]
}

/// timeGetTime of the draws: CLOCK, which the worlds set.
fn imports() -> Vec<(String, Vec<(String, ImportStub)>)> {
    let clock = [format!("mov eax, dword ptr [{CLOCK:#x}]"), "ret".to_owned()];
    let clock: Vec<&str> = clock.iter().map(String::as_str).collect();
    TIMED.iter().map(|f| (f.to_string(), vec![("timeGetTime".to_owned(), ImportStub::Fixed(g(0, l(&clock))))])).collect()
}

/// A sprite of `size`, as sprite_construct and a copy into it leave it.
fn sprite(cx: &Cx, w: i64, h: i64) -> Vec<u8> {
    let mut s = vec![0u8; SPRITE];
    s[0..4].copy_from_slice(&d(cx.places["sprite_vtable"]));
    s[SPRITE_WIDTH..SPRITE_WIDTH + 4].copy_from_slice(&d(w));
    s[SPRITE_WIDTH + 4..SPRITE_WIDTH + 8].copy_from_slice(&d(h));
    s
}

/// An FLC's player (0x44 bytes) as flc_player_construct leaves it, of `flc`.
fn flc_player(cx: &Cx, data: &mut Sparse, at: usize, vtable: &str, flc: i64) {
    data.put(at, &[0; FLC_PLAYER_SIZE]);
    data.put(at, &d(cx.places[vtable]));
    data.put(at + PLAYER_FLC, &d(flc));
    data.put(at + PLAYER_SPRITE, &d(cx.places["sprite_vtable"]));
    data.put(at + PLAYER_DIRECTION, &d(-1));
}

/// An FLC as flc_construct leaves it, or open on `frames` frames of one direction (its file mapped, whose
/// deleting destructor its close calls, and its frame tables, which the close frees).
fn flc(cx: &mut Cx, data: &mut Sparse, base: i64, at: usize, frames: Option<i64>) -> R<()> {
    data.put(at, &[0; FLC_SIZE]);
    flc_player(cx, data, at, "flc_vtable", 0);
    let Some(frames) = frames else { return Ok(()) };
    let header = place(cx, 0x80)?;
    let mut bytes = Sparse::new(0x80);
    bytes.put(0, &[0; 0x80]);
    bytes.put(0, &d(0x80));
    bytes.put(4, &0xAF12u16.to_le_bytes());
    bytes.put(6, &(frames as u16).to_le_bytes());
    bytes.put(0x1A, &d(0xF1F1F2F2));
    bytes.put(0x60, &1u16.to_le_bytes());
    bytes.put(0x62, &(frames as u16).to_le_bytes());
    cx.st.write_sparse(header, &bytes);
    data.put(at + PLAYER_FLC, &d(base + at as i64));
    data.put(at + FLC_HEADER, &d(header));
    data.put(at + FLC_DATA, &d(header));
    for t in [FLC_DIRECTIONS, FLC_FRAMES] {
        let block = place(cx, 8)?;
        cx.st.write(block, &[0; 8]);
        data.put(at + t, &d(block));
    }
    let file = place(cx, 8)?;
    let vt = table(cx, &[(0, "thiscall1")])?;
    cx.st.write(file, &words(&[vt, 0]));
    data.put(at + FLC_FILE, &d(file));
    Ok(())
}

/// The screen's size, of the display modes a game runs at.
fn screen(cx: &mut Cx) -> (i64, i64) {
    let (w, h) = cx.rng.choice(&[(1024, 768), (1024, 768), (1280, 1024), (1600, 1200)]);
    cx.st.write32(cx.places["screen_width"], w);
    cx.st.write32(cx.places["screen_height"], h);
    (w, h)
}

/// What the ranking's draws read of the world: the screen player and its score, the bulbs' sound.
fn rank_world(cx: &mut Cx) -> R<()> {
    let sp = cx.rng.randrange(1, 8);
    cx.st.write32(cx.places["screen_player"], sp);
    // A score of the game's (players[].score): none, the bulbs' bounds (250 a bulb), above 13 bulbs', a
    // fraction of a point.
    let score = cx.rng.choice(&[0.0f32, 0.0, 12.5, 249.75, 250.0, 999.0, 1000.0, 1830.0, 2250.0, 3249.0, 3250.0, 3500.0, 5000.0]);
    cx.st.write(cx.places["players"] + PLAYER_SIZE * sp + PLAYER_SCORE, &score.to_le_bytes());
    // The interface's sound of the bulbs: its proxy's sound, none where the sound did not load.
    let sound = cx.places["interface_sounds"] + SOUND_SIZE * BULB_SOUND + SOUND_INNER;
    let inner = if cx.rng.random() < 0.8 { table(cx, &[(0x9C, "thiscall1")]).and_then(|t| { let o = place(cx, 4)?; cx.st.write32(o, t); Ok(o) })? } else { 0 };
    cx.st.write32(sound, inner);
    Ok(())
}

/// The ranking, its set-up done (`set`) or as the end constructs it.
fn rank_view(cx: &mut Cx, edge: Option<usize>, set: bool) -> R<i64> {
    if let Some(a) = cx.ctx.get::<RankMade>() {
        return Ok(a.0);
    }
    let a = place(cx, RANK_SIZE as i64)?;
    cx.ctx.set(RankMade(a));
    let mut data = Sparse::new(RANK_SIZE);
    data.put(0, &[0; 0x274]);
    data.put(SURFACE, &[0; 0x300]);
    let vtable = if set { cx.places["rank_view_vtable"] } else { table(cx, &[(0x124, "rank_view_refresh"), (0x128, "thiscall0")])? };
    data.put(0, &d(vtable));
    data.put(SURFACE, &d(cx.places["rank_view_part_vtable"]));
    let (sw, sh) = screen(cx);
    if set {
        let (w, h) = (cx.rng.randrange(1, sw + 1), cx.rng.randrange(1, sh + 1));
        data.put(BACKGROUND, &sprite(cx, w, h));
        // The banner's two as the set-up cuts them, now and then a cut that failed and left none.
        let (bw, bh) = if cx.rng.random() < 0.9 { (0x124, 0x22) } else { (0, 0) };
        for k in 0..2 {
            data.put(BANNERS + SPRITE * k, &sprite(cx, bw, bh));
        }
        for k in 0..14 {
            data.put(BULBS + SPRITE * k, &sprite(cx, w, h));
        }
        for k in 0..4 {
            let frames = edge.map(|_| 21).unwrap_or_else(|| cx.rng.choice(&[21, 21, 21, 21, 2, 8, 40]));
            flc(cx, &mut data, a, FLCS + FLC_SIZE * k, Some(frames))?;
            flc_player(cx, &mut data, FLC_PLAYERS + FLC_PLAYER_SIZE * k, "flc_player_vtable", a + (FLCS + FLC_SIZE * k) as i64);
        }
        data.put(PHASE_DONE, &[cx.rng.choice(&[0u8, 0, 0, 1])]);
        data.put(CLOSED, &[cx.rng.choice(&[0u8, 0, 0, 1])]);
        let sounded: Vec<u8> = (0..3).map(|_| cx.rng.randrange_to(2) as u8).collect();
        data.put(SOUNDED, &sounded);
        data.put(SOUNDED + 3, &[0; 3]);
        let started = cx.rng.choice(&[0, 1, 0x1000, 0x7FFF_0000, -0x1000]);
        data.put(PHASE_STARTED, &d(started));
        // The phase that the run draws, 0 to 2; 3 once its loop ends, where the main screen's show paints
        // what is open.
        let phase = edge.map(|e| e as i64 % 3).unwrap_or_else(|| cx.rng.choice(&[0, 1, 2, 0, 1, 2, 3]));
        data.put(PHASE, &d(phase));
        data.put(RANK_HOVERED, &d(cx.rng.choice(&[-1, 0x1F])));
        // The bulb the phases sounded last: -1, 0 to 13, or the wait's way down's -1 less the bulb.
        data.put(BULB_SOUNDED, &d(cx.rng.randrange(-14, 14)));
        rank_world(cx)?;
        // The draw's time: the phase's start and a time of it.
        let elapsed = elapsed_of(cx, phase, None);
        cx.st.write32(CLOCK, (started + elapsed) & 0xFFFF_FFFF);
    } else {
        // As the constructors leave them: the sprites empty, the FLCs closed with their players.
        for k in 0..17 {
            data.put(BACKGROUND + SPRITE * k, &sprite(cx, 0, 0));
        }
        for k in 0..4 {
            flc(cx, &mut data, a, FLCS + FLC_SIZE * k, None)?;
            flc_player(cx, &mut data, FLC_PLAYERS + FLC_PLAYER_SIZE * k, "flc_player_vtable", 0);
        }
        // What the end's frame holds there, which only a set-up whose window was made sets: a closed flag
        // the frame happens to hold, nonzero, and any phase_done.
        data.put(PHASE_DONE, &[cx.rng.randrange_to(256) as u8]);
        data.put(CLOSED, &[cx.rng.randrange(1, 256) as u8]);
        data.put(SOUNDED, &[0; 6]);
        data.put(PHASE_STARTED, &cx.rng.randbytes(0x10));
        picture_reads(cx)?;
    }
    cx.st.write_sparse(a, &data);
    Ok(a)
}

/// A time of phase `phase`: its edges, then any in its range or past it.
fn elapsed_of(cx: &mut Cx, phase: i64, edge: Option<usize>) -> i64 {
    const WAIT: [i64; 9] = [0, 1, 0x2FF, 0x5FF, 0x600, 0x601, 0xBFF, 0xC00, 0xC01];
    const SMASH: [i64; 13] = [0, 199, 200, 201, 259, 260, 979, 980, 981, 1399, 1400, 1401, 0x2000];
    const RESULT: [i64; 12] = [0, 0xFF, 0x100, 0x1FF, 0x200, 0x201, 0x3FF, 0x400, 0x4AF, 0x4B0, 0x4B1, 0x2000];
    let xs: &[i64] = match phase {
        0 => &WAIT,
        1 => &SMASH,
        _ => &RESULT,
    };
    match edge {
        Some(e) => xs[e % xs.len()],
        None => {
            if cx.rng.random() < 0.5 {
                cx.rng.choice(xs)
            } else {
                cx.rng.randrange_to(0x2001)
            }
        }
    }
}

/// The ranking's world made once per state.
struct RankMade(i64);

/// rank-elapsed: a time of the phase that the function draws, and where none of its FLCs' frames are
/// divided by, now and then an FLC that did not open (flc_open's failure leaves it so).
fn rank_elapsed(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let view = rank_view(cx, None, true)?;
    let (phase, unopened): (i64, &[usize]) = match cx.ctx.function.as_str() {
        "rank_view_draw_wait" => (0, &[]),
        "rank_view_draw_smash" => (1, &[0]),
        _ => (2, &[1, 2, 3]),
    };
    let t = elapsed_of(cx, phase, edge);
    let divides = match phase {
        1 => (200..1400).contains(&t),
        2 => t < 0x4B0,
        _ => true,
    };
    if !divides {
        for &k in unopened {
            if cx.rng.random() < 0.25 {
                let mut data = Sparse::new(FLC_SIZE);
                flc(cx, &mut data, view, 0, None)?;
                cx.st.write_sparse(view + (FLCS + FLC_SIZE * k) as i64, &data);
            }
        }
    }
    Ok(t)
}

/// A coordinate by the close box: from 4 before it to 4 past it, its edges among them.
fn near(cx: &mut Cx, start: i64, size: i64, edge: Option<usize>) -> i64 {
    let at = [-4, -1, 0, 1, size / 2, size - 1, size, size + 4];
    start + edge_or_choice(cx, edge, &at)
}

/// The exit box's sprite's size (art_statics.cpp's, 0x2a square in the install's art).
fn exit_box(cx: &mut Cx) -> (i64, i64) {
    if let Some(b) = cx.ctx.get::<ExitBox>() {
        return (b.0, b.1);
    }
    let (w, h) = cx.rng.choice(&[(0x2A, 0x2A), (0x2A, 0x2A), (0x20, 0x18)]);
    let at = cx.places["exit_box_sprite"];
    cx.st.write(at, &sprite(cx, w, h));
    cx.ctx.set(ExitBox(w, h));
    (w, h)
}
struct ExitBox(i64, i64);

// The victory screen.

/// The players' world: the phase world's, the screen player a civilization's, and each civilization's
/// Civilopedia entry (RC0, ...), which the moods' keys end with.
fn victory_world(cx: &mut Cx, edge: Option<usize>) -> R<()> {
    if cx.ctx.get::<VictoryWorld>().is_some() {
        return Ok(());
    }
    cx.ctx.set(VictoryWorld);
    cx.ctx.civ_world = true;
    phase_world(cx, edge)?;
    let id = cx.ctx.phase_id.expect("phase_world sets its player");
    cx.st.write32(cx.places["screen_player"], id);
    cx.ctx.screen_player = Some(id);
    // Distinct civilizations, a player's race its index (as a victory's world has them), with their
    // Civilopedia entries; the players' treaties both ways, alliances (bit 4) among them.
    victory_civilizations(cx)?;
    diplomacy_world(cx)?;
    // The game started with the world's four (last_player counts the players of its start, game_start.cpp,
    // and an elimination leaves it), the end's screens with two civilizations at least; now and then with more.
    let last = if edge.is_none() && cx.rng.random() < 0.3 { more_players(cx, id)? } else { 3 };
    cx.st.write32(cx.places["game"] + GAME_LAST_PLAYER, last);
    let civs = read32(cx, cx.places["scenario_civilizations"]);
    let count = read32(cx, cx.places["scenario_civilization_count"]);
    for k in 0..count {
        let mut entry = format!("RC{k}").into_bytes();
        entry.resize(0x20, 0);
        cx.st.write(civs + CIV_SIZE * k + CIV_CIVILOPEDIA, &entry);
    }
    // Who ended each player out of the game (players::check_elimination's), none for those in it.
    let bits = read32(cx, cx.places["game"] + GAME_PLAYER_BITS);
    for k in 0..4 {
        let by = if bits >> k & 1 != 0 { -1 } else { cx.rng.choice(&[id, id, 0, 1, 2, 3]) };
        cx.st.write(cx.places["players"] + PLAYER_SIZE * k + PLAYER_DESTROYED_BY, &[by as u8]);
    }
    Ok(())
}
struct VictoryWorld;

/// A game of more players than the world's four, as the editor allows up to 31, where the screen places eight
/// leaders at most (victory_screen_set_up's loop, 0x005ce178 to 0x005ce529): players 4 to `last`, each of a
/// civilization of its own (a RACE record whose Civilopedia entry the moods' keys end with), in the game or out of
/// it (ended by the screen player, the barbarians or another), with treaties (alliances among them) and contact
/// with the others both ways. Their last.
fn more_players(cx: &mut Cx, sp: i64) -> R<i64> {
    let last = cx.rng.choice(&[8, 9, 12, 31]);
    let players = cx.places["players"];
    let game = cx.places["game"];
    let civs = read32(cx, cx.places["scenario_civilizations"]);
    let vtable = read32(cx, civs);
    let count = last + 1;
    let mut data = Sparse::new((CIV_SIZE * count) as usize);
    for k in 0..count {
        data.put_u32((CIV_SIZE * k) as usize, vtable);
    }
    let at = place(cx, CIV_SIZE * count)?;
    cx.st.write_sparse(at, &data);
    cx.st.write32(cx.places["scenario_civilizations"], at);
    cx.st.write32(cx.places["scenario_civilization_count"], count);
    let mut bits = read32(cx, game + GAME_PLAYER_BITS);
    for k in 4..=last {
        let base = players + PLAYER_SIZE * k;
        cx.st.write32(base + PLAYER_ID, k);
        cx.st.write32(base + PLAYER_RACE, k);
        let alive = cx.rng.random() < 0.6;
        if alive {
            bits |= 1 << k;
        }
        let by = if alive { -1 } else { cx.rng.choice(&[sp, sp, 0, 1, 2, 3]) };
        cx.st.write(base + PLAYER_DESTROYED_BY, &[by as u8]);
    }
    cx.st.write32(game + GAME_PLAYER_BITS, bits);
    // Treaties and contact both ways between each new player and every other civilization's.
    for k in 4..=last {
        for j in 1..k {
            let treaty = if cx.rng.random() < 0.3 { cx.rng.choice(&[1, 2, 4, 5, 6]) } else { 0 };
            let contact = cx.rng.choice(&[0, 1, 1, 1]);
            for (a, b) in [(k, j), (j, k)] {
                cx.st.write32(players + PLAYER_SIZE * a + PLAYER_TREATIES + 4 * b, treaty);
                cx.st.write32(players + PLAYER_SIZE * a + PLAYER_CONTACT + 4 * b, contact);
            }
        }
    }
    Ok(last)
}

fn read32(cx: &mut Cx, at: i64) -> i64 {
    word(cx, at)
}

/// The players of the world, 1 up (not the barbarians), and those in the game.
fn players(cx: &mut Cx) -> (Vec<i64>, i64) {
    let bits = read32(cx, cx.places["game"] + GAME_PLAYER_BITS);
    let last = read32(cx, cx.places["game"] + GAME_LAST_PLAYER);
    ((1..=last.clamp(1, 31)).collect(), bits)
}

/// The victory screen as the end constructs it (its form and sprites, their vtables), its run's vtable.
fn victory_screen(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    if let Some(a) = cx.ctx.get::<VictoryMade>() {
        return Ok(a.0);
    }
    victory_world(cx, edge)?;
    let a = place(cx, VICTORY_SIZE as i64)?;
    cx.ctx.set(VictoryMade(a));
    let mut data = Sparse::new(VICTORY_SIZE);
    data.put(0, &cx.rng.randbytes(VICTORY_SIZE));
    data.put(0, &[0; 0x274]);
    data.put(SURFACE, &[0; 0x300]);
    let vtable = table(cx, &[(0x124, "victory_screen_refresh"), (0x128, "thiscall0")])?;
    data.put(0, &d(vtable));
    data.put(SURFACE, &d(cx.places["victory_screen_part_vtable"]));
    for at in [PICTURE, LOVED, BUBBLE_BOTTOM, BUBBLE_MIDDLE, BUBBLE_TOP] {
        data.put(at, &sprite(cx, 0, 0));
    }
    for k in 0..8 {
        data.put(LEADER_PICTURES + SPRITE * k, &sprite(cx, 0, 0));
    }
    cx.st.write_sparse(a, &data);
    screen(cx);
    // The map's seed, which the first remark's generator is seeded with: any.
    cx.st.write32(cx.places["map"] + MAP_SEED, cx.rng.getrandbits(32));
    if matches!(cx.ctx.function.as_str(), "victory_screen_show" | "victory_screen_set_up") {
        icons(cx)?;
    }
    Ok(a)
}
struct VictoryMade(i64);

/// Text\PediaIcons.txt with each mood's entry of each civilization, now and then one missing; the
/// resolver gives the icons' name its path.
fn icons(cx: &mut Cx) -> R<()> {
    let count = read32(cx, cx.places["scenario_civilization_count"]);
    let mut text = b"; the icons\r\n".to_vec();
    for k in 0..count {
        for mood in MOODS {
            if cx.rng.random() < 0.02 {
                continue;
            }
            text.extend_from_slice(b"#");
            text.extend_from_slice(mood);
            text.extend_from_slice(format!("RC{k}\r\nl\\{}{k}.pcx\r\n", mood[0] as char).as_bytes());
        }
    }
    let path = string(cx, ICONS_PATH)?;
    cx.st.write(RESOLVE_MARK, &d(RESOLVE_MAGIC));
    cx.st.write(RESOLVE_NAME, &d(cx.places["str_pedia_icons"]));
    cx.st.write(RESOLVE_PATH, &d(path));
    picture_reads(cx)?;
    text_file(cx, ICONS_PATH, &text)
}

/// The pictures' reads: they succeed, as the install's art has them, now and then not, into an image of
/// a size (pcx_read's stub's, marks::hall_of_fame::HOF_IMAGE) whose pixels are of 8 bits, as a PCX's
/// palette's, or 16 (the copy of the culture's icon keys only the first).
fn picture_reads(cx: &mut Cx) -> R<()> {
    let t = table(cx, &[(0xD8, "surface_width"), (0xDC, "surface_height"), (0xE4, "image_format")])?;
    let bits = cx.rng.choice(&[8, 8, 8, 16]);
    let image = civ3_gen_units::place(cx, &words(&[t, bits, 0]))?;
    cx.st.write(civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE, &d(image));
    cx.ctx.pcx_reads_hold = cx.rng.random() < 0.9;
    Ok(())
}

/// The end's kind and its winner, as the end passes them: the screen player's victory of a kind, or
/// another player's.
fn end_kind(cx: &mut Cx, edge: Option<usize>) -> i64 {
    edge_or_randrange(cx, edge, 9) as i64
}
fn winner(cx: &mut Cx, edge: Option<usize>) -> i64 {
    let sp = cx.ctx.screen_player.expect("victory-winner after the screen");
    let (ps, _) = players(cx);
    match edge {
        Some(0) => sp,
        Some(_) => *ps.iter().find(|p| **p != sp).unwrap_or(&sp),
        None => {
            if cx.rng.random() < 0.5 {
                sp
            } else {
                cx.rng.choice(&ps)
            }
        }
    }
}

/// The screen's winner and kind as its run sets them (victory_screen_show, 0x005ce795 to 0x005ce837): the
/// screen player's victory of an end's kind, whose kinds 0 to 8 are the screen's 4, 0, 1, 2, 3, 5, 6, 8 and 9;
/// or another player's, the screen's kind 6 for a retirement (whose winner is the score's leader,
/// main_screen_retire, 0x004e0130) and 7 for every other end. Edges 0 to 8 are the victories, 9 and 10 the
/// others'.
fn winner_and_kind(cx: &mut Cx, edge: Option<usize>) -> (i64, i64) {
    const WON: [i64; 9] = [4, 0, 1, 2, 3, 5, 6, 8, 9];
    let sp = cx.ctx.screen_player.expect("the world's screen player");
    let won = match edge {
        Some(e) => e < WON.len(),
        None => cx.rng.random() < 0.5,
    };
    if won {
        // Culture's and diplomacy's victories weighted, whose moods, icons and remarks take the most paths.
        let kind = match edge {
            Some(e) => WON[e],
            None => cx.rng.choice(&[4, 0, 1, 1, 1, 2, 2, 3, 5, 6, 8, 9]),
        };
        return (sp, kind);
    }
    let (ps, _) = players(cx);
    let others: Vec<i64> = ps.into_iter().filter(|p| *p != sp).collect();
    let w = if edge.is_some() { others[0] } else { cx.rng.choice(&others) };
    let kind = match edge {
        Some(e) => [7, 6][e % 2],
        None => cx.rng.choice(&[7, 7, 6]),
    };
    (w, kind)
}

/// The screen with its kind and winner, as its run sets them before its set-up.
fn victory_screen_set(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = victory_screen(cx, edge)?;
    let (w, kind) = winner_and_kind(cx, edge);
    cx.st.write32(a + KIND as i64, kind);
    cx.st.write32(a + WINNER as i64, w);
    Ok(a)
}

/// The screen as its set-up and paint leave it while its run goes on.
fn victory_screen_drawn(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let a = victory_screen(cx, edge)?;
    let sp = cx.ctx.screen_player.expect("the world's screen player");
    let (ps, _) = players(cx);
    let (w, kind) = winner_and_kind(cx, edge);
    let mut data = Sparse::new(VICTORY_SIZE);
    data.put_u32(KIND, kind);
    data.put_u32(WINNER, w);
    data.put_u32(DONE, 0);
    // The leaders: the screen player in place 0, then the others of the world, as the set-up places them
    // (some places empty where fewer played).
    let others: Vec<i64> = ps.iter().copied().filter(|p| *p != sp).collect();
    let mut leaders = vec![-1i64; 8];
    leaders[0] = sp;
    let n = cx.rng.randrange(1, others.len() as i64 + 1).min(7);
    for (k, p) in others.iter().take(n as usize).enumerate() {
        leaders[k + 1] = *p;
    }
    data.put(LEADERS, &words(&leaders));
    data.put_u32(LEADER_COUNT, n + 1);
    data.put_u32(SPEAKER, cx.rng.randrange(1, n + 1));
    data.put_u32(VICTORY_HOVERED, cx.rng.choice(&[-1, 0x1F]));
    let mut remark = cx.rng.choice(&[&b"\0"[..], b"Luck, it was all luck!\0", b"Owned!\0"]).to_vec();
    remark.resize(0x100, 0);
    data.put(REMARK, &remark);
    let lines = cx.rng.randrange(1, 5);
    let bubble = [cx.rng.randrange(-100, 1000), cx.rng.randrange(0, 700)];
    data.put(REMARK_LINES, &words(&[lines, bubble[0], bubble[1]]));
    // The surface's lines as the last wrap left them, which a new remark's wrap sets (its stub keeps them).
    data.put_u32(SURFACE + SURFACE_LINES, cx.rng.choice(&[1, 1, 2, 3, 4]));
    let (sw, sh) = (read32(cx, cx.places["screen_width"]), read32(cx, cx.places["screen_height"]));
    let (pw, ph) = (cx.rng.randrange(1, sw + 1), cx.rng.randrange(1, sh + 1));
    data.put(PICTURE, &sprite(cx, pw, ph));
    for k in 0..8 {
        data.put(LEADER_PICTURES + SPRITE * k, &sprite(cx, 0x80, 0x80));
    }
    data.put(LOVED, &sprite(cx, 0x40, 0x40));
    // The bubble's art: 0x15e wide, its top 0x22, a line's 0x10, its bottom 0x3c, as the install's.
    data.put(BUBBLE_TOP, &sprite(cx, 0x15E, 0x22));
    data.put(BUBBLE_MIDDLE, &sprite(cx, 0x15E, 0x10));
    data.put(BUBBLE_BOTTOM, &sprite(cx, 0x15E, 0x3C));
    // The remark's times: the last's (the run's first, then the paint's), the next 0x1a00 or 0x1c00 on.
    let last = cx.rng.choice(&[0, 1000, 0x10000, 0x7FFF_F000]);
    let next = last + cx.rng.choice(&[0x1A00, 0x1C00]);
    data.put(LAST_CHANGE, &words(&[last, next]));
    cx.st.write_sparse(a, &data);
    // The paint's time around them: before the last, while it shows, as it fades, gone, the next's; half of
    // them at the next or later, where the paint draws a new remark, whose speaker's fate picks its labels.
    let at = [-1, 0, 1, 0x13FF, 0x1400, 0x1401, 0x15FF, 0x17FF, 0x1800, 0x1801, 0x19FF, 0x1A00, 0x1C00];
    let now = match cx.rng.random() {
        r if r < 0.5 => next + cx.rng.choice(&[0, 0, 1, 0x100, 0x2000]),
        r if r < 0.85 => last + cx.rng.choice(&at),
        _ => last + cx.rng.randrange(-0x100, 0x1D00),
    };
    cx.st.write32(CLOCK, now & 0xFFFF_FFFF);
    Ok(a)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "rank-view" => int(rank_view(cx, edge, true)?),
        "rank-view-surface" => int(rank_view(cx, edge, true)? + SURFACE as i64),
        "rank-view-new" => int(rank_view(cx, edge, false)?),
        "rank-elapsed" => int(rank_elapsed(cx, edge)?),
        "rank-x" => {
            let (w, _) = exit_box(cx);
            int(near(cx, 0x3B8, w, edge))
        }
        "rank-y" => {
            let (_, h) = exit_box(cx);
            int(near(cx, 0x2CE, h, edge))
        }
        "victory-screen-new" => int(victory_screen(cx, edge)?),
        "victory-screen-set" => int(victory_screen_set(cx, edge)?),
        "victory-screen-drawn" => int(victory_screen_drawn(cx, edge)?),
        "victory-end-kind" => int(end_kind(cx, edge)),
        "victory-winner" => int(winner(cx, edge)),
        _ => unreachable!("end_screens: no kind {base}"),
    }
}

fn kinds() -> Vec<KindDecl> {
    let phase: Vec<&'static str> = PHASE_GUESTS.iter().map(|g| g.0).collect();
    let rank = common::distinct(&["thiscall0", "thiscall1", "rank_view_refresh", "surface_width", "surface_height", "image_format"]);
    let victory = common::distinct(&[&["thiscall0", "thiscall1", "victory_screen_refresh", "surface_width", "surface_height", "image_format", "victory_jgl_format"][..], &phase[..]].concat());
    vec![
        kind("rank-view", 3, &rank),
        kind("rank-view-surface", 1, &rank),
        kind("rank-view-new", 1, &rank),
        kind("rank-elapsed", 13, &rank),
        kind("rank-x", 8, &[]),
        kind("rank-y", 8, &[]),
        kind("victory-screen-new", 2, &victory).wide(),
        kind("victory-screen-set", 11, &victory).wide(),
        kind("victory-screen-drawn", 11, &victory).wide(),
        kind("victory-end-kind", 9, &[]),
        kind("victory-winner", 2, &[]),
    ]
}

pub fn module() -> Module {
    let mut m = common::module("end_screens", kinds(), |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.end_screens", callbacks: callbacks(), test_import_stubs: imports(), ..Contribution::default() });
    m
}
