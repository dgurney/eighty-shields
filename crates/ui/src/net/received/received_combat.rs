//! The handlers of the network game's received messages of units' steps,
//! battles, air missions and promotions (`net::received`).

use civ3_base::literals::source as literals;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_game::battle_manager::BattleManager;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::player::Leader;
use civ3_game::state::{find_unit, scenario};
use civ3_game::unit::{DestinationInfo, Unit, UnitRef};

use crate::main_screen::Console;
use crate::net::battles::MoveIgnoreBlitzMessage;
use crate::net::messages::{
	BombardDefendMessage, CruiseCleanupMessage, CursorActionMessage, InterceptionMessage,
	MoveUnitMessage, PromoteMessage,
};
use crate::net::mp_setup;
use crate::net::received::received::move_to;
use crate::net::received::{AirAttackMessage, AirdropMessage, FoundCityMessage};
use crate::state::UiCx;

// The frame's DestinationInfo of the steps' handlers, 0x14 below the entry esp
// (their `sub esp, 0x18` and four pushes put it at esp+0x14), which
// unit_holders_toward fills.

/// Whether a battle of the network game holds the unit (unit_opponent).
fn in_battle(cx: &UiCx<'_>, unit: UnitRef) -> bool {
	Unit::enemy(cx.gs, unit).is_some()
}

/// Whether a battle is fought at (x, y) (mp_check_for_battles_in_tile).
fn fighting(cx: &mut UiCx<'_>, x: i32, y: i32) -> bool {
	crate::net::mp_screens::check_for_battles_in_tile(cx, x, y)
}

/// The flag of `mp_city_flags` of the city of an id, which a city's id
/// within the game's 512 has.
fn city_flag<'a>(cx: &'a mut UiCx<'_>, city: CityRef) -> Option<&'a mut u8> {
	let id = cx.gs.cities[city].id;
	cx.gs.mp_peer.city_flags.get_mut(id as u32 as usize)
}

/// Whether the unit has no moves left: its most less those it used, none
/// or fewer (the original tests the difference's sign, then whether it is
/// within 9999 and 0).
fn no_moves_left(cx: &UiCx<'_>, unit: UnitRef) -> bool {
	let used = cx.gs.units[unit].moves_used;
	Unit::max_move_points(cx.gs, unit) - used <= 0
}

fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	crate::net::mp_queries::current_unit(cx)
}

/// The selected unit's wait, as the handlers of a unit's command end: the
/// next unit selected where the preference 0x40000000 is set, else this
/// machine's wait for one (mp_get_next_unit).
fn select_or_wait(cx: &mut UiCx<'_>) {
	if cx.gs.game.preferences & Game::NO_UNIT_CYCLE != 0 {
		let screen = cx.ui.console.id;
		Console::set_active_unit(cx, screen, None, 0);
	} else {
		crate::net::mp_screens::get_next_unit(cx);
	}
}

/// The war with the tile's holder that a step needs (can_move's 9), unless
/// their treaty's bit 4 forbids it; whether the step may go on. The
/// battle's declares none with no holder, the capture's with none too.
fn declare_war_for(
	cx: &mut UiCx<'_>,
	unit: UnitRef,
	toward: &DestinationInfo,
	without_holder: bool,
) -> bool {
	let holder = toward.holder;
	let owner = cx.gs.units[unit].owner;
	// The holder's treaty, which a holder past the players (none, -1)
	// does not have: no bit forbids it.
	let treaty = cx
		.gs
		.players
		.get(owner as u32 as usize)
		.and_then(|p| p.treaties.get(holder as u32 as usize))
		.copied()
		.unwrap_or(0);
	if holder != 0 && treaty & 4 != 0 {
		return false;
	}
	if holder != 0 || without_holder {
		Leader::declare_war(&mut cx.rules(), owner, holder, 0);
	}
	true
}

