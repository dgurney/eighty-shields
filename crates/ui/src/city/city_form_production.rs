//! The city screen's buttons, its production list and its production queue:
//! the button handler, the list of what the city can build that the
//! production button opens, the queue's window beside it and its rows,
//! Shift's other texts of the list's rows, and the mouse's wheel over the
//! units in the city.
//!
//! The colours are RGB555's: the originals ask `JGLSys::screen_mask` (slot 0xb4)
//! for each, even black, which answers 0 (jgl's BufferFormat).

use civ3_base::FixedString;
use civ3_base::text::cstr;
use civ3_engine::drawing::FontRef;
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_civ_sound;
use civ3_game::biq::unit_type::UnitPrototype;
use civ3_game::city::City;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::scenario;
use civ3_game::unit::unit_screens::icon_index;

use crate::aerial_view::CityView;
use crate::choice_grid::SpriteBoxState;
use crate::city::city_form_methods::{
	city_form, controls_inline, cursor_id, cursor_tag, draw_sprite, each_improvement, form,
	form_mut, player_palette, queue_surface, queued_or_built, recolour_icon, shown_city, unit_icon,
};
use crate::city_form::{CityManagementWindow, CityWindowListBox};
use crate::controls::list_box::{
	list_part_set_fonts, list_set_alternate_text_style, list_set_normal_text_style,
	list_set_selected_text_style,
};
use crate::controls::list_box_draw::PARENT_BACKGROUND;
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{surface_bounds, surface_height, surface_width};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::governor::Governor;
use crate::list_box::{
	ClickOnlyListBox, ListBox, ListBoxBase, ListBoxSelect, ListRowDraw, ListRowText,
};
use crate::popup::BasePopup;
use crate::source_literals::STR_COLON;
use crate::state::UiCx;

const STR_BAR: &[u8] = b"|";

const TURNS_NEVER: i32 = 9999;

/// A number's digits after temp_str's text.
fn append_decimal(cx: &mut UiCx<'_>, value: i32) {
	let digits = value.to_string();
	cx.es.temp_append(digits.as_bytes());
}

/// The three fonts of a list's text, each the interface's 10 of style 0.
fn set_list_fonts(cx: &mut UiCx<'_>, list: WindowId) {
	let a = font_get(cx, 0xa, 0);
	let b = font_get(cx, 0xa, 0);
	let f = font_get(cx, 0xa, 0);
	list_part_set_fonts(cx, list, f, b, a);
}

/// The chosen row's text colour.
const CHOSEN_COLOR: u32 = 0x800001d7;

/// A text of the queue's title drawn centred into its window's surface.
fn draw_queue_title(
	cx: &mut UiCx<'_>,
	id: WindowId,
	font: Option<FontRef>,
	title: Option<Vec<u8>>,
) {
	let surface = queue_surface(cx, id);
	// The original reads the rectangle without a test, as the queue's
	// window always has a jgl surface.
	let bounds = surface_bounds(cx, surface);
	let Some(title) = title else {
		return;
	};
	let r = bounds.expect("the queue's window has its surface");
	let width = r.right - r.left;
	Buffer::draw_text_centered_in(
		cx,
		surface,
		font,
		&title,
		5,
		0xb,
		width as u32,
		title.len() as i32,
	);
}

/// The queue's bar drawn below its list.
fn draw_queue_bar(cx: &mut UiCx<'_>, id: WindowId) {
	let queue = form(cx, id).queue_list.id;
	let bottom = cx.ui.windows.window(queue).area_bottom;
	let bar = form(cx, id).queue_bar.0;
	let at = queue_surface(cx, id);
	draw_sprite(cx, bar, Some(at), 3, (bottom + 0xa) as u32);
}

/// A row's height in the production queue, which it is as high as.
const QUEUE_ROW_HEIGHT: i32 = 0x11;

/// The key's bit of Shift held (CityManagementWindow::on_key_click strips it with Ctrl's).
const SHIFT_KEY: u32 = 0x10000;

