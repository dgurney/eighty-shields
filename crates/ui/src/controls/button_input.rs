//! The control's construction, reset and destruction, its text styles, its
//! presses, releases, clicks and hover, its timers' events (the tooltip's
//! delay and a held press's repeats) and the button's paint.

use crate::engine::auto_sound::event;
use civ3_base::literals::source::STR_ELLIPSIS;
use civ3_engine::audio::SoundProxy;
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Buffer, BufferClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::timer::{EngineTimer, TimerMethod, Word};
use civ3_engine::ui::map::regions::rect_contains;
use civ3_jgl::graphsy::JglSystem;

use crate::controls::window::window_hide;
use crate::controls::{BaseButton, FlatButton};
use crate::dispatch;
use crate::engine::form::{GraphicWindow, SurfaceAt, Window};
use crate::engine::text::text_alignment::SurfaceTextAlignment;
use crate::engine::text::text_flow::SurfaceTextFlow;
use crate::engine::text::text_markup::SurfaceTextMarkup;
use crate::engine::window::event_sink::{TimerAt, reset_timer};
use crate::engine::window::frame_draw::SurfaceSpriteFrame;
use crate::engine::window::window_capture::engine_primary_mouse_down;
use crate::engine::window::window_helpers::{
	jgl_surface_of, reset_clip, surface_bounds, surface_height, surface_width,
};
use crate::engine::window::window_tooltip::tooltip_hide;
use crate::state::UiCx;

/// The control's offsets of its two timers in the window, by which the
/// event sink finds them (`TimerAt::Window`).
impl BaseButton {
	pub const HOVER_TIMER_AT: u32 = 0x57c;
	pub const REPEAT_TIMER_AT: u32 = 0x5b4;
}

/// The window the pointer is over: the hovered one, or the other.
fn pointer_window(cx: &UiCx<'_>) -> Option<WindowId> {
	let state = &cx.ui.window_system;
	state.internal_capture.or(state.nc_internal_capture)
}

/// The control's parent, which the original reads without checking where
/// it tells it of its input: a control takes input only while it is in its
/// parent.
fn parent_of(cx: &UiCx<'_>, id: WindowId) -> Option<WindowId> {
	cx.ui.windows.window(id).parent
}

#[track_caller]
fn input_parent(cx: &UiCx<'_>, id: WindowId) -> WindowId {
	parent_of(cx, id).expect("a control that takes input is in a parent")
}

/// The parent's sound of the event `kind`, played.
fn tell_hook(cx: &mut UiCx<'_>, id: WindowId, kind: usize) {
	let parent = input_parent(cx, id);
	if let Some(hook) = cx.ui.windows.window(parent).event_hooks[kind] {
		SoundProxy::play(cx.es, hook);
	}
}

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::redraw(cx, id);
}

/// The control's own area, from its surface's corner: its jgl surface's
/// bounds made relative (all zero without one).
fn own_area(cx: &mut UiCx<'_>, id: WindowId) -> UiRect {
	let mut rect = surface_bounds(cx, SurfaceAt::Form(id)).unwrap_or_default();
	let (left, top) = (rect.left, rect.top);
	rect.left = 0;
	rect.top = 0;
	rect.right -= left;
	rect.bottom -= top;
	rect
}

/// The hover ended: its tooltip's timer stopped and the tip hidden, the
/// parent told and the control redrawn.
fn leave(cx: &mut UiCx<'_>, id: WindowId) {
	stop_timer(cx, id, BaseButton::HOVER_TIMER_AT);
	if cx.ui.windows.part::<BaseButton>(id).tooltip.is_some() {
		tooltip_hide(cx);
	}
	let control = cx.ui.windows.part_mut::<BaseButton>(id);
	control.hovered = 0;
	if let Some(parent) = parent_of(cx, id) {
		dispatch::on_button_passover(cx, parent);
	}
	refresh(cx, id);
}

/// The input let go where the control holds it (told with its slot 0x10).
fn release_input(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.ui.window_system.mouse_capture == Some(id) {
		cx.ui.window_system.mouse_capture = None;
		dispatch::on_lose_mouse_capture(cx, id);
	}
	if cx.ui.window_system.nc_mouse_capture == Some(id) {
		cx.ui.window_system.nc_mouse_capture = None;
	}
}

/// The control's timer at `at`: its hover timer's offset or its repeat
/// timer's.
fn timer_at(control: &mut BaseButton, at: u32) -> &mut EngineTimer {
	if at == BaseButton::HOVER_TIMER_AT {
		&mut control.hover_timer
	} else {
		&mut control.repeat_timer
	}
}

/// The control's timer at `at` stopped.
fn stop_timer(cx: &mut UiCx<'_>, id: WindowId, at: u32) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
		timer_at(ui.windows.part_mut::<BaseButton>(id), at).stop(graphics, calls);
	});
}

