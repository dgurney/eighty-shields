//! The city screen's own methods: its close and its walk to the next or
//! previous city of the owner's, the citizens' box laid out for the city's
//! size, the production list's and queue's closing, the queue's changes, the
//! hover over a tile, a citizen and a unit's row, and the screen's parts
//! that its draw draws through them: the header, the stocks, the luxuries,
//! the yields of a tile, the improvements' list and the production's
//! picture.
//!
//! Their colours are RGB555's: the originals ask `JGLSys::screen_mask` (slot 0xb4)
//! for each, even black, which answers 0 (jgl's BufferFormat).

use civ3_base::FixedString;
use civ3_base::crt::format::{Arg, sprintf};
use civ3_base::crt::strings::write_decimal;
use civ3_base::text::cstr;
use civ3_engine::animation::Animation;
use civ3_engine::flc::{Sprite, SpriteRef};
use civ3_engine::pcx::{Buffer, BufferOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::text::text_helpers::sort_by_values;
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::biq::building::Building;
use civ3_game::city::{Citizen, CitizenRef, City, CityRef};
use civ3_game::dates::{append_current_date, say_date};
use civ3_game::engine::graphics::unit_art::AnimationAt;
use civ3_game::game::Game;
use civ3_game::int_vector::vector_out_of_range;
use civ3_game::labels;
use civ3_game::map::map::neighbor_offset;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::player::Leader;
use civ3_game::scenario::Scenario;
use civ3_game::state::scenario;

use crate::city::city_citizens::citizen_set_description;
use crate::city::city_draw::{city_citizen_id, city_draw_population};
use crate::city::tile_yields::draw_tile_yields;
use crate::city_form::{CityManagementWindow, LuxuryEntry, LuxuryList};
use crate::controls::list_box::{
	list_box_attach, list_part_set_fonts, list_set_alternate_text_style,
	list_set_normal_text_style, list_set_selected_text_style,
};
use crate::controls::list_part::list_part_set_bounds_rect;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::ui_styles::font_get;
use crate::controls::window::window_redraw;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::graphics::animation::AnimationPalette;
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::window::window_helpers::{
	jgl_surface_of, surface_bounds, surface_height, surface_width, window_present_pending,
};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::list_box::{
	ClickOnlyListBox, ListBox, ListBoxBase, ListBoxSelect, ListRowDraw, ListRowText,
};
use crate::main_screen::{Console, GameInterface};
use crate::popup::BasePopup;
use crate::source_literals::STR_MOUSEOVERRIGHT;
use crate::state::UiCx;

const STR_ART_CITY_BUILDINGS_LARGE: &[u8] = b"art\\city screen\\buildings-large.pcx";
const STR_ART_CITY_BUILDINGS_SMALL: &[u8] = b"art\\city screen\\buildings-small.pcx";
const STR_UNHAPPINESS_SHARE: &[u8] = b"^%d%% %s";
const STR_UNSIGNED: &[u8] = b"%lu";

const CITIZEN_HEAD_WIDTH: i32 = 49;

// What the city screen's files share: the screen, its city, the person on
// the screen, the controls' test and the sprites' draws.

/// The city screen's window: the global `city_form`.
pub(crate) fn city_form(cx: &UiCx<'_>) -> WindowId {
	cx.ui.city_management.id
}

/// The screen's fields.
pub(crate) fn form<'a>(cx: &'a UiCx<'_>, id: WindowId) -> &'a CityManagementWindow {
	cx.ui.windows.part::<CityManagementWindow>(id)
}

pub(crate) fn form_mut<'a>(cx: &'a mut UiCx<'_>, id: WindowId) -> &'a mut CityManagementWindow {
	cx.ui.windows.part_mut::<CityManagementWindow>(id)
}

/// The city the screen shows, which every caller has where it reads it
/// (the original reads through it unchecked).
#[track_caller]
pub(crate) fn shown_city(cx: &UiCx<'_>, id: WindowId) -> CityRef {
	form(cx, id).city.expect("the city screen shows a city")
}

/// The person on the screen (the main screen's `screen_player`).
pub(crate) fn screen_player(cx: &UiCx<'_>) -> i32 {
	cx.ui
		.windows
		.part::<Console>(cx.ui.console.id)
		.screen_player
}

/// The player's city, or another's for anyone outside a network game with
/// the debug bits' 4, as the draft button's test and the keys and the
/// slots inline it.
pub(crate) fn controls_inline(cx: &mut UiCx<'_>, city: CityRef) -> bool {
	u32::from(cx.gs.cities[city].owner) == screen_player(cx) as u32
		|| (!is_multiplayer(cx.gs) && Game::has_debug_bit(cx.gs, 4))
}

/// `sprite` drawn onto the surface at `at` (none for none) at (x, y),
/// without a palette: the draw's result.
pub(crate) fn draw_sprite(
	cx: &mut UiCx<'_>,
	sprite: SpriteRef,
	at: Option<SurfaceAt>,
	x: u32,
	y: u32,
) -> u32 {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, s| match at {
			None => s.draw(calls, None, x, y, None),
			Some(SurfaceAt::Engine(surface)) => {
				calls.with_surface(surface, |calls, d| s.draw(calls, Some(d), x, y, None))
			}
			Some(SurfaceAt::Form(form)) => {
				let dest = &ui.windows.part::<GraphicWindow>(form).surface;
				s.draw(calls, Some(dest), x, y, None)
			}
		})
	})
}

/// A sprite's fields.
pub(crate) fn sprite<'a>(cx: &'a UiCx<'_>, sprite: SpriteRef) -> &'a Sprite {
	&cx.es.sprites[sprite]
}

/// A rectangle of the screen's boxes.
pub(crate) fn rect(b: [i32; 4]) -> UiRect {
	UiRect {
		left: b[0],
		top: b[1],
		right: b[2],
		bottom: b[3],
	}
}

/// Whether (x, y) is inside the rectangle, its right and bottom edges out
/// (the platform's `Rect::contains`).
pub(crate) fn contains(rect: &UiRect, x: i32, y: i32) -> bool {
	x >= rect.left && x < rect.right && y >= rect.top && y < rect.bottom
}

/// Record `building` of the improvements' art (`the_improvement_art()`),
/// which the interface's art loads before any city shows.
pub(crate) fn building_icon_record<'a>(
	cx: &'a UiCx<'_>,
	building: i32,
) -> &'a crate::interface_art::BuildingIcon {
	&cx.ui
		.building_icons
		.as_ref()
		.expect("the improvements' art")[building as u32 as usize]
}

/// Unit icon `index` (`the_unit_icons()[index]`): none past the icons that
/// Art\units\units_32.pcx holds (or without them), where an edited
/// PediaIcons.txt's number has the original read past its array.
pub(crate) fn unit_icon(cx: &UiCx<'_>, index: i32) -> Option<SpriteRef> {
	cx.ui
		.unit_icons
		.as_ref()
		.and_then(|icons| icons.get(index as u32 as usize))
		.copied()
}

/// The production queue's window's surface.
pub(crate) fn queue_surface(cx: &UiCx<'_>, id: WindowId) -> SurfaceAt {
	SurfaceAt::Form(form(cx, id).queue_window.id)
}

/// The type of the production list's row that its rows' cursor is on, its
/// item's tag (City::unit or City::improvement), or none without rows.
pub(crate) fn chosen_type(cx: &UiCx<'_>, id: WindowId) -> u32 {
	let list = form(cx, id).production_list.id;
	cursor_tag(cx, list)
}

/// The tag of the item a list's rows' cursor is on, or 0 without rows.
pub(crate) fn cursor_tag(cx: &UiCx<'_>, list: WindowId) -> u32 {
	let rows = &cx.ui.windows.part::<ListBoxBase>(list).rows;
	if rows.list.first.is_none() {
		return 0;
	}
	let item = rows.list.current(&cx.es.name_nodes).expect("a row's item");
	cx.es.name_items[item].metadata
}

/// The id of the row a list's rows' cursor is on, or 0 without rows.
pub(crate) fn cursor_id(cx: &UiCx<'_>, list: WindowId) -> i32 {
	let rows = &cx.ui.windows.part::<ListBoxBase>(list).rows;
	match rows.list.at_cursor() {
		Some(node) if rows.list.first.is_some() => cx.es.name_nodes[node].id,
		_ => 0,
	}
}

/// Whether the shown city has the improvement queued or builds it.
pub(crate) fn queued_or_built(cx: &UiCx<'_>, city: CityRef, building: i32) -> bool {
	let city_data = &cx.gs.cities[city];
	let improvement = |order: &civ3_game::city::CityOrder| {
		order.r#type == City::IMPROVEMENT && order.id == building
	};
	(0..city_data.queue_count).any(|k| improvement(&city_data.queue[k as usize]))
		|| improvement(&city_data.order)
}

/// The production list's window's flag (Window::flags) that its layout
/// adds, which is not known.
const PRODUCTION_LIST_FLAG: u32 = 0x80000;

/// The production queue's chosen row after a change at `row`, round the
/// queue's nine.
fn next_row(row: i32) -> i32 {
	(row + 1) % 9
}

