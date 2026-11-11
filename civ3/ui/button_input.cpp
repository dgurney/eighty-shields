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
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"

#include <cstring>

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(timer_stop);
CIV3_HAND_WRITTEN(timer_configure_method);
CIV3_HAND_WRITTEN(timer_start_window);
CIV3_HAND_WRITTEN(timer_set_method);
CIV3_HAND_WRITTEN(timer_set_window);
CIV3_HAND_WRITTEN(cursor_refresh);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(engine_primary_mouse_down);
CIV3_HAND_WRITTEN(surface_set_palette);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style_braces);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(feedback_on);
CIV3_HAND_WRITTEN(feedback_play);
CIV3_HAND_WRITTEN(control_reset);
CIV3_HAND_WRITTEN(button_base_destruct);
CIV3_HAND_WRITTEN(control_delete);
CIV3_HAND_WRITTEN(button_drag);
CIV3_HAND_WRITTEN(button_timer_event);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_show_tip);
CIV3_HAND_WRITTEN(tooltip_hide);

namespace {

using civ3::Control;
using civ3::Window;
namespace ws = civ3::ui::window_state;
namespace crt = civ3::crt;

uint32_t state(const rc::Cpu& c, uint32_t at) { return rc::rd32(c.mem, civ3::globals::ui_defaults + at); }
void set_state(rc::Cpu& c, uint32_t at, uint32_t v) { rc::wr32(c.mem, civ3::globals::ui_defaults + at, v); }

// The window that holds the pointer: the hovered one, or its second.
uint32_t pointer_window(const rc::Cpu& c) {
	const uint32_t w = state(c, ws::hovered_window);
	return w ? w : state(c, ws::hovered_window2);
}

uint32_t parent_of(const Control& self) { return self.form().window().parent(); }

// The parent's event hook `k`, told through its slot 0x1c, if it has one.
// The callers read the parent without testing it.
void tell_hook(rc::Cpu& c, const Control& self, uint32_t k) {
	const uint32_t hook = rc::rd32(c.mem, parent_of(self) + offsetof(civ3::WindowLayout, event_hooks) + 4 * k);
	if (hook) civ3::call_virtual(c, hook, 0x1c);
}
constexpr uint32_t hook_hover = 14, hook_repeat = 24, hook_release = 25, hook_press = 26, hook_click = 27;

void tell_parent(rc::Cpu& c, const Control& self, uint32_t slot, std::initializer_list<uint32_t> args) {
	civ3::call_virtual(c, parent_of(self), slot, args);
}

void refresh(rc::Cpu& c, const Control& self) { civ3::call_virtual(c, self.addr, Window::refresh); }

// The control's area in its own coordinates, from its jgl surface's
// rectangle (whose origin it moves to 0, 0), in the local at `rect`.
void own_area(rc::Cpu& c, const Control& self, uint32_t rect, uint32_t depth) {
	const uint32_t surface = rc::rd32(c.mem, self.addr + 0x278);
	if (surface) civ3::virtual_at(c, depth, surface, 0xd0, {rect});
	const civ3::UiRect r(c, rect);
	const int32_t left = r.left(), top = r.top();
	r.left() = 0;
	r.top() = 0;
	r.right() = r.right() - left;
	r.bottom() = r.bottom() - top;
}

bool contains(rc::Cpu& c, int32_t x, int32_t y, uint32_t rect, uint32_t depth) {
	return civ3::direct_at<civ3::ui::rect_contains>(c, depth, x, y, civ3::UiRect(c, rect));
}

// The pointer has left: the hover's timer and tooltip gone, and the parent
// told.
void leave(rc::Cpu& c, const Control& self) {
	civ3::call_method(c, civ3_timer_stop, self.hover_timer().addr);
	if (self.tooltip()) civ3::call(c, civ3_tooltip_hide);
	self.hovered() = 0;
	if (parent_of(self)) tell_parent(c, self, 0xc4, {static_cast<uint32_t>(self.id().get()), 0});
	refresh(c, self);
}

// The press's end in the window that holds the input.
void release_input(rc::Cpu& c, const Control& self) {
	if (state(c, ws::input) == self.addr) {
		set_state(c, ws::input, 0);
		civ3::call_virtual(c, self.addr, 0x10);
	}
	if (state(c, ws::input2) == self.addr) set_state(c, ws::input2, 0);
}

void start_repeat(rc::Cpu& c, const Control& self, uint32_t event, int32_t delay, bool window) {
	civ3::call_method(c, window ? civ3_timer_set_window : civ3_timer_set_method, self.repeat_timer().addr,
	                  {civ3::entries::button_timer, event, self.addr, static_cast<uint32_t>(delay), 5});
}

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

} // namespace

