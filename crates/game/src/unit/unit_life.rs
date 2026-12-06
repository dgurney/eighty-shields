//! A unit's life beyond its moves: upgrades, disbanding, sacrifice,
//! healing, the turn's start, its despawn, and the static ends of the
//! flak's and stealth targets' lists.

use civ3_base::FixedString;
use civ3_base::text::cstr;
use civ3_base::x86::bit;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::unit_art::UnitArt;

use crate::biq::unit_type::UnitType;
use crate::city::{City, CityRef};
use crate::fighter::Fighter;
use crate::game::Game;
use crate::id_list::{Deferred, deferred_delete};
use crate::interface::NoticeAction;
use crate::map::map::city_at;
use crate::map::occupancy::holder_at;
use crate::net::mp_object::MpObject;
use crate::net::multiplayer::is_multiplayer;
use crate::player::player_queries::array_at_mut;
use crate::player::{Culture, Player};
use crate::replay::Replay;
use crate::source_literals::{float_0_51, str_summary_golden_age};
use crate::state::game::player_is_human;
use crate::state::map::tile_at;
use crate::state::{Cx, GameState, find_unit, player, scenario};
use crate::unit::animation_queue as mp;
use crate::unit::{Unit, UnitRef};
use crate::unit_state::flak_slots;

civ3_base::literal!(sacrifice_culture_rate: i32 = 20);

civ3_base::string!(str_disband_shields = b"DISBANDSHIELDS");
civ3_base::string!(str_jungle_disease = b"UNITJUNGLEDISEASE");
civ3_base::string!(str_sacrifice_report = b"SACRIFICE_REPORT");
civ3_base::string!(str_ship_sunk = b"SHIPSUNK");

const none: u32 = 0xFFFF_FFFF;
const land: i32 = 0;
const sea: i32 = 1;
const air: i32 = 2;
const sea_terrain: i32 = 0xc;
const ocean: i32 = 0xd;
const jungle: i32 = 8;
const air_superiority: i32 = 0xf;
const has_attacked: u32 = 4;
const recon_out: u32 = 8;
const turn_bits: u32 = 0x47;
const healed_moving: u32 = 1;
const safe_at_sea: u32 = 0x2000;
const safe_in_ocean: u32 = 0x4000;
const safe_ships: u32 = 1;
const heals: u32 = 0x100;
const sailors: i32 = 7;
const heals_land: u32 = 2;
const heals_sea: u32 = 0x20000;
const heals_air: u32 = 0x40000;
const king_games: u32 = 0x1800;
const regicide_landmass: u32 = 0x800;
const flag_games: u32 = 0x24000;
const kill_score_games: u32 = 0x26000;
const replay_king: u8 = 7;
const replay_flag: u8 = 10;
const kind_death: u32 = 6;
const watch_deaths: u32 = 0x10;
const upgrade_kind: i32 = 7;
const outside_shields: u32 = 0x10;
const sacrifice_tech: u32 = 0x10_0000;
const most_experience: i32 = 2;
const ship_loss: u32 = 2;
const ship_loss_trait: u32 = 4;
const jungle_loss: u32 = 1000;
const most_hp: i32 = 9999;
const units_lost: usize = 17;

