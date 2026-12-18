//! Checks the window system on live interface state: geometry, roots, drawing
//! order, children, control lists, hit tests, and file dialog against
//! `system_tests_expected.txt`, plus input routing, modal stack, and timer ticks.

use std::collections::HashMap;
use std::fmt::Write as _;

use civ3_engine::regions::{HotSpot, UiRect, WindowId};
use civ3_engine::state::EngineState;
use civ3_engine::timer::{TimerMethod, Word};
use civ3_game::state::GameState;
use civ3_jgl::graphsy::EventSink;

use crate::engine::file_dialog::FileBox;
use crate::engine::form::{SurfaceAt, Window};
use crate::engine::window::event_sink::{self, TimerAt};
use crate::engine::window::window_helpers::surface_bounds;
use crate::engine::window::window_manager::{
	window_raise_root, window_register_root, windows_refresh_clips,
};
use crate::engine::window::window_pointer::window_at_pointer;
use crate::engine::window::window_routing::{engine_input_target, key_sequence_differs};
use crate::state::{InterfaceState, UiCx};

/// The game's, the engine's and the interface's states before the game
/// starts.
fn states() -> (Box<GameState>, Box<EngineState>, Box<InterfaceState>) {
	let mut es = Box::new(EngineState::new());
	let gs = GameState::new(&mut es);
	let ui = Box::new(InterfaceState::new(&mut es));
	(gs, es, ui)
}

/// The windows the scenario makes, by their names.
#[derive(Default)]
struct Names(HashMap<WindowId, &'static str>);

impl Names {
	fn of(&self, id: Option<WindowId>) -> &'static str {
		match id {
			None => "-",
			Some(id) => self.0.get(&id).copied().unwrap_or("?"),
		}
	}
}

/// A plain window made and constructed, as `make_owned_window<Window>`.
fn make(cx: &mut UiCx<'_>, names: &mut Names, name: &'static str) -> WindowId {
	let id = cx.ui.windows.make_window();
	Window::construct(cx, id);
	names.0.insert(id, name);
	id
}

fn geo(cx: &mut UiCx<'_>, id: WindowId, outer: [i32; 4], area: [i32; 4]) {
	let w = cx.ui.windows.window_mut(id);
	[w.left, w.top, w.right, w.bottom] = outer;
	[w.area_left, w.area_top, w.area_right, w.area_bottom] = area;
}

/// `child` made a child of `parent`, as the scenario's `add_child`.
fn adopt(cx: &mut UiCx<'_>, parent: WindowId, child: WindowId) {
	cx.ui.windows.window_mut(child).parent = Some(parent);
	Window::add_child(cx, parent, Some(child));
}

fn rect(left: i32, top: i32, right: i32, bottom: i32) -> UiRect {
	UiRect {
		left,
		top,
		right,
		bottom,
	}
}

fn print_geometry(cx: &mut UiCx<'_>, names: &Names, id: WindowId, out: &mut String) {
	let n = names.of(Some(id));
	let (mut x, mut y) = (3, 4);
	Window::to_screen(cx, id, &mut x, &mut y);
	writeln!(out, "{n} to_screen {x} {y}").unwrap();
	let (mut x, mut y) = (300, 200);
	Window::from_screen(cx, id, &mut x, &mut y);
	writeln!(out, "{n} from_screen {x} {y}").unwrap();
	let (mut x, mut y) = (3, 4);
	Window::origin_to_screen(cx, id, &mut x, &mut y);
	writeln!(out, "{n} origin_to_screen {x} {y}").unwrap();
	let (mut x, mut y) = (300, 200);
	Window::origin_from_screen(cx, id, &mut x, &mut y);
	writeln!(out, "{n} origin_from_screen {x} {y}").unwrap();
	let print_rect = |out: &mut String, what: &str, bounds: UiRect| {
		writeln!(
			out,
			"{n} {what} {} {} {} {}",
			bounds.left, bounds.top, bounds.right, bounds.bottom
		)
		.unwrap();
	};
	let mut r = rect(0, 0, 100, 100);
	Window::inner_rect(cx, id, &mut r);
	print_rect(out, "inner_rect", r);
	let mut r = rect(0, 0, 100, 100);
	Window::outer_rect(cx, id, &mut r);
	print_rect(out, "outer_rect", r);
	let (mut w, mut h) = (100, 100);
	Window::inner_size(cx, id, &mut w, &mut h);
	writeln!(out, "{n} inner_size {w} {h}").unwrap();
	let (mut w, mut h) = (100, 100);
	Window::outer_size(cx, id, &mut w, &mut h);
	writeln!(out, "{n} outer_size {w} {h}").unwrap();
	let mut r = rect(1, 2, 11, 12);
	Window::invalidate(cx, id, &mut r);
	print_rect(out, "invalidate", r);
	let mut r = rect(1, 2, 11, 12);
	Window::invalidate_child(cx, id, &mut r);
	print_rect(out, "invalidate_child", r);
}

