//! A unit's life beyond its moves: upgrades, disbanding, sacrifice,
//! healing, the turn's start, its despawn, and the static ends of the
//! flak's and stealth targets' lists.

use crate::biq::civilization::GameRace;
use crate::biq::tech::Tech;
use civ3_base::FixedString;
use civ3_base::text::cstr;
use civ3_base::x86::bit;
use civ3_engine::animation::Animation;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::unit_art::UnitArt;

use crate::battle_manager::BattleManager;
use crate::biq::unit_type::UnitPrototype;
use crate::city::{City, CityRef};
use crate::game::Game;
use crate::interface::NoticeAction;
use crate::map::map::city_at;
use crate::map::occupancy::holder_at;
use crate::net::civ3_peer::Civ3Peer;
use crate::net::multiplayer::is_multiplayer;
use crate::player::{Culture, Leader};
use crate::replay::ReplaySystem;
use crate::source_literals::{FLOAT_0_51, STR_SUMMARY_GOLDEN_AGE};
use crate::state::game::player_is_human;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::trash_array::{Deferred, deferred_delete};
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef};
use crate::unit_state::FLAK_SLOTS;

const SACRIFICE_CULTURE_RATE: i32 = 20;

const STR_DISBAND_SHIELDS: &[u8] = b"DISBANDSHIELDS";
const STR_JUNGLE_DISEASE: &[u8] = b"UNITJUNGLEDISEASE";
const STR_SACRIFICE_REPORT: &[u8] = b"SACRIFICE_REPORT";
const STR_SHIP_SUNK: &[u8] = b"SHIPSUNK";

const NONE: u32 = 0xFFFF_FFFF;
const LAND: i32 = 0;
const SEA: i32 = 1;
const AIR: i32 = 2;
const SEA_TERRAIN: i32 = 0xc;
const OCEAN: i32 = 0xd;
const JUNGLE: i32 = 8;
const HAS_ATTACKED: u32 = 4;
const RECON_OUT: u32 = 8;
const TURN_BITS: u32 = 0x47;
const HEALED_MOVING: u32 = 1;
const SAFE_SHIPS: u32 = 1;
const HEALS: u32 = 0x100;
const HEALS_LAND: u32 = 2;
const HEALS_SEA: u32 = 0x20000;
const HEALS_AIR: u32 = 0x40000;
const KING_GAMES: u32 = 0x1800;
const REGICIDE_LANDMASS: u32 = 0x800;
const FLAG_GAMES: u32 = 0x24000;
const KILL_SCORE_GAMES: u32 = 0x26000;
const REPLAY_KING: u8 = 7;
const REPLAY_FLAG: u8 = 10;
const WATCH_DEATHS: u32 = 0x10;
const SACRIFICE_TECH: u32 = 0x10_0000;
const MOST_EXPERIENCE: i32 = 2;
const SHIP_LOSS: u32 = 2;
const SHIP_LOSS_TRAIT: u32 = 4;
const JUNGLE_LOSS: u32 = 1000;
const MOST_HP: i32 = 9999;

fn screen_id(cx: &Cx<'_>) -> i32 {
	player(cx.gs, cx.ui.screen_player() as u32).id
}
/// Its own name, or its type's.
fn name_of(gs: &GameState, unit_ref: UnitRef) -> Vec<u8> {
	let unit = &gs.units[unit_ref];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

fn has(gs: &GameState, unit: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, unit, ability as i32)
}
fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
fn class_of(gs: &GameState, unit: UnitRef) -> i32 {
	scenario::unit_type(gs, gs.units[unit].r#type).unit_class
}
fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xffff
}
fn text_param(cx: &mut Cx<'_>, text: &[u8]) {
	text_param_string(cx.es, 0, text, NONE as i32, NONE as i32);
}
fn play_death(cx: &mut Cx<'_>, unit: UnitRef) {
	cx.ui.set_animating(true);
	cx.ui.play_unit(cx.gs, cx.es, unit, Animation::DEATH, false);
	cx.ui.set_animating(false);
}
fn queue_death(gs: &mut GameState, unit: UnitRef) {
	let now = civ3_core::timer::milliseconds();
	let id = gs.units[unit].id;
	mp::queue_animation(gs, id, Animation::DEATH, 0, now, !0, !0, !0, 0);
}
fn hp_left(gs: &GameState, unit: UnitRef) -> i32 {
	let left = Unit::max_hit_points(gs, unit) - gs.units[unit].damage;
	left.clamp(0, MOST_HP)
}
fn redraw_if_explored(cx: &mut Cx<'_>, unit: UnitRef) {
	let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
	if cx.gs.tiles[tile_at(cx.gs, x, y)].explored & bit(screen_id(cx)) != 0 {
		cx.ui.redraw_map();
	}
}
fn add_shields(gs: &mut GameState, city: CityRef, sum: i32) {
	let cost = City::order_cost(gs, city);
	gs.cities[city].shields = if sum < cost {
		sum
	} else {
		City::order_cost(gs, city)
	};
}
fn human(gs: &GameState, player_slot: i32) -> bool {
	player_is_human(gs, player(gs, player_slot as u32).id)
}
/// The player of a race (GameRace::player), -1 where none plays it.
fn race_player(gs: &GameState, race: i32) -> i32 {
	scenario::civilization(gs, race).player(gs)
}
/// A player's treaty with the player of a tile's territory: none with a
/// territory past the 32, of an edited save's tile.
fn treaty(gs: &GameState, player_slot: i32, territory: i32) -> u32 {
	player(gs, player_slot as u32)
		.treaties
		.get(territory as u32 as usize)
		.copied()
		.unwrap_or(0)
}

