//! The domestic advisor's screen (civ3/ui/advisor_domestic.cpp).
//!
//! - domestic-form: the screen over a city-world, with the cities and fields advisor_culture gives: the
//!   player it shows, its rows as its list function leaves them (the ids, -1 after them), its sort's state,
//!   its hover's, its labels' lines, its boxes and regions as its init lays them, its art and its bar, the
//!   advisors' common background and window, and the cultural screen whose city a right click chooses;
//! - domestic-surface: the same screen's surface's place, where the second vtable's thunk is called;
//! - domestic-form-global: the same screen at its global (domestic_advisor), which the advisors' words read;
//! - domestic-x, domestic-y: a place on the screen, mostly on a row, a header, a slider or a button;
//! - domestic-order-city: a city building a record of the world, or nothing;
//! - domestic-player: the player the panel asks about.

use civ3_gen::args::{Kind, Val};
use civ3_gen::harness::GenError;
use civ3_gen::state::{Placed, Sparse};
use civ3_gen_cities::city_turn::{citizens, ctzn_records, CITY_CITIZENS, CTZNS};
use civ3_gen_controls::ui_parts::{begin, font};
use civ3_gen_core::registry::{Hook, KindDecl, Module, Phase};
use civ3_gen_engine::common::{self, *};
use civ3_gen_units::city_queries::{self as cq, CityQuery};
use civ3_gen_units::unit_queries as uq;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

use crate::advisor_culture::{stale_row, player_culture, advisors_window, background, building_fields, city_fields, jgl_surface, regions_of, shown_cities, ROWS_MOST};

const FORM_SIZE: usize = 0x7C10;
const SURFACE: usize = 0x274;
const ROW_BOXES: usize = 0x3D94;
const ORDER_BOXES: usize = 0x3E24;
const TIP_ROW: usize = 0x3EF8;
const TIP_CITIZEN: usize = 0x3F0C;
const TOP: usize = 0x401C;
const REGIONS: usize = 0x4020;
const IDS: usize = 0x4080;
const SCIENCE_BOX: usize = 0x4480;
const DRAGGING: usize = 0x44D8;
const TIPS: usize = 0x44DA;
const ASCENDING: usize = 0x44E4;
const COLUMN: usize = 0x455C;
const CURSOR_SET: usize = 0x4564;
const HOVERED: usize = 0x4568;
const ORDER_HOVER: usize = 0x456C;
const BUTTON_ART: usize = 0x459C;
const BAR: usize = 0x45A8;
const BAR_POSITION: usize = 0x4B34;
const TRACKS: usize = 0x59A8;
const ART: [usize; 2] = [0x59C8, 0x59CC];
const PANEL_SHOWN: usize = 0x7BF4;
const PANEL: usize = 0x7BF8;
const KEEPS_ART: usize = 0x7C04;
const LABELS: [usize; 41] = [0x377C, 0x3880, 0x11E8, 0x10E4, 0x2C50, 0x2D54, 0x2E58, 0x6BC, 0x8C4, 0x7C0, 0x9C8, 0x1F1C, 0x2020, 0x1E18, 0x232C, 0xBD0, 0xCD4, 0xDD8, 0xEDC, 0xACC, 0x12EC, 0x2228, 0x1904, 0x1800, 0x14F4, 0x1A08, 0x1B0C, 0x1C10, 0x15F8, 0x16FC, 0x1D14, 0x2430, 0x2534, 0x2638, 0x273C, 0x2944, 0x2A48, 0x2B4C, 0x3984, 0x3A88, 0x5B8];
const PLAYER_SIZE: i64 = 0x20E4;
const CITY_TOP: i64 = 0x131;

