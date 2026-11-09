//! The diplomacy screen as a window (civ3/ui/diplomacy_window.cpp), on diplomacy_screen's form.
//!
//! - `fields`: what the form and its world have more for these methods: the advisor's words' times
//!   and fade, which the poll steps; the players' wars, which the opening picks the tune by, and the
//!   menu bar it dismisses; the ids of the network session's players, which the voice chat's key
//!   reads; and for the art's load the paths it kept, the picture that pcx_read's stub gives, and
//!   its lists of names, none before the first game.
//! - diplomacy-form-surface: the form by its surface's part (0x274), as the deleting destructor's
//!   thunk takes it.
//! - voice-peer: a player's id in the network session for the voice chat: none, the player's own,
//!   one of the session's eight, or another.

use civ3_gen::args::Val;
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_engine::common::*;
use civ3_gen_stubs::consts::{ART_SIZE, TEXT_LINE_AT};
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_units::{place as place_bytes, read32};
use civ3_gen_world::cx::Cx;


const FADE_TIME: usize = 0xEDC;
const ADVICE_SHADE: usize = 0xEE0;
const ADVICE_TIME: usize = 0xEE4;
const ADVICE_FADES: usize = 0xEE8;
const ADVICE_STAYS: usize = 0xEF4;
const PLAYER_AT_WAR: i64 = 0xD30;
const MP_PLAYER_SIZE: i64 = 0x63C;
const PATHS: usize = 0x574;
// The pictures' names, in the order of the form's kept paths (the words' file's, the seventh, is
// kept without a look).
const ART: [&[u8]; 9] = [
    b"art\\Advisors\\diplowinbox.pcx", b"Art\\Diplomacy\\consider.pcx", b"Art\\Diplomacy\\counter.pcx", b"Art\\Diplomacy\\downarrow.pcx",
    b"Art\\Diplomacy\\MPcounter.pcx", b"Art\\Diplomacy\\talk_offer.pcx", b"Text\\diplomacy.txt", b"Art\\Diplomacy\\uparrow.pcx",
    b"Art\\Diplomacy\\diplo_icons.pcx",
];
// The categories' names and the items of the categories that have names of their own.
const NAMED_LISTS: [usize; 7] = [0x139C, 0x13A0, 0x13A4, 0x13A8, 0x13AC, 0x13B0, 0x13BC];
// The ids of the session's players, as DirectPlay gives them: any dwords but none (0).
const IDS: [i64; 8] = [0x10001, 0x20002, 0x30003, 0x40004, 0x50005, 0x60006, 0x70007, 0x80008];

/// The form's vtable's slots that these methods call: its paint and the end of its modal run.
pub const SLOTS: Slots = &[(0x58, "thiscall0"), (0x114, "thiscall0")];

/// The network session's ids: the eight peers' (some slots empty), the player's own, which is one of
/// them, and the lock's bytes, which only Windows reads.
fn session(cx: &mut Cx) -> Vec<i64> {
    let peers: Vec<i64> = IDS.iter().map(|id| if cx.rng.random() < 0.7 { *id } else { 0 }).collect();
    cx.st.write(cx.places["mp_peer_ids"], &words(&peers));
    let own = cx.rng.choice(&IDS);
    cx.st.write(cx.places["mp_local_id"], &d(own));
    peers
}

/// What the form (`data`) and its world have more for the function under test.
pub fn fields(cx: &mut Cx, data: &mut Sparse) -> R<()> {
    match cx.ctx.function.as_str() {
        "diplomacy_form_poll" => {
            // timeGetTime's at the fade's last step and at the advisor's word, around the stubs' answers;
            // the shade a step of the fade's (0x33 each, to 0xff, where it starts anew).
            for at in [FADE_TIME, ADVICE_TIME] {
                data.put(at, &d(cx.rng.choice(&[0, 1, 0x30, 0x1388, 0x7FFF_FFFF, -1])));
            }
            data.put(ADVICE_SHADE, &d(cx.rng.choice(&[0, 0x33, 0x66, 0x99, 0xCC])));
            data.put(ADVICE_FADES, &[cx.rng.randrange_to(2) as u8]);
            data.put(ADVICE_STAYS, &d(cx.rng.randrange_to(2)));
        }
        "diplomacy_form_open" => {
            // The wars of the first players, among them the screen's and the other party, in the
            // music's world (engine_audio_policy), which has their eras and culture groups.
            let wars = invariants::wars(cx.rng, 0.4, 4);
            for (p, row) in wars.iter().enumerate() {
                cx.st.write(cx.places["players"] + invariants::PLAYER_SIZE * p as i64 + PLAYER_AT_WAR, row);
            }
            // The menu bar, which the opening dismisses where it is shown: the end of its modal run.
            write_table(cx, cx.places["menu_bar"], &[(0x114, "thiscall0")])?;
        }
        "diplomacy_form_load_art" => {
            // The paths kept of the pictures: none (before the first game), the name's (which the
            // resolver's stub gives back, in any case) or a scenario's folder's.
            for (k, name) in ART.iter().enumerate() {
                let kept: Vec<u8> = match cx.rng.randrange_to(4) {
                    0 => Vec::new(),
                    1 => name.to_vec(),
                    2 => name.to_ascii_uppercase(),
                    _ => [b"Scenarios\\x\\", *name].concat(),
                };
                data.put(PATHS + 0x104 * k, &[kept.as_slice(), &[0]].concat());
            }
            // The picture that pcx_read's stub gives the art (marks::hall_of_fame::HOF_IMAGE): its width
            // and height (slots 0xd8 and 0xdc), of a size from ART_SIZE.
            let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
            let mut bytes = d(image).to_vec();
            bytes.resize(0x40, 0);
            let at = place_bytes(cx, &bytes)?;
            cx.st.write(HOF_IMAGE, &d(at));
            cx.st.write(ART_SIZE, &d(cx.rng.choice(&[0, 22, 50, 100, 300])));
            // The global text reader's line, which the stubs of its reads give.
            let line = place(cx, 0x200)?;
            cx.st.write(line, b"Polite\0");
            cx.st.write(TEXT_LINE_AT, &d(line));
            // The lists of names it makes anew: none before the first game.
            for at in NAMED_LISTS {
                if cx.rng.random() < 0.4 {
                    data.put(at, &d(0));
                }
            }
        }
        "diplomacy_form_route_key" => {
            // The session's ids of the world's players (the dword before each one's record), of which
            // the key reads the other party's: none for an AI, mostly.
            let peers = session(cx);
            for p in 0..4 {
                let id = if cx.rng.random() < 0.5 { 0 } else { cx.rng.choice(&peers) };
                cx.st.write(cx.places["mp_player_records"] + MP_PLAYER_SIZE * p - 4, &d(id));
            }
        }
        _ => {}
    }
    Ok(())
}

pub fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "diplomacy-form-surface" => int(crate::diplomacy_screen::form(cx, edge)? + 0x274),
        "voice-peer" => {
            let peers = session(cx);
            let own = read32(cx.st, cx.places["mp_local_id"]);
            let known = peers.iter().copied().find(|p| *p != 0 && *p != own);
            let cases = [0, own, known.unwrap_or(0x90009), 0x90009];
            int(match edge {
                Some(e) => cases[e],
                None => cx.rng.choice(&cases),
            })
        }
        _ => panic!("diplomacy_window: no kind {base}"),
    }
}
