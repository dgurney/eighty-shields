//! The cultural advisor's screen (`crate::advisor_culture`), its words'
//! tests, and the founding dates' and cultures' comparisons that other
//! screens share.

use civ3_base::crt::strings::compare_ignoring_case;
use civ3_base::x86::ftol;
use civ3_engine::flc::SpriteRef;
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::regions::{Spot, UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_engine::ui::map::regions::{spot_add, spot_check};
use civ3_game::biq::building::{Building, civilopedia_kind};
use civ3_game::city::{City, CityRef};
use civ3_game::game::Game;
use civ3_game::game::GameDate;
use civ3_game::player::Culture;
use civ3_game::player::Leader;
use civ3_game::state::{GameState, scenario};

use crate::advisor_base::AdvisorChild;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_text::{
	city_at, draw_temp_at, draw_temp_centered, fit_by_font, fit_by_surface, font, font_text_width,
	set_font, style, style_black, temp, temp_append, temp_append_int, temp_clear,
};
use crate::advisors::advisor_base::{advisors, screen_player, set_class, sound};
use crate::advisors_form::AdvisorWindow;
use crate::city_form::CityManagementWindow;
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::button_input::draw_sprite;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::window::window_show;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{surface_height, surface_width};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::map_view::MiniMap;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;
use civ3_engine::pcx::{Buffer, BufferOwner};

mod source_literals {
	pub const STR_GCON_CULTURE: &[u8] = b"GCON_Culture";
	civ3_base::string!(pub STR_MOUSEOVERRIGHT = b"mouseoverright");
}
use source_literals::*;

/// The rows of cities and of buildings it shows.
const ROWS: u32 = 8;
const BUILDING_ROWS: u32 = 7;

/// The city cursor's place among the screen's cursors.
const CITY_CURSOR_INDEX: usize = 13;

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
	dispatch::redraw(cx, id);
}

fn in_box(x: i32, y: i32, left: i32, right: i32, top: i32, bottom: i32) -> bool {
	x >= left && x < right && y >= top && y < bottom
}

/// The meter's panel and the buildings' column, both over the Civilopedia's
/// page on culture.
fn over_culture_help(x: i32, y: i32) -> bool {
	in_box(x, y, 0x1ed, 0x29d, 0x63, 0xa4) || in_box(x, y, 0x175, 0x1b1, 0xf3, 0x2d6)
}

/// What the mouse is over: the region's id, none where it is over none.
fn region_id_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> Option<i32> {
	spot_check(&advisor(cx, id).regions, x, y).map(|hit| hit.id as i32)
}

fn set_city_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.gs.game.preferences & Game::CIVILOPEDIA_BOOK_CURSOR != 0
		&& advisor(cx, id).cursor_set == 0
	{
		let image = cx.ui.cursor_sprites[CITY_CURSOR_INDEX];
		let (hot_x, hot_y) = (
			cx.ui.cursor_hot_x[CITY_CURSOR_INDEX],
			cx.ui.cursor_hot_y[CITY_CURSOR_INDEX],
		);
		Window::set_cursor_image(cx, id, Some(image), hot_x, hot_y);
		advisor_mut(cx, id).cursor_set = 1;
	}
}

/// A column's header chosen: it sorts by it, or its order turns over if it
/// already does.
pub(crate) fn choose_column(cx: &mut UiCx<'_>, id: WindowId, column: i32) {
	let screen = advisor_mut(cx, id);
	if screen.column == column {
		let ascending = &mut screen.ascending[column as usize];
		*ascending = i32::from(*ascending == 0);
		return;
	}
	screen.column = column;
	sound(cx, 0x1a);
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
	match at.get(cx).jgl_buffer {
		Some(surface) => cx.es.jgl_state.surfaces[surface].clear_colour(),
		None => 0xff,
	}
}

