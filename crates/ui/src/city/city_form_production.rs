//! The city screen's buttons, its production list and its production queue:
//! the button handler, the list of what the city can build that the
//! production button opens, the queue's window beside it and its rows,
//! Shift's other texts of the list's rows, and the mouse's wheel over the
//! units in the city.
//!
//! The colours are RGB555's: the originals ask jgl's IsRGB565 (slot 0xb4)
//! for each, even black, which answers 0 (jgl's SurfaceFormat).

use civ3_base::FixedString;
use civ3_base::text::cstr;
use civ3_engine::drawing::DrawingFontRef;
use civ3_engine::pcx::Surface;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_game::audio_policy::play_sound_effect;
use civ3_game::biq::unit_type::UnitType;
use civ3_game::city::City;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::scenario;
use civ3_game::unit::unit_screens::icon_index;

use crate::aerial_view::AerialView;
use crate::choice_grid::ChoiceGridState;
use crate::city::city_form_methods::{
	city_form, controls_inline, cursor_id, cursor_tag, draw_sprite, each_improvement, form,
	form_mut, kept_text, player_palette, queue_surface, recolour_icon, shown_city, unit_icon,
};
use crate::city_form::{CityForm, CityList};
use crate::controls::list_box::{
	list_part_set_fonts, list_set_alternate_text_style, list_set_normal_text_style,
	list_set_selected_text_style,
};
use crate::controls::scroll_bar::scroll_bar_defaults_small;
use crate::controls::ui_styles::font_get;
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::window_helpers::{surface_bounds, surface_height, surface_width};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::governor::Governor;
use crate::list_box::{
	ListBox, ListBoxBase, ListBoxSelect, ListRowDraw, ListRowText, TaggedListBox,
};
use crate::popup::Popup;
use crate::source_literals::str_colon;
use crate::state::UiCx;

civ3_base::string!(str_bar = b"|");

civ3_base::literal!(turns_never: i32 = 9999);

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
const chosen_color: u32 = 0x800001d7;

