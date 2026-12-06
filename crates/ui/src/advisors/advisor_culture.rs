//! The cultural advisor's screen (`crate::advisor_culture`), its words'
//! tests, and the founding dates' and cultures' comparisons that other
//! screens share.

use civ3_base::crt::strings::compare_ignoring_case;
use civ3_base::x86::ftol;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::SpriteRef;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::{RegionMap, UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_engine::ui::map::regions::{region_map_add, region_map_at};
use civ3_game::biq::building::{Building, civilopedia_kind};
use civ3_game::city::{City, CityRef};
use civ3_game::game::Date;
use civ3_game::player::Culture;
use civ3_game::player::Player;
use civ3_game::state::{GameState, scenario};

use crate::advisor_base::Advisor;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_text::{
	city_at, draw_temp_at, draw_temp_centered, fit_by_font, fit_by_surface, font, font_text_width,
	set_font, style, style_black, temp, temp_append, temp_append_at, temp_append_int, temp_clear,
};
use crate::advisors::advisor_base::{advisors, screen_player, set_class, sound};
use crate::advisors_form::AdvisorsForm;
use crate::city_form::CityForm;
use crate::civilopedia::Civilopedia;
use crate::controls::Button;
use crate::controls::button_input::draw_sprite;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::window::window_open;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::map_view::MapView;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use civ3_engine::pcx::{Surface, SurfaceOwner};

mod source_literals {
	civ3_base::string!(pub str_gcon_culture = b"GCON_Culture");
	civ3_base::string!(pub str_mouseoverright = b"mouseoverright");
	civ3_base::string!(pub str_mouseoverleftright = b"mouseoverleft/right");
}
use source_literals::*;

/// The rows of cities and of buildings it shows.
const rows: u32 = 8;
const building_rows: u32 = 7;

/// The city cursor's place among the screen's cursors.
const city_cursor_index: usize = 13;

fn advisor<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a CultureAdvisor {
	cx.ui.windows.part::<CultureAdvisor>(id)
}

fn advisor_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut CultureAdvisor {
	cx.ui.windows.part_mut::<CultureAdvisor>(id)
}

/// The id a place of the list holds. The list's draw reads the place after
/// its last row, which is past the 512 where one player holds every city
/// the game allows; that place reads as none.
fn slot(cx: &UiCx<'_>, id: WindowId, k: i32) -> i32 {
	advisor(cx, id)
		.city_ids
		.get(k as u32 as usize)
		.copied()
		.unwrap_or(-1)
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::refresh(cx, id);
}

fn in_box(x: i32, y: i32, left: i32, right: i32, top: i32, bottom: i32) -> bool {
	x >= left && x < right && y >= top && y < bottom
}

/// The meter's panel and the buildings' column, both over the Civilopedia's
/// page on culture.
fn over_culture_help(x: i32, y: i32) -> bool {
	in_box(x, y, 0x1ed, 0x29d, 0x63, 0xa4) || in_box(x, y, 0x175, 0x1b1, 0xf3, 0x2d6)
}

/// What the mouse is over: the region's id, -1 where it is over none.
fn region_id_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	// The id, which the map fills through a pointer to it.
	let mut found_id = 0u32;
	let mut detail = 0u32;
	let found = region_map_at(&advisor(cx, id).regions, x, y, &mut found_id, &mut detail);
	if found == -1 { -1 } else { found_id as i32 }
}

fn set_city_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.gs.game.preferences & 0x80000 != 0 && advisor(cx, id).cursor_set == 0 {
		let image = cx.ui.cursor_sprites[city_cursor_index];
		let (hot_x, hot_y) = (
			cx.ui.cursor_hot_x[city_cursor_index],
			cx.ui.cursor_hot_y[city_cursor_index],
		);
		Window::set_cursor_image(cx, id, Some(image), hot_x, hot_y);
		advisor_mut(cx, id).cursor_set = 1;
	}
}

fn sound_if_on(cx: &UiCx<'_>, name: &[u8]) {
	if feedback_on(cx.es) != 0 {
		feedback_play(name);
	}
}

/// A column's header chosen: it sorts by it, or its order turns over if it
/// already does.
fn choose_column(cx: &mut UiCx<'_>, id: WindowId, column: i32) {
	let screen = advisor_mut(cx, id);
	if screen.column == column {
		let ascending = &mut screen.ascending[column as usize];
		*ascending = i32::from(*ascending == 0);
		return;
	}
	screen.column = column;
	sound(cx, 0x1a);
}

/// The screen's player's culture's player.
fn screen_culture(cx: &UiCx<'_>) -> i32 {
	screen_player(cx)
}

/// A label of the screen's.
fn label(cx: &UiCx<'_>, id: WindowId, k: usize) -> Vec<u8> {
	advisor(cx, id).labels[k].view().to_vec()
}

/// A label of the game's labels by its byte offset.
fn game_label(cx: &UiCx<'_>, offset: u32) -> Vec<u8> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset)
		.unwrap_or_default()
		.to_vec()
}

/// The jgl surface's clear colour of the surface, 0xff without one.
fn clear_colour(cx: &mut UiCx<'_>, at: SurfaceAt) -> u32 {
	match at.get(cx).jgl_surface {
		Some(surface) => cx.es.jgl_state.surfaces[surface].get_clear_colour(),
		None => 0xff,
	}
}

/// The line object made ready to draw on the surface.
fn lines_init(cx: &mut UiCx<'_>, at: SurfaceAt) {
	let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
	cx.with_surface(at, |calls, surface| {
		lines.init(civ3_engine::pcx::SurfaceOwner::es(calls), Some(surface));
	});
	cx.es.opengl_renderer = lines;
}

/// Sprites of the heap deleted, the last first.
fn delete_sprites(cx: &mut UiCx<'_>, sprites: &[SpriteRef]) {
	for &sprite in sprites.iter().rev() {
		let mut lent = std::mem::take(&mut cx.es.sprites[sprite]);
		lent.destruct(cx.es);
		cx.es.sprites.remove(sprite);
	}
}

/// Whether a founding date is after another's in the order the advisor
/// sorts them: a part that is 0 stands for 1; in the same year of months or
/// weeks the original takes equal parts as after.
pub fn culture_date_after(a: &Date, b: &Date) -> bool {
	// A part that is 0 stands for 1.
	let (my_year, their_year) = (a.year, b.year);
	let mine = if my_year == 0 { 1 } else { my_year };
	let theirs = if their_year == 0 { 1 } else { their_year };
	let calendar = a.unit as u32;
	if calendar == Date::years as u32 {
		return mine > theirs;
	}
	if calendar > Date::weeks as u32 {
		return false;
	}
	if mine > theirs {
		return true;
	}
	// In the same year the original accepts equality of the parts.
	mine == theirs
		&& if calendar == Date::months as u32 {
			a.month == b.month
		} else {
			a.week == b.week
		}
}

