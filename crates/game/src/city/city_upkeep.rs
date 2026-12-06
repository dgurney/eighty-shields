//! A city's turn: the parts of its upkeep that do_upkeep takes in turn, and
//! the experience of the units it makes.

use civ3_base::string;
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
use crate::player::Player;
use crate::state::{Cx, GameState, player, scenario};

string!(str_bldg_prods_unit = b"BLDG_PRODS_UNIT");
string!(str_resistancequelled = b"RESISTANCEQUELLED");
string!(str_summary_new_small_wonder = b"SUMMARY_NEW_SMALL_WONDER");

// The units that quell resistance (count_units_at's filter 4), and the
// pause of the map's messages.
const quelling_units: u32 = 4;
const message_pause: u32 = 1;
const none: u32 = 0xFFFF_FFFF;
// The experience levels of a new unit: regular and veteran, of the EXPR
// records 0 to 3.
const regular: i32 = 1;
const veteran: i32 = 2;
const most_experienced: i32 = 3;

fn on_screen(cx: &Cx<'_>, city: CityRef) -> bool {
	i32::from(cx.gs.cities[city].owner) == cx.ui.screen_player()
}

/// Whether the city has a building, not obsolete for its owner, of the
/// flag.
fn has_with(gs: &GameState, city: CityRef, flag: u32) -> bool {
	let owner = i32::from(gs.cities[city].owner);
	let mut found = false;
	let mut b = 0;
	while b < gs.scenario.building_count {
		if City::has_improvement(gs, city, b, true) && scenario::building(gs, b).flags & flag != 0 {
			let tech = scenario::building(gs, b).obsolete_by;
			if tech < 0 || !Player::has_tech(gs, owner, tech) {
				found = true;
			}
		}
		b += 1;
	}
	found
}

fn text(cx: &mut Cx<'_>, i: u32, s: &[u8]) {
	text_param_string(cx.es, i, s, none as i32, none as i32);
}

impl City {
	/// The experience of a unit of a type it makes: a veteran of a building
	/// for its class, a regular else; a type of no class of the three is
	/// regular.
	pub fn unit_experience(gs: &mut GameState, city: CityRef, r#type: i32) -> i32 {
		let flag = match scenario::unit_type(gs, r#type).unit_class {
			0 => Building::veteran_land_units,
			1 => Building::veteran_sea_units,
			2 => Building::veteran_air_units,
			_ => return regular,
		};
		if has_with(gs, city, flag) {
			veteran
		} else {
			regular
		}
	}

