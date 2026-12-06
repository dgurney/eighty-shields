//! The control's construction, reset and destruction, its text styles, its
//! presses, releases, clicks and hover, its timers' events (the tooltip's
//! delay and a held press's repeats) and the button's paint.

use civ3_base::literals::source::str_ellipsis;
use civ3_engine::audio::SoundProxy;
use civ3_engine::feedback::{feedback_on, feedback_play};
use civ3_engine::flc::SpriteRef;
use civ3_engine::pcx::{Surface, SurfaceClass};
use civ3_engine::regions::{UiRect, WindowId};
use civ3_engine::timer::{EngineTimer, TimerMethod, Word};
use civ3_engine::ui::map::regions::rect_contains;
use civ3_jgl::graphsy::Graphsy;

use crate::controls::window::window_close;
use crate::controls::{Button, Control};
use crate::dispatch;
use crate::engine::form::{Form, SurfaceAt, Window};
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
impl Control {
	pub const hover_timer_at: u32 = 0x57c;
	pub const repeat_timer_at: u32 = 0x5b4;
}

/// The window the pointer is over: the hovered one, or the other.
fn pointer_window(cx: &UiCx<'_>) -> Option<WindowId> {
	let state = &cx.ui.ui_defaults;
	state.hovered_window.or(state.secondary_hovered_window)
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
const hook_hover: usize = 14;
const hook_repeat: usize = 24;
const hook_release: usize = 25;
const hook_press: usize = 26;
const hook_click: usize = 27;

fn refresh(cx: &mut UiCx<'_>, id: WindowId) {
	dispatch::refresh(cx, id);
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
	stop_timer(cx, id, Control::hover_timer_at);
	if cx.ui.windows.part::<Control>(id).tooltip.is_some() {
		tooltip_hide(cx);
	}
	let control = cx.ui.windows.part_mut::<Control>(id);
	control.hovered = 0;
	let number = control.id;
	if let Some(parent) = parent_of(cx, id) {
		dispatch::button_hovered(cx, parent, number, 0);
	}
	refresh(cx, id);
}

/// The input let go where the control holds it (told with its slot 0x10).
fn release_input(cx: &mut UiCx<'_>, id: WindowId) {
	if cx.ui.ui_defaults.input_holder == Some(id) {
		cx.ui.ui_defaults.input_holder = None;
		dispatch::released(cx, id);
	}
	if cx.ui.ui_defaults.secondary_input_holder == Some(id) {
		cx.ui.ui_defaults.secondary_input_holder = None;
	}
}

/// The control's timer at `at` stopped.
fn stop_timer(cx: &mut UiCx<'_>, id: WindowId, at: u32) {
	cx.engine(|calls, ui| {
		let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
		let control = ui.windows.part_mut::<Control>(id);
		let timer = if at == Control::hover_timer_at {
			&mut control.hover_timer
		} else {
			&mut control.repeat_timer
		};
		timer.stop(graphics, calls);
	});
}

/// The repeat timer set to `event` after `delay`, on the window's messages
/// or periodic.
fn start_repeat(cx: &mut UiCx<'_>, id: WindowId, event: u32, delay: i32, window: bool) {
	let at = TimerAt::Window(id, Control::repeat_timer_at);
	let tick = at.tick_object(cx);
	reset_timer(cx, at);
	let timer = &mut cx.ui.windows.part_mut::<Control>(id).repeat_timer;
	timer.configure_method_fields(
		Some(TimerMethod::button_timer),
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
	cx.ui.windows.part_mut::<Form>(id).surface.surface_vtable = SurfaceClass {
		vtable: surface,
		owner_window: Some(id),
	};
}

/// Its fields from the control settings, as its constructor and reset set
/// them.
fn settings(cx: &mut UiCx<'_>, id: WindowId) {
	let defaults = cx.ui.control_setting_defaults.clone();
	let settings = cx.ui.control_settings.clone();
	let control = cx.ui.windows.part_mut::<Control>(id);
	control.setting_60c = defaults.setting_60c;
	control.setting_5fc = settings.setting_5fc;
	control.setting_600 = settings.setting_600;
	control.setting_604 = settings.setting_604;
	control.setting_608 = settings.setting_608;
	control.setting_610 = defaults.setting_610;
	control.pressed_at = 0;
	control.min_press = settings.min_press;
}

impl Control {
	/// The constructor (0x0060ad90): its form, its two timers, then its
	/// fields from control_defaults and the control settings.
	pub fn construct(cx: &mut UiCx<'_>, id: WindowId) {
		Form::construct(cx, id);
		set_class(
			cx,
			id,
			civ3_base::vtable!(control_vtable),
			civ3_base::vtable!(control_part_vtable),
		);
		let defaults = cx.ui.control_defaults;
		let control = cx.ui.windows.part_mut::<Control>(id);
		control.hover_timer = EngineTimer::new();
		control.repeat_timer = EngineTimer::new();
		control.unknown_5ec = defaults[0];
		control.unknown_5f0 = defaults[1];
		control.unknown_574 = 0;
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
			civ3_base::vtable!(control_vtable),
			civ3_base::vtable!(control_part_vtable),
		);
		Control::reset(cx, id);
		for at in [Control::repeat_timer_at, Control::hover_timer_at] {
			cx.engine(|calls, ui| {
				let graphics = civ3_engine::pcx::SurfaceOwner::es(calls).jgl;
				let control = ui.windows.part_mut::<Control>(id);
				let timer = if at == Control::hover_timer_at {
					&mut control.hover_timer
				} else {
					&mut control.repeat_timer
				};
				timer.destruct(graphics, calls);
			});
		}
		Form::destruct(cx, id);
	}

	/// `void delete_instance(uint32_t)`, slot 0x0: the destructor, and the
	/// storage freed for flag 1.
	pub fn delete_instance(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Control::destruct(cx, id);
		if flags & 1 != 0 {
			cx.ui.windows.free(cx.es, id);
		}
	}

	/// `void delete_owned(uint32_t)`: its surface's slot 3, which reaches
	/// the control's.
	pub fn delete_owned(cx: &mut UiCx<'_>, id: WindowId, flags: u32) {
		Control::delete_instance(cx, id, flags);
	}

	/// `void reset()`, slot 0x170: its form reset, its fields back to the
	/// constructor's and its texts freed.
	pub fn reset(cx: &mut UiCx<'_>, id: WindowId) {
		Form::reset_form(cx, id);
		let defaults = cx.ui.control_defaults;
		let control = cx.ui.windows.part_mut::<Control>(id);
		control.unknown_5ec = defaults[0];
		control.unknown_5f0 = defaults[1];
		control.unknown_574 = 0;
		control.hovered = 0;
		control.pressed = 0;
		control.id = 0;
		control.repeat_delay = -1;
		control.repeat_interval = -1;
		control.quiet = 0;
		control.click_callback = None;
		control.press_callback = None;
		settings(cx, id);
		let control = cx.ui.windows.part_mut::<Control>(id);
		control.text = None;
		control.tooltip = None;
		control.group = 0;
	}

	/// The surface's first text style (palette index or RGB colour, its
	/// shadow's and the shadow's offset), in the windows' palette; nothing
	/// without a parent.
	pub fn set_text_style0(
		cx: &mut UiCx<'_>,
		id: WindowId,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) -> u32 {
		Control::set_text_style(cx, id, 0, colour, shadow, dx, dy)
	}

	/// Its second style, the text in braces.
	pub fn set_text_style1(
		cx: &mut UiCx<'_>,
		id: WindowId,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) -> u32 {
		Control::set_text_style(cx, id, 1, colour, shadow, dx, dy)
	}

	/// Its third style, the text in brackets.
	pub fn set_text_style2(
		cx: &mut UiCx<'_>,
		id: WindowId,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) -> u32 {
		Control::set_text_style(cx, id, 2, colour, shadow, dx, dy)
	}

	fn set_text_style(
		cx: &mut UiCx<'_>,
		id: WindowId,
		style: u32,
		colour: u32,
		shadow: u32,
		dx: i32,
		dy: i32,
	) -> u32 {
		if parent_of(cx, id).is_none() {
			return 0;
		}
		let palette = cx.ui.window_palette;
		let surface = &mut cx.ui.windows.part_mut::<Form>(id).surface;
		surface.set_palette(cx.es, palette);
		let (dx, dy) = (dx as u32, dy as u32);
		match style {
			0 => surface.set_style0(colour, shadow, dx, dy),
			1 => surface.set_style_braces(colour, shadow, dx, dy),
			_ => surface.set_style_brackets(colour, shadow, dx, dy),
		}
		0
	}

	/// The left button's press (slot 0x78): the control holds the input
	/// where nothing does and the tooltip goes; a first press marks it
	/// pressed, tells its parent and starts its repeat; a press of a pressed
	/// control (its repeat's) tells its parent of the repeat, which may ask
	/// for another.
	pub fn press(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		if cx.ui.ui_defaults.input_holder.is_none() {
			cx.ui.ui_defaults.input_holder = Some(id);
			cx.ui.ui_defaults.secondary_input_holder = None;
		}
		tooltip_hide(cx);
		if cx.ui.windows.part::<Control>(id).pressed == 0 {
			cx.ui.windows.part_mut::<Control>(id).pressed = 1;
			tell_hook(cx, id, hook_press);
			let parent = input_parent(cx, id);
			let number = cx.ui.windows.part::<Control>(id).id;
			dispatch::button_pressed(cx, parent, number);
			refresh(cx, id);
			let delay = cx.ui.windows.part::<Control>(id).repeat_delay;
			if delay == -1 {
				return;
			}
			start_repeat(cx, id, 1, delay, true);
			return;
		}
		cx.ui.windows.part_mut::<Control>(id).pressed_at = civ3_core::timer::milliseconds();
		cx.ui.ui_defaults.handling = parent_of(cx, id);
		if cx.ui.windows.part::<Control>(id).quiet == 0 {
			tell_hook(cx, id, hook_repeat);
			let parent = input_parent(cx, id);
			let number = cx.ui.windows.part::<Control>(id).id;
			let again = dispatch::button_repeated(cx, parent, number);
			let delay = cx.ui.windows.part::<Control>(id).repeat_delay;
			if again != 0 && delay != -1 {
				start_repeat(cx, id, 1, delay, true);
			}
		}
		// Its press callback, which nothing sets.
	}

	/// The left button's release (slot 0x7c): the input let go; a pressed
	/// control's repeat stopped, the press held for its shortest time, then
	/// it unpressed and its parent told.
	pub fn button_up(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		release_input(cx, id);
		if parent_of(cx, id).is_none() {
			return;
		}
		stop_timer(cx, id, Control::repeat_timer_at);
		let control = cx.ui.windows.part::<Control>(id);
		let held = civ3_core::timer::milliseconds() - control.pressed_at;
		if held < control.min_press {
			civ3_core::timer::sleep(control.min_press - held);
		}
		if cx.ui.windows.part::<Control>(id).pressed != 1 {
			return;
		}
		cx.ui.windows.part_mut::<Control>(id).pressed = 0;
		tell_hook(cx, id, hook_release);
		let parent = input_parent(cx, id);
		let number = cx.ui.windows.part::<Control>(id).id;
		dispatch::button_released(cx, parent, number);
		refresh(cx, id);
	}

	/// `void input_leave(int32_t, int32_t)`, slot 0x70: the pointer gone
	/// from the control while it holds the press is a move.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if pointer_window(cx) == Some(id) && cx.ui.ui_defaults.left_pressed == 1 {
			dispatch::mouse_move(cx, id, x as u32, y as u32);
		}
	}

	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c: while the control
	/// holds the pressed pointer, out of it unpresses it (its repeat
	/// stopped and its parent told), and back in presses it again.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		let rect = own_area(cx, id);
		if pointer_window(cx) != Some(id) || cx.ui.ui_defaults.left_pressed == 0 {
			return;
		}
		let inside = rect_contains(x, y, &rect);
		let pressed = cx.ui.windows.part::<Control>(id).pressed;
		if !inside && pressed == 1 {
			stop_timer(cx, id, Control::repeat_timer_at);
			cx.ui.windows.part_mut::<Control>(id).pressed = 0;
			tell_hook(cx, id, hook_release);
			let parent = input_parent(cx, id);
			let number = cx.ui.windows.part::<Control>(id).id;
			dispatch::button_released(cx, parent, number);
			refresh(cx, id);
			return;
		}
		if !inside {
			return;
		}
		if pressed != 0 {
			if engine_primary_mouse_down(cx) != 0 {
				dispatch::left_button_down(cx, id, x, y);
			}
			return;
		}
		let delay = cx.ui.windows.part::<Control>(id).repeat_delay;
		if delay != -1 {
			start_repeat(cx, id, 1, delay, false);
		}
		cx.ui.windows.part_mut::<Control>(id).pressed = 1;
		tell_hook(cx, id, hook_press);
		let parent = input_parent(cx, id);
		let number = cx.ui.windows.part::<Control>(id).id;
		dispatch::button_pressed(cx, parent, number);
		refresh(cx, id);
	}

	/// `void right_up(uint32_t, uint32_t)`: the tooltip shown at once.
	pub fn right_up(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		if cx.ui.windows.part::<Control>(id).tooltip.is_some() {
			Button::timer_event(cx, id, 0);
		}
	}

	/// The click (slot 0x74): the input let go, the parent made the window
	/// handling the event and (unless the control is quiet) the OK or
	/// Cancel hook run for ids -1 and -2, the click's sound played and the
	/// parent's slot 0xd4 called with the id; a pressed control unpressed.
	pub fn click(cx: &mut UiCx<'_>, id: WindowId, unused_arg_0: u32, unused_arg_1: u32) {
		release_input(cx, id);
		cx.ui.ui_defaults.handling = parent_of(cx, id);
		if cx.ui.windows.part::<Control>(id).quiet == 0 {
			let number = cx.ui.windows.part::<Control>(id).id;
			let hook = match number {
				-1 => cx.ui.ui_defaults.ok_click,
				-2 => cx.ui.ui_defaults.cancel_click,
				_ => None,
			};
			if let Some(hook) = hook {
				hook.call(cx);
			}
			tell_hook(cx, id, hook_click);
			// The original checks the button's radio group here, but
			// nothing ever assigns one.
			let parent = input_parent(cx, id);
			dispatch::invoke_button(cx, parent, number);
		}
		// Its click callback, which nothing sets.
		if cx.ui.windows.part::<Control>(id).pressed == 1 {
			cx.ui.windows.part_mut::<Control>(id).pressed = 0;
			refresh(cx, id);
		}
	}

	/// `void set_focus(uint32_t)`, slot 0xf0: redrawn.
	pub fn set_focus(cx: &mut UiCx<'_>, id: WindowId, a0: u32) {
		dispatch::refresh(cx, id);
	}

	/// The state shown pressed (0x578), the control redrawn and its parent
	/// told, where it changes.
	pub fn set_state(cx: &mut UiCx<'_>, id: WindowId, value: i32) {
		if value == cx.ui.windows.part::<Control>(id).unknown_578 {
			return;
		}
		cx.ui.windows.part_mut::<Control>(id).unknown_578 = value;
		refresh(cx, id);
		if let Some(parent) = parent_of(cx, id) {
			let number = cx.ui.windows.part::<Control>(id).id;
			dispatch::button_state(cx, parent, number, value);
		}
	}

	/// `uint32_t close()`, slot 0x8: unpressed but in a group, then the
	/// window closed.
	pub fn close(cx: &mut UiCx<'_>, id: WindowId) -> u32 {
		let control = cx.ui.windows.part_mut::<Control>(id);
		if control.group == 0 {
			control.pressed = 0;
		}
		window_close(cx, id);
		0
	}
}

