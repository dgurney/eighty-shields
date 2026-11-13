//! The military advisor's unit rows (civ3/ui/advisor_military_rows.cpp): MSVC 6's vector<UnitRow>.
//!
//! - unit-rows: a table of rows as the advisor's list by type leaves it (military_advisor_list_by_type,
//!   civ3/ui/advisor_military_lists.cpp): none, or some rows with room for more, each row a vector of unit
//!   ids, the count of them it uses, its type and whether it is listed; then the table's own three fields;
//! - unit-rows-from, unit-rows-to: a range of the last table's rows, the second at or after the first
//!   (unit-rows-first: the same of a table of its own, where the function takes no table);
//! - unit-rows-at: a place in the last table, its end included;
//! - unit-rows-count: how many rows a fill makes, or how many a resize leaves; unit-rows-more: how many an
//!   insert adds, one at least;
//! - unit-row: a row of its own, as the tables' rows are, which the copies take as their value;
//! - unit-row-place: new memory for rows, as operator_new gives the vector (unit-row-place-or-null: or
//!   none, where it ran out);
//! - unit-rows-dest-end: the end of rows of their own, at least as many as the last range, that a
//!   backward copy assigns.

use civ3_gen::args::{Kind, Val};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::place as place_bytes;
use civ3_gen_world::cx::Cx;

const ROW: i64 = 0x1C;
// The most rows a new block takes in a test: the inserts' and fills' counts stay below it.
const ROOM: i64 = 48;

#[derive(Clone, Copy)]
struct Table {
    first: i64,
    n: i64,
}
#[derive(Clone, Copy)]
struct From(i64);
#[derive(Clone, Copy)]
struct RangeLength(i64);

/// A row's bytes: its allocator's byte (what its maker's frame held), its ids with room for more or no
/// vector, the count it uses of them, its type or -1, and whether it is listed.
fn row(cx: &mut Cx) -> R<Vec<u8>> {
    let ids = cx.rng.choice(&[0, 0, 1, 3, 10]);
    let room = ids + cx.rng.choice(&[0, 0, 2, 10]);
    let (first, last, end) = if room == 0 && cx.rng.random() < 0.5 {
        (0, 0, 0)
    } else {
        let values: Vec<i64> = (0..room.max(1)).map(|_| cx.rng.randrange(0, 0x2000)).collect();
        let at = place_bytes(cx, &words(&values))?;
        (at, at + 4 * ids, at + 4 * room)
    };
    let used = if ids == 0 { 0 } else { cx.rng.randrange(0, ids + 1) };
    let row_type = cx.rng.randrange(-1, 30);
    let mut bytes = vec![cx.rng.randrange_to(256) as u8, 0, 0, 0];
    bytes.extend_from_slice(&words(&[first, last, end, used, row_type]));
    bytes.extend_from_slice(&[cx.rng.randrange_to(2) as u8, 0, 0, 0]);
    Ok(bytes)
}

fn rows_block(cx: &mut Cx, n: i64, room: i64) -> R<i64> {
    let mut bytes = Vec::new();
    for _ in 0..n {
        bytes.extend_from_slice(&row(cx)?);
    }
    bytes.resize((ROW * room) as usize, 0);
    place_bytes(cx, &bytes)
}

fn table(cx: &mut Cx) -> R<i64> {
    let n = cx.rng.choice(&[0, 1, 2, 5, 17, 24]);
    let room = n + cx.rng.choice(&[0, 0, 1, 4]);
    let first = if room == 0 && cx.rng.random() < 0.5 { 0 } else { rows_block(cx, n, room.max(1))? };
    let (last, end) = if first == 0 { (0, 0) } else { (first + ROW * n, first + ROW * room) };
    let player = cx.rng.randrange(-1, 4);
    let listed = cx.rng.randrange(0, n.max(1) + 1);
    let mut bytes = vec![cx.rng.randrange_to(256) as u8, 0, 0, 0];
    bytes.extend_from_slice(&words(&[first, last, end]));
    bytes.extend_from_slice(&[cx.rng.randrange_to(2) as u8, 0, 0, 0]);
    bytes.extend_from_slice(&words(&[listed, player]));
    let at = place_bytes(cx, &bytes)?;
    cx.ctx.set(Table { first, n: if first == 0 { 0 } else { n } });
    Ok(at)
}