fn print_roots(cx: &UiCx<'_>, names: &Names, what: &str, out: &mut String) {
	write!(out, "{what} roots").unwrap();
	for i in 0..cx.ui.num_parents {
		write!(out, " {}", names.of(cx.ui.parents[i as usize])).unwrap();
	}
	writeln!(out).unwrap();
}

fn print_order(cx: &UiCx<'_>, names: &Names, what: &str, out: &mut String) {
	write!(out, "{what} order").unwrap();
	for i in 0..cx.ui.num_windows {
		write!(out, " {}", names.of(cx.ui.z_order[i as usize])).unwrap();
	}
	writeln!(out).unwrap();
}

fn print_children(cx: &UiCx<'_>, names: &Names, id: WindowId, out: &mut String) {
	let window = cx.ui.windows.window(id);
	write!(out, "{} children", names.of(Some(id))).unwrap();
	for i in 0..window.descendant_count {
		let child = window.descendants.as_ref().unwrap()[i as usize];
		write!(out, " {}", names.of(child)).unwrap();
	}
	writeln!(out, " capacity {}", window.descendant_capacity).unwrap();
}

fn print_controls(cx: &UiCx<'_>, names: &Names, id: WindowId, what: &str, out: &mut String) {
	let window = &cx.ui.windows.window(id).controls;
	let control = |node: Option<crate::control_node::ControlNodeRef>| match node {
		None => "-",
		Some(node) => match cx.ui.control_nodes.get(node) {
			Some(node) => names.of(node.control),
			// The original's cursor is left on the freed last node.
			None => "?",
		},
	};
	write!(
		out,
		"{what} controls count {} index {} first {} cursor {} circle",
		window.count,
		window.index,
		control(window.first),
		control(window.cursor)
	)
	.unwrap();
	if let Some(first) = window.first {
		let mut n = first;
		for _ in 0..window.count {
			write!(out, " {}", names.of(cx.ui.control_nodes[n].control)).unwrap();
			n = cx.ui.control_nodes[n].next.unwrap();
		}
		write!(out, " back").unwrap();
		let mut n = first;
		for _ in 0..window.count {
			write!(out, " {}", names.of(cx.ui.control_nodes[n].control)).unwrap();
			n = cx.ui.control_nodes[n].previous.unwrap();
		}
	}
	writeln!(out).unwrap();
}

