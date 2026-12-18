//! The tutorial's lessons of a selected unit.

use civ3_base::literals::Text;
use civ3_engine::graphics::snippets::text_param_string;

use crate::city::CityRef;
use crate::game::Game;
use crate::image_strings::*;
use crate::interface::{Popup, PopupKind};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city as map_nearest_city;
use crate::map::{Civ3World, Tile, TileRef};
use crate::player::Leader;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, scenario};
use crate::tutorial::Civ3Tutorial;
use crate::unit::UnitRef;

/// The lessons' keys (tutorial_keys), by lesson, which nothing changes.
const TUTORIAL_KEYS: [Text; 22] = [
	STR_TUTORIAL_KEYS_0,
	STR_TUTORIAL_KEYS_1,
	STR_TUTORIAL_KEYS_2,
	STR_TUTORIAL_KEYS_3,
	STR_TUTORIAL_KEYS_4,
	STR_TUTORIAL_KEYS_5,
	STR_TUTORIAL_KEYS_6,
	STR_TUTORIAL_KEYS_7,
	STR_TUTORIAL_KEYS_8,
	STR_TUTORIAL_KEYS_9,
	STR_TUTORIAL_KEYS_10,
	STR_TUTORIAL_KEYS_11,
	STR_TUTORIAL_KEYS_12,
	STR_TUTORIAL_KEYS_13,
	STR_TUTORIAL_KEYS_14,
	STR_TUTORIAL_KEYS_15,
	STR_TUTORIAL_KEYS_16,
	STR_TUTORIAL_KEYS_17,
	STR_TUTORIAL_KEYS_18,
	STR_TUTORIAL_KEYS_19,
	STR_TUTORIAL_KEYS_20,
	STR_TUTORIAL_KEYS_21,
];

// The popup's flag that the lessons set as they show.
const LESSON_FLAG: u32 = 0x4000;

// The worker jobs the lessons ask a player can do on the unit's tile.
const JOB_MINE: i32 = 0;
const JOB_IRRIGATE: i32 = 1;
const JOB_ROAD: i32 = 3;

// A lesson past the 22, which none of a site's counts calls for.
const NO_LESSON: i32 = 22;

/// A lesson's key (tutorial_keys).
fn key(lesson: i32) -> &'static [u8] {
	TUTORIAL_KEYS[lesson as usize].get()
}

/// The tutorial's text file resolved in the scenario's folders.
fn script(cx: &mut Cx<'_>) -> Vec<u8> {
	let file = cx.gs.tutorial_file.get();
	Scenario::resolve(cx, file, true).to_vec()
}

/// A lesson as the lessons inline it where the tutorial runs: its text set
/// by the popup's text slot (0x170), the lesson's flag (where `flag`) and
/// the popup shown.
fn show(cx: &mut Cx<'_>, lesson: i32, flag: bool) {
	if cx.gs.tutorial.active == 0 {
		return;
	}
	let mut popup = Popup::new(cx, PopupKind::TutorialLesson);
	let path = script(cx);
	let lesson_key = key(lesson);
	popup.text_from(cx, &path, lesson_key, -1, None, 0);
	if flag {
		popup.add_flags(cx, LESSON_FLAG);
	}
	popup.show(cx);
	popup.release(cx);
}

/// The unit's tile.
fn tile_of(gs: &GameState, unit_ref: UnitRef) -> TileRef {
	let unit = &gs.units[unit_ref];
	gs.scenario.map.tile_at(gs, unit.x, unit.y)
}

/// The city nearest the unit of its owner on its landmass (find_nearest_city),
/// or none. The original pushes only the first four of its seven arguments:
/// the last three are the landmass's, which the tile's slot 0xb8 leaves
/// pushed. Here all seven are passed, which puts the same values in the same
/// slots.
fn nearest_city(gs: &mut GameState, unit: UnitRef) -> Option<CityRef> {
	let tile = tile_of(gs, unit);
	let landmass = gs.tiles[tile].continent();
	let (x, y, owner) = (gs.units[unit].x, gs.units[unit].y, gs.units[unit].owner);
	map_nearest_city(gs, x, y, owner, i32::from(landmass), -1, -1, None)
}

