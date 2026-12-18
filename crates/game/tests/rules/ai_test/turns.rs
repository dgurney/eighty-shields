//! The groups ai_units and ai_players: the AI's turns of its units, cities
//! and players in real games, its meetings with people, and the first turn
//! of a new game.

use std::fmt::Write;

use civ3_game::city::{City, CityOrder, CityRef};
use civ3_game::interface::Interface;
use civ3_game::map::Civ3World;
use civ3_game::map::map::city_at;
use civ3_game::player::{Leader, OfferList};
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};

use super::{
	SEED, city_xy, first_strategy, gold, is_ai, neighbor, offer, owner, spawn_port_unit, terms,
	type_named, world_digest, xy,
};
use crate::harness::{Harness, Record};

/// The fixture's name of a save, `saves/<name>.SAV`.
fn fixture_name(save: &str) -> String {
	save[6..save.len() - 4].to_owned()
}

fn after_field(gs: &GameState, after: Option<UnitRef>, f: fn(&Unit) -> i32) -> i32 {
	after.map_or(-1, |a| f(&gs.units[a]))
}

/// Each AI strategy's first free-standing unit in a real game takes its
/// turn: the AI's start of turn gives the moves (0x005b8f40's caller), and
/// the unit's turn (0x00467130) asks the dispatcher at 0x004611f0 for every
/// move. One unit of each strategy per save, and the barbarians' first unit.
pub fn test_unit_turns(harness: &mut Harness) {
	for (fixture, save) in [
		("late", "saves/benchmark_civ3complete.SAV"),
		("war", "saves/doomstacked_gog.SAV"),
		("pacific", "saves/pacific_stealth_attack.SAV"),
		("kamikaze", "saves/pacific_kamikaze.SAV"),
		("nuclear", "saves/rome_nuclear_strikes.SAV"),
		("missiles", "saves/rome_air_missile_strikes.SAV"),
		("marauder", "saves/huns_amphibious_marauder.SAV"),
		("war_plan", "saves/idle_workers_war_plan.SAV"),
		("ancient", "saves/persia_cultures_ancient.SAV"),
		("middle_ages", "saves/middle_ages_flags.SAV"),
		("regicide", "saves/rome_regicide.SAV"),
	] {
		harness.load_save(save);
		let mut seen = 0u32;
		let mut barbarian = false;
		let mut turns = 0;
		let mut id = 0;
		while id <= harness.gs.unit_list.last {
			let this = id;
			id += 1;
			let Some(unit_ref) = find_unit(&harness.gs, this) else {
				continue;
			};
			if harness.gs.units[unit_ref].container != -1 {
				continue;
			}
			let owner = harness.gs.units[unit_ref].owner;
			// The unit's first strategy, or none for the barbarians'.
			let strategy = if owner == 0 {
				if barbarian {
					continue;
				}
				barbarian = true;
				None
			} else {
				if !is_ai(&harness.gs, owner) {
					continue;
				}
				let k = first_strategy(&harness.gs, unit_ref);
				if seen & (1 << k) != 0 {
					continue;
				}
				seen |= 1 << k;
				Some(k)
			};
			let unit = &harness.gs.units[unit_ref];
			let (r#type, x, y, state) = (unit.r#type, unit.x, unit.y, unit.orders);
			Unit::upkeep(&mut harness.cx(), unit_ref);
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			Unit::ai_take_turn(&mut harness.cx(), unit_ref);
			let after = find_unit(&harness.gs, this);
			let name = match strategy {
				None => format!("{fixture}_barbarian"),
				Some(k) => format!("{fixture}_strategy_{k}"),
			};
			let gs = &*harness.gs;
			let goto = after.map_or("-".to_owned(), |a| {
				format!("{},{}", gs.units[a].goto_x, gs.units[a].goto_y)
			});
			let record = Record::new()
				.add("unit", this)
				.add("owner", owner)
				.add("type", r#type)
				.add("x", x)
				.add("y", y)
				.add("state", state)
				.add("alive", after.is_some())
				.add("x_after", after_field(gs, after, |u| u.x))
				.add("y_after", after_field(gs, after, |u| u.y))
				.add("state_after", after_field(gs, after, |u| u.orders))
				.add("container_after", after_field(gs, after, |u| u.container))
				.add(
					"protected_unit_id_after",
					after_field(gs, after, |u| u.protected_unit_id),
				)
				.add("goto", goto)
				.hex("world", world_digest(gs))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(name, record);
			turns += 1;
		}
		harness.require(turns > 0, "The save has AI units");
	}
}

/// The AI's own units' standing orders, both passes (0x00449b20): the
/// workers' jobs first, then every other unit's orders by strategy pass.
pub fn test_player_unit_orders(harness: &mut Harness) {
	for (fixture, save, ruler) in [
		("late_rival", "saves/benchmark_civ3complete.SAV", 2u32),
		("war_rival", "saves/doomstacked_gog.SAV", 4),
		("workers_rival", "saves/idle_workers_gog.SAV", 4),
		("pacific_rival", "saves/pacific_stealth_attack.SAV", 5),
	] {
		harness.load_save(save);
		let r = ruler as i32;
		harness.require(
			is_ai(&harness.gs, r) && harness.gs.players[r as usize].unit_count > 0,
			"The saved AI has units",
		);
		for id in 0..=harness.gs.unit_list.last {
			if let Some(unit) = find_unit(&harness.gs, id)
				&& harness.gs.units[unit].owner == r
			{
				Unit::upkeep(&mut harness.cx(), unit);
			}
		}
		for jobs in [true, false] {
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			let before = harness.gs.players[r as usize].unit_count;
			Leader::ai_move_units(&mut harness.cx(), r, jobs);
			let rec = Record::new()
				.add("ruler", ruler)
				.add("units_before", before)
				.add("units_after", harness.gs.players[r as usize].unit_count)
				.hex("world", world_digest(&harness.gs))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(
				format!("{fixture}{}", if jobs { "_jobs" } else { "_orders" }),
				rec,
			);
		}
	}
}

/// The first turn between the players (game_upkeep, 0x004f5ef0) of a
/// new Quick Start game on a random world: each AI's start of turn and both
/// unit-order passes (0x00449b20) take its Settler to 0x0045f630, which
/// founds the first city where it starts unless the site is blocked; no
/// city can block it before the first turn, so every AI ends the turn with
/// a capital whatever the world. The world's seed is new each run;
/// CIV3R_RULE_SEED repeats one. The person's turn is not played.
pub fn test_first_turn_capitals(harness: &mut Harness) {
	let mut world = std::env::var("CIV3R_RULE_SEED").map_or(0, |fixed| {
		match fixed
			.strip_prefix("0x")
			.or_else(|| fixed.strip_prefix("0X"))
		{
			Some(hex) => u32::from_str_radix(hex, 16).unwrap_or(0),
			None => fixed.parse().unwrap_or(0),
		}
	});
	while world == 0 {
		let now = std::time::SystemTime::now()
			.duration_since(std::time::UNIX_EPOCH)
			.unwrap_or_default();
		world = now.subsec_nanos() ^ (now.as_secs() as u32) ^ std::process::id().rotate_left(16);
	}
	let seed_text = format!("0x{world:08x}");
	let require = |h: &Harness, condition: bool, detail: &str| {
		h.require(
			condition,
			&format!("{detail} (CIV3R_RULE_SEED={seed_text})"),
		);
	};
	harness.new_game(world);
	let ais: Vec<i32> = (1..Leader::COUNT as i32)
		.filter(|&id| is_ai(&harness.gs, id))
		.collect();
	for &id in &ais {
		require(
			harness,
			harness.gs.players[id as usize].city_count == 0,
			"No AI has a city before the first turn",
		);
	}
	require(harness, !ais.is_empty(), "The new game has AI players");
	let turn = harness.gs.game.turn;
	harness.set_game_rng(world);
	civ3_game::turn_loop::game_upkeep(&mut harness.cx());
	require(
		harness,
		harness.gs.game.turn == turn + 1,
		"The interturn ends the first turn",
	);
	let mut without = 0;
	for &id in &ais {
		let capital = find_city(&harness.gs, harness.gs.players[id as usize].capital);
		if capital.is_some_and(|c| owner(&harness.gs, c) == id) {
			continue;
		}
		without += 1;
		eprintln!("AI {id} has no capital after the first turn (CIV3R_RULE_SEED={seed_text})");
	}
	require(
		harness,
		without == 0,
		"Every AI founds its capital on the first turn",
	);
	let r = Record::new().add("ais_without_capital", without);
	harness.check("every_ai_founds_capital", r);
}

fn order_text(gs: &GameState, city: CityRef) -> String {
	let order = &gs.cities[city].order;
	format!("{}:{}", order.r#type, order.id)
}

/// Up to six cities of each AI in a real game: what its slots tell the
/// production, worker and defence choices (`civ3_game::ai::ai_city_slots`),
/// then what its production choice (0x0042c8a0) picks, then its AI turn
/// (0x00433ee0: the threat's drafts and defenders, flag rushes, upgrades
/// and the reasons it hurries), then the set-production slot (0x00436fe0)
/// with the defender request and the costliest build (0x00436bb0).
pub fn test_city_turns(harness: &mut Harness) {
	for (fixture, save, gold_set) in [
		("late", "saves/benchmark_civ3complete.SAV", -1),
		("late_rich", "saves/benchmark_civ3complete.SAV", 5000),
		("war", "saves/doomstacked_gog.SAV", -1),
		("war_rich", "saves/doomstacked_gog.SAV", 5000),
		("espionage", "saves/xerxes_espionage.SAV", 3000),
		("ancient", "saves/persia_cultures_ancient.SAV", 400),
		("pacific", "saves/pacific_stealth_attack.SAV", 3000),
		("flags", "saves/middle_ages_flags.SAV", 1000),
		("weary", "saves/iroquois_democracy_war_weary.SAV", 2000),
	] {
		harness.load_save(save);
		let mut taken = [0i32; Leader::COUNT as usize];
		let mut checked = 0;
		if gold_set >= 0 {
			// A lump-sum trade can leave the AI this much (0x004c2350).
			for id in 1..Leader::COUNT as i32 {
				if is_ai(&harness.gs, id) {
					harness.gs.players[id as usize].set_treasury(gold_set);
				}
			}
		}
		for id in 0..=harness.gs.city_list.last {
			let Some(city) = find_city(&harness.gs, id) else {
				continue;
			};
			let owner_id = owner(&harness.gs, city);
			if !is_ai(&harness.gs, owner_id) || taken[owner_id as usize] >= 6 {
				continue;
			}
			taken[owner_id as usize] += 1;
			let name = format!("{fixture}_city_{id}");
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			if gold_set < 0 {
				let (mut flags, mut holds, mut ships) = (0i32, 0u8, 0u8);
				let flagged = City::ai_needs_treasure_guards(
					&mut harness.gs,
					city,
					&mut flags,
					&mut holds,
					&mut ships,
				);
				let defender =
					City::ai_best_defensive_land_unit(&mut harness.gs, city, false, false);
				let draftable =
					City::ai_best_defensive_land_unit(&mut harness.gs, city, true, false);
				let with_offence =
					City::ai_best_defensive_land_unit(&mut harness.gs, city, false, true);
				let order = harness.gs.cities[city].order;
				let order_counts = order.r#type == City::UNIT
					&& City::ai_good_for_treasure_watch(&mut harness.gs, None, order.id);
				let wanted = City::ai_min_defenders(&mut harness.gs, city);
				let supported = City::ai_num_workers(&mut harness.gs, city);
				let faces = City::luxury_faces(&mut harness.gs, city, false);
				let faces_market = City::luxury_faces(&mut harness.gs, city, true);
				let polluted = City::ai_is_polluted(&mut harness.gs, city);
				let idle_tiles = City::ai_terraformed_squares(&mut harness.cx(), city, 0);
				let idle_tiles_exact = City::ai_terraformed_squares(&mut harness.cx(), city, 1);
				let worst_tile = City::ai_worst_working_tile(&mut harness.gs, city);
				let keeps = defender >= 0 && City::ai_guard(&mut harness.gs, city, defender);
				let enough = City::ai_safe_for_aircraft(&mut harness.gs, city);
				let record = Record::new()
					.add("owner", harness.gs.cities[city].owner)
					.add("wanted", wanted)
					.add("supported", supported)
					.add("faces", faces)
					.add("faces_market", faces_market)
					.add("polluted", polluted)
					.add("idle_tiles", idle_tiles)
					.add("idle_tiles_exact", idle_tiles_exact)
					.add("worst_tile", worst_tile)
					.add("defender", defender)
					.add("draftable", draftable)
					.add("with_offence", with_offence)
					.add("keeps_defender", keeps)
					.add("enough", enough)
					.add("order_counts", order_counts)
					.add("flagged", flagged)
					.add("flags", flags)
					.add("holds", holds)
					.add("ships", ships)
					.hex("rng", harness.game_rng())
					.hex("crt_rng", harness.crt_rng());
				harness.check_in("city_ai_flags", "0x0042c3a0", &name, record);
			}
			let before = order_text(&harness.gs, city);
			let mut choice = CityOrder::default();
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			City::ai_base_build(&mut harness.cx(), city, &mut choice);
			let chosen = format!("{}:{}", choice.r#type, choice.id);
			let g = gold(&harness.gs, owner_id);
			let shields = harness.gs.cities[city].shields;
			let units = harness.gs.players[owner_id as usize].unit_count;
			City::ai_base_manage(&mut harness.cx(), city);
			let managed = order_text(&harness.gs, city);
			let spent = g - gold(&harness.gs, owner_id);
			let shields_after = harness.gs.cities[city].shields;
			let drafted = harness.gs.players[owner_id as usize].unit_count - units;
			City::ai_base_reset(&mut harness.cx(), city, true);
			let asked = order_text(&harness.gs, city);
			City::ai_base_change_longest(&mut harness.cx(), city);
			let record = Record::new()
				.add("owner", harness.gs.cities[city].owner)
				.add("before", before)
				.add("chosen", chosen)
				.add("managed", managed)
				.add("gold_spent", spent)
				.add("shields", shields)
				.add("shields_after", shields_after)
				.add("drafted", drafted)
				.add("defender_asked", asked)
				.add("costliest", order_text(&harness.gs, city))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(&name, record);
			checked += 1;
		}
		harness.require(checked > 0, "The save has AI cities");
	}
}

/// The player-level choices of each AI with cities: its research and the
/// noise of it (0x00449530), the techs it would get from the human and the
/// maps' values (0x0044a5b0, 0x00449590), its best unit (0x00448b00), its
/// units by strategy where its capital stands (0x00449ea0, 0x00449f60), the
/// raiders and rival nuclear units it counts (0x00449db0, 0x0044a0c0), whether it
/// keeps each other player's city that would go over to it or razes it once
/// captured (0x00443a60, 0x00443b60), the other players' units it sees as
/// enemies (0x00558f70) and as military (0x0044a950), and whether its
/// research target is reachable (0x005614e0).
pub fn test_player_choices(harness: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/persia_cultures_ancient.SAV",
		"saves/pacific_stealth_attack.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
	] {
		harness.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Leader::COUNT as i32 {
			if !is_ai(&harness.gs, id) {
				continue;
			}
			let Some(capital) = find_city(&harness.gs, harness.gs.players[id as usize].capital)
			else {
				continue;
			};
			let (cx, cy) = city_xy(&harness.gs, capital);
			let land = i32::from(harness.gs.tiles[tile_at(&harness.gs, cx, cy)].continent());
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			let gs = &mut *harness.gs;
			let research = Leader::ai_choose_new_tech(gs, id, false);
			let noisy = Leader::ai_choose_new_tech(gs, id, true);
			let from_human = Leader::ai_pick_tech_to_steal(gs, id, 1);
			let map_all = Leader::ai_map_value(gs, id, 1, false);
			let map_territory = Leader::ai_map_value(gs, id, 1, true);
			let best = Leader::ai_best_military_land_unit(gs, id);
			let mut strategies = Vec::new();
			for s in [0, 1, 2, 8, 10, 12, 13] {
				let on = Leader::ai_num_units_with_plan_on_continent(gs, id, s, land);
				let of = Leader::ai_num_unprotected_units_with_plan_on_continent(gs, id, s, land);
				strategies.push(format!("{on}/{of}"));
			}
			// Each other player's city as one that would go over to it, and
			// as one it captured: a digit each, by city id.
			let (mut keeps, mut razes) = (String::new(), String::new());
			for c in 0..=gs.city_list.last {
				let Some(city) = find_city(gs, c) else {
					continue;
				};
				if owner(gs, city) == id {
					continue;
				}
				keeps.push(if Leader::ai_convert_city(gs, id, city) {
					'1'
				} else {
					'0'
				});
				razes.push(if Leader::ai_raze_city(gs, id, city) {
					'1'
				} else {
					'0'
				});
			}
			// The other players' units it counts as enemies and as military.
			let (mut enemies, mut military) = (0, 0);
			for u in 0..=gs.unit_list.last {
				let Some(unit) = find_unit(gs, u) else {
					continue;
				};
				if gs.units[unit].owner == id {
					continue;
				}
				if Leader::at_war_with_unit(gs, id, unit) != 0 {
					enemies += 1;
				}
				if Unit::has_military_ability(gs, unit) {
					military += 1;
				}
			}
			let reachable = research >= 0 && Leader::can_get_tech(gs, id, research);
			let current = gs.players[id as usize].research;
			let raiders = Leader::ai_num_enemy_bombing_units(gs, id);
			let rival_tactical_nukes = Leader::ai_max_human_rival_nukes(gs, id, 0);
			let rival_icbms = Leader::ai_max_human_rival_nukes(gs, id, 1);
			let record = Record::new()
				.add("research", research)
				.add("noisy", noisy)
				.add("current", current)
				.add("reachable", reachable)
				.add("tech_from_human", from_human)
				.add("map_all", map_all)
				.add("map_territory", map_territory)
				.add("best_unit", best)
				.add("landmass", land)
				.add("strategies", strategies.join(","))
				.add("raiders", raiders)
				.add("rival_tactical_nukes", rival_tactical_nukes)
				.add("rival_icbms", rival_icbms)
				.add("keeps_converted", keeps)
				.add("razes_captured", razes)
				.add("enemy_units", enemies)
				.add("military_units", military)
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(format!("{fixture}_{id}"), record);
		}
	}
}

/// The player turn's choices that change the game, one AI at a time in the
/// order the turn makes them: its landmasses' bits and targets (0x004484c0),
/// its government (0x00444970), its spies' plans (0x00445490), its research
/// (0x00561830, as the turn sets the suggestion) and the rushes of its cities
/// when it goes to war (0x00448790).
pub fn test_player_turn_choices(harness: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/xerxes_espionage.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
	] {
		harness.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Leader::COUNT as i32 {
			if !is_ai(&harness.gs, id) || harness.gs.players[id as usize].city_count == 0 {
				continue;
			}
			// The AI gains this much from a lump-sum trade (0x004c2350), so
			// the rushes can spend.
			harness.gs.players[id as usize].set_treasury(2500);
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			let landmasses = harness.gs.players[id as usize].landmass_count;
			Leader::ai_update_strategy(&mut harness.gs, id, true);
			let government = harness.gs.players[id as usize].government;
			Leader::ai_revolution(&mut harness.cx(), id);
			let government_after = harness.gs.players[id as usize].government;
			Leader::ai_espionage_upkeep(&mut harness.cx(), id);
			let suggestion = Leader::ai_choose_new_tech(&mut harness.gs, id, true);
			let set = if suggestion >= 0 {
				harness.gs.players[id as usize].set_researching(suggestion)
			} else {
				-2
			};
			let g = gold(&harness.gs, id);
			Leader::ai_prepare_for_war(&mut harness.cx(), id);
			let leader = &harness.gs.players[id as usize];
			let record = Record::new()
				.add("landmasses", landmasses)
				.add("landmasses_after", leader.landmass_count)
				.add("government", government)
				.add("government_after", government_after)
				.add("anarchy", leader.anarchy_turns)
				.add("suggestion", suggestion)
				.add("set", set)
				.add("research", leader.research)
				.add("rush_spent", g - gold(&harness.gs, id))
				.hex("world", world_digest(&harness.gs))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(format!("{fixture}_{id}"), record);
		}
	}
}

/// The trades between two AIs (0x0043f3f0 for each pair through
/// 0x0043f370, at the turn's start) and their treaties (0x0043e470), which
/// need no person; then the expiry of each AI's deals (0x0043a790).
pub fn test_ai_trades(harness: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/persia_cultures_ancient.SAV",
		"saves/persia_cultures_industrial.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
		"saves/iroquois_growth_limit.SAV",
	] {
		harness.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Leader::COUNT as i32 {
			if !is_ai(&harness.gs, id) {
				continue;
			}
			for q in 2..Leader::COUNT as i32 {
				if q == id
					|| !is_ai(&harness.gs, q)
					|| harness.gs.players[id as usize].contact[q as usize] & Leader::HAS_CONTACT
						== 0
				{
					continue;
				}
				harness.set_game_rng(SEED);
				harness.set_crt_rng(SEED);
				Leader::ai_make_diplomatic_deals_with_ai(&mut harness.cx(), id, q);
				let leader = &harness.gs.players[id as usize];
				let record = Record::new()
					.add("war", leader.at_war[q as usize] != 0)
					.add("treaties", leader.treaties[q as usize])
					.add("alliances", leader.alliances[q as usize])
					.add("embargoes", leader.embargoes[q as usize])
					.hex("world", world_digest(&harness.gs))
					.hex("rng", harness.game_rng())
					.hex("crt_rng", harness.crt_rng());
				harness.check_in(
					"player_propose_treaties",
					"0x0043e470",
					format!("{fixture}_{id}_{q}"),
					record,
				);
			}
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			Leader::ai_make_trade_deals_with_ai(&mut harness.cx(), id);
			let r = Record::new()
				.add("techs", harness.gs.players[id as usize].tech_count)
				.hex("world", world_digest(&harness.gs))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(format!("{fixture}_{id}"), r);
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			Leader::ai_deal_upkeep(&mut harness.cx(), id);
			let record = Record::new()
				.hex("world", world_digest(&harness.gs))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check_in(
				"player_expire_deals",
				"0x0043a790",
				format!("{fixture}_{id}"),
				record,
			);
		}
	}
}

/// Each AI that knows the human and the offers its turn's meeting makes
/// (player_begin_turn, 0x00446840): an alliance or embargo against a third
/// player (0x0043dbc0, 0x0043de10) with the meeting's flags, its terms for
/// peace at war (0x0043d610, as the diplomacy screen asks), whether the
/// human's units crowd it (0x00440cc0), and the counter-offers the
/// diplomacy screen asks for (0x0043bcd0): what the human must add for a
/// tech of the AI's, and what the AI would give for one of the human's.
pub fn test_offers_to_human(harness: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/iroquois_democracy_war_weary.SAV",
		"saves/persia_cultures_industrial.SAV",
		"saves/xerxes_rich_rivals_tribute.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
		"saves/persia_cultures_ancient.SAV",
	] {
		harness.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Leader::COUNT as i32 {
			if !is_ai(&harness.gs, id) {
				continue;
			}
			let ai = &harness.gs.players[id as usize];
			if ai.contact[1] & Leader::HAS_CONTACT == 0 || ai.city_count == 0 {
				continue;
			}
			let name = format!("{fixture}_{id}");
			let mut result = Record::new().add("war", ai.at_war[1] != 0);
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			{
				let (mut theirs, mut ours) = (offer(), offer());
				let mut third = -1;
				let made = Leader::ai_create_military_alliance_offer(
					&mut harness.gs,
					id,
					&mut theirs,
					&mut ours,
					1,
					1,
					1,
					&mut third,
				);
				result = result
					.add("alliance", made)
					.add("alliance_against", third)
					.add(
						"alliance_terms",
						format!("{}|{}", terms(&theirs), terms(&ours)),
					);
			}
			{
				let (mut theirs, mut ours) = (offer(), offer());
				let mut third = -1;
				let made = Leader::ai_create_trade_embargo_offer(
					&mut harness.gs,
					id,
					&mut theirs,
					&mut ours,
					1,
					1,
					1,
					&mut third,
				);
				result = result
					.add("embargo", made)
					.add("embargo_against", third)
					.add(
						"embargo_terms",
						format!("{}|{}", terms(&theirs), terms(&ours)),
					);
			}
			{
				let (mut first, mut second) = (offer(), offer());
				let made = Leader::ai_give_peace_treaty_offer(
					&mut harness.gs,
					id,
					&mut first,
					&mut second,
					1,
				);
				result = result
					.add("peace_terms", made)
					.add("peace_asks", terms(&first))
					.add("peace_gives", terms(&second));
			}
			let crowded = Leader::ai_is_threatened_by(&mut harness.gs, id, 1);
			let r = result
				.add("crowded", crowded)
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check_in(
				"leader_ai_create_military_alliance_offer",
				"0x0043dbc0",
				&name,
				r,
			);

			// The first tech one of the two has that the other can learn.
			let first_to_trade = |from: i32, to: i32| {
				(0..harness.gs.scenario.tech_count).find(|&t| {
					Leader::has_tech(&harness.gs, from, t)
						&& Leader::tech_available(&harness.gs, to, t)
				})
			};
			let (theirs_tech, ours_tech) = (first_to_trade(id, 1), first_to_trade(1, id));
			const ITEM_TECH: i32 = 8;
			let mut counter = Record::new()
				.add("ai_tech", theirs_tech.unwrap_or(-1))
				.add("human_tech", ours_tech.unwrap_or(-1));
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			if let Some(theirs_tech) = theirs_tech {
				// The human asks for the AI's tech and asks what it wants
				// for it (`civ3_ui::diplomacy::diplomacy_click`,
				// say_ask_for_counter).
				let (mut offered, mut asked): (OfferList, OfferList) = (offer(), offer());
				asked.insert_at_end(ITEM_TECH, theirs_tech, 0);
				let made = Leader::ai_create_counter_offer(
					&mut harness.cx(),
					id,
					&mut offered,
					&mut asked,
					1,
					0,
					1,
					true,
				);
				counter = counter.add("wants", made).add("wanted", terms(&offered));
			}
			if let Some(ours_tech) = ours_tech {
				// The human offers its tech and asks what the AI gives for it
				// (say_ask_for_exchange).
				let (mut given, mut offered): (OfferList, OfferList) = (offer(), offer());
				offered.insert_at_end(ITEM_TECH, ours_tech, 0);
				let made = Leader::ai_create_counter_offer(
					&mut harness.cx(),
					1,
					&mut given,
					&mut offered,
					id,
					0,
					1,
					false,
				);
				counter = counter.add("gives", made).add("given", terms(&given));
			}
			let r = counter
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check_in("leader_ai_create_counter_offer", "0x0043bcd0", &name, r);
		}
	}
}

