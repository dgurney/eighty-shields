//! The domestic advisor's screen (`crate::advisor_domestic`): its list of
//! the screen player's cities, its income and costs, its science and
//! luxury sliders, its government's and mobilization's buttons, its words'
//! tests, and the players' incomes and costs it shows.

use civ3_base::FixedString;
use civ3_base::x86::bit;
use civ3_engine::drawing::{DrawingFont, DrawingFontRef};
use civ3_engine::feedback::{feedback_on, feedback_play, feedback_stop};
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::graphics::snippets::text_param_string;
use civ3_engine::pcx::{Surface, SurfaceOwner};
use civ3_engine::regions::{RegionMap, UiRect, WindowId};
use civ3_engine::text::text_helpers::text_spread;
use civ3_engine::ui::map::regions::{region_map_add, region_map_at};
use civ3_game::biq::building::Building;
use civ3_game::city::{CitizenRef, City, CityOrder, CityRef};
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Player;
use civ3_game::player::player_economy::unit_support;
use civ3_game::player::player_names::leader_title;
use civ3_game::state::{GameState, scenario};

use crate::advisor_base::Advisor;
use crate::advisor_culture::CultureAdvisor;
use crate::advisor_domestic::DomesticAdvisor;
use crate::advisor_text::{
	city_at, draw_temp_at, draw_temp_centered, fit_by_surface, fit_cutting, fit_temp_cutting, font,
	set_font, style, style_black, temp, temp_append, temp_append_at, temp_append_int, temp_clear,
};
use crate::advisors::AdvisorWords;
use crate::advisors::advisor_base::{advisors, screen_player, set_class, sound};
use crate::advisors::advisor_culture::{culture_date_after, date_before};
use crate::advisors_form::AdvisorsForm;
use crate::city::city_citizens::{citizen_set_tip, city_citizen_menu, city_cycle_specialist_type};
use crate::city::city_draw::{city_citizen_at, city_draw_citizens};
use crate::city_form::CityForm;
use crate::civilopedia::Civilopedia;
use crate::controls::Button;
use crate::controls::button_input::draw_sprite;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_refresh;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{jgl_surface_of, surface_width};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::main_screen::MainScreen;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

mod source_literals {
	pub const STR_GCON_GOVERNMENTS: &[u8] = b"GCON_Governments";
	pub const STR_GCON_MOBILIZATION: &[u8] = b"GCON_Mobilization";
	pub const STR_GCON_COMMERCE: &[u8] = b"GCON_Commerce";
	pub const STR_GCON_FOOD: &[u8] = b"GCON_Food";
	pub const STR_GCON_HAPPY_FACES: &[u8] = b"GCON_Happy_Faces";
	pub const STR_GCON_MAINTENANCE: &[u8] = b"GCON_Maintenance";
	pub const STR_GCON_RESEARCH: &[u8] = b"GCON_Research";
	pub const STR_GCON_SHIELDS: &[u8] = b"GCON_Shields";
	pub const STR_MOUSEOVERLEFTRIGHT: &[u8] = b"mouseoverleft/right";
	civ3_base::string!(pub STR_MOUSEOVERRIGHT = b"mouseoverright");
	civ3_base::string!(pub STR_MOUSESCROLL = b"mousescroll");
}

use civ3_base::literals::source::{STR_GCON_TREASURY, STR_MOUSEOVERLEFT, STR_NONE};
use source_literals::*;

/// The window's slots: its rows.
const ROWS: u32 = 9;

/// The cursor of a city among the screen's cursors (city_cursor_index).
const CITY_CURSOR_INDEX: usize = 13;

/// The labels' line of the word "Exit".
const EXIT_WORD: u32 = civ3_game::labels::EXIT_WORD;

fn advisor<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a DomesticAdvisor {
	cx.ui.windows.part::<DomesticAdvisor>(id)
}

fn advisor_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut DomesticAdvisor {
	cx.ui.windows.part_mut::<DomesticAdvisor>(id)
}

fn label(cx: &UiCx<'_>, id: WindowId, k: u32) -> Vec<u8> {
	advisor(cx, id).labels[k as usize].view().to_vec()
}

fn clear_dragging(cx: &mut UiCx<'_>, id: WindowId) {
	advisor_mut(cx, id).dragging = [0; 2];
}

fn clear_tips(cx: &mut UiCx<'_>, id: WindowId) {
	advisor_mut(cx, id).tips_shown = [0; 8];
}

const fn rect(left: i32, top: i32, right: i32, bottom: i32) -> UiRect {
	UiRect {
		left,
		top,
		right,
		bottom,
	}
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::refresh(cx, id);
}

/// The id the list holds at `k`. A place outside the list is no city: the
/// list's top goes below 0 where it is cut to fewer cities than its rows,
/// and the row under the mouse is -1 past its cities, where the original
/// reads the words before the list (its regions' table).
fn listed(cx: &UiCx<'_>, id: WindowId, k: i32) -> Option<i16> {
	advisor(cx, id).city_ids.get(k as u32 as usize).copied()
}

/// The id a row holds, the list's top counted in.
fn row_id(cx: &UiCx<'_>, id: WindowId, row: i32) -> i32 {
	let first = i32::from(advisor(cx, id).first_city);
	listed(cx, id, first + row).map_or(-1, i32::from)
}

fn in_box(r#box: &UiRect, x: i32, y: i32) -> bool {
	x >= r#box.left && x <= r#box.right && y <= r#box.bottom && y >= r#box.top
}

/// What the mouse is over: the region's id, none where it is over none.
fn region_id_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> Option<i32> {
	let mut region = 0u32;
	let mut detail = 0u32;
	let found = region_map_at(&advisor(cx, id).regions, x, y, &mut region, &mut detail);
	(found != -1).then_some(region as i32)
}

fn may_mobilize(cx: &UiCx<'_>) -> bool {
	Player::knows_tech_with_flags(cx.gs, screen_player(cx), 0x20)
}

/// The citizen a city's list holds at `index`, or none.
fn citizen_at(cx: &UiCx<'_>, city: CityRef, index: i32) -> Option<CitizenRef> {
	let list = &cx.gs.cities[city].citizens;
	let slots = list.slots.as_ref()?;
	if index > list.last {
		return None;
	}
	slots.get(index as u32 as usize).and_then(|slot| slot.item)
}

fn sound_if_on(cx: &UiCx<'_>, name: &[u8]) {
	if feedback_on(cx.es) != 0 {
		feedback_play(name);
	}
}

fn stop_if_on(cx: &UiCx<'_>) {
	if feedback_on(cx.es) != 0 {
		feedback_stop(STR_MOUSESCROLL.get());
	}
}

/// A column's header chosen: it sorts by it, or its order turns over if
/// it already does.
fn choose_column(cx: &mut UiCx<'_>, id: WindowId, column: i32) {
	let advisor = advisor_mut(cx, id);
	if advisor.column == column {
		let ascending = &mut advisor.ascending[column as usize];
		*ascending = i32::from(*ascending == 0);
	} else {
		advisor.column = column;
		sound(cx, 0x1a);
	}
	refresh(cx, id);
}

/// A slider's rate at a place on its track, by the pixels a step takes.
fn rate_at(x: i32, pixels: i32) -> i32 {
	let rate = (x - 0x23b) / pixels;
	rate.clamp(0, 10)
}