/// The buttons' default first text style.
pub fn button_set_default_text_style(
	cx: &mut UiCx<'_>,
	color: i32,
	shadow: i32,
	dx: i32,
	dy: i32,
) -> i32 {
	cx.ui.button_text_colors[0] = color;
	cx.ui.button_shadow_colors[0] = shadow;
	cx.ui.button_shadow_dx[0] = dx;
	cx.ui.button_shadow_dy[0] = dy;
	dy
}

/// The buttons' default fonts (the main, the hovered and the pressed): 3
/// without a main one, whose place keeps the old one where it has no jgl
/// font.
pub fn button_set_default_fonts(
	cx: &mut UiCx<'_>,
	main: Option<civ3_engine::drawing::DrawingFontRef>,
	hover: Option<civ3_engine::drawing::DrawingFontRef>,
	pressed: Option<civ3_engine::drawing::DrawingFontRef>,
) -> u32 {
	let Some(main) = main else {
		return 3;
	};
	if cx.es.fonts[main].jgl_font.is_some() {
		cx.ui.button_fonts[0] = Some(main);
	}
	cx.ui.button_fonts[1] = hover;
	cx.ui.button_fonts[2] = pressed;
	0
}

/// The static initializer of an otherwise unread global.
pub fn control_static_init(cx: &mut UiCx<'_>) {
	cx.ui.control_static_word = 0;
}