#[test]
fn window_system_matches_expected() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let names = &mut Names::default();
	let out = &mut String::new();
	cx.es.scroll_bar_width = 16;

	// Geometry.
	let r = make(cx, names, "R");
	geo(cx, r, [100, 50, 500, 400], [10, 30, 380, 330]);
	{
		let w = cx.ui.windows.window_mut(r);
		w.style = Window::OPEN_STYLE | Window::CHILD;
		w.flags = 0x411 | 0x10 | 4 | 8;
		(w.frame_top, w.frame_width, w.frame_bottom) = (8, 24, -1);
	}
	let f = make(cx, names, "F");
	geo(cx, f, [40, 60, 240, 260], [8, 24, 192, 188]);
	{
		let w = cx.ui.windows.window_mut(f);
		w.style = Window::OPEN_STYLE | Window::CHILD;
		w.flags = 0x10;
		(w.frame_top, w.frame_width, w.frame_bottom) = (8, 24, 12);
	}
	let c = make(cx, names, "C");
	geo(cx, c, [0; 4], [20, 40, 120, 140]);
	(
		cx.ui.windows.window_mut(c).style,
		cx.ui.windows.window_mut(c).flags,
	) = (Window::OPEN_STYLE, 0x20);
	let g = make(cx, names, "G");
	geo(cx, g, [0; 4], [5, 6, 55, 66]);
	(
		cx.ui.windows.window_mut(g).style,
		cx.ui.windows.window_mut(g).flags,
	) = (Window::OPEN_STYLE, 0x20 | 0x8000);
	let p = make(cx, names, "P");
	geo(cx, p, [0; 4], [15, 25, 65, 75]);
	cx.ui.windows.window_mut(p).style = Window::OPEN_STYLE;
	adopt(cx, r, c);
	adopt(cx, c, g);
	adopt(cx, r, p);
	for w in [r, f, c, g, p] {
		print_geometry(cx, names, w, out);
	}
	writeln!(
		out,
		"shown G {} contains R G {} contains C P {}",
		Window::shown(cx, g),
		Window::contains(cx, r, Some(g)),
		Window::contains(cx, c, Some(p))
	)
	.unwrap();

	// The hit frame.
	cx.ui.windows.window_mut(r).resize_hit_width = 8;
	for (x, y) in [
		(2, 2),
		(2, 200),
		(2, 348),
		(398, 2),
		(398, 348),
		(200, 2),
		(398, 200),
		(200, 348),
		(200, 15),
		(200, 30),
	] {
		let hit = Window::on_nc_hit_test(cx, r, x, y);
		writeln!(out, "hit_frame R {x} {y} = {hit}").unwrap();
	}

	// Hit tests and the pointer.
	let s = make(cx, names, "S");
	geo(cx, s, [0; 4], [600, 100, 700, 200]);
	cx.ui.windows.window_mut(s).style = Window::OPEN_STYLE;
	window_register_root(cx, Some(r));
	window_register_root(cx, Some(s));
	let pointer = |cx: &mut UiCx<'_>, out: &mut String, what: &str, x: i32, y: i32| {
		let (mut px, mut py) = (x, y);
		let w = window_at_pointer(cx, &mut px, &mut py);
		let in_frame = cx.ui.window_system.mouse_nonclient;
		writeln!(
			out,
			"{what} pointer {x} {y} = {} {px} {py} in_frame {in_frame}",
			names.of(w)
		)
		.unwrap();
	};
	for (x, y) in [
		(150, 100),
		(150, 60),
		(135, 130),
		(142, 138),
		(128, 108),
		(650, 150),
		(50, 50),
		(499, 399),
		(108, 80),
	] {
		pointer(cx, out, "free", x, y);
	}
	cx.ui.window_system.internal_capture = Some(c);
	pointer(cx, out, "hovered", 650, 150);
	cx.ui.window_system.internal_capture = None;
	cx.ui.window_system.nc_mouse_capture = Some(r);
	pointer(cx, out, "input2", 650, 150);
	cx.ui.window_system.nc_mouse_capture = None;
	cx.ui.window_system.modal_window = Some(s);
	cx.ui.window_system.co_modal = Some(r);
	for (x, y) in [(650, 150), (150, 100), (50, 50)] {
		pointer(cx, out, "modal", x, y);
	}
	cx.ui.window_system.modal_window = None;
	cx.ui.window_system.co_modal = None;

	// Roots and the drawing order.
	cx.ui.num_parents = 0;
	let a = make(cx, names, "A");
	let b = make(cx, names, "B");
	let cc = make(cx, names, "Cc");
	let d = make(cx, names, "D");
	cx.ui.windows.window_mut(b).flags = 0x2000000;
	for w in [a, b, cc, d] {
		window_register_root(cx, Some(w));
	}
	print_roots(cx, names, "registered", out);
	window_raise_root(cx, Some(b));
	print_roots(cx, names, "raise_B", out);
	for w in [a, b, cc] {
		cx.ui.windows.window_mut(w).style = Window::OPEN_STYLE;
	}
	let a1 = make(cx, names, "A1");
	let a2 = make(cx, names, "A2");
	let a3 = make(cx, names, "A3");
	let c1 = make(cx, names, "C1");
	cx.ui.windows.window_mut(a1).style = Window::OPEN_STYLE;
	cx.ui.windows.window_mut(a2).style = Window::OPEN_STYLE;
	cx.ui.windows.window_mut(a2).flags = 0x20;
	cx.ui.windows.window_mut(c1).style = Window::OPEN_STYLE;
	for w in [a1, a2, a3] {
		adopt(cx, a, w);
	}
	adopt(cx, cc, c1);
	print_children(cx, names, a, out);
	window_raise_root(cx, Some(a));
	print_roots(cx, names, "raise_A", out);
	print_order(cx, names, "raise_A", out);
	let a4 = make(cx, names, "A4");
	cx.ui.windows.window_mut(a4).flags = 0x2000000;
	cx.ui.windows.window_mut(a4).style = Window::OPEN_STYLE;
	adopt(cx, a, a4);
	print_children(cx, names, a, out);
	cx.ui.windows.window_mut(a3).style = Window::OPEN_STYLE;
	Window::raise_child(cx, a, Some(a3));
	print_children(cx, names, a, out);
	print_order(cx, names, "raise_A3", out);
	for _ in 0..11 {
		let z = make(cx, names, "Z");
		adopt(cx, d, z);
	}
	print_children(cx, names, d, out);

	// Control lists.
	let q = make(cx, names, "Q");
	let k1 = make(cx, names, "K1");
	let k2 = make(cx, names, "K2");
	let k3 = make(cx, names, "K3");
	for k in [k1, k2, k3] {
		Window::register_control(cx, k, Some(q));
	}
	print_controls(cx, names, q, "registered", out);
	Window::unregister_control(cx, k2);
	print_controls(cx, names, q, "unregister_K2", out);
	Window::register_control(cx, k2, Some(q));
	print_controls(cx, names, q, "register_K2", out);
	Window::unregister_control(cx, k1);
	print_controls(cx, names, q, "unregister_K1", out);
	Window::unregister_control(cx, k3);
	Window::unregister_control(cx, k2);
	print_controls(cx, names, q, "emptied", out);
	writeln!(out, "focused K1 {}", Window::is_focused(cx, k1)).unwrap();

	// The file dialog.
	let mut dialog = FileBox::new();
	writeln!(
		out,
		"add {}",
		dialog.add_filter(Some(b"*.SAV"), Some(b"Civ3 Saves"))
	)
	.unwrap();
	writeln!(
		out,
		"add {}",
		dialog.add_filter(Some(b"*.*"), Some(b"All files"))
	)
	.unwrap();
	write!(out, "filter_end {} filter", dialog.filter_end).unwrap();
	for i in 0..40 {
		write!(out, " {:02x}", dialog.filter.data()[i]).unwrap();
	}
	writeln!(out).unwrap();
	let set = dialog.set_extension(Some(b"SAV"));
	let long = dialog.set_extension(Some(b"LONG"));
	writeln!(
		out,
		"extension {set} {long} [{}]",
		String::from_utf8_lossy(dialog.extension.view())
	)
	.unwrap();
	let title = dialog.set_title(Some(b"Game.SAV"));
	writeln!(
		out,
		"title {title} [{}]",
		String::from_utf8_lossy(dialog.title.view())
	)
	.unwrap();

	let expected = include_str!("system_tests_expected.txt");
	for (line, (ours, theirs)) in out.lines().zip(expected.lines()).enumerate() {
		assert_eq!(ours, theirs, "line {}", line + 1);
	}
	assert_eq!(out.lines().count(), expected.lines().count());
}

