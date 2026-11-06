// The engine's progress window (docs/re/engine-windows.md, "The progress
// window"): a form with a label and a bar of a number of steps, which the
// map's generation shows (docs/re/map.md): its making, opening, stepping,
// painting and deletion.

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
CIV3_HAND_WRITTEN(window_frame_surface);
CIV3_HAND_WRITTEN(pump_paint_step);
CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(form_clear);
CIV3_HAND_WRITTEN(form_fill_area);
CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(surface_set_clip);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_baseline_height);
CIV3_HAND_WRITTEN(surface_draw_text_centered);

namespace {

// Its fields after the form (a window of 0x274 bytes and its surface): its
// frame, label (0x80 bytes), scale, steps done, colours, bar's end, steps
// and the bar's area (docs/re/engine-windows.md, "The progress window").
constexpr uint32_t surface_at = 0x274, frame_at = 0x574, label_at = 0x578, scale_at = 0x5f8, unknown_5fc = 0x5fc,
	done_at = 0x600, bar_color_at = 0x604, bar_end_at = 0x608, text_color_at = 0x60c, fill_at = 0x610,
	steps_at = 0x614, area_at = 0x618;
constexpr uint32_t label_size = 0x80;

// The jgl surface's slots of its rectangle, width and height, and the end
// of a drawing.
constexpr uint32_t jgl_rect = 0xd4, jgl_width = 0xd8, jgl_height = 0xdc, jgl_flush = 0xc4;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
int32_t rdi(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }

uint32_t jgl_surface(const rc::Cpu& c, uint32_t self) { return rd(c, self + surface_at + 4); }

uint32_t jgl_call(rc::Cpu& c, uint32_t self, uint32_t slot) {
	const uint32_t s = jgl_surface(c, self);
	return s ? civ3::call_virtual(c, s, slot) : 0;
}

// The same, below the paint's locals.
uint32_t jgl_call_at(rc::Cpu& c, uint32_t depth, uint32_t self, uint32_t slot) {
	const uint32_t s = jgl_surface(c, self);
	return s ? civ3::virtual_at(c, depth, s, slot) : 0;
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

// step(steps, label): `steps` more done, up to all of them, the bar's end
// their share of its area, and the label set where one is given; drawn
// again and its paint messages pumped where the bar reaches past its start
// or the label changed.
CIV3_THISCALL(progress_window_step, 2) {
	const uint32_t self = c.ecx, label = A(1);
	const int32_t steps = rdi(c, self + steps_at);
	int32_t done = static_cast<int32_t>(rd(c, self + done_at) + A(0));
	if (done >= steps) done = steps;
	rc::wr32(c.mem, self + done_at, static_cast<uint32_t>(done));
	// fild, fmul and _ftol, which cuts toward zero.
	rc::fpush(c, static_cast<double>(done));
	rc::farith(c, 0, rc::ldf64(c.mem, self + scale_at), '*', false);
	const auto end = static_cast<uint32_t>(civ3::direct<civ3::crt::_ftol>(c));
	rc::wr32(c.mem, self + bar_end_at, end);
	if (label) {
		// strncpy of all but the last byte, padded with NULs, and that one 0.
		const uint32_t n = static_cast<uint32_t>(strnlen(civ3::ptr(c, label), label_size - 1));
		for (uint32_t k = 0; k < label_size; ++k)
			rc::wr8(c.mem, self + label_at + k, k < n ? rc::rd8(c.mem, label + k) : 0);
	}
	if (!end && !label) return c.eax;
	civ3::call_virtual(c, self, 0x124);
	civ3::call_method(c, civ3_window_frame_surface, self, {~0u});
	return civ3::call(c, civ3_pump_paint_step);
}

// Its paint (slot 0x58): its frame of sprites, or its fill where it has
// none, the bar, and the label (or the share done, "N%") centred over all of
// it, in the text's colour over the bar and the bar's colour beside it.
CIV3_THISCALL(progress_window_paint, 0) {
	const uint32_t self = c.ecx, surface = self + surface_at;
	// The share's text, the bar's rectangle and the rectangle beside the
	// bar, where the original's frame has them, as the callees are given
	// their addresses; the calls go below them.
	constexpr uint32_t depth = 0x28;
	const uint32_t percent = c.esp - 0x28, bar = c.esp - 0x20, rest = c.esp - 0x10;
	if (const uint32_t frame = rd(c, self + frame_at)) {
		const uint32_t rect = jgl_call_at(c, depth, self, jgl_rect);
		civ3::method_at(c, depth, civ3_surface_draw_sprite_frame, surface, {rect, frame});
	} else {
		civ3::method_at(c, depth, civ3_form_clear, self, {rd(c, self + fill_at)});
	}
	for (uint32_t k = 0; k < 16; k += 4) rc::wr32(c.mem, bar + k, rd(c, self + area_at + k));
	rc::wr32(c.mem, bar + 8, rd(c, self + bar_end_at));
	civ3::method_at(c, depth, civ3_form_fill_area, self, {bar, rd(c, self + bar_color_at)});
	uint32_t text = self + label_at;
	if (!rc::rd8(c.mem, text)) {
		const int32_t steps = rdi(c, self + steps_at);
		const auto share = static_cast<int32_t>(rd(c, self + done_at) * 100);
		if (!steps || (share == INT32_MIN && steps == -1)) civ3::divide_error(c, "progress_window_paint");
		civ3::call_at(c, depth, civ3_sprintf,
		              {percent, civ3::globals::str_percent_format, static_cast<uint32_t>(share / steps)});
		text = percent;
	}
	// The text centred across the surface's width, from x 0, and halfway
	// down its height less the font's.
	const auto label = [&](uint32_t width, uint32_t height) {
		const auto line = static_cast<int32_t>(civ3::method_at(c, depth, civ3_surface_baseline_height, surface));
		const int32_t y = static_cast<int32_t>(height - static_cast<uint32_t>(line)) / 2;
		const auto length = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text)));
		civ3::method_at(c, depth, civ3_surface_draw_text_centered, surface,
		                {text, 0, static_cast<uint32_t>(y), width, length});
	};
	civ3::method_at(c, depth, civ3_surface_set_clip, surface, {bar});
	civ3::method_at(c, depth, civ3_surface_set_style0, surface, {rd(c, self + text_color_at), ~0u, 2, 2});
	{
		const uint32_t width = jgl_call_at(c, depth, self, jgl_width);
		const uint32_t height = jgl_call_at(c, depth, self, jgl_height);
		label(width, height);
	}
	const uint32_t height = jgl_call_at(c, depth, self, jgl_height), width = jgl_call_at(c, depth, self, jgl_width);
	rc::wr32(c.mem, rest, rd(c, bar + 8));
	rc::wr32(c.mem, rest + 4, rd(c, bar + 4));
	rc::wr32(c.mem, rest + 8, width);
	rc::wr32(c.mem, rest + 12, height + rd(c, bar + 4));
	civ3::method_at(c, depth, civ3_surface_set_clip, surface, {rest});
	civ3::method_at(c, depth, civ3_surface_set_style0, surface, {rd(c, self + bar_color_at), ~0u, 2, 2});
	{
		const uint32_t w = jgl_call_at(c, depth, self, jgl_width);
		const uint32_t h = jgl_call_at(c, depth, self, jgl_height);
		label(w, h);
	}
	if (const uint32_t s = jgl_surface(c, self)) return civ3::virtual_at(c, depth, s, jgl_flush);
	return c.eax;
}
