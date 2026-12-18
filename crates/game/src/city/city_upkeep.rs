//! A city's turn: the parts of its upkeep that base_upkeep takes in turn, and
//! the experience of the units it makes.

use civ3_base::x86::divide_error;
use civ3_engine::animation::Animation;
use civ3_engine::graphics::snippets::{text_param_int, text_param_string};
use civ3_engine::unit_art::UnitArt;

use crate::biq::building::Building;
use crate::city::{Citizen, City, CityRef, entry_at};
use crate::engine::graphics::animation::UnitArtEffects;
use crate::engine::graphics::unit_art::AnimationAt;
use crate::interface::{NoticeAction, Screen};
use crate::map::occupancy::count_units_at;
use crate::net::multiplayer::is_multiplayer;
use crate::player::Leader;
use crate::state::{Cx, GameState, player, scenario};

const STR_BLDG_PRODS_UNIT: &[u8] = b"BLDG_PRODS_UNIT";
const STR_RESISTANCEQUELLED: &[u8] = b"RESISTANCEQUELLED";
const STR_SUMMARY_NEW_SMALL_WONDER: &[u8] = b"SUMMARY_NEW_SMALL_WONDER";

// The units that quell resistance (count_units_at's filter 4), and the
// pause of the map's messages.
const QUELLING_UNITS: u32 = 4;
const MESSAGE_PAUSE: u32 = 1;
const NONE: u32 = 0xFFFF_FFFF;
// The experience levels of a new unit: regular and veteran, of the EXPR
// records 0 to 3.
const REGULAR: i32 = 1;
const VETERAN: i32 = 2;
const MOST_EXPERIENCED: i32 = 3;

fn on_screen(cx: &Cx<'_>, city: CityRef) -> bool {
	i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player()
}

/// Whether the city has a building, not obsolete for its owner, of the
/// flag.
fn has_with(gs: &GameState, city: CityRef, flag: u32) -> bool {
	let owner = i32::from(gs.cities[city].owner);
	let mut found = false;
	for building_id in 0..gs.scenario.building_count {
		if City::has_improvement(gs, city, building_id, true)
			&& scenario::building(gs, building_id).flags & flag != 0
		{
			let tech = scenario::building(gs, building_id).obsolete_by;
			if tech < 0 || !Leader::has_tech(gs, owner, tech) {
				found = true;
			}
		}
	}
	found
}

fn text(cx: &mut Cx<'_>, i: u32, s: &[u8]) {
	text_param_string(cx.es, i, s, NONE as i32, NONE as i32);
}

impl City {
	/// The experience of a unit of a type it makes: a veteran of a building
	/// for its class, a regular else; a type of no class of the three is
	/// regular.
	pub fn unit_experience(gs: &mut GameState, city: CityRef, r#type: i32) -> i32 {
		let flag = match scenario::unit_type(gs, r#type).unit_class {
			0 => Building::VETERAN_LAND_UNITS,
			1 => Building::VETERAN_SEA_UNITS,
			2 => Building::VETERAN_AIR_UNITS,
			_ => return REGULAR,
		};
		if has_with(gs, city, flag) {
			VETERAN
		} else {
			REGULAR
		}
	}

	/// Its resistance quelled by its units: those that quell resistance, each
	/// as many times as its owner's difficulty's quelled citizens, ask the
	/// first resisting citizen again whether it resists; the screen's player
	/// hears how many stopped where some still resist.
	pub fn quell_resistance_check(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		let mut resisting = City::num_resisters(gs, city, -1);
		let city_data = &gs.cities[city];
		let per_unit = scenario::difficulty(gs, player(gs, u32::from(city_data.owner)).difficulty)
			.quelled_citizens;
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		let units = count_units_at(gs, x, y, QUELLING_UNITS, -1, 0, -1);
		let tries = (units as u32).wrapping_mul(per_unit as u32) as i32;
		let mut ended = 0;
		for _ in 0..tries {
			if resisting <= 0 {
				return;
			}
			let mut i = 0;
			while i <= cx.gs.cities[city].citizens.last {
				let at = i;
				i += 1;
				let Some(z) = cx.gs.cities[city].citizens.object(at) else {
					continue;
				};
				if cx.gs.citizens[z].status == 0 {
					continue;
				}
				if !Citizen::update_resistance(cx, z, false) {
					resisting -= 1;
					ended += 1;
				}
				break;
			}
		}
		if resisting <= 0 || ended <= 0 || !on_screen(cx, city) {
			return;
		}
		text_param_int(cx.es, 0, ended);
		let city_data = &cx.gs.cities[city];
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		cx.ui.map_message(
			cx.gs,
			cx.es,
			x,
			y,
			STR_RESISTANCEQUELLED,
			MESSAGE_PAUSE as i32,
		);
	}

