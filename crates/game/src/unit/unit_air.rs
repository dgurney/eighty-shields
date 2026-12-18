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
	STR_AIR_FLAK_INTERCEPTED, STR_AIR_SAM_INTERCEPTED, STR_CLOSE_PAREN, STR_DOT, STR_OPEN_PAREN,
	STR_SLASH, STR_SPACE,
};
use civ3_base::text::cstr;
use civ3_base::x86::bit;
use civ3_engine::animation::Animation;
use civ3_engine::graphics::snippets::text_param_string;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::City;
use crate::game::clamp_int;
use crate::interface::{Popup, PopupKind};
use crate::map::Civ3World;
use crate::map::map::{city_at, first_unit_at, neighbor_offset};
use crate::map::occupancy::holder_at;
use crate::map::wrap_coord;
use crate::net::civ3_peer::Civ3Peer;
use crate::net::multiplayer::{is_multiplayer, is_multiplayer_host};
use crate::player::Leader;
use crate::state::game::player_is_human;
use crate::state::map::tile_at;
use crate::state::units::Stack;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::target_finder::TargetFinder;
use crate::unit::{Unit, UnitRef};

const STR_AIRDROP_FAILED: &[u8] = b"AIRDROPFAILED";
const STR_DISEMBARK: &[u8] = b"DISEMBARK";
const STR_MADE_AIRDROP: &[u8] = b"MADEAIRDROP";

const NONE: u32 = 0xFFFF_FFFF;
/// The unit's status bits: has attacked (or struck), and has an air recon
/// out.
const HAS_ATTACKED: u32 = 4;
const RECON_OUT: u32 = 8;
/// A loaded passenger is fortified.
const LOADED: i32 = Unit::FORTIFIED;
/// The air class (UnitPrototype::unit_class), and the type's action of an
/// airdrop (actions[1] bit 5), whose units show theirs.
const AIR: i32 = 2;
const AIRDROP_ACTION: u32 = 0x20;
/// The tiles an air recon sees: neighbor_offset's 0 to 24.
const RECON_TILES: i32 = 25;
/// The interceptions' draws: of 100 against the RULE's chance, and a
/// precision strike's second bombard, by 32, on a draw of 0.
const PERCENT: u32 = 100;
const SECOND_STRIKE: u32 = 0x20;
/// The network game's unit actions (mp_send_animation's kind): an SAM's
/// interception, an airdrop of an aircraft, of a paratrooper, and flak's.
const ACTION_SAM: u32 = 5;
const ACTION_AIR_DROP: u32 = 7;
const ACTION_PARADROP: u32 = 8;
const ACTION_FLAK: u32 = 9;
/// The main screen's wait after an aircraft's airdrop, and the game's debug
/// bits that show other players' fights (Game::debug_bits), cleared in a
/// network game.
const DROP_PAUSE: u32 = 500;
const DEBUG_SHOW: u32 = 8;
const DEBUG_NETWORK: u32 = 0xc;
/// The popup's choices: none, all, then each unit by its id plus 2.
const CHOOSE_NONE: i32 = 0;
const CHOOSE_ALL: i32 = 1;
const CHOICE_IDS: i32 = 2;
/// The labels' numbers: hit points up to 9999.
const MOST_HP: i32 = 9999;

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
fn type_or_army_has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	let of_army = Unit::army_type(gs, unit);
	if type_has(gs, gs.units[unit].r#type, ability) {
		return true;
	}
	of_army != -1 && type_has(gs, of_army, ability)
}
fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xffff
}
/// Whether it has moves left: its moves less those used, above 0.
fn inlined_moves_left(gs: &GameState, unit: UnitRef) -> bool {
	let used = gs.units[unit].moves_used;
	Unit::max_move_points(gs, unit) - used > 0
}
/// Whether the screen player sees (x, y) now: the first of the tile's bits
/// by its index, the others by tile_at.
fn screen_sees(cx: &Cx<'_>, x: i32, y: i32) -> bool {
	let tile = &cx.gs.tiles[tile_at(cx.gs, x, y)];
	(tile.visible[0] | tile.visible_by_recon | tile.visible[2] | tile.visible[1])
		& bit(screen_id(cx))
		!= 0
}
/// Whether a network game's message of another player's unit is this
/// machine's to send: the host's, of a computer's unit.
fn sends_for(cx: &Cx<'_>, unit: UnitRef) -> bool {
	let owner = cx.gs.units[unit].owner;
	if owner == cx.ui.screen_player() {
		return true;
	}
	is_multiplayer_host(cx.gs) && !player_is_human(cx.gs, player(cx.gs, owner as u32).id)
}
fn unit_action(cx: &mut Cx<'_>, unit: UnitRef, kind: u32, x: i32, y: i32) {
	let id = cx.gs.units[unit].id;
	cx.ui.send_animation(
		cx.gs,
		cx.es,
		id,
		0,
		NONE as i32,
		0,
		kind as i32,
		x,
		y,
		0,
		NONE as i32,
	);
}
/// The game's debug bit of showing others' fights, which a network game
/// clears first.
fn shows_all(gs: &mut GameState) -> bool {
	if is_multiplayer(gs) {
		gs.game.debug_bits &= !DEBUG_NETWORK;
	}
	gs.game.debug_bits & DEBUG_SHOW != 0
}

