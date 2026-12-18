//! Faction upkeep covers the barbarians' new units at their camps,
//! and for the others the end of a golden age, the AI's weights, contacts,
//! the treasury's interest, deals and maintenance, research, government,
//! culture, war weariness, rates, the palace and the warning of a low
//! treasury.
//!
//! Locals whose addresses the original passes (the direction toward the
//! sea, neighbor_offset's offsets, and the popup of the palace's upgrade it
//! constructs on its stack) are locals here. Its exception frames, whose
//! handlers only unwinding runs, are left out. The treasury is two fields
//! whose sum is the gold, split anew at each change by timeGetTime: the
//! original calls it at each split, and so does this.

use civ3_base::x86::{bit, checked_div, checked_rem};

use crate::audio_policy::play_civ_sound;
use crate::biq::building::Building;
use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::city::city_queries::continent_tiles;
use crate::interface::{NoticeAction, Popup, PopupEnd, PopupKind};
use crate::map::map::neighbor_offset;
use crate::map::{Civ3World, TileRef};
use crate::net::multiplayer::{TURNLESS, is_multiplayer};
use crate::palace::Palace;
use crate::player::Leader;
use crate::player::player_queries::{array_at, array_at_mut, cities_of};
use crate::state::{Cx, GameState, game, map, scenario};

const STR_PALACE_VIEW_UPGRADE: &[u8] = b"PALACE_VIEW_UPGRADE";
const STR_SUMMARY_END_GOLDEN_AGE: &[u8] = b"SUMMARY_END_GOLDEN_AGE";
const STR_SUMMARY_LOW_TREASURY: &[u8] = b"SUMMARY_LOW_TREASURY";

const NONE: u32 = 0xFFFF_FFFF;
// The popup's flags of the palace's upgrade [guess: no cancel].
const POPUP_FLAGS_PALACE: u32 = 0x40;
// The sound of the palace's upgrade.
const SOUND_PALACE: u32 = 0x10;
// The kind of war weariness under which a government falls to anarchy
// (GovernmentType::war_weariness), above the weariness it does at.
const WAR_WEARINESS_REVOLTS: i32 = 2;
const REVOLT_WEARINESS: i32 = 0x5a;
// The wonders' interest on the treasury: one in 20 of the gold for each, at
// most 50.
const INTEREST_DIVISOR: i32 = 20;
const INTEREST_CAP: i32 = 50;
// A sea larger than this is no lake.
const LAKE_TILES: i32 = 20;
// Below this the screen's player hears of a falling treasury.
const LOW_TREASURY: i32 = 10;

fn players_in_game(gs: &GameState) -> i32 {
	gs.game.active_players.count_ones() as i32
}

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// What its units of a class number, as a word. A player without the array
/// has none.
fn units_of_class(gs: &GameState, player: i32, unit_class: i32) -> i16 {
	let mut sum = 0i32;
	for unit_type in 0..gs.scenario.unit_type_count {
		if scenario::unit_type(gs, unit_type).unit_class == unit_class {
			let n = array_at(
				gs.players[player as usize].unit_type_counts.as_deref(),
				unit_type,
			)
			.unwrap_or(0);
			sum += i32::from(n);
		}
	}
	sum as i16
}

/// Its cities' fields, summed.
fn sum_cities(gs: &GameState, id: i32, field: impl Fn(&City) -> i32) -> i32 {
	cities_of(gs, id).map(|city| field(&gs.cities[city])).sum()
}

/// The tile at a camp's index, as the original inlines tile_at's.
fn camp_tile(gs: &GameState, y: i32, half_x: i32) -> TileRef {
	let map = &gs.scenario.map;
	map.tile(gs, ((map.width >> 1) * y + half_x) & 0xFFFF)
}

/// A barbarian unit of the type at (x, y), of the camp's tribe, made a
/// conscript.
fn spawn(cx: &mut Cx<'_>, player: i32, r#type: i32, x: i32, y: i32, camp: TileRef) {
	let tribe = cx.gs.tiles[camp].barbarian_camp_id() as i16;
	let unit = Leader::spawn_unit(
		cx,
		player,
		r#type,
		x,
		y,
		i32::from(tribe),
		NONE as i32,
		0,
		0,
		NONE as i32,
	);
	if let Some(unit) = unit {
		cx.gs.units[unit].experience = 0;
	}
}

