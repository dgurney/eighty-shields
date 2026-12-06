//! The handlers of the network game's received messages of units' steps,
//! battles, air missions and promotions (`net::received`).

use civ3_base::literals::source as literals;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::WindowId;
use civ3_game::biq::unit_type::UnitType;
use civ3_game::city::{City, CityRef};
use civ3_game::fighter::Fighter;
use civ3_game::player::Player;
use civ3_game::state::{find_unit, scenario};
use civ3_game::unit::{TileHolders, Unit, UnitRef};

use crate::main_screen::MainScreen;
use crate::net::battles::CaptureMessage;
use crate::net::messages::{
	AirActionMessage, BattleMessage, DefensiveBombardMessage, InterceptionMessage,
	MissileTileMessage, UnitExperienceMessage,
};
use crate::net::received::received::move_to;
use crate::net::received::{AirdropMessage, FoundCityMessage, InterceptedMessage};
use crate::state::UiCx;

// The frame's TileHolders of the steps' handlers, 0x14 below the entry esp
// (their `sub esp, 0x18` and four pushes put it at esp+0x14), which
// unit_holders_toward fills.

/// Whether a battle of the network game holds the unit (unit_opponent).
fn in_battle(cx: &UiCx<'_>, u: UnitRef) -> bool {
	Unit::get_opponent(cx.gs, u).is_some()
}

/// Whether a battle is fought at (x, y) (mp_check_current_combat).
fn fighting(cx: &mut UiCx<'_>, x: i32, y: i32) -> bool {
	crate::net::mp_screens::check_current_combat(cx, x, y)
}

/// The flag of `mp_city_flags` of the city of an id, which a city's id
/// within the game's 512 has.
fn city_flag<'a>(cx: &'a mut UiCx<'_>, city: CityRef) -> Option<&'a mut u8> {
	let id = cx.gs.cities[city].id;
	cx.gs.mp_object.city_flags.get_mut(id as u32 as usize)
}

/// Whether the unit has no moves left: its most less those it used, none
/// or fewer (the original tests the difference's sign, then whether it is
/// within 9999 and 0).
fn no_moves_left(cx: &UiCx<'_>, u: UnitRef) -> bool {
	let used = cx.gs.units[u].moves_used;
	Unit::max_move_points(cx.gs, u) - used <= 0
}

fn current_unit(cx: &UiCx<'_>) -> Option<UnitRef> {
	crate::net::mp_queries::current_unit(cx)
}

/// The selected unit's wait, as the handlers of a unit's command end: the
/// next unit selected where the preference 0x40000000 is set, else this
/// machine's wait for one (mp_unit_wait).
fn select_or_wait(cx: &mut UiCx<'_>) {
	if cx.gs.game.preferences & 0x4000_0000 != 0 {
		let screen = cx.ui.main_screen.id;
		MainScreen::select_unit(cx, screen, None, 0);
	} else {
		crate::net::mp_screens::unit_wait(cx);
	}
}

/// The war with the tile's holder that a step needs (can_move's 9), unless
/// their treaty's bit 4 forbids it; whether the step may go on. The
/// battle's declares none with no holder, the capture's with none too.
fn declare_war_for(
	cx: &mut UiCx<'_>,
	u: UnitRef,
	toward: &TileHolders,
	without_holder: bool,
) -> bool {
	let holder = toward.holder;
	let owner = cx.gs.units[u].owner;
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
		Player::declare_war(&mut cx.rules(), owner, holder, 0);
	}
	true
}