#[test]
fn the_modal_stack_takes_four_windows() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let names = &mut Names::default();
	let windows: Vec<_> = (0..5).map(|_| make(cx, names, "M")).collect();
	let other = make(cx, names, "O");
	cx.ui.window_system.internal_capture = Some(other);
	cx.ui.window_system.key_capture = Some(other);
	// A window that is not made is not opened, and flag 2 runs no loop.
	for (depth, &w) in windows[..4].iter().enumerate() {
		assert_eq!(Window::run_modal(cx, w, 2, None, Some(other)), 0);
		assert_eq!(cx.ui.window_system.modal_count, depth as i32 + 1);
		assert_eq!(cx.ui.window_system.modal_window, Some(w));
		assert_eq!(cx.ui.modal_stack[depth], Some(w));
		assert_eq!(cx.ui.co_modal_stack[depth], Some(other));
		assert_eq!(cx.ui.window_system.co_modal, Some(other));
		assert_eq!(cx.ui.window_system.internal_capture, None);
		assert_eq!(cx.ui.window_system.key_capture, None);
	}
	assert_eq!(Window::run_modal(cx, windows[4], 2, None, None), 0);
	assert_eq!(cx.ui.window_system.modal_count, 4);
	assert_eq!(cx.ui.window_system.modal_window, Some(windows[3]));

	// The input goes to the modal window's drawing owner where it is shown,
	// to the running popup's while one runs.
	assert_eq!(engine_input_target(cx), None);
	assert_eq!(cx.ui.window_system.original_input, Some(windows[3]));
	cx.ui.windows.window_mut(windows[3]).style = Window::OPEN_STYLE;
	assert_eq!(engine_input_target(cx), Some(windows[3]));
	cx.ui.windows.window_mut(other).style = Window::OPEN_STYLE;
	cx.ui.windows.window_mut(windows[3]).routing_root = Some(other);
	assert_eq!(engine_input_target(cx), Some(other));
	cx.ui.popup_running = Some(windows[0]);
	assert_eq!(engine_input_target(cx), None);
	assert_eq!(cx.ui.window_system.original_input, Some(windows[0]));
	cx.ui.popup_running = None;
	cx.ui.window_system.modal_window = None;
	cx.ui.window_system.default_focus_window = Some(other);
	assert_eq!(engine_input_target(cx), Some(other));
	cx.ui.window_system.key_capture = Some(windows[3]);
	assert_eq!(engine_input_target(cx), Some(other));
	assert_eq!(cx.ui.window_system.original_input, Some(windows[3]));
}

