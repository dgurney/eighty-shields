//! The tutorial's lessons of a selected unit.

use civ3_base::literals::Text;
use civ3_engine::graphics::snippets::text_param_string;

use crate::city::CityRef;
use crate::game::Game;
use crate::image_strings::*;
use crate::interface::{Popup, PopupKind};
use crate::map::map::{city_at, neighbor_offset};
use crate::map::map_queries::nearest_city as map_nearest_city;
use crate::map::{Map, Tile, TileRef};
use crate::player::Player;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState, scenario};
use crate::tutorial::Tutorial;
use crate::unit::UnitRef;

/// The lessons' keys (tutorial_keys), by lesson, which nothing changes.
const tutorial_keys: [Text; 22] = [
	str_tutorial_keys_0,
	str_tutorial_keys_1,
	str_tutorial_keys_2,
	str_tutorial_keys_3,
	str_tutorial_keys_4,
	str_tutorial_keys_5,
	str_tutorial_keys_6,
	str_tutorial_keys_7,
	str_tutorial_keys_8,
	str_tutorial_keys_9,
	str_tutorial_keys_10,
	str_tutorial_keys_11,
	str_tutorial_keys_12,
	str_tutorial_keys_13,
	str_tutorial_keys_14,
	str_tutorial_keys_15,
	str_tutorial_keys_16,
	str_tutorial_keys_17,
	str_tutorial_keys_18,
	str_tutorial_keys_19,
	str_tutorial_keys_20,
	str_tutorial_keys_21,
];

const none: u32 = 0xffff_ffff;

// The popup's flag that the lessons set as they show.
const lesson_flag: u32 = 0x4000;

// The worker jobs the lessons ask a player can do on the unit's tile.
const job_mine: u32 = 0;
const job_irrigate: u32 = 1;
const job_road: u32 = 3;

// A lesson past the 22, which none of a site's counts calls for.
const no_lesson: i32 = 22;

/// A lesson's key (tutorial_keys).
fn key(lesson: i32) -> &'static [u8] {
	tutorial_keys[lesson as usize].get()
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
	if cx.gs.tutorial.on == 0 {
		return;
	}
	let mut popup = Popup::new(cx, PopupKind::tutorial_lesson);
	let path = script(cx);
	let lesson_key = key(lesson);
	popup.text_from(cx, &path, lesson_key, -1, None, 0);
	if flag {
		popup.add_flags(cx, lesson_flag);
	}
	popup.show(cx);
	popup.release(cx);
}

/// A unit's tile's index on the map, as the original inlines it.
fn index_of(gs: &GameState, u: UnitRef) -> u32 {
	let unit = &gs.units[u];
	((gs.scenario.map.width >> 1) as u32)
		.wrapping_mul(unit.y as u32)
		.wrapping_add((unit.x as u32 & 0xffff) >> 1)
		& 0xffff
}

/// The unit's tile.
fn tile_of(gs: &GameState, u: UnitRef) -> TileRef {
	gs.scenario.map.tile(gs, index_of(gs, u) as i32)
}

/// The city nearest the unit of its owner on its landmass (find_nearest_city),
/// or none. The original pushes only the first four of its seven arguments:
/// the last three are the landmass's, which the tile's slot 0xb8 leaves
/// pushed. Here all seven are passed, which puts the same values in the same
/// slots.
fn nearest_city(gs: &mut GameState, u: UnitRef) -> Option<CityRef> {
	let tile = tile_of(gs, u);
	let landmass = gs.tiles[tile].get_landmass();
	let (x, y, owner) = (gs.units[u].x, gs.units[u].y, gs.units[u].owner);
	map_nearest_city(
		gs,
		x,
		y,
		owner,
		i32::from(landmass),
		none as i32,
		none as i32,
		None,
	)
}