/// (0x004768c0, mp_receive_move_unit) A unit's step into battle toward a
/// direction, where no battle holds it or its tiles, the city there (if
/// any) has been captured on the host, and a war that the step needs is
/// declared.
pub fn receive_move_unit(cx: &mut UiCx<'_>, message: &MoveUnitMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	let mut toward = DestinationInfo::default();
	let direction = message.direction;
	Unit::destination_info_toward(cx.gs, unit, direction, &mut toward);
	if in_battle(cx, unit) {
		return;
	}
	let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	if fighting(cx, toward.x, toward.y) || fighting(cx, ux, uy) {
		return;
	}
	if let Some(city) = civ3_game::map::map::city_at(cx.gs, toward.x, toward.y)
		&& city_flag(cx, city).is_none_or(|flag| *flag == 0)
	{
		return;
	}
	let mut war = false;
	if Unit::can_move_unit(&mut cx.rules(), unit, direction, false) == 9 {
		if !declare_war_for(cx, unit, &toward, false) {
			return;
		}
		war = true;
	}
	if Unit::can_move_unit(&mut cx.rules(), unit, direction, false) != 0 && !war {
		return;
	}
	Unit::step_toward(&mut cx.rules(), unit, direction, false, false);
	if no_moves_left(cx, unit) && cx.ui.net.mp_setup.game_type == mp_setup::TURNLESS {
		crate::net::senders::send_unit_upkeep(cx, unit, 0);
	}
	if no_moves_left(cx, unit) && Some(unit) == current_unit(cx) {
		select_or_wait(cx);
	}
}

/// (0x00476a90, mp_receive_move_ignore_blitz) A unit's move into the tile it won
/// toward: the city there captured where another player's, else the step,
/// its moves cut to whole moves.
pub fn receive_move_ignore_blitz(cx: &mut UiCx<'_>, message: &MoveIgnoreBlitzMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	let mut toward = DestinationInfo::default();
	let direction = message.direction;
	Unit::destination_info_toward(cx.gs, unit, direction, &mut toward);
	if in_battle(cx, unit) {
		return;
	}
	let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	if fighting(cx, toward.x, toward.y) || fighting(cx, ux, uy) {
		return;
	}
	let there = civ3_game::map::occupancy::count_units_at(cx.gs, toward.x, toward.y, 6, -1, 0, -1);
	if there > 0
		&& let Some(city) = civ3_game::map::map::city_at(cx.gs, toward.x, toward.y)
		&& let Some(flag) = city_flag(cx, city)
	{
		*flag = 1;
	}
	let mut war = false;
	if Unit::can_move_unit(&mut cx.rules(), unit, direction, true) == 9 {
		if !declare_war_for(cx, unit, &toward, true) {
			return;
		}
		war = true;
	}
	if Unit::can_move_unit(&mut cx.rules(), unit, direction, true) != 0 && !war {
		// Only a blitz's limit (8) lets it on, onto an empty tile without a
		// battle.
		if Unit::can_move_unit(&mut cx.rules(), unit, direction, true) != 8 {
			return;
		}
		if fighting(cx, toward.x, toward.y) {
			return;
		}
		if there != 0 {
			return;
		}
	}
	let city = civ3_game::map::map::city_at(cx.gs, toward.x, toward.y);
	let mut captured = false;
	if let Some(city) = city {
		if let Some(flag) = city_flag(cx, city) {
			*flag = 1;
		}
		let owner = cx.gs.units[unit].owner;
		if i32::from(cx.gs.cities[city].owner) != owner {
			captured = Leader::acquire_city(&mut cx.rules(), owner, city, Some(unit), true, false);
		}
	}
	if !captured {
		Unit::step_toward(&mut cx.rules(), unit, direction, false, false);
		// The moves left cut to whole moves (thirds), each read of them
		// asking the unit's most anew.
		let left = |cx: &UiCx<'_>| {
			let used = cx.gs.units[unit].moves_used;
			(Unit::max_move_points(cx.gs, unit) - used).clamp(0, 9999)
		};
		if left(cx) % 3 != 0 {
			let l = left(cx);
			cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit) - l / 3 * 3;
		}
		if no_moves_left(cx, unit) && cx.ui.net.mp_setup.game_type == mp_setup::TURNLESS {
			crate::net::senders::send_unit_upkeep(cx, unit, 0);
		}
		if !no_moves_left(cx, unit) || Some(unit) != current_unit(cx) {
			return;
		}
	}
	select_or_wait(cx);
}

