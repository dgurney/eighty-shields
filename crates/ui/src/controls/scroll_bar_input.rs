//! The scroll bar's making, drawing and input: its constructor, reset and
//! creation with its arrow buttons (unless its style has bit 1), its thumb's
//! place, its draw, the pointer's presses, drags and repeats, its keys and
//! its arrows' steps.
//!
//! Its size comes from its jgl surface (+0x278), whose slots 0xd8 and 0xdc
//! give its width and height (0 without one); a bar wider than high runs
//! across. The originals ask the surface again each time they need a size,
//! and this code asks as often.
//!
//! The parent is told of a change through its slot 0xe4 (a step, a key, the
//! end of a drag) or 0xe8 (during a drag or a repeat), with the bar's id and
//! its value (the position, or the reverse for bounds given descending), and
//! the bar's callbacks (+0x13b8, +0x13bc) the same; its event hooks 28 and
//! 29 through their slot 0x1c.

use civ3_base::x86::{checked_div, divide_error};
use civ3_core::timer;
use civ3_engine::audio::SoundProxy;
use civ3_engine::feedback::{feedback_on, feedback_play, feedback_stop};
use civ3_engine::pcx::{SurfaceClass, SurfaceOwner};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_jgl::graphsy::Graphsy;

use crate::controls::{Button, Control};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
use crate::engine::window::window_capture::engine_primary_mouse_down;
use crate::engine::window::window_helpers::{surface_bounds, surface_height, surface_width};
use crate::scroll_bar::ScrollBar;
use crate::state::UiCx;

civ3_base::string!(STR_MOUSESCROLL = b"mousescroll");

/// The jgl surface's width, 0 without one.
fn width_of(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	surface_width(cx, SurfaceAt::Form(id)) as i32
}

/// The jgl surface's height, 0 without one.
fn height_of(cx: &mut UiCx<'_>, id: WindowId) -> i32 {
	surface_height(cx, SurfaceAt::Form(id)) as i32
}

/// Its window's parent, a form, as a window.
fn parent_of(cx: &UiCx<'_>, id: WindowId) -> Option<WindowId> {
	cx.ui.windows.window(id).parent
}

/// The scroll bar's defaults, which its constructor and its reset set.
fn set_defaults(cx: &mut UiCx<'_>, id: WindowId) {
	let image = cx.ui.scroll_bar_image_defaults.clone();
	let live = cx.ui.scroll_bar_live_defaults.clone();
	let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
	bar.background = live.background;
	bar.border = image.border;
	bar.reversed = 0;
	bar.minimum = live.minimum;
	bar.maximum = image.maximum;
	bar.position = live.minimum;
	bar.drag = -1;
	bar.repeating = 0;
	bar.arrow_repeat_interval = image.arrow_repeat_interval;
	bar.arrow_repeats_per_second = image.arrow_repeats_per_second;
	bar.page = image.page;
	bar.repeat_direction = 0;
	bar.thumb = UiRect::default();
	bar.initial_delay = image.initial_delay;
	bar.repeat_delay = image.repeat_delay;
	bar.settings = image.settings;
	for k in 0..3 {
		bar.colors[2 + k] = live.arrows[k];
		bar.colors[5 + k] = live.arrows[3 + k];
		bar.colors[8 + k] = live.arrows[6 + k];
		bar.colors[11 + k] = live.arrows[9 + k];
	}
	bar.colors[0] = live.thumb;
	bar.colors[1] = live.track;
	bar.on_change = None;
	bar.on_drag = None;
}

/// The value the parent is told: the position, or its reverse.
fn value(bar: &ScrollBar) -> u32 {
	if bar.reversed == 0 {
		return bar.position as u32;
	}
	bar.minimum as u32 - bar.position as u32 + bar.maximum as u32
}

/// The parent and the callback told of the value (slot 0xe4 with the change
/// callback and hook 28, or 0xe8 with the drag callback and hook 29). A bar
/// is told of input only once it is made in its parent, which it needs.
fn tell(cx: &mut UiCx<'_>, id: WindowId, dragging: bool) {
	let Some(parent) = parent_of(cx, id) else {
		return;
	};
	let bar = cx.ui.windows.part::<ScrollBar>(id);
	let (bar_id, v) = (bar.id, value(bar));
	if dragging {
		dispatch::scroll_moved(cx, parent, bar_id, v as i32);
	} else {
		dispatch::scroll_tracked(cx, parent, bar_id, v as i32);
	}
	let bar = cx.ui.windows.part::<ScrollBar>(id);
	if let Some(callback) = if dragging { bar.on_drag } else { bar.on_change } {
		match callback {}
	}
	let Some(parent) = parent_of(cx, id) else {
		return;
	};
	let hook = cx.ui.windows.window(parent).event_hooks[if dragging { 29 } else { 28 }];
	if let Some(hook) = hook {
		SoundProxy::play(cx.es, hook);
	}
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::refresh(cx, id);
}