/// The records and fields what it asks of a player reads: the governments (a name at 0x2c, as their reader
/// leaves it), the techs' flags for what lets it mobilize (0x20), who knows them, and its rates, which add up to
/// at most 10 (the sliders' own check), and every player's id, as the turn's loops walk them all.
fn player_world(cx: &mut Cx, player: i64) -> R<()> {
    // As many as every player's government needs, as the scenario's records are all players' (the players'
    // governments index them): those past the player's own of a generator of their own, so that the rest of the
    // world stays as it was.
    let governments = cx.places["players_government"];
    let own = read32(cx.st, governments + PLAYER_SIZE * player) + 1;
    let most = (0..32).filter_map(|k| cx.st.read_word32(governments + PLAYER_SIZE * k)).map(|g| g as i32 as i64 + 1).max();
    let n = own.max(most.unwrap_or(0));
    let mut others = civ3_gen::random::Random::from_bytes(&n.to_le_bytes());
    let mut records = Sparse::new(0x1E8 * n as usize);
    for k in 0..n {
        let rng = if k < own { &mut *cx.rng } else { &mut others };
        let at = (0x1E8 * k) as usize;
        records.put(at + 0x1D0, &words(&[rng.choice(&[-1, 0]), 0, 0, 1, 2]));
        records.put(at + 0x14, &d(rng.randrange_to(2)));
        records.put(at + 0x2C, b"Monarchy\0");
        // Its rates' cap, as the install's GOVT records have it, which the sliders keep within.
        records.put(at + 0x1BC, &d(civ3_gen_checks::real_biq::field_value(rng, "GOVT", 0x1BC, 4, true, None)?));
    }
    let at = place_sparse(cx, &records)?;
    cx.st.write(cx.places["scenario_governments"], &d(at));
    let techs = read32(cx.st, cx.places["scenario_tech_count"]);
    let mut records = Sparse::new(0x74 * techs.max(1) as usize);
    for k in 0..techs as usize {
        records.put(0x74 * k + 0x68, &d(cx.rng.choice(&[0, 0, 0x20])));
    }
    let at = place_sparse(cx, &records)?;
    cx.st.write(cx.places["scenario_techs"], &d(at));
    let players = cx.places["players"];
    for k in 0..32 {
        cx.st.write(players + PLAYER_SIZE * k + 0x1C, &d(k));
        for other in 0..32 {
            let v = cx.rng.choice(&[0, 0, 0, 3, 10]);
            cx.st.write(players + PLAYER_SIZE * k + 0xE30 + 4 * other, &d(v));
        }
    }
    // The difficulty's free units, of the game's level.
    let mut level = Sparse::new(0x7C);
    // For the advisors' words, which weigh a city's food against its cost factor (player_food_cost_factor,
    // 0x0056610c), a whole record of the install's, as its reader leaves it.
    if matches!(cx.ctx.function.as_str(), "domestic_advisor_advice" | "domestic_advisor_city_advice" | "domestic_advisor_happiness_advice") {
        let real = civ3_gen_checks::real_biq::first_file_records("DIFF");
        let body = &real[cx.rng.randrange_to(real.len() as i64) as usize];
        level.put(0, &civ3_gen_checks::real_biq::memory("DIFF", body)[..0x7C]);
    }
    level.put(0x58, &words(&[0, 0, cx.rng.choice(&[0, 1, 2]), cx.rng.choice(&[0, 4, 8])]));
    let at = place_sparse(cx, &level)?;
    cx.st.write(cx.places["scenario_difficulties"], &d(at));
    let game = cx.places["game"];
    cx.st.write(game + 0x2C, &d(0));
    cx.st.write(game + 0x64, &d(cx.rng.choice(&[0, 0xFFFF_FFFF_i64])));
    let science = cx.rng.randrange_to(11);
    let luxury = cx.rng.randrange_to(11 - science);
    cx.st.write(cx.places["players_science_rate"] + PLAYER_SIZE * player, &d(science));
    cx.st.write(cx.places["players_luxury_rate"] + PLAYER_SIZE * player, &d(luxury));
    // And the taxes, the rest of the ten (player_limit_rates keeps the three at ten).
    cx.st.write(cx.places["players"] + PLAYER_SIZE * player + 0x1AC, &d(10 - science - luxury));
    // Its gold, and what it researches, a tech or none.
    let gold = cx.rng.choice(&[0, 40, 900, 30000]);
    cx.st.write(cx.places["players"] + PLAYER_SIZE * player + 0x44, &words(&[gold, 0]));
    let research = if techs > 0 && cx.rng.random() < 0.8 { cx.rng.randrange_to(techs) } else { -1 };
    cx.st.write(cx.places["players_research"] + PLAYER_SIZE * player, &d(research));
    let units = cx.rng.choice(&[0, 0, 4, 40]);
    let at = cx.places["players"] + PLAYER_SIZE * player;
    cx.st.write(at + 0x194, &d(units));
    cx.st.write(at + 0x18C, &d(units));
    let mobilized = cx.rng.randrange_to(2);
    cx.st.write(cx.places["players_mobilized"] + PLAYER_SIZE * player, &d(mobilized));
    Ok(())
}

