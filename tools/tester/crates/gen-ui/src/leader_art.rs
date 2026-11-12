//! A leader's animated head (civ3/ui/leader_art.cpp).
//!
//! - leader-art-memory: the object's bytes before its constructor.
//! - leader-art: the object (leader_art.h) as its constructor, loads, moods and steps leave it: its
//!   surface and the two animations with their players, each animation closed or open (its data and
//!   header, of one direction of the animation's frames; the file's view or a copy of it), and its
//!   state: the frames' count (the forward animation's, 0 where it did not open), the frame it rests
//!   at for a mood with the sway around it, the frame shown (at the target, at an end of the sway or
//!   on its way), a target as a step's draw leaves it, a reaction asked for or held, and the mood to
//!   go back to.
//! - leader-art-who, leader-art-is-civilization, leader-art-era: whose head a load asks for, as its
//!   three callers do: the diplomacy screen the other party, a player of the players' world
//!   (city_turn's trader-screen) with no era (-1); the player setup's two a civilization of the
//!   world's with the era their global holds.
//! - leader-art-since: the time of the last drawing, any tick count.
//! - leader-art-ms: the milliseconds a drawing says have passed.
//! - leader-art-frame: a frame as a step passes it on: the mood's frame of the animation to
//!   leader_art_rest_frame, and 5 less and more than a frame to the sway's two setters.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::{Sparse, M32};
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_world::cx::Cx;

const SIZE: usize = 0x474;
const SURFACE: usize = 0x4;
const FORWARD: usize = 0x2BC;
const FORWARD_PLAYER: usize = 0x340;
const BACKWARD: usize = 0x384;
const BACKWARD_PLAYER: usize = 0x408;
const ELAPSED: usize = 0x44C;
const LOW: usize = 0x450;
const HIGH: usize = 0x454;
const PENDING_MOOD: usize = 0x458;
const REACTING: usize = 0x45C;
const HOLD: usize = 0x460;
const TARGET: usize = 0x464;
const FRAME: usize = 0x468;
const FORWARD_SHOWN: usize = 0x46C;
const FRAME_COUNT: usize = 0x470;
// An FLC's (flc.h): its player, the file's bytes, the tables of its frames, the mapped file and
// the header.
const FLC_DATA: usize = 0x44;
const FLC_DIRECTIONS: usize = 0x48;
const FLC_FRAMES: usize = 0x4C;
const FLC_FILE: usize = 0x54;
const FLC_HEADER: usize = 0x58;
const PLAYER_FLC: usize = 0x4;
const PLAYER_SPRITE: usize = 0x8;
const PLAYER_DIRECTION: usize = 0x40;

/// What a load's first argument tells the two after it.
struct Who {
    civilization: bool,
}

/// The frame a head may rest at (leader_art_rest_frame).
fn rest_frame(frame: i64) -> i64 {
    match frame {
        5..=15 => if frame >= 10 { 0x10 } else { 4 },
        16..=25 => if frame >= 0x14 { 0x1A } else { 0xE },
        75..=85 => if frame >= 0x50 { 0x56 } else { 0x4A },
        95..=105 => if frame >= 0x64 { 0x6A } else { 0x5E },
        _ => frame,
    }
}

/// A player of an FLC (0x44 bytes): its vtable, the FLC, an empty sprite and no direction yet.
fn player(cx: &Cx, data: &mut Sparse, at: usize, vtable: &str, flc: i64) {
    data.put(at, &[0; 0x44]);
    data.put(at, &d(cx.places[vtable]));
    data.put(at + PLAYER_FLC, &d(flc));
    data.put(at + PLAYER_SPRITE, &d(cx.places["sprite_vtable"]));
    data.put(at + PLAYER_DIRECTION, &d(-1));
}

