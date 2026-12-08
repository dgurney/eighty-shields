//! The groups ai_units and ai_players: the AI's turns of its units, cities
//! and players in real games, its meetings with people, and the first turn
//! of a new game.

use std::fmt::Write;

use civ3_game::city::{City, CityOrder, CityRef};
use civ3_game::interface::Interface;
use civ3_game::map::Map;
use civ3_game::map::map::city_at;
use civ3_game::player::{Player, TripleList};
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
pub fn test_unit_turns(h: &mut Harness) {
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
		h.load_save(save);
		let mut seen = 0u32;
		let mut barbarian = false;
		let mut turns = 0;
		let mut id = 0;
		while id <= h.gs.unit_list.last {
			let this = id;
			id += 1;
			let Some(u) = find_unit(&h.gs, this) else {
				continue;
			};
			if h.gs.units[u].container != -1 {
				continue;
			}
			let o = h.gs.units[u].owner;
			// The unit's first strategy, or none for the barbarians'.
			let strategy = if o == 0 {
				if barbarian {
					continue;
				}
				barbarian = true;
				None
			} else {
				if !is_ai(&h.gs, o) {
					continue;
				}
				let k = first_strategy(&h.gs, u);
				if seen & (1 << k) != 0 {
					continue;
				}
				seen |= 1 << k;
				Some(k)
			};
			let unit = &h.gs.units[u];
			let (r#type, x, y, state) = (unit.r#type, unit.x, unit.y, unit.state);
			Unit::start_turn(&mut h.cx(), u);
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			Unit::take_turn(&mut h.cx(), u);
			let after = find_unit(&h.gs, this);
			let name = match strategy {
				None => format!("{fixture}_barbarian"),
				Some(k) => format!("{fixture}_strategy_{k}"),
			};
			let gs = &*h.gs;
			let goto = after.map_or("-".to_owned(), |a| {
				format!("{},{}", gs.units[a].goto_x, gs.units[a].goto_y)
			});
			let r = Record::new()
				.add("unit", this)
				.add("owner", o)
				.add("type", r#type)
				.add("x", x)
				.add("y", y)
				.add("state", state)
				.add("alive", after.is_some())
				.add("x_after", after_field(gs, after, |u| u.x))
				.add("y_after", after_field(gs, after, |u| u.y))
				.add("state_after", after_field(gs, after, |u| u.state))
				.add("container_after", after_field(gs, after, |u| u.container))
				.add("escortee_after", after_field(gs, after, |u| u.escortee))
				.add("goto", goto)
				.hex("world", world_digest(gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(name, r);
			turns += 1;
		}
		h.require(turns > 0, "The save has AI units");
	}
}

/// The AI's own units' standing orders, both passes (0x00449b20): the
/// workers' jobs first, then every other unit's orders by strategy pass.
pub fn test_player_unit_orders(h: &mut Harness) {
	for (fixture, save, ruler) in [
		("late_rival", "saves/benchmark_civ3complete.SAV", 2u32),
		("war_rival", "saves/doomstacked_gog.SAV", 4),
		("workers_rival", "saves/idle_workers_gog.SAV", 4),
		("pacific_rival", "saves/pacific_stealth_attack.SAV", 5),
	] {
		h.load_save(save);
		let r = ruler as i32;
		h.require(
			is_ai(&h.gs, r) && h.gs.players[r as usize].unit_count > 0,
			"The saved AI has units",
		);
		for id in 0..=h.gs.unit_list.last {
			if let Some(u) = find_unit(&h.gs, id)
				&& h.gs.units[u].owner == r
			{
				Unit::start_turn(&mut h.cx(), u);
			}
		}
		for jobs in [true, false] {
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			let before = h.gs.players[r as usize].unit_count;
			Player::run_unit_orders(&mut h.cx(), r, jobs);
			let rec = Record::new()
				.add("ruler", ruler)
				.add("units_before", before)
				.add("units_after", h.gs.players[r as usize].unit_count)
				.hex("world", world_digest(&h.gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(
				format!("{fixture}{}", if jobs { "_jobs" } else { "_orders" }),
				rec,
			);
		}
	}
}

/// The first turn between the players (perform_interturn, 0x004f5ef0) of a
/// new Quick Start game on a random world: each AI's start of turn and both
/// unit-order passes (0x00449b20) take its Settler to 0x0045f630, which
/// founds the first city where it starts unless the site is blocked; no
/// city can block it before the first turn, so every AI ends the turn with
/// a capital whatever the world. The world's seed is new each run;
/// CIV3R_RULE_SEED repeats one. The person's turn is not played.
pub fn test_first_turn_capitals(h: &mut Harness) {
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
	h.new_game(world);
	let ais: Vec<i32> = (1..Player::COUNT as i32)
		.filter(|&id| is_ai(&h.gs, id))
		.collect();
	for &id in &ais {
		require(
			h,
			h.gs.players[id as usize].city_count == 0,
			"No AI has a city before the first turn",
		);
	}
	require(h, !ais.is_empty(), "The new game has AI players");
	let turn = h.gs.game.turn;
	h.set_game_rng(world);
	civ3_game::turn_loop::interturn(&mut h.cx());
	require(
		h,
		h.gs.game.turn == turn + 1,
		"The interturn ends the first turn",
	);
	let mut without = 0;
	for &id in &ais {
		let capital = find_city(&h.gs, h.gs.players[id as usize].capital);
		if capital.is_some_and(|c| owner(&h.gs, c) == id) {
			continue;
		}
		without += 1;
		eprintln!("AI {id} has no capital after the first turn (CIV3R_RULE_SEED={seed_text})");
	}
	require(
		h,
		without == 0,
		"Every AI founds its capital on the first turn",
	);
	let r = Record::new().add("ais_without_capital", without);
	h.check("every_ai_founds_capital", r);
}

fn order_text(gs: &GameState, city: CityRef) -> String {
	let o = &gs.cities[city].order;
	format!("{}:{}", o.r#type, o.id)
}

/// Up to six cities of each AI in a real game: what its slots tell the
/// production, worker and defence choices (`civ3_game::ai::ai_city_slots`),
/// then what its production choice (0x0042c8a0) picks, then its AI turn
/// (0x00433ee0: the threat's drafts and defenders, flag rushes, upgrades
/// and the reasons it hurries), then the set-production slot (0x00436fe0)
/// with the defender request and the costliest build (0x00436bb0).
pub fn test_city_turns(h: &mut Harness) {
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
		h.load_save(save);
		let mut taken = [0i32; Player::COUNT as usize];
		let mut checked = 0;
		if gold_set >= 0 {
			// A lump-sum trade can leave the AI this much (0x004c2350).
			for id in 1..Player::COUNT as i32 {
				if is_ai(&h.gs, id) {
					h.gs.players[id as usize].set_treasury(gold_set);
				}
			}
		}
		for id in 0..=h.gs.city_list.last {
			let Some(city) = find_city(&h.gs, id) else {
				continue;
			};
			let o = owner(&h.gs, city);
			if !is_ai(&h.gs, o) || taken[o as usize] >= 6 {
				continue;
			}
			taken[o as usize] += 1;
			let name = format!("{fixture}_city_{id}");
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			if gold_set < 0 {
				let (mut flags, mut holds, mut ships) = (0i32, 0u8, 0u8);
				let flagged = City::flag_needs(&mut h.gs, city, &mut flags, &mut holds, &mut ships);
				let defender = City::best_defender(&mut h.gs, city, false, false);
				let draftable = City::best_defender(&mut h.gs, city, true, false);
				let with_offence = City::best_defender(&mut h.gs, city, false, true);
				let order = h.gs.cities[city].order;
				let order_counts =
					order.r#type == City::UNIT && City::counts_unit(&mut h.gs, None, order.id);
				let wanted = City::defenders_wanted(&mut h.gs, city);
				let supported = City::supported_units(&mut h.gs, city);
				let faces = City::luxury_faces(&mut h.gs, city, false);
				let faces_market = City::luxury_faces(&mut h.gs, city, true);
				let polluted = City::has_polluted_tile(&mut h.gs, city);
				let idle_tiles = City::tiles_without_jobs(&mut h.cx(), city, 0);
				let idle_tiles_exact = City::tiles_without_jobs(&mut h.cx(), city, 1);
				let worst_tile = City::worst_worked_tile(&mut h.gs, city);
				let keeps = defender >= 0 && City::keeps_defender(&mut h.gs, city, defender);
				let enough = City::enough_defenders(&mut h.gs, city);
				let r = Record::new()
					.add("owner", h.gs.cities[city].owner)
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
					.hex("rng", h.game_rng())
					.hex("crt_rng", h.crt_rng());
				h.check_in("city_ai_flags", "0x0042c3a0", &name, r);
			}
			let before = order_text(&h.gs, city);
			let mut choice = CityOrder::default();
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			City::choose_production(&mut h.cx(), city, &mut choice);
			let chosen = format!("{}:{}", choice.r#type, choice.id);
			let g = gold(&h.gs, o);
			let shields = h.gs.cities[city].shields;
			let units = h.gs.players[o as usize].unit_count;
			City::ai_manage(&mut h.cx(), city);
			let managed = order_text(&h.gs, city);
			let spent = g - gold(&h.gs, o);
			let shields_after = h.gs.cities[city].shields;
			let drafted = h.gs.players[o as usize].unit_count - units;
			City::ai_set_production(&mut h.cx(), city, true);
			let asked = order_text(&h.gs, city);
			City::build_costliest(&mut h.cx(), city);
			let r = Record::new()
				.add("owner", h.gs.cities[city].owner)
				.add("before", before)
				.add("chosen", chosen)
				.add("managed", managed)
				.add("gold_spent", spent)
				.add("shields", shields)
				.add("shields_after", shields_after)
				.add("drafted", drafted)
				.add("defender_asked", asked)
				.add("costliest", order_text(&h.gs, city))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(&name, r);
			checked += 1;
		}
		h.require(checked > 0, "The save has AI cities");
	}
}

/// The player-level choices of each AI with cities: its research and the
/// noise of it (0x00449530), the techs it would get from the human and the
/// maps' values (0x0044a5b0, 0x00449590), its best unit (0x00448b00), its
/// units by strategy where its capital stands (0x00449ea0, 0x00449f60), the
/// raiders and rival navies it fears (0x00449db0, 0x0044a0c0), whether it
/// keeps each other player's city that would go over to it or razes it once
/// captured (0x00443a60, 0x00443b60), the other players' units it sees as
/// enemies (0x00558f70) and as military (0x0044a950), and whether its
/// research target is reachable (0x005614e0).
pub fn test_player_choices(h: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/persia_cultures_ancient.SAV",
		"saves/pacific_stealth_attack.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
	] {
		h.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Player::COUNT as i32 {
			if !is_ai(&h.gs, id) {
				continue;
			}
			let Some(capital) = find_city(&h.gs, h.gs.players[id as usize].capital) else {
				continue;
			};
			let (cx, cy) = city_xy(&h.gs, capital);
			let land = i32::from(h.gs.tiles[tile_at(&h.gs, cx, cy)].landmass());
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			let gs = &mut *h.gs;
			let research = Player::choose_research(gs, id, false);
			let noisy = Player::choose_research(gs, id, true);
			let from_human = Player::best_tech_from(gs, id, 1);
			let map_all = Player::map_value(gs, id, 1, false);
			let map_territory = Player::map_value(gs, id, 1, true);
			let best = Player::best_unit(gs, id);
			let mut strategies = Vec::new();
			for s in [0, 1, 2, 8, 10, 12, 13] {
				let on = Player::strategy_units_on(gs, id, s, land);
				let of = Player::units_of_strategy_on(gs, id, s, land);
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
				keeps.push(if Player::accepts_converted_city(gs, id, city) {
					'1'
				} else {
					'0'
				});
				razes.push(if Player::razes_captured_city(gs, id, city) {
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
				if Player::is_enemy_unit(gs, id, unit) != 0 {
					enemies += 1;
				}
				if Unit::has_military_ability(gs, unit) {
					military += 1;
				}
			}
			let reachable = research >= 0 && Player::tech_reachable(gs, id, research);
			let current = gs.players[id as usize].research;
			let raiders = Player::raiders_in_range(gs, id);
			let navy = Player::rivals_navy(gs, id, 0);
			let armed_navy = Player::rivals_navy(gs, id, 1);
			let r = Record::new()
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
				.add("navy", navy)
				.add("armed_navy", armed_navy)
				.add("keeps_converted", keeps)
				.add("razes_captured", razes)
				.add("enemy_units", enemies)
				.add("military_units", military)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(format!("{fixture}_{id}"), r);
		}
	}
}

/// The player turn's choices that change the game, one AI at a time in the
/// order the turn makes them: its landmasses' bits and targets (0x004484c0),
/// its government (0x00444970), its spies' plans (0x00445490), its research
/// (0x00561830, as the turn sets the suggestion) and the rushes of its cities
/// when it goes to war (0x00448790).
pub fn test_player_turn_choices(h: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/xerxes_espionage.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
	] {
		h.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Player::COUNT as i32 {
			if !is_ai(&h.gs, id) || h.gs.players[id as usize].city_count == 0 {
				continue;
			}
			// The AI gains this much from a lump-sum trade (0x004c2350), so
			// the rushes can spend.
			h.gs.players[id as usize].set_treasury(2500);
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			let landmasses = h.gs.players[id as usize].landmass_count;
			Player::recompute_landmasses(&mut h.gs, id, true);
			let government = h.gs.players[id as usize].government;
			Player::update_government(&mut h.cx(), id);
			let government_after = h.gs.players[id as usize].government;
			Player::plan_espionage(&mut h.cx(), id);
			let suggestion = Player::choose_research(&mut h.gs, id, true);
			let set = if suggestion >= 0 {
				h.gs.players[id as usize].set_research(suggestion)
			} else {
				-2
			};
			let g = gold(&h.gs, id);
			Player::cities_rush_unit(&mut h.cx(), id);
			let p = &h.gs.players[id as usize];
			let r = Record::new()
				.add("landmasses", landmasses)
				.add("landmasses_after", p.landmass_count)
				.add("government", government)
				.add("government_after", government_after)
				.add("anarchy", p.anarchy_turns)
				.add("suggestion", suggestion)
				.add("set", set)
				.add("research", p.research)
				.add("rush_spent", g - gold(&h.gs, id))
				.hex("world", world_digest(&h.gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(format!("{fixture}_{id}"), r);
		}
	}
}

/// The trades between two AIs (0x0043f3f0 for each pair through
/// 0x0043f370, at the turn's start) and their treaties (0x0043e470), which
/// need no person; then the expiry of each AI's deals (0x0043a790).
pub fn test_ai_trades(h: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/persia_cultures_ancient.SAV",
		"saves/persia_cultures_industrial.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
		"saves/iroquois_growth_limit.SAV",
	] {
		h.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Player::COUNT as i32 {
			if !is_ai(&h.gs, id) {
				continue;
			}
			for q in 2..Player::COUNT as i32 {
				if q == id
					|| !is_ai(&h.gs, q)
					|| h.gs.players[id as usize].contact[q as usize] & Player::HAS_CONTACT == 0
				{
					continue;
				}
				h.set_game_rng(SEED);
				h.set_crt_rng(SEED);
				Player::propose_treaties(&mut h.cx(), id, q);
				let p = &h.gs.players[id as usize];
				let r = Record::new()
					.add("war", p.at_war[q as usize] != 0)
					.add("treaties", p.treaties[q as usize])
					.add("alliances", p.alliances[q as usize])
					.add("embargoes", p.embargoes[q as usize])
					.hex("world", world_digest(&h.gs))
					.hex("rng", h.game_rng())
					.hex("crt_rng", h.crt_rng());
				h.check_in(
					"player_propose_treaties",
					"0x0043e470",
					format!("{fixture}_{id}_{q}"),
					r,
				);
			}
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			Player::negotiate_all(&mut h.cx(), id);
			let r = Record::new()
				.add("techs", h.gs.players[id as usize].tech_count)
				.hex("world", world_digest(&h.gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(format!("{fixture}_{id}"), r);
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			Player::expire_deals(&mut h.cx(), id);
			let r = Record::new()
				.hex("world", world_digest(&h.gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check_in(
				"player_expire_deals",
				"0x0043a790",
				format!("{fixture}_{id}"),
				r,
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
pub fn test_offers_to_human(h: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/iroquois_democracy_war_weary.SAV",
		"saves/persia_cultures_industrial.SAV",
		"saves/xerxes_rich_rivals_tribute.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
		"saves/persia_cultures_ancient.SAV",
	] {
		h.load_save(save);
		let fixture = fixture_name(save);
		for id in 2..Player::COUNT as i32 {
			if !is_ai(&h.gs, id) {
				continue;
			}
			let ai = &h.gs.players[id as usize];
			if ai.contact[1] & Player::HAS_CONTACT == 0 || ai.city_count == 0 {
				continue;
			}
			let name = format!("{fixture}_{id}");
			let mut result = Record::new().add("war", ai.at_war[1] != 0);
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			{
				let (mut theirs, mut ours) = (offer(), offer());
				let mut third = -1;
				let made = Player::ai_offer_alliance(
					&mut h.gs,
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
				let made = Player::ai_offer_embargo(
					&mut h.gs,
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
				let made = Player::peace_terms(&mut h.gs, id, &mut first, &mut second, 1);
				result = result
					.add("peace_terms", made)
					.add("peace_asks", terms(&first))
					.add("peace_gives", terms(&second));
			}
			let crowded = Player::crowded_by(&mut h.gs, id, 1);
			let r = result
				.add("crowded", crowded)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check_in("player_ai_offer_alliance", "0x0043dbc0", &name, r);

			// The first tech one of the two has that the other can learn.
			let first_to_trade = |from: i32, to: i32| {
				(0..h.gs.scenario.tech_count).find(|&t| {
					Player::has_tech(&h.gs, from, t) && Player::can_research(&h.gs, to, t)
				})
			};
			let (theirs_tech, ours_tech) = (first_to_trade(id, 1), first_to_trade(1, id));
			const ITEM_TECH: i32 = 8;
			let mut counter = Record::new()
				.add("ai_tech", theirs_tech.unwrap_or(-1))
				.add("human_tech", ours_tech.unwrap_or(-1));
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			if let Some(theirs_tech) = theirs_tech {
				// The human asks for the AI's tech and asks what it wants
				// for it (`civ3_ui::diplomacy::diplomacy_click`,
				// say_ask_for_counter).
				let (mut offered, mut asked): (TripleList, TripleList) = (offer(), offer());
				asked.append(ITEM_TECH, theirs_tech, 0);
				let made =
					Player::make_up_deal(&mut h.cx(), id, &mut offered, &mut asked, 1, 0, 1, true);
				counter = counter.add("wants", made).add("wanted", terms(&offered));
			}
			if let Some(ours_tech) = ours_tech {
				// The human offers its tech and asks what the AI gives for it
				// (say_ask_for_exchange).
				let (mut given, mut offered): (TripleList, TripleList) = (offer(), offer());
				offered.append(ITEM_TECH, ours_tech, 0);
				let made =
					Player::make_up_deal(&mut h.cx(), 1, &mut given, &mut offered, id, 0, 1, false);
				counter = counter.add("gives", made).add("given", terms(&given));
			}
			let r = counter.hex("rng", h.game_rng()).hex("crt_rng", h.crt_rng());
			h.check_in("player_ai_make_up_deal", "0x0043bcd0", &name, r);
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
pub fn test_human_meetings(h: &mut Harness) {
	for (save, ai) in [
		("saves/persia_cultures_industrial.SAV", 2u32),
		("saves/benchmark_civ3complete.SAV", 3),
		("saves/iroquois_growth_limit.SAV", 6),
	] {
		let name = format!("{}_{ai}", fixture_name(save));
		let a = ai as i32;
		h.load_save(save);
		let p = &h.gs.players[a as usize];
		let knows = is_ai(&h.gs, a)
			&& p.contact[1] & Player::HAS_CONTACT != 0
			&& h.ui.screen_player() == 1
			&& h.gs.game.is_offline_mp == 0;
		h.require(knows, "The AI knows the single player");
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let intruders = visible_intruders(&h.gs, a);
		if intruders > 0 {
			continue;
		}
		Player::warn_intruder(&mut h.cx(), a, 1);
		let (p, human) = (&h.gs.players[a as usize], &h.gs.players[1]);
		let r = Record::new()
			.add("contact", p.contact[1])
			.add("wait", p.unknown_b30[1])
			.add(
				"threats",
				human.relations[ai as usize][Player::THREATS as usize],
			)
			.add("war", p.at_war[1] != 0)
			.add("treaties", p.treaties[1])
			.add("ai_gold", p.gold_key + p.gold_rest)
			.add("human_gold", human.gold_key + human.gold_rest)
			.hex("world", world_digest(&h.gs))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng())
			.add("intruders", intruders);
		h.check_in("player_ai_warn_intruder", "0x004380f0", &name, r);
	}
}

/// The hotseat AI's unforced proposals (0x00439a10, its turn's meeting
/// at 0x0044740f): the makers it tries and the draws that let each one go
/// to the receiver's queue (0x0056b4a0); then the receiver's turn opens the
/// screen with the queued deal (0x0056b680), which the person leaves.
pub fn test_hotseat_proposals(h: &mut Harness) {
	const RIVAL_ID: usize = 3;
	// The chances of each proposal come from rand() (0x0043a00c on).
	for crt_seed in [0u32, 1, 2, 3, 4, 5, SEED] {
		h.load_save("saves/hotseat_ai_meeting.SAV");
		let human_id = h.ui.screen_player();
		let hu = human_id as usize;
		h.require(
			h.gs.game.is_offline_mp != 0
				&& h.gs.players[RIVAL_ID].at_war[hu] == 0
				&& h.gs.players[hu].deal_waiting[RIVAL_ID] == 0,
			"The hotseat AI is at peace with no pending trade",
		);
		// First contact (0x00501cd0), the debug treasury and Spain's
		// Pottery give the two something to trade, as in
		// test_hotseat_ai_offer.
		Player::make_contact(&mut h.cx(), RIVAL_ID as i32, human_id, false);
		let money = gold(&h.gs, human_id);
		h.gs.players[hu].set_treasury(money + 1000);
		let pottery = (0..h.gs.scenario.tech_count)
			.find(|&t| scenario::tech(&h.gs, t).name.view() == b"Pottery");
		h.require(
			pottery.is_some_and(|pottery| Player::can_research(&h.gs, human_id, pottery)),
			"India can learn Pottery",
		);
		let pottery = pottery.unwrap();
		if !Player::has_tech(&h.gs, RIVAL_ID as i32, pottery) {
			Player::unlock_technology(&mut h.cx(), RIVAL_ID as i32, pottery, false, 1, true);
		}
		h.set_game_rng(SEED);
		h.set_crt_rng(crt_seed);
		let made = Player::propose(&mut h.cx(), RIVAL_ID as i32, human_id, 0);
		let human = &h.gs.players[hu];
		let waiting = human.deal_waiting[RIVAL_ID] != 0;
		let name = format!("crt_seed_{crt_seed}");
		let r = Record::new()
			.add("made", made)
			.add("waiting", waiting)
			.add("message", human.deal_message[RIVAL_ID])
			.add("argument", human.deal_arg[RIVAL_ID])
			.add("ours", terms(&human.lists_1ed0[RIVAL_ID]))
			.add("theirs", terms(&human.hotseat_offers[RIVAL_ID]))
			.add("wait", h.gs.players[RIVAL_ID].unknown_b30[hu])
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check(&name, r);
		if !waiting {
			continue;
		}
		// The audience the receiver is asked for; the person declines.
		h.queue_input("click 730 252");
		Player::ai_propose(&mut h.cx(), human_id, RIVAL_ID as i32);
		let human = &h.gs.players[hu];
		let r = Record::new()
			.add("waiting", human.deal_waiting[RIVAL_ID])
			.add("message", human.deal_message[RIVAL_ID])
			.add("ours", terms(&human.lists_1ed0[RIVAL_ID]))
			.add("theirs", terms(&human.hotseat_offers[RIVAL_ID]))
			.add("treaties", h.gs.players[RIVAL_ID].treaties[hu])
			.add("human_gold", gold(&h.gs, human_id))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check_in("player_ai_propose", "0x0056b680", &name, r);
	}
}

/// The strategies no saved AI unit stands for: the explorers (3), cruise
/// missiles (5), air transports (9), leaders (14), naval missile carriers
/// (17) and flag units (18). The game's debug unit creator (0x004e6cb0, the
/// main screen's Shift+F1) puts each in a coastal city of the AI at war,
/// where its turn (0x00467130) dispatches it (0x004611f0).
pub fn test_spawned_unit_turns(h: &mut Harness) {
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
			h.load_save(save);
			let a = ai as i32;
			h.require(is_ai(&h.gs, a), "The saved rival is an AI");
			let port = (0..=h.gs.city_list.last)
				.filter_map(|id| find_city(&h.gs, id))
				.find(|&city| {
					let (x, y) = city_xy(&h.gs, city);
					let (mut direction, mut sea) = (0, 0);
					owner(&h.gs, city) == a
						&& Map::sea_direction(
							&h.gs,
							x,
							y,
							owner(&h.gs, city),
							Some(&mut direction),
							Some(&mut sea),
						)
						&& direction > 0
				});
			h.require(port.is_some(), "The AI has a port");
			let port = port.unwrap();
			// The scenario has two Nuclear Submarines; the second is the
			// missile carrier (strategy 17).
			let r#type = type_named(&h.gs, type_name).map(|first| {
				if type_name != "Nuclear Submarine" {
					return first;
				}
				(first + 1..h.gs.scenario.unit_type_count)
					.rev()
					.find(|&id| super::type_name_is(&h.gs, id, type_name))
					.unwrap_or(first)
			});
			h.require(r#type.is_some(), "The stock rules have the unit");
			let r#type = r#type.unwrap();
			let (px, py) = city_xy(&h.gs, port);
			let u = Player::spawn_unit(&mut h.cx(), a, r#type, px, py, -1, -1, 1, 0, -1);
			h.require(u.is_some(), "The debug creator places the unit in the port");
			let u = u.unwrap();
			let id = h.gs.units[u].id;
			Unit::start_turn(&mut h.cx(), u);
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			Unit::take_turn(&mut h.cx(), u);
			let after = find_unit(&h.gs, id);
			let gs = &*h.gs;
			let c = &gs.cities[port];
			let name = format!("{fixture}_strategy_{}", first_strategy(gs, u));
			let r = Record::new()
				.add("type", r#type)
				.add("port", c.id)
				.add("x", c.x)
				.add("y", c.y)
				.add("alive", after.is_some())
				.add("x_after", after_field(gs, after, |u| u.x))
				.add("y_after", after_field(gs, after, |u| u.y))
				.add("state_after", after_field(gs, after, |u| u.state))
				.add("container_after", after_field(gs, after, |u| u.container))
				.hex("world", world_digest(gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check(name, r);
		}
	}
}

/// A settler's escort list in Madrid: riflemen join it by the defender's
/// escort search (0x0044ec70, unit_set_escortee 0x005b2f10 and
/// unit_add_escorter 0x005b2cd0), the settler's wants and checks (slots
/// 0x14, 0x20, 0x24), the list's walk (0x005b21e0) and membership
/// (0x005b21b0, 0x005b2ed0), the escorts' release where the settler's tile
/// is a city (0x0044e730), the escort's own turn (0x0044e8e0), and the
/// settler's release of all of them (0x005b2bc0).
pub fn test_escort_lists(h: &mut Harness) {
	h.load_save("saves/rome_multiplayer.SAV");
	let port = city_at(&h.gs, 29, 55);
	h.require(
		port.is_some_and(|c| super::named(&h.gs, c, "Madrid") && is_ai(&h.gs, owner(&h.gs, c))),
		"Madrid belongs to a saved AI",
	);
	let port = port.unwrap();
	let settler = spawn_port_unit(h, port, "Settler");
	h.require(settler.is_some(), "The settler starts in Madrid");
	let settler = settler.unwrap();
	let list = |gs: &mut GameState| {
		let mut ids = Vec::new();
		let mut cursor = 0;
		let mut id = gs.units[settler].escorters.next(&mut cursor, true);
		while id != -1 {
			ids.push(id.to_string());
			id = gs.units[settler].escorters.next(&mut cursor, false);
		}
		if ids.is_empty() {
			"none".to_owned()
		} else {
			ids.join(",")
		}
	};
	let state = |h: &mut Harness, name: &str| {
		let (mut any, mut moving) = (0u8, 0u8);
		Unit::escorts_with_it(&mut h.gs, settler, &mut any, &mut moving);
		let escorters = list(&mut h.gs);
		let has_any = h.gs.units[settler].escorters.any();
		let has = h.gs.units[settler].has_escorters();
		let needed = Unit::escorts_needed(&mut h.gs, settler);
		let enough = Unit::has_enough_escorts(&mut h.gs, settler);
		let (sx, sy) = xy(&h.gs, settler);
		let released = Unit::escort_released(&mut h.gs, settler, sx, sy);
		let r = Record::new()
			.add("escorters", escorters)
			.add("any", has_any)
			.add("has", has)
			.add("needed", needed)
			.add("enough", enough)
			.add("with_it", any)
			.add("moving", moving)
			.add("released_in_city", released)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check_in("unit_escorters_next", "0x005b21e0", name, r);
	};
	h.set_game_rng(SEED);
	h.set_crt_rng(SEED);
	state(h, "unescorted");
	let mut guards = Vec::new();
	for i in 0..4 {
		let guard = spawn_port_unit(h, port, "Rifleman");
		h.require(guard.is_some(), "A rifleman starts in Madrid");
		let guard = guard.unwrap();
		guards.push(guard);
		let joined = Unit::seek_escortee(&mut h.cx(), guard, 13, false, false, false);
		let escortee = h.gs.units[guard].escortee;
		let r = Record::new()
			.add("joined", joined)
			.add("escortee", escortee)
			.add("escorters", list(&mut h.gs))
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check_in(
			"unit_ai_seek_escortee",
			"0x0044ec70",
			format!("rifleman_{}", i + 1),
			r,
		);
	}
	state(h, "escorted");
	// The escort's turn in the city where its settler stands.
	let escorted = Unit::ai_escort(&mut h.cx(), guards[0]);
	let g = &h.gs.units[guards[0]];
	let (escortee, guard_state) = (g.escortee, g.state);
	let r = Record::new()
		.add("had_turn", escorted)
		.add("escortee", escortee)
		.add("state", guard_state)
		.add("escorters", list(&mut h.gs))
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check_in("unit_ai_escort", "0x0044e8e0", "in_city", r);
	Unit::set_escortee(&mut h.cx(), guards[1], -1);
	state(h, "one_left");
	Unit::release_escorters(&mut h.cx(), settler);
	state(h, "released");
	let e = |k: usize| h.gs.units[guards[k]].escortee;
	let s = |k: usize| h.gs.units[guards[k]].state;
	let r = Record::new()
		.add("escortees", format!("{},{},{},{}", e(0), e(1), e(2), e(3)))
		.add("states", format!("{},{}", s(0), s(2)))
		.hex("rng", h.game_rng())
		.hex("crt_rng", h.crt_rng());
	h.check_in(
		"unit_release_escorters",
		"0x005b2bc0",
		"guards_after_release",
		r,
	);
}

/// The searches the AI's move functions choose targets and routes by, for
/// the first units of each strategy of every AI in two real games: a city
/// and a colony to go to (0x0044d610, 0x0044d980), an airbase and a radar
/// tower (0x0044e0a0, 0x0044e2e0), a transport on its tile (0x0044ce50), the
/// values of pillaging, bombarding, striking and dropping on the tiles
/// around it (0x0044c130, 0x0044c340, 0x0044cd40, 0x0044b870), and whether
/// its owner holds land near its nearest city (0x0044b570).
pub fn test_unit_searches(h: &mut Harness) {
	for save in [
		"saves/doomstacked_gog.SAV",
		"saves/pacific_stealth_attack.SAV",
	] {
		h.load_save(save);
		let fixture = fixture_name(save);
		let mut seen = [0u32; Player::COUNT as usize];
		for id in 0..=h.gs.unit_list.last {
			let Some(u) = find_unit(&h.gs, id) else {
				continue;
			};
			let o = h.gs.units[u].owner;
			if !is_ai(&h.gs, o) || h.gs.units[u].container != -1 {
				continue;
			}
			let k = first_strategy(&h.gs, u);
			if seen[o as usize] & (1 << k) != 0 {
				continue;
			}
			seen[o as usize] |= 1 << k;
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			let (ux, uy) = xy(&h.gs, u);
			let r#type = h.gs.units[u].r#type;
			let city = Unit::ai_seek_city(&mut h.cx(), u, false, 3);
			let own_city = Unit::ai_seek_city(&mut h.cx(), u, true, 3);
			let colony = Unit::seek_colony(&mut h.cx(), u, false, 3);
			let airbase = Unit::ai_seek_airbase(&mut h.cx(), u, 3);
			let radar = Unit::ai_seek_radar_tower(&mut h.cx(), u, 3);
			let transport = i32::from(Unit::find_transport(&mut h.gs, u, ux, uy).is_some());
			let mut r = Record::new()
				.add("owner", o)
				.add("type", r#type)
				.add("strategy", k)
				.add("city", city)
				.add("own_city", own_city)
				.add("colony", colony)
				.add("airbase", airbase)
				.add("radar", radar)
				.add("transport", transport);
			if let Some(nearest) = city_at(&h.gs, ux, uy) {
				r = r.add(
					"holds_near_city",
					Unit::ai_holds_near_city(&mut h.gs, u, nearest),
				);
			}
			let mut values = String::new();
			for n in 1..9 {
				let (x, y) = neighbor(&h.gs, ux, uy, n);
				if !h.gs.scenario.map.in_bounds(x, y) {
					continue;
				}
				let pillage = Unit::ai_pillage_value(&mut h.gs, u, x, y);
				let bombard = Unit::ai_bombard_value(&mut h.cx(), u, x, y);
				let strike = Unit::ai_strike_value(&mut h.gs, u, x, y);
				let airdrop = Unit::ai_airdrop_value(&mut h.gs, u, x, y);
				write!(values, "{pillage}/{bombard}/{strike}/{airdrop};").unwrap();
			}
			let r = r
				.add("around", values)
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check_in(
				"unit_ai_seek_city",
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
pub fn test_deals_and_capital(h: &mut Harness) {
	for save in [
		"saves/benchmark_civ3complete.SAV",
		"saves/doomstacked_gog.SAV",
		"saves/xerxes_rich_rivals_war_plan.SAV",
		"saves/persia_cultures_industrial.SAV",
	] {
		h.load_save(save);
		let fixture = fixture_name(save);
		h.set_game_rng(SEED);
		h.set_crt_rng(SEED);
		let mut ends = String::new();
		let mut deals = 0;
		for id in 2..Player::COUNT as i32 {
			if !is_ai(&h.gs, id) {
				continue;
			}
			for k in 2..Player::COUNT as i32 {
				if k == id || !is_ai(&h.gs, k) {
					continue;
				}
				let mut theirs = h.gs.players[k as usize].lists[id as usize].head;
				let mut mine = h.gs.players[id as usize].lists[k as usize].head;
				while let (Some(t), Some(m)) = (theirs, mine) {
					let their_list = &h.gs.players[k as usize].lists[id as usize];
					let my_list = &h.gs.players[id as usize].lists[k as usize];
					let their_count = their_list.nodes[t].item[1];
					let mine_count = my_list.nodes[m].item[1];
					if my_list.nodes[m].item[2] <= h.gs.game.turn {
						let ended = Player::deal_ends(&mut h.gs, id, t, m, k) != 0;
						write!(ends, "{id}>{k}:{} ", u8::from(ended)).unwrap();
						deals += 1;
					}
					let their_list = &h.gs.players[k as usize].lists[id as usize];
					for _ in 0..=their_count {
						let Some(t) = theirs else {
							break;
						};
						theirs = their_list.nodes[t].next;
					}
					let my_list = &h.gs.players[id as usize].lists[k as usize];
					for _ in 0..=mine_count {
						let Some(m) = mine else {
							break;
						};
						mine = my_list.nodes[m].next;
					}
				}
			}
		}
		let r = Record::new()
			.add("deals", deals)
			.add(
				"ends",
				if ends.is_empty() {
					"none".to_owned()
				} else {
					ends
				},
			)
			.hex("rng", h.game_rng())
			.hex("crt_rng", h.crt_rng());
		h.check_in("player_deal_ends", "0x004398b0", &fixture, r);

		// The first AI with a city besides its capital.
		let moved = (2..Player::COUNT as i32)
			.filter(|&id| is_ai(&h.gs, id))
			.find_map(|id| Some((id, largest_other_city(&h.gs, id)?)));
		if let Some((id, largest)) = moved {
			let before = h.gs.players[id as usize].capital;
			h.set_game_rng(SEED);
			h.set_crt_rng(SEED);
			Player::set_capital(&mut h.cx(), id, Some(largest));
			let r = Record::new()
				.add("before", before)
				.add("capital", h.gs.players[id as usize].capital)
				.hex("world", world_digest(&h.gs))
				.hex("rng", h.game_rng())
				.hex("crt_rng", h.crt_rng());
			h.check_in(
				"player_set_capital",
				"0x0055cb20",
				format!("{fixture}_{id}"),
				r,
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