fn art(cx: &mut Cx) -> R<i64> {
    if cx.rng.random() < 0.1 {
        return Ok(0);
    }
    let t = table(cx, &[(0, "thiscall1")])?;
    let mut bytes = d(t).to_vec();
    bytes.resize(0x2C, 0);
    place_bytes(cx, &bytes)
}

fn form(cx: &mut Cx, edge: Option<usize>) -> R<i64> {
    form_at(cx, edge, None)
}

/// The same, at `fixed` where given: the global the advisors' words read it at.
fn form_at(cx: &mut Cx, edge: Option<usize>, fixed: Option<i64>) -> R<i64> {
    let q = cx.ctx.get::<CityQuery>().expect("a domestic-form's hook makes its world").clone();
    let (player, cities, mine) = shown_cities(cx, &q, ROWS_MOST)?;
    cx.st.write(cx.places["screen_player"], &d(player));
    player_culture(cx, player);
    player_world(cx, player)?;
    // The sliders' icons' sizes, as the art's load cuts them.
    let icons = cx.places["domestic_icons"];
    for at in [icons, icons + 0x1E4] {
        cx.st.write(at + 0x18, &words(&[0x10, 0x10]));
    }
    city_fields(cx, &cities, q.n)?;
    building_fields(cx, &q);
    // The cities' citizens (their mood's tip under the mouse) and the CTZN records they are of.
    for at in &cities {
        let list = citizens(cx, 4, *at)?;
        cx.st.write(at + CITY_CITIZENS, &list);
    }
    let records = ctzn_records(cx.rng);
    let at = place_sparse(cx, &records)?;
    uq::scenario_array(cx, "citizens", at, CTZNS);
    // The rates its sliders show.
    let mut data = Sparse::new(FORM_SIZE);
    data.put(0, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?));
    data.put(BAR, &d(table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0")])?));
    data.put(SURFACE + 4, &d(jgl_surface(cx, 0.1)?));
    let parent = table(cx, &[(0xD4, "thiscall1")])?;
    let mut bytes = d(parent).to_vec();
    bytes.resize(0x10, 0);
    data.put(0x130, &d(place_bytes(cx, &bytes)?));
    // Its two fonts (0x3eb8 and 0x3ed8), which its destructor releases, without a jgl font: the destructor
    // runs only from the exit's callback (domestic_advisor_destroy; its delete is slot 0 of a static's
    // vtable), after WinMain's engine_shutdown (civ3/game/win_main.cpp) has released jgl and cleared its
    // global (engine_release_jgl, civ3/engine/startup.cpp), where a jgl font would have font_release call
    // through a null jgl.
    if cx.ctx.function == "domestic_advisor_destruct" {
        for at in [0x3EB8, 0x3ED8] {
            data.put(at + 4, &d(0));
        }
    }
    for at in LABELS {
        let text: &[u8] = cx.rng.choice(&[&b"Food\0"[..], b"\0", b"per turn\0"]);
        data.put(at, text);
    }
    // The rows as its list function leaves them.
    let count = mine.len() as i64;
    data.put_le(TOP + 2, count, 2);
    let e = edge.unwrap_or_else(|| cx.rng.randrange_to(4) as usize);
    let mut ids = Vec::new();
    for id in &mine {
        ids.extend_from_slice(&(*id as i16).to_le_bytes());
    }
    for _ in 0..12 {
        ids.extend_from_slice(&(-1i16).to_le_bytes());
    }
    data.put(IDS, &ids);
    let last = (count - 9).max(0);
    let top = match e {
        1 if last > 0 => cx.rng.randrange(1, last + 1),
        _ => 0,
    };
    data.put_le(TOP, top, 2);
    data.put(BAR_POSITION, &d(top));
    let mut boxes = Vec::new();
    for k in 0..9 {
        let y = CITY_TOP + 0x2D * k;
        data.put(ROW_BOXES + 16 * k as usize, &words(&[0x60, y, 0xF1, y + 0x25]));
        data.put(ORDER_BOXES + 16 * k as usize, &words(&[0x258, y, 0x366, y + 0x25]));
        boxes.push([0x60, y, 0xF1, y + 0x2D]);
    }
    let regions = regions_of(cx, &boxes)?;
    data.put(REGIONS + 0x50, &regions);
    // The numbers' font, which its init takes from the game's.
    data.put(0x3EB4, &d(font(cx)?));
    data.put(TIP_ROW, &d(cx.rng.randrange(-1, 9)));
    data.put(TIP_CITIZEN, &d(cx.rng.choice(&[-1, -1, 0, 1])));
    data.put(DRAGGING, &[cx.rng.randrange_to(2) as u8, cx.rng.randrange_to(2) as u8]);
    data.put(TIPS, &words(&[0, 0]));
    for k in 0..0xF {
        data.put(ASCENDING + 4 * k, &d(cx.rng.randrange_to(2)));
    }
    data.put(0x2124, b"Treasury\0");
    data.put(COLUMN, &words(&[cx.rng.randrange_to(0xF), cx.rng.randrange_to(0xF)]));
    data.put(CURSOR_SET, &[cx.rng.randrange_to(2) as u8]);
    data.put(HOVERED, &words(&[cx.rng.choice(&[8, 0, 9, 11]), cx.rng.randrange(-1, 9)]));
    for k in 0..3 {
        data.put(BUTTON_ART + 4 * k, &d(art(cx)?));
    }
    for at in ART {
        data.put(at, &d(art(cx)?));
    }
    data.put(KEEPS_ART, &[cx.rng.randrange_to(2) as u8]);
    // What the advisor's words read (domestic_advisor_city_advice and the others).
    if matches!(cx.ctx.function.as_str(), "domestic_advisor_advice" | "domestic_advisor_city_advice" | "domestic_advisor_happiness_advice") {
        // The screen player's turns of anarchy left: none, or the few that a revolution's draws give
        // (player_anarchy_length, civ3/game/player_government.cpp), counted down each turn.
        let turns = cx.rng.choice(&[0, 0, 1, 2, 5]);
        cx.st.write(cx.places["players"] + PLAYER_SIZE * player + 0x9C, &d(turns));
        // Its cities' stored food, which the words weigh against what growing takes: none up to a large
        // city's box's.
        for id in &mine {
            let food = cx.rng.choice(&[0, 5, 20, 60, 150]);
            cx.st.write(cities[*id as usize] + 0x40, &d(food));
        }
        // The lines of its labels (0x5b8 on, 0x104 bytes each, its show's read of labels.txt) that the words
        // take as parameters.
        for at in [0x1A08, 0x2F5C, 0x3060, 0x3164, 0x3268, 0x3470, 0x3574, 0x3678, 0x3B8C, 0x3C90] {
            let text: &[u8] = cx.rng.choice(&[&b"plenty\0"[..], b"\0", b"an Aqueduct\0"]);
            data.put(at, text);
        }
    }
    // The sliders' boxes, by the rates its last paint saw, its buttons' and its tracks.
    data.put(SCIENCE_BOX, &words(&[0x23B, 0x57, 0x24B, 0x60]));
    data.put(SCIENCE_BOX + 16, &words(&[0x23B, 0x83, 0x24B, 0x8C]));
    data.put(SCIENCE_BOX + 32, &words(&[0x28A, 0xB7, 0x31C, 0xD1]));
    data.put(SCIENCE_BOX + 48, &words(&[0x28A, 0xD1, 0x352, 0xE7]));
    data.put(TRACKS, &words(&[0x23B, 0x57, 0x2E9, 0x6E, 0x23B, 0x86, 0x2E9, 0x9D]));
    data.put(PANEL_SHOWN, &[0, 0]);
    if cx.ctx.function == "domestic_advisor_arrange" {
        // The sliders' four arrows and the close button, which the arrangement makes and hides (slot 8).
        let button = table(cx, &[(0x8, "thiscall0")])?;
        for at in [0x59D0usize, 0x6778, 0x60A4, 0x6E4C, 0x7520] {
            data.put(at, &d(button));
        }
        // Their boxes, as the screen's set-up gives them (domestic_advisor_init).
        data.put(0x5968, &words(&[0x2DF, 0x6F, 0x2EB, 0x7B, 0x233, 0x72, 0x23F, 0x78, 0x2DF, 0x7E, 0x2EB, 0x8A, 0x233, 0x81, 0x23F, 0x87]));
    }
    // The panel shown, then the row under the mouse and the row the advisor last spoke for: none, or a
    // row of the list (domestic_advisor_mouse_move sets the first below the count or -1, and the second
    // from it).
    let panel = cx.rng.randrange_to(3);
    let row = |v: i64| if v < count { v } else { -1 };
    let hover = row(cx.rng.randrange(-1, 3));
    let heard = row(cx.rng.randrange(-1, 3));
    data.put(PANEL, &words(&[panel, hover, heard]));
    data.put(ORDER_HOVER, &d(cx.rng.randrange(-1, 9)));
    // Every city of the list past the sort's bound (9999, descending), which nothing in the game bounds: a city's
    // upkeep is its improvements' maintenance added up (city_add_improvement, civ3/game/city_production.cpp), each
    // at most 100 (biq_building_init) and up to 256 of them (a city's bitmap).
    if cx.ctx.function == "domestic_advisor_sort" && mine.len() >= 2 && cx.rng.random() < 0.25 {
        for id in &mine {
            let at = cities[*id as usize] + 0x2C;
            let v = cx.rng.randrange(10_000, 25_601);
            cx.st.write(at, &d(v));
            reached_bytes(cx, at, Placed("city-upkeep-high"), 4);
        }
        data.put(COLUMN, &words(&[4, 4]));
        data.put(ASCENDING + 4 * 4, &d(0));
        stale_row(cx);
    }
    let at = match fixed {
        Some(a) => {
            cx.st.write_sparse(a, &data);
            a
        }
        None => place_sparse(cx, &data)?,
    };
    background(cx)?;
    advisors_window(cx)?;
    // The cultural screen, whose list a right click looks a city up in: none yet.
    let culture = cx.places["culture_advisor"];
    cx.st.write(culture + 0x294C, &d(0));
    Ok(at)
}

struct Spot([i64; 2]);

fn point(cx: &mut Cx, axis: usize, edge: Option<usize>) -> i64 {
    let spots: [[i64; 2]; 19] = [
        [0x80, 0x140], [0x300, 0x140], [0x340, 0x160], [0x100, 0x100], [0x120, 0x100], [0x150, 0x100], [0x1A0, 0x100],
        [0x1C0, 0x100], [0x1F0, 0x100], [0x220, 0x100], [0x2A0, 0x100], [0x360, 0x100], [0x250, 0x60], [0x2A0, 0xC0], [0x240, 0x58], [0x240, 0x85], [0x270, 0x90], [0x260, 0xD8], [0x2A0, 0xD8],
    ];
    let chosen = match cx.ctx.get::<Spot>() {
        Some(s) => s.0,
        None => {
            let p = match edge {
                Some(e) => spots[e % spots.len()],
                None if cx.rng.random() < 0.8 => cx.rng.choice(&spots),
                None => [cx.rng.randrange_to(1024), cx.rng.randrange_to(768)],
            };
            cx.ctx.set(Spot(p));
            p
        }
    };
    chosen[axis]
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "domestic-form" => int(form(cx, edge)?),
        "domestic-surface" => int(form(cx, edge)? + SURFACE as i64),
        // A global's kind gives its first dword: the form's vtable, as its maker wrote it.
        "domestic-form-global" => {
            let at = form_at(cx, edge, Some(cx.places["domestic_advisor"]))?;
            int(word(cx, at))
        }
        "domestic-x" => int(point(cx, 0, edge)),
        "domestic-y" => int(point(cx, 1, edge)),
        "domestic-order-city" => {
            let q = cx.ctx.get::<CityQuery>().expect("its hook makes its world").clone();
            let city = cx.rng.choice(&q.cities);
            let kind = cx.rng.randrange_to(3);
            let which = if kind == 1 && q.n > 0 { cx.rng.randrange_to(q.n) } else if kind == 2 { cx.rng.randrange_to(q.types) } else { 0 };
            let kind = if kind == 1 && q.n == 0 { 0 } else { kind };
            cx.st.write(city + 0x4C, &words(&[which, kind]));
            for t in 0..q.types {
                cx.st.write(q.types_at + 0x138 * t + 0x5C, &d(t));
            }
            let icons = place_bytes(cx, &[0; 0x40])?;
            cx.st.write(cx.places["unit_icons"], &d(icons));
            int(city)
        }
        "domestic-player" => {
            let q = cx.ctx.get::<CityQuery>().expect("its hook makes its world").clone();
            let players = cx.places["players"];
            let p = players + PLAYER_SIZE * q.owner;
            player_world(cx, q.owner)?;
            // What its cities cost, and its gold, which the small wonder's share is of.
            let list = q.cities.clone();
            for at in list {
                for f in [0x2C, 0x24C, 0x25C, 0x260] {
                    let v = cx.rng.choice(&[0, 1, 5, 30]);
                    cx.st.write(at + f, &d(v));
                }
            }
            let gold = cx.rng.choice(&[900, 30000]);
            cx.st.write(p + 0x44, &words(&[gold, gold]));
            // Some small wonders of the kind the income counts, in cities it holds.
            for b in 0..q.n {
                let flags = cx.rng.choice(&[0, 8]);
                cx.st.write(q.buildings_at + 0x110 * b + cq::BUILDING_SMALL_WONDER_FLAGS, &d(flags));
            }
            int(p)
        }
        _ => panic!("advisor_domestic: no kind {base}"),
    }
}

fn world(p: &mut Phase) -> Result<(), GenError> {
    if p.cx.ctx.get::<CityQuery>().is_none() {
        cq::make_world(p.cx, None, false)?;
    }
    Ok(())
}

pub fn module() -> Module {
    let form_guests: &[&'static str] = &["thiscall0", "thiscall1", "thiscall3", "hash_key_index", "jgl_is_rgb565"];
    let kinds = vec![
        kind("domestic-form", 4, form_guests).wide(),
        kind("domestic-surface", 1, form_guests).wide(),
        kind("domestic-form-global", 4, form_guests).wide(),
        KindDecl::new("domestic-x", 19),
        KindDecl::new("domestic-y", 1),
        kind("domestic-order-city", 1, &["hash_key_index"]).wide(),
        kind("domestic-player", 1, &["hash_key_index"]).wide(),
    ];
    let mut m = common::module("advisor_domestic", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.hooks = vec![Hook {
        slot: "city_world",
        when: |_, bases| bases.iter().any(|b| matches!(*b, "domestic-form" | "domestic-surface" | "domestic-form-global" | "domestic-order-city" | "domestic-player")),
        run: world,
    }];
    m
}