/// The screen moved on to `other`, a city of the shown one's owner: the
/// production list and queue closed, the citizens' box laid out anew, the
/// map centred two tiles above it, the unit it builds loaded, the citizens
/// drawn and the draft button shown where the city can draft, then the
/// screen refreshed. The next city's walk clears the units' first row after
/// centring the map, the previous city's before.
fn go_to(cx: &mut UiCx<'_>, id: WindowId, other: CityRef, rows_first: bool) {
	let queue_window = form(cx, id).queue_window.id;
	dispatch::hide(cx, queue_window);
	CityManagementWindow::close_production(cx, id);
	CityManagementWindow::close_queue(cx, id);
	form_mut(cx, id).city = Some(other);
	CityManagementWindow::center(cx, id);
	cx.gs.scenario.map.renderer.city = form(cx, id).city;
	if rows_first {
		form_mut(cx, id).first_unit_row = 0;
	}
	let (x, y) = {
		let city_data = &cx.gs.cities[shown_city(cx, id)];
		(i32::from(city_data.x), i32::from(city_data.y))
	};
	let main = cx.ui.console.id;
	Console::center_on(cx, main, x, y + 2, 1, 1);
	if !rows_first {
		form_mut(cx, id).first_unit_row = 0;
	}
	if cx.gs.cities[shown_city(cx, id)].order.r#type == City::UNIT {
		CityManagementWindow::load_unit_animation(cx, id);
	}
	crate::animator_state::ConsoleRender::update_states(cx);
	let city = shown_city(cx, id);
	let mut citizens = rect(form(cx, id).citizens_box);
	city_draw_population(cx, city, Some(SurfaceAt::Form(id)), &mut citizens, 0);
	let draft = form(cx, id).draft_button.id;
	let city = shown_city(cx, id);
	if City::can_draft_citizen(cx.gs, city, None) && controls_inline(cx, city) {
		dispatch::show(cx, draft, 0);
	} else {
		dispatch::hide(cx, draft);
	}
	dispatch::redraw(cx, id);
}

/// Whether the city list holds another city than the shown one: its count
/// (the slots up to the last, less the free ones) above 1.
fn more_than_one_city(cx: &UiCx<'_>) -> bool {
	let list = &cx.gs.city_list;
	list.last - list.free_count + 1 > 1
}

/// The city in slot `k` where it is the owner's, as the walks inline the
/// list's lookup.
fn owners_city(cx: &UiCx<'_>, k: i32, owner: u8) -> Option<CityRef> {
	let city = cx.gs.city_list.object(k)?;
	(cx.gs.cities[city].owner == owner).then_some(city)
}

impl CityManagementWindow {
	/// The citizens' box laid out (0x00425730, C3X's City_Form citizen
	/// box's): a head for each citizen up to 16 (one without a city),
	/// centred on the screen's middle 0x200 pixels from the background's
	/// left.
	pub fn center(cx: &mut UiCx<'_>, id: WindowId) {
		let background = form(cx, id).background.0;
		let (width, height) = {
			let sprite_data = sprite(cx, background);
			(sprite_data.width, sprite_data.height)
		};
		let free_x = cx.gs.scenario.screen_width - width;
		let top = (cx.gs.scenario.screen_height - height) / 2;
		// A head for each citizen, up to 16.
		let heads = form(cx, id)
			.city
			.map_or(1, |city| cx.gs.cities[city].population.size.min(15) + 1);
		let form_data = &mut form_mut(cx, id).citizens_box;
		form_data[1] = top + 0x1b1;
		let left = free_x / 2 - 25 * heads + 0x200;
		form_data[0] = left;
		form_data[3] = top + 0x1e3;
		form_data[2] = left + (heads * 5 + 10) * 10;
	}

	/// The production queue's list closed where it is shown (0x0041df90),
	/// and the screen refreshed.
	pub fn close_queue(cx: &mut UiCx<'_>, id: WindowId) {
		if form(cx, id).queue_shown == 0 {
			return;
		}
		let queue = form(cx, id).queue_list.id;
		dispatch::hide(cx, queue);
		form_mut(cx, id).queue_shown = 0;
		dispatch::redraw(cx, id);
	}

	/// The production list closed where it is shown (0x0041d9b0): its
	/// values freed, its rows cleared, and the queue's list closed with it
	/// where that is shown, the screen refreshed then.
	pub fn close_production(cx: &mut UiCx<'_>, id: WindowId) {
		if form(cx, id).list_shown == 0 {
			return;
		}
		let list = form(cx, id).production_list.id;
		ClickOnlyListBox::clear_values(cx, list);
		ListBox::close(cx, list);
		form_mut(cx, id).list_shown = 0;
		let queue = form(cx, id).queue_list.id;
		if Window::shown(cx, queue) != 0 && form(cx, id).queue_shown != 0 {
			dispatch::hide(cx, queue);
			form_mut(cx, id).queue_shown = 0;
			dispatch::redraw(cx, id);
		}
	}

	/// The screen closed (0x00421b20) where it is open: the map's zoom as it
	/// found it, the map centred on the city, the production queue's
	/// window, list and queue closed, the citizens' box laid out for no
	/// city, the main screen centred, refreshed and put on the screen, the
	/// turn's panels and the main GUI shown again where the message log
	/// was, and the key that closed it to an advisor (the opener, F1 to F6)
	/// posted to the game's window.
	pub fn close_city_management(cx: &mut UiCx<'_>, id: WindowId) {
		if form(cx, id).is_open == 0 {
			return;
		}
		form_mut(cx, id).is_open = 0;
		dispatch::hide(cx, id);
		// The main screen as the screen found it.
		cx.gs.scenario.map_zoomed = cx.ui.city_form_kept_zoom;
		let main = cx.ui.console.id;
		if let Some(city) = form(cx, id).city {
			let (x, y) = {
				let city_data = &cx.gs.cities[city];
				(i32::from(city_data.x), i32::from(city_data.y))
			};
			Console::center_on(cx, main, x, y, 1, 0);
		}
		crate::animator_state::ConsoleRender::update_states(cx);
		let queue_window = form(cx, id).queue_window.id;
		dispatch::hide(cx, queue_window);
		if form(cx, id).list_shown != 0 {
			let list = form(cx, id).production_list.id;
			ClickOnlyListBox::clear_values(cx, list);
			ListBox::close(cx, list);
			form_mut(cx, id).list_shown = 0;
			let queue = form(cx, id).queue_list.id;
			if Window::shown(cx, queue) != 0 {
				CityManagementWindow::close_queue(cx, id);
			}
		}
		CityManagementWindow::close_queue(cx, id);
		form_mut(cx, id).city = None;
		CityManagementWindow::center(cx, id);
		cx.ui.windows.part_mut::<Console>(main).render.battle_shown &= !1;
		cx.gs.scenario.map.renderer.city = None;
		let (scroll_x, scroll_y) = {
			let console = cx.ui.windows.part::<Console>(main);
			(console.scroll_x, console.scroll_y)
		};
		Console::set_scroll_position(cx, main, scroll_x, scroll_y, 1);
		window_redraw(cx, main);
		let gui = cx.ui.windows.part::<Console>(main).game_interface.id;
		window_redraw(cx, gui);
		GraphicWindow::present_window(cx, main);
		if cx.ui.city_form_kept_log != 0 {
			let panels = {
				let interface = cx.ui.windows.part::<GameInterface>(gui);
				[
					interface.civilopedia_button.id,
					interface.menu_button.id,
					interface.advisors_button.id,
				]
			};
			for panel in panels {
				dispatch::show(cx, panel, 0);
			}
			if cx.ui.windows.part::<GameInterface>(gui).open == 0 {
				cx.ui.windows.part_mut::<GameInterface>(gui).open = 1;
				dispatch::redraw(cx, gui);
			} else {
				crate::controls::window::window_show(cx, gui, 0);
			}
		}
		// The key that closed it to an advisor (F1 to F6), passed on to the
		// main screen.
		let key = form(cx, id).opener;
		if key != 0 {
			civ3_window::post_key_down(key as u32);
			form_mut(cx, id).opener = 0;
		}
	}

	/// The next city of the shown one's owner (0x0041bae0), by the city
	/// list's slots round from the shown one's, where the list holds more
	/// than one city.
	pub fn next_city(cx: &mut UiCx<'_>, id: WindowId) {
		if !more_than_one_city(cx) {
			return;
		}
		let city = shown_city(cx, id);
		let (cid, owner) = (cx.gs.cities[city].id, cx.gs.cities[city].owner);
		// From the one after it round to it: past the last back to the
		// first, which is the shown city itself where it is the first.
		let mut k = if cid == cx.gs.city_list.last {
			0
		} else {
			cid + 1
		};
		while k != cid {
			if k > cx.gs.city_list.last {
				k = 0;
			}
			if let Some(other) = owners_city(cx, k, owner) {
				go_to(cx, id, other, false);
				return;
			}
			k += 1;
		}
	}

	/// The previous city of the shown one's owner (0x0041bce0), as
	/// `next_city` walks the other way.
	pub fn previous_city(cx: &mut UiCx<'_>, id: WindowId) {
		if !more_than_one_city(cx) {
			return;
		}
		let city = shown_city(cx, id);
		let (cid, owner) = (cx.gs.cities[city].id, cx.gs.cities[city].owner);
		let mut k = if cid == 0 {
			cx.gs.city_list.last
		} else {
			cid - 1
		};
		while k != cid {
			if k < 0 {
				k = cx.gs.city_list.last;
			}
			if let Some(other) = owners_city(cx, k, owner) {
				go_to(cx, id, other, true);
				return;
			}
			k -= 1;
		}
	}