/// The line object made ready to draw on the surface.
fn lines_init(cx: &mut UiCx<'_>, at: SurfaceAt) {
	let mut lines = std::mem::take(&mut cx.es.opengl_renderer);
	cx.with_surface(at, |calls, surface| {
		lines.set_draw_surface(civ3_engine::pcx::BufferOwner::es(calls), Some(surface));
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
pub fn culture_date_after(a: &GameDate, b: &GameDate) -> bool {
	let mine = if a.year == 0 { 1 } else { a.year };
	let theirs = if b.year == 0 { 1 } else { b.year };
	// In the same year the original accepts equality of the parts.
	let same_part = match a.unit {
		GameDate::YEARS => return mine > theirs,
		GameDate::MONTHS => a.month == b.month,
		GameDate::WEEKS => a.week == b.week,
		_ => return false,
	};
	mine > theirs || (mine == theirs && same_part)
}

/// (0x004fc4c0) Whether a founding date is before another's.
pub fn date_before(a: &GameDate, b: &GameDate) -> bool {
	let mine = if a.year == 0 { 1 } else { a.year };
	let theirs = if b.year == 0 { 1 } else { b.year };
	match a.unit {
		GameDate::YEARS => mine < theirs,
		// The original adds one before comparing, including signed wrap.
		GameDate::MONTHS => {
			mine < theirs || (mine == theirs && a.month.wrapping_add(1) < b.month.wrapping_add(1))
		}
		GameDate::WEEKS => mine == theirs,
		_ => false,
	}
}

/// A city's culture a turn, split by where it comes from.
#[derive(Clone, Copy, Debug, Default)]
pub struct CityCulturePoints {
	pub wonders: i32,
	/// The buildings' that are not wonders.
	pub buildings: i32,
	pub rest: i32,
}

/// A city's culture a turn split into its wonders', its other buildings'
/// and the rest, by the reckoning of the culture of player `culture`.
pub fn culture_city_points(gs: &mut GameState, culture: i32, city: CityRef) -> CityCulturePoints {
	let mut points = CityCulturePoints::default();
	for i in 0..gs.scenario.building_count {
		if !City::has_improvement(gs, city, i, false) {
			continue;
		}
		let obsolete = City::improvement_obsolete(gs, city, i);
		let wonder = scenario::building(gs, i).characteristics & Building::WONDER != 0;
		if obsolete && !wonder {
			continue;
		}
		let earned = Culture::adjusted_building_culture_value(gs, culture, i, city);
		if wonder {
			points.wonders += earned;
		} else {
			points.buildings += earned;
		}
	}
	points.rest = gs.cities[city].culture_income - points.wonders - points.buildings;
	points
}

impl CultureAdvisor {
	/// Its constructor: its advisor's base, its vtables, then its members:
	/// its buttons, its regions' table and its two scroll bars.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		AdvisorChild::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(CULTURE_ADVISOR_VTABLE),
			civ3_base::vtable!(CULTURE_ADVISOR_PART_VTABLE),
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
			FlatButton::construct(cx, button);
		}
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
			ui.windows.part_mut::<CultureAdvisor>(id).regions = Spot::new(graphics, calls);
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
			civ3_base::vtable!(CULTURE_ADVISOR_VTABLE),
			civ3_base::vtable!(CULTURE_ADVISOR_PART_VTABLE),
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
			let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
			ui.windows
				.part_mut::<CultureAdvisor>(id)
				.regions
				.destruct(graphics, calls);
		});
		for button in buttons.into_iter().rev() {
			FlatButton::destruct(cx, button);
		}
		AdvisorChild::destruct(cx, id);
	}

	/// The screen made (its slot 0x184): no word said, its labels empty, no
	/// cities, its sort by name, its rows' and buildings' boxes and regions,
	/// its close button, the map's frame and view, and its two scroll bars,
	/// closed.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let screen = advisor_mut(cx, id);
		screen.unused_tip_text.data_mut()[0] = 0;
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
		for label in &mut screen.labels {
			label.data_mut()[0] = 0;
		}
		screen.first_city = 0;
		screen.city_count = 0;
		screen.city_ids = [-1; 512];
		screen.ascending = [1; 7];
		screen.sorted_ascending = [1; 7];
		screen.ascending[0] = 0;
		screen.column = 1;
		screen.sorted_column = 1;
		screen.sorted_ascending[0] = 0;
		screen.ascending[1] = 0;
		screen.sorted_ascending[1] = 0;
		// The rows' boxes, each also a region of the mouse's, and the
		// buildings'.
		let mut y = 0x13a;
		for k in 0..ROWS {
			let screen = cx.ui.windows.part_mut::<CultureAdvisor>(id);
			screen.row_boxes[k as usize] = UiRect {
				left: 0x72,
				top: y,
				right: 0x29e,
				bottom: y + 0x2d,
			};
			spot_add(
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
		for k in 0..BUILDING_ROWS {
			let screen = cx.ui.windows.part_mut::<CultureAdvisor>(id);
			screen.building_boxes[k as usize] = UiRect {
				left: 0x2d4,
				top: y,
				right: 0x3f1,
				bottom: y + 0x37,
			};
			spot_add(
				cx.es,
				&mut screen.regions,
				(ROWS + k) as i32,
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
		FlatButton::create_button(cx, close, None, 0x17, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let sprites = cx.ui.advisor_close_sprites;
		cx.ui.windows.part_mut::<FlatButton>(close).images = sprites.map(Some);
		temp_clear(cx);
		let exit = game_label(cx, civ3_game::labels::EXIT_WORD);
		temp_append(cx, &exit);
		let tip = temp(cx);
		FlatButton::set_bubble_text(cx, close, Some(&tip));
		dispatch::hide(cx, close);
		// The advisors' map, which the advisors' form holds.
		let map = advisors(cx);
		let screen = advisor_mut(cx, id);
		// The map's frame (left, top, right, bottom, twice).
		screen.map_frame = [0x5e, 0x140, 0x5e, 0x2c7, 0x3d5, 0x140, 0x3d5, 0x2c7];
		screen.map = Some(map);
		let (rows_bar, buildings_bar) = (screen.rows_bar.id, screen.buildings_bar.id);
		scroll_bar_defaults_small(cx);
		ScrollBar::create(cx, rows_bar, 0x5e, 0x142, 0xa, 0x160, Some(id), 0, 0);
		ScrollBar::create(cx, buildings_bar, 0x3c5, 0x131, 0xa, 0x18d, Some(id), 1, 0);
		dispatch::hide(cx, rows_bar);
		dispatch::hide(cx, buildings_bar);
	}

	/// A button (slot 0xd4): its close button's passed on to the advisors'
	/// form; the City View's opens it on the city selected, unless the
	/// scenario keeps it shut.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		if button == 0x17 {
			if let Some(parent) = cx.ui.windows.window(id).parent {
				dispatch::on_button_clicked(cx, parent, 0);
			}
			return;
		}
		if button != 0 {
			return;
		}
		let selected = advisor(cx, id).selected_row;
		if selected < 0 || cx.gs.scenario.game_setup.is_scenario != 0 {
			return;
		}
		let city = city_at(cx, slot(cx, id, selected));
		dispatch::hide(cx, id);
		sound(cx, 7);
		let aerial_view = cx.ui.city_view.id;
		crate::aerial_view::CityView::goto_city(cx, aerial_view, city);
		let form = advisors(cx);
		window_show(cx, form, 0);
		window_show(cx, id, 0);
	}

	/// `void on_redraw()`, slot 0x58.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		CultureAdvisor::list_cities(cx, id);
		// The City View's button, where there is a city and the scenario
		// lets it.
		let view_button = advisor(cx, id).view_button.id;
		if slot(cx, id, 0) != -1 && cx.gs.scenario.game_setup.is_scenario == 0 {
			dispatch::show(cx, view_button, 0);
		} else {
			dispatch::hide(cx, view_button);
		}
		lines_init(cx, surface);
		let colour = clear_colour(cx, surface);
		GraphicWindow::fill(cx, id, colour);
		// The advisors' common background, but its leftmost part.
		let back = SurfaceAt::Form(advisors(cx));
		let height = surface_height(cx, back);
		let width = surface_width(cx, back);
		cx.with_surfaces(back, surface, |calls, back, surface| {
			back.copy_same_area(
				BufferOwner::es(calls),
				Some(surface),
				0x42,
				0,
				width.wrapping_sub(0x42),
				height,
			)
		});
		CultureAdvisor::sort(cx, id);
		let selected = advisor(cx, id).selected_row;
		let cross = if selected >= 0
			&& let Some(city) = city_at(cx, slot(cx, id, selected))
		{
			let city_data = &cx.gs.cities[city];
			Some((i32::from(city_data.x), i32::from(city_data.y)))
		} else {
			None
		};
		CultureAdvisor::draw_map(cx, id, true, cross);
		// The selection kept among the rows shown, and its arrow.
		let screen = advisor_mut(cx, id);
		let top = screen.first_city;
		let mut row = screen.selected_row - top;
		if row < 0 {
			row = 0;
			screen.selected_row = top;
		} else if row >= ROWS as i32 {
			row = ROWS as i32 - 1;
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
		AdvisorChild::on_redraw(cx, id);
	}

	pub fn draw_titles(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let label_at = |cx: &mut UiCx<'_>, index: usize, f, x, y| {
			temp_clear(cx);
			let text = label(cx, id, index);
			temp_append(cx, &text);
			draw_temp_at(cx, surface, f, x, y);
		};
		let title = font(cx, 0xe);
		set_font(cx, surface, title);
		style_black(cx, surface);
		label_at(cx, 20, font(cx, 0xe), 0x7c, 0x107);
		temp_clear(cx);
		let font_ref = font(cx, 0xc);
		let text = label(cx, id, 0);
		temp_append(cx, &text);
		draw_temp_at(cx, surface, font_ref, 0xed, 0x107);
		label_at(cx, 7, font_ref, 0x12d, 0x107);
		style(cx, surface, 0x800014d2);
		label_at(cx, 0, font_ref, 0x180, 0x100);
		let mut y = crate::advisor_text::baseline_height(cx, font_ref) + 0x107;
		label_at(cx, 1, font_ref, 0x180, y);
		y -= crate::advisor_text::baseline_height(cx, font_ref);
		style(cx, surface, 0x800041e0);
		label_at(cx, 3, font_ref, 0x1cb, y);
		style(cx, surface, 0x80007984);
		label_at(cx, 5, font_ref, 0x239, y);
		temp_clear(cx);
		let heading = font(cx, 0x18);
		set_font(cx, surface, heading);
		style_black(cx, surface);
		// The title, its letters spread out, over the background's strip of
		// it.
		temp_clear(cx);
		let text = label(cx, id, 25);
		temp_append(cx, &text);
		text_spread(cx.es.temp_str.data_mut(), 0x20, 2);
		let back = SurfaceAt::Form(advisors(cx));
		let width = surface_width(cx, back);
		cx.with_surfaces(back, surface, |calls, back, surface| {
			back.copy_same_area(BufferOwner::es(calls), Some(surface), 0, 0x15, width, 0x1a)
		});
		// Its rectangle, which the text's drawing gets a pointer to.
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		let text = temp(cx);
		Buffer::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
		// The date.
		temp_clear(cx);
		let text = label(cx, id, 27);
		temp_append(cx, &text);
		temp_append(cx, b" ");
		civ3_game::dates::append_current_date(&mut cx.rules());
		let f = font(cx, 0x10);
		draw_temp_at(cx, surface, f, 0x1ed, 0xc8);
		temp_clear(cx);
	}

	pub fn draw_cities(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let mut k = advisor(cx, id).first_city;
		let scrolled = k > 0;
		for row in 0..ROWS {
			if slot(cx, id, k) == -1 {
				break;
			}
			let place = advisor(cx, id).row_boxes[row as usize];
			style_black(cx, surface);
			if advisor(cx, id).hovered_row == row as i32 {
				style(cx, surface, 0x80005960);
			}
			if advisor(cx, id).selected_row == k {
				style(cx, surface, 0x800001d7);
			}
			let font_ref = font(cx, 0xe);
			// Each listed city is the player's, which the paint lists anew
			// before it draws.
			let Some(city) = city_at(cx, slot(cx, id, k)) else {
				break;
			};
			temp_clear(cx);
			let name = cx.gs.cities[city].name.view().to_vec();
			temp_append(cx, &name);
			fit_by_font(cx, font_ref, 0x64);
			let (x, y) = (place.left + 0xa, place.top);
			draw_temp_at(cx, surface, font_ref, x, y + 7);
			if let Some(meter) = advisor(cx, id).meter {
				draw_sprite(cx, meter, surface, x, y + 0x19);
			}
			// The bar: the player's culture in the city, against the next
			// power of the border factor.
			let city_data = &cx.gs.cities[city];
			let culture = city_data.culture[city_data.owner as usize];
			let factor = cx.gs.scenario.rules.border_factor;
			let mut next = factor as u32;
			if factor > 1 {
				while next as i32 <= culture {
					next = next.wrapping_mul(factor as u32);
				}
			}
			let fraction = (f64::from(culture) / f64::from(next as i32)) as f32;
			if let Some(phone) = cx.ui.phone.as_mut() {
				phone.advisors.culture.progress[row as usize] = fraction;
			}
			if culture > 0 {
				let rgb = 0x80006f0a;
				let width = ftol(f64::from(fraction) * 69.0) as u32;
				GraphicWindow::fill_rect(cx, id, x as u32, (y + 0x1a) as u32, width, 0xb, rgb);
			}
			CultureAdvisor::draw_row(cx, id, city, row as i32);
			k += 1;
		}
		let bar = advisor(cx, id).rows_bar.id;
		let screen = advisor(cx, id);
		if screen.city_count > k || scrolled {
			let count = screen.city_count;
			ScrollBar::set_range(cx, bar, 0, count - ROWS as i32);
			let screen = advisor_mut(cx, id);
			let (last, top) = (screen.city_count - ROWS as i32, screen.first_city);
			screen.previous_first_city = last;
			ScrollBar::set_position(cx, bar, top);
			if Window::shown(cx, bar) == 0 {
				dispatch::show(cx, bar, 0);
			}
		} else {
			dispatch::hide(cx, bar);
		}
	}

	pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, city: CityRef, row: i32) {
		let surface = SurfaceAt::Form(id);
		let y = row * 0x2d + 0x14b;
		let font_ref = font(cx, 0xc);
		let centered =
			|cx: &mut UiCx<'_>, x: i32| draw_temp_centered(cx, surface, font_ref, x, y, 0xa);
		temp_clear(cx);
		style_black(cx, surface);
		let city_data = &cx.gs.cities[city];
		let (culture, level, income) = (
			city_data.culture[city_data.owner as usize],
			city_data.culture_level,
			city_data.culture_income,
		);
		temp_append_int(cx, culture);
		draw_temp_centered(cx, surface, font_ref, 0xf2, y, 0x1e);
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
		temp_append(cx, &text);
		centered(cx, 0x1be);
		let player = screen_player(cx);
		let points = culture_city_points(cx.gs, player, city);
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.advisors.culture.points[row as usize] = [points.buildings, points.wonders];
		}
		temp_clear(cx);
		style(cx, surface, 0x800041e0);
		temp_append_int(cx, points.buildings);
		centered(cx, 0x1eb);
		temp_clear(cx);
		style_black(cx, surface);
		let text = label(cx, id, 4);
		temp_append(cx, &text);
		centered(cx, 0x21d);
		temp_clear(cx);
		style(cx, surface, 0x80007984);
		temp_append_int(cx, points.wonders);
		centered(cx, 0x24f);
		temp_clear(cx);
	}

	pub fn draw_total(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let f = font(cx, 0xc);
		style(cx, surface, 0x80000de5);
		temp_clear(cx);
		let text = label(cx, id, 22);
		temp_append(cx, &text);
		draw_temp_centered(cx, surface, f, 0x1ed, 0x74, 0xb0);
		temp_clear(cx);
		let total = font(cx, 0xe);
		let player = screen_player(cx);
		let culture = cx.gs.players[player as usize].culture.total;
		temp_append_int(cx, culture);
		draw_temp_centered(cx, surface, total, 0x1ed, 0x85, 0xb0);
		temp_clear(cx);
	}

	pub fn draw_buildings(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		advisor_mut(cx, id).building_count = 0;
		if let Some(phone) = cx.ui.phone.as_mut() {
			phone.advisors.culture.buildings.clear();
		}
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
		temp_append(cx, &name);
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
		Buffer::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
		advisor_mut(cx, id).shown_buildings = [-1; BUILDING_ROWS as usize];
		let font_ref = font(cx, 0xa);
		set_font(cx, surface, font_ref);
		let mut more = false;
		// A wonder (or great wonder) in one colour, others in another.
		let kind_colour = |cx: &mut UiCx<'_>, building_id: i32| {
			let flags = scenario::building(cx.gs, building_id).characteristics;
			let colour = if flags & 4 == 0 && flags & 8 == 0 {
				0x800041e0
			} else {
				0x80007984
			};
			style(cx, surface, colour);
		};
		for building_id in 0..cx.gs.scenario.building_count {
			if !City::has_improvement(cx.gs, city, building_id, false) {
				continue;
			}
			let obsolete = City::improvement_obsolete(cx.gs, city, building_id);
			let record = scenario::building(cx.gs, building_id);
			if obsolete && record.characteristics & 4 == 0 {
				continue;
			}
			if record.culture <= 0 {
				continue;
			}
			if let Some(phone) = cx.ui.phone.as_mut() {
				phone.advisors.culture.buildings.push(building_id);
			}
			let screen = advisor(cx, id);
			let row = screen.building_count - screen.first_building;
			if (0..BUILDING_ROWS as i32).contains(&row) {
				advisor_mut(cx, id).shown_buildings[row as usize] = building_id;
				let place = advisor(cx, id).building_boxes[row as usize];
				let (left, top) = (place.left + 0xa, place.top);
				let city_form = cx.ui.city_management.id;
				let icon =
					CityManagementWindow::sprite_for_improvement(cx, city_form, building_id, false);
				draw_sprite(cx, icon, surface, left, top);
				kind_colour(cx, building_id);
				let mut x = left + 0x37;
				let mut y = top + 5;
				temp_clear(cx);
				let name = scenario::building(cx.gs, building_id).name.view().to_vec();
				temp_append(cx, &name);
				temp_append(cx, b" ");
				let text = label(cx, id, 11);
				temp_append(cx, &text);
				temp_append(cx, b" ");
				let name = cx.gs.cities[city].name.view().to_vec();
				temp_append(cx, &name);
				fit_by_font(cx, font_ref, 0x8f);
				draw_temp_at(cx, surface, font_ref, x, y);
				temp_clear(cx);
				y += 0xf;
				style_black(cx, surface);
				let text = label(cx, id, 12);
				temp_append(cx, &text);
				temp_append(cx, b" ");
				// Its year, BC where it is below 0.
				let year = building_entry(cx.gs, city, building_id).year;
				temp_append_int(cx, year.wrapping_abs());
				temp_append(cx, b" ");
				let era = game_label(cx, if year < 0 { 0x4a8 } else { 0x4ac });
				temp_append(cx, &era);
				draw_temp_at(cx, surface, font_ref, x, y);
				temp_clear(cx);
				y += 0xf;
				let text = label(cx, id, 26);
				temp_append(cx, &text);
				draw_temp_at(cx, surface, font_ref, x, y);
				let text = temp(cx);
				x += font_text_width(cx, font_ref, &text);
				temp_clear(cx);
				temp_append(cx, b" ");
				kind_colour(cx, building_id);
				let culture = building_entry(cx.gs, city, building_id).culture;
				temp_append_int(cx, culture);
				draw_temp_at(cx, surface, font_ref, x, y);
				style_black(cx, surface);
			} else {
				more = true;
			}
			advisor_mut(cx, id).building_count += 1;
		}
		let bar = advisor(cx, id).buildings_bar.id;
		if more {
			let count = advisor(cx, id).building_count;
			ScrollBar::set_range(cx, bar, 0, count - BUILDING_ROWS as i32);
			let screen = advisor_mut(cx, id);
			let (last, top) = (
				screen.building_count - BUILDING_ROWS as i32,
				screen.first_building,
			);
			screen.previous_first_building = last;
			ScrollBar::set_position(cx, bar, top);
			if Window::shown(cx, bar) == 0 {
				dispatch::show(cx, bar, 0);
			}
		} else {
			dispatch::hide(cx, bar);
		}
	}

	/// The advisors' map in its box, centred along its shorter side, with a
	/// cross on the city at `cross` where there is one; its rectangle
	/// redrawn with `redraw`.
	pub fn draw_map(cx: &mut UiCx<'_>, id: WindowId, redraw: bool, cross: Option<(i32, i32)>) {
		let surface = SurfaceAt::Form(id);
		// The map, which the screen's making points at the advisors' map.
		let Some(map) = advisor(cx, id).map else {
			return;
		};
		let (mut left, mut top) = (0x50, 0x5a);
		// The map centred in its box along its shorter side.
		let view = MiniMap::of(cx.ui, map);
		let fit = view.aspect;
		if fit > 1 {
			top += (view.box_height - view.height) / 2;
		} else if fit < 1 {
			left += (view.box_width - view.width) / 2;
		}
		let (width, height) = (view.width, view.height);
		let drawn = view.drawn.0;
		let colour = clear_colour(cx, surface);
		GraphicWindow::fill_rect(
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
					BufferOwner::es(calls),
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
		if let Some((x, y)) = cross {
			// The city's place in the map's pixels.
			let view = MiniMap::of(cx.ui, map);
			let (view_width, view_height) = (view.width, view.height);
			let (at_x, at_y) =
				civ3_game::map::map::minimap_place(cx.gs, x, y, view_width, view_height)
					.unwrap_or((0, 0));
			let lines = &mut cx.es.opengl_renderer;
			lines.set_line_alpha(0xc0);
			lines.set_line_width(1);
			lines.set_line_color(0x800003ff);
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
			GraphicWindow::redraw_rect(cx, id, Some(&mut rect));
		}
	}

	/// A left release (slot 0x74): the word box's, a header's sort, and a
	/// row's city selected.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		AdvisorChild::word_box_click(cx, id, x, y);
		let shift = civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT);
		CultureAdvisor::header_click(cx, id, x, y, shift);
		if let Some(region) = region_id_at(cx, id, x, y)
			&& region < ROWS as i32
		{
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

	/// `void on_right_click(uint32_t, uint32_t)`: the Civilopedia's page on
	/// culture over the meter's panel and the buildings' column; a city's
	/// row to the domestic advisor, if the screen shown closes; a building's
	/// row to its page.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		let (x, y) = (x as i32, y as i32);
		let pedia = cx.ui.civilopedia.id;
		if over_culture_help(x, y) {
			Civilopedia::view_entry_by_key(cx, pedia, STR_GCON_CULTURE, true);
			return;
		}
		let Some(region) = region_id_at(cx, id, x, y) else {
			return;
		};
		if region < ROWS as i32 {
			// A city: to the domestic advisor, if the one shown closes.
			let form = advisors(cx);
			if slot(cx, id, region) == -1 || cx.ui.windows.part::<AdvisorWindow>(form).current == 0
			{
				return;
			}
			if !AdvisorWindow::can_close_shown(cx, form) {
				return;
			}
			cx.ui.windows.part_mut::<AdvisorWindow>(form).current = 0;
			if Window::shown(cx, form) == 0 {
				return;
			}
			dispatch::redraw(cx, form);
			AdvisorWindow::refresh_shown(cx, form);
			return;
		}
		let n = region - ROWS as i32;
		if n >= BUILDING_ROWS as i32 {
			return;
		}
		let building = advisor(cx, id).shown_buildings[n as usize];
		if building == -1 {
			return;
		}
		let kind = civilopedia_kind(cx.gs, building as u32);
		let link = Civilopedia::entry_index(cx.ui, pedia, building, kind as i32);
		Civilopedia::view_entry(cx, pedia, link, true);
	}

	/// `uint8_t on_advisor_hide()`: where it keeps no art, its pictures deleted.
	pub fn on_advisor_hide(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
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

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		let (x, y) = (x as i32, y as i32);
		AdvisorChild::word_box_move(cx, x, y);
		let hovered = if over_culture_help(x, y) {
			set_city_cursor(cx, id);
			8
		} else {
			let region = region_id_at(cx, id, x, y);
			let away = advisor(cx, id).advisor.mouse_away;
			if let Some(region) = region
				&& region >= ROWS as i32
				&& advisor(cx, id).shown_buildings[(region - ROWS as i32) as usize] != -1
			{
				set_city_cursor(cx, id);
				if region != advisor(cx, id).advisor.mouse_away {}
			} else if advisor(cx, id).cursor_set != 0 {
				Window::set_cursor(cx, id, Window::ARROW_CURSOR);
				advisor_mut(cx, id).cursor_set = 0;
			}
			region.unwrap_or(if away != 0 { -1 } else { 0 })
		};
		advisor_mut(cx, id).advisor.mouse_away = hovered;
		let mut over_row = false;
		for row in 0..ROWS as i32 {
			let place = advisor(cx, id).row_boxes[row as usize];
			if x < place.left || x > place.right || y > place.bottom || y < place.top {
				continue;
			}
			let sounded = advisor(cx, id).sounded_row;
			advisor_mut(cx, id).hovered_row = row;
			over_row = true;
			if row == sounded {
				continue;
			}
			advisor_mut(cx, id).sounded_row = row;
			if slot(cx, id, row) != -1 {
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
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32) {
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
		let Some(region) = region_id_at(cx, id, x, y).filter(|&region| region < ROWS as i32) else {
			return;
		};
		let k = advisor(cx, id).first_city + region;
		if city_at(cx, slot(cx, id, k)).is_none() {
			return;
		}
		dispatch::hide(cx, id);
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
			screen.city_ids[screen.city_count as usize] = k;
			screen.city_count += 1;
		}
		let screen = advisor_mut(cx, id);
		let count = screen.city_count;
		if screen.first_city != 0 {
			if count < ROWS as i32 {
				screen.first_city = 0;
			}
			if screen.first_city + ROWS as i32 > count {
				screen.first_city = count - ROWS as i32;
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
			return choose_column(cx, id, i32::from(!shift));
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
		let column = screen.column;
		let ascending = screen.ascending[column as usize] == 1;
		screen.sorted_column = column;
		screen.sorted_ascending[column as usize] = screen.ascending[column as usize];
		let count = screen.city_count;
		let mut order = [0i16; 0x200];
		// Selection by the column; `chosen` stays the last where no city's
		// value reaches the bound, and starts at 0 where none does at all.
		let mut chosen = 0;
		for out in 0..count {
			let mut best = if ascending { -99999999 } else { 99999999 };
			let mut best_id = None;
			for k in 0..count {
				let city_id = slot(cx, id, k);
				if city_id == -1 {
					continue;
				}
				let Some(city) = city_at(cx, city_id) else {
					continue;
				};
				let this_id = cx.gs.cities[city].id;
				if column == 0 || column == 1 {
					let take = match best_id {
						None => true,
						Some(best_id) => {
							let best_city = city_at(cx, best_id).expect("the best city is listed");
							let (a, b) = (&cx.gs.cities[city], &cx.gs.cities[best_city]);
							if column == 0 {
								let after = if ascending {
									date_before(&a.founded, &b.founded)
								} else {
									culture_date_after(&a.founded, &b.founded)
								};
								!after
							} else {
								let compared = compare_ignoring_case(a.name.view(), b.name.view());
								if ascending {
									compared >= 0
								} else {
									compared <= 0
								}
							}
						}
					};
					if take {
						best_id = Some(this_id);
						chosen = k;
					}
					continue;
				}
				let value = match column {
					2 => {
						let city_data = &cx.gs.cities[city];
						city_data.culture[city_data.owner as usize]
					}
					3 => cx.gs.cities[city].culture_level,
					4 => cx.gs.cities[city].culture_income,
					5 | 6 => {
						let player = screen_player(cx);
						let points = culture_city_points(cx.gs, player, city);
						if column == 5 {
							points.buildings
						} else {
							points.wonders
						}
					}
					_ => continue,
				};
				let better = if ascending {
					value >= best
				} else {
					value <= best
				};
				if better {
					best = value;
					best_id = Some(this_id);
					chosen = k;
				}
			}
			order[out as usize] = best_id.unwrap_or(-1) as i16;
			advisor_mut(cx, id).city_ids[chosen as usize] = -1;
		}
		let screen = advisor_mut(cx, id);
		for (slot, &city_id) in screen.city_ids.iter_mut().zip(&order[..count as usize]) {
			*slot = i32::from(city_id);
		}
	}

	/// CULTURALADVICEOPINION's civilization (0x004fb330): one in the game
	/// that the screen player has met, its formal name, how its culture
	/// compares with the player's (culture_compare_text) and its adjective.
	/// Whether there is one.
	pub fn opinion_advice(cx: &mut UiCx<'_>) -> bool {
		let met: Vec<u32> = (1..=32).filter(|&p| met_in_game(cx, p)).collect();
		if met.is_empty() {
			return false;
		}
		let p = met[pick(cx, met.len() as u32) as usize];
		// The 32nd is past the players, where the original reads on into
		// what follows them; it names no civilization here.
		if p == 32 {
			return true;
		}
		let name = Leader::civ_formal_name(&mut cx.rules(), p as i32);
		param_text(cx, 0, &name);
		let me = screen_player(cx);
		let mine = cx.gs.players[me as usize].culture.total;
		let theirs = cx.gs.players[p as usize].culture.total;
		let text = culture_compare_text(cx, mine, theirs);
		param_text(cx, 1, &text);
		let adjective = Leader::civ_adjective(cx.gs, p as i32);
		param_text(cx, 2, &adjective);
		true
	}

	/// CULTURALADVICEWONDER's wonder (0x004fb4a0): one a city of the screen
	/// player's can build. Whether there is one.
	pub fn wonder_advice(cx: &mut UiCx<'_>) -> bool {
		building_advice(cx, |r| r.characteristics & Building::WONDER != 0)
	}

	/// CULTURALADVICEIMPROVEMENT's improvement (0x004fb660): one a city of
	/// the screen player's can build that is neither a wonder nor a small
	/// wonder, has none of the flags' bit 0 and gives culture. Whether there
	/// is one.
	pub fn improvement_advice(cx: &mut UiCx<'_>) -> bool {
		building_advice(cx, |r| {
			let kinds = r.characteristics;
			kinds & Building::WONDER == 0
				&& kinds & Building::SMALL_WONDER == 0
				&& r.flags & 1 == 0
				&& r.culture > 0
		})
	}

	/// `int32_t advisor_type()`: the cultural advisor, 4.
	pub fn advisor_type() -> i32 {
		4
	}

	/// `uint32_t frame_extent()`, slot 0x174.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(advisor(cx, id).keeps_art)
	}

	/// `void delete_instance(uint32_t)`, slot 0x0.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		CultureAdvisor::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		CultureAdvisor::delete_instance(cx, id, free);
	}

	/// The row of `city` among the listed cities selected.
	pub fn select_city(cx: &mut UiCx<'_>, id: WindowId, city: CityRef) {
		let city_id = cx.gs.cities[city].id;
		let screen = advisor_mut(cx, id);
		let mut listed = screen.city_ids.iter().take(screen.city_count as usize);
		if let Some(row) = listed.rposition(|&listed| listed == city_id) {
			screen.selected_row = row as i32;
		}
	}
}