/// The settings, delay and pictures that an arrow button takes from the
/// bar, then the arrow closed.
fn set_arrow(cx: &mut UiCx<'_>, id: WindowId, arrow: WindowId, first_image: usize) {
	let bar = cx.ui.windows.part::<ScrollBar>(id);
	let images = [
		bar.colors[first_image],
		bar.colors[first_image + 1],
		bar.colors[first_image + 2],
	];
	let (repeat_delay, settings) = (bar.repeat_delay, bar.settings);
	cx.ui.windows.part_mut::<Button>(arrow).images = images;
	let control = cx.ui.windows.part_mut::<Control>(arrow);
	control.setting_5fc = repeat_delay;
	control.setting_608 = settings[1] as i32;
	control.setting_600 = settings[2] as i32;
	control.setting_604 = settings[3] as i32;
	control.min_press = 0;
	control.repeat_delay = 50;
	dispatch::close(cx, arrow);
}

impl ScrollBar {
	/// The constructor: its form, its vtables, its two arrows, then its
	/// defaults.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		ScrollBar::set_vtables(cx, id);
		let (first, last) = {
			let bar = cx.ui.windows.part::<ScrollBar>(id);
			(bar.first.id, bar.last.id)
		};
		Button::construct(cx, first);
		Button::construct(cx, last);
		set_defaults(cx, id);
		cx.ui.windows.part_mut::<ScrollBar>(id).pointer_entered = 0;
	}

	/// Its class's vtables, which its constructor and destructor write.
	fn set_vtables(cx: &mut UiCx<'_>, id: WindowId) {
		cx.ui.windows.window_mut(id).vtable = civ3_base::vtable!(SCROLL_BAR_VTABLE);
		cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
			vtable: civ3_base::vtable!(SCROLL_BAR_PART_VTABLE),
			owner_window: Some(id),
		};
	}

	/// The reset: the defaults, its arrows' resets (their slot 0x170) and
	/// the form's.
	pub fn reset_bar(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		set_defaults(cx, id);
		let (first, last) = {
			let bar = cx.ui.windows.part::<ScrollBar>(id);
			(bar.first.id, bar.last.id)
		};
		dispatch::reset(cx, first);
		dispatch::reset(cx, last);
		Form::reset_form(cx, id)
	}

	/// The destructor: its vtables, its reset, its two arrows' destructors,
	/// the last's first, and its form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		ScrollBar::set_vtables(cx, id);
		ScrollBar::reset_bar(cx, id);
		let (first, last) = {
			let bar = cx.ui.windows.part::<ScrollBar>(id);
			(bar.first.id, bar.last.id)
		};
		Button::destruct(cx, last);
		Button::destruct(cx, first);
		Form::destruct(cx, id);
	}

	/// The bar's window in `parent`, of `flags`' bits added to its
	/// background's (1 makes it a child window, 2 leaves out its arrows),
	/// running across if wider than high; its arrows (ids 1 and 2) at its
	/// ends. 3 without a parent or a size, or the error of a window or
	/// button that is not made.
	#[allow(clippy::too_many_arguments)]
	pub fn create(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		width: i32,
		height: i32,
		parent: Option<WindowId>,
		bar_id: i32,
		flags: u32,
	) -> u32 {
		if parent.is_none() || width == 0 || height == 0 {
			return 3;
		}
		ScrollBar::reset_bar(cx, id);
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		bar.background |= flags;
		bar.id = bar_id;
		bar.minimum = 0;
		let across = width > height;
		ScrollBar::set_button_size(cx, id, if across { height } else { width });
		let (first_images, last_images) = if across { (2, 8) } else { (5, 11) };
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		bar.maximum = if across { width } else { height } - 2 * if across { height } else { width };
		let mut style = if bar.background & 1 != 0 { 0x80000 } else { 0 };
		style |= if cx.ui.scroll_bar_child != 0 {
			0x9020
		} else {
			0x1020
		};
		let error = Form::create(cx, id, x, y, width, height, None, style, parent, None, None);
		if error != 0 {
			return error;
		}
		let bar = cx.ui.windows.part::<ScrollBar>(id);
		let (first, last) = (bar.first.id, bar.last.id);
		if bar.background & 2 == 0 {
			let inset = bar.border != -1;
			let bs = bar.button_size;
			let side = if inset { bs - 2 } else { bs };
			let at = i32::from(inset);
			let error = Button::create_button(cx, first, None, 1, at, at, side, side, Some(id), 0);
			if error != 0 {
				return error as u32;
			}
			set_arrow(cx, id, first, first_images);
			let button_size = cx.ui.windows.part::<ScrollBar>(id).button_size;
			let (lx, ly) = if !inset {
				let ly = if across {
					0
				} else {
					height_of(cx, id) - button_size
				};
				let lx = if across {
					width_of(cx, id) - button_size
				} else {
					0
				};
				(lx, ly)
			} else {
				let ly = if across {
					1
				} else {
					height_of(cx, id) - button_size + 1
				};
				let lx = if across {
					width_of(cx, id) - button_size + 1
				} else {
					1
				};
				(lx, ly)
			};
			let button_size = cx.ui.windows.part::<ScrollBar>(id).button_size;
			let lside = if inset { button_size - 2 } else { button_size };
			let error = Button::create_button(cx, last, None, 2, lx, ly, lside, lside, Some(id), 0);
			if error != 0 {
				return error as u32;
			}
			set_arrow(cx, id, last, last_images);
		}
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		bar.drag = -1;
		bar.position = bar.minimum;
		let bare = bar.background & 2 != 0;
		dispatch::open(cx, id, 0);
		if !bare {
			dispatch::open(cx, first, 0);
			dispatch::open(cx, last, 0);
		}
		cx.ui.scroll_bar_child = 0;
		0
	}

	/// A bar of the system's thickness, up and down.
	pub fn create_vertical(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		height: i32,
		parent: Option<WindowId>,
		bar_id: i32,
	) -> u32 {
		if parent.is_none() || height == 0 {
			return 3;
		}
		let width = cx.es.scroll_bar_width;
		ScrollBar::create(cx, id, x, y, width, height, parent, bar_id, 0)
	}

	/// A bar of the system's thickness, across.
	pub fn create_horizontal(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		width: i32,
		parent: Option<WindowId>,
		bar_id: i32,
	) -> u32 {
		if parent.is_none() || width == 0 {
			return 3;
		}
		let height = cx.es.scroll_bar_width;
		ScrollBar::create(cx, id, x, y, width, height, parent, bar_id, 0)
	}

	/// The same as a child window (the windows' scroll bars).
	pub fn create_child_vertical(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		height: i32,
		parent: Option<WindowId>,
		control: i32,
	) -> u32 {
		cx.ui.scroll_bar_child = 1;
		ScrollBar::create_vertical(cx, id, x, y, height, parent, control)
	}

	pub fn create_child_horizontal(
		cx: &mut UiCx<'_>,
		id: WindowId,
		x: i32,
		y: i32,
		width: i32,
		parent: Option<WindowId>,
		control: i32,
	) -> u32 {
		cx.ui.scroll_bar_child = 1;
		ScrollBar::create_horizontal(cx, id, x, y, width, parent, control)
	}

	/// The thumb's rectangle, also kept as the bar's: at its position along
	/// the track, or during a drag (`drag` the pointer's place), centred on
	/// the pointer within the track, the drag then over.
	pub fn thumb_rect(cx: &mut UiCx<'_>, id: WindowId, rect: &mut UiRect) -> u32 {
		let bar = cx.ui.windows.part::<ScrollBar>(id);
		let (thumb, border, bare, drag) =
			(bar.thumb, bar.border, bar.background & 2 != 0, bar.drag);
		let (position, minimum, maximum) = (bar.position, bar.minimum, bar.maximum);
		rect.left = 0;
		rect.top = 0;
		rect.right = thumb.right - thumb.left;
		rect.bottom = thumb.bottom - thumb.top;
		if border != -1 {
			rect.left += 1;
			rect.top += 1;
			rect.right += 1;
			rect.bottom += 1;
		}
		let left = rect.left;
		let w = rect.right - left;
		if drag == -1 {
			let mut offset = if bare { 0 } else { w + 1 };
			let mut track = if bare { -1 - w } else { -1 - 3 * w };
			if border != -1 {
				track -= 2;
			}
			let across = width_of(cx, id) > height_of(cx, id);
			let length = if across {
				width_of(cx, id)
			} else {
				height_of(cx, id)
			};
			if maximum != minimum {
				offset += checked_div(
					((position - minimum) as u32 * (length + track) as u32) as i32,
					maximum - minimum,
					"ScrollBar::thumb_rect",
				);
			}
			if across {
				rect.left += offset;
				rect.right += offset;
			} else {
				rect.top += offset;
				rect.bottom += offset;
			}
		} else {
			let end = left + w;
			let drag = drag + (w >> 1);
			cx.ui.windows.part_mut::<ScrollBar>(id).drag = drag;
			let across = width_of(cx, id) > height_of(cx, id);
			let inner = if bare { end } else { 2 * end };
			let lowest = if bare { 0 } else { end };
			let limit = |cx: &mut UiCx<'_>| {
				(if across {
					width_of(cx, id)
				} else {
					height_of(cx, id)
				}) - inner
			};
			let mut v = if drag < limit(cx) { drag } else { limit(cx) };
			if v < lowest {
				v = lowest;
			} else {
				v = if drag < limit(cx) { drag } else { limit(cx) };
			}
			cx.ui.windows.part_mut::<ScrollBar>(id).drag = v;
			if across {
				rect.left += v;
				rect.right += v;
			} else {
				rect.top += v;
				rect.bottom += v;
			}
			cx.ui.windows.part_mut::<ScrollBar>(id).drag = -1;
		}
		cx.ui.windows.part_mut::<ScrollBar>(id).thumb = *rect;
		0
	}

	/// `void paint()`, slot 0x58: its arrows refreshed, its frame (inset by
	/// its border), the thumb's place, its track's picture tiled, the
	/// thumb's picture centred on it and the thumb's frames.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.es.jgl.is_some() {
			Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
		}
		let (first, last) = {
			let bar = cx.ui.windows.part::<ScrollBar>(id);
			(bar.first.id, bar.last.id)
		};
		dispatch::refresh(cx, first);
		dispatch::refresh(cx, last);
		let settings = cx.ui.windows.part::<ScrollBar>(id).settings;
		Form::clear(cx, id, settings[0]);
		let surface = SurfaceAt::Form(id);
		let border = cx.ui.windows.part::<ScrollBar>(id).border;
		if border != -1 {
			let area = surface_bounds(cx, surface);
			let border = border as u32 & 0xff;
			cx.with_surface(surface, |calls, s| {
				s.draw_frame_rect(calls.es(), area.as_ref(), border, border)
			});
		}
		let mut rect = UiRect::default();
		ScrollBar::thumb_rect(cx, id, &mut rect);
		Form::fill_area(cx, id, &mut rect, settings[0]);
		let (track, picture) = {
			let bar = cx.ui.windows.part::<ScrollBar>(id);
			(bar.colors[1], bar.colors[0])
		};
		if let Some(track) = track {
			let h = height_of(cx, id);
			let w = width_of(cx, id);
			cx.engine(|calls, ui| {
				calls.with_sprite(track, |calls, sprite| {
					let s = &mut ui.windows.part_mut::<Form>(id).surface;
					s.tile_sprite(calls, Some(sprite), 0, 0, 0, 0, w as u32, h as u32);
				});
			});
		}
		if let Some(picture) = picture {
			let (pw, ph) = {
				let sprite = &cx.es.sprites[picture];
				(sprite.width, sprite.height)
			};
			let py = rect.top + (rect.bottom - ph - rect.top) / 2;
			let px = rect.left + (rect.right - pw - rect.left) / 2;
			cx.engine(|calls, ui| {
				calls.with_sprite(picture, |calls, sprite| {
					let s = &ui.windows.part::<Form>(id).surface;
					sprite.draw(calls, Some(s), px as u32, py as u32, None);
				});
			});
		}
		for _ in 0..settings[1] as i32 {
			cx.with_surface(surface, |calls, s| {
				s.draw_frame_rect(calls.es(), Some(&rect), settings[2], settings[3])
			});
			rect.left += 1;
			rect.top += 1;
			rect.right -= 1;
			rect.bottom -= 1;
		}
	}

	/// The resize to `width` and `height`: the arrows' size, the last arrow
	/// resized (its slot 0xc) and moved to the far end.
	pub fn resize_bar(cx: &mut UiCx<'_>, id: WindowId, width: i32, height: i32) -> u32 {
		cx.ui.windows.part_mut::<ScrollBar>(id).button_size =
			if width > height { height } else { width };
		ScrollBar::reset_thumb(cx, id);
		let bar = cx.ui.windows.part::<ScrollBar>(id);
		let last = bar.last.id;
		let inset = bar.border != -1;
		let side = if inset {
			bar.button_size - 2
		} else {
			bar.button_size
		};
		dispatch::resize(cx, last, side, side, 0, 0);
		let button_size = cx.ui.windows.part::<ScrollBar>(id).button_size;
		let k = i32::from(inset);
		let y = if width > height {
			k
		} else {
			height - button_size + k
		};
		let x = if width > height {
			width - button_size + k
		} else {
			k
		};
		Window::r#move(cx, last, x as u32, y as u32)
	}

	/// The pointer moved while it holds the press: the thumb dragged to it,
	/// or the page's repeat (once its first delay has passed) while the
	/// pointer is past the thumb; the parent told of a change.
	pub fn r#move(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if cx.ui.windows.part::<ScrollBar>(id).pointer_entered == 0 {
			cx.ui.windows.part_mut::<ScrollBar>(id).pointer_entered = 1;
			if feedback_on(cx.es) != 0 {
				feedback_play(civ3_base::literals::source::STR_MOUSEOVERLEFT.value);
			}
		}
		let state = &cx.ui.ui_defaults;
		let holder = state.hovered_window.or(state.secondary_hovered_window);
		if holder != Some(id) || state.left_pressed == 0 {
			return;
		}
		cx.ui.scroll_bar_keyed = 0;
		let before = cx.ui.windows.part::<ScrollBar>(id).position;
		// The pointer's place, in the argument slots, which the drag changes
		// and the mouse's position fills.
		let (mut px, mut py) = (x, y);
		let bar = cx.ui.windows.part::<ScrollBar>(id);
		let (thumb, border, repeat_direction) = (bar.thumb, bar.border, bar.repeat_direction);
		let (since, interval) = (bar.repeating as u32, bar.arrow_repeat_interval);
		if repeat_direction == 0 {
			let w = thumb.right - thumb.left;
			let mut track = -3 * w;
			if border != -1 {
				track -= 2;
			}
			let width = width_of(cx, id);
			let across = width > height_of(cx, id);
			track += if across {
				width_of(cx, id)
			} else {
				height_of(cx, id)
			};
			let place = if across { &mut px } else { &mut py };
			let mut p = *place - w;
			if border != -1 {
				p -= 1;
			}
			*place = p;
			let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
			let (low, high) = (bar.minimum, bar.maximum);
			bar.position = checked_div(
				((p - (w >> 1)) as u32 * (high - low) as u32) as i32,
				track,
				"ScrollBar::move",
			) + low;
			bar.drag = p;
			let pos = bar.position;
			let capped = if high < pos { high } else { pos };
			bar.position = if low > capped { low } else { capped };
		} else {
			let elapsed = timer::milliseconds() - since;
			if since != 0 && (elapsed as i32) < 2 * interval as i32 {
				if engine_primary_mouse_down(cx) != 0 {
					Window::from_pointer(cx, id, &mut px, &mut py);
				}
				return;
			}
			if since == 0 {
				cx.ui.windows.part_mut::<ScrollBar>(id).repeating = timer::milliseconds() as i32;
			}
			let width = width_of(cx, id);
			let across = width > height_of(cx, id);
			let p = if across { px } else { py };
			let (far, near) = if across {
				(thumb.right, thumb.left)
			} else {
				(thumb.bottom, thumb.top)
			};
			let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
			if p > far && bar.repeat_direction > 0 {
				bar.position += bar.page;
				if bar.position > bar.maximum {
					bar.position = bar.maximum;
				}
			} else if p < near && bar.repeat_direction < 0 {
				bar.position -= bar.page;
				if bar.position < bar.minimum {
					bar.position = bar.minimum;
				}
			}
			Window::from_pointer(cx, id, &mut px, &mut py);
			engine_primary_mouse_down(cx);
		}
		cx.ui.ui_defaults.handling = parent_of(cx, id);
		if before != cx.ui.windows.part::<ScrollBar>(id).position {
			tell(cx, id, true);
		}
		refresh(cx, id);
	}

	/// The pointer has left it.
	pub fn leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		cx.ui.windows.part_mut::<ScrollBar>(id).pointer_entered = 0;
	}

	/// The press: on the track before or after the thumb, a page's repeat
	/// that way (the move's handler, slot 0x6c, at once); on the thumb, a
	/// drag. The sound, and the input held.
	pub fn press(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		let width = width_of(cx, id);
		let across = width > height_of(cx, id);
		let p = if across { x } else { y };
		let thumb = cx.ui.windows.part::<ScrollBar>(id).thumb;
		let (near, far) = if across {
			(thumb.left, thumb.right)
		} else {
			(thumb.top, thumb.bottom)
		};
		if p < near || p > far {
			let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
			bar.repeat_direction = if p < near { -1 } else { 1 };
			bar.repeating = 0;
			dispatch::mouse_move(cx, id, x as u32, y as u32);
		} else {
			cx.ui.windows.part_mut::<ScrollBar>(id).repeat_direction = 0;
		}
		if feedback_on(cx.es) != 0 {
			feedback_play(STR_MOUSESCROLL.value);
		}
		let state = &mut cx.ui.ui_defaults;
		if state.input_holder.is_none() {
			state.input_holder = Some(id);
			state.secondary_input_holder = None;
		}
	}

	/// The release: refreshed, the sound stopped and the input let go.
	pub fn release_drag(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		refresh(cx, id);
		if feedback_on(cx.es) != 0 {
			feedback_stop(STR_MOUSESCROLL.value);
		}
		if cx.ui.ui_defaults.input_holder == Some(id) {
			cx.ui.ui_defaults.input_holder = None;
			dispatch::released(cx, id);
		}
		if cx.ui.ui_defaults.secondary_input_holder == Some(id) {
			cx.ui.ui_defaults.secondary_input_holder = None;
		}
	}

	/// The end of a drag or a repeat: the parent told of the value.
	pub fn drop(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		cx.ui.scroll_bar_keyed = 0;
		cx.ui.ui_defaults.handling = parent_of(cx, id);
		tell(cx, id, false);
		cx.ui.windows.part_mut::<ScrollBar>(id).drag = -1;
		refresh(cx, id);
	}

	/// A key (unused, key): Home and End to the ends, and up and down Page
	/// Up and Page Down by a page; 1 if it moved, 0 for another key or an
	/// end already.
	pub fn on_key(cx: &mut UiCx<'_>, id: WindowId, character: u32, key: u32) -> u32 {
		const PAGE_UP: u32 = 0x21;
		const PAGE_DOWN: u32 = 0x22;
		const END: u32 = 0x23;
		const HOME: u32 = 0x24;
		cx.ui.scroll_bar_keyed = 1;
		let width = width_of(cx, id);
		let across = width > height_of(cx, id);
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		if key == END {
			bar.position = bar.maximum;
		} else if key == HOME {
			bar.position = bar.minimum;
		} else if !across && key == PAGE_UP {
			if bar.position == bar.minimum {
				return 0;
			}
			bar.position -= bar.page;
			if bar.position < bar.minimum {
				bar.position = bar.minimum;
			}
		} else if !across && key == PAGE_DOWN {
			if bar.position == bar.maximum {
				return 0;
			}
			bar.position += bar.page;
			if bar.position > bar.maximum {
				bar.position = bar.maximum;
			}
		} else {
			return 0;
		}
		cx.ui.ui_defaults.handling = parent_of(cx, id);
		tell(cx, id, false);
		cx.ui.windows.part_mut::<ScrollBar>(id).drag = -1;
		refresh(cx, id);
		1
	}

	/// An arrow held (1 back, 2 on): a step at the arrows' rate (a step at
	/// most each `arrow_repeat_interval` ms after the first, and
	/// `arrow_repeats_per_second` steps a second, the thread sleeping the
	/// rest), the parent told during it.
	pub fn arrow_repeat(cx: &mut UiCx<'_>, id: WindowId, arrow: u32) -> u32 {
		let start = timer::milliseconds();
		let bar = cx.ui.windows.part::<ScrollBar>(id);
		let since = bar.repeating as u32;
		if since != 0 {
			let elapsed = timer::milliseconds() - since;
			if (elapsed as i32) < bar.arrow_repeat_interval as i32 {
				return 1;
			}
		} else {
			cx.ui.windows.part_mut::<ScrollBar>(id).repeating = timer::milliseconds() as i32;
		}
		cx.ui.scroll_bar_keyed = 0;
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		let before = bar.position;
		if arrow == 1 && bar.position > bar.minimum {
			bar.position = before - 1;
		} else if arrow == 2 && bar.position < bar.maximum {
			bar.position = before + 1;
		}
		cx.ui.ui_defaults.handling = parent_of(cx, id);
		if before != cx.ui.windows.part::<ScrollBar>(id).position {
			tell(cx, id, true);
		}
		cx.ui.windows.part_mut::<ScrollBar>(id).drag = -1;
		refresh(cx, id);
		let elapsed = timer::milliseconds() - start;
		let rate = cx.ui.windows.part::<ScrollBar>(id).arrow_repeats_per_second;
		if rate == 0 {
			divide_error("ScrollBar::arrow_repeat");
		}
		let wait = 1000 / rate;
		if elapsed < wait {
			timer::sleep(wait - elapsed);
		}
		1
	}

	/// An arrow clicked (1 back, 2 on): a step, the parent told.
	pub fn arrow_click(cx: &mut UiCx<'_>, id: WindowId, arrow: u32) {
		cx.ui.windows.part_mut::<ScrollBar>(id).repeating = 0;
		cx.ui.ui_defaults.handling = parent_of(cx, id);
		cx.ui.scroll_bar_keyed = 0;
		let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
		if arrow == 1 && bar.position > bar.minimum {
			bar.position -= 1;
		} else if arrow == 2 && bar.position < bar.maximum {
			bar.position += 1;
		}
		tell(cx, id, false);
		cx.ui.windows.part_mut::<ScrollBar>(id).drag = -1;
		refresh(cx, id);
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::state::InterfaceState;
	use civ3_engine::state::EngineState;
	use civ3_game::state::GameState;

	/// A bar in zero-filled storage, never made, so without a jgl surface:
	/// its sizes are 0, so it runs up and down.
	fn with_bar(f: impl FnOnce(&mut UiCx<'_>, WindowId)) {
		let mut es = Box::new(EngineState::new());
		let mut gs = GameState::new(&mut es);
		let mut ui = Box::new(InterfaceState::new(&mut es));
		let id = ui.windows.make::<ScrollBar>(&mut es).id;
		let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
		f(&mut cx, id);
	}

	#[test]
	fn the_value_is_the_position_or_its_reverse() {
		with_bar(|cx, id| {
			let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
			(bar.minimum, bar.maximum, bar.position) = (2, 10, 9);
			assert_eq!(value(bar), 9);
			bar.reversed = 1;
			assert_eq!(value(bar), 3);
		});
	}

	#[test]
	fn thumb_at_the_position() {
		with_bar(|cx, id| {
			let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
			bar.thumb = UiRect {
				left: 0,
				top: 0,
				right: 16,
				bottom: 16,
			};
			(bar.border, bar.drag, bar.minimum, bar.maximum, bar.position) = (-1, -1, 0, 100, 50);
			let mut rect = UiRect::default();
			ScrollBar::thumb_rect(cx, id, &mut rect);
			// Past the first arrow (17), plus 50 * (0 - 49) / 100, which
			// truncates towards zero: -24.
			let expected = UiRect {
				left: 0,
				top: -7,
				right: 16,
				bottom: 9,
			};
			assert_eq!(rect, expected);
			assert_eq!(cx.ui.windows.part::<ScrollBar>(id).thumb, expected);
		});
	}

	#[test]
	fn thumb_of_a_drag() {
		with_bar(|cx, id| {
			let bar = cx.ui.windows.part_mut::<ScrollBar>(id);
			bar.thumb = UiRect {
				left: 1,
				top: 1,
				right: 15,
				bottom: 15,
			};
			(bar.border, bar.drag) = (7, 30);
			let mut rect = UiRect::default();
			ScrollBar::thumb_rect(cx, id, &mut rect);
			// Inset to (1, 1, 15, 15); the track's end of 0 - 2 * 15 keeps
			// the drag at the first arrow's end, 15.
			assert_eq!(
				rect,
				UiRect {
					left: 1,
					top: 16,
					right: 15,
					bottom: 30
				}
			);
			assert_eq!(cx.ui.windows.part::<ScrollBar>(id).drag, -1);
		});
	}
}
