//! The window's children, its list of controls, its notification hooks,
//! the focus moved among its parent's controls, and the modal loop.
//!
//! A window's list of controls keeps its nodes in the interface's arena of
//! them (`InterfaceState::control_nodes`), as the original's heap or the
//! list's memory arena (which no window's list has) holds them.

use civ3_autotest::WaitSite;
use civ3_engine::regions::WindowId;

use crate::control_node::{ControlNode, ControlNodeRef};
use crate::dispatch;
use crate::engine::form::{ControlList, ModalPoll, Window};
use crate::engine::window::message_pump;
use crate::engine::window::window_geometry::{descendant, selected_control};
use crate::engine::window::window_manager;
use crate::state::UiCx;

/// A list's node made where the original allocates one (its arena or the
/// heap, which both give one here), with its block of four bytes.
fn allocate_control(cx: &mut UiCx<'_>) -> ControlNodeRef {
	cx.ui.control_nodes.insert(ControlNode::default())
}

/// The list's nodes freed, unless its arena holds them, and the list
/// emptied (`ui::clear_control_list`).
pub fn clear_control_list(cx: &mut UiCx<'_>, list: &mut ControlList) {
	if list.first.is_some() {
		if list.arena.is_none() {
			for _ in 0..list.count {
				let node = list.first.expect("a counted list has its first node");
				list.cursor = cx.ui.control_nodes[node].next;
				cx.ui.control_nodes[node].allocation = None;
				cx.ui.control_nodes.remove(node);
				list.first = list.cursor;
			}
		}
		list.first = None;
		list.count = 0;
	}
	list.index = 0;
}

impl ControlList {
	/// The list as the window's constructor leaves it: empty, with no
	/// arena, of its class.
	pub fn new() -> Self {
		Self {
			vtable: civ3_base::vtable!(control_list_vtable),
			first: None,
			cursor: None,
			count: 0,
			index: 0,
			arena: None,
		}
	}

	/// The destructor: the list emptied.
	pub fn destruct(cx: &mut UiCx<'_>, list: &mut ControlList) {
		clear_control_list(cx, list);
	}
}