	/// An order put into the city's production queue at `row`, or without
	/// `add` the row's taken off (0x0041c170): in a network game sent to
	/// the host with the queue's chosen row; else the queue's list closed
	/// and its box drawn, an improvement the city has queued or builds left
	/// as it is, the city's queue changed (city_queue_set), its chosen row
	/// the next after the list's where one was added, and the queue and the
	/// production list filled and laid out anew.
	pub fn queue_set(
		cx: &mut UiCx<'_>,
		id: WindowId,
		r#type: i32,
		order: i32,
		row: i32,
		add: bool,
	) {
		let city = shown_city(cx, id);
		let queue = form(cx, id).queue_list.id;
		// In a network game the change goes to the host, with the queue's
		// chosen row; the screen shows it when the host's message comes back
		// (CityManagementWindow::queue_changed).
		if is_multiplayer(cx.gs) {
			let selected = cx.ui.windows.part::<ListBoxBase>(queue).selected;
			crate::net::senders::send_city_queue_change(
				cx,
				city,
				r#type,
				order,
				row,
				i32::from(add),
				selected,
			);
			return;
		}
		dispatch::hide(cx, queue);
		let queue_box = form(cx, id).queue_box.0;
		let at = queue_surface(cx, id);
		draw_sprite(cx, queue_box, Some(at), 0, 0);
		// An improvement that the city has queued or builds is not queued
		// again.
		if r#type == City::IMPROVEMENT {
			if queued_or_built(cx, city, order) {
				CityManagementWindow::show_queue(cx, id);
				CityManagementWindow::lay_out_production(cx, id);
				return;
			}
			let list = form(cx, id).production_list.id;
			ListBox::set_selected_pos(cx, list, -1, 1);
		}
		cx.gs.cities[city].queue_set(r#type, order, row, i32::from(add));
		if add {
			let selected = cx.ui.windows.part::<ListBoxBase>(queue).selected;
			cx.gs.cities[city].queue_row = next_row(selected);
		}
		CityManagementWindow::show_queue(cx, id);
		let list = form(cx, id).production_list.id;
		ClickOnlyListBox::city_refresh(cx, list);
		CityManagementWindow::lay_out_production(cx, id);
	}