#[test]
fn a_press_holds_the_pointer_until_its_release() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let names = &mut Names::default();
	let first = make(cx, names, "first");
	let second = make(cx, names, "second");
	for w in [first, second] {
		geo(cx, w, [0; 4], [0, 0, 100, 100]);
		cx.ui.windows.window_mut(w).style = Window::OPEN_STYLE;
		window_register_root(cx, Some(w));
	}
	assert_eq!(cx.ui.parents[0], Some(second));

	// The press raises its window, holds the pointer and reaches the
	// window's slot for a press (a plain window's, which does nothing).
	Window::route_left_down(cx, first, 0, 10, 10, 0);
	assert_eq!(cx.ui.parents[0], Some(first));
	assert_eq!(cx.ui.window_system.internal_capture, Some(first));
	assert_eq!(cx.ui.window_system.internal_capture_which, 1);
	assert_eq!(cx.ui.window_system.event_window, Some(first));

	// The window that holds the pointer takes the release and lets it go.
	Window::route_left_up(cx, first, 10, 10, 0);
	assert_eq!(cx.ui.window_system.internal_capture, None);

	// A held window has the pointer's events wherever the pointer is.
	cx.ui.window_system.internal_capture = Some(second);
	let (mut x, mut y) = (500, 500);
	assert_eq!(window_at_pointer(cx, &mut x, &mut y), Some(second));
	// One that has closed is forgotten.
	cx.ui.windows.window_mut(second).style = 0;
	let (mut x, mut y) = (50, 50);
	assert_eq!(window_at_pointer(cx, &mut x, &mut y), Some(first));
	assert_eq!(cx.ui.window_system.internal_capture, None);
}

