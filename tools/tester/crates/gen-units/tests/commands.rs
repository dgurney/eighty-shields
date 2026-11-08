//! TesterOverrides.test_command_coordinates_share_the_selected_destination in unit.py.

use civ3_gen::args::{Kind, Val};
use civ3_gen::layout::Layout;
use civ3_gen::pyrandom::Random;
use civ3_gen::state::State;
use civ3_gen_units::city_queries::CityQuery;
use civ3_gen_units::unit_commands::{Command, module};
use civ3_gen_units::unit_queries::Query;
use civ3_gen_world::cx::{Ctx, Cx};
use civ3_gen_world::objects::WorldMap;
use std::collections::HashMap;

// A command's y is the x's target's: the unit's place, a near unit's or the city's.
#[test]
fn command_coordinates_share_the_selected_destination() {
    let value = module().value.unwrap();
    let mut ctx = Ctx::default();
    ctx.set(Command { city: 0 });
    ctx.set(Query { x: 4, y: 6, near_units: vec![(1, 8, 10, 1)], ..Query::default() });
    ctx.set(CityQuery { x: 12, y: 14, ..CityQuery::default() });
    ctx.world_map = Some(WorldMap { width: 24, height: 24, flags: 0, tiles: Vec::new(), pool: Vec::new(), array: 0, dummy: 0, vtable: 0 });
    let (mut rng, mut lay, mut st) = (Random::from_int(2), Layout::new(false, false), State::default());
    let (places, guests) = (HashMap::new(), HashMap::new());
    for (edge, expected) in [(4, 6), (8, 10), (12, 14)].into_iter().enumerate() {
        let mut cx = Cx { rng: &mut rng, lay: &mut lay, st: &mut st, ctx: &mut ctx, world: None, places: &places, guests: &guests };
        let x = value(&mut cx, &Kind::new("command-x", "command-x"), Some(edge)).unwrap();
        let y = value(&mut cx, &Kind::new("command-y", "command-y"), None).unwrap();
        let int = |v: Val| v.as_int().unwrap();
        assert_eq!((int(x), int(y)), expected);
    }
}
