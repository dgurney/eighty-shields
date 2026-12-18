//! Checks `ListBox` and `ListPart` state across adds, finds, selections,
//! setters, and resets against `expected.txt` and `expected_input.txt`.

use civ3_engine::regions::WindowId;
use civ3_engine::state::EngineState;
use civ3_game::state::GameState;
use std::fmt::Write as _;

use super::*;
use crate::controls::list_part::{
	choice_list_add, list_part_prepare, list_part_reset, list_part_set_allocation,
	list_part_set_bounds,
};
use crate::state::InterfaceState;

fn part(cx: &UiCx<'_>, id: WindowId, output: &mut String) {
	let list = cx.ui.windows.part::<ListBox>(id);
	let p = &list.part;
	writeln!(
		output,
		"part flags {} x {} y {} w {} h {} gap {} cc {} mcr {} bg {} c {} {} {} sh {} dx {} dy {} 4c {} sel {} hov {} alloc {} b8 {} f0 {} margin {} indent {}",
		p.flags,
		p.x,
		p.y,
		p.width,
		p.height,
		p.gap,
		p.column_count,
		p.most_column_rows,
		p.background,
		p.text_colors[0],
		p.text_colors[1],
		p.text_colors[2],
		p.shadow_colors[0],
		p.shadow_dx[0],
		p.shadow_dy[0],
		p.fixed_row_height,
		p.selected,
		p.hovered_row,
		p.allocation_bytes,
		p.frame_width,
		p.focus_color,
		p.margin,
		p.text_indent
	)
	.unwrap();
	writeln!(
		output,
		"box mx {} my {} 0c {} 18 {} rc {} 20 {} top {} shown {} lines {} 38 {} 3c {} 40 {} layout {} look {}",
		list.mouse_x,
		list.mouse_y,
		list.multi_select,
		list.selected_text,
		list.row_color,
		list.selected_tint_percent,
		list.top,
		list.shown,
		list.lines,
		list.selected_frame_light,
		list.selected_frame_dark,
		list.selected_frame_width,
		list.layout,
		list.look
	)
	.unwrap();
}

fn rows(cx: &mut UiCx<'_>, id: WindowId, output: &mut String) {
	let list = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
	write!(
		output,
		"rows {} index {} arena {}:",
		list.list.count,
		list.list.index,
		u8::from(list.list.arena.is_some())
	)
	.unwrap();
	for k in 0..list.list.count {
		list.seek(cx.es, k);
		let item = list.list.current(&cx.es.name_nodes).unwrap();
		let item = &cx.es.name_items[item];
		write!(
			output,
			" {}={}/{}/{}",
			list.cursor_id(cx.es),
			String::from_utf8_lossy(list.cursor_name(cx.es).unwrap()),
			item.tag,
			item.metadata
		)
		.unwrap();
	}
	writeln!(output).unwrap();
}