fn last_table(cx: &Cx) -> Table {
    *cx.ctx.get::<Table>().expect("a place in a table needs its table before it")
}

fn value(cx: &mut Cx, k: &Kind, edge: Option<usize>) -> R<Val> {
    hold_allocations(cx);
    match k.base {
        "unit-rows" => int(table(cx)?),
        "unit-rows-from" | "unit-rows-first" => {
            if k.base == "unit-rows-first" {
                table(cx)?;
            }
            let t = last_table(cx);
            let i = match edge {
                Some(0) => 0,
                _ => cx.rng.randrange(0, t.n + 1),
            };
            cx.ctx.set(From(i));
            int(t.first + ROW * i)
        }
        "unit-rows-to" => {
            let t = last_table(cx);
            let from = cx.ctx.get::<From>().expect("a range's end needs its start").0;
            let i = match edge {
                Some(0) => t.n,
                _ => cx.rng.randrange(from, t.n + 1),
            };
            cx.ctx.set(RangeLength(i - from));
            int(t.first + ROW * i)
        }
        "unit-rows-at" => {
            let t = last_table(cx);
            let i = match edge {
                Some(0) => t.n,
                Some(_) => 0,
                None => cx.rng.randrange(0, t.n + 1),
            };
            int(t.first + ROW * i)
        }
        "unit-rows-count" => {
            let t = cx.ctx.get::<Table>().copied().unwrap_or(Table { first: 0, n: 0 });
            let n = match edge {
                Some(0) => 0,
                _ => cx.rng.choice(&[0, 1, 2, 3, 7, 20, t.n, t.n + 1, (t.n - 1).max(0)]),
            };
            int(n)
        }
        // What an insert adds: its callers insert only where the table has fewer rows than the unit types
        // (military_advisor_construct, unit_rows_reset), the types less the rows, one at least.
        "unit-rows-more" => int(match edge {
            Some(_) => 1,
            None => cx.rng.choice(&[1, 2, 3, 7, 20]),
        }),
        "unit-row" => {
            let bytes = row(cx)?;
            int(place_bytes(cx, &bytes)?)
        }
        "unit-row-place" => int(place_bytes(cx, &vec![0; (ROW * ROOM) as usize])?),
        "unit-row-place-or-null" => {
            if cx.rng.random() < 0.15 {
                int(0)
            } else {
                int(place_bytes(cx, &vec![0; ROW as usize])?)
            }
        }
        "unit-rows-dest-end" => {
            let need = cx.ctx.get::<RangeLength>().map_or(0, |r| r.0);
            let n = need + cx.rng.choice(&[0, 0, 1, 3]);
            let first = rows_block(cx, n, n.max(1))?;
            int(first + ROW * n)
        }
        _ => panic!("advisor_military_rows: no kind {}", k.base),
    }
}

pub fn module() -> Module {
    let kinds = [
        ("unit-rows", 1),
        ("unit-rows-from", 1),
        ("unit-rows-first", 1),
        ("unit-rows-to", 1),
        ("unit-rows-at", 2),
        ("unit-rows-count", 1),
        ("unit-rows-more", 1),
        ("unit-row", 1),
        ("unit-row-place", 1),
        ("unit-row-place-or-null", 1),
        ("unit-rows-dest-end", 1),
    ]
    .iter()
    .map(|(name, edges)| KindDecl::new(name, *edges))
    .collect();
    common::module("advisor_military_rows", kinds, |cx, k: &Kind, edge| value(cx, k, edge))
}
