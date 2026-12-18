//! Kill credit, promotions, leaders and enslavement.

use crate::biq::civilization::GameRace;
use civ3_base::literals::source::{
	STR_UNIT_PROMOTION_ELITE, STR_UNIT_PROMOTION_REGULAR, STR_UNIT_PROMOTION_VETERAN,
};
use civ3_engine::graphics::snippets::text_param_string;

use crate::audio_policy::play_civ_sound;
use crate::biq::unit_type::UnitPrototype;
use crate::game::Game;
use crate::map::occupancy::count_units_at;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Leader;
use crate::replay::ReplaySystem;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, player, player_mut, scenario};
use crate::unit::{Unit, UnitRef, find_unit};

mod source_literals {
	pub const STR_NEW_MILITARY_LEADER: &[u8] = b"NEWMILLEADER";
	pub const STR_NORMAL_ENSLAVE: &[u8] = b"NORM_ENSLAVE";
	pub const STR_PRINCE_ENSLAVE: &[u8] = b"PRINCE_ENSLAVE";
}

use source_literals::*;

fn name_of(gs: &GameState, unit_ref: UnitRef) -> Vec<u8> {
	let unit = &gs.units[unit_ref];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

fn type_name(gs: &GameState, unit_type: i32) -> Vec<u8> {
	scenario::unit_type(gs, unit_type).name.view().to_vec()
}

fn text(cx: &mut Cx<'_>, index: u32, value: &[u8]) {
	text_param_string(cx.es, index, value, -1, -1);
}

fn message(cx: &mut Cx<'_>, x: i32, y: i32, key: &[u8], hidden: bool) {
	cx.ui
		.map_message(cx.gs, cx.es, x, y, key, i32::from(hidden));
}

fn draw(gs: &mut GameState, n: u32) -> i32 {
	gs.game.random.draw(n)
}

/// A winner that will advance uses the loser's place only when that place
/// has at most one defender left; otherwise its own place is shown.
fn at_loser(gs: &mut GameState, loser: UnitRef, advancing: bool) -> bool {
	if !advancing {
		return false;
	}
	let (x, y) = (gs.units[loser].x, gs.units[loser].y);
	let water = gs.tiles[tile_at(gs, x, y)].is_water();
	count_units_at(gs, x, y, 6, -1, i32::from(water), -1) <= 1
}

fn status(cx: &mut Cx<'_>, unit: UnitRef, flag: u32) {
	if !is_multiplayer(cx.gs) {
		cx.gs.units[unit].status |= flag;
	} else if is_multiplayer_host(cx.gs) {
		let id = cx.gs.units[unit].id;
		cx.ui.send_set_flags(cx.gs, cx.es, id, flag as i32);
	}
}

fn spawn(
	cx: &mut Cx<'_>,
	unit: UnitRef,
	r#type: i32,
	x: i32,
	y: i32,
	leader: bool,
	race: i32,
) -> Option<UnitRef> {
	let owner = cx.gs.units[unit].owner;
	Leader::spawn_unit(cx, owner, r#type, x, y, -1, -1, 1, i32::from(leader), race)
}

/// The units of a type that a player has. A type outside the counts, or a
/// player without them, has none, where the original reads past its array.
fn type_count(gs: &GameState, player_slot: i32, r#type: i32) -> Option<i16> {
	player(gs, player_slot as u32)
		.unit_type_counts
		.as_ref()
		.and_then(|counts| counts.get(r#type as u32 as usize))
		.copied()
}

impl Unit {
	pub fn score_kill(cx: &mut Cx<'_>, unit: UnitRef, loser: UnitRef, advancing: bool) {
		let owner = cx.gs.units[unit].owner;
		if player(cx.gs, owner as u32).id == 0 {
			return;
		}
		let race = cx.gs.units[loser].race;
		let loser_owner = cx.gs.units[loser].owner;
		Leader::count_aggression(cx.gs, owner, loser_owner, 2);
		let container = find_unit(&cx.gs.unit_list, cx.gs.units[unit].container);
		if let Some(c) = container
			&& Unit::has_ability(cx.gs, c, 0x12)
		{
			player_mut(cx.gs, owner as u32).flags |= Leader::VICTORIOUS_ARMY;
		}
		if Unit::has_ability(cx.gs, unit, 0xf)
			&& loser_owner != 0
			&& player(cx.gs, owner as u32).golden_age_end == -1
		{
			Leader::trigger_golden_age(cx, owner);
		}
		let experience = cx.gs.units[unit].experience;
		if experience < 3 {
			let mut chance = match experience {
				0 => 2,
				1 => 4,
				_ => 8,
			};
			if cx.gs.units[loser].owner == 0 {
				chance *= 2;
			}
			let owner_race = player(cx.gs, owner as u32).race;
			if scenario::civilization(cx.gs, owner_race).has_civ_bonus(GameRace::MILITARISTIC) {
				chance /= 2;
			}
			if cx.gs.units[unit].status & 2 != 0 || draw(cx.gs, chance as u32) == 0 {
				if !is_multiplayer(cx.gs) {
					cx.gs.units[unit].experience += 1;
					if cx.gs.units[unit].owner == cx.ui.screen_player() {
						let key = match cx.gs.units[unit].experience {
							1 => STR_UNIT_PROMOTION_REGULAR,
							2 => STR_UNIT_PROMOTION_VETERAN,
							_ => STR_UNIT_PROMOTION_ELITE,
						};
						cx.es.temp_str.assign(key);
						let name = name_of(cx.gs, unit);
						text(cx, 0, &name);
						let there = at_loser(cx.gs, loser, advancing);
						let (x, y) = if there {
							(cx.gs.units[loser].x, cx.gs.units[loser].y)
						} else {
							(cx.gs.units[unit].x, cx.gs.units[unit].y)
						};
						let key = cx.es.temp_str.view().to_vec();
						message(cx, x, y, &key, false);
						let class = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class;
						if cx.gs.units[unit].animation.holds_art != 0
							&& Game::preferences_for(cx.gs, class) & Game::ANIMATE_BATTLES != 0
							&& class != UnitPrototype::AIR
						{
							cx.ui.play_unit(cx.gs, cx.es, unit, 9, false);
						}
					}
				} else if is_multiplayer_host(cx.gs) {
					let id = cx.gs.units[unit].id;
					cx.ui.send_promote(cx.gs, cx.es, id, experience + 1);
				}
			} else {
				status(cx, unit, 2);
			}
		} else if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class
			== UnitPrototype::LAND
			&& cx.gs.units[loser].owner != 0
			&& cx.gs.units[unit].status & Unit::MADE_LEADER == 0
			&& !container.is_some_and(|c| Unit::has_ability(cx.gs, c, 0x12))
		{
			let leader_type = cx.gs.scenario.rules.battle_created_unit;
			if type_count(cx.gs, owner, leader_type) == Some(0) {
				let wonder = Leader::count_wonders_with_small_flag(cx.gs, owner, 1, None) > 0;
				let chance =
					(if wonder { 12u32 } else { 16u32 }) * (if advancing { 1u32 } else { 2u32 });
				if draw(cx.gs, chance) == 0 {
					let there = at_loser(cx.gs, loser, advancing);
					let (x, y) = if there {
						(cx.gs.units[loser].x, cx.gs.units[loser].y)
					} else {
						(cx.gs.units[unit].x, cx.gs.units[unit].y)
					};
					let leader = spawn(cx, unit, leader_type, x, y, true, -1);
					if let Some(leader) = leader {
						if cx.gs.units[unit].owner == cx.ui.screen_player() {
							let name = name_of(cx.gs, leader);
							text(cx, 0, &name);
							let (x, y) = if there {
								(cx.gs.units[loser].x, cx.gs.units[loser].y)
							} else {
								(cx.gs.units[unit].x, cx.gs.units[unit].y)
							};
							message(cx, x, y, STR_NEW_MILITARY_LEADER, false);
							if !is_multiplayer(cx.gs) {
								cx.ui.name_unit(cx.gs, cx.es, unit, true);
							}
						}
						// 0x005bf780 pushes all three of the leader's fields as
						// dwords.
						let l = &cx.gs.units[leader];
						let (l_owner, l_x, l_y) = (l.owner, l.x, l.y);
						let name = name_of(cx.gs, leader);
						ReplaySystem::log_replay_event(
							cx.gs,
							0xd,
							l_owner,
							l_x,
							l_y,
							Some(&name),
							0,
						);
					}
					status(cx, unit, Unit::MADE_LEADER);
				}
			}
		}
		let prototype = scenario::unit_type(cx.gs, cx.gs.units[unit].r#type);
		if prototype.actions[1] & UnitPrototype::ENSLAVE_ACTION != 0
			&& prototype.enslave_results_in != -1
		{
			let mut captured: Option<UnitRef> = None;
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			let water = cx.gs.tiles[tile_at(cx.gs, ux, uy)].is_water();
			if water
				&& cx.gs.game.flags & 0x24000 != 0
				&& cx.gs.scenario.game_setup.capture_any_flag != 0
				&& scenario::unit_type(cx.gs, cx.gs.units[loser].r#type).unit_class
					== UnitPrototype::SEA
			{
				let mut id = 0;
				while id <= cx.gs.unit_list.last {
					if let Some(flag) = find_unit(&cx.gs.unit_list, id)
						&& cx.gs.units[flag].princess_race != -1
						&& cx.gs.units[flag].container == cx.gs.units[loser].id
					{
						if captured.is_none() {
							let (loser_type, loser_race) =
								(cx.gs.units[loser].r#type, cx.gs.units[loser].race);
							captured = spawn(cx, unit, loser_type, ux, uy, false, loser_race);
						}
						let flag_type = cx.gs.units[flag].r#type;
						let made = spawn(cx, unit, flag_type, ux, uy, false, -1);
						// A flag's unit that cannot be made, or a ship to
						// carry it that could not be, is left; the original
						// writes through the null.
						if let (Some(made), Some(captured)) = (made, captured) {
							cx.gs.units[made].princess_race = cx.gs.units[flag].princess_race;
							cx.gs.units[made].container = cx.gs.units[captured].id;
							Unit::set_orders(cx, made, Unit::FORTIFIED);
							if Unit::has_ability(cx.gs, captured, 0x12) {
								Unit::add_army_unit(cx.gs, captured, made);
							}
						}
						if cx.gs.units[unit].owner == cx.ui.screen_player() {
							let own_type = type_name(cx.gs, cx.gs.units[unit].r#type);
							text(cx, 0, &own_type);
							let flag_name = type_name(cx.gs, cx.gs.units[flag].r#type);
							text(cx, 1, &flag_name);
							message(cx, ux, uy, STR_PRINCE_ENSLAVE, true);
							play_civ_sound(cx, 0x35);
						}
					}
					id += 1;
				}
			}
			if captured.is_none()
				&& draw(cx.gs, 100) < 33
				&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).enslave_results_in != -1
			{
				let enslaved_type =
					scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).enslave_results_in;
				let made = spawn(cx, unit, enslaved_type, ux, uy, false, race);
				if made.is_some() && cx.gs.units[unit].owner == cx.ui.screen_player() {
					let own_type = type_name(cx.gs, cx.gs.units[unit].r#type);
					text(cx, 0, &own_type);
					let enslaved_name = type_name(cx.gs, enslaved_type);
					text(cx, 1, &enslaved_name);
					message(cx, ux, uy, STR_NORMAL_ENSLAVE, true);
					let sea = scenario::unit_type(cx.gs, cx.gs.units[loser].r#type).unit_class
						== UnitPrototype::SEA;
					play_civ_sound(cx, if sea { 0x35 } else { 0x34 });
				}
			}
		}
		if cx.gs.units[unit].experience == 3
			&& scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).unit_class == UnitPrototype::SEA
		{
			let owner = cx.gs.units[unit].owner;
			player_mut(cx.gs, owner as u32).flags |= Leader::VICTORIOUS_ELITE_SHIP;
		}
	}
}