/// The repeat timer set to `event` after `delay`, on the window's messages
/// or periodic.
fn start_repeat(cx: &mut UiCx<'_>, id: WindowId, event: u32, delay: i32, window: bool) {
	let at = TimerAt::Window(id, BaseButton::REPEAT_TIMER_AT);
	let tick = at.tick_object(cx);
	reset_timer(cx, at);
	let timer = &mut cx.ui.windows.part_mut::<BaseButton>(id).repeat_timer;
	timer.configure_method_fields(
		Some(TimerMethod::ButtonTimerCallbackDaemon),
		Word::Integer(event),
		Word::Window(id),
		delay as u32,
		5,
	);
	if window {
		timer.start_window(tick);
	} else {
		timer.start_periodic(tick);
	}
}

/// The vtables of the window's class: its own and its surface's.
pub(crate) fn set_class(
	cx: &mut UiCx<'_>,
	id: WindowId,
	window: civ3_base::Vtable,
	surface: civ3_base::Vtable,
) {
	cx.ui.windows.window_mut(id).vtable = window;
	cx.ui
		.windows
		.part_mut::<GraphicWindow>(id)
		.surface
		.buffer_vtable = BufferClass {
		vtable: surface,
		owner_window: Some(id),
	};
}

/// Its fields from the control settings, as its constructor and reset set
/// them.
fn settings(cx: &mut UiCx<'_>, id: WindowId) {
	let defaults = cx.ui.control_setting_defaults.clone();
	let settings = cx.ui.control_settings.clone();
	let control = cx.ui.windows.part_mut::<BaseButton>(id);
	control.border_color = defaults.border_color;
	control.back_color = settings.back_color;
	control.upper_bevel_color = settings.upper_bevel_color;
	control.lower_bevel_color = settings.lower_bevel_color;
	control.bevel_thickness = settings.bevel_thickness;
	control.focus_box_color = defaults.focus_box_color;
	control.pressed_at = 0;
	control.min_press = settings.min_press;
}