/// (0x004fc4c0) Whether a founding date is before another's.
pub fn date_before(a: &Date, b: &Date) -> bool {
	let (my_year, their_year) = (a.year, b.year);
	let mine = if my_year == 0 { 1 } else { my_year };
	let theirs = if their_year == 0 { 1 } else { their_year };
	match a.unit {
		Date::years => mine < theirs,
		// The original adds one before comparing, including signed wrap.
		Date::months => {
			mine < theirs
				|| (mine == theirs && ((a.month as u32 + 1) as i32) < ((b.month as u32 + 1) as i32))
		}
		Date::weeks => mine == theirs,
		_ => false,
	}
}

/// A city's culture a turn split into its wonders', its other buildings'
/// and the rest, by the reckoning of the culture of player `culture`; any
/// output may be none.
pub fn culture_city_points(
	gs: &mut GameState,
	culture: i32,
	city: CityRef,
	mut wonders: Option<&mut i32>,
	mut buildings: Option<&mut i32>,
	rest: Option<&mut i32>,
) {
	if let Some(buildings) = buildings.as_deref_mut() {
		*buildings = 0;
	}
	if let Some(wonders) = wonders.as_deref_mut() {
		*wonders = 0;
	}
	let mut rest = rest;
	if let Some(rest) = rest.as_deref_mut() {
		*rest = 0;
	}
	for i in 0..gs.scenario.building_count {
		if !City::has_improvement(gs, city, i, false) {
			continue;
		}
		let obsolete = City::improvement_obsolete(gs, city, i);
		let wonder = scenario::building(gs, i).characteristics & Building::wonder != 0;
		if obsolete && !wonder {
			continue;
		}
		let output = if wonder {
			wonders.as_deref_mut()
		} else {
			buildings.as_deref_mut()
		};
		if let Some(total) = output {
			let points = Culture::building_points(gs, culture, i, city);
			*total += points;
		}
	}
	if let Some(rest) = rest {
		// Its callers that ask for the rest ask for both of the others.
		let wonders = wonders.map_or(0, |w| *w);
		let buildings = buildings.map_or(0, |b| *b);
		*rest = gs.cities[city].culture_income - wonders - buildings;
	}
}

