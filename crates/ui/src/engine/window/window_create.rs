//! Making a window: its frame's four surfaces, its place (negative
//! coordinates count from its parent's or the screen's far side), its
//! registration as a root or a child, its frame and client rectangles, its
//! title and frame, its scroll bars; a form's frame sprites, background
//! surface and its own surface at its client size.

use civ3_engine::pcx::{Buffer, BufferOwner, BufferRef};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_window::dialog::{self, Buttons, Icon};

use crate::dispatch;
use crate::engine::form::{GraphicWindow, Window};
use crate::engine::window::WindowFrameMetrics;
use crate::engine::window::window_manager::window_register_root;
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

mod source_literals {
	pub const STR_INCREASE_MAX_PARENTS: &[u8] = b"Increase #define MAX_PARENTS";
	pub const STR_TOO_MANY_PARENTS: &[u8] = b"Too many parents";
}

const NOT_A_FORM: u32 = 3;
/// The roots' array's size (MAX_PARENTS).
const MAX_ROOTS: i32 = 0x80;

/// A new standalone surface of the engine's arena (the original's `new
/// Surface` on the heap, which the game never sees fail).
pub(crate) fn make_engine_surface(cx: &mut UiCx<'_>) -> BufferRef {
	cx.engine(|calls, _| {
		let surface = Buffer::new(calls);
		calls.es().surfaces.insert(surface)
	})
}

/// A new scroll bar (the original's `new ScrollBar` on the heap).
fn make_scroll_bar(cx: &mut UiCx<'_>) -> WindowId {
	let id = cx.ui.windows.make::<ScrollBar>(cx.es).id;
	ScrollBar::construct(cx, id);
	id
}

/// The window's outer rectangle (`left`..`bottom`).
fn outer(window: &Window) -> UiRect {
	UiRect {
		left: window.left,
		top: window.top,
		right: window.right,
		bottom: window.bottom,
	}
}

fn set_outer(window: &mut Window, rect: UiRect) {
	window.left = rect.left;
	window.top = rect.top;
	window.right = rect.right;
	window.bottom = rect.bottom;
}

/// The window's client rectangle (`area_left`..`area_bottom`).
fn area(window: &Window) -> UiRect {
	UiRect {
		left: window.area_left,
		top: window.area_top,
		right: window.area_right,
		bottom: window.area_bottom,
	}
}

fn set_area(window: &mut Window, rect: UiRect) {
	window.area_left = rect.left;
	window.area_top = rect.top;
	window.area_right = rect.right;
	window.area_bottom = rect.bottom;
}