/// A control's slot that takes no notice: 0.
pub fn control_ignore(unused_self: Word, unused_arg_0: u32, unused_arg_1: u32) -> u32 {
	0
}

/// A button's timer's method (the event, the button).
pub fn button_timer(cx: &mut UiCx<'_>, event: Word, receiver: Word) -> u32 {
	let Word::Window(id) = receiver else {
		return 0;
	};
	let Word::Integer(event) = event else {
		unreachable!("a button's timer's event is a number")
	};
	Button::timer_event(cx, id, event)
}

impl Button {
	/// The text of the button, a copy of the heap (none for null); 4 where
	/// none is had, which never happens.
	pub fn set_text(cx: &mut UiCx<'_>, id: WindowId, text: Option<&[u8]>) -> u32 {
		let control = cx.ui.windows.part_mut::<Control>(id);
		control.text = None;
		let Some(text) = text else {
			return 0;
		};
		control.text = Some(civ3_base::text::cstr::view(text).to_vec());
		0
	}

	/// `void mouse_move(uint32_t, uint32_t)`, slot 0x6c: a held press's
	/// move is the control's; otherwise the pointer onto the button hovers
	/// it (the system's hover hook, its sound, the parent told and its
	/// tooltip timed or shown), and off it ends its hover.
	pub fn mouse_move(cx: &mut UiCx<'_>, id: WindowId, a0: u32, a1: u32) {
		let (x, y) = (a0 as i32, a1 as i32);
		if pointer_window(cx) == Some(id) {
			Control::mouse_move(cx, id, x as u32, y as u32);
			return;
		}
		let rect = own_area(cx, id);
		let inside = rect_contains(x, y, &rect);
		if !inside {
			if cx.ui.windows.part::<Control>(id).hovered != 1 {
				return;
			}
			Window::set_cursor(cx, id, 0x7f00);
			leave(cx, id);
			return;
		}
		if cx.ui.windows.part::<Control>(id).hovered != 0 {
			return;
		}
		if let Some(hook) = cx.ui.ui_defaults.button_hover {
			hook.call(cx);
		}
		cx.ui.windows.part_mut::<Control>(id).hovered = 1;
		tell_hook(cx, id, hook_hover);
		let sound = cx.ui.windows.part::<Button>(id).sound;
		if feedback_on(cx.es) != 0 {
			feedback_play(sound.map_or(&[][..], |sound| sound.get()));
		}
		if let Some(parent) = parent_of(cx, id) {
			let number = cx.ui.windows.part::<Control>(id).id;
			dispatch::button_hovered(cx, parent, number, 1);
		}
		if cx.ui.windows.part::<Control>(id).tooltip.is_some() {
			let delay = cx.ui.windows.part::<Button>(id).unknown_630;
			if delay != 0 {
				let at = TimerAt::Window(id, Control::hover_timer_at);
				let tick = at.tick_object(cx);
				reset_timer(cx, at);
				let timer = &mut cx.ui.windows.part_mut::<Control>(id).hover_timer;
				timer.configure_method_fields(
					Some(TimerMethod::button_timer),
					Word::Integer(0),
					Word::Window(id),
					delay as u32,
					5,
				);
				timer.start_window(tick);
				refresh(cx, id);
				return;
			}
			Button::timer_event(cx, id, 0);
		}
		refresh(cx, id);
	}