/// The window's list of controls, lent out of it while `f` runs, which
/// reaches the interface's nodes through the context.
fn with_controls<T>(
	cx: &mut UiCx<'_>,
	id: WindowId,
	f: impl FnOnce(&mut UiCx<'_>, &mut ControlList) -> T,
) -> T {
	let mut list = std::mem::take(&mut cx.ui.windows.window_mut(id).controls);
	let result = f(cx, &mut list);
	cx.ui.windows.window_mut(id).controls = list;
	result
}

/// (0x00609360) The list's scalar deleting destructor: its destructor; its
/// place is its owner's to free.
pub fn control_list_delete(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
	with_controls(cx, id, ControlList::destruct);
}

/// The window's descendants' array made `capacity` long, the first
/// `descendant_count` copied into it; none for no capacity, or for one the
/// heap refuses (below 0, which nothing asks for).
fn resize_children(cx: &mut UiCx<'_>, id: WindowId, capacity: i32) {
	let window = cx.ui.windows.window_mut(id);
	window.descendant_capacity = capacity;
	let replacement = (capacity > 0).then(|| {
		let mut children = vec![None; capacity as usize];
		for i in 0..window.descendant_count as usize {
			let previous = window
				.descendants
				.as_ref()
				.expect("a window with descendants has their array");
			children[i] = previous[i];
		}
		children
	});
	window.descendants = replacement;
}

/// The index of `address` among the window's descendants, or their count.
fn find_child(cx: &UiCx<'_>, id: WindowId, address: WindowId) -> i32 {
	let window = cx.ui.windows.window(id);
	let mut index = 0;
	while index < window.descendant_count && descendant(window, index) != address {
		index += 1;
	}
	index
}

/// (0x0062bf30) The window's hooks copied from the defaults.
pub fn reset_hooks(cx: &mut UiCx<'_>, id: WindowId) {
	let defaults = &cx.ui.window_hook_defaults;
	let hooks = cx.ui.windows.window_mut(id);
	hooks.hook4 = defaults.hook4;
	hooks.hook8 = defaults.hook8;
	hooks.opened_hook = defaults.opened_hook;
	hooks.closed_hook = defaults.closed_hook;
	hooks.event_hooks = defaults.event_hooks;
}

pub fn window_grow_children(cx: &mut UiCx<'_>, id: WindowId) {
	let capacity = cx.ui.windows.window(id).descendant_capacity;
	resize_children(cx, id, capacity + 10);
}

pub fn window_shrink_children(cx: &mut UiCx<'_>, id: WindowId) {
	let capacity = cx.ui.windows.window(id).descendant_capacity;
	if capacity == 0 || capacity >= 10 {
		resize_children(cx, id, capacity - 10);
	}
}

impl Window {
	/// The window's hooks constructed: copied from the defaults
	/// (`WindowHooks::WindowHooks`, and its destructor's the same).
	pub fn construct_hooks(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(window_hooks_vtable);
		Window::reset_hooks(cx, id);
	}

	pub fn destruct_hooks(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(window_hooks_vtable);
		Window::reset_hooks(cx, id);
	}

	/// The focus moved to the next shown control of the window's parent: the
	/// one losing it noted, the parent's cursor moved on (once round at
	/// most), and where it moved, the window told it lost the focus (slot
	/// 0xf0 with 0) and the new control that it has it.
	pub fn advance_focus(cx: &mut UiCx<'_>, id: WindowId) {
		let Some(parent) = cx.ui.windows.window(id).parent else {
			return;
		};
		if cx.ui.windows.window(parent).controls.count <= 1 {
			return;
		}
		let lost = selected_control(cx, parent);
		crate::controls::window::set_focus_lost(cx, lost);
		let count = cx.ui.windows.window(parent).controls.count;
		for _ in 0..count {
			let controls = &cx.ui.windows.window(parent).controls;
			if controls.first.is_some() {
				let cursor = controls.cursor.expect("a list with nodes has its cursor");
				let next = cx.ui.control_nodes[cursor].next;
				let controls = &mut cx.ui.windows.window_mut(parent).controls;
				controls.cursor = next;
				controls.index += 1;
				if controls.index == controls.count {
					controls.index = 0;
				}
			}
			let selected = selected_control(cx, parent).expect("a list with nodes has a control");
			if Window::shown(cx, selected) != 0 {
				break;
			}
		}
		if selected_control(cx, parent) != cx.ui.focus_lost {
			dispatch::set_focus(cx, id, 0);
			let after = cx.ui.windows.window(id).parent;
			let after = after.expect("the window is still a control");
			if cx.ui.windows.window(after).controls.first.is_some()
				&& let Some(focused) = selected_control(cx, after)
			{
				dispatch::set_focus(cx, focused, 1);
			}
		}
	}

	pub fn reset_hooks(cx: &mut UiCx<'_>, id: WindowId) {
		reset_hooks(cx, id);
	}
}

impl Window {
	/// (0x00605400, window_run_modal) The window's modal loop, which `run`
	/// (slot 0x110) runs: the window put on the modal windows' stack (none
	/// past four), with `other` opened beside it, the hover, the input's
	/// holder and the keyboard's focus let go, the window opened unless
	/// `flags` has 2, the screens prepared and the arrow cursor shown; then,
	/// unless `flags` has 2, frames pumped while the window is the modal one
	/// and its slot 0x118 answers, each after `poll`, whose 0 ends the modal
	/// window and the loop with 1.
	///
	/// Every call the loop makes can pump events and re-enter the windows
	/// and the rules, so it reads the window system's state afresh each
	/// time and holds no borrow across them.
	pub fn run_modal(
		cx: &mut UiCx<'_>,
		id: WindowId,
		flags: u32,
		poll: Option<ModalPoll>,
		other: Option<WindowId>,
	) -> u32 {
		let window = id;
		let _wait_site = WaitSite::enter(0x0060_5400 /* window_run_modal */);
		let count = cx.ui.ui_defaults.modal_count;
		if count >= 4 {
			return 0;
		}
		cx.ui.modal_windows[count as usize] = Some(window);
		cx.ui.modal_others[count as usize] = other;
		let state = &mut cx.ui.ui_defaults;
		state.modal_window = Some(window);
		state.modal_count = count + 1;
		state.hovered_window = None;
		state.secondary_hovered_window = None;
		if let Some(previous) = state.input_holder
			&& previous != window
		{
			dispatch::released(cx, previous);
			cx.ui.ui_defaults.input_holder = None;
		}
		cx.ui.ui_defaults.keyboard_focus = None;
		if let Some(other) = other {
			cx.ui.ui_defaults.modal_other = Some(other);
			dispatch::open(cx, other, 0);
		}
		if flags & 2 == 0 {
			dispatch::open(cx, window, 0);
		}
		message_pump::game_prepare_screens(cx);
		civ3_window::input::set_cursor(cursor_arrow);
		if flags & 2 != 0 {
			return 0;
		}
		while cx.ui.ui_defaults.modal_window == Some(window)
			&& dispatch::is_running_modal(cx, window) != 0
		{
			if let Some(poll) = poll
				&& poll.call(cx) == 0
			{
				if let Some(current) = cx.ui.ui_defaults.modal_window {
					dispatch::end_modal(cx, current);
				}
				return 1;
			}
			message_pump::pump_frame(cx);
		}
		0
	}
}

/// IDC_ARROW, the system cursor the modal loop shows.
const cursor_arrow: u32 = 32512;

impl Window {
	/// `child` made the window's front child, or its back one where it
	/// stays at the back (flag 0x2000000): the array grown by ten where it
	/// is full.
	pub fn add_child(cx: &mut UiCx<'_>, id: WindowId, child: Option<WindowId>) {
		let Some(child) = child else {
			return;
		};
		let window = cx.ui.windows.window(id);
		if window.descendant_capacity < window.descendant_count + 1 {
			window_grow_children(cx, id);
		}
		let stays_back = cx.ui.windows.window(child).flags & 0x2000000 != 0;
		let window = cx.ui.windows.window_mut(id);
		let mut index = window.descendant_count;
		let children = window
			.descendants
			.as_mut()
			.expect("a grown window has its descendants' array");
		if !stays_back {
			while index > 0 {
				children[index as usize] = children[index as usize - 1];
				index -= 1;
			}
		}
		children[index as usize] = Some(child);
		window.descendant_count += 1;
	}

	/// `child` taken out of the window's children, closed (its slot 8)
	/// between the count's fall and the array's closing up, and the array
	/// shrunk by ten where ten are spare.
	pub fn remove_child(cx: &mut UiCx<'_>, id: WindowId, child: Option<WindowId>) {
		let Some(child) = child else {
			return;
		};
		let index = find_child(cx, id, child);
		if index < cx.ui.windows.window(id).descendant_count {
			cx.ui.windows.window_mut(id).descendant_count -= 1;
			dispatch::close(cx, child);
			let window = cx.ui.windows.window_mut(id);
			let count = window.descendant_count;
			let children = window
				.descendants
				.as_mut()
				.expect("a window with children has their array");
			for i in index..count {
				children[i as usize] = children[i as usize + 1];
			}
		}
		let window = cx.ui.windows.window(id);
		if window.descendant_count <= window.descendant_capacity - 10 {
			window_shrink_children(cx, id);
		}
	}

	pub fn unregister_control(cx: &mut UiCx<'_>, id: WindowId) {
		let Some(parent) = cx.ui.windows.window(id).parent else {
			return;
		};
		with_controls(cx, parent, |cx, controls| {
			if controls.first.is_none() {
				return;
			}
			for _ in 0..controls.count {
				let node = controls.cursor.expect("a list with nodes has its cursor");
				let (next, previous) = {
					let n = &cx.ui.control_nodes[node];
					(n.next, n.previous)
				};
				if cx.ui.control_nodes[node].control == Some(id) {
					let next = next.expect("a node of the circle has its next");
					let previous = previous.expect("a node of the circle has its previous");
					cx.ui.control_nodes[next].previous = Some(previous);
					cx.ui.control_nodes[previous].next = Some(next);
					if Some(node) == controls.first {
						controls.first = Some(next);
					}
					controls.cursor = Some(next);
					if controls.arena.is_none() {
						cx.ui.control_nodes[node].allocation = None;
						cx.ui.control_nodes.remove(node);
					}
					controls.count -= 1;
					break;
				}
				controls.cursor = next;
			}
			if controls.count == 0 {
				controls.first = None;
			}
			controls.index = controls.count - 1;
		});
	}

	/// The window made a control of `parent`: a node of its circle of
	/// controls, after its last, which the cursor goes back to the first of.
	/// A disabled window (flag 0x200000), one paused by a modal loop (style
	/// 8), or a window or parent of flag 0x1000 is none.
	pub fn register_control(cx: &mut UiCx<'_>, id: WindowId, parent: Option<WindowId>) -> u32 {
		let window = cx.ui.windows.window(id);
		if window.flags & 0x200000 != 0 || window.style & 8 != 0 {
			return 0;
		}
		if window.flags & 0x1000 != 0 && parent.is_none() {
			return 0;
		}
		// The original reads a missing parent's flags; every control is made
		// with a parent or the host window.
		let owner = parent.expect("a control is made with a parent");
		if cx.ui.windows.window(owner).flags & 0x1000 != 0 {
			return 0;
		}
		with_controls(cx, owner, |cx, controls| {
			// The heap never refuses a node here, so the node is always
			// inserted (the original's failed allocation still overwrote the
			// tail's link).
			if controls.count == 0 {
				let address = allocate_control(cx);
				controls.first = Some(address);
				let node = &mut cx.ui.control_nodes[address];
				node.control = Some(id);
				node.next = Some(address);
				node.previous = Some(address);
				node.allocation = Some(Box::new([0; 4]));
				controls.cursor = Some(address);
			} else {
				let first = controls.first.expect("a counted list has its first node");
				let tail = cx.ui.control_nodes[first]
					.previous
					.expect("a node of the circle has its previous");
				let address = allocate_control(cx);
				cx.ui.control_nodes[tail].next = Some(address);
				let node = &mut cx.ui.control_nodes[address];
				node.previous = Some(tail);
				node.next = Some(first);
				cx.ui.control_nodes[first].previous = Some(address);
				controls.cursor = Some(address);
				let node = &mut cx.ui.control_nodes[address];
				node.control = Some(id);
				node.allocation = Some(Box::new([0; 4]));
			}
			controls.index = controls.count;
			controls.count += 1;
			if (controls.count as u32 - 1) as i32 >= 0 {
				controls.index = 0;
				controls.cursor = controls.first;
			}
		});
		cx.ui.windows.window_mut(id).parent = Some(owner);
		0
	}

	/// `child` made the window's front child (unless it stays at the back),
	/// then the drawing order made again.
	pub fn raise_child(cx: &mut UiCx<'_>, id: WindowId, child: Option<WindowId>) -> u32 {
		if let Some(child) = child
			&& cx.ui.windows.window(child).flags & 0x2000000 == 0
		{
			let mut index = find_child(cx, id, child);
			let window = cx.ui.windows.window_mut(id);
			if index < window.descendant_count {
				let children = window
					.descendants
					.as_mut()
					.expect("a window with children has their array");
				while index > 0 {
					children[index as usize] = children[index as usize - 1];
					index -= 1;
				}
				children[0] = Some(child);
			}
			window_manager::windows_update(cx);
		}
		0
	}
}