/// A text of the queue's title drawn centred into its window's surface.
fn draw_queue_title(
	cx: &mut UiCx<'_>,
	id: WindowId,
	font: Option<DrawingFontRef>,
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
	Surface::draw_text_centered_in(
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

/// The production list's and the queue's window's flags (Window::flags)
/// that their filling adds, of which 0x80000 is not known.
const list_flag_80000: u32 = 0x80000;

/// A row's height in the production queue, which it is as high as.
const queue_row_height: i32 = 0x11;

/// The key's bit of Shift held (CityForm::key_down strips it with Ctrl's).
const shift_key: u32 = 0x10000;

/// The popup's place that `Popup::set_position` keeps as it is.
const popup_keep: i32 = 0x2000;

impl CityForm {
	/// A button of the screen pressed (0x0041b6c0, its vtable's slot 0xd4),
	/// by its id (CityForm's button ids), only the close and the City View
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
			&& button != CityForm::close_id
			&& button != CityForm::city_view_id
		{
			return;
		}
		match button {
			CityForm::production_id => {
				if form(cx, id).list_shown != 0 {
					play_sound_effect(&mut cx.rules(), 8);
					let window = form(cx, id).queue_window.id;
					dispatch::close(cx, window);
					CityForm::close_production(cx, id);
					CityForm::close_queue(cx, id);
				} else {
					play_sound_effect(&mut cx.rules(), 9);
					CityForm::queue_open(cx, id);
				}
			}
			CityForm::city_view_id => {
				if cx.gs.scenario.game_setup.unknown_1a72 != 0 {
					return;
				}
				play_sound_effect(&mut cx.rules(), 7);
				let aerial = cx.ui.aerial_view.id;
				AerialView::open_on(cx, aerial, Some(city));
				cx.gs.scenario.map.renderer.city = form(cx, id).city;
				let (x, y) = {
					let c = &cx.gs.cities[city];
					(i32::from(c.x), i32::from(c.y))
				};
				let main = cx.ui.main_screen.id;
				crate::main_screen::MainScreen::center_on(cx, main, x, y + 2, 0, 1, 0);
				dispatch::refresh(cx, id);
			}
			CityForm::close_id => {
				tooltip_hide(cx);
				play_sound_effect(&mut cx.rules(), 1);
				CityForm::close_screen(cx, id);
			}
			CityForm::next_id => {
				play_sound_effect(&mut cx.rules(), 0x20);
				CityForm::next_city(cx, id);
			}
			CityForm::previous_id => {
				play_sound_effect(&mut cx.rules(), 0x1f);
				CityForm::previous_city(cx, id);
			}
			CityForm::hurry_id => {
				City::hurry(&mut cx.rules(), city, 0);
				dispatch::refresh(cx, id);
			}
			CityForm::draft_id => {
				if !City::can_draft(cx.gs, city, None) {
					return;
				}
				if is_multiplayer(cx.gs) {
					let city_id = cx.gs.cities[city].id;
					crate::net::senders::send_city_citizens(cx, city_id, -1, -1, -1, 0);
				} else {
					City::draft(&mut cx.rules(), city);
				}
			}
			CityForm::governor_id => {
				let governor = cx.ui.governor.id;
				cx.ui.windows.part_mut::<Governor>(governor).city = cx.gs.cities[city].id;
				Governor::open_dialog(cx, governor);
				dispatch::refresh(cx, id);
			}
			CityForm::resources_id => {
				// The strategic resources the city has, with the player's
				// count of each (its spare copies and this one), as a popup of
				// pictures, ten rows a column.
				let popup = crate::popup::popup::get_popup_form(cx);
				Popup::clear_choices(cx, popup, 0, 0);
				Popup::set_position(cx, popup, popup_keep, 0x28);
				let title =
					kept_text(&form(cx, id).section_labels[CityForm::resources_label as usize]);
				Popup::set_title(cx, popup, title.as_deref());
				let choices = Popup::choices(cx, popup);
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
				let mut g = cx.gs.scenario.resource_count as u32 as i32 - 1;
				while g >= 0 {
					let next = g - 1;
					if !City::has_resource(cx.gs, city, g) {
						g = next;
						continue;
					}
					if !scenario::resource(cx.gs, g).is_strategic() {
						g = next;
						continue;
					}
					cx.es.temp_str.data_mut()[0] = 0;
					let name = scenario::resource(cx.gs, g).name.view().to_vec();
					cx.es.temp_append(&name);
					cx.es.temp_append(str_colon.get());
					let owner = cx.gs.cities[city].owner;
					let spare = cx.gs.players[owner as usize]
						.spare_resources
						.as_ref()
						.expect("a player's spare resources")[g as usize];
					append_decimal(cx, i32::from(spare) + 1);
					let icon = scenario::resource(cx.gs, g).icon;
					let sprite = crate::map::map_renderer::resource_sprite(cx.gs, icon, false)
						.map(|s| s.clone())
						.map(|s| cx.es.sprites.insert(s));
					copies.extend(sprite);
					let choices = Popup::choices(cx, popup);
					let pictures = ChoiceGridState::of(&cx.ui.windows, choices)
						.pictures
						.list
						.count;
					cx.ui.windows.part_mut::<Popup>(popup).unknown_13d8 =
						if pictures != 0 { None } else { sprite };
					let caption = cx.es.temp_str.view().to_vec();
					crate::controls::choice_grid::popup_picture_set(
						cx,
						choices,
						sprite,
						Some(&caption),
						g,
					);
					g = next;
				}
				Popup::show(cx, popup, 0, None);
				for copy in copies {
					Popup::drop_picture(cx, popup, copy);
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
pub fn city_form_draw_production_row(
	cx: &mut UiCx<'_>,
	on: WindowId,
	id: i32,
	row: i32,
	x: i32,
	y: i32,
	height: i32,
) {
	// The palette's 0x40 colours that the unit's icon takes from its
	// owner's colours, a local whose address the original passes on.
	let mut colours = [0u8; 0x300];
	let screen = city_form(cx);
	// The row the list draws is its rows' cursor's, whose item's tag is the
	// order's type.
	let list = form(cx, screen).production_list.id;
	let r#type = cursor_tag(cx, list);
	let sprite = if r#type == City::unit as u32 {
		let owner = i32::from(cx.gs.cities[shown_city(cx, screen)].owner);
		let icon = icon_index(&mut cx.rules(), id, owner, 0);
		let sprite = unit_icon(cx, icon);
		let owner = i32::from(cx.gs.cities[shown_city(cx, screen)].owner);
		let scheme = cx.gs.players[owner as usize].colour;
		let palette = player_palette(cx, scheme);
		recolour_icon(cx, palette, sprite, &mut colours);
		let Some(sprite) = sprite else {
			return;
		};
		sprite
	} else if r#type == City::improvement as u32 {
		CityForm::load_improvement_art(cx, screen);
		form(cx, screen)
			.improvement_icons_small
			.as_ref()
			.expect("the improvements' icons")[id as u32 as usize]
	} else {
		return;
	};
	draw_sprite(cx, sprite, Some(SurfaceAt::Form(on)), x as u32, y as u32);
}

/// The production list's row's text (0x004237c0, ListBox::unknown_50,
/// cdecl): the order's name and its turns apart at their `|`, in the row's
/// two halves: 1, or 0 for a text without one.
pub fn city_form_draw_production_text(
	cx: &mut UiCx<'_>,
	on: WindowId,
	id: i32,
	row: i32,
	b: &mut UiRect,
	text: Option<&[u8]>,
) -> u32 {
	// The row's box and its text, locals whose addresses the original
	// passes on: the text is two, a name and the turns, apart at its `|`.
	let mut r = *b;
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
	let half = (b.right - b.left) / 2;
	r.right = half;
	let surface = SurfaceAt::Form(on);
	let width = Surface::text_width(cx, surface, Some(&name)) as i32;
	if width < half - r.left {
		r = r.inflated(0, (-12i32) as u32);
	} else {
		r.top = (r.top as u32 + 6) as i32;
		r.bottom = (r.bottom as u32 + 6) as i32;
	}
	r.left += 0x26;
	r.right += 0x26;
	Surface::draw_wrapped_text(cx, surface, Some(&name), &mut r, None, None);
	r.left = r.right + 4;
	r.right = b.right;
	Surface::draw_wrapped_text(cx, surface, Some(&second), &mut r, None, None);
	1
}

impl CityForm {
	/// The production list made and shown in the queue's window
	/// (0x0041cd80; the callers' 1 is not read): the units the city can
	/// build, by era and land, sea and air, then its improvements (plain, of
	/// capitalization's kind, wonders, small wonders and the spaceship's
	/// parts), each a row of its order's text, of a value of 1 where it is
	/// queued, built or not yet buildable.
	pub fn production_open(cx: &mut UiCx<'_>, id: WindowId, unused: u32) {
		let window = form(cx, id).queue_window.id;
		let queue = form(cx, id).queue_list.id;
		let height = surface_height(cx, SurfaceAt::Form(window)) as i32;
		let bottom = height - cx.ui.windows.window(queue).area_bottom - 0x1e;
		let width = surface_width(cx, SurfaceAt::Form(window)) as i32;
		let r = UiRect {
			left: 0,
			top: 0,
			right: width - 10,
			bottom,
		};
		scroll_bar_defaults_small(cx);
		let city = shown_city(cx, id);
		let unit_count = |cx: &UiCx<'_>| cx.gs.scenario.unit_type_count as u32 as i32;
		let building_count = |cx: &UiCx<'_>| cx.gs.scenario.building_count as u32 as i32;
		let mut rows = 0;
		for t in 0..unit_count(cx) {
			if City::can_build_unit(cx.gs, city, t, true, 0, 0) {
				rows += 1;
			}
		}
		for b in 0..building_count(cx) {
			if City::can_build_improvement(cx.gs, city, b, 0) {
				rows += 1;
			}
		}
		let list = form(cx, id).production_list.id;
		let tagged = cx.ui.windows.part_mut::<TaggedListBox>(list);
		tagged.parent = Some(id);
		tagged.capacity = rows;
		if tagged.values.is_none() {
			// operator new of `rows` dwords, whose contents nothing reads
			// before the adds write them.
			tagged.values = Some(vec![0; ((4 * rows as u32) / 4) as usize]);
		}
		tagged.count = 0;
		TaggedListBox::set_rect(cx, list, Some(&r), 0);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.selecting = 1;
		lb.row_draw = Some(ListRowDraw::city_form_draw_production_row);
		lb.draw_entire_row = Some(ListRowText::city_form_draw_production_text);
		lb.part.unknown_4c = 0x2a;
		set_list_fonts(cx, list);
		list_set_normal_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		let chosen = 0x80004210u32;
		list_set_selected_text_style(cx, list, chosen as i32, -1, 1, 1);
		list_set_alternate_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.unknown_18 = chosen_color as i32;
		lb.unknown_40 = 0;
		lb.row_color = !0;
		lb.unknown_20 = 0;
		lb.part.unknown_b8 = 0;
		lb.part.text_indent = 0x20;
		lb.part.gap = 0;
		lb.part.height = r.bottom - r.top;
		lb.on_select = Some(ListBoxSelect::city_form_production_choose);
		cx.ui.windows.window_mut(list).flags |= list_flag_80000 | ListBox::scrolls_down;
		let add = |cx: &mut UiCx<'_>, order: i32, r#type: i32, value: u32| {
			let Some(text) = CityForm::order_text(cx, id, order, 1, r#type) else {
				return;
			};
			TaggedListBox::add(cx, list, Some(&text), order, value, r#type as u32);
		};
		// The units, by era (that of the advance each needs, the first's for
		// none), and in each by land, sea and air.
		for era in 0..4 {
			for kind in [UnitType::land, UnitType::sea, UnitType::air] {
				for t in 0..unit_count(cx) {
					let (class, tech) = {
						let u = scenario::unit_type(cx.gs, t);
						(u.unit_class, u.required_tech)
					};
					if class != kind {
						continue;
					}
					if if tech == -1 {
						era != 0
					} else {
						scenario::tech(cx.gs, tech).era != era
					} {
						continue;
					}
					if !City::can_build_unit(cx.gs, city, t, true, 0, 0) {
						continue;
					}
					add(cx, t, City::unit, 0);
				}
			}
		}
		// The improvements: the plain ones, the capitalization's kind, the
		// wonders and the small wonders, and the spaceship's parts. A row's
		// value is 1 where the city has it queued or builds it, or could
		// build it only once another goes.
		each_improvement(cx, |cx, b| {
			if !City::can_build_improvement(cx.gs, city, b, 0) {
				return;
			}
			let mut queued = false;
			{
				let c = &cx.gs.cities[city];
				for k in 0..c.queue_count {
					if c.queue[k as usize].id == b
						&& c.queue[k as usize].r#type == City::improvement
					{
						queued = true;
					}
				}
				if c.order.r#type == City::improvement && c.order.id == b {
					queued = true;
				}
			}
			let mut value = 1;
			if !queued && City::can_build_improvement(cx.gs, city, b, 1) {
				value = 0;
			}
			add(cx, b, City::improvement, value);
		});
		// Attached to the queue's window, beside the queue; nothing chosen.
		let top = cx.ui.windows.window(queue).area_bottom + 0x14;
		dispatch::attach_to(cx, list, Some(window), 5, top, 0x20);
		ListBox::select_row(cx, list, -1, 1);
		cx.ui.windows.window_mut(list).flags |= list_flag_80000;
		dispatch::open(cx, list, 0);
		form_mut(cx, id).list_shown = 1;
	}

	/// The production queue's list filled and shown (0x0041da40): a row of
	/// each order queued, numbered from 2, and an empty one where there is
	/// room; the city's chosen row chosen.
	pub fn queue_fill(cx: &mut UiCx<'_>, id: WindowId) {
		let city = shown_city(cx, id);
		let count = cx.gs.cities[city].queue_count;
		let more = if count != City::queue_capacity { 1 } else { 0 };
		let window = form(cx, id).queue_window.id;
		let width = surface_width(cx, SurfaceAt::Form(window)) as i32;
		let r = UiRect {
			left: 0,
			top: 0,
			right: width - 10,
			bottom: (count + more) * queue_row_height,
		};
		scroll_bar_defaults_small(cx);
		let list = form(cx, id).queue_list.id;
		let tagged = cx.ui.windows.part_mut::<TaggedListBox>(list);
		tagged.parent = Some(id);
		tagged.capacity = City::queue_capacity;
		if tagged.values.is_none() {
			tagged.values = Some(vec![0; City::queue_capacity as usize]);
		}
		tagged.count = 0;
		TaggedListBox::set_rect(cx, list, Some(&r), 0);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.selecting = 1;
		lb.part.unknown_4c = queue_row_height;
		set_list_fonts(cx, list);
		list_set_normal_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		list_set_selected_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		list_set_alternate_text_style(cx, list, 0x80000000u32 as i32, -1, 1, 1);
		let lb = cx.ui.windows.part_mut::<ListBox>(list);
		lb.part.height = r.bottom - r.top;
		lb.unknown_40 = 0;
		lb.unknown_18 = chosen_color as i32;
		lb.row_color = !0;
		lb.unknown_20 = 0;
		lb.part.unknown_b8 = 0;
		lb.part.text_indent = 8;
		lb.part.gap = 0;
		// A row of each order queued, numbered from 2 (the first is the
		// city's order), and an empty row where there is room.
		let mut k = 0;
		while k < cx.gs.cities[city].queue_count + 1 {
			cx.es.temp_str.data_mut()[0] = 0;
			append_decimal(cx, k + 2);
			cx.es
				.temp_append(civ3_base::literals::source::str_period_spaces.get());
			let queue_count = cx.gs.cities[city].queue_count;
			if k < queue_count {
				let order = cx.gs.cities[city].queue[k as usize];
				if order.r#type == City::improvement {
					let name = scenario::building(cx.gs, order.id).name.view().to_vec();
					cx.es.temp_append(&name);
				} else if order.r#type == City::unit {
					let name = scenario::unit_type(cx.gs, order.id).name.view().to_vec();
					cx.es.temp_append(&name);
				}
			} else if queue_count < City::queue_capacity {
				let empty = form(cx, id).queue_texts[2].clone().unwrap_or_default();
				cx.es.temp_append(&empty);
			} else {
				k += 1;
				continue;
			}
			let text = cx.es.temp_str.view().to_vec();
			TaggedListBox::add(cx, list, Some(&text), k, 0, 0);
			k += 1;
		}
		dispatch::attach_to(cx, list, Some(window), 5, 0x20, 0x20);
		if cx.gs.cities[city].queue_count == 0 {
			cx.gs.cities[city].queue_row = 0;
		}
		let rows = cx.ui.windows.part::<ListBoxBase>(list).rows.list.count;
		if cx.gs.cities[city].queue_row > rows {
			ListBox::select_row(cx, list, rows - 1, 1);
			cx.gs.cities[city].queue_row =
				cx.ui.windows.part::<ListBoxBase>(list).rows.list.count - 1;
		} else {
			let row = cx.gs.cities[city].queue_row;
			ListBox::select_row(cx, list, row, 1);
		}
		cx.ui.windows.part_mut::<ListBox>(list).on_select =
			Some(ListBoxSelect::city_form_queue_choose);
		cx.ui.windows.window_mut(list).flags |= list_flag_80000;
		form_mut(cx, id).queue_shown = 1;
		dispatch::open(cx, list, 0);
		dispatch::refresh(cx, id);
	}

	/// The production queue's window shown (0x0041de90): its box and title,
	/// its list where not yet shown, the production list, and its bar.
	pub fn queue_open(cx: &mut UiCx<'_>, id: WindowId) {
		let window = form(cx, id).queue_window.id;
		let queue_box = form(cx, id).queue_box.0;
		let at = queue_surface(cx, id);
		draw_sprite(cx, queue_box, Some(at), 0, 0);
		let font = font_get(cx, 0xa, 1);
		let title = kept_text(&form(cx, id).queue_texts[0]);
		draw_queue_title(cx, id, font, title);
		dispatch::open(cx, window, 0);
		if form(cx, id).queue_shown == 0 {
			CityForm::queue_fill(cx, id);
		}
		CityForm::production_open(cx, id, 1);
		draw_queue_bar(cx, id);
		dispatch::present(cx, window);
	}
}

impl CityList {
	/// Each row of the production list given its order's text anew
	/// (0x004251e0), the other one with `alternate`, from the first row on.
	pub fn relabel(cx: &mut UiCx<'_>, id: WindowId, alternate: u32) {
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
			let text = CityForm::order_text(cx, screen, row_id, alternate as i32, r#type as i32);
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

impl CityForm {
	/// A key down or up (0x0041f310, the vtable's slot 0x148): for the
	/// player's city (or another's outside a network game with the debug
	/// bits' 4), Shift's held over the production queue shows the list's
	/// other texts and the queue's other title until it is let go; the
	/// tutorial told of the key; then the window's handling of it.
	pub fn input_key(cx: &mut UiCx<'_>, id: WindowId, key: u32, down: u32) {
		let city = shown_city(cx, id);
		if controls_inline(cx, city) {
			let window = form(cx, id).queue_window.id;
			let relabel = |cx: &mut UiCx<'_>,
			               held: bool,
			               alternate: u32,
			               color_held: u32,
			               title: Option<Vec<u8>>| {
				cx.ui.city_form_shift_held = u8::from(held);
				let list = form(cx, id).production_list.id;
				let queue = form(cx, id).queue_list.id;
				CityList::relabel(cx, list, alternate);
				TaggedListBox::city_refresh(cx, list);
				dispatch::close(cx, list);
				dispatch::close(cx, queue);
				let queue_box = form(cx, id).queue_box.0;
				let at = queue_surface(cx, id);
				draw_sprite(cx, queue_box, Some(at), 0, 0);
				let font = font_get(cx, 0xa, 1);
				let color = if color_held != 0 {
					0x80007c00
				} else {
					0x80000000
				};
				cx.ui
					.windows
					.part_mut::<Form>(window)
					.surface
					.set_style0(color, !0, 2, 2);
				draw_queue_title(cx, id, font, title);
				dispatch::open(cx, list, 0);
				dispatch::open(cx, queue, 0);
				draw_queue_bar(cx, id);
			};
			let shift = cx.ui.city_form_shift_held != 0;
			if key & shift_key != 0 && Window::shown(cx, window) != 0 && !shift {
				if down != 0 {
					let title = kept_text(&form(cx, id).queue_texts[1]);
					relabel(cx, true, 0, 1, title);
				}
			} else if down == 0 && shift && Window::shown(cx, window) != 0 {
				let title = kept_text(&form(cx, id).queue_texts[0]);
				relabel(cx, false, 1, 0, title);
			}
			if !is_multiplayer(cx.gs) && cx.gs.tutorial.on != 0 {
				crate::popup::tutorial_popup::tutorial_key_check(cx);
			}
		}
		Window::route_key(cx, id, key, down);
	}

	/// The mouse's wheel (0x004257c0, the vtable's slot 0x64): over the
	/// units in the city, their rows scrolled by one.
	pub fn wheel(cx: &mut UiCx<'_>, id: WindowId, delta: i32, x: i32, y: i32) {
		let b = form(cx, id).units_box;
		if x < b[0] || x > b[2] || y > b[3] || y < b[1] {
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
		dispatch::refresh(cx, id);
	}

	/// The scroll bar's change of the units' rows (0x00425830).
	pub fn units_scroll(cx: &mut UiCx<'_>, id: WindowId, _: i32, position: i32) {
		form_mut(cx, id).first_unit_row = position;
		dispatch::refresh(cx, id);
	}

	/// An order's row text (0x00424c50), which the production list's fill
	/// and refresh add (`type` City's order type, `id` its record's index):
	/// a unit's name, two spaces, its attack, its bombard strength in
	/// parentheses where it has one, its defence and its moves under the
	/// shown city's owner in roads' steps, dot-separated; an improvement's
	/// name. Then, where the city would build it in fewer turns than
	/// `turns_never`, a bar, the turns and the screen's "turn" or "turns".
	/// A copy of it, or none where it is empty; temp_str holds it.
	pub fn order_text(
		cx: &mut UiCx<'_>,
		id: WindowId,
		order: i32,
		use_stored: i32,
		r#type: i32,
	) -> Option<Vec<u8>> {
		cx.es.temp_str.data_mut()[0] = 0;
		let city = shown_city(cx, id);
		let space = civ3_base::literals::source::str_space.get();
		if r#type == City::unit {
			let unit = scenario::unit_type(cx.gs, order).clone();
			cx.es.temp_append(unit.name.view());
			cx.es.temp_append(space);
			cx.es.temp_append(space);
			append_decimal(cx, unit.attack);
			if unit.bombard_strength > 0 {
				cx.es
					.temp_append(civ3_base::literals::source::str_open_paren.get());
				append_decimal(cx, unit.bombard_strength);
				cx.es
					.temp_append(civ3_base::literals::source::str_close_paren.get());
			}
			cx.es
				.temp_append(civ3_base::literals::source::str_dot.get());
			append_decimal(cx, unit.defence);
			cx.es
				.temp_append(civ3_base::literals::source::str_dot.get());
			let owner = i32::from(cx.gs.cities[city].owner);
			let moves = scenario::unit_type(cx.gs, order).max_move_points(cx.gs, owner);
			let rate = cx.gs.scenario.rules.road_movement_rate;
			append_decimal(cx, moves / rate);
		} else {
			let name = scenario::building(cx.gs, order).name.view().to_vec();
			cx.es.temp_append(&name);
		}
		let kind = if r#type == City::unit {
			City::unit
		} else {
			City::improvement
		};
		let turns = City::turns_to_build(cx.gs, city, kind, order, use_stored != 0);
		if turns < *turns_never.get() {
			cx.es.temp_append(str_bar.get());
			append_decimal(cx, turns);
			cx.es.temp_append(space);
			let label = if turns == 1 {
				CityForm::turn_label
			} else {
				CityForm::turns_label
			};
			let text = form(cx, id).section_labels[label as usize]
				.clone()
				.unwrap_or_default();
			cx.es.temp_append(&text);
		}
		let text = cx.es.temp_str.view();
		if text.is_empty() {
			return None;
		}
		Some(text.to_vec())
	}
}

/// The queue's list's on_select, whose id it ignores: the queue's chosen
/// row (its list part's) kept as the shown city's.
pub fn city_form_queue_choose(cx: &mut UiCx<'_>, _: i32) {
	let screen = city_form(cx);
	let city = shown_city(cx, screen);
	let queue = form(cx, screen).queue_list.id;
	let selected = cx.ui.windows.part::<ListBoxBase>(queue).selected;
	cx.gs.cities[city].queue_row = selected;
}