/// The popup's place that `BasePopup::set_position` keeps as it is.
const POPUP_KEEP: i32 = 0x2000;

impl CityManagementWindow {
	/// A button of the screen pressed (0x0041b6c0, its vtable's slot 0xd4),
	/// by its id (CityManagementWindow's button ids), only the close and the City View
	/// for another's city (but outside a network game with the debug bits'
	/// 4): the production list and its queue shown or closed, the City View
	/// opened, the screen closed, the next or the previous city, the
	/// production hurried, a citizen drafted (sent as a message in a network
	/// game), the governor opened, or a popup of the city's strategic
	/// resources and the player's count of each.
	pub fn button(cx: &mut UiCx<'_>, id: WindowId, button: i32) {
		let city = shown_city(cx, id);
		let screen_player = crate::city::city_form_methods::screen_player(cx);
		if u32::from(cx.gs.cities[city].owner) != screen_player as u32
			&& (is_multiplayer(cx.gs) || !Game::has_debug_bit(cx.gs, 4))
			&& button != CityManagementWindow::CLOSE_ID
			&& button != CityManagementWindow::CITY_VIEW_ID
		{
			return;
		}
		match button {
			CityManagementWindow::PRODUCTION_ID => {
				if form(cx, id).list_shown != 0 {
					play_civ_sound(&mut cx.rules(), 8);
					let window = form(cx, id).queue_window.id;
					dispatch::hide(cx, window);
					CityManagementWindow::close_production(cx, id);
					CityManagementWindow::close_queue(cx, id);
				} else {
					play_civ_sound(&mut cx.rules(), 9);
					CityManagementWindow::open_production_queue(cx, id);
				}
			}
			CityManagementWindow::CITY_VIEW_ID => {
				if cx.gs.scenario.game_setup.is_scenario != 0 {
					return;
				}
				play_civ_sound(&mut cx.rules(), 7);
				let aerial = cx.ui.city_view.id;
				CityView::goto_city(cx, aerial, Some(city));
				cx.gs.scenario.map.renderer.city = form(cx, id).city;
				let (x, y) = {
					let city_data = &cx.gs.cities[city];
					(i32::from(city_data.x), i32::from(city_data.y))
				};
				let main = cx.ui.console.id;
				crate::main_screen::Console::center_on(cx, main, x, y + 2, 1, 0);
				dispatch::redraw(cx, id);
			}
			CityManagementWindow::CLOSE_ID => {
				tooltip_hide(cx);
				play_civ_sound(&mut cx.rules(), 1);
				CityManagementWindow::close_city_management(cx, id);
			}
			CityManagementWindow::NEXT_ID => {
				play_civ_sound(&mut cx.rules(), 0x20);
				CityManagementWindow::next_city(cx, id);
			}
			CityManagementWindow::PREVIOUS_ID => {
				play_civ_sound(&mut cx.rules(), 0x1f);
				CityManagementWindow::previous_city(cx, id);
			}
			CityManagementWindow::HURRY_ID => {
				City::hurry_production(&mut cx.rules(), city, 0);
				dispatch::redraw(cx, id);
			}
			CityManagementWindow::DRAFT_ID => {
				if !City::can_draft_citizen(cx.gs, city, None) {
					return;
				}
				if is_multiplayer(cx.gs) {
					let city_id = cx.gs.cities[city].id;
					crate::net::senders::send_right_click_citizen(cx, city_id, -1, -1, -1, 0);
				} else {
					City::draft_citizen(&mut cx.rules(), city);
				}
			}
			CityManagementWindow::GOVERNOR_ID => {
				let governor = cx.ui.governor.id;
				cx.ui.windows.part_mut::<Governor>(governor).city = cx.gs.cities[city].id;
				Governor::open_dialog(cx, governor);
				dispatch::redraw(cx, id);
			}
			CityManagementWindow::RESOURCES_ID => {
				// The strategic resources the city has, with the player's
				// count of each (its spare copies and this one), as a popup of
				// pictures, ten rows a column.
				let popup = crate::popup::popup::popup_form(cx);
				BasePopup::clear_choices(cx, popup, 0, 0);
				BasePopup::set_position(cx, popup, POPUP_KEEP, 0x28);
				let title =
					form(cx, id).section_labels[CityManagementWindow::RESOURCES_LABEL].clone();
				BasePopup::set_title(cx, popup, title.as_deref());
				let choices = BasePopup::choices(cx, popup);
				cx.ui
					.windows
					.part_mut::<ListBoxBase>(choices)
					.most_column_rows = 10;
				// The map renderer keeps its icons by value, and the popup's
				// pictures are sprites of the engine's arena: each icon shows
				// through a copy there that shares its jgl sprite, as the
				// original's popup shares the renderer's, which goes once the
				// popup has shown.
				let mut copies = Vec::new();
				for g in (0..cx.gs.scenario.resource_count).rev() {
					if !City::has_resource(cx.gs, city, g) {
						continue;
					}
					if !scenario::resource(cx.gs, g).is_strategic() {
						continue;
					}
					cx.es.temp_str.data_mut()[0] = 0;
					let name = scenario::resource(cx.gs, g).name.view().to_vec();
					cx.es.temp_append(&name);
					cx.es.temp_append(STR_COLON);
					let owner = cx.gs.cities[city].owner;
					let spare = cx.gs.players[owner as usize]
						.spare_resources
						.as_ref()
						.expect("a player's spare resources")[g as usize];
					append_decimal(cx, i32::from(spare) + 1);
					let icon = scenario::resource(cx.gs, g).icon;
					let sprite = crate::map::map_renderer::good_icon(cx.gs, icon, false)
						.map(|s| s.clone())
						.map(|s| cx.es.sprites.insert(s));
					copies.extend(sprite);
					let choices = BasePopup::choices(cx, popup);
					let pictures = SpriteBoxState::of(&cx.ui.windows, choices)
						.pictures
						.list
						.count;
					cx.ui.windows.part_mut::<BasePopup>(popup).inline_picture =
						if pictures != 0 { None } else { sprite };
					let caption = cx.es.temp_str.view().to_vec();
					crate::controls::choice_grid::popup_picture_set(
						cx,
						choices,
						sprite,
						Some(&caption),
						g,
					);
				}
				BasePopup::exec(cx, popup, 0, None);
				for copy in copies {
					BasePopup::drop_picture(cx, popup, copy);
					cx.es.sprites.remove(copy);
				}
			}
			_ => {}
		}
	}
}