fn screen_id(cx: &Cx<'_>) -> i32 {
	player(cx.gs, cx.ui.screen_player() as u32).id
}
/// Its own name, or its type's.
fn name_of(gs: &GameState, u: UnitRef) -> Vec<u8> {
	let unit = &gs.units[u];
	if unit.name[0] != 0 {
		unit.name.view().to_vec()
	} else {
		scenario::unit_type(gs, unit.r#type).name.view().to_vec()
	}
}

fn has(gs: &GameState, u: UnitRef, ability: u32) -> bool {
	Unit::has_ability(gs, u, ability as i32)
}
fn type_has(gs: &GameState, r#type: i32, ability: u32) -> bool {
	scenario::unit_type(gs, r#type).has_ability(ability as i32)
}
fn class_of(gs: &GameState, u: UnitRef) -> i32 {
	scenario::unit_type(gs, gs.units[u].r#type).unit_class
}
fn draw(gs: &mut GameState, limit: u32) -> i32 {
	gs.game.random.draw(limit) & 0xffff
}
fn text_param(cx: &mut Cx<'_>, text: &[u8]) {
	text_param_string(cx.es, 0, text, none as i32, none as i32);
}
fn play_death(cx: &mut Cx<'_>, u: UnitRef) {
	cx.ui.set_animating(true);
	cx.ui.play_unit(cx.gs, cx.es, u, kind_death as i32, false);
	cx.ui.set_animating(false);
}
fn queue_death(gs: &mut GameState, u: UnitRef) {
	let now = civ3_core::timer::milliseconds();
	let id = gs.units[u].id;
	mp::queue_animation(gs, id, kind_death as i32, 0, now, !0, !0, !0, 0);
}
fn hp_left(gs: &GameState, u: UnitRef) -> i32 {
	let left = Unit::max_hit_points(gs, u) - gs.units[u].damage;
	left.clamp(0, most_hp)
}
fn redraw_if_explored(cx: &mut Cx<'_>, u: UnitRef) {
	let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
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
fn human(gs: &GameState, p: i32) -> bool {
	player_is_human(gs, player(gs, p as u32).id)
}
/// The player of a race (Civilization::player), -1 where none plays it.
fn race_player(gs: &GameState, race: i32) -> i32 {
	scenario::civilization(gs, race).player(gs)
}
/// A player's treaty with the player of a tile's territory: none with a
/// territory past the 32, of an edited save's tile.
fn treaty(gs: &GameState, p: i32, territory: i32) -> u32 {
	player(gs, p as u32)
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
		gs.cities[city].yields[City::food_surplus as usize] >= 0
	}
}

impl Unit {
	/// Its upgrade (paid but for a free one) in the city it stands in: the
	/// new unit, fortified where it was, with its name, experience (at most 2)
	/// and race, its moves spent; what it carried put off and, where the new
	/// one can carry it, aboard; then the old one gone, quietly. The new unit
	/// or none.
	pub fn upgrade(cx: &mut Cx<'_>, unit: UnitRef, free: bool) -> Option<UnitRef> {
		let u = unit;
		let owner = cx.gs.units[u].owner;
		if !free {
			let cost = Unit::upgrade_cost(cx.gs, u);
			let p = &mut cx.gs.players[owner as u32 as usize];
			let gold = p.gold_rest + p.gold_key - cost;
			p.set_treasury(gold);
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let r#type = match city_at(cx.gs, x, y) {
			Some(city) => {
				let from = cx.gs.units[u].r#type;
				City::upgrade_type(cx.gs, city, from) as u32
			}
			None => none,
		};
		let made = Player::spawn_unit(
			cx,
			owner,
			r#type as i32,
			x,
			y,
			none as i32,
			none as i32,
			0,
			0,
			none as i32,
		);
		if let Some(made) = made {
			if cx.gs.units[u].state == Unit::fortified {
				Unit::set_state(cx, made, 0);
				let a = &mut cx.gs.units[made].animation;
				if a.holds_art != 0 {
					a.direction = 3;
					a.queued_kind = upgrade_kind;
				}
				Unit::set_state(cx, made, Unit::fortified);
			}
			let from = cx.gs.units[u].name;
			cstr::copy(cx.gs.units[made].name.data_mut(), from.view());
			let level = cx.gs.units[u].experience;
			let race = cx.gs.units[u].race;
			let m = &mut cx.gs.units[made];
			m.experience = level.clamp(0, most_experience);
			m.race = race;
			let moves = Unit::max_move_points(cx.gs, made);
			cx.gs.units[made].moves_used = moves;
		}
		let u_id = cx.gs.units[u].id;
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
			Unit::disembark(cx, v, none as i32, none as i32);
			let Some(made) = made else {
				continue;
			};
			if !Unit::can_load(cx.gs, made, v) {
				continue;
			}
			cx.gs.units[v].container = cx.gs.units[made].id;
			Unit::set_state(cx, v, Unit::fortified);
			if type_has(cx.gs, cx.gs.units[made].r#type, UnitType::army) {
				Unit::load_into_army(cx.gs, made, v);
			}
		}
		Unit::despawn(cx, u, 0, false, false, false, false, true, false);
		made
	}

	/// Its disbanding: a quarter of its cost to the shields of a city it
	/// stands in that takes outside shields (the screen player told), its
	/// death shown (queued for a person in a network game, whose unit stays at
	/// full damage), and it is gone.
	pub fn disband(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		if is_multiplayer(cx.gs) && hp_left(cx.gs, u) == 0 {
			return;
		}
		let (x, y, owner, r#type) = (
			cx.gs.units[u].x,
			cx.gs.units[u].y,
			cx.gs.units[u].owner,
			cx.gs.units[u].r#type,
		);
		if let Some(city) = city_at(cx.gs, x, y)
			&& City::can_take_outside_shields(cx.gs, city, 0)
		{
			let cost = Player::unit_cost(cx.gs, owner, r#type, false) as u32 as i32;
			let shields = cost / 4;
			if shields > 0 {
				cx.gs.cities[city].status |= outside_shields;
				let sum = shields + cx.gs.cities[city].shields;
				add_shields(cx.gs, city, sum);
				if owner == cx.ui.screen_player() {
					let name = name_of(cx.gs, u);
					text_param(cx, &name);
					text_param_int(cx.es, 0, shields);
					cx.ui
						.map_message(cx.gs, cx.es, x, y, str_disband_shields.get(), 0);
					cx.ui.redraw_map();
				}
			}
		}
		let watched = Game::preferences_for(cx.gs, class_of(cx.gs, u)) & watch_deaths != 0;
		if watched || is_multiplayer(cx.gs) {
			if is_multiplayer(cx.gs) && human(cx.gs, owner) {
				queue_death(cx.gs, u);
			} else if !is_multiplayer(cx.gs) {
				play_death(cx, u);
			}
		}
		if is_multiplayer(cx.gs) && human(cx.gs, owner) {
			if is_multiplayer(cx.gs) {
				cx.gs.units[u].damage = Unit::max_hit_points(cx.gs, u).max(0);
			}
			return;
		}
		Unit::despawn(cx, u, 0, true, false, false, false, false, false);
	}

	/// The culture its sacrifice gives the city it stands in: twice its cost
	/// (by 20 tenths), none in a xenophobic government's city of few
	/// nationals, and doubled by each improvement of the flag that doubles
	/// sacrifices.
	pub fn sacrifice_culture(gs: &mut GameState, unit: UnitRef) -> i32 {
		const doubles_sacrifice: u32 = 0x2000_0000;
		let u = unit;
		let (owner, r#type, x, y) = (
			gs.units[u].owner,
			gs.units[u].r#type,
			gs.units[u].x,
			gs.units[u].y,
		);
		let cost = Player::unit_cost(gs, owner, r#type, false);
		let mut culture =
			(cost as u32).wrapping_mul(*sacrifice_culture_rate.get() as u32) as i32 / 10;
		let Some(city) = city_at(gs, x, y) else {
			return culture;
		};
		let government = player(gs, u32::from(gs.cities[city].owner)).government;
		if scenario::government(gs, government).xenophobic != 0 {
			let share = City::nationals_share(gs, city);
			if share < f64::from(*float_0_51.get()) {
				return 0;
			}
		}
		let mut b = 0;
		while b < gs.scenario.building_count {
			let building = b;
			b += 1;
			if !City::has_improvement(gs, city, building, true) {
				continue;
			}
			if City::improvement_obsolete(gs, city, building) {
				continue;
			}
			if scenario::building(gs, building).flags & doubles_sacrifice != 0 {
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
	pub fn sacrifice(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let u = unit;
		let mut name = FixedString::<260>::new();
		let owner = cx.gs.units[u].owner;
		if owner == 0 || has(cx.gs, u, UnitType::flag_unit) || hp_left(cx.gs, u) == 0 {
			return false;
		}
		if !Player::knows_tech_with_flags(cx.gs, owner, sacrifice_tech) {
			return false;
		}
		if player(cx.gs, owner as u32).race == cx.gs.units[u].race {
			return false;
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if city_at(cx.gs, x, y).is_none() {
			return false;
		}
		let city = city_at(cx.gs, x, y).expect("the city it stands in");
		let worth = Unit::sacrifice_culture(cx.gs, u);
		// Capped at the one-city cultural victory threshold.
		let most = cx.gs.game.unknown_340[1];
		let c = &cx.gs.cities[city];
		let mut culture = worth + c.culture[c.owner as usize];
		if culture >= most {
			culture = most;
		}
		let watched = Game::preferences_for(cx.gs, class_of(cx.gs, u)) & watch_deaths != 0;
		if watched || is_multiplayer(cx.gs) {
			if is_multiplayer(cx.gs) && human(cx.gs, owner) {
				queue_death(cx.gs, u);
			} else if !is_multiplayer(cx.gs) {
				play_death(cx, u);
			}
		}
		name.assign(&name_of(cx.gs, u));
		if is_multiplayer(cx.gs) && human(cx.gs, owner) {
			if is_multiplayer(cx.gs) {
				cx.gs.units[u].damage = Unit::max_hit_points(cx.gs, u).max(0);
			}
		} else {
			Unit::despawn(cx, u, 0, true, false, false, false, false, false);
		}
		let c = &mut cx.gs.cities[city];
		c.culture[c.owner as usize] = culture.max(0);
		City::recompute_cultural_level(cx, city, false, false, false);
		cx.gs.players[owner as u32 as usize].culture.add(worth);
		if cx.ui.screen_player() == owner {
			text_param_string(cx.es, 0, name.view(), none as i32, none as i32);
			text_param_int(cx.es, 1, worth);
			let city_name = cx.gs.cities[city].name.view().to_vec();
			text_param_string(cx.es, 2, &city_name, none as i32, none as i32);
			cx.ui
				.map_message(cx.gs, cx.es, x, y, str_sacrifice_report.get(), 1);
		}
		true
	}

	/// Its joining a city: a citizen of its race for each of its population
	/// cost while the city needs no improvement to grow; the map redrawn where
	/// the screen shows it; then it is gone.
	pub fn join_city(cx: &mut Cx<'_>, unit: UnitRef, city: CityRef) {
		let u = unit;
		let mut k = 0;
		while k < scenario::unit_type(cx.gs, cx.gs.units[u].r#type).population_cost {
			k += 1;
			if City::requires_improvement_to_grow(cx.gs, city) == -1 {
				let race = cx.gs.units[u].race;
				City::add_population(cx.gs, city, 1, race);
			}
		}
		if cx.ui.unit_on_screen(cx.gs, u, 0, 0) {
			redraw_if_explored(cx, u);
		}
		Unit::despawn(cx, u, 0, false, false, false, false, false, false);
	}

	/// A great leader's hurry of what the city it stands in builds: its
	/// shields the order's cost, then the leader is gone.
	pub fn hurry_production(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if let Some(city) = city_at(cx.gs, x, y) {
			cx.gs.cities[city].status |= outside_shields;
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
		Unit::despawn(cx, u, 0, true, false, false, false, false, false);
	}

	/// A scientific leader's golden age, in a city, then the leader is gone.
	/// Original quirk: it compares the unit's id against the screen player's
	/// index.
	pub fn start_science_age(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let (x, y, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
		if city_at(cx.gs, x, y).is_some() {
			Player::set_science_age(cx, owner, true);
			if cx.gs.units[u].id == cx.ui.screen_player() {
				cx.ui.notice(
					cx.gs,
					cx.es,
					str_summary_golden_age.get(),
					NoticeAction::none,
				);
			}
		}
		Unit::despawn(cx, u, 0, true, false, false, false, false, false);
	}

	/// The army a great leader forms where it stands, of its race; then the
	/// leader is gone. The army or none.
	pub fn form_army(cx: &mut Cx<'_>, unit: UnitRef) -> Option<UnitRef> {
		let u = unit;
		let (x, y, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
		let army_type = cx.gs.scenario.rules.build_army_unit;
		let made = Player::spawn_unit(
			cx,
			owner,
			army_type,
			x,
			y,
			none as i32,
			none as i32,
			0,
			0,
			none as i32,
		);
		if let Some(made) = made {
			cx.gs.units[made].race = cx.gs.units[u].race;
		}
		Unit::despawn(cx, u, 0, false, false, false, false, false, false);
		made
	}

	/// A unit put into the army `unit`: the army's moves and damage take on
	/// the unit's, and its attack; one more unit; and the unit its top
	/// defender where it has none, or where the fight's choice of defender
	/// prefers it.
	pub fn load_into_army(gs: &mut GameState, unit: UnitRef, u: UnitRef) {
		let army = unit;
		if gs.units[army].moves_used <= gs.units[u].moves_used {
			gs.units[army].moves_used = gs.units[u].moves_used;
		}
		gs.units[army].damage = (gs.units[u].damage + gs.units[army].damage).max(0);
		let attacked = gs.units[u].status & has_attacked != 0;
		gs.units[u].moves_used = 0;
		gs.units[u].damage = 0;
		if attacked {
			gs.units[army].status |= has_attacked;
		}
		gs.units[army].army_size += 1;
		let Some(top) = find_unit(gs, gs.units[army].army_top_defender) else {
			gs.units[army].army_top_defender = gs.units[u].id;
			return;
		};
		let top_hp = hp_left(gs, top);
		let top_fortification = Unit::fortification_bonus(gs, top);
		let top_strength =
			((top_fortification + 100) * Unit::defence_strength(gs, top) * top_hp) / 100;
		let hp = hp_left(gs, u);
		let mut bonus = 0;
		if let Some(holder) = Unit::containing_army(gs, u) {
			bonus = Unit::fortification_bonus(gs, holder);
		} else if class_of(gs, u) == land
			&& gs.tiles[tile_at(gs, gs.units[u].x, gs.units[u].y)].is_water() == 0
			&& gs.units[u].state == Unit::fortified
			&& Unit::moves_left(gs, u) > 0
		{
			bonus = gs.scenario.rules.fortification_defence_bonus;
		}
		let strength = (Unit::defence_strength(gs, u) * (bonus + 100) * hp) / 100;
		if Fighter::prefer_defender(gs, u, strength, Some(top), top_strength, true) {
			gs.units[army].army_top_defender = gs.units[u].id;
		}
	}

	/// Whether it heals at (x, y): not a ship at sea, not where another
	/// player holds the tile; in no one's territory or its owner's, or as an
	/// army or in one, or with a treaty (bit 1) with the territory's owner, or
	/// with a wonder of the small flag of healing.
	pub fn can_heal_at(gs: &GameState, unit: UnitRef, x: i32, y: i32) -> bool {
		let u = unit;
		let t = &gs.tiles[tile_at(gs, x, y)];
		if class_of(gs, u) == sea && t.is_water() != 0 {
			return false;
		}
		let owner = gs.units[u].owner;
		let holder = holder_at(gs, x, y, -1, true);
		if holder != -1 && holder != owner {
			return false;
		}
		let territory = i32::from(t.get_territory());
		if territory == 0 || territory == owner {
			return true;
		}
		if type_has(gs, gs.units[u].r#type, UnitType::army) {
			return true;
		}
		if let Some(holding) = gs.unit_list.object(gs.units[u].container)
			&& has(gs, holding, UnitType::army)
		{
			return true;
		}
		if treaty(gs, owner, territory) & 2 != 0 {
			return true;
		}
		Player::count_wonders_with_small_flag(gs, owner, heals, None) > 0
	}

	/// Its healing of the turn: all in a city with the improvement of its
	/// class's healing, half (two thirds for an army with the wonder) in
	/// another city, a quarter outside for a unit, and an army's a third or
	/// a quarter in another's territory without a treaty, else half or a
	/// third; of its hit points less one (an army's, or the experience of
	/// level 3's).
	pub fn heal_turn(gs: &mut GameState, unit: UnitRef) {
		let u = unit;
		if is_multiplayer(gs) && MpObject::unit_busy(gs, gs.units[u].id) as u8 != 0 {
			return;
		}
		let owner = gs.units[u].owner;
		let army = has(gs, u, UnitType::army);
		let bonus = army && Player::count_wonders_with_small_flag(gs, owner, heals, None) > 0;
		let mut hp = if army {
			Unit::max_hit_points(gs, u)
		} else {
			scenario::record(&gs.scenario.experience, 3).base_hit_points
		};
		hp -= 1;
		let healed = |gs: &mut GameState, amount: i32| {
			gs.units[u].damage = (gs.units[u].damage - amount).max(0);
		};
		let (x, y) = (gs.units[u].x, gs.units[u].y);
		if let Some(city) = city_at(gs, x, y) {
			let building = match class_of(gs, u) {
				land => heals_land,
				sea => heals_sea,
				air => heals_air,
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
		let territory = i32::from(gs.tiles[tile_at(gs, x, y)].get_territory());
		if territory != 0 && territory != owner && treaty(gs, owner, territory) & 2 == 0 {
			healed(gs, if bonus { hp / 3 } else { hp / 4 });
		} else {
			healed(gs, if bonus { hp / 2 } else { hp / 3 });
		}
	}

	/// Its waking: its orders cleared, and a ship that was fortified or on
	/// air superiority sees again.
	pub fn wake(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let state = cx.gs.units[u].state;
		let sight =
			class_of(cx.gs, u) == sea && (state == Unit::fortified || state == air_superiority);
		Unit::clear_orders(cx, u);
		if sight {
			Unit::update_sight(cx, u, false, false, true);
		}
	}

	/// The start of its turn: a ship lost at sea or in the ocean on a draw, or
	/// a fortified unit in the jungle to disease, told to its owner at the
	/// screen; its healing and, for a person's unit healed whole, its waking;
	/// a ship's sight; its air recon ended; its moves and the turn's status
	/// bits cleared.
	pub fn start_turn(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		cx.gs.units[u].unknown_1ed = 0;
		let lost = |cx: &mut Cx<'_>, key: &[u8], show_tile: bool| {
			if cx.gs.units[u].owner == cx.ui.screen_player() {
				if is_multiplayer(cx.gs) {
					queue_death(cx.gs, u);
				} else {
					let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
					if show_tile {
						cx.ui.show_tile(cx.gs, cx.es, x, y);
					}
					let name = name_of(cx.gs, u);
					text_param(cx, &name);
					cx.ui.map_message(cx.gs, cx.es, x, y, key, 1);
					play_death(cx, u);
				}
			}
			if !is_multiplayer(cx.gs) {
				Unit::despawn(cx, u, 0, true, false, false, false, false, false);
			}
		};
		let terrain = |gs: &GameState| {
			let (x, y) = (gs.units[u].x, gs.units[u].y);
			gs.tiles[tile_at(gs, x, y)].terrain_type()
		};
		let owner = cx.gs.units[u].owner;
		if cx.gs.units[u].container == -1 {
			let at_risk = |gs: &GameState| {
				if has(gs, u, UnitType::sinks_at_sea)
					&& !Player::knows_tech_with_flags(gs, owner, safe_at_sea)
					&& Player::count_wonders_with_flag(gs, owner, safe_ships, None) == 0
					&& terrain(gs) == sea_terrain
				{
					return true;
				}
				has(gs, u, UnitType::sinks_in_ocean)
					&& !Player::knows_tech_with_flags(gs, owner, safe_in_ocean)
					&& terrain(gs) == ocean
			};
			if at_risk(cx.gs) {
				let race = player(cx.gs, owner as u32).race;
				let has_sailors = scenario::civilization(cx.gs, race).has_trait(sailors) as u8 != 0;
				if draw(
					cx.gs,
					if has_sailors {
						ship_loss_trait
					} else {
						ship_loss
					},
				) == 0
				{
					lost(cx, str_ship_sunk.get(), true);
					return;
				}
			}
			if scenario::unit_type(cx.gs, cx.gs.units[u].r#type).population_cost == 0
				&& cx.gs.units[u].state == Unit::fortified
				&& terrain(cx.gs) == jungle
				&& draw(cx.gs, jungle_loss) == 0
			{
				lost(cx, str_jungle_disease.get(), false);
				return;
			}
		}
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let unit_ = &cx.gs.units[u];
		if unit_.damage > 0
			&& (unit_.moves_used == 0 || unit_.status & healed_moving != 0)
			&& Unit::can_heal_at(cx.gs, u, x, y)
		{
			Unit::heal_turn(cx.gs, u);
			let unit_ = &cx.gs.units[u];
			if human(cx.gs, owner)
				&& !is_multiplayer(cx.gs)
				&& unit_.damage == 0
				&& unit_.state == Unit::fortified
				&& unit_.container == -1
			{
				let t = &cx.gs.tiles[tile_at(cx.gs, x, y)];
				if class_of(cx.gs, u) != land
					|| (t.is_water() == 0 && !t.has_city() && !t.has_colony())
				{
					Unit::wake(cx, u);
				}
			}
		}
		let state = cx.gs.units[u].state;
		if class_of(cx.gs, u) == sea && (state == Unit::fortified || state == air_superiority) {
			Unit::update_sight(cx, u, false, false, true);
		}
		if cx.gs.units[u].status & recon_out != 0 {
			Unit::clear_air_recon(cx, u);
		}
		cx.gs.units[u].moves_used = 0;
		cx.gs.units[u].status &= !turn_bits;
	}

	/// It leaves the group it moves with: its first escorter escorts its
	/// escortee instead, or takes over its go-to where it led; its escorters let
	/// go, and it stands without orders.
	pub fn leave_group(cx: &mut Cx<'_>, unit: UnitRef) {
		let u = unit;
		let mut local = 0;
		let id_at = |gs: &GameState, i: u32| gs.units[u].escorters.ids.items()[i as usize];
		let mut first_escorter = |cx: &mut Cx<'_>| {
			let id = cx.gs.units[u].escorters.next(&mut local, true);
			find_unit(cx.gs, id)
		};
		let mut i = 0;
		while i < cx.gs.units[u].escorters.ids.size() {
			if id_at(cx.gs, i) == -1 {
				i += 1;
				continue;
			}
			if let Some(v) = first_escorter(cx) {
				let escortee = cx.gs.units[u].escortee;
				Unit::set_escortee(cx, v, escortee);
			}
			break;
		}
		if cx.gs.units[u].escortee == -1
			&& let Some(v) = first_escorter(cx)
		{
			let (gx, gy) = (cx.gs.units[u].goto_x, cx.gs.units[u].goto_y);
			Unit::set_state(cx, v, Unit::go_to);
			cx.gs.units[v].goto_x = gx;
			cx.gs.units[v].goto_y = gy;
		}
		let mut i = 0;
		while cx.gs.units[u].escorters.ids.first.is_some()
			&& i < cx.gs.units[u].escorters.ids.size()
		{
			let id = id_at(cx.gs, i);
			i += 1;
			if id == -1 {
				continue;
			}
			if let Some(v) = find_unit(cx.gs, id) {
				Unit::set_escortee(cx, v, -1);
			}
		}
		let e = &mut cx.gs.units[u].escorters;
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
		Unit::set_escortee(cx, u, -1);
		cx.gs.units[u].group_move = 0;
		Unit::set_state(cx, u, Unit::no_orders);
	}

	/// Its despawn, which takes it out of the game: by `killer` (0 for none),
	/// counting the loss against its race's player, with an aircraft's
	/// passengers, and without a landmass update (`keep_landmass`,
	/// `keep_landmass_too`) or that and a king's replay (`quiet`); a flag
	/// taken home.
	pub fn despawn(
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
		let u = unit;
		if is_multiplayer(cx.gs) && MpObject::holds_unit(cx.gs, u) as u8 != 0 {
			let id = cx.gs.units[u].id;
			MpObject::forget_unit(cx.gs, id);
		}
		let (ux, uy) = (cx.gs.units[u].x, cx.gs.units[u].y);
		let landmass = cx.gs.tiles[tile_at(cx.gs, ux, uy)].get_landmass();
		let (id, owner, r#type) = (
			cx.gs.units[u].id,
			cx.gs.units[u].owner,
			cx.gs.units[u].r#type,
		);
		let is_king = has(cx.gs, u, UnitType::king);
		has(cx.gs, u, UnitType::flag_unit);
		let replay = |gs: &mut GameState, kind: u8, who: i32, what: Option<&[u8]>| {
			let (x, y) = (gs.units[u].x, gs.units[u].y);
			Replay::add(gs, kind, who, x, y, what, 0);
		};
		let flags = cx.gs.game.flags;
		if !quiet && is_king && flags & king_games != 0 {
			let name = name_of(cx.gs, u);
			replay(cx.gs, replay_king, owner, Some(&name));
		}
		if cx.gs.units[u].moving != 0 {
			cx.ui.drop_moving(u);
			cx.gs.units[u].moving = 0;
		}
		if cx.gs.units[u].group_move != 0 {
			Unit::leave_group(cx, u);
		}
		let race_player_byte = |gs: &GameState, race: i32| i32::from(race_player(gs, race) as i8);
		if count_loss {
			let rp = race_player(cx.gs, cx.gs.units[u].race);
			let unit_owner = cx.gs.units[u].owner;
			// The loss of a unit of a race that no player plays (a captured
			// worker's, its people gone) is counted by none: the original
			// writes before the players.
			if rp != unit_owner
				&& let Some(p) = cx.gs.players.get_mut(rp as u32 as usize)
			{
				p.relations[unit_owner as u32 as usize][units_lost] += 1;
			}
		}

		if flags & flag_games != 0 {
			let captured_elsewhere =
				cx.gs.scenario.game_setup.capture_any_flag != 0 && killer != 0 && killer != owner;
			if cx.gs.units[u].captive_race != -1 {
				let home = |cx: &mut Cx<'_>| {
					let captive_race = i32::from(cx.gs.units[u].captive_race);
					let to = if captive_race == -1 {
						-1
					} else {
						race_player_byte(cx.gs, captive_race)
					};
					let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
					Replay::add(cx.gs, replay_flag, to, x, y, None, 0);
					let captive = cx.gs.units[u].captive_type;
					let at = if captive_race == -1 {
						-1
					} else {
						race_player_byte(cx.gs, captive_race)
					};
					Player::spawn_at_capital(cx, at, i32::from(captive));
				};
				let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
				if cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() != 0 {
					if !captured_elsewhere {
						home(cx);
					}
				} else if flag_home || player(cx.gs, owner as u32).id == 0 {
					home(cx);
				} else {
					let captive_type = i32::from(cx.gs.units[u].captive_type);
					let made = Player::spawn_unit(
						cx,
						owner,
						captive_type,
						x,
						y,
						none as i32,
						none as i32,
						1,
						0,
						none as i32,
					);
					if let Some(made) = made {
						cx.gs.units[made].race = i32::from(cx.gs.units[u].captive_race);
					}
				}
			} else if has(cx.gs, u, UnitType::flag_unit) && flag_home && !captured_elsewhere {
				let race = cx.gs.units[u].race;
				replay(cx.gs, replay_flag, race, None);
				let r#type = cx.gs.units[u].r#type;
				Player::spawn_at_capital(cx, race, r#type);
			}
		}
		cx.ui.forget_unit(cx.gs, u);
		cx.gs.units[u].damage = Unit::max_hit_points(cx.gs, u).max(0);
		Unit::set_escortee(cx, u, none as i32);
		if flags & kill_score_games != 0 && killer != 0 && killer != owner {
			let rate = cx.gs.game.unknown_340[6];
			let points = scenario::unit_type(cx.gs, cx.gs.units[u].r#type).shield_cost / 10 * rate;
			let k = &mut cx.gs.players[killer as u32 as usize];
			k.victory_points[0] += points;
			k.unknown_15b8[1] += points;
		}

		let mut i = 0;
		while i <= cx.gs.unit_list.last {
			let at = i;
			i += 1;
			let Some(v) = cx.gs.unit_list.object(at) else {
				continue;
			};
			if cx.gs.units[v].escortee == id {
				Unit::set_escortee(cx, v, none as i32);
			}
			if cx.gs.units[v].container != id {
				continue;
			}
			let cls = class_of(cx.gs, u);
			let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
			if has(cx.gs, u, UnitType::army)
				|| (cls == air && lose_aircraft_passengers)
				|| (cls == sea && cx.gs.tiles[tile_at(cx.gs, x, y)].is_water() != 0)
			{
				Unit::despawn(cx, v, killer, false, false, false, false, false, false);
			} else {
				Unit::disembark(cx, v, none as i32, none as i32);
			}
		}
		Unit::r#move(cx, u, none as i32, none as i32);

		cx.gs.game.unit_count -= 1;
		cx.gs.players[owner as u32 as usize].unit_count -= 1;
		let bombards =
			|gs: &GameState| scenario::unit_type(gs, gs.units[u].r#type).bombard_strength > 0;
		let is_military = (|| {
			let gs = &mut *cx.gs;
			if Unit::attack_strength(gs, u) > 0 || Unit::defence_strength(gs, u) > 0 {
				return true;
			}
			if bombards(gs) && !has(gs, u, UnitType::cruise_missile) {
				return true;
			}
			let of_army = Unit::army_type(gs, u);
			if type_has(gs, gs.units[u].r#type, UnitType::nuclear) {
				return true;
			}
			if of_army != -1 && type_has(gs, of_army, UnitType::nuclear) {
				return true;
			}
			bombards(gs) && has(gs, u, UnitType::cruise_missile)
		})();
		if is_military {
			cx.gs.players[owner as u32 as usize].military_unit_count -= 1;
		}
		Player::unit_type_lost(cx.gs, owner, r#type, 1);
		let army_type = type_has(cx.gs, r#type, UnitType::army);
		let p = &mut cx.gs.players[owner as u32 as usize];
		if let Some(count) = array_at_mut(&mut p.unit_type_counts, r#type)
			&& *count != 0
		{
			*count -= 1;
			if army_type {
				p.army_count = (i32::from(p.army_count) - 1).max(0) as i16;
			}
		}
		cx.ui.forget_unit(cx.gs, u);
		UnitArt::release_animation(cx.es, &mut cx.gs.units[u].animation);
		cx.gs.units[u].unknown_1dc = 0;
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
		}
		if cx.ui.selected_unit() == Some(u) {
			cx.ui.select_unit(cx.gs, cx.es, None, 0);
		}
		if !keep_landmass && !keep_landmass_too && !quiet {
			let regicide = is_king && flags & regicide_landmass != 0;
			Player::check_elimination(cx, owner, i32::from(landmass), killer, regicide);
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
pub fn unit_set_moving(cx: &mut Cx<'_>, u: UnitRef, moving: u8) {
	let was = cx.gs.units[u].moving;
	if was == 0 && moving != 0 {
		cx.ui.add_moving(u);
	} else if was != 0 && moving == 0 {
		cx.ui.drop_moving(u);
	}
	cx.gs.units[u].moving = moving;
}

/// The flak's units of the turn none (units::flak_units_clear):
/// try_flying_over_tile clears and uses four candidates (0x005c68a0).
pub fn flak_units_clear(gs: &mut GameState) {
	for i in 0..flak_slots as usize {
		gs.flak_units[i] = None;
	}
}

/// The flak's units' exit destructor: cleared.
pub fn flak_units_destroy(gs: &mut GameState) -> u32 {
	flak_units_clear(gs);
	0
}

/// The stealth targets' vector's exit destructor: its block freed.
pub fn stealth_target_candidates_destroy(gs: &mut GameState) -> u32 {
	gs.stealth_target_candidates = Vec::new();
	0
}

#[cfg(test)]
mod tests {
	use super::*;

	/// Checks culture addition clamping at 0, including signed 32-bit wraparound
	/// past `i32::MAX`.
	#[test]
	fn culture_adds_as_the_cpp() {
		let mut c = Culture::default();
		c.total = 5;
		assert_eq!([c.add(0x7fff_ffff), c.add(-30), c.add(10)], [0, 0, 10]);
	}
}
