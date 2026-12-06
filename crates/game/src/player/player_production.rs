//! A player's production phase: the barbarians' new units at their camps,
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

use civ3_base::string;
use civ3_base::x86::{bit, checked_div, checked_rem};

use crate::audio_policy::play_sound_effect;
use crate::biq::building::Building;
use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::city::city_queries::continent_tiles;
use crate::interface::{NoticeAction, Popup, PopupEnd, PopupKind};
use crate::map::map::neighbor_offset;
use crate::map::{Map, TileRef};
use crate::net::multiplayer::is_multiplayer;
use crate::palace::Palace;
use crate::player::Player;
use crate::player::player_queries::{array_at, array_at_mut};
use crate::state::{Cx, GameState, find_city, game, map, scenario};

string!(str_palace_view_upgrade = b"PALACE_VIEW_UPGRADE");
string!(str_summary_end_golden_age = b"SUMMARY_END_GOLDEN_AGE");
string!(str_summary_low_treasury = b"SUMMARY_LOW_TREASURY");

const none: u32 = 0xFFFF_FFFF;
// The popup's flags of the palace's upgrade [guess: no cancel].
const popup_flags_palace: u32 = 0x40;
// The sound of the palace's upgrade.
const sound_palace: u32 = 0x10;
// The kind of war weariness under which a government falls to anarchy
// (Government::war_weariness), above the weariness it does at.
const war_weariness_revolts: i32 = 2;
const revolt_weariness: i32 = 0x5a;
// The game type at which the network game's turn skips the cities' and
// units' upkeep [guess].
const game_type_2: i32 = 2;
// The wonders' interest on the treasury: one in 20 of the gold for each, at
// most 50.
const interest_divisor: i32 = 20;
const interest_cap: i32 = 50;
// A sea larger than this is no lake.
const lake_tiles: i32 = 20;
// Below this the screen's player hears of a falling treasury.
const low_treasury: i32 = 10;

fn players_in_game(gs: &GameState) -> i32 {
	gs.game.player_bits.count_ones() as i32
}

fn id_of(gs: &GameState, player: i32) -> i32 {
	gs.players[player as usize].id
}

/// What its units of a class number, as a word. A player without the array
/// has none.
fn units_of_class(gs: &GameState, player: i32, unit_class: i32) -> i16 {
	let mut sum = 0i32;
	for t in 0..gs.scenario.unit_type_count {
		if scenario::unit_type(gs, t).unit_class == unit_class {
			let n = array_at(&gs.players[player as usize].unit_type_counts, t).unwrap_or(0);
			sum += i32::from(n);
		}
	}
	sum as i16
}

/// Its cities' fields, summed.
fn sum_cities(gs: &GameState, id: i32, field: impl Fn(&City) -> i32) -> i32 {
	let mut sum = 0;
	let mut i = 0;
	while i <= gs.city_list.last {
		if let Some(city) = find_city(gs, i)
			&& i32::from(gs.cities[city].owner) == id
		{
			sum += field(&gs.cities[city]);
		}
		i += 1;
	}
	sum
}

/// The tile at a camp's index, as the original inlines tile_at's.
fn camp_tile(gs: &GameState, y: i32, half_x: u32) -> TileRef {
	let map = &gs.scenario.map;
	let index = (((map.width >> 1) as u32)
		.wrapping_mul(y as u32)
		.wrapping_add(half_x)
		& 0xFFFF) as i32;
	map.tile(gs, index)
}