/// The government's or mobilization's button pressed: its picture, its
/// name and what it does.
fn press_button(cx: &mut UiCx<'_>, id: WindowId, r#box: UiRect, text: Option<Vec<u8>>) {
	let (left, top) = (r#box.left, r#box.top);
	if let Some(art) = advisor(cx, id).button_art[2] {
		draw_sprite(cx, art, SurfaceAt::Form(id), left, top);
	}
	temp_clear(cx);
	if let Some(text) = text {
		temp_append_at(cx, &text);
	}
	let f = font(cx, 0xc);
	draw_temp_at(cx, SurfaceAt::Form(id), f, left + 7, top + 8);
}

fn set_city_cursor(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.gs.game.preferences & 0x80000 != 0 && advisor(cx, id).cursor_set == 0 {
		let (image, x, y) = (
			cx.ui.cursor_sprites[CITY_CURSOR_INDEX],
			cx.ui.cursor_hot_x[CITY_CURSOR_INDEX],
			cx.ui.cursor_hot_y[CITY_CURSOR_INDEX],
		);
		Window::set_cursor_image(cx, id, Some(image), x, y);
		advisor_mut(cx, id).cursor_set = 1;
	}
}

/// Over the left of a button's box, where its help is.
fn over_left_of(r#box: &UiRect, x: i32, y: i32) -> bool {
	let (left, top) = (r#box.left, r#box.top);
	x > left - 0x5a && x < left - 0xa && y > top && y < top + 0x16
}

/// The mouse left the row it was on: its word said anew.
fn say_again(cx: &mut UiCx<'_>, id: WindowId) {
	let now = civ3_core::timer::milliseconds();
	let base = cx.ui.windows.part_mut::<Advisor>(id);
	base.said_at = now;
	base.fading = 0;
	AdvisorWords::advice(cx, 0);
}

fn hover_refresh(cx: &mut UiCx<'_>, id: WindowId) {
	let hovered = advisor(cx, id).hovered_row;
	if listed(cx, id, hovered).is_some_and(|city| city != 0) {
		sound(cx, 0xf);
	}
	refresh(cx, id);
	window_refresh(cx, id);
	let advisor = advisor_mut(cx, id);
	advisor.sounded_row = advisor.hovered_row;
}

/// The tip's rectangle at a place, its citizen's or a column's.
fn tip_rect(cx: &mut UiCx<'_>, id: WindowId, left: i32, top: i32) -> UiRect {
	let tip_box = rect(left, top, left + 0x14, top + 0xa);
	advisor_mut(cx, id).tip_box = tip_box;
	tip_box
}

/// `tip_box` made the window's (Window::invalidate translates it in place)
/// and shown as the tip of `text`.
fn show_tip_box(cx: &mut UiCx<'_>, id: WindowId, mut rect: UiRect, text: &[u8]) {
	Window::invalidate(cx, id, &mut rect);
	advisor_mut(cx, id).tip_box = rect;
	Window::show_tip(cx, id, Some(text), Some(&rect));
}

/// Domestic icon `k` (domestic_icons, the city screen's icons from its
/// second).
fn domestic_icon(cx: &UiCx<'_>, k: usize) -> SpriteRef {
	cx.ui.windows.part::<CityForm>(cx.ui.city_form.id).icons[k + 1].0
}

/// The window surface's colour of a clear, 0xff without its jgl surface.
fn clear_colour(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
	match jgl_surface_of(cx, SurfaceAt::Form(id)) {
		Some(own) => cx.es.jgl_state.surfaces[own].get_clear_colour(),
		None => 0xff,
	}
}

/// The advisors' background's width, 0 without its jgl surface.
fn background_width(cx: &mut UiCx<'_>) -> u32 {
	let back = SurfaceAt::Form(advisors(cx));
	surface_width(cx, back)
}

/// Unit icon `index` (`the_unit_icons()[index]`): none past the icons that
/// Art\units\units_32.pcx holds (or without them), where an edited
/// PediaIcons.txt's number has the original read past its array.
fn unit_icon(cx: &UiCx<'_>, index: i32) -> Option<SpriteRef> {
	cx.ui
		.unit_icons
		.as_ref()
		.and_then(|icons| icons.get(index as u32 as usize))
		.copied()
}

impl DomesticAdvisor {
	/// Its constructor, its members': the advisors' base, its vtables, two
	/// fonts (0x3eb8 and 0x3ed8), its regions' table (0x4020), a sprite
	/// (0x4570), its scroll bar (0x45a8) and five buttons.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Advisor::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(DOMESTIC_ADVISOR_VTABLE),
			civ3_base::vtable!(DOMESTIC_ADVISOR_PART_VTABLE),
		);
		for font in advisor(cx, id).fonts {
			cx.es.fonts[font.0] = DrawingFont::new();
		}
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows.part_mut::<DomesticAdvisor>(id).regions = RegionMap::new(graphics, calls);
		});
		let panel = advisor(cx, id).panel_sprite.0;
		cx.es.sprites[panel] = Sprite::new();
		let bar = advisor(cx, id).scroll_bar.id;
		ScrollBar::construct(cx, bar);
		let buttons: Vec<WindowId> = {
			let a = advisor(cx, id);
			a.arrows
				.iter()
				.map(|b| b.id)
				.chain([a.close_button.id])
				.collect()
		};
		for button in buttons {
			Button::construct(cx, button);
		}
	}

	/// Its destructor, its members' in reverse, then its base's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(DOMESTIC_ADVISOR_VTABLE),
			civ3_base::vtable!(DOMESTIC_ADVISOR_PART_VTABLE),
		);
		let buttons: Vec<WindowId> = {
			let a = advisor(cx, id);
			a.arrows
				.iter()
				.map(|b| b.id)
				.chain([a.close_button.id])
				.collect()
		};
		for button in buttons.into_iter().rev() {
			Button::destruct(cx, button);
		}
		let bar = advisor(cx, id).scroll_bar.id;
		ScrollBar::destruct(cx, bar);
		let panel = advisor(cx, id).panel_sprite.0;
		let mut sprite = std::mem::take(&mut cx.es.sprites[panel]);
		sprite.destruct(cx.es);
		cx.es.sprites[panel] = sprite;
		let graphics = cx.es.window_graphics();
		cx.engine(|calls, ui| {
			ui.windows
				.part_mut::<DomesticAdvisor>(id)
				.regions
				.destruct(graphics, calls);
		});
		for font in advisor(cx, id).fonts.into_iter().rev() {
			DrawingFont::destruct(cx.es, font.0);
		}
		Advisor::destruct(cx, id);
	}

	/// The screen made: no word said, its labels empty, its list empty,
	/// its rows' boxes (each also a region of the mouse's) and its
	/// orders', the sort by name, its buttons' and sliders' boxes, its
	/// scroll bar, and its buttons arranged.
	pub fn init(cx: &mut UiCx<'_>, id: WindowId) {
		let font = cx.ui.fonts[3];
		{
			let advisor = advisor_mut(cx, id);
			advisor.unknown_3f10 = 0;
			advisor.advisor.said_at = 0;
			advisor.advisor.faded_at = 0;
			advisor.advisor.fade = 0;
			advisor.advisor.fading = 0;
			advisor.keeps_art = 0;
			advisor.cursor_set = 0;
			advisor.hovered_column = 8;
			advisor.hovered_order = -1;
			for label in &mut advisor.labels {
				label.data_mut()[0] = 0;
			}
			advisor.first_city = 0;
			advisor.city_count = 0;
			advisor.city_ids = [-1; 512];
			advisor.row_font = font;
		}
		let mut y = 0x131;
		for k in 0..ROWS {
			{
				let advisor = advisor_mut(cx, id);
				advisor.row_boxes[k as usize] = rect(0x60, y, 0xf1, y + 0x25);
				advisor.order_boxes[k as usize] = rect(0x258, y, 0x366, y + 0x25);
			}
			let es = &mut *cx.es;
			let regions = &mut cx.ui.windows.part_mut::<DomesticAdvisor>(id).regions;
			region_map_add(es, regions, k as i32, 0, 0x60, y, 0x91, 0x25, None);
			y += 0x2d;
		}
		clear_tips(cx, id);
		{
			let advisor = advisor_mut(cx, id);
			advisor.ascending = [1; 15];
			advisor.sorted_ascending = [1; 15];
			advisor.sorted_ascending[0] = 0;
			advisor.column = 9;
			advisor.sorted_column = 9;
			advisor.ascending[0] = 0;
			advisor.ascending[9] = 0;
			advisor.sorted_ascending[9] = 0;
			advisor.government_box = rect(0x28a, 0xb7, 0x31c, 0xd1);
			advisor.mobilize_box = rect(0x28a, 0xd1, 0x352, 0xe7);
			advisor.panel_highlighted = [0; 2];
			advisor.hovered_panel = 0;
			advisor.plus_art = None;
			advisor.minus_art = None;
			advisor.button_art = [None; 3];
			advisor.tip_row = -1;
		}
		clear_dragging(cx, id);
		{
			let advisor = advisor_mut(cx, id);
			advisor.tip_citizen = -1;
			// The sliders' arrows' boxes and their tracks.
			advisor.arrow_boxes = [
				rect(0x2df, 0x6f, 0x2eb, 0x7b),
				rect(0x233, 0x72, 0x23f, 0x78),
				rect(0x2df, 0x7e, 0x2eb, 0x8a),
				rect(0x233, 0x81, 0x23f, 0x87),
			];
			advisor.science_track = rect(0x23b, 0x57, 0x2e9, 0x6e);
			advisor.luxury_track = rect(0x23b, 0x86, 0x2e9, 0x9d);
		}
		scroll_bar_defaults_small(cx);
		let bar = advisor(cx, id).scroll_bar.id;
		ScrollBar::create(cx, bar, 0x3c0, 0x13c, 0xa, 0x17a, Some(id), 0, 0);
		{
			let advisor = advisor_mut(cx, id);
			advisor.hovered_row = -1;
			advisor.sounded_row = -1;
		}
		DomesticAdvisor::arrange(cx, id);
	}

	/// `uint32_t key_down(uint32_t, int32_t)`, slot 0x8c: the arrows (and
	/// the keypad's 8 and 2) move the list's top a row; 1 for them, else 0.
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, _character: u32, key: i32) -> u32 {
		let top = i32::from(advisor(cx, id).first_city);
		if key == 0x26 || key == 0x68 {
			if top > 0 {
				advisor_mut(cx, id).first_city = (top - 1) as i16;
				DomesticAdvisor::draw_government(cx, id);
				refresh(cx, id);
			}
			return 1;
		}
		if key == 0x28 || key == 0x62 {
			if top + (ROWS as i32) < i32::from(advisor(cx, id).city_count) {
				advisor_mut(cx, id).first_city = (top + 1) as i16;
				DomesticAdvisor::draw_government(cx, id);
				refresh(cx, id);
			}
			return 1;
		}
		0
	}

	/// `void paint()`, slot 0x58.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		DomesticAdvisor::list_cities(cx, id);
		let colour = clear_colour(cx, id);
		Form::clear(cx, id, colour);
		DomesticAdvisor::draw_title(cx, id);
		DomesticAdvisor::draw_icons(cx, id);
		if advisor(cx, id).city_count > 0 {
			DomesticAdvisor::sort(cx, id);
			DomesticAdvisor::draw_cities(cx, id);
			DomesticAdvisor::draw_sliders(cx, id);
			DomesticAdvisor::draw_income(cx, id);
		}
		Advisor::paint(cx, id);
		DomesticAdvisor::draw_government(cx, id);
	}

	/// A left release: the word box's, the government's and
	/// mobilization's buttons, a row's city (its screen) or a citizen's
	/// kind, the sliders' tracks (once the player has a city), else the
	/// headers.
	pub fn left_up(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		Advisor::word_box_click(cx, id, x, y);
		clear_dragging(cx, id);
		let government_box = advisor(cx, id).government_box;
		if in_box(&government_box, x, y) {
			let government = cx.gs.players[screen_player(cx) as usize].government;
			let name = scenario::government(cx.gs, government).name.view().to_vec();
			press_button(cx, id, government_box, Some(name));
			let main = cx.ui.main_screen.id;
			MainScreen::confirm_revolution(cx, main);
		}
		let mobilize_box = advisor(cx, id).mobilize_box;
		if in_box(&mobilize_box, x, y) && may_mobilize(cx) {
			let mobilized = cx.gs.players[screen_player(cx) as usize].mobilized;
			let text = match mobilized {
				0 => Some(label(cx, id, 51)),
				1 => Some(label(cx, id, 52)),
				_ => None,
			};
			press_button(cx, id, mobilize_box, text);
			let main = cx.ui.main_screen.id;
			MainScreen::m_key(cx, main);
		}
		if let Some(region) = region_id_at(cx, id, x, y) {
			if let Some(city) = city_at(cx, row_id(cx, id, region)) {
				dispatch::close(cx, id);
				City::zoom_to(&mut cx.rules(), city, 0x70);
			}
		} else {
			for row in 0..ROWS as i32 {
				let Some(city) = city_at(cx, row_id(cx, id, row)) else {
					continue;
				};
				let mut order = advisor(cx, id).order_boxes[row as usize];
				let index = city_citizen_at(cx, city, x, y, &mut order);
				advisor_mut(cx, id).order_boxes[row as usize] = order;
				// city_citizen_at gives the index of a citizen the city's
				// list holds; a call without one, where the original would pass
				// null, is left out.
				if let Some(citizen) = citizen_at(cx, city, index) {
					city_cycle_specialist_type(cx, city, x, y, citizen, Some(id));
				}
			}
		}
		// Without a city the sliders are not drawn, so the original's tracks
		// moved a rate unseen; its sliders' arrows already refuse then.
		let has_city = advisor(cx, id).city_count > 0;
		let science_track = advisor(cx, id).science_track;
		if in_box(&science_track, x, y) {
			let now = cx.gs.players[screen_player(cx) as usize].science_rate;
			let rate = rate_at(x, 16);
			if now != rate && has_city {
				DomesticAdvisor::set_science(cx, id, rate - now);
			}
			return;
		}
		let luxury_track = advisor(cx, id).luxury_track;
		if in_box(&luxury_track, x, y) {
			let now = cx.gs.players[screen_player(cx) as usize].luxury_rate;
			let rate = rate_at(x, 16);
			if now != rate && has_city {
				DomesticAdvisor::set_luxury(cx, id, rate - now);
			}
			return;
		}
		let shift = civ3_window::input::is_key_down(&mut *cx, civ3_window::input::key::SHIFT);
		DomesticAdvisor::header_click(cx, id, x, y, shift);
	}

	/// `void right_up(uint32_t, uint32_t)`: a citizen's menu, a city's
	/// production menu, or a row's city chosen on the cultural advisor's
	/// screen; then the Civilopedia's help of the place.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		let (x, y) = (x as i32, y as i32);
		for row in 0..ROWS as i32 {
			let Some(city) = city_at(cx, row_id(cx, id, row)) else {
				break;
			};
			let mut order = advisor(cx, id).order_boxes[row as usize];
			let index = city_citizen_at(cx, city, x, y, &mut order);
			advisor_mut(cx, id).order_boxes[row as usize] = order;
			if index != -1 {
				// city_citizen_at gives the index of a citizen the city's
				// list holds; a call without one, where the original would pass
				// null, is left out.
				if let Some(citizen) = citizen_at(cx, city, index) {
					city_citizen_menu(cx, city, x, y, citizen, false);
				}
				break;
			}
			if x > 0x32a && x < 0x39d {
				let top = order.top;
				if top < y && top + 0x23 > y {
					let main = cx.ui.main_screen.id;
					MainScreen::production_menu(cx, main, city, x, y);
					refresh(cx, id);
					return;
				}
				continue;
			}
			let Some(region) = region_id_at(cx, id, x, y) else {
				continue;
			};
			let Some(chosen) = city_at(cx, row_id(cx, id, region)) else {
				continue;
			};

			// To the cultural advisor, on that city.
			let culture = cx.ui.culture_advisor.id;
			CultureAdvisor::select_city(cx, culture, chosen);
			let form = advisors(cx);
			if cx.ui.windows.part::<AdvisorsForm>(form).current == 4 {
				continue;
			}
			if !AdvisorsForm::can_close_shown(cx, form) {
				continue;
			}
			cx.ui.windows.part_mut::<AdvisorsForm>(form).current = 4;
			if Window::shown(cx, form) == 0 {
				continue;
			}
			dispatch::refresh(cx, form);
			AdvisorsForm::refresh_shown(cx, form);
		}
		DomesticAdvisor::help_at(cx, id, x, y);
	}

	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, x: u32, y: u32) {
		let (x, y) = (x as i32, y as i32);
		Advisor::word_box_move(cx, id, x, y);
		let mut hovered = DomesticAdvisor::column_tip(cx, id, x, y);
		let (government_box, mobilize_box) = {
			let a = advisor(cx, id);
			(a.government_box, a.mobilize_box)
		};
		if over_left_of(&government_box, x, y) {
			hovered = 9;
		} else if over_left_of(&mobilize_box, x, y) && may_mobilize(cx) {
			hovered = 10;
		}
		let mut over = hovered != 8;
		if over {
			set_city_cursor(cx, id);
			if advisor(cx, id).hovered_column != hovered {
				let name = if hovered < 8 && advisor(cx, id).city_ids[0] != -1 {
					STR_MOUSEOVERLEFTRIGHT
				} else {
					STR_MOUSEOVERRIGHT.get()
				};
				sound_if_on(cx, name);
			}
		} else {
			if advisor(cx, id).cursor_set != 0 {
				Window::set_cursor(cx, id, 0x7f00);
				advisor_mut(cx, id).cursor_set = 0;
			}
			if feedback_on(cx.es) != 0 {
				let (science_track, luxury_track) = {
					let a = advisor(cx, id);
					(a.science_track, a.luxury_track)
				};
				if in_box(&science_track, x, y) {
					hovered = 0xb;
				} else if in_box(&luxury_track, x, y) {
					hovered = 0xc;
				}
				if hovered != 8 && advisor(cx, id).hovered_column != hovered {
					feedback_play(STR_MOUSEOVERLEFT.get());
				}
			}
		}
		advisor_mut(cx, id).hovered_column = hovered;
		// The panel of the button under the mouse.
		let panel = |cx: &mut UiCx<'_>, which: i32, first: bool, second: bool| {
			if advisor(cx, id).hovered_panel == which {
				return;
			}
			if which != 0 {
				sound_if_on(cx, STR_MOUSEOVERLEFT.get());
			}
			let advisor = advisor_mut(cx, id);
			advisor.panel_highlighted = [u8::from(first), u8::from(second)];
			refresh(cx, id);
		};
		if in_box(&government_box, x, y) {
			panel(cx, 1, true, false);
			advisor_mut(cx, id).hovered_panel = 1;
		} else if in_box(&mobilize_box, x, y) && may_mobilize(cx) {
			panel(cx, 2, false, true);
			advisor_mut(cx, id).hovered_panel = 2;
		} else {
			panel(cx, 0, false, false);
			advisor_mut(cx, id).hovered_panel = 0;
		}
		// The citizen under the mouse, and its tip.
		for row in 0..ROWS as i32 {
			if over {
				break;
			}
			let mut order = advisor(cx, id).order_boxes[row as usize];
			if advisor(cx, id).tip_row != row && !in_box(&order, x, y) {
				continue;
			}
			let Some(city) = city_at(cx, row_id(cx, id, row)) else {
				continue;
			};
			let index = city_citizen_at(cx, city, x, y, &mut order);
			advisor_mut(cx, id).order_boxes[row as usize] = order;
			if index < 0 {
				continue;
			}
			let before = advisor(cx, id).tip_citizen;
			over = true;
			advisor_mut(cx, id).tip_row = row;
			if index == before {
				continue;
			}
			let mut rect = tip_rect(cx, id, x - 0x23, y);
			Window::invalidate(cx, id, &mut rect);
			advisor_mut(cx, id).tip_box = rect;
			// city_citizen_at gives the index of a citizen the city's list
			// holds; a tip without one, where the original would read through
			// null, is left out.
			if let Some(citizen) = citizen_at(cx, city, index) {
				citizen_set_tip(cx, citizen);
				let tip = cx.gs.citizens[citizen].tip.view().to_vec();
				Window::show_tip(cx, id, Some(&tip), Some(&rect));
			}
			advisor_mut(cx, id).tip_citizen = index;
			if feedback_on(cx.es) != 0 {
				let citizen = citizen_at(cx, city, index);
				if City::can_draft(cx.gs, city, citizen) {
					feedback_play(STR_MOUSEOVERRIGHT.get());
				}
			}
		}
		// A slider dragged.
		let owner = screen_player(cx);
		for science in [true, false] {
			let k = usize::from(!science);
			if advisor(cx, id).dragging[k] == 0 {
				continue;
			}
			let track = if science {
				advisor(cx, id).science_track
			} else {
				advisor(cx, id).luxury_track
			};
			if in_box(&track, x, y) {
				let p = &cx.gs.players[owner as usize];
				let now = if science {
					p.science_rate
				} else {
					p.luxury_rate
				};
				let rate = rate_at(x, 17);
				// Not without a city, as a click on the track.
				if now != rate && advisor(cx, id).city_count > 0 {
					if science {
						DomesticAdvisor::set_science(cx, id, rate - now);
					} else {
						DomesticAdvisor::set_luxury(cx, id, rate - now);
					}
				}
			} else {
				advisor_mut(cx, id).dragging[k] = 0;
				stop_if_on(cx);
			}
		}
		if !over {
			let advisor = advisor_mut(cx, id);
			advisor.tip_row = -1;
			advisor.tip_citizen = -1;
			clear_tips(cx, id);
		}
		// The row under the mouse: the advisor speaks again for a new one.
		if let Some(region) = region_id_at(cx, id, x, y) {
			let row = i32::from(advisor(cx, id).first_city) + region;
			if row < i32::from(advisor(cx, id).city_count) {
				advisor_mut(cx, id).hovered_row = row;
				if advisor(cx, id).sounded_row != row {
					say_again(cx, id);
					sound_if_on(cx, STR_MOUSEOVERLEFTRIGHT);
					hover_refresh(cx, id);
				}
			} else {
				advisor_mut(cx, id).hovered_row = -1;
				if advisor(cx, id).sounded_row != -1 {
					say_again(cx, id);
					hover_refresh(cx, id);
				}
			}
		} else {
			advisor_mut(cx, id).hovered_row = -1;
			if advisor(cx, id).sounded_row != -1 {
				advisor_mut(cx, id).sounded_row = -1;
				refresh(cx, id);
			}
		}
		// The sound of the production's column.
		if feedback_on(cx.es) != 0 {
			let found = if x > 0x32a && x < 0x39d {
				(0..ROWS as i32).find(|&row| {
					let top = advisor(cx, id).order_boxes[row as usize].top;
					city_at(cx, row_id(cx, id, row)).is_some() && top < y && top + 0x23 > y
				})
			} else {
				None
			};
			match found {
				None => advisor_mut(cx, id).hovered_order = -1,
				Some(row) if advisor(cx, id).hovered_order != row => {
					sound_if_on(cx, STR_MOUSEOVERRIGHT.get());
					advisor_mut(cx, id).hovered_order = row;
				}
				Some(_) => {}
			}
		}
		let form = advisors(cx);
		let tab = AdvisorsForm::hover_tabs(cx, form, x, y);
		if !tab && !over {
			tooltip_hide(cx);
		}
	}

	/// The columns' and the treasury's icons.
	pub fn draw_icons(cx: &mut UiCx<'_>, id: WindowId) {
		let icons = [
			(domestic_icon(cx, 6), 0xea, 0xf5),
			(domestic_icon(cx, 5), 0xf1, 0xfa),
			(domestic_icon(cx, 4), 0x114, 0xf5),
			(domestic_icon(cx, 3), 0x11b, 0xfa),
			(domestic_icon(cx, 2), 0x145, 0xf5),
			(domestic_icon(cx, 1), 0x14c, 0xfa),
			(domestic_icon(cx, 11), 0x1b3, 0xf5),
			// The happy faces' (happy_icon).
			(domestic_icon(cx, 18), 0x1bf, 0xf5),
			(domestic_icon(cx, 0), 0x1e5, 0xf5),
			(domestic_icon(cx, 23), 0x210, 0xf6),
			(cx.ui.domestic_gold_icon, 0x18f, 0xf5),
		];
		for (sprite, x, y) in icons {
			draw_sprite(cx, sprite, SurfaceAt::Form(id), x, y);
		}
	}

	/// The column whose header is under the mouse, its tip shown once; 8
	/// for none.
	pub fn column_tip(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
		if y <= 0xfa || y >= 0x122 {
			clear_tips(cx, id);
			return 8;
		}
		// lo, hi, index, back, text
		const COLUMNS: [(i32, i32, i32, i32, u32); 7] = [
			(0xf1, 0x117, 0, 0x12, 30),
			(0x11b, 0x141, 1, 0x14, 31),
			(0x1b9, 0x1df, 2, 0xa, 32),
			(0x14c, 0x172, 3, 0xa, 33),
			(0x18f, 0x1b5, 5, 0xa, 35),
			(0x1e5, 0x20b, 6, 0xa, 36),
			(0x210, 0x236, 7, 0xa, 37),
		];
		for (lo, hi, index, back, text) in COLUMNS {
			if x <= lo || x >= hi {
				continue;
			}
			if advisor(cx, id).tips_shown[index as usize] != 0 {
				return index;
			}
			clear_tips(cx, id);
			advisor_mut(cx, id).tips_shown[index as usize] = 1;
			let rect = tip_rect(cx, id, x - back, y);
			let tip = label(cx, id, text);
			show_tip_box(cx, id, rect, &tip);
			return index;
		}
		8
	}

	/// A left press on a slider's icon: dragged.
	pub fn press(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let science_box = advisor(cx, id).science_box;
		if in_box(&science_box, x, y) {
			advisor_mut(cx, id).dragging[0] = 1;
			sound_if_on(cx, STR_MOUSESCROLL.get());
		}
		let luxury_box = advisor(cx, id).luxury_box;
		if in_box(&luxury_box, x, y) {
			advisor_mut(cx, id).dragging[1] = 1;
			sound_if_on(cx, STR_MOUSESCROLL.get());
		}
	}

	/// The left button let go: no slider dragged.
	pub fn release_drag(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		clear_dragging(cx, id);
		stop_if_on(cx);
	}

	/// Its scroll bar moved: the list's top.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, which: i32, position: i32) {
		advisor_mut(cx, id).first_city = position as i16;
		refresh(cx, id);
	}

	/// The Civilopedia's page of the header under the mouse, or of the
	/// government's or mobilization's button.
	pub fn help_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let open = |cx: &mut UiCx<'_>, page: &[u8]| {
			tooltip_hide(cx);
			let pedia = cx.ui.civilopedia.id;
			Civilopedia::open_entry(cx, pedia, page, 1);
		};
		if y > 0xf5 && y < 0x122 {
			if x > 0xea && x < 0x117 {
				open(cx, STR_GCON_FOOD);
			}
			if x > 0x114 && x < 0x141 {
				open(cx, STR_GCON_SHIELDS);
			}
			if x > 0x145 && x < 0x172 {
				open(cx, STR_GCON_COMMERCE);
			}
			if x > 0x18f && x < 0x1b5 {
				open(cx, STR_GCON_MAINTENANCE);
			}
			if x > 0x1b9 && x < 0x1df {
				open(cx, STR_GCON_HAPPY_FACES);
			}
			if x > 0x1e5 && x < 0x20b {
				open(cx, STR_GCON_RESEARCH);
			}
			if x > 0x210 && x < 0x236 {
				open(cx, STR_GCON_TREASURY);
			}
			return;
		}
		let (government_box, mobilize_box) = {
			let a = advisor(cx, id);
			(a.government_box, a.mobilize_box)
		};
		if over_left_of(&government_box, x, y) {
			return open(cx, STR_GCON_GOVERNMENTS);
		}
		if over_left_of(&mobilize_box, x, y) {
			open(cx, STR_GCON_MOBILIZATION);
		}
	}

	/// A header clicked: its column sorted by (Shift the second of the
	/// header's two, where it has them), else refreshed.
	pub fn header_click(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32, shift: bool) {
		if y <= 0xf5 || y >= 0x122 {
			return;
		}
		let within = |lo: i32, hi: i32| x > lo && x < hi;
		if within(0x60, 0xf1) {
			return choose_column(cx, id, if shift { 0 } else { 9 });
		}
		if within(0xea, 0x117) {
			return choose_column(cx, id, if shift { 0xb } else { 1 });
		}
		if within(0x114, 0x141) {
			return choose_column(cx, id, if shift { 0xc } else { 2 });
		}
		if within(0x145, 0x172) {
			return choose_column(cx, id, if shift { 0xd } else { 3 });
		}
		if within(0x18f, 0x1b5) {
			return choose_column(cx, id, 4);
		}
		if within(0x1b9, 0x1df) {
			return choose_column(cx, id, if shift { 0xe } else { 5 });
		}
		if within(0x1e5, 0x20b) {
			return choose_column(cx, id, 6);
		}
		if within(0x210, 0x236) {
			return choose_column(cx, id, 7);
		}
		if within(0x290, 0x335) {
			return choose_column(cx, id, 8);
		}
		if within(0x352, 0x3ca) {
			return choose_column(cx, id, 0xa);
		}
		refresh(cx, id);
	}

	/// `uint8_t may_close()`: where it does not keep its art, its plus's,
	/// minus's and buttons' pictures released. Always 1.
	pub fn may_close(cx: &mut UiCx<'_>, id: WindowId) -> u8 {
		if advisor(cx, id).keeps_art == 0 {
			let plus = advisor_mut(cx, id).plus_art.take();
			release_array(cx, plus);
			let minus = advisor_mut(cx, id).minus_art.take();
			release_array(cx, minus);
			for k in 0..3 {
				let button = advisor_mut(cx, id).button_art[k].take();
				release_array(cx, button.map(|sprite| vec![sprite]));
			}
		}
		1
	}

	/// The wheel: the list's top a row up or down within the bar's range.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		tooltip_hide(cx);
		let bar = advisor(cx, id).scroll_bar.id;
		let position = cx.ui.windows.part::<ScrollBar>(bar).position;
		if delta > 0 {
			if position > 0 {
				let advisor = advisor_mut(cx, id);
				advisor.first_city = advisor.first_city.wrapping_sub(1);
				refresh(cx, id);
			}
		} else if delta < 0 && position < i32::from(advisor(cx, id).city_count) - ROWS as i32 {
			let advisor = advisor_mut(cx, id);
			advisor.first_city = advisor.first_city.wrapping_add(1);
			refresh(cx, id);
		}
	}

	/// Its buttons: the sliders' arrows (0 to 3) and the close button (4),
	/// which its form's first button takes.
	pub fn command(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		match button {
			0 | 1 => {
				if advisor(cx, id).city_count > 0 {
					DomesticAdvisor::set_science(cx, id, if button == 0 { 1 } else { -1 });
				}
			}
			2 | 3 => {
				if advisor(cx, id).city_count > 0 {
					DomesticAdvisor::set_luxury(cx, id, if button == 2 { 1 } else { -1 });
				}
			}
			4 => {
				if let Some(parent) = cx.ui.windows.window(id).parent {
					dispatch::invoke_button(cx, parent, 0);
				}
			}
			_ => {}
		}
	}

	/// The parameters of DOMESTICADVICECITYSIZE (0x005211f0) on a city of
	/// the list's: its name, its food (some to spare or too little: the
	/// labels' lines 0x3164 and 0x3268, with 0x1a08), the ruler's title,
	/// and where its store would let it grow past its size level, the
	/// improvement it needs (0x3b8c an aqueduct's kind, 0x3c90 the rest).
	/// advice_value 2. A surplus over 1 first sets the much-to-spare line
	/// 0x3060, with 0x2f5c, and advice_value 0, which the original
	/// overwrites at once as for any surplus (0x005212c2 to 0x005212e6).
	/// Whether the list has a city.
	pub fn city_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		if advisor(cx, id).city_count == 0 {
			return false;
		}
		// A row outside the list holds no city, and so has no word, where
		// the original reads the name through null.
		let Some(city) = advice_city(cx, id) else {
			return false;
		};
		let name = cx.gs.cities[city].name.view().to_vec();
		param_text(cx, 0, &name);
		let form = advisors(cx);
		let surplus = cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
		if surplus > 1 {
			let (l42, l41) = (label(cx, id, 42), label(cx, id, 41));
			param_text(cx, 1, &l42);
			param_text(cx, 3, &l41);
			cx.ui.windows.part_mut::<AdvisorsForm>(form).mood = 0;
		}
		if cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize] > 0 {
			let (l43, l20) = (label(cx, id, 43), label(cx, id, 20));
			param_text(cx, 1, &l43);
			param_text(cx, 3, &l20);
		} else {
			let (l44, l20) = (label(cx, id, 44), label(cx, id, 20));
			param_text(cx, 1, &l44);
			param_text(cx, 3, &l20);
		}
		cx.ui.windows.part_mut::<AdvisorsForm>(form).mood = 2;
		let title = ruler_title(cx);
		param_text(cx, 2, &title);
		param_text(cx, 4, STR_NONE);
		// The city's size level: 0 or 1 within the second's most, else 2.
		let size = cx.gs.cities[city].population.size;
		let most = cx.gs.scenario.rules.city_level_max_size;
		let level = if size > most[1] {
			2
		} else {
			i32::from(size > most[0])
		};
		let food = cx.gs.cities[city].food;
		let owner = i32::from(cx.gs.cities[city].owner);
		let factor = Player::food_cost_factor(cx.gs, owner, false);
		if food >= factor * (level + 1) * 2 {
			let needed = City::requires_improvement_to_grow(cx.gs, city);
			if needed != -1 {
				let flags = scenario::building(cx.gs, needed).flags;
				let line = label(
					cx,
					id,
					if flags & Building::ALLOWS_CITY_LEVEL_2 != 0 {
						53
					} else {
						54
					},
				);
				param_text(cx, 4, &line);
			}
		}
		true
	}

	/// The parameters of DOMESTICADVICEHAPPINESS (0x00521440): the ruler's
	/// title, and of a city of the list's (made again where the player's
	/// cities are other than its rows), its name and its citizens' moods:
	/// more of mood 0 than of mood 2 (0x3470), fewer (0x3574, advice_value
	/// 2), as many (0x3678, and advice_value 0 for these and the first).
	/// Whether the list had a city.
	pub fn happiness_advice(cx: &mut UiCx<'_>, id: WindowId) -> bool {
		let count = advisor(cx, id).city_count;
		if count == 0 {
			return false;
		}
		if i32::from(count) != cx.gs.players[screen_player(cx) as usize].city_count {
			DomesticAdvisor::list_cities(cx, id);
			DomesticAdvisor::sort(cx, id);
		}
		let title = ruler_title(cx);
		param_text(cx, 0, &title);
		let Some(city) = advice_city(cx, id) else {
			return true;
		};
		let name = cx.gs.cities[city].name.view().to_vec();
		param_text(cx, 1, &name);
		let content = City::citizens_in_mood(cx.gs, city, 0);
		let unhappy = City::citizens_in_mood(cx.gs, city, 2);
		let form = advisors(cx);
		let line = match content.cmp(&unhappy) {
			std::cmp::Ordering::Greater => 46,
			std::cmp::Ordering::Equal => 48,
			std::cmp::Ordering::Less => {
				let l47 = label(cx, id, 47);
				param_text(cx, 2, &l47);
				cx.ui.windows.part_mut::<AdvisorsForm>(form).mood = 2;
				return true;
			}
		};
		let text = label(cx, id, line);
		param_text(cx, 2, &text);
		cx.ui.windows.part_mut::<AdvisorsForm>(form).mood = 0;
		true
	}

	/// `uint32_t frame_extent()`, slot 0x174: whether it keeps its art.
	pub fn frame_extent(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		u32::from(advisor(cx, id).keeps_art)
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: its destructor, and its
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		DomesticAdvisor::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: the same from its surface's vtable.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		DomesticAdvisor::delete_instance(cx, id, flags);
	}

	/// The title, its letters spread out, over the background's strip of it.
	pub fn draw_title(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let f = font(cx, 0x18);
		set_font(cx, surface, f);
		style_black(cx, surface);
		temp_clear(cx);
		let title = label(cx, id, 23);
		temp_append_at(cx, &title);
		text_spread(cx.es.temp_str.data_mut(), 0x104, 0x20, 2);
		let width = background_width(cx);
		let back = SurfaceAt::Form(advisors(cx));
		cx.with_surfaces(back, surface, |calls, back, onto| {
			back.copy_same_area(calls.es(), Some(onto), 0, 0x15, width, 0x1a)
		});
		// Its rectangle, which the text's drawing gets a pointer to; the
		// call goes below it.
		let mut rect = UiRect {
			left: 0xf7,
			top: 0x15,
			right: 0x309,
			bottom: 0x2f,
		};
		let text = temp(cx);
		Surface::draw_text_in_rect(cx, surface, &text, &mut rect, text.len() as i32);
	}

	/// The science and luxury sliders: their icons' boxes at their rates,
	/// their percentages, and their icons.
	pub fn draw_sliders(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let owner = screen_player(cx);
		let science_icon = domestic_icon(cx, 0);
		let luxury_icon = domestic_icon(cx, 11);
		// The icon's box at its rate on the track.
		let place = |cx: &UiCx<'_>, rate: i32, icon: SpriteRef, top: i32, bottom: i32| {
			let x = rate * 16 + 0x23b;
			let sprite = &cx.es.sprites[icon];
			rect(x, top, x + sprite.width, sprite.height + bottom)
		};
		let (science_rate, luxury_rate) = {
			let p = &cx.gs.players[owner as usize];
			(p.science_rate, p.luxury_rate)
		};
		let science_box = place(cx, science_rate, science_icon, 0x57, 0x57);
		let luxury_box = place(cx, luxury_rate, luxury_icon, 0x83, 0x86);
		let advisor = advisor_mut(cx, id);
		advisor.science_box = science_box;
		advisor.luxury_box = luxury_box;
		temp_clear(cx);
		let f = font(cx, 0xa);
		let percent = |cx: &mut UiCx<'_>, rate: i32, y: u32| {
			temp_append_int(cx, rate * 10);
			temp_append(cx, b"%");
			let text = temp(cx);
			Surface::draw_text_area_with_font(
				cx,
				surface,
				f,
				&text,
				0x2fa,
				y,
				0x19,
				0xa,
				text.len() as i32,
			);
		};
		let science_rate = cx.gs.players[owner as usize].science_rate;
		percent(cx, science_rate, 0x5f);
		temp_clear(cx);
		let luxury_rate = cx.gs.players[owner as usize].luxury_rate;
		percent(cx, luxury_rate, 0x8c);
		temp_clear(cx);
		draw_sprite(
			cx,
			science_icon,
			surface,
			science_box.left,
			science_box.top - 6,
		);
		draw_sprite(cx, luxury_icon, surface, luxury_box.left, luxury_box.top);
	}

	/// The list's rows: each city's name, its food, shields and commerce
	/// (each with what it loses), its upkeep, its moods, its science and
	/// luxuries, its citizens, and what it builds and in how many turns.
	pub fn draw_cities(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		// The line's text, a local of the original's that draws get pointers
		// to, kept from row to row.
		let mut line = FixedString::<0x104>::new();
		let row_font = advisor(cx, id).row_font;
		// Each line cut to the buffer, which long labels.txt texts run the
		// original's on past.
		let put_line = |line: &mut FixedString<0x104>, s: &[u8]| {
			line.assign_truncated(s);
			line.size() as i32
		};
		let line_at = |cx: &mut UiCx<'_>,
		               line: &mut FixedString<0x104>,
		               s: &[u8],
		               f: Option<DrawingFontRef>,
		               x: i32,
		               y: i32| {
			let n = put_line(line, s);
			let text = line.view().to_vec();
			Surface::draw_text_at(cx, surface, f, &text, x as u32, y as u32, n);
		};
		let line_right =
			|cx: &mut UiCx<'_>, line: &mut FixedString<0x104>, s: &[u8], x: i32, y: i32| {
				let n = put_line(line, s);
				let text = line.view().to_vec();
				Surface::draw_text_right_width_with_font(
					cx,
					surface,
					row_font,
					&text,
					(x - 0x14) as u32,
					y as u32,
					0x14,
					n,
				);
			};
		let line_centered =
			|cx: &mut UiCx<'_>, line: &mut FixedString<0x104>, s: &[u8], x: i32, y: i32| {
				let n = put_line(line, s);
				let text = line.view().to_vec();
				Surface::draw_text_centered_at_with_font(
					cx, surface, row_font, &text, x as u32, y as u32, n,
				);
			};
		let number = |v: i32| v.to_string().into_bytes();
		let mut f = font(cx, 0xc);
		let mut k = i32::from(advisor(cx, id).first_city);
		for (text, x) in [(19, 0x74), (18, 0x2b8), (15, 0x37a)] {
			temp_clear(cx);
			let heading = label(cx, id, text);
			temp_append_at(cx, &heading);
			draw_temp_at(cx, surface, f, x, 0x102);
		}
		let screen = screen_player(cx);
		let mut row = 0u32;
		loop {
			let id_at = listed(cx, id, k).map_or(-1, i32::from);
			if id_at == -1 || row >= ROWS {
				break;
			}
			// A row of a city that isn't the player's holds the loop here,
			// as the original's: the list's function makes none.
			let Some(city) = cx.gs.city_list.object(id_at) else {
				continue;
			};
			if i32::from(cx.gs.cities[city].owner) != screen {
				continue;
			}
			let row_box = advisor(cx, id).row_boxes[row as usize];
			let left = row_box.left;
			let y = row_box.top + 0xf;
			temp_clear(cx);
			let name = cx.gs.cities[city].name.view().to_vec();
			temp_append_at(cx, &name);
			if cx.es.temp_str.size() > 0xa {
				cx.es.temp_str.data_mut()[0xa] = 0;
				temp_append(cx, b"...");
			}
			// The city's name: the row under the mouse's colour, else in
			// disorder's, and bold by its flag.
			if advisor(cx, id).hovered_row == k {
				style(cx, surface, 0x80005960);
			} else {
				let (governor, status) = {
					let c = &cx.gs.cities[city];
					(c.governor, c.status)
				};
				f = font_get(cx, 0xc, if governor & 1 != 0 { 2 } else { 0 });
				if status & 1 != 0 {
					style(cx, surface, 0x80007464);
				} else {
					style_black(cx, surface);
				}
			}
			draw_temp_at(cx, surface, f, left + 0xf, y);
			temp_clear(cx);
			f = font(cx, 0xc);
			style_black(cx, surface);
			let yields = cx.gs.cities[city].yields;
			let mut x = left + 0x9f;
			let divider = label(cx, id, 20);
			line_at(cx, &mut line, &divider, f, x, y);
			style(cx, surface, 0x80007464);
			line_right(
				cx,
				&mut line,
				&number(yields[City::FOOD_EATEN as usize]),
				x,
				y,
			);
			style(cx, surface, 0x80003924);
			line_at(
				cx,
				&mut line,
				&number(yields[City::FOOD_SURPLUS as usize]),
				row_font,
				x + 4,
				y,
			);
			x += 0x2a;
			style_black(cx, surface);
			line_at(cx, &mut line, &divider, f, x, y);
			style(cx, surface, 0x80007464);
			line_right(
				cx,
				&mut line,
				&number(yields[City::SHIELD_WASTE as usize]),
				x,
				y,
			);
			style(cx, surface, 0x800014d2);
			line_at(
				cx,
				&mut line,
				&number(yields[City::SHIELDS_NET as usize]),
				row_font,
				x + 4,
				y,
			);
			x += 0x2a;
			style_black(cx, surface);
			line_at(cx, &mut line, &divider, f, x, y);
			style(cx, surface, 0x80007464);
			line_right(
				cx,
				&mut line,
				&number(yields[City::CORRUPTION as usize]),
				x,
				y,
			);
			style_black(cx, surface);
			line_at(
				cx,
				&mut line,
				&number(yields[City::COMMERCE_NET as usize]),
				row_font,
				x + 4,
				y,
			);
			x += 0x42;
			// Its upkeep, under a government that charges one.
			style(cx, surface, 0x80007464);
			let owner = cx.gs.cities[city].owner as usize;
			let government = cx.gs.players[owner].government;
			let charged = scenario::government(cx.gs, government).requires_maintenance != 0;
			let upkeep = if charged {
				cx.gs.cities[city].upkeep
			} else {
				0
			};
			line_centered(cx, &mut line, &number(upkeep), x, y);
			x += 0x32;
			style_black(cx, surface);
			line_at(cx, &mut line, &divider, f, x, y);
			let content = City::citizens_in_mood(cx.gs, city, 0);
			style(cx, surface, 0x80002239);
			line_right(cx, &mut line, &number(content), x, y);
			let happy = City::citizens_in_mood(cx.gs, city, 1);
			line_at(cx, &mut line, &number(happy), row_font, x + 4, y);
			x += 0x2a;
			style(cx, surface, 0x80004891);
			let science = City::net_commerce(cx.gs, city, 1, true);
			line_centered(cx, &mut line, &number(science), x, y);
			x += 0x2c;
			style(cx, surface, 0x800041e0);
			let luxury = City::net_commerce(cx.gs, city, 2, false);
			line_centered(cx, &mut line, &number(luxury), x, y);
			let mut order_box = advisor(cx, id).order_boxes[row as usize];
			city_draw_citizens(cx, city, Some(surface), &mut order_box, 1);
			advisor_mut(cx, id).order_boxes[row as usize] = order_box;
			x += 5 + 0x13b;
			city_draw_order_icon(cx, city, surface, x, row_box.top);
			// What it builds, and in how many turns.
			let (which, kind) = {
				let o = cx.gs.cities[city].order;
				(o.id, o.r#type)
			};
			x += 0x22;
			temp_clear(cx);
			if kind == City::IMPROVEMENT {
				let name = scenario::building(cx.gs, which).name.view().to_vec();
				temp_append_at(cx, &name);
			} else if kind == City::UNIT {
				let name = scenario::unit_type(cx.gs, which).name.view().to_vec();
				temp_append_at(cx, &name);
			}
			let governor = cx.gs.cities[city].governor;
			let build_font = font_get(cx, 0xa, if governor & 0x10 != 0 { 2 } else { 0 });
			style(cx, surface, 0x800014d2);
			let small = font(cx, 0xa);
			set_font(cx, surface, small);
			let room = 0x3b6 - x;
			fit_temp_cutting(cx, surface, room);
			let top = y - 4;
			draw_temp_at(cx, surface, build_font, x, top);
			let mut order = CityOrder {
				id: which,
				r#type: kind,
			};
			let turns = |cx: &mut UiCx<'_>, order: &mut CityOrder| {
				City::order_turns(cx.gs, city, order, true)
			};
			temp_clear(cx);
			let mut text = label(cx, id, 21);
			text.extend(number(turns(cx, &mut order)));
			temp_append(cx, b" ");
			let unit = if turns(cx, &mut order) > 1 { 16 } else { 17 };
			text.extend(label(cx, id, unit));
			text.extend(label(cx, id, 22));
			put_line(&mut line, &text);
			let mut buffer = *line.data();
			fit_cutting(cx, &mut buffer, surface, room);
			*line.data_mut() = buffer;
			let shown = line.view().to_vec();
			Surface::draw_text_at(
				cx,
				surface,
				build_font,
				&shown,
				x as u32,
				(top + 0xa) as u32,
				shown.len() as i32,
			);
			f = row_font;
			row += 1;
			k += 1;
		}
	}

	/// The income (from cities, taxmen, other civilizations and interest)
	/// and the costs, the balance and the treasury, and what the player
	/// researches.
	pub fn draw_income(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let player = screen_player(cx);
		let gold_line =
			|cx: &mut UiCx<'_>, text: u32, f: Option<DrawingFontRef>, y: i32, value: i32| {
				let line = label(cx, id, text);
				temp_append_at(cx, &line);
				temp_append(cx, b" ");
				let gold = label(cx, id, 25);
				temp_append_at(cx, &gold);
				temp_append_int(cx, value);
				let shown = temp(cx);
				Surface::draw_text_right_with_font(
					cx,
					surface,
					f,
					&shown,
					0xce,
					y as u32,
					shown.len() as i32,
				);
				temp_clear(cx);
			};
		let height =
			|cx: &UiCx<'_>, f: Option<DrawingFontRef>| crate::advisor_text::baseline_height(cx, f);
		// What comes in: from cities, taxmen, other civilizations and
		// interest.
		let f = font(cx, 0xc);
		style_black(cx, surface);
		temp_clear(cx);
		let gnp = Player::gnp(cx.gs, player);
		gold_line(cx, 1, f, 0x64, gnp);
		let mut y = height(cx, f) * 2 + 0x62;
		let cities_gold = Player::cities_gold(cx.gs, player);
		gold_line(cx, 3, f, y, cities_gold);
		y += height(cx, f) * 2 - 2;
		let tribute = player_tribute_income(cx.gs, player);
		gold_line(cx, 2, f, y, tribute);
		let line_step = height(cx, f) * 2 - 2;
		let wonders = player_small_wonder_income(cx.gs, player);
		gold_line(cx, 4, f, y + line_step, wonders);
		let title = font(cx, 0xe);
		style(cx, surface, 0x80000de5);
		temp_clear(cx);
		let total_label = label(cx, id, 0);
		temp_append_at(cx, &total_label);
		temp_append(cx, b" ");
		let total = Player::total_income(cx.gs, player);
		temp_append_int(cx, total);
		draw_temp_at(cx, surface, title, 0xfa, 0x6a);
		// What goes out.
		let mut f = font(cx, 0xc);
		style_black(cx, surface);
		let cost_line =
			|cx: &mut UiCx<'_>, f: Option<DrawingFontRef>, at_y: i32, value: i32, text: u32| {
				temp_clear(cx);
				let gold = label(cx, id, 26);
				temp_append_at(cx, &gold);
				temp_append_int(cx, value);
				let line = label(cx, id, text);
				temp_append_at(cx, &line);
				draw_temp_at(cx, surface, f, 0x181, at_y);
			};
		let science = Player::cities_science(cx.gs, player);
		cost_line(cx, f, 0x5b, science, 24);
		y = height(cx, f) * 2 + 0x59;
		f = font(cx, 0xc);
		style_black(cx, surface);
		let luxury = player_cities_luxury_upkeep(cx.gs, player);
		cost_line(cx, f, y, luxury, 29);
		y += height(cx, f) * 2 - 2;
		let corruption = Player::cities_corruption(cx.gs, player);
		cost_line(cx, f, y, corruption, 6);
		y += height(cx, f) * 2 - 2;
		let government = cx.gs.players[screen_player(cx) as usize].government;
		let improvements = Player::improvements_maintenance(cx.gs, player, government);
		cost_line(cx, f, y, improvements, 7);
		y += height(cx, f) * 2 - 2;
		let government = cx.gs.players[screen_player(cx) as usize].government;
		let units = Player::units_maintenance(cx.gs, player, government);
		cost_line(cx, f, y, units, 8);
		let last_step = height(cx, f) * 2 - 2;
		temp_clear(cx);
		let paid = Player::gold_paid(cx.gs, player);
		cost_line(cx, f, y + last_step, paid, 9);
		style(cx, surface, 0x80007464);
		let expenses = font(cx, 0xe);
		temp_clear(cx);
		let costs_label = label(cx, id, 5);
		temp_append_at(cx, &costs_label);
		temp_append(cx, b" ");
		let costs = player_total_costs(cx.gs, player);
		temp_append_int(cx, costs);
		draw_temp_at(cx, surface, expenses, 0xfa, 0x9b);
		// The balance: its word by its sign, its gain or loss, the treasury.
		font(cx, 0xc);
		let big = font(cx, 0xe);
		temp_clear(cx);
		let income = Player::compute_income(cx.gs, player);
		let word = match income.cmp(&0) {
			std::cmp::Ordering::Less => {
				style(cx, surface, 0x80007464);
				13
			}
			std::cmp::Ordering::Equal => {
				style_black(cx, surface);
				12
			}
			std::cmp::Ordering::Greater => {
				style(cx, surface, 0x80000de5);
				11
			}
		};
		let word_text = label(cx, id, word);
		cx.es.temp_str.append(&word_text);
		draw_temp_at(cx, surface, big, 0x187, 0xc6);
		style(cx, surface, 0x800035b4);
		temp_clear(cx);
		let net = font(cx, 0xe);
		let line = label(cx, id, 38);
		temp_append_at(cx, &line);
		temp_append(cx, b" ");
		if income >= 0 {
			let (gain, gold) = (label(cx, id, 39), label(cx, id, 25));
			temp_append_at(cx, &gain);
			temp_append_at(cx, &gold);
		} else {
			let loss = label(cx, id, 40);
			temp_append_at(cx, &loss);
		}
		temp_append_int(cx, income);
		draw_temp_at(cx, surface, net, 0xfa, 0xc6);
		temp_clear(cx);
		let treasury_label = label(cx, id, 27);
		temp_append_at(cx, &treasury_label);
		temp_append(cx, b" ");
		let treasury = {
			let p = &cx.gs.players[screen_player(cx) as usize];
			p.gold_rest.wrapping_add(p.gold_key)
		};
		temp_append_int(cx, treasury);
		temp_append(cx, b" ");
		let gold_label = label(cx, id, 28);
		temp_append_at(cx, &gold_label);
		draw_temp_centered(cx, surface, net, 0x4b, 0xc6, 0xa3);
		// What the player researches, and in how many turns.
		style(cx, surface, 0x80004891);
		temp_clear(cx);
		let science = font(cx, 0xc);
		let research = cx.gs.players[screen_player(cx) as usize].research;

		if research == -1 {
			return;
		}
		let mut buffer = *cx.es.temp_str.data();
		Player::research_name(&mut cx.rules(), player, &mut buffer);
		*cx.es.temp_str.data_mut() = buffer;
		temp_append(cx, b" ");
		let before = label(cx, id, 21);
		temp_append_at(cx, &before);
		let mut buffer = *cx.es.temp_str.data();
		Player::research_turns_text(&mut cx.rules(), player, &mut buffer, research, true);
		*cx.es.temp_str.data_mut() = buffer;
		let after = label(cx, id, 22);
		temp_append_at(cx, &after);
		set_font(cx, surface, science);
		fit_by_surface(cx, surface, 0xda);
		draw_temp_at(cx, surface, science, 0x236, 0xa9);
	}

	/// The list sorted by its column, in its order: a selection, each
	/// round taking the city whose value passes the bound.
	pub fn sort(cx: &mut UiCx<'_>, id: WindowId) {
		let count = i32::from(advisor(cx, id).city_count);
		if count < 2 {
			return;
		}
		let (column, up) = {
			let advisor = advisor_mut(cx, id);
			let column = advisor.column;
			advisor.sorted_column = column;
			advisor.sorted_ascending[column as usize] = advisor.ascending[column as usize];
			(column, advisor.ascending[column as usize] == 1)
		};
		let passes = |v: i32, bound: i32| if up { v >= bound } else { v <= bound };
		let mut order = [0i16; 0x200];
		// Selection by the column; `chosen` stays the last where no city's
		// value reaches the bound, and starts at 0 where none does at all.
		let mut chosen = 0i32;
		for out in 0..count {
			let mut bound = if up { -9999 } else { 9999 };
			let mut best = None;
			let mut order_kind = 0i32;
			let mut order_id = 0i32;
			for k in 0..count {
				let held = i32::from(advisor(cx, id).city_ids[k as usize]);
				if held == -1 {
					continue;
				}
				let Some(candidate) = city_at(cx, held) else {
					continue;
				};
				let c = &cx.gs.cities[candidate];
				let candidate_id = c.id;
				let field = match column {
					1 => Some(c.yields[3]),
					2 => Some(c.yields[4]),
					3 => Some(c.yields[5]),
					4 => Some(c.upkeep),
					8 => Some(c.population.size),
					0xb => Some(c.yields[0]),
					0xc => Some(c.yields[1]),
					0xd => Some(c.yields[2]),
					_ => None,
				};
				let take = if let Some(v) = field {
					let take = passes(v, bound);
					if take {
						bound = v;
					}
					take
				} else {
					match column {
						// By founding date, or by name.
						0 | 9 => match best {
							None => true,
							Some(best) => {
								let other = city_at(cx, best).expect("the best city is listed");
								let (a, b) = (&cx.gs.cities[candidate], &cx.gs.cities[other]);
								if column == 0 {
									let later = if up {
										date_before(&a.founded, &b.founded)
									} else {
										culture_date_after(&a.founded, &b.founded)
									};
									!later
								} else {
									let compared = civ3_base::crt::strings::compare_ignoring_case(
										a.name.view(),
										b.name.view(),
									);
									if up { compared >= 0 } else { compared <= 0 }
								}
							}
						},
						// A call's value that passes is asked for again, and that
						// one kept.
						5 | 6 | 7 | 0xe => {
							let evaluate = |cx: &mut UiCx<'_>| match column {
								5 => City::citizens_in_mood(cx.gs, candidate, 0),
								6 => City::net_commerce(cx.gs, candidate, 1, true),
								7 => City::net_commerce(cx.gs, candidate, 2, false),
								_ => City::citizens_in_mood(cx.gs, candidate, 1),
							};
							let take = passes(evaluate(cx), bound);
							if take {
								bound = evaluate(cx);
							}
							take
						}
						// By what it builds: kind, then which of it.
						0xa => {
							let production = cx.gs.cities[candidate].order;
							let (kind, which) = (production.r#type, production.id);
							let better = if up {
								kind > order_kind || (kind == order_kind && which >= order_id)
							} else {
								kind < order_kind || (kind == order_kind && which <= order_id)
							};
							let take = order_kind == 0 || better;
							if take {
								order_id = which;
								order_kind = kind;
							}
							take
						}
						_ => false,
					}
				};
				if take {
					best = Some(candidate_id);
					chosen = k;
				}
			}
			advisor_mut(cx, id).city_ids[chosen as usize] = -1;
			order[out as usize] = best.unwrap_or(-1) as i16;
		}
		let count = count as usize;
		advisor_mut(cx, id).city_ids[..count].copy_from_slice(&order[..count]);
	}

	/// The list made anew of the screen player's cities, by their order in
	/// the game's list; its top kept within it.
	pub fn list_cities(cx: &mut UiCx<'_>, id: WindowId) {
		{
			let advisor = advisor_mut(cx, id);
			advisor.city_count = 0;
			advisor.city_ids = [-1; 512];
		}
		let screen = screen_player(cx);
		for k in 0..=cx.gs.city_list.last {
			if let Some(city) = cx.gs.city_list.object(k)
				&& i32::from(cx.gs.cities[city].owner) == screen
			{
				let advisor = advisor_mut(cx, id);
				let n = advisor.city_count;
				// A player of more than the list's 512 cities, which the
				// game's limit keeps them under, would write past it.
				if let Some(slot) = advisor.city_ids.get_mut(n as u16 as usize) {
					*slot = k as i16;
				}
				advisor.city_count = n.wrapping_add(1);
			}
		}
		// The list's top kept within it; with fewer than its rows' cities
		// the top goes below 0, as the original has it.
		let advisor = advisor_mut(cx, id);
		if advisor.first_city == 0 {
			return;
		}
		let n = i32::from(advisor.city_count);
		if n < ROWS as i32 {
			advisor.first_city = 0;
		}
		if n < i32::from(advisor.first_city) + ROWS as i32 {
			advisor.first_city = (n - ROWS as i32) as i16;
		}
	}

	/// (0x00522080) The science rate moved by `delta` tenths.
	pub fn set_science(cx: &mut UiCx<'_>, id: WindowId, delta: i32) {
		set_rate(cx, id, delta, true);
	}

	/// (0x00522260) The luxury rate moved by `delta` tenths.
	pub fn set_luxury(cx: &mut UiCx<'_>, id: WindowId, delta: i32) {
		set_rate(cx, id, delta, false);
	}

	/// (0x00522890) Its buttons made: the sliders' four arrows (minus and
	/// plus of each) at their boxes, and the close button, all closed.
	pub fn arrange(cx: &mut UiCx<'_>, id: WindowId) {
		const ARROW_ORDER: [usize; 4] = [0, 2, 1, 3];
		for k in 0..4 {
			let (r#box, button, sprites) = {
				let a = advisor(cx, id);
				let sprites = if k % 2 != 0 {
					a.plus_art.clone()
				} else {
					a.minus_art.clone()
				};
				(a.arrow_boxes[k], a.arrows[ARROW_ORDER[k]].id, sprites)
			};
			let (left, top) = (r#box.left, r#box.top);
			Button::create_button(
				cx,
				button,
				None,
				k as i32,
				left,
				top,
				r#box.right - left,
				r#box.bottom - top,
				Some(id),
				0,
			);
			// Init arranges the closed arrows before the screen loads their
			// sprites.
			let images = &mut cx.ui.windows.part_mut::<Button>(button).images;
			for (i, image) in images.iter_mut().enumerate() {
				*image = sprites.as_ref().map(|sprites| sprites[i]);
			}
			dispatch::close(cx, button);
		}
		let close = advisor(cx, id).close_button.id;
		Button::create_button(cx, close, None, 4, 0x3b8, 0x2ce, 0x48, 0x30, Some(id), 0);
		let sprites = cx.ui.advisor_close_sprites;
		cx.ui.windows.part_mut::<Button>(close).images = sprites.map(Some);
		temp_clear(cx);
		let exit = civ3_game::state::labels::get(cx.gs, cx.es, EXIT_WORD)
			.unwrap_or_default()
			.to_vec();
		temp_append_at(cx, &exit);
		let tip = temp(cx);
		Button::set_tooltip(cx, close, Some(&tip));
		dispatch::close(cx, close);
	}

	/// (0x00520c60) The government's and mobilization's labels, buttons
	/// and texts, and the list's scroll bar.
	pub fn draw_government(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		// Black: the original asks jgl's IsRGB565 (slot 0xb4) first and
		// doesn't use the answer.
		surface.get(cx).set_style0(0x80000000, !0u32, 2, 2);
		let label_at = |cx: &mut UiCx<'_>, text: &[u8], r#box: UiRect| {
			temp_clear(cx);
			temp_append_at(cx, text);
			let f = font(cx, 0xc);
			draw_temp_at(cx, surface, f, r#box.left - 0x5a, r#box.top + 0xb);
			temp_clear(cx);
		};
		let button = |cx: &mut UiCx<'_>, r#box: UiRect, panel: usize| {
			let art = {
				let a = advisor(cx, id);
				a.button_art[usize::from(a.panel_highlighted[panel] != 0)]
			};
			// The screen reads its pictures as it is shown, before it is
			// drawn; a button without one is left out, where the original would
			// draw through null.
			if let Some(art) = art {
				draw_sprite(cx, art, surface, r#box.left, r#box.top);
			}
		};
		let text = |cx: &mut UiCx<'_>, r#box: UiRect| {
			let f = font(cx, 0xc);
			draw_temp_at(cx, surface, f, r#box.left + 7, r#box.top + 8);
		};
		// The government: its label, its button and its name.
		let (government_box, mobilize_box) = {
			let a = advisor(cx, id);
			(a.government_box, a.mobilize_box)
		};
		let line = label(cx, id, 49);
		label_at(cx, &line, government_box);
		button(cx, government_box, 0);
		let me = screen_player(cx);
		let government = cx.gs.players[me as usize].government;
		let name = scenario::government(cx.gs, government).name.view().to_vec();
		temp_append_at(cx, &name);
		text(cx, government_box);
		temp_clear(cx);
		// The mobilization, with a tech of its flag 0x20: its label, its
		// button and its state, of the two.
		if Player::knows_tech_with_flags(cx.gs, me, 0x20) {
			let line = label(cx, id, 50);
			label_at(cx, &line, mobilize_box);
			button(cx, mobilize_box, 1);
			let state = match cx.gs.players[me as usize].mobilized {
				0 => Some(label(cx, id, 51)),
				1 => Some(label(cx, id, 52)),
				_ => None,
			};
			if let Some(state) = state {
				temp_append_at(cx, &state);
			}
			text(cx, mobilize_box);
		}
		let bar = advisor(cx, id).scroll_bar.id;
		let (first, count) = {
			let a = advisor(cx, id);
			(i32::from(a.first_city), i32::from(a.city_count))
		};
		if first < 1 && count <= first + ROWS as i32 {
			dispatch::close(cx, bar);
			return;
		}
		ScrollBar::set_range(cx, bar, 0, count - ROWS as i32);
		ScrollBar::set_position(cx, bar, first);
		dispatch::open(cx, bar, 0);
	}
}