/// Whether the unit's owner can do the job on its tile.
fn can_do(cx: &mut Cx<'_>, unit: UnitRef, job: i32) -> bool {
	let (x, y, owner) = (
		cx.gs.units[unit].x,
		cx.gs.units[unit].y,
		cx.gs.units[unit].owner,
	);
	Leader::can_terraform(cx, owner, job, x, y, false)
}

/// A text parameter set (text_param_string) to `text`; a text the tutorial
/// has not loaded is the original's null, which leaves the parameter.
fn param(cx: &mut Cx<'_>, index: u32, text: Option<&[u8]>) {
	if let Some(text) = text {
		text_param_string(cx.es, index, text, -1, -1);
	}
}

/// Of the tutorial's texts, the one of a lake within the unit's reach or
/// not (its 2788 and 2784).
fn lake_text(gs: &GameState, unit_ref: UnitRef) -> Option<Vec<u8>> {
	let unit = &gs.units[unit_ref];
	let lake = Civ3World::is_lake_in_radius(gs, unit.x, unit.y, 9);
	gs.tutorial.texts[usize::from(lake)].clone()
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// The first resource of the unit's eight neighbours and its tile, in
/// neighbour order, that is a luxury or not (by `luxury`), tradable and of
/// a tech its owner knows. A resource past the GOOD records (an edited
/// save's tile) is none of them, where the original reads past the records.
fn resource_near(gs: &GameState, unit_ref: UnitRef, luxury: bool) -> Option<i32> {
	let map = &gs.scenario.map;
	let wrap = |v: i32, size: i32, flag: u32| {
		if map.wrap_flags & flag == 0 {
			return v;
		}
		if v < 0 {
			size + v
		} else if v >= size {
			v - size
		} else {
			v
		}
	};
	let unit = &gs.units[unit_ref];
	for k in 0..9 {
		let (dx, dy) = neighbor_offset(k);
		let x = wrap(unit.x + dx, map.width, Civ3World::WRAPS_X);
		let y = wrap(unit.y + dy, map.height, Civ3World::WRAPS_Y);
		if !map.in_bounds(x, y) {
			continue;
		}
		let r = gs.tiles[map.tile_at(gs, x, y)].resource();
		if !(0..gs.scenario.resource_count).contains(&r) {
			continue;
		}
		let record = scenario::resource(gs, r);
		if record.is_luxury() == luxury
			&& record.is_tradable()
			&& Leader::has_tech(gs, unit.owner, record.required_tech)
		{
			return Some(r);
		}
	}
	None
}

impl Civ3Tutorial {
	/// (0x005b0cf0) A lesson where the tutorial runs: its text by
	/// `lesson_key`, the popup's window moved to where the popup wants to be
	/// where `flags`' bit 0 says, the flags joined to the popup's, and the
	/// popup shown.
	pub fn show_message(cx: &mut Cx<'_>, lesson_key: &[u8], flags: u32) {
		if cx.gs.tutorial.active == 0 {
			return;
		}
		let mut popup = Popup::new(cx, PopupKind::TutorialLesson);
		let path = script(cx);
		popup.text_from(cx, &path, lesson_key, -1, None, 0);
		if flags & 1 != 0 {
			popup.place(cx);
		}
		popup.add_flags(cx, flags);
		popup.show(cx);
		popup.release(cx);
	}

	/// (0x005b0da0) Where the tutorial runs, the lesson of the selected unit,
	/// any lesson's popup taken down first: a settler's first message, then
	/// its city site's; a worker's first move, then its jobs' (irrigation,
	/// mines, roads), a strategic resource near it with the unit type that
	/// needs it, a strategic luxury near it, and connecting cities once its
	/// owner has two; another unit's of the first military unit, if it can
	/// attack, then one city's.
	pub fn do_tutorial(cx: &mut Cx<'_>) {
		if cx.gs.tutorial.active == 0 {
			return;
		}
		cx.ui.take_down_lesson(cx.gs, cx.es);
		let Some(u) = cx.ui.selected_unit() else {
			return;
		};
		let mut own_popup = Popup::new(cx, PopupKind::TutorialLesson);
		Civ3Tutorial::selected_unit_lessons(cx, &mut own_popup, u);
		own_popup.release(cx);
	}

	fn selected_unit_lessons(cx: &mut Cx<'_>, own_popup: &mut Popup, unit: UnitRef) {
		// The first lessons' own showing: their text by Popup::set_text_key
		// (or for the first military unit Popup::form_set_text, the same
		// slot), the lesson's flag and the popup shown.
		let first = |cx: &mut Cx<'_>, own_popup: &mut Popup, lesson: i32| {
			if cx.gs.tutorial.active != 0 {
				let path = script(cx);
				own_popup.text_from(cx, &path, key(lesson), -1, None, 0);
				own_popup.add_flags(cx, LESSON_FLAG);
				own_popup.show(cx);
			}
			cx.gs.tutorial.given[lesson as usize] += 1;
		};
		let given = |cx: &Cx<'_>, lesson: i32| cx.gs.tutorial.given[lesson as usize];
		let r#type = cx.gs.units[unit].r#type;
		if r#type == 0 {
			if given(cx, Civ3Tutorial::FIRST_MESSAGE) == 0 {
				return first(cx, own_popup, Civ3Tutorial::FIRST_MESSAGE);
			}
			Civ3Tutorial::teach_build_city(cx, unit);
			return;
		}
		if r#type != 1 {
			let attack = scenario::unit_type(cx.gs, r#type).attack;
			if attack != 0 && given(cx, Civ3Tutorial::FIRST_MILITARY_UNIT) == 0 {
				return first(cx, own_popup, Civ3Tutorial::FIRST_MILITARY_UNIT);
			}
			Civ3Tutorial::teach_one_city(cx, unit);
			return;
		}
		if given(cx, Civ3Tutorial::FIRST_MOVE) == 0 {
			return first(cx, own_popup, Civ3Tutorial::FIRST_MOVE);
		}
		if Civ3Tutorial::teach_irrigate(cx, unit) {
			return;
		}
		if Civ3Tutorial::teach_mine(cx, unit) {
			return;
		}
		if Civ3Tutorial::teach_road(cx, unit) {
			return;
		}
		if given(cx, Civ3Tutorial::STRATEGIC_RESOURCE) == 0
			&& let Some(r) = Civ3Tutorial::nearest_available_strategic_resource(cx.gs, unit)
		{
			let name = scenario::resource(cx.gs, r).name.view().to_vec();
			param(cx, 0, Some(&name));
			if let Some(needing) = Civ3Tutorial::first_proto_needing_resource(cx.gs, r) {
				let name = scenario::unit_type(cx.gs, needing).name.view().to_vec();
				param(cx, 1, Some(&name));
				Civ3Tutorial::show_message(cx, key(Civ3Tutorial::STRATEGIC_RESOURCE), LESSON_FLAG);
				cx.gs.tutorial.given[Civ3Tutorial::STRATEGIC_RESOURCE as usize] += 1;
				return;
			}
		}
		if Civ3Tutorial::teach_luxuries(cx, unit) {
			return;
		}
		if given(cx, Civ3Tutorial::CONNECT_CITIES) != 0 {
			return;
		}
		let owner = cx.gs.units[unit].owner;
		if cx.gs.players[owner as usize].city_count < 2 {
			return;
		}
		Civ3Tutorial::show_message(cx, key(Civ3Tutorial::CONNECT_CITIES), LESSON_FLAG);
		cx.gs.tutorial.given[Civ3Tutorial::CONNECT_CITIES as usize] += 1;
	}

	/// (0x005b1050) Of a settler, while fewer than two of the good city
	/// site's lessons were given: the one its tile's site value
	/// (game_city_site_value) calls for (best_build_conditions), the fresh water's
	/// with whether a lake is near; whether one was.
	pub fn teach_build_city(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let first = Civ3Tutorial::GOOD_CITY_SITE as usize;
		let given: i32 = cx.gs.tutorial.given[first..first + 5].iter().sum();
		if given >= 2 {
			return false;
		}
		let mut site = [0i32; 11];
		let (x, y, owner) = (
			cx.gs.units[unit].x,
			cx.gs.units[unit].y,
			cx.gs.units[unit].owner,
		);
		Game::ai_site_value(cx.gs, x, y, owner, false, Some(&mut site));
		let (lesson, _) = cx.gs.tutorial.best_build_conditions(&site);
		if lesson >= NO_LESSON {
			return false;
		}
		if lesson == Civ3Tutorial::GOOD_CITY_SITE + 3 {
			let text = lake_text(cx.gs, unit);
			param(cx, 0, text.as_deref());
		}
		show(cx, lesson, true);
		true
	}

	/// (0x005b1170) Of a worker whose owner can irrigate its tile, the first
	/// time: with the nearest city's name and whether a lake is near. The
	/// unit's x is written over its argument slot, as the original keeps it
	/// there.
	pub fn teach_irrigate(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		if cx.gs.tutorial.given[Civ3Tutorial::IRRIGATE as usize] != 0 {
			return false;
		}
		if !can_do(cx, unit, JOB_IRRIGATE) {
			return false;
		}
		let Some(city) = nearest_city(cx.gs, unit) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 0, Some(&name));
		let text = lake_text(cx.gs, unit);
		param(cx, 1, text.as_deref());
		show(cx, Civ3Tutorial::IRRIGATE, true);
		cx.gs.tutorial.given[Civ3Tutorial::IRRIGATE as usize] += 1;
		true
	}

	/// (0x005b12d0) Of a worker whose owner can mine its tile of mountains or
	/// hills, the first time: with the terrain's text (its 2790 and 278c) and
	/// the nearest city's name.
	pub fn teach_mine(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		if cx.gs.tutorial.given[Civ3Tutorial::MINE as usize] != 0 {
			return false;
		}
		if !can_do(cx, unit, JOB_MINE) {
			return false;
		}
		let terrain = cx.gs.tiles[tile_of(cx.gs, unit)].terrain_type();
		let text = if terrain == Tile::MOUNTAINS {
			cx.gs.tutorial.texts[3].clone()
		} else if terrain == Tile::HILLS {
			cx.gs.tutorial.texts[2].clone()
		} else {
			return false;
		};
		param(cx, 0, text.as_deref());
		let Some(city) = nearest_city(cx.gs, unit) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 1, Some(&name));
		show(cx, Civ3Tutorial::MINE, true);
		cx.gs.tutorial.given[Civ3Tutorial::MINE as usize] += 1;
		true
	}

	/// (0x005b1480) Of a worker off a city whose owner can build a road on
	/// its tile, the first time: with the nearest city's name.
	pub fn teach_road(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		let (x, y) = (cx.gs.units[unit].x, cx.gs.units[unit].y);
		if city_at(cx.gs, x, y).is_some() {
			return false;
		}
		if cx.gs.tutorial.given[Civ3Tutorial::ROAD as usize] != 0 {
			return false;
		}
		if !can_do(cx, unit, JOB_ROAD) {
			return false;
		}
		if cx.gs.tiles[tile_of(cx.gs, unit)].has_city() {
			return false;
		}
		let Some(city) = nearest_city(cx.gs, unit) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 0, Some(&name));
		show(cx, Civ3Tutorial::ROAD, true);
		cx.gs.tutorial.given[Civ3Tutorial::ROAD as usize] += 1;
		true
	}

	/// (0x005b15f0) Of a worker near a strategic luxury (nearest_available_luxury), the
	/// first time: with its name and the nearest city's.
	pub fn teach_luxuries(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		if cx.gs.tutorial.given[Civ3Tutorial::STRATEGIC_LUXURY as usize] != 0 {
			return false;
		}
		let Some(r) = Civ3Tutorial::nearest_available_luxury(cx.gs, unit) else {
			return false;
		};
		let name = scenario::resource(cx.gs, r).name.view().to_vec();
		param(cx, 0, Some(&name));
		let Some(city) = nearest_city(cx.gs, unit) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 1, Some(&name));
		show(cx, Civ3Tutorial::STRATEGIC_LUXURY, true);
		cx.gs.tutorial.given[Civ3Tutorial::STRATEGIC_LUXURY as usize] += 1;
		true
	}

	/// (0x005b1710) Of a unit whose owner has one city, of more than three
	/// citizens, the first time: with the city's name; the only lesson that
	/// leaves the popup's flags.
	pub fn teach_one_city(cx: &mut Cx<'_>, unit: UnitRef) -> bool {
		if cx.gs.tutorial.given[Civ3Tutorial::ONE_CITY as usize] != 0 {
			return false;
		}
		let owner = cx.gs.units[unit].owner;
		if cx.gs.players[owner as usize].city_count != 1 {
			return false;
		}
		let Some(city) = nearest_city(cx.gs, unit) else {
			return false;
		};
		let citizens = &cx.gs.cities[city].citizens;
		let count = citizens.last - citizens.free_count + 1;
		if count <= 3 {
			return false;
		}
		let name = city_name(cx.gs, city);
		param(cx, 0, Some(&name));
		show(cx, Civ3Tutorial::ONE_CITY, false);
		cx.gs.tutorial.given[Civ3Tutorial::ONE_CITY as usize] += 1;
		true
	}

	/// (0x005b1d10) The first unit type that needs `resource` among its
	/// three, or none; its tutorial is unread.
	pub fn first_proto_needing_resource(gs: &GameState, resource: i32) -> Option<i32> {
		(0..gs.scenario.unit_type_count).find(|&t| {
			scenario::unit_type(gs, t)
				.required_resources
				.contains(&resource)
		})
	}

	/// (0x005b1d60) Of a site's value's counts (game_city_site_value's
	/// record), the lesson of the good city site that the largest of its
	/// first five calls for, or 22 for none, and its other answer, which is
	/// unset where they make fewer than 3. The lesson is none where they make
	/// fewer than 3; where its next three make less than its last two and
	/// more than one lesson was given, none, and its fresh water's for the
	/// other; else the other the largest of its next three, and the lesson
	/// by the largest of the five (or the next three's first above 3): the
	/// resources', the food's, the commerce's, the fresh water's, the
	/// coast's, or for a first count of the three the resources' where it is
	/// set.
	pub fn best_build_conditions(&self, site: &[i32]) -> (i32, Option<i32>) {
		let at = |k: u32| site[k as usize];
		let mut best = 0u32;
		let mut sum = at(0);
		for k in 1..5 {
			if at(best) < at(k) {
				best = k;
			}
			sum += at(k);
		}
		if sum < 3 {
			return (NO_LESSON, None);
		}
		if at(5) > 3 {
			best = 5;
		}
		if at(8) + at(7) + at(6) < at(10) + at(9) {
			let given: i32 = self.given.iter().sum();
			if given > 1 {
				return (NO_LESSON, Some(4));
			}
		}
		let mut most = 0u32;
		for k in 0..3 {
			if at(5 + most) < at(5 + k) {
				most = k;
			}
		}
		let lesson = match best {
			0 => 2,
			2 => 3,
			3 => 4,
			4 => 5,
			1 | 5 if at(5) != 0 => 1,
			_ => NO_LESSON,
		};
		(lesson, Some(most as i32))
	}

	/// (0x005b1e90) A strategic resource near the unit.
	pub fn nearest_available_strategic_resource(gs: &GameState, unit: UnitRef) -> Option<i32> {
		resource_near(gs, unit, false)
	}

	/// (0x005b1fd0) A strategic luxury near the unit.
	pub fn nearest_available_luxury(gs: &GameState, unit: UnitRef) -> Option<i32> {
		resource_near(gs, unit, true)
	}
}