/// The production list's row's picture (0x0041c680, ListBox::row_draw,
/// cdecl): the unit's icon in its owner's colours or the improvement's, at
/// (x, y) on `form`.
pub fn city_management_draw_production_row(
	cx: &mut UiCx<'_>,
	on: WindowId,
	id: i32,
	x: i32,
	y: i32,
) {
	// The palette's 0x40 colours that the unit's icon takes from its
	// owner's colours, a local whose address the original passes on.
	let mut colours = [0u8; 0x300];
	let screen = city_form(cx);
	// The row the list draws is its rows' cursor's, whose item's tag is the
	// order's type.
	let list = form(cx, screen).production_list.id;
	let r#type = cursor_tag(cx, list);
	let sprite = if r#type == City::UNIT as u32 {
		let owner = i32::from(cx.gs.cities[shown_city(cx, screen)].owner);
		let icon = icon_index(&mut cx.rules(), id, owner, 0);
		let sprite = unit_icon(cx, icon);
		let scheme = cx.gs.players[owner as usize].colour;
		let palette = player_palette(cx, scheme);
		recolour_icon(cx, palette, sprite, &mut colours);
		let Some(sprite) = sprite else {
			return;
		};
		sprite
	} else if r#type == City::IMPROVEMENT as u32 {
		CityManagementWindow::check_and_reload_icons(cx, screen);
		form(cx, screen)
			.improvement_icons_small
			.as_ref()
			.expect("the improvements' icons")[id as u32 as usize]
	} else {
		return;
	};
	draw_sprite(cx, sprite, Some(SurfaceAt::Form(on)), x as u32, y as u32);
}