/// Sprites of the heap released: each destroyed, the last first, and
/// freed.
fn release_array(cx: &mut UiCx<'_>, sprites: Option<Vec<SpriteRef>>) {
	let Some(sprites) = sprites else {
		return;
	};
	for sprite in sprites.into_iter().rev() {
		if let Some(mut art) = cx.es.sprites.remove(sprite) {
			art.destruct(cx.es);
		}
	}
}

fn param_text(cx: &mut UiCx<'_>, index: u32, text: &[u8]) {
	text_param_string(cx.es, index, text, -1, -1);
}

/// The city a word of the domestic advisor's is on: the row under the
/// mouse, else one that rand picks; its city by id, or none.
fn advice_city(cx: &mut UiCx<'_>, id: WindowId) -> Option<CityRef> {
	let count = i32::from(advisor(cx, id).city_count);
	let row = match advisor(cx, id).hovered_row {
		-1 if count != 0 => cx.es.rand.rand() as i32 % count,
		-1 => 0,
		row => row,
	};
	let held = listed(cx, id, row).map_or(-1, i32::from);
	cx.gs.city_list.object(held)
}

/// The screen player's leader's title, as the script's ruler is named.
fn ruler_title(cx: &mut UiCx<'_>) -> Vec<u8> {
	let me = screen_player(cx);
	let government = cx.gs.players[me as usize].government;
	let gender = Player::leader_gender(cx.gs, me);
	leader_title(&mut cx.rules(), government, gender).to_vec()
}

