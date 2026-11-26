// The control's base and the button's input: its constructor, reset and
// destructor, its text and the defaults of its styles and fonts, and what it
// does as the pointer enters, leaves, presses and lets go of it, with its
// hover tooltip and the repeat of a held press.
//
// The parent (Window::parent) is told through its vtable: 0xc4 (hovered:
// id, 1 or 0), 0xc8 (pressed again: id; non-zero repeats), 0xcc (let go:
// id), 0xd0 (pressed: id), 0xd4 (clicked: id) and 0xd8 (state: id, state).
// Its event hooks 14 and 24 to 27 are told, through their slot 0x1c, of the
// pointer entering, of a press repeated, of a release, a press and a click.
#include "civ3/guest/frame.h"
#include "civ3/ui/native/button_input.h"
#include "civ3/source_literals.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/feedback.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_capture.h"
#include "civ3/engine/native/window_helpers.h"
#include "civ3/engine/native/window_focus.h"
#include "civ3/engine/native/window_tooltip.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/surface_tiles.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/form_fill.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/engine/window_hooks.h"
#include "civ3/engine/window_state.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/controls.h"

namespace {

using civ3::Button;
using civ3::Control;
using civ3::Code;
using civ3::Form;
using civ3::Window;
using civ3::engine::window_system;
namespace eng = civ3::engine;
namespace ui = civ3::ui;

CIV3_GLOBAL_INIT(control_defaults, control_defaults, uint32_t[2], {2, 2});
CIV3_GLOBAL(control_settings, control_settings, int32_t[5]);
CIV3_GLOBAL(control_setting_defaults, control_setting_defaults, int32_t[2]);
CIV3_GLOBAL(control_static_word, control_static_word, uint32_t);
CIV3_GLOBAL(button_hover_hook, button_hover_hook, Code<void()>);
CIV3_GLOBAL(ok_click_hook, ok_click_hook, Code<void()>);
CIV3_GLOBAL(cancel_click_hook, cancel_click_hook, Code<void()>);

namespace crt = civ3::crt;

// The window that holds the pointer: the hovered one, or its second.
civ3::gaddr<civ3::Window> pointer_window(const rc::Cpu& c) {
	const auto state = window_system(c);
	const civ3::gaddr<civ3::Window> first = state.hovered_window().get();
	return first ? first : state.secondary_hovered_window().get();
}

Window parent_of(const rc::Cpu&, Control self) { return self.form().window().parent()->window(); }

// The callers read the parent's hook table without testing the parent.
void tell_hook(rc::Cpu& c, Control self, uint32_t kind) {
	const civ3::WindowEventHook hook = *parent_of(c, self).event_hooks()[kind];
	if (hook) hook.notify(c);
}
constexpr uint32_t hook_hover = 14, hook_repeat = 24, hook_release = 25, hook_press = 26, hook_click = 27;

void refresh(rc::Cpu& c, Control self) { self.form().window().refresh(c); }

// The form's surface rectangle translated to the control's own coordinates.
void own_area(rc::Cpu& c, Control self, civ3::UiRect rect, uint32_t depth) {
	const eng::WindowSurface surface = civ3::cast<eng::WindowSurface>(c, self.form().surface().jgl_surface().get());
	if (surface) surface.get_bounds_at(c, depth, rect);
	const int32_t left = rect.left(), top = rect.top();
	rect.left() = 0;
	rect.top() = 0;
	rect.right() = rect.right() - left;
	rect.bottom() = rect.bottom() - top;
}

bool contains(rc::Cpu& c, int32_t x, int32_t y, civ3::UiRect rect, uint32_t depth) {
	return civ3::direct_at<ui::rect_contains>(c, depth, x, y, rect);
}

void leave(rc::Cpu& c, Control self) {
	civ3::direct<eng::timer_stop>(c, self.hover_timer());
	if (self.tooltip()) civ3::direct<eng::tooltip_hide>(c);
	self.hovered() = 0;
	if (const Window parent = parent_of(c, self)) parent.button_hovered(c, self.id().get(), 0u);
	refresh(c, self);
}

void release_input(rc::Cpu& c, Control self) {
	const auto state = window_system(c);
	if (civ3::same_place(state.input_holder().get(), self)) {
		state.input_holder() = nullptr;
		self.form().window().released(c);
	}
	if (civ3::same_place(state.secondary_input_holder().get(), self)) state.secondary_input_holder() = nullptr;
}

void start_repeat(rc::Cpu& c, Control self, uint32_t event, int32_t delay, bool window) {
	const civ3::TimerMethod timer = civ3::timer_method<&ui::button_timer>();
	if (window)
		civ3::direct<eng::timer_set_window>(c, self.repeat_timer(), timer, event, self, static_cast<uint32_t>(delay), 5u);
	else
		civ3::direct<eng::timer_set_method>(c, self.repeat_timer(), timer, event, self, static_cast<uint32_t>(delay), 5u);
}

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

// ------------------------------------------------------------ the base

// The control's constructor: its form, its two timers and its defaults.
civ3::Control civ3::ui::control_construct(rc::Cpu& c, const civ3::Control self) {
	civ3::direct<eng::form_construct>(c, self.form());
	civ3::direct<eng::timer_construct>(c, self.hover_timer());
	civ3::direct<eng::timer_construct>(c, self.repeat_timer());
	self.form().window().vtable() = CIV3_VTABLE(control_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(control_part_vtable);
	self.unknown_5ec() = control_defaults(c)[0].get();
	self.unknown_5f0() = control_defaults(c)[1].get();
	self.unknown_574() = 0;
	self.hovered() = 0;
	self.repeat_delay() = -1;
	self.repeat_interval() = -1;
	self.id() = 0;
	self.pressed() = 0;
	self.text() = nullptr;
	self.tooltip() = nullptr;
	self.group() = 0;
	self.quiet() = 0;
	self.click_callback() = nullptr;
	self.press_callback() = nullptr;
	self.setting_60c() = static_cast<int32_t>(control_setting_defaults(c)[0].get());
	self.setting_5fc() = static_cast<int32_t>(control_settings(c)[0].get());
	self.setting_600() = static_cast<int32_t>(control_settings(c)[1].get());
	self.setting_604() = static_cast<int32_t>(control_settings(c)[2].get());
	self.setting_608() = static_cast<int32_t>(control_settings(c)[3].get());
	self.setting_610() = static_cast<int32_t>(control_setting_defaults(c)[1].get());
	self.pressed_at() = 0;
	self.min_press() = control_settings(c)[4].get();
	return self;
}
CIV3_ADAPTER(control_construct, civ3::ui::control_construct);

// The reset (Window::reset_slot): the cursor refreshed, the defaults again and
// the text and tooltip freed.
uint32_t civ3::ui::control_reset(rc::Cpu& c, const civ3::Control self) {
	civ3::direct<eng::form_reset>(c, self.form());
	self.unknown_5ec() = control_defaults(c)[0].get();
	self.unknown_5f0() = control_defaults(c)[1].get();
	self.unknown_574() = 0;
	self.hovered() = 0;
	self.pressed() = 0;
	self.id() = 0;
	self.repeat_delay() = -1;
	self.repeat_interval() = -1;
	self.quiet() = 0;
	self.click_callback() = nullptr;
	self.press_callback() = nullptr;
	self.setting_60c() = static_cast<int32_t>(control_setting_defaults(c)[0].get());
	self.setting_5fc() = static_cast<int32_t>(control_settings(c)[0].get());
	self.setting_600() = static_cast<int32_t>(control_settings(c)[1].get());
	self.setting_604() = static_cast<int32_t>(control_settings(c)[2].get());
	self.setting_608() = static_cast<int32_t>(control_settings(c)[3].get());
	self.setting_610() = static_cast<int32_t>(control_setting_defaults(c)[1].get());
	self.pressed_at() = 0;
	self.min_press() = control_settings(c)[4].get();
	if (self.text()) {
		civ3::direct<crt::free>(c, civ3::gaddr<void>(self.text().get()));
		self.text() = nullptr;
	}
	if (self.tooltip()) {
		civ3::direct<crt::free>(c, civ3::gaddr<void>(self.tooltip().get()));
		self.tooltip() = nullptr;
	}
	self.group() = 0;
	return 0;
}
CIV3_ADAPTER(control_reset, civ3::ui::control_reset);

// The control's destructor: its reset, its timers' and its form's.
uint32_t civ3::ui::button_base_destruct(rc::Cpu& c, const civ3::Control self) {
	self.form().window().vtable() = CIV3_VTABLE(control_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(control_part_vtable);
	civ3::direct<civ3::ui::control_reset>(c, self);
	civ3::direct<eng::timer_destruct>(c, self.repeat_timer());
	civ3::direct<eng::timer_destruct>(c, self.hover_timer());
	return civ3::direct<eng::form_destruct>(c, self.form());
}
CIV3_ADAPTER(button_base_destruct, civ3::ui::button_base_destruct);

civ3::Control civ3::ui::control_delete(rc::Cpu& c, Control self, uint32_t flags) {
	direct<button_base_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}
CIV3_ADAPTER(control_delete, civ3::ui::control_delete);

// The surface part's slot 3 adjusts to the enclosing control.
civ3::Control civ3::ui::control_part_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return direct<control_delete>(c, Form::from_surface(surface).as<Control>(), flags);
}
CIV3_ADAPTER(control_part_delete, civ3::ui::control_part_delete);

// ------------------------------------------------------------ text and defaults

// The surface's text styles 0 to 2 (normal, braces, brackets) in the
// palette of the controls, once the control is in a parent.
uint32_t civ3::ui::button_set_text_style0(rc::Cpu& c, Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	if (!parent_of(c, self)) return 0;
	const Surface surface = self.form().surface();
	direct<eng::surface_set_palette>(c, surface, *button_palette(c));
	direct<eng::surface_set_style0>(c, surface, colour, shadow, dx, dy);
	return previous_result(c);
}
CIV3_ADAPTER(button_set_text_style0, civ3::ui::button_set_text_style0);
uint32_t civ3::ui::button_set_text_style1(rc::Cpu& c, Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	if (!parent_of(c, self)) return 0;
	const Surface surface = self.form().surface();
	direct<eng::surface_set_palette>(c, surface, *button_palette(c));
	direct<eng::surface_set_style_braces>(c, surface, colour, shadow, dx, dy);
	return previous_result(c);
}
CIV3_ADAPTER(button_set_text_style1, civ3::ui::button_set_text_style1);
uint32_t civ3::ui::button_set_text_style2(rc::Cpu& c, Control self, uint32_t colour, uint32_t shadow, int32_t dx, int32_t dy) {
	if (!parent_of(c, self)) return 0;
	const Surface surface = self.form().surface();
	direct<eng::surface_set_palette>(c, surface, *button_palette(c));
	direct<eng::surface_set_style_brackets>(c, surface, colour, shadow, dx, dy);
	return previous_result(c);
}
CIV3_ADAPTER(button_set_text_style2, civ3::ui::button_set_text_style2);

// The buttons' default text style 0: colour, shadow colour and offsets.
int32_t civ3::ui::button_set_default_text_style(rc::Cpu& c, int32_t color, int32_t shadow, int32_t dx, int32_t dy) {
	button_text_colors(c)[0] = color;
	button_shadow_colors(c)[0] = shadow;
	button_shadow_dx(c)[0] = dx;
	button_shadow_dy(c)[0] = dy;
	return dy;
}
CIV3_ADAPTER(button_set_default_text_style, civ3::ui::button_set_default_text_style);

// The buttons' default fonts: 3 without a main font; the main one kept
// where its jgl font is missing.
uint32_t civ3::ui::button_set_default_fonts(rc::Cpu& c, DrawingFont main, gaddr<DrawingFont> hover, gaddr<DrawingFont> pressed) {
	if (!main) return 3;
	if (main.jgl_font()) button_fonts(c)[0].set(main);
	button_fonts(c)[1].set(hover);
	button_fonts(c)[2].set(pressed);
	return 0;
}
CIV3_ADAPTER(button_set_default_fonts, civ3::ui::button_set_default_fonts);

// The text, a copy in the heap (none for null): 0, or 4 without room.
uint32_t civ3::ui::button_set_text(rc::Cpu& c, Control self, gaddr<const char> text) {
	if (self.text()) {
		civ3::direct<crt::free>(c, civ3::gaddr<void>(self.text().get()));
		self.text() = nullptr;
	}
	if (!text) return 0;
	const Bytes source(c, text);
	const uint32_t size = static_cast<uint32_t>(source.str().size()) + 1;
	self.text().set(civ3::direct<crt::malloc>(c, size).as<int8_t>());
	if (!self.text()) return 4;
	Bytes(self.text()).copy(source, size);
	return 0;
}

CIV3_ADAPTER(button_set_text, civ3::ui::button_set_text);

// The static initializer of a word that nothing else reads.
void civ3::ui::control_static_init(rc::Cpu& c) {
	control_static_word(c) = 0;
	return;
}
CIV3_ADAPTER(control_static_init, civ3::ui::control_static_init);

// ------------------------------------------------------------ input

// The pointer moved to x, y: a drag while it holds the press, else its
// entering (the hover's sound, the parent told, the tooltip's timer or the
// tooltip) or leaving.
uint32_t civ3::ui::button_mouse_move(rc::Cpu& c, Button self, int32_t x, int32_t y) {
	const Control control = self.control();
	if (civ3::same_place(pointer_window(c), self)) return direct<button_drag>(c, control, x, y);
	const UiRect rect = Frame(c).local<UiRect>(0x10);
	own_area(c, control, rect, 0x18);
	const bool inside = contains(c, x, y, rect, 0x18);
	if (!inside) {
		if (control.hovered() != 1) return previous_result(c);
		direct<eng::window_set_cursor>(c, control.form().window(), 0x7f00u);
		leave(c, control);
		return previous_result(c);
	}
	if (control.hovered()) return previous_result(c);
	if (const auto hook = button_hover_hook(c).get()) hook(c);
	control.hovered() = 1;
	tell_hook(c, control, hook_hover);
	const gaddr<const char> sound = self.sound().get().as<const char>();
	if (direct<eng::feedback_on>(c)) direct<eng::feedback_play>(c, sound);
	if (const Window parent = parent_of(c, control)) parent.button_hovered(c, control.id().get(), 1u);
	if (control.tooltip()) {
		const int32_t delay = self.unknown_630().get();
		if (delay) {
			direct<eng::timer_configure_method>(c, control.hover_timer(), civ3::timer_method<&button_timer>(), 0u, self, u32(delay), 5u);
			civ3::direct<eng::timer_start_window>(c, control.hover_timer());
			refresh(c, control);
			return previous_result(c);
		}
		direct<button_timer_event>(c, control, 0u);
	}
	refresh(c, control);
	return previous_result(c);
}
CIV3_ADAPTER(button_mouse_move, civ3::ui::button_mouse_move);

// The pointer left: passed on (slot 0x6c) while it holds the press.
uint32_t civ3::ui::button_mouse_leave(rc::Cpu& c, Control self, int32_t x, int32_t y) {
	if (civ3::same_place(pointer_window(c), self) && window_system(c).left_pressed().get() == 1) {
		self.form().window().mouse_move(c, u32(x), u32(y));
		return previous_result(c);
	}
	if (self.hovered() == 1) leave(c, self);
	return previous_result(c);
}
CIV3_ADAPTER(button_mouse_leave, civ3::ui::button_mouse_leave);

// The press: the window holding the input, then the first press told (and
// its repeat started), or a press again noted with its time, told, and its
// repeat started where the parent asks for one, and the press callback.
void civ3::ui::button_press(rc::Cpu& c, const civ3::Control self, uint32_t, uint32_t) {
	const auto input = window_system(c);
	if (!input.input_holder()) {
		input.input_holder() = self.form().window();
		input.secondary_input_holder() = nullptr;
	}
	civ3::direct<eng::tooltip_hide>(c);
	if (!self.pressed()) {
		self.pressed() = 1;
		tell_hook(c, self, hook_press);
		parent_of(c, self).button_pressed(c, self.id().get());
		refresh(c, self);
		if (self.repeat_delay() == -1) return;
		start_repeat(c, self, 1, self.repeat_delay(), true);
		return;
	}
	self.pressed_at() = platform::timer::milliseconds(c);
	civ3::ui::window_handling(c) = parent_of(c, self);
	if (!self.quiet()) {
		tell_hook(c, self, hook_repeat);
		const uint32_t again = parent_of(c, self).button_repeated(c, self.id().get());
		if (again && self.repeat_delay() != -1) start_repeat(c, self, 1, self.repeat_delay(), true);
	}
	if (const civ3::Code<void(int32_t)> press = self.press_callback(); press) press(c, self.id());
	return;
}
CIV3_ADAPTER(button_press, civ3::ui::button_press);

// The release: the input let go, the repeat stopped, the press held for its
// least time (the thread sleeps the rest), and the release told.
void civ3::ui::button_release(rc::Cpu& c, const civ3::Control self, uint32_t, uint32_t) {
	release_input(c, self);
	if (!parent_of(c, self)) return;
	civ3::direct<eng::timer_stop>(c, self.repeat_timer());
	const uint32_t held = platform::timer::milliseconds(c) - self.pressed_at();
	if (held < self.min_press()) platform::timer::sleep(c, self.min_press() - held);
	if (self.pressed() != 1) return;
	self.pressed() = 0;
	tell_hook(c, self, hook_release);
	parent_of(c, self).button_released(c, self.id().get());
	refresh(c, self);
	return;
}
CIV3_ADAPTER(button_release, civ3::ui::button_release);

// A virtual method that does nothing and returns 0, of two arguments.
uint32_t civ3::ui::control_ignore(rc::Cpu& c, uint32_t, uint32_t, uint32_t) {
	(void)c;
	return 0;
}
CIV3_ADAPTER(control_ignore, civ3::ui::control_ignore);

// The pointer's message passed on (slot 0x6c) while the control holds the
// press.
uint32_t civ3::ui::button_forward_held(rc::Cpu& c, Control self, int32_t x, int32_t y) {
	if (civ3::same_place(pointer_window(c), self) && window_system(c).left_pressed().get() == 1) {
		self.form().window().mouse_move(c, u32(x), u32(y));
		return previous_result(c);
	}
	return previous_result(c);
}
CIV3_ADAPTER(button_forward_held, civ3::ui::button_forward_held);

// The drag of a held press: leaving the control lets go of the press (and
// tells it), coming back presses it again (its repeat started) and moving
// within it passes the move on (slot 0x78) while the primary button is down.
uint32_t civ3::ui::button_drag(rc::Cpu& c, Control self, int32_t x, int32_t y) {
	const UiRect rect = Frame(c).local<UiRect>(0x10);
	own_area(c, self, rect, 0x1c);
	if (!civ3::same_place(pointer_window(c), self) || !window_system(c).left_pressed().get()) return previous_result(c);
	const bool inside = contains(c, x, y, rect, 0x1c);
	if (!inside && self.pressed() == 1) {
		civ3::direct<eng::timer_stop>(c, self.repeat_timer());
		self.pressed() = 0;
		tell_hook(c, self, hook_release);
		parent_of(c, self).button_released(c, self.id().get());
		refresh(c, self);
		return previous_result(c);
	}
	if (!inside) return previous_result(c);
	if (self.pressed()) {
		if (direct<eng::engine_primary_mouse_down>(c))
			return self.form().window().left_button_down(c, x, y);
		return previous_result(c);
	}
	if (self.repeat_delay() != -1) start_repeat(c, self, 1, self.repeat_delay(), false);
	self.pressed() = 1;
	tell_hook(c, self, hook_press);
	parent_of(c, self).button_pressed(c, self.id().get());
	refresh(c, self);
	return previous_result(c);
}
CIV3_ADAPTER(button_drag, civ3::ui::button_drag);

// The tooltip shown now, for a control that has one.
uint32_t civ3::ui::button_show_tip_now(rc::Cpu& c, Control self, int32_t, int32_t) {
	if (self.tooltip()) direct<button_timer_event>(c, self, 0u);
	return previous_result(c);
}
CIV3_ADAPTER(button_show_tip_now, civ3::ui::button_show_tip_now);

// The click: the input let go, then (unless quiet) the callbacks of the
// ids -1 and -2, the hook, the group's choice and the parent told; the
// click callback, and the press ended.
void civ3::ui::button_click(rc::Cpu& c, const civ3::Control self, uint32_t, uint32_t) {
	release_input(c, self);
	civ3::ui::window_handling(c) = parent_of(c, self);
	if (!self.quiet()) {
		const int32_t id = self.id();
		const Code<void()> hook = id == -1 ? ok_click_hook(c).get()
		                         : id == -2 ? cancel_click_hook(c).get() : Code<void()>(nullptr);
		if (hook) hook(c);
		tell_hook(c, self, hook_click);
		// The original first asks the button's radio group, where it has
		// one; nothing gives a button one.
		parent_of(c, self).invoke_button(c, self.id().get());
	}
	if (const civ3::Code<void(int32_t)> click = self.click_callback(); click) click(c, self.id());
	if (self.pressed() == 1) {
		self.pressed() = 0;
		refresh(c, self);
	}
	return;
}
CIV3_ADAPTER(button_click, civ3::ui::button_click);

// The refresh (slot 0x124), of one argument.
uint32_t civ3::ui::control_refresh1(rc::Cpu& c, Control self, uint32_t) { return self.form().window().refresh(c); }
CIV3_ADAPTER(control_refresh1, civ3::ui::control_refresh1);

// The timers' callback (event, control).
uint32_t civ3::ui::button_timer(rc::Cpu& c, uint32_t event, Control receiver) {
	if (const Control self = receiver) return direct<button_timer_event>(c, self, event);
	return previous_result(c);
}
CIV3_ADAPTER(button_timer, civ3::ui::button_timer);

// A timer's event: 0 shows the tooltip at the control's place on the
// screen, if it is shown; 1 starts the repeat; others repeat the press
// (slot 0x78 at 0, 0).
uint32_t civ3::ui::button_timer_event(rc::Cpu& c, Control self, uint32_t event) {
	if (event == 0) {
		civ3::direct<eng::timer_stop>(c, self.hover_timer());
		if (!direct<eng::window_shown>(c, self.form().window())) return previous_result(c);
		if (!self.tooltip()) return previous_result(c);
		// The point that window_to_screen moves: x a local, y the argument's
		// slot; the rectangle a local whose address the tooltip takes.
		const Frame frame(c);
		const Local<int32_t> x = frame.local<int32_t>(0x14), y = frame.arg<int32_t>(0);
		const UiRect rect = frame.local<UiRect>(0x10);
		const Window window = self.form().window();
		rect.left() = window.area_left();
		rect.top() = window.area_top();
		rect.right() = window.area_right();
		rect.bottom() = window.area_bottom();
		x.set(0);
		y.set(0);
		direct_at<eng::window_to_screen>(c, 0x1c, window, x.ptr(), y.ptr());
		const int32_t dx = x.get() - rect.left();
		const int32_t dy = y.get() - rect.top();
		rect.left() += dx;
		rect.top() += dy;
		rect.right() += dx;
		rect.bottom() += dy;
		direct_at<eng::window_show_tip>(c, 0x1c, window, self.tooltip().get().as<char>(), rect);
		return previous_result(c);
	}
	if (event == 1) {
		start_repeat(c, self, 2, self.repeat_interval() > 0 ? self.repeat_interval() : self.repeat_delay(), false);
		return previous_result(c);
	}
	return self.form().window().left_button_down(c, 0, 0);
}
CIV3_ADAPTER(button_timer_event, civ3::ui::button_timer_event);

// The state (unknown_578), which a radio group sets: refreshed and the
// parent told when it changes.
void civ3::ui::control_set_state(rc::Cpu& c, const civ3::Control self, const int32_t value) {
	if (value == self.unknown_578()) return;
	self.unknown_578() = value;
	refresh(c, self);
	if (const Window parent = parent_of(c, self)) parent.button_state(c, self.id().get(), value);
	return;
}
CIV3_ADAPTER(control_set_state, civ3::ui::control_set_state);

// ------------------------------------------------------------ the draw

namespace {

// The button's frame: its locals as the original's frame has them (the
// rectangle at -0x2e0, a surface of its own at -0x2c4), and its calls
// below them.
constexpr uint32_t draw_depth = 0x2f4;

enum FramePiece : uint32_t { left, right, top, bottom, top_left, top_right, bottom_left, bottom_right, centre };

struct Draw {
	rc::Cpu& c;
	const Button button;
	const civ3::Surface surface;
	const civ3::UiRect rect;

	int32_t width() const {
		const civ3::JglSurface drawing = civ3::drawing_surface(c, surface);
		return drawing ? static_cast<int32_t>(drawing.width_at(c, draw_depth)) : 0;
	}
	int32_t height() const {
		const civ3::JglSurface drawing = civ3::drawing_surface(c, surface);
		return drawing ? static_cast<int32_t>(drawing.height_at(c, draw_depth)) : 0;
	}
	civ3::Sprite sprite(FramePiece piece, uint32_t state) const { return *button.piece_sprites()[piece][state]; }
	static int32_t w_of(const rc::Cpu&, civ3::Sprite sprite) { return sprite.width(); }
	static int32_t h_of(const rc::Cpu&, civ3::Sprite sprite) { return sprite.height(); }
	void draw(civ3::Sprite sprite, int32_t x, int32_t y) {
		civ3::direct_at<eng::sprite_draw>(c, draw_depth, sprite, surface, u32(x), u32(y), civ3::Palette::none(c));
	}
	void tile(civ3::Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<eng::surface_tile_sprite>(c, draw_depth, surface, sprite, 0u, 0u, u32(x), u32(y), u32(w), u32(h));
	}
	void frame(uint32_t light, uint32_t dark) {
		civ3::direct_at<eng::surface_draw_frame_rect>(c, draw_depth, surface, rect.as<civ3::Clip>(), light, dark);
	}
	void inset() {
		rect.left() += 1;
		rect.top() += 1;
		rect.right() -= 1;
		rect.bottom() -= 1;
	}
};

// The nine pieces of a framed button (its sprite tables by state, of
// corners, edges and the centre), as many as it has.
void draw_pieces(Draw& d, uint32_t st) {
	rc::Cpu& c = d.c;
	const auto s = [&](FramePiece part) { return d.sprite(part, st); };
	d.draw(s(top_left), 0, 0);
	int32_t pieces = 1;
	if (s(top_right)) {
		pieces = 2;
		d.draw(s(top_right), d.width() - Draw::w_of(c, s(top_right)), 0);
	}
	if (s(bottom_left)) {
		++pieces;
		d.draw(s(bottom_left), 0, d.height() - Draw::h_of(c, s(bottom_left)));
	}
	if (s(bottom_right)) {
		++pieces;
		const int32_t h = d.height();
		const int32_t w = d.width();
		d.draw(s(bottom_right), w - Draw::w_of(c, s(bottom_right)), h - Draw::h_of(c, s(bottom_right)));
	}
	if (s(left) && s(top_left) && s(bottom_left)) {
		++pieces;
		const int32_t h = d.height();
		d.tile(s(left), 0, Draw::h_of(c, s(top_left)), Draw::w_of(c, s(left)),
		       h - Draw::h_of(c, s(bottom_left)) - Draw::h_of(c, s(top_left)));
	}
	if (s(right) && s(top_right) && s(bottom_right)) {
		++pieces;
		const int32_t h = d.height();
		const int32_t w = d.width();
		d.tile(s(right), w - Draw::w_of(c, s(right)), Draw::h_of(c, s(top_right)), Draw::w_of(c, s(right)),
		       h - Draw::h_of(c, s(bottom_right)) - Draw::h_of(c, s(top_right)));
	}
	if (s(top) && s(top_left) && s(top_right)) {
		++pieces;
		const int32_t w = d.width();
		d.tile(s(top), Draw::w_of(c, s(top_left)), 0,
		       w - Draw::w_of(c, s(top_right)) - Draw::w_of(c, s(top_left)), Draw::h_of(c, s(top)));
	}
	if (s(bottom) && s(bottom_left) && s(bottom_right)) {
		++pieces;
		const int32_t w = d.width();
		const int32_t h = d.height();
		d.tile(s(bottom), Draw::w_of(c, s(bottom_left)), h - Draw::h_of(c, s(bottom)),
		       w - Draw::w_of(c, s(bottom_left)) - Draw::w_of(c, s(bottom_right)), Draw::h_of(c, s(bottom)));
	}
	if (s(centre) && pieces == 8) {
		const int32_t h = d.height();
		const int32_t w = d.width();
		// Its x is the right edge's width, as the original has it.
		d.tile(s(centre), Draw::w_of(c, s(right)), Draw::h_of(c, s(top)),
		       w - Draw::w_of(c, s(left)) - Draw::w_of(c, s(right)),
		       h - Draw::h_of(c, s(bottom)) - Draw::h_of(c, s(top)));
	}
}

} // namespace

// The draw: the background (a picture of the state, blended through the
// alpha sprite where it has one; a fill of the state's colour; the nine
// pieces of a frame; or frame lines), then the text, centred, cut with
// "..." where it does not fit, unless the parent draws it (its slot 0x14).
uint32_t civ3::ui::button_draw(rc::Cpu& c, Button button) {
	const Control self = button.control();
	const Window parent = parent_of(c, self);
	window_handling(c) = parent;
	if (!parent) return previous_result(c);
	if (const JglObject graphics = *jgl_object_ptr(c)) graphics.set_sprite_scale(c, 1u, 1u, 1u);
	const Frame frame(c);
	Draw d{c, button, self.form().surface(), frame.local<UiRect>(0x2e0)};
	direct_at<eng::surface_set_palette>(c, draw_depth, d.surface, *button_palette(c));
	const eng::WindowSurface drawing = civ3::cast<eng::WindowSurface>(c, d.surface.jgl_surface().get());
	if (drawing) drawing.get_bounds_at(c, draw_depth, d.rect);
	const uint32_t clear = drawing ? civ3::cast<eng::WindowSurface>(c, d.surface.jgl_surface().get()).clear_colour_at(c, draw_depth) : 0xff;
	direct_at<eng::form_clear>(c, draw_depth, self.form(), clear);
	int32_t st = button.unknown_634();
	if (st < 0 || st >= 3) {
		if (self.pressed() || self.unknown_578()) st = 2;
		else st = self.hovered() != 0 ? 1 : 0;
	}
	const uint32_t s = static_cast<uint32_t>(st);
	if (const Sprite picture = *button.images()[s]) {
		const Sprite alpha(c, button.alpha());
		const Surface canvas(c, button.unknown_664());
		if (alpha && canvas) {
			// The background behind the button, copied into a surface of its
			// own, then the picture blended over it through the alpha.
			const Surface local = frame.local<Surface>(0x2c4);
			direct_at<eng::surface_construct>(c, draw_depth, local);
			const int32_t h0 = d.height(), w0 = d.width();
			direct_at<eng::surface_init>(c, draw_depth, local, u32(w0), u32(h0), 0x10u, 1u, 0u, 0u);
			const int32_t h1 = d.height(), w1 = d.width(), h2 = d.height(), w2 = d.width();
			const Window window = self.form().window();
			direct_at<eng::surface_copy_scaled>(c, draw_depth, canvas, local,
			                                   u32(window.area_left()), u32(window.area_top()), u32(w2), u32(h2),
			                                   0u, 0u, u32(w1), u32(h1));
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(c, picture);
			const int32_t w = d.width();
			direct_at<eng::sprite_draw_for_hud>(c, draw_depth, picture, alpha, local, d.surface,
			                                    u32((w - Draw::w_of(c, picture)) / 2), u32((h - ph) / 2), Palette::none(c));
			direct_at<eng::surface_destruct>(c, draw_depth, local);
		} else {
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(c, picture);
			const int32_t w = d.width();
			d.draw(picture, (w - Draw::w_of(c, picture)) / 2, (h - ph) / 2);
		}
	} else if (const SurfaceFrame color = *button.state_fills()[s]) {
		direct_at<eng::surface_draw_sprite_frame>(c, draw_depth, d.surface, d.rect.as<Clip>(), color);
	} else if (d.sprite(top_left, s)) {
		draw_pieces(d, s);
	} else {
		int32_t drawn = 0;
		const uint32_t outline = u32(self.setting_60c());
		if (outline != 0xffffffff) {
			d.frame(outline, outline);
			d.inset();
			const uint32_t flags = parent.flags();
			if (!(flags & 0x1000) && direct_at<eng::window_is_focused>(c, draw_depth, self.form().window())) {
				d.frame(u32(self.setting_60c()), u32(self.setting_60c()));
				d.inset();
				drawn = 1;
			}
		}
		const bool pressed = self.pressed() != 0;
		for (; drawn < self.setting_608(); ++drawn) {
			const uint32_t light = u32(self.setting_600()), dark = u32(self.setting_604());
			d.frame(pressed ? dark : light, pressed ? light : dark);
			d.inset();
		}
		if (pressed) {
			const int32_t k = self.setting_608();
			d.rect.left() += k;
			d.rect.top() += k;
			d.rect.right() += k;
			d.rect.bottom() += k;
		}
	}
	const gaddr<const char> text = self.text().get().as<const char>();
	if (!text || !Bytes(c, text).at<uint8_t>(0).get()) return previous_result(c);
	if (const int32_t style = button.unknown_63c()[s]; style >= 0)
		direct_at<button_set_text_style0>(c, draw_depth, self, u32(style), 0xffffffffu, 1, 1);
	const Window text_parent = parent_of(c, self);
	if (!text_parent) return previous_result(c);
	if (text_parent.draw_button_text_at(c, draw_depth, self.form().window(), self.text().get().as<const char>(), self.id().get()))
		return previous_result(c);
	if (s == 2) {
		const int32_t dx = static_cast<int32_t>(self.unknown_5ec()), dy = static_cast<int32_t>(self.unknown_5f0());
		d.rect.left() += dx;
		d.rect.top() += dy;
		d.rect.right() += dx;
		d.rect.bottom() += dy;
	}
	const int32_t height = static_cast<int32_t>(direct_at<eng::surface_wrap>(
		c, draw_depth, d.surface, self.text().get().as<const char>(), d.rect.right() - d.rect.left() - 6,
		gaddr<gaddr<const char>>(nullptr), gaddr<uint32_t>(nullptr)));
	const int32_t line = static_cast<int32_t>(direct_at<eng::surface_line_height>(c, draw_depth, d.surface));
	const int32_t base = static_cast<int32_t>(direct_at<eng::surface_baseline_height>(c, draw_depth, d.surface));
	const int32_t top = d.rect.top();
	const int32_t y = (d.rect.bottom() - top - (height - line + base)) / 2 + top;
	if (y >= 0) {
		bool fits = d.surface.lines() >= 2;
		if (!fits) {
			const int32_t room = d.rect.right() - d.rect.left() - 6;
			const int32_t width = static_cast<int32_t>(
				direct_at<eng::surface_text_width>(c, draw_depth, d.surface, self.text().get().as<const char>()));
			fits = width <= room;
		}
		if (fits) {
			const int32_t left = d.rect.left();
			return direct_at<eng::surface_draw_text_fit>(c, draw_depth, d.surface, self.text().get().as<const char>(),
			                                             left + 3, y, d.rect.right() - left - 6);
		}
	}
	// Too long: the text cut at the room less "...", then "..." after it.
	d.rect.left() += 3;
	d.rect.right() -= 3;
	const gaddr<const char> ellipsis = source_literals::str_ellipsis.ptr();
	const int32_t dots = static_cast<int32_t>(direct_at<eng::surface_text_width>(c, draw_depth, d.surface, ellipsis));
	d.rect.right() = d.rect.right() - dots;
	const Clip clip = d.rect.as<Clip>();
	direct_at<eng::surface_set_clip>(c, draw_depth, d.surface, clip);
	if (const gaddr<const char> line_text = self.text().get().as<const char>(); line_text)
		direct_at<eng::surface_draw_text_left_in_rect>(c, draw_depth, d.surface, line_text, clip,
		                                             static_cast<int32_t>(Bytes(c, line_text).str().size()));
	if (const JglSurface surface = drawing_surface(c, d.surface)) surface.reset_clip_at(c, draw_depth);
	const int32_t span = d.rect.right() - d.rect.left();
	d.rect.right() = d.rect.right() + span;
	d.rect.left() = d.rect.left() + span;
	return direct_at<eng::surface_draw_text_left_in_rect>(c, draw_depth, d.surface, ellipsis, clip, 3);
}
CIV3_ADAPTER(button_draw, civ3::ui::button_draw);

// The control's close (its window's slot 8, also the button's and the city
// screen's production button's: control_vtable, button_vtable and
// city_production_button_vtable hold it): its press let go unless it is of
// a radio group, then the window's close.
uint32_t civ3::ui::control_close(rc::Cpu& c, const civ3::Control control) {
	if (!control.group()) control.pressed() = 0;
	civ3::direct<civ3::ui::window_close>(c, control.form().window());
	return civ3::previous_result(c);
}
CIV3_ADAPTER(control_close, civ3::ui::control_close);
