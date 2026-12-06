//! The Civilopedia's entries of the terrains (vtable 0x0066b04c): each
//! page shows its movement cost and defensive bonus, its yield of food,
//! shields and commerce, each number by its icon, and the bonuses of
//! irrigation, mining and roads.

use civ3_base::crt::format::{Arg, sprintf};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::Surface;
use civ3_engine::regions::WindowId;
use civ3_game::biq::terrain::Terrain;
use civ3_game::game::clamp_int;
use civ3_game::labels;
use civ3_game::state::scenario;

use crate::art_loader::draw_held;
use crate::civilopedia::{CivilopediaEntry, CivilopediaMadeEntry, Entry, RecordAt};
use crate::civilopedia_page::{
	self as page, Page, cut_whole, draw_file, entry, form_surface, free_allowed, free_texts, label,
	temp, the_civilopedia, the_civilopedia_mut, window_surface,
};
use crate::engine::form::Form;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::source_literals::{str_concepts_large, str_concepts_small, str_number, str_plus_number};
use crate::state::UiCx;

civ3_base::string!(str_label_colon = b"%s:");
civ3_base::string!(str_label_percent = b"%s: +%d%%");

// The terrains made up, by how far their index is past the scenario's.
const river: i32 = 0;
const grassland_with_shield: i32 = 1;
const fresh_water_lake: i32 = 2;

fn set_name(e: &mut CivilopediaEntry, name: &[u8]) {
	e.name.assign(name);
	e.name.chars[0x3f] = 0;
}

/// A scenario's terrain that a made one copies, or one as constructed where
/// the scenario has none at its index, which the original reads past.
fn scenario_terrain(cx: &UiCx<'_>, index: u32) -> Terrain {
	cx.gs
		.scenario
		.terrains
		.as_ref()
		.and_then(|terrains| terrains.get(index as usize))
		.cloned()
		.unwrap_or_else(Terrain::new)
}

/// The terrain an entry's record is.
fn terrain_of(cx: &UiCx<'_>, place: i32) -> Terrain {
	match the_civilopedia(cx).entry(place).record_at() {
		RecordAt::Terrain(own) => (**own).clone(),
		RecordAt::Scenario(i) => scenario::terrain(cx.gs, *i).clone(),
		_ => Terrain::new(),
	}
}

impl CivilopediaMadeEntry {
	/// Of the TERR record's index, the entry's name the terrain's
	/// (terrain_name); or, where `made`, an index past the scenario's, for a
	/// record of its own: a river (0, 0 and 1 of food, shields and
	/// commerce), grassland with one more shield, or the coast with one more
	/// food, each with the bonuses, defence and movement of its terrain,
	/// clamped as a record's are. One further past has a record as
	/// constructed and no name, which the original leaves unset on the heap
	/// (here empty).
	pub fn terrain(cx: &mut UiCx<'_>, index: i32, made: u8) -> Entry {
		let mut m = CivilopediaMadeEntry {
			entry: CivilopediaEntry {
				vtable: civ3_base::vtable!(civilopedia_terrain_vtable),
				..CivilopediaEntry::default()
			},
			..CivilopediaMadeEntry::default()
		};
		m.entry.allowed = None;
		m.entry.allowed_count = 0;
		m.made = made;
		m.entry.kind = CivilopediaEntry::terrain;
		m.entry.record = index;
		let set_key = |e: &mut CivilopediaEntry, key: &[u8]| {
			e.key.assign(key);
			e.key.chars[0x3f] = 0;
		};
		if made == 0 {
			m.record_at = RecordAt::Scenario(index);
			let t = scenario::terrain(cx.gs, index);
			let (name, key) = (t.get_name().to_vec(), t.civilopedia_entry.view().to_vec());
			set_name(&mut m.entry, &name);
			m.entry.key.assign(&key);
			m.entry.key.chars[0x3f] = 0;
		} else {
			let mut own = Box::new(Terrain::new());
			let past =
				(m.entry.record as u32).wrapping_sub(cx.gs.scenario.terrain_count as u32) as i32;
			match past {
				p if p == river => {
					let name = label(cx, labels::river).unwrap_or_default();
					set_name(&mut m.entry, &name);
					set_key(&mut m.entry, b"TERR_River");
					own.food = clamp_int(0, 0, 25);
					own.shields = clamp_int(0, 0, 25);
					own.commerce = clamp_int(1, 0, 25);
				}
				p if p == grassland_with_shield => {
					let name = label(cx, labels::grassland_with_shield).unwrap_or_default();
					set_name(&mut m.entry, &name);
					set_key(&mut m.entry, b"TERR_Grassland_with_Shield");
					let of = scenario_terrain(cx, Terrain::grassland);
					own.food = clamp_int(of.food, 0, 25);
					own.shields = clamp_int((of.shields as u32).wrapping_add(1) as i32, 0, 25);
					own.commerce = clamp_int(of.commerce, 0, 25);
					own.irrigation_bonus = clamp_int(of.irrigation_bonus, 0, 25);
					own.mining_bonus = clamp_int(of.mining_bonus, 0, 25);
					own.road_bonus = clamp_int(of.road_bonus, 0, 25);
					own.defence_bonus = clamp_int(of.defence_bonus, -100, 1000);
					own.movement_cost = clamp_int(of.movement_cost, 0, 1000);
				}
				p if p == fresh_water_lake => {
					let name = label(cx, labels::fresh_water_lake).unwrap_or_default();
					set_name(&mut m.entry, &name);
					set_key(&mut m.entry, b"TERR_Fresh_Water_Lake");
					let of = scenario_terrain(cx, Terrain::coast);
					own.food = clamp_int((of.food as u32).wrapping_add(1) as i32, 0, 25);
					own.shields = clamp_int(of.shields, 0, 25);
					own.commerce = clamp_int(of.commerce, 0, 25);
					own.irrigation_bonus = of.irrigation_bonus.clamp(0, 25);
					own.mining_bonus = of.mining_bonus.clamp(0, 25);
					own.road_bonus = of.road_bonus.clamp(0, 25);
					own.defence_bonus = of.defence_bonus.clamp(-100, 1000);
					own.movement_cost = of.movement_cost.clamp(0, 1000);
				}
				_ => {}
			}
			m.record_at = RecordAt::Terrain(own);
		}
		m.entry.more_count = -1;
		m.entry.line_count = -1;
		m.entry.lines = None;
		m.entry.more_lines = None;
		Entry::CivilopediaTerrain(m)
	}

