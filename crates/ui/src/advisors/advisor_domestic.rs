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
	civ3_base::string!(pub str_gcon_governments = b"GCON_Governments");
	civ3_base::string!(pub str_gcon_mobilization = b"GCON_Mobilization");
	civ3_base::string!(pub str_gcon_commerce = b"GCON_Commerce");
	civ3_base::string!(pub str_gcon_food = b"GCON_Food");
	civ3_base::string!(pub str_gcon_happy_faces = b"GCON_Happy_Faces");
	civ3_base::string!(pub str_gcon_maintenance = b"GCON_Maintenance");
	civ3_base::string!(pub str_gcon_research = b"GCON_Research");
	civ3_base::string!(pub str_gcon_shields = b"GCON_Shields");
	civ3_base::string!(pub str_mouseoverleftright = b"mouseoverleft/right");
	civ3_base::string!(pub str_mouseoverright = b"mouseoverright");
	civ3_base::string!(pub str_mousescroll = b"mousescroll");
}

use civ3_base::literals::source::{str_gcon_treasury, str_mouseoverleft, str_none};
use source_literals::*;

/// The window's slots: its rows.
const rows: u32 = 9;

/// The cursor of a city among the screen's cursors (city_cursor_index).
const city_cursor_index: usize = 13;

/// The labels' line of the word "Exit".
const exit_word: u32 = civ3_game::labels::exit_word;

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
	let advisor = advisor_mut(cx, id);
	advisor.dragging[0] = 0;
	advisor.dragging[1] = 0;
}

fn clear_tips(cx: &mut UiCx<'_>, id: WindowId) {
	let advisor = advisor_mut(cx, id);
	for flag in advisor.tips_shown.iter_mut() {
		*flag = 0;
	}
}

