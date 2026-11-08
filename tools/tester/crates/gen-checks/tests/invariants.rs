//! The game's invariants that every overrides state keeps (Invariants in unit.py), and
//! the question whether a state wrote the wars' rows (TesterOverrides.test_war_row_intersections).

use civ3_gen::harness::{DATA, GenError};
use civ3_gen::pack::pack;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::State;
use civ3_gen_checks::invariants::*;
use civ3_gen_checks::memory::Memory;
use std::collections::HashMap;

const THE_PLAYERS: i64 = 0x21100000;
const GAME: i64 = 0x21200000;
const SCENARIO: i64 = 0x21300000;
const CITIES: i64 = 0x21400000;

fn places() -> Places {
    let named = [("players", THE_PLAYERS), ("game", GAME), ("scenario", SCENARIO), ("city_list", CITIES)];
    Places::new(&named.map(|(n, a)| (n.to_owned(), a)).into_iter().collect::<HashMap<_, _>>())
}

/// The invariant the state breaks, by its name.
fn broken(st: &State, placed: &[(i64, i64)]) -> Option<String> {
    match check(st, &places(), placed, &mut Memory::default()) {
        Ok(()) => None,
        Err(GenError::Invalid(why)) => Some(why.split_once(':').expect("an invariant's name").0.to_owned()),
        Err(other) => panic!("{other:?}"),
    }
}

fn section(name: &str) -> (i64, i64, i64) {
    let (_, count, array, size) = SECTIONS.iter().find(|s| s.0 == name).unwrap();
    (*count, *array, *size)
}

#[test]
fn war_row_intersections() {
    let first = 0x21000000;
    let rows: Vec<i64> = (0..PLAYERS as i64).map(|p| first + p * PLAYER_SIZE).collect();
    let mut rng = Random::from_int(1);
    let mut places: Vec<i64> = Vec::new();
    for r in &rows {
        for x in [*r, r + PLAYERS as i64] {
            places.extend([x - 1, x, x + 1]);
        }
    }
    places.extend((0..100).map(|_| first + rng.randrange(-0x10000, 0x50000)));
    for a in places {
        for n in [0i64, 1, 4, 32, 0x2100] {
            let mut st = State::default();
            st.write(a, &vec![0; n as usize]);
            let want = rows.iter().any(|r| a < r + PLAYERS as i64 && *r < a + n);
            assert_eq!(st.overlaps_rows(first, PLAYER_SIZE, PLAYERS as i64, PLAYERS as i64), want, "{a:#x} {n:#x}");
        }
    }
}

#[test]
fn wars() {
    let mut st = State::default();
    for (p, row) in civ3_gen_checks::invariants::wars(&mut Random::from_int(1), 0.5, PLAYERS).iter().enumerate() {
        st.write(THE_PLAYERS + PLAYER_SIZE * p as i64 + PLAYER_AT_WAR, row);
    }
    assert_eq!(broken(&st, &[]), None);
    st.write(THE_PLAYERS + PLAYER_SIZE * 3 + PLAYER_AT_WAR + 3, b"\x01");
    assert_eq!(broken(&st, &[]).as_deref(), Some("war-with-itself"));
    let mut st = State::default();
    st.write(THE_PLAYERS + PLAYER_SIZE + PLAYER_AT_WAR + 2, b"\x01");
    assert_eq!(broken(&st, &[]), None); // player 2's toward 1 is the fill's
    st.write(THE_PLAYERS + PLAYER_SIZE * 2 + PLAYER_AT_WAR + 1, b"\x00");
    assert_eq!(broken(&st, &[]).as_deref(), Some("war-mutual"));
    // Not in the game, not checked.
    st.write(GAME + GAME_PLAYER_BITS, &pack("<I", &[0b11]));
    assert_eq!(broken(&st, &[]), None);
}