impl BaseButton {
	/// The constructor (0x0060ad90): its form, its two timers, then its
	/// fields from control_defaults and the control settings.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(BASE_BUTTON_VTABLE),
			civ3_base::vtable!(BASE_BUTTON_PART_VTABLE),
		);
		let defaults = cx.ui.control_defaults;
		let control = cx.ui.windows.part_mut::<BaseButton>(id);
		control.hover_timer = EngineTimer::new();
		control.repeat_timer = EngineTimer::new();
		control.text_offset_x = defaults[0];
		control.text_offset_y = defaults[1];
		control.reserved = 0;
		control.hovered = 0;
		control.repeat_delay = -1;
		control.repeat_interval = -1;
		control.id = 0;
		control.pressed = 0;
		control.text = None;
		control.tooltip = None;
		control.group = 0;
		control.quiet = 0;
		control.click_callback = None;
		control.press_callback = None;
		settings(cx, id);
	}

	/// The destructor: its reset, then its timers' destructors and its
	/// form's.
	pub fn destruct(cx: &mut UiCx<'_>, id: WindowId) {
		set_class(
			cx,
			id,
			civ3_base::vtable!(BASE_BUTTON_VTABLE),
			civ3_base::vtable!(BASE_BUTTON_PART_VTABLE),
		);
		BaseButton::close(cx, id);
		for at in [BaseButton::REPEAT_TIMER_AT, BaseButton::HOVER_TIMER_AT] {
			cx.engine(|calls, ui| {
				let graphics = civ3_engine::pcx::BufferOwner::es(calls).jgl;
				timer_at(ui.windows.part_mut::<BaseButton>(id), at).destruct(graphics, calls);
			});
		}
		GraphicWindow::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed where `free`.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		BaseButton::destruct(cx, id);
		if free {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface's slot 3, which reaches
	/// the control's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, free: bool) {
		BaseButton::delete_instance(cx, id, free);
	}

	/// `void reset()`, slot 0x170: its form reset, its fields back to the
	/// constructor's and its texts freed.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) {
		GraphicWindow::close(cx, id);
		let defaults = cx.ui.control_defaults;
		let control = cx.ui.windows.part_mut::<BaseButton>(id);
		control.text_offset_x = defaults[0];
		control.text_offset_y = defaults[1];
		control.reserved = 0;
		control.hovered = 0;
		control.pressed = 0;
		control.id = 0;
		control.repeat_delay = -1;
		control.repeat_interval = -1;
		control.quiet = 0;
		control.click_callback = None;
		control.press_callback = None;
		settings(cx, id);
		let control = cx.ui.windows.part_mut::<BaseButton>(id);
		control.text = None;
		control.tooltip = None;
		control.group = 0;
	}

	/// The surface's first text style (palette index or RGB colour, its
	/// shadow's and the shadow's offset), in the windows' palette; nothing
	/// without a parent.
	pub fn set_text_color(
		cx: &mut UiCx<'_>,
		id: WindowId,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) {
		BaseButton::set_text_style(cx, id, 0, colour, shadow, dx, dy);
	}

	/// Its second style, the text in braces.
	pub fn set_text_color2(
		cx: &mut UiCx<'_>,
		id: WindowId,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) {
		BaseButton::set_text_style(cx, id, 1, colour, shadow, dx, dy);
	}

	/// Its third style, the text in brackets.
	pub fn set_text_color3(
		cx: &mut UiCx<'_>,
		id: WindowId,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) {
		BaseButton::set_text_style(cx, id, 2, colour, shadow, dx, dy);
	}

	fn set_text_style(
		cx: &mut UiCx<'_>,
		id: WindowId,
		style: u32,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) {
		if parent_of(cx, id).is_none() {
			return;
		}
		let palette = cx.ui.window_palette;
		let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface;
		surface.sync_to_palette(cx.es, palette);
		let (dx, dy) = (dx as u32, dy as u32);
		match style {
			0 => surface.set_text_color(colour, shadow, dx, dy),
			1 => surface.set_text_color2(colour, shadow, dx, dy),
			_ => surface.set_text_color3(colour, shadow, dx, dy),
		}
	}

	/// The left button's press (slot 0x78): the control holds the input
	/// where nothing does and the tooltip goes; a first press marks it
	/// pressed, tells its parent and starts its repeat; a press of a pressed
	/// control (its repeat's) tells its parent of the repeat, which may ask
	/// for another.
	pub fn press(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.ui.window_system.mouse_capture.is_none() {
			cx.ui.window_system.mouse_capture = Some(id);
			cx.ui.window_system.nc_mouse_capture = None;
		}
		tooltip_hide(cx);
		if cx.ui.windows.part::<BaseButton>(id).pressed == 0 {
			cx.ui.windows.part_mut::<BaseButton>(id).pressed = 1;
			tell_hook(cx, id, event::BUTTON_DOWN);
			let parent = input_parent(cx, id);
			dispatch::on_button_down(cx, parent);
			refresh(cx, id);
			let delay = cx.ui.windows.part::<BaseButton>(id).repeat_delay;
			if delay == -1 {
				return;
			}
			start_repeat(cx, id, 1, delay, true);
			return;
		}
		cx.ui.windows.part_mut::<BaseButton>(id).pressed_at = civ3_core::timer::milliseconds();
		cx.ui.window_system.event_window = parent_of(cx, id);
		if cx.ui.windows.part::<BaseButton>(id).quiet == 0 {
			tell_hook(cx, id, event::BUTTON_PRESSED);
			let parent = input_parent(cx, id);
			let number = cx.ui.windows.part::<BaseButton>(id).id;
			let again = dispatch::on_button_pressed(cx, parent, number);
			let delay = cx.ui.windows.part::<BaseButton>(id).repeat_delay;
			if again != 0 && delay != -1 {
				start_repeat(cx, id, 1, delay, true);
			}
		}
		// Its press callback, which nothing sets.
	}

	/// The left button's release (slot 0x7c): the input let go; a pressed
	/// control's repeat stopped, the press held for its shortest time, then
	/// it unpressed and its parent told.
	pub fn button_up(cx: &mut UiCx<'_>, id: WindowId) {
		release_input(cx, id);
		if parent_of(cx, id).is_none() {
			return;
		}
		stop_timer(cx, id, BaseButton::REPEAT_TIMER_AT);
		let control = cx.ui.windows.part::<BaseButton>(id);
		let held = civ3_core::timer::milliseconds() - control.pressed_at;
		if held < control.min_press {
			civ3_core::timer::sleep(control.min_press - held);
		}
		if cx.ui.windows.part::<BaseButton>(id).pressed != 1 {
			return;
		}
		cx.ui.windows.part_mut::<BaseButton>(id).pressed = 0;
		tell_hook(cx, id, event::BUTTON_UP);
		let parent = input_parent(cx, id);
		dispatch::on_button_up(cx, parent);
		refresh(cx, id);
	}

	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70: the pointer gone
	/// from the control while it holds the press is a move.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if pointer_window(cx) == Some(id) && cx.ui.window_system.internal_capture_which == 1 {
			dispatch::on_mouse_move(cx, id, x as u32, y as u32);
		}
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c: while the control
	/// holds the pressed pointer, out of it unpresses it (its repeat
	/// stopped and its parent told), and back in presses it again.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		let (x, y) = (raw_x as i32, raw_y as i32);
		let rect = own_area(cx, id);
		if pointer_window(cx) != Some(id) || cx.ui.window_system.internal_capture_which == 0 {
			return;
		}
		let inside = rect_contains(x, y, &rect);
		let pressed = cx.ui.windows.part::<BaseButton>(id).pressed;
		if !inside && pressed == 1 {
			stop_timer(cx, id, BaseButton::REPEAT_TIMER_AT);
			cx.ui.windows.part_mut::<BaseButton>(id).pressed = 0;
			tell_hook(cx, id, event::BUTTON_UP);
			let parent = input_parent(cx, id);
			dispatch::on_button_up(cx, parent);
			refresh(cx, id);
			return;
		}
		if !inside {
			return;
		}
		if pressed != 0 {
			if engine_primary_mouse_down(cx) != 0 {
				dispatch::on_left_down(cx, id, x, y);
			}
			return;
		}
		let delay = cx.ui.windows.part::<BaseButton>(id).repeat_delay;
		if delay != -1 {
			start_repeat(cx, id, 1, delay, false);
		}
		cx.ui.windows.part_mut::<BaseButton>(id).pressed = 1;
		tell_hook(cx, id, event::BUTTON_DOWN);
		let parent = input_parent(cx, id);
		dispatch::on_button_down(cx, parent);
		refresh(cx, id);
	}

	/// `void on_right_click(uint32_t, uint32_t)`: the tooltip shown at once.
	pub fn on_right_click(cx: &mut UiCx<'_>, id: WindowId) {
		if cx.ui.windows.part::<BaseButton>(id).tooltip.is_some() {
			FlatButton::timer_callback(cx, id, 0);
		}
	}

	/// The click (slot 0x74): the input let go, the parent made the window
	/// handling the event and (unless the control is quiet) the OK or
	/// Cancel hook run for ids -1 and -2, the click's sound played and the
	/// parent's slot 0xd4 called with the id; a pressed control unpressed.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId) {
		release_input(cx, id);
		cx.ui.window_system.event_window = parent_of(cx, id);
		if cx.ui.windows.part::<BaseButton>(id).quiet == 0 {
			let number = cx.ui.windows.part::<BaseButton>(id).id;
			let hook = match number {
				-1 => cx.ui.window_system.global_ok_hook,
				-2 => cx.ui.window_system.global_cancel_hook,
				_ => None,
			};
			if let Some(hook) = hook {
				hook.call(cx);
			}
			tell_hook(cx, id, event::BUTTON_CLICKED);
			// The original checks the button's radio group here, but
			// nothing ever assigns one.
			let parent = input_parent(cx, id);
			dispatch::on_button_clicked(cx, parent, number);
		}
		// Its click callback, which nothing sets.
		if cx.ui.windows.part::<BaseButton>(id).pressed == 1 {
			cx.ui.windows.part_mut::<BaseButton>(id).pressed = 0;
			refresh(cx, id);
		}
	}

	/// `void on_dialog_focus(uint32_t)`, slot 0xf0: redrawn.
	pub fn on_dialog_focus(cx: &mut UiCx<'_>, id: WindowId) {
		dispatch::redraw(cx, id);
	}

	/// The state shown pressed (0x578), the control redrawn and its parent
	/// told, where it changes.
	pub fn set_state(cx: &mut UiCx<'_>, id: WindowId, value: i32) {
		if value == cx.ui.windows.part::<BaseButton>(id).latched {
			return;
		}
		cx.ui.windows.part_mut::<BaseButton>(id).latched = value;
		refresh(cx, id);
		if let Some(parent) = parent_of(cx, id) {
			dispatch::on_button_toggled(cx, parent);
		}
	}

	/// `uint32_t hide()`, slot 0x8: unpressed but in a group, then the
	/// window closed.
	pub fn hide(cx: &mut UiCx<'_>, id: WindowId) {
		let control = cx.ui.windows.part_mut::<BaseButton>(id);
		if control.group == 0 {
			control.pressed = 0;
		}
		window_hide(cx, id);
	}
}