/// The player's rate moved (`move_rate`), the sound of the change, and the
/// screen refreshed outside a network game.
fn set_rate(cx: &mut UiCx<'_>, id: WindowId, delta: i32, science: bool) {
	let effect = if delta < 1 { 0x1f } else { 0x20 };
	move_rate(cx, delta, science);
	sound(cx, effect);
	if !is_multiplayer(cx.gs) {
		dispatch::refresh(cx, id);
	}
}

/// The player's science or luxury rate moved by `delta` tenths, within its
/// government's cap and the ten: down, into the taxes; up, the other two
/// lowered to fit. In a network game the change is sent instead.
fn move_rate(cx: &mut UiCx<'_>, mut delta: i32, science: bool) {
	let me = screen_player(cx);
	let economy = |cx: &mut UiCx<'_>| Player::recompute_economy(cx.gs, me);
	let now = *rate_mut(cx.gs, me, science);
	let government = cx.gs.players[me as usize].government;
	let cap = scenario::government(cx.gs, government).rate_cap;
	let network = is_multiplayer(cx.gs);
	if delta < 1 {
		let down = now.min(-delta);
		if network {
			crate::net::senders::send_rate_change(cx, -down, u8::from(science));
		} else {
			*rate_mut(cx.gs, me, science) -= down;
			economy(cx);
			cx.gs.players[me as usize].tax_rate += down;
			economy(cx);
		}
	} else {
		if cap < now + delta {
			delta = cap - now;
		}
		if network {
			crate::net::senders::send_rate_change(cx, delta, u8::from(science));
		} else {
			*rate_mut(cx.gs, me, science) += delta;
			economy(cx);
			let (other, rate) = (
				*rate_mut(cx.gs, me, !science),
				*rate_mut(cx.gs, me, science),
			);
			if other + rate > 10 {
				*rate_mut(cx.gs, me, !science) = 10 - rate;
				economy(cx);
			}
			let (tax, other, rate) = (
				cx.gs.players[me as usize].tax_rate,
				*rate_mut(cx.gs, me, !science),
				*rate_mut(cx.gs, me, science),
			);
			if tax + other + rate > 10 {
				cx.gs.players[me as usize].tax_rate = 10 - other - rate;
				economy(cx);
			}
		}
	}
}