// ------------------------------------------------------------ the base

// The control's constructor: its form, its two timers and its defaults.
CIV3_THISCALL(control_construct, 0) {
	const Control self(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, self.addr);
	civ3::call_method(c, civ3_timer_construct, self.hover_timer().addr);
	civ3::call_method(c, civ3_timer_construct, self.repeat_timer().addr);
	self.form().window().vtable() = civ3::globals::control_vtable;
	self.form().surface().vtable() = civ3::globals::control_part_vtable;
	self.unknown_5ec() = rc::rd32(c.mem, civ3::globals::control_defaults);
	self.unknown_5f0() = rc::rd32(c.mem, civ3::globals::control_defaults + 4);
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
	self.click_callback() = 0;
	self.press_callback() = 0;
	self.setting_60c() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_setting_defaults));
	self.setting_5fc() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings));
	self.setting_600() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings + 4));
	self.setting_604() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings + 8));
	self.setting_608() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings + 0xc));
	self.setting_610() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_setting_defaults + 4));
	self.pressed_at() = 0;
	self.min_press() = rc::rd32(c.mem, civ3::globals::control_settings + 0x10);
	return self.addr;
}

// The reset (Window::reset): the cursor refreshed, the defaults again and
// the text and tooltip freed.
CIV3_THISCALL(control_reset, 0) {
	const Control self(c, c.ecx);
	civ3::call(c, civ3_cursor_refresh);
	self.unknown_5ec() = rc::rd32(c.mem, civ3::globals::control_defaults);
	self.unknown_5f0() = rc::rd32(c.mem, civ3::globals::control_defaults + 4);
	self.unknown_574() = 0;
	self.hovered() = 0;
	self.pressed() = 0;
	self.id() = 0;
	self.repeat_delay() = -1;
	self.repeat_interval() = -1;
	self.quiet() = 0;
	self.click_callback() = 0;
	self.press_callback() = 0;
	self.setting_60c() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_setting_defaults));
	self.setting_5fc() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings));
	self.setting_600() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings + 4));
	self.setting_604() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings + 8));
	self.setting_608() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_settings + 0xc));
	self.setting_610() = static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::control_setting_defaults + 4));
	self.pressed_at() = 0;
	self.min_press() = rc::rd32(c.mem, civ3::globals::control_settings + 0x10);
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

// The control's destructor: its reset, its timers' and its form's.
CIV3_THISCALL(button_base_destruct, 0) {
	const Control self(c, c.ecx);
	self.form().window().vtable() = civ3::globals::control_vtable;
	self.form().surface().vtable() = civ3::globals::control_part_vtable;
	civ3::call_method(c, civ3_control_reset, self.addr);
	civ3::call_method(c, civ3_timer_destruct, self.repeat_timer().addr);
	civ3::call_method(c, civ3_timer_destruct, self.hover_timer().addr);
	return civ3::call_method(c, civ3_form_destruct, self.addr);
}

CIV3_THISCALL(control_delete, 1) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_button_base_destruct, self);
	if (A(0) & 1) civ3::direct<crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// The deleting destructor of its surface's vtable: the control's, at the
// control's address.
CIV3_THISCALL(control_part_delete, 1) {
	return civ3::call_method(c, civ3_control_delete, c.ecx - 0x274, {A(0)});
}

// ------------------------------------------------------------ text and defaults

