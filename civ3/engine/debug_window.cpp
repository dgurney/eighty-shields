// The debug window (0x00cccbd8, docs/re/engine-legacy.md, "The debug
// window"): a form, which typing "mdebug" opens and closes, that shows the
// engine's network figures. These are its static object's lifetime: a form,
// a font and a timer, constructed at the process's start and destroyed at
// its exit.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(font_construct);
CIV3_HAND_WRITTEN(font_release);
CIV3_HAND_WRITTEN(timer_construct);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(debug_window_construct);
CIV3_HAND_WRITTEN(debug_window_destruct);
CIV3_HAND_WRITTEN(debug_window_reset);
CIV3_HAND_WRITTEN(debug_window_delete);
CIV3_HAND_WRITTEN(debug_window_construct_static);
CIV3_HAND_WRITTEN(debug_window_register);

namespace {

// Its parts: the form's window and, after it, the form's surface, whose
// vtable is the window's second; its font, a dword the window's reset
// clears, and its timer.
constexpr uint32_t surface_at = 0x274, font_at = 0x574, pending_at = 0x594, timer_at = 0x598;

void set_vtables(rc::Cpu& c, uint32_t self) {
	rc::wr32(c.mem, self, civ3::globals::debug_window_vtable);
	rc::wr32(c.mem, self + surface_at, civ3::globals::debug_window_surface_vtable);
}

} // namespace

CIV3_THISCALL(debug_window_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_popup_part_construct, self);
	civ3::call_method(c, civ3_font_construct, self + font_at);
	civ3::call_method(c, civ3_timer_construct, self + timer_at);
	set_vtables(c, self);
	rc::wr32(c.mem, self + pending_at, 0);
	return self;
}

CIV3_THISCALL(debug_window_reset, 0) {
	rc::wr32(c.mem, c.ecx + pending_at, 0);
	return c.eax;
}

CIV3_THISCALL(debug_window_destruct, 0) {
	const uint32_t self = c.ecx;
	set_vtables(c, self);
	civ3::call_method(c, civ3_debug_window_reset, self);
	civ3::call_method(c, civ3_timer_destruct, self + timer_at);
	rc::wr32(c.mem, self + font_at, civ3::globals::font_vtable);
	civ3::call_method(c, civ3_font_release, self + font_at);
	return civ3::call_method(c, civ3_popup_part_destruct, self);
}

CIV3_THISCALL(debug_window_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_debug_window_destruct, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// The surface's deleting destructor: the window's, from the surface's place
// in it. A tail jump, so the flags are the same argument.
CIV3_THISCALL(debug_window_surface_delete, 1) {
	const uint32_t self = c.ecx - surface_at, flags = A(0);
	civ3::call_method(c, civ3_debug_window_destruct, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}

// The static object's constructor, the exit callback it registers, and the
// callback, which destroys it without a guard.
CIV3_CDECL(debug_window_initialize) {
	civ3::call(c, civ3_debug_window_construct_static);
	return civ3::call(c, civ3_debug_window_register);
}
CIV3_CDECL(debug_window_construct_static) {
	return civ3::call_method(c, civ3_debug_window_construct, civ3::globals::debug_window);
}
CIV3_CDECL(debug_window_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::debug_window_destroy});
}
CIV3_CDECL(debug_window_destroy) { return civ3::call_method(c, civ3_debug_window_destruct, civ3::globals::debug_window); }