	/// The units its buildings make: each building it has, not obsolete,
	/// that makes a unit counts its timer up to its frequency, then makes the
	/// unit where the city has the building's resources, of the experience
	/// of the city's buildings, which the screen's player hears of.
	///
	/// A building past the city's timers makes none, where the original
	/// counts through their null.
	pub fn check_for_wonder_unit_production(cx: &mut Cx<'_>, city: CityRef) {
		for building_id in 0..cx.gs.scenario.building_count {
			let gs = &mut *cx.gs;
			if !City::has_improvement(gs, city, building_id, true) {
				continue;
			}
			let owner = i32::from(gs.cities[city].owner);
			let tech = scenario::building(gs, building_id).obsolete_by;
			if tech >= 0 && Leader::has_tech(gs, owner, tech) {
				continue;
			}
			let bldg = scenario::building(gs, building_id);
			if bldg.flags & Building::PRODUCES_UNIT == 0 {
				continue;
			}
			let (frequency, r#type, resources) = (
				bldg.unit_frequency,
				bldg.unit_produced,
				bldg.required_resources,
			);
			let Some(timer) = gs.cities[city]
				.timer_vector
				.items_mut()
				.get_mut(building_id as usize)
			else {
				continue;
			};
			if *timer < frequency - 1 {
				*timer += 1;
				continue;
			}
			if r#type == -1 {
				continue;
			}
			let mut has = true;
			let mut k = 0;
			while k < 2 && has {
				let r = resources[k];
				if r != -1 && !City::has_resource(gs, city, r) {
					has = false;
				}
				k += 1;
			}
			if !has {
				continue;
			}
			gs.cities[city].timer_vector.items_mut()[building_id as usize] = 0;
			let city_data = &gs.cities[city];
			let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
			let Some(unit) = Leader::spawn_unit(
				cx,
				owner,
				r#type,
				x,
				y,
				NONE as i32,
				NONE as i32,
				0,
				0,
				NONE as i32,
			) else {
				continue;
			};
			let level = City::unit_experience(cx.gs, city, r#type);
			cx.gs.units[unit].experience = level.clamp(0, MOST_EXPERIENCED);
			if !on_screen(cx, city) {
				continue;
			}
			let building = scenario::building(cx.gs, building_id).name.view().to_vec();
			text(cx, 0, &building);
			let name = cx.gs.cities[city].name.view().to_vec();
			text(cx, 1, &name);
			let unit_name = scenario::unit_type(cx.gs, r#type).name.view().to_vec();
			text(cx, 2, &unit_name);
			cx.ui.map_message(
				cx.gs,
				cx.es,
				x,
				y,
				STR_BLDG_PRODS_UNIT,
				MESSAGE_PAUSE as i32,
			);
		}
	}

	/// Its animation of `kind` set up on its tile (0x004c0ac0), made anew as
	/// the city's of `kind` (effect_animation_load): the one it has released
	/// where it animates (the zone of control's flag) and has one; at the
	/// city's tile, facing 5, nothing queued; with `random_start`, from a
	/// frame at random below the attack's count. The third argument is not
	/// read.
	///
	/// An art that did not load has no frames, which ends the game with the
	/// divide error of the original's divide by none, where the original
	/// reads the frames through the null art.
	pub fn attach_animation(cx: &mut Cx<'_>, city: CityRef, kind: i32, random_start: bool) {
		const FACING: i32 = 5;
		let city_data = &mut cx.gs.cities[city];
		if city_data.animation.holds_art != 0 && city_data.animation_id != 0 {
			UnitArt::release_animation(cx.es, &mut city_data.animation);
			city_data.animation_id = 0;
		}
		cx.gs.cities[city].animation_id = kind;
		UnitArt::load_effect(cx, AnimationAt::City(city), kind);
		let city_data = &mut cx.gs.cities[city];
		let (x, y) = (i32::from(city_data.x), i32::from(city_data.y));
		let animation = &mut city_data.animation;
		animation.status.tile_x = x;
		animation.status.tile_y = y;
		// The map's pixels of the tile, halved as the original divides them.
		let px = |v: i32, shift: u32| ((v as u32) << shift) as i32 / 2;
		animation.set_current_xy(px(x, 7), px(y, 6));
		animation.set_requested_xy(px(x, 7), px(y, 6));
		animation.status.required_direction = FACING;
		if !random_start {
			return;
		}
		animation.status.current_animation = Animation::ATTACK;
		let frames = animation.info.map_or(0, |info| {
			cx.es.unit_type_arts[info].anim_length(Animation::ATTACK)
		});
		let drawn = cx.es.rand.rand() as i32;
		if frames == 0 {
			divide_error("City::attach_animation");
		}
		let animation = &mut cx.gs.cities[city].animation;
		animation.frame = drawn % frames;
		animation.status.set_required_animation(Animation::BLANK);
	}

	/// Its turn's upkeep (0x004be970, C3X's City_do_upkeep): its citizens
	/// put to work, its culture flip (which ends the turn where it flips), its
	/// counters of this turn and of unhappy turns counted down and its
	/// buildings' units made; each small wonder it is the first of its
	/// owner's cities to be able to build announced
	/// (SUMMARY_NEW_SMALL_WONDER to the screen's player outside a network
	/// game); its citizens assimilated, resistance quelled, pollution,
	/// disease, a meltdown, disorder and celebration; the food it eats, its
	/// yields and happiness, its growth; for an AI, its sales of replaced
	/// buildings and its management; its production and its culture; the
	/// plague's animation released where the plague is over; the aerial view
	/// redrawn where it shows the city; and the city screen opened where a
	/// popup asked to zoom to it.
	pub fn base_upkeep(cx: &mut Cx<'_>, city: CityRef) {
		const PLAGUE_ANIMATION: i32 = 0xb;
		cx.gs.zoom_to_city = 0;
		City::ai_employ_citizens(cx.gs, city, false);
		if City::conversion_check(cx, city) {
			return;
		}
		let city_data = &mut cx.gs.cities[city];
		city_data.status &= !City::AIRLIFTED;
		city_data.teleports = 0;
		city_data.draft_count = 0;
		for f in [
			&mut city_data.draft_unhappy_turns,
			&mut city_data.rush_unhappy_turns,
			&mut city_data.propaganda_unhappy,
		] {
			if *f > 0 {
				*f -= 1;
			}
		}
		City::check_for_wonder_unit_production(cx, city);
		for building_id in 0..cx.gs.scenario.building_count {
			let gs = &mut *cx.gs;
			if scenario::building(gs, building_id).characteristics & Building::SMALL_WONDER == 0 {
				continue;
			}
			let owner = usize::from(gs.cities[city].owner);
			let announced =
				entry_at(&mut gs.players[owner].small_wonders_announced, building_id).map(|a| *a);
			if announced != Some(0) {
				continue;
			}
			if !City::can_build_improvement(gs, city, building_id, true) {
				continue;
			}
			if let Some(a) = entry_at(&mut gs.players[owner].small_wonders_announced, building_id) {
				*a = 1;
			}
			if !on_screen(cx, city) || is_multiplayer(cx.gs) {
				continue;
			}
			let name = scenario::building(cx.gs, building_id).name.view().to_vec();
			text(cx, 0, &name);
			cx.ui.notice(
				cx.gs,
				cx.es,
				STR_SUMMARY_NEW_SMALL_WONDER,
				NoticeAction::None,
			);
		}
		let mut i = 0;
		while i <= cx.gs.cities[city].citizens.last {
			if let Some(z) = cx.gs.cities[city].citizens.object(i) {
				Citizen::assimilate(cx.gs, z);
			}
			i += 1;
		}
		City::quell_resistance_check(cx, city);
		City::pollution_check(cx, city);
		City::disease_check(cx, city);
		City::meltdown_check(cx, city);
		City::handle_civil_disorder(cx, city);
		City::handle_we_love_king(cx, city);
		let gs = &mut *cx.gs;
		let eaten = if gs.cities[city].status & City::CIVIL_DISORDER != 0 {
			gs.cities[city].tile_yields[0]
		} else {
			let resisting = City::num_resisters(gs, city, -1);
			((gs.cities[city].population.size - resisting) as u32)
				.wrapping_mul(gs.scenario.rules.food_per_citizen as u32) as i32
		};
		let city_data = &mut gs.cities[city];
		city_data.yields[City::FOOD_EATEN as usize] = eaten;
		city_data.yields[City::FOOD_SURPLUS as usize] =
			(city_data.tile_yields[0] as u32).wrapping_sub(eaten as u32) as i32;
		City::recompute_production(gs, city);
		City::recompute_commerce(gs, city);
		City::recompute_happiness(gs, city);
		City::base_growth(cx, city);
		if cx.gs.cities[city].population.size == 0 {
			return;
		}
		let id = player(cx.gs, u32::from(cx.gs.cities[city].owner)).id;
		if cx.gs.game.human_players & (1u32 << (id as u32 & 31)) == 0 {
			City::ai_base_scrap(cx, city);
			City::ai_base_manage(cx, city);
		}
		City::base_production(cx, city);
		if cx.gs.cities[city].population.size == 0 {
			return;
		}
		City::culture_upkeep(cx, city);
		let city_data = &mut cx.gs.cities[city];
		if city_data.plague.infected == 0 && city_data.animation_id == PLAGUE_ANIMATION {
			UnitArt::release_animation(cx.es, &mut city_data.animation);
			city_data.animation_id = 0;
		}
		if cx.ui.aerial_city() == Some(city) && cx.gs.scenario.game_setup.is_scenario == 0 {
			cx.ui.refresh(cx.gs, cx.es, Screen::CityView);
		}
		if cx.gs.zoom_to_city != 0 {
			cx.ui.open_city(cx.gs, cx.es, city, 0);
		}
	}
}
