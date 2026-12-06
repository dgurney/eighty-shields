//! A unit's transport and air missions: boarding a transport or an army
//! and leaving it, a transport's passengers set down, an airdrop and its
//! landing, an airlift, a rebase, an air recon and its end, a precision
//! strike, and an aircraft's flight over a tile, where SAMs, flak and
//! interceptors may bring it down.
//!
//! The locals whose addresses the original passes on (the walks' next slot,
//! neighbor_offset's offsets, the labels' numbers) are locals here.

use civ3_base::crt::strings::write_decimal;
use civ3_base::literals::source::{
	str_air_flak_intercepted, str_air_sam_intercepted, str_close_paren, str_dot, str_open_paren,
	str_slash, str_space,
};
use civ3_base::text::cstr;
use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::text_param_string;

use crate::biq::unit_type::UnitType;
use crate::city::City;
use crate::fighter::Fighter;
use crate::game::clamp_int;
use crate::interface::{Popup, PopupKind};
use crate::map::Map;
use crate::map::map::{city_at, first_unit_at, neighbor_offset};
use crate::map::occupancy::holder_at;
use crate::map::wrap_coord;
use crate::net::mp_object::MpObject;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::path_finder::PathFinder;
use crate::player::Player;
use crate::state::game::player_is_human;
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::{Unit, UnitRef};
use crate::unit_state::flak_slots;

civ3_base::string!(str_airdrop_failed = b"AIRDROPFAILED");
civ3_base::string!(str_disembark = b"DISEMBARK");
civ3_base::string!(str_made_airdrop = b"MADEAIRDROP");

const none: u32 = 0xFFFF_FFFF;
/// The unit's status bits: has attacked (or struck), and has an air recon
/// out.
const has_attacked: u32 = 4;
const recon_out: u32 = 8;
/// The city's status bit of an airlift out of it this turn.
const airlifted: u32 = 4;
/// The orders (Unit::State) of a passenger and of air superiority.
const loaded: i32 = 1;
const air_superiority: i32 = 0xf;
/// The air class (UnitType::unit_class), and the type's action of an
/// airdrop (actions[1] bit 5), whose units show theirs.
const air: i32 = 2;
const airdrop_action: u32 = 0x20;
/// The tiles an air recon sees: neighbor_offset's 0 to 24.
const recon_tiles: i32 = 25;
/// The interceptions' draws: of 100 against the RULE's chance, and a
/// precision strike's second bombard, by 32, on a draw of 0.
const percent: u32 = 100;
const second_strike: u32 = 0x20;
/// The network game's unit actions (mp_send_unit_action's kind): an SAM's
/// interception, an airdrop of an aircraft, of a paratrooper, and flak's.
const action_sam: u32 = 5;
const action_air_drop: u32 = 7;
const action_paradrop: u32 = 8;
const action_flak: u32 = 9;
/// The main screen's wait after an aircraft's airdrop, and the game's debug
/// bits that show other players' fights (Game::debug_bits), cleared in a
/// network game.
const drop_pause: u32 = 500;
const debug_show: u32 = 8;
const debug_network: u32 = 0xc;
/// The popup's choices: none, all, then each unit by its id plus 2.
const choose_none: i32 = 0;
const choose_all: i32 = 1;
const choice_ids: i32 = 2;
/// The labels' numbers: hit points up to 9999.
const most_hp: i32 = 9999;

fn screen_id(cx: &Cx<'_>) -> i32 {
	player(cx.gs, cx.ui.screen_player() as u32).id
}
fn road_rate(gs: &GameState) -> i32 {
	gs.scenario.rules.road_movement_rate
}

fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
/// What the original inlines of has_ability: the unit's army's type's
/// ability looked up first, then its own type's, then the army's.
fn type_or_army_has(gs: &mut GameState, u: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, u);
	if type_has(gs, gs.units[u].r#type, ability) {
		return true;
	}
	of_army != -1 && type_has(gs, of_army, ability)
}
fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xffff
}
/// Whether it has moves left: its moves less those used, above 0.
fn inlined_moves_left(gs: &GameState, u: UnitRef) -> bool {
	let used = gs.units[u].moves_used;
	Unit::max_move_points(gs, u) - used > 0
}
/// Whether the screen player sees (x, y) now: the first of the tile's bits
/// by its index, the others by tile_at.
fn screen_sees(cx: &Cx<'_>, x: i32, y: i32) -> bool {
	let t = &cx.gs.tiles[tile_at(cx.gs, x, y)];
	(t.visible[0] | t.visible_by_recon | t.visible[2] | t.visible[1]) & bit(screen_id(cx)) != 0
}
/// Whether a network game's message of another player's unit is this
/// machine's to send: the host's, of a computer's unit.
fn sends_for(cx: &Cx<'_>, u: UnitRef) -> bool {
	let owner = cx.gs.units[u].owner;
	if owner == cx.ui.screen_player() {
		return true;
	}
	is_multiplayer_host(cx.gs) && !player_is_human(cx.gs, player(cx.gs, owner as u32).id)
}
fn unit_action(cx: &mut Cx<'_>, u: UnitRef, kind: u32, x: i32, y: i32) {
	let id = cx.gs.units[u].id;
	cx.ui.send_unit_action(
		cx.gs,
		cx.es,
		id,
		0,
		none as i32,
		0,
		kind as i32,
		x,
		y,
		0,
		none as i32,
	);
}
/// The game's debug bit of showing others' fights, which a network game
/// clears first.
fn shows_all(gs: &mut GameState) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !debug_network;
	}
	gs.game.debug_bits & debug_show != 0
}

/// The game's temporary string, appended to as the original inlines
/// strcat.
fn append(cx: &mut Cx<'_>, s: &[u8]) {
	cx.es.temp_str.append(cstr::view(s));
}