/// A city's entry of a building; a city's entries cover every building of
/// the scenario.
pub(crate) fn building_entry(
	gs: &GameState,
	city: CityRef,
	building_id: i32,
) -> civ3_game::city::BuildingEntry {
	gs.cities[city]
		.buildings
		.entries
		.as_ref()
		.and_then(|entries| entries.get(building_id as u32 as usize))
		.copied()
		.unwrap_or_default()
}

/// The text of how a culture compares with another's (0x004f8dc0): the
/// CULT record culture::opinion picks, and advice_value 0 where the first is
/// over four thirds of the second (0x004f8dd4), else 2 where it is over
/// three quarters of it (0x004f8dee), else left. Its `this` is unread.
pub fn culture_compare_text(cx: &mut UiCx<'_>, mine: i32, theirs: i32) -> Vec<u8> {
	let form = advisors(cx);
	let value = &mut cx.ui.windows.part_mut::<AdvisorWindow>(form).mood;
	// The products wrap, as the original's lea and shl do.
	if theirs * 4 < mine * 3 {
		*value = 0;
	} else if mine * 4 - theirs * 3 != 0 && theirs * 3 <= mine * 4 {
		*value = 2;
	}
	// The call at 0x004f8dfe keeps the receiver and two saved registers.
	let k = civ3_game::city::city_culture::opinion(cx.gs, mine, theirs);
	scenario::record(cx.gs.scenario.cultures.as_deref(), k)
		.name
		.view()
		.to_vec()
}