#[test]
fn a_caption_drag_moves_its_window() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let names = &mut Names::default();
	let w = make(cx, names, "W");
	geo(cx, w, [100, 50, 300, 250], [8, 24, 192, 192]);
	{
		let window = cx.ui.windows.window_mut(w);
		window.style = Window::OPEN_STYLE | Window::CHILD;
		window.flags = 0x10;
		(window.frame_top, window.frame_width) = (8, 24);
	}
	window_register_root(cx, Some(w));

	// A press on the caption starts the drag; no slot of the window runs.
	assert_eq!(event_sink::left_down(cx, 0, 150, 60), 0);
	assert_eq!(cx.ui.window_system.tracking_window, Some(w));
	assert_eq!(cx.ui.window_system.tracking_type, 2);
	assert_eq!(
		(
			cx.ui.window_system.tracking_x,
			cx.ui.window_system.tracking_y
		),
		(50, 10)
	);

	// The move continues it: the frame moves with the pointer.
	assert_eq!(event_sink::mouse_move(cx, 180, 80), 0);
	let window = cx.ui.windows.window(w);
	assert_eq!(
		[window.left, window.top, window.right, window.bottom],
		[130, 70, 330, 270]
	);
	assert_eq!(cx.ui.window_system.animation_mode, 0);

	// The release ends it and goes to the window.
	assert_eq!(event_sink::left_up(cx, 180, 80), 0);
	assert_eq!(cx.ui.window_system.tracking_window, None);
}

#[test]
fn a_tick_finds_its_timer() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let names = &mut Names::default();
	let w = make(cx, names, "W");
	let other = make(cx, names, "O");

	// One identity a place.
	let tick = TimerAt::Regions(w).tick_object(cx);
	assert_eq!(TimerAt::Regions(w).tick_object(cx), tick);
	let other_tick = TimerAt::Regions(other).tick_object(cx);
	assert_ne!(tick, other_tick);
	assert_eq!(TimerAt::of_tick(cx, tick), Some(TimerAt::Regions(w)));
	assert_eq!(TimerAt::of_tick(cx, 0), None);
	let debug = cx.ui.multi_debug.id;
	assert!(TimerAt::Window(debug, 0x598).timer_mut(cx).is_some());

	// The hover timer of a region with a tooltip shows it, where the window
	// system has a tooltip font (none here).
	{
		let regions = &mut cx.ui.windows.window_mut(w).regions;
		let mut entry = HotSpot::new();
		entry.rect = rect(0, 0, 10, 10);
		entry.tooltip = Some(b"Tip".to_vec());
		regions.entries = Some(vec![entry]);
		regions.count = 1;
		regions.capacity = 1;
		regions.owner = Some(w);
		regions.background = 0x1234;
		let timer = &mut regions.timer;
		timer.method = Some(TimerMethod::SpotTimer);
		timer.first_argument = Word::Integer(0);
		timer.second_argument = Word::Window(w);
		timer.posted.set(1);
	}
	assert_eq!(EventSink::timer(cx, tick), 0);
	assert_eq!(cx.ui.windows.window(w).regions.timer.posted.get(), 0);
	assert_eq!(cx.ui.window_system.tooltip_background, 0xffffffff);
	assert_eq!(cx.es.text_back_color, 0x1234);
	assert_eq!(cx.ui.bubble_text, None);

	// While the pump is masked no timer fires.
	cx.ui.engine_pump_mask = 0x3f;
	cx.ui.windows.window_mut(w).regions.timer.posted.set(1);
	cx.es.text_back_color = 0;
	assert_eq!(EventSink::timer(cx, tick), 0x3f);
	assert_eq!(cx.ui.windows.window(w).regions.timer.posted.get(), 0);
	assert_eq!(cx.es.text_back_color, 0);
	cx.ui.engine_pump_mask = 0;

	// A one-shot timer fires once, and stops at its second tick.
	cx.ui.windows.window_mut(w).regions.timer.flags = 1;
	assert_eq!(EventSink::timer(cx, tick), 0);
	assert_eq!(cx.ui.windows.window(w).regions.timer.flags, 3);
	assert_eq!(cx.es.text_back_color, 0x1234);
	cx.es.text_back_color = 0;
	assert_eq!(EventSink::timer(cx, tick), 0);
	assert_eq!(cx.es.text_back_color, 0);

	// While a timer is selected only it fires.
	cx.ui.windows.window_mut(w).regions.timer.flags = 0;
	cx.ui.timer_selected = Some(TimerAt::Regions(other));
	assert_eq!(EventSink::timer(cx, tick), other_tick as u32);
	assert_eq!(cx.es.text_back_color, 0);
	cx.ui.timer_selected = None;

	// A tick of a window that has gone does nothing.
	cx.ui.windows.free(cx.es, other);
	assert_eq!(EventSink::timer(cx, other_tick), 0);
}