impl CultureAdvisor {
	/// Its constructor: its advisor's base, its vtables, then its members:
	/// its buttons, its regions' table and its two scroll bars.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Advisor::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(culture_advisor_vtable),
			civ3_base::vtable!(culture_advisor_part_vtable),
		);
		let screen = advisor(cx, id);
		let buttons: Vec<WindowId> = screen
			.unused_buttons
			.iter()
			.map(|button| button.id)
			.chain([screen.view_button.id, screen.close_button.id])
			.collect();
		let (rows_bar, buildings_bar) = (screen.rows_bar.id, screen.buildings_bar.id);
		for button in buttons {
			Button::construct(cx, button);
		}
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
			ui.windows.part_mut::<CultureAdvisor>(id).regions = RegionMap::new(graphics, calls);
		});
		ScrollBar::construct(cx, rows_bar);
		ScrollBar::construct(cx, buildings_bar);
	}

	/// Its destructor: its vtables, its members' destructors, the last
	/// first, then its advisor's base's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(culture_advisor_vtable),
			civ3_base::vtable!(culture_advisor_part_vtable),
		);
		let screen = advisor(cx, id);
		let buttons: Vec<WindowId> = screen
			.unused_buttons
			.iter()
			.map(|button| button.id)
			.chain([screen.view_button.id, screen.close_button.id])
			.collect();
		let (rows_bar, buildings_bar) = (screen.rows_bar.id, screen.buildings_bar.id);
		ScrollBar::destruct(cx, buildings_bar);
		ScrollBar::destruct(cx, rows_bar);
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
			ui.windows
				.part_mut::<CultureAdvisor>(id)
				.regions
				.destruct(graphics, calls);
		});
		for button in buttons.into_iter().rev() {
			Button::destruct(cx, button);
		}
		Advisor::destruct(cx, id);
	}

	/// The screen made (its slot 0x184): no word said, its labels empty, no
	/// cities, its sort by name, its rows' and buildings' boxes and regions,
	/// its close button, the map's frame and view, and its two scroll bars,
	/// closed.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let screen = advisor_mut(cx, id);
		screen.unknown_2840 = 0;
		screen.cursor_set = 0;
		screen.keeps_art = 0;
		let base = &mut screen.advisor;
		base.said_at = 0;
		base.faded_at = 0;
		base.fade = 0;
		base.fading = 0;
		screen.previous_first_city = -1;
		screen.previous_first_building = -1;
		screen.view_icons = None;
		screen.meter = None;
		screen.arrow = None;
		screen.hovered_row = -1;
		screen.sounded_row = -1;
		for label in screen.labels.iter_mut() {
			label.data_mut()[0] = 0;
		}
		screen.first_city = 0;
		screen.city_count = 0;
		screen.city_ids = [-1; 512];
		for k in 0..7 {
			screen.ascending[k] = 1;
			screen.sorted_ascending[k] = 1;
		}
		screen.ascending[0] = 0;
		screen.column = 1;
		screen.sorted_column = 1;
		screen.sorted_ascending[0] = 0;
		screen.ascending[1] = 0;
		screen.sorted_ascending[1] = 0;
		// The rows' boxes, each also a region of the mouse's, and the
		// buildings'.
		let mut y = 0x13a;
		for k in 0..rows {
			let screen = cx.ui.windows.part_mut::<CultureAdvisor>(id);
			screen.row_boxes[k as usize] = UiRect {
				left: 0x72,
				top: y,
				right: 0x29e,
				bottom: y + 0x2d,
			};
			region_map_add(
				cx.es,
				&mut screen.regions,
				k as i32,
				0,
				0x72,
				y,
				0x22c,
				0x2d,
				None,
			);
			y += 0x2d;
		}
		let mut y = 0x136;
		for k in 0..building_rows {
			let screen = cx.ui.windows.part_mut::<CultureAdvisor>(id);
			screen.building_boxes[k as usize] = UiRect {
				left: 0x2d4,
				top: y,
				right: 0x3f1,
				bottom: y + 0x37,
			};
			region_map_add(
				cx.es,
				&mut screen.regions,
				(rows + k) as i32,
				0,
				0x2d4,
				y,
				0x11d,
				0x37,
				None,
			);
			y += 0x37;
		}
		let f = font(cx, 0xc);
		let screen = advisor_mut(cx, id);
		let close = screen.close_button.id;
		screen.row_font = f;
		screen.first_city = 0;
		screen.selected_row = -1;
		Button::create_button(cx, close, None, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let sprites = cx.ui.advisor_close_sprites;
		for k in 0..3 {
			cx.ui.windows.part_mut::<Button>(close).images[k] = Some(sprites[k]);
		}
		temp_clear(cx);
		let exit = game_label(cx, civ3_game::labels::exit_word);
		temp_append_at(cx, &exit);
		let tip = temp(cx);
		Button::set_tooltip(cx, close, Some(&tip));
		dispatch::close(cx, close);
		// The map's frame (left, top, right, bottom, twice).
		const frame: [u32; 8] = [0x5e, 0x140, 0x5e, 0x2c7, 0x3d5, 0x140, 0x3d5, 0x2c7];
		// The advisors' map, which the advisors' form holds.
		let map = advisors(cx);
		let screen = advisor_mut(cx, id);
		for (k, &at) in frame.iter().enumerate() {
			screen.map_frame[k] = at as i32;
		}
		screen.map = Some(map);
		let (rows_bar, buildings_bar) = (screen.rows_bar.id, screen.buildings_bar.id);
		scroll_bar_defaults_small(cx);
		ScrollBar::create(cx, rows_bar, 0x5e, 0x142, 0xa, 0x160, Some(id), 0, 0);
		ScrollBar::create(cx, buildings_bar, 0x3c5, 0x131, 0xa, 0x18d, Some(id), 1, 0);
		dispatch::close(cx, rows_bar);
		dispatch::close(cx, buildings_bar);
	}

	/// A button (slot 0xd4): its close button's passed on to the advisors'
	/// form; the City View's opens it on the city selected, unless the
	/// scenario keeps it shut.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0x17 {
			if let Some(parent) = cx.ui.windows.window(id).parent {
				dispatch::invoke_button(cx, parent, 0);
			}
			return;
		}
		if button != 0 {
			return;
		}
		let selected = advisor(cx, id).selected_row;
		if selected < 0 || cx.gs.scenario.game_setup.unknown_1a72 != 0 {
			return;
		}
		let city = city_at(cx, slot(cx, id, selected));
		dispatch::close(cx, id);
		sound(cx, 7);
		let aerial_view = cx.ui.aerial_view.id;
		crate::aerial_view::AerialView::open_on(cx, aerial_view, city);
		let form = advisors(cx);
		window_open(cx, form, 0);
		window_open(cx, id, 0);
	}

	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		CultureAdvisor::list_cities(cx, id);
		// The City View's button, where there is a city and the scenario
		// lets it.
		let view_button = advisor(cx, id).view_button.id;
		if slot(cx, id, 0) != -1 && cx.gs.scenario.game_setup.unknown_1a72 == 0 {
			dispatch::open(cx, view_button, 0);
		} else {
			dispatch::close(cx, view_button);
		}
		lines_init(cx, surface);
		let colour = clear_colour(cx, surface);
		Form::clear(cx, id, colour);
		// The advisors' common background, but its leftmost part.
		let back = SurfaceAt::Form(advisors(cx));
		let height = surface_height(cx, back);
		let width = surface_width(cx, back);
		cx.with_surfaces(back, surface, |calls, back, surface| {
			back.copy_same_area(
				SurfaceOwner::es(calls),
				Some(surface),
				0x42,
				0,
				width.wrapping_sub(0x42),
				height,
			)
		});
		CultureAdvisor::sort(cx, id);
		let (mut x, mut y) = (-1, -1);
		let selected = advisor(cx, id).selected_row;
		if selected >= 0 {
			if let Some(city) = city_at(cx, slot(cx, id, selected)) {
				x = i32::from(cx.gs.cities[city].x);
				y = i32::from(cx.gs.cities[city].y);
			}
		}
		CultureAdvisor::draw_map(cx, id, true, x, y);
		// The selection kept among the rows shown, and its arrow.
		let screen = advisor_mut(cx, id);
		let top = screen.first_city;
		let mut row = screen.selected_row - top;
		if row < 0 {
			row = 0;
			screen.selected_row = top;
		} else if row >= rows as i32 {
			row = rows as i32 - 1;
			screen.selected_row = top + row;
		}
		let place = screen.row_boxes[row as usize];
		// The arrow is the screen's art, which its showing loads before it
		// is drawn.
		if let Some(arrow) = screen.arrow {
			draw_sprite(cx, arrow, surface, place.right, place.top + 0xd);
		}
		CultureAdvisor::draw_titles(cx, id);
		CultureAdvisor::draw_total(cx, id);
		CultureAdvisor::draw_cities(cx, id);
		CultureAdvisor::draw_buildings(cx, id);
		Advisor::paint(cx, id);
	}

	pub fn draw_titles(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let label_at = |cx: &mut UiCx<'_>, index: usize, f, x, y| {
			temp_clear(cx);
			let text = label(cx, id, index);
			temp_append_at(cx, &text);
			draw_temp_at(cx, surface, f, x, y);
		};
		let title = font(cx, 0xe);
		set_font(cx, surface, title);
		style_black(cx, surface);
		label_at(cx, 20, font(cx, 0xe), 0x7c, 0x107);
		temp_clear(cx);
		let f = font(cx, 0xc);
		let text = label(cx, id, 0);
		temp_append_at(cx, &text);
		draw_temp_at(cx, surface, f, 0xed, 0x107);
		label_at(cx, 7, f, 0x12d, 0x107);
		style(cx, surface, 0x800014d2);
		label_at(cx, 0, f, 0x180, 0x100);
		let mut y = crate::advisor_text::baseline_height(cx, f) + 0x107;
		label_at(cx, 1, f, 0x180, y);
		y -= crate::advisor_text::baseline_height(cx, f);
		style(cx, surface, 0x800041e0);
		label_at(cx, 3, f, 0x1cb, y);
		style(cx, surface, 0x80007984);
		label_at(cx, 5, f, 0x239, y);
		temp_clear(cx);
		let heading = font(cx, 0x18);
		set_font(cx, surface, heading);
		style_black(cx, surface);
		// The title, its letters spread out, over the background's strip of
		// it.
		temp_clear(cx);
		let text = label(cx, id, 25);
		temp_append_at(cx, &text);
		text_spread(cx.es.temp_str.data_mut(), 0x104, 0x20, 2);
		let back = SurfaceAt::Form(advisors(cx));
		let width = surface_width(cx, back);
		cx.with_surfaces(back, surface, |calls, back, surface| {
			back.copy_same_area(SurfaceOwner::es(calls), Some(surface), 0, 0x15, width, 0x1a)
		});
		// Its rectangle, which the text's drawing gets a pointer to.
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		let text = temp(cx);
		Surface::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
		// The date.
		temp_clear(cx);
		let text = label(cx, id, 27);
		temp_append_at(cx, &text);
		temp_append(cx, b" ");
		civ3_game::dates::date_append_text(&mut cx.rules());
		let f = font(cx, 0x10);
		draw_temp_at(cx, surface, f, 0x1ed, 0xc8);
		temp_clear(cx);
	}

	pub fn draw_cities(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let mut k = advisor(cx, id).first_city;
		let scrolled = k > 0;
		let mut row = 0u32;
		while slot(cx, id, k) != -1 && row < rows {
			let place = advisor(cx, id).row_boxes[row as usize];
			style_black(cx, surface);
			if advisor(cx, id).hovered_row == row as i32 {
				style(cx, surface, 0x80005960);
			}
			if advisor(cx, id).selected_row == k {
				style(cx, surface, 0x800001d7);
			}
			let f = font(cx, 0xe);
			// Each listed city is the player's, which the paint lists anew
			// before it draws.
			let Some(city) = city_at(cx, slot(cx, id, k)) else {
				break;
			};
			temp_clear(cx);
			let name = cx.gs.cities[city].name.view().to_vec();
			temp_append_at(cx, &name);
			fit_by_font(cx, f, 0x64);
			let (x, y) = (place.left + 0xa, place.top);
			draw_temp_at(cx, surface, f, x, y + 7);
			if let Some(meter) = advisor(cx, id).meter {
				draw_sprite(cx, meter, surface, x, y + 0x19);
			}
			// The bar: the player's culture in the city, against the next
			// power of the border factor.
			let c = &cx.gs.cities[city];
			let culture = c.culture[c.owner as usize];
			let factor = cx.gs.scenario.rules.border_factor;
			let mut next = factor as u32;
			if factor > 1 {
				while next as i32 <= culture {
					next = next.wrapping_mul(factor as u32);
				}
			}
			let fraction = (f64::from(culture) / f64::from(next as i32)) as f32;
			if culture > 0 {
				let rgb = 0x80006f0a;
				let width = ftol(f64::from(fraction) * 69.0) as u32;
				Form::fill_rect(cx, id, x as u32, (y + 0x1a) as u32, width, 0xb, rgb);
			}
			CultureAdvisor::draw_row(cx, id, city, row as i32);
			row += 1;
			k += 1;
		}
		let bar = advisor(cx, id).rows_bar.id;
		let screen = advisor(cx, id);
		if screen.city_count > k || scrolled {
			let count = screen.city_count;
			ScrollBar::set_range(cx, bar, 0, count - rows as i32);
			let screen = advisor_mut(cx, id);
			let (last, top) = (screen.city_count - rows as i32, screen.first_city);
			screen.previous_first_city = last;
			ScrollBar::set_position(cx, bar, top);
			if Window::shown(cx, bar) == 0 {
				dispatch::open(cx, bar, 0);
			}
		} else {
			dispatch::close(cx, bar);
		}
	}

	pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, row: i32) {
		let surface = SurfaceAt::Form(id);
		let y = row * 0x2d + 0x14b;
		let f = font(cx, 0xc);
		let centered = |cx: &mut UiCx<'_>, x: i32| draw_temp_centered(cx, surface, f, x, y, 0xa);
		temp_clear(cx);
		style_black(cx, surface);
		let c = &cx.gs.cities[city];
		let (culture, level, income) = (
			c.culture[c.owner as usize],
			c.culture_level,
			c.culture_income,
		);
		temp_append_int(cx, culture);
		draw_temp_centered(cx, surface, f, 0xf2, y, 0x1e);
		temp_clear(cx);
		temp_append_int(cx, level);
		centered(cx, 0x147);
		temp_clear(cx);
		style(cx, surface, 0x800014d2);
		temp_append_int(cx, income);
		centered(cx, 0x191);
		temp_clear(cx);
		style_black(cx, surface);
		let text = label(cx, id, 2);
		temp_append_at(cx, &text);
		centered(cx, 0x1be);
		// What the city's wonders and other buildings earn, which the
		// function fills through pointers to them.
		let mut others = 0;
		let mut wonders = 0;
		let mut rest = 0;
		let player = screen_culture(cx);
		culture_city_points(
			cx.gs,
			player,
			city,
			Some(&mut wonders),
			Some(&mut others),
			Some(&mut rest),
		);
		let (earned_by_others, earned_by_wonders) = (others, wonders);
		temp_clear(cx);
		style(cx, surface, 0x800041e0);
		temp_append_int(cx, earned_by_others);
		centered(cx, 0x1eb);
		temp_clear(cx);
		style_black(cx, surface);
		let text = label(cx, id, 4);
		temp_append_at(cx, &text);
		centered(cx, 0x21d);
		temp_clear(cx);
		style(cx, surface, 0x80007984);
		temp_append_int(cx, earned_by_wonders);
		centered(cx, 0x24f);
		temp_clear(cx);
	}

	pub fn draw_total(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let f = font(cx, 0xc);
		style(cx, surface, 0x80000de5);
		temp_clear(cx);
		let text = label(cx, id, 22);
		temp_append_at(cx, &text);
		draw_temp_centered(cx, surface, f, 0x1ed, 0x74, 0xb0);
		temp_clear(cx);
		let total = font(cx, 0xe);
		let player = screen_culture(cx);
		let culture = cx.gs.players[player as usize].culture.total;
		temp_append_int(cx, culture);
		draw_temp_centered(cx, surface, total, 0x1ed, 0x85, 0xb0);
		temp_clear(cx);
	}

	pub fn draw_buildings(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		advisor_mut(cx, id).building_count = 0;
		let title = font(cx, 0x12);
		let selected = advisor(cx, id).selected_row;
		if selected < 0 {
			return;
		}
		let Some(city) = city_at(cx, slot(cx, id, selected)) else {
			return;
		};
		temp_clear(cx);
		style_black(cx, surface);
		set_font(cx, surface, title);
		let name = cx.gs.cities[city].name.view().to_vec();
		temp_append_at(cx, &name);
		fit_by_surface(cx, surface, 0x69);
		// The rectangle of the city's name, which the text's drawing gets a
		// pointer to.
		let mut rect = UiRect {
			left: 0x320,
			top: 0xff,
			right: 0x389,
			bottom: 0x113,
		};
		let text = temp(cx);
		Surface::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
		advisor_mut(cx, id).shown_buildings = [-1; building_rows as usize];
		let f = font(cx, 0xa);
		set_font(cx, surface, f);
		let mut more = false;
		// A wonder (or great wonder) in one colour, others in another.
		let kind_colour = |cx: &mut UiCx<'_>, b: i32| {
			let flags = scenario::building(cx.gs, b).characteristics;
			let colour = if flags & 4 == 0 && flags & 8 == 0 {
				0x800041e0
			} else {
				0x80007984
			};
			style(cx, surface, colour);
		};
		for i in 0..cx.gs.scenario.building_count {
			let b = i;
			if !City::has_improvement(cx.gs, city, b, false) {
				continue;
			}
			let obsolete = City::improvement_obsolete(cx.gs, city, b);
			let record = scenario::building(cx.gs, b);
			if obsolete && record.characteristics & 4 == 0 {
				continue;
			}
			if record.culture <= 0 {
				continue;
			}
			let screen = advisor(cx, id);
			let row = screen.building_count - screen.first_building;
			if row < 0 || row >= building_rows as i32 {
				more = true;
			} else {
				advisor_mut(cx, id).shown_buildings[row as usize] = i;
				let place = advisor(cx, id).building_boxes[row as usize];
				let (left, top) = (place.left + 0xa, place.top);
				let city_form = cx.ui.city_form.id;
				let icon = CityForm::building_icon(cx, city_form, i, false);
				draw_sprite(cx, icon, surface, left, top);
				kind_colour(cx, b);
				let mut x = left + 0x37;
				let mut y = top + 5;
				temp_clear(cx);
				let name = scenario::building(cx.gs, b).name.view().to_vec();
				temp_append_at(cx, &name);
				temp_append(cx, b" ");
				let text = label(cx, id, 11);
				temp_append_at(cx, &text);
				temp_append(cx, b" ");
				let name = cx.gs.cities[city].name.view().to_vec();
				temp_append_at(cx, &name);
				fit_by_font(cx, f, 0x8f);
				draw_temp_at(cx, surface, f, x, y);
				temp_clear(cx);
				y += 0xf;
				style_black(cx, surface);
				let text = label(cx, id, 12);
				temp_append_at(cx, &text);
				temp_append(cx, b" ");
				let entry = building_entry(cx.gs, city, b);
				// Its year, BC where it is below 0.
				let year = entry.year;
				temp_append_int(
					cx,
					if year < 0 {
						0u32.wrapping_sub(year as u32) as i32
					} else {
						year
					},
				);
				temp_append(cx, b" ");
				let era = game_label(cx, if year < 0 { 0x4a8 } else { 0x4ac });
				temp_append_at(cx, &era);
				draw_temp_at(cx, surface, f, x, y);
				temp_clear(cx);
				y += 0xf;
				let text = label(cx, id, 26);
				temp_append_at(cx, &text);
				draw_temp_at(cx, surface, f, x, y);
				let text = temp(cx);
				x += font_text_width(cx, f, &text);
				temp_clear(cx);
				temp_append(cx, b" ");
				kind_colour(cx, b);
				let culture = building_entry(cx.gs, city, b).culture;
				temp_append_int(cx, culture);
				draw_temp_at(cx, surface, f, x, y);
				style_black(cx, surface);
			}
			advisor_mut(cx, id).building_count += 1;
		}
		let bar = advisor(cx, id).buildings_bar.id;
		if more {
			let count = advisor(cx, id).building_count;
			ScrollBar::set_range(cx, bar, 0, count - building_rows as i32);
			let screen = advisor_mut(cx, id);
			let (last, top) = (
				screen.building_count - building_rows as i32,
				screen.first_building,
			);
			screen.previous_first_building = last;
			ScrollBar::set_position(cx, bar, top);
			if Window::shown(cx, bar) == 0 {
				dispatch::open(cx, bar, 0);
			}
		} else {
			dispatch::close(cx, bar);
		}
	}

	/// The advisors' map in its box, centred along its shorter side, with a
	/// cross on the city at (x, y) where there is one; its rectangle
	/// redrawn with `redraw`.
	pub fn draw_map(cx: &mut UiCx<'_>, id: WindowId, redraw: bool, x: i32, y: i32) {
		let surface = SurfaceAt::Form(id);
		// The map, which the screen's making points at the advisors' map.
		let Some(map) = advisor(cx, id).map else {
			return;
		};
		let (mut left, mut top) = (0x50, 0x5a);
		// The map centred in its box along its shorter side.
		let view = MapView::of(cx.ui, map);
		let fit = view.aspect;
		if fit > 1 {
			top += (view.box_height - view.height) / 2;
		} else if fit < 1 {
			left += (view.box_width - view.width) / 2;
		}
		let (width, height) = (view.width, view.height);
		let drawn = view.drawn.0;
		let colour = clear_colour(cx, surface);
		Form::fill_rect(
			cx,
			id,
			left as u32,
			top as u32,
			width as u32,
			height as u32,
			colour,
		);
		cx.with_surfaces(
			SurfaceAt::Engine(drawn),
			surface,
			|calls, drawn, surface| {
				drawn.copy_area(
					SurfaceOwner::es(calls),
					Some(surface),
					0,
					0,
					left as u32,
					top as u32,
					width as u32,
					height as u32,
				)
			},
		);
		if x >= 0 || y >= 0 {
			// The city's place in the map's pixels, which the function fills
			// through pointers.
			let mut px = 0;
			let mut py = 0;
			let view = MapView::of(cx.ui, map);
			let (view_width, view_height) = (view.width, view.height);
			civ3_game::map::map::minimap_place(
				cx.gs,
				x,
				y,
				&mut px,
				&mut py,
				view_width,
				view_height,
			);
			let (at_x, at_y) = (px, py);
			let lines = &mut cx.es.opengl_renderer;
			lines.set_opacity(0xc0);
			lines.set_line_width(1);
			lines.set_color(0x800003ff);
			let line_y = at_y + top;
			lines.draw_line(left, line_y, view_width + left, line_y);
			let line_x = left + at_x;
			lines.draw_line(line_x, top, line_x, view_height + top);
		}
		if redraw {
			// The rectangle drawn, which the redraw gets a pointer to.
			let mut rect = UiRect {
				left,
				top,
				right: left + width,
				bottom: top + height,
			};
			Form::redraw_rect(cx, id, Some(&mut rect), 0);
		}
	}

	/// A left release (slot 0x74): the word box's, a header's sort, and a
	/// row's city selected.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		Advisor::word_box_click(cx, id, x, y);
		let shift = civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT);
		CultureAdvisor::header_click(cx, id, x, y, shift);
		let region = region_id_at(cx, id, x, y);
		if region != -1 && region < rows as i32 {
			let k = advisor(cx, id).first_city + region;
			if city_at(cx, slot(cx, id, k)).is_some() {
				let screen = advisor_mut(cx, id);
				screen.selected_row = k;
				screen.first_building = 0;
			}
		}
		refresh(cx, id);
	}

	/// A scroll bar's position: the first row of cities (0) or of buildings.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, which: i32, position: i32) {
		let screen = advisor_mut(cx, id);
		if which == 0 {
			screen.first_city = position;
		} else {
			screen.first_building = position;
		}
		refresh(cx, id);
	}

	/// `void right_up(uint32_t, uint32_t)`: the Civilopedia's page on
	/// culture over the meter's panel and the buildings' column; a city's
	/// row to the domestic advisor, if the screen shown closes; a building's
	/// row to its page.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		let pedia = cx.ui.civilopedia.id;
		if over_culture_help(x, y) {
			Civilopedia::open_entry(cx, pedia, str_gcon_culture.get(), 1);
			return;
		}
		let region = region_id_at(cx, id, x, y);
		if region == -1 {
			return;
		}
		if region < rows as i32 {
			// A city: to the domestic advisor, if the one shown closes.
			let form = advisors(cx);
			if slot(cx, id, region) == -1 || cx.ui.windows.part::<AdvisorsForm>(form).current == 0 {
				return;
			}
			if !AdvisorsForm::can_close_shown(cx, form) {
				return;
			}
			cx.ui.windows.part_mut::<AdvisorsForm>(form).current = 0;
			if Window::shown(cx, form) == 0 {
				return;
			}
			dispatch::refresh(cx, form);
			AdvisorsForm::refresh_shown(cx, form);
			return;
		}
		let n = (region as u32).wrapping_sub(rows);
		if n as i32 >= building_rows as i32 {
			return;
		}
		let building = advisor(cx, id).shown_buildings[n as usize];
		if building == -1 {
			return;
		}
		let kind = civilopedia_kind(cx.gs, building as u32);
		let link = Civilopedia::linked_entry(cx.ui, pedia, building, kind as i32) as u32;
		Civilopedia::show_entry(cx, pedia, link as i32, 1);
	}

	/// `uint8_t may_close()`: where it keeps no art, its pictures deleted.
	pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if advisor(cx, id).keeps_art == 0 {
			if let Some(icons) = advisor_mut(cx, id).view_icons.take() {
				delete_sprites(cx, &icons);
			}
			if let Some(meter) = advisor_mut(cx, id).meter.take() {
				delete_sprites(cx, &[meter]);
			}
			if let Some(arrow) = advisor_mut(cx, id).arrow.take() {
				delete_sprites(cx, &[arrow]);
			}
		}
		1
	}

	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		let before = advisor(cx, id).advisor.mouse_away;
		let mut over_row = false;
		Advisor::word_box_move(cx, id, x, y);
		let hovered;
		if over_culture_help(x, y) {
			set_city_cursor(cx, id);
			if before != 8 {
				sound_if_on(cx, str_mouseoverright.get());
			}
			hovered = 8;
		} else {
			let region = region_id_at(cx, id, x, y);
			let away = advisor(cx, id).advisor.mouse_away;
			hovered = if region != -1 {
				region
			} else if away != 0 {
				-1
			} else {
				0
			};
			if region != -1
				&& hovered >= rows as i32
				&& advisor(cx, id).shown_buildings[(hovered as u32 - rows) as usize] != -1
			{
				set_city_cursor(cx, id);
				if hovered != advisor(cx, id).advisor.mouse_away {
					sound_if_on(cx, str_mouseoverright.get());
				}
			} else if advisor(cx, id).cursor_set != 0 {
				Window::set_cursor(cx, id, 0x7f00);
				advisor_mut(cx, id).cursor_set = 0;
			}
		}
		advisor_mut(cx, id).advisor.mouse_away = hovered;
		for row in 0..rows {
			let place = advisor(cx, id).row_boxes[row as usize];
			if x < place.left || x > place.right || y > place.bottom || y < place.top {
				continue;
			}
			let sounded = advisor(cx, id).sounded_row as u32;
			advisor_mut(cx, id).hovered_row = row as i32;
			over_row = true;
			if row == sounded {
				continue;
			}
			advisor_mut(cx, id).sounded_row = row as i32;
			if slot(cx, id, row as i32) != -1 {
				sound_if_on(cx, str_mouseoverleftright.get());
				sound(cx, 0xf);
			}
			refresh(cx, id);
		}
		if !over_row {
			let sounded = advisor(cx, id).sounded_row;
			advisor_mut(cx, id).hovered_row = -1;
			if sounded != -1 {
				advisor_mut(cx, id).sounded_row = -1;
				refresh(cx, id);
			}
		}
	}

	/// The wheel (slot 0x64): the cities' or the buildings' rows, by the
	/// side the mouse is on, a row up or down.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		tooltip_hide(cx);
		let over_rows = x < 0x2d2;
		let screen = advisor_mut(cx, id);
		let last = if over_rows {
			screen.previous_first_city
		} else {
			screen.previous_first_building
		};
		let first = if over_rows {
			&mut screen.first_city
		} else {
			&mut screen.first_building
		};
		let top = *first;
		if delta > 0 {
			if top > 0 {
				*first = top - 1;
				refresh(cx, id);
			}
		} else if top < last {
			*first = top + 1;
			refresh(cx, id);
		}
	}

	/// A double click (slot 0x13c) on a row's city: the screen closed and
	/// the city's screen opened.
	pub fn double_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let region = region_id_at(cx, id, x, y);
		if region == -1 || region >= rows as i32 {
			return;
		}
		let k = advisor(cx, id).first_city + region;
		if city_at(cx, slot(cx, id, k)).is_none() {
			return;
		}
		dispatch::close(cx, id);
		let k = advisor(cx, id).first_city + region;
		if let Some(city) = city_at(cx, slot(cx, id, k)) {
			City::zoom_to(&mut cx.rules(), city, 0x74);
		}
	}

	/// The screen player's cities listed by id, the list's top kept within
	/// it, and the first selected where none is.
	pub fn list_cities(cx: &mut UiCx<'_>, id: WindowId) {
		let screen = advisor_mut(cx, id);
		screen.city_count = 0;
		screen.city_ids = [-1; 512];
		let player = screen_player(cx) as u32;
		for k in 0..=cx.gs.city_list.last {
			let Some(city) = city_at(cx, k) else {
				continue;
			};
			if u32::from(cx.gs.cities[city].owner) != player {
				continue;
			}
			let screen = advisor_mut(cx, id);
			let count = screen.city_count;
			screen.city_ids[count as usize] = k;
			screen.city_count = count + 1;
		}
		let screen = advisor_mut(cx, id);
		let count = screen.city_count;
		if screen.first_city != 0 {
			if count < rows as i32 {
				screen.first_city = 0;
			}
			if screen.first_city + rows as i32 > count {
				screen.first_city = count - rows as i32;
			}
		}
		if screen.selected_row < 0 && screen.city_count > 0 {
			screen.selected_row = 0;
		}
	}

	pub fn header_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, shift: bool) {
		if y <= 0xf6 || y >= 0x120 {
			return;
		}
		// The first header holds two columns: Shift chooses the first.
		if (0x6e..0xd5).contains(&x) {
			return choose_column(cx, id, if shift { 0 } else { 1 });
		}
		if (0xdc..0x122).contains(&x) {
			return choose_column(cx, id, 2);
		}
		if (0x122..0x169).contains(&x) {
			return choose_column(cx, id, 3);
		}
		if (0x177..0x1b0).contains(&x) {
			return choose_column(cx, id, 4);
		}
		if (0x1be..0x22c).contains(&x) {
			return choose_column(cx, id, 5);
		}
		if (0x22c..0x28c).contains(&x) {
			choose_column(cx, id, 6);
		}
	}

	/// The listed cities sorted by the column chosen, in its order.
	pub fn sort(cx: &mut UiCx<'_>, id: WindowId) {
		if advisor(cx, id).city_count < 2 {
			return;
		}
		let screen = advisor_mut(cx, id);
		let sorted = screen.column;
		screen.sorted_column = sorted;
		screen.sorted_ascending[sorted as usize] = screen.ascending[sorted as usize];
		// The earned culture's parts, which the function fills through
		// pointers to them.
		let mut others = 0;
		let mut wonders = 0;
		let mut order = [0i16; 0x200];
		// Selection by the column; `chosen` stays the last where no city's
		// value reaches the bound, and starts at 0 rather than an unset local
		// where none does at all.
		let mut chosen = 0;
		let mut out = 0;
		while out < advisor(cx, id).city_count {
			let dir = |cx: &UiCx<'_>| {
				let screen = advisor(cx, id);
				screen.ascending[screen.column as usize]
			};
			let mut best = if dir(cx) == 1 { -99999999 } else { 99999999 };
			let mut best_id = -1;
			let mut k = 0;
			while k < advisor(cx, id).city_count {
				let city_id = slot(cx, id, k);
				if city_id == -1 {
					k += 1;
					continue;
				}
				let Some(city) = city_at(cx, city_id) else {
					k += 1;
					continue;
				};
				let column = advisor(cx, id).column;
				let ascending = dir(cx) == 1;
				let this_id = cx.gs.cities[city].id;
				if column == 0 || column == 1 {
					let take = if best_id == -1 {
						true
					} else if column == 0 {
						let best_city = city_at(cx, best_id).expect("the best city is listed");
						let (a, b) = (
							&cx.gs.cities[city].founded,
							&cx.gs.cities[best_city].founded,
						);
						let after = if ascending {
							date_before(a, b)
						} else {
							culture_date_after(a, b)
						};
						!after
					} else {
						let best_city = city_at(cx, best_id).expect("the best city is listed");
						let compared = compare_ignoring_case(
							cx.gs.cities[city].name.view(),
							cx.gs.cities[best_city].name.view(),
						);
						if ascending {
							compared >= 0
						} else {
							compared <= 0
						}
					};
					if take {
						best_id = this_id;
						chosen = k;
					}
					k += 1;
					continue;
				}
				let value = match column {
					2 => {
						let c = &cx.gs.cities[city];
						c.culture[c.owner as usize]
					}
					3 => cx.gs.cities[city].culture_level,
					4 => cx.gs.cities[city].culture_income,
					5 | 6 => {
						let player = screen_culture(cx);
						culture_city_points(
							cx.gs,
							player,
							city,
							Some(&mut wonders),
							Some(&mut others),
							None,
						);
						if column == 5 { others } else { wonders }
					}
					_ => {
						k += 1;
						continue;
					}
				};
				if if ascending {
					value >= best
				} else {
					value <= best
				} {
					best = value;
					best_id = this_id;
					chosen = k;
				}
				k += 1;
			}
			order[out as usize] = best_id as i16;
			advisor_mut(cx, id).city_ids[chosen as usize] = -1;
			out += 1;
		}
		let screen = advisor_mut(cx, id);
		for k in 0..screen.city_count {
			screen.city_ids[k as usize] = i32::from(order[k as usize]);
		}
	}

	/// CULTURALADVICEOPINION's civilization (0x004fb330): one in the game
	/// that the screen player has met, its formal name, how its culture
	/// compares with the player's (culture_compare_text) and its adjective.
	/// Whether there is one.
	pub fn opinion_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let mut count = 0u32;
		for p in 1..=32 {
			if met_in_game(cx, p) {
				count += 1;
			}
		}
		if count == 0 {
			return false;
		}
		let mut k = pick(cx, count);
		for p in 1..=32 {
			if !met_in_game(cx, p) {
				continue;
			}
			if k == 0 {
				// The 32nd is past the players, where the original reads on
				// into what follows them; it names no civilization here.
				if p == 32 {
					return true;
				}
				let name = Player::civ_formal_name(&mut cx.rules(), p as i32);
				param_text(cx, 0, &name);
				let me = screen_player_id(cx);
				let mine = cx.gs.players[me as usize].culture.total;
				let theirs = cx.gs.players[p as usize].culture.total;
				let text = culture_compare_text(cx, mine, theirs);
				param_text(cx, 1, &text);
				let adjective = Player::civ_adjective(cx.gs, p as i32);
				param_text(cx, 2, &adjective);
				return true;
			}
			k -= 1;
		}
		true
	}

	/// CULTURALADVICEWONDER's wonder (0x004fb4a0): one a city of the screen
	/// player's can build. Whether there is one.
	pub fn wonder_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		building_advice(cx, |r| r.characteristics & Building::wonder != 0)
	}

	/// CULTURALADVICEIMPROVEMENT's improvement (0x004fb660): one a city of
	/// the screen player's can build that is neither a wonder nor a small
	/// wonder, has none of the flags' bit 0 and gives culture. Whether there
	/// is one.
	pub fn improvement_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		building_advice(cx, |r| {
			let kinds = r.characteristics;
			kinds & Building::wonder == 0
				&& kinds & Building::small_wonder == 0
				&& r.flags & 1 == 0
				&& r.culture > 0
		})
	}

	/// `int32_t kind()`: the cultural advisor, 4.
	pub fn kind(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
		4
	}

	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(advisor(cx, id).keeps_art)
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CultureAdvisor::destruct(cx, id);
		if (flags as i32) & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		CultureAdvisor::delete_instance(cx, id, flags);
	}

	/// The row of `city` among the listed cities selected.
	pub fn select_city(cx: &mut UiCx<'_>, id: WindowId, city: CityRef) {
		let city_id = cx.gs.cities[city].id;
		let screen = advisor_mut(cx, id);
		for k in 0..screen.city_count {
			if slot_of(screen, k) == city_id {
				screen.selected_row = k;
			}
		}
	}
}