// The surface's text styles 0 to 2 (normal, braces, brackets) in the
// palette of the controls, once the control is in a parent.
CIV3_THISCALL(button_set_text_style0, 4) {
	const Control self(c, c.ecx);
	if (!parent_of(self)) return 0;
	const uint32_t surface = self.form().surface().addr;
	civ3::call_method(c, civ3_surface_set_palette, surface, {rc::rd32(c.mem, civ3::globals::window_palette)});
	return civ3::call_method(c, civ3_surface_set_style0, surface, {A(0), A(1), A(2), A(3)});
}
CIV3_THISCALL(button_set_text_style1, 4) {
	const Control self(c, c.ecx);
	if (!parent_of(self)) return 0;
	const uint32_t surface = self.form().surface().addr;
	civ3::call_method(c, civ3_surface_set_palette, surface, {rc::rd32(c.mem, civ3::globals::window_palette)});
	return civ3::call_method(c, civ3_surface_set_style_braces, surface, {A(0), A(1), A(2), A(3)});
}
CIV3_THISCALL(button_set_text_style2, 4) {
	const Control self(c, c.ecx);
	if (!parent_of(self)) return 0;
	const uint32_t surface = self.form().surface().addr;
	civ3::call_method(c, civ3_surface_set_palette, surface, {rc::rd32(c.mem, civ3::globals::window_palette)});
	return civ3::call_method(c, civ3_surface_set_style_brackets, surface, {A(0), A(1), A(2), A(3)});
}

// The buttons' default text style 0: colour, shadow colour and offsets.
CIV3_CDECL(button_set_default_text_style) {
	rc::wr32(c.mem, civ3::globals::button_text_colors, A(0));
	rc::wr32(c.mem, civ3::globals::button_shadow_colors, A(1));
	rc::wr32(c.mem, civ3::globals::button_shadow_dx, A(2));
	rc::wr32(c.mem, civ3::globals::button_shadow_dy, A(3));
	return A(3);
}

// The buttons' default fonts: 3 without a main font; the main one kept
// where its jgl font is missing.
CIV3_CDECL(button_set_default_fonts) {
	const uint32_t main = A(0);
	if (!main) return 3;
	if (rc::rd32(c.mem, main + 4)) rc::wr32(c.mem, civ3::globals::button_fonts, main);
	rc::wr32(c.mem, civ3::globals::button_fonts + 4, A(1));
	rc::wr32(c.mem, civ3::globals::button_fonts + 8, A(2));
	return 0;
}

// The text, a copy in the heap (none for null): 0, or 4 without room.
CIV3_THISCALL(button_set_text, 1) {
	const Control self(c, c.ecx);
	if (self.text()) {
		civ3::direct<crt::free>(c, civ3::gaddr<void>(self.text().get()));
		self.text() = nullptr;
	}
	const uint32_t text = A(0);
	if (!text) return 0;
	const uint32_t size = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text))) + 1;
	self.text().set(civ3::direct<crt::malloc>(c, size).addr);
	if (!self.text()) return 4;
	std::memcpy(civ3::ptr(c, self.text().get()), civ3::ptr(c, text), size);
	return 0;
}

// The static initializer of a word that nothing else reads.
CIV3_CDECL(control_static_init) {
	rc::wr32(c.mem, civ3::globals::control_static_word, 0);
	return c.eax;
}

// ------------------------------------------------------------ input

