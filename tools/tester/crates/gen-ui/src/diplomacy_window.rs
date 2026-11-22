//! The diplomacy screen as a window (civ3/ui/diplomacy_window.cpp), on diplomacy_screen's form.
//!
//! - `fields`: what the form and its world have more for these methods: the advisor's words' times
//!   and fade, which the poll steps; the players' wars, which the opening picks the tune by, and the
//!   right-click menu it dismisses; the ids of the network session's players, which the voice chat's key
//!   reads; and for the art's load the paths it kept, the picture that pcx_read's stub gives, and
//!   its lists of names, none before the first game; for the right click the boxes of the screen,
//!   the table's first offers, the game's popup and what the player entered in it.
//! - diplomacy-x, diplomacy-y: the mouse on the screen.
//! - diplomacy-form-surface: the form by its surface's part (0x274), as the deleting destructor's
//!   thunk takes it.
//! - voice-peer: a player's id in the network session for the voice chat: none, the player's own,
//!   one of the session's eight, or another.

use civ3_gen::args::Val;
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_engine::common::*;
use civ3_gen_stubs::consts::{ART_SIZE, POPUP_FORM, TEXT_LINE_AT};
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
const OTHER: usize = 0xE98;
const OFFERS: [usize; 2] = [0xF80, 0x1180];
const MODE: usize = 0xED8;
const TRADE_STATE: usize = 0xEEC;
const FIRST_OFFERS: [usize; 2] = [0xECC, 0xED0];
const BOXES_AT: usize = 0x13E0;
// The form's boxes by id: x, y, width and height (civ3/ui/screens_start_up.cpp).
const BOXES: [[i64; 4]; 16] = [
    [0x16E, 0x2D1, 0x61, 0x18], [0x1CF, 0x2D1, 0x61, 0x18], [0x230, 0x2D1, 0x61, 0x18], [0x2E7, 0x236, 0x1A, 0x18],
    [0x2E7, 0x24E, 0x1A, 0x18], [0x105, 0x236, 0x1A, 0x18], [0x105, 0x24E, 0x1A, 0x18], [0x13C, 0x1CC, 0x192, 0x50],
    [0x119, 0x1DC, 0x1A, 0x18], [0x119, 0x1F4, 0x1A, 0x18], [0x2D6, 0x1DC, 0x1A, 0x18], [0x2D6, 0x1F4, 0x1A, 0x18],
    [0x352, 0, 0xB6, 0x6B], [0x32F, 0x6C, 0xC1, 0x5C], [0x220, 0x294, 0x55, 0x18], [0x27A, 0x294, 0x55, 0x18],
];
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

/// The network session's ids: DirectPlay Voice's eight players' (some slots empty), the player's own, which is one of
/// them, and the lock's bytes, which only Windows reads.
fn session(cx: &mut Cx) -> Vec<i64> {
    let peers: Vec<i64> = IDS.iter().map(|id| if cx.rng.random() < 0.7 { *id } else { 0 }).collect();
    cx.st.write(cx.places["voice_players"], &words(&peers));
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
            // The right-click menu, which the opening dismisses where it is shown: the end of its modal run.
            write_table(cx, cx.places["right_click_menu"], &[(0x114, "thiscall0")])?;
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
        "diplomacy_form_right_click" => {
            // Mostly while the two trade, as its rows and the table take a click only then.
            if cx.rng.random() < 0.8 {
                data.put(MODE, &d(2));
                data.put(TRADE_STATE, &d(1));
            }
            // The first offers shown on the table, and the boxes the mouse is told in, as the
            // start-up makes them (diplomacy_form_init): the table is the eighth.
            for at in FIRST_OFFERS {
                data.put(at, &d(cx.rng.choice(&[0, 0, 0, 1])));
            }
            // Most offers on the table gold's (kind 7: a lump sum or its other item), which a click asks
            // the amount of.
            let other = data.get_u32(OTHER);
            for list in OFFERS {
                let mut offer = data.get_u32(list + 0x10 * other as usize + 8);
                while offer != 0 {
                    if cx.rng.random() < 0.7 {
                        cx.st.write(offer + 4, &words(&[7, cx.rng.randrange_to(2)]));
                    }
                    offer = read32(cx.st, offer + 0x10);
                }
            }
            let boxes: Vec<[i64; 4]> = BOXES.iter().map(|b| [b[0], b[1], b[0] + b[2], b[1] + b[3]]).collect();
            data.put(BOXES_AT + 0x50, &crate::advisor_culture::regions_of(cx, &boxes)?);
            // The game's popup, which asks a gold offer's amount: its text and its measuring (slots
            // 0x170 and 0x184), the size that leaves it, and what the player entered.
            let popup = read32(cx.st, POPUP_FORM);
            write_table(cx, popup, &[(0x170, "thiscall6"), (0x184, "thiscall0")])?;
            cx.st.write(popup + 0x1F94, &words(&[cx.rng.choice(&[0, 0x12C, 0x191]), cx.rng.choice(&[0, 0xC8, 0x12D])]));
            let entered: &[u8] = cx.rng.choice(&[&b"\0"[..], &b"0\0"[..], &b"7\0"[..], &b"10\0"[..], &b"250\0"[..], &b"99999\0"[..], &b"-5\0"[..], &b"x\0"[..]]);
            cx.st.write(cx.places["entered_text"], entered);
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
        // The mouse on the screen: in the columns of their list, of ours, of their offers on the table
        // and of ours, at their edges, or anywhere.
        "diplomacy-x" => int(match edge {
            Some(e) => [0x2C, 0x319, 0x13C, 0x206][e],
            None => match cx.rng.randrange_to(8) {
                0 => cx.rng.choice(&[0x2B, 0x2C, 0xF1, 0xF2, 0x318, 0x319, 0x3DE, 0x3DF, 0x13B, 0x13C, 0x205, 0x206, 0x2CE, 0x2CF]),
                1 | 2 => cx.rng.randrange(0x2C, 0xF2),
                3 | 4 => cx.rng.randrange(0x319, 0x3DF),
                5 => cx.rng.randrange(0x13C, 0x206),
                6 => cx.rng.randrange(0x205, 0x2CF),
                _ => cx.rng.randrange(0, 1024),
            },
        }),
        // In the lists' rows, the table's, at their edges, or anywhere.
        "diplomacy-y" => int(match edge {
            Some(e) => [0xE4, 0x266, 0x1CC, 0x21B][e],
            None => match cx.rng.randrange_to(8) {
                0 => cx.rng.choice(&[0xE3, 0xE4, 0x226, 0x227, 0x228, 0x266, 0x267, 0x1CB, 0x1CC, 0x21B, 0x21C]),
                1 | 2 | 3 => cx.rng.randrange(0xE4, 0x228),
                4 | 5 | 6 => cx.rng.randrange(0x1CC, 0x21C),
                _ => cx.rng.randrange(0, 768),
            },
        }),
        _ => panic!("diplomacy_window: no kind {base}"),
    }
}