/// The id a place of the list holds, as `slot`.
fn slot_of(screen: &CultureAdvisor, k: i32) -> i32 {
	screen
		.city_ids
		.get(k as u32 as usize)
		.copied()
		.unwrap_or(-1)
}

/// A city's entry of a building; a city's entries cover every building of
/// the scenario.
fn building_entry(gs: &GameState, city: CityRef, b: i32) -> civ3_game::city::BuildingEntry {
	gs.cities[city]
		.buildings
		.entries
		.as_ref()
		.and_then(|entries| entries.get(b as u32 as usize))
		.copied()
		.unwrap_or_default()
}

/// The text of how a culture compares with another's (0x004f8dc0): the
/// CULT record culture::opinion picks, and advice_value 0 where the first is
/// over four thirds of the second (0x004f8dd4), else 2 where it is over
/// three quarters of it (0x004f8dee), else left. Its `this` is unread.
pub fn culture_compare_text(cx: &mut UiCx<'_>, mine: i32, theirs: i32) -> Vec<u8> {
	let form = advisors(cx);
	let value = &mut cx.ui.windows.part_mut::<AdvisorsForm>(form).mood;
	// The products wrap, as the original's lea and shl do.
	if theirs * 4 < mine * 3 {
		*value = 0;
	} else if mine * 4 - theirs * 3 != 0 && theirs * 3 <= mine * 4 {
		*value = 2;
	}
	// The call at 0x004f8dfe keeps the receiver and two saved registers.
	let k = civ3_game::city::city_culture::opinion(
		cx.gs,
		civ3_base::symbols::globals::unknown_00a2a7e8,
		mine,
		theirs,
	);
	scenario::record(&cx.gs.scenario.cultures, k)
		.name
		.view()
		.to_vec()
}