// The pointer moved to x, y: a drag while it holds the press, else its
// entering (the hover's sound, the parent told, the tooltip's timer or the
// tooltip) or leaving.
CIV3_THISCALL(button_mouse_move, 2) {
	const Control self(c, c.ecx);
	const int32_t x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	if (pointer_window(c) == self.addr) return civ3::call_method(c, civ3_button_drag, self.addr, {A(0), A(1)});
	const uint32_t rect = c.esp - 0x10;
	own_area(c, self, rect, 0x18);
	const bool inside = contains(c, x, y, rect, 0x18);
	if (!inside) {
		if (self.hovered() != 1) return c.eax;
		civ3::call_method(c, civ3_window_set_cursor, self.addr, {0x7f00});
		leave(c, self);
		return c.eax;
	}
	if (self.hovered()) return c.eax;
	if (const uint32_t hook = state(c, ws::button_hover_hook)) civ3::call_indirect(c, hook);
	self.hovered() = 1;
	tell_hook(c, self, hook_hover);
	const uint32_t sound = self.addr + 0x638;
	const uint32_t name = rc::rd32(c.mem, sound);
	if (civ3::call(c, civ3_feedback_on)) civ3::call(c, civ3_feedback_play, {name});
	if (parent_of(self)) tell_parent(c, self, 0xc4, {u32(self.id()), 1});
	if (self.tooltip()) {
		const int32_t delay = static_cast<int32_t>(rc::rd32(c.mem, self.addr + 0x630));
		if (delay) {
			civ3::call_method(c, civ3_timer_configure_method, self.hover_timer().addr,
			                  {civ3::entries::button_timer, 0, self.addr, u32(delay), 5});
			civ3::call_method(c, civ3_timer_start_window, self.hover_timer().addr);
			refresh(c, self);
			return c.eax;
		}
		civ3::call_method(c, civ3_button_timer_event, self.addr, {0});
	}
	refresh(c, self);
	return c.eax;
}

// The pointer left: passed on (slot 0x6c) while it holds the press.
CIV3_THISCALL(button_mouse_leave, 2) {
	const Control self(c, c.ecx);
	if (pointer_window(c) == self.addr && state(c, ws::left_pressed) == 1)
		return civ3::call_virtual(c, self.addr, 0x6c, {A(0), A(1)});
	if (self.hovered() == 1) leave(c, self);
	return c.eax;
}

// The press: the window holding the input, then the first press told (and
// its repeat started), or a press again noted with its time, told, and its
// repeat started where the parent asks for one, and the press callback.
CIV3_THISCALL(button_press, 2) {
	const Control self(c, c.ecx);
	if (!state(c, ws::input)) {
		set_state(c, ws::input, self.addr);
		set_state(c, ws::input2, 0);
	}
	civ3::call(c, civ3_tooltip_hide);
	if (!self.pressed()) {
		self.pressed() = 1;
		tell_hook(c, self, hook_press);
		tell_parent(c, self, 0xd0, {u32(self.id())});
		refresh(c, self);
		if (self.repeat_delay() == -1) return c.eax;
		start_repeat(c, self, 1, self.repeat_delay(), true);
		return c.eax;
	}
	self.pressed_at() = civ3::call_import(c, civ3::imports::timeGetTime);
	rc::wr32(c.mem, civ3::globals::window_handling, parent_of(self));
	if (!self.quiet()) {
		tell_hook(c, self, hook_repeat);
		const uint32_t again = civ3::call_virtual(c, parent_of(self), 0xc8, {u32(self.id())});
		if (again && self.repeat_delay() != -1) start_repeat(c, self, 1, self.repeat_delay(), true);
	}
	if (self.press_callback()) civ3::call_indirect(c, self.press_callback(), {u32(self.id())});
	return c.eax;
}

// The release: the input let go, the repeat stopped, the press held for its
// least time (the thread sleeps the rest), and the release told.
CIV3_THISCALL(button_release, 2) {
	const Control self(c, c.ecx);
	release_input(c, self);
	if (!parent_of(self)) return c.eax;
	civ3::call_method(c, civ3_timer_stop, self.repeat_timer().addr);
	const uint32_t held = civ3::call_import(c, civ3::imports::timeGetTime) - self.pressed_at();
	if (held < self.min_press()) civ3::call_import(c, civ3::imports::Sleep, {self.min_press() - held});
	if (self.pressed() != 1) return c.eax;
	self.pressed() = 0;
	tell_hook(c, self, hook_release);
	tell_parent(c, self, 0xcc, {u32(self.id())});
	refresh(c, self);
	return c.eax;
}

// A virtual method that does nothing and returns 0, of two arguments.
CIV3_THISCALL(control_ignore, 2) {
	(void)c;
	return 0;
}

