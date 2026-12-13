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
			vtable: civ3_base::vtable!(CONTROL_LIST_VTABLE),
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

/// The window's descendants' array made `capacity` long, the first
/// `descendant_count` copied into it; none for no capacity, or for one the
/// heap refuses (below 0, which nothing asks for).
fn resize_children(cx: &mut UiCx<'_>, id: WindowId, capacity: i32) {
	let window = cx.ui.windows.window_mut(id);
	window.descendant_capacity = capacity;
	let replacement = (capacity > 0).then(|| {
		let mut children = vec![None; capacity as usize];
		let count = window.descendant_count as usize;
		if count > 0 {
			let previous = window
				.descendants
				.as_ref()
				.expect("a window with descendants has their array");
			children[..count].copy_from_slice(&previous[..count]);
		}
		children
	});
	window.descendants = replacement;
}

/// The index of `address` among the window's descendants.
fn find_child(cx: &UiCx<'_>, id: WindowId, address: WindowId) -> Option<i32> {
	let window = cx.ui.windows.window(id);
	(0..window.descendant_count).find(|&i| descendant(window, i) == address)
}

/// (0x0062bf30) The window's hooks copied from the defaults.
pub fn reset_auto_sound(cx: &mut UiCx<'_>, id: WindowId) {
	let defaults = &cx.ui.auto_sound_defaults;
	let hooks = cx.ui.windows.window_mut(id);
	hooks.move_hook = defaults.move_hook;
	hooks.moving_hook = defaults.moving_hook;
	hooks.show_hook = defaults.show_hook;
	hooks.hide_hook = defaults.hide_hook;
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
	/// (`AutoSound::AutoSound`, and its destructor's the same).
	pub fn construct_auto_sound(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(AUTO_SOUND_VTABLE);
		Window::reset_auto_sound(cx, id);
	}

	pub fn destruct_auto_sound(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(AUTO_SOUND_VTABLE);
		Window::reset_auto_sound(cx, id);
	}

	/// The focus moved to the next shown control of the window's parent: the
	/// one losing it noted, the parent's cursor moved on (once round at
	/// most), and where it moved, the window told it lost the focus (slot
	/// 0xf0 with 0) and the new control that it has it.
	pub fn pass_dialog_focus(cx: &mut UiCx<'_>, id: WindowId) {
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
			dispatch::on_dialog_focus(cx, id, 0);
			let after = cx.ui.windows.window(id).parent;
			let after = after.expect("the window is still a control");
			if cx.ui.windows.window(after).controls.first.is_some()
				&& let Some(focused) = selected_control(cx, after)
			{
				dispatch::on_dialog_focus(cx, focused, 1);
			}
		}
	}

	pub fn reset_auto_sound(cx: &mut UiCx<'_>, id: WindowId) {
		reset_auto_sound(cx, id);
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
		let count = cx.ui.window_system.modal_count;
		if count >= 4 {
			return 0;
		}
		cx.ui.modal_stack[count as usize] = Some(window);
		cx.ui.co_modal_stack[count as usize] = other;
		let state = &mut cx.ui.window_system;
		state.modal_window = Some(window);
		state.modal_count = count + 1;
		state.internal_capture = None;
		state.nc_internal_capture = None;
		if let Some(previous) = state.mouse_capture
			&& previous != window
		{
			dispatch::on_lose_mouse_capture(cx, previous);
			cx.ui.window_system.mouse_capture = None;
		}
		cx.ui.window_system.key_capture = None;
		if let Some(other) = other {
			cx.ui.window_system.co_modal = Some(other);
			dispatch::show(cx, other, 0);
		}
		if flags & 2 == 0 {
			dispatch::show(cx, window, 0);
		}
		message_pump::game_prepare_screens(cx);
		civ3_window::input::set_cursor(CURSOR_ARROW);
		if flags & 2 != 0 {
			return 0;
		}
		while cx.ui.window_system.modal_window == Some(window)
			&& dispatch::on_modal(cx, window) != 0
		{
			if let Some(poll) = poll
				&& poll.call(cx) == 0
			{
				if let Some(current) = cx.ui.window_system.modal_window {
					dispatch::release_modal(cx, current);
				}
				return 1;
			}
			message_pump::pump_frame(cx);
		}
		0
	}
}

/// IDC_ARROW, the system cursor the modal loop shows.
const CURSOR_ARROW: u32 = 32512;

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
		let count = window.descendant_count as usize;
		let children = window
			.descendants
			.as_mut()
			.expect("a grown window has its descendants' array");
		let index = if stays_back {
			count
		} else {
			children.copy_within(..count, 1);
			0
		};
		children[index] = Some(child);
		window.descendant_count += 1;
	}

	/// `child` taken out of the window's children, closed (its slot 8)
	/// between the count's fall and the array's closing up, and the array
	/// shrunk by ten where ten are spare.
	pub fn remove_child(cx: &mut UiCx<'_>, id: WindowId, child: Option<WindowId>) {
		let Some(child) = child else {
			return;
		};
		if let Some(index) = find_child(cx, id, child) {
			cx.ui.windows.window_mut(id).descendant_count -= 1;
			dispatch::hide(cx, child);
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
	pub fn register_control(cx: &mut UiCx<'_>, id: WindowId, parent: Option<WindowId>) {
		let window = cx.ui.windows.window(id);
		if window.flags & 0x200000 != 0 || window.style & 8 != 0 {
			return;
		}
		if window.flags & 0x1000 != 0 && parent.is_none() {
			return;
		}
		// The original reads a missing parent's flags; every control is made
		// with a parent or the host window.
		let owner = parent.expect("a control is made with a parent");
		if cx.ui.windows.window(owner).flags & 0x1000 != 0 {
			return;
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
	}

	/// `child` made the window's front child (unless it stays at the back),
	/// then the drawing order made again.
	pub fn raise_child(cx: &mut UiCx<'_>, id: WindowId, child: Option<WindowId>) {
		if let Some(child) = child
			&& cx.ui.windows.window(child).flags & 0x2000000 == 0
		{
			if let Some(index) = find_child(cx, id, child) {
				let children = cx
					.ui
					.windows
					.window_mut(id)
					.descendants
					.as_mut()
					.expect("a window with children has their array");
				children.copy_within(..index as usize, 1);
				children[0] = Some(child);
			}
			window_manager::windows_update(cx);
		}
	}
}
