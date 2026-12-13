//! A window's constructor, its reset, which its destructor and its
//! re-making run, and its deleting destructors.

use civ3_engine::pcx::BufferRef;
use civ3_engine::regions::{Spot, UiRect, WindowId};
use civ3_engine::ui::map::regions::spot_shutdown;

use crate::dispatch;
use crate::engine::form::{ControlList, Window};
use crate::engine::window::hierarchy::clear_control_list;
use crate::engine::window::window_geometry::descendant;
use crate::engine::window::window_manager::window_unregister_root;
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::state::UiCx;

/// The window's drawing defaults, copied from the windows' resources and
/// frame settings.
fn defaults(cx: &mut UiCx<'_>, id: WindowId) {
	let resources = &cx.ui.window_resource_defaults;
	let frame = &cx.ui.window_frame_settings;
	let window = &mut cx.ui.windows[id].window;
	window.title_font = resources.title_font;
	window.background_sprite = resources.background_sprite;
	window.background_color = frame.background_color;
	window.title_colors[0] = resources.title_color as i32;
	window.title_colors[1..].copy_from_slice(&frame.title_colors);
	window.frame_width = frame.title_height;
	window.frame_top = frame.border;
	window.frame_bottom = frame.bottom_border;
	window.frame_light = frame.frame_light;
	window.frame_dark = resources.frame_dark;
	window.frame_margin = frame.margin;
}

fn clear_geometry(window: &mut Window) {
	window.area_left = 0;
	window.area_top = 0;
	window.area_right = 0;
	window.area_bottom = 0;
	window.left = 0;
	window.top = 0;
	window.right = 0;
	window.bottom = 0;
	window.initial_area = UiRect::default();
	window.caption_hit_height = 0;
	window.resize_hit_width = 0;
	window.resize_parameters = [1; 4];
}

fn clear_cursor(window: &mut Window) {
	window.cursor_flags = 0;
	window.cursor_image = None;
	window.cursor_x = 0;
	window.cursor_y = 0;
	window.cursor_handle = None;
	window.system_cursor = 0;
	window.layout_state = 0;
}

fn clear_input(window: &mut Window) {
	window.resize_callback = None;
	window.sys_close_callback = 0;
	window.mouse_move_callback = None;
	window.input_callbacks = [None; 11];
	window.mouse_over_callback = 0;
}

fn clear_fields(cx: &mut UiCx<'_>, id: WindowId) {
	let window = cx.ui.windows.window_mut(id);
	window.flags = 0;
	window.style = 0;
	window.dest_table = 0;
	window.multi_table_dest_8 = 0;
	window.multi_table_dest_16 = 0;
	window.routing_root = Some(id);
	window.routing_related = [0; 2];
	window.parent = None;
	window.refreshed_with = None;
	window.client_background_color = 0;
	window.client_background_surface = None;
	window.center_client_background = 1;
	window.minimum_frame_width = 0;
	window.minimum_frame_height = 0;
	clear_geometry(window);
	clear_cursor(window);
	clear_input(window);
	window.state = 2;
	window.descendant_count = 0;
	defaults(cx, id);
}

/// An engine surface of the window's (a frame's, a form's background)
/// deleted: its scalar deleting destructor (slot 3), then its place in the
/// engine's arena freed.
pub(crate) fn delete_engine_surface(cx: &mut UiCx<'_>, surface: BufferRef) {
	cx.engine(|calls, _| {
		calls.with_surface(surface, |calls, s| s.delete_owned(calls));
	});
	cx.es.surfaces.remove(surface);
}

/// The window's vertical or horizontal scroll bar.
fn bar_field(window: &mut Window, vertical: bool) -> &mut Option<WindowId> {
	if vertical {
		&mut window.scroll_v
	} else {
		&mut window.scroll_h
	}
}

impl Window {
	/// The constructor: its hooks (the `AutoSound` base's), its hit
	/// regions and its list of controls, then its fields.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Window::construct_auto_sound(cx, id);
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(WINDOW_VTABLE);
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
			ui.windows.window_mut(id).regions = Spot::new(graphics, calls);
		});
		cx.ui.windows.window_mut(id).controls = ControlList::new();
		cx.ui.windows.begin(id);
		clear_fields(cx, id);
		let window = cx.ui.windows.window_mut(id);
		window.descendants = None;
		window.descendant_capacity = 0;
		window.title = None;
		window.caption_buttons = [None; 3];
		window.frame_surfaces = [None; 4];
		window.companion = None;
		window.title_indent = 0;
		window.scroll_v = None;
		window.scroll_h = None;
	}
}