/// An animation at `at` of the object at `base`: closed, as its constructor and close leave it, or
/// open on `frames` frames of one direction, the file mapped or copied (flc_load's two ways).
fn animation(cx: &mut Cx, data: &mut Sparse, base: i64, at: usize, frames: i64) -> R<()> {
    data.put(at, &[0; 0x84]);
    player(cx, data, at, "flc_vtable", 0);
    if frames == 0 {
        return Ok(());
    }
    let header = place(cx, 0x80)?;
    let mut bytes = Sparse::new(0x80);
    bytes.put(0, &[0; 0x80]);
    bytes.put(0, &d(0x80));
    bytes.put(4, &0xAF12u16.to_le_bytes());
    bytes.put(0x1A, &d(0xF1F1F2F2));
    bytes.put(0x60, &1u16.to_le_bytes());
    bytes.put(0x62, &(frames as u16).to_le_bytes());
    cx.st.write_sparse(header, &bytes);
    data.put(at + PLAYER_FLC, &d(base + at as i64));
    data.put(at + FLC_HEADER, &d(header));
    data.put(at + FLC_DATA, &d(header));
    for table in [FLC_DIRECTIONS, FLC_FRAMES] {
        let block = place(cx, 8)?;
        cx.st.write(block, &[0; 8]);
        data.put(at + table, &d(block));
    }
    if cx.rng.randrange_to(2) != 0 {
        let file = place(cx, 8)?;
        let t = table(cx, &[(0, "thiscall1")])?;
        cx.st.write(file, &words(&[t, 0]));
        data.put(at + FLC_FILE, &d(file));
    }
    Ok(())
}

fn object(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let base = place(cx, SIZE as i64)?;
    object_at(cx, edge, base)
}

