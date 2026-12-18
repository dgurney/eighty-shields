//! The text field's cut of its caller's text, a window's list of controls'
//! look-ups, and the group's walk of its rows.

use civ3_engine::state::EngineState;
use civ3_engine::ui::name_list::NameList;
use civ3_game::state::GameState;

use super::*;
use crate::control_node::ControlNode;
use crate::state::InterfaceState;

#[test]
fn set_texts_cut_is_in_place() {
	let mut s = b"abcdef".to_vec();
	cut(&mut s, 3);
	assert_eq!(s, b"abc");
	let mut s = b"abc".to_vec();
	cut(&mut s, 10);
	assert_eq!(s, b"abc");
	// A field of no length leaves nothing of it.
	let mut s = b"abc".to_vec();
	cut(&mut s, 0);
	assert_eq!(s, b"");
	// What follows a NUL is not the text, so the cut starts at the NUL.
	let mut s = b"abcd\0efgh".to_vec();
	cut(&mut s, 2);
	assert_eq!(cstr::view(&s), b"ab");
}

#[test]
fn control_list_finds_its_controls() {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
	let window = cx.ui.windows.make_window();
	let controls: Vec<WindowId> = (0..3).map(|_| cx.ui.windows.make_window()).collect();
	let nodes: Vec<_> = controls
		.iter()
		.map(|&control| {
			cx.ui.control_nodes.insert(ControlNode {
				control: Some(control),
				..ControlNode::default()
			})
		})
		.collect();
	for k in 0..3 {
		cx.ui.control_nodes[nodes[k]].next = Some(nodes[(k + 1) % 3]);
		cx.ui.control_nodes[nodes[k]].previous = Some(nodes[(k + 2) % 3]);
	}
	// Empty: no control, none found.
	assert_eq!(control_list_current(&mut cx, window), None);
	assert!(!control_list_has(&mut cx, window, Some(controls[0])));
	let list = &mut cx.ui.windows.window_mut(window).controls;
	list.first = Some(nodes[0]);
	list.cursor = Some(nodes[2]);
	list.count = 3;
	list.index = 2;
	assert_eq!(control_list_current(&mut cx, window), Some(controls[2]));
	assert!(control_list_has(&mut cx, window, Some(controls[1])));
	let list = &cx.ui.windows.window(window).controls;
	assert_eq!((list.cursor, list.index), (Some(nodes[1]), 1));
	// A control not in it leaves the cursor past the end: round to the
	// first, at index 3.
	let other = cx.ui.windows.make_window();
	assert!(!control_list_has(&mut cx, window, Some(other)));
	let list = &cx.ui.windows.window(window).controls;
	assert_eq!((list.cursor, list.index), (Some(nodes[0]), 3));
}

#[test]
fn group_walks_its_rows_from_the_last() {
	let mut es = EngineState::new();
	let mut rows = NameList::default();
	for (k, name) in [&b"one"[..], b"two", b"three"].iter().enumerate() {
		rows.add_named(&mut es, name, k as i32, 0, 0);
	}
	seek_last(&es, &mut rows);
	assert_eq!(rows.list.index, 2);
	assert_eq!(next_name(&es, &mut rows).as_deref(), Some(&b"one"[..]));
	assert_eq!(next_name(&es, &mut rows).as_deref(), Some(&b"two"[..]));
	assert_eq!(next_name(&es, &mut rows).as_deref(), Some(&b"three"[..]));
	assert_eq!(next_name(&es, &mut rows).as_deref(), Some(&b"one"[..]));
	let mut empty = NameList::default();
	seek_last(&es, &mut empty);
	assert_eq!(next_name(&es, &mut empty), None);
}

/// Checks `EditGroup` row additions (labels, limits, full at ten) and
/// reset against `expected_group.txt`.
#[test]
fn edit_group_adds() {
	use crate::edit_group::EditGroup;
	use crate::list_box::ListBoxBase;
	use std::fmt::Write as _;

	fn show(cx: &mut UiCx<'_>, id: WindowId, what: &str, result: u32, output: &mut String) {
		let state = EditGroupState::of(&cx.ui.windows, id);
		let selected_color = state.selected_color;
		let rows = &mut cx.ui.windows.part_mut::<ListBoxBase>(id).rows;
		write!(
			output,
			"{what} -> {result}: rows {} index {} selected_color {selected_color}:",
			rows.list.count, rows.list.index
		)
		.unwrap();
		for k in 0..rows.list.count {
			rows.seek(cx.es, k);
			let item = rows.list.current(&cx.es.name_nodes).unwrap();
			write!(
				output,
				" {}={}/{}",
				rows.cursor_id(cx.es),
				String::from_utf8_lossy(rows.cursor_name(cx.es).unwrap()),
				cx.es.name_items[item].tag
			)
			.unwrap();
		}
		write!(output, " |").unwrap();
		let state = EditGroupState::of(&cx.ui.windows, id);
		for k in 0..10 {
			let label = state.default_text[k]
				.as_deref()
				.map_or("-".to_string(), |l| String::from_utf8_lossy(l).into_owned());
			write!(output, " {label}:{}", state.limits[k]).unwrap();
		}
		writeln!(output).unwrap();
	}

	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let id = ui.windows.make::<EditGroup>(&mut es).id;
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let output = &mut String::new();
	EditGroup::construct(cx, id);
	show(cx, id, "made", 0, output);
	let r = EditGroupState::add_edit(cx, id, Some(b"Name"), Some(b"Caesar"), 20);
	show(cx, id, "add", r, output);
	let r = EditGroupState::add_edit(cx, id, Some(b"Leader"), None, 7);
	show(cx, id, "add", r, output);
	let r = EditGroupState::add_edit(cx, id, Some(b"Title"), Some(b"Emperor"), 12);
	show(cx, id, "add", r, output);
	for _ in 0..8 {
		let r = EditGroupState::add_edit(cx, id, Some(b"x"), Some(b"y"), 3);
		show(cx, id, "fill", r, output);
	}
	cx.ui.edit_group_default_selected_color = 0xff00;
	EditGroupState::close(cx, id);
	show(cx, id, "reset", 0, output);
	let r = EditGroupState::add_edit(cx, id, Some(b"Again"), Some(b"z"), 9);
	show(cx, id, "add after reset", r, output);
	assert_eq!(*output, include_str!("expected_group.txt"));
}