	/// `void input_leave(int32_t, int32_t)`, slot 0x70: a held press's
	/// leaving is a move; else the hover ends.
	pub fn input_leave(cx: &mut UiCx<'_>, id: WindowId, x: i32, y: i32) {
		if pointer_window(cx) == Some(id) && cx.ui.ui_defaults.left_pressed == 1 {
			dispatch::mouse_move(cx, id, x as u32, y as u32);
			return;
		}
		if cx.ui.windows.part::<Control>(id).hovered == 1 {
			leave(cx, id);
		}
	}

	/// The button's timers' events: 0 its tooltip's delay ended (the tip
	/// shown over it, while it is shown), 1 a held press's first repeat (the
	/// repeats then every repeat_interval, or repeat_delay), 2 a repeat
	/// (the press again).
	pub fn timer_event(cx: &mut UiCx<'_>, id: WindowId, event: u32) -> u32 {
		if event == 0 {
			stop_timer(cx, id, Control::hover_timer_at);
			if Window::shown(cx, id) == 0 {
				return 0;
			}
			let Some(tooltip) = cx.ui.windows.part::<Control>(id).tooltip.clone() else {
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
			let control = cx.ui.windows.part::<Control>(id);
			let delay = if control.repeat_interval > 0 {
				control.repeat_interval
			} else {
				control.repeat_delay
			};
			start_repeat(cx, id, 2, delay, false);
			return 0;
		}
		dispatch::left_button_down(cx, id, 0, 0)
	}
}

/// The nine pieces of a button's frame, by their index in its
/// `piece_sprites`.
mod piece {
	pub const left: usize = 0;
	pub const right: usize = 1;
	pub const top: usize = 2;
	pub const bottom: usize = 3;
	pub const top_left: usize = 4;
	pub const top_right: usize = 5;
	pub const bottom_left: usize = 6;
	pub const bottom_right: usize = 7;
	pub const centre: usize = 8;
}

/// A sprite drawn at (x, y) of the surface at `at`.
pub(crate) fn draw_sprite(cx: &mut UiCx<'_>, sprite: SpriteRef, at: SurfaceAt, x: i32, y: i32) {
	cx.engine(|calls, ui| {
		calls.with_sprite(sprite, |calls, sprite| {
			let surface = match at {
				SurfaceAt::Form(form) => &ui.windows.part::<Form>(form).surface,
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
		cx.ui.windows.part::<Button>(self.button).piece_sprites[piece][state as usize]
	}
	fn draw(&self, cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32) {
		draw_sprite(cx, sprite, self.surface(), x, y);
	}
	fn tile(&self, cx: &mut UiCx<'_>, sprite: SpriteRef, x: i32, y: i32, w: i32, h: i32) {
		let button = self.button;
		cx.engine(|calls, ui| {
			calls.with_sprite(sprite, |calls, sprite| {
				let surface = &mut ui.windows.part_mut::<Form>(button).surface;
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
		let surface = &mut cx.ui.windows.part_mut::<Form>(self.button).surface;
		surface.draw_frame_rect(cx.es, Some(&rect), light, dark);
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
fn draw_pieces(cx: &mut UiCx<'_>, d: &Draw, st: u32) {
	use piece::*;
	let s = |cx: &UiCx<'_>, part: usize| d.sprite(cx, part, st);
	let w_of = |cx: &UiCx<'_>, sprite: Option<SpriteRef>| size_of(cx, sprite.expect("a piece")).0;
	let h_of = |cx: &UiCx<'_>, sprite: Option<SpriteRef>| size_of(cx, sprite.expect("a piece")).1;
	let top_left_sprite = s(cx, top_left).expect("the button's top left piece");
	d.draw(cx, top_left_sprite, 0, 0);
	let mut pieces = 1;
	if let Some(sprite) = s(cx, top_right) {
		pieces = 2;
		let x = d.width(cx) - size_of(cx, sprite).0;
		d.draw(cx, sprite, x, 0);
	}
	if let Some(sprite) = s(cx, bottom_left) {
		pieces += 1;
		let y = d.height(cx) - size_of(cx, sprite).1;
		d.draw(cx, sprite, 0, y);
	}
	if let Some(sprite) = s(cx, bottom_right) {
		pieces += 1;
		let h = d.height(cx);
		let w = d.width(cx);
		let (sw, sh) = size_of(cx, sprite);
		d.draw(cx, sprite, w - sw, h - sh);
	}
	if let (Some(sprite), Some(_), Some(_)) = (s(cx, left), s(cx, top_left), s(cx, bottom_left)) {
		pieces += 1;
		let h = d.height(cx);
		let y = h_of(cx, s(cx, top_left));
		let w = w_of(cx, Some(sprite));
		let height = h - h_of(cx, s(cx, bottom_left)) - h_of(cx, s(cx, top_left));
		d.tile(cx, sprite, 0, y, w, height);
	}
	if let (Some(sprite), Some(_), Some(_)) = (s(cx, right), s(cx, top_right), s(cx, bottom_right))
	{
		pieces += 1;
		let h = d.height(cx);
		let w = d.width(cx);
		let sw = w_of(cx, Some(sprite));
		let y = h_of(cx, s(cx, top_right));
		let height = h - h_of(cx, s(cx, bottom_right)) - h_of(cx, s(cx, top_right));
		d.tile(cx, sprite, w - sw, y, sw, height);
	}
	if let (Some(sprite), Some(_), Some(_)) = (s(cx, top), s(cx, top_left), s(cx, top_right)) {
		pieces += 1;
		let w = d.width(cx);
		let x = w_of(cx, s(cx, top_left));
		let width = w - w_of(cx, s(cx, top_right)) - w_of(cx, s(cx, top_left));
		let sh = h_of(cx, Some(sprite));
		d.tile(cx, sprite, x, 0, width, sh);
	}
	if let (Some(sprite), Some(_), Some(_)) =
		(s(cx, bottom), s(cx, bottom_left), s(cx, bottom_right))
	{
		pieces += 1;
		let w = d.width(cx);
		let h = d.height(cx);
		let x = w_of(cx, s(cx, bottom_left));
		let sh = h_of(cx, Some(sprite));
		let width = w - w_of(cx, s(cx, bottom_left)) - w_of(cx, s(cx, bottom_right));
		d.tile(cx, sprite, x, h - sh, width, sh);
	}
	if let Some(sprite) = s(cx, centre)
		&& pieces == 8
	{
		let h = d.height(cx);
		let w = d.width(cx);
		// The original uses the right edge's width for the centre's x.
		let x = w_of(cx, s(cx, right));
		let y = h_of(cx, s(cx, top));
		let width = w - w_of(cx, s(cx, left)) - w_of(cx, s(cx, right));
		let height = h - h_of(cx, s(cx, bottom)) - h_of(cx, s(cx, top));
		d.tile(cx, sprite, x, y, width, height);
	}
}

impl Button {
	/// `void paint()`, slot 0x58: in its parent's palette, its surface
	/// cleared, then its picture of its state (blended over the canvas
	/// through its alpha picture where it has both), its state's fill, its
	/// frame's pieces, or its frame of the control's settings (its focus's
	/// outline, pressed in where it is pressed); then its text, which its
	/// parent may draw instead, centred on its lines, or cut with "..."
	/// where it does not fit.
	pub fn paint(cx: &mut UiCx<'_>, id: WindowId) {
		let parent = parent_of(cx, id);
		cx.ui.ui_defaults.handling = parent;
		let Some(parent) = parent else {
			return;
		};
		if cx.es.jgl.is_some() {
			Graphsy::set_sprite_scale(&mut cx.es.jgl_state, 1, 1, 1);
		}
		let mut d = Draw {
			button: id,
			rect: UiRect::default(),
		};
		let palette = cx.ui.window_palette;
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_palette(cx.es, palette);
		let drawing = jgl_surface_of(cx, d.surface());
		if let Some(drawing) = drawing {
			d.rect = *cx.es.jgl_state.surfaces[drawing].bounds_rect();
		}
		let clear = match drawing {
			Some(drawing) => cx.es.jgl_state.surfaces[drawing].get_clear_colour(),
			None => 0xff,
		};
		Form::clear(cx, id, clear);
		let button = cx.ui.windows.part::<Button>(id);
		let mut st = button.unknown_634;
		if !(0..3).contains(&st) {
			let control = &button.control;
			st = if control.pressed != 0 || control.unknown_578 != 0 {
				2
			} else if control.hovered != 0 {
				1
			} else {
				0
			};
		}
		let s = st as u32;
		let button = cx.ui.windows.part::<Button>(id);
		let (picture, alpha, canvas, fill) = (
			button.images[s as usize],
			button.alpha,
			button.unknown_664,
			button.state_fills[s as usize],
		);
		if let Some(picture) = picture {
			let (pw, ph) = size_of(cx, picture);
			if let (Some(alpha), Some(canvas)) = (alpha, canvas) {
				// The picture blended over the parent's background through
				// the alpha sprite.
				let h0 = d.height(cx);
				let w0 = d.width(cx);
				let mut local = Surface::new(cx);
				local.init(cx, w0 as u32, h0 as u32, 0x10, 1, 0, 0);
				let (h1, w1, h2, w2) = (d.height(cx), d.width(cx), d.height(cx), d.width(cx));
				let window = cx.ui.windows.window(id);
				let (area_left, area_top) = (window.area_left, window.area_top);
				let copy = |cx: &mut UiCx<'_>, from: &Surface, local: &Surface| {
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
						let from =
							std::mem::take(&mut cx.ui.windows.part_mut::<Form>(form).surface);
						copy(cx, &from, &local);
						cx.ui.windows.part_mut::<Form>(form).surface = from;
					}
				}
				let h = d.height(cx);
				let w = d.width(cx);
				let (x, y) = (((w - pw) / 2) as u32, ((h - ph) / 2) as u32);
				let mut sprite = std::mem::take(&mut cx.es.sprites[picture]);
				let mask = std::mem::take(&mut cx.es.sprites[alpha]);
				let onto = std::mem::take(&mut cx.ui.windows.part_mut::<Form>(id).surface);
				sprite.draw_for_hud(cx.es, Some(&mask), Some(&local), Some(&onto), x, y, None);
				cx.ui.windows.part_mut::<Form>(id).surface = onto;
				cx.es.sprites[alpha] = mask;
				cx.es.sprites[picture] = sprite;
				local.destruct(cx);
			} else {
				let h = d.height(cx);
				let w = d.width(cx);
				d.draw(cx, picture, (w - pw) / 2, (h - ph) / 2);
			}
		} else if let Some(fill) = fill {
			let rect = d.rect;
			<Surface as SurfaceSpriteFrame>::draw_sprite_frame(
				cx,
				d.surface(),
				Some(&rect),
				Some(fill),
			);
		} else if d.sprite(cx, piece::top_left, s).is_some() {
			draw_pieces(cx, &d, s);
		} else {
			let mut drawn = 0;
			let control = cx.ui.windows.part::<Control>(id);
			let outline = control.setting_60c as u32;
			if outline != 0xffffffff {
				d.frame(cx, outline, outline);
				d.inset();
				let flags = cx.ui.windows.window(parent).flags;
				if flags & 0x1000 == 0 && Window::is_focused(cx, id) != 0 {
					let outline = cx.ui.windows.part::<Control>(id).setting_60c as u32;
					d.frame(cx, outline, outline);
					d.inset();
					drawn = 1;
				}
			}
			let control = cx.ui.windows.part::<Control>(id);
			let pressed = control.pressed != 0;
			let (count, light, dark) = (
				control.setting_608,
				control.setting_600 as u32,
				control.setting_604 as u32,
			);
			while drawn < count {
				if pressed {
					d.frame(cx, dark, light);
				} else {
					d.frame(cx, light, dark);
				}
				d.inset();
				drawn += 1;
			}
			if pressed {
				let k = count;
				d.rect.left += k;
				d.rect.top += k;
				d.rect.right += k;
				d.rect.bottom += k;
			}
		}
		let Some(text) = cx.ui.windows.part::<Control>(id).text.clone() else {
			return;
		};
		if text.is_empty() {
			return;
		}
		let style = cx.ui.windows.part::<Button>(id).unknown_63c[s as usize];
		if style >= 0 {
			Control::set_text_style0(cx, id, style as u32, 0xffffffff, 1, 1);
		}
		let Some(text_parent) = parent_of(cx, id) else {
			return;
		};
		let number = cx.ui.windows.part::<Control>(id).id;
		if dispatch::draw_button_text(cx, text_parent, Some(id), &text, number) != 0 {
			return;
		}
		if s == 2 {
			let control = cx.ui.windows.part::<Control>(id);
			let (dx, dy) = (control.unknown_5ec as i32, control.unknown_5f0 as i32);
			d.rect.left += dx;
			d.rect.top += dy;
			d.rect.right += dx;
			d.rect.bottom += dy;
		}
		let at = d.surface();
		let height = <Surface as SurfaceTextMarkup>::wrap(
			cx,
			at,
			Some(&text),
			d.rect.right - d.rect.left - 6,
			None,
			None,
		) as i32;
		let line = <Surface as SurfaceTextAlignment>::line_height(cx, at) as i32;
		let base = <Surface as SurfaceTextAlignment>::baseline_height(cx, at) as i32;
		let top = d.rect.top;
		let y = (d.rect.bottom - top - (height - line + base)) / 2 + top;
		if y >= 0 {
			let mut fits = cx.ui.windows.part::<Form>(id).surface.lines >= 2;
			if !fits {
				let room = d.rect.right - d.rect.left - 6;
				let width = <Surface as SurfaceTextMarkup>::text_width(cx, at, Some(&text)) as i32;
				fits = width <= room;
			}
			if fits {
				let left = d.rect.left;
				<Surface as SurfaceTextFlow>::draw_text_fit(
					cx,
					at,
					Some(&text),
					left + 3,
					y,
					d.rect.right - left - 6,
				);
				return;
			}
		}
		// The text cut with "..." where it does not fit.
		d.rect.left += 3;
		d.rect.right -= 3;
		let ellipsis = str_ellipsis.get();
		let dots = <Surface as SurfaceTextMarkup>::text_width(cx, at, Some(ellipsis)) as i32;
		d.rect.right -= dots;
		let clip = d.rect;
		cx.ui
			.windows
			.part_mut::<Form>(id)
			.surface
			.set_clip(cx.es, Some(&clip));
		let mut rect = d.rect;
		<Surface as SurfaceTextAlignment>::draw_text_left_in_rect(
			cx,
			at,
			&text,
			&mut rect,
			text.len() as i32,
		);
		d.rect = rect;
		reset_clip(cx, at);
		let span = d.rect.right - d.rect.left;
		d.rect.right += span;
		d.rect.left += span;
		let mut rect = d.rect;
		<Surface as SurfaceTextAlignment>::draw_text_left_in_rect(cx, at, ellipsis, &mut rect, 3);
	}
}