/// The buttons' default first text style.
pub fn button_set_default_text_color(cx: &mut UiCx<'_>, color: i32, shadow: i32, dx: i32, dy: i32) {
	cx.ui.button_text_colors[0] = color;
	cx.ui.button_shadow_colors[0] = shadow;
	cx.ui.button_shadow_dx[0] = dx;
	cx.ui.button_shadow_dy[0] = dy;
}

/// The buttons' default fonts (the main, the hovered and the pressed):
/// nothing without a main one, whose place keeps the old one where it has
/// no jgl font.
pub fn button_set_default_fonts(
	cx: &mut UiCx<'_>,
	main: Option<civ3_engine::drawing::FontRef>,
	hover: Option<civ3_engine::drawing::FontRef>,
	pressed: Option<civ3_engine::drawing::FontRef>,
) {
	let Some(main) = main else {
		return;
	};
	if cx.es.fonts[main].jgl_font.is_some() {
		cx.ui.button_fonts[0] = Some(main);
	}
	cx.ui.button_fonts[1] = hover;
	cx.ui.button_fonts[2] = pressed;
}

/// The static initializer of an otherwise unread global.
pub fn control_static_init(cx: &mut UiCx<'_>) {
	cx.ui.control_static_word = 0;
}

/// A control's slot that takes no notice: 0.
pub fn control_ignore(_self: Word) {}

/// A button's timer's method (the event, the button).
pub fn button_timer_callback_daemon(cx: &mut UiCx<'_>, event: Word, receiver: Word) -> u32 {
	let Word::Window(id) = receiver else {
		return 0;
	};
	let Word::Integer(event) = event else {
		unreachable!("a button's timer's event is a number")
	};
	FlatButton::timer_callback(cx, id, event)
}

impl FlatButton {
	/// The text of the button, a copy of the heap (none for null).
	pub fn set_text(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) {
		let control = cx.ui.windows.part_mut::<BaseButton>(id);
		control.text = text.map(|text| civ3_base::text::cstr::view(text).to_vec());
	}