/// (0x004761e0, mp_receive_build_city) A city founded by the unit at the
/// message's tile with its name and the governor's settings, where the
/// site is not blocked; the trade network told, this machine's player's
/// told on the map, and in a turnless game the city sent.
pub fn receive_build_city(cx: &mut UiCx<'_>, message: &FoundCityMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// The unit's flag that its founding was sent, which the sender set.
	const FOUNDING_SENT: u32 = 0x200;
	let owner = cx.gs.units[unit].owner;
	if civ3_game::map::Civ3World::city_site_blocked(cx.gs, message.x, message.y, owner, true) != 0 {
		cx.gs.units[unit].status &= !FOUNDING_SENT;
		return;
	}
	if Some(unit) == current_unit(cx) {
		select_or_wait(cx);
	}
	Unit::r#move(&mut cx.rules(), unit, message.x, message.y);
	let city = Unit::found_city(&mut cx.rules(), unit, message.name.view(), -1);
	let Some(city) = city else {
		// The unit's status written whether or not the founding took it out
		// of the game, as the original's 0x0047629f does.
		cx.gs.units[unit].status &= !FOUNDING_SENT;
		return;
	};
	let city_data = &mut cx.gs.cities[city];
	city_data.set_governor(message.governor);
	city_data.set_build_never(message.build_never);
	city_data.set_build_often(message.build_often);
	City::ai_base_reset(&mut cx.rules(), city, true);
	let (x, y) = (
		i32::from(cx.gs.cities[city].x),
		i32::from(cx.gs.cities[city].y),
	);
	civ3_game::path_manager::PathManager::modify_road_net(&mut cx.rules(), x, y);
	if i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player() {
		Console::city_founded(cx, city, false);
	}
	if cx.ui.net.mp_setup.game_type == mp_setup::TURNLESS {
		let id = cx.gs.cities[city].id;
		crate::net::senders::send_city_upkeep(cx, id);
	}
}

// An air action's missions, as the handler's jump table (0x004786ec) takes
// them.
const AIRDROP: i32 = 0;
const BOMBARD: i32 = 1;
const AIRLIFT: i32 = 2;
const RECON: i32 = 3;
const REBASE: i32 = 4;
const PRECISION_STRIKE: i32 = 5;
const AUTO_AIR_BOMBARD: i32 = 6;
const AUTO_PRECISION_STRIKE: i32 = 7;

/// (0x004785c0, mp_receive_cursor_action) An air unit's mission from where it
/// was ordered.
pub fn receive_cursor_action(cx: &mut UiCx<'_>, message: &CursorActionMessage) {
	let unit = find_unit(cx.gs, message.unit);
	if let Some(unit) = unit {
		move_to(cx, unit, message.from_x, message.from_y);
		let (x, y) = (message.x, message.y);
		match message.action {
			AIRDROP => Unit::airdrop(&mut cx.rules(), unit, x, y),
			BOMBARD => Unit::bombard(&mut cx.rules(), unit, x, y),
			AIRLIFT => Unit::airlift(&mut cx.rules(), unit, x, y),
			RECON => Unit::recon_on(&mut cx.rules(), unit, x, y),
			REBASE => Unit::rebase(&mut cx.rules(), unit, x, y),
			PRECISION_STRIKE => Unit::precision_bomb(&mut cx.rules(), unit, x, y),
			AUTO_AIR_BOMBARD => {
				Console::set_unit_auto_artillery(cx, Some(unit), x, y, Unit::AUTO_AIR_BOMBARD)
			}
			AUTO_PRECISION_STRIKE => {
				Console::set_unit_auto_artillery(cx, Some(unit), x, y, Unit::AUTO_PRECISION_STRIKE)
			}
			_ => {}
		}
	}
	if unit == current_unit(cx) {
		select_or_wait(cx);
	}
}

/// (0x00478b30, mp_receive_airdrop) An airdrop's end: its passengers
/// dropped, or the unit landed.
pub fn receive_airdrop(cx: &mut UiCx<'_>, message: &AirdropMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	if message.passengers != 0 {
		Unit::helicopter_post_draw(&mut cx.rules(), unit, message.x, message.y);
	} else {
		Unit::paratrooper_post_draw(&mut cx.rules(), unit, message.x, message.y);
	}
}

/// (0x00478890, mp_receive_bombard_defend) A defensive bombard's damage
/// to the attacker.
pub fn receive_bombard_defend(cx: &mut UiCx<'_>, message: &BombardDefendMessage) {
	let bombarder = find_unit(cx.gs, message.bombarder);
	let attacker = find_unit(cx.gs, message.attacker);
	let (Some(bombarder), Some(attacker)) = (bombarder, attacker) else {
		return;
	};
	BattleManager::defensive_artillery_attack(cx.gs, bombarder, attacker);
	cx.gs.units[attacker].battle.awaiting_defensive_bombard = 0;
}