#[test]
fn contact_bits() {
    let mut st = State::default();
    let mut rng = Random::from_int(2);
    let m = contacts(&mut rng, &mut |rng| rng.getrandbits(32), 0.75, PLAYERS);
    for (p, row) in m.iter().enumerate() {
        let bytes: Vec<u8> = row.iter().flat_map(|v| (*v as u32).to_le_bytes()).collect();
        st.write(THE_PLAYERS + PLAYER_SIZE * p as i64 + PLAYER_CONTACT, &bytes);
    }
    assert_eq!(broken(&st, &[]), None);
    assert!((0..32).any(|p| (0..32).any(|q| m[p][q] != m[q][p])), "the bits but contact are each side's");
    st.write(THE_PLAYERS + PLAYER_SIZE * 4 + PLAYER_CONTACT + 4 * 5, &pack("<I", &[m[5][4] ^ 1]));
    assert_eq!(broken(&st, &[]).as_deref(), Some("contact-mutual"));
}

#[test]
fn section_array() {
    let (count, array, size) = section("TECH");
    let mut st = State::default();
    st.write(SCENARIO + count, &pack("<i", &[3]));
    st.write(SCENARIO + array, &pack("<I", &[DATA + 0x1000]));
    assert_eq!(broken(&st, &[]).as_deref(), Some("section-array"));
    let records = DATA + 0x1000;
    assert_eq!(broken(&st, &[(records, records + 3 * size)]), None);
    // Only the fields the code reads, apart (unit_queries.place_strided).
    let fields: Vec<(i64, i64)> = (0..3).map(|k| (records + size * k + 8, records + size * k + 12)).collect();
    assert_eq!(broken(&st, &fields), None);
    assert_eq!(broken(&st, &[(records, records + 2 * size)]).as_deref(), Some("section-array"));
    st.write(SCENARIO + array, &[0; 4]);
    assert_eq!(broken(&st, &[]), None);
    st.write(SCENARIO + count, &pack("<i", &[-1]));
    assert_eq!(broken(&st, &[]).as_deref(), Some("section-count"));
}

#[test]
fn ids() {
    let count = section("GOVT").0;
    let mut st = State::default();
    st.write(GAME + GAME_PLAYER_BITS, &pack("<I", &[1]));
    st.write(SCENARIO + count, &pack("<i", &[2]));
    st.write(THE_PLAYERS + PLAYER_GOVERNMENT, &pack("<i", &[1]));
    assert_eq!(broken(&st, &[]), None);
    st.write(THE_PLAYERS + PLAYER_SIZE + PLAYER_GOVERNMENT, &pack("<i", &[5]));
    assert_eq!(broken(&st, &[]), None); // player 1 is not in the game
    st.write(THE_PLAYERS + PLAYER_GOVERNMENT, &pack("<i", &[2]));
    assert_eq!(broken(&st, &[]).as_deref(), Some("player-government"));
    // A city in the list is its slot's, of a player.
    let mut st = State::default();
    let city = DATA + 0x2000;
    st.write(CITIES + LIST_SLOTS, &pack("<I", &[DATA + 0x1000]));
    st.write(CITIES + LIST_LAST, &pack("<i", &[1]));
    st.write(DATA + 0x1000, &pack("<iIiI", &[-1, 0, -1, city + ITEM_BASE]));
    let placed = [(DATA + 0x1000, DATA + 0x1010), (city, city + 0x544)];
    assert_eq!(broken(&st, &[]).as_deref(), Some("list-object"));
    st.write(city + OBJECT_ID, &pack("<i", &[0]));
    assert_eq!(broken(&st, &placed).as_deref(), Some("list-id"));
    st.write(city + OBJECT_ID, &pack("<i", &[1]));
    st.write(city + CITY_OWNER, b"\x20");
    assert_eq!(broken(&st, &placed).as_deref(), Some("city-owner"));
    st.write(city + CITY_OWNER, b"\x1f");
    assert_eq!(broken(&st, &placed), None);
    st.write(CITIES + LIST_LAST, &pack("<i", &[2]));
    assert_eq!(broken(&st, &placed).as_deref(), Some("list-slots"));
}

#[test]
fn registered() {
    let mut st = State::default();
    register(&mut st, "player", DATA + 0x100);
    st.write(DATA + 0x100 + PLAYER_ID, &pack("<i", &[0x101]));
    assert_eq!(broken(&st, &[]).as_deref(), Some("player-id"));
}