// The cultural advisor's words' parameters (AdvisorWords::culture_advice);
// each counts what it speaks of and names the one that rand picks (among
// the count's low 16 bits). Their `this` is the advisor, which they do not
// read.

fn pick(cx: &mut UiCx<'_>, count: u32) -> u32 {
	let n = count & 0xffff;
	if n != 0 {
		((cx.es.rand.rand() as i32 % n as i32) as u32) & 0xffff
	} else {
		0
	}
}

fn param_text(cx: &mut UiCx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

fn screen_player_id(cx: &UiCx<'_>) -> i32 {
	screen_player(cx)
}

/// Players 1 to 32 as the original's loop walks them: its 32 is past the
/// last. Its id is what the original reads after the players, the 32nd
/// record's 0x1c at 0x00a94b34: bytes 0x14 to 0x17 of saved_search_folder
/// (0x00a94b20). Its contact is the first of the screen player's treaties,
/// which follow its contacts.
fn met_in_game(cx: &UiCx<'_>, p: u32) -> bool {
	let me = screen_player_id(cx);
	if p as i32 == me {
		return false;
	}
	let id = if p < 32 {
		cx.gs.players[p as usize].id
	} else {
		let folder = cx.gs.saved_search_folder.data();
		i32::from_le_bytes([folder[0x14], folder[0x15], folder[0x16], folder[0x17]])
	};
	if cx.gs.game.player_bits & civ3_base::x86::bit(id) == 0 {
		return false;
	}
	let mine = &cx.gs.players[me as usize];
	let contact = if p < 32 {
		mine.contact[p as usize]
	} else {
		mine.treaties[(p - 32) as usize]
	};
	contact & Player::has_contact != 0
}

/// The buildings a city of the screen player's can build (its query with
/// 1) that `want` takes, by building and then city slot; `on` is called
/// with each's index. Whether `on` stopped.
fn each_buildable(
	cx: &mut UiCx<'_>,
	want: &impl Fn(&Building) -> bool,
	on: &mut impl FnMut(&mut UiCx<'_>, i32) -> bool,
) -> bool {
	let buildings = cx.gs.scenario.building_count as u32 as i32;
	for b in 0..buildings {
		let mut k = 0;
		while k <= cx.gs.city_list.last {
			let city = cx.gs.city_list.object(k);
			k += 1;
			let Some(city) = city else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != screen_player_id(cx) {
				continue;
			}
			if !City::can_build_improvement(cx.gs, city, b, 1) {
				continue;
			}
			if want(scenario::building(cx.gs, b)) && on(cx, b) {
				return true;
			}
		}
	}
	false
}

/// A building's name, copied into the game's temporary text as the
/// parameter (its strcat onto an emptied temp_str).
fn building_param(cx: &mut UiCx<'_>, b: i32) {
	let name = scenario::building(cx.gs, b).name.view().to_vec();
	cx.es.temp_str.assign(&name);
	let text = temp(cx);
	param_text(cx, 0, &text);
}

fn building_advice(cx: &mut UiCx<'_>, want: impl Fn(&Building) -> bool) -> bool {
	let mut count = 0u32;
	each_buildable(cx, &want, &mut |_, _| {
		count += 1;
		false
	});
	if count == 0 {
		return false;
	}
	let mut k = pick(cx, count);
	each_buildable(cx, &want, &mut |cx, b| {
		if k == 0 {
			building_param(cx, b);
			return true;
		}
		k -= 1;
		false
	});
	true
}

#[cfg(test)]
mod tests {
	use super::*;

	fn date(unit: i32, year: i32, month: i32, week: i32) -> Date {
		Date {
			unit,
			year,
			month,
			week,
			..Date::default()
		}
	}

	#[test]
	fn founding_dates_compare() {
		// Years: a 0 stands for 1.
		assert!(date_before(
			&date(Date::years, 0, 0, 0),
			&date(Date::years, 2, 0, 0)
		));
		assert!(!date_before(
			&date(Date::years, 1, 0, 0),
			&date(Date::years, 0, 0, 0)
		));
		assert!(culture_date_after(
			&date(Date::years, 3, 0, 0),
			&date(Date::years, 0, 0, 0)
		));
		// Months: the same year takes the month; after accepts equal months.
		assert!(date_before(
			&date(Date::months, 5, 1, 0),
			&date(Date::months, 5, 2, 0)
		));
		assert!(!date_before(
			&date(Date::months, 5, 2, 0),
			&date(Date::months, 5, 2, 0)
		));
		assert!(culture_date_after(
			&date(Date::months, 5, 2, 0),
			&date(Date::months, 5, 2, 0)
		));
		assert!(!culture_date_after(
			&date(Date::months, 5, 1, 0),
			&date(Date::months, 5, 2, 0)
		));
		// The month's add of one wraps as the original's.
		assert!(date_before(
			&date(Date::months, 5, i32::MAX, 0),
			&date(Date::months, 5, 0, 0)
		));
		// Weeks: only the year counts before, the week after.
		assert!(date_before(
			&date(Date::weeks, 5, 0, 9),
			&date(Date::weeks, 5, 0, 1)
		));
		assert!(culture_date_after(
			&date(Date::weeks, 5, 0, 1),
			&date(Date::weeks, 5, 0, 1)
		));
		// Another unit: never.
		assert!(!date_before(&date(3, 1, 0, 0), &date(3, 2, 0, 0)));
		assert!(!culture_date_after(&date(3, 2, 0, 0), &date(3, 1, 0, 0)));
	}
}