impl City {
	/// Whether a city grows: it needs no improvement to (C3X's
	/// is_not_pop_capped_or_starving), and its food surplus is not below 0.
	pub fn not_capped_or_starving(gs: &mut GameState, city: CityRef) -> bool {
		if City::requires_improvement_to_grow(gs, city) != -1 {
			return false;
		}
		gs.cities[city].yields[City::FOOD_SURPLUS as usize] >= 0
	}
}

impl Unit {
	/// Its upgrade (paid but for a free one) in the city it stands in: the
	/// new unit, fortified where it was, with its name, experience (at most 2)
	/// and race, its moves spent; what it carried put off and, where the new
	/// one can carry it, aboard; then the old one gone, quietly. The new unit
	/// or none.
	pub fn upgrade(cx: &mut Cx<'_>, unit: UnitRef, free: bool) -> Option<UnitRef> {
		let owner = cx.gs.units[unit].owner;
		if !free {
			let cost = Unit::upgrade_cost(cx.gs, unit);
			let leader = &mut cx.gs.players[owner as u32 as usize];
			let gold = leader.gold_rest + leader.gold_key - cost;
			leader.set_treasury(gold);
		}
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let r#type = match city_at(cx.gs, x, y) {
			Some(city) => {
				let from = cx.gs.units[unit].r#type;
				City::upgrade_type(cx.gs, city, from) as u32
			}
			None => NONE,
		};
		let made = Leader::spawn_unit(
			cx,
			owner,
			r#type as i32,
			x,
			y,
			NONE as i32,
			NONE as i32,
			0,
			0,
			NONE as i32,
		);
		if let Some(made) = made {
			if cx.gs.units[unit].orders == Unit::FORTIFIED {
				Unit::set_orders(cx, made, Unit::NO_ORDERS);
				let animation = &mut cx.gs.units[made].animation;
				if animation.holds_art != 0 {
					animation.status.required_direction = 3;
					animation.status.set_required_animation(Animation::FORTIFY);
				}
				Unit::set_orders(cx, made, Unit::FORTIFIED);
			}
			let from = cx.gs.units[unit].name;
			cstr::copy(cx.gs.units[made].name.data_mut(), from.view());
			let level = cx.gs.units[unit].experience;
			let race = cx.gs.units[unit].race;
			let m = &mut cx.gs.units[made];
			m.experience = level.clamp(0, MOST_EXPERIENCE);
			m.race = race;
			let moves = Unit::max_move_points(cx.gs, made);
			cx.gs.units[made].moves_used = moves;
		}
		let u_id = cx.gs.units[unit].id;
		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let at = i;
			i += 1;
			let Some(v) = cx.gs.unit_list.object(at) else {
				continue;
			};
			if cx.gs.units[v].container != u_id {
				continue;
			}
			Unit::exit_transport(cx, v, NONE as i32, NONE as i32);
			let Some(made) = made else {
				continue;
			};
			if !Unit::can_carry(cx.gs, made, v) {
				continue;
			}
			cx.gs.units[v].container = cx.gs.units[made].id;
			Unit::set_orders(cx, v, Unit::FORTIFIED);
			if type_has(cx.gs, cx.gs.units[made].r#type, UnitPrototype::ARMY) {
				Unit::add_army_unit(cx.gs, made, v);
			}
		}
		Unit::kill(cx, unit, 0, false, false, false, false, true, false);
		made
	}

	/// Its disbanding: a quarter of its cost to the shields of a city it
	/// stands in that takes outside shields (the screen player told), its
	/// death shown (queued for a person in a network game, whose unit stays at
	/// full damage), and it is gone.
	pub fn disband(cx: &mut Cx<'_>, unit: UnitRef) {
		if is_multiplayer(cx.gs) && hp_left(cx.gs, unit) == 0 {
			return;
		}
		let (x, y, owner, r#type) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
			cx.gs.units[unit].r#type,
		);
		if let Some(city) = city_at(cx.gs, x, y)
			&& City::can_add_shields(cx.gs, city)
		{
			let cost = Leader::unit_cost(cx.gs, owner, r#type, false) as u32 as i32;
			let shields = cost / 4;
			if shields > 0 {
				cx.gs.cities[city].status |= City::OUTSIDE_SHIELDS;
				let sum = shields + cx.gs.cities[city].shields;
				add_shields(cx.gs, city, sum);
				if owner == cx.ui.screen_player() {
					let name = name_of(cx.gs, unit);
					text_param(cx, &name);
					text_param_int(cx.es, 0, shields);
					cx.ui
						.map_message(cx.gs, cx.es, x, y, STR_DISBAND_SHIELDS, 0);
					cx.ui.redraw_map();
				}
			}
		}
		let watched = Game::preferences_for(cx.gs, class_of(cx.gs, unit)) & WATCH_DEATHS != 0;
		if watched || is_multiplayer(cx.gs) {
			if is_multiplayer(cx.gs) && human(cx.gs, owner) {
				queue_death(cx.gs, unit);
			} else if !is_multiplayer(cx.gs) {
				play_death(cx, unit);
			}
		}
		if is_multiplayer(cx.gs) && human(cx.gs, owner) {
			if is_multiplayer(cx.gs) {
				cx.gs.units[unit].damage = Unit::max_hit_points(cx.gs, unit).max(0);
			}
			return;
		}
		Unit::kill(cx, unit, 0, true, false, false, false, false, false);
	}

	/// The culture its sacrifice gives the city it stands in: twice its cost
	/// (by 20 tenths), none in a xenophobic government's city of few
	/// nationals, and doubled by each improvement of the flag that doubles
	/// sacrifices.
	pub fn sacrifice_value(gs: &mut GameState, unit: UnitRef) -> i32 {
		const DOUBLES_SACRIFICE: u32 = 0x2000_0000;
		let (owner, r#type, x, y) = (
			gs.units[unit].owner,
			gs.units[unit].r#type,
			gs.units[unit].x,
			gs.units[unit].y,
		);
		let cost = Leader::unit_cost(gs, owner, r#type, false);
		let mut culture = (cost as u32).wrapping_mul(SACRIFICE_CULTURE_RATE as u32) as i32 / 10;
		let Some(city) = city_at(gs, x, y) else {
			return culture;
		};
		let government = player(gs, u32::from(gs.cities[city].owner)).government;
		if scenario::government(gs, government).xenophobic != 0 {
			let share = City::nationals_share(gs, city);
			if share < f64::from(FLOAT_0_51) {
				return 0;
			}
		}
		for building_id in 0..gs.scenario.building_count {
			let building = building_id;
			if !City::has_improvement(gs, city, building, true) {
				continue;
			}
			if City::improvement_obsolete(gs, city, building) {
				continue;
			}
			if scenario::building(gs, building).flags & DOUBLES_SACRIFICE != 0 {
				culture = (culture as u32).wrapping_mul(2) as i32;
			}
		}
		culture
	}

	/// Its sacrifice in the city it stands in (of a race not its owner's, a
	/// unit not a flag's, with hit points left, of an owner but the barbarians
	/// who knows a tech of flag 0x100000): the city's culture for its owner
	/// more by the unit's worth (unit_sacrifice_culture) up to the culture of
	/// a city's victory, its death shown (queued for a person in a
	/// network game, whose unit stays at full damage; others go), the
	/// owner's culture more by the same and the screen player told
	/// SACRIFICE_REPORT. Whether it was.
	pub fn sacrifice_myself(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let mut name = FixedString::<260>::new();
		let owner = cx.gs.units[unit].owner;
		if owner == 0 || has(cx.gs, unit, UnitPrototype::FLAG_UNIT) || hp_left(cx.gs, unit) == 0 {
			return false;
		}
		if !Leader::has_tech_flag(cx.gs, owner, SACRIFICE_TECH) {
			return false;
		}
		if player(cx.gs, owner as u32).race == cx.gs.units[unit].race {
			return false;
		}
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if city_at(cx.gs, x, y).is_none() {
			return false;
		}
		let city = city_at(cx.gs, x, y).expect("the city it stands in");
		let worth = Unit::sacrifice_value(cx.gs, unit);
		// Capped at the one-city cultural victory threshold.
		let most = cx.gs.game.victory_conditions[1];
		let city_data = &cx.gs.cities[city];
		let mut culture = worth + city_data.culture[city_data.owner as usize];
		if culture >= most {
			culture = most;
		}
		let watched = Game::preferences_for(cx.gs, class_of(cx.gs, unit)) & WATCH_DEATHS != 0;
		if watched || is_multiplayer(cx.gs) {
			if is_multiplayer(cx.gs) && human(cx.gs, owner) {
				queue_death(cx.gs, unit);
			} else if !is_multiplayer(cx.gs) {
				play_death(cx, unit);
			}
		}
		name.assign(&name_of(cx.gs, unit));
		if is_multiplayer(cx.gs) && human(cx.gs, owner) {
			if is_multiplayer(cx.gs) {
				cx.gs.units[unit].damage = Unit::max_hit_points(cx.gs, unit).max(0);
			}
		} else {
			Unit::kill(cx, unit, 0, true, false, false, false, false, false);
		}
		let city_data = &mut cx.gs.cities[city];
		city_data.culture[city_data.owner as usize] = culture.max(0);
		City::recompute_borders(cx, city, false, false, false);
		cx.gs.players[owner as u32 as usize].culture.add(worth);
		if cx.ui.screen_player() == owner {
			text_param_string(cx.es, 0, name.view(), NONE as i32, NONE as i32);
			text_param_int(cx.es, 1, worth);
			let city_name = cx.gs.cities[city].name.view().to_vec();
			text_param_string(cx.es, 2, &city_name, NONE as i32, NONE as i32);
			cx.ui
				.map_message(cx.gs, cx.es, x, y, STR_SACRIFICE_REPORT, 1);
		}
		true
	}

	/// Its joining a city: a citizen of its race for each of its population
	/// cost while the city needs no improvement to grow; the map redrawn where
	/// the screen shows it; then it is gone.
	pub fn join_city(cx: &mut Cx<'_>, unit: UnitRef, city: CityRef) {
		let mut k = 0;
		while k < scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).population_cost {
			k += 1;
			if City::requires_improvement_to_grow(cx.gs, city) == -1 {
				let race = cx.gs.units[unit].race;
				City::add_population(cx.gs, city, 1, race);
			}
		}
		if cx.ui.unit_on_screen(cx.gs, unit, 0, 0) {
			redraw_if_explored(cx, unit);
		}
		Unit::kill(cx, unit, 0, false, false, false, false, false, false);
	}

	/// A great leader's hurry of what the city it stands in builds: its
	/// shields the order's cost, then the leader is gone.
	pub fn hurry_production(cx: &mut Cx<'_>, unit: UnitRef) {
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if let Some(city) = city_at(cx.gs, x, y) {
			cx.gs.cities[city].status |= City::OUTSIDE_SHIELDS;
			let first = City::order_cost(cx.gs, city);
			let second = City::order_cost(cx.gs, city);
			cx.gs.cities[city].shields = if first < second {
				first
			} else {
				City::order_cost(cx.gs, city)
			};
			if i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player() {
				cx.ui.redraw_map();
			}
		}
		Unit::kill(cx, unit, 0, true, false, false, false, false, false);
	}

	/// A scientific leader's golden age, in a city, then the leader is gone.
	/// Original quirk: it compares the unit's id against the screen player's
	/// index.
	pub fn increase_science(cx: &mut Cx<'_>, unit: UnitRef) {
		let (x, y, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		if city_at(cx.gs, x, y).is_some() {
			Leader::trigger_age_of_science(cx, owner, true);
			if cx.gs.units[unit].id == cx.ui.screen_player() {
				cx.ui
					.notice(cx.gs, cx.es, STR_SUMMARY_GOLDEN_AGE, NoticeAction::None);
			}
		}
		Unit::kill(cx, unit, 0, true, false, false, false, false, false);
	}

	/// The army a great leader forms where it stands, of its race; then the
	/// leader is gone. The army or none.
	pub fn create_army(cx: &mut Cx<'_>, unit: UnitRef) -> Option<UnitRef> {
		let (x, y, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		let army_type = cx.gs.scenario.rules.build_army_unit;
		let made = Leader::spawn_unit(
			cx,
			owner,
			army_type,
			x,
			y,
			NONE as i32,
			NONE as i32,
			0,
			0,
			NONE as i32,
		);
		if let Some(made) = made {
			cx.gs.units[made].race = cx.gs.units[unit].race;
		}
		Unit::kill(cx, unit, 0, false, false, false, false, false, false);
		made
	}

	/// A unit put into the army `unit`: the army's moves and damage take on
	/// the unit's, and its attack; one more unit; and the unit its top
	/// defender where it has none, or where the fight's choice of defender
	/// prefers it.
	pub fn add_army_unit(gs: &mut GameState, unit: UnitRef, unit_ref: UnitRef) {
		let army = unit;
		if gs.units[army].moves_used <= gs.units[unit_ref].moves_used {
			gs.units[army].moves_used = gs.units[unit_ref].moves_used;
		}
		gs.units[army].damage = (gs.units[unit_ref].damage + gs.units[army].damage).max(0);
		let attacked = gs.units[unit_ref].status & HAS_ATTACKED != 0;
		gs.units[unit_ref].moves_used = 0;
		gs.units[unit_ref].damage = 0;
		if attacked {
			gs.units[army].status |= HAS_ATTACKED;
		}
		gs.units[army].army_size += 1;
		let Some(top) = find_unit(gs, gs.units[army].army_top_defender) else {
			gs.units[army].army_top_defender = gs.units[unit_ref].id;
			return;
		};
		let top_hp = hp_left(gs, top);
		let top_fortification = Unit::fortification_bonus(gs, top);
		let top_strength =
			((top_fortification + 100) * Unit::defence_strength(gs, top) * top_hp) / 100;
		let hp = hp_left(gs, unit_ref);
		let mut bonus = 0;
		if let Some(holder) = Unit::containing_army(gs, unit_ref) {
			bonus = Unit::fortification_bonus(gs, holder);
		} else if class_of(gs, unit_ref) == LAND
			&& !gs.tiles[tile_at(gs, gs.units[unit_ref].x, gs.units[unit_ref].y)].is_water()
			&& gs.units[unit_ref].orders == Unit::FORTIFIED
			&& Unit::moves_left(gs, unit_ref) > 0
		{
			bonus = gs.scenario.rules.fortification_defence_bonus;
		}
		let strength = (Unit::defence_strength(gs, unit_ref) * (bonus + 100) * hp) / 100;
		if BattleManager::is_best_defensive_unit(
			gs,
			unit_ref,
			strength,
			Some(top),
			top_strength,
			true,
		) {
			gs.units[army].army_top_defender = gs.units[unit_ref].id;
		}
	}

	/// Whether it heals at (x, y): not a ship at sea, not where another
	/// player holds the tile; in no one's territory or its owner's, or as an
	/// army or in one, or with a treaty (bit 1) with the territory's owner, or
	/// with a wonder of the small flag of healing.
	pub fn can_heal_at(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let tile = &gs.tiles[tile_at(gs, x, y)];
		if class_of(gs, unit) == SEA && tile.is_water() {
			return false;
		}
		let owner = gs.units[unit].owner;
		let holder = holder_at(gs, x, y, -1, true);
		if holder != -1 && holder != owner {
			return false;
		}
		let territory = i32::from(tile.territory());
		if territory == 0 || territory == owner {
			return true;
		}
		if type_has(gs, gs.units[unit].r#type, UnitPrototype::ARMY) {
			return true;
		}
		if let Some(holding) = gs.unit_list.object(gs.units[unit].container)
			&& has(gs, holding, UnitPrototype::ARMY)
		{
			return true;
		}
		if treaty(gs, owner, territory) & 2 != 0 {
			return true;
		}
		Leader::count_wonders_with_small_flag(gs, owner, HEALS, None) > 0
	}

	/// Its healing of the turn: all in a city with the improvement of its
	/// class's healing, half (two thirds for an army with the wonder) in
	/// another city, a quarter outside for a unit, and an army's a third or
	/// a quarter in another's territory without a treaty, else half or a
	/// third; of its hit points less one (an army's, or the experience of
	/// level 3's).
	pub fn heal(gs: &mut GameState, unit: UnitRef) {
		if is_multiplayer(gs) && Civ3Peer::is_in_combat(gs, gs.units[unit].id) as u8 != 0 {
			return;
		}
		let owner = gs.units[unit].owner;
		let army = has(gs, unit, UnitPrototype::ARMY);
		let bonus = army && Leader::count_wonders_with_small_flag(gs, owner, HEALS, None) > 0;
		let mut hp = if army {
			Unit::max_hit_points(gs, unit)
		} else {
			scenario::record(gs.scenario.experience.as_deref(), 3).base_hit_points
		};
		hp -= 1;
		let healed = |gs: &mut GameState, amount: i32| {
			gs.units[unit].damage = (gs.units[unit].damage - amount).max(0);
		};
		let (x, y) = (gs.units[unit].x, gs.units[unit].y);
		if let Some(city) = city_at(gs, x, y) {
			let building = match class_of(gs, unit) {
				LAND => HEALS_LAND,
				SEA => HEALS_SEA,
				AIR => HEALS_AIR,
				_ => 0,
			};
			if building != 0 && City::count_improvements_with_flag(gs, city, building) > 0 {
				healed(gs, hp);
				return;
			}
			healed(gs, if bonus { (hp * 2) / 3 } else { hp / 2 });
			return;
		}
		if !army {
			healed(gs, hp / 4);
			return;
		}
		let territory = i32::from(gs.tiles[tile_at(gs, x, y)].territory());
		if territory != 0 && territory != owner && treaty(gs, owner, territory) & 2 == 0 {
			healed(gs, if bonus { hp / 3 } else { hp / 4 });
		} else {
			healed(gs, if bonus { hp / 2 } else { hp / 3 });
		}
	}

	/// Its waking: its orders cleared, and a ship that was fortified or on
	/// air superiority sees again.
	pub fn wake(cx: &mut Cx<'_>, unit: UnitRef) {
		let orders = cx.gs.units[unit].orders;
		let sight = class_of(cx.gs, unit) == SEA
			&& (orders == Unit::FORTIFIED || orders == Unit::AIR_SUPERIORITY);
		Unit::ai_wake(cx, unit);
		if sight {
			Unit::spot_all(cx, unit, false, false, true);
		}
	}

	/// The start of its turn: a ship lost at sea or in the ocean on a draw, or
	/// a fortified unit in the jungle to disease, told to its owner at the
	/// screen; its healing and, for a person's unit healed whole, its waking;
	/// a ship's sight; its air recon ended; its moves and the turn's status
	/// bits cleared.
	pub fn upkeep(cx: &mut Cx<'_>, unit: UnitRef) {
		cx.gs.units[unit].charmed = 0;
		let lost = |cx: &mut Cx<'_>, key: &[u8], show_tile: bool| {
			if cx.gs.units[unit].owner == cx.ui.screen_player() {
				if is_multiplayer(cx.gs) {
					queue_death(cx.gs, unit);
				} else {
					let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					if show_tile {
						cx.ui.show_tile(cx.gs, cx.es, x, y);
					}
					let name = name_of(cx.gs, unit);
					text_param(cx, &name);
					cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
					play_death(cx, unit);
				}
			}
			if !is_multiplayer(cx.gs) {
				Unit::kill(cx, unit, 0, true, false, false, false, false, false);
			}
		};
		let terrain = |gs: &GameState| {
			let (x, y) = (gs.units[unit].x, gs.units[unit].y);
			gs.tiles[tile_at(gs, x, y)].terrain_type()
		};
		let owner = cx.gs.units[unit].owner;
		if cx.gs.units[unit].container == -1 {
			let at_risk = |gs: &GameState| {
				if has(gs, unit, UnitPrototype::SINKS_AT_SEA)
					&& !Leader::has_tech_flag(gs, owner, Tech::SEA_TRADE)
					&& Leader::count_wonders_with_flag(gs, owner, SAFE_SHIPS, None) == 0
					&& terrain(gs) == SEA_TERRAIN
				{
					return true;
				}
				has(gs, unit, UnitPrototype::SINKS_IN_OCEAN)
					&& !Leader::has_tech_flag(gs, owner, Tech::OCEAN_TRADE)
					&& terrain(gs) == OCEAN
			};
			if at_risk(cx.gs) {
				let race = player(cx.gs, owner as u32).race;
				let has_sailors =
					scenario::civilization(cx.gs, race).has_civ_bonus(GameRace::SEAFARING);
				if draw(
					cx.gs,
					if has_sailors {
						SHIP_LOSS_TRAIT
					} else {
						SHIP_LOSS
					},
				) == 0
				{
					lost(cx, STR_SHIP_SUNK, true);
					return;
				}
			}
			if scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).population_cost == 0
				&& cx.gs.units[unit].orders == Unit::FORTIFIED
				&& terrain(cx.gs) == JUNGLE
				&& draw(cx.gs, JUNGLE_LOSS) == 0
			{
				lost(cx, STR_JUNGLE_DISEASE, false);
				return;
			}
		}
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let unit_ = &cx.gs.units[unit];
		if unit_.damage > 0
			&& (unit_.moves_used == 0 || unit_.status & HEALED_MOVING != 0)
			&& Unit::can_heal_at(cx.gs, unit, x, y)
		{
			Unit::heal(cx.gs, unit);
			let unit_ = &cx.gs.units[unit];
			if human(cx.gs, owner)
				&& !is_multiplayer(cx.gs)
				&& unit_.damage == 0
				&& unit_.orders == Unit::FORTIFIED
				&& unit_.container == -1
			{
				let tile = &cx.gs.tiles[tile_at(cx.gs, x, y)];
				if class_of(cx.gs, unit) != LAND
					|| (!tile.is_water() && !tile.has_city() && !tile.has_colony())
				{
					Unit::wake(cx, unit);
				}
			}
		}
		let orders = cx.gs.units[unit].orders;
		if class_of(cx.gs, unit) == SEA
			&& (orders == Unit::FORTIFIED || orders == Unit::AIR_SUPERIORITY)
		{
			Unit::spot_all(cx, unit, false, false, true);
		}
		if cx.gs.units[unit].status & RECON_OUT != 0 {
			Unit::recon_off(cx, unit);
		}
		cx.gs.units[unit].moves_used = 0;
		cx.gs.units[unit].status &= !TURN_BITS;
	}

	/// It leaves the group it moves with: its first protector escorts its
	/// protected unit instead, or takes over its go-to where it led; its protectors let
	/// go, and it stands without orders.
	pub fn remove_from_stack(cx: &mut Cx<'_>, unit: UnitRef) {
		let mut local = 0;
		let id_at = |gs: &GameState, i: u32| gs.units[unit].protectors.ids.items()[i as usize];
		let mut first_protector = |cx: &mut Cx<'_>| {
			let id = cx.gs.units[unit].protectors.next_id(&mut local, true);
			find_unit(cx.gs, id)
		};
		let mut i = 0;
		while i < cx.gs.units[unit].protectors.ids.size() {
			if id_at(cx.gs, i) == -1 {
				i += 1;
				continue;
			}
			if let Some(v) = first_protector(cx) {
				let protected_unit_id = cx.gs.units[unit].protected_unit_id;
				Unit::set_protected_unit(cx, v, protected_unit_id);
			}
			break;
		}
		if cx.gs.units[unit].protected_unit_id == -1
			&& let Some(v) = first_protector(cx)
		{
			let (gx, gy) = (cx.gs.units[unit].goto_x, cx.gs.units[unit].goto_y);
			Unit::set_orders(cx, v, Unit::GO_TO);
			cx.gs.units[v].goto_x = gx;
			cx.gs.units[v].goto_y = gy;
		}
		let mut i = 0;
		while cx.gs.units[unit].protectors.ids.first.is_some()
			&& i < cx.gs.units[unit].protectors.ids.size()
		{
			let id = id_at(cx.gs, i);
			i += 1;
			if id == -1 {
				continue;
			}
			if let Some(v) = find_unit(cx.gs, id) {
				Unit::set_protected_unit(cx, v, -1);
			}
		}
		let e = &mut cx.gs.units[unit].protectors;
		local = 0;
		e.ids.resize_entry(10, local);
		for slot in &mut e.ids.items_mut()[..10] {
			*slot = 0xFFFF_FFFFu32 as i32;
		}
		e.count = if e.ids.first.is_some() {
			e.ids.size() as i32
		} else {
			0
		};
		Unit::set_protected_unit(cx, unit, -1);
		cx.gs.units[unit].stack_move = 0;
		Unit::set_orders(cx, unit, Unit::NO_ORDERS);
	}

	/// Its despawn, which takes it out of the game: by `killer` (0 for none),
	/// counting the loss against its race's player, with an aircraft's
	/// passengers, and without a landmass update (`keep_landmass`,
	/// `keep_landmass_too`) or that and a king's replay (`quiet`); a flag
	/// taken home.
	pub fn kill(
		cx: &mut Cx<'_>,
		unit: UnitRef,
		killer: i32,
		count_loss: bool,
		lose_aircraft_passengers: bool,
		keep_landmass: bool,
		keep_landmass_too: bool,
		quiet: bool,
		flag_home: bool,
	) {
		if is_multiplayer(cx.gs) && Civ3Peer::unit_in_animation_array(cx.gs, unit) {
			let id = cx.gs.units[unit].id;
			Civ3Peer::clean_unit_for_animation_queue(cx.gs, id);
		}
		let (ux, uy) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		let landmass = cx.gs.tiles[tile_at(cx.gs, ux, uy)].continent();
		let (id, owner, r#type) = (
			cx.gs.units[unit].id,
			cx.gs.units[unit].owner,
			cx.gs.units[unit].r#type,
		);
		let is_king = has(cx.gs, unit, UnitPrototype::KING);
		has(cx.gs, unit, UnitPrototype::FLAG_UNIT);
		let replay = |gs: &mut GameState, kind: u8, who: i32, what: Option<&[u8]>| {
			let (x, y) = (gs.units[unit].x, gs.units[unit].y);
			ReplaySystem::log_replay_event(gs, kind, who, x, y, what, 0);
		};
		let flags = cx.gs.game.flags;
		if !quiet && is_king && flags & KING_GAMES != 0 {
			let name = name_of(cx.gs, unit);
			replay(cx.gs, REPLAY_KING, owner, Some(&name));
		}
		if cx.gs.units[unit].moving != 0 {
			cx.ui.drop_moving(unit);
			cx.gs.units[unit].moving = 0;
		}
		if cx.gs.units[unit].stack_move != 0 {
			Unit::remove_from_stack(cx, unit);
		}
		let race_player_byte = |gs: &GameState, race: i32| i32::from(race_player(gs, race) as i8);
		if count_loss {
			let rp = race_player(cx.gs, cx.gs.units[unit].race);
			let unit_owner = cx.gs.units[unit].owner;
			// The loss of a unit of a race that no player plays (a captured
			// worker's, its people gone) is counted by none: the original
			// writes before the players.
			if rp != unit_owner
				&& let Some(p) = cx.gs.players.get_mut(rp as u32 as usize)
			{
				p.relations[unit_owner as u32 as usize][Leader::NATIONALS_LOST as usize] += 1;
			}
		}

		if flags & FLAG_GAMES != 0 {
			let captured_elsewhere =
				cx.gs.scenario.game_setup.capture_any_flag != 0 && killer != 0 && killer != owner;
			if cx.gs.units[unit].princess_race != -1 {
				let home = |cx: &mut Cx<'_>| {
					let princess_race = i32::from(cx.gs.units[unit].princess_race);
					let to = if princess_race == -1 {
						-1
					} else {
						race_player_byte(cx.gs, princess_race)
					};
					let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
					ReplaySystem::log_replay_event(cx.gs, REPLAY_FLAG, to, x, y, None, 0);
					let captive = cx.gs.units[unit].princess_type;
					let at = if princess_race == -1 {
						-1
					} else {
						race_player_byte(cx.gs, princess_race)
					};
					Leader::spawn_at_capital(cx, at, i32::from(captive));
				};
				let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
				if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() {
					if !captured_elsewhere {
						home(cx);
					}
				} else if flag_home || player(cx.gs, owner as u32).id == 0 {
					home(cx);
				} else {
					let princess_type = i32::from(cx.gs.units[unit].princess_type);
					let made = Leader::spawn_unit(
						cx,
						owner,
						princess_type,
						x,
						y,
						NONE as i32,
						NONE as i32,
						1,
						0,
						NONE as i32,
					);
					if let Some(made) = made {
						cx.gs.units[made].race = i32::from(cx.gs.units[unit].princess_race);
					}
				}
			} else if has(cx.gs, unit, UnitPrototype::FLAG_UNIT) && flag_home && !captured_elsewhere
			{
				let race = cx.gs.units[unit].race;
				replay(cx.gs, REPLAY_FLAG, race, None);
				let r#type = cx.gs.units[unit].r#type;
				Leader::spawn_at_capital(cx, race, r#type);
			}
		}
		cx.ui.forget_unit(cx.gs, unit);
		cx.gs.units[unit].damage = Unit::max_hit_points(cx.gs, unit).max(0);
		Unit::set_protected_unit(cx, unit, NONE as i32);
		if flags & KILL_SCORE_GAMES != 0 && killer != 0 && killer != owner {
			let rate = cx.gs.game.victory_conditions[6];
			let points =
				scenario::unit_type(cx.gs, cx.gs.units[unit].r#type).shield_cost / 10 * rate;
			let k = &mut cx.gs.players[killer as u32 as usize];
			k.victory_points[0] += points;
			k.victory_points_by_source[1] += points;
		}

		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let at = i;
			i += 1;
			let Some(v) = cx.gs.unit_list.object(at) else {
				continue;
			};
			if cx.gs.units[v].protected_unit_id == id {
				Unit::set_protected_unit(cx, v, NONE as i32);
			}
			if cx.gs.units[v].container != id {
				continue;
			}
			let cls = class_of(cx.gs, unit);
			let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
			if has(cx.gs, unit, UnitPrototype::ARMY)
				|| (cls == AIR && lose_aircraft_passengers)
				|| (cls == SEA && cx.gs.tiles[tile_at(cx.gs, x, y)].is_water())
			{
				Unit::kill(cx, v, killer, false, false, false, false, false, false);
			} else {
				Unit::exit_transport(cx, v, NONE as i32, NONE as i32);
			}
		}
		Unit::r#move(cx, unit, NONE as i32, NONE as i32);

		cx.gs.game.unit_count -= 1;
		cx.gs.players[owner as u32 as usize].unit_count -= 1;
		let bombards =
			|gs: &GameState| scenario::unit_type(gs, gs.units[unit].r#type).bombard_strength > 0;
		let is_military = (|| {
			let gs = &mut *cx.gs;
			if Unit::attack_strength(gs, unit) > 0 || Unit::defence_strength(gs, unit) > 0 {
				return true;
			}
			if bombards(gs) && !has(gs, unit, UnitPrototype::CRUISE_MISSILE) {
				return true;
			}
			let of_army = Unit::army_type(gs, unit);
			if type_has(gs, gs.units[unit].r#type, UnitPrototype::NUCLEAR) {
				return true;
			}
			if of_army != -1 && type_has(gs, of_army, UnitPrototype::NUCLEAR) {
				return true;
			}
			bombards(gs) && has(gs, unit, UnitPrototype::CRUISE_MISSILE)
		})();
		if is_military {
			cx.gs.players[owner as u32 as usize].military_unit_count -= 1;
		}
		Leader::unit_type_lost(cx.gs, owner, r#type, 1);
		let army_type = type_has(cx.gs, r#type, UnitPrototype::ARMY);
		let leader = &mut cx.gs.players[owner as u32 as usize];
		let count = &mut leader
			.unit_type_counts
			.as_mut()
			.expect("a player's counts of unit types")[r#type as usize];
		if *count != 0 {
			*count -= 1;
			if army_type {
				leader.army_count = (i32::from(leader.army_count) - 1).max(0) as i16;
			}
		}
		cx.ui.forget_unit(cx.gs, unit);
		UnitArt::release_animation(cx.es, &mut cx.gs.units[unit].animation);
		cx.gs.units[unit].animating_action = 0;
		let units = &mut cx.gs.unit_list;
		if id >= 0
			&& id <= units.last
			&& let Some(slots) = units.slots.as_mut()
			&& let Some(item) = slots[id as usize].item
		{
			deferred_delete(&mut cx.gs.deferred_deletions, Some(Deferred::Unit(item)));
			let units = &mut cx.gs.unit_list;
			let free_head = units.free_head;
			let slot = &mut units.slots.as_mut().expect("the units' slots")[id as usize];
			slot.item = None;
			slot.next_free = free_head;
			units.free_head = id;
			units.free_count += 1;
			cx.gs.unit_list_changed(owner);
		}
		if cx.ui.selected_unit() == Some(unit) {
			cx.ui.select_unit(cx.gs, cx.es, None, 0);
		}
		if !keep_landmass && !keep_landmass_too && !quiet {
			let regicide = is_king && flags & REGICIDE_LANDMASS != 0;
			Leader::check_elimination(cx, owner, i32::from(landmass), killer, regicide);
		}
	}
}

impl Culture {
	/// Its points more by n, not below 0 (a sacrifice's). Returns them.
	pub fn add(&mut self, n: i32) -> i32 {
		let total = (self.total as u32).wrapping_add(n as u32) as i32;
		self.total = total.max(0);
		self.total
	}
}

/// A unit put in the animator's moving units, or taken out, as `moving`
/// changes it.
pub fn unit_set_moving(cx: &mut Cx<'_>, unit: UnitRef, moving: u8) {
	let was = cx.gs.units[unit].moving;
	if was == 0 && moving != 0 {
		cx.ui.add_moving(unit);
	} else if was != 0 && moving == 0 {
		cx.ui.drop_moving(unit);
	}
	cx.gs.units[unit].moving = moving;
}

/// The flak's units of the turn none (units::flak_units_clear):
/// try_flying_over_tile clears and uses four candidates (0x005c68a0).
pub fn flak_units_clear(gs: &mut GameState) {
	for i in 0..FLAK_SLOTS as usize {
		gs.flak_units[i] = None;
	}
}

/// The flak's units' exit destructor: cleared.
pub fn flak_units_destroy(gs: &mut GameState) {
	flak_units_clear(gs);
}

/// The stealth targets' vector's exit destructor: its block freed.
pub fn stealth_target_candidates_destroy(gs: &mut GameState) {
	gs.stealth_target_candidates = Vec::new();
}

#[cfg(test)]
mod tests {
	use super::*;

	/// Checks culture addition clamping at 0, including signed 32-bit wraparound
	/// past `i32::MAX`.
	#[test]
	fn culture_adds_match_expected() {
		let mut c = Culture::default();
		c.total = 5;
		assert_eq!([c.add(0x7fff_ffff), c.add(-30), c.add(10)], [0, 0, 10]);
	}
}
