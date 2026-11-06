// What the edit field's methods share (civ3/ui/edit_field*.cpp,
// docs/re/engine-controls.md, "The edit field"): its surface's jgl
// surface's size, its count of lines, and its text shown as asterisks. The
// original inlines them in each method, with the same calls, which the
// call log and the jgl surface's slots see.
#pragma once

#include "civ3/override.h"
#include "civ3/ui/text_field.h"

#include <climits>
#include <cstring>

CIV3_HAND_WRITTEN(surface_line_height);

namespace civ3::edit_field {

// The jgl surface's slots: its rectangle (to a rectangle), width and
// height; 0 without one.
constexpr uint32_t jgl_rect = 0xd0, jgl_width = 0xd8, jgl_height = 0xdc;
// The text colour of its surface's style 0, the caret's.
constexpr uint32_t text_color = TextField::surface_at + 0x6c;
// The scroll bar's jgl surface (its form's surface's) and its position, the
// first line shown, and its maximum.
constexpr uint32_t scroll_jgl = TextField::scroll_at + 0x278;
constexpr uint32_t first_line = TextField::scroll_at + 0x58c, last_first_line = TextField::scroll_at + 0x584;
// The most characters the asterisks' buffer of its methods holds and the
// most lines their wraps take.
constexpr uint32_t mask_size = 0x100, line_capacity = 0x400;

inline uint32_t surface(TextField f) { return f.addr + TextField::surface_at; }

// The jgl surface's `slot` (width or height) of the surface at `at`, from
// `depth` below the entry esp.
inline int32_t jgl_size(rc::Cpu& c, uint32_t at, uint32_t slot, uint32_t depth) {
	const uint32_t jgl = rc::rd32(c.mem, at + 4);
	return jgl ? static_cast<int32_t>(virtual_at(c, depth, jgl, slot)) : 0;
}

inline int32_t line_height(rc::Cpu& c, TextField f, uint32_t depth) {
	return static_cast<int32_t>(method_at(c, depth, civ3_surface_line_height, surface(f)));
}

inline int32_t divide(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT_MIN && b == -1)) divide_error(c, fn);
	return a / b;
}

// Its lines: its height in lines, at least 1, measured again where it is.
inline int32_t rows(rc::Cpu& c, TextField f, uint32_t depth, const char* fn) {
	const auto measure = [&] {
		const int32_t height = jgl_size(c, surface(f), jgl_height, depth);
		return divide(c, height, line_height(c, f, depth), fn);
	};
	if (measure() < 1) return 1;
	return measure();
}

// The text as asterisks, in the buffer at `at` (an strcat onto it emptied,
// then each character replaced): the original's local, whose address it
// passes on.
inline void mask(rc::Cpu& c, TextField f, uint32_t at) {
	const uint32_t text = f.text().get();
	const uint32_t n = static_cast<uint32_t>(std::strlen(ptr(c, text)));
	rc::wr8(c.mem, at, 0);
	std::memmove(c.mem + at, c.mem + text, n + 1);
	for (uint32_t k = 0; k < n; ++k) rc::wr8(c.mem, at + k, '*');
}

inline bool masked(TextField f) { return f.flags() & TextField::masked; }

} // namespace civ3::edit_field