// The pointer's message passed on (slot 0x6c) while the control holds the
// press.
CIV3_THISCALL(button_forward_held, 2) {
	if (pointer_window(c) == c.ecx && state(c, ws::left_pressed) == 1)
		return civ3::call_virtual(c, c.ecx, 0x6c, {A(0), A(1)});
	return c.eax;
}

// The drag of a held press: leaving the control lets go of the press (and
// tells it), coming back presses it again (its repeat started) and moving
// within it passes the move on (slot 0x78) while the primary button is down.
CIV3_THISCALL(button_drag, 2) {
	const Control self(c, c.ecx);
	const int32_t x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1));
	const uint32_t rect = c.esp - 0x10;
	own_area(c, self, rect, 0x1c);
	if (pointer_window(c) != self.addr || !state(c, ws::left_pressed)) return c.eax;
	const bool inside = contains(c, x, y, rect, 0x1c);
	if (!inside && self.pressed() == 1) {
		civ3::call_method(c, civ3_timer_stop, self.repeat_timer().addr);
		self.pressed() = 0;
		tell_hook(c, self, hook_release);
		tell_parent(c, self, 0xcc, {u32(self.id())});
		refresh(c, self);
		return c.eax;
	}
	if (!inside) return c.eax;
	if (self.pressed()) {
		if (civ3::call_method(c, civ3_engine_primary_mouse_down, self.addr))
			return civ3::call_virtual(c, self.addr, 0x78, {A(0), A(1)});
		return c.eax;
	}
	if (self.repeat_delay() != -1) start_repeat(c, self, 1, self.repeat_delay(), false);
	self.pressed() = 1;
	tell_hook(c, self, hook_press);
	tell_parent(c, self, 0xd0, {u32(self.id())});
	refresh(c, self);
	return c.eax;
}

// The tooltip shown now, for a control that has one.
CIV3_THISCALL(button_show_tip_now, 2) {
	if (Control(c, c.ecx).tooltip()) civ3::call_method(c, civ3_button_timer_event, c.ecx, {0});
	return c.eax;
}

// The click: the input let go, then (unless quiet) the callbacks of the
// ids -1 and -2, the hook, the group's choice and the parent told; the
// click callback, and the press ended.
CIV3_THISCALL(button_click, 2) {
	const Control self(c, c.ecx);
	release_input(c, self);
	rc::wr32(c.mem, civ3::globals::window_handling, parent_of(self));
	if (!self.quiet()) {
		const int32_t id = self.id();
		const uint32_t hook = id == -1 ? state(c, ws::ok_click_hook)
		                    : id == -2 ? state(c, ws::cancel_click_hook) : 0;
		if (hook) civ3::call_indirect(c, hook);
		tell_hook(c, self, hook_click);
		// The original first asks the button's radio group, where it has
		// one; nothing gives a button one.
		tell_parent(c, self, 0xd4, {u32(self.id())});
	}
	if (self.click_callback()) civ3::call_indirect(c, self.click_callback(), {u32(self.id())});
	if (self.pressed() == 1) {
		self.pressed() = 0;
		refresh(c, self);
	}
	return c.eax;
}

// The refresh (slot 0x124), of one argument.
CIV3_THISCALL(control_refresh1, 1) { return civ3::call_virtual(c, c.ecx, Window::refresh); }

// The timers' callback (event, control).
CIV3_CDECL(button_timer) {
	if (A(1)) civ3::call_method(c, civ3_button_timer_event, A(1), {A(0)});
	return c.eax;
}