impl Window {
	/// The window's reset, which its destructor and its making run: its
	/// regions cleared; the hover, the input's holders, the tooltip and the
	/// move let go where they are it (or, the hover, in it); it closed (slot
	/// 8); its scroll bars deleted (detached first for flag 0x40); taken out
	/// of its parent's controls (flag 0x100000); its children reset; taken
	/// out of its parent's children or of the roots; then its fields back to
	/// a new window's, its title freed, its caption buttons deleted and its
	/// frame's surfaces, and its hooks reset.
	pub fn reset_window(cx: &mut UiCx<'_>, id: WindowId) {
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
			spot_shutdown(&mut ui.windows.window_mut(id).regions, graphics, calls);
		});
		let state = &cx.ui.window_system;
		let hovered = state.internal_capture.or(state.nc_internal_capture);
		if hovered == Some(id) || Window::contains(cx, id, hovered) != 0 {
			cx.ui.window_system.internal_capture = None;
			cx.ui.window_system.nc_internal_capture = None;
		}
		if cx.ui.window_system.mouse_capture == Some(id) {
			cx.ui.window_system.mouse_capture = None;
			dispatch::on_lose_mouse_capture(cx, id);
		}
		if cx.ui.window_system.nc_mouse_capture == Some(id) {
			cx.ui.window_system.nc_mouse_capture = None;
		}
		if cx.ui.bubble_window == Some(id) {
			tooltip_hide(cx);
		}
		if cx.ui.window_system.last_mouse_move == Some(id) {
			cx.ui.window_system.last_mouse_move = None;
		}
		dispatch::hide(cx, id);
		for vertical in [true, false] {
			let Some(mut bar) = *bar_field(cx.ui.windows.window_mut(id), vertical) else {
				continue;
			};
			if cx.ui.windows.window(id).flags & 0x40 != 0 {
				let detached = dispatch::on_scroll_delete(cx, id, Some(bar));
				*bar_field(cx.ui.windows.window_mut(id), vertical) = detached;
				let Some(detached) = detached else {
					continue;
				};
				bar = detached;
			}
			dispatch::delete_instance(cx, bar, true);
			*bar_field(cx.ui.windows.window_mut(id), vertical) = None;
		}
		if cx.ui.windows.window(id).flags & 0x100000 != 0 {
			Window::unregister_control(cx, id);
		}
		// A child's reset can take it out of this array and shorten it; the
		// original goes on to the next index anyway, and so does this.
		let mut i = 0;
		while i < cx.ui.windows.window(id).descendant_count {
			let child = descendant(cx.ui.windows.window(id), i);
			Window::reset_window(cx, child);
			i += 1;
		}
		match cx.ui.windows.window(id).parent {
			Some(parent) => {
				if !cx.ui.windows.has_ended(parent) {
					Window::remove_child(cx, parent, Some(id));
				}
			}
			None => window_unregister_root(cx, Some(id)),
		}
		let window = cx.ui.windows.window_mut(id);
		window.parent = None;
		window.layout_state = 0;
		window.routing_related = [0; 2];
		window.minimum_frame_width = 0;
		window.minimum_frame_height = 0;
		window.routing_root = Some(id);
		clear_cursor(window);
		window.refreshed_with = None;
		let mut controls = std::mem::take(&mut cx.ui.windows.window_mut(id).controls);
		clear_control_list(cx, &mut controls);
		let window = cx.ui.windows.window_mut(id);
		window.controls = controls;
		window.client_background_surface = None;
		window.center_client_background = 1;
		defaults(cx, id);
		cx.ui.windows.window_mut(id).title = None;
		for i in 0..3 {
			if let Some(button) = cx.ui.windows.window(id).caption_buttons[i] {
				dispatch::delete_instance(cx, button, true);
				cx.ui.windows.window_mut(id).caption_buttons[i] = None;
			}
		}
		let window = cx.ui.windows.window_mut(id);
		window.client_background_color = 0;
		window.flags = 0;
		clear_geometry(window);
		clear_input(window);
		window.state = 2;
		window.style = 0;
		window.dest_table = 0;
		window.multi_table_dest_8 = 0;
		window.multi_table_dest_16 = 0;
		window.descendant_count = 0;
		for i in 0..4 {
			if let Some(surface) = cx.ui.windows.window(id).frame_surfaces[i] {
				delete_engine_surface(cx, surface);
				cx.ui.windows.window_mut(id).frame_surfaces[i] = None;
			}
		}
		Window::reset_auto_sound(cx, id);
	}

	/// The destructor: its class's, the reset, then its list of controls',
	/// its regions' and its hooks' destructors.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(WINDOW_VTABLE);
		Window::reset_window(cx, id);
		cx.ui.windows.end(id);
		let mut controls = std::mem::take(&mut cx.ui.windows.window_mut(id).controls);
		ControlList::destruct(cx, &mut controls);
		cx.ui.windows.window_mut(id).controls = controls;
		cx.engine(|calls, ui| {
			let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
			ui.windows.window_mut(id).regions.destruct(graphics, calls);
		});
		Window::destruct_auto_sound(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		Window::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// The `AutoSound` base's slot 0: its destructor, and the storage
	/// freed where `free`.
	pub fn delete_auto_sound_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		Window::destruct_auto_sound(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}
}