/// civ3remaster.ini's starting rates taken by the screen player, where its
/// first turn of a new game is played on this machine: science moved, then
/// luxury, as the sliders move them, to what its government's cap leaves of
/// them (`start_rates_within`). The defaults, the game's own starting
/// rates, move nothing. New code with no original address.
pub fn take_start_rates(cx: &mut UiCx<'_>) {
	let me = bit(screen_player(cx));
	if cx.ui.start_rates_pending & me == 0 {
		return;
	}
	cx.ui.start_rates_pending &= !me;
	let config = civ3_io::config::current();
	let defaults = civ3_io::config::Config::default();
	if (config.start_science, config.start_luxury)
		== (defaults.start_science, defaults.start_luxury)
	{
		return;
	}
	let p = screen_player(cx) as usize;
	let government = cx.gs.players[p].government;
	let cap = scenario::government(cx.gs, government).rate_cap;
	let (science, luxury) =
		start_rates_within(cap, config.start_science / 10, config.start_luxury / 10);
	let science = science - cx.gs.players[p].science_rate;
	if science != 0 {
		move_rate(cx, science, true);
	}
	// A network game's move applies only when its message comes back, but a
	// new player's luxury is too low for the science's move to lower it.
	let luxury = luxury - cx.gs.players[p].luxury_rate;
	if luxury != 0 {
		move_rate(cx, luxury, false);
	}
}

