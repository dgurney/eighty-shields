//! The city screen's controls' draws and slots (`crate::city_form`): a row of
//! one of its lists, which tells a row's value (the list's own,
//! `ClickOnlyListBox::values`) to the surface's draw style; the production
//! button's draw; and a list's right press, which opens the Civilopedia's
//! entry of a row's order.

use civ3_base::x86::{checked_div, checked_rem};
use civ3_engine::pcx::Buffer;
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;
use civ3_game::city::City;
use civ3_game::game::Game;
use civ3_game::net::multiplayer::is_multiplayer;
use civ3_game::state::scenario;

use crate::city_form::{
	CityManagementWindow, CityProductionText, CityWindowListBox, ProductionButton,
};
use crate::civilopedia::Civilopedia;
use crate::controls::FlatButton;
use crate::controls::list_box::{list_box_id_at, set_part_font};
use crate::controls::list_box_draw::{cursor_name, draw_frame_lines, set_clip, set_styles};
use crate::controls::ui_styles::font_get;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::window::window_helpers::{jgl_surface_of, surface_bounds};
use crate::list_box::{ClickOnlyListBox, ListBox, ListBoxBase};
use crate::main_screen::Console;
use crate::state::UiCx;

/// The cursor's row's lines (its item's tag), 0 where the cursor is past
/// the last.
fn cursor_lines(es: &EngineState, rows: &NameList) -> i32 {
	match rows.list.cursor {
		Some(node) => {
			let item = es.name_nodes[node].item.expect("a row's item");
			es.name_items[item].tag as i32
		}
		None => 0,
	}
}

/// The cursor's row's text in `rect`: wrapped where it takes more than a
/// line, else on one line at the left; what follows a '|' at the right,
/// the '|' cut for the while.
fn draw_text(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect) {
	let surface = SurfaceAt::Form(id);
	let rows = &cx.ui.windows.part::<ListBoxBase>(id).rows;
	let has_first = rows.list.first.is_some();
	let name = if has_first {
		cursor_name(cx.es, rows)
	} else {
		None
	};
	let lines = if has_first {
		cursor_lines(cx.es, rows)
	} else {
		0
	};
	let text = |cx: &mut UiCx<'_>, rect: &mut UiRect, name: Option<&[u8]>| {
		if !has_first {
			return;
		}
		if lines > 1 {
			Buffer::draw_wrapped_text(cx, surface, name, rect, None, None);
		} else if let Some(name) = name {
			Buffer::draw_text_left_in_rect(cx, surface, name, rect, name.len() as i32);
		}
	};
	let bar = name
		.as_ref()
		.and_then(|n| n.iter().position(|&c| c == b'|'));
	let Some(split) = bar else {
		text(cx, rect, name.as_deref());
		return;
	};
	// The cut is the row's own text's, which the original writes into it and
	// puts back.
	let name = name.expect("a name with its '|'");
	text(cx, rect, Some(&name[..split]));
	let after = &name[split + 1..];
	Buffer::draw_text_right_in_rect(cx, surface, after, rect, after.len() as i32);
}