/// The production list's row's text (0x004237c0, ListBox::draw_entire_row,
/// cdecl): the order's name and its turns apart at their `|`, in the row's
/// two halves: 1, or 0 for a text without one.
pub fn city_management_draw_production_text(
	cx: &mut UiCx<'_>,
	on: WindowId,
	rect: &mut UiRect,
	text: Option<&[u8]>,
) -> u32 {
	// The row's box and its text, locals whose addresses the original
	// passes on: the text is two, a name and the turns, apart at its `|`.
	let mut r = *rect;
	let mut line = FixedString::<0x100>::new();
	// Cut to the buffer, which a long labels.txt name runs the original's
	// on past.
	line.assign_truncated(cstr::view(text.unwrap_or_default()));
	let Some(bar) = line.view().iter().position(|&c| c == b'|') else {
		return 0;
	};
	let name = line.view()[..bar].to_vec();
	let second = line.view()[bar + 1..].to_vec();
	// The name's box ends at half the box's width (as a right edge, from
	// the screen's left, whatever the box's left): what the name has of it
	// past the left.
	let half = (rect.right - rect.left) / 2;
	r.right = half;
	let surface = SurfaceAt::Form(on);
	let width = Buffer::text_width(cx, surface, Some(&name)) as i32;
	if width < half - r.left {
		r = r.inflated(0, (-12i32) as u32);
	} else {
		r.top = (r.top as u32 + 6) as i32;
		r.bottom = (r.bottom as u32 + 6) as i32;
	}
	r.left += 0x26;
	r.right += 0x26;
	Buffer::draw_wrapped_text(cx, surface, Some(&name), &mut r, None, None);
	r.left = r.right + 4;
	r.right = rect.right;
	Buffer::draw_wrapped_text(cx, surface, Some(&second), &mut r, None, None);
	1
}