	/// The production queue's change shown (0x0041c2d0), which the
	/// network's message of it gives (0x00477500), where the screen is shown
	/// or it is no network game: as `queue_set` shows its own, the city's
	/// chosen row the next after `row` where one was added (in a network
	/// game also for an improvement).
	pub fn queue_changed(
		cx: &mut UiCx<'_>,
		id: WindowId,
		r#type: i32,
		order: i32,
		add: u32,
		row: i32,
	) {
		if is_multiplayer(cx.gs) && Window::shown(cx, id) == 0 {
			return;
		}
		let queue = form(cx, id).queue_list.id;
		dispatch::hide(cx, queue);
		let queue_box = form(cx, id).queue_box.0;
		let at = queue_surface(cx, id);
		draw_sprite(cx, queue_box, Some(at), 0, 0);
		let city = shown_city(cx, id);
		if r#type == City::IMPROVEMENT {
			if is_multiplayer(cx.gs) {
				cx.gs.cities[city].queue_row = next_row(row);
			}
			if queued_or_built(cx, city, order) {
				CityManagementWindow::show_queue(cx, id);
				CityManagementWindow::lay_out_production(cx, id);
				return;
			}
			let list = form(cx, id).production_list.id;
			ListBox::set_selected_pos(cx, list, -1, 1);
		}
		if add == 1 {
			cx.gs.cities[city].queue_row = next_row(row);
		}
		CityManagementWindow::show_queue(cx, id);
		let list = form(cx, id).production_list.id;
		ClickOnlyListBox::city_refresh(cx, list);
		CityManagementWindow::lay_out_production(cx, id);
	}

	/// The production list laid out again below the queue in the queue's
	/// window (0x0041c400), as the queue's rows changed: its window closed,
	/// the queue's box and title drawn (red with Shift held), the list
	/// resized to what the queue leaves, attached again beside it and
	/// opened, the window refreshed, its bar drawn and the window presented.
	pub fn lay_out_production(cx: &mut UiCx<'_>, id: WindowId) {
		let window = form(cx, id).queue_window.id;
		let queue = form(cx, id).queue_list.id;
		let height = surface_height(cx, SurfaceAt::Form(window)) as i32;
		// What the queue leaves of the window's height, which the list takes.
		let room = height - cx.ui.windows.window(queue).area_bottom - 0x1e;
		let list = form(cx, id).production_list.id;
		dispatch::hide(cx, list);
		let font = font_get(cx, 0xa, 1);
		let queue_box = form(cx, id).queue_box.0;
		draw_sprite(cx, queue_box, Some(SurfaceAt::Form(window)), 0, 0);
		// The queue's title, red with Shift held (its orders then go into the
		// queue rather than the city's production).
		let shift = cx.ui.city_form_shift_held != 0;
		let color = if shift { 0x80007c00 } else { 0x80000000 };
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(window)
			.surface
			.set_text_color(color, !0, 2, 2);
		// The original reads the rectangle without a test, as the queue's
		// window always has a jgl surface.
		let bounds = surface_bounds(cx, SurfaceAt::Form(window));
		if let Some(title) = form(cx, id).queue_texts[usize::from(shift)].clone() {
			let r = bounds.expect("the queue's window has its surface");
			let width = r.right - r.left;
			Buffer::draw_text_centered_in(
				cx,
				SurfaceAt::Form(window),
				font,
				&title,
				5,
				0xb,
				width as u32,
				title.len() as i32,
			);
		}
		// The list laid out below the queue, as wide as its window was.
		let width = surface_width(cx, SurfaceAt::Form(list)) as i32;
		dispatch::resize(cx, list, width, room, 0, 0);
		let (top, bottom) = {
			let window_data = cx.ui.windows.window(list);
			(window_data.area_top, window_data.area_bottom)
		};
		cx.ui.windows.part_mut::<ListBoxBase>(list).height = bottom - top;
		cx.ui.windows.part_mut::<ListBox>(list).on_select = None;
		let at = cx.ui.windows.window(queue).area_bottom + 0x14;
		dispatch::attach_to(cx, list, Some(window), 5, at, 0x20);
		cx.ui.windows.window_mut(list).flags |= PRODUCTION_LIST_FLAG;
		cx.ui.windows.part_mut::<ListBox>(list).on_select =
			Some(ListBoxSelect::CityManagementWindowProductionChoose);
		dispatch::show(cx, list, 0);
		dispatch::redraw(cx, window);
		let bottom = cx.ui.windows.window(queue).area_bottom;
		let queue_bar = form(cx, id).queue_bar.0;
		draw_sprite(
			cx,
			queue_bar,
			Some(SurfaceAt::Form(window)),
			3,
			(bottom + 0xa) as u32,
		);
		dispatch::update(cx, window);
	}

	/// An order of the production list chosen (0x0041bee0; the list's
	/// on_select, `city_management_production_choose`, calls it with the global):
	/// with Shift, or while one is being added, into the queue at its chosen
	/// row; else, but for an improvement the city has queued or builds, the
	/// city's production (sent to the host in a network game).
	pub fn choose_order(cx: &mut UiCx<'_>, id: WindowId, order: i32) {
		play_civ_sound(&mut cx.rules(), 5);
		if civ3_window::input::is_key_down(cx, civ3_window::input::key::SHIFT) {
			form_mut(cx, id).adding_to_queue = 1;
		}
		let city = shown_city(cx, id);
		let queue = form(cx, id).queue_list.id;
		if form(cx, id).adding_to_queue != 0 {
			// Into the queue at its chosen row, at most just past its last.
			let count = cx.gs.cities[city].queue_count;
			if cx.ui.windows.part::<ListBoxBase>(queue).selected > count {
				ListBox::set_selected_pos(cx, queue, count, 1);
			}
			let row = cx.ui.windows.part::<ListBoxBase>(queue).selected;
			let r#type = chosen_type(cx, id) as i32;
			CityManagementWindow::queue_set(cx, id, r#type, order, row, true);
			form_mut(cx, id).adding_to_queue = 0;
			return;
		}
		// An improvement the city has queued or builds is not chosen again.
		if chosen_type(cx, id) == City::IMPROVEMENT as u32 && queued_or_built(cx, city, order) {
			return;
		}
		if is_multiplayer(cx.gs) {
			let r#type = chosen_type(cx, id);
			crate::net::senders::send_city_production(cx, city, r#type as i32, order);
			form_mut(cx, id).adding_to_queue = 0;
			return;
		}
		let r#type = chosen_type(cx, id) as i32;
		City::set_production(&mut cx.rules(), city, r#type, order, 1);
		form_mut(cx, id).adding_to_queue = 0;
	}

	/// The screen after the shown city drafted (0x0041bab0, which city_draft
	/// calls): the draft button hidden where the city can draft no more, and
	/// the screen refreshed.
	pub fn update_draft(cx: &mut UiCx<'_>, id: WindowId) {
		let city = shown_city(cx, id);
		if !City::can_draft_citizen(cx.gs, city, None) {
			let draft = form(cx, id).draft_button.id;
			dispatch::hide(cx, draft);
		}
		dispatch::redraw(cx, id);
	}

	/// The citizen's place among the heads the city's draw lays out
	/// (0x0041f270), by mood and in each in the citizens' order, a place
	/// apart between moods that have any; none where it is none of the
	/// city's.
	pub fn citizen_place(cx: &UiCx<'_>, id: WindowId, citizen: CitizenRef) -> Option<i32> {
		let city = &cx.gs.cities[shown_city(cx, id)];
		let last = city.citizens.last;
		let mut place = 0;
		// The heads by mood, a place apart between moods that have any.
		for mood in 0..5 {
			let mut any = false;
			for k in 0..=last {
				let Some(z) = city.citizens.object(k) else {
					continue;
				};
				if cx.gs.citizens[z].mood != mood {
					continue;
				}
				any = true;
				if z == citizen {
					return Some(place);
				}
				place += 1;
			}
			if any {
				place += 1;
			}
		}
		None
	}

	/// The tip of the citizen under (x, y) in the citizens' box
	/// (0x0041f030), where it is another than the one shown or `again`: for
	/// an unhappy one with `popup`, first a popup of the causes of the
	/// city's unhappiness by their shares; then its tip set, copied and
	/// shown over the box at x, and it kept as the one shown. Off a
	/// citizen, the tip shown hidden.
	pub fn citizen_bubble_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		popup: bool,
		again: bool,
	) {
		let mut citizens = rect(form(cx, id).citizens_box);
		if contains(&citizens, x, y) {
			let city = shown_city(cx, id);
			let n = city_citizen_id(cx, city, x, y, &mut citizens);
			if n == form(cx, id).hover_citizen && !again {
				return;
			}
			if let Some(citizen) = cx.gs.cities[city].citizens.object(n) {
				let top = form(cx, id).citizens_box[1];
				let tip_rect = UiRect {
					left: x,
					top,
					right: x + CITIZEN_HEAD_WIDTH,
					bottom: top + 0x19,
				};
				// An unhappy citizen's popup of the causes of the city's
				// unhappiness, by their shares.
				if cx.gs.citizens[citizen].mood == Citizen::UNHAPPY && popup {
					let popup_form = crate::popup::popup::popup_form(cx);
					let unhappiness = cx.gs.cities[city].unhappiness;
					let listed = unhappiness.iter().filter(|&&share| share != 0).count();
					let mut causes: [u32; 9] = std::array::from_fn(|k| k as u32);
					let mut shares = unhappiness.map(i32::from);
					sort_by_values(9, &mut causes, &mut shares, true);
					BasePopup::clear_choices(cx, popup_form, 0, 0);
					let title = labels_text(cx, labels::UNHAPPINESS_CAUSES);
					BasePopup::set_title(cx, popup_form, title.as_deref());
					for (&cause, &share) in causes.iter().zip(&shares).take(listed) {
						let name = cx.ui.citizen_art.unhappiness_reasons[cause as usize]
							.view()
							.to_vec();
						// Cut to the line's buffer, past which a long
						// cause's name runs in the original.
						let text = sprintf(
							STR_UNHAPPINESS_SHARE,
							&[Arg::from(share), Arg::from(&name[..])],
						);
						let mut line = FixedString::<0x100>::new();
						line.assign_truncated(&text);
						BasePopup::add_text(cx, popup_form, Some(line.view()), false);
					}
					BasePopup::exec(cx, popup_form, 0, None);
				}
				citizen_set_description(cx, citizen);
				let tip = cx.gs.citizens[citizen].tip.view().to_vec();
				cx.ui.citizen_tip_text.assign(&tip);
				let text = cx.ui.citizen_tip_text.view().to_vec();
				Window::show_tip(cx, id, Some(&text), Some(&tip_rect));
				window_present_pending(cx);
				let form_data = form_mut(cx, id);
				form_data.tip_shown = 1;
				form_data.hover_citizen = n;
				return;
			}
		}
		// Off a citizen, the tip shown hidden.
		if form(cx, id).hover_citizen != -1 {
			tooltip_hide(cx);
			let form_data = form_mut(cx, id);
			form_data.hover_citizen = -1;
			form_data.unused_tooltip_state = 0;
		}
	}
}

/// A label's text (`civ3_game::labels`) as its readers check it in the text
/// buffer.
pub(crate) fn labels_text(cx: &UiCx<'_>, offset: u32) -> Option<Vec<u8>> {
	civ3_game::state::labels::get(cx.gs, cx.es, offset).map(<[u8]>::to_vec)
}

/// The map's zoom (its slot 0x28), by which a tile is drawn 0x80 by 0x40
/// pixels, or 0x40 by 0x20 zoomed out.
pub(crate) fn tile_width(cx: &UiCx<'_>) -> i32 {
	if cx.gs.scenario.map.is_zoomed(cx.gs) {
		0x40
	} else {
		0x80
	}
}

pub(crate) fn tile_height(cx: &UiCx<'_>) -> i32 {
	if cx.gs.scenario.map.is_zoomed(cx.gs) {
		0x20
	} else {
		0x40
	}
}

impl CityManagementWindow {
	/// The yields of the `n`th tile of the city's area at (x, y)
	/// highlighted (0x00420860): a tile of another city's area marked as
	/// worked elsewhere; the tile highlighted before given back its yields,
	/// unless it is this one; and the tile's yields drawn and the screen
	/// presented where it is of the city's area. Whether it is this tile or
	/// of the city's area.
	pub fn highlight_food_shields_trade(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		n: i32,
	) -> bool {
		let city = shown_city(cx, id);
		let (cx_, cy_) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		let main = cx.ui.console.id;
		let (mut sx, mut sy) = Console::tile_to_point(cx, main, cx_, cy_);
		sx += tile_width(cx) / 2;
		sy += tile_height(cx) / 2;
		let (dx, dy) = neighbor_offset(n);
		let px = tile_width(cx) / 2 * dx + sx;
		let py = tile_height(cx) / 2 * dy + sy;
		let tile = civ3_game::state::map::tile_at(cx.gs, x, y);
		let city_id = cx.gs.cities[city].id;
		// A tile of another city's area marked as worked elsewhere.
		if !cx.gs.tiles[tile].has_city()
			&& cx.gs.tiles[tile].city_area != -1
			&& i32::from(cx.gs.tiles[tile].city_area) != city_id
		{
			let w = tile_width(cx) / 2;
			let h = tile_height(cx) / 2;
			let marked = cx.ui.worked_elsewhere_sprite;
			draw_sprite(
				cx,
				marked,
				Some(SurfaceAt::Form(id)),
				(px - w) as u32,
				(py - h) as u32,
			);
		}
		// The tile highlighted before, unless it is this one, given back its
		// yields.
		if let Some(hovered) = form(cx, id).hover_tile {
			if hovered == civ3_game::state::map::tile_at(cx.gs, x, y) {
				return true;
			}
			CityManagementWindow::draw_minimap(cx, id);
		}
		let t = civ3_game::state::map::tile_at(cx.gs, x, y);
		if i32::from(cx.gs.tiles[t].city_area) != cx.gs.cities[city].id {
			return false;
		}
		let owner = i32::from(cx.gs.cities[city].owner);
		draw_tile_yields(cx, Some(SurfaceAt::Form(id)), x, y, px, py, owner, true);
		dispatch::update(cx, id);
		true
	}

	/// The mouse over a tile on the map (0x004205b0), for the player's city
	/// (or another's with the debug bits' 8): a tile of the city's 21 that a
	/// citizen works has its yields highlighted, the citizens are drawn
	/// again with the worker's head highlighted, and for the player's city
	/// (or another's with the debug bits' 4 outside a network game) the
	/// mouse's region becomes the worker's, with the sound. Whether it was
	/// such a tile.
	pub fn mouse_over_working_tile(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> bool {
		let city = shown_city(cx, id);
		// The player's city, or another's with the debug bits' 8.
		if u32::from(cx.gs.cities[city].owner) != screen_player(cx) as u32
			&& !Game::has_debug_bit(cx.gs, 8)
		{
			return false;
		}
		let main = cx.ui.console.id;
		let (tx_at, ty_at, on_map) = Console::pixel_to_tile(cx, main, x, y);
		if !on_map {
			return false;
		}
		let (tx, ty) = (tx_at, ty_at);
		if !cx.gs.scenario.map.in_bounds(tx, ty) {
			return false;
		}
		let (ccx, ccy) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		let n = cx.gs.scenario.map.neighbor_index(ccx, ccy, tx, ty, 21);
		if !(0..21).contains(&n) {
			return false;
		}
		// The tile's worker among the city's citizens.
		let Some(worker) = City::citizen_on_working_tile(cx.gs, city, n as u32) else {
			return false;
		};
		if !CityManagementWindow::highlight_food_shields_trade(cx, id, tx, ty, n)
			&& form(cx, id).hover_tile.is_some()
		{
			form_mut(cx, id).hover_tile = None;
			return true;
		}
		// The citizens drawn again, the worker's head highlighted.
		let mut citizens = rect(form(cx, id).citizens_box);
		let clear = match jgl_surface_of(cx, SurfaceAt::Form(id)) {
			Some(jgl) => cx.es.jgl_state.surfaces[jgl].clear_colour(),
			None => 0xff,
		};
		GraphicWindow::fill_area(cx, id, &mut citizens, clear);
		let mut citizens = rect(form(cx, id).citizens_box);
		city_draw_population(cx, city, Some(SurfaceAt::Form(id)), &mut citizens, 0);
		form_mut(cx, id).hover_tile = Some(civ3_game::state::map::tile_at(cx.gs, tx, ty));
		let Some(place) = CityManagementWindow::citizen_place(cx, id, worker) else {
			return true;
		};
		let heads = form(cx, id).citizens_box;
		let room = heads[2] - heads[0];
		let w = CITIZEN_HEAD_WIDTH;
		let count = cx.gs.cities[city].population.size + 4;
		let step = if count > 1 && w * count > room {
			let step = (room - w) / (count - 1);
			if w < 1 || step < 1 {
				1
			} else if step > w {
				w
			} else {
				step
			}
		} else {
			w
		};
		let head = form(cx, id).citizens_head.0;
		draw_sprite(
			cx,
			head,
			Some(SurfaceAt::Form(id)),
			(step * place + heads[0]) as u32,
			heads[1] as u32,
		);
		form_mut(cx, id).citizens_due = 1;
		if !controls_inline(cx, city) {
			return true;
		}
		// The mouse's region the worker's, with the sound of the mouse onto
		// it.
		let region = -0x17 - cx.gs.citizens[worker].index;
		if form(cx, id).hover_region != region {
			form_mut(cx, id).hover_region = region;
		}
		true
	}

	/// The row of the units in the city under (x, y) (0x00420ae0), of 0x20
	/// pixels each from the units' box's left, of the units of the city's
	/// tile, or none.
	pub fn unit_row_at(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) -> Option<i32> {
		let form_data = form(cx, id).units_box;
		let mut rect = UiRect {
			left: form_data[0],
			top: form_data[1],
			right: form_data[0] + 0x20,
			bottom: form_data[3],
		};
		let city = shown_city(cx, id);
		let (ccx, ccy) = {
			let city_data = &cx.gs.cities[city];
			(i32::from(city_data.x), i32::from(city_data.y))
		};
		if !cx.gs.scenario.map.in_bounds(ccx, ccy) {
			return None;
		}
		let t = civ3_game::state::map::tile_at(cx.gs, ccx, ccy);
		// The units of the city's tile, as the original inlines
		// tile_units_get: a row of 0x20 pixels each, from the left of the
		// units' box.
		let mut next = 0;
		let first = cx.gs.tiles[t].stack_index();
		let mut unit = cx.gs.tile_units.get(first, &mut next);
		let mut row = 0;
		while unit != -1 {
			if cx.gs.unit_list.object(unit).is_some() {
				if contains(&rect, x, y) {
					return Some(row);
				}
				rect.left += 0x20;
				rect.right += 0x20;
				row += 1;
			}
			let at = next;
			unit = cx.gs.tile_units.get(at, &mut next);
		}
		None
	}
}

impl ClickOnlyListBox {
	/// Each improvement's row's value given anew (0x00426b30): 1 where the
	/// shown city cannot build it yet (it would be second in the queue), has
	/// it queued or builds it, 0 where it can; 0 for every row with Shift
	/// held. The list redrawn.
	pub fn city_refresh(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.part_mut::<ListBoxBase>(id).rows.list.rewind();
		let count = cx.ui.windows.part::<ListBoxBase>(id).rows.list.count;
		for k in 0..count {
			if cursor_tag_present(cx, id) && cursor_tag(cx, id) == City::IMPROVEMENT as u32 {
				let value = if cx.ui.city_form_shift_held == 0 {
					let screen = city_form(cx);
					let city = shown_city(cx, screen);
					let row_id = cursor_id(cx, id);
					u32::from(
						!City::can_build_improvement(cx.gs, city, row_id, true)
							|| queued_or_built(cx, city, row_id),
					)
				} else {
					0
				};
				let values = cx
					.ui
					.windows
					.part_mut::<ClickOnlyListBox>(id)
					.values
					.as_mut()
					.expect("the list's values");
				values[k as usize] = value;
			}
			let es = &*cx.es;
			cx.ui
				.windows
				.part_mut::<ListBoxBase>(id)
				.rows
				.list
				.advance(&es.name_nodes);
		}
		dispatch::redraw(cx, id);
	}

	/// The box emptied and placed at `rect` (0x00423640).
	pub fn set_rect(cx: &mut UiCx<'_>, id: WindowId, rect: &UiRect) {
		ListBox::close(cx, id);
		list_part_set_bounds_rect(cx, id, Some(rect), 0);
	}
}

/// Whether the list's rows have a first, which the cursor's reads test.
fn cursor_tag_present(cx: &UiCx<'_>, list: WindowId) -> bool {
	cx.ui
		.windows
		.part::<ListBoxBase>(list)
		.rows
		.list
		.first
		.is_some()
}

impl CityManagementWindow {
	/// An improvement's icon on the screen (0x004256f0), small or `large`,
	/// the improvements' art read first where it is missing or of another
	/// era or culture.
	pub fn sprite_for_improvement(
		cx: &mut UiCx<'_>,
		id: WindowId,
		building: i32,
		large: bool,
	) -> SpriteRef {
		CityManagementWindow::check_and_reload_icons(cx, id);
		let form_data = form(cx, id);
		let icons = if large {
			&form_data.improvement_icons_large
		} else {
			&form_data.improvement_icons_small
		};
		icons.as_ref().expect("the improvements' icons")[building as u32 as usize]
	}

	/// The improvements' icons read (0x00425300) where the screen has none
	/// or its city's owner (the screen player's without a city) is of
	/// another era or culture group than they were read for: art\city
	/// screen\buildings-small and buildings-large cut into an array each, a
	/// building's of the column of its art's kind (the first, its owner's
	/// era's or its culture group's) and its art's row.
	pub fn check_and_reload_icons(cx: &mut UiCx<'_>, id: WindowId) {
		// The picture's surface, where the original's frame has it; the
		// calls go below it.
		let mut surface = Buffer::new(cx);
		// The era and the culture group of the shown city's owner, or the
		// screen player's without a city, which the art's columns are of.
		let owner = match form(cx, id).city {
			Some(city) => u32::from(cx.gs.cities[city].owner),
			None => screen_player(cx) as u32,
		};
		let era = cx.gs.players[owner as usize].era;
		let race = cx.gs.players[owner as usize].race;
		let culture_group = scenario::civilization(cx.gs, race).culture_group;
		let form_data = form_mut(cx, id);
		form_data.era = era;
		form_data.culture_group = culture_group;
		let changed = form_data.era != form_data.art_era
			|| form_data.culture_group != form_data.art_culture_group;
		if changed {
			form_data.art_era = form_data.era;
			form_data.art_culture_group = form_data.culture_group;
		}
		// Read again where they are missing or the era or culture changed.
		if form_data.improvement_icons_small.is_some()
			&& form_data.improvement_icons_large.is_some()
			&& !changed
		{
			surface.destruct(cx);
			return;
		}
		CityManagementWindow::delete_sprite_array(cx, id, |f| &mut f.improvement_icons_small);
		CityManagementWindow::delete_sprite_array(cx, id, |f| &mut f.improvement_icons_large);
		let count = cx.gs.scenario.building_count;
		// An array of the heap of `n` sprites, new[]'s.
		let sprites = |cx: &mut UiCx<'_>, n: i32| -> Vec<SpriteRef> {
			(0..n.max(0))
				.map(|_| cx.es.sprites.insert(Sprite::new()))
				.collect()
		};
		let read = |cx: &mut UiCx<'_>, surface: &mut Buffer, name: &[u8]| {
			let path = Scenario::resolve(&mut cx.rules(), name, true).to_vec();
			surface.load_pcx(cx, &path, None, 0, 0x100, 1);
		};
		// A building's column in the art: of its era, of its culture group, or
		// the first, by its art's kind; its row its art's.
		let column = |cx: &UiCx<'_>, building_id: i32| -> i32 {
			let form_data = form(cx, id);
			match building_icon_record(cx, building_id).kind {
				1 => form_data.era,
				2 => form_data.culture_group,
				_ => 0,
			}
		};
		let cut = |cx: &mut UiCx<'_>, surface: &mut Buffer, sprite: SpriteRef, x, y, w, h| {
			let mut s = std::mem::take(&mut cx.es.sprites[sprite]);
			s.extract_private_palette(cx.es, Some(surface), x, y, w, h, 1, 1);
			cx.es.sprites[sprite] = s;
		};
		if count != 0 {
			let made = sprites(cx, count);
			form_mut(cx, id).improvement_icons_small = Some(made);
		}
		read(cx, &mut surface, STR_ART_CITY_BUILDINGS_SMALL);
		for building_id in 0..cx.gs.scenario.building_count {
			let row = building_icon_record(cx, building_id).sprite_index;
			let col = column(cx, building_id);
			let sprite =
				form(cx, id).improvement_icons_small.as_ref().expect("made")[building_id as usize];
			cut(
				cx,
				&mut surface,
				sprite,
				(col + 1) * 0x21,
				(row + 1) * 0x21,
				0x20,
				0x20,
			);
		}
		let made = sprites(cx, cx.gs.scenario.building_count);
		form_mut(cx, id).improvement_icons_large = Some(made);
		if cx.gs.scenario.building_count != 0 {
			read(cx, &mut surface, STR_ART_CITY_BUILDINGS_LARGE);
		}
		for building_id in 0..cx.gs.scenario.building_count {
			let row = building_icon_record(cx, building_id).sprite_index;
			let col = column(cx, building_id);
			let sprite =
				form(cx, id).improvement_icons_large.as_ref().expect("made")[building_id as usize];
			cut(
				cx,
				&mut surface,
				sprite,
				col * 0x33 + 0x21,
				row * 0x29 + 0x21,
				0x32,
				0x28,
			);
		}
		surface.destruct(cx);
	}
}

