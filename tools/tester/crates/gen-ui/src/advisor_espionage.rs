//! The espionage screen (civ3/ui/advisor_espionage.cpp).
//!
//! - espionage-form: the screen as its setup and its clicks leave it, over a spy's world (city_turn's
//!   espionage-screen), whose person on the screen is the spy's owner: the civilizations it met, the one
//!   selected and its cities the player knows, by the rows of the list; the mission, target, level and
//!   agent; the second surface, whose pixel of 8 bits tells the control under the pointer.
//! - espionage-form-base: the same at its second base (0x274).
//! - espionage-owner: the person on the screen, with the buildings' and techs' fields its queries read.
//! - espionage-row: the row the screen opens on: -1 or one of its civilizations'.
//! - espionage-city: a city of the world.
//! - espionage-x, espionage-y: where the pointer is, on the second surface's pixels or anywhere.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_checks::invariants;
use civ3_gen_controls::ui_parts::{begin, font_with};
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::drawing;
use civ3_gen_stubs::marks::hall_of_fame::HOF_IMAGE;
use civ3_gen_stubs::consts::ART_SIZE;
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

const FORM_SIZE: usize = 0x40A4;
const SURFACE: usize = 0x274;
const SURFACE_SIZE: usize = 0x2B8;
const BACKGROUND: usize = 0x574;
const OK: usize = 0x5A0;
const CLOSE: usize = 0xC74;
const ROW_SPRITES: usize = 0x1348;
const PLAIN: usize = 0x1500;
const CITY_ROW: usize = 0x13CC;
const FIRST_ROW: usize = 0x1584;
const FIRST_CITY: usize = 0x1588;
const ROWS_BAR: usize = 0x158C;
const CITIES_BAR: usize = 0x294C;
const CIV_COUNT: usize = 0x3D0C;
const CIVS: usize = 0x3D10;
const ROW_CITIES: usize = 0x3D90;
const CITY_COUNT: usize = 0x3DC4;
const HIT: usize = 0x3DC8;
const HOVER: usize = 0x4080;
const SELECTED: usize = 0x4084;
const TARGET: usize = 0x4088;
const MISSION: usize = 0x408C;
const LEVEL: usize = 0x4090;
const AGENT: usize = 0x4094;
const CURSOR_SET: usize = 0x4098;
const CHOSEN: usize = 0x409C;
const OPEN: usize = 0x40A0;
const PLAYER_CONTACT: i64 = 0xEB0;
const PLAYER_ESPIONAGE: i64 = 0x1848;
const ESPIONAGE_SIZE: i64 = 0x3C;
const TILE_EXPLORED: i64 = 0x58;
const CITY_NAME: i64 = 0x1E0;
const GAME_PLAYER_BITS: i64 = 0x68;
const GAME_PER_TECH: i64 = 0x4F4;
const BUILDING_SIZE: i64 = 0x110;
const BUILDING_TECH: i64 = 0xDC;
const BUILDING_FLAGS: i64 = 0xF4;
const PEDIA_ENTRIES: i64 = 0x9178;
const PEDIA_LINKS: usize = 0x800;
const EXPERIENCE_LEVELS: usize = 8;
const SCENARIO_ESPIONAGE: i64 = 0xBC0;
const ESPN_SIZE: i64 = 0xEC;
const ESPN_NAME: i64 = 0x84;
const ESPN_PERFORMED_BY: i64 = 0xE4;
const EDGE_KEYS: [i64; 10] = [0x3B, 0x3C, 0x20, 0x21, 0x29, 0x36, 0x37, 0x38, 0, 0xFF];

/// What the screen's kinds tell each other.
struct Screen {
    civs: i64,
}

/// The second surface, which its setup filled and the drawing keyed: live, of 8 by 8 pixels of 8 bits all
/// holding the control's key.
fn hit_surface(cx: &mut Cx, data: &mut Sparse, key: i64) -> R<()> {
    let s = drawing::value_int(cx, "drawing-surface-pixels", Some(2))?;
    let jgl = word(cx, s + 4);
    let fmt = word(cx, jgl + 0x18);
    cx.st.write(fmt, &d(8));
    let pixels = word(cx, jgl + 0x20);
    cx.st.write(pixels, &[key as u8; 0x100]);
    data.put(HIT, &read(cx, s, SURFACE_SIZE));
    Ok(())
}