	/// `void on_mouse_move(uint32_t, uint32_t)`, slot 0x6c: a held press's
	/// move is the control's; otherwise the pointer onto the button hovers
	/// it (the system's hover hook, its sound, the parent told and its
	/// tooltip timed or shown), and off it ends its hover.
	pub fn on_mouse_move(cx: &mut UiCx<'_>, id: WindowId, raw_x: u32, raw_y: u32) {
		let (x, y) = (raw_x as i32, raw_y as i32);
		if pointer_window(cx) == Some(id) {
			BaseButton::on_mouse_move(cx, id, x as u32, y as u32);
			return;
		}
		let rect = own_area(cx, id);
		let inside = rect_contains(x, y, &rect);
		if !inside {
			if cx.ui.windows.part::<BaseButton>(id).hovered != 1 {
				return;
			}
			Window::set_cursor(cx, id, Window::ARROW_CURSOR);
			leave(cx, id);
			return;
		}
		if cx.ui.windows.part::<BaseButton>(id).hovered != 0 {
			return;
		}
		if let Some(hook) = cx.ui.window_system.global_passover_hook {
			hook.call(cx);
		}
		cx.ui.windows.part_mut::<BaseButton>(id).hovered = 1;
		tell_hook(cx, id, event::MOUSE_OVER);
		let _sound = cx.ui.windows.part::<FlatButton>(id).sound;
		if let Some(parent) = parent_of(cx, id) {
			dispatch::on_button_passover(cx, parent);
		}
		if cx.ui.windows.part::<BaseButton>(id).tooltip.is_some() {
			let delay = cx.ui.windows.part::<FlatButton>(id).tooltip_delay_ms;
			if delay != 0 {
				let at = TimerAt::Window(id, BaseButton::HOVER_TIMER_AT);
				let tick = at.tick_object(cx);
				reset_timer(cx, at);
				let timer = &mut cx.ui.windows.part_mut::<BaseButton>(id).hover_timer;
				timer.configure_method_fields(
					Some(TimerMethod::ButtonTimerCallbackDaemon),
					Word::Integer(0),
					Word::Window(id),
					delay as u32,
					5,
				);
				timer.start_window(tick);
				refresh(cx, id);
				return;
			}
			FlatButton::timer_callback(cx, id, 0);
		}
		refresh(cx, id);
	}

	/// `void on_mouse_leave(int32_t, int32_t)`, slot 0x70: a held press's
	/// leaving is a move; else the hover ends.
	pub fn on_mouse_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if pointer_window(cx) == Some(id) && cx.ui.window_system.internal_capture_which == 1 {
			dispatch::on_mouse_move(cx, id, x as u32, y as u32);
			return;
		}
		if cx.ui.windows.part::<BaseButton>(id).hovered == 1 {
			leave(cx, id);
		}
	}

	/// The button's timers' events: 0 its tooltip's delay ended (the tip
	/// shown over it, while it is shown), 1 a held press's first repeat (the
	/// repeats then every repeat_interval, or repeat_delay), 2 a repeat
	/// (the press again).
	pub fn timer_callback(cx: &mut UiCx<'_>, id: WindowId, event: u32) -> u32 {
		if event == 0 {
			stop_timer(cx, id, BaseButton::HOVER_TIMER_AT);
			if Window::shown(cx, id) == 0 {
				return 0;
			}
			let Some(tooltip) = cx.ui.windows.part::<BaseButton>(id).tooltip.clone() else {
				return 0;
			};
			let window = cx.ui.windows.window(id);
			let mut rect = UiRect {
				left: window.area_left,
				top: window.area_top,
				right: window.area_right,
				bottom: window.area_bottom,
			};
			let (mut x, mut y) = (0, 0);
			Window::to_screen(cx, id, &mut x, &mut y);
			let dx = x - rect.left;
			let dy = y - rect.top;
			rect.left += dx;
			rect.top += dy;
			rect.right += dx;
			rect.bottom += dy;
			Window::show_tip(cx, id, Some(&tooltip), Some(&rect));
			return 0;
		}
		if event == 1 {
			let control = cx.ui.windows.part::<BaseButton>(id);
			let delay = if control.repeat_interval > 0 {
				control.repeat_interval
			} else {
				control.repeat_delay
			};
			start_repeat(cx, id, 2, delay, false);
			return 0;
		}
		dispatch::on_left_down(cx, id, 0, 0)
	}
}

/// The nine pieces of a button's frame, by their index in its
/// `piece_sprites`.
mod piece {
	pub const LEFT: usize = 0;
	pub const RIGHT: usize = 1;
	pub const TOP: usize = 2;
	pub const BOTTOM: usize = 3;
	pub const TOP_LEFT: usize = 4;
	pub const TOP_RIGHT: usize = 5;
	pub const BOTTOM_LEFT: usize = 6;
	pub const BOTTOM_RIGHT: usize = 7;
	pub const CENTRE: usize = 8;
}

/// A sprite drawn at (x, y) of the surface at `at`.
pub(crate) fn draw_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef, at: SurfaceAt, x: i32, y: i32) {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, sprite| {
			let surface = match at {
				SurfaceAt::Form(form) => &ui.windows.part::<GraphicWindow>(form).surface,
				SurfaceAt::Engine(surface) => {
					return calls.with_surface(surface, |calls, s| {
						sprite.draw(calls, Some(s), x as u32, y as u32, None)
					});
				}
			};
			sprite.draw(calls, Some(surface), x as u32, y as u32, None)
		});
	});
}