impl CityManagementWindow {
	/// The production list made and shown in the queue's window
	/// (0x0041cd80): the units the city can build, by era and land, sea and
	/// air, then its improvements (plain, of capitalization's kind, wonders,
	/// small wonders and the spaceship's parts), each a row of its order's
	/// text, of a value of 1 where it is queued, built or not yet buildable.
	pub fn open_production_picker(cx: &mut UiCx<'_>, id: WindowId) {
		let window = form(cx, id).queue_window.id;
		let queue = form(cx, id).queue_list.id;
		let height = surface_height(cx, SurfaceAt::Form(window)) as i32;
		let bottom = height - cx.ui.windows.window(queue).area_bottom - 0x1e;
		let width = surface_width(cx, SurfaceAt::Form(window)) as i32;
		let rect = UiRect {
			left: 0,
			top: 0,
			right: width - 10,
			bottom,
		};
		scroll_bar_defaults_small(cx);
		let city = shown_city(cx, id);
		let units = (0..cx.gs.scenario.unit_type_count)
			.filter(|&t| City::can_build_unit(cx.gs, city, t, true, false))
			.count();
		let improvements = (0..cx.gs.scenario.building_count)
			.filter(|&b| City::can_build_improvement(cx.gs, city, b, false))
			.count();
		let rows = (units + improvements) as i32;
		let list = form(cx, id).production_list.id;
		let tagged = cx.ui.windows.part_mut::<ClickOnlyListBox>(list);
		tagged.parent = Some(id);
		tagged.capacity = rows;
		if tagged.values.is_none() {
			// operator new of `rows` dwords, whose contents nothing reads
			// before the adds write them.
			tagged.values = Some(vec![0; ((4 * rows as u32) / 4) as usize]);
		}
		tagged.count = 0;
		ClickOnlyListBox::set_rect(cx, list, &rect);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.selecting = 1;
		lb.row_draw = Some(ListRowDraw::CityManagementWindowDrawProductionRow);
		lb.draw_entire_row = Some(ListRowText::CityManagementWindowDrawProductionText);
		lb.part.fixed_row_height = 0x2a;
		set_list_fonts(cx, list);
		list_set_normal_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		let chosen = 0x80004210u32;
		list_set_selected_text_style(cx, list, chosen as i32, -1, 1, 1);
		list_set_alternate_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.selected_text = CHOSEN_COLOR as i32;
		lb.selected_frame_width = 0;
		lb.row_color = !0;
		lb.selected_tint_percent = 0;
		lb.part.frame_width = 0;
		lb.part.text_indent = 0x20;
		lb.part.gap = 0;
		lb.part.height = rect.bottom - rect.top;
		lb.on_select = Some(ListBoxSelect::CityManagementWindowProductionChoose);
		cx.ui.windows.window_mut(list).flags |= PARENT_BACKGROUND | ListBox::SCROLLS_DOWN;
		let add = |cx: &mut UiCx<'_>, order: i32, r#type: i32, value: u32| {
			let Some(text) = CityManagementWindow::production_string(cx, id, order, true, r#type)
			else {
				return;
			};
			ClickOnlyListBox::add(cx, list, Some(&text), order, value, r#type as u32);
		};
		// The units, by era (that of the advance each needs, the first's for
		// none), and in each by land, sea and air.
		for era in 0..4 {
			for kind in [UnitPrototype::LAND, UnitPrototype::SEA, UnitPrototype::AIR] {
				for unit_type in 0..cx.gs.scenario.unit_type_count {
					let (class, tech) = {
						let prototype = scenario::unit_type(cx.gs, unit_type);
						(prototype.unit_class, prototype.required_tech)
					};
					if class != kind {
						continue;
					}
					let tech_era = if tech == -1 {
						0
					} else {
						scenario::tech(cx.gs, tech).era
					};
					if tech_era != era {
						continue;
					}
					if !City::can_build_unit(cx.gs, city, unit_type, true, false) {
						continue;
					}
					add(cx, unit_type, City::UNIT, 0);
				}
			}
		}
		// The improvements: the plain ones, the capitalization's kind, the
		// wonders and the small wonders, and the spaceship's parts. A row's
		// value is 1 where the city has it queued or builds it, or could
		// build it only once another goes.
		each_improvement(cx, |cx, b| {
			if !City::can_build_improvement(cx.gs, city, b, false) {
				return;
			}
			let value = u32::from(
				queued_or_built(cx, city, b) || !City::can_build_improvement(cx.gs, city, b, true),
			);
			add(cx, b, City::IMPROVEMENT, value);
		});
		// Attached to the queue's window, beside the queue; nothing chosen.
		let top = cx.ui.windows.window(queue).area_bottom + 0x14;
		dispatch::attach_to(cx, list, Some(window), 5, top, 0x20);
		ListBox::set_selected_pos(cx, list, -1, 1);
		cx.ui.windows.window_mut(list).flags |= PARENT_BACKGROUND;
		dispatch::show(cx, list, 0);
		form_mut(cx, id).list_shown = 1;
	}

	/// The production queue's list filled and shown (0x0041da40): a row of
	/// each order queued, numbered from 2, and an empty one where there is
	/// room; the city's chosen row chosen.
	pub fn show_queue(cx: &mut UiCx<'_>, id: WindowId) {
		let city = shown_city(cx, id);
		let count = cx.gs.cities[city].queue_count;
		let more = i32::from(count != City::QUEUE_CAPACITY);
		let window = form(cx, id).queue_window.id;
		let width = surface_width(cx, SurfaceAt::Form(window)) as i32;
		let rect = UiRect {
			left: 0,
			top: 0,
			right: width - 10,
			bottom: (count + more) * QUEUE_ROW_HEIGHT,
		};
		scroll_bar_defaults_small(cx);
		let list = form(cx, id).queue_list.id;
		let tagged = cx.ui.windows.part_mut::<ClickOnlyListBox>(list);
		tagged.parent = Some(id);
		tagged.capacity = City::QUEUE_CAPACITY;
		if tagged.values.is_none() {
			tagged.values = Some(vec![0; City::QUEUE_CAPACITY as usize]);
		}
		tagged.count = 0;
		ClickOnlyListBox::set_rect(cx, list, &rect);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.selecting = 1;
		lb.part.fixed_row_height = QUEUE_ROW_HEIGHT;
		set_list_fonts(cx, list);
		list_set_normal_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		list_set_selected_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		list_set_alternate_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.part.height = rect.bottom - rect.top;
		lb.selected_frame_width = 0;
		lb.selected_text = CHOSEN_COLOR as i32;
		lb.row_color = !0;
		lb.selected_tint_percent = 0;
		lb.part.frame_width = 0;
		lb.part.text_indent = 8;
		lb.part.gap = 0;
		// A row of each order queued, numbered from 2 (the first is the
		// city's order), and an empty row where there is room.
		for k in 0..=cx.gs.cities[city].queue_count {
			cx.es.temp_str.data_mut()[0] = 0;
			append_decimal(cx, k + 2);
			cx.es
				.temp_append(civ3_base::literals::source::STR_PERIOD_SPACES);
			let queue_count = cx.gs.cities[city].queue_count;
			if k < queue_count {
				let order = cx.gs.cities[city].queue[k as usize];
				if order.r#type == City::IMPROVEMENT {
					let name = scenario::building(cx.gs, order.id).name.view().to_vec();
					cx.es.temp_append(&name);
				} else if order.r#type == City::UNIT {
					let name = scenario::unit_type(cx.gs, order.id).name.view().to_vec();
					cx.es.temp_append(&name);
				}
			} else if queue_count < City::QUEUE_CAPACITY {
				let empty = form(cx, id).queue_texts[2].clone().unwrap_or_default();
				cx.es.temp_append(&empty);
			} else {
				continue;
			}
			let text = cx.es.temp_str.view().to_vec();
			ClickOnlyListBox::add(cx, list, Some(&text), k, 0, 0);
		}
		dispatch::attach_to(cx, list, Some(window), 5, 0x20, 0x20);
		if cx.gs.cities[city].queue_count == 0 {
			cx.gs.cities[city].queue_row = 0;
		}
		let rows = cx.ui.windows.part::<ListBoxBase>(list).rows.list.count;
		if cx.gs.cities[city].queue_row > rows {
			ListBox::set_selected_pos(cx, list, rows - 1, 1);
			cx.gs.cities[city].queue_row =
				cx.ui.windows.part::<ListBoxBase>(list).rows.list.count - 1;
		} else {
			let row = cx.gs.cities[city].queue_row;
			ListBox::set_selected_pos(cx, list, row, 1);
		}
		cx.ui.windows.part_mut::<ListBox>(list).on_select =
			Some(ListBoxSelect::CityManagementWindowQueueChoose);
		cx.ui.windows.window_mut(list).flags |= PARENT_BACKGROUND;
		form_mut(cx, id).queue_shown = 1;
		dispatch::show(cx, list, 0);
		dispatch::redraw(cx, id);
	}

	/// The production queue's window shown (0x0041de90): its box and title,
	/// its list where not yet shown, the production list, and its bar.
	pub fn open_production_queue(cx: &mut UiCx<'_>, id: WindowId) {
		let window = form(cx, id).queue_window.id;
		let queue_box = form(cx, id).queue_box.0;
		let at = queue_surface(cx, id);
		draw_sprite(cx, queue_box, Some(at), 0, 0);
		let font = font_get(cx, 0xa, 1);
		let title = form(cx, id).queue_texts[0].clone();
		draw_queue_title(cx, id, font, title);
		dispatch::show(cx, window, 0);
		if form(cx, id).queue_shown == 0 {
			CityManagementWindow::show_queue(cx, id);
		}
		CityManagementWindow::open_production_picker(cx, id);
		draw_queue_bar(cx, id);
		dispatch::update(cx, window);
	}
}

