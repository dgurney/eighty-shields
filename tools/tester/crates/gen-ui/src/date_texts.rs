//! The dates' texts (civ3/game/dates.cpp):
//!
//! - texted-date: a Date (game.h) of years, months or weeks, as dates.rs's date kind makes them,
//!   now and then of another unit, which a date takes from the GAME record's base_time_unit that
//!   its reader takes unchecked (biq_game_setup_read, 0x005e26e0; docs/re/departures.md, "A Mayan
//!   date of no unit"), with its own text at 0x1c as the last formatting of it left it, and the
//!   GAME section's time scale;
//! - date-out: the text a date's is appended to: empty or a few words, with room for the date's;
//! - date-mayan-text: a global text of the Mayan calendar's, as a date's last formatting left it;
//! - date-temp-text: temp_str before a date is appended to it;
//! - date-time-unit: the GAME section's time unit of its dates, 0 to 2, with its time scale.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place_sparse;
use civ3_gen_world::cx::Cx;

const DATE_SIZE: usize = 0x70;
const DATE_TEXT: usize = 0x1C;
const DATE_UNIT: usize = 0x5C;
const OUT_ROOM: i64 = 0x200;

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    if k.base == "date-mayan-text" {
        // A Mayan text as the last date's formatting left it in its global (sprintf's), or none yet.
        let text: &[u8] = edge_or_choice(cx, edge, &[&b"\0"[..], b"12.18.16.2.6\0", b"8 Cumku 4 Ahau\0"]);
        let mut s = Sparse::new(text.len());
        s.put(0, text);
        return Ok(Val::Bytes(s));
    }
    if k.base == "date-temp-text" {
        // temp_str as the game's texts leave it before a date is appended: empty or a city's name.
        let text: &[u8] = edge_or_choice(cx, edge, &[&b"\0"[..], b"Rome, \0", b"Founded \0"]);
        let mut s = Sparse::new(text.len());
        s.put(0, text);
        return Ok(Val::Bytes(s));
    }
    if k.base == "date-time-unit" {
        // The GAME section's time unit of the dates, with its time scale (dates.rs's timescale).
        civ3_gen_rules::dates::timescale(cx.rng, cx.st, cx.places, None);
        return int(edge_or_choice(cx, edge, &[0, 1, 2]));
    }
    if k.base == "date-out" {
        let text: &[u8] = edge_or_choice(cx, edge, &[&b""[..], b"Founded ", b"Rome, "]);
        let at = place(cx, OUT_ROOM)?;
        let mut bytes = text.to_vec();
        bytes.push(0);
        cx.st.write(at, &bytes);
        return int(at);
    }
    let mut data = Sparse::new(DATE_SIZE);
    let unit = match edge {
        Some(e) => [0, 1, 2][e % 3],
        None if cx.rng.random() < 0.1 => cx.rng.choice(&[3, -1, 7]),
        None => cx.rng.choice(&[0, 0, 1, 2]),
    };
    let month = cx.rng.randrange_to(12);
    let week = cx.rng.randrange_to(52);
    let any = cx.rng.randrange(-4000, 2050);
    let year = cx.rng.choice(&[-4000, -1, 0, 1, any]);
    for (k, v) in [unit, month, week, year].into_iter().enumerate() {
        data.put(DATE_UNIT + 4 * k, &d(v));
    }
    let text: &[u8] = cx.rng.choice(&[&b"4000 BC\0"[..], b"\0", b"Week 3, 1941 AD\0"]);
    data.put(DATE_TEXT, text);
    let a = place_sparse(cx, &data)?;
    civ3_gen_rules::dates::timescale(cx.rng, cx.st, cx.places, None);
    int(a)
}

pub fn module() -> Module {
    let kinds = vec![KindDecl::new("texted-date", 3), KindDecl::new("date-out", 3), KindDecl::new("date-mayan-text", 3), KindDecl::new("date-temp-text", 3), KindDecl::new("date-time-unit", 3)];
    common::module("date_texts", kinds, value)
}