/// (0x004768c0, mp_receive_battle) A unit's step into battle toward a
/// direction, where no battle holds it or its tiles, the city there (if
/// any) has been captured on the host, and a war that the step needs is
/// declared.
pub fn receive_battle(cx: &mut UiCx<'_>, message: &BattleMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	let mut toward = TileHolders::default();
	let direction = message.direction;
	Unit::holders_toward(cx.gs, u, direction, &mut toward);
	if in_battle(cx, u) {
		return;
	}
	let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
	if fighting(cx, toward.x, toward.y) || fighting(cx, ux, uy) {
		return;
	}
	if let Some(city) = civ3_game::map::map::city_at(cx.gs, toward.x, toward.y)
		&& city_flag(cx, city).is_none_or(|flag| *flag == 0)
	{
		return;
	}
	let mut war = false;
	if Unit::can_move_to_adjacent_tile(&mut cx.rules(), u, direction, false) == 9 {
		if !declare_war_for(cx, u, &toward, false) {
			return;
		}
		war = true;
	}
	if Unit::can_move_to_adjacent_tile(&mut cx.rules(), u, direction, false) != 0 && !war {
		return;
	}
	Unit::step_toward(&mut cx.rules(), u, direction, false, 0, false);
	if no_moves_left(cx, u) && cx.ui.net.mp_setup.game_type == 2 {
		crate::net::senders::send_unit_moved(cx, u, 0);
	}
	if no_moves_left(cx, u) && Some(u) == current_unit(cx) {
		select_or_wait(cx);
	}
}

/// (0x00476a90, mp_receive_capture) A unit's move into the tile it won
/// toward: the city there captured where another player's, else the step,
/// its moves cut to whole moves.
pub fn receive_capture(cx: &mut UiCx<'_>, message: &CaptureMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	let mut toward = TileHolders::default();
	let direction = message.direction;
	Unit::holders_toward(cx.gs, u, direction, &mut toward);
	if in_battle(cx, u) {
		return;
	}
	let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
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
	if Unit::can_move_to_adjacent_tile(&mut cx.rules(), u, direction, true) == 9 {
		if !declare_war_for(cx, u, &toward, true) {
			return;
		}
		war = true;
	}
	if Unit::can_move_to_adjacent_tile(&mut cx.rules(), u, direction, true) != 0 && !war {
		// Only a blitz's limit (8) lets it on, onto an empty tile without a
		// battle.
		if Unit::can_move_to_adjacent_tile(&mut cx.rules(), u, direction, true) != 8 {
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
		let owner = cx.gs.units[u].owner;
		if i32::from(cx.gs.cities[city].owner) != owner {
			captured = Player::capture_city(&mut cx.rules(), owner, city, Some(u), true, false);
		}
	}
	if !captured {
		Unit::step_toward(&mut cx.rules(), u, direction, false, 0, false);
		// The moves left cut to whole moves (thirds), each read of them
		// asking the unit's most anew.
		let left = |cx: &UiCx<'_>| {
			let used = cx.gs.units[u].moves_used;
			(Unit::max_move_points(cx.gs, u) - used).clamp(0, 9999)
		};
		if left(cx) % 3 != 0 {
			let l = left(cx);
			cx.gs.units[u].moves_used = Unit::max_move_points(cx.gs, u) - l / 3 * 3;
		}
		if no_moves_left(cx, u) && cx.ui.net.mp_setup.game_type == 2 {
			crate::net::senders::send_unit_moved(cx, u, 0);
		}
		if !no_moves_left(cx, u) || Some(u) != current_unit(cx) {
			return;
		}
	}
	select_or_wait(cx);
}