// The cultural advisor's words' parameters (AdvisorAi::parse_cultural_message);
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

/// Players 1 to 32 as the original's loop walks them: its 32 is past the
/// last. Its id is what the original reads after the players, the 32nd
/// record's 0x1c at 0x00a94b34: bytes 0x14 to 0x17 of saved_search_folder
/// (0x00a94b20). Its contact is the first of the screen player's treaties,
/// which follow its contacts.
fn met_in_game(cx: &UiCx<'_>, player_slot: u32) -> bool {
	let me = screen_player(cx);
	if player_slot as i32 == me {
		return false;
	}
	let id = if player_slot < 32 {
		cx.gs.players[player_slot as usize].id
	} else {
		let folder = cx.gs.saved_search_folder.data();
		i32::from_le_bytes([folder[0x14], folder[0x15], folder[0x16], folder[0x17]])
	};
	if cx.gs.game.active_players & civ3_base::x86::bit(id) == 0 {
		return false;
	}
	let mine = &cx.gs.players[me as usize];
	let contact = if player_slot < 32 {
		mine.contact[player_slot as usize]
	} else {
		mine.treaties[(player_slot - 32) as usize]
	};
	contact & Leader::HAS_CONTACT != 0
}

/// The buildings a city of the screen player's can build (its query with
/// argument 1) that `want` takes, by building and then city slot; `on` is called
/// with each's index. Whether `on` stopped.
fn each_buildable(
	cx: &mut UiCx<'_>,
	want: &impl Fn(&Building) -> bool,
	on: &mut impl FnMut(&mut UiCx<'_>, i32) -> bool,
) -> bool {
	for building_id in 0..cx.gs.scenario.building_count {
		for k in 0..=cx.gs.city_list.last {
			let Some(city) = cx.gs.city_list.object(k) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != screen_player(cx) {
				continue;
			}
			if !City::can_build_improvement(cx.gs, city, building_id, true) {
				continue;
			}
			if want(scenario::building(cx.gs, building_id)) && on(cx, building_id) {
				return true;
			}
		}
	}
	false
}

/// A building's name, copied into the game's temporary text as the
/// parameter (its strcat onto an emptied temp_str).
fn building_param(cx: &mut UiCx<'_>, building_id: i32) {
	let name = scenario::building(cx.gs, building_id).name.view().to_vec();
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

	fn date(unit: i32, year: i32, month: i32, week: i32) -> GameDate {
		GameDate {
			unit,
			year,
			month,
			week,
			..GameDate::default()
		}
	}

	#[test]
	fn founding_dates_compare() {
		// Years: a 0 stands for 1.
		assert!(date_before(
			&date(GameDate::YEARS, 0, 0, 0),
			&date(GameDate::YEARS, 2, 0, 0)
		));
		assert!(!date_before(
			&date(GameDate::YEARS, 1, 0, 0),
			&date(GameDate::YEARS, 0, 0, 0)
		));
		assert!(culture_date_after(
			&date(GameDate::YEARS, 3, 0, 0),
			&date(GameDate::YEARS, 0, 0, 0)
		));
		// Months: the same year takes the month; after accepts equal months.
		assert!(date_before(
			&date(GameDate::MONTHS, 5, 1, 0),
			&date(GameDate::MONTHS, 5, 2, 0)
		));
		assert!(!date_before(
			&date(GameDate::MONTHS, 5, 2, 0),
			&date(GameDate::MONTHS, 5, 2, 0)
		));
		assert!(culture_date_after(
			&date(GameDate::MONTHS, 5, 2, 0),
			&date(GameDate::MONTHS, 5, 2, 0)
		));
		assert!(!culture_date_after(
			&date(GameDate::MONTHS, 5, 1, 0),
			&date(GameDate::MONTHS, 5, 2, 0)
		));
		// The month's add of one wraps as the original's.
		assert!(date_before(
			&date(GameDate::MONTHS, 5, i32::MAX, 0),
			&date(GameDate::MONTHS, 5, 0, 0)
		));
		// Weeks: only the year counts before, the week after.
		assert!(date_before(
			&date(GameDate::WEEKS, 5, 0, 9),
			&date(GameDate::WEEKS, 5, 0, 1)
		));
		assert!(culture_date_after(
			&date(GameDate::WEEKS, 5, 0, 1),
			&date(GameDate::WEEKS, 5, 0, 1)
		));
		// Another unit: never.
		assert!(!date_before(&date(3, 1, 0, 0), &date(3, 2, 0, 0)));
		assert!(!culture_date_after(&date(3, 2, 0, 0), &date(3, 1, 0, 0)));
	}
}