/// The same at `base`: the diplomacy screen's own (its 0x1bf4), for its destructor.
pub fn object_at(cx: &mut Cx, edge: Option<usize>, base: i64) -> R<i64> {
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(cx.places["leader_art_vtable"]));
    // The surface as its constructor leaves it, which only the destructor's stub is given.
    data.put(SURFACE, &[0; 0x2B8]);
    // The frames: none where the forward animation did not open, else from the shortest that the
    // reactions do not divide by zero on (a count of 1 would) to those whose middle frame, where a
    // load puts the head, is in the last resting stretch.
    let count = match edge {
        Some(0) => 0,
        _ => cx.rng.choice(&[0, 2, 12, 31, 40, 62, 101, 121, 140, 160, 200]),
    };
    let last = count - 1;
    animation(cx, &mut data, base, FORWARD, count)?;
    // The backward animation opens apart: now and then it is the one that did not.
    let backward = if cx.rng.random() < 0.9 { count } else { 0 };
    animation(cx, &mut data, base, BACKWARD, backward)?;
    player(cx, &mut data, FORWARD_PLAYER, "flc_player_vtable", base + FORWARD as i64);
    player(cx, &mut data, BACKWARD_PLAYER, "flc_player_vtable", base + BACKWARD as i64);
    // The mood's frame and the sway around it (leader_art_set_mood).
    let percent = (100 - cx.rng.randrange_to(101)).clamp(4, 0x60);
    let rest = rest_frame(last * percent / 100);
    let mut low = (rest - 5).max(0);
    let high = (rest + 5).min(last);
    low = low.min(high);
    // The target: the mood's frame, or where a step's draw at it left it: an end of the sway, or
    // around its middle from an end.
    let span = (high - low + 1) & 0xFFFF;
    let half = (high - low) / 2;
    let way = match edge {
        Some(1) | Some(2) => 0,
        Some(3) => 1,
        Some(4) => 2,
        _ => cx.rng.randrange_to(5),
    };
    let target = match way {
        0 => rest,
        1 => high,
        2 => low,
        3 => low - half + cx.rng.randrange_to(span.max(1)),
        _ => low + half + cx.rng.randrange_to(span.max(1)),
    };
    // The frame shown: at the target, or on its way there from the sway's ends or from further off.
    let frame = match edge {
        Some(1..=4) => target,
        Some(5) => target + 11 + cx.rng.randrange_to(20),
        _ => match cx.rng.randrange_to(4) {
            0 => target,
            1 => cx.rng.randrange(low.min(target), high.max(target) + 1),
            2 => target - 11 - cx.rng.randrange_to(20),
            _ => target + cx.rng.choice(&[-10, -1, 1, 10, 11]),
        },
    };
    let reacting = match edge {
        Some(1) => 1,
        Some(2..=5) => 0,
        _ => i64::from(cx.rng.random() < 0.2),
    };
    let hold = match edge {
        Some(2) => 0,
        _ => cx.rng.choice(&[-1, -1, 0, 1, 4]),
    };
    // The mood kept while a reaction is asked for or held; taken once the hold runs out.
    let pending = if edge == Some(2) || (reacting != 0 || hold >= 0) && cx.rng.random() < 0.8 { cx.rng.randrange_to(101) } else { -1 };
    data.put(ELAPSED, &d(cx.rng.choice(&[0, 0, 20, 49, 50, 51, 99, 100, 101])));
    data.put(LOW, &d(low));
    data.put(HIGH, &d(high));
    data.put(PENDING_MOOD, &d(pending));
    data.put(REACTING, &[reacting as u8, 0, 0, 0]);
    data.put(HOLD, &d(hold));
    data.put(TARGET, &d(target));
    data.put(FRAME, &d(frame));
    data.put(FORWARD_SHOWN, &[cx.rng.randrange_to(2) as u8, 0, 0, 0]);
    data.put(FRAME_COUNT, &d(count));
    cx.st.write_sparse(base, &data);
    Ok(base)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "leader-art-memory" => {
            let at = place(cx, SIZE as i64)?;
            let bytes = cx.rng.randbytes(SIZE);
            cx.st.write(at, &bytes);
            int(at)
        }
        "leader-art" => int(object(cx, edge)?),
        "leader-art-who" => {
            let me = cx.ctx.screen_player.expect("a leader-art-who needs a trader-screen before it");
            let ai = cx.ctx.phase_id.expect("a trader-screen's AI");
            let civilization = match edge {
                Some(e) => e >= 2,
                None => cx.rng.random() < 0.4,
            };
            cx.ctx.set(Who { civilization });
            if civilization {
                // One of the world's civilizations' two RACE records (the first is the barbarians').
                return int(1 + edge_or_randrange(cx, edge.map(|e| e - 2), 2) as i64);
            }
            let others: Vec<i64> = (1..4).filter(|j| *j != me && *j != ai).collect();
            int(match edge {
                Some(0) => ai,
                Some(_) => others[0],
                None => {
                    if cx.rng.random() < 0.6 {
                        ai
                    } else {
                        cx.rng.choice(&others)
                    }
                }
            })
        }
        "leader-art-is-civilization" => int(i64::from(cx.ctx.get::<Who>().expect("a leader-art-who before it").civilization)),
        "leader-art-era" => {
            if !cx.ctx.get::<Who>().expect("a leader-art-who before it").civilization || cx.rng.random() < 0.6 {
                return int(M32);
            }
            let era = cx.rng.randrange_to(4);
            // The names' lookup is passed the load's own argument (0x004c8235).
            let input = if cx.ctx.function == "leader_art_files" { "s4" } else { "s2" };
            reached(cx, input, "the player setup's loads (0x005821c4, 0x00583a1b) push the dword at 0x0072d00c unchecked, which the image starts at -1; an era picks one of the RACE record's four names");
            int(era)
        }
        "leader-art-since" => int(cx.rng.randrange_to(1 << 32)),
        "leader-art-ms" => int(match edge {
            Some(e) => [0, 50, 51, 100, 101, 1000][e],
            None => cx.rng.choice(&[0, 1, 16, 33, 50, 51, 99, 100, 101, 250, 1000]),
        }),
        "leader-art-frame" => {
            // A step's frame for a mood, and the sway's ends 5 either side of the frame it rests at for
            // that.
            let shift = match cx.ctx.function.as_str() {
                "leader_art_set_low" => -5,
                "leader_art_set_high" => 5,
                _ => 0,
            };
            int(shift
                + match edge {
                    Some(e) => [0, 4, 5, 9, 10, 15, 16, 19, 20, 25, 26, 74, 75, 79, 80, 85, 86, 94, 95, 99, 100, 105, 106, 140][e],
                    None => cx.rng.randrange_to(146),
                })
        }
        _ => panic!("leader_art: no kind {base}"),
    }
}

pub fn module() -> Module {
    let kinds = vec![
        KindDecl::new("leader-art-memory", 1),
        kind("leader-art", 6, &["thiscall1"]),
        KindDecl::new("leader-art-who", 4),
        KindDecl::new("leader-art-is-civilization", 1),
        KindDecl::new("leader-art-era", 1),
        KindDecl::new("leader-art-since", 1),
        KindDecl::new("leader-art-ms", 6),
        KindDecl::new("leader-art-frame", 24),
    ];
    common::module("leader_art", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