/// The improvements' list's text of a row (0x00421190,
/// ListBox::draw_entire_row, cdecl): its text in the upper half of the row's
/// box, right of the improvement's icon (the icons read first). 1.
pub fn city_management_draw_improvement_text(
	cx: &mut UiCx<'_>,
	form_id: WindowId,
	id: i32,
	rect: &mut UiRect,
	text: Option<&[u8]>,
) -> u32 {
	let mut r = UiRect {
		left: rect.left,
		top: rect.top,
		right: rect.right,
		bottom: (rect.bottom - rect.top) / 2 + rect.top,
	};
	let screen = city_form(cx);
	CityManagementWindow::check_and_reload_icons(cx, screen);
	// Right of the icon, two pixels down and to the right.
	let icon = form(cx, screen)
		.improvement_icons_small
		.as_ref()
		.expect("the improvements' icons")[id as u32 as usize];
	let width = sprite(cx, icon).width;
	r.left += width + 2;
	r.top += 2;
	r.right += 2;
	r.bottom += 2;
	if let Some(text) = text {
		let text = cstr::view(text).to_vec();
		Buffer::draw_text_left_in_rect(
			cx,
			SurfaceAt::Form(form_id),
			&text,
			&mut r,
			text.len() as i32,
		);
	}
	1
}

/// The four groups of the improvements' list's rows, in their order: the
/// plain ones, those of the capitalization's kind, the wonders, the small
/// wonders and the spaceship's parts, each offered to `offer`.
pub(crate) fn each_improvement(cx: &mut UiCx<'_>, mut offer: impl FnMut(&mut UiCx<'_>, i32)) {
	// A record's characteristics, flags and spaceship part.
	let record = |cx: &UiCx<'_>, k: i32| {
		let building = scenario::building(cx.gs, k);
		(
			building.characteristics,
			building.flags,
			building.spaceship_part,
		)
	};
	let plain = |(characteristics, _, part): (u32, u32, i32)| {
		characteristics & Building::WONDER == 0
			&& characteristics & Building::SMALL_WONDER == 0
			&& part == -1
	};
	let groups: [&dyn Fn((u32, u32, i32)) -> bool; 5] = [
		&|b| plain(b) && b.1 & Building::CAPITALIZATION == 0,
		&|b| plain(b) && b.1 & Building::CAPITALIZATION != 0,
		&|b| b.0 & Building::WONDER != 0 && b.2 == -1,
		&|b| b.0 & Building::SMALL_WONDER != 0 && b.2 == -1,
		&|b| b.2 != -1,
	];
	for group in groups {
		for k in 0..cx.gs.scenario.building_count {
			if group(record(cx, k)) {
				offer(cx, k);
			}
		}
	}
}

