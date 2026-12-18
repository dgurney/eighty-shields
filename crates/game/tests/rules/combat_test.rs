//! The combat rules.

use civ3_game::battle_manager::BattleManager;
use civ3_game::biq::building::Building;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{Citizen, City, CityRef, find_citizen};
use civ3_game::interface::Interface;
use civ3_game::map::map::{city_at, neighbor_offset};
use civ3_game::player::Leader;
use civ3_game::state::map::tile_at;
use civ3_game::state::{GameState, find_city, find_unit, scenario};
use civ3_game::unit::{Unit, UnitRef};

use crate::harness::{Harness, Record, RuleEdits, TestEntry, rule_test};

const SEED_A: u32 = 0x1357_9bdf;
const SEED_B: u32 = 0x2468_ace1;
const SEED_C: u32 = 0x7fed_cba9;

fn find_unit_if(
	gs: &GameState,
	mut pred: impl FnMut(&GameState, UnitRef) -> bool,
) -> Option<UnitRef> {
	(0..=gs.unit_list.last)
		.filter_map(|id| find_unit(gs, id))
		.find(|&u| pred(gs, u))
}

fn find_city_if(
	gs: &GameState,
	mut pred: impl FnMut(&GameState, CityRef) -> bool,
) -> Option<CityRef> {
	(0..=gs.city_list.last)
		.filter_map(|id| find_city(gs, id))
		.find(|&c| pred(gs, c))
}

fn count_units_if(gs: &GameState, mut pred: impl FnMut(&GameState, UnitRef) -> bool) -> i32 {
	(0..=gs.unit_list.last)
		.filter_map(|id| find_unit(gs, id))
		.filter(|&u| pred(gs, u))
		.count() as i32
}

fn find_unit_type_if(gs: &GameState, mut pred: impl FnMut(&UnitPrototype) -> bool) -> i32 {
	(0..gs.scenario.unit_type_count)
		.find(|&i| pred(scenario::unit_type(gs, i)))
		.unwrap_or(-1)
}

fn player_gold(leader: &Leader) -> i32 {
	(leader.gold_key as u32).wrapping_add(leader.gold_rest as u32) as i32
}

fn unit_hp(gs: &GameState, unit: UnitRef) -> i32 {
	Unit::max_hit_points(gs, unit) - gs.units[unit].damage
}