/// (0x004761e0, mp_receive_found_city) A city founded by the unit at the
/// message's tile with its name and the governor's settings, where the
/// site is not blocked; the trade network told, this machine's player's
/// told on the map, and in a game of type 2 the city sent.
pub fn receive_found_city(cx: &mut UiCx<'_>, message: &FoundCityMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// The unit's flag that its founding was sent, which the sender set.
	const founding_sent: u32 = 0x200;
	let owner = cx.gs.units[u].owner;
	if civ3_game::map::Map::city_site_blocked(cx.gs, message.x, message.y, owner, true) != 0 {
		cx.gs.units[u].status &= !founding_sent;
		return;
	}
	if Some(u) == current_unit(cx) {
		select_or_wait(cx);
	}
	Unit::r#move(&mut cx.rules(), u, message.x, message.y);
	let city = Unit::found_city(&mut cx.rules(), u, message.name.view(), -1);
	let Some(city) = city else {
		// The unit's status written whether or not the founding took it out
		// of the game, as the original's 0x0047629f does.
		cx.gs.units[u].status &= !founding_sent;
		return;
	};
	let c = &mut cx.gs.cities[city];
	c.set_governor(message.governor);
	c.set_build_never(message.build_never);
	c.set_build_often(message.build_often);
	City::ai_set_production(&mut cx.rules(), city, 1);
	let (x, y) = (
		i32::from(cx.gs.cities[city].x),
		i32::from(cx.gs.cities[city].y),
	);
	civ3_game::trade_net::TradeNet::road_changed(&mut cx.rules(), x, y);
	if i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player() {
		let screen = cx.ui.main_screen.id;
		MainScreen::city_founded(cx, screen, city, false);
	}
	if cx.ui.net.mp_setup.game_type == 2 {
		let id = cx.gs.cities[city].id;
		crate::net::senders::send_city(cx, id, 0);
	}
}

// An air action's missions, as the handler's jump table (0x004786ec) takes
// them.
const airdrop: i32 = 0;
const bombard: i32 = 1;
const airlift: i32 = 2;
const recon: i32 = 3;
const rebase: i32 = 4;
const precision_strike: i32 = 5;
/// MainScreen::unit_action's mode 0x20 [guess: which mission]
const unit_action_20: i32 = 6;
/// its mode 0x21
const unit_action_21: i32 = 7;

/// (0x004785c0, mp_receive_air_action) An air unit's mission from where it
/// was ordered.
pub fn receive_air_action(cx: &mut UiCx<'_>, message: &AirActionMessage) {
	let u = find_unit(cx.gs, message.unit);
	if let Some(u) = u {
		move_to(cx, u, message.from_x, message.from_y);
		let (x, y) = (message.x, message.y);
		let screen = cx.ui.main_screen.id;
		match message.action {
			airdrop => Unit::airdrop(&mut cx.rules(), u, x, y),
			bombard => Unit::bombard(&mut cx.rules(), u, x, y),
			airlift => Unit::airlift(&mut cx.rules(), u, x, y),
			recon => Unit::air_recon(&mut cx.rules(), u, x, y),
			rebase => Unit::rebase(&mut cx.rules(), u, x, y),
			precision_strike => Unit::precision_strike(&mut cx.rules(), u, x, y),
			unit_action_20 => MainScreen::unit_action(cx, screen, Some(u), x, y, 0x20),
			unit_action_21 => MainScreen::unit_action(cx, screen, Some(u), x, y, 0x21),
			_ => {}
		}
	}
	if u == current_unit(cx) {
		select_or_wait(cx);
	}
}

/// (0x00478b30, mp_receive_airdrop) An airdrop's end: its passengers
/// dropped, or the unit landed.
pub fn receive_airdrop(cx: &mut UiCx<'_>, message: &AirdropMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	if message.passengers != 0 {
		Unit::airdrop_passengers(&mut cx.rules(), u, message.x, message.y);
	} else {
		Unit::land_airdrop(&mut cx.rules(), u, message.x, message.y);
	}
}

/// (0x00478890, mp_receive_defensive_bombard) A defensive bombard's damage
/// to the attacker.
pub fn receive_defensive_bombard(cx: &mut UiCx<'_>, message: &DefensiveBombardMessage) {
	let bombarder = find_unit(cx.gs, message.bombarder);
	let attacker = find_unit(cx.gs, message.attacker);
	let (Some(bombarder), Some(attacker)) = (bombarder, attacker) else {
		return;
	};
	Fighter::defensive_bombard_damage(cx.gs, bombarder, attacker);
	cx.gs.units[attacker].unknown_244 = 0;
}