/// The game's temporary string, appended to as the original inlines
/// strcat.
fn append(cx: &mut Cx<'_>, s: &[u8]) {
	cx.es.temp_str.append(cstr::view(s));
}

/// Its owner's name of the unit: its own, or its type's.
fn name_of(gs: &GameState, unit_ref: UnitRef) -> Vec<u8> {
	let unit = &gs.units[unit_ref];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

impl Unit {
	/// Its boarding of a transport, as a passenger, or of an army that
	/// carries it, as one of its units.
	pub fn board_transport(cx: &mut Cx<'_>, unit: UnitRef, transport: UnitRef) {
		let id = cx.gs.units[transport].id;
		cx.gs.units[unit].container = id;
		Unit::set_orders(cx, unit, LOADED);
		if type_has(cx.gs, cx.gs.units[transport].r#type, UnitPrototype::ARMY) {
			Unit::add_army_unit(cx.gs, transport, unit);
		}
	}

	/// Apply the same landing check as the passenger selection list.
	pub fn exit_transport(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		if Unit::can_exit_transport(cx.gs, unit, x, y) {
			let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			if cx.gs.scenario.map.in_bounds(x, y) && !(ux == x && uy == y) {
				let direction = cx.gs.scenario.map.neighbor_index(ux, uy, x, y, 9);
				Unit::ai_move_unit(cx, unit, direction, false);
			} else {
				cx.gs.units[unit].container = -1;
				Unit::set_orders(cx, unit, Unit::NO_ORDERS);
				Unit::ai_exit_transport(cx.gs, unit, ux, uy);
			}
		}
		if Unit::max_hit_points(cx.gs, unit) - cx.gs.units[unit].damage > 0 {
			cx.gs.units[unit]
				.animation
				.status
				.set_required_animation(Animation::IDLE);
		}
	}

	/// A transport's passengers set down at (x, y): all of them, or for the
	/// screen player outside a network game the one chosen (none, all, or
	/// one by its experience, hit points and name). The walk's next slot and
	/// the labels' numbers are locals of the frame.
	pub fn unload_transport(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let mut next = 0;
		let mut hp = [0u8; 80];
		let mut max_hp = [0u8; 80];
		let mut form = Popup::new(cx, PopupKind::Shared);
		let all = |cx: &mut Cx<'_>, next: &mut i32| {
			let mut stop = false;
			while Unit::can_unload_transport(cx.gs, unit, x, y) {
				if stop {
					return;
				}
				let (tx, ty) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				if !cx.gs.scenario.map.in_bounds(tx, ty) {
					continue;
				}
				let t_id = cx.gs.units[unit].id;
				let tile = tile_at(cx.gs, tx, ty);
				let mut id = Stack { next: &mut *next }.first(cx.gs, tile);
				while id != -1 {
					if let Some(other_unit) = find_unit(cx.gs, id)
						&& cx.gs.units[other_unit].container == t_id
					{
						let v_id = cx.gs.units[other_unit].id;
						if is_multiplayer(cx.gs) && Civ3Peer::is_in_combat(cx.gs, v_id) != 0 {
							stop = true;
						} else {
							Unit::exit_transport(cx, other_unit, x, y);
						}
						if is_multiplayer(cx.gs) {
							cx.ui.send_unit_upkeep(cx.gs, cx.es, other_unit, 0);
						}
					}
					id = Stack { next: &mut *next }.after(cx.gs);
				}
			}
		};
		if cx.gs.units[unit].owner != cx.ui.screen_player() || is_multiplayer(cx.gs) {
			all(cx, &mut next);
			form.release(cx);
			return;
		}

		// The screen player chooses: none, all, or one by its label.
		form.text(cx, STR_DISEMBARK, NONE as i32, None, 0);
		let mut found = false;
		let (tx, ty, t_id) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].id,
		);
		let mut id = first_unit_at(cx.gs, tx, ty, &mut next);
		while id != -1 {
			if let Some(other_unit) = find_unit(cx.gs, id)
				&& cx.gs.units[other_unit].container == t_id
				&& Unit::can_exit_transport(cx.gs, other_unit, x, y)
			{
				found = true;
				cx.es.temp_str[0] = 0;
				// A fighting unit's experience and, outside an army, its hit
				// points: "Veteran (3/4) ".
				if Unit::attack_strength(cx.gs, other_unit) > 0
					|| Unit::defence_strength(cx.gs, other_unit) > 0
				{
					let level = cx.gs.units[other_unit].experience;
					let name = scenario::record(cx.gs.scenario.experience.as_deref(), level).name;
					append(cx, name.view());
					append(cx, STR_SPACE.get());
					let army = find_unit(cx.gs, cx.gs.units[other_unit].container);
					let in_army = army
						.is_some_and(|a| Unit::has_ability(cx.gs, a, UnitPrototype::ARMY as i32));
					if !in_army {
						append(cx, STR_OPEN_PAREN.get());
						let left = Unit::max_hit_points(cx.gs, other_unit)
							- cx.gs.units[other_unit].damage;
						write_decimal(&mut hp, clamp_int(left, 0, MOST_HP));
						append(cx, &hp);
						append(cx, STR_SLASH.get());
						write_decimal(&mut max_hp, Unit::max_hit_points(cx.gs, other_unit));
						append(cx, &max_hp);
						append(cx, STR_CLOSE_PAREN.get());
						append(cx, STR_SPACE.get());
					}
				}
				let name = name_of(cx.gs, other_unit);
				append(cx, &name);
				append(cx, STR_DOT.get());
				let text = cx.es.temp_str.view().to_vec();
				let v_id = cx.gs.units[other_unit].id;
				form.add_choice(cx, &text, v_id + CHOICE_IDS);
			}
			id = Stack { next: &mut next }.after(cx.gs);
		}
		if found {
			match form.show(cx) {
				CHOOSE_NONE => {}
				choice if choice <= CHOOSE_ALL => all(cx, &mut next),
				choice => {
					if let Some(v) = find_unit(cx.gs, choice - CHOICE_IDS) {
						Unit::exit_transport(cx, v, x, y);
					}
				}
			}
		}
		form.release(cx);
	}

	/// The units it carries dropped at (x, y), each by its own airdrop, then
	/// the aircraft's pause where the screen shows it, and its moves.
	pub fn helicopter_post_draw(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			if let Some(v) = cx.gs.unit_list.object(i)
				&& cx.gs.units[v].container == cx.gs.units[unit].id
			{
				Unit::airdrop(cx, v, x, y);
			}
			i += 1;
		}
		if cx.ui.watches(cx.gs, x, y, unit) && !is_multiplayer(cx.gs) {
			cx.ui.wait(cx.gs, cx.es, DROP_PAUSE as i32, false);
		}
		cx.gs.units[unit].moves_used += road_rate(cx.gs);
	}

	/// An aircraft drops its passengers after its flight over the tile; a unit
	/// that shows its drop lands with its animation; a network game sends the
	/// drop instead, where it is this machine's.
	pub fn airdrop(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let watched = |cx: &Cx<'_>| cx.ui.watches(cx.gs, x, y, unit) || is_multiplayer(cx.gs);
		let r#type = cx.gs.units[unit].r#type;
		if scenario::unit_type(cx.gs, r#type).unit_class == AIR {
			if Unit::try_flying_over_tile(cx, unit, x, y) {
				return;
			}
			if watched(cx) {
				if is_multiplayer(cx.gs) {
					if sends_for(cx, unit) {
						unit_action(cx, unit, ACTION_AIR_DROP, x, y);
					}
					return;
				}
				Unit::draw_helicopter_drop(cx, unit, x, y);
			}
			Unit::helicopter_post_draw(cx, unit, x, y);
			return;
		}
		if watched(cx)
			&& scenario::unit_type(cx.gs, r#type).actions[1] & AIRDROP_ACTION != 0
			&& cx.gs.units[unit].container == -1
		{
			if is_multiplayer(cx.gs) {
				if sends_for(cx, unit) {
					unit_action(cx, unit, ACTION_PARADROP, x, y);
				}
				return;
			}
			Unit::draw_paratrooper_drop(cx, unit, x, y);
		}
		Unit::paratrooper_post_draw(cx, unit, x, y);
	}

	/// A drop onto water or another's held tile fails (AIRDROPFAILED to its
	/// owner at the screen) and the unit is gone; else it moves there, told
	/// (MADEAIRDROP) to the screen player where it sees the tile, or every drop
	/// with the game's debug bit, and spends its moves.
	pub fn paratrooper_post_draw(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let message = |cx: &mut Cx<'_>, key: &[u8]| cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
		let fail = |cx: &mut Cx<'_>| {
			if cx.gs.units[unit].owner == cx.ui.screen_player() {
				message(cx, STR_AIRDROP_FAILED);
			}
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[unit].id;
				cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 1, 0, 0, 0);
			} else {
				Unit::kill(cx, unit, 0, true, false, false, false, false, false);
			}
		};
		if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() {
			fail(cx);
			return;
		}
		let holder = holder_at(cx.gs, x, y, -1, true);
		if holder != -1 && holder != cx.gs.units[unit].owner {
			fail(cx);
			return;
		}
		let owner = cx.gs.units[unit].owner;
		if owner != cx.ui.screen_player() && (screen_sees(cx, x, y) || shows_all(cx.gs)) {
			let adjective = Leader::civ_adjective(cx.gs, owner);
			text_param_string(cx.es, 0, &adjective, NONE as i32, NONE as i32);
			message(cx, STR_MADE_AIRDROP);
		}
		Unit::r#move(cx, unit, x, y);
		cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
	}

	/// The city or airbase it leaves marked as airlifted from this turn, then
	/// the move, which spends its moves.
	pub fn airlift(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if let Some(city) = city_at(cx.gs, ux, uy) {
			cx.gs.cities[city].status |= City::AIRLIFTED;
		} else if cx.gs.tiles[tile_at(cx.gs, ux, uy)].has_airfield(0) {
			let id = cx.gs.tiles[tile_at(cx.gs, ux, uy)].satellite_index();
			if let Some(base) = cx.gs.airbase_list.object(i32::from(id)) {
				cx.gs.map_buildings[base].airlifted = 1;
			}
		}
		Unit::r#move(cx, unit, x, y);
		cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
	}

	/// The move, a road move's cost, and outside a city or its owner's
	/// airbase the carrier it lands on (a network game sends it, where it is
	/// this machine's), as a passenger, or a unit of an army.
	pub fn rebase(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		Unit::r#move(cx, unit, x, y);
		cx.gs.units[unit].moves_used += road_rate(cx.gs);
		let tile = tile_at(cx.gs, x, y);
		if cx.gs.tiles[tile].has_city() {
			return;
		}
		let owner = cx.gs.units[unit].owner;
		if cx.gs.tiles[tile].has_airfield(0) && cx.gs.tiles[tile].satellite_owner(cx.gs) == owner {
			return;
		}
		let Some(carrier) = Unit::transport_available(cx, unit, x, y, true) else {
			return;
		};
		if is_multiplayer(cx.gs) {
			let owner = cx.gs.units[unit].owner;
			if owner != cx.ui.screen_player()
				&& (player_is_human(cx.gs, player(cx.gs, owner as u32).id)
					|| !is_multiplayer_host(cx.gs))
			{
				return;
			}
			let (id, carrier_id) = (cx.gs.units[unit].id, cx.gs.units[carrier].id);
			cx.ui.send_load_transport(cx.gs, cx.es, id, carrier_id);
			return;
		}
		cx.gs.units[unit].container = cx.gs.units[carrier].id;
		Unit::set_orders(cx, unit, LOADED);
		if type_has(cx.gs, cx.gs.units[carrier].r#type, UnitPrototype::ARMY) {
			Unit::add_army_unit(cx.gs, carrier, unit);
		}
	}

	/// The recon's tiles, neighbor_offset's 0 to 24 around (x, y), seen by the
	/// owner; its dx is y's argument slot and its dy a local.
	pub fn recon_on(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let unit_ = &mut cx.gs.units[unit];
		unit_.status |= RECON_OUT;
		unit_.recon_x = x;
		unit_.recon_y = y;
		for k in 0..RECON_TILES {
			let (dx, dy) = neighbor_offset(k);
			let map = &cx.gs.scenario.map;
			let nx = wrap_coord(dx + x, map.width, map.wrap_flags & Civ3World::WRAPS_X != 0);
			let ny = wrap_coord(dy + y, map.height, map.wrap_flags & Civ3World::WRAPS_Y != 0);
			if map.in_bounds(nx, ny) {
				let owner = cx.gs.units[unit].owner;
				Leader::see_by_air_recon(cx, owner, nx, ny);
			}
		}
		cx.gs.units[unit].moves_used = Unit::max_move_points(cx.gs, unit);
	}

	/// The recon's tiles unseen by the owner but where another of its units
	/// with a recon out stands.
	pub fn recon_off(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut next = 0;
		cx.gs.units[unit].status &= !RECON_OUT;
		for k in 0..RECON_TILES {
			let (dx, dy) = neighbor_offset(k);
			let map = &cx.gs.scenario.map;
			let nx = map.wrap_x(cx.gs.units[unit].recon_x + dx);
			let ny = map.wrap_y(cx.gs.units[unit].recon_y + dy);
			if !map.in_bounds(nx, ny) {
				continue;
			}
			let mut other = false;
			let owner = cx.gs.units[unit].owner;
			let tile = tile_at(cx.gs, nx, ny);
			let mut id = Stack { next: &mut next }.first(cx.gs, tile);
			while id != -1 {
				if let Some(v) = find_unit(cx.gs, id) {
					let v = &cx.gs.units[v];
					if v.owner == owner && v.status & RECON_OUT != 0 {
						other = true;
						break;
					}
				}
				id = Stack { next: &mut next }.after(cx.gs);
			}
			if !other {
				Leader::unsee_by_air_recon(cx, owner, nx, ny);
			}
		}
		cx.gs.units[unit].recon_x = -1;
		cx.gs.units[unit].recon_y = -1;
	}

	/// A strike on a city: war on its owner confirmed (and declared on a
	/// computer's outside a network game), the flight over its tile, the
	/// animation where the screen shows it, a bombard of its buildings where it
	/// has any, else of its people, a second one on a draw of 0 in 32, and the
	/// unit's attack and a road move's cost.
	pub fn precision_bomb(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) {
		let Some(city) = city_at(cx.gs, x, y) else {
			return;
		};
		let owner = i32::from(cx.gs.cities[city].owner);
		if !is_multiplayer(cx.gs) && !Unit::act_of_aggression(cx, unit, owner, true) {
			return;
		}
		let unit_owner = cx.gs.units[unit].owner;
		if is_multiplayer(cx.gs) && !player_is_human(cx.gs, player(cx.gs, unit_owner as u32).id) {
			let city_owner = i32::from(cx.gs.cities[city].owner);
			Leader::declare_war(cx, unit_owner, city_owner, 0);
		}
		let city_owner = i32::from(cx.gs.cities[city].owner);
		Unit::do_act_of_aggression(cx, unit, city_owner, true);
		if Unit::try_flying_over_tile(cx, unit, x, y) {
			return;
		}
		if cx.ui.watches(cx.gs, x, y, unit) {
			Unit::draw_bombing_run(cx, unit, x, y);
		}
		let bombard = |cx: &mut Cx<'_>| {
			let buildings = City::has_improvements(cx.gs, city);
			BattleManager::city_artillery(cx, unit, city, i32::from(buildings), 0);
		};
		bombard(cx);
		if draw(cx.gs, SECOND_STRIKE) == 0 {
			bombard(cx);
		}
		cx.gs.units[unit].status |= HAS_ATTACKED;
		cx.gs.units[unit].moves_used += road_rate(cx.gs);
	}

	/// Whether an aircraft flying over (x, y) is brought down, by the city's
	/// SAMs, the flak of the enemy units there, or an interceptor. The walk's
	/// next slot is a local.
	pub fn try_flying_over_tile(cx: &mut Cx<'_>, unit: UnitRef, x: i32, y: i32) -> bool {
		let mut next = 0;
		let enemy_of = |gs: &GameState, other_unit: UnitRef| {
			Leader::at_war_with_unit(gs, gs.units[other_unit].owner, unit) != 0
		};
		// The RULE's chance of an interception, of a stealth aircraft's apart.
		let intercepted = |gs: &mut GameState| {
			let chance = if type_or_army_has(gs, unit, UnitPrototype::STEALTH) {
				gs.scenario.rules.stealth_intercept_chance
			} else {
				gs.scenario.rules.air_intercept_chance
			};
			draw(gs, PERCENT) < chance
		};
		// Brought down: shown where the screen sees it, told to its owner at the
		// screen, and gone; a network game sends the action instead, where it is
		// this machine's.
		let shot_down = |cx: &mut Cx<'_>, action: u32, key: &[u8]| {
			if is_multiplayer(cx.gs) {
				if sends_for(cx, unit) {
					unit_action(cx, unit, action, x, y);
				}
				return true;
			}
			let screen = cx.ui.screen_player();
			let seen = screen_sees(cx, x, y) && Unit::is_visible_to(cx.gs, unit, screen, 1);
			if seen || shows_all(cx.gs) {
				Unit::draw_sam_interception(cx, unit, x, y);
			}
			if cx.gs.units[unit].owner == cx.ui.screen_player() {
				cx.ui.map_message(cx.gs, cx.es, x, y, key, 0);
			}
			if is_multiplayer(cx.gs) {
				let id = cx.gs.units[unit].id;
				cx.ui.send_kill_unit(cx.gs, cx.es, id, 0, 0, 1, 0, 0);
			} else {
				Unit::kill(cx, unit, 0, false, true, false, false, false, false);
			}
			true
		};

		// The city's SAMs: a chance, a road move's cost, then a draw against the
		// aircraft's defence.
		if let Some(city) = city_at(cx.gs, x, y)
			&& Leader::at_war_with_unit(cx.gs, i32::from(cx.gs.cities[city].owner), unit) != 0
		{
			let sam = City::air_defence(cx.gs, city);
			if sam > 0 && intercepted(cx.gs) {
				cx.gs.units[unit].moves_used += road_rate(cx.gs);
				let limit = (Unit::defence_strength(cx.gs, unit) + sam) as u32;
				let roll = draw(cx.gs, limit);
				if roll < Unit::defence_strength(cx.gs, unit) {
					return true;
				}
				return shot_down(cx, ACTION_SAM, STR_AIR_SAM_INTERCEPTED);
			}
		}

		// The flak of the four enemy units on the tile with the best air
		// defence: each an aircraft's draw against its experience and
		// defence.
		cx.gs.flak_units.fill(None);
		if cx.gs.scenario.map.in_bounds(x, y) {
			let tile = tile_at(cx.gs, x, y);
			let mut id = Stack { next: &mut next }.first(cx.gs, tile);
			while id != -1 {
				if let Some(other_unit) = find_unit(cx.gs, id)
					&& enemy_of(cx.gs, other_unit)
					&& scenario::unit_type(cx.gs, cx.gs.units[other_unit].r#type).air_defence > 0
				{
					let defence = |gs: &GameState, w: UnitRef| {
						scenario::unit_type(gs, gs.units[w].r#type).air_defence
					};
					// A free slot, else the first whose unit's air defence is less.
					let slots = &cx.gs.flak_units;
					let place = slots.iter().position(Option::is_none).or_else(|| {
						slots.iter().position(|held| {
							defence(cx.gs, held.expect("a full slot")) < defence(cx.gs, other_unit)
						})
					});
					if let Some(i) = place {
						cx.gs.flak_units[i] = Some(other_unit);
					}
				}
				id = Stack { next: &mut next }.after(cx.gs);
			}
		}
		let guns = cx.gs.flak_units;
		for gun in guns.into_iter().flatten() {
			let experience = cx.gs.units[unit].experience + 1;
			let odds = Unit::defence_strength(cx.gs, unit) * experience * 5;
			let defence = scenario::unit_type(cx.gs, cx.gs.units[gun].r#type).air_defence;
			if draw(cx.gs, (defence + odds) as u32) >= odds {
				return shot_down(cx, ACTION_FLAK, STR_AIR_FLAK_INTERCEPTED);
			}
		}

		// The interceptors: an enemy aircraft on air superiority with moves left
		// within half its range (at least 1, none for no range) of (x, y), on a
		// chance; it spends its moves and fights the aircraft.
		for at in 0..=cx.gs.unit_list.last {
			let Some(v) = cx.gs.unit_list.object(at) else {
				continue;
			};
			if !enemy_of(cx.gs, v) {
				continue;
			}
			let vt = scenario::unit_type(cx.gs, cx.gs.units[v].r#type);
			if vt.unit_class != AIR
				|| cx.gs.units[v].orders != Unit::AIR_SUPERIORITY
				|| !inlined_moves_left(cx.gs, v)
			{
				continue;
			}
			let range = vt.operational_range;
			let reach = if range != 0 { (range / 2).max(1) } else { 0 };
			let (vx, vy) = (cx.gs.units[v].x, cx.gs.units[v].y);
			if !TargetFinder::in_range(cx.gs, vx, vy, x, y, reach) {
				continue;
			}
			if !intercepted(cx.gs) {
				continue;
			}
			cx.gs.units[unit].moves_used += road_rate(cx.gs);
			cx.gs.units[v].moves_used = Unit::max_move_points(cx.gs, v);
			Unit::set_orders(cx, v, Unit::NO_ORDERS);
			if is_multiplayer(cx.gs) {
				if sends_for(cx, unit) {
					let (v_id, u_id) = (cx.gs.units[v].id, cx.gs.units[unit].id);
					cx.ui.send_interception(cx.gs, cx.es, v_id, u_id, x, y);
				}
				return true;
			}
			BattleManager::air_attack(cx, v, unit, x, y);
			return true;
		}
		false
	}
}