fn type_of(gs: &GameState, unit: UnitRef) -> &UnitPrototype {
	scenario::unit_type(gs, gs.units[unit].r#type)
}

fn class_of(gs: &GameState, unit: UnitRef) -> i32 {
	type_of(gs, unit).unit_class
}

fn xy(gs: &GameState, unit: UnitRef) -> (i32, i32) {
	(gs.units[unit].x, gs.units[unit].y)
}

fn city_xy(gs: &GameState, city: CityRef) -> (i32, i32) {
	(i32::from(gs.cities[city].x), i32::from(gs.cities[city].y))
}

fn owner(gs: &GameState, city: CityRef) -> i32 {
	i32::from(gs.cities[city].owner)
}

fn neighbor_dir(gs: &GameState, from_x: i32, from_y: i32, to_x: i32, to_y: i32) -> i32 {
	gs.scenario
		.map
		.neighbor_index(from_x, from_y, to_x, to_y, 9)
}

/// The neighbour of (x, y) in direction `d`, wrapped.
fn neighbor(gs: &GameState, x: i32, y: i32, d: i32) -> (i32, i32) {
	let (dx, dy) = neighbor_offset(d);
	(
		gs.scenario.map.wrap_x(x + dx),
		gs.scenario.map.wrap_y(y + dy),
	)
}

fn disable_animations(h: &mut Harness) {
	// Clear animation preference bits so headless combat/bombard runs test pure
	// rule outcomes without UI animation delays.
	h.gs.game.preferences = 0;
}

fn pick_bystander(gs: &GameState, exclude_a: i32, exclude_b: i32) -> i32 {
	let bits = gs.game.active_players;
	for pid in 1..Leader::COUNT as i32 {
		if bits & (1 << pid) == 0 || pid == exclude_a || pid == exclude_b {
			continue;
		}
		if exclude_b > 0 && gs.players[exclude_b as usize].treaties[pid as usize] & 5 != 0 {
			continue;
		}
		return pid;
	}
	for pid in 1..Leader::COUNT as i32 {
		if bits & (1 << pid) != 0 && pid != exclude_a && pid != exclude_b {
			return pid;
		}
	}
	1
}

fn spawn(
	h: &mut Harness,
	player: i32,
	r#type: i32,
	x: i32,
	y: i32,
	occupied_ok: u8,
) -> Option<UnitRef> {
	Leader::spawn_unit(
		&mut h.cx(),
		player,
		r#type,
		x,
		y,
		-1,
		-1,
		occupied_ok,
		0,
		-1,
	)
}

fn defender_at(h: &mut Harness, x: i32, y: i32) -> Option<UnitRef> {
	BattleManager::best_defender(&mut h.cx(), x, y)
}

fn set_war(h: &mut Harness, a: i32, b: i32) {
	h.gs.players[a as usize].at_war[b as usize] = 1;
	h.gs.players[b as usize].at_war[a as usize] = 1;
}

/// Find an adjacent (enemy city, friendly unit) pair; if none starts adjacent,
/// move a matching friendly unit via units::move onto an open land tile next
/// to an enemy city that has a defender.
fn find_or_stage_adjacent_siege(
	harness: &mut Harness,
	attacker_owner: i32,
	unit_pred: impl Fn(&GameState, UnitRef) -> bool,
) -> Option<(CityRef, UnitRef, i32)> {
	// First prefer a pair that already starts adjacent in the save.
	for cid in 0..=harness.gs.city_list.last {
		let Some(c) = find_city(&harness.gs, cid) else {
			continue;
		};
		if owner(&harness.gs, c) == attacker_owner || owner(&harness.gs, c) == 0 {
			continue;
		}
		let (cx, cy) = city_xy(&harness.gs, c);
		if defender_at(harness, cx, cy).is_none() {
			continue;
		}
		for uid in 0..=harness.gs.unit_list.last {
			let gs = &*harness.gs;
			let Some(unit) = find_unit(gs, uid) else {
				continue;
			};
			if gs.units[unit].owner != attacker_owner || !unit_pred(gs, unit) {
				continue;
			}
			let (ux, uy) = xy(gs, unit);
			let d = neighbor_dir(gs, ux, uy, cx, cy);
			if (1..=8).contains(&d) {
				return Some((c, unit, d));
			}
		}
	}
	// Otherwise stage a matching unit onto an open land neighbour of an enemy city via units::move.
	let unit = find_unit_if(&harness.gs, |gs, cand| {
		gs.units[cand].owner == attacker_owner && unit_pred(gs, cand)
	})?;
	for cid in 0..=harness.gs.city_list.last {
		let Some(c) = find_city(&harness.gs, cid) else {
			continue;
		};
		if owner(&harness.gs, c) == attacker_owner || owner(&harness.gs, c) == 0 {
			continue;
		}
		let (cx, cy) = city_xy(&harness.gs, c);
		if defender_at(harness, cx, cy).is_none() {
			continue;
		}
		for d in 1..=8 {
			let (nx, ny) = neighbor(&harness.gs, cx, cy, d);
			let gs = &*harness.gs;
			if !gs.scenario.map.in_bounds(nx, ny) {
				continue;
			}
			if gs.tiles[tile_at(gs, nx, ny)].is_water() || city_at(gs, nx, ny).is_some() {
				continue;
			}
			if defender_at(harness, nx, ny).is_some() {
				continue;
			}
			Unit::r#move(&mut harness.cx(), unit, nx, ny);
			let (ux, uy) = xy(&harness.gs, unit);
			let att_dir = neighbor_dir(&harness.gs, ux, uy, cx, cy);
			if (1..=8).contains(&att_dir) {
				return Some((c, unit, att_dir));
			}
		}
	}
	None
}

fn fighting(gs: &GameState, unit: UnitRef) -> bool {
	Unit::attack_strength(gs, unit) > 0 && Unit::defence_strength(gs, unit) > 0
}

// ---------------------------------------------------------------------------
// 1. Target preference comparators (is_best_defensive_unit, is_best_offensive_unit,
// is_worst_defensive_unit).
// ---------------------------------------------------------------------------
fn test_prefer_comparators(harness: &mut Harness) {
	harness.load_save("saves/rome_unit_actions.SAV");
	let gs = &*harness.gs;
	let knight = find_unit_if(gs, |gs, u| {
		gs.units[u].owner == 1
			&& fighting(gs, u)
			&& !Unit::has_ability(gs, u, UnitPrototype::ARMY as i32)
	})
	.unwrap();
	let rifle = find_unit_if(gs, |gs, u| {
		gs.units[u].owner == 1
			&& gs.units[u].id != gs.units[knight].id
			&& fighting(gs, u)
			&& Unit::attack_strength(gs, u) != Unit::attack_strength(gs, knight)
	});
	let worker = find_unit_if(gs, |gs, u| {
		gs.units[u].owner == 1 && Unit::defence_strength(gs, u) == 0
	});
	harness.require(
		rifle.is_some() && worker.is_some(),
		"Distinct Roman units found",
	);
	let (rifle, worker) = (rifle.unwrap(), worker.unwrap());

	// Spawn a king-flagged unit if one exists in scenario rules, otherwise reuse a unit.
	let king_type = find_unit_type_if(&harness.gs, |t| {
		t.abilities & (1 << UnitPrototype::KING) != 0
	});
	let mut king = None;
	if king_type >= 0 {
		let (kx, ky) = xy(&harness.gs, knight);
		king = spawn(harness, 1, king_type, kx, ky, 1);
	}
	let none_u = None;
	let k = |v: Option<bool>| v.map_or(-1, i32::from);

	// is_best_defensive_unit breaks ties at equal strength and puts the king last.
	{
		harness.set_game_rng(SEED_A);
		let gs = &mut *harness.gs;
		let f = BattleManager::is_best_defensive_unit;
		let record = Record::new()
			.add("vs_none_pos", f(gs, knight, 10, none_u, 0, true))
			.add("vs_none_zero_pos", f(gs, worker, 0, none_u, 0, true))
			.add("vs_none_zero_any", f(gs, worker, 0, none_u, 0, false))
			.add("stronger", f(gs, rifle, 20, Some(knight), 10, true))
			.add("weaker", f(gs, knight, 10, Some(rifle), 20, true))
			.add("tie_a_vs_b", f(gs, knight, 12, Some(rifle), 12, true))
			.add("tie_b_vs_a", f(gs, rifle, 12, Some(knight), 12, true))
			.add(
				"king_vs_norm",
				k(king.map(|king| f(gs, king, 50, Some(knight), 10, true))),
			)
			.add(
				"norm_vs_king",
				k(king.map(|king| f(gs, knight, 10, Some(king), 50, true))),
			)
			.hex("rng", harness.game_rng());
		harness.check("prefer_defender_matrix", record);
	}

	// is_best_offensive_unit: higher strength, equal strength tie-breakers, positive flag.
	{
		harness.set_game_rng(SEED_A);
		let gs = &mut *harness.gs;
		let f = BattleManager::is_best_offensive_unit;
		let record = Record::new()
			.add("vs_none_pos", f(gs, knight, 10, none_u, 0, true))
			.add("vs_none_zero_pos", f(gs, worker, 0, none_u, 0, true))
			.add("vs_none_zero_any", f(gs, worker, 0, none_u, 0, false))
			.add("stronger", f(gs, rifle, 20, Some(knight), 10, true))
			.add("weaker", f(gs, knight, 10, Some(rifle), 20, true))
			.add("tie_a_vs_b", f(gs, knight, 12, Some(rifle), 12, true))
			.add("tie_b_vs_a", f(gs, rifle, 12, Some(knight), 12, true))
			.hex("rng", harness.game_rng());
		harness.check("prefer_attacker_matrix", record);
	}

	// is_worst_defensive_unit: lower strength, tie-breakers, king handling.
	{
		harness.set_game_rng(SEED_A);
		let gs = &mut *harness.gs;
		let f = BattleManager::is_worst_defensive_unit;
		let record = Record::new()
			.add("vs_none_pos", f(gs, knight, 10, none_u, 0, true))
			.add("vs_none_zero_pos", f(gs, worker, 0, none_u, 0, true))
			.add("vs_none_zero_any", f(gs, worker, 0, none_u, 0, false))
			.add("weaker", f(gs, knight, 10, Some(rifle), 20, true))
			.add("stronger", f(gs, rifle, 20, Some(knight), 10, true))
			.add("tie_a_vs_b", f(gs, knight, 12, Some(rifle), 12, true))
			.add("tie_b_vs_a", f(gs, rifle, 12, Some(knight), 12, true))
			.add(
				"king_vs_norm",
				k(king.map(|king| f(gs, king, 1, Some(knight), 10, true))),
			)
			.add(
				"norm_vs_king",
				k(king.map(|king| f(gs, knight, 10, Some(king), 1, true))),
			)
			.hex("rng", harness.game_rng());
		harness.check("prefer_weaker_defender_matrix", record);
	}
}

// ---------------------------------------------------------------------------
// 2. fighter_can_defend, fighter_choose_defender,
// fighter_choose_weakest_defender, fighter_bombard_defender,
// fighter_air_bombard_targets, fighter_shows_battle.
// ---------------------------------------------------------------------------
fn test_defender_selection(harness: &mut Harness) {
	harness.load_save("saves/rome_unit_actions.SAV");
	let gs = &*harness.gs;
	let rome = find_city_if(gs, |gs, c| owner(gs, c) == 1).unwrap();
	let (rx, ry) = city_xy(gs, rome);
	let land_u = find_unit_if(gs, |gs, u| {
		gs.units[u].owner == 1
			&& xy(gs, u) == (rx, ry)
			&& class_of(gs, u) == UnitPrototype::LAND
			&& Unit::defence_strength(gs, u) > 0
	});
	let air_u = find_unit_if(gs, |gs, u| {
		gs.units[u].owner == 1 && class_of(gs, u) == UnitPrototype::AIR
	});
	let sea_u = find_unit_if(gs, |gs, u| {
		gs.units[u].owner == 1 && class_of(gs, u) == UnitPrototype::SEA
	});
	let enemy_sea = find_unit_if(gs, |gs, u| {
		gs.units[u].owner > 1 && class_of(gs, u) == UnitPrototype::SEA
	});
	harness.require(
		land_u.is_some() && air_u.is_some() && sea_u.is_some() && enemy_sea.is_some(),
		"Rome, land, air, sea, and enemy sea units present",
	);
	let (land_u, air_u, sea_u, enemy_sea) = (
		land_u.unwrap(),
		air_u.unwrap(),
		sea_u.unwrap(),
		enemy_sea.unwrap(),
	);

	// test_defender across unit classes, tiles, zero HP, and army membership.
	{
		harness.set_game_rng(SEED_A);
		let saved_dmg = harness.gs.units[land_u].damage;
		let (sx, sy) = xy(&harness.gs, sea_u);
		let cx = &mut harness.cx();
		let land_on_land = BattleManager::test_defender(cx, land_u, rx, ry);
		let land_on_water = BattleManager::test_defender(cx, land_u, sx, sy);
		let sea_on_water = BattleManager::test_defender(cx, sea_u, sx, sy);
		let sea_on_city = BattleManager::test_defender(cx, sea_u, rx, ry);
		let air_in_city = BattleManager::test_defender(cx, air_u, rx, ry);
		cx.gs.units[land_u].damage = Unit::max_hit_points(cx.gs, land_u);
		let land_dead = BattleManager::test_defender(cx, land_u, rx, ry);
		cx.gs.units[land_u].damage = saved_dmg;

		let record = Record::new()
			.add("land_on_land", land_on_land)
			.add("land_on_water", land_on_water)
			.add("sea_on_water", sea_on_water)
			.add("sea_on_city", sea_on_city)
			.add("air_in_city", air_in_city)
			.add("land_dead", land_dead)
			.hex("rng", harness.game_rng());
		harness.check("can_defend_cases", record);
	}

	// best_defender & worst_defender on Rome's multi-unit stack and off-map.
	{
		harness.set_game_rng(SEED_A);
		let (ex, ey) = xy(&harness.gs, enemy_sea);
		let cx = &mut harness.cx();
		let best = BattleManager::best_defender(cx, rx, ry);
		let weakest = BattleManager::worst_defender(cx, rx, ry);
		let offmap_best = BattleManager::best_defender(cx, -1, -1);
		let offmap_weak = BattleManager::worst_defender(cx, -1, -1);
		let sea_best = BattleManager::best_defender(cx, ex, ey);
		let sea_weak = BattleManager::worst_defender(cx, ex, ey);

		let gs = &*harness.gs;
		let ty = |unit: Option<UnitRef>| unit.map_or(-1, |u| gs.units[u].r#type);
		let distinct = match (best, weakest) {
			(Some(b), Some(w)) => gs.units[b].id != gs.units[w].id,
			_ => false,
		};
		let record = Record::new()
			.add("rome_best_type", ty(best))
			.add("rome_weak_type", ty(weakest))
			.add("rome_distinct", distinct)
			.add("offmap_best", offmap_best.is_some())
			.add("offmap_weak", offmap_weak.is_some())
			.add("sea_best_type", ty(sea_best))
			.add("sea_weak_type", ty(sea_weak))
			.hex("rng", harness.game_rng());
		harness.check("choose_defender_and_weakest", record);
	}

	// best_artillery_defender (non-lethal vs lethal land/sea) and num_enemies.
	{
		harness.set_game_rng(SEED_A);
		let bomber = find_unit_if(&harness.gs, |gs, u| {
			let t = type_of(gs, u);
			gs.units[u].owner == 1 && t.unit_class == UnitPrototype::AIR && t.bombard_strength > 0
		});
		harness.require(bomber.is_some(), "Roman bomber present");
		let bomber = bomber.unwrap();
		let gs = &mut *harness.gs;
		let (ex, ey) = xy(gs, enemy_sea);
		let (eo, bo) = (gs.units[enemy_sea].owner, gs.units[bomber].owner);
		let bd_normal =
			BattleManager::best_artillery_defender(gs, enemy_sea, rx, ry, eo, false, false);
		let bd_lethal =
			BattleManager::best_artillery_defender(gs, enemy_sea, rx, ry, eo, true, true);
		let bd_sea = BattleManager::best_artillery_defender(gs, bomber, ex, ey, bo, false, false);
		let air_targets_rome = BattleManager::num_enemies(gs, enemy_sea, rx, ry);
		let air_targets_sea = BattleManager::num_enemies(gs, bomber, ex, ey);

		let ty = |unit: Option<UnitRef>| unit.map_or(-1, |u| gs.units[u].r#type);
		let record = Record::new()
			.add("bd_normal_type", ty(bd_normal))
			.add("bd_lethal_type", ty(bd_lethal))
			.add("bd_sea_type", ty(bd_sea))
			.add("air_targets_rome", air_targets_rome)
			.add("air_targets_sea", air_targets_sea)
			.hex("rng", harness.game_rng());
		harness.check("bombard_defender_and_air_targets", record);
	}

	// shows_battle: preference bits, screen player vs AI, always flag.
	{
		harness.set_game_rng(SEED_A);
		let saved_prefs = harness.gs.game.preferences;
		harness.gs.game.preferences = 0xffff_ffff;
		let cx = &mut harness.cx();
		let own_all_on = BattleManager::shows_battle(cx, land_u, enemy_sea, false);
		let own_always = BattleManager::shows_battle(cx, land_u, enemy_sea, true);
		cx.gs.game.preferences = 0;
		let own_all_off = BattleManager::shows_battle(cx, land_u, enemy_sea, false);
		let own_off_always = BattleManager::shows_battle(cx, land_u, enemy_sea, true);
		cx.gs.game.preferences = saved_prefs;

		let record = Record::new()
			.add("own_all_on", own_all_on)
			.add("own_always", own_always)
			.add("own_all_off", own_all_off)
			.add("own_off_always", own_off_always)
			.hex("rng", harness.game_rng());
		harness.check("shows_battle_cases", record);
	}
}

fn huns_attacker(gs: &GameState, unit: UnitRef) -> bool {
	gs.units[unit].owner == 1
		&& Unit::attack_strength(gs, unit) > 0
		&& type_of(gs, unit).bombard_strength == 0
}

fn huns_catapult(gs: &GameState, unit: UnitRef) -> bool {
	let t = type_of(gs, unit);
	gs.units[unit].owner == 1 && t.bombard_strength > 0 && t.bombard_range > 0 && t.rate_of_fire > 0
}

// ---------------------------------------------------------------------------
// 3. fighter_defensive_bombarder & fighter_defensive_bombard_damage
// ---------------------------------------------------------------------------
fn test_defensive_bombard(harness: &mut Harness) {
	harness.load_save("saves/huns_fall_of_rome_battles.SAV");
	let gs = &*harness.gs;
	let arbela = find_city_if(gs, |gs, c| owner(gs, c) != 1).unwrap();
	let marauder = find_unit_if(gs, huns_attacker);
	let catapult = find_unit_if(gs, huns_catapult);
	let (ax, ay) = city_xy(gs, arbela);
	let defender = defender_at(harness, ax, ay);
	harness.require(
		marauder.is_some() && catapult.is_some() && defender.is_some(),
		"Huns attacker, catapult, and Arbela defender present",
	);
	let (marauder, catapult, defender) = (marauder.unwrap(), catapult.unwrap(), defender.unwrap());

	// Spawn a friendly catapult on Arbela's tile to act as defensive bombarder.
	let (downer, ctype) = (
		harness.gs.units[defender].owner,
		harness.gs.units[catapult].r#type,
	);
	let def_cat = spawn(harness, downer, ctype, ax, ay, 1);
	harness.require(def_cat.is_some(), "Defensive catapult spawned");
	let def_cat = def_cat.unwrap();

	{
		harness.set_game_rng(SEED_A);
		let gs = &mut *harness.gs;
		let picked = BattleManager::best_defensive_shot_artillery(gs, marauder, defender);
		// Already-bombarded (0x40) is skipped.
		gs.units[def_cat].status |= 0x40;
		let skipped_used = BattleManager::best_defensive_shot_artillery(gs, marauder, defender);
		gs.units[def_cat].status &= !0x40;
		// Attacker at 1 HP cannot be defensively bombarded.
		let saved_dmg = gs.units[marauder].damage;
		gs.units[marauder].damage = Unit::max_hit_points(gs, marauder) - 1;
		let skipped_1hp = BattleManager::best_defensive_shot_artillery(gs, marauder, defender);
		gs.units[marauder].damage = saved_dmg;

		let record = Record::new()
			.add(
				"picked_ok",
				picked.is_some_and(|p| gs.units[p].id == gs.units[def_cat].id),
			)
			.add("skipped_used", skipped_used.is_some())
			.add("skipped_1hp", skipped_1hp.is_some())
			.hex("rng", harness.game_rng());
		harness.check("defensive_bombarder_selection", record);
	}

	// The zero seed draws zero first (`civ3_game::random`), below the hit
	// threshold in fighter_defensive_bombard_damage
	// (`civ3_game::combat::combat_units`).
	let seeds = [0x0001_0000u32, 0x1000_0000, 0x4000_0000, 0];
	for (i, s) in seeds.into_iter().enumerate() {
		harness.load_save("saves/huns_fall_of_rome_battles.SAV");
		let gs = &*harness.gs;
		let c = find_city_if(gs, |gs, c| owner(gs, c) != 1).unwrap();
		let att = find_unit_if(gs, huns_attacker).unwrap();
		let cat = find_unit_if(gs, huns_catapult).unwrap();
		let (cx, cy) = city_xy(gs, c);
		let def = defender_at(harness, cx, cy).unwrap();
		let (downer, ctype) = (harness.gs.units[def].owner, harness.gs.units[cat].r#type);
		let dcat = spawn(harness, downer, ctype, cx, cy, 1).unwrap();
		let gs = &mut *harness.gs;
		// A hit brings the attacker to 1 HP -> aggression.
		gs.units[att].damage = Unit::max_hit_points(gs, att) - 2;
		gs.game.random.state = s;
		BattleManager::defensive_artillery_attack(gs, dcat, att);

		let record = Record::new()
			.add("att_hp", unit_hp(gs, att))
			.add("bombarded_bit", gs.units[dcat].status & 0x40 != 0)
			.hex("rng", harness.game_rng());
		harness.check_in(
			"fighter_defensive_bombard_damage",
			"0x004a3280",
			format!("seed_{i}"),
			record,
		);
	}
}

// ---------------------------------------------------------------------------
// 4. fighter_begin, fighter_begin_against, unit_opponent_set & unit_opponent
// ---------------------------------------------------------------------------
fn test_begin_and_opponent(harness: &mut Harness) {
	harness.load_save("saves/huns_fall_of_rome_battles.SAV");
	disable_animations(harness);
	let staged = find_or_stage_adjacent_siege(harness, 1, |gs, u| {
		Unit::attack_strength(gs, u) > 0 && type_of(gs, u).bombard_strength == 0
	});
	let def = match staged {
		Some((arbela, _, _)) => {
			let (ax, ay) = city_xy(&harness.gs, arbela);
			defender_at(harness, ax, ay)
		}
		None => None,
	};
	harness.require(
		staged.is_some() && def.is_some(),
		"Adjacent Marauder and enemy city defender present",
	);
	let ((_, marauder, dir), def) = (staged.unwrap(), def.unwrap());

	let fighter_record = |gs: &GameState| {
		let battle_manager = &gs.scenario.battle_manager;
		let id = |unit: Option<UnitRef>| unit.map_or(-1, |u| gs.units[u].id);
		(
			id(battle_manager.attacker),
			id(battle_manager.defender),
			battle_manager.attacker_may_retreat,
			battle_manager.defender_may_retreat,
		)
	};
	{
		harness.set_game_rng(SEED_A);
		BattleManager::initialize_battle(&mut harness.cx(), marauder, dir, None);
		let (a, d, ar, dr) = fighter_record(&harness.gs);
		let battle_manager = &harness.gs.scenario.battle_manager;
		let record = Record::new()
			.add("att_id", a)
			.add("def_id", d)
			.add("att_retreat", ar)
			.add("def_retreat", dr)
			.add("dir", battle_manager.attack_direction)
			.add("opp_dir", battle_manager.defence_direction)
			.hex("rng", harness.game_rng());
		harness.check("fighter_begin_fast_vs_city", record);
	}

	{
		harness.set_game_rng(SEED_A);
		BattleManager::initialize_battle_mp(&mut harness.cx(), marauder, def, dir);
		let (a, d, ar, dr) = fighter_record(&harness.gs);
		let record = Record::new()
			.add("att_id", a)
			.add("def_id", d)
			.add("att_retreat", ar)
			.add("def_retreat", dr)
			.hex("rng", harness.game_rng());
		harness.check("fighter_begin_against_explicit", record);
	}

	// unit_opponent_set & unit_opponent.
	{
		harness.set_game_rng(SEED_A);
		let gs = &mut *harness.gs;
		let set_ret = Unit::set_enemy(gs, marauder, Some(def));
		let got = Unit::enemy(gs, marauder);
		let clear_ret = Unit::set_enemy(gs, marauder, None);
		let cleared = Unit::enemy(gs, marauder);

		let record = Record::new()
			.add("set_ret", set_ret)
			.add(
				"got_matches",
				got.is_some_and(|g| gs.units[g].id == gs.units[def].id),
			)
			.add("clear_ret", clear_ret)
			.add("cleared_none", cleared.is_none())
			.hex("rng", harness.game_rng());
		harness.check("unit_opponent_set_and_get", record);
	}
}

// ---------------------------------------------------------------------------
// 5. unit_army_fighter
// ---------------------------------------------------------------------------
fn test_army_fighter(harness: &mut Harness) {
	harness.load_save("saves/rome_unit_actions.SAV");
	let gs = &*harness.gs;
	let rome = find_city_if(gs, |gs, c| owner(gs, c) == 1).unwrap();
	let (rx, ry) = city_xy(gs, rome);
	let member = |gs: &GameState, unit: UnitRef| {
		gs.units[unit].owner == 1
			&& xy(gs, unit) == (rx, ry)
			&& fighting(gs, unit)
			&& !Unit::has_ability(gs, unit, UnitPrototype::ARMY as i32)
	};
	let u1 = find_unit_if(gs, member).unwrap();
	let u2 = find_unit_if(gs, |gs, u| {
		member(gs, u) && gs.units[u].id != gs.units[u1].id
	});
	harness.require(u2.is_some(), "Two Roman land units in Rome");
	let u2 = u2.unwrap();

	// Non-army unit returns itself.
	{
		harness.set_game_rng(SEED_A);
		let self_res = Unit::army_fighter(&mut harness.gs, u1, 4, true);
		let record = Record::new()
			.add(
				"is_self",
				self_res.is_some_and(|s| harness.gs.units[s].id == harness.gs.units[u1].id),
			)
			.hex("rng", harness.game_rng());
		harness.check("army_fighter_non_army", record);
	}

	let army_type = harness.gs.scenario.rules.build_army_unit;
	let army = spawn(harness, 1, army_type, rx, ry, 1);
	harness.require(army.is_some(), "Spawned army");
	let army = army.unwrap();
	Unit::board_transport(&mut harness.cx(), u1, army);
	Unit::board_transport(&mut harness.cx(), u2, army);

	let max_hp = Unit::max_hit_points(&harness.gs, army);
	{
		harness.set_game_rng(SEED_A);
		let mut record = Record::new().add("max_hp", max_hp);
		for dmg in [0, max_hp / 2, max_hp - 1] {
			harness.gs.units[army].damage = dmg;
			let atk_pick = Unit::army_fighter(&mut harness.gs, army, max_hp, true);
			let def_pick = Unit::army_fighter(&mut harness.gs, army, max_hp, false);
			let ty = |unit: Option<UnitRef>| unit.map_or(-1, |u| harness.gs.units[u].r#type);
			record = record
				.add(&format!("atk_{dmg}"), ty(atk_pick))
				.add(&format!("def_{dmg}"), ty(def_pick));
		}
		let r = record.hex("rng", harness.game_rng());
		harness.check("army_fighter_damage_shares", r);
	}
}

/// The first direction from (x, y) to an open land tile: on the map, no
/// city, no defender.
fn open_land_dir(h: &mut Harness, x: i32, y: i32) -> Option<(i32, i32, i32)> {
	for d in 1..=8 {
		let (nx, ny) = neighbor(&h.gs, x, y, d);
		let gs = &*h.gs;
		if !gs.scenario.map.in_bounds(nx, ny) {
			continue;
		}
		if !gs.tiles[tile_at(gs, nx, ny)].is_water()
			&& city_at(gs, nx, ny).is_none()
			&& defender_at(h, nx, ny).is_none()
		{
			return Some((d, nx, ny));
		}
	}
	None
}

// ---------------------------------------------------------------------------
// 6. unit_retreat
// ---------------------------------------------------------------------------
fn test_unit_retreat(harness: &mut Harness) {
	harness.load_save("saves/huns_fall_of_rome_battles.SAV");
	disable_animations(harness);
	let marauder = find_unit_if(&harness.gs, huns_attacker);
	harness.require(marauder.is_some(), "Huns Marauder present");
	let marauder = marauder.unwrap();

	// Find a clear adjacent land direction so retreat genuinely moves the unit.
	let (sx, sy) = xy(&harness.gs, marauder);
	let open_dir = open_land_dir(harness, sx, sy).map_or(-1, |(d, _, _)| d);
	harness.require(open_dir >= 1, "Open adjacent land tile for retreat");
	harness.set_game_rng(SEED_A);
	let ok = Unit::retreat(&mut harness.cx(), marauder, open_dir);
	let (x, y) = xy(&harness.gs, marauder);
	let record = Record::new()
		.add("retreated", ok)
		.add("moved", x != sx || y != sy)
		.add("dx", x - sx)
		.add("dy", y - sy)
		.hex("rng", harness.game_rng());
	harness.check("unit_retreat_open_land", record);
}

// ---------------------------------------------------------------------------
// 7. unit_score_kill (promotion, golden age, MGL creation, enslave, elite sea)
// ---------------------------------------------------------------------------
fn test_score_kill(harness: &mut Harness) {
	// Case A: regular promotion, guaranteed promotion (status & 2), and elite
	// MGL spawn (AI player -> no dialog).
	{
		harness.load_save("saves/rome_unit_actions.SAV");
		disable_animations(harness);
		// Use AI player (owner > 1) without an existing MGL as winner so MGL
		// creation can trigger without human dialog.
		let gs = &*harness.gs;
		let leader_type = gs.scenario.rules.battle_created_unit;
		let enemy = find_unit_if(gs, |gs, u| {
			let owner = gs.units[u].owner;
			owner > 1
				&& Unit::attack_strength(gs, u) > 0
				&& class_of(gs, u) == UnitPrototype::LAND
				&& (leader_type < 0
					|| gs.players[owner as usize]
						.unit_type_counts
						.as_ref()
						.unwrap()[leader_type as usize]
						== 0)
		});
		let victim = find_unit_if(gs, |gs, u| {
			gs.units[u].owner == 1
				&& Unit::attack_strength(gs, u) > 0
				&& class_of(gs, u) == UnitPrototype::LAND
		});
		harness.require(
			enemy.is_some() && victim.is_some(),
			"AI land unit and Roman victim present",
		);
		let (enemy, victim) = (enemy.unwrap(), victim.unwrap());

		// Regular -> test fixed seed roll.
		harness.gs.units[enemy].experience = 1;
		harness.gs.units[enemy].status &= !2;
		harness.set_game_rng(SEED_A);
		Unit::score_kill(&mut harness.cx(), enemy, victim, true);
		let exp_after_roll = harness.gs.units[enemy].experience;
		let st_after_roll = harness.gs.units[enemy].status;
		let rng_after_roll = harness.game_rng();

		// Guaranteed promotion when status bit 2 is set (veteran -> elite).
		harness.gs.units[enemy].experience = 2;
		harness.gs.units[enemy].status |= 2;
		harness.set_game_rng(SEED_B);
		Unit::score_kill(&mut harness.cx(), enemy, victim, false);
		let exp_guaranteed = harness.gs.units[enemy].experience;
		let rng_guaranteed = harness.game_rng();

		// Elite land unit scoring kills across seeds spanning upper RNG bits until MGL triggers.
		let mut leaders_made = 0;
		let mut mgl_rng_final = 0;
		for s in 1..=128u32 {
			harness.gs.units[enemy].experience = 3;
			harness.gs.units[enemy].status &= !Unit::MADE_LEADER;
			harness.set_game_rng(s.wrapping_mul(0x0101_0101));
			Unit::score_kill(&mut harness.cx(), enemy, victim, true);
			if harness.gs.units[enemy].status & Unit::MADE_LEADER != 0 {
				leaders_made += 1;
				mgl_rng_final = harness.game_rng();
				break;
			}
		}

		let record = Record::new()
			.add("exp_after_roll", exp_after_roll)
			.add("st2_after_roll", st_after_roll & 2 != 0)
			.hex("rng_roll", rng_after_roll)
			.add("exp_guaranteed", exp_guaranteed)
			.hex("rng_guar", rng_guaranteed)
			.add("leaders_made", leaders_made)
			.hex("rng_mgl", mgl_rng_final);
		harness.check("score_kill_promotions_and_mgl", record);
	}

	// Case B: Unique Unit golden age trigger (Legionary in rome_golden_ages.SAV) & elite sea flag.
	{
		harness.load_save("saves/rome_golden_ages.SAV");
		disable_animations(harness);
		let gs = &*harness.gs;
		let uu = find_unit_if(gs, |gs, u| {
			gs.units[u].owner == 1 && Unit::has_ability(gs, u, 0xf)
		});
		let foe = find_unit_if(gs, |gs, u| gs.units[u].owner > 1);
		harness.require(
			uu.is_some() && foe.is_some(),
			"Roman Legionary UU and foe present",
		);
		let (uu, foe) = (uu.unwrap(), foe.unwrap());

		// Set screen_player to a bystander so triggering Golden Age does not open a modal dialog.
		let bystander = pick_bystander(&harness.gs, 1, harness.gs.units[foe].owner);
		harness.ui.set_screen_player(bystander);
		let ga_before = harness.gs.players[1].golden_age_end;
		harness.set_game_rng(SEED_A);
		Unit::score_kill(&mut harness.cx(), uu, foe, true);
		let ga_after = harness.gs.players[1].golden_age_end;

		let r = Record::new()
			.add("ga_before", ga_before)
			.add("ga_after", ga_after)
			.add("exp_after", harness.gs.units[uu].experience)
			.hex("rng", harness.game_rng());
		harness.check("score_kill_golden_age", r);
	}
}

// ---------------------------------------------------------------------------
// 8. fighter_fight & unit_after_win across multiple seeds (wins, losses, retreats)
// ---------------------------------------------------------------------------
fn test_fight_and_after_win(harness: &mut Harness) {
	let seeds = [
		0x0000_0001u32,
		0x1234_5678,
		0x55aa_55aa,
		0xdead_beef,
		0xfeed_face,
	];
	for (i, s) in seeds.into_iter().enumerate() {
		harness.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations(harness);
		let staged = find_or_stage_adjacent_siege(harness, 1, |gs, u| {
			Unit::attack_strength(gs, u) > 0 && type_of(gs, u).bombard_strength == 0
		});
		harness.require(staged.is_some(), "Marauder adjacent to enemy city");
		let (arbela, marauder, dir) = staged.unwrap();
		let victim_owner = owner(&harness.gs, arbela);
		set_war(harness, 1, victim_owner);
		let bystander = pick_bystander(&harness.gs, 1, victim_owner);
		harness.ui.set_screen_player(bystander);
		let mid = harness.gs.units[marauder].id;

		harness.set_game_rng(s);
		harness.set_crt_rng(s);
		let won = BattleManager::attack(&mut harness.cx(), marauder, dir, None);
		let alive_att = find_unit(&harness.gs, mid);
		let (ax, ay) = city_xy(&harness.gs, arbela);
		let after = match alive_att {
			Some(a) if won => Unit::after_win(&mut harness.cx(), a, ax, ay, victim_owner),
			_ => -1,
		};
		let gs = &*harness.gs;
		let record = Record::new()
			.add("won", won)
			.add("att_alive", alive_att.is_some())
			.add("att_hp", alive_att.map_or(0, |a| unit_hp(gs, a)))
			.add("att_exp", alive_att.map_or(-1, |a| gs.units[a].experience))
			.add("after_win", after)
			.hex("rng", harness.game_rng());
		harness.check(format!("fight_marauder_vs_arbela_seed_{i}"), record);
	}

	// Empty tile fight returns true immediately with zero RNG draws.
	{
		harness.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations(harness);
		let marauder = find_unit_if(&harness.gs, huns_attacker);
		harness.require(marauder.is_some(), "Marauder present");
		let marauder = marauder.unwrap();
		// Find an adjacent empty land tile.
		let (mx, my) = xy(&harness.gs, marauder);
		let mut empty_dir = -1;
		for d in 1..=8 {
			let (nx, ny) = neighbor(&harness.gs, mx, my, d);
			if !harness.gs.scenario.map.in_bounds(nx, ny) {
				continue;
			}
			if defender_at(harness, nx, ny).is_none() && city_at(&harness.gs, nx, ny).is_none() {
				empty_dir = d;
				break;
			}
		}
		harness.require(empty_dir >= 1, "Adjacent empty tile found");
		harness.set_game_rng(SEED_A);
		let won = BattleManager::attack(&mut harness.cx(), marauder, empty_dir, None);
		let r = Record::new().add("won", won).hex("rng", harness.game_rng());
		harness.check("fight_empty_tile", r);
	}
}

fn test_army_attacker_switch(harness: &mut Harness) {
	harness.load_save("saves/rome_golden_ages.SAV");
	let staged = find_or_stage_adjacent_siege(harness, 1, |gs, u| Unit::attack_strength(gs, u) > 0);
	harness.require(staged.is_some(), "Roman unit next to a rival city");
	let (target, near, direction) = staged.unwrap();
	let troop_type = find_unit_type_if(&harness.gs, |t| t.name.view() == b"Warrior");
	harness.require(troop_type >= 0, "Stock Warrior available");
	let (nx, ny) = xy(&harness.gs, near);
	let army_type = harness.gs.scenario.rules.build_army_unit;
	let army = spawn(harness, 1, army_type, nx, ny, 1);
	let first = spawn(harness, 1, troop_type, nx, ny, 1);
	let second = spawn(harness, 1, troop_type, nx, ny, 1);
	harness.require(
		army.is_some() && first.is_some() && second.is_some(),
		"An army with two Warriors stands beside the city",
	);
	let army = army.unwrap();
	Unit::board_transport(&mut harness.cx(), first.unwrap(), army);
	Unit::board_transport(&mut harness.cx(), second.unwrap(), army);
	let target_owner = owner(&harness.gs, target);
	set_war(harness, 1, target_owner);
	const SHOW_BATTLES: u32 = 0x400;
	harness.gs.game.preferences |= SHOW_BATTLES;
	harness.set_game_rng(SEED_A);
	harness.set_crt_rng(SEED_A);
	// The original waits 200 ms at 0x004a5aa3 when an army changes
	// attackers. Round the virtual duration to a tenth of a second
	// because earlier tests can leave the clock at another frame phase.
	let start = civ3_core::clock::now_us();
	let won = BattleManager::attack(&mut harness.cx(), army, direction, None);
	let elapsed_tenths = (civ3_core::clock::now_us() - start + 50_000) / 100_000;
	let r = Record::new()
		.add("won", won)
		.add("elapsed_tenths", elapsed_tenths)
		.hex("rng", harness.game_rng());
	harness.check("army_attacker_switch", r);
}

// ---------------------------------------------------------------------------
// 9. fighter_eval_tile_vulnerability (normal, empty, defensive bombarder, >16 HP army)
// ---------------------------------------------------------------------------
fn test_eval_tile_vulnerability(harness: &mut Harness) {
	harness.load_save("saves/huns_fall_of_rome_battles.SAV");
	let staged = find_or_stage_adjacent_siege(harness, 1, |gs, u| {
		Unit::attack_strength(gs, u) > 0 && type_of(gs, u).bombard_strength == 0
	});
	let catapult = find_unit_if(&harness.gs, huns_catapult);
	harness.require(
		staged.is_some() && catapult.is_some(),
		"Adjacent enemy city, Marauder, Catapult present",
	);
	let ((arbela, marauder, _), catapult) = (staged.unwrap(), catapult.unwrap());

	// Normal attack vs city, damaged attacker (attacking < defending), and with defensive bombarder.
	{
		harness.set_game_rng(SEED_A);
		let (ax, ay) = city_xy(&harness.gs, arbela);
		let v_full = BattleManager::attack_odds(&mut harness.cx(), marauder, ax, ay);
		let saved_dmg = harness.gs.units[marauder].damage;
		harness.gs.units[marauder].damage = Unit::max_hit_points(&harness.gs, marauder) - 1;
		let v_1hp = BattleManager::attack_odds(&mut harness.cx(), marauder, ax, ay);
		harness.gs.units[marauder].damage = saved_dmg;

		// Add defensive bombarder to Arbela -> reduces effective attacker HP by 1.
		let (aowner, ctype) = (
			owner(&harness.gs, arbela),
			harness.gs.units[catapult].r#type,
		);
		let dcat = spawn(harness, aowner, ctype, ax, ay, 1);
		harness.require(dcat.is_some(), "Defensive catapult spawned");
		let v_with_dbomb = BattleManager::attack_odds(&mut harness.cx(), marauder, ax, ay);

		// Empty tile -> 1024.
		let mut v_empty = -1;
		let (mx, my) = xy(&harness.gs, marauder);
		for d in 1..=8 {
			let (nx, ny) = neighbor(&harness.gs, mx, my, d);
			if harness.gs.scenario.map.in_bounds(nx, ny) && defender_at(harness, nx, ny).is_none() {
				v_empty = BattleManager::attack_odds(&mut harness.cx(), marauder, nx, ny);
				break;
			}
		}

		let record = Record::new()
			.add("v_full", v_full)
			.add("v_1hp", v_1hp)
			.add("v_with_dbomb", v_with_dbomb)
			.add("v_empty", v_empty)
			.hex("rng", harness.game_rng());
		harness.check("eval_tile_vulnerability_cases", record);
	}

	// Army with > 16 HP exercises the >16 scaling branch for both attacker and defender.
	{
		harness.load_save("saves/rome_unit_actions.SAV");
		let rome = find_city_if(&harness.gs, |gs, c| owner(gs, c) == 1);
		let mut enemy = None;
		for id in 0..=harness.gs.unit_list.last {
			let Some(unit) = find_unit(&harness.gs, id) else {
				continue;
			};
			let gs = &*harness.gs;
			if gs.units[unit].owner <= 1 || Unit::defence_strength(gs, unit) <= 0 {
				continue;
			}
			if class_of(gs, unit) != UnitPrototype::LAND {
				continue;
			}
			let (ux, uy, uo) = (gs.units[unit].x, gs.units[unit].y, gs.units[unit].owner);
			let top = defender_at(harness, ux, uy);
			if top.is_some_and(|t| harness.gs.units[t].owner == uo) {
				enemy = Some(unit);
				break;
			}
		}
		let army_type = harness.gs.scenario.rules.build_army_unit;
		let elite_src = find_unit_if(&harness.gs, |gs, u| {
			gs.units[u].owner == 1
				&& fighting(gs, u)
				&& !Unit::has_ability(gs, u, UnitPrototype::ARMY as i32)
		});
		harness.require(
			rome.is_some() && enemy.is_some() && elite_src.is_some(),
			"Rome, enemy, and elite template present",
		);
		let (rome, enemy, elite_src) = (rome.unwrap(), enemy.unwrap(), elite_src.unwrap());
		// Give Rome the Pentagon small wonder (flag 4: larger armies ->
		// capacity 4) so 4 elite members reach 20 HP > 16.
		for building_id in 0..harness.gs.scenario.building_count {
			if scenario::building(&harness.gs, building_id).small_wonder_flags & 4 != 0 {
				// The quiet argument skips the player's modal wonder screen.
				City::add_or_remove_improvement(&mut harness.cx(), rome, building_id, 1, 1);
				break;
			}
		}
		let (rx, ry) = city_xy(&harness.gs, rome);
		let big_army = spawn(harness, 1, army_type, rx, ry, 1).unwrap();
		// Load 4 elite units (5 HP each = 20 HP > 16).
		let etype = harness.gs.units[elite_src].r#type;
		for _ in 0..4 {
			let mem = spawn(harness, 1, etype, rx, ry, 3).unwrap();
			harness.gs.units[mem].experience = 3;
			Unit::board_transport(&mut harness.cx(), mem, big_army);
		}
		harness.require(unit_hp(&harness.gs, big_army) > 16, "Army has > 16 HP");
		harness.set_game_rng(SEED_A);
		let (ex, ey) = xy(&harness.gs, enemy);
		let v_army_atk = BattleManager::attack_odds(&mut harness.cx(), big_army, ex, ey);
		let v_army_def = BattleManager::attack_odds(&mut harness.cx(), enemy, rx, ry);
		let r = Record::new()
			.add("army_hp", unit_hp(&harness.gs, big_army))
			.add("v_army_atk", v_army_atk)
			.add("v_army_def", v_army_def)
			.hex("rng", harness.game_rng());
		harness.check("eval_tile_vulnerability_over_16hp", r);
	}
}

fn is_ranged_bombarder(gs: &GameState, unit: UnitRef) -> bool {
	let t = type_of(gs, unit);
	t.unit_class == UnitPrototype::LAND
		&& t.bombard_strength > 0
		&& t.bombard_range > 0
		&& t.rate_of_fire > 0
}

// ---------------------------------------------------------------------------
// 10. Bombardment suite: bombard_destroy_attack, collateral_damage, city_artillery,
// artillery_attack, cruise_attack, charm_attack, valid_artillery_target,
// prepare_bombard, bombard_direction, bombard, cruise_missile,
// auto_bombard, city_has_charm_barrier, city_stops_stealth_attack.
// ---------------------------------------------------------------------------
fn test_bombardment(harness: &mut Harness) {
	// 10a. Catapult bombardment on huns_fall_of_rome_battles.SAV.
	{
		harness.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations(harness);
		let staged = find_or_stage_adjacent_siege(harness, 1, is_ranged_bombarder);
		let non_bomb = find_unit_if(&harness.gs, |gs, u| {
			gs.units[u].owner == 1 && type_of(gs, u).bombard_strength == 0
		});
		harness.require(
			staged.is_some() && non_bomb.is_some(),
			"Adjacent enemy city, catapult, and non-bombarder present",
		);
		let ((arbela, cat, _), non_bomb) = (staged.unwrap(), non_bomb.unwrap());
		let (ax, ay) = city_xy(&harness.gs, arbela);

		harness.set_game_rng(SEED_A);
		let cx = &mut harness.cx();
		let roll_null = BattleManager::bombard_destroy_attack(cx.gs, None, ax, ay);
		let roll_zero = BattleManager::bombard_destroy_attack(cx.gs, Some(non_bomb), ax, ay);
		let roll_cat1 = BattleManager::bombard_destroy_attack(cx.gs, Some(cat), ax, ay);
		let roll_cat2 = BattleManager::bombard_destroy_attack(cx.gs, Some(cat), ax, ay);
		let target_ok = Unit::valid_artillery_target(cx.gs, cat, ax, ay);
		let bdir = Unit::bombard_direction(cx, cat, ax, ay);
		let invalid_kind = BattleManager::city_artillery(cx, cat, arbela, 99, 0);

		let record = Record::new()
			.add("roll_null", roll_null)
			.add("roll_zero", roll_zero)
			.add("roll_cat1", roll_cat1)
			.add("roll_cat2", roll_cat2)
			.add("target_ok", target_ok)
			.add("bdir", bdir)
			.add("invalid_kind", invalid_kind)
			.hex("rng", harness.game_rng());
		harness.check("bombard_roll_and_queries", record);
	}

	// 10b. city_artillery covers population and buildings. Unit::bombard and
	// Unit::ai_do_auto_bombard also exercise artillery_attack.
	{
		harness.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations(harness);
		let staged = find_or_stage_adjacent_siege(harness, 1, is_ranged_bombarder);
		let def = match staged {
			Some((arbela, _, _)) => {
				let (ax, ay) = city_xy(&harness.gs, arbela);
				defender_at(harness, ax, ay)
			}
			None => None,
		};
		harness.require(
			staged.is_some() && def.is_some(),
			"Adjacent enemy city, catapult, defender present",
		);
		let ((arbela, cat, _), def) = (staged.unwrap(), def.unwrap());
		let aowner = owner(&harness.gs, arbela);
		set_war(harness, 1, aowner);
		let bystander = pick_bystander(&harness.gs, 1, aowner);
		harness.ui.set_screen_player(bystander);

		let pop_before = harness.gs.cities[arbela].population.size;
		let def_hp_before = unit_hp(&harness.gs, def);
		let (ax, ay) = city_xy(&harness.gs, arbela);
		harness.set_game_rng(SEED_B);
		let cx = &mut harness.cx();
		let pop_res = BattleManager::city_artillery(cx, cat, arbela, 0, 2);
		let pop_after = cx.gs.cities[arbela].population.size;
		let bld_res = BattleManager::city_artillery(cx, cat, arbela, 1, 2);
		let collat = BattleManager::collateral_damage(cx, cat, def);
		let prep = Unit::prepare_bombard(cx, cat, ax, ay);
		Unit::bombard(cx, cat, ax, ay);
		let def_hp_after = unit_hp(cx.gs, def);

		let record = Record::new()
			.add("pop_before", pop_before)
			.add("pop_res", pop_res)
			.add("pop_after", pop_after)
			.add("bld_res", bld_res)
			.add("collat", collat)
			.add("prep", prep)
			.add("def_hp_before", def_hp_before)
			.add("def_hp_after", def_hp_after)
			.add("cat_attacked", harness.gs.units[cat].status & 4 != 0)
			.hex("rng", harness.game_rng());
		harness.check("bombard_city_and_tile", record);
	}

	// 10c. auto_bombard: at war vs at peace resets state.
	{
		harness.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations(harness);
		let staged = find_or_stage_adjacent_siege(harness, 1, is_ranged_bombarder);
		harness.require(staged.is_some(), "Adjacent enemy city and catapult present");
		let (arbela, cat, _) = staged.unwrap();
		let aowner = owner(&harness.gs, arbela);
		set_war(harness, 1, aowner);
		let bystander = pick_bystander(&harness.gs, 1, aowner);
		harness.ui.set_screen_player(bystander);

		let (ax, ay) = city_xy(&harness.gs, arbela);
		harness.gs.units[cat].bombard_x = ax;
		harness.gs.units[cat].bombard_y = ay;
		harness.gs.units[cat].orders = 0x17;
		harness.set_game_rng(SEED_A);
		Unit::ai_do_auto_bombard(&mut harness.cx(), cat);
		let status_war = harness.gs.units[cat].status;
		let rng_war = harness.game_rng();

		// At peace -> auto_bombard clears state to 0.
		harness.gs.players[1].at_war[aowner as usize] = 0;
		harness.gs.units[cat].status &= !4;
		harness.gs.units[cat].orders = 0x17;
		Unit::ai_do_auto_bombard(&mut harness.cx(), cat);

		let r = Record::new()
			.add("war_attacked", status_war & 4 != 0)
			.add("peace_state", harness.gs.units[cat].orders)
			.hex("rng_war", rng_war)
			.hex("rng_end", harness.game_rng());
		harness.check("unit_auto_bombard_war_and_peace", r);
	}

	// 10d. Cruise missile (unit_cruise_missile & fighter_missile_bombard) on rome_air_missile_strikes.SAV.
	{
		harness.load_save("saves/rome_air_missile_strikes.SAV");
		disable_animations(harness);
		let staged = find_or_stage_adjacent_siege(harness, 1, |gs, u| {
			Unit::has_ability(gs, u, UnitPrototype::CRUISE_MISSILE as i32)
		});
		harness.require(
			staged.is_some(),
			"Enemy city and adjacent Roman cruise missile staged",
		);
		let (wash, cm, _) = staged.unwrap();
		// Put at war so act_of_aggression never prompts a dialog.
		let wowner = owner(&harness.gs, wash);
		set_war(harness, 1, wowner);
		let bystander = pick_bystander(&harness.gs, 1, wowner);
		harness.ui.set_screen_player(bystander);

		let cm_id = harness.gs.units[cm].id;
		let target_pop_before = harness.gs.cities[wash].population.size;
		let (wx, wy) = city_xy(&harness.gs, wash);
		let defenders = |gs: &GameState| {
			count_units_if(gs, |gs, u| {
				gs.units[u].owner == wowner && xy(gs, u) == (wx, wy)
			})
		};
		let enemy_units_before = defenders(&harness.gs);
		harness.set_game_rng(SEED_A);
		Unit::cruise_missile(&mut harness.cx(), cm, wx, wy);
		let cm_gone = find_unit(&harness.gs, cm_id).is_none();
		let enemy_units_after = defenders(&harness.gs);

		let record = Record::new()
			.add("cm_despawned", cm_gone)
			.add("pop_before", target_pop_before)
			.add("pop_after", harness.gs.cities[wash].population.size)
			.add("def_before", enemy_units_before)
			.add("def_after", enemy_units_after)
			.hex("rng", harness.game_rng());
		harness.check("cruise_missile_and_missile_bombard", record);
	}

	// 10e. fighter_charm_bombard, city_has_charm_barrier, and
	// city_stops_stealth_attack.
	{
		harness.load_save("saves/huns_fall_of_rome_battles.SAV");
		disable_animations(harness);
		let staged = find_or_stage_adjacent_siege(harness, 1, is_ranged_bombarder);
		harness.require(staged.is_some(), "Adjacent enemy city and catapult present");
		let (arbela, cat, dir) = staged.unwrap();
		let aowner = owner(&harness.gs, arbela);
		let bystander = pick_bystander(&harness.gs, 1, aowner);
		harness.ui.set_screen_player(bystander);

		let charm_barrier = City::has_charm_barrier(&harness.gs, arbela);
		let stops_stealth = City::stops_stealth_attack(&harness.gs, arbela);
		let (ax, ay) = city_xy(&harness.gs, arbela);
		let def = defender_at(harness, ax, ay);

		// Charm bombardment against Arbela (city branch) and against an enemy
		// unit outside a city (stack branch).
		harness.set_game_rng(SEED_A);
		BattleManager::charm_attack(&mut harness.cx(), cat, dir);
		let rng_city = harness.game_rng();

		// Find an empty land neighbour of catapult and spawn a visible enemy land unit there.
		let (cx, cy) = xy(&harness.gs, cat);
		let open = open_land_dir(harness, cx, cy);
		harness.require(
			open.is_some() && def.is_some(),
			"Open tile next to catapult found",
		);
		let ((open_dir, ox, oy), def) = (open.unwrap(), def.unwrap());
		let dtype = harness.gs.units[def].r#type;
		let field_foe = spawn(harness, aowner, dtype, ox, oy, 1);
		harness.require(field_foe.is_some(), "Spawned enemy land unit");
		let field_foe = field_foe.unwrap();
		harness.gs.units[field_foe].charmed = 0;
		harness.set_game_rng(SEED_C);
		BattleManager::charm_attack(&mut harness.cx(), cat, open_dir);

		let record = Record::new()
			.add("charm_barrier", charm_barrier)
			.add("stops_stealth", stops_stealth)
			.hex("rng_city", rng_city)
			.add("charmed", harness.gs.units[field_foe].charmed)
			.hex("rng_field", harness.game_rng());
		harness.check("charm_bombard_and_city_queries", record);
	}
}

// ---------------------------------------------------------------------------
// 11. Air combat, SAM/interception, air recon, and precision strike
// ---------------------------------------------------------------------------
fn test_air_combat_and_missions(harness: &mut Harness) {
	// 11a. fighter_air_combat & fighter_finish_air_combat across seeds
	// (full-HP and 1-HP interceptor so both win paths run).
	let air_seeds = [0x1000_0001u32, 0x2000_0002, 0x3000_0003, 0x4000_0004];
	for (i, s) in air_seeds.into_iter().enumerate() {
		harness.load_save("saves/rome_air_missile_strikes.SAV");
		disable_animations(harness);
		let gs = &*harness.gs;
		let fighter_u = find_unit_if(gs, |gs, u| {
			let t = type_of(gs, u);
			gs.units[u].owner > 1 && t.unit_class == UnitPrototype::AIR && t.attack > 0
		});
		let bomber_u = find_unit_if(gs, |gs, u| {
			let t = type_of(gs, u);
			gs.units[u].owner == 1 && t.unit_class == UnitPrototype::AIR && t.bombard_strength > 0
		});
		harness.require(
			fighter_u.is_some() && bomber_u.is_some(),
			"American fighter and Roman bomber present",
		);
		let (fighter_u, bomber_u) = (fighter_u.unwrap(), bomber_u.unwrap());
		// On the last two cases, damage the fighter to 1 HP so bomber-win outcomes also run.
		if i >= 2 {
			harness.gs.units[fighter_u].damage = Unit::max_hit_points(&harness.gs, fighter_u) - 1;
		}
		let (fid, bid) = (
			harness.gs.units[fighter_u].id,
			harness.gs.units[bomber_u].id,
		);
		let (tx, ty) = xy(&harness.gs, fighter_u);
		harness.set_game_rng(s);
		BattleManager::air_attack(&mut harness.cx(), fighter_u, bomber_u, tx, ty);
		let gs = &*harness.gs;
		let f_after = find_unit(gs, fid);
		let b_after = find_unit(gs, bid);

		let record = Record::new()
			.add("fighter_alive", f_after.is_some())
			.add("fighter_hp", f_after.map_or(0, |u| unit_hp(gs, u)))
			.add("bomber_alive", b_after.is_some())
			.add("bomber_hp", b_after.map_or(0, |u| unit_hp(gs, u)))
			.hex("rng", harness.game_rng());
		harness.check(format!("air_combat_seed_{i}"), record);
	}

	// 11b. unit_try_flying_over_tile (SAM battery in rome_sam_interception.SAV).
	let sam_seeds = [0x0001_0000u32, 0x2000_0000, 0x5000_0000, 0x7000_0000];
	for (i, s) in sam_seeds.into_iter().enumerate() {
		harness.load_save("saves/rome_sam_interception.SAV");
		disable_animations(harness);
		let gs = &*harness.gs;
		let wash = find_city_if(gs, |gs, c| {
			if owner(gs, c) <= 1 {
				return false;
			}
			(0..gs.scenario.building_count).any(|b| {
				scenario::building(gs, b).air_power > 0 && City::has_improvement(gs, c, b, false)
			})
		});
		let bomber = find_unit_if(gs, |gs, u| {
			let t = type_of(gs, u);
			gs.units[u].owner == 1 && t.unit_class == UnitPrototype::AIR && t.bombard_strength > 0
		});
		harness.require(
			wash.is_some() && bomber.is_some(),
			"Enemy SAM city and Roman bomber present",
		);
		let (wash, bomber) = (wash.unwrap(), bomber.unwrap());
		let wowner = owner(&harness.gs, wash);
		set_war(harness, 1, wowner);
		let bystander = pick_bystander(&harness.gs, 1, wowner);
		harness.ui.set_screen_player(bystander);
		let bid = harness.gs.units[bomber].id;
		let (wx, wy) = city_xy(&harness.gs, wash);
		harness.set_game_rng(s);
		let stopped = Unit::try_flying_over_tile(&mut harness.cx(), bomber, wx, wy);
		let after = find_unit(&harness.gs, bid);

		let r = Record::new()
			.add("stopped", stopped)
			.add("alive", after.is_some())
			.add(
				"moves_used",
				after.map_or(-1, |u| harness.gs.units[u].moves_used),
			)
			.hex("rng", harness.game_rng());
		harness.check(format!("sam_try_flying_over_seed_{i}"), r);
	}

	// 11c. unit_air_recon, unit_clear_air_recon, unit_can_precision_strike, unit_precision_strike.
	{
		harness.load_save("saves/rome_unit_actions.SAV");
		disable_animations(harness);
		let gs = &*harness.gs;
		let wash = find_city_if(gs, |gs, c| owner(gs, c) != 1);
		let stealth = find_unit_if(gs, |gs, u| {
			gs.units[u].owner == 1 && Unit::has_ability(gs, u, UnitPrototype::STEALTH as i32)
		});
		harness.require(
			wash.is_some() && stealth.is_some(),
			"Washington and Roman Stealth Bomber present",
		);
		let (wash, stealth) = (wash.unwrap(), stealth.unwrap());
		let (wx, wy) = city_xy(&harness.gs, wash);

		harness.set_game_rng(SEED_A);
		let can_ps_rome = Unit::can_precision_bomb(&harness.gs, stealth);
		Unit::recon_on(&mut harness.cx(), stealth, wx, wy);
		let s = &harness.gs.units[stealth];
		let recon_set = s.status & 0x2000 != 0 || (s.recon_x == wx && s.recon_y == wy);
		let t_wash = tile_at(&harness.gs, wx, wy);
		let vis_during = harness.gs.tiles[t_wash].visible_by_recon;
		Unit::recon_off(&mut harness.cx(), stealth);
		let vis_after = harness.gs.tiles[t_wash].visible_by_recon;

		// Precision strike against Washington (at war so no dialog).
		let wowner = owner(&harness.gs, wash);
		set_war(harness, 1, wowner);
		harness.gs.units[stealth].moves_used = 0;
		let pop_before = harness.gs.cities[wash].population.size;
		harness.set_game_rng(SEED_B);
		Unit::precision_bomb(&mut harness.cx(), stealth, wx, wy);

		let s = &harness.gs.units[stealth];
		let record = Record::new()
			.add("can_ps_rome", can_ps_rome)
			.add("recon_set", recon_set)
			.add("vis_during", vis_during & (1 << 1) != 0)
			.add("vis_after", vis_after & (1 << 1) != 0)
			.add("recon_cleared_xy", s.recon_x == -1 && s.recon_y == -1)
			.add("pop_before", pop_before)
			.add("pop_after", harness.gs.cities[wash].population.size)
			.add("attacked_bit", s.status & 4 != 0)
			.hex("rng", harness.game_rng());
		harness.check("air_recon_and_precision_strike", record);
	}
}

// ---------------------------------------------------------------------------
// 12. Nuclear strikes (prepare_nuke, nuke, nuke_intercepted, nuke_blast)
// ---------------------------------------------------------------------------
fn test_nuclear(harness: &mut Harness) {
	let is_icbm = |gs: &GameState, unit: UnitRef| {
		gs.units[unit].owner == 1 && Unit::has_ability(gs, unit, 0x10)
	};
	// 12a. Direct nuclear blast on rome_nuclear_strikes.SAV.
	{
		harness.load_save("saves/rome_nuclear_strikes.SAV");
		disable_animations(harness);
		let wash = find_city_if(&harness.gs, |gs, c| owner(gs, c) != 1);
		let icbm = find_unit_if(&harness.gs, is_icbm);
		harness.require(
			wash.is_some() && icbm.is_some(),
			"Washington and Roman ICBM present",
		);
		let (wash, icbm) = (wash.unwrap(), icbm.unwrap());
		// Put at war so prepare_nuke's act_of_aggression returns true without modal dialog.
		let wowner = owner(&harness.gs, wash);
		set_war(harness, 1, wowner);

		let icbm_id = harness.gs.units[icbm].id;
		let pop_before = harness.gs.cities[wash].population.size;
		let events_before = harness.gs.game.nuclear_events;
		let (wx, wy) = city_xy(&harness.gs, wash);
		harness.set_game_rng(SEED_A);
		let prep_ok = Unit::prepare_nuke(&mut harness.cx(), icbm, wx, wy);
		Unit::nuke(&mut harness.cx(), icbm, wx, wy);

		let gs = &*harness.gs;
		let wowner = owner(gs, wash);
		let record = Record::new()
			.add("prep_ok", prep_ok)
			.add("icbm_gone", find_unit(gs, icbm_id).is_none())
			.add("events_delta", gs.game.nuclear_events - events_before)
			.add("pop_before", pop_before)
			.add("pop_after", gs.cities[wash].population.size)
			.add("nuked_by", gs.players[wowner as usize].relations[1][11])
			.hex("rng", harness.game_rng());
		harness.check("nuke_blast_direct", record);
	}

	{
		harness.load_save("saves/rome_nuclear_strikes.SAV");
		disable_animations(harness);
		let city = find_city_if(&harness.gs, |gs, c| owner(gs, c) > 1);
		let missile = find_unit_if(&harness.gs, is_icbm);
		harness.require(
			city.is_some() && missile.is_some(),
			"The game has a foreign city and a Roman ICBM",
		);
		let (city, missile) = (city.unwrap(), missile.unwrap());
		// Use the same citizen creation as the debug city screen's A
		// command. The center of the blast loses half its population
		// rounded down (`civ3_game::combat::nuclear`, unit_nuke_blast).
		let added = 5 - harness.gs.cities[city].population.size;
		harness.require(added > 0, "The target can grow to size five");
		City::add_population(&mut harness.gs, city, added, -1);
		let cowner = owner(&harness.gs, city);
		set_war(harness, 1, cowner);
		let (x, y) = city_xy(&harness.gs, city);
		harness.set_game_rng(SEED_A);
		let prepared = Unit::prepare_nuke(&mut harness.cx(), missile, x, y);
		harness.require(prepared, "The two countries are already at war");
		Unit::nuke(&mut harness.cx(), missile, x, y);
		let center = tile_at(&harness.gs, x, y);
		let r = Record::new()
			.add("remaining", harness.gs.cities[city].population.size)
			.add("center_polluted", harness.gs.tiles[center].has_pollution(0))
			.hex("rng", harness.game_rng());
		harness.check("odd_population_at_blast_center", r);
	}

	// 12b. SDI interception on rome_nuclear_sdi.SAV (target a city whose
	// owner actually holds SDI Defense). SDI intercepts unless the first draw
	// is zero (`civ3_game::combat::nuclear`, unit_nuke).
	let sdi_seeds = [0x0001_0000u32, 0x1000_0000, 0];
	for (i, s) in sdi_seeds.into_iter().enumerate() {
		harness.load_save("saves/rome_nuclear_sdi.SAV");
		disable_animations(harness);
		let wash = find_city_if(&harness.gs, |gs, c| {
			owner(gs, c) > 1
				&& Leader::count_wonders_with_small_flag(gs, owner(gs, c), 0x40, None) > 0
		});
		let icbm = find_unit_if(&harness.gs, is_icbm);
		harness.require(
			wash.is_some() && icbm.is_some(),
			"Enemy SDI city and Roman ICBM present",
		);
		let (wash, icbm) = (wash.unwrap(), icbm.unwrap());
		let wowner = owner(&harness.gs, wash);
		set_war(harness, 1, wowner);
		let bystander = pick_bystander(&harness.gs, 1, wowner);
		harness.ui.set_screen_player(bystander);

		let icbm_id = harness.gs.units[icbm].id;
		let events_before = harness.gs.game.nuclear_events;
		let (wx, wy) = city_xy(&harness.gs, wash);
		harness.set_game_rng(s);
		Unit::nuke(&mut harness.cx(), icbm, wx, wy);

		let gs = &*harness.gs;
		let wowner = owner(gs, wash);
		let r = Record::new()
			.add("icbm_gone", find_unit(gs, icbm_id).is_none())
			.add("events_delta", gs.game.nuclear_events - events_before)
			.add("nuked_by", gs.players[wowner as usize].relations[1][11])
			.hex("rng", harness.game_rng());
		harness.check(format!("nuke_sdi_seed_{i}"), r);
	}
}

// ---------------------------------------------------------------------------
// 13. fighter_apply_zone_of_control
// ---------------------------------------------------------------------------
fn test_zone_of_control(harness: &mut Harness) {
	let zoc_seeds = [0x1111_1111u32, 0x2222_2222, 0x3333_3333];
	for (i, s) in zoc_seeds.into_iter().enumerate() {
		harness.load_save("saves/rome_unit_actions.SAV");
		disable_animations(harness);
		let staged = find_or_stage_adjacent_siege(harness, 1, |gs, u| {
			fighting(gs, u) && class_of(gs, u) == UnitPrototype::LAND
		});
		harness.require(
			staged.is_some(),
			"Roman land unit staged adjacent to enemy city",
		);
		let (wash, armor, _) = staged.unwrap();
		let wowner = owner(&harness.gs, wash);
		set_war(harness, 1, wowner);
		let bystander = pick_bystander(&harness.gs, 1, wowner);
		harness.ui.set_screen_player(bystander);

		// Ensure Washington has a ZoC-capable defender (spawn an enemy army
		// or ZoC land unit in Washington).
		let zoc_type = find_unit_type_if(&harness.gs, |t| {
			t.unit_class == UnitPrototype::LAND && t.zone_of_control != 0 && t.attack > 0
		});
		harness.require(zoc_type >= 0, "ZoC land unit type exists");
		let (wx, wy) = city_xy(&harness.gs, wash);
		let zoc_u = spawn(harness, wowner, zoc_type, wx, wy, 1);
		harness.require(zoc_u.is_some(), "Spawned ZoC defender");

		// Find a tile adjacent to BOTH armor's tile and Washington.
		let (ax, ay) = xy(&harness.gs, armor);
		let (mut to_x, mut to_y) = (-1, -1);
		for d in 1..=8 {
			let (nx, ny) = neighbor(&harness.gs, ax, ay, d);
			if nx == wx && ny == wy {
				continue;
			}
			if !harness.gs.scenario.map.in_bounds(nx, ny) {
				continue;
			}
			if neighbor_dir(&harness.gs, nx, ny, wx, wy) >= 1 {
				to_x = nx;
				to_y = ny;
				break;
			}
		}
		harness.require(to_x >= 0, "Adjacent ZoC transition tile found");

		let hp_before = unit_hp(&harness.gs, armor);
		harness.set_game_rng(s);
		BattleManager::zone_of_control_fire(&mut harness.cx(), armor, ax, ay, to_x, to_y);
		let r = Record::new()
			.add("hp_before", hp_before)
			.add("hp_after", unit_hp(&harness.gs, armor))
			.hex("rng", harness.game_rng());
		harness.check(format!("zoc_land_seed_{i}"), r);
	}

	// Early exits: 1 HP land unit and 0-defence worker never draw RNG.
	{
		harness.load_save("saves/rome_unit_actions.SAV");
		let gs = &*harness.gs;
		let worker = find_unit_if(gs, |gs, u| {
			gs.units[u].owner == 1 && Unit::defence_strength(gs, u) == 0
		});
		let land_u = find_unit_if(gs, |gs, u| {
			gs.units[u].owner == 1
				&& Unit::defence_strength(gs, u) > 0
				&& class_of(gs, u) == UnitPrototype::LAND
		});
		harness.require(
			worker.is_some() && land_u.is_some(),
			"Worker and land unit present",
		);
		let (worker, land_u) = (worker.unwrap(), land_u.unwrap());
		harness.gs.units[land_u].damage = Unit::max_hit_points(&harness.gs, land_u) - 1;
		harness.set_game_rng(SEED_A);
		let (wx, wy) = xy(&harness.gs, worker);
		BattleManager::zone_of_control_fire(&mut harness.cx(), worker, wx, wy, wx + 1, wy + 1);
		let (lx, ly) = xy(&harness.gs, land_u);
		BattleManager::zone_of_control_fire(&mut harness.cx(), land_u, lx, ly, lx + 1, ly + 1);
		let r = Record::new()
			.add("land_hp", unit_hp(&harness.gs, land_u))
			.hex("rng", harness.game_rng());
		harness.check("zoc_early_exits", r);
	}
}

// ---------------------------------------------------------------------------
// 14. Post-battle city fates: acquire_city, do_post_acquire_city,
// raze_city, ai_find_new_capital, lose_spaceship, conquer_citizens,
// citizen_set_owner, citizen_set_resisting, city_raze,
// city_remove_population, city_sell_improvement, city_set_shields,
// city_destroy_building, city_despawn_sea_and_air_units.
// ---------------------------------------------------------------------------
fn test_city_capture_and_raze(harness: &mut Harness) {
	// 14a. player_do_capture_city, city_capture_citizens, citizen_set_owner, citizen_set_resisting.
	{
		harness.load_save("saves/rome_city_fate.SAV");
		disable_animations(harness);
		let target = find_city_if(&harness.gs, |gs, c| {
			owner(gs, c) > 1 && gs.cities[c].population.size >= 2
		});
		harness.require(target.is_some(), "Non-Roman size>=2 city present");
		let target = target.unwrap();
		let old_owner = owner(&harness.gs, target);
		let bystander = pick_bystander(&harness.gs, 1, old_owner);
		harness.ui.set_screen_player(bystander);
		let pop_before = harness.gs.cities[target].population.size;

		harness.set_game_rng(SEED_A);
		let cap_ret = Leader::do_post_acquire_city(&mut harness.cx(), 1, target, true, false);
		let mut resisting = 0;
		let mut first_c = None;
		let citizens = &harness.gs.cities[target].citizens;
		for i in 0..=citizens.last {
			let Some(z) = find_citizen(citizens, i) else {
				continue;
			};
			if first_c.is_none() {
				first_c = Some(z);
			}
			if harness.gs.citizens[z].status & 1 != 0 {
				resisting += 1;
			}
		}
		harness.require(first_c.is_some(), "Captured city has a citizen");
		let first_c = first_c.unwrap();
		Citizen::set_resisting(&mut harness.cx(), first_c, false);
		let status_after_calm = harness.gs.citizens[first_c].status;
		Citizen::set_owner(&mut harness.cx(), first_c, 1);
		let owner_after_set = harness.gs.citizens[first_c].owner_race;

		let record = Record::new()
			.add("cap_ret", cap_ret)
			.add("new_owner", harness.gs.cities[target].owner)
			.add("old_owner", old_owner)
			.add("pop_before", pop_before)
			.add("pop_after", harness.gs.cities[target].population.size)
			.add("resisting", resisting)
			.add("calm_bit", status_after_calm & 1 != 0)
			.add("citizen_owner", owner_after_set)
			.hex("rng", harness.game_rng());
		harness.check("do_capture_city_and_citizens", record);
	}

	// 14b. player_capture_city barbarian raid path (player 0 -> bystander
	// screen_player skips raid popup).
	{
		harness.load_save("saves/rome_city_fate.SAV");
		disable_animations(harness);
		let barb = find_unit_if(&harness.gs, |gs, u| gs.units[u].owner == 0);
		let rome_city = find_city_if(&harness.gs, |gs, c| {
			owner(gs, c) == 1 && gs.cities[c].population.size >= 2
		});
		harness.require(
			barb.is_some() && rome_city.is_some(),
			"Barbarian unit and Roman city present",
		);
		let (barb, rome_city) = (barb.unwrap(), rome_city.unwrap());
		let bystander = pick_bystander(&harness.gs, 1, -1);
		harness.ui.set_screen_player(bystander);
		let gold_before = player_gold(&harness.gs.players[1]);
		let pop_before = harness.gs.cities[rome_city].population.size;
		harness.set_game_rng(SEED_A);
		let raid_ret =
			Leader::acquire_city(&mut harness.cx(), 0, rome_city, Some(barb), true, false);
		let record = Record::new()
			.add("raid_ret", raid_ret)
			.add("owner_still", harness.gs.cities[rome_city].owner)
			.add(
				"gold_delta",
				player_gold(&harness.gs.players[1]) - gold_before,
			)
			.add(
				"pop_delta",
				harness.gs.cities[rome_city].population.size - pop_before,
			)
			.hex("rng", harness.game_rng());
		harness.check("capture_city_barbarian_raid", record);
	}

	// 14c. player_raze_captured_city & city_raze (slaves, city count, tile cleanup).
	{
		harness.load_save("saves/rome_city_fate.SAV");
		disable_animations(harness);
		let capital = harness.gs.players[1].capital;
		let victim = find_city_if(&harness.gs, |gs, c| {
			owner(gs, c) == 1 && gs.cities[c].id != capital && gs.cities[c].population.size >= 4
		});
		let taker_id = pick_bystander(&harness.gs, 1, -1);
		harness.require(
			victim.is_some() && taker_id != 1,
			"Non-capital size>=4 Roman city and active taker present",
		);
		let victim = victim.unwrap();
		let bystander = pick_bystander(&harness.gs, 1, taker_id);
		harness.ui.set_screen_player(bystander);
		let cid = harness.gs.cities[victim].id;
		let (cx, cy) = city_xy(&harness.gs, victim);
		let rome_cities_before = harness.gs.players[1].city_count;
		let takers = |gs: &GameState| count_units_if(gs, |gs, u| gs.units[u].owner == taker_id);
		let taker_units_before = takers(&harness.gs);

		harness.set_game_rng(SEED_A);
		Leader::raze_city(&mut harness.cx(), taker_id, victim);
		let city_gone = find_city(&harness.gs, cid).is_none();
		let taker_units_after = takers(&harness.gs);

		let record = Record::new()
			.add("city_gone", city_gone)
			.add("tile_has_city", city_at(&harness.gs, cx, cy).is_some())
			.add(
				"rome_cities_delta",
				harness.gs.players[1].city_count - rome_cities_before,
			)
			.add("slaves_spawned", taker_units_after - taker_units_before)
			.hex("rng", harness.game_rng());
		harness.check("raze_captured_city_and_slaves", record);
	}

	// 14d. player_choose_capital & player_lose_spaceship on celts_space_race.SAV.
	{
		harness.load_save("saves/celts_space_race.SAV");
		disable_animations(harness);
		let old_cap_id = harness.gs.players[1].capital;
		let old_cap = find_city(&harness.gs, old_cap_id);
		harness.require(old_cap.is_some(), "Celts capital present");
		let part_count = harness.gs.scenario.rules.spaceship_part_count;
		let parts = |gs: &GameState| -> i32 {
			let p = gs.players[1].spaceship_parts.as_ref().unwrap();
			(0..part_count).map(|i| i32::from(p[i as usize])).sum()
		};
		let parts_before = parts(&harness.gs);

		// Switch screen_player to an AI player so lose_spaceship does not
		// open a human popup.
		harness.ui.set_screen_player(2);
		harness.set_game_rng(SEED_A);
		Leader::lose_spaceship(&mut harness.cx(), 1, 3);
		let parts_after = parts(&harness.gs);

		Leader::ai_find_new_capital(&mut harness.cx(), 1, old_cap);
		let new_cap_id = harness.gs.players[1].capital;

		let record = Record::new()
			.add("parts_before", parts_before)
			.add("parts_after", parts_after)
			.add("old_cap", old_cap_id)
			.add("new_cap", new_cap_id)
			.add("cap_changed", new_cap_id != old_cap_id && new_cap_id >= 0)
			.hex("rng", harness.game_rng());
		harness.check("choose_capital_and_lose_spaceship", record);
	}

	// 14e. city_remove_population, city_set_shields, city_sell_improvement,
	// city_destroy_building, city_despawn_sea_and_air_units.
	{
		harness.load_save("saves/rome_unit_actions.SAV");
		disable_animations(harness);
		let rome = find_city_if(&harness.gs, |gs, c| owner(gs, c) == 1);
		harness.require(rome.is_some(), "Rome present");
		let rome = rome.unwrap();

		// set_shields clamping.
		City::set_shields(&mut harness.gs, rome, 99999);
		let shields_clamped = harness.gs.cities[rome].shields;
		City::set_shields(&mut harness.gs, rome, 7);
		let shields_set = harness.gs.cities[rome].shields;

		// Find an improvement present in Rome to sell, plus add another to destroy.
		let gs = &*harness.gs;
		let owned_b = (0..gs.scenario.building_count)
			.find(|&b| {
				let ch = scenario::building(gs, b).characteristics;
				ch & Building::WONDER == 0
					&& ch & Building::SMALL_WONDER == 0
					&& ch & Building::CENTER_OF_EMPIRE == 0
					&& City::has_improvement(gs, rome, b, false)
			})
			.unwrap_or(-1);
		harness.require(owned_b >= 0, "Sellable improvement present in Rome");
		let gold_before = player_gold(&harness.gs.players[1]);
		harness.set_game_rng(SEED_A);
		City::sell_improvement(&mut harness.cx(), rome, owned_b, 1);
		let still_has_sold = City::has_improvement(&harness.gs, rome, owned_b, false);
		let gold_gain = player_gold(&harness.gs.players[1]) - gold_before;

		// Add improvement back and destroy it with city_destroy_building.
		City::add_or_remove_improvement(&mut harness.cx(), rome, owned_b, 1, 0);
		let destroyed_b = City::destroy_random_improvement(&mut harness.cx(), rome, 2);

		// decrease_population on a size>=2 city (grow Rome first if needed).
		if harness.gs.cities[rome].population.size < 3 {
			City::add_population(&mut harness.gs, rome, 2, -1);
		}
		let pop_before = harness.gs.cities[rome].population.size;
		let removed = City::decrease_population(&mut harness.cx(), rome, 1, -1, false);
		let pop_after = harness.gs.cities[rome].population.size;

		// despawn_sea_and_air_units clears air units in Rome.
		let (rx, ry) = city_xy(&harness.gs, rome);
		let air = |gs: &GameState| {
			count_units_if(gs, |gs, u| {
				xy(gs, u) == (rx, ry) && class_of(gs, u) == UnitPrototype::AIR
			})
		};
		let air_before = air(&harness.gs);
		City::despawn_sea_and_air_units(&mut harness.cx(), rome, 2);
		let air_after = air(&harness.gs);

		let record = Record::new()
			.add("shields_clamped", shields_clamped)
			.add("shields_set", shields_set)
			.add("still_has_sold", still_has_sold)
			.add("gold_gain", gold_gain)
			.add("destroyed_b", destroyed_b)
			.add("pop_before", pop_before)
			.add("removed", removed)
			.add("pop_after", pop_after)
			.add("air_before", air_before)
			.add("air_after", air_after)
			.hex("rng", harness.game_rng());
		harness.check("city_losses_and_despawn", record);
	}
}

fn test_naval_enslavement(harness: &mut Harness) {
	const ELITE_NAVAL_VICTORY: u32 = 0x100;
	for s in [0u32, 0x10000] {
		harness.load_save("saves/rome_unit_actions.SAV");
		let gs = &*harness.gs;
		let privateer = find_unit_type_if(gs, |t| {
			t.name.view() == b"Privateer" && t.enslave_results_in != -1
		});
		let victim = find_unit_if(gs, |gs, u| {
			let (x, y) = xy(gs, u);
			gs.units[u].owner == 1
				&& class_of(gs, u) == UnitPrototype::SEA
				&& gs.tiles[tile_at(gs, x, y)].is_water()
		});
		harness.require(
			privateer >= 0 && victim.is_some(),
			"Standard rules include Privateers and Rome has a sea unit",
		);
		let victim = victim.unwrap();
		let result_type = scenario::unit_type(&harness.gs, privateer).enslave_results_in;
		const OWNER_ID: i32 = 5;
		harness.require(
			harness.gs.players[OWNER_ID as usize].flags & ELITE_NAVAL_VICTORY == 0,
			"America has yet to score an elite naval victory",
		);
		let mut winner = None;
		let (vx, vy) = xy(&harness.gs, victim);
		for dir in 1..=8 {
			let (x, y) = neighbor(&harness.gs, vx, vy, dir);
			let gs = &*harness.gs;
			if !gs.scenario.map.in_bounds(x, y) {
				continue;
			}
			let tile = &gs.tiles[tile_at(gs, x, y)];
			if !tile.is_water() || tile.stack_index != -1 {
				continue;
			}
			winner = spawn(harness, OWNER_ID, privateer, x, y, 3);
			break;
		}
		harness.require(winner.is_some(), "Privateer on a water tile");
		let winner = winner.unwrap();
		harness.gs.units[winner].experience = 3;
		let count = |gs: &GameState| {
			count_units_if(gs, |gs, u| {
				gs.units[u].owner == OWNER_ID && gs.units[u].r#type == result_type
			})
		};
		let before = count(&harness.gs);
		harness.set_game_rng(s);
		// The original scores an elite naval victory and checks one draw
		// against 33 for a Privateer's captured ship
		// (`civ3_game::combat::combat_credit`, unit_score_kill).
		Unit::score_kill(&mut harness.cx(), winner, victim, true);
		let record = Record::new()
			.add("new_units", count(&harness.gs) - before)
			.add(
				"elite_sea",
				harness.gs.players[OWNER_ID as usize].flags & ELITE_NAVAL_VICTORY != 0,
			)
			.hex("rng", harness.game_rng());
		harness.check_in(
			"unit_score_kill",
			"0x005bef00",
			if s == 0 {
				"naval_capture"
			} else {
				"naval_no_capture"
			},
			record,
		);
	}
}

fn test_leader_rolls(harness: &mut Harness) {
	// The original's draw (0x005bf59d) uses 16 or 32 without the
	// small wonder, and 12 or 24 with it. These seeds give different
	// outcomes on opposite sides of each threshold.
	let cases = [
		("advance_can_make_leader", true, false, 0x4043_a683u32),
		("defend_needs_better_roll", false, false, 0x4043_a683),
		("advance_without_epic_misses", true, false, 0xdbe3_a683),
		("advance_with_epic_hits", true, true, 0xdbe3_a683),
		("defend_without_epic_misses", false, false, 0x65e7_a683),
		("defend_with_epic_hits", false, true, 0x65e7_a683),
	];
	for (name, advances, heroic_epic, rng) in cases {
		harness.load_save("saves/rome_multiplayer.SAV");
		const SPAIN: i32 = 6;
		const AMERICA: i32 = 5;
		let madrid = find_city(&harness.gs, harness.gs.players[SPAIN as usize].capital);
		harness.require(
			madrid.is_some_and(|m| harness.gs.cities[m].name.view() == b"Madrid")
				&& harness.gs.game.human_players & ((1 << SPAIN) | (1 << AMERICA)) == 0,
			"The saved cities belong to two AI civilizations",
		);
		let madrid = madrid.unwrap();
		let warrior_type = find_unit_type_if(&harness.gs, |t| t.name.view() == b"Warrior");
		let rifleman_type = find_unit_type_if(&harness.gs, |t| t.name.view() == b"Rifleman");
		harness.require(
			warrior_type >= 0 && rifleman_type >= 0,
			"The fixture has the stock land units",
		);
		let approach = &harness.gs.tiles[tile_at(&harness.gs, 30, 54)];
		harness.require(
			!approach.is_water() && approach.stack_index == -1 && !approach.has_city(),
			"The tile outside Madrid is clear land",
		);
		// The debug creator at 0x004e6cb0 places both land units in
		// their combat positions. Both rivals remain computer players.
		let (mx, my) = city_xy(&harness.gs, madrid);
		let warrior = spawn(harness, SPAIN, warrior_type, mx, my, 0);
		let opponent = spawn(harness, AMERICA, rifleman_type, 30, 54, 0);
		harness.require(
			warrior.is_some_and(|w| harness.gs.units[w].status & Unit::MADE_LEADER == 0)
				&& opponent.is_some(),
			"The fighters are adjacent",
		);
		let (warrior, opponent) = (warrior.unwrap(), opponent.unwrap());
		Leader::declare_war(&mut harness.cx(), SPAIN, AMERICA, 0);
		let leader = harness.gs.scenario.rules.battle_created_unit;
		let counts = |gs: &GameState| {
			gs.players[SPAIN as usize]
				.unit_type_counts
				.as_ref()
				.unwrap()[leader as usize]
		};
		harness.require(
			leader >= 0 && counts(&harness.gs) == 0,
			"Spain has room for its first leader",
		);
		if heroic_epic {
			let gs = &*harness.gs;
			let mut epic = -1;
			for id in 0..gs.scenario.building_count {
				if scenario::building(gs, id).name.view() == b"Heroic Epic" {
					epic = id;
				}
			}
			harness.require(epic >= 0, "The stock Heroic Epic is available");
			// The City Form's B command (0x0041f6d0) adds a building
			// a scenario could place in the city before play.
			City::add_or_remove_improvement(&mut harness.cx(), madrid, epic, 1, 1);
		}
		let has_epic = Leader::count_wonders_with_small_flag(&harness.gs, SPAIN, 1, None) > 0;
		harness.require(
			has_epic == heroic_epic,
			"Only the cases with the Epic get its bonus",
		);
		harness.gs.units[warrior].experience = 3;
		harness.set_game_rng(rng);
		harness.set_crt_rng(SEED_A);
		Unit::score_kill(&mut harness.cx(), warrior, opponent, advances);
		let record = Record::new()
			.add("unit", harness.gs.units[warrior].id)
			.add("victim", harness.gs.units[opponent].id)
			.add("leaders", counts(&harness.gs))
			.add(
				"marked",
				harness.gs.units[warrior].status & Unit::MADE_LEADER != 0,
			)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(name, record);
	}
}

fn spawn_galley_near(h: &mut Harness, owner_id: i32, target: UnitRef) -> Option<UnitRef> {
	let (tx, ty) = xy(&h.gs, target);
	let ttype = h.gs.units[target].r#type;
	for direction in 1..=8 {
		let (x, y) = neighbor(&h.gs, tx, ty, direction);
		let gs = &*h.gs;
		if !gs.scenario.map.in_bounds(x, y) {
			continue;
		}
		let tile = &gs.tiles[tile_at(gs, x, y)];
		if !tile.is_water() || tile.stack_index != -1 {
			continue;
		}
		// The debug unit creator calls this spawn at 0x004e6cb0.
		return spawn(h, owner_id, ttype, x, y, 0);
	}
	None
}

#[derive(Clone, Copy, Default)]
struct Counts {
	ships: i32,
	flags: i32,
	aboard: i32,
}

fn test_naval_flag_capture(harness: &mut Harness) {
	for capture_any in [true, false] {
		harness.load_save("saves/middle_ages_flags.SAV");
		let gs = &*harness.gs;
		let victim = find_unit(gs, 183);
		let captive = find_unit(gs, 184);
		const WINNER_ID: u32 = 3;
		let ok = match (victim, captive) {
			(Some(v), Some(c)) => {
				let (vx, vy) = xy(gs, v);
				gs.units[c].container == gs.units[v].id
					&& gs.units[c].princess_race != -1
					&& gs.tiles[tile_at(gs, vx, vy)].is_water()
					&& gs.units[v].owner != WINNER_ID as i32
			}
			_ => false,
		};
		harness.require(ok, "The saved Galley carries a captured flag at sea");
		let (victim, captive) = (victim.unwrap(), captive.unwrap());
		harness.require(
			harness.gs.game.flags & 0x24000 != 0
				&& harness.gs.scenario.game_setup.capture_any_flag != 0,
			"The original Middle Ages game enables naval flag capture",
		);
		let victim_owner = harness.gs.units[victim].owner;
		Leader::declare_war(&mut harness.cx(), WINNER_ID as i32, victim_owner, 0);
		let ship_type = harness.gs.units[victim].r#type;
		let captive_type = harness.gs.units[captive].r#type;
		let captive_race = harness.gs.units[captive].princess_race;
		harness.require(
			scenario::unit_type(&harness.gs, ship_type).unit_class == UnitPrototype::SEA,
			"The Galley is a sea unit",
		);
		// PRTO reads the unit actions and enslavement result (0x005e54b0).
		// Give these Galleys a naval capture action, and vary the original
		// GAME option for capturing any flag (0x005e26e0).
		let at = ship_type as u32 as usize;
		let actions = RuleEdits::new(harness);
		let special = scenario::unit_type(&harness.gs, ship_type).actions
			[UnitPrototype::SPECIAL_ACTIONS as usize];
		actions.set(
			harness,
			move |gs| {
				&mut gs.scenario.unit_types.as_mut().unwrap()[at].actions
					[UnitPrototype::SPECIAL_ACTIONS as usize]
			},
			special | UnitPrototype::ENSLAVE_ACTION,
		);
		let result = RuleEdits::new(harness);
		result.set(
			harness,
			move |gs| &mut gs.scenario.unit_types.as_mut().unwrap()[at].enslave_results_in,
			ship_type,
		);
		let options = RuleEdits::new(harness);
		options.set(
			harness,
			|gs| &mut gs.scenario.game_setup.capture_any_flag,
			u8::from(capture_any),
		);

		let attacker = spawn_galley_near(harness, WINNER_ID as i32, victim);
		harness.require(
			attacker.is_some(),
			"The rival Galley can attack from adjacent water",
		);
		let attacker = attacker.unwrap();
		// A veteran ship can reach Elite through the original victory
		// promotion at 0x005bef00. Start from that experience level.
		harness.gs.units[attacker].experience = 3;
		let count = |gs: &GameState| {
			let mut totals = Counts::default();
			for id in 0..=gs.unit_list.last {
				let Some(unit) = find_unit(gs, id) else {
					continue;
				};
				let unit_data = &gs.units[unit];
				if unit_data.owner != WINNER_ID as i32 {
					continue;
				}
				if unit_data.r#type == ship_type {
					totals.ships += 1;
				}
				if unit_data.r#type != captive_type || unit_data.princess_race != captive_race {
					continue;
				}
				totals.flags += 1;
				if let Some(carrier) = find_unit(gs, unit_data.container)
					&& gs.units[carrier].owner == WINNER_ID as i32
					&& gs.units[carrier].r#type == ship_type
				{
					totals.aboard += 1;
				}
			}
			totals
		};
		let before = count(&harness.gs);
		harness.set_game_rng(0x10000);
		harness.set_crt_rng(SEED_A);
		// 0x005bef00 awards the ship and its flag before considering the
		// ordinary capture roll. This seed misses the ordinary roll.
		Unit::score_kill(&mut harness.cx(), attacker, victim, true);
		let after = count(&harness.gs);
		let record = Record::new()
			.add("victim", harness.gs.units[victim].id)
			.add("flag", harness.gs.units[captive].id)
			.add("winner_owner", WINNER_ID)
			.add("new_ships", after.ships - before.ships)
			.add("new_flags", after.flags - before.flags)
			.add("aboard", after.aboard - before.aboard)
			.hex("rng", harness.game_rng())
			.hex("crt_rng", harness.crt_rng());
		harness.check(
			if capture_any {
				"captures_ship_and_carried_flag"
			} else {
				"ordinary_naval_capture_misses"
			},
			record,
		);
		options.restore(harness);
		result.restore(harness);
		actions.restore(harness);
	}
}

fn test_return_flag_from_sunk_transport(harness: &mut Harness) {
	harness.load_save("saves/middle_ages_flags.SAV");
	let gs = &*harness.gs;
	let galley = find_unit(gs, 183);
	let carrier = find_unit(gs, 184);
	let ok = match (galley, carrier) {
		(Some(g), Some(c)) => {
			let (gx, gy) = xy(gs, g);
			gs.units[c].container == gs.units[g].id
				&& gs.units[c].princess_race != -1
				&& gs.tiles[tile_at(gs, gx, gy)].is_water()
				&& gs.scenario.game_setup.capture_any_flag != 0
		}
		_ => false,
	};
	harness.require(ok, "The saved Galley carries a relic bearer at sea");
	let (galley, carrier) = (galley.unwrap(), carrier.unwrap());
	let flag_type = i32::from(harness.gs.units[carrier].princess_type);
	let race = harness.gs.units[carrier].princess_race;
	let flag_owner =
		i32::from(scenario::civilization(&harness.gs, i32::from(race)).player(&harness.gs) as i8);
	harness.require(
		flag_owner > 0,
		"The relic belongs to an active civilization",
	);
	let capital = find_city(&harness.gs, harness.gs.players[flag_owner as usize].capital);
	harness.require(
		capital.is_some(),
		"The relic's civilization has its capital",
	);
	let capital = capital.unwrap();
	let (cx, cy) = city_xy(&harness.gs, capital);
	let count_home_flags = |gs: &GameState| {
		count_units_if(gs, |gs, f| {
			gs.units[f].owner == flag_owner
				&& gs.units[f].r#type == flag_type
				&& xy(gs, f) == (cx, cy)
		})
	};

	let franks = harness.gs.players[3].id;
	let gowner = harness.gs.units[galley].owner;
	harness.require(
		gowner != franks,
		"The Frankish ship can attack the German transport",
	);
	Leader::declare_war(&mut harness.cx(), 3, gowner, 0);
	harness.require(
		harness.gs.players[3].at_war[gowner as usize] != 0,
		"The original declaration puts the ships at war",
	);
	let attacker = spawn_galley_near(harness, 3, galley);
	harness.require(
		attacker.is_some(),
		"A Frankish Galley can approach over clear water",
	);
	let attacker = attacker.unwrap();
	let (ax, ay) = xy(&harness.gs, attacker);
	let (gx, gy) = xy(&harness.gs, galley);
	let direction = neighbor_dir(&harness.gs, ax, ay, gx, gy);
	harness.require(direction > 0 && direction <= 8, "The Galleys are adjacent");

	// With the GAME option to capture any flag off (0x005e26e0),
	// the passenger's death at sea returns the flag through 0x005bbdb7.
	let options = RuleEdits::new(harness);
	options.set(
		harness,
		|gs| &mut gs.scenario.game_setup.capture_any_flag,
		0,
	);
	// Earlier combat can leave a transport at its last hit point.
	harness.gs.units[galley].damage = Unit::max_hit_points(&harness.gs, galley) - 1;
	// PRTO permits a custom ship attack (0x005e54b0). High attack
	// against normal defence makes the sinking reproducible.
	let stats = RuleEdits::new(harness);
	let at = harness.gs.units[attacker].r#type as u32 as usize;
	stats.set(
		harness,
		move |gs| &mut gs.scenario.unit_types.as_mut().unwrap()[at].attack,
		99,
	);
	disable_animations(harness);
	harness.set_game_rng(1);
	harness.set_crt_rng(SEED_A);
	let initial = count_home_flags(&harness.gs);
	let won = BattleManager::attack(&mut harness.cx(), attacker, direction, None);
	let name = String::from_utf8_lossy(harness.gs.cities[capital].name.view()).into_owned();
	let record = Record::new()
		.add("won", won)
		.add("transport_lost", find_unit(&harness.gs, 183).is_none())
		.add("carrier_lost", find_unit(&harness.gs, 184).is_none())
		.add("flag_owner", flag_owner)
		.add("capital", name)
		.add("returned", count_home_flags(&harness.gs) - initial)
		.hex("rng", harness.game_rng())
		.hex("crt_rng", harness.crt_rng());
	harness.check("flag_returned_from_sunken_transport", record);
	stats.restore(harness);
	options.restore(harness);
}

pub const TESTS: &[TestEntry] = &[
	rule_test!("combat", "unit_score_kill", "0x005bef00", test_leader_rolls),
	rule_test!(
		"combat",
		"player_spawn_at_capital",
		"0x0056afb0",
		test_return_flag_from_sunk_transport
	),
	rule_test!(
		"combat",
		"unit_score_kill",
		"0x005bef00",
		test_naval_flag_capture
	),
	rule_test!(
		"combat",
		"fighter_fight",
		"0x004a53a0",
		test_army_attacker_switch
	),
	rule_test!(
		"combat",
		"unit_score_kill_privateer",
		"0x005bef00",
		test_naval_enslavement
	),
	rule_test!(
		"combat",
		"fighter_prefer_comparators",
		"0x004a11f0",
		test_prefer_comparators
	),
	rule_test!(
		"combat",
		"fighter_defender_selection",
		"0x004a1590",
		test_defender_selection
	),
	rule_test!(
		"combat",
		"fighter_defensive_bombarder",
		"0x004a1ae0",
		test_defensive_bombard
	),
	rule_test!(
		"combat",
		"fighter_begin_and_opponent",
		"0x004a47c0",
		test_begin_and_opponent
	),
	rule_test!(
		"combat",
		"unit_army_fighter",
		"0x005bce60",
		test_army_fighter
	),
	rule_test!("combat", "unit_retreat", "0x005bfb60", test_unit_retreat),
	rule_test!("combat", "unit_score_kill", "0x005bef00", test_score_kill),
	rule_test!(
		"combat",
		"fighter_fight",
		"0x004a53a0",
		test_fight_and_after_win
	),
	rule_test!(
		"combat",
		"fighter_eval_tile_vulnerability",
		"0x004a7280",
		test_eval_tile_vulnerability
	),
	rule_test!(
		"combat",
		"fighter_bombardment",
		"0x004a2460",
		test_bombardment
	),
	rule_test!(
		"combat",
		"fighter_air_combat",
		"0x004a4520",
		test_air_combat_and_missions
	),
	rule_test!("combat", "unit_nuke", "0x005b3d10", test_nuclear),
	rule_test!(
		"combat",
		"fighter_apply_zone_of_control",
		"0x004a76b0",
		test_zone_of_control
	),
	rule_test!(
		"combat",
		"city_capture_and_raze",
		"0x00563410",
		test_city_capture_and_raze
	),
];