/// Its owner's name of the unit: its own, or its type's.
fn name_of(gs: &GameState, u: UnitRef) -> Vec<u8> {
	let unit = &gs.units[u];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

impl Unit {
	/// Its boarding of a transport, as a passenger, or of an army that
	/// carries it, as one of its units.
	pub fn load(cx: &mut Cx<'_>, unit: UnitRef, transport: UnitRef) {
		let id = cx.gs.units[transport].id;
		cx.gs.units[unit].container = id;
		Unit::set_state(cx, unit, loaded);
		if type_has(cx.gs, cx.gs.units[transport].r#type, UnitType::army) {
			Unit::load_into_army(cx.gs, transport, unit);
		}
	}

	/// The checks of the destination are can_disembark_anything's, but the
	/// terrain's, the moves' and the attack's as calls.
	pub fn disembark(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		let moves_on = |gs: &mut GameState| {
			if !gs.scenario.map.in_bounds(x, y) {
				return true;
			}
			if gs.units[u].x == x && gs.units[u].y == y {
				return true;
			}
			let terrain = gs.tiles[tile_at(gs, x, y)].terrain_type();
			if Unit::terrain_impassable(gs, u, terrain) {
				return false;
			}
			if Unit::moves_left(gs, u) <= 0 {
				return false;
			}
			let holder = holder_at(gs, x, y, -1, true);
			if holder == -1 || holder == gs.units[u].owner {
				return true;
			}
			Unit::can_attack_ashore(gs, u, false)
		};
		if moves_on(cx.gs) {
			let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
			if cx.gs.scenario.map.in_bounds(x, y) && !(ux == x && uy == y) {
				let direction = cx.gs.scenario.map.neighbor_index(ux, uy, x, y, 9) as u32;
				Unit::step(cx, u, direction as i32, false);
			} else {
				cx.gs.units[u].container = -1;
				Unit::set_state(cx, u, 0);
				Unit::set_target(cx.gs, u, ux, uy);
			}
		}
		if Unit::max_hit_points(cx.gs, u) - cx.gs.units[u].damage > 0 {
			cx.gs.units[u].animation.queued_kind = 1;
		}
	}

	/// A transport's passengers set down at (x, y): all of them, or for the
	/// screen player outside a network game the one chosen (none, all, or
	/// one by its experience, hit points and name). The walk's next slot and
	/// the labels' numbers are locals of the frame. 0.
	pub fn disembark_passengers(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> i32 {
		let t = unit;
		let mut next = 0;
		let mut hp = [0u8; 80];
		let mut max_hp = [0u8; 80];
		let mut form = Popup::new(cx, PopupKind::shared);
		let all = |cx: &mut Cx<'_>, next: &mut i32| {
			let mut stop = false;
			while Unit::can_disembark_anything(cx.gs, t, x, y) {
				if stop {
					return;
				}
				let (tx, ty) = (cx.gs.units[t].x, cx.gs.units[t].y);
				if !cx.gs.scenario.map.in_bounds(tx, ty) {
					continue;
				}
				let t_id = cx.gs.units[t].id;
				let tile = tile_at(cx.gs, tx, ty);
				let mut id = Stack { next: &mut *next }.first(cx.gs, tile);
				while id != -1 {
					if let Some(v) = find_unit(cx.gs, id)
						&& cx.gs.units[v].container == t_id
					{
						let v_id = cx.gs.units[v].id;
						if is_multiplayer(cx.gs) && MpObject::unit_busy(cx.gs, v_id) as u8 != 0 {
							stop = true;
						} else {
							Unit::disembark(cx, v, x, y);
						}
						if is_multiplayer(cx.gs) {
							cx.ui.send_unit_moved(cx.gs, cx.es, v, 0);
						}
					}
					id = Stack { next: &mut *next }.after(cx.gs);
				}
			}
		};
		if cx.gs.units[t].owner != cx.ui.screen_player() || is_multiplayer(cx.gs) {
			all(cx, &mut next);
			form.release(cx);
			return 0;
		}

		// The screen player chooses: none, all, or one by its label.
		form.text(cx, str_disembark.get(), none as i32, None, 0);
		let mut found = false;
		let (tx, ty, t_id) = (cx.gs.units[t].x, cx.gs.units[t].y, cx.gs.units[t].id);
		let mut id = first_unit_at(cx.gs, tx, ty, &mut next);
		while id != -1 {
			if let Some(v) = find_unit(cx.gs, id)
				&& cx.gs.units[v].container == t_id
				&& passenger_may_land(cx.gs, v, x, y)
			{
				found = true;
				cx.es.temp_str[0] = 0;
				// A fighting unit's experience and, outside an army, its hit
				// points: "Veteran (3/4) ".
				if Unit::attack_strength(cx.gs, v) > 0 || Unit::defence_strength(cx.gs, v) > 0 {
					let level = cx.gs.units[v].experience;
					let name = scenario::record(&cx.gs.scenario.experience, level).name;
					append(cx, name.view());
					append(cx, str_space.get());
					let army = find_unit(cx.gs, cx.gs.units[v].container);
					let in_army =
						army.is_some_and(|a| Unit::has_ability(cx.gs, a, UnitType::army as i32));
					if !in_army {
						append(cx, str_open_paren.get());
						let left = Unit::max_hit_points(cx.gs, v) - cx.gs.units[v].damage;
						let clamped = clamp_int(left, 0, most_hp) as u32;
						write_decimal(&mut hp, clamped as i32);
						append(cx, &hp);
						append(cx, str_slash.get());
						write_decimal(&mut max_hp, Unit::max_hit_points(cx.gs, v));
						append(cx, &max_hp);
						append(cx, str_close_paren.get());
						append(cx, str_space.get());
					}
				}
				let name = name_of(cx.gs, v);
				append(cx, &name);
				append(cx, str_dot.get());
				let text = cx.es.temp_str.view().to_vec();
				let v_id = cx.gs.units[v].id;
				form.add_choice(cx, &text, v_id + choice_ids);
			}
			id = Stack { next: &mut next }.after(cx.gs);
		}
		if !found {
			form.release(cx);
			return 0;
		}
		let choice = form.show(cx);
		if choice == choose_none {
			form.release(cx);
			return 0;
		}
		if choice <= choose_all {
			all(cx, &mut next);
			form.release(cx);
			return 0;
		}
		if let Some(v) = find_unit(cx.gs, choice - choice_ids) {
			Unit::disembark(cx, v, x, y);
		}
		form.release(cx);
		0
	}

	/// The units it carries dropped at (x, y), each by its own airdrop, then
	/// the aircraft's pause where the screen shows it, and its moves.
	pub fn airdrop_passengers(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(v) = cx.gs.unit_list.object(i)
				&& cx.gs.units[v].container == cx.gs.units[u].id
			{
				Unit::airdrop(cx, v, x, y);
			}
			i += 1;
		}
		if cx.ui.watches(cx.gs, x, y, u) && !is_multiplayer(cx.gs) {
			cx.ui.wait(cx.gs, cx.es, drop_pause as i32, false);
		}
		cx.gs.units[u].moves_used += road_rate(cx.gs);
	}

	/// An aircraft drops its passengers after its flight over the tile; a unit
	/// that shows its drop lands with its animation; a network game sends the
	/// drop instead, where it is this machine's.
	pub fn airdrop(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		let watched = |cx: &Cx<'_>| cx.ui.watches(cx.gs, x, y, u) || is_multiplayer(cx.gs);
		let r#type = cx.gs.units[u].r#type;
		if scenario::unit_type(cx.gs, r#type).unit_class == air {
			if Unit::try_flying_over_tile(cx, u, x, y) {
				return;
			}
			if watched(cx) {
				if is_multiplayer(cx.gs) {
					if sends_for(cx, u) {
						unit_action(cx, u, action_air_drop, x, y);
					}
					return;
				}
				Unit::animate_air_drop(cx, u, x, y);
			}
			Unit::airdrop_passengers(cx, u, x, y);
			return;
		}
		if watched(cx)
			&& scenario::unit_type(cx.gs, r#type).actions[1] & airdrop_action != 0
			&& cx.gs.units[u].container == -1
		{
			if is_multiplayer(cx.gs) {
				if sends_for(cx, u) {
					unit_action(cx, u, action_paradrop, x, y);
				}
				return;
			}
			Unit::animate_paradrop(cx, u, x, y);
		}
		Unit::land_airdrop(cx, u, x, y);
	}

	/// A drop onto water or another's held tile fails (AIRDROPFAILED to its
	/// owner at the screen) and the unit is gone; else it moves there, told
	/// (MADEAIRDROP) to the screen player where it sees the tile, or every drop
	/// with the game's debug bit, and spends its moves.
	pub fn land_airdrop(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		let message = |cx: &mut Cx<'_>, key: &[u8]| cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
		let fail = |cx: &mut Cx<'_>| {
			if cx.gs.units[u].owner == cx.ui.screen_player() {
				message(cx, str_airdrop_failed.get());
			}
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[u].id;
				cx.ui.despawn(cx.gs, cx.es, id, 0, 1, 0, 0, 0);
			} else {
				Unit::despawn(cx, u, 0, true, false, false, false, false, false);
			}
		};
		if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() != 0 {
			fail(cx);
			return;
		}
		let holder = holder_at(cx.gs, x, y, -1, true);
		if holder != -1 && holder != cx.gs.units[u].owner {
			fail(cx);
			return;
		}
		let owner = cx.gs.units[u].owner;
		if owner != cx.ui.screen_player() && (screen_sees(cx, x, y) || shows_all(cx.gs)) {
			let adjective = Player::civ_adjective(cx.gs, owner);
			text_param_string(cx.es, 0, &adjective, none as i32, none as i32);
			message(cx, str_made_airdrop.get());
		}
		Unit::r#move(cx, u, x, y);
		cx.gs.units[u].moves_used = Unit::max_move_points(cx.gs, u);
	}

	/// The city or airbase it leaves marked as airlifted from this turn, then
	/// the move, which spends its moves.
	pub fn airlift(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if let Some(city) = city_at(cx.gs, ux, uy) {
			cx.gs.cities[city].status |= airlifted;
		} else if cx.gs.tiles[tile_at(cx.gs, ux, uy)].has_airfield(0) != 0 {
			let id = cx.gs.tiles[tile_at(cx.gs, ux, uy)].get_building();
			if let Some(base) = cx.gs.airbase_list.object(i32::from(id)) {
				cx.gs.map_buildings[base].airlifted = 1;
			}
		}
		Unit::r#move(cx, u, x, y);
		cx.gs.units[u].moves_used = Unit::max_move_points(cx.gs, u);
	}

	/// The move, a road move's cost, and outside a city or its owner's
	/// airbase the carrier it lands on (a network game sends it, where it is
	/// this machine's), as a passenger, or a unit of an army.
	pub fn rebase(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		Unit::r#move(cx, u, x, y);
		cx.gs.units[u].moves_used += road_rate(cx.gs);
		let tile = tile_at(cx.gs, x, y);
		if cx.gs.tiles[tile].has_city() {
			return;
		}
		let owner = cx.gs.units[u].owner;
		if cx.gs.tiles[tile].has_airfield(0) != 0
			&& cx.gs.tiles[tile].building_owner(cx.gs) == owner
		{
			return;
		}
		let Some(carrier) = Unit::select_transport(cx, u, x, y, true) else {
			return;
		};
		if is_multiplayer(cx.gs) {
			let owner = cx.gs.units[u].owner;
			if owner != cx.ui.screen_player()
				&& (player_is_human(cx.gs, player(cx.gs, owner as u32).id)
					|| !is_multiplayer_host(cx.gs))
			{
				return;
			}
			let (id, carrier_id) = (cx.gs.units[u].id, cx.gs.units[carrier].id);
			cx.ui.send_rebase(cx.gs, cx.es, id, carrier_id);
			return;
		}
		cx.gs.units[u].container = cx.gs.units[carrier].id;
		Unit::set_state(cx, u, loaded);
		if type_has(cx.gs, cx.gs.units[carrier].r#type, UnitType::army) {
			Unit::load_into_army(cx.gs, carrier, u);
		}
	}

	/// The recon's tiles, neighbor_offset's 0 to 24 around (x, y), seen by the
	/// owner; its dx is y's argument slot and its dy a local.
	pub fn air_recon(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		let mut dx = y;
		let mut dy = 0;
		let unit_ = &mut cx.gs.units[u];
		unit_.status |= recon_out;
		unit_.recon_x = x;
		unit_.recon_y = y;
		for k in 0..recon_tiles {
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &cx.gs.scenario.map;
			let nx = wrap_coord(dx + x, map.width, map.wrap_flags & Map::wraps_x != 0);
			let ny = wrap_coord(dy + y, map.height, map.wrap_flags & Map::wraps_y != 0);
			if map.in_bounds(nx, ny) {
				let owner = cx.gs.units[u].owner;
				Player::see_by_air_recon(cx, owner, nx, ny);
			}
		}
		cx.gs.units[u].moves_used = Unit::max_move_points(cx.gs, u);
	}

	/// The recon's tiles unseen by the owner but where another of its units
	/// with a recon out stands.
	pub fn clear_air_recon(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut next = 0;
		let mut dx = 0;
		let mut dy = 0;
		cx.gs.units[u].status &= !recon_out;
		for k in 0..recon_tiles {
			neighbor_offset(k, &mut dx, &mut dy);
			let map = &cx.gs.scenario.map;
			let nx = map.wrap_x(cx.gs.units[u].recon_x + dx);
			let ny = map.wrap_y(cx.gs.units[u].recon_y + dy);
			if !map.in_bounds(nx, ny) {
				continue;
			}
			let mut other = false;
			let owner = cx.gs.units[u].owner;
			let tile = tile_at(cx.gs, nx, ny);
			let mut id = Stack { next: &mut next }.first(cx.gs, tile);
			while id != -1 {
				if let Some(v) = find_unit(cx.gs, id) {
					let v = &cx.gs.units[v];
					if v.owner == owner && v.status & recon_out != 0 {
						other = true;
						break;
					}
				}
				id = Stack { next: &mut next }.after(cx.gs);
			}
			if !other {
				Player::unsee_by_air_recon(cx, owner, nx, ny);
			}
		}
		cx.gs.units[u].recon_x = -1;
		cx.gs.units[u].recon_y = -1;
	}

	/// A strike on a city: war on its owner confirmed (and declared on a
	/// computer's outside a network game), the flight over its tile, the
	/// animation where the screen shows it, a bombard of its buildings where it
	/// has any, else of its people, a second one on a draw of 0 in 32, and the
	/// unit's attack and a road move's cost.
	pub fn precision_strike(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let u = unit;
		let Some(city) = city_at(cx.gs, x, y) else {
			return;
		};
		let owner = i32::from(cx.gs.cities[city].owner);
		if !is_multiplayer(cx.gs) && !Unit::confirm_war(cx, u, owner, true) {
			return;
		}
		let unit_owner = cx.gs.units[u].owner;
		if is_multiplayer(cx.gs) && !player_is_human(cx.gs, player(cx.gs, unit_owner as u32).id) {
			let city_owner = i32::from(cx.gs.cities[city].owner);
			Player::declare_war(cx, unit_owner, city_owner, 0);
		}
		let city_owner = i32::from(cx.gs.cities[city].owner);
		Unit::may_declare_war(cx, u, city_owner, true);
		if Unit::try_flying_over_tile(cx, u, x, y) {
			return;
		}
		if cx.ui.watches(cx.gs, x, y, u) {
			Unit::animate_strike(cx, u, x, y);
		}
		let bombard = |cx: &mut Cx<'_>| {
			let buildings = City::has_improvements(cx.gs, city);
			Fighter::bombard_city(cx, u, city, i32::from(buildings), 0);
		};
		bombard(cx);
		if draw(cx.gs, second_strike) == 0 {
			bombard(cx);
		}
		cx.gs.units[u].status |= has_attacked;
		cx.gs.units[u].moves_used += road_rate(cx.gs);
	}

	/// Whether an aircraft flying over (x, y) is brought down, by the city's
	/// SAMs, the flak of the enemy units there, or an interceptor. The walk's
	/// next slot is a local.
	pub fn try_flying_over_tile(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		let u = unit;
		let mut next = 0;
		let enemy_of =
			|gs: &GameState, v: UnitRef| Player::is_enemy_unit(gs, gs.units[v].owner, u) != 0;
		// The RULE's chance of an interception, of a stealth aircraft's apart.
		let intercepted = |gs: &mut GameState| {
			let chance = if type_or_army_has(gs, u, UnitType::stealth) {
				gs.scenario.rules.stealth_intercept_chance
			} else {
				gs.scenario.rules.air_intercept_chance
			};
			draw(gs, percent) < chance
		};
		// Brought down: shown where the screen sees it, told to its owner at the
		// screen, and gone; a network game sends the action instead, where it is
		// this machine's.
		let shot_down = |cx: &mut Cx<'_>, action: u32, key: &[u8]| {
			if is_multiplayer(cx.gs) {
				if sends_for(cx, u) {
					unit_action(cx, u, action, x, y);
				}
				return true;
			}
			let screen = cx.ui.screen_player();
			let seen = screen_sees(cx, x, y) && Unit::is_visible_to(cx.gs, u, screen, 1);
			if seen || shows_all(cx.gs) {
				Unit::animate_interception(cx, u, x, y);
			}
			if cx.gs.units[u].owner == cx.ui.screen_player() {
				cx.ui.map_message(cx.gs, cx.es, x, y, key, 0);
			}
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[u].id;
				cx.ui.despawn(cx.gs, cx.es, id, 0, 0, 1, 0, 0);
			} else {
				Unit::despawn(cx, u, 0, false, true, false, false, false, false);
			}
			true
		};

		// The city's SAMs: a chance, a road move's cost, then a draw against the
		// aircraft's defence.
		if let Some(city) = city_at(cx.gs, x, y)
			&& Player::is_enemy_unit(cx.gs, i32::from(cx.gs.cities[city].owner), u) != 0
		{
			let sam = City::air_defence(cx.gs, city);
			if sam > 0 && intercepted(cx.gs) {
				cx.gs.units[u].moves_used += road_rate(cx.gs);
				let limit = (Unit::defence_strength(cx.gs, u) + sam) as u32;
				let roll = draw(cx.gs, limit);
				if roll < Unit::defence_strength(cx.gs, u) {
					return true;
				}
				return shot_down(cx, action_sam, str_air_sam_intercepted.get());
			}
		}

		// The flak of the four enemy units on the tile with the best air
		// defence: each an aircraft's draw against its experience and
		// defence.
		for i in 0..flak_slots as usize {
			cx.gs.flak_units[i] = None;
		}
		if cx.gs.scenario.map.in_bounds(x, y) {
			let tile = tile_at(cx.gs, x, y);
			let mut id = Stack { next: &mut next }.first(cx.gs, tile);
			while id != -1 {
				if let Some(v) = find_unit(cx.gs, id)
					&& enemy_of(cx.gs, v)
					&& scenario::unit_type(cx.gs, cx.gs.units[v].r#type).air_defence > 0
				{
					let defence = |gs: &GameState, w: UnitRef| {
						scenario::unit_type(gs, gs.units[w].r#type).air_defence
					};
					let mut i = 0;
					while i < flak_slots as usize && cx.gs.flak_units[i].is_some() {
						i += 1;
					}
					let mut place = Some(i);
					if i == flak_slots as usize {
						i = 0;
						while i < flak_slots as usize {
							let held = cx.gs.flak_units[i].expect("a full slot");
							if defence(cx.gs, held) < defence(cx.gs, v) {
								break;
							}
							i += 1;
						}
						place = (i != flak_slots as usize).then_some(i);
					}
					if let Some(i) = place {
						cx.gs.flak_units[i] = Some(v);
					}
				}
				id = Stack { next: &mut next }.after(cx.gs);
			}
		}
		for i in 0..flak_slots as usize {
			let Some(gun) = cx.gs.flak_units[i] else {
				continue;
			};
			let experience = cx.gs.units[u].experience + 1;
			let odds = Unit::defence_strength(cx.gs, u) * experience * 5;
			let defence = scenario::unit_type(cx.gs, cx.gs.units[gun].r#type).air_defence;
			if draw(cx.gs, (defence + odds) as u32) >= odds {
				return shot_down(cx, action_flak, str_air_flak_intercepted.get());
			}
		}

		// The interceptors: an enemy aircraft on air superiority with moves left
		// within half its range (at least 1, none for no range) of (x, y), on a
		// chance; it spends its moves and fights the aircraft.
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let at = i;
			i += 1;
			let Some(v) = cx.gs.unit_list.object(at) else {
				continue;
			};
			if !enemy_of(cx.gs, v) {
				continue;
			}
			let vt = scenario::unit_type(cx.gs, cx.gs.units[v].r#type);
			if vt.unit_class != air
				|| cx.gs.units[v].state != air_superiority
				|| !inlined_moves_left(cx.gs, v)
			{
				continue;
			}
			let range = vt.operational_range;
			let reach = if range != 0 { (range / 2).max(1) } else { 0 };
			let (vx, vy) = (cx.gs.units[v].x, cx.gs.units[v].y);
			if !PathFinder::in_range(cx.gs, vx, vy, x, y, reach) {
				continue;
			}
			if !intercepted(cx.gs) {
				continue;
			}
			cx.gs.units[u].moves_used += road_rate(cx.gs);
			cx.gs.units[v].moves_used = Unit::max_move_points(cx.gs, v);
			Unit::set_state(cx, v, 0);
			if is_multiplayer(cx.gs) {
				if sends_for(cx, u) {
					let (v_id, u_id) = (cx.gs.units[v].id, cx.gs.units[u].id);
					cx.ui.send_interception(cx.gs, cx.es, v_id, u_id, x, y);
				}
				return true;
			}
			Fighter::air_combat(cx, v, u, x, y);
			return true;
		}
		false
	}
}

/// Whether a passenger may land on (x, y) as the screen player's choice
/// lists it: anywhere off the map or on its own tile, else onto passable
/// terrain with moves left that no other player holds, or holds against
/// an attack from the sea it can make.
fn passenger_may_land(gs: &mut GameState, v: UnitRef, x: i32, y: i32) -> bool {
	if gs.scenario.map.in_bounds(x, y) && !gs.units[v].is_at(x, y) {
		let terrain = gs.tiles[tile_at(gs, x, y)].terrain_type();
		if Unit::terrain_impassable(gs, v, terrain) {
			return false;
		}
		if Unit::moves_left(gs, v) <= 0 {
			return false;
		}
		let holder = holder_at(gs, x, y, -1, true);
		if holder != -1 && holder != gs.units[v].owner && !Unit::can_attack_ashore(gs, v, false) {
			return false;
		}
	}
	true
}
