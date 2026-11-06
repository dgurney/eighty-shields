// The engine's progress window (docs/re/engine-windows.md, "The progress
// window"): a form with a label and a bar of a number of steps, which the
// map's generation shows (docs/re/map.md): its making, opening and
// deletion. Its step (0x0062cb10) and paint (0x0062cba0) stay recompiled.

#include "civ3/crt/runtime.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(progress_window_reset);
CIV3_HAND_WRITTEN(progress_window_delete);
CIV3_RECOMPILED(window_set_rect);
CIV3_HAND_WRITTEN(window_draw_frame_parts);

namespace {

// Its fields after the form (a window of 0x274 bytes and its surface): its
// frame, label (0x80 bytes), scale, steps done, colours, bar's end, steps
// and the bar's area (docs/re/engine-windows.md, "The progress window").
constexpr uint32_t surface_at = 0x274, frame_at = 0x574, label_at = 0x578, scale_at = 0x5f8, unknown_5fc = 0x5fc,
	done_at = 0x600, bar_color_at = 0x604, bar_end_at = 0x608, text_color_at = 0x60c, steps_at = 0x614,
	area_at = 0x618;

// The jgl surface's slot of its rectangle.
constexpr uint32_t jgl_rect = 0xd4;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
int32_t rdi(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }

uint32_t jgl_surface(const rc::Cpu& c, uint32_t self) { return rd(c, self + surface_at + 4); }

uint32_t jgl_call(rc::Cpu& c, uint32_t self, uint32_t slot) {
	const uint32_t s = jgl_surface(c, self);
	return s ? civ3::call_virtual(c, s, slot) : 0;
}

} // namespace

CIV3_THISCALL(progress_window_construct, 0) {
	const uint32_t self = c.ecx;
	civ3::call_method(c, civ3_popup_part_construct, self);
	rc::wr32(c.mem, self, civ3::globals::progress_window_vtable);
	rc::wr32(c.mem, self + surface_at, civ3::globals::progress_window_surface_vtable);
	rc::wr32(c.mem, self + frame_at, 0);
	civ3::call_method(c, civ3_progress_window_reset, self);
	for (uint32_t k = 0; k < 16; k += 4) rc::wr32(c.mem, self + area_at + k, 0);
	return self;
}

// No steps done of none, and the label the default one (empty).
CIV3_THISCALL(progress_window_reset, 0) {
	const uint32_t self = c.ecx;
	uint8_t b;
	uint32_t k = 0;
	do {
		b = rc::rd8(c.mem, civ3::globals::progress_default_label + k);
		rc::wr8(c.mem, self + label_at + k++, b);
	} while (b);
	for (uint32_t at : {scale_at, unknown_5fc, done_at, bar_color_at, bar_end_at, text_color_at, steps_at})
		rc::wr32(c.mem, self + at, 0);
	return c.eax;
}

// open(parent, flags, steps, font): its window made, its bar's area its
// surface's less 2 pixels each side, and its font set; 0.
CIV3_THISCALL(progress_window_open, 4) {
	const uint32_t self = c.ecx, parent = A(0), flags = A(1), steps = A(2), font = A(3);
	civ3::call_method(c, civ3_progress_window_reset, self);
	civ3::call_method(c, civ3_window_set_rect, self, {parent, 0, 0x20, flags, 0, 0});
	const uint32_t rect = jgl_call(c, self, jgl_rect);
	const uint32_t area = self + area_at;
	for (uint32_t k = 0; k < 16; k += 4) rc::wr32(c.mem, area + k, rd(c, rect + k));
	civ3::call_import(c, civ3::imports::InflateRect, {area, ~1u, ~1u});
	const int32_t width = rdi(c, area + 8) - rdi(c, area);
	rc::wr32(c.mem, self + steps_at, steps);
	// fild and fidiv: the width over the steps, at the x87's precision.
	const double scale = rc::fop(c, static_cast<double>(width), static_cast<double>(static_cast<int32_t>(steps)), '/');
	std::memcpy(civ3::ptr(c, self + scale_at), &scale, sizeof scale);
	RC_AUDIT_WRITE(self + scale_at, 8);
	civ3::call_method(c, civ3_surface_set_font, self + surface_at, {font, 0, 0, 0});
	return 0;
}

// Its slot 0x138, a part of its frame drawn: the window's (a tail jump).
CIV3_THISCALL(progress_window_draw_frame, 1) { return civ3::call_method(c, civ3_window_draw_frame_parts, c.ecx, {A(0)}); }

// Its deleting destructor, whose destructor is the form's, and its surface's,
// from the surface's place in it.
CIV3_THISCALL(progress_window_delete, 1) {
	const uint32_t self = c.ecx, flags = A(0);
	civ3::call_method(c, civ3_popup_part_destruct, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self));
	return self;
}
CIV3_THISCALL(progress_window_surface_delete, 1) {
	return civ3::call_method(c, civ3_progress_window_delete, c.ecx - surface_at, {A(0)});
}