impl CityManagementWindow {
	/// The improvements' list filled and shown (0x00421cb0) in its box below
	/// its heading: a row of each improvement the city has, the plain ones,
	/// those of the capitalization's kind, the wonders, the small wonders
	/// and the spaceship's parts, with their icons drawn by the list's
	/// callbacks.
	pub fn show_city_improvements(cx: &mut UiCx<'_>, id: WindowId) {
		let mut r = rect(form(cx, id).improvements_box);
		scroll_bar_defaults_small(cx);
		// Below its heading.
		r.top += 0x10;
		let list = form(cx, id).improvements_list.id;
		let count = cx.gs.scenario.building_count;
		let t = cx.ui.windows.part_mut::<ClickOnlyListBox>(list);
		t.parent = Some(id);
		t.capacity = count;
		if t.values.is_none() {
			// operator new of `count` dwords, whose contents nothing reads
			// before the adds write them.
			t.values = Some(vec![0; ((count as u32).wrapping_mul(4) / 4) as usize]);
		}
		t.count = 0;
		ClickOnlyListBox::set_rect(cx, list, &r);
		let list_box = cx.ui.windows.part_mut::<ListBox>(list);
		list_box.row_draw = Some(ListRowDraw::CityManagementWindowDrawImprovementIcons);
		list_box.draw_entire_row = Some(ListRowText::CityManagementWindowDrawImprovementText);
		list_box.part.fixed_row_height = 0x20;
		let a = font_get(cx, 0xa, 0);
		let bf = font_get(cx, 0xa, 0);
		let f = font_get(cx, 0xa, 0);
		list_part_set_fonts(cx, list, f, bf, a);
		list_set_normal_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		list_set_selected_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		list_set_alternate_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		let chosen = 0x800001d7u32;
		let list_box = cx.ui.windows.part_mut::<ListBox>(list);
		list_box.selected_frame_width = 0;
		list_box.selected_text = chosen as i32;
		list_box.row_color = !0;
		list_box.selected_tint_percent = 0;
		list_box.hover_sound = Some(STR_MOUSEOVERRIGHT);
		list_box.part.frame_width = 0;
		list_box.part.text_indent = 0x20;
		list_box.part.gap = 0;
		list_box.on_select = Some(ListBoxSelect::DebugTraceId);
		// The city's improvements: the plain ones, those of the
		// capitalization's kind, the wonders, the small wonders and the
		// spaceship's parts, each a row of its name, of a value and a tag of
		// 0.
		let city = shown_city(cx, id);
		each_improvement(cx, |cx, k| {
			if !City::has_improvement(cx.gs, city, k, true) {
				return;
			}
			cx.es.temp_str.data_mut()[0] = 0;
			let name = scenario::building(cx.gs, k).name.view().to_vec();
			cx.es.temp_str.assign(&name);
			let text = cx.es.temp_str.view().to_vec();
			ClickOnlyListBox::add(cx, list, Some(&text), k, 0, 0);
		});
		// Attached to the screen where its part is placed; nothing chosen.
		let (x, y) = {
			let p = cx.ui.windows.part::<ListBoxBase>(list);
			(p.x, p.y)
		};
		list_box_attach(cx, list, Some(id), x, y, 0x20);
		ListBox::set_selected_pos(cx, list, -1, 1);
		cx.ui.windows.window_mut(list).flags |= PRODUCTION_LIST_FLAG;
		dispatch::show(cx, list, 0);
	}

	/// A stock drawn (0x0041dfd0), of the food (`kind` 6, CityManagementWindow's
	/// food_icon) or the shields (4, shield_icon): a grid of `cols` by
	/// `rows` of the kind's icons in `box`, squeezed to fit it or centred
	/// across it: the `amount`'s, then the empty ones; without a `mark` (-1)
	/// a starving city's food beyond what it keeps lost; with one, `mark`
	/// icons in all.
	#[allow(clippy::too_many_arguments)]
	pub fn draw_box(
		cx: &mut UiCx<'_>,
		id: WindowId,
		kind: i32,
		rect: &UiRect,
		cols: i32,
		rows: i32,
		amount: i32,
		mark: i32,
	) {
		let form_data = form(cx, id);
		let icon = form_data.icons[kind as usize].0;
		// The icon of what the stock lacks: an empty food or shield.
		let empty = match kind {
			6 => Some(form_data.icons[CityManagementWindow::EMPTY_FOOD_ICON].0),
			4 => Some(form_data.icons[CityManagementWindow::EMPTY_SHIELD_ICON].0),
			_ => None,
		};
		let lost = form_data.icons[CityManagementWindow::LOST_FOOD_ICON].0;
		let food = kind == 6;
		let surface = Some(SurfaceAt::Form(id));
		// The grid's steps: the icon's size, or squeezed to fit the box, and
		// the columns centred where they fit.
		let (icon_width, icon_height, origin_x, origin_y) = {
			let sprite_data = sprite(cx, icon);
			(
				sprite_data.trimmed_width,
				sprite_data.trimmed_height,
				sprite_data.origin_x,
				sprite_data.origin_y,
			)
		};
		let width = rect.right - rect.left;
		let (dx, indent) = if width >= icon_width * cols {
			(icon_width, (rect.right - icon_width * cols - rect.left) / 2)
		} else if cols > 1 {
			((rect.right - rect.left - icon_width) / (cols - 1), 0)
		} else {
			(icon_width, 0)
		};
		let dy = if rows > 1 {
			(rect.bottom - rect.top - icon_height) / (rows - 1)
		} else {
			icon_height
		};
		let at_x = |x: i32| rect.left - origin_x + x + indent;
		let at_y = |y: i32| rect.top - origin_y + y;
		if mark == -1 {
			// Row by row: the amount's icons, then the empty ones; a
			// starving city's food beyond what it keeps (its surplus is
			// negative) lost.
			for r in 0..rows {
				for k in 0..cols {
					let n = r * cols + k;
					let (px, py) = (at_x(k * dx), at_y(r * dy));
					if n < amount {
						let city = shown_city(cx, id);
						let surplus = cx.gs.cities[city].yields[City::FOOD_SURPLUS as usize];
						if food && n >= surplus + amount {
							draw_sprite(cx, lost, surface, px as u32, py as u32);
						} else {
							draw_sprite(cx, icon, surface, px as u32, py as u32);
						}
					} else if let Some(empty) = empty {
						draw_sprite(cx, empty, surface, px as u32, py as u32);
					}
				}
			}
			return;
		}
		// The mark's icons in all, a column more where the grid holds fewer:
		// the amount's, then the empty ones.
		let cols = if cols * rows < mark { cols + 1 } else { cols };
		let mut n = 0;
		for r in 0..rows {
			for k in 0..cols {
				if n < mark {
					let (px, py) = (at_x(k * dx), at_y(r * dy));
					if n < amount {
						draw_sprite(cx, icon, surface, px as u32, py as u32);
					} else if let Some(empty) = empty {
						draw_sprite(cx, empty, surface, px as u32, py as u32);
					}
					n += 1;
				}
			}
		}
	}