/// What a player's knowledge of a building reads: the techs' bits of the players that know them (one word per
/// TECH record) and each building's flags and tech: none, the count (which no one can know) or a tech.
fn building_needs(cx: &mut Cx) -> R<()> {
    let q = cx.ctx.get::<CityQuery>().expect("a spy's world").clone();
    let count = cx.st.read_word32(cx.places["scenario_tech_count"]).unwrap_or(0);
    if count <= 0 {
        cx.st.write32(cx.places["scenario_tech_count"], 4);
    }
    let count = count.max(4);
    let bits: Vec<i64> = (0..count).map(|_| cx.rng.choice(&[0, -1, 0xF, 0x10])).collect();
    let techs = place_bytes(cx, &words(&bits))?;
    cx.st.write(cx.places["game"] + GAME_PER_TECH, &d(techs));
    if q.buildings_at != 0 {
        for b in 0..q.n {
            let at = q.buildings_at + BUILDING_SIZE * b;
            let tech = cx.rng.randrange_to(count);
            cx.st.write(at + BUILDING_TECH, &d(cx.rng.choice(&[-1, count, tech, tech])));
            cx.st.write(at + BUILDING_FLAGS, &d(cx.rng.choice(&[0, 0x80, 0x80, 0xFF])));
        }
    }
    Ok(())
}