#[test]
fn the_typed_keys_ring_finds_mdebug() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let names = &mut Names::default();
	let w = make(cx, names, "W");
	for &ch in b"xxxxxmdebug" {
		// The key goes on to the window's key slot after the ring.
		Window::character(cx, w, ch);
	}
	assert_eq!(cx.ui.typed_keys_cursor, 1);
	assert_eq!(&cx.ui.typed_keys, b"gxxxxmdebu");
	// The ring read back from the last character typed.
	cx.ui.typed_keys_cursor = 0;
	assert!(!key_sequence_differs(cx, b"mdebug"));
	assert!(key_sequence_differs(cx, b"xdebug"));
}

#[test]
fn the_screen_is_made_through_the_sink() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let screen = cx.ui.window_screen_surface;
	crate::engine::window::window_statics::engine_construct_surface_b(cx);
	assert_eq!(EventSink::make_surface(cx, screen.cast(), 64, 48, 8, 1), 0);
	assert_eq!(
		surface_bounds(cx, SurfaceAt::Engine(screen)),
		Some(rect(0, 0, 64, 48))
	);

	// The open roots take the screen's bounds as their clips.
	let names = &mut Names::default();
	let w = make(cx, names, "W");
	cx.ui.windows.window_mut(w).style = Window::OPEN_STYLE;
	window_register_root(cx, Some(w));
	windows_refresh_clips(cx);
	assert_eq!(cx.ui.windows.window(w).clip_area, rect(0, 0, 64, 48));

	assert_eq!(EventSink::release_surface(cx, screen.cast()), u32::MAX);
	assert_eq!(surface_bounds(cx, SurfaceAt::Engine(screen)), None);
}