fn place_box(r#box: &mut UiRect, left: i32, top: i32, right: i32, bottom: i32) {
	r#box.left = left;
	r#box.top = top;
	r#box.right = right;
	r#box.bottom = bottom;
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

/// What the mouse is over: the region's id, -1 where it is over none.
fn region_id_at(cx: &UiCx<'_>, id: WindowId, x: i32, y: i32) -> i32 {
	// The id, which the map fills through a pointer to it; the call goes
	// below it.
	let mut region = 0u32;
	let mut detail = 0u32;
	let found = region_map_at(&advisor(cx, id).regions, x, y, &mut region, &mut detail);
	if found == -1 { -1 } else { region as i32 }
}

fn screen_owner(cx: &UiCx<'_>) -> i32 {
	screen_player(cx)
}

fn may_mobilize(cx: &UiCx<'_>) -> bool {
	Player::knows_tech_with_flags(cx.gs, screen_owner(cx), 0x20)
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

fn sound_if_on(cx: &mut UiCx<'_>, name: &[u8]) {
	if feedback_on(cx.es) != 0 {
		feedback_play(name);
	}
}

fn stop_if_on(cx: &mut UiCx<'_>) {
	if feedback_on(cx.es) != 0 {
		feedback_stop(str_mousescroll.get());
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
			cx.ui.cursor_sprites[city_cursor_index],
			cx.ui.cursor_hot_x[city_cursor_index],
			cx.ui.cursor_hot_y[city_cursor_index],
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
	let rect = &mut advisor_mut(cx, id).tip_box;
	rect.left = left;
	rect.top = top;
	rect.right = left + 0x14;
	rect.bottom = top + 0xa;
	*rect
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
			civ3_base::vtable!(domestic_advisor_vtable),
			civ3_base::vtable!(domestic_advisor_part_vtable),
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
			civ3_base::vtable!(domestic_advisor_vtable),
			civ3_base::vtable!(domestic_advisor_part_vtable),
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
			for label in advisor.labels.iter_mut() {
				label.data_mut()[0] = 0;
			}
			advisor.first_city = 0;
			advisor.city_count = 0;
			for k in 0..512 {
				advisor.city_ids[k] = -1;
			}
			advisor.row_font = font;
		}
		let mut y = 0x131;
		for k in 0..rows {
			{
				let advisor = advisor_mut(cx, id);
				let row = &mut advisor.row_boxes[k as usize];
				row.left = 0x60;
				row.top = y;
				row.right = 0xf1;
				row.bottom = y + 0x25;
				let order = &mut advisor.order_boxes[k as usize];
				order.left = 0x258;
				order.top = y;
				order.right = 0x366;
				order.bottom = y + 0x25;
			}
			let es = &mut *cx.es;
			let regions = &mut cx.ui.windows.part_mut::<DomesticAdvisor>(id).regions;
			region_map_add(es, regions, k as i32, 0, 0x60, y, 0x91, 0x25, None);
			y += 0x2d;
		}
		clear_tips(cx, id);
		{
			let advisor = advisor_mut(cx, id);
			for k in 0..0xf {
				advisor.ascending[k] = 1;
				advisor.sorted_ascending[k] = 1;
			}
			advisor.sorted_ascending[0] = 0;
			advisor.column = 9;
			advisor.sorted_column = 9;
			advisor.ascending[0] = 0;
			advisor.ascending[9] = 0;
			advisor.sorted_ascending[9] = 0;
			place_box(&mut advisor.government_box, 0x28a, 0xb7, 0x31c, 0xd1);
			place_box(&mut advisor.mobilize_box, 0x28a, 0xd1, 0x352, 0xe7);
			advisor.panel_highlighted[0] = 0;
			advisor.panel_highlighted[1] = 0;
			advisor.hovered_panel = 0;
			advisor.plus_art = None;
			advisor.minus_art = None;
			for k in 0..3 {
				advisor.button_art[k] = None;
			}
			advisor.tip_row = -1;
		}
		clear_dragging(cx, id);
		{
			let advisor = advisor_mut(cx, id);
			advisor.tip_citizen = -1;
			// The sliders' arrows' boxes and their tracks.
			place_box(&mut advisor.arrow_boxes[0], 0x2df, 0x6f, 0x2eb, 0x7b);
			place_box(&mut advisor.arrow_boxes[1], 0x233, 0x72, 0x23f, 0x78);
			place_box(&mut advisor.arrow_boxes[2], 0x2df, 0x7e, 0x2eb, 0x8a);
			place_box(&mut advisor.arrow_boxes[3], 0x233, 0x81, 0x23f, 0x87);
			place_box(&mut advisor.science_track, 0x23b, 0x57, 0x2e9, 0x6e);
			place_box(&mut advisor.luxury_track, 0x23b, 0x86, 0x2e9, 0x9d);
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
	pub fn key_down(cx: &mut UiCx<'_>, id: WindowId, a0: u32, key: i32) -> u32 {
		let top = i32::from(advisor(cx, id).first_city);
		if key == 0x26 || key == 0x68 {
			if top > 0 {
				advisor_mut(cx, id).first_city = (top - 1) as u16 as i16;
				DomesticAdvisor::draw_government(cx, id);
				refresh(cx, id);
			}
			return 1;
		}
		if key == 0x28 || key == 0x62 {
			if top + (rows as i32) < i32::from(advisor(cx, id).city_count) {
				advisor_mut(cx, id).first_city = (top + 1) as u16 as i16;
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
			let government = cx.gs.players[screen_owner(cx) as usize].government;
			let name = scenario::government(cx.gs, government).name.view().to_vec();
			press_button(cx, id, government_box, Some(name));
			let main = cx.ui.main_screen.id;
			MainScreen::confirm_revolution(cx, main);
		}
		let mobilize_box = advisor(cx, id).mobilize_box;
		if in_box(&mobilize_box, x, y) && may_mobilize(cx) {
			let mobilized = cx.gs.players[screen_owner(cx) as usize].mobilized;
			let text = match mobilized {
				0 => Some(label(cx, id, 51)),
				1 => Some(label(cx, id, 52)),
				_ => None,
			};
			press_button(cx, id, mobilize_box, text);
			let main = cx.ui.main_screen.id;
			MainScreen::m_key(cx, main);
		}
		let region = region_id_at(cx, id, x, y);
		if region != -1 {
			let held = row_id(cx, id, region);
			if held != -1
				&& let Some(city) = city_at(cx, held)
			{
				dispatch::close(cx, id);
				City::zoom_to(&mut cx.rules(), city, 0x70);
			}
		} else {
			for row in 0..rows as i32 {
				let Some(city) = city_at(cx, row_id(cx, id, row)) else {
					continue;
				};
				let mut order = advisor(cx, id).order_boxes[row as usize];
				let index = city_citizen_at(cx, city, x, y, &mut order);
				advisor_mut(cx, id).order_boxes[row as usize] = order;
				if index == -1 {
					continue;
				}
				// city_citizen_at gives the index of a citizen the city's
				// list holds; a call without one, where the original would pass
				// null, is left out.
				let citizen = if index >= 0 {
					citizen_at(cx, city, index)
				} else {
					None
				};
				if let Some(citizen) = citizen {
					city_cycle_specialist_type(cx, city, x, y, citizen, Some(id));
				}
			}
		}
		// Without a city the sliders are not drawn, so the original's tracks
		// moved a rate unseen; its sliders' arrows already refuse then.
		let has_city = advisor(cx, id).city_count > 0;
		let science_track = advisor(cx, id).science_track;
		if in_box(&science_track, x, y) {
			let now = cx.gs.players[screen_owner(cx) as usize].science_rate;
			let rate = rate_at(x, 16);
			if now != rate && has_city {
				DomesticAdvisor::set_science(cx, id, rate - now);
			}
			return;
		}
		let luxury_track = advisor(cx, id).luxury_track;
		if in_box(&luxury_track, x, y) {
			let now = cx.gs.players[screen_owner(cx) as usize].luxury_rate;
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
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let x = a0 as i32;
		let y = a1 as i32;
		for row in 0..rows as i32 {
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
				let citizen = if index >= 0 {
					citizen_at(cx, city, index)
				} else {
					None
				};
				if let Some(citizen) = citizen {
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
			let region = region_id_at(cx, id, x, y);
			if region == -1 {
				continue;
			}
			let held = row_id(cx, id, region);
			if held == -1 {
				continue;
			}
			let Some(chosen) = city_at(cx, held) else {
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
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let x = a0 as i32;
		let y = a1 as i32;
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
					str_mouseoverleftright.get()
				} else {
					str_mouseoverright.get()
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
					feedback_play(str_mouseoverleft.get());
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
				sound_if_on(cx, str_mouseoverleft.get());
			}
			let advisor = advisor_mut(cx, id);
			advisor.panel_highlighted[0] = u8::from(first);
			advisor.panel_highlighted[1] = u8::from(second);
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
		let mut row = 0;
		while !over && row < rows as i32 {
			let this_row = row;
			row += 1;
			let mut order = advisor(cx, id).order_boxes[this_row as usize];
			if advisor(cx, id).tip_row != this_row
				&& (x < order.left || x > order.right || y > order.bottom || y < order.top)
			{
				continue;
			}
			let Some(city) = city_at(cx, row_id(cx, id, this_row)) else {
				continue;
			};
			let index = city_citizen_at(cx, city, x, y, &mut order);
			advisor_mut(cx, id).order_boxes[this_row as usize] = order;
			if index < 0 {
				continue;
			}
			let before = advisor(cx, id).tip_citizen;
			over = true;
			advisor_mut(cx, id).tip_row = this_row;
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
					feedback_play(str_mouseoverright.get());
				}
			}
		}
		// A slider dragged.
		let owner = screen_owner(cx);
		for science in [true, false] {
			let k = if science { 0 } else { 1 };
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
		let region = region_id_at(cx, id, x, y);
		if region != -1 {
			let row = i32::from(advisor(cx, id).first_city) + region;
			if row < i32::from(advisor(cx, id).city_count) {
				advisor_mut(cx, id).hovered_row = row;
				if advisor(cx, id).sounded_row != row {
					say_again(cx, id);
					sound_if_on(cx, str_mouseoverleftright.get());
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
			let mut found = rows;
			if x > 0x32a && x < 0x39d {
				for row in 0..rows {
					if city_at(cx, row_id(cx, id, row as i32)).is_none() {
						continue;
					}
					let top = advisor(cx, id).order_boxes[row as usize].top;
					if top < y && top + 0x23 > y {
						found = row;
						break;
					}
				}
			}
			if found == rows {
				advisor_mut(cx, id).hovered_order = -1;
			} else if advisor(cx, id).hovered_order != found as i32 {
				sound_if_on(cx, str_mouseoverright.get());
				advisor_mut(cx, id).hovered_order = found as i32;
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
		const columns: [(i32, i32, i32, i32, u32); 7] = [
			(0xf1, 0x117, 0, 0x12, 30),
			(0x11b, 0x141, 1, 0x14, 31),
			(0x1b9, 0x1df, 2, 0xa, 32),
			(0x14c, 0x172, 3, 0xa, 33),
			(0x18f, 0x1b5, 5, 0xa, 35),
			(0x1e5, 0x20b, 6, 0xa, 36),
			(0x210, 0x236, 7, 0xa, 37),
		];
		for (lo, hi, index, back, text) in columns {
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
			sound_if_on(cx, str_mousescroll.get());
		}
		let luxury_box = advisor(cx, id).luxury_box;
		if in_box(&luxury_box, x, y) {
			advisor_mut(cx, id).dragging[1] = 1;
			sound_if_on(cx, str_mousescroll.get());
		}
	}

	/// The left button let go: no slider dragged.
	pub fn release_drag(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		clear_dragging(cx, id);
		stop_if_on(cx);
	}

	/// Its scroll bar moved: the list's top.
	pub fn scrolled(cx: &mut UiCx<'_>, id: WindowId, which: i32, position: i32) {
		advisor_mut(cx, id).first_city = position as u16 as i16;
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
				open(cx, str_gcon_food.get());
			}
			if x > 0x114 && x < 0x141 {
				open(cx, str_gcon_shields.get());
			}
			if x > 0x145 && x < 0x172 {
				open(cx, str_gcon_commerce.get());
			}
			if x > 0x18f && x < 0x1b5 {
				open(cx, str_gcon_maintenance.get());
			}
			if x > 0x1b9 && x < 0x1df {
				open(cx, str_gcon_happy_faces.get());
			}
			if x > 0x1e5 && x < 0x20b {
				open(cx, str_gcon_research.get());
			}
			if x > 0x210 && x < 0x236 {
				open(cx, str_gcon_treasury.get());
			}
			return;
		}
		let (government_box, mobilize_box) = {
			let a = advisor(cx, id);
			(a.government_box, a.mobilize_box)
		};
		if over_left_of(&government_box, x, y) {
			return open(cx, str_gcon_governments.get());
		}
		if over_left_of(&mobilize_box, x, y) {
			open(cx, str_gcon_mobilization.get());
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
			for k in 0..3 {
				let plus = advisor_mut(cx, id).plus_art.take();
				release_array(cx, plus);
				let minus = advisor_mut(cx, id).minus_art.take();
				release_array(cx, minus);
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
				advisor.first_city = (advisor.first_city as u16).wrapping_sub(1) as i16;
				refresh(cx, id);
			}
		} else if delta < 0 && position < i32::from(advisor(cx, id).city_count) - rows as i32 {
			let advisor = advisor_mut(cx, id);
			advisor.first_city = (advisor.first_city as u16).wrapping_add(1) as i16;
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
		if advisor(cx, id).city_count as u16 == 0 {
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
		let surplus = cx.gs.cities[city].yields[City::food_surplus as usize];
		if surplus > 1 {
			let (l42, l41) = (label(cx, id, 42), label(cx, id, 41));
			param_text(cx, 1, &l42);
			param_text(cx, 3, &l41);
			cx.ui.windows.part_mut::<AdvisorsForm>(form).mood = 0;
		}
		if cx.gs.cities[city].yields[City::food_surplus as usize] > 0 {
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
		param_text(cx, 4, str_none.get());
		// The city's size level: 0 or 1 within the second's most, else 2.
		let size = cx.gs.cities[city].population.size;
		let most = cx.gs.scenario.rules.city_level_max_size;
		let mut level = 2;
		if size <= most[1] {
			level = if size > most[0] { 1 } else { 0 };
		}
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
					if flags & Building::allows_city_level_2 != 0 {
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
		let count = advisor(cx, id).city_count as u16 as i16;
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
		let mood = |cx: &UiCx<'_>, m: i32| City::citizens_in_mood(cx.gs, city, m);
		let form = advisors(cx);
		let line;
		let unhappy = mood(cx, 2);
		if mood(cx, 0) > unhappy {
			line = 46;
		} else {
			let unhappy_again = mood(cx, 2);
			if mood(cx, 0) < unhappy_again {
				let l47 = label(cx, id, 47);
				param_text(cx, 2, &l47);
				cx.ui.windows.part_mut::<AdvisorsForm>(form).mood = 2;
				return true;
			}
			line = 48;
		}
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
		let owner = screen_owner(cx);
		let science_icon = domestic_icon(cx, 0);
		let luxury_icon = domestic_icon(cx, 11);
		let place = |cx: &mut UiCx<'_>,
		             science: bool,
		             rate: i32,
		             icon: SpriteRef,
		             top: i32,
		             bottom: i32| {
			let x = rate * 16 + 0x23b;
			let (width, height) = {
				let sprite = &cx.es.sprites[icon];
				(sprite.width, sprite.height)
			};
			let advisor = advisor_mut(cx, id);
			let rect = if science {
				&mut advisor.science_box
			} else {
				&mut advisor.luxury_box
			};
			place_box(rect, x, top, x + width, height + bottom);
		};
		let (science_rate, luxury_rate) = {
			let p = &cx.gs.players[owner as usize];
			(p.science_rate, p.luxury_rate)
		};
		place(cx, true, science_rate, science_icon, 0x57, 0x57);
		place(cx, false, luxury_rate, luxury_icon, 0x83, 0x86);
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
		let (science_box, luxury_box) = {
			let a = advisor(cx, id);
			(a.science_box, a.luxury_box)
		};
		draw_sprite(
			cx,
			science_icon,
			surface,
			science_box.left,
			(science_box.top as u32).wrapping_sub(6) as i32,
		);
		draw_sprite(cx, luxury_icon, surface, luxury_box.left, luxury_box.top);
	}

	/// The list's rows: each city's name, its food, shields and commerce
	/// (each with what it loses), its upkeep, its moods, its science and
	/// luxuries, its citizens, and what it builds and in how many turns.
	pub fn draw_cities(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		// The line's text (a local of the original's that draws get
		// pointers to) and what the city builds, which the turns' function
		// gets a pointer to, where the original's frame has them; those
		// calls go below them.
		let mut line = FixedString::<0x104>::new();
		let mut order = CityOrder::default();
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
			if id_at == -1 || row >= rows {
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
				&number(yields[City::food_eaten as usize]),
				x,
				y,
			);
			style(cx, surface, 0x80003924);
			line_at(
				cx,
				&mut line,
				&number(yields[City::food_surplus as usize]),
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
				&number(yields[City::shield_waste as usize]),
				x,
				y,
			);
			style(cx, surface, 0x800014d2);
			line_at(
				cx,
				&mut line,
				&number(yields[City::shields_net as usize]),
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
				&number(yields[City::corruption as usize]),
				x,
				y,
			);
			style_black(cx, surface);
			line_at(
				cx,
				&mut line,
				&number(yields[City::commerce_net as usize]),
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
			let content = City::citizens_in_mood(cx.gs, city, 0) as u32 as i32;
			style(cx, surface, 0x80002239);
			line_right(cx, &mut line, &number(content), x, y);
			let happy = City::citizens_in_mood(cx.gs, city, 1) as u32 as i32;
			line_at(cx, &mut line, &number(happy), row_font, x + 4, y);
			x += 0x2a;
			style(cx, surface, 0x80004891);
			let science = City::net_commerce(cx.gs, city, 1, true) as u32 as i32;
			line_centered(cx, &mut line, &number(science), x, y);
			x += 0x2c;
			style(cx, surface, 0x800041e0);
			let luxury = City::net_commerce(cx.gs, city, 2, false) as u32 as i32;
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
			if kind == City::improvement {
				let name = scenario::building(cx.gs, which).name.view().to_vec();
				temp_append_at(cx, &name);
			} else if kind == City::unit {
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
			order.id = which;
			order.r#type = kind;
			let turns = |cx: &mut UiCx<'_>, order: &mut CityOrder| {
				City::order_turns(cx.gs, city, order, true) as u32 as i32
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
		let player = screen_owner(cx);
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
		let government = cx.gs.players[screen_owner(cx) as usize].government;
		let improvements = Player::improvements_maintenance(cx.gs, player, government);
		cost_line(cx, f, y, improvements, 7);
		y += height(cx, f) * 2 - 2;
		let government = cx.gs.players[screen_owner(cx) as usize].government;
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
		let word;
		if income < 0 {
			style(cx, surface, 0x80007464);
			word = 13;
		} else if income == 0 {
			style_black(cx, surface);
			word = 12;
		} else {
			style(cx, surface, 0x80000de5);
			word = 11;
		}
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
			let p = &cx.gs.players[screen_owner(cx) as usize];
			(p.gold_rest as u32).wrapping_add(p.gold_key as u32) as i32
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
		let research = cx.gs.players[screen_owner(cx) as usize].research;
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
		{
			let advisor = advisor_mut(cx, id);
			let sorted = advisor.column;
			advisor.sorted_column = sorted;
			advisor.sorted_ascending[sorted as usize] = advisor.ascending[sorted as usize];
		}
		let mut order = [0i16; 0x200];
		// Selection by the column; `chosen` stays the last where no city's
		// value reaches the bound, and starts at 0 rather than an unset
		// local where none does at all.
		let mut chosen = 0i32;
		for out in 0..count {
			let ascending = |cx: &UiCx<'_>| {
				let a = advisor(cx, id);
				a.ascending[a.column as usize] == 1
			};
			let mut bound = if ascending(cx) { -9999 } else { 9999 };
			let mut best = -1i32;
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
				let column = advisor(cx, id).column;
				let up = ascending(cx);
				let passes = |v: i32, bound: i32| if up { v >= bound } else { v <= bound };
				let candidate_id = cx.gs.cities[candidate].id;
				let take = |best: &mut i32, chosen: &mut i32| {
					*best = candidate_id;
					*chosen = k;
				};
				let yields = cx.gs.cities[candidate].yields;
				let by_field = |v: i32, best: &mut i32, chosen: &mut i32, bound: &mut i32| {
					if passes(v, *bound) {
						take(best, chosen);
						*bound = v;
					}
				};
				match column {
					0 => {
						if best == -1 {
							best = candidate_id;
							chosen = k;
						} else {
							let other = city_at(cx, best).expect("the best city is listed");
							let (a, b) = (
								&cx.gs.cities[candidate].founded,
								&cx.gs.cities[other].founded,
							);
							let later = if up {
								date_before(a, b)
							} else {
								culture_date_after(a, b)
							};
							if !later {
								best = candidate_id;
								chosen = k;
							}
						}
					}
					1 => by_field(yields[3], &mut best, &mut chosen, &mut bound),
					2 => by_field(yields[4], &mut best, &mut chosen, &mut bound),
					3 => by_field(yields[5], &mut best, &mut chosen, &mut bound),
					4 => {
						let upkeep = cx.gs.cities[candidate].upkeep;
						by_field(upkeep, &mut best, &mut chosen, &mut bound)
					}
					// A call's value that passes is asked for again, and that
					// one kept.
					5 | 6 | 7 | 0xe => {
						let evaluate = |cx: &mut UiCx<'_>| match column {
							5 => City::citizens_in_mood(cx.gs, candidate, 0),
							6 => City::net_commerce(cx.gs, candidate, 1, true),
							7 => City::net_commerce(cx.gs, candidate, 2, false),
							_ => City::citizens_in_mood(cx.gs, candidate, 1),
						};
						if passes(evaluate(cx), bound) {
							best = candidate_id;
							chosen = k;
							bound = evaluate(cx);
						}
					}
					8 => {
						let size = cx.gs.cities[candidate].population.size;
						by_field(size, &mut best, &mut chosen, &mut bound)
					}
					9 => {
						if best == -1 {
							best = candidate_id;
							chosen = k;
						} else {
							let other = city_at(cx, best).expect("the best city is listed");
							let compared = civ3_base::crt::strings::compare_ignoring_case(
								cx.gs.cities[candidate].name.view(),
								cx.gs.cities[other].name.view(),
							);
							if if up { compared >= 0 } else { compared <= 0 } {
								best = candidate_id;
								chosen = k;
							}
						}
					}
					0xa => {
						// By what it builds: kind, then which of it.
						let production = cx.gs.cities[candidate].order;
						let (kind, which) = (production.r#type, production.id);
						let better = if up {
							kind > order_kind || (kind == order_kind && which >= order_id)
						} else {
							kind < order_kind || (kind == order_kind && which <= order_id)
						};
						if order_kind == 0 || better {
							best = candidate_id;
							chosen = k;
							order_id = which;
							order_kind = kind;
						}
					}
					0xb => by_field(yields[0], &mut best, &mut chosen, &mut bound),
					0xc => by_field(yields[1], &mut best, &mut chosen, &mut bound),
					0xd => by_field(yields[2], &mut best, &mut chosen, &mut bound),
					_ => {}
				}
			}
			advisor_mut(cx, id).city_ids[chosen as usize] = -1;
			order[out as usize] = best as i16;
		}
		let advisor = advisor_mut(cx, id);
		for k in 0..count {
			advisor.city_ids[k as usize] = order[k as usize];
		}
	}

	/// The list made anew of the screen player's cities, by their order in
	/// the game's list; its top kept within it.
	pub fn list_cities(cx: &mut UiCx<'_>, id: WindowId) {
		{
			let advisor = advisor_mut(cx, id);
			advisor.city_count = 0;
			for k in 0..512 {
				advisor.city_ids[k] = -1;
			}
		}
		let screen = screen_player(cx);
		let mut k = 0;
		while k <= cx.gs.city_list.last {
			if let Some(city) = cx.gs.city_list.object(k)
				&& i32::from(cx.gs.cities[city].owner) == screen
			{
				let advisor = advisor_mut(cx, id);
				let n = i32::from(advisor.city_count);
				// A player of more than the list's 512 cities, which the
				// game's limit keeps them under, would write past it.
				if let Some(slot) = advisor.city_ids.get_mut(n as u32 as usize) {
					*slot = k as i16;
				}
				advisor.city_count = (n + 1) as u16 as i16;
			}
			k += 1;
		}
		// The list's top kept within it; with fewer than its rows' cities
		// the top goes below 0, as the original has it.
		let advisor = advisor_mut(cx, id);
		if advisor.first_city == 0 {
			return;
		}
		let n = i32::from(advisor.city_count);
		if n < rows as i32 {
			advisor.first_city = 0;
		}
		if n < i32::from(advisor.first_city) + rows as i32 {
			advisor.first_city = (n - rows as i32) as u16 as i16;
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
		const arrow_order: [usize; 4] = [0, 2, 1, 3];
		for k in 0..4 {
			let (r#box, button, sprites) = {
				let a = advisor(cx, id);
				let sprites = if k % 2 != 0 {
					a.plus_art.clone()
				} else {
					a.minus_art.clone()
				};
				(a.arrow_boxes[k], a.arrows[arrow_order[k]].id, sprites)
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
		let images = &mut cx.ui.windows.part_mut::<Button>(close).images;
		for (i, image) in images.iter_mut().enumerate() {
			*image = Some(sprites[i]);
		}
		temp_clear(cx);
		let exit = civ3_game::state::labels::get(cx.gs, cx.es, exit_word)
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
				a.button_art[if a.panel_highlighted[panel] != 0 {
					1
				} else {
					0
				}]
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
		let me = screen_owner(cx);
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
			let mobilized = cx.gs.players[me as usize].mobilized;
			if mobilized == 0 {
				let state = label(cx, id, 51);
				temp_append_at(cx, &state);
			} else if mobilized == 1 {
				let state = label(cx, id, 52);
				temp_append_at(cx, &state);
			}
			text(cx, mobilize_box);
		}
		let bar = advisor(cx, id).scroll_bar.id;
		let (first, count) = {
			let a = advisor(cx, id);
			(i32::from(a.first_city), i32::from(a.city_count))
		};
		if first < 1 && count <= first + rows as i32 {
			dispatch::close(cx, bar);
			return;
		}
		ScrollBar::set_range(cx, bar, 0, count - rows as i32);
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
	let count = advisor(cx, id).city_count as u16;
	let mut row = advisor(cx, id).hovered_row as u32;
	if row == 0xffffffff {
		row = if count != 0 {
			(cx.es.rand.rand() as i32 % i32::from(count)) as u32
		} else {
			0
		};
		row &= 0xffff;
	}
	let held = listed(cx, id, row as i32).map_or(-1, i32::from);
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
fn move_rate(cx: &mut UiCx<'_>, delta: i32, science: bool) {
	let mut delta = delta;
	let me = |cx: &UiCx<'_>| screen_player(cx);
	let economy = |cx: &mut UiCx<'_>| {
		let p = me(cx);
		Player::recompute_economy(cx.gs, p);
	};
	let now = *rate_mut(cx.gs, me(cx), science);
	let government = cx.gs.players[me(cx) as usize].government;
	let cap = scenario::government(cx.gs, government).rate_cap;
	let network = is_multiplayer(cx.gs);
	if delta < 1 {
		let down = if -delta != now && now <= -delta {
			now
		} else {
			-delta
		};
		if network {
			crate::net::senders::send_rate_change(cx, -down, u8::from(science));
		} else {
			*rate_mut(cx.gs, me(cx), science) -= down;
			economy(cx);
			cx.gs.players[me(cx) as usize].tax_rate += down;
			economy(cx);
		}
	} else {
		if cap < now + delta {
			delta = cap - now;
		}
		if network {
			crate::net::senders::send_rate_change(cx, delta, u8::from(science));
		} else {
			*rate_mut(cx.gs, me(cx), science) += delta;
			economy(cx);
			let (other, rate) = (
				*rate_mut(cx.gs, me(cx), !science),
				*rate_mut(cx.gs, me(cx), science),
			);
			if other + rate > 10 {
				*rate_mut(cx.gs, me(cx), !science) = 10 - rate;
				economy(cx);
			}
			let p = me(cx);
			let (tax, other, rate) = (
				cx.gs.players[p as usize].tax_rate,
				*rate_mut(cx.gs, p, !science),
				*rate_mut(cx.gs, p, science),
			);
			if tax + other + rate > 10 {
				cx.gs.players[p as usize].tax_rate = 10 - other - rate;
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
	let (kind, which) = (order.r#type, order.id);
	let sprite = if kind == 2 {
		let icon = scenario::unit_type(cx.gs, which).icon;
		unit_icon(cx, icon)
	} else if kind == 1 {
		let form = cx.ui.city_form.id;
		Some(CityForm::building_icon(cx, form, which, false))
	} else {
		return;
	};
	if let Some(sprite) = sprite {
		draw_sprite(cx, sprite, surface, x, y);
	}
}

/// The player slots: the barbarians' and the 31 players'.
const player_slots: u32 = 32;

/// A yield summed over the cities of the player's id.
fn cities_sum(gs: &GameState, owner: i32, r#yield: u32) -> u32 {
	let id = gs.players[owner as usize].id;
	let mut sum = 0u32;
	let last = gs.city_list.last;
	for k in 0..=last {
		if let Some(city) = gs.city_list.object(k) {
			let city = &gs.cities[city];
			if i32::from(city.owner) == id {
				sum = sum.wrapping_add(city.yields[r#yield as usize] as u32);
			}
		}
	}
	sum
}

/// The interest that the player's small wonders of flag 8 pay: a
/// twentieth of the treasury each, at most 50.
pub fn player_small_wonder_income(gs: &mut GameState, player: i32) -> i32 {
	let count = Player::count_wonders_with_small_flag(gs, player, 8, None) as u32;
	let p = &gs.players[player as usize];
	let treasury = (p.gold_rest as u32).wrapping_add(p.gold_key as u32);
	let income = count.wrapping_mul(treasury) as i32 / 20;
	if income > 0x32 { 0x32 } else { income }
}

/// The tribute that the players in the game pay the player.
pub fn player_tribute_income(gs: &mut GameState, player: i32) -> i32 {
	let mask = gs.game.player_bits;
	let owner_id = gs.players[player as usize].id;
	let mut sum = 0u32;
	for k in 1..player_slots {
		let other = &gs.players[k as usize];
		if mask >> (other.id & 31) & 1 == 0 {
			continue;
		}
		sum = sum.wrapping_add(other.unknown_e30[owner_id as usize] as u32);
	}
	sum as i32
}

/// The luxuries its cities spend.
pub fn player_cities_luxury_upkeep(gs: &mut GameState, player: i32) -> i32 {
	cities_sum(gs, player, City::luxury) as i32
}

/// What the player spends a turn: its cities' science, luxuries and
/// corruption, its improvements' upkeep, its units' beyond what its
/// government keeps for free, and the tribute it pays.
pub fn player_total_costs(gs: &mut GameState, player: i32) -> i32 {
	let mut total = cities_sum(gs, player, City::science)
		.wrapping_add(cities_sum(gs, player, City::luxury))
		.wrapping_add(cities_sum(gs, player, City::corruption));
	let government = gs.players[player as usize].government;
	let mut units = 0u32;
	if gs.players[player as usize].city_count != 0 {
		// Unit support writes the per-unit cost through the caller's local.
		let mut support = 0;
		let mut free = 0;
		let id = gs.players[player as usize].id;
		unit_support(gs, id, government, &mut support, &mut free);
		let each = support as u32;
		let over = |gs: &mut GameState| {
			let units_there = (gs.players[player as usize].unit_count as u32)
				.wrapping_sub(Player::maintenance_free_units(gs, player) as u32);
			units_there
				.wrapping_sub(Player::free_unit_count(gs, player, government) as u32)
				.wrapping_mul(each)
		};
		if over(gs) as i32 > 0 {
			units = over(gs);
		}
	}
	total = total
		.wrapping_add(Player::improvements_maintenance(gs, player, government) as u32)
		.wrapping_add(units);
	let mask = gs.game.player_bits;
	let mut tribute = 0u32;
	for k in 1..player_slots {
		if mask >> (gs.players[k as usize].id & 31) & 1 != 0 {
			tribute =
				tribute.wrapping_add(gs.players[player as usize].unknown_e30[k as usize] as u32);
		}
	}
	tribute.wrapping_add(total) as i32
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