	/// Its resistance quelled by its units: those that quell resistance, each
	/// as many times as its owner's difficulty's quelled citizens, ask the
	/// first resisting citizen again whether it resists; the screen's player
	/// hears how many stopped where some still resist.
	pub fn quell_resistance(cx: &mut Cx<'_>, city: CityRef) {
		let gs = &mut *cx.gs;
		let mut resisting = City::resisting_citizens(gs, city, -1);
		let c = &gs.cities[city];
		let per_unit =
			scenario::difficulty(gs, player(gs, u32::from(c.owner)).difficulty).quelled_citizens;
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		let units = count_units_at(gs, x, y, quelling_units, -1, 0, -1);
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
				if Citizen::update_resistance(cx, z, false) == 0 {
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
		let c = &cx.gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		cx.ui.map_message(
			cx.gs,
			cx.es,
			x,
			y,
			str_resistancequelled.get(),
			message_pause as i32,
		);
	}

	/// The units its buildings make: each building it has, not obsolete,
	/// that makes a unit counts its timer up to its frequency, then makes the
	/// unit where the city has the building's resources, of the experience
	/// of the city's buildings, which the screen's player hears of.
	///
	/// A building past the city's timers makes none, where the original
	/// counts through their null.
	pub fn produce_units(cx: &mut Cx<'_>, city: CityRef) {
		let mut b = 0;
		while b < cx.gs.scenario.building_count {
			let at = b;
			b += 1;
			let gs = &mut *cx.gs;
			if !City::has_improvement(gs, city, at, true) {
				continue;
			}
			let owner = i32::from(gs.cities[city].owner);
			let tech = scenario::building(gs, at).obsolete_by;
			if tech >= 0 && Player::has_tech(gs, owner, tech) {
				continue;
			}
			let bldg = scenario::building(gs, at);
			if bldg.flags & Building::produces_unit == 0 {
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
				.get_mut(at as usize)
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
			gs.cities[city].timer_vector.items_mut()[at as usize] = 0;
			let c = &gs.cities[city];
			let (x, y) = (i32::from(c.x), i32::from(c.y));
			let Some(u) = Player::spawn_unit(
				cx,
				owner,
				r#type,
				x,
				y,
				none as i32,
				none as i32,
				0,
				0,
				none as i32,
			) else {
				continue;
			};
			let level = City::unit_experience(cx.gs, city, r#type);
			cx.gs.units[u].experience = level.clamp(0, most_experienced);
			if !on_screen(cx, city) {
				continue;
			}
			let building = scenario::building(cx.gs, at).name.view().to_vec();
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
				str_bldg_prods_unit.get(),
				message_pause as i32,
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
	pub fn animation_setup(
		cx: &mut Cx<'_>,
		city: CityRef,
		kind: i32,
		random_start: bool,
		unread: u32,
	) {
		const facing: i32 = 5;
		let c = &mut cx.gs.cities[city];
		if c.animation.holds_art != 0 && c.animation_id != 0 {
			UnitArt::release_animation(cx.es, &mut c.animation);
			c.animation_id = 0;
		}
		cx.gs.cities[city].animation_id = kind;
		UnitArt::load_effect(cx, AnimationAt::city(city), kind);
		let c = &mut cx.gs.cities[city];
		let (x, y) = (i32::from(c.x), i32::from(c.y));
		let a = &mut c.animation;
		a.tile_x = x;
		a.tile_y = y;
		// The map's pixels of the tile, halved as the original divides them.
		let px = |v: i32, shift: u32| ((v as u32) << shift) as i32 / 2;
		a.set_position(px(x, 7), px(y, 6));
		a.set_target(px(x, 7), px(y, 6));
		a.direction = facing;
		if !random_start {
			return;
		}
		a.kind = Animation::attack;
		let frames = a.info.map_or(0, |info| {
			cx.es.unit_type_arts[info].frame_count(Animation::attack)
		});
		let drawn = cx.es.rand.rand() as i32;
		if frames == 0 {
			divide_error("City::animation_setup");
		}
		let a = &mut cx.gs.cities[city].animation;
		a.frame = drawn % frames;
		// The original clears it through a 4-byte setter that the linker
		// folded with method_set_dword_at_8 (0x00403cc0), of the object at
		// its 4.
		a.queued_kind = 0;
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
	pub fn do_upkeep(cx: &mut Cx<'_>, city: CityRef) {
		// Its status bit that the upkeep clears [what: not known], and the
		// plague's animation.
		const status_4: u32 = 4;
		const plague_animation: i32 = 0xb;
		cx.gs.zoom_to_city = 0;
		City::assign_citizens(cx.gs, city, 0);
		if City::culture_flip(cx, city) {
			return;
		}
		let c = &mut cx.gs.cities[city];
		c.status &= !status_4;
		c.teleports = 0;
		c.draft_count = 0;
		for f in [
			&mut c.draft_unhappy_turns,
			&mut c.rush_unhappy_turns,
			&mut c.propaganda_unhappy,
		] {
			if *f > 0 {
				*f -= 1;
			}
		}
		City::produce_units(cx, city);
		let mut b = 0;
		while b < cx.gs.scenario.building_count {
			let at = b;
			b += 1;
			let gs = &mut *cx.gs;
			if scenario::building(gs, at).characteristics & Building::small_wonder == 0 {
				continue;
			}
			let owner = usize::from(gs.cities[city].owner);
			let announced =
				entry_at(&mut gs.players[owner].small_wonders_announced, at).map(|a| *a);
			if announced != Some(0) {
				continue;
			}
			if !City::can_build_improvement(gs, city, at, 1) {
				continue;
			}
			if let Some(a) = entry_at(&mut gs.players[owner].small_wonders_announced, at) {
				*a = 1;
			}
			if !on_screen(cx, city) || is_multiplayer(cx.gs) {
				continue;
			}
			let name = scenario::building(cx.gs, at).name.view().to_vec();
			text(cx, 0, &name);
			cx.ui.notice(
				cx.gs,
				cx.es,
				str_summary_new_small_wonder.get(),
				NoticeAction::none,
			);
		}
		let mut i = 0;
		while i <= cx.gs.cities[city].citizens.last {
			if let Some(z) = cx.gs.cities[city].citizens.object(i) {
				Citizen::assimilate(cx.gs, z);
			}
			i += 1;
		}
		City::quell_resistance(cx, city);
		City::spawn_pollution(cx, city);
		City::disease(cx, city);
		City::meltdown(cx, city);
		City::disorder(cx, city);
		City::celebration(cx, city);
		let gs = &mut *cx.gs;
		let eaten = if gs.cities[city].status & City::civil_disorder != 0 {
			gs.cities[city].tile_yields[0]
		} else {
			let resisting = City::resisting_citizens(gs, city, -1);
			((gs.cities[city].population.size - resisting) as u32)
				.wrapping_mul(gs.scenario.rules.food_per_citizen as u32) as i32
		};
		let c = &mut gs.cities[city];
		c.yields[City::food_eaten as usize] = eaten;
		c.yields[City::food_surplus as usize] =
			(c.tile_yields[0] as u32).wrapping_sub(eaten as u32) as i32;
		City::recompute_production(gs, city);
		City::recompute_commerce(gs, city);
		City::recompute_happiness(gs, city);
		City::grow(cx, city);
		if cx.gs.cities[city].population.size == 0 {
			return;
		}
		let id = player(cx.gs, u32::from(cx.gs.cities[city].owner)).id;
		if cx.gs.game.human_players & (1u32 << (id as u32 & 31)) == 0 {
			City::sell_replaced(cx, city);
			City::ai_manage(cx, city);
		}
		City::do_production(cx, city);
		if cx.gs.cities[city].population.size == 0 {
			return;
		}
		City::update_culture(cx, city);
		let c = &mut cx.gs.cities[city];
		if c.ctpg.infected == 0 && c.animation_id == plague_animation {
			UnitArt::release_animation(cx.es, &mut c.animation);
			c.animation_id = 0;
		}
		if cx.ui.aerial_city() == Some(city) && cx.gs.scenario.game_setup.unknown_1a72 == 0 {
			cx.ui.refresh(cx.gs, cx.es, Screen::aerial);
		}
		if cx.gs.zoom_to_city != 0 {
			cx.ui.open_city(cx.gs, cx.es, city, 0);
		}
	}
}