/// The human's units the AI sees in its territory, which its warning names
/// the nearest city for (0x004380f0's search).
fn visible_intruders(gs: &GameState, ai: i32) -> usize {
	let ai_id = gs.players[ai as usize].id;
	(0..=gs.unit_list.last)
		.filter_map(|id| find_unit(gs, id))
		.filter(|&u| {
			let (x, y) = xy(gs, u);
			gs.units[u].owner == 1
				&& Unit::is_visible_to(gs, u, ai_id, 0)
				&& i32::from(gs.tiles[tile_at(gs, x, y)].territory()) == ai_id
		})
		.count()
}

/// The AI's meetings with the human of a single-player game, which open the
/// diplomacy screen; the human leaves each with Escape (the threat after its
/// first answer). The turn's start holds the meeting its contact asks for
/// (0x0043dfd0): the greeting, or with `propose` a forced proposal
/// (0x00439a10) else the warning; it warns (0x004380f0) and threatens
/// (0x00438370) intruders. A meeting the screen holds records the screen's
/// own draws (the advisor's remark, the leader's animation) and its
/// answers, which the app's rule tests check; here only a warning with no
/// intruder to name, which opens nothing.
pub fn test_human_meetings(harness: &mut Harness) {
	for (save, ai) in [
		("saves/persia_cultures_industrial.SAV", 2u32),
		("saves/benchmark_civ3complete.SAV", 3),
		("saves/iroquois_growth_limit.SAV", 6),
	] {
		let name = format!("{}_{ai}", fixture_name(save));
		let a = ai as i32;
		harness.load_save(save);
		let leader = &harness.gs.players[a as usize];
		let knows = is_ai(&harness.gs, a)
			&& leader.contact[1] & Leader::HAS_CONTACT != 0
			&& harness.ui.screen_player() == 1
			&& harness.gs.game.is_offline_mp == 0;
		harness.require(knows, "The AI knows the single player");
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let intruders = visible_intruders(&harness.gs, a);
		if intruders > 0 {
			continue;
		}
		Leader::ai_border_warning(&mut harness.cx(), a, 1);
		let (leader, human) = (&harness.gs.players[a as usize], &harness.gs.players[1]);
		let record = Record::new()
			.add("contact", leader.contact[1])
			.add("wait", leader.contact_cooldown[1])
			.add(
				"threats",
				human.relations[ai as usize][Leader::BORDER_THREATS as usize],
			)
			.add("war", leader.at_war[1] != 0)
			.add("treaties", leader.treaties[1])
			.add("ai_gold", leader.gold_key + leader.gold_rest)
			.add("human_gold", human.gold_key + human.gold_rest)
			.hex("world", world_digest(&harness.gs))
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng())
			.add("intruders", intruders);
		harness.check_in("leader_ai_border_warning", "0x004380f0", &name, record);
	}
}