impl Window {
	/// A window made (x, y, width, height, title, flags, parent,
	/// refreshed_with, frame): 0, or 4 without memory, 3 for a form's flags
	/// (0xf0000000) on a plain window, or refreshed_with's slot 0x170's
	/// error. Its four frame surfaces first; then its place, where a
	/// negative x or y counts from the far side of its parent's area or of
	/// the screen, and a window without a parent takes the host window
	/// (window_host) as its parent; its registration in its parent, or as a
	/// root (the program ends with a message where there are already 0x80);
	/// its style's frame bit 2 (flags 0x1d, not 0x80); its outer and client
	/// rectangles; its title and frame (slot 0x134); refreshed_with told
	/// (slot 0x170); its caption's and resize edge's heights; its scroll bars
	/// (flags 4 and 8), its own (slot 0x18) for flag 0x40; its caption
	/// buttons released; it becomes the dispatch's window, a control of its
	/// parent for flag 0x100000, and made.
	#[expect(clippy::too_many_arguments)]
	pub fn create_base(
		cx: &mut UiCx<'_>,
		id: WindowId,
		mut x: i32,
		mut y: i32,
		width: i32,
		height: i32,
		title: Option<&[u8]>,
		mut flags: u32,
		parent: Option<WindowId>,
		refreshed: Option<WindowId>,
		frame: Option<&WindowFrameMetrics>,
	) -> u32 {
		Window::reset_window(cx, id);
		let w = cx.ui.windows.window_mut(id);
		if let Some(frame) = frame {
			w.frame_width = frame.title_height;
			w.frame_top = frame.border;
			w.frame_bottom = frame.bottom_border;
		}
		w.state |= Window::OPENED;
		for i in 0..4 {
			let surface = make_engine_surface(cx);
			cx.ui.windows.window_mut(id).frame_surfaces[i] = Some(surface);
		}
		if flags & 0xf0000000 != 0 && !dispatch::is_graphic_window(cx, id) {
			return NOT_A_FORM;
		}
		if flags & 0x80000 != 0 {
			flags |= 0x20;
		}
		let graphics = cx.es.window_graphics();
		let screen = graphics.map(|g| {
			let g = &cx.es.jgl_state.graphsy_objects[g];
			(g.screen_width(), g.screen_height())
		});
		if x < 0 {
			x = match (parent, screen) {
				(Some(parent), _) => {
					let window = cx.ui.windows.window(parent);
					(x as u32 + (window.area_right as u32 - window.area_left as u32 - width as u32))
						as i32
				}
				(None, Some((screen_width, _))) => {
					(x as u32 + (screen_width - width as u32)) as i32
				}
				(None, None) => (x as u32 - width as u32) as i32,
			};
		}
		if y < 0 {
			y = match (parent, screen) {
				(Some(parent), _) => {
					let window = cx.ui.windows.window(parent);
					(y as u32
						+ (window.area_bottom as u32 - window.area_top as u32 - height as u32))
						as i32
				}
				(None, Some((_, screen_height))) => {
					(y as u32 + (screen_height - height as u32)) as i32
				}
				(None, None) => (y as u32 - height as u32) as i32,
			};
		}
		let parent = parent.or(cx.ui.main_window);
		let w = cx.ui.windows.window_mut(id);
		w.flags = flags;
		w.parent = parent;
		w.refreshed_with = refreshed;
		if let Some(title) = title
			&& title.first().is_some_and(|&c| c != 0)
			&& flags & 0x400080 == 0
		{
			w.flags = flags | 0x10;
		}
		match parent {
			Some(parent) => Window::add_child(cx, parent, Some(id)),
			None => {
				if cx.ui.num_parents == MAX_ROOTS {
					Window::reset_window(cx, id);
					dialog::message(
						source_literals::STR_TOO_MANY_PARENTS,
						source_literals::STR_INCREASE_MAX_PARENTS,
						Buttons::Ok,
						Icon::Information,
					);
					civ3_core::lifetime::exit(4);
				}
				window_register_root(cx, Some(id));
			}
		}
		let w = cx.ui.windows.window_mut(id);
		let f = w.flags;
		if f & 0x80 != 0 || f & 0x1d == 0 {
			w.style &= !Window::CHILD;
			w.flags = f & 0xfffffbee;
		} else {
			w.style |= Window::CHILD;
		}
		let right = (x as u32 + width as u32) as i32;
		let bottom = (y as u32 + height as u32) as i32;
		let rect = UiRect {
			left: x,
			top: y,
			right,
			bottom,
		};
		set_area(w, rect);
		if w.style & Window::CHILD != 0 {
			set_outer(w, rect);
			if w.flags & 0x800 == 0 {
				let mut a = area(cx.ui.windows.window(id));
				Window::inner_rect(cx, id, &mut a);
				set_area(cx.ui.windows.window_mut(id), a);
			} else {
				let mut outer_rect = outer(cx.ui.windows.window(id));
				Window::outer_rect(cx, id, &mut outer_rect);
				set_outer(cx.ui.windows.window_mut(id), outer_rect);
			}
		}
		let w = cx.ui.windows.window_mut(id);
		if w.style & Window::CHILD != 0 {
			let (ol, ot) = (w.left, w.top);
			w.area_left = (w.area_left as u32 - ol as u32) as i32;
			w.area_right = (w.area_right as u32 - ol as u32) as i32;
			w.area_top = (w.area_top as u32 - ot as u32) as i32;
			w.area_bottom = (w.area_bottom as u32 - ot as u32) as i32;
		}
		w.initial_area = area(w);
		Window::set_title(cx, id, title);
		dispatch::set_rects(cx, id);
		if let Some(refreshed) = refreshed {
			let error = dispatch::attach_window(cx, refreshed, Some(id));
			if error != 0 {
				Window::reset_window(cx, id);
				return error;
			}
		}
		let w = cx.ui.windows.window_mut(id);
		let flags = w.flags;
		if flags & 0x10 != 0 {
			w.caption_hit_height = w.frame_width;
		} else if flags & Window::OVER_SIBLINGS == 0 {
			w.caption_hit_height = w.frame_top;
		}
		w.resize_hit_width = if flags & 0x400 != 0 { w.frame_top } else { 0 };
		let bar = cx.es.scroll_bar_width as u32;
		if flags & 4 != 0 {
			if flags & 0x40 != 0 {
				let inherited = dispatch::on_scroll_create(cx, id);
				cx.ui.windows.window_mut(id).scroll_h = inherited;
			}
			if cx.ui.windows.window(id).scroll_h.is_none() {
				let scroll = make_scroll_bar(cx);
				let w = cx.ui.windows.window_mut(id);
				w.scroll_h = Some(scroll);
				let span = if w.flags & 8 != 0 {
					w.area_right as u32 - w.area_left as u32 - bar
				} else {
					w.area_right as u32 - w.area_left as u32
				};
				let y = (w.area_bottom as u32 - bar) as i32;
				ScrollBar::create_child_horizontal(cx, scroll, 0, y, span as i32, Some(id), -2);
				let scroll_h = cx.ui.windows.window(id).scroll_h;
				dispatch::show(cx, scroll_h.expect("the bar just made"), 0);
			}
		}
		if cx.ui.windows.window(id).flags & 8 != 0 {
			if cx.ui.windows.window(id).flags & 0x40 != 0 {
				let inherited = dispatch::on_scroll_create(cx, id);
				cx.ui.windows.window_mut(id).scroll_v = inherited;
			}
			if cx.ui.windows.window(id).scroll_v.is_none() {
				let scroll = make_scroll_bar(cx);
				let w = cx.ui.windows.window_mut(id);
				w.scroll_v = Some(scroll);
				let span = if w.flags & 4 != 0 {
					w.area_bottom as u32 - w.area_top as u32 - bar
				} else {
					w.area_bottom as u32 - w.area_top as u32
				};
				let x = (w.area_right as u32 - bar) as i32;
				ScrollBar::create_child_vertical(cx, scroll, x, 0, span as i32, Some(id), -1);
				let scroll_v = cx.ui.windows.window(id).scroll_v;
				dispatch::show(cx, scroll_v.expect("the bar just made"), 0);
			}
		}
		Window::clear_caption_buttons(cx, id);
		cx.ui.window_system.event_window = Some(id);
		if cx.ui.windows.window(id).flags & 0x100000 != 0 {
			Window::register_control(cx, id, parent);
		}
		cx.ui.windows.window_mut(id).style |= Window::MADE;
		0
	}
}