/// Whether the unit's owner can do the job on its tile.
fn can_do(cx: &mut Cx<'_>, u: UnitRef, job: u32) -> bool {
	let (x, y, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
	Player::can_do_worker_job(cx, owner, job as i32, x, y, false)
}

/// A text parameter set (text_param_string) to `text`; a text the tutorial
/// has not loaded is the original's null, which leaves the parameter.
fn param(cx: &mut Cx<'_>, index: u32, text: Option<&[u8]>) {
	if let Some(text) = text {
		text_param_string(cx.es, index, text, none as i32, none as i32);
	}
}

/// Of the tutorial's texts, the one of a lake within the unit's reach or
/// not (its 2788 and 2784).
fn lake_text(gs: &GameState, u: UnitRef) -> Option<Vec<u8>> {
	let unit = &gs.units[u];
	let lake = Map::lake_within(gs, unit.x, unit.y, 9) != 0;
	gs.tutorial.texts[if lake { 1 } else { 0 }].clone()
}

fn city_name(gs: &GameState, city: CityRef) -> Vec<u8> {
	gs.cities[city].name.view().to_vec()
}

/// The first resource of the unit's eight neighbours and its tile, in
/// neighbour order, that is a luxury or not (by `luxury`), tradable and of
/// a tech its owner knows. A resource past the GOOD records (an edited
/// save's tile) is none of them, where the original reads past the records.
fn resource_near(gs: &GameState, u: UnitRef, luxury: bool) -> i32 {
	let (mut dx, mut dy) = (0i32, 0i32);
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
	let unit = &gs.units[u];
	for k in 0..9 {
		neighbor_offset(k, &mut dx, &mut dy);
		let x = wrap(unit.x + dx, map.width, Map::wraps_x);
		let y = wrap(unit.y + dy, map.height, Map::wraps_y);
		if x < 0 || x >= map.width || y < 0 || y >= map.height {
			continue;
		}
		let index = ((map.width >> 1) as u32)
			.wrapping_mul(y as u32)
			.wrapping_add((x as u32 & 0xffff) >> 1)
			& 0xffff;
		let tile = map.tile(gs, index as i32);
		let r = gs.tiles[tile].get_resource();
		if r == -1 {
			continue;
		}
		if r < 0 || r >= gs.scenario.resource_count {
			continue;
		}
		let record = scenario::resource(gs, r);
		if record.is_luxury() != luxury {
			continue;
		}
		if !record.is_tradable() {
			continue;
		}
		if Player::has_tech(gs, unit.owner, record.required_tech) {
			return r;
		}
	}
	-1
}

impl Tutorial {
	/// (0x005b0cf0) A lesson where the tutorial runs: its text by
	/// `lesson_key`, the popup's window moved to where the popup wants to be
	/// where `flags`' bit 0 says, the flags joined to the popup's, and the
	/// popup shown.
	pub fn show_lesson(cx: &mut Cx<'_>, lesson_key: &[u8], flags: u32) {
		if cx.gs.tutorial.on == 0 {
			return;
		}
		let mut popup = Popup::new(cx, PopupKind::tutorial_lesson);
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
	pub fn unit_lessons(cx: &mut Cx<'_>) {
		if cx.gs.tutorial.on == 0 {
			return;
		}
		cx.ui.take_down_lesson(cx.gs, cx.es);
		let Some(u) = cx.ui.selected_unit() else {
			return;
		};
		let mut own_popup = Popup::new(cx, PopupKind::tutorial_lesson);
		Tutorial::selected_unit_lessons(cx, &mut own_popup, u);
		own_popup.release(cx);
	}

	fn selected_unit_lessons(cx: &mut Cx<'_>, own_popup: &mut Popup, u: UnitRef) {
		// The first lessons' own showing: their text by Popup::set_text_key
		// (or for the first military unit Popup::form_set_text, the same
		// slot), the lesson's flag and the popup shown.
		let first = |cx: &mut Cx<'_>, own_popup: &mut Popup, lesson: i32| {
			if cx.gs.tutorial.on != 0 {
				let path = script(cx);
				own_popup.text_from(cx, &path, key(lesson), none as i32, None, 0);
				own_popup.add_flags(cx, lesson_flag);
				own_popup.show(cx);
			}
			cx.gs.tutorial.given[lesson as usize] += 1;
		};
		let given = |cx: &Cx<'_>, lesson: i32| cx.gs.tutorial.given[lesson as usize];
		let r#type = cx.gs.units[u].r#type;
		if r#type == 0 {
			if given(cx, Tutorial::first_message) == 0 {
				return first(cx, own_popup, Tutorial::first_message);
			}
			Tutorial::city_site_lesson(cx, u);
			return;
		}
		if r#type != 1 {
			let attack = scenario::unit_type(cx.gs, r#type).attack;
			if attack != 0 && given(cx, Tutorial::first_military_unit) == 0 {
				return first(cx, own_popup, Tutorial::first_military_unit);
			}
			Tutorial::one_city_lesson(cx, u);
			return;
		}
		if given(cx, Tutorial::first_move) == 0 {
			return first(cx, own_popup, Tutorial::first_move);
		}
		if Tutorial::irrigate_lesson(cx, u) {
			return;
		}
		if Tutorial::mine_lesson(cx, u) {
			return;
		}
		if Tutorial::road_lesson(cx, u) {
			return;
		}
		if given(cx, Tutorial::strategic_resource) == 0 {
			let r = Tutorial::strategic_resource_near(cx.gs, u);
			if r != -1 {
				let name = scenario::resource(cx.gs, r).name.view().to_vec();
				param(cx, 0, Some(&name));
				let needing = Tutorial::unit_type_needing(cx.gs, r);
				if needing != -1 {
					let name = scenario::unit_type(cx.gs, needing).name.view().to_vec();
					param(cx, 1, Some(&name));
					Tutorial::show_lesson(cx, key(Tutorial::strategic_resource), lesson_flag);
					cx.gs.tutorial.given[Tutorial::strategic_resource as usize] += 1;
					return;
				}
			}
		}
		if Tutorial::luxury_lesson(cx, u) {
			return;
		}
		if given(cx, Tutorial::connect_cities) != 0 {
			return;
		}
		let owner = cx.gs.units[u].owner;
		if cx.gs.players[owner as usize].city_count < 2 {
			return;
		}
		Tutorial::show_lesson(cx, key(Tutorial::connect_cities), lesson_flag);
		cx.gs.tutorial.given[Tutorial::connect_cities as usize] += 1;
	}

	/// (0x005b1050) Of a settler, while fewer than two of the good city
	/// site's lessons were given: the one its tile's site value
	/// (game_city_site_value) calls for (city_site_kind), the fresh water's
	/// with whether a lake is near; whether one was. The kind writes its
	/// other answer over the unit's argument slot, as the original passes it.
	pub fn city_site_lesson(cx: &mut Cx<'_>, u: UnitRef) -> bool {
		let mut other = [0i32; 1];
		let mut site = [0i32; 11];
		let mut given = 0;
		for k in Tutorial::good_city_site..Tutorial::good_city_site + 5 {
			given += cx.gs.tutorial.given[k as usize];
		}
		if given >= 2 {
			return false;
		}
		let (x, y, owner) = (cx.gs.units[u].x, cx.gs.units[u].y, cx.gs.units[u].owner);
		Game::city_site_value(cx.gs, x, y, owner, false, Some(&mut site));
		let lesson = cx.gs.tutorial.city_site_kind(&mut site, &mut other);
		if lesson >= no_lesson {
			return false;
		}
		if lesson == Tutorial::good_city_site + 3 {
			let text = lake_text(cx.gs, u);
			param(cx, 0, text.as_deref());
		}
		show(cx, lesson, true);
		true
	}

	/// (0x005b1170) Of a worker whose owner can irrigate its tile, the first
	/// time: with the nearest city's name and whether a lake is near. The
	/// unit's x is written over its argument slot, as the original keeps it
	/// there.
	pub fn irrigate_lesson(cx: &mut Cx<'_>, u: UnitRef) -> bool {
		if cx.gs.tutorial.given[Tutorial::irrigate as usize] != 0 {
			return false;
		}
		if !can_do(cx, u, job_irrigate) {
			return false;
		}
		let Some(city) = nearest_city(cx.gs, u) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 0, Some(&name));
		let text = lake_text(cx.gs, u);
		param(cx, 1, text.as_deref());
		show(cx, Tutorial::irrigate, true);
		cx.gs.tutorial.given[Tutorial::irrigate as usize] += 1;
		true
	}

	/// (0x005b12d0) Of a worker whose owner can mine its tile of mountains or
	/// hills, the first time: with the terrain's text (its 2790 and 278c) and
	/// the nearest city's name.
	pub fn mine_lesson(cx: &mut Cx<'_>, u: UnitRef) -> bool {
		if cx.gs.tutorial.given[Tutorial::mine as usize] != 0 {
			return false;
		}
		if !can_do(cx, u, job_mine) {
			return false;
		}
		let terrain = |gs: &GameState| gs.tiles[tile_of(gs, u)].terrain_type();
		let text = if terrain(cx.gs) == Tile::mountains {
			cx.gs.tutorial.texts[3].clone()
		} else if terrain(cx.gs) == Tile::hills {
			cx.gs.tutorial.texts[2].clone()
		} else {
			return false;
		};
		param(cx, 0, text.as_deref());
		let Some(city) = nearest_city(cx.gs, u) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 1, Some(&name));
		show(cx, Tutorial::mine, true);
		cx.gs.tutorial.given[Tutorial::mine as usize] += 1;
		true
	}

	/// (0x005b1480) Of a worker off a city whose owner can build a road on
	/// its tile, the first time: with the nearest city's name.
	pub fn road_lesson(cx: &mut Cx<'_>, u: UnitRef) -> bool {
		let (x, y) = (cx.gs.units[u].x, cx.gs.units[u].y);
		if city_at(cx.gs, x, y).is_some() {
			return false;
		}
		if cx.gs.tutorial.given[Tutorial::road as usize] != 0 {
			return false;
		}
		if !can_do(cx, u, job_road) {
			return false;
		}
		if cx.gs.tiles[tile_of(cx.gs, u)].has_city() {
			return false;
		}
		let Some(city) = nearest_city(cx.gs, u) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 0, Some(&name));
		show(cx, Tutorial::road, true);
		cx.gs.tutorial.given[Tutorial::road as usize] += 1;
		true
	}

	/// (0x005b15f0) Of a worker near a strategic luxury (luxury_near), the
	/// first time: with its name and the nearest city's.
	pub fn luxury_lesson(cx: &mut Cx<'_>, u: UnitRef) -> bool {
		if cx.gs.tutorial.given[Tutorial::strategic_luxury as usize] != 0 {
			return false;
		}
		let r = Tutorial::luxury_near(cx.gs, u);
		if r == -1 {
			return false;
		}
		let name = scenario::resource(cx.gs, r).name.view().to_vec();
		param(cx, 0, Some(&name));
		let Some(city) = nearest_city(cx.gs, u) else {
			return false;
		};
		let name = city_name(cx.gs, city);
		param(cx, 1, Some(&name));
		show(cx, Tutorial::strategic_luxury, true);
		cx.gs.tutorial.given[Tutorial::strategic_luxury as usize] += 1;
		true
	}

	/// (0x005b1710) Of a unit whose owner has one city, of more than three
	/// citizens, the first time: with the city's name; the only lesson that
	/// leaves the popup's flags.
	pub fn one_city_lesson(cx: &mut Cx<'_>, u: UnitRef) -> bool {
		if cx.gs.tutorial.given[Tutorial::one_city as usize] != 0 {
			return false;
		}
		let owner = cx.gs.units[u].owner;
		if cx.gs.players[owner as usize].city_count != 1 {
			return false;
		}
		let Some(city) = nearest_city(cx.gs, u) else {
			return false;
		};
		let citizens = &cx.gs.cities[city].citizens;
		if citizens.last - citizens.free_count + 1 <= 3 {
			return false;
		}
		let name = city_name(cx.gs, city);
		param(cx, 0, Some(&name));
		show(cx, Tutorial::one_city, false);
		cx.gs.tutorial.given[Tutorial::one_city as usize] += 1;
		true
	}

	/// (0x005b1d10) The first unit type that needs `resource` among its
	/// three, or -1; its tutorial is unread.
	pub fn unit_type_needing(gs: &mut GameState, resource: i32) -> i32 {
		let count = gs.scenario.unit_type_count;
		for t in 0..count {
			let r#type = scenario::unit_type(gs, t);
			if r#type.required_resources.contains(&resource) {
				return t;
			}
		}
		-1
	}

	/// (0x005b1d60) Of a site's value's counts (game_city_site_value's
	/// record), the lesson of the good city site that the largest of its
	/// first five calls for, or 22 for none: none where they make fewer than
	/// 3; where its next three make less than its last two and more than one
	/// lesson was given, none, and its fresh water's for `other`; else
	/// `other` the largest of its next three, and the lesson by the largest
	/// of the five (or the next three's first above 3): the resources', the
	/// food's, the commerce's, the fresh water's, the coast's, or for a first
	/// count of the three the resources' where it is set.
	pub fn city_site_kind(&mut self, site: &mut [i32], other: &mut [i32]) -> i32 {
		let at = |k: u32| site[k as usize];
		let mut best = 0u32;
		let mut sum = at(0);
		for k in 1..5 {
			if at(best) < at(k) {
				best = k;
			}
			sum += at(k);
		}
		if sum == 0 || sum < 3 {
			return no_lesson;
		}
		if at(5) > 3 {
			best = 5;
		}
		if at(8) + at(7) + at(6) < at(10) + at(9) {
			let given: i32 = self.given.iter().sum();
			if given > 1 {
				other[0] = 4;
				return no_lesson;
			}
		}
		let mut most = 0u32;
		for k in 0..3 {
			if at(5 + most) < at(5 + k) {
				most = k;
			}
		}
		other[0] = most as i32;
		match best {
			0 => 2,
			2 => 3,
			3 => 4,
			4 => 5,
			1 | 5 => {
				if at(5) != 0 {
					1
				} else {
					no_lesson
				}
			}
			_ => no_lesson,
		}
	}

	/// (0x005b1e90) A strategic resource near the unit.
	pub fn strategic_resource_near(gs: &mut GameState, u: UnitRef) -> i32 {
		resource_near(gs, u, false)
	}

	/// (0x005b1fd0) A strategic luxury near the unit.
	pub fn luxury_near(gs: &mut GameState, u: UnitRef) -> i32 {
		resource_near(gs, u, true)
	}
}