/// The Civilopedia's entries and the buildings' needs, which the foreign advisor's screen reads too.
pub fn pedia_and_needs(cx: &mut Cx) -> R<()> {
    let mut entry = Sparse::new(0x10);
    entry.put(0, &d(table(cx, &[(0x10, "thiscall3")])?));
    entry.put(4, b"Rome\0");
    let entry = place_sparse(cx, &entry)?;
    let links = place_bytes(cx, &words(&[entry; PEDIA_LINKS]))?;
    cx.st.write(cx.places["civilopedia"] + PEDIA_ENTRIES, &d(links));
    building_needs(cx)
}

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    let me = cx.ctx.screen_player.expect("an espionage-form needs an espionage-screen before it");
    let players = cx.places["players"];
    let q = cx.ctx.get::<CityQuery>().expect("a spy's world").clone();
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x8, "thiscall0"), (0x110, "window_run"), (0x124, "thiscall0")])?));
    let control = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x170, "thiscall0")])?;
    for at in [OK, CLOSE, ROWS_BAR, CITIES_BAR] {
        data.put(at, &d(control));
    }
    // The background's size, as the art cuts it, of which the screen is centred; a button's.
    data.put(BACKGROUND, &[0; 0x2C]);
    data.put(BACKGROUND + 0x18, &words(&[1024, 768]));
    // Its sprites, as the art cuts them: no deferred path, no jgl sprite of their own here.
    data.put(ROW_SPRITES, &[0; FIRST_ROW - ROW_SPRITES]);
    data.put(PLAIN + 0x18, &words(&[0x18, 0x18]));
    data.put(CITY_ROW + 0x1C, &d(0x18));
    // The surface it draws to.
    data.put(SURFACE + 0x5C, &d(font_with(cx, false)?));
    // The art pcx_read's stub gives (marks::hall_of_fame::HOF_IMAGE): the background's size.
    let image = table(cx, &[(0xD8, "art_size"), (0xDC, "art_size")])?;
    let mut bytes = d(image).to_vec();
    bytes.resize(0x40, 0);
    let at = place_bytes(cx, &bytes)?;
    cx.st.write(HOF_IMAGE, &d(at));
    cx.st.write(ART_SIZE, &d(cx.rng.choice(&[22, 50, 100, 200])));

    // The player's contact, both ways, whom the screen lists.
    let m = invariants::contacts(cx.rng, &mut |_| 0, 0.75, invariants::PLAYERS);
    for (p, row) in m.iter().enumerate() {
        cx.st.write(players + invariants::PLAYER_SIZE * p as i64 + PLAYER_CONTACT, &words(row));
    }
    let bits = read32(cx.st, cx.places["game"] + GAME_PLAYER_BITS);
    let civs: Vec<i64> = (1..32).filter(|p| *p != me && bits >> p & 1 != 0 && m[me as usize][*p as usize] & 1 != 0).collect();
    for k in 0..32 {
        data.put(CIVS + 4 * k, &d(civs.get(k).copied().unwrap_or(-1)));
    }
    data.put(CIV_COUNT, &d(civs.len() as i64));
    let selected = if civs.is_empty() { -1 } else { cx.rng.randrange_to(civs.len() as i64) };
    data.put(SELECTED, &d(selected));
    let civ = if selected == -1 { -1 } else { civs[selected as usize] };
    // A civilization that was destroyed in a network game while the screen was shown: not in the game any more.
    if civ > 0 && cx.rng.random() < 0.05 {
        cx.st.write32(cx.places["game"] + GAME_PLAYER_BITS, bits & !(1 << civ));
    }
    data.put(CHOSEN, &d(civ));
    data.put(FIRST_ROW, &d(cx.rng.randrange_to((civs.len() as i64 - 9).max(1))));
    // The two agents: the slot that says whether the player has one.
    let e = players + invariants::PLAYER_SIZE * me + PLAYER_ESPIONAGE;
    for k in 0..2 {
        let t = table(cx, &[(0x14, "thiscall0")])?;
        cx.st.write(e + ESPIONAGE_SIZE * k, &d(t));
        cx.st.write(e + ESPIONAGE_SIZE * k + 0x1C, &d(me));
        cx.st.write(e + ESPIONAGE_SIZE * k + 0x28, &d(k + 1));
    }

    // The cities of the selected civilization the player has explored, which the list shows from its first:
    // those whose tile it has explored once every city's is set, as cities can share a tile here.
    for id in &q.listed {
        let i = *id as usize;
        let seen = cx.rng.random() < 0.7;
        let at = q.city_tiles[i] + TILE_EXPLORED;
        let v = cx.st.read_word32(at).unwrap_or(0);
        cx.st.write32(at, if seen { v | 1 << me } else { v & !(1 << me) });
        cx.st.write(q.cities[i] + CITY_NAME, b"City\0");
    }
    let known: Vec<i64> = q.listed.iter().copied().filter(|id| {
        let i = *id as usize;
        q.city_owners[i] == civ && cx.st.read_word32(q.city_tiles[i] + TILE_EXPLORED).unwrap_or(0) >> me & 1 != 0
    }).collect();
    let first = cx.rng.randrange_to((known.len() as i64 - 12).max(1));
    data.put(FIRST_CITY, &d(first));
    data.put(CITY_COUNT, &d(known.len() as i64));
    for k in 0..13 {
        let city = known.get(first as usize + k).copied().unwrap_or(-1);
        data.put(ROW_CITIES + 4 * k, &d(city));
    }
    // The mission and its target, level and agent, or none yet.
    let mission = if civ == -1 { -1 } else { cx.rng.choice(&[-1, 0, 1, 2, 3, 4, 5, 6, 7, 8]) };
    data.put(MISSION, &d(mission));
    let target = match mission {
        -1 => -1,
        1 | 6 | 7 => {
            let mut any = vec![-1];
            any.extend(&known);
            cx.rng.choice(&any)
        }
        _ => read32(cx.st, players + invariants::PLAYER_SIZE * civ + invariants::PLAYER_CAPITAL),
    };
    data.put(TARGET, &d(target));
    data.put(LEVEL, &d(if target == -1 { -1 } else { cx.rng.choice(&[-1, 0, 1, 2]) }));
    data.put(AGENT, &d(if civ == -1 { -1 } else { cx.rng.choice(&[-1, 0, 1]) }));
    data.put(CURSOR_SET, &[cx.rng.randrange_to(2) as u8]);
    data.put(OPEN, &[1]);
    // What the pointer is over: a key the drawing gave, or none.
    let mut keys = vec![0xFF, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C];
    keys.extend(0x20..0x29);
    keys.extend((0..known.len().min(13) as i64).map(|k| 0x29 + k));
    keys.extend(0..civs.len() as i64);
    if civs.is_empty() {
        keys = vec![0xFF, 0x3C];
    }
    // Each kind of control in the edge states, as far as this state has one, and now and then the two
    // buttons, which start a mission and open the screen anew.
    let key = match edge {
        Some(e) if keys.contains(&EDGE_KEYS[e]) => EDGE_KEYS[e],
        _ if civ != -1 && cx.rng.random() < 0.25 => cx.rng.choice(&[0x3B, 0x3B, 0x3C]),
        _ => cx.rng.choice(&keys),
    };
    data.put(HOVER, &d(cx.rng.choice(&[-1, 0, 0x20, 0x3C])));
    hit_surface(cx, &mut data, key)?;
    // The Civilopedia's entries by their links: one, with its name and its picture's slot.
    pedia_and_needs(cx)?;
    // The missions whole with their names: the world places only the fields it reads of each, whose
    // records overlap what else it placed.
    let records = read32(cx.st, cx.places["scenario"] + SCENARIO_ESPIONAGE);
    let mut whole = Sparse::new((ESPN_SIZE * 9) as usize);
    for k in 0..9 {
        let at = ESPN_SIZE * k;
        whole.put((at + ESPN_NAME) as usize, b"Steal Plans\0");
        whole.put((at + ESPN_PERFORMED_BY) as usize, &read(cx, records + at + ESPN_PERFORMED_BY, 8));
    }
    let at = place_sparse(cx, &whole)?;
    cx.st.write(cx.places["scenario"] + SCENARIO_ESPIONAGE, &d(at));
    // The experience levels' names (0x2c bytes each, the name at 4), which the governments' spy levels index.
    let mut levels = Sparse::new(0x2C * EXPERIENCE_LEVELS);
    for k in 0..EXPERIENCE_LEVELS {
        levels.put(0x2C * k + 4, b"Regular\0");
    }
    let at = place_sparse(cx, &levels)?;
    cx.st.write(cx.places["scenario_experience"], &d(at));
    let at = place_sparse(cx, &data)?;
    cx.ctx.set(Screen { civs: civs.len() as i64 });
    Ok(at)
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "espionage-form" => int(form(cx, edge)?),
        "espionage-form-base" => int(form(cx, edge)? + SURFACE as i64),
        "espionage-row" => {
            let n = cx.ctx.get::<Screen>().expect("an espionage-row needs an espionage-form before it").civs;
            let row = match edge {
                Some(0) => -1,
                _ if n == 0 => -1,
                _ => cx.rng.randrange(-1, n),
            };
            int(row)
        }
        "espionage-owner" => {
            let me = cx.ctx.screen_player.expect("an espionage-owner needs an espionage-screen before it");
            building_needs(cx)?;
            int(cx.places["players"] + invariants::PLAYER_SIZE * me)
        }
        "espionage-city" => {
            let q = cx.ctx.get::<CityQuery>().expect("a spy's world").clone();
            int(q.cities[cx.rng.choice(&q.listed) as usize])
        }
        // Off the second surface's 8 by 8 pixels its pixel reads as the first row's, which needs a row.
        "espionage-x" | "espionage-y" if cx.ctx.get::<Screen>().is_some_and(|s| s.civs == 0) => int(cx.rng.randrange_to(8)),
        "espionage-x" => int(cx.rng.choice(&[0, 3, 7, 0x180, 0x184, 0x200, 0x2A8, 0x3FF])),
        "espionage-y" => int(cx.rng.choice(&[0, 3, 7, 0x5E, 0x5F, 0x100, 0x1BF, 0x2FF])),
        _ => panic!("advisor_espionage: no kind {base}"),
    }
}

const GUESTS: &[&str] = &["thiscall0", "thiscall1", "thiscall3", "art_size"];

pub fn module() -> Module {
    let form_names: Vec<&'static str> = distinct(&[GUESTS, drawing::GUEST_NAMES].concat());
    let form_names: &'static [&'static str] = form_names.leak();
    let kinds = vec![
        kind("espionage-form", EDGE_KEYS.len() as i64, form_names).wide(),
        kind("espionage-form-base", EDGE_KEYS.len() as i64, form_names).wide(),
        KindDecl::new("espionage-owner", 1),
        KindDecl::new("espionage-row", 2),
        KindDecl::new("espionage-city", 1),
        KindDecl::new("espionage-x", 1),
        KindDecl::new("espionage-y", 1),
    ];
    common::module("advisor_espionage", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    })
}
