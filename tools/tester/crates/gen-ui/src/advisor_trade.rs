//! The trade advisor (civ3/ui/advisor_trade.cpp).
//!
//! - trade-form: the screen, for the screen's player of a trader-screen's world: the rectangles its reset
//!   gives, its labels, its three lists' offsets, its scroll bars' and button's slots, its surface, and the
//!   resources the world's player gets (a byte per good). The world's own players, cities and goods are what
//!   its lists show.
//! - trade-x, trade-y, trade-delta: what its input methods are given, in and around its areas.
//! - trade-box: a box of the eight (the reset's rectangles); trade-box-city: a city of the world or none;
//!   trade-other: another civilization of the world.

use civ3_gen::args::{Kind, Val};
use civ3_gen::state::Sparse;
use civ3_gen_controls::ui_parts::begin;
use civ3_gen_core::registry::{KindDecl, Module};
use civ3_gen_engine::common::{self, *};
use civ3_gen_engine::engine_regions::{self, Regions};
use civ3_gen_engine::{drawing, engine_surface_text};
use civ3_gen_stubs::answers;
use civ3_gen_stubs::guest::{answering, g, rl, Guest};
use civ3_gen_stubs::tables::Contribution;
use civ3_gen_units::city_queries as cq;
use civ3_gen_units::{place as place_bytes, place_sparse, read32};
use civ3_gen_world::cx::Cx;

use crate::advisor_tree::{form_surface, player_ids};

const SIZE: usize = 0x6000;
const PLAYER_RECEIVED: i64 = 0x1618;
// The map's sprites of the resources that the goods' icons index (GOOD 0x48): a record's icon is its own
// field, which many records can share.
const ICONS: i64 = 24;

const LABELS: [usize; 8] = [0x5B8, 0x6BC, 0x7C0, 0x8C4, 0x9C8, 0xACC, 0xDD8, 0x10E4];

#[derive(Clone)]
struct Trade {
    form: i64,
    me: i64,
}

/// What `advisors` the global holds that the screen reads: its surface.
fn advisors(cx: &mut Cx) -> R<()> {
    let at = cx.places["advisors"];
    form_surface(cx, at + 0x274)
}