impl ClickOnlyListBox {
	/// `void draw_row(int32_t)`: a row of one of the screen's lists
	/// (0x004238e0, the slot 0 of each list's own vtable); nothing for a
	/// negative row or one past the last. Its rectangle: in a list of one
	/// column below the rows shown above it, a row's height each (not their
	/// lines, as the list box's own draw counts them); in one of columns at
	/// its place in its column. It is chosen where it is marked (a list of
	/// marks) or selected. The surface's draw style is the row's value. The
	/// part's frame lines; the row callback, but for a row past the part's
	/// height, which ends the draw; the list's hook of the whole row; a
	/// chosen row of a focused window filled with the list's colour; the
	/// text inside the frame and past the indent, and the chosen row's frame
	/// lines.
	pub fn draw_row(cx: &mut UiCx<'_>, id: WindowId, row: i32) {
		const FUNCTION: &str = "city_list_draw_row";
		if row < 0 {
			return;
		}
		let list = cx.ui.windows.part_mut::<ListBox>(id);
		let top = list.top;
		let p = &mut list.part;
		let (pad, margin) = (p.top_margin, p.margin);
		let mut rect = UiRect {
			left: margin,
			top: pad,
			right: p.column_width - margin,
			bottom: pad + p.row_height,
		};
		if p.column_count == 1 {
			p.rows.seek(cx.es, top - 1);
			let above = if row - top > 0 { row - top } else { 0 };
			let down = (p.row_height + p.gap) * above;
			rect.top += down;
			rect.bottom += down;
		} else {
			let at = row - top;
			let across = (p.column_width + p.gap) * checked_div(at, p.column_rows, FUNCTION);
			rect.right += across;
			rect.left = margin + across;
			let down = (p.row_height + p.gap) * checked_rem(at, p.column_rows, FUNCTION);
			rect.top = down + pad;
			rect.bottom += down;
		}
		if row >= p.rows.list.count {
			return;
		}
		let chosen = if list.multi_select == 0 {
			list.part.selected == row
		} else {
			let rows = &mut list.part.rows;
			rows.seek(cx.es, row);
			let item = rows.list.current(&cx.es.name_nodes).expect("a row's item");
			cx.es.name_items[item].metadata != 0
		};
		set_clip(cx, id, &rect);
		set_styles(cx, id, None);
		set_part_font(cx, id);
		// The surface's draw style is the row's value: each row is added
		// with one (`ClickOnlyListBox::add`).
		let value = cx
			.ui
			.windows
			.part::<ClickOnlyListBox>(id)
			.values
			.as_ref()
			.expect("the rows' values")[row as usize];
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.draw_style = value;
		if !chosen {
			set_styles(cx, id, None);
		} else {
			set_clip(cx, id, &rect);
			let list = cx.ui.windows.part::<ListBox>(id);
			let color = if list.selected_text != -1 {
				list.selected_text
			} else {
				list.part.background as i32
			};
			set_styles(cx, id, Some(color));
		}
		let row_id = list_box_id_at(cx, id, row);
		let mut frame = surface_bounds(cx, SurfaceAt::Form(id)).unwrap_or_default();
		let list_box = cx.ui.windows.part::<ListBoxBase>(id);
		let (count, light, dark) = (
			list_box.frame_width,
			list_box.frame_colors[0],
			list_box.frame_colors[1],
		);
		draw_frame_lines(cx, id, &mut frame, count, light, dark);
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		rows.seek(cx.es, row);
		if let Some(draw) = cx.ui.windows.part::<ListBox>(id).row_draw {
			if rect.bottom > cx.ui.windows.part::<ListBoxBase>(id).height {
				return;
			}
			cx.ui.list_box_drawing = Some(id);
			let shown = cx.ui.list_box_shown_row;
			let at = cx.ui.windows.part::<ListBox>(id).top + shown;
			draw.call(
				cx,
				id,
				row_id,
				at,
				rect.left,
				rect.top,
				rect.bottom - rect.top,
			);
		}
		if let Some(whole) = cx.ui.windows.part::<ListBox>(id).draw_entire_row {
			let rows = &cx.ui.windows.part::<ListBoxBase>(id).rows;
			let name = if rows.list.first.is_some() {
				cursor_name(cx.es, rows)
			} else {
				None
			};
			let at = list_box_id_at(cx, id, row);
			if whole.call(cx, id, at, row, &mut rect, name.as_deref()) != 0 {
				return;
			}
		}
		if chosen && Window::is_focused(cx, id) != 0 {
			set_clip(cx, id, &rect);
			let row_color = cx.ui.windows.part::<ListBox>(id).row_color;
			if row_color != u32::MAX {
				GraphicWindow::fill_area(cx, id, &mut rect, row_color);
			}
		}
		// The text inside the chosen row's frame and after the indent.
		let list = cx.ui.windows.part::<ListBox>(id);
		let inset = list.selected_frame_width + 1;
		let indent = list.part.text_indent;
		rect.right -= inset;
		rect.left += indent + inset;
		set_clip(cx, id, &rect);
		draw_text(cx, id, &mut rect);
		rect.left = rect.left - inset - indent;
		rect.right += inset;
		set_clip(cx, id, &rect);
		if !chosen {
			return;
		}
		let list = cx.ui.windows.part::<ListBox>(id);
		let (count, light, dark) = (
			list.selected_frame_width,
			list.selected_frame_light as u32,
			list.selected_frame_dark as u32,
		);
		draw_frame_lines(cx, id, &mut rect, count, light, dark);
	}
}