impl CityWindowListBox {
	/// Each row of the production list given its order's text anew
	/// (0x004251e0), of the stored figures or, with `stored` false, the
	/// other one, from the first row on.
	pub fn relabel(cx: &mut UiCx<'_>, id: WindowId, stored: bool) {
		let screen = city_form(cx);
		cx.ui.windows.part_mut::<ListBoxBase>(id).rows.list.rewind();
		let current = |cx: &UiCx<'_>| {
			let rows = &cx.ui.windows.part::<ListBoxBase>(id).rows;
			rows.list
				.first
				.and_then(|_| rows.list.current(&cx.es.name_nodes))
		};
		let mut item = current(cx);
		let count = cx.ui.windows.part::<ListBoxBase>(id).rows.list.count;
		for _ in 0..count {
			let r#type = cursor_tag(cx, id);
			let row_id = cursor_id(cx, id);
			let text =
				CityManagementWindow::production_string(cx, screen, row_id, stored, r#type as i32);
			let item_ref = item.expect("a row's item");
			cx.es.name_items[item_ref].name = text;
			if cx
				.ui
				.windows
				.part::<ListBoxBase>(id)
				.rows
				.list
				.first
				.is_none()
			{
				item = None;
			} else {
				let es = &*cx.es;
				cx.ui
					.windows
					.part_mut::<ListBoxBase>(id)
					.rows
					.list
					.advance(&es.name_nodes);
				item = current(cx);
			}
		}
	}
}