fn form(cx: &mut Cx) -> R<i64> {
    let me = cx.ctx.screen_player.expect("a trade-form needs a trader-screen before it");
    advisors(cx)?;
    player_ids(cx);
    let mut data = Sparse::new(SIZE);
    data.put(0, &d(table(cx, &[(0x124, "thiscall0"), (0x170, "advisor_kind")])?));
    let parent = table(cx, &[(0x8, "thiscall0"), (0xD4, "thiscall1")])?;
    let parent_at = place(cx, 4)?;
    cx.st.write32(parent_at, parent);
    data.put(0x130, &d(parent_at));
    for (k, at) in LABELS.iter().enumerate() {
        data.put(*at, format!("Label{k}\0").as_bytes());
    }
    // And the rest of its #TRADE_ADVISOR's 23 lines (0x5b8 on, 0x104 each), which the explanations' tips
    // begin with: of the lengths the labels' file gives them, short or most of their room, but never so
    // long that a tip of them overruns its buffer of 0x100 (trade_explain_civ's sprintf at 0x005aee0e),
    // which the install's texts never do. The reasons without a route (0x1a08, 0x1b0c, 0x1c10) are one line
    // with a name.
    for k in 0..0x17 {
        if !LABELS.contains(&(0x5B8 + 0x104 * k)) {
            let most = if (20..=22).contains(&k) { 0xC0 } else { 0x40 };
            let length = cx.rng.choice(&[0, 0x10, most]);
            let mut line = format!("Line{k}");
            while line.len() < length {
                line.push_str(" text");
            }
            line.truncate(length.max(6));
            line.push('\0');
            data.put(0x5B8 + 0x104 * k, line.as_bytes());
        }
    }
    data.put(0x11E8, b"No route\0");
    data.put(0x12EC, b"No partners\0");
    for at in [0x222Cusize, 0x2230, 0x2234] {
        data.put(at, &d(cx.rng.choice(&[0, 0, 0, 1, 3])));
    }
    for k in 0..0x23 {
        let v = if k < 8 && cx.rng.random() < 0.6 { cx.rng.randrange(1, cq::PLAYERS) } else { -1 };
        data.put(0x2238 + 4 * k, &d(v));
    }
    // trade_move clears all seven cached explanations after a move
    // outside the rows (advisor_trade.cpp), not only the hovered player.
    for k in 0..7 {
        data.put(0x22C4 + 4 * k, &d(-1));
    }
    data.put(0x22E4, &[u8::from(cx.rng.random() < 0.5), u8::from(cx.rng.random() < 0.2)]);
    let scroll = table(cx, &[(0x4, "thiscall1"), (0x8, "thiscall0"), (0x124, "thiscall0")])?;
    for at in [0x22E8usize, 0x2B8C, 0x3F4C, 0x530C] {
        data.put(at, &d(scroll));
    }
    let boxes: [(usize, [i64; 4]); 3] = [(0x29EC, [0x54, 0x6C, 0x315, 0xAC]), (0x29FC, [0x54, 0xAC, 0x315, 0xEC]), (0x2A0C, [0x54, 0xEC, 0x315, 300])];
    for (at, r) in boxes {
        data.put(at, &words(&r));
    }
    for k in 0..8 {
        let y = 0x16B + 0x2C * k as i64;
        data.put(0x2A1C + 0x10 * k, &words(&[0x10E, y, 0x214, y + 0x2C]));
        let y = 0x13F + 0x2C * k as i64;
        data.put(0x2A9C + 0x10 * k, &words(&[0x243, y, 0x3B7, y + 0x2C]));
    }
    // Its list of the regions of the boxes (0x2b2c), which its reset adds to.
    let regions = engine_regions::regions(cx, None, Regions::Adding)?;
    data.put(0x2B2C, &read(cx, regions, 0x60));
    // The world's goods' icons: each its own, of the map's sprites (map_resource_sprite's stub) at 0x3eac and
    // the small ones at 0x3eb0, whose shadows are shaded by resource_shade.
    // The count nothing bounds: the GOOD reader takes it from the file (scenario_file.cpp's records, then
    // resources_resize, which makes none for 0) and the advisor's loops (0x005aca80, 0x005ace20, 0x005ad0a0,
    // 0x005ad320, 0x005ad6a0, 0x005ac050) run to it unchecked. Drawn from none to more than fit the boxes,
    // never below the world's, whose players and cities refer to its records, but for none where it has none.
    let world_goods = read32(cx.st, cx.places["scenario_good_count"]);
    let n_goods = world_goods.max(cx.rng.choice(&[0, 0, 0, 12, 26, 64, 160]));
    if n_goods > 26 {
        reached_bytes(cx, cx.places["scenario_good_count"], "the GOOD reader takes the count from the file unbounded (scenario_file.cpp's records, resources_resize); real scenarios' 26 is a sample", 4);
    }
    let old_goods = read32(cx.st, cx.places["scenario_goods"]);
    let mut goods_data = Sparse::new((0x5C * n_goods.max(1)) as usize);
    for k in 0..n_goods {
        let mut record = vec![0; 0x5C];
        if k < world_goods {
            if let Some(old) = cx.st.read_written(old_goods + 0x5C * k, 0x5C) {
                record = old.to_vec();
            }
        }
        record[0x48..0x4C].copy_from_slice(&d(k % ICONS));
        // No tech needed, for those past the world's.
        if k >= world_goods {
            record[0x4C..0x50].copy_from_slice(&d(-1));
        }
        goods_data.put((0x5C * k) as usize, &record);
    }
    if cx.ctx.function.starts_with("trade_explain_") {
        // The goods' types (GOOD 0x3c: bonus, luxury or strategic), which decide whether one trades, and the
        // map's tiles in the player's territory (the byte at 5) and on its trade network (the city it is
        // connected to, 0x6e per player), now and then, which the explanations walk.
        for k in 0..n_goods {
            goods_data.put((0x5C * k + 0x3C) as usize, &d(cx.rng.randrange_to(3)));
        }
        let m = cx.ctx.world_map.clone().expect("a trade-form's map-world");
        for t in m.pool.iter().chain([&m.dummy]) {
            if cx.rng.random() < 0.6 {
                cx.st.write(t + 5, &[me as u8]);
            }
            let city = if cx.rng.random() < 0.6 { 0 } else { -1 };
            cx.st.write(t + 0x6E + 2 * me, &(city as i16).to_le_bytes());
        }
    }
    let goods_at = place_sparse(cx, &goods_data)?;
    cx.st.write32(cx.places["scenario_goods"], goods_at);
    cx.st.write32(cx.places["scenario_good_count"], n_goods);
    let grid = cx.places["map_renderer"];
    for at in [0x3EAC, 0x3EB0] {
        let mut sprites = Vec::new();
        for _ in 0..ICONS {
            let sprite = drawing::value_int(cx, "drawing-sprite", None)?;
            sprites.extend_from_slice(&read(cx, sprite, 0x2C));
        }
        let placed = place_bytes(cx, &sprites)?;
        cx.st.write32(grid + at, placed);
    }
    let shade = drawing::value_int(cx, "drawing-lut-handle", None)?;
    cx.st.write32(cx.places["resource_shade"], shade);
    // Each player's: who offers it each good, three bytes per other player (Player 0x1614), and its spare
    // copies of each (0x1618).
    let players_at = cx.places["players"];
    let offers = cx.rng.choice(&[0.1, 0.9]);
    for p in 0..cq::PLAYERS {
        let table: Vec<u8> = (0..n_goods.max(1) * 32 * 3).map(|_| u8::from(cx.rng.random() < offers)).collect();
        let table_at = place_bytes(cx, &table)?;
        let spare: Vec<u8> = (0..n_goods.max(1)).map(|_| cx.rng.choice(&[0u8, 0, 1, 2])).collect();
        let spare_at = place_bytes(cx, &spare)?;
        let at = players_at + civ3_gen_checks::invariants::PLAYER_SIZE * p;
        cx.st.write32(at + 0x1614, table_at);
        cx.st.write32(at + PLAYER_RECEIVED, spare_at);
    }
    let form = place_sparse(cx, &data)?;
    form_surface(cx, form + 0x274)?;
    // The world's cities' names, some long enough to cut.
    let cities = cx.ctx.get::<cq::CityQuery>().expect("a trader-screen's cities").cities.clone();
    for city in cities {
        let name: &[u8] = cx.rng.choice(&[&b"Rome\0"[..], &b"Alexandria\0"[..], &b"Constantinople Grad\0"[..]]);
        cx.st.write(city + 0x1E0, name);
    }
    if matches!(cx.ctx.function.as_str(), "trade_explain_city" | "trade_explain_civ") {
        // A player with cities has a capital: its first city's founding gives it one (city_founding.cpp's
        // set_capital), and a capture or razing of it moves it to another of its cities (choose_capital, whose
        // score is at least a city's size). Only a scenario's cities without a palace leave it none, where the
        // original reads the capital's tile through a null city (0x005ae9a4, 0x005aefc2) and crashes.
        // A player without cities, before its first, has none either, and the original crashes there too:
        // the screen's player has one of the world's cities, another's capital only where every one is,
        // whose owner's capital then moves to its next city or none (invariants::settle, as the game moves
        // the palace where a player loses its capital).
        let q = cx.ctx.get::<cq::CityQuery>().expect("a trader-screen's cities").clone();
        let mut own: Vec<i64> = q.listed.iter().copied().filter(|c| q.city_owners[*c as usize] == me).collect();
        let capital_of = |cx: &mut Cx, p: i64| {
            cx.st.read_word32(players_at + civ3_gen_checks::invariants::PLAYER_SIZE * p + cq::PLAYER_CAPITAL.0)
        };
        if own.is_empty() {
            let capitals: Vec<i64> = (0..cq::PLAYERS).filter(|p| *p != me).filter_map(|p| capital_of(cx, p)).collect();
            let free: Vec<i64> = q.listed.iter().copied().filter(|c| !capitals.contains(c)).collect();
            let free = if free.is_empty() { q.listed.clone() } else { free };
            if !free.is_empty() {
                let city = cx.rng.choice(&free);
                cx.st.write(q.cities[city as usize] + cq::CITY_OWNER, &[me as u8]);
                cx.ctx.get_mut::<cq::CityQuery>().expect("a trader-screen's cities").city_owners[city as usize] = me;
                own.push(city);
            }
        }
        let at = players_at + civ3_gen_checks::invariants::PLAYER_SIZE * me + cq::PLAYER_CAPITAL.0;
        if !own.is_empty() && cx.st.read_word32(at).is_none_or(|v| !own.contains(&v)) {
            let capital = cx.rng.choice(&own);
            cq::set_player(cx, me, cq::PLAYER_CAPITAL, capital);
        }
    }
    cx.ctx.set(Trade { form, me });
    Ok(form)
}