/// (0x00478970, mp_receive_cruise_cleanup) A missile's attack on a tile, and
/// the missile gone.
pub fn receive_cruise_cleanup(cx: &mut UiCx<'_>, message: &CruiseCleanupMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// Both calls are below the saved unit register at 0x0047897f.
	Unit::attack_tile(&mut cx.rules(), unit, message.x, message.y, true);
	Unit::kill(
		&mut cx.rules(),
		unit,
		0,
		false,
		false,
		false,
		false,
		false,
		false,
	);
}

/// (0x004789d0, mp_receive_interception) An interceptor's air combat with
/// a bomber.
pub fn receive_interception(cx: &mut UiCx<'_>, message: &InterceptionMessage) {
	let interceptor = find_unit(cx.gs, message.interceptor);
	let bomber = find_unit(cx.gs, message.unit);
	let (Some(interceptor), Some(bomber)) = (interceptor, bomber) else {
		return;
	};
	BattleManager::air_attack(&mut cx.rules(), interceptor, bomber, message.x, message.y);
}

/// (0x00478a40, mp_receive_air_attack) An air combat's end.
pub fn receive_air_attack(cx: &mut UiCx<'_>, message: &AirAttackMessage) {
	let interceptor = find_unit(cx.gs, message.interceptor);
	let bomber = find_unit(cx.gs, message.bomber);
	let (Some(interceptor), Some(bomber)) = (interceptor, bomber) else {
		return;
	};
	BattleManager::post_draw_air_attack(
		&mut cx.rules(),
		interceptor,
		bomber,
		message.interceptor_won != 0,
	);
}

/// (0x00479e50, mp_receive_promote) A unit's experience set where
/// it is; for this machine's player's, its promotion told on the map and,
/// where its preferences show them, its promotion's animation queued.
pub fn receive_promote(cx: &mut UiCx<'_>, message: &PromoteMessage) {
	let Some(unit) = find_unit(cx.gs, message.unit) else {
		return;
	};
	move_to(cx, unit, message.x, message.y);
	cx.gs.units[unit].experience = message.experience;
	if cx.ui.screen_player() != cx.gs.units[unit].owner {
		return;
	}
	// The promotion's key in temp_str, emptied and the key appended: none
	// for a level other than the three.
	let key = match cx.gs.units[unit].experience {
		1 => Some(literals::STR_UNIT_PROMOTION_REGULAR),
		2 => Some(literals::STR_UNIT_PROMOTION_VETERAN),
		3 => Some(literals::STR_UNIT_PROMOTION_ELITE),
		_ => None,
	};
	let temp = &mut cx.es.temp_str;
	temp.data_mut()[0] = 0;
	if let Some(key) = key {
		temp.assign(key);
	}
	let r#type = cx.gs.units[unit].r#type;
	let name = if cx.gs.units[unit].name.is_empty() {
		scenario::unit_type(cx.gs, r#type).name.view().to_vec()
	} else {
		cx.gs.units[unit].name.view().to_vec()
	};
	text_param_string(cx.es, 0, &name, -1, -1);
	let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	let text = cx.es.temp_str.view().to_vec();
	let screen = cx.ui.console.id;
	Console::set_message(cx, screen, x, y, &text, 0);
	if cx.gs.units[unit].animation.holds_art == 0 {
		return;
	}
	let class = scenario::unit_type(cx.gs, r#type).unit_class;
	if civ3_game::game::Game::preferences_for(cx.gs, class) & Game::ANIMATE_BATTLES == 0 {
		return;
	}
	if class == UnitPrototype::AIR {
		return;
	}
	// The promotion's animation, of no player.
	const PROMOTION: i32 = 9;
	let id = cx.gs.units[unit].id;
	let now = civ3_core::timer::milliseconds();
	civ3_game::unit::animation_queue::queue_animation(cx.gs, id, PROMOTION, -1, now, !0, !0, !0, 0);
}

impl Console {
	/// (Console::city_founded) The founding of the city told on the
	/// map with the date, the City View zoomed to where `zoom`.
	pub fn city_founded(cx: &mut UiCx<'_>, city: CityRef, zoom: bool) {
		cx.es.temp_str.data_mut()[0] = 0;
		civ3_game::dates::append_current_date(&mut cx.rules());
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 0, &name, -1, -1);
		let date = cx.es.temp_str.view().to_vec();
		text_param_string(cx.es, 1, &date, -1, -1);
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		let screen = cx.ui.console.id;
		Console::set_message(cx, screen, x, y, literals::STR_SETTLEMENT_FOUNDED, 1);
		if zoom {
			City::zoom_to(&mut cx.rules(), city, 0);
		}
	}
}