impl ProductionButton {
	/// `void on_redraw()`, slot 0x58: the production button's draw, while the
	/// screen shows a city: the button's own, then the production's picture,
	/// and its two lines (what the city builds and its turns) in the box
	/// below it, lower for an improvement's taller picture.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let mut lines = CityProductionText::default();
		let screen = cx.ui.city_management.id;
		let Some(city) = cx.ui.windows.part::<CityManagementWindow>(screen).city else {
			return;
		};
		FlatButton::on_redraw(cx, id);
		CityManagementWindow::make_production_button_label(cx, screen, &mut lines);
		let (r#type, order) = {
			let current_order = &cx.gs.cities[city].order;
			(current_order.r#type, current_order.id)
		};
		CityManagementWindow::draw_production_unit(cx, r#type, order, Some(id));
		let surface = SurfaceAt::Form(id);
		let height = match jgl_surface_of(cx, surface) {
			Some(image) => cx.es.jgl_state.surfaces[image].height() as i32,
			None => 0,
		};
		let improvement = r#type == City::IMPROVEMENT;
		let top = height / 2 + if improvement { 8 } else { 0x10 };
		let mut b = UiRect {
			left: 0xa,
			top,
			right: 0x68,
			bottom: top + if improvement { 0x22 } else { 0x1a },
		};
		let font = font_get(cx, 0xa, 0);
		let order_line = lines.order.view().to_vec();
		Buffer::draw_text_fit_rect_with_font(cx, surface, font, &order_line, &mut b);
	}
}

impl CityWindowListBox {
	/// `void on_right_down(uint32_t, uint32_t)`, slot 0x84: a right press on
	/// the production list or the queue, for the player's city (or another's
	/// outside a network game with the debug bits' 4): the row under it
	/// found as the list box finds it (in a list of one column by the rows'
	/// lines), and the Civilopedia opened on its order's entry: an
	/// improvement's (kind 1), a unit's (2), or that of the city's queued
	/// order of the row (0, the queue's rows). Nothing for a row of a
	/// negative id or another kind.
	pub fn on_right_down(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		const FUNCTION: &str = "city_list_right_press";
		let (x, y) = (raw_x as i32, raw_y as i32);
		let screen = cx.ui.city_management.id;
		let city = cx
			.ui
			.windows
			.part::<CityManagementWindow>(screen)
			.city
			.expect("the city screen's city");
		let screen_player = cx
			.ui
			.windows
			.part::<Console>(cx.ui.console.id)
			.screen_player;
		if u32::from(cx.gs.cities[city].owner) != screen_player as u32 {
			if is_multiplayer(cx.gs) {
				return;
			}
			if !Game::has_debug_bit(cx.gs, 4) {
				return;
			}
		}
		let list = cx.ui.windows.part_mut::<ListBox>(id);
		let (top, shown) = (list.top, list.shown);
		let p = &mut list.part;
		if p.rows.list.count == 0 {
			return;
		}
		let mut dy = y - p.top_margin;
		if dy < 0 {
			return;
		}
		let mut at;
		if p.columns != 1 {
			let column = checked_div(x - p.margin, p.column_width + p.gap, FUNCTION);
			at = column * p.column_rows + checked_div(dy, p.row_height + p.gap, FUNCTION);
		} else {
			p.rows.seek(cx.es, top - 1);
			at = 0;
			let mut left = p.rows.list.count;
			while left > 0 && dy >= 0 {
				p.rows.list.advance(&cx.es.name_nodes);
				at += 1;
				let lines = cursor_lines(cx.es, &p.rows);
				dy -= (p.gap + p.row_height) * lines;
				left -= 1;
			}
			if at == 0 {
				return;
			}
			at -= 1;
		}
		if at >= shown {
			return;
		}
		let index = top + at;
		if index >= p.rows.list.count {
			return;
		}
		p.rows.seek(cx.es, index);
		let mut kind = 0;
		let mut order = 0;
		if p.rows.list.first.is_some() {
			order = p.rows.cursor_id(cx.es);
			if order < 0 {
				return;
			}
			let item = p
				.rows
				.list
				.current(&cx.es.name_nodes)
				.expect("a row's item");
			kind = cx.es.name_items[item].metadata;
		}
		let mut r#type = if kind == 1 {
			City::IMPROVEMENT
		} else {
			City::UNIT
		};
		if kind == 0 {
			// Only the queue's rows are of kind 0, and a queue row's id is its
			// order's place in the queue.
			let queued = cx.gs.cities[city].queue[order as usize];
			r#type = queued.r#type;
			order = queued.id;
		} else if kind > 2 {
			return;
		}
		let key = if r#type == City::IMPROVEMENT {
			scenario::building(cx.gs, order).civilopedia
		} else if r#type == City::UNIT {
			scenario::unit_type(cx.gs, order).civilopedia_entry
		} else {
			return;
		};
		let pedia = cx.ui.civilopedia.id;
		Civilopedia::view_entry_by_key(cx, pedia, key.view(), true);
	}
}