#[test]
fn list_box_layout_and_selection() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let id = ui.windows.make::<ListBox>(&mut es).id;
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let output = &mut String::new();
	ListBox::construct(cx, id);
	part(cx, id, output);
	writeln!(
		output,
		"bounds {}",
		list_part_set_bounds(cx, id, 5, 6, 0, 0, 0)
	)
	.unwrap();
	part(cx, id, output);
	let names: [&[u8]; 5] = [b"delta", b"Alpha", b"charlie", b"bravo", b"Echo"];
	for (k, name) in names.iter().enumerate() {
		let single = u32::from(k != 2);
		let added = ListBox::add_item(cx, id, Some(name), 10 + k as i32, single);
		writeln!(output, "add {added}").unwrap();
	}
	rows(cx, id, output);
	part(cx, id, output);
	let finds = [
		ListBox::find_entry(cx, id, Some(b"ALPHA")),
		ListBox::find_entry(cx, id, Some(b"echo")),
		ListBox::find_entry(cx, id, Some(b"zulu")),
		ListBox::find_entry(cx, id, None),
	];
	let index = cx.ui.windows.part::<ListBoxBase>(id).rows.list.index;
	writeln!(
		output,
		"find {} {} {} {} index {index}",
		finds[0], finds[1], finds[2], finds[3]
	)
	.unwrap();
	ListBox::set_selected_id(cx, id, 13);
	writeln!(output, "select 13: {}", list_box_selected(cx, id)).unwrap();
	ListBox::set_selected_id(cx, id, 99);
	writeln!(output, "select 99: {}", list_box_selected(cx, id)).unwrap();
	cx.ui.windows.part_mut::<ListBox>(id).shown = 2;
	for (row, label) in [(4, "row 4"), (1, "row 1"), (1, "again")] {
		ListBox::set_selected_pos(cx, id, row, 0);
		let list = cx.ui.windows.part::<ListBox>(id);
		writeln!(
			output,
			"{label}: sel {} top {}",
			list.part.selected, list.top
		)
		.unwrap();
	}
	let at = list_box_id_at(cx, id, 2);
	let found = list_part_find_id(cx, id, 12);
	let missing = list_part_find_id(cx, id, 99);
	let index = cx.ui.windows.part::<ListBoxBase>(id).rows.list.index;
	writeln!(
		output,
		"id_at 2 {at} find 12 {found} find 99 {missing} index {index}"
	)
	.unwrap();
	list_part_select_id(cx, id, 14);
	let selected = list_box_selected(cx, id);
	writeln!(
		output,
		"select_id 14 {selected} selected_id {}",
		list_box_selected_id(cx, id)
	)
	.unwrap();
	list_set_default_text_style(cx, 1, 2, 3, 4, 3);
	let i = &cx.ui.list_part_image_defaults;
	writeln!(
		output,
		"style3 sh {} dx {} dy {} flags {} c0 {}",
		i.shadows[0], i.dx[0], i.dy[0], i.flags, i.colors[0]
	)
	.unwrap();
	list_set_default_text_style(cx, 5, 6, 7, 8, 7);
	let i = &cx.ui.list_part_image_defaults;
	writeln!(
		output,
		"style7 c {} sh {} dx {} dy {}",
		i.colors[0], i.shadows[0], i.dx[0], i.dy[0]
	)
	.unwrap();
	list_set_selected_text_style(cx, id, 9, 10, 11, 12);
	let list_box = cx.ui.windows.part::<ListBoxBase>(id);
	writeln!(
		output,
		"sel style {} {} {} {}",
		list_box.text_colors[1],
		list_box.shadow_colors[1],
		list_box.shadow_dx[1],
		list_box.shadow_dy[1]
	)
	.unwrap();
	ListBox::close(cx, id);
	part(cx, id, output);
	rows(cx, id, output);
	writeln!(output, "alloc {}", list_part_set_allocation(cx, id, 0x100)).unwrap();
	let arena = cx.ui.windows.part::<ListBoxBase>(id).arena.0;
	writeln!(
		output,
		"arena size {} free {}",
		cx.es.arenas[arena].size, cx.es.arenas[arena].free
	)
	.unwrap();
	let a = choice_list_add(cx, id, Some(b"x"), 7);
	let b = choice_list_add(cx, id, None, 8);
	writeln!(output, "choice {a} {b}").unwrap();
	rows(cx, id, output);
	part(cx, id, output);
	writeln!(output, "prepare {}", list_part_prepare(cx, id)).unwrap();
	rows(cx, id, output);
	list_part_reset(cx, id);
	writeln!(output, "prepare after reset {}", list_part_prepare(cx, id)).unwrap();
	assert_eq!(*output, include_str!("expected.txt"));
}

fn show(cx: &UiCx<'_>, id: WindowId, what: &str, result: u32, output: &mut String) {
	let list = cx.ui.windows.part::<ListBox>(id);
	writeln!(
		output,
		"{what} -> {result}: sel {} top {} hov {} mx {} my {}",
		list.part.selected, list.top, list.part.hovered_row, list.mouse_x, list.mouse_y
	)
	.unwrap();
}

