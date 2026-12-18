//! Combat odds (fighter_odds, 0x004a0ed0).

use civ3_game::battle_manager::BattleManager;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::map::map::neighbor_offset;
use civ3_game::map::map_queries::river_defence_bonus;
use civ3_game::player::Leader;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::harness::{Harness, Record, TestEntry, rule_test};

const SEED: u32 = 0x1234_5678;
const UNIT_ATTACKED: u32 = 0x04;

pub fn find_first_unit(
	gs: &GameState,
	mut predicate: impl FnMut(&GameState, UnitRef) -> bool,
) -> Option<UnitRef> {
	(0..=gs.unit_list.last)
		.filter_map(|id| find_unit(gs, id))
		.find(|&u| predicate(gs, u))
}

fn record_odds(
	h: &mut Harness,
	name: &str,
	attacker: UnitRef,
	defender: UnitRef,
	bombarding: bool,
	ignore_bonuses: bool,
) {
	h.set_game_rng(SEED);
	let result =
		BattleManager::defender_ratio(&mut h.gs, attacker, defender, bombarding, ignore_bonuses);
	let rec = Record::new().add("odds", result).hex("rng", h.game_rng());
	h.check(name, rec);
}

fn unit_type(gs: &GameState, unit: UnitRef) -> &UnitPrototype {
	scenario::unit_type(gs, gs.units[unit].r#type)
}

fn test_fighter_odds_pilot(harness: &mut Harness) {
	// 1. Ground combat, bombardment, fortification, city walls, river
	// crossing, and ignore_bonuses on huns_fall_of_rome_battles.SAV.
	harness.load_save("saves/huns_fall_of_rome_battles.SAV");
	let gs = &*harness.gs;
	let catapult = find_first_unit(gs, |gs, u| {
		gs.units[u].owner == 1 && unit_type(gs, u).bombard_strength > 0
	});
	let marauder = find_first_unit(gs, |gs, u| {
		let t = unit_type(gs, u);
		gs.units[u].owner == 1 && t.attack > 0 && t.bombard_strength == 0
	});
	let city_defender = find_first_unit(gs, |gs, u| {
		if gs.units[u].owner <= 1 {
			return false;
		}
		let t = tile_at(gs, gs.units[u].x, gs.units[u].y);
		gs.tiles[t].has_city() && Unit::defence_strength(gs, u) > 0
	});
	harness.require(catapult.is_some(), "Huns catapult present");
	harness.require(marauder.is_some(), "Huns marauder present");
	harness.require(city_defender.is_some(), "Enemy city defender present");
	let (catapult, marauder, city_defender) =
		(catapult.unwrap(), marauder.unwrap(), city_defender.unwrap());

	// Baseline vs city defender (walls/buildings + fortification) and catapult bombardment.
	record_odds(
		harness,
		"city_defender_normal",
		marauder,
		city_defender,
		false,
		false,
	);
	record_odds(
		harness,
		"catapult_bombard_city",
		catapult,
		city_defender,
		true,
		false,
	);
	record_odds(
		harness,
		"catapult_bombard_ignore_bonuses",
		catapult,
		city_defender,
		true,
		true,
	);

	// Fortification bonus requires moves_left > 0 on land.
	let saved_state = harness.gs.units[city_defender].orders;
	let saved_moves = harness.gs.units[city_defender].moves_used;
	harness.gs.units[city_defender].orders = Unit::FORTIFIED;
	harness.gs.units[city_defender].moves_used = 0;
	record_odds(
		harness,
		"fortified_with_moves",
		marauder,
		city_defender,
		false,
		false,
	);
	harness.gs.units[city_defender].moves_used = Unit::max_move_points(&harness.gs, city_defender);
	record_odds(
		harness,
		"fortified_no_moves",
		marauder,
		city_defender,
		false,
		false,
	);
	harness.gs.units[city_defender].orders = 0;
	harness.gs.units[city_defender].moves_used = 0;
	record_odds(
		harness,
		"unfortified_in_city",
		marauder,
		city_defender,
		false,
		false,
	);
	harness.gs.units[city_defender].orders = saved_state;
	harness.gs.units[city_defender].moves_used = saved_moves;

	// River crossing defence bonus: find a land defender tile (rx2, ry2) that has
	// one adjacent land tile (rx1, ry1) strictly across a river
	// (river_defence_bonus(rx1, ry1, rx2, ry2) > river_defence_bonus(-1, -1, rx2, ry2))
	// and another adjacent land tile (sx, sy) with NO river crossing
	// (river_defence_bonus(sx, sy, rx2, ry2) == river_defence_bonus(-1, -1, rx2, ry2)).
	// Move units via units::move so tile unit chains stay valid.
	let gs = &*harness.gs;
	let map = &gs.scenario.map;
	let (mut rx1, mut ry1, mut rx2, mut ry2, mut sx, mut sy) = (-1, -1, -1, -1, -1, -1);
	let mut y = 0;
	while y < map.height && rx1 < 0 {
		let mut x = y & 1;
		while x < map.width && rx1 < 0 {
			let t2 = tile_at(gs, x, y);
			if gs.tiles[t2].is_water() || gs.tiles[t2].has_city() {
				x += 2;
				continue;
			}
			let terrain_only = river_defence_bonus(gs, -1, -1, x, y);
			let (mut across_x, mut across_y, mut same_x, mut same_y) = (-1, -1, -1, -1);
			for dir in 1..=8 {
				let (dx, dy) = neighbor_offset(dir);
				let (nx, ny) = (x + dx, y + dy);
				if !map.in_bounds(nx, ny) {
					continue;
				}
				let t1 = tile_at(gs, nx, ny);
				if gs.tiles[t1].is_water() || gs.tiles[t1].has_city() {
					continue;
				}
				let bonus = river_defence_bonus(gs, nx, ny, x, y);
				if bonus > terrain_only && across_x < 0 {
					across_x = nx;
					across_y = ny;
				} else if bonus == terrain_only && same_x < 0 {
					same_x = nx;
					same_y = ny;
				}
			}
			if across_x >= 0 && same_x >= 0 {
				rx1 = across_x;
				ry1 = across_y;
				rx2 = x;
				ry2 = y;
				sx = same_x;
				sy = same_y;
			}
			x += 2;
		}
		y += 1;
	}
	harness.require(
		rx1 >= 0 && sx >= 0,
		"Land tile with both river-crossing and same-side neighbours found",
	);
	Unit::r#move(&mut harness.cx(), city_defender, rx2, ry2);
	harness.gs.units[city_defender].orders = 0;
	Unit::r#move(&mut harness.cx(), marauder, sx, sy);
	record_odds(
		harness,
		"same_side_no_river",
		marauder,
		city_defender,
		false,
		false,
	);
	Unit::r#move(&mut harness.cx(), marauder, rx1, ry1);
	record_odds(
		harness,
		"across_river_normal",
		marauder,
		city_defender,
		false,
		false,
	);
	Unit::r#move(&mut harness.cx(), catapult, rx1, ry1);
	// Bombard passes (-1, -1) as origin, so it ignores the river crossing bonus.
	record_odds(
		harness,
		"bombard_ignores_river",
		catapult,
		city_defender,
		true,
		false,
	);

	// 2. Amphibious attack bonus on huns_amphibious_marauder.SAV (water -> land).
	harness.load_save("saves/huns_amphibious_marauder.SAV");
	let gs = &*harness.gs;
	let amphib = find_first_unit(gs, |gs, u| {
		let unit = &gs.units[u];
		unit.owner == 1
			&& Unit::has_ability(gs, u, UnitPrototype::AMPHIBIOUS as i32)
			&& gs.tiles[tile_at(gs, unit.x, unit.y)].is_water()
	});
	let shore_def = find_first_unit(gs, |gs, u| {
		let unit = &gs.units[u];
		unit.owner > 1
			&& !gs.tiles[tile_at(gs, unit.x, unit.y)].is_water()
			&& Unit::defence_strength(gs, u) > 0
	});
	harness.require(amphib.is_some(), "Amphibious marauder on water present");
	harness.require(shore_def.is_some(), "Land defender present");
	let (amphib, shore_def) = (amphib.unwrap(), shore_def.unwrap());

	// Fresh amphibious attack (+25% attack bonus).
	harness.gs.units[amphib].status &= !UNIT_ATTACKED;
	record_odds(harness, "amphibious_fresh", amphib, shore_def, false, false);
	// Already attacked with blitz ability (keeps +25% bonus).
	harness.gs.units[amphib].status |= UNIT_ATTACKED;
	record_odds(
		harness,
		"amphibious_attacked_with_blitz",
		amphib,
		shore_def,
		false,
		false,
	);
	// Already attacked without blitz ability (loses +25% bonus).
	let amphib_type = harness.gs.units[amphib].r#type;
	let types = harness.gs.scenario.unit_types.as_mut().unwrap();
	let saved_abilities = types[amphib_type as usize].abilities;
	types[amphib_type as usize].abilities = saved_abilities & !(1u32 << UnitPrototype::BLITZ);
	record_odds(
		harness,
		"amphibious_attacked_no_blitz",
		amphib,
		shore_def,
		false,
		false,
	);
	harness.gs.scenario.unit_types.as_mut().unwrap()[amphib_type as usize].abilities =
		saved_abilities;

	// 3. Barbarian combat bonus & Great Wall wonder on
	// rome_city_wonders.SAV. Rome (player 1) owns Caesarea (with the Great
	// Wall) in this save; find a barbarian unit (owner 0), a Roman unit
	// (owner 1), and another civ's unit (owner > 1) without the Great Wall.
	harness.load_save("saves/rome_city_wonders.SAV");
	let gs = &*harness.gs;
	let fighting = |gs: &GameState, unit_ref: UnitRef| {
		Unit::attack_strength(gs, unit_ref) > 0 && Unit::defence_strength(gs, unit_ref) > 0
	};
	let barb = find_first_unit(gs, |gs, u| gs.units[u].owner == 0 && fighting(gs, u));
	let roman = find_first_unit(gs, |gs, u| gs.units[u].owner == 1 && fighting(gs, u));
	let aztec = find_first_unit(gs, |gs, u| gs.units[u].owner > 1 && fighting(gs, u));
	harness.require(barb.is_some(), "Barbarian unit present");
	harness.require(roman.is_some(), "Roman unit present");
	harness.require(aztec.is_some(), "Non-Roman civ unit present");
	let (barb, roman, aztec) = (barb.unwrap(), roman.unwrap(), aztec.unwrap());

	// Attacking barbarian and defending against barbarian (with and without Great Wall).
	record_odds(
		harness,
		"roman_vs_barbarian_great_wall",
		roman,
		barb,
		false,
		false,
	);
	record_odds(
		harness,
		"barbarian_vs_roman_great_wall",
		barb,
		roman,
		false,
		false,
	);
	record_odds(
		harness,
		"aztec_vs_barbarian_no_wall",
		aztec,
		barb,
		false,
		false,
	);
	record_odds(
		harness,
		"barbarian_vs_aztec_no_wall",
		barb,
		aztec,
		false,
		false,
	);

	// Clamping to 1 (0 defence) in normal ground combat.
	let worker = find_first_unit(&harness.gs, |gs, u| {
		gs.units[u].owner == 1 && Unit::defence_strength(gs, u) == 0
	});
	harness.require(worker.is_some(), "Zero-defence worker present");
	record_odds(
		harness,
		"clamp_min_zero_defence",
		aztec,
		worker.unwrap(),
		false,
		false,
	);

	// 4. Air interception (the production caller of bombarding=false,
	// ignore_bonuses=true: `civ3_game::combat::air_combat`) on
	// rome_air_missile_strikes.SAV.
	harness.load_save("saves/rome_air_missile_strikes.SAV");
	let gs = &*harness.gs;
	let jet = find_first_unit(gs, |gs, u| {
		let t = unit_type(gs, u);
		gs.units[u].owner > 1 && t.unit_class == UnitPrototype::AIR && t.attack > 0
	});
	let bomber = find_first_unit(gs, |gs, u| {
		let t = unit_type(gs, u);
		gs.units[u].owner == 1 && t.unit_class == UnitPrototype::AIR && t.bombard_strength > 0
	});
	harness.require(
		jet.is_some() && bomber.is_some(),
		"Interceptor and bomber present",
	);
	record_odds(
		harness,
		"air_interception_ignore_bonuses",
		jet.unwrap(),
		bomber.unwrap(),
		false,
		true,
	);

	// 5. Containing army bonus and army fortification on rome_unit_actions.SAV.
	harness.load_save("saves/rome_unit_actions.SAV");
	let gs = &*harness.gs;
	let mut strongest = None;
	let mut best_atk = 0;
	for id in 0..=gs.unit_list.last {
		let Some(unit_ref) = find_unit(gs, id) else {
			continue;
		};
		if gs.units[unit_ref].owner != 1
			|| gs.units[unit_ref].container != -1
			|| Unit::has_ability(gs, unit_ref, UnitPrototype::ARMY as i32)
		{
			continue;
		}
		let atk = Unit::attack_strength(gs, unit_ref);
		let def = Unit::defence_strength(gs, unit_ref);
		if atk > best_atk && def > 0 {
			best_atk = atk;
			strongest = Some(unit_ref);
		}
	}
	let enemy_u = find_first_unit(gs, |gs, u| gs.units[u].owner > 1 && fighting(gs, u));
	harness.require(strongest.is_some(), "Roman combat unit present");
	harness.require(enemy_u.is_some(), "Enemy combat unit present");
	let (strongest, enemy_u) = (strongest.unwrap(), enemy_u.unwrap());
	// Baseline before entering an army, unfortified.
	harness.gs.units[strongest].orders = 0;
	harness.gs.units[strongest].moves_used = 0;
	record_odds(
		harness,
		"before_army_attack",
		strongest,
		enemy_u,
		false,
		false,
	);
	record_odds(
		harness,
		"before_army_defence",
		enemy_u,
		strongest,
		false,
		false,
	);

	let army_type = harness.gs.scenario.rules.build_army_unit;
	let (sx, sy, stype) = {
		let unit_data = &harness.gs.units[strongest];
		(unit_data.x, unit_data.y, unit_data.r#type)
	};
	let army = Leader::spawn_unit(&mut harness.cx(), 1, army_type, sx, sy, -1, -1, 1, 0, -1);
	harness.require(army.is_some(), "Spawned army unit");
	let army = army.unwrap();
	Unit::board_transport(&mut harness.cx(), strongest, army);
	// Load enough companions on the same tile so total attack >= 6 (army_bonus = floor(sum/6) > 0).
	let mut sum = best_atk;
	while sum < 6 {
		let ally = Leader::spawn_unit(&mut harness.cx(), 1, stype, sx, sy, -1, -1, 1, 0, -1);
		harness.require(ally.is_some(), "Spawned army companion unit");
		Unit::board_transport(&mut harness.cx(), ally.unwrap(), army);
		sum += best_atk;
	}
	harness.gs.units[army].orders = 0;
	harness.gs.units[army].moves_used = 0;
	record_odds(harness, "in_army_attack", strongest, enemy_u, false, false);
	record_odds(
		harness,
		"in_army_unfortified_defence",
		enemy_u,
		strongest,
		false,
		false,
	);
	harness.gs.units[army].orders = Unit::FORTIFIED;
	harness.gs.units[army].moves_used = 0;
	record_odds(
		harness,
		"in_army_fortified_defence",
		enemy_u,
		strongest,
		false,
		false,
	);
}

fn test_radar_odds(harness: &mut Harness) {
	// Rome's worker built the tower in Veii's territory in this save. The
	// tower's placement populated the radar footprint (radar_tower_place,
	// `civ3_game::map::map_buildings`), which fighter_odds reads on the
	// target.
	harness.load_save("saves/rome_borders_buildings.SAV");
	let gs = &*harness.gs;
	let warrior = (0..gs.scenario.unit_type_count)
		.find(|&i| scenario::unit_type(gs, i).name.view() == b"Warrior")
		.unwrap_or(-1);
	harness.require(warrior >= 0, "Scenario has Warriors");
	let map = &gs.scenario.map;
	for y in 0..map.height {
		for x in ((y & 1)..map.width).step_by(2) {
			let gs = &*harness.gs;
			let target = &gs.tiles[tile_at(gs, x, y)];
			if target.radar_cover & (1 << 1) == 0
				|| target.is_water()
				|| target.has_city()
				|| target.stack_index != -1
			{
				continue;
			}
			for d in 1..=8 {
				let (dx, dy) = neighbor_offset(d);
				let (nx, ny) = (x + dx, y + dy);
				let gs = &*harness.gs;
				if !gs.scenario.map.in_bounds(nx, ny) {
					continue;
				}
				let origin = &gs.tiles[tile_at(gs, nx, ny)];
				if origin.is_water() || origin.stack_index != -1 || origin.has_city() {
					continue;
				}
				let attacker =
					Leader::spawn_unit(&mut harness.cx(), 1, warrior, nx, ny, -1, -1, 1, 0, -1);
				let defender =
					Leader::spawn_unit(&mut harness.cx(), 5, warrior, x, y, -1, -1, 1, 0, -1);
				harness.require(
					attacker.is_some() && defender.is_some(),
					"Warriors placed in two adjacent field positions",
				);
				record_odds(
					harness,
					"attacker_radar_cover",
					attacker.unwrap(),
					defender.unwrap(),
					false,
					false,
				);
				return;
			}
		}
	}
	harness.require(
		false,
		"Radar footprint contains two open land battle positions",
	);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!(
		"combat_pilot",
		"fighter_odds",
		"0x004a0ed0",
		test_fighter_odds_pilot
	),
	rule_test!(
		"combat_pilot",
		"fighter_odds_radar",
		"0x004a0ed0",
		test_radar_odds
	),
];