/// The science and luxury, in tenths, that a cap of `cap` leaves of the
/// starting rates asked for, as limit_rates leaves rates at the start of a
/// turn: each held to the cap, then taxes, science and luxury raised in
/// turn, each to the cap, until the three make the whole. Lowering a
/// slider puts the difference into taxes whatever their cap, so moving
/// straight to the rates asked for could start the first turn with taxes
/// over the cap, whose income the next turn would collect before
/// limit_rates takes them down.
fn start_rates_within(cap: i32, science: i32, luxury: i32) -> (i32, i32) {
	let mut rates = [10 - science - luxury, science, luxury].map(|rate| rate.min(cap));
	let mut sum: i32 = rates.iter().sum();
	while sum < 10 {
		let Some(rate) = rates.iter_mut().find(|rate| **rate < cap) else {
			break;
		};
		*rate += 1;
		sum += 1;
	}
	(rates[1], rates[2])
}

/// The player's science rate, or its luxury rate.
fn rate_mut(gs: &mut GameState, player: i32, science: bool) -> &mut i32 {
	let p = &mut gs.players[player as usize];
	if science {
		&mut p.science_rate
	} else {
		&mut p.luxury_rate
	}
}

/// The icon of what a city builds at (x, y): its unit's or its
/// improvement's; none for another order.
pub fn city_draw_order_icon(cx: &mut UiCx<'_>, city: CityRef, surface: SurfaceAt, x: i32, y: i32) {
	let order = cx.gs.cities[city].order;
	let sprite = match order.r#type {
		2 => {
			let icon = scenario::unit_type(cx.gs, order.id).icon;
			unit_icon(cx, icon)
		}
		1 => {
			let form = cx.ui.city_form.id;
			Some(CityForm::building_icon(cx, form, order.id, false))
		}
		_ => return,
	};
	if let Some(sprite) = sprite {
		draw_sprite(cx, sprite, surface, x, y);
	}
}