// A timer's event: 0 shows the tooltip at the control's place on the
// screen, if it is shown; 1 starts the repeat; others repeat the press
// (slot 0x78 at 0, 0).
CIV3_THISCALL(button_timer_event, 1) {
	const Control self(c, c.ecx);
	const uint32_t event = A(0);
	if (event == 0) {
		civ3::call_method(c, civ3_timer_stop, self.hover_timer().addr);
		if (!civ3::call_method(c, civ3_window_shown, self.addr)) return c.eax;
		if (!self.tooltip()) return c.eax;
		// The point that window_to_screen moves: x a local, y the argument's
		// slot; the rectangle a local whose address the tooltip takes.
		const uint32_t x = c.esp - 0x14, y = c.esp + 4;
		const civ3::UiRect rect(c, c.esp - 0x10);
		const civ3::UiRect area(c, self.addr + offsetof(civ3::WindowLayout, area_left));
		rect.left() = area.left();
		rect.top() = area.top();
		rect.right() = area.right();
		rect.bottom() = area.bottom();
		rc::wr32(c.mem, x, 0);
		rc::wr32(c.mem, y, 0);
		civ3::method_at(c, 0x1c, civ3_window_to_screen, self.addr, {x, y});
		const int32_t dx = static_cast<int32_t>(rc::rd32(c.mem, x)) - rect.left();
		const int32_t dy = static_cast<int32_t>(rc::rd32(c.mem, y)) - rect.top();
		rect.left() += dx;
		rect.top() += dy;
		rect.right() += dx;
		rect.bottom() += dy;
		return civ3::method_at(c, 0x1c, civ3_window_show_tip, self.addr,
		                       {static_cast<uint32_t>(self.tooltip().get()), rect.addr});
	}
	if (event == 1) {
		start_repeat(c, self, 2, self.repeat_interval() > 0 ? self.repeat_interval() : self.repeat_delay(), false);
		return c.eax;
	}
	return civ3::call_virtual(c, self.addr, 0x78, {0, 0});
}

// The state (unknown_578), which a radio group sets: refreshed and the
// parent told when it changes.
CIV3_THISCALL(control_set_state, 1) {
	const Control self(c, c.ecx);
	const int32_t value = static_cast<int32_t>(A(0));
	if (value == self.unknown_578()) return c.eax;
	self.unknown_578() = value;
	refresh(c, self);
	if (parent_of(self)) tell_parent(c, self, 0xd8, {u32(self.id()), u32(value)});
	return c.eax;
}

// ------------------------------------------------------------ the draw

CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_init);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_copy_scaled);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(sprite_draw_for_hud);
CIV3_HAND_WRITTEN(surface_tile_sprite);
CIV3_HAND_WRITTEN(surface_draw_frame_rect);
CIV3_HAND_WRITTEN(surface_wrap);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(window_is_focused);
CIV3_HAND_WRITTEN(button_set_text_style0);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(surface_draw_text_fit);

namespace {

// The button's frame: its locals as the original's frame has them (the
// rectangle at -0x2e0, a surface of its own at -0x2c4), and its calls
// below them.
constexpr uint32_t draw_depth = 0x2f4;

struct Draw {
	rc::Cpu& c;
	const Control self;
	const uint32_t surface;
	const civ3::UiRect rect;
	uint32_t entry;

