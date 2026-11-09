//! city_sites.py: open city sites beyond the movement world's existing cities, for game_city_site_ok's
//! even states (a statement of make_args, not a kind).

use crate::city_turn::{set_map_word, NO_OCCUPIERS, R};
use civ3_gen::args::Val;
use civ3_gen_core::registry::{Hook, Module, Phase};
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::read32;
use civ3_gen_units::unit_queries::Query;
use civ3_gen_world::cx::Cx;
use civ3_gen_world::objects::MAP_WRAP;
use civ3_gen_world::world;

/// A place at least five tiles from every listed city and unit, with tiles of its own, or none.
pub fn prepare(cx: &mut Cx) -> R<Option<(i64, i64)>> {
    let m = cx.ctx.world_map.clone().expect("a world's map");
    let q = cx.ctx.get::<CityQuery>().expect("a moves' world").clone();
    let mut occupied = Vec::new();
    for (i, city) in q.cities.iter().enumerate() {
        if q.listed.contains(&(i as i64)) {
            let b = cx.st.read_written(city + 0x24, 4).expect("a city's place");
            occupied.push((u16::from_le_bytes([b[0], b[1]]) as i64, u16::from_le_bytes([b[2], b[3]]) as i64));
        }
    }
    let ids = cx.ctx.get::<Query>().expect("a moves' world").ids.clone();
    for (unit, _) in ids {
        occupied.push((read32(cx.st, unit + 0x24), read32(cx.st, unit + 0x28)));
    }
    let mut candidates = Vec::new();
    for y in 0..m.height {
        for x in ((y & 1)..m.width).step_by(2) {
            if occupied.iter().all(|(ox, oy)| (x - ox).abs() > 4 || (y - oy).abs() > 4) {
                candidates.push((x, y));
            }
        }
    }
    if candidates.is_empty() {
        return Ok(None);
    }
    let (x, y) = cx.rng.choice(&candidates);
    let half = m.width / 2;
    // Give an unoccupied candidate its own tiles: pooling a distant city's tile throughout the map otherwise rejects it as
    // too close to a city.
    for ty in (y - 4).max(0)..(y + 5).min(m.height) {
        for tx in (x - 4).max(0)..(x + 5).min(m.width) {
            if (tx + ty) & 1 != 0 {
                continue;
            }
            let mut data = world::world_tile(cx.rng, m.vtable);
            if tx == x && ty == y {
                let flags = world::TILE.f("flags");
                let v = flags.get(&data, 1);
                flags.set_at(&mut data, v & !0xFF00 | 2 << 12 | 2 << 8, 1);
            }
            if q.goods != 0 && cx.rng.random() < 0.3 {
                let good = cx.rng.randrange_to(q.goods);
                world::TILE.f("resource").set(&mut data, good);
            }
            let tile = cx.lay.place(cx.rng, data.len() as i64, 0)?;
            cx.st.write_sparse(tile, &data);
            let index = half * ty + tx / 2;
            cx.ctx.world_map.as_mut().expect("a world's map").tiles[index as usize] = tile;
            cx.st.write32(m.array + 4 * index, tile);
        }
    }
    // These open surroundings contain no units and do not wrap back into occupied tiles. Both are ordinary scenario-map
    // states.
    cx.ctx.world_map.as_mut().expect("a world's map").flags = 0;
    set_map_word(cx.ctx, MAP_WRAP / 4, 0);
    cx.st.write(NO_OCCUPIERS, &[1, 0, 0, 0]);
    Ok(Some((x, y)))
}

fn run(p: &mut Phase) -> R<()> {
    if p.index % 2 != 0 {
        return Ok(());
    }
    if let Some((x, y)) = prepare(p.cx)? {
        for (j, (_, k)) in p.args.iter().enumerate() {
            match k.base {
                "move-x" => p.vals[j] = Val::Int(x),
                "move-y" => p.vals[j] = Val::Int(y),
                _ => {}
            }
        }
    }
    Ok(())
}

pub fn module() -> Module {
    Module {
        name: "city_sites",
        hooks: vec![Hook { slot: "city_sites", when: |name, _| name == "game_city_site_ok", run }],
        ..Module::default()
    }
}