	/// The screen's header (0x004191c0) from (x, y): the city's name across
	/// the screen and its founding's date under it; at the right its
	/// owner's treasury and the city's people (ten thousand of each of its
	/// sizes and its food's share of the next, with commas between the
	/// thousands), and at the far right the owner's government and the
	/// date, raised.
	pub fn draw_header(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let surface = SurfaceAt::Form(id);
		let city = shown_city(cx, id);
		let owner = i32::from(cx.gs.cities[city].owner);
		let cost_factor = Leader::food_cost_factor(cx.gs, owner, false);
		// The right column's and the far right's places.
		let (left, right) = (x + 0x1a9, x + 0x20c);
		let set_font = |cx: &mut UiCx<'_>, size: i32| {
			let font = font_get(cx, size, 0);
			let es = &*cx.es;
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(id)
				.surface
				.set_font(es, font, None, None, None);
		};
		let style = |cx: &mut UiCx<'_>, color: u32| {
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(id)
				.surface
				.set_text_color(color, !0, 2, 2);
		};
		let centred = |cx: &mut UiCx<'_>, text: &[u8], at: i32| {
			let width = cx.gs.scenario.screen_width as u32;
			Buffer::draw_text_centered(cx, surface, text, 0, at as u32, width, text.len() as i32);
		};
		let temp_text = |cx: &mut UiCx<'_>, at_x: i32, at_y: i32| {
			let text = cx.es.temp_str.view().to_vec();
			Buffer::draw_text(
				cx,
				surface,
				&text,
				at_x as u32,
				at_y as u32,
				text.len() as i32,
			);
		};
		let upper_temp = |cx: &mut UiCx<'_>| {
			for b in cx
				.es
				.temp_str
				.data_mut()
				.iter_mut()
				.take_while(|b| **b != 0)
			{
				b.make_ascii_uppercase();
			}
		};
		// The city's name, across the screen.
		set_font(cx, 0x18);
		style(cx, 0x80000000);
		let name = cx.gs.cities[city].name.view().to_vec();
		centred(cx, &name, y);
		// Its founding.
		set_font(cx, 0xc);
		style(cx, 0x80002108);
		cx.es.temp_str.data_mut()[0] = 0;
		let founded_label = form(cx, id).city_name_texts[0].clone().unwrap_or_default();
		cx.es.temp_append(&founded_label);
		cx.es
			.temp_append(civ3_base::literals::source::STR_SPACE.get());
		{
			let mut date = cx.gs.cities[city].founded.clone();
			let mut out = *cx.es.temp_str;
			say_date(&mut cx.rules(), out.data_mut(), &mut date);
			*cx.es.temp_str = out;
			cx.gs.cities[city].founded = date;
		}
		let founded = cx.es.temp_str.view().to_vec();
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.founded = crate::labels::text(&founded);
		}
		centred(cx, &founded, y + 0x1b);
		// Its owner's treasury.
		cx.es.temp_str.data_mut()[0] = 0;
		style(cx, 0x80000000);
		let gold = {
			let leader = &cx.gs.players[owner as usize];
			leader.gold_key + leader.gold_rest
		};
		let mut gold_digits = FixedString::<12>::new();
		write_decimal(gold_digits.data_mut(), gold);
		cx.es.temp_append(gold_digits.view());
		cx.es
			.temp_append(civ3_base::literals::source::STR_SPACE.get());
		let treasury_label = form(cx, id).city_name_texts[2].clone().unwrap_or_default();
		cx.es.temp_append(&treasury_label);
		upper_temp(cx);
		temp_text(cx, left, y + 0x2b);
		// Its population: of each of its sizes a city's ten thousand times the
		// size, and its food's share of the next, with commas between the
		// thousands.
		cx.es.temp_str.data_mut()[0] = 0;
		let people_label = form(cx, id).city_name_texts[1].clone().unwrap_or_default();
		cx.es.temp_append(&people_label);
		cx.es
			.temp_append(civ3_base::literals::source::STR_SPACE.get());
		cx.es
			.temp_append(civ3_base::literals::source::STR_SPACE.get());
		let size = cx.gs.cities[city].population.size;
		let food = cx.gs.cities[city].food * 10000;
		if cost_factor == 0 || (cost_factor == -1 && food == i32::MIN) {
			civ3_base::x86::divide_error("CityManagementWindow::draw_header");
		}
		let people = (size * (size + 1) / 2 * 10000) as u32 + (food / cost_factor) as u32;
		let mut population_digits = FixedString::<12>::new();
		population_digits.assign(&sprintf(STR_UNSIGNED, &[Arg::from(people)]));
		let mut digits = population_digits.view().to_vec();
		// A comma before each three digits from the right.
		let mut k = digits.len();
		while k > 3 {
			k -= 3;
			digits.insert(k, b',');
		}
		cx.es.temp_append(&digits);
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.people = crate::labels::text(cx.es.temp_str.view());
		}
		upper_temp(cx);
		temp_text(cx, left, y + 0x3c);
		// Its owner's government and the date.
		cx.es.temp_str.data_mut()[0] = 0;
		let government = cx.gs.players[owner as usize].government;
		let name = scenario::government(cx.gs, government).name.view().to_vec();
		cx.es.temp_append(&name);
		upper_temp(cx);
		temp_text(cx, right, y + 0x2b);
		cx.es.temp_str.data_mut()[0] = 0;
		append_current_date(&mut cx.rules());
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.empire = format!(
				"{}   ·   {}   ·   {gold} Gold",
				crate::labels::text(cx.es.temp_str.view()),
				crate::labels::text(&name)
			);
		}
		upper_temp(cx);
		temp_text(cx, right, y + 0x3c);
	}
}

impl LuxuryEntry {
	/// A luxury's entry (0x0041cd60): the good and its icon.
	pub fn set(&mut self, gs: &civ3_game::state::GameState, good: i32) {
		self.good = good;
		self.icon = scenario::resource(gs, good).icon;
	}
}

/// The luxuries sorted by their icons (0x00425cf0), equal icons kept in
/// their order, as the original's bubble sort leaves them.
pub fn luxury_list_sort(list: &mut LuxuryList) {
	list.sort_by_key(|entry| entry.icon);
}

impl CityManagementWindow {
	/// The screen's luxuries (0x0041c920) under their heading: of each
	/// luxury the city has, in the order of their icons, its icon and its
	/// owner's spare copies plus one, and the happy faces it gives: with a
	/// marketplace those of the marketplace's table for each in turn
	/// (marketplace_luxury_faces, up to eleven), squeezed into the row; else
	/// one.
	pub fn draw_luxuries(cx: &mut UiCx<'_>, id: WindowId) {
		let surface = SurfaceAt::Form(id);
		let background = form(cx, id).background.0;
		let (bw, bh) = {
			let sprite_data = sprite(cx, background);
			(sprite_data.width, sprite_data.height)
		};
		let left = (cx.gs.scenario.screen_width - bw) / 2;
		let top = (cx.gs.scenario.screen_height - bh) / 2;
		// The luxuries' column: their icons and counts from its left, their
		// faces from the middle to its right; a row each, of a ninth of its
		// height.
		let (column, faces_left, right) = (left + 0x9e, left + 0xce, left + 0x118);
		let font = font_get(cx, 0xc, 0);
		{
			let es = &*cx.es;
			let window = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
			window.set_font(es, font, None, None, None);
			window.set_text_color(0x80000000, !0, 2, 2);
		}
		if let Some(heading) =
			form(cx, id).section_labels[CityManagementWindow::LUXURIES_LABEL].clone()
		{
			Buffer::draw_text(
				cx,
				surface,
				&heading,
				(left + 0xa2) as u32,
				(top + 0x202) as u32,
				heading.len() as i32,
			);
		}
		let row_height = 0xbe / 8;
		let mut y = top + 0x20c + 3;
		let city = shown_city(cx, id);
		let marketplace = City::count_improvements_with_flag(cx.gs, city, 0x400) > 0;
		// The luxuries of the scenario, by their icons.
		let goods = cx.gs.scenario.resource_count;
		let luxury = |cx: &UiCx<'_>, g: i32| scenario::resource(cx.gs, g).is_luxury();
		luxury_list_reset(&mut cx.ui.luxury_list, (goods + 1) as u32);
		let luxuries: Vec<i32> = (0..goods).filter(|&g| luxury(cx, g)).collect();
		for (k, g) in luxuries.into_iter().enumerate() {
			if cx.ui.luxury_list.len() <= k {
				vector_out_of_range();
			}
			cx.ui.luxury_list[k].set(cx.gs, g);
		}
		luxury_list_sort(&mut cx.ui.luxury_list);
		let faces = &civ3_base::literals::source::MARKETPLACE_LUXURY_FACES;
		let mut luxuries: u32 = 0;
		if let Some(phone) = &mut cx.ui.phone {
			phone.city.luxuries.clear();
		}
		let owner = cx.gs.cities[city].owner;
		for good in 0..goods {
			if !City::has_resource(cx.gs, city, good)
				|| !luxury(cx, good)
				|| luxuries as usize == faces.len() - 1
			{
				continue;
			}
			luxuries += 1;
			// Its place among the sorted ones, its icon's.
			let index = cx
				.ui
				.luxury_list
				.iter()
				.position(|entry| entry.good == good);
			if let Some(icon) = index.and_then(|index| luxury_icon(cx, id, index)) {
				draw_sprite(cx, icon, Some(surface), (column + 0xc) as u32, y as u32);
			}
			// "(n)": the owner's spare copies, plus one.
			cx.es.temp_str.data_mut()[0] = 0;
			let spare = cx.gs.players[owner as usize]
				.spare_resources
				.as_ref()
				.expect("a player's spare resources")[good as usize];
			cx.es
				.temp_str
				.assign(civ3_base::literals::source::STR_OPEN_PAREN.get());
			let mut digits = FixedString::<12>::new();
			write_decimal(digits.data_mut(), i32::from(spare) + 1);
			cx.es.temp_append(digits.view());
			cx.es
				.temp_append(civ3_base::literals::source::STR_CLOSE_PAREN.get());
			let text = cx.es.temp_str.view().to_vec();
			Buffer::draw_text(
				cx,
				surface,
				&text,
				column as u32,
				(y + 8) as u32,
				text.len() as i32,
			);
			let face = form(cx, id).icons[CityManagementWindow::LUXURY_ICON].0;
			// The marketplace gives the difference between adjacent table entries.
			let n = if marketplace {
				faces[luxuries as usize] - faces[luxuries as usize - 1]
			} else {
				1
			};
			if let Some(phone) = &mut cx.ui.phone {
				phone.city.luxuries.push((good, n));
			}
			if marketplace {
				let room = (right - column) / 2;
				let w = sprite(cx, face).width / 2;
				let step = if n > 1 && w * n > room {
					let step = (room - w) / (n - 1);
					if w < 1 || step < 1 {
						1
					} else if step > w {
						w
					} else {
						step
					}
				} else {
					w
				};
				for k in 0..n {
					let x = faces_left + k * step;
					draw_sprite(cx, face, Some(surface), x as u32, y as u32);
				}
			} else {
				draw_sprite(cx, face, Some(surface), faces_left as u32, y as u32);
			}
			y += row_height;
		}
	}
}

/// The luxuries' icon at `index` in the screen's array of them: none past
/// the cells that City Screen\luxuries.pcx holds (or without them), where a
/// scenario of more luxuries has the original read past its array.
fn luxury_icon(cx: &UiCx<'_>, id: WindowId, index: usize) -> Option<SpriteRef> {
	form(cx, id)
		.luxury_icons
		.as_ref()
		.and_then(|icons| icons.get(index))
		.copied()
}

/// The explosions' shade tables (Art\ExplosionPalette.pcx's), as the
/// drawing reads them.
pub(crate) fn shade_tables(cx: &UiCx<'_>) -> Vec<u16> {
	cx.gs.scenario.explosion_palette.clone().unwrap_or_default()
}