/// The sprite's width and height.
fn size_of(cx: &UiCx<'_>, sprite: SpriteRef) -> (i32, i32) {
	let sprite = &cx.es.sprites[sprite];
	(sprite.width, sprite.height)
}

/// The surface of the button's paint, its sprites and its rectangle.
struct Draw {
	button: WindowId,
	rect: UiRect,
}

impl Draw {
	fn surface(&self) -> SurfaceAt {
		SurfaceAt::Form(self.button)
	}
	fn width(&self, cx: &mut UiCx<'_>) -> i32 {
		surface_width(cx, self.surface()) as i32
	}
	fn height(&self, cx: &mut UiCx<'_>) -> i32 {
		surface_height(cx, self.surface()) as i32
	}
	fn sprite(&self, cx: &UiCx<'_>, piece: usize, state: u32) -> Option<SpriteRef> {
		cx.ui.windows.part::<FlatButton>(self.button).piece_sprites[piece][state as usize]
	}
	fn draw(&self, cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32) {
		draw_sprite(cx, sprite, self.surface(), x, y);
	}
	fn tile(&self, cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32, w: i32, h: i32) {
		let button = self.button;
		cx.engine(|calls, ui| {
			calls.with_sprite(sprite, |calls, sprite| {
				let surface = &mut ui.windows.part_mut::<GraphicWindow>(button).surface;
				surface.tile_sprite(
					calls,
					Some(sprite),
					0,
					0,
					x as u32,
					y as u32,
					w as u32,
					h as u32,
				);
			});
		});
	}
	fn frame(&self, cx: &mut UiCx<'_>, light: u32, dark: u32) {
		let rect = self.rect;
		let surface = &mut cx.ui.windows.part_mut::<GraphicWindow>(self.button).surface;
		surface.draw_box_rect(cx.es, Some(&rect), light, dark);
	}
	fn inset(&mut self) {
		self.rect.left += 1;
		self.rect.top += 1;
		self.rect.right -= 1;
		self.rect.bottom -= 1;
	}
}

/// The nine pieces of the button's frame of state `st`: the corners
/// there are, then the edges between their corners, then the centre where
/// all eight are there.
fn draw_pieces(cx: &mut UiCx<'_>, draw: &Draw, st: u32) {
	use piece::*;
	let s = |cx: &UiCx<'_>, part: usize| draw.sprite(cx, part, st);
	let w_of = |cx: &UiCx<'_>, sprite: Option<SpriteRef>| size_of(cx, sprite.expect("a piece")).0;
	let h_of = |cx: &UiCx<'_>, sprite: Option<SpriteRef>| size_of(cx, sprite.expect("a piece")).1;
	let top_left_sprite = s(cx, TOP_LEFT).expect("the button's top left piece");
	draw.draw(cx, top_left_sprite, 0, 0);
	let mut pieces = 1;
	if let Some(sprite) = s(cx, TOP_RIGHT) {
		pieces = 2;
		let x = draw.width(cx) - size_of(cx, sprite).0;
		draw.draw(cx, sprite, x, 0);
	}
	if let Some(sprite) = s(cx, BOTTOM_LEFT) {
		pieces += 1;
		let y = draw.height(cx) - size_of(cx, sprite).1;
		draw.draw(cx, sprite, 0, y);
	}
	if let Some(sprite) = s(cx, BOTTOM_RIGHT) {
		pieces += 1;
		let h = draw.height(cx);
		let w = draw.width(cx);
		let (sw, sh) = size_of(cx, sprite);
		draw.draw(cx, sprite, w - sw, h - sh);
	}
	if let (Some(sprite), Some(_), Some(_)) = (s(cx, LEFT), s(cx, TOP_LEFT), s(cx, BOTTOM_LEFT)) {
		pieces += 1;
		let h = draw.height(cx);
		let y = h_of(cx, s(cx, TOP_LEFT));
		let w = w_of(cx, Some(sprite));
		let height = h - h_of(cx, s(cx, BOTTOM_LEFT)) - h_of(cx, s(cx, TOP_LEFT));
		draw.tile(cx, sprite, 0, y, w, height);
	}
	if let (Some(sprite), Some(_), Some(_)) = (s(cx, RIGHT), s(cx, TOP_RIGHT), s(cx, BOTTOM_RIGHT))
	{
		pieces += 1;
		let h = draw.height(cx);
		let w = draw.width(cx);
		let sw = w_of(cx, Some(sprite));
		let y = h_of(cx, s(cx, TOP_RIGHT));
		let height = h - h_of(cx, s(cx, BOTTOM_RIGHT)) - h_of(cx, s(cx, TOP_RIGHT));
		draw.tile(cx, sprite, w - sw, y, sw, height);
	}
	if let (Some(sprite), Some(_), Some(_)) = (s(cx, TOP), s(cx, TOP_LEFT), s(cx, TOP_RIGHT)) {
		pieces += 1;
		let w = draw.width(cx);
		let x = w_of(cx, s(cx, TOP_LEFT));
		let width = w - w_of(cx, s(cx, TOP_RIGHT)) - w_of(cx, s(cx, TOP_LEFT));
		let sh = h_of(cx, Some(sprite));
		draw.tile(cx, sprite, x, 0, width, sh);
	}
	if let (Some(sprite), Some(_), Some(_)) =
		(s(cx, BOTTOM), s(cx, BOTTOM_LEFT), s(cx, BOTTOM_RIGHT))
	{
		pieces += 1;
		let w = draw.width(cx);
		let h = draw.height(cx);
		let x = w_of(cx, s(cx, BOTTOM_LEFT));
		let sh = h_of(cx, Some(sprite));
		let width = w - w_of(cx, s(cx, BOTTOM_LEFT)) - w_of(cx, s(cx, BOTTOM_RIGHT));
		draw.tile(cx, sprite, x, h - sh, width, sh);
	}
	if let Some(sprite) = s(cx, CENTRE)
		&& pieces == 8
	{
		let h = draw.height(cx);
		let w = draw.width(cx);
		// The original uses the right edge's width for the centre's x.
		let x = w_of(cx, s(cx, RIGHT));
		let y = h_of(cx, s(cx, TOP));
		let width = w - w_of(cx, s(cx, LEFT)) - w_of(cx, s(cx, RIGHT));
		let height = h - h_of(cx, s(cx, BOTTOM)) - h_of(cx, s(cx, TOP));
		draw.tile(cx, sprite, x, y, width, height);
	}
}