impl CityManagementWindow {
	/// A key down or up (0x0041f310, the vtable's slot 0x148): for the
	/// player's city (or another's outside a network game with the debug
	/// bits' 4), Shift's held over the production queue shows the list's
	/// other texts and the queue's other title until it is let go; the
	/// tutorial told of the key; then the window's handling of it.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
		let city = shown_city(cx, id);
		if controls_inline(cx, city) {
			let window = form(cx, id).queue_window.id;
			// The list's texts and the queue's title of Shift held, red, or let
			// go.
			let relabel = |cx: &mut UiCx<'_>, held: bool, title: Option<Vec<u8>>| {
				cx.ui.city_form_shift_held = u8::from(held);
				let list = form(cx, id).production_list.id;
				let queue = form(cx, id).queue_list.id;
				CityWindowListBox::relabel(cx, list, !held);
				ClickOnlyListBox::city_refresh(cx, list);
				dispatch::hide(cx, list);
				dispatch::hide(cx, queue);
				let queue_box = form(cx, id).queue_box.0;
				let at = queue_surface(cx, id);
				draw_sprite(cx, queue_box, Some(at), 0, 0);
				let font = font_get(cx, 0xa, 1);
				let color = if held { 0x80007c00 } else { 0x80000000 };
				cx.ui
					.windows
					.part_mut::<GraphicWindow>(window)
					.surface
					.set_text_color(color, !0, 2, 2);
				draw_queue_title(cx, id, font, title);
				dispatch::show(cx, list, 0);
				dispatch::show(cx, queue, 0);
				draw_queue_bar(cx, id);
			};
			let shift = cx.ui.city_form_shift_held != 0;
			if key & SHIFT_KEY != 0 && Window::shown(cx, window) != 0 && !shift {
				if down != 0 {
					let title = form(cx, id).queue_texts[1].clone();
					relabel(cx, true, title);
				}
			} else if down == 0 && shift && Window::shown(cx, window) != 0 {
				let title = form(cx, id).queue_texts[0].clone();
				relabel(cx, false, title);
			}
			if !is_multiplayer(cx.gs) && cx.gs.tutorial.active != 0 {
				crate::popup::tutorial_popup::tutorial_key_check(cx);
			}
		}
		Window::route_key(cx, id, key, down);
	}

	/// The mouse's wheel (0x004257c0, the vtable's slot 0x64): over the
	/// units in the city, their rows scrolled by one.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		let form_data = form(cx, id).units_box;
		if x < form_data[0] || x > form_data[2] || y > form_data[3] || y < form_data[1] {
			return;
		}
		let f = form_mut(cx, id);
		if delta > 0 {
			if f.first_unit_row <= 0 {
				return;
			}
			f.first_unit_row -= 1;
		} else {
			if f.first_unit_row >= f.units_rows {
				return;
			}
			f.first_unit_row += 1;
		}
		dispatch::redraw(cx, id);
	}

	/// The scroll bar's change of the units' rows (0x00425830).
	pub fn units_scroll(cx: &mut UiCx<'_>, id: WindowId, _: i32, position: i32) {
		form_mut(cx, id).first_unit_row = position;
		dispatch::redraw(cx, id);
	}

	/// An order's row text (0x00424c50), which the production list's fill
	/// and refresh add (`type` City's order type, `id` its record's index,
	/// `use_stored` whether its turns are of the city's stored figures):
	/// a unit's name, two spaces, its attack, its bombard strength in
	/// parentheses where it has one, its defence and its moves under the
	/// shown city's owner in roads' steps, dot-separated; an improvement's
	/// name. Then, where the city would build it in fewer turns than
	/// `TURNS_NEVER`, a bar, the turns and the screen's "turn" or "turns".
	/// A copy of it, or none where it is empty; temp_str holds it.
	pub fn production_string(
		cx: &mut UiCx<'_>,
		id: WindowId,
		order: i32,
		use_stored: bool,
		r#type: i32,
	) -> Option<Vec<u8>> {
		cx.es.temp_str.data_mut()[0] = 0;
		let city = shown_city(cx, id);
		let space = civ3_base::literals::source::STR_SPACE.get();
		if r#type == City::UNIT {
			let unit = scenario::unit_type(cx.gs, order).clone();
			cx.es.temp_append(unit.name.view());
			cx.es.temp_append(space);
			cx.es.temp_append(space);
			append_decimal(cx, unit.attack);
			if unit.bombard_strength > 0 {
				cx.es
					.temp_append(civ3_base::literals::source::STR_OPEN_PAREN.get());
				append_decimal(cx, unit.bombard_strength);
				cx.es
					.temp_append(civ3_base::literals::source::STR_CLOSE_PAREN.get());
			}
			cx.es
				.temp_append(civ3_base::literals::source::STR_DOT.get());
			append_decimal(cx, unit.defence);
			cx.es
				.temp_append(civ3_base::literals::source::STR_DOT.get());
			let owner = i32::from(cx.gs.cities[city].owner);
			let moves = scenario::unit_type(cx.gs, order).max_move_points(cx.gs, owner);
			let rate = cx.gs.scenario.rules.road_movement_rate;
			append_decimal(cx, moves / rate);
		} else {
			let name = scenario::building(cx.gs, order).name.view().to_vec();
			cx.es.temp_append(&name);
		}
		let kind = if r#type == City::UNIT {
			City::UNIT
		} else {
			City::IMPROVEMENT
		};
		let turns = City::turns_to_build(cx.gs, city, kind, order, use_stored);
		if turns < TURNS_NEVER {
			cx.es.temp_append(STR_BAR);
			append_decimal(cx, turns);
			cx.es.temp_append(space);
			let label = if turns == 1 {
				CityManagementWindow::TURN_LABEL
			} else {
				CityManagementWindow::TURNS_LABEL
			};
			let text = form(cx, id).section_labels[label]
				.clone()
				.unwrap_or_default();
			cx.es.temp_append(&text);
		}
		let text = cx.es.temp_str.view();
		(!text.is_empty()).then(|| text.to_vec())
	}
}

/// The queue's list's on_select, whose id it ignores: the queue's chosen
/// row (its list part's) kept as the shown city's.
pub fn city_management_queue_choose(cx: &mut UiCx<'_>, _: i32) {
	let screen = city_form(cx);
	let city = shown_city(cx, screen);
	let queue = form(cx, screen).queue_list.id;
	let selected = cx.ui.windows.part::<ListBoxBase>(queue).selected;
	cx.gs.cities[city].queue_row = selected;
}