#[test]
fn a_window_lives_through_its_base_slots() {
	let (mut gs, mut es, mut ui) = states();
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	let names = &mut Names::default();
	// Two roots, as their making registers them: the later at the front.
	let w = make(cx, names, "W");
	let a = make(cx, names, "A");
	geo(cx, w, [10, 20, 110, 220], [10, 20, 110, 220]);
	window_register_root(cx, Some(w));
	window_register_root(cx, Some(a));
	let roots = |cx: &UiCx<'_>| {
		let mut out = String::new();
		print_roots(cx, names, "now", &mut out);
		out
	};
	assert_eq!(roots(cx), "now roots A W\n");

	// A window not yet made does not open.
	assert_eq!(crate::dispatch::show(cx, w, 0), 0);
	assert_eq!(cx.ui.windows.window(w).style & Window::OPEN_STYLE, 0);
	assert_eq!(roots(cx), "now roots A W\n");

	// Made, it opens through slot 0x4: shown, marked opened, raised to the
	// front of the roots, and painted by the base's paint, which draws
	// nothing.
	cx.ui.windows.window_mut(w).style |= Window::MADE;
	assert_eq!(crate::dispatch::show(cx, w, 0), 0);
	let window = cx.ui.windows.window(w);
	assert_ne!(window.style & Window::OPEN_STYLE, 0);
	assert_ne!(window.state & Window::OPENED, 0);
	assert_eq!(roots(cx), "now roots W A\n");
	// Opening it again changes nothing.
	assert_eq!(crate::dispatch::show(cx, w, 0), 0);
	assert_eq!(roots(cx), "now roots W A\n");

	// The pointer's hold and the hover go as it closes through slot 0x8;
	// it stays a root.
	cx.ui.window_system.mouse_capture = Some(w);
	cx.ui.window_system.internal_capture = Some(w);
	assert_eq!(crate::dispatch::hide(cx, w), 0);
	assert_eq!(cx.ui.windows.window(w).style & Window::OPEN_STYLE, 0);
	assert_eq!(cx.ui.window_system.mouse_capture, None);
	assert_eq!(cx.ui.window_system.internal_capture, None);
	assert_eq!(roots(cx), "now roots W A\n");
	// Closing it again changes nothing.
	assert_eq!(crate::dispatch::hide(cx, w), 0);

	// Slot 0x0 with flag 0 runs the destructors and keeps the storage, as
	// a window held by value ends, with its last base's (the hooks')
	// class; with flag 1 the storage goes too.
	assert!(!cx.ui.windows.has_ended(w));
	crate::dispatch::delete_instance(cx, w, false);
	assert!(cx.ui.windows.has_ended(w) && cx.ui.windows.contains(w));
	assert_eq!(
		cx.ui.windows.window(w).vtable,
		civ3_base::vtable!(AUTO_SOUND_VTABLE)
	);
	crate::dispatch::delete_instance(cx, a, true);
	assert!(!cx.ui.windows.contains(a));
}

#[test]
fn file_dialog_handles_overlay_and_external_paths() {
	let root = std::env::temp_dir().join(format!("civ3-ui-file-dialog-{}", std::process::id()));
	let _ = std::fs::remove_dir_all(&root);
	let install = root.join("install");
	let overlay = root.join("overlay");
	let external = root.join("dot.dir");
	std::fs::create_dir_all(install.join("Conquests/Saves")).unwrap();
	std::fs::create_dir_all(overlay.join("Conquests/Saves")).unwrap();
	std::fs::create_dir_all(&external).unwrap();
	let overlay_save = overlay.join("Conquests/Saves/Overlay.SAV");
	let external_save = external.join("Outside.SAV");
	std::fs::write(&overlay_save, b"x").unwrap();
	std::fs::write(&external_save, b"x").unwrap();

	let _files = crate::testing::files(install, civ3_io::vfs::GAME_FOLDER, Some(overlay));

	let mut dialog = FileBox::new();
	dialog.set_extension(Some(b"SAV"));
	civ3_window::dialog::answer(Some(overlay_save));
	let chosen = dialog.open(false).unwrap();
	assert_eq!(chosen, b"C:\\Civ3\\Conquests\\Saves\\Overlay.SAV");
	assert_eq!(dialog.title.view(), b"Overlay.SAV");

	civ3_window::dialog::answer(Some(external_save));
	let chosen = dialog.open(false).unwrap();
	#[cfg(unix)]
	assert!(chosen.starts_with(b"/") && chosen.ends_with(b"/dot.dir/Outside.SAV"));
	assert_eq!(dialog.title.view(), b"Outside.SAV");

	let _ = std::fs::remove_dir_all(&root);
}