/// The player slots: the barbarians' and the 31 players'.
const PLAYER_SLOTS: u32 = 32;

/// A yield summed over the cities of the player's id.
fn cities_sum(gs: &GameState, owner: i32, r#yield: u32) -> i32 {
	let id = gs.players[owner as usize].id;
	(0..=gs.city_list.last)
		.filter_map(|k| gs.city_list.object(k))
		.map(|city| &gs.cities[city])
		.filter(|city| i32::from(city.owner) == id)
		.fold(0, |sum, city| {
			sum.wrapping_add(city.yields[r#yield as usize])
		})
}

/// Whether the player of slot `k` is in the game.
fn slot_in_game(gs: &GameState, k: u32) -> bool {
	gs.game.player_bits >> (gs.players[k as usize].id & 31) & 1 != 0
}

/// The interest that the player's small wonders of flag 8 pay: a
/// twentieth of the treasury each, at most 50.
pub fn player_small_wonder_income(gs: &mut GameState, player: i32) -> i32 {
	let count = Player::count_wonders_with_small_flag(gs, player, 8, None);
	let p = &gs.players[player as usize];
	let treasury = p.gold_rest.wrapping_add(p.gold_key);
	(count.wrapping_mul(treasury) / 20).min(0x32)
}

/// The tribute that the players in the game pay the player.
pub fn player_tribute_income(gs: &mut GameState, player: i32) -> i32 {
	let owner_id = gs.players[player as usize].id;
	(1..PLAYER_SLOTS)
		.filter(|&k| slot_in_game(gs, k))
		.fold(0, |sum: i32, k| {
			sum.wrapping_add(gs.players[k as usize].unknown_e30[owner_id as usize])
		})
}

/// The luxuries its cities spend.
pub fn player_cities_luxury_upkeep(gs: &mut GameState, player: i32) -> i32 {
	cities_sum(gs, player, City::LUXURY)
}

/// What the player spends a turn: its cities' science, luxuries and
/// corruption, its improvements' upkeep, its units' beyond what its
/// government keeps for free, and the tribute it pays.
pub fn player_total_costs(gs: &mut GameState, player: i32) -> i32 {
	let cities = cities_sum(gs, player, City::SCIENCE)
		.wrapping_add(cities_sum(gs, player, City::LUXURY))
		.wrapping_add(cities_sum(gs, player, City::CORRUPTION));
	let government = gs.players[player as usize].government;
	let mut units = 0;
	if gs.players[player as usize].city_count != 0 {
		// Unit support writes the per-unit cost through the caller's local.
		let mut support = 0;
		let mut free = 0;
		let id = gs.players[player as usize].id;
		unit_support(gs, id, government, &mut support, &mut free);
		let over = |gs: &mut GameState| {
			gs.players[player as usize]
				.unit_count
				.wrapping_sub(Player::maintenance_free_units(gs, player))
				.wrapping_sub(Player::free_unit_count(gs, player, government))
				.wrapping_mul(support)
		};
		if over(gs) > 0 {
			units = over(gs);
		}
	}
	let total = cities
		.wrapping_add(Player::improvements_maintenance(gs, player, government))
		.wrapping_add(units);
	let tribute = (1..PLAYER_SLOTS)
		.filter(|&k| slot_in_game(gs, k))
		.fold(0, |sum: i32, k| {
			sum.wrapping_add(gs.players[player as usize].unknown_e30[k as usize])
		});
	tribute.wrapping_add(total)
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn slider_rates_are_clamped_to_the_ten() {
		assert_eq!(rate_at(0x23b - 40, 16), 0);
		assert_eq!(rate_at(0x23b, 16), 0);
		assert_eq!(rate_at(0x23b + 16 * 4, 16), 4);
		assert_eq!(rate_at(0x23b + 17 * 4 + 16, 17), 4);
		assert_eq!(rate_at(0x23b + 16 * 30, 16), 10);
	}

	#[test]
	fn start_rates_within_the_cap() {
		// The stock rules' cap of the whole: as asked.
		assert_eq!(start_rates_within(10, 8, 1), (8, 1));
		assert_eq!(start_rates_within(10, 0, 0), (0, 0));
		assert_eq!(start_rates_within(10, 0, 10), (0, 10));
		// Science over the cap, which taxes take the rest of.
		assert_eq!(start_rates_within(6, 8, 1), (6, 1));
		// Taxes over the cap, which science takes the rest of.
		assert_eq!(start_rates_within(6, 2, 0), (4, 0));
		// Both, then luxury too: at most 40% each.
		assert_eq!(start_rates_within(4, 8, 1), (4, 2));
		// No three rates of the cap make the whole: all at the cap.
		assert_eq!(start_rates_within(3, 8, 1), (3, 3));
	}

	#[test]
	fn buttons_help_is_left_of_their_boxes() {
		let r#box = UiRect {
			left: 0x28a,
			top: 0xb7,
			right: 0x31c,
			bottom: 0xd1,
		};
		assert!(over_left_of(&r#box, 0x28a - 0x20, 0xb8));
		assert!(!over_left_of(&r#box, 0x28a - 0xa, 0xb8));
		assert!(!over_left_of(&r#box, 0x28a - 0x5a, 0xb8));
		assert!(!over_left_of(&r#box, 0x28a - 0x20, 0xb7 + 0x16));
	}
}