fn trade(cx: &mut Cx) -> R<Trade> {
    if cx.ctx.get::<Trade>().is_none() {
        form(cx)?;
    }
    Ok(cx.ctx.get::<Trade>().unwrap().clone())
}

fn value(cx: &mut Cx, base: &str, edge: Option<usize>) -> R<Val> {
    match base {
        "trade-form" => int(trade(cx)?.form),
        // Now and then on the first icons of the spare and unused goods' rows (their boxes' left, 0x54, and
        // 0x46 on, the explanations' first row), which a draw over the whole window seldom meets.
        // The unused goods' explanation tells of an offer only over its icon, whose deals' walk most states'
        // offers fill past one icon's room (0x24 wide from 0x9a, icon_step): it is on the first icon in half.
        "trade-x" => int(match edge {
            Some(e) => [0x60, 0x180, 0x300, 0xF4, 0x216, 0x3C0, 0x60, 0x180][e % 8],
            None if cx.ctx.function == "trade_explain_unused" && cx.rng.random() < 0.5 => cx.rng.randrange(0x9B, 0x9B + 0x1F),
            None if cx.rng.random() < 0.3 => cx.rng.randrange(0x9A, 0x100),
            None => cx.rng.randrange(0, 0x400),
        }),
        // Among the edges, the lines of the first two of the cities' rows (the reset's boxes from 0x16b,
        // 0x2c apart, a line from 0xf below a box's top to 0x25), which the explanation of a city tells of.
        "trade-y" => int(match edge {
            Some(e) => [0x80, 0xC0, 0x100, 0x170, 0x200, 0x157, 0x299, 0x10, 0x185, 0x1B1][e % 10],
            None => cx.rng.randrange(0, 0x300),
        }),
        "trade-delta" => int(cx.rng.choice(&[-120, 120, 0, -1, 1])),
        "trade-box" => {
            let t = trade(cx)?;
            let k = cx.rng.randrange_to(7);
            int(t.form + if cx.rng.random() < 0.5 { 0x2A1C } else { 0x2A9C } + 0x10 * k)
        }
        "trade-box-city" => {
            let q = cx.ctx.get::<cq::CityQuery>().expect("a trader-screen's cities").clone();
            int(if cx.rng.random() < 0.1 { 0 } else { cx.rng.choice(&q.cities) })
        }
        "trade-other" => {
            let t = trade(cx)?;
            let others: Vec<i64> = (1..cq::PLAYERS).filter(|p| *p != t.me).collect();
            int(cx.rng.choice(&others))
        }
        "trade-scroll" => int(cx.rng.choice(&[0, 1, 2])),
        "trade-position" => int(cx.rng.randrange_to(12)),
        "trade-id" => int(cx.rng.choice(&[10, 10, 0, 22])),
        "trade-flags" => int(cx.rng.choice(&[0, 1])),
        "trade-object" => int(place(cx, 0x6000)?),
        "trade-object-surface" => int(place(cx, 0x6000)? + 0x274),
        _ => panic!("advisor_trade: no kind {base}"),
    }
}