impl CityManagementWindow {
	/// The unit the city builds drawn onto `surface` (0x004249d0) where its
	/// animation is loaded: its animation advanced; the six planes (types 41
	/// to 46) as their sprites with their shadows in the owner's colours, but
	/// in a game of the setup's kind 2; else the animation's frame in the
	/// owner's colours, centred.
	pub fn draw_production_flic(
		cx: &mut UiCx<'_>,
		id: WindowId,
		surface: Option<SurfaceAt>,
		r#type: i32,
	) {
		let mut colours = [0u8; 0x300];
		let animation = form(cx, id).unit_animation;
		if cx.es.animations[animation.0].holds_art == 0 {
			return;
		}
		<Animation as crate::engine::graphics::animation_step::AnimationStep>::draw_init(
			cx,
			AnimationAt::Engine(animation.0),
			3,
			0,
		);
		// The city screen draws only when the art's version is nonzero.
		let info = cx.es.animations[animation.0]
			.info
			.expect("an animation that holds its art");
		if cx.es.unit_type_arts[info].version == 0 {
			return;
		}
		// The surface's rectangle (its jgl surface's), read without a test
		// for none as the original reads it.
		let bounds = |cx: &mut UiCx<'_>| {
			surface
				.and_then(|at| surface_bounds(cx, at))
				.expect("the surface the unit is drawn on has its jgl surface")
		};
		let shades = shade_tables(cx);
		let city = shown_city(cx, id);
		// The six planes of planes.pcx (types 41 to 46) as their sprites,
		// with their shadows, in the owner's colours, but in a game of the
		// setup's kind 2.
		if !Game::is_mod(cx.gs, 2) && (0x29..0x2f).contains(&r#type) {
			let shadow = cx.ui.small_plane_sprites[(r#type - 0x29) as usize];
			let plane = cx.ui.plane_sprites[(r#type - 0x29) as usize];
			let (ox, oy, tw, th) = {
				let sprite_data = sprite(cx, plane);
				(
					sprite_data.origin_x,
					sprite_data.origin_y,
					sprite_data.trimmed_width,
					sprite_data.trimmed_height,
				)
			};
			let b = bounds(cx);
			let x = (b.right - b.left) / 2 - ox - tw / 2 + b.left;
			let y = (b.bottom - b.top) / 2 - oy - th / 2 + b.top - 5;
			let owner = i32::from(cx.gs.cities[city].owner);
			let scheme = cx.gs.players[owner as usize].colour;
			let palette = player_palette(cx, scheme);
			recolour_icon(cx, palette, Some(plane), &mut colours);
			cx.engine(|calls, ui| {
				calls.with_sprite(shadow, |calls, s| {
					with_destination(calls, ui, surface, |calls, dest| {
						s.draw_16_shadows(calls.es(), dest, x as u32, y as u32, &shades, None);
					});
				});
			});
			draw_sprite(cx, plane, surface, x as u32, y as u32);
			return;
		}
		// The animation's frame in the owner's colours, centred, three
		// pixels down.
		let owner = i32::from(cx.gs.cities[city].owner);
		let palette = {
			let lent = std::mem::take(&mut cx.es.animations[animation.0]);
			let palette = Animation::player_palette(cx.gs, cx.es, &lent, owner);
			cx.es.animations[animation.0] = lent;
			Some(palette)
		};
		let (width, height) = {
			let a = &mut cx.es.animations[animation.0];
			let s = a.player.current_sprite().expect("the animation's frame");
			(s.width, s.height)
		};
		let b = bounds(cx);
		let x = (b.right - width - b.left) / 2;
		let y = (b.bottom - b.top - height) / 2 + 3;
		cx.engine(|calls, ui| {
			let mut frame = std::mem::take(&mut calls.es().animations[animation.0]);
			{
				let s = frame
					.player
					.current_sprite()
					.expect("the animation's frame");
				with_destination(calls, ui, surface, |calls, dest| {
					s.draw_civ3_units(calls.es(), dest, dest, x as u32, y as u32, &shades, palette);
				});
			}
			calls.es().animations[animation.0] = frame;
		});
	}

	/// The production's picture on `form` (0x004228a0, the production
	/// button): an improvement's large icon centred (the improvements' art
	/// read first), or the unit's art.
	pub fn draw_production_unit(cx: &mut UiCx<'_>, r#type: i32, order: i32, on: Option<WindowId>) {
		// Three surfaces of the original's frame, made and destroyed unused.
		let mut surfaces: [Buffer; 3] = std::array::from_fn(|_| Buffer::new(cx));
		let screen = city_form(cx);
		if r#type == City::IMPROVEMENT {
			// The improvement's large icon, centred on the form, 0x13 pixels
			// up.
			CityManagementWindow::check_and_reload_icons(cx, screen);
			let icon = form(cx, screen)
				.improvement_icons_large
				.as_ref()
				.expect("the improvements' icons")[order as u32 as usize];
			let at = on.map(SurfaceAt::Form);
			let width = at.map_or(0, |at| surface_width(cx, at)) as i32;
			let height = at.map_or(0, |at| surface_height(cx, at)) as i32;
			let s = &mut cx.es.sprites[icon];
			s.origin_x = (width - s.trimmed_width) / 2;
			s.origin_y = (height - s.trimmed_height) / 2 - 0x13;
			draw_sprite(cx, icon, at, 0, 0);
		} else if r#type == City::UNIT {
			CityManagementWindow::draw_production_flic(cx, screen, on.map(SurfaceAt::Form), order);
		}
		for surface in surfaces.iter_mut().rev() {
			surface.destruct(cx);
		}
	}
}

/// `f` given the destination surface at `at` (none for none), lent out of
/// its place.
fn with_destination(
	calls: &mut crate::state::EngineCalls<'_>,
	ui: &mut crate::state::InterfaceState,
	at: Option<SurfaceAt>,
	f: impl FnOnce(&mut crate::state::EngineCalls<'_>, Option<&Buffer>),
) {
	match at {
		None => f(calls, None),
		Some(SurfaceAt::Engine(surface)) => {
			calls.with_surface(surface, |calls, d| f(calls, Some(d)))
		}
		Some(SurfaceAt::Form(form)) => {
			f(calls, Some(&ui.windows.part::<GraphicWindow>(form).surface))
		}
	}
}

/// The palette of a player's colour scheme (`Leader::colour`), as the city
/// screen's header inlines it: none for a scheme past the 32, an edited
/// save's, where the original reads past the palettes.
pub fn player_palette(cx: &UiCx<'_>, scheme: i32) -> Option<civ3_engine::flc::Civ3PaletteRef> {
	cx.es
		.unit_art
		.palettes
		.get(scheme as u32 as usize)
		.copied()
		.flatten()
}

/// A unit's icon in a player's colours, as the city screen's header
/// inlines it: the first 0x40 colours of `palette` copied into `colours`
/// (a buffer of the caller's frame, three bytes a colour) where it has a
/// jgl palette, then into the icon's palette where there is an icon with a
/// jgl sprite.
pub fn recolour_icon(
	cx: &mut UiCx<'_>,
	palette: Option<civ3_engine::flc::Civ3PaletteRef>,
	icon: Option<civ3_engine::flc::SpriteRef>,
	colours: &mut [u8; 0x300],
) {
	const FIRST: u32 = 0;
	const COUNT: u32 = 0x40;
	if let Some(source) = palette.and_then(|p| cx.es.palettes[p].jgl_palette) {
		cx.es.jgl_state.palettes[source].get_entries(colours, FIRST, COUNT);
	}
	let Some(icon) = icon else {
		return;
	};
	if let Some(graphics) = cx.es.sprites[icon].jgl_sprite {
		// An 8-bit jgl sprite has its palette, which the original calls
		// unchecked.
		if let Some(target) = cx.es.jgl_state.sprites[graphics].palette() {
			cx.es.jgl_state.palettes[target].set_entries(colours, FIRST, COUNT);
		}
	}
}

/// The production list's choice (its on_select, cdecl), of the global
/// screen.
pub fn city_management_production_choose(cx: &mut UiCx<'_>, id: i32) {
	let screen = city_form(cx);
	CityManagementWindow::choose_order(cx, screen, id);
}

/// A reset entry: no good and the icon 1000.
const RESET_ENTRY: LuxuryEntry = LuxuryEntry {
	good: -1,
	icon: 1000,
};

/// The luxuries' list's static constructor, entry 0x00680010 of the C
/// runtime's table of initialisers, and the destructor it gives atexit.
pub fn luxury_list_static_initialize(cx: &mut UiCx<'_>) {
	luxury_list_construct(&mut cx.ui.luxury_list);
	crate::engine::window::window_statics::at_exit(
		cx,
		crate::engine::window::window_statics::ExitDestroyer::LuxuryListStaticDestroy,
	);
}

pub fn luxury_list_static_destroy(cx: &mut UiCx<'_>) {
	luxury_list_destruct(&mut cx.ui.luxury_list);
}

/// The luxuries' list's constructor: 100 reset entries.
pub fn luxury_list_construct(list: &mut LuxuryList) {
	*list = vec![RESET_ENTRY; 100];
}

/// Its destructor.
pub fn luxury_list_destruct(list: &mut LuxuryList) {
	*list = Vec::new();
}

/// The vector emptied, then made `count` reset entries long.
pub fn luxury_list_reset(list: &mut LuxuryList, count: u32) {
	list.clear();
	list.resize(count as usize, RESET_ENTRY);
}

#[cfg(test)]
mod tests {
	use super::*;

	fn entry(good: i32, icon: i32) -> LuxuryEntry {
		LuxuryEntry { good, icon }
	}

	#[test]
	fn luxuries_sort_by_icon_keeping_ties_in_order() {
		// The swap is on a greater icon only, so equal icons keep their
		// order; the reset entries' icon 1000 sorts them last.
		let mut list = vec![
			entry(5, 7),
			RESET_ENTRY,
			entry(2, 3),
			entry(9, 7),
			entry(4, 1),
			entry(6, 3),
		];
		luxury_list_sort(&mut list);
		assert_eq!(
			list,
			[
				entry(4, 1),
				entry(2, 3),
				entry(6, 3),
				entry(5, 7),
				entry(9, 7),
				RESET_ENTRY
			]
		);
		let mut empty = LuxuryList::new();
		luxury_list_sort(&mut empty);
		assert!(empty.is_empty());
	}
}