	int32_t size(uint32_t slot) const {
		const uint32_t jsurface = rc::rd32(c.mem, surface + 4);
		return jsurface ? static_cast<int32_t>(civ3::virtual_at(c, draw_depth, jsurface, slot)) : 0;
	}
	int32_t width() const { return size(0xd8); }
	int32_t height() const { return size(0xdc); }
	uint32_t sprite(uint32_t at, uint32_t state) const { return rc::rd32(c.mem, self.addr + at + 4 * state); }
	static int32_t w_of(const rc::Cpu& c, uint32_t s) { return static_cast<int32_t>(rc::rd32(c.mem, s + 0x18)); }
	static int32_t h_of(const rc::Cpu& c, uint32_t s) { return static_cast<int32_t>(rc::rd32(c.mem, s + 0x1c)); }
	void draw(uint32_t s, int32_t x, int32_t y) {
		civ3::method_at(c, draw_depth, civ3_sprite_draw, s, {surface, u32(x), u32(y), 0});
	}
	void tile(uint32_t s, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::method_at(c, draw_depth, civ3_surface_tile_sprite, surface, {s, 0, 0, u32(x), u32(y), u32(w), u32(h)});
	}
	void frame(uint32_t a, uint32_t b) {
		civ3::method_at(c, draw_depth, civ3_surface_draw_frame_rect, surface, {rect.addr, a, b});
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
	constexpr uint32_t left = 0x668, right = 0x674, top = 0x680, bottom = 0x68c, top_left = 0x698;
	constexpr uint32_t top_right = 0x6a4, bottom_left = 0x6b0, bottom_right = 0x6bc, centre = 0x6c8;
	const auto s = [&](uint32_t at) { return d.sprite(at, st); };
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
CIV3_THISCALL(button_draw, 0) {
	const Control self(c, c.ecx);
	const uint32_t parent = parent_of(self);
	rc::wr32(c.mem, civ3::globals::window_handling, parent);
	if (!parent) return c.eax;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
	Draw d{c, self, self.form().surface().addr, civ3::UiRect(c, c.esp - 0x2e0), c.esp};
	civ3::method_at(c, draw_depth, civ3_surface_set_palette, d.surface, {rc::rd32(c.mem, civ3::globals::window_palette)});
	const uint32_t jsurface = rc::rd32(c.mem, d.surface + 4);
	if (jsurface) civ3::virtual_at(c, draw_depth, jsurface, 0xd0, {d.rect.addr});
	const uint32_t window_state = jsurface ? civ3::virtual_at(c, draw_depth, rc::rd32(c.mem, d.surface + 4), 0xc0) : 0xff;
	civ3::method_at(c, draw_depth, civ3_form_clear, self.addr, {window_state});
	int32_t st = static_cast<int32_t>(rc::rd32(c.mem, self.addr + 0x634));
	if (st < 0 || st >= 3) {
		if (self.pressed() || self.unknown_578()) st = 2;
		else st = self.hovered() != 0 ? 1 : 0;
	}
	const uint32_t s = static_cast<uint32_t>(st);
	if (const uint32_t picture = d.sprite(0x654, s)) {
		const uint32_t alpha = rc::rd32(c.mem, self.addr + 0x660), canvas = rc::rd32(c.mem, self.addr + 0x664);
		if (alpha && canvas) {
			// The background behind the button, copied into a surface of its
			// own, then the picture blended over it through the alpha.
			const uint32_t local = c.esp - 0x2c4;
			civ3::method_at(c, draw_depth, civ3_surface_construct, local);
			const int32_t h0 = d.height(), w0 = d.width();
			civ3::method_at(c, draw_depth, civ3_surface_init, local, {u32(w0), u32(h0), 0x10, 1, 0, 0});
			const int32_t h1 = d.height(), w1 = d.width(), h2 = d.height(), w2 = d.width();
			civ3::method_at(c, draw_depth, civ3_surface_copy_scaled, canvas,
			                {local, u32(static_cast<int32_t>(rc::rd32(c.mem, self.addr + 0x1ac))),
			                 u32(static_cast<int32_t>(rc::rd32(c.mem, self.addr + 0x1b0))), u32(w2), u32(h2), 0, 0,
			                 u32(w1), u32(h1)});
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(c, picture);
			const int32_t w = d.width();
			civ3::method_at(c, draw_depth, civ3_sprite_draw_for_hud, picture,
			                {alpha, local, d.surface, u32((w - Draw::w_of(c, picture)) / 2), u32((h - ph) / 2), 0});
			civ3::method_at(c, draw_depth, civ3_surface_destruct, local);
		} else {
			const int32_t h = d.height();
			const int32_t ph = Draw::h_of(c, picture);
			const int32_t w = d.width();
			d.draw(picture, (w - Draw::w_of(c, picture)) / 2, (h - ph) / 2);
		}
	} else if (const uint32_t color = d.sprite(0x648, s)) {
		civ3::method_at(c, draw_depth, civ3_surface_draw_sprite_frame, d.surface, {d.rect.addr, color});
	} else if (d.sprite(0x698, s)) {
		draw_pieces(d, s);
	} else {
		int32_t drawn = 0;
		const uint32_t outline = u32(self.setting_60c());
		if (outline != 0xffffffff) {
			d.frame(outline, outline);
			d.inset();
			const uint32_t flags = rc::rd32(c.mem, parent + 0x9c);
			if (!(flags & 0x1000) && civ3::method_at(c, draw_depth, civ3_window_is_focused, self.addr)) {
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
	const uint32_t text = self.text().get();
	if (!text || !rc::rd8(c.mem, text)) return c.eax;
	if (const int32_t style = static_cast<int32_t>(rc::rd32(c.mem, self.addr + 0x63c + 4 * s)); style >= 0)
		civ3::method_at(c, draw_depth, civ3_button_set_text_style0, self.addr, {u32(style), 0xffffffff, 1, 1});
	const uint32_t parent2 = parent_of(self);
	if (!parent2) return c.eax;
	if (civ3::virtual_at(c, draw_depth, parent2, 0x14, {self.addr, self.text().get(), u32(self.id())})) return c.eax;
	if (s == 2) {
		const int32_t dx = static_cast<int32_t>(self.unknown_5ec()), dy = static_cast<int32_t>(self.unknown_5f0());
		d.rect.left() += dx;
		d.rect.top() += dy;
		d.rect.right() += dx;
		d.rect.bottom() += dy;
	}
	const int32_t height = static_cast<int32_t>(civ3::method_at(
		c, draw_depth, civ3_surface_wrap, d.surface,
		{self.text().get(), u32(d.rect.right() - d.rect.left() - 6), 0, 0}));
	const int32_t line = static_cast<int32_t>(civ3::method_at(c, draw_depth, civ3_surface_line_height, d.surface));
	const int32_t base = static_cast<int32_t>(civ3::method_at(c, draw_depth, civ3_surface_baseline_height, d.surface));
	const int32_t top = d.rect.top();
	const int32_t y = (d.rect.bottom() - top - (height - line + base)) / 2 + top;
	if (y >= 0) {
		bool fits = rc::rd32(c.mem, d.surface + 0x1c) >= 2;
		if (!fits) {
			const int32_t room = d.rect.right() - d.rect.left() - 6;
			fits = static_cast<int32_t>(civ3::method_at(c, draw_depth, civ3_surface_text_width, d.surface,
			                                            {self.text().get()})) <= room;
		}
		if (fits) {
			const int32_t left = d.rect.left();
			return civ3::method_at(c, draw_depth, civ3_surface_draw_text_fit, d.surface,
			                       {self.text().get(), u32(left + 3), u32(y), u32(d.rect.right() - left - 6)});
		}
	}
	// Too long: the text cut at the room less "...", then "..." after it.
	d.rect.left() += 3;
	d.rect.right() -= 3;
	const int32_t dots = static_cast<int32_t>(
		civ3::method_at(c, draw_depth, civ3_surface_text_width, d.surface, {civ3::globals::str_ellipsis}));
	d.rect.right() = d.rect.right() - dots;
	civ3::method_at(c, draw_depth, civ3_surface_set_clip, d.surface, {d.rect.addr});
	if (const uint32_t t = self.text().get())
		civ3::method_at(c, draw_depth, civ3_surface_draw_text_left_in_rect, d.surface,
		                {t, d.rect.addr, static_cast<uint32_t>(std::strlen(civ3::ptr(c, t)))});
	if (const uint32_t js = rc::rd32(c.mem, d.surface + 4)) civ3::virtual_at(c, draw_depth, js, 0xc4);
	const int32_t span = d.rect.right() - d.rect.left();
	d.rect.right() = d.rect.right() + span;
	d.rect.left() = d.rect.left() + span;
	return civ3::method_at(c, draw_depth, civ3_surface_draw_text_left_in_rect, d.surface,
	                       {civ3::globals::str_ellipsis, d.rect.addr, 3});
}

// The control's close (its window's slot 8, also the button's and the city
// screen's production button's: control_vtable, button_vtable and
// city_production_button_vtable hold it): its press let go unless it is of
// a radio group, then the window's close.
CIV3_THISCALL(control_close, 0) {
	const civ3::Control control(c, c.ecx);
	if (!control.group()) control.pressed() = 0;
	civ3::direct<civ3::ui::window_close>(c, control.form().window());
	return c.eax;
}