fn stubs() -> Vec<(String, Guest)> {
    let said = || answers::span(0, 1, "whether it had something to say of the point");
    let explain = |name: &str| (name.to_owned(), answering(g(3, rl(&["and eax, 1", "ret 12"])).this().game(), said()));
    vec![
        explain("trade_explain_received"),
        explain("trade_explain_spare"),
        explain("trade_explain_unused"),
        explain("trade_explain_city"),
        explain("trade_explain_civ"),
        ("trade_destruct".to_owned(), g(0, rl(&["ret"])).this().game()),
    ]
}

pub fn module() -> Module {
    let guests = common::distinct(&[&["thiscall0", "thiscall1", "advisor_kind", "surface_color_key"][..], &engine_surface_text::guests()].concat());
    let kinds = vec![
        kind("trade-form", 1, &guests).wide(),
        KindDecl::new("trade-x", 8),
        KindDecl::new("trade-y", 10),
        KindDecl::new("trade-delta", 1),
        KindDecl::new("trade-box", 1),
        KindDecl::new("trade-box-city", 1),
        KindDecl::new("trade-other", 1),
        KindDecl::new("trade-scroll", 1),
        KindDecl::new("trade-position", 1),
        KindDecl::new("trade-id", 1),
        KindDecl::new("trade-flags", 1),
        KindDecl::new("trade-object", 1),
        KindDecl::new("trade-object-surface", 1),
    ];
    let mut m = common::module("advisor_trade", kinds, |cx, k: &Kind, edge| {
        begin(cx, k);
        value(cx, k.base, edge)
    });
    m.stubs = Some(|| Contribution { module: "ui.advisor_trade", game_stubs: stubs(), ..Contribution::default() });
    m
}