impl GraphicWindow {
	/// A form made (`Window::create_base`'s arguments): its frame sprites
	/// from the defaults (flags 0x30000000), its background surface
	/// (0x40000000), the window, then its surface at its client size (with
	/// its scroll bars' room, or its outer size less its frame for flag
	/// 0x800), of 16 bits for flag 0x80000000, in the windows' palette
	/// (`GraphicWindow::make_surface`).
	#[expect(clippy::too_many_arguments)]
	pub fn init(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
		title: Option<&[u8]>,
		flags: u32,
		parent: Option<WindowId>,
		refreshed: Option<WindowId>,
		frame: Option<&WindowFrameMetrics>,
	) -> u32 {
		GraphicWindow::close(cx, id);
		if flags & 0x30000000 != 0 {
			// The defaults' order: the title's corners and edge, the
			// bottom's, the sides', the top's.
			const FROM: [usize; 11] = [0, 1, 2, 3, 6, 7, 5, 4, 9, 8, 10];
			let defaults = cx.ui.window_frame_defaults;
			let form = cx.ui.windows.part_mut::<GraphicWindow>(id);
			for (sprite, &from) in form.frame_sprites.iter_mut().zip(&FROM) {
				*sprite = defaults[from];
			}
		}
		if flags & 0x40000000 != 0 {
			let background = make_engine_surface(cx);
			cx.ui
				.windows
				.part_mut::<GraphicWindow>(id)
				.background_surface = Some(background);
		}
		let error = Window::create_base(
			cx, id, x, y, width, height, title, flags, parent, refreshed, frame,
		);
		if error != 0 {
			return error;
		}
		GraphicWindow::compute_min_size(cx, id);
		GraphicWindow::make_surface(cx, id, width, height, flags)
	}

	/// GraphicWindow::init's last part: the form's surface made at its client size
	/// for an outer size of `width` by `height`, in the windows' palette.
	pub fn make_surface(
		cx: &mut UiCx<'_>,
		id: WindowId,
		width: i32,
		height: i32,
		flags: u32,
	) -> u32 {
		let (mut ws, mut hs) = (width, height);
		if flags & 0x800 == 0 {
			Window::inner_size(cx, id, &mut ws, &mut hs);
		} else {
			let bar = cx.es.scroll_bar_width as u32;
			let window = cx.ui.windows.window(id);
			if window.flags & 8 != 0 {
				ws = (ws as u32 + bar) as i32;
			}
			if window.flags & 4 != 0 {
				hs = (hs as u32 + bar) as i32;
			}
		}
		let error = cx.engine(|calls, ui| {
			let surface = &mut ui.windows.part_mut::<GraphicWindow>(id).surface;
			surface.init(calls, ws as u32, hs as u32, flags >> 28 & 8, 1, 0)
		});
		if error != 0 {
			return error;
		}
		let palette = cx.ui.window_palette;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.sync_to_palette(cx.es, palette);
		0
	}
}