/// The hotseat AI's unforced proposals (0x00439a10, its turn's meeting
/// at 0x0044740f): the makers it tries and the draws that let each one go
/// to the receiver's queue (0x0056b4a0); then the receiver's turn opens the
/// screen with the queued deal (0x0056b680), which the person leaves.
pub fn test_hotseat_proposals(harness: &mut Harness) {
	const RIVAL_ID: usize = 3;
	// The chances of each proposal come from rand() (0x0043a00c on).
	for crt_seed in [0u32, 1, 2, 3, 4, 5, SEED] {
		harness.load_save("saves/hotseat_ai_meeting.SAV");
		let human_id = harness.ui.screen_player();
		let hu = human_id as usize;
		harness.require(
			harness.gs.game.is_offline_mp != 0
				&& harness.gs.players[RIVAL_ID].at_war[hu] == 0
				&& harness.gs.players[hu].deal_waiting[RIVAL_ID] == 0,
			"The hotseat AI is at peace with no pending trade",
		);
		// First contact (0x00501cd0), the debug treasury and Spain's
		// Pottery give the two something to trade, as in
		// test_hotseat_ai_offer.
		Leader::meet_civ(&mut harness.cx(), RIVAL_ID as i32, human_id, false);
		let money = gold(&harness.gs, human_id);
		harness.gs.players[hu].set_treasury(money + 1000);
		let pottery = (0..harness.gs.scenario.tech_count)
			.find(|&t| scenario::tech(&harness.gs, t).name.view() == b"Pottery");
		harness.require(
			pottery.is_some_and(|pottery| Leader::tech_available(&harness.gs, human_id, pottery)),
			"India can learn Pottery",
		);
		let pottery = pottery.unwrap();
		if !Leader::has_tech(&harness.gs, RIVAL_ID as i32, pottery) {
			Leader::tech_achieved(&mut harness.cx(), RIVAL_ID as i32, pottery, false, 1, true);
		}
		harness.set_game_rng(SEED);
		harness.set_crt_rng(crt_seed);
		let made =
			Leader::ai_make_deals_with_human(&mut harness.cx(), RIVAL_ID as i32, human_id, 0);
		let human = &harness.gs.players[hu];
		let waiting = human.deal_waiting[RIVAL_ID] != 0;
		let name = format!("crt_seed_{crt_seed}");
		let record = Record::new()
			.add("made", made)
			.add("waiting", waiting)
			.add("message", human.deal_message[RIVAL_ID])
			.add("argument", human.deal_arg[RIVAL_ID])
			.add("ours", terms(&human.hotseat_our_offers[RIVAL_ID]))
			.add("theirs", terms(&human.hotseat_their_offers[RIVAL_ID]))
			.add("wait", harness.gs.players[RIVAL_ID].contact_cooldown[hu])
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(&name, record);
		if !waiting {
			continue;
		}
		// The audience the receiver is asked for; the person declines.
		harness.queue_input("click 730 252");
		Leader::handle_queued_ai_diplomacy(&mut harness.cx(), human_id, RIVAL_ID as i32);
		let human = &harness.gs.players[hu];
		let record = Record::new()
			.add("waiting", human.deal_waiting[RIVAL_ID])
			.add("message", human.deal_message[RIVAL_ID])
			.add("ours", terms(&human.hotseat_our_offers[RIVAL_ID]))
			.add("theirs", terms(&human.hotseat_their_offers[RIVAL_ID]))
			.add("treaties", harness.gs.players[RIVAL_ID].treaties[hu])
			.add("human_gold", gold(&harness.gs, human_id))
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check_in("player_ai_propose", "0x0056b680", &name, record);
	}
}