/// (0x00478970, mp_receive_missile_tile) A missile's attack on a tile, and
/// the missile gone.
pub fn receive_missile_tile(cx: &mut UiCx<'_>, message: &MissileTileMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	// Both calls are below the saved unit register at 0x0047897f.
	Unit::attack_tile(&mut cx.rules(), u, message.x, message.y, true);
	Unit::despawn(
		&mut cx.rules(),
		u,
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
	Fighter::air_combat(&mut cx.rules(), interceptor, bomber, message.x, message.y);
}

/// (0x00478a40, mp_receive_intercepted) An air combat's end.
pub fn receive_intercepted(cx: &mut UiCx<'_>, message: &InterceptedMessage) {
	let interceptor = find_unit(cx.gs, message.interceptor);
	let bomber = find_unit(cx.gs, message.bomber);
	let (Some(interceptor), Some(bomber)) = (interceptor, bomber) else {
		return;
	};
	Fighter::finish_air_combat(
		&mut cx.rules(),
		interceptor,
		bomber,
		message.x,
		message.y,
		message.interceptor_won != 0,
	);
}

/// (0x00479e50, mp_receive_unit_experience) A unit's experience set where
/// it is; for this machine's player's, its promotion told on the map and,
/// where its preferences show them, its promotion's animation queued.
pub fn receive_unit_experience(cx: &mut UiCx<'_>, message: &UnitExperienceMessage) {
	let Some(u) = find_unit(cx.gs, message.unit) else {
		return;
	};
	move_to(cx, u, message.x, message.y);
	cx.gs.units[u].experience = message.experience;
	if cx.ui.screen_player() != cx.gs.units[u].owner {
		return;
	}
	// The promotion's key in temp_str, emptied and the key appended: none
	// for a level other than the three.
	let key = match cx.gs.units[u].experience {
		1 => Some(literals::str_unit_promotion_regular.get()),
		2 => Some(literals::str_unit_promotion_veteran.get()),
		3 => Some(literals::str_unit_promotion_elite.get()),
		_ => None,
	};
	let temp = &mut cx.es.temp_str;
	temp.data_mut()[0] = 0;
	if let Some(key) = key {
		temp.assign(key);
	}
	let r#type = cx.gs.units[u].r#type;
	let name = if cx.gs.units[u].name.is_empty() {
		scenario::unit_type(cx.gs, r#type).name.view().to_vec()
	} else {
		cx.gs.units[u].name.view().to_vec()
	};
	text_param_string(cx.es, 0, &name, -1, -1);
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
	let text = cx.es.temp_str.view().to_vec();
	let screen = cx.ui.main_screen.id;
	MainScreen::map_message(cx, screen, x, y, &text, 0);
	if cx.gs.units[u].animation.holds_art == 0 {
		return;
	}
	let class = scenario::unit_type(cx.gs, r#type).unit_class;
	if civ3_game::game::Game::preferences_for(cx.gs, class) & 0x400 == 0 {
		return;
	}
	if class == UnitType::air {
		return;
	}
	// The promotion's animation, of no player.
	const promotion: i32 = 9;
	let id = cx.gs.units[u].id;
	let now = civ3_core::timer::milliseconds();
	civ3_game::unit::animation_queue::queue_animation(cx.gs, id, promotion, -1, now, !0, !0, !0, 0);
}

impl MainScreen {
	/// (MainScreen::city_founded) The founding of the city told on the
	/// map with the date, the City View zoomed to where `zoom`.
	pub fn city_founded(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, zoom: bool) {
		cx.es.temp_str.data_mut()[0] = 0;
		civ3_game::dates::date_append_text(&mut cx.rules());
		let name = cx.gs.cities[city].name.view().to_vec();
		text_param_string(cx.es, 0, &name, -1, -1);
		let date = cx.es.temp_str.view().to_vec();
		text_param_string(cx.es, 1, &date, -1, -1);
		let (x, y) = (
			i32::from(cx.gs.cities[city].x),
			i32::from(cx.gs.cities[city].y),
		);
		let screen = cx.ui.main_screen.id;
		MainScreen::map_message(cx, screen, x, y, literals::str_settlement_founded.get(), 1);
		if zoom {
			City::zoom_to(&mut cx.rules(), city, 0);
		}
	}
}