/// A barbarian unit of the type at (x, y), of the camp's tribe, made a
/// conscript.
fn spawn(cx: &mut Cx<'_>, player: i32, r#type: i32, x: i32, y: i32, camp: TileRef) {
	let tribe = cx.gs.tiles[camp].get_barbarian_tribe() as i16;
	let u = Player::spawn_unit(
		cx,
		player,
		r#type,
		x,
		y,
		i32::from(tribe),
		none as i32,
		0,
		0,
		none as i32,
	);
	if let Some(u) = u {
		cx.gs.units[u].experience = 0;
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
	let mut i = 0;
	while i < i32::from(cx.gs.scenario.map.tile_count) {
		let half = cx.gs.scenario.map.width >> 1;
		let y = checked_div(i & 0xFFFF, half, "Player::do_production_phase");
		let x = (y & 1) + checked_rem(i & 0xFFFF, half, "Player::do_production_phase") * 2;
		i += 1;
		let half_x = (x as u32 & 0xFFFF) >> 1;
		if cx.gs.tiles[camp_tile(cx.gs, y, half_x)].has_camp(0) == 0 {
			continue;
		}
		camps += 1;
		let activity = cx.gs.scenario.map.world.barbarian_activity;
		if i32::from(units_of_class(cx.gs, player, UnitType::land))
			< (players_in_game(cx.gs) - 1) * activity * 2
			&& (cx.gs.game.random.draw(8) & 0xFFFF) == 0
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
		let sea = i32::from(units_of_class(cx.gs, player, UnitType::sea));
		if sea >= ((players_in_game(cx.gs) - 1) * cx.gs.scenario.map.world.barbarian_activity) / 2
			|| (cx.gs.game.random.draw(8) & 0xFFFF) != 0
		{
			continue;
		}
		let (camp_x, camp_y) = (x & 0xFFFF, y & 0xFFFF);
		let mut direction = 0;
		let id = id_of(cx.gs, player);
		if !Map::sea_direction(cx.gs, camp_x, camp_y, id, Some(&mut direction), None)
			|| direction == 0
		{
			continue;
		}
		let (mut dx, mut dy) = (0, 0);
		neighbor_offset(direction, &mut dx, &mut dy);
		let nx = cx.gs.scenario.map.wrap_x(camp_x + dx);
		let ny = cx.gs.scenario.map.wrap_y(camp_y + dy);
		let landmass = cx.gs.tiles[map::tile_at(cx.gs, nx, ny)].get_landmass();
		if continent_tiles(cx.gs, i32::from(landmass)) <= lake_tiles {
			continue;
		}
		let camp = camp_tile(cx.gs, y, half_x);
		let r#type = cx.gs.scenario.rules.barbarian_sea_unit;
		spawn(cx, player, r#type, nx, ny, camp);
	}
	if camps < players_in_game(cx.gs) - 1 {
		Player::place_barbarian_camp(cx, player);
	}
}

/// The improvements' maintenance, from the treasury; one it cannot pay
/// sells an improvement of a city at difficulties above the first.
fn pay_improvements(cx: &mut Cx<'_>, player: i32) {
	let gov = cx.gs.players[player as usize].government;
	let cost = Player::improvements_maintenance(cx.gs, player, gov);
	let p = &mut cx.gs.players[player as usize];
	if cost <= p.treasury() {
		p.set_treasury(p.treasury() - cost);
		return;
	}
	p.set_treasury(0);
	if p.difficulty >= 1 {
		Player::sell_improvement(cx, player);
	}
}

/// The palace's upgrade that the screen's player chooses, on its stack's
/// popup, and the palace's view unless it is cancelled.
fn palace_popup(cx: &mut Cx<'_>, palace: i32) {
	play_sound_effect(cx, sound_palace);
	cx.gs.palaces[palace as usize].upgrade();
	let mut popup = Popup::new(cx, PopupKind::own);
	popup.base_text(cx, str_palace_view_upgrade.get(), popup_flags_palace);
	if popup.show(cx) as u32 == 0 {
		cx.ui.palace_view(cx.gs, cx.es, palace);
	}
	cx.ui.redraw_map();
	popup.end(cx, PopupEnd::destruct);
	popup.release(cx);
}

/// Whether next turn's gold, as the treasury's forecast has it, falls below
/// what it has by more than it has, and below 10.
fn treasury_falls(gs: &mut GameState, player: i32) -> bool {
	let id = id_of(gs, player);
	let commerce = sum_cities(gs, id, |c| {
		c.yields[City::commerce_net as usize] + c.yields[City::corruption as usize]
	});
	let mut paid_to_it = 0;
	for q in 1..Player::count as i32 {
		if crate::player::player::in_game(gs, q) {
			paid_to_it += gs.players[q as usize].unknown_e30[id as usize];
		}
	}
	let mut income = Player::cities_gold(gs, player) + paid_to_it;
	income += commerce;
	let wonders =
		Player::count_wonders_with_small_flag(gs, player, Building::treasury_interest, None);
	let treasury = gs.players[player as usize].treasury();
	income += ((wonders * treasury) / interest_divisor).min(interest_cap);
	let science = sum_cities(gs, id, |c| c.yields[City::science as usize]);
	let luxury = sum_cities(gs, id, |c| c.yields[City::luxury as usize]);
	let mut spent = Player::cities_corruption(gs, player);
	spent = spent + luxury + science;
	let g = gs.players[player as usize].government;
	let units = Player::units_maintenance(gs, player, g);
	let upkeep = units + Player::improvements_maintenance(gs, player, g);
	let paid = Player::gold_paid(gs, player);
	let net = income - upkeep - spent - paid;
	net < 0 && gs.players[player as usize].treasury() + net < low_treasury
}

impl Player {
	/// Its production phase (C3X's Leader_do_production_phase): the
	/// barbarians' new units, or the treasury, maintenance, government and
	/// palace of a turn. A deal's gold a turn from another player
	/// (unknown_e30 by the payer) is at most the payer's treasury in a
	/// network game where a person plays the payer, and the gold it pays at
	/// most its own where a person plays it. At one draw in 4 its units'
	/// maintenance is paid before its improvements', else after.
	pub fn do_production_phase(cx: &mut Cx<'_>, player: i32) {
		let pl = player as usize;
		if id_of(cx.gs, player) == 0 {
			barbarians(cx, player);
			return;
		}
		if cx.gs.players[pl].golden_age_end == cx.gs.game.turn {
			let id = id_of(cx.gs, player);
			let mut i = 0;
			while i <= cx.gs.city_list.last {
				if let Some(city) = cx.gs.city_list.object(i)
					&& i32::from(cx.gs.cities[city].owner) == id
				{
					City::recompute_yields_and_happiness(cx.gs, city);
				}
				i += 1;
			}
			if id_of(cx.gs, player) == cx.ui.screen_player() {
				cx.ui.notice(
					cx.gs,
					cx.es,
					str_summary_end_golden_age.get(),
					NoticeAction::none,
				);
			}
		}
		if game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			for t in 0..cx.gs.scenario.unit_type_count {
				if let Some(w) = array_at_mut(&mut cx.gs.players[pl].unit_weights, t) {
					if *w > 0 {
						*w -= 1;
					} else if *w < 0 {
						*w += 1;
					}
				}
			}
			for b in 0..cx.gs.scenario.building_count {
				if let Some(w) = array_at_mut(&mut cx.gs.players[pl].improvement_weights, b)
					&& *w > 0
				{
					*w -= 1;
				}
			}
		}
		for q in 1..Player::count as i32 {
			if q != id_of(cx.gs, player)
				&& cx.gs.game.player_bits & bit(cx.gs.players[q as usize].id) != 0
				&& cx.gs.players[pl].contact[q as usize] & Player::has_contact == 0
			{
				Player::check_contact(cx, player, q);
			}
		}
		if !game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			Player::balance_rates(cx.gs, player);
		}

		// The wonders' interest, then the deals' gold.
		let wonders =
			Player::count_wonders_with_small_flag(cx.gs, player, Building::treasury_interest, None);
		let p = &mut cx.gs.players[pl];
		let had = p.treasury();
		p.set_treasury(had + ((wonders * had) / interest_divisor).min(interest_cap));
		for q in 1..Player::count as usize {
			let id = id_of(cx.gs, player);
			if q as i32 == id || cx.gs.game.player_bits & bit(cx.gs.players[q].id) == 0 {
				continue;
			}
			let owed = cx.gs.players[q].unknown_e30[id as usize];
			let mut v = owed;
			if is_multiplayer(cx.gs) && game::player_is_human(cx.gs, cx.gs.players[q].id) {
				let has = cx.gs.players[q].treasury();
				if has < owed {
					v = has;
				}
			}
			let p = &mut cx.gs.players[pl];
			p.set_treasury(p.treasury() + v);
		}
		Player::collect_income(cx.gs, player);
		for q in 1..Player::count as usize {
			let id = id_of(cx.gs, player);
			if q as i32 == id || cx.gs.game.player_bits & bit(cx.gs.players[q].id) == 0 {
				continue;
			}
			let mut v = cx.gs.players[pl].unknown_e30[q];
			if is_multiplayer(cx.gs) && game::player_is_human(cx.gs, id) {
				let has = cx.gs.players[id as usize].treasury();
				if has < v {
					v = has;
				}
			}
			let p = &mut cx.gs.players[pl];
			p.set_treasury(p.treasury() - v);
		}
		if (cx.gs.game.random.draw(4) & 0xFFFF) == 0 {
			Player::pay_unit_maintenance(cx, player);
			pay_improvements(cx, player);
		} else {
			pay_improvements(cx, player);
			Player::pay_unit_maintenance(cx, player);
		}

		Player::advance_research(cx, player);
		if !(is_multiplayer(cx.gs) && cx.ui.game_type() == game_type_2) {
			Player::update_cities_and_units(cx, player);
		}
		let government = cx.gs.players[pl].government;
		if government == cx.gs.scenario.transition_government {
			let p = &mut cx.gs.players[pl];
			if p.anarchy_turns > 0 {
				p.anarchy_turns -= 1;
			}
			if p.anarchy_turns == 0 {
				Player::choose_government(cx, player);
			}
		} else if scenario::government(cx.gs, government).war_weariness == war_weariness_revolts
			&& Player::war_weariness(cx.gs, player) > revolt_weariness
		{
			Player::start_revolution(cx, player);
		}
		crate::player::Culture::add_turn(cx.gs, player);
		Player::update_war_weariness(cx, player);
		for q in 1..Player::count as usize {
			if cx.gs.game.player_bits & bit(cx.gs.players[q].id) == 0 {
				continue;
			}
			let p = &mut cx.gs.players[pl];
			if p.contact[q] & Player::has_contact == 0 {
				continue;
			}
			p.contact[q] &= !Player::military_map;
			if p.unknown_d90[q] != 0 && (cx.gs.game.random.draw(3) & 0xFFFF) == 0 {
				cx.gs.players[pl].unknown_d90[q] = 0;
			}
		}
		if !game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			Player::plan_espionage(cx, player);
		}
		if !game::player_is_human(cx.gs, id_of(cx.gs, player)) {
			Player::consider_revolution(cx, player);
			Player::consider_mobilization(cx.gs, player);
		}
		Player::limit_rates(cx.gs, player);
		let palace = id_of(cx.gs, player);
		Palace::add_levels(cx.gs, palace, palace);
		if Palace::can_upgrade(cx, palace)
			&& id_of(cx.gs, player) == cx.ui.screen_player()
			&& !is_multiplayer(cx.gs)
			&& cx.gs.scenario.game_setup.unknown_1a72 == 0
		{
			palace_popup(cx, palace);
		}
		if id_of(cx.gs, player) == cx.ui.screen_player() && treasury_falls(cx.gs, player) {
			cx.ui.notice(
				cx.gs,
				cx.es,
				str_summary_low_treasury.get(),
				NoticeAction::none,
			);
		}
	}
}