/// The barbarians' turn: at each camp, while they have fewer land units
/// than the activity allows, a land unit at one draw in 8, and late in the
/// game a sea unit beside it on a sea that is no lake; a new camp where
/// there are fewer camps than other players.
fn barbarians(cx: &mut Cx<'_>, player: i32) {
	if cx.gs.scenario.map.world.barbarian_activity <= 0 {
		return;
	}
	if cx.gs.game.city_count < players_in_game(cx.gs) * 2 - 2 {
		return;
	}
	let late = cx.gs.game.city_count > players_in_game(cx.gs) * 4 - 4;
	let mut camps = 0;
	for i in 0..i32::from(cx.gs.scenario.map.tile_count) {
		let half = cx.gs.scenario.map.width >> 1;
		let y = checked_div(i & 0xFFFF, half, "Leader::faction_upkeep");
		let x = (y & 1) + checked_rem(i & 0xFFFF, half, "Leader::faction_upkeep") * 2;
		let half_x = (x & 0xFFFF) >> 1;
		if !cx.gs.tiles[camp_tile(cx.gs, y, half_x)].has_barbarian_camp(0) {
			continue;
		}
		camps += 1;
		let activity = cx.gs.scenario.map.world.barbarian_activity;
		if i32::from(units_of_class(cx.gs, player, UnitPrototype::LAND))
			< (players_in_game(cx.gs) - 1) * activity * 2
			&& cx.gs.game.random.draw(8) == 0
		{
			let rules = &cx.gs.scenario.rules;
			let r#type = if late {
				rules.advanced_barbarian
			} else {
				rules.basic_barbarian
			};
			let camp = camp_tile(cx.gs, y, half_x);
			spawn(cx, player, r#type, x & 0xFFFF, y & 0xFFFF, camp);
		}
		if !late {
			continue;
		}
		let sea = i32::from(units_of_class(cx.gs, player, UnitPrototype::SEA));
		if sea >= ((players_in_game(cx.gs) - 1) * cx.gs.scenario.map.world.barbarian_activity) / 2
			|| cx.gs.game.random.draw(8) != 0
		{
			continue;
		}
		let (camp_x, camp_y) = (x & 0xFFFF, y & 0xFFFF);
		let mut direction = 0;
		let id = id_of(cx.gs, player);
		if !Civ3World::sea_direction(cx.gs, camp_x, camp_y, id, Some(&mut direction), None)
			|| direction == 0
		{
			continue;
		}
		let (dx, dy) = neighbor_offset(direction);
		let nx = cx.gs.scenario.map.wrap_x(camp_x + dx);
		let ny = cx.gs.scenario.map.wrap_y(camp_y + dy);
		let landmass = cx.gs.tiles[map::tile_at(cx.gs, nx, ny)].continent();
		if continent_tiles(cx.gs, i32::from(landmass)) <= LAKE_TILES {
			continue;
		}
		let camp = camp_tile(cx.gs, y, half_x);
		let r#type = cx.gs.scenario.rules.barbarian_sea_unit;
		spawn(cx, player, r#type, nx, ny, camp);
	}
	if camps < players_in_game(cx.gs) - 1 {
		Leader::place_barbarian_camp(cx, player);
	}
}

/// The improvements' maintenance, from the treasury; one it cannot pay
/// sells an improvement of a city at difficulties above the first.
fn check_maintenance(cx: &mut Cx<'_>, player: i32) {
	let gov = cx.gs.players[player as usize].government;
	let cost = Leader::city_maintenance_cost(cx.gs, player, gov);
	let leader = &mut cx.gs.players[player as usize];
	if cost <= leader.treasury() {
		leader.set_treasury(leader.treasury() - cost);
		return;
	}
	leader.set_treasury(0);
	if leader.difficulty >= 1 {
		Leader::destroy_random_improvement(cx, player);
	}
}

/// The palace's upgrade that the screen's player chooses, on its stack's
/// popup, and the palace's view unless it is cancelled.
fn palace_popup(cx: &mut Cx<'_>, palace: i32) {
	play_civ_sound(cx, SOUND_PALACE);
	cx.gs.palaces[palace as usize].upgrade();
	let mut popup = Popup::new(cx, PopupKind::Own);
	popup.base_text(cx, STR_PALACE_VIEW_UPGRADE, POPUP_FLAGS_PALACE);
	if popup.show(cx) == 0 {
		cx.ui.palace_view(cx.gs, cx.es, palace);
	}
	cx.ui.redraw_map();
	popup.end(cx, PopupEnd::Destruct);
	popup.release(cx);
}

/// Whether next turn's gold, as the treasury's forecast has it, falls below
/// what it has by more than it has, and below 10.
fn treasury_falls(gs: &mut GameState, player: i32) -> bool {
	let id = id_of(gs, player);
	let commerce = sum_cities(gs, id, |c| {
		c.yields[City::COMMERCE_NET as usize] + c.yields[City::CORRUPTION as usize]
	});
	let paid_to_it: i32 = (1..Leader::COUNT as i32)
		.filter(|&q| crate::player::player::in_game(gs, q))
		.map(|q| gs.players[q as usize].gold_per_turn_paid[id as usize])
		.sum();
	let mut income = Leader::gold_from_tax_collectors(gs, player) + paid_to_it;
	income += commerce;
	let wonders =
		Leader::count_wonders_with_small_flag(gs, player, Building::TREASURY_INTEREST, None);
	let treasury = gs.players[player as usize].treasury();
	income += ((wonders * treasury) / INTEREST_DIVISOR).min(INTEREST_CAP);
	let science = sum_cities(gs, id, |c| c.yields[City::SCIENCE as usize]);
	let luxury = sum_cities(gs, id, |c| c.yields[City::LUXURY as usize]);
	let spent = Leader::total_corruption(gs, player) + luxury + science;
	let g = gs.players[player as usize].government;
	let units = Leader::unit_support_cost(gs, player, g);
	let upkeep = units + Leader::city_maintenance_cost(gs, player, g);
	let paid = Leader::payment_to_other_civs(gs, player);
	let net = income - upkeep - spent - paid;
	net < 0 && gs.players[player as usize].treasury() + net < LOW_TREASURY
}

impl Leader {
	/// Its production phase (C3X's Leader_do_production_phase): the
	/// barbarians' new units, or the treasury, maintenance, government and
	/// palace of a turn. A deal's gold a turn from another player
	/// (gold_per_turn_paid by the payer) is at most the payer's treasury in a
	/// network game where a person plays the payer, and the gold it pays at
	/// most its own where a person plays it. At one draw in 4 its units'
	/// maintenance is paid before its improvements', else after.
	pub fn faction_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		if id_of(cx.gs, player) == 0 {
			barbarians(cx, player);
			return;
		}
		if cx.gs.players[player_index].golden_age_end == cx.gs.game.turn {
			let id = id_of(cx.gs, player);
			let mut i = 0;
			while i <= cx.gs.city_list.last {
				if let Some(city) = cx.gs.city_list.object(i)
					&& i32::from(cx.gs.cities[city].owner) == id
				{
					City::city_yield(cx.gs, city);
				}
				i += 1;
			}
			if id_of(cx.gs, player) == cx.ui.screen_player() {
				cx.ui
					.notice(cx.gs, cx.es, STR_SUMMARY_END_GOLDEN_AGE, NoticeAction::None);
			}
		}
		if game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			for unit_type in 0..cx.gs.scenario.unit_type_count {
				if let Some(w) = array_at_mut(
					cx.gs.players[player_index].unit_weights.as_deref_mut(),
					unit_type,
				) {
					*w -= w.signum();
				}
			}
			for building_id in 0..cx.gs.scenario.building_count {
				if let Some(w) = array_at_mut(
					cx.gs.players[player_index]
						.improvement_weights
						.as_deref_mut(),
					building_id,
				) && *w > 0
				{
					*w -= 1;
				}
			}
		}
		for other in 1..Leader::COUNT as i32 {
			if other != id_of(cx.gs, player)
				&& cx.gs.game.active_players & bit(cx.gs.players[other as usize].id) != 0
				&& cx.gs.players[player_index].contact[other as usize] & Leader::HAS_CONTACT == 0
			{
				Leader::check_met(cx, player, other);
			}
		}
		if !game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			Leader::ai_rate_upkeep(cx.gs, player);
		}

		// The wonders' interest, then the deals' gold.
		let wonders =
			Leader::count_wonders_with_small_flag(cx.gs, player, Building::TREASURY_INTEREST, None);
		let leader = &mut cx.gs.players[player_index];
		let had = leader.treasury();
		leader.set_treasury(had + ((wonders * had) / INTEREST_DIVISOR).min(INTEREST_CAP));
		for other in 1..Leader::COUNT as usize {
			let id = id_of(cx.gs, player);
			if other as i32 == id || cx.gs.game.active_players & bit(cx.gs.players[other].id) == 0 {
				continue;
			}
			let mut v = cx.gs.players[other].gold_per_turn_paid[id as usize];
			if is_multiplayer(cx.gs) && game::player_is_human(cx.gs, cx.gs.players[other].id) {
				v = v.min(cx.gs.players[other].treasury());
			}
			let leader = &mut cx.gs.players[player_index];
			leader.set_treasury(leader.treasury() + v);
		}
		Leader::city_gold_and_science(cx.gs, player);
		for other in 1..Leader::COUNT as usize {
			let id = id_of(cx.gs, player);
			if other as i32 == id || cx.gs.game.active_players & bit(cx.gs.players[other].id) == 0 {
				continue;
			}
			let mut v = cx.gs.players[player_index].gold_per_turn_paid[other];
			if is_multiplayer(cx.gs) && game::player_is_human(cx.gs, id) {
				v = v.min(cx.gs.players[id as usize].treasury());
			}
			let leader = &mut cx.gs.players[player_index];
			leader.set_treasury(leader.treasury() - v);
		}
		if cx.gs.game.random.draw(4) == 0 {
			Leader::check_support(cx, player);
			check_maintenance(cx, player);
		} else {
			check_maintenance(cx, player);
			Leader::check_support(cx, player);
		}

		Leader::tech_upkeep(cx, player);
		if !(is_multiplayer(cx.gs) && cx.ui.game_type() == TURNLESS) {
			Leader::city_upkeep(cx, player);
		}
		Leader::government_upkeep(cx, player);
		crate::player::Culture::culture_upkeep(cx.gs, player);
		Leader::diplomacy_upkeep(cx, player);
		Leader::espionage_upkeep(cx, player);
		if !game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			Leader::ai_espionage_upkeep(cx, player);
		}
		if !game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			Leader::ai_revolution_upkeep(cx, player);
			Leader::ai_mobilization_upkeep(cx.gs, player);
		}
		Leader::rate_upkeep(cx.gs, player);
		let palace = id_of(cx.gs, player);
		Palace::check_for_upgrades(cx.gs, palace, palace);
		if Palace::can_upgrade(cx, palace)
			&& id_of(cx.gs, player) == cx.ui.screen_player()
			&& !is_multiplayer(cx.gs)
			&& cx.gs.scenario.game_setup.is_scenario == 0
		{
			palace_popup(cx, palace);
		}
		if id_of(cx.gs, player) == cx.ui.screen_player() && treasury_falls(cx.gs, player) {
			cx.ui
				.notice(cx.gs, cx.es, STR_SUMMARY_LOW_TREASURY, NoticeAction::None);
		}
	}

	fn government_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		let government = cx.gs.players[player_index].government;
		if government == cx.gs.scenario.transition_government {
			let leader = &mut cx.gs.players[player_index];
			if leader.anarchy_turns > 0 {
				leader.anarchy_turns -= 1;
			}
			if leader.anarchy_turns == 0 {
				Leader::transition_government_type(cx, player);
			}
		} else if scenario::government(cx.gs, government).war_weariness == WAR_WEARINESS_REVOLTS
			&& Leader::average_at_war_counter(cx.gs, player) > REVOLT_WEARINESS
		{
			Leader::revolution(cx, player);
		}
	}

	fn espionage_upkeep(cx: &mut Cx<'_>, player: i32) {
		let player_index = player as usize;
		for other in 1..Leader::COUNT as usize {
			if cx.gs.game.active_players & bit(cx.gs.players[other].id) == 0 {
				continue;
			}
			let leader = &mut cx.gs.players[player_index];
			if leader.contact[other] & Leader::HAS_CONTACT == 0 {
				continue;
			}
			leader.contact[other] &= !Leader::MILITARY_MAP;
			if leader.spy_planting_failed[other] != 0 && cx.gs.game.random.draw(3) == 0 {
				cx.gs.players[player_index].spy_planting_failed[other] = 0;
			}
		}
	}
}