impl FlatButton {
	/// `void on_redraw()`, slot 0x58: in its parent's palette, its surface
	/// cleared, then its picture of its state (blended over the canvas
	/// through its alpha picture where it has both), its state's fill, its
	/// frame's pieces, or its frame of the control's settings (its focus's
	/// outline, pressed in where it is pressed); then its text, which its
	/// parent may draw instead, centred on its lines, or cut with "..."
	/// where it does not fit.
	pub fn on_redraw(cx: &mut UiCx<'_>, id: WindowId) {
		let parent = parent_of(cx, id);
		cx.ui.window_system.event_window = parent;
		let Some(parent) = parent else {
			return;
		};
		if cx.es.jgl.is_some() {
			JglSystem::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
		}
		let mut draw = Draw {
			button: id,
			rect: UiRect::default(),
		};
		let palette = cx.ui.window_palette;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.sync_to_palette(cx.es, palette);
		let drawing = jgl_surface_of(cx, draw.surface());
		if let Some(drawing) = drawing {
			draw.rect = *cx.es.jgl_state.surfaces[drawing].bounds_rect();
		}
		let clear = match drawing {
			Some(drawing) => cx.es.jgl_state.surfaces[drawing].clear_colour(),
			None => 0xff,
		};
		GraphicWindow::fill(cx, id, clear);
		let button = cx.ui.windows.part::<FlatButton>(id);
		let draw_state = if (0..3).contains(&button.draw_state_override) {
			button.draw_state_override as u32
		} else {
			let control = &button.control;
			if control.pressed != 0 || control.latched != 0 {
				2
			} else {
				u32::from(control.hovered != 0)
			}
		};
		let button = cx.ui.windows.part::<FlatButton>(id);
		let (picture, alpha, canvas, fill) = (
			button.images[draw_state as usize],
			button.alpha,
			button.alpha_background,
			button.state_fills[draw_state as usize],
		);
		if let Some(picture) = picture {
			let (pw, ph) = size_of(cx, picture);
			if let (Some(alpha), Some(canvas)) = (alpha, canvas) {
				// The picture blended over the parent's background through
				// the alpha sprite.
				let h0 = draw.height(cx);
				let w0 = draw.width(cx);
				let mut local = Buffer::new(cx);
				local.init(cx, w0 as u32, h0 as u32, 0x10, 1, 0);
				let (h1, w1, h2, w2) = (
					draw.height(cx),
					draw.width(cx),
					draw.height(cx),
					draw.width(cx),
				);
				let window = cx.ui.windows.window(id);
				let (area_left, area_top) = (window.area_left, window.area_top);
				let copy = |cx: &mut UiCx<'_>, from: &Buffer, local: &Buffer| {
					from.copy_scaled(
						cx.es,
						Some(local),
						area_left as u32,
						area_top as u32,
						w2 as u32,
						h2 as u32,
						0,
						0,
						w1 as u32,
						h1 as u32,
					);
				};
				match canvas {
					SurfaceAt::Engine(canvas) => {
						let from = std::mem::take(&mut cx.es.surfaces[canvas]);
						copy(cx, &from, &local);
						cx.es.surfaces[canvas] = from;
					}
					SurfaceAt::Form(form) => {
						let from = std::mem::take(
							&mut cx.ui.windows.part_mut::<GraphicWindow>(form).surface,
						);
						copy(cx, &from, &local);
						cx.ui.windows.part_mut::<GraphicWindow>(form).surface = from;
					}
				}
				let h = draw.height(cx);
				let w = draw.width(cx);
				let (x, y) = (((w - pw) / 2) as u32, ((h - ph) / 2) as u32);
				let mut sprite = std::mem::take(&mut cx.es.sprites[picture]);
				let mask = std::mem::take(&mut cx.es.sprites[alpha]);
				let onto = std::mem::take(&mut cx.ui.windows.part_mut::<GraphicWindow>(id).surface);
				sprite.draw_antialiased(cx.es, Some(&mask), Some(&local), Some(&onto), x, y, None);
				cx.ui.windows.part_mut::<GraphicWindow>(id).surface = onto;
				cx.es.sprites[alpha] = mask;
				cx.es.sprites[picture] = sprite;
				local.destruct(cx);
			} else {
				let h = draw.height(cx);
				let w = draw.width(cx);
				draw.draw(cx, picture, (w - pw) / 2, (h - ph) / 2);
			}
		} else if let Some(fill) = fill {
			let rect = draw.rect;
			<Buffer as SurfaceSpriteFrame>::draw_sprite_frame(
				cx,
				draw.surface(),
				Some(&rect),
				Some(fill),
			);
		} else if draw.sprite(cx, piece::TOP_LEFT, draw_state).is_some() {
			draw_pieces(cx, &draw, draw_state);
		} else {
			let mut drawn = 0;
			let outline = cx.ui.windows.part::<BaseButton>(id).border_color as u32;
			if outline != 0xffffffff {
				draw.frame(cx, outline, outline);
				draw.inset();
				let flags = cx.ui.windows.window(parent).flags;
				if flags & 0x1000 == 0 && Window::is_focused(cx, id) != 0 {
					let outline = cx.ui.windows.part::<BaseButton>(id).border_color as u32;
					draw.frame(cx, outline, outline);
					draw.inset();
					drawn = 1;
				}
			}
			let control = cx.ui.windows.part::<BaseButton>(id);
			let pressed = control.pressed != 0;
			let (count, light, dark) = (
				control.bevel_thickness,
				control.upper_bevel_color as u32,
				control.lower_bevel_color as u32,
			);
			for _ in drawn..count {
				if pressed {
					draw.frame(cx, dark, light);
				} else {
					draw.frame(cx, light, dark);
				}
				draw.inset();
			}
			if pressed {
				draw.rect.left += count;
				draw.rect.top += count;
				draw.rect.right += count;
				draw.rect.bottom += count;
			}
		}
		let Some(text) = cx.ui.windows.part::<BaseButton>(id).text.clone() else {
			return;
		};
		if text.is_empty() {
			return;
		}
		let style = cx.ui.windows.part::<FlatButton>(id).text_colors[draw_state as usize];
		if style >= 0 {
			BaseButton::set_text_color(cx, id, style as u32, 0xffffffff, 1, 1);
		}
		let Some(text_parent) = parent_of(cx, id) else {
			return;
		};
		if dispatch::on_button_text_draw(cx, text_parent) != 0 {
			return;
		}
		if draw_state == 2 {
			let control = cx.ui.windows.part::<BaseButton>(id);
			let (dx, dy) = (control.text_offset_x as i32, control.text_offset_y as i32);
			draw.rect.left += dx;
			draw.rect.top += dy;
			draw.rect.right += dx;
			draw.rect.bottom += dy;
		}
		let at = draw.surface();
		let height = <Buffer as SurfaceTextMarkup>::wrap(
			cx,
			at,
			Some(&text),
			draw.rect.right - draw.rect.left - 6,
			None,
			None,
		) as i32;
		let line = <Buffer as SurfaceTextAlignment>::line_height(cx, at) as i32;
		let base = <Buffer as SurfaceTextAlignment>::baseline_height(cx, at) as i32;
		let top = draw.rect.top;
		let y = (draw.rect.bottom - top - (height - line + base)) / 2 + top;
		if y >= 0 {
			let fits = cx.ui.windows.part::<GraphicWindow>(id).surface.lines >= 2 || {
				let room = draw.rect.right - draw.rect.left - 6;
				let width = <Buffer as SurfaceTextMarkup>::text_width(cx, at, Some(&text)) as i32;
				width <= room
			};
			if fits {
				let left = draw.rect.left;
				<Buffer as SurfaceTextFlow>::draw_text_fit(
					cx,
					at,
					Some(&text),
					left + 3,
					y,
					draw.rect.right - left - 6,
				);
				return;
			}
		}
		// The text cut with "..." where it does not fit.
		draw.rect.left += 3;
		draw.rect.right -= 3;
		let ellipsis = STR_ELLIPSIS;
		let dots = <Buffer as SurfaceTextMarkup>::text_width(cx, at, Some(ellipsis)) as i32;
		draw.rect.right -= dots;
		let clip = draw.rect;
		cx.ui
			.windows
			.part_mut::<GraphicWindow>(id)
			.surface
			.set_clip(cx.es, Some(&clip));
		<Buffer as SurfaceTextAlignment>::draw_text_left_in_rect(
			cx,
			at,
			&text,
			&mut draw.rect,
			text.len() as i32,
		);
		reset_clip(cx, at);
		let span = draw.rect.right - draw.rect.left;
		draw.rect.right += span;
		draw.rect.left += span;
		<Buffer as SurfaceTextAlignment>::draw_text_left_in_rect(
			cx,
			at,
			ellipsis,
			&mut draw.rect,
			3,
		);
	}
}