	/// Its destructor: its texts freed, its own record ended and freed, then
	/// its links.
	pub fn terrain_destruct(m: &mut CivilopediaMadeEntry) {
		free_texts(&mut m.entry);
		if m.made != 0 {
			// Its own record's destructor, and the record freed.
			m.record_at = RecordAt::None;
		}
		free_allowed(&mut m.entry);
	}
}

impl Entry {
	pub fn terrain_draw_page(cx: &mut UiCx<'_>, place: i32) {
		let page = Page::new(cx);
		let made = the_civilopedia(cx)
			.entry(place)
			.made()
			.map_or(0, |m| m.made);
		let record = entry(cx, place).record;
		if made == 0
			&& let Some(at) = the_civilopedia_mut(cx).entry_mut(place).record_at_mut()
		{
			*at = RecordAt::Scenario(record);
		}
		page.head(cx, place, 0x80000200, 0x41);
		page.blue_links(cx);
		page.read_texts(cx, place);
		if Page::describes(cx, place) {
			page.more_paragraphs(cx, place, 0x33);
			return;
		}
		let terrain = terrain_of(cx, place);
		let set_heading_font = |cx: &mut UiCx<'_>| {
			let font = page.font(cx, page::heading_font);
			let es = &*cx.es;
			cx.ui
				.windows
				.part_mut::<Form>(page.pedia)
				.surface
				.set_font(es, font, None, None, None);
		};
		let format = |cx: &mut UiCx<'_>, format: &[u8], value: u32| {
			cx.es.temp_str.chars[0] = 0;
			let text = sprintf(format, &[Arg::Int(value)]);
			cx.es.temp_str.assign(&text);
		};
		let label_colon = |cx: &mut UiCx<'_>, offset: u32| {
			cx.es.temp_str.chars[0] = 0;
			let name = label(cx, offset);
			let text = sprintf(str_label_colon.get(), &[Arg::Text(name.as_deref())]);
			cx.es.temp_str.assign(&text);
		};
		// A number right of its icon, a digit's width nearer for a 1.
		let number = |cx: &mut UiCx<'_>, value: i32, x: i32, y: i32| {
			let text = temp(cx);
			page.text_right(cx, &text, x - if value != 1 { 3 } else { 1 }, y);
		};
		let wrapped_label = |cx: &mut UiCx<'_>, offset: u32, x: i32, y: i32| {
			let text = label(cx, offset);
			Surface::draw_wrapped_at(cx, page.surface(), text.as_deref(), x, y, 0x1a3) as i32
		};

		set_heading_font(cx);
		let mut y = wrapped_label(cx, labels::statistics, 0x36, 0xf0);
		page.blue_links(cx);
		page.format_number(cx, labels::movement_cost, terrain.movement_cost);
		let text = temp(cx);
		y = page.wrapped(cx, &text, 0xd6, y, 0x1a3) + 3;
		cx.es.temp_str.chars[0] = 0;
		let defensive = label(cx, labels::defensive_bonus);
		let text = sprintf(
			str_label_percent.get(),
			&[
				Arg::Text(defensive.as_deref()),
				Arg::Int(terrain.defence_bonus as u32),
			],
		);
		cx.es.temp_str.assign(&text);
		let text = temp(cx);
		page.wrapped(cx, &text, 0xd6, y, 0x1a3);

		// Its yield, each number by its icon in the middle of the text's
		// line.
		set_heading_font(cx);
		y = wrapped_label(cx, labels::r#yield, 0x33, 0x147) + 0x19;
		page.blue_links(cx);
		let icon_top = |cx: &UiCx<'_>, icon: SpriteRef, y: i32| {
			y - (cx.es.sprites[icon].height - page.baseline(cx, page::text_font)) / 2 - 1
		};
		let (food, shield, commerce) = (
			page::food_icon(cx),
			page::shield_icon(cx),
			page::commerce_icon(cx),
		);
		label_colon(cx, labels::base_tile_yield);
		let text = temp(cx);
		page.text_right(cx, &text, 0xe7, y);
		format(cx, str_number.get(), terrain.food as u32);
		let at = icon_top(cx, food, y);
		page.draw_sprite(cx, food, 0x105, at);
		number(cx, terrain.food, 0x105, y);
		format(cx, str_number.get(), terrain.shields as u32);
		let at = icon_top(cx, shield, y);
		page.draw_sprite(cx, shield, 0x137, at);
		number(cx, terrain.shields, 0x137, y);
		// The river's commerce is what it adds.
		let is_river = entry(cx, place).record as u32 == cx.gs.scenario.terrain_count as u32;
		let commerce_format = if is_river {
			str_plus_number.get()
		} else {
			str_number.get()
		};
		format(cx, commerce_format, terrain.commerce as u32);
		let at = icon_top(cx, commerce, y);
		page.draw_sprite(cx, commerce, 0x169, at);
		number(cx, terrain.commerce, 0x169, y);

		// The bonuses, whose icons all sit as the food's would, the last two
		// a pixel lower.
		let bonus_top = |cx: &UiCx<'_>, y: i32| {
			page.baseline(cx, page::text_font) / 2 - cx.es.sprites[food].height / 2 + y
		};
		y += 0x16;
		label_colon(cx, labels::irrigation_bonus);
		let text = temp(cx);
		page.text_right(cx, &text, 0xe7, y);
		format(cx, str_plus_number.get(), terrain.irrigation_bonus as u32);
		let at = bonus_top(cx, y) - 1;
		page.draw_sprite(cx, food, 0x105, at);
		number(cx, terrain.irrigation_bonus, 0x105, y);
		y += 0x16;
		label_colon(cx, labels::mining_bonus);
		let text = temp(cx);
		page.text_right(cx, &text, 0xe7, y);
		format(cx, str_plus_number.get(), terrain.mining_bonus as u32);
		let at = bonus_top(cx, y);
		page.draw_sprite(cx, shield, 0x137, at);
		number(cx, terrain.mining_bonus, 0x137, y);
		y += 0x16;
		label_colon(cx, labels::road_bonus);
		let text = temp(cx);
		page.text_right(cx, &text, 0xe7, y);
		format(cx, str_plus_number.get(), terrain.road_bonus as u32);
		let at = bonus_top(cx, y);
		page.draw_sprite(cx, commerce, 0x169, at);
		number(cx, terrain.road_bonus, 0x169, y);

		if page.blank(cx, place) {
			page.cover(cx, 2);
		} else {
			page.text_paragraphs(cx, place, false, 0x33);
		}
	}

	pub fn terrain_draw_picture(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32) {
		let e = entry(cx, place);
		let path = if e.large_picture.is_empty() {
			str_concepts_large.get().to_vec()
		} else {
			e.large_picture.view().to_vec()
		};
		let target = form_surface(cx);
		draw_file(cx, &path, target, x + 1, y + 1);
	}

	pub fn terrain_draw_icon(cx: &mut UiCx<'_>, place: i32, x: i32, y: i32, form: WindowId) {
		// The picture's surface and the sprite cut of it, where the
		// original's frame has them.
		let mut picture = Surface::new(cx);
		let mut cut = Sprite::new();
		// Green, RGB555's: the original asks jgl's IsRGB565 (slot 0xb4),
		// which answers 0 (SurfaceFormat in jgl's surface).
		Form::fill_rect(cx, form, x as u32, y as u32, 0x24, 0x24, 0x800003e0);
		picture.init(cx, 0x80, 0x80, 0, 1, 0, 0);
		let e = entry(cx, place);
		let path = if e.small_picture.is_empty() {
			str_concepts_small.get().to_vec()
		} else {
			e.small_picture.view().to_vec()
		};
		cut_whole(cx, &mut picture, &mut cut, &path);
		draw_held(
			cx,
			&mut cut,
			window_surface(form),
			(x + 2) as u32,
			(y + 2) as u32,
			None,
		);
		picture.release_surface(cx.es);
		cut.release(cx.es);
		cut.destruct(cx.es);
		picture.destruct(cx);
	}
}