/// Checks list-box key, wheel, scrollbar, selection, and click handling on
/// paths that shift the top row against `expected_input.txt`.
#[test]
fn list_box_input_handling() {
	use crate::controls::list_box_form::{list_box_chosen, list_box_scroll, list_box_wheel};
	use crate::controls::list_box_input::{list_box_key_down, list_box_mouse_down};

	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let id = ui.windows.make::<ListBox>(&mut es).id;
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let output = &mut String::new();
	ListBox::construct(cx, id);
	list_part_set_bounds(cx, id, 0, 0, 0, 0, 0);
	let names: [&[u8]; 5] = [b"delta", b"Alpha", b"charlie", b"bravo", b"Echo"];
	for (k, name) in names.iter().enumerate() {
		ListBox::add_item(cx, id, Some(name), 10 + k as i32, 1);
	}
	let list = cx.ui.windows.part_mut::<ListBox>(id);
	list.part.columns = 1;
	list.part.column_rows = 1;
	list.part.row_height = 10;
	list.part.gap = 2;
	list.part.top_margin = 3;
	list.shown = 1;
	cx.ui.windows.window_mut(id).flags = ListBox::SCROLLS_DOWN;
	for (what, key) in [
		("down", 0x28),
		("down", 0x62),
		("up", 0x26),
		("left", 0x25),
		("numpad 0", 0x60),
		("C", 0x43),
		("e", 0x45),
		("z", 0x5a),
	] {
		let result = list_box_key_down(cx, id, key);
		show(cx, id, what, result, output);
	}
	list_box_wheel(cx, id, 1, 0, 0);
	show(cx, id, "wheel up", 0, output);
	list_box_wheel(cx, id, -1, 0, 0);
	show(cx, id, "wheel down", 0, output);
	cx.ui.windows.part_mut::<ListBox>(id).top = 4;
	list_box_wheel(cx, id, -1, 0, 0);
	show(cx, id, "wheel at the end", 0, output);
	list_box_scroll(cx, id, -1, 2);
	show(cx, id, "scroll row 2", 0, output);
	list_box_scroll(cx, id, -2, 3);
	show(cx, id, "scroll column 3", 0, output);
	cx.ui.windows.part_mut::<ListBoxBase>(id).hovered_row = 3;
	list_box_chosen(cx, id, 0, 0);
	show(cx, id, "chosen", 0, output);
	cx.ui.windows.part_mut::<ListBox>(id).top = 0;
	list_box_mouse_down(cx, id, 5, 30);
	show(cx, id, "press 5 30", 0, output);
	list_box_mouse_down(cx, id, 5, 1);
	show(cx, id, "press 5 1", 0, output);
	cx.ui.windows.part_mut::<ListBox>(id).shown = 5;
	list_box_mouse_down(cx, id, 5, 30);
	show(cx, id, "press 5 30 shown 5", 0, output);
	list_box_mouse_down(cx, id, 5, 200);
	show(cx, id, "press 5 200", 0, output);
	let list_box = &mut cx.ui.windows.part_mut::<ListBox>(id).part;
	list_box.columns = 2;
	list_box.column_rows = 2;
	list_box.column_width = 40;
	list_box.margin = 4;
	list_box_mouse_down(cx, id, 50, 15);
	show(cx, id, "press columns 50 15", 0, output);
	let list = cx.ui.windows.part_mut::<ListBox>(id);
	list.shown = 4;
	list.top = 0;
	for (what, key) in [
		("right", 0x27),
		("right", 0x27),
		("left", 0x25),
		("up", 0x26),
	] {
		let result = list_box_key_down(cx, id, key);
		show(cx, id, what, result, output);
	}
	assert_eq!(*output, include_str!("expected_input.txt"));
}