/// The strategies no saved AI unit stands for: the explorers (3), cruise
/// missiles (5), air transports (9), leaders (14), naval missile carriers
/// (17) and flag units (18). The game's debug unit creator (0x004e6cb0, the
/// main screen's Shift+F1) puts each in a coastal city of the AI at war,
/// where its turn (0x00467130) dispatches it (0x004611f0).
pub fn test_spawned_unit_turns(harness: &mut Harness) {
	for (fixture, save, ai) in [
		("war", "saves/doomstacked_gog.SAV", 4u32),
		("peace", "saves/benchmark_civ3complete.SAV", 2),
	] {
		for type_name in [
			"Explorer",
			"Cruise Missile",
			"Helicopter",
			"Leader",
			"Nuclear Submarine",
			"Princess",
		] {
			harness.load_save(save);
			let a = ai as i32;
			harness.require(is_ai(&harness.gs, a), "The saved rival is an AI");
			let port = (0..=harness.gs.city_list.last)
				.filter_map(|id| find_city(&harness.gs, id))
				.find(|&city| {
					let (x, y) = city_xy(&harness.gs, city);
					let (mut direction, mut sea) = (0, 0);
					owner(&harness.gs, city) == a
						&& Civ3World::sea_direction(
							&harness.gs,
							x,
							y,
							owner(&harness.gs, city),
							Some(&mut direction),
							Some(&mut sea),
						)
						&& direction > 0
				});
			harness.require(port.is_some(), "The AI has a port");
			let port = port.unwrap();
			// The scenario has two Nuclear Submarines; the second is the
			// missile carrier (strategy 17).
			let r#type = type_named(&harness.gs, type_name).map(|first| {
				if type_name != "Nuclear Submarine" {
					return first;
				}
				(first + 1..harness.gs.scenario.unit_type_count)
					.rev()
					.find(|&id| super::type_name_is(&harness.gs, id, type_name))
					.unwrap_or(first)
			});
			harness.require(r#type.is_some(), "The stock rules have the unit");
			let r#type = r#type.unwrap();
			let (px, py) = city_xy(&harness.gs, port);
			let unit = Leader::spawn_unit(&mut harness.cx(), a, r#type, px, py, -1, -1, 1, 0, -1);
			harness.require(
				unit.is_some(),
				"The debug creator places the unit in the port",
			);
			let unit = unit.unwrap();
			let id = harness.gs.units[unit].id;
			Unit::upkeep(&mut harness.cx(), unit);
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			Unit::ai_take_turn(&mut harness.cx(), unit);
			let after = find_unit(&harness.gs, id);
			let gs = &*harness.gs;
			let city_data = &gs.cities[port];
			let name = format!("{fixture}_strategy_{}", first_strategy(gs, unit));
			let record = Record::new()
				.add("type", r#type)
				.add("port", city_data.id)
				.add("x", city_data.x)
				.add("y", city_data.y)
				.add("alive", after.is_some())
				.add("x_after", after_field(gs, after, |u| u.x))
				.add("y_after", after_field(gs, after, |u| u.y))
				.add("state_after", after_field(gs, after, |u| u.orders))
				.add("container_after", after_field(gs, after, |u| u.container))
				.hex("world", world_digest(gs))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check(name, record);
		}
	}
}

/// A settler's escort list in Madrid: riflemen join it by the defender's
/// escort search (0x0044ec70, unit_set_protected_unit 0x005b2f10 and
/// unit_add_protector 0x005b2cd0), the settler's wants and checks (slots
/// 0x14, 0x20, 0x24), the list's walk (0x005b21e0) and membership
/// (0x005b21b0, 0x005b2ed0), the escorts' release where the settler's tile
/// is a city (0x0044e730), the escort's own turn (0x0044e8e0), and the
/// settler's release of all of them (0x005b2bc0).
pub fn test_escort_lists(harness: &mut Harness) {
	harness.load_save("saves/rome_multiplayer.SAV");
	let port = city_at(&harness.gs, 29, 55);
	harness.require(
		port.is_some_and(|c| {
			super::named(&harness.gs, c, "Madrid") && is_ai(&harness.gs, owner(&harness.gs, c))
		}),
		"Madrid belongs to a saved AI",
	);
	let port = port.unwrap();
	let settler = spawn_port_unit(harness, port, "Settler");
	harness.require(settler.is_some(), "The settler starts in Madrid");
	let settler = settler.unwrap();
	let list = |gs: &mut GameState| {
		let mut ids = Vec::new();
		let mut cursor = 0;
		let mut id = gs.units[settler].protectors.next_id(&mut cursor, true);
		while id != -1 {
			ids.push(id.to_string());
			id = gs.units[settler].protectors.next_id(&mut cursor, false);
		}
		if ids.is_empty() {
			"none".to_owned()
		} else {
			ids.join(",")
		}
	};
	let state = |harness: &mut Harness, name: &str| {
		let (mut any, mut moving) = (0u8, 0u8);
		Unit::ai_check_protector_status(&mut harness.gs, settler, &mut any, &mut moving);
		let protectors = list(&mut harness.gs);
		let has_any = harness.gs.units[settler].protectors.any_valid();
		let has = harness.gs.units[settler].has_protectors();
		let needed = Unit::ai_max_num_protectors(&mut harness.gs, settler);
		let enough = Unit::ai_has_enough_protectors(&mut harness.gs, settler);
		let (sx, sy) = xy(&harness.gs, settler);
		let released = Unit::ai_stop_protecting(&mut harness.gs, settler, sx, sy);
		let record = Record::new()
			.add("protectors", protectors)
			.add("any", has_any)
			.add("has", has)
			.add("needed", needed)
			.add("enough", enough)
			.add("with_it", any)
			.add("moving", moving)
			.add("released_in_city", released)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check_in("unit_next_protector", "0x005b21e0", name, record);
	};
	harness.set_game_rng(SEED);
	harness.set_crt_rng(SEED);
	state(harness, "unescorted");
	let mut guards = Vec::new();
	for i in 0..4 {
		let guard = spawn_port_unit(harness, port, "Rifleman");
		harness.require(guard.is_some(), "A rifleman starts in Madrid");
		let guard = guard.unwrap();
		guards.push(guard);
		let joined = Unit::ai_protect_plan(&mut harness.cx(), guard, 13, false, false, false);
		let protected_unit_id = harness.gs.units[guard].protected_unit_id;
		let record = Record::new()
			.add("joined", joined)
			.add("protected_unit_id", protected_unit_id)
			.add("protectors", list(&mut harness.gs))
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check_in(
			"unit_ai_protect_plan",
			"0x0044ec70",
			format!("rifleman_{}", i + 1),
			record,
		);
	}
	state(harness, "escorted");
	// The escort's turn in the city where its settler stands.
	let escorted = Unit::ai_protect(&mut harness.cx(), guards[0]);
	let g = &harness.gs.units[guards[0]];
	let (protected_unit_id, guard_state) = (g.protected_unit_id, g.orders);
	let record = Record::new()
		.add("had_turn", escorted)
		.add("protected_unit_id", protected_unit_id)
		.add("state", guard_state)
		.add("protectors", list(&mut harness.gs))
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check_in("unit_ai_protect", "0x0044e8e0", "in_city", record);
	Unit::set_protected_unit(&mut harness.cx(), guards[1], -1);
	state(harness, "one_left");
	Unit::clear_protection(&mut harness.cx(), settler);
	state(harness, "released");
	let e = |k: usize| harness.gs.units[guards[k]].protected_unit_id;
	let s = |k: usize| harness.gs.units[guards[k]].orders;
	let record = Record::new()
		.add(
			"protected_unit_ids",
			format!("{},{},{},{}", e(0), e(1), e(2), e(3)),
		)
		.add("states", format!("{},{}", s(0), s(2)))
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check_in(
		"unit_clear_protection",
		"0x005b2bc0",
		"guards_after_release",
		record,
	);
}

/// The searches the AI's move functions choose targets and routes by, for
/// the first units of each strategy of every AI in two real games: a city
/// and a colony to go to (0x0044d610, 0x0044d980), an airbase and a radar
/// tower (0x0044e0a0, 0x0044e2e0), a transport on its tile (0x0044ce50), the
/// values of pillaging, bombarding, striking and dropping on the tiles
/// around it (0x0044c130, 0x0044c340, 0x0044cd40, 0x0044b870), and whether
/// its owner holds land near its nearest city (0x0044b570).
pub fn test_unit_searches(harness: &mut Harness) {
	for save in [
		"saves/doomstacked_gog.SAV",
		"saves/pacific_stealth_attack.SAV",
	] {
		harness.load_save(save);
		let fixture = fixture_name(save);
		let mut seen = [0u32; Leader::COUNT as usize];
		for id in 0..=harness.gs.unit_list.last {
			let Some(unit) = find_unit(&harness.gs, id) else {
				continue;
			};
			let owner = harness.gs.units[unit].owner;
			if !is_ai(&harness.gs, owner) || harness.gs.units[unit].container != -1 {
				continue;
			}
			let k = first_strategy(&harness.gs, unit);
			if seen[owner as usize] & (1 << k) != 0 {
				continue;
			}
			seen[owner as usize] |= 1 << k;
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			let (ux, uy) = xy(&harness.gs, unit);
			let r#type = harness.gs.units[unit].r#type;
			let city = Unit::ai_react_to_empty_city(&mut harness.cx(), unit, false, 3);
			let own_city = Unit::ai_react_to_empty_city(&mut harness.cx(), unit, true, 3);
			let colony = Unit::ai_react_to_empty_colony(&mut harness.cx(), unit, false, 3);
			let airbase = Unit::ai_react_to_empty_airbase(&mut harness.cx(), unit, 3);
			let radar = Unit::ai_react_to_empty_radar_tower(&mut harness.cx(), unit, 3);
			let transport =
				i32::from(Unit::find_transport(&mut harness.gs, unit, ux, uy).is_some());
			let mut record = Record::new()
				.add("owner", owner)
				.add("type", r#type)
				.add("strategy", k)
				.add("city", city)
				.add("own_city", own_city)
				.add("colony", colony)
				.add("airbase", airbase)
				.add("radar", radar)
				.add("transport", transport);
			if let Some(nearest) = city_at(&harness.gs, ux, uy) {
				record = record.add(
					"holds_near_city",
					Unit::ai_enemy_city_is_threatened(&mut harness.gs, unit, nearest),
				);
			}
			let mut values = String::new();
			for n in 1..9 {
				let (x, y) = neighbor(&harness.gs, ux, uy, n);
				if !harness.gs.scenario.map.in_bounds(x, y) {
					continue;
				}
				let pillage = Unit::ai_pillage_value(&mut harness.gs, unit, x, y);
				let bombard = Unit::ai_artillery_value(&mut harness.cx(), unit, x, y);
				let strike = Unit::ai_cruise_value(&mut harness.gs, unit, x, y);
				let airdrop = Unit::ai_airdrop_value(&mut harness.gs, unit, x, y);
				write!(values, "{pillage}/{bombard}/{strike}/{airdrop};").unwrap();
			}
			let r = record
				.add("around", values)
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check_in(
				"unit_ai_react_to_empty_city",
				"0x0044d610",
				format!("{fixture}_unit_{id}"),
				r,
			);
		}
	}
}

/// Whether each lasting deal between two AIs ends once its turn has
/// passed (0x004398b0, which the expiry at 0x0043a790 asks of every deal
/// record pair whose turn is not after the game's), and an AI's capital set
/// to its largest other city (0x0055cb20), as a Palace built there sets it.
pub fn test_deals_and_capital(harness: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
		"saves/persia_cultures_industrial.SAV",
	] {
		harness.load_save(save);
		let fixture = fixture_name(save);
		harness.set_game_rng(SEED);
		harness.set_crt_rng(SEED);
		let mut ends = String::new();
		let mut deals = 0;
		for id in 2..Leader::COUNT as i32 {
			if !is_ai(&harness.gs, id) {
				continue;
			}
			for k in 2..Leader::COUNT as i32 {
				if k == id || !is_ai(&harness.gs, k) {
					continue;
				}
				let mut theirs = harness.gs.players[k as usize].active_deals[id as usize].head;
				let mut mine = harness.gs.players[id as usize].active_deals[k as usize].head;
				while let (Some(t), Some(m)) = (theirs, mine) {
					let their_list = &harness.gs.players[k as usize].active_deals[id as usize];
					let my_list = &harness.gs.players[id as usize].active_deals[k as usize];
					let their_count = their_list.nodes[t].item[1];
					let mine_count = my_list.nodes[m].item[1];
					if my_list.nodes[m].item[2] <= harness.gs.game.turn {
						let ended =
							Leader::ai_cancel_deal_with_ai(&mut harness.gs, id, t, m, k) != 0;
						write!(ends, "{id}>{k}:{} ", u8::from(ended)).unwrap();
						deals += 1;
					}
					let their_list = &harness.gs.players[k as usize].active_deals[id as usize];
					for _ in 0..=their_count {
						let Some(t) = theirs else {
							break;
						};
						theirs = their_list.nodes[t].next;
					}
					let my_list = &harness.gs.players[id as usize].active_deals[k as usize];
					for _ in 0..=mine_count {
						let Some(m) = mine else {
							break;
						};
						mine = my_list.nodes[m].next;
					}
				}
			}
		}
		let record = Record::new()
			.add("deals", deals)
			.add(
				"ends",
				if ends.is_empty() {
					"none".to_owned()
				} else {
					ends
				},
			)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check_in("player_deal_ends", "0x004398b0", &fixture, record);

		// The first AI with a city besides its capital.
		let moved = (2..Leader::COUNT as i32)
			.filter(|&id| is_ai(&harness.gs, id))
			.find_map(|id| Some((id, largest_other_city(&harness.gs, id)?)));
		if let Some((id, largest)) = moved {
			let before = harness.gs.players[id as usize].capital;
			harness.set_game_rng(SEED);
			harness.set_crt_rng(SEED);
			Leader::move_capital_city(&mut harness.cx(), id, Some(largest));
			let record = Record::new()
				.add("before", before)
				.add("capital", harness.gs.players[id as usize].capital)
				.hex("world", world_digest(&harness.gs))
				.hex("rng", harness.game_rng())
				.hex("crt_rng", harness.crt_rng());
			harness.check_in(
				"player_set_capital",
				"0x0055cb20",
				format!("{fixture}_{id}"),
				record,
			);
		}
	}
}

/// The player's largest city but its capital, the first of the largest.
fn largest_other_city(gs: &GameState, player: i32) -> Option<CityRef> {
	let capital = gs.players[player as usize].capital;
	let mut largest: Option<CityRef> = None;
	for city in (0..=gs.city_list.last).filter_map(|c| find_city(gs, c)) {
		if owner(gs, city) != player || gs.cities[city].id == capital {
			continue;
		}
		if largest.is_none_or(|l| gs.cities[city].population.size > gs.cities[l].population.size) {
			largest = Some(city);
		}
	}
	largest
}
