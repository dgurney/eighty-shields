// What the edit field's methods share (civ3/ui/edit_field*.cpp): its
// surface's jgl surface's size, its count of lines, and its text shown as
// asterisks. The original inlines them in each method, with the same calls,
// which the call log and the jgl surface's slots see.
#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/guest/override.h"
#include "civ3/ui/text_field.h"

#include <climits>

namespace civ3::ui {
bool edit_field_caret_fits(TextField field);
int32_t edit_field_hit(TextField field, int32_t x, int32_t y, gaddr<gaddr<const char>> lines, int32_t line_count);
int32_t edit_field_character(TextField field, int32_t character, uint32_t key);
int32_t edit_field_key(TextField field, uint32_t key);
void edit_field_press(TextField field, int32_t x, int32_t y);
void edit_field_release(TextField field, int32_t x, int32_t y);
void edit_field_mouse_move(TextField field, int32_t x, int32_t y);
void edit_field_wrap(TextField field, gaddr<gaddr<const char>> lines, gaddr<int32_t> count);
void edit_field_caret_point(TextField field, gaddr<gaddr<const char>> lines, int32_t count,
	int32_t offset, gaddr<int32_t> x, gaddr<int32_t> y);
void edit_field_paint(TextField field);
int32_t text_field_line_at(TextField field, int32_t offset, gaddr<gaddr<const char>> lines, int32_t count);
} // namespace civ3::ui

namespace civ3::edit_field {

struct EditFieldStyleLayout {
	int32_t background, frame_width, padding, text_shadow, shadow_dx, shadow_dy, selected_background, selected_text;
};
static_assert(offsetof(EditFieldStyleLayout, padding) == 8);
static_assert(offsetof(EditFieldStyleLayout, text_shadow) == 0xc);
static_assert(offsetof(EditFieldStyleLayout, selected_background) == 0x18);
static_assert(sizeof(EditFieldStyleLayout) == 0x20);
struct EditFieldStyle : View<EditFieldStyle, EditFieldStyleLayout> {
	using View::View;
	CIV3_FIELDS(background, frame_width, padding, text_shadow, shadow_dx, shadow_dy, selected_background, selected_text)
};

struct EditFieldColorsLayout {
	int32_t frame_light, frame_dark, text;
};
static_assert(offsetof(EditFieldColorsLayout, text) == 8);
static_assert(sizeof(EditFieldColorsLayout) == 0xc);
struct EditFieldColors : View<EditFieldColors, EditFieldColorsLayout> {
	using View::View;
	CIV3_FIELDS(frame_light, frame_dark, text)
};

CIV3_GLOBAL_INIT(the_edit_field_style, ui_colors_a, EditFieldStyle, {255, 1, 4, -1, 1, 1, -1, -1});
CIV3_GLOBAL(the_edit_field_colors, ui_colors_b, EditFieldColors);

// The jgl surface's slots: its rectangle (to a rectangle), width and
// height; 0 without one.
// The most characters the asterisks' buffer of its methods holds and the
// most lines their wraps take.
constexpr uint32_t mask_size = 0x100, line_capacity = 0x400;

inline Surface surface(TextField f) { return f.form().surface(); }

inline int32_t surface_width(Surface at) {
	const JglSurface jgl = drawing_surface(at);
	return jgl ? jgl.width() : 0;
}
inline int32_t surface_height(Surface at) {
	const JglSurface jgl = drawing_surface(at);
	return jgl ? jgl.height() : 0;
}

inline int32_t line_height(TextField f) {
	return static_cast<int32_t>(civ3::engine::surface_line_height(surface(f)));
}

inline int32_t divide(int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT_MIN && b == -1)) divide_error(fn);
	return a / b;
}

// Its lines: its height in lines, at least 1, measured again where it is.
inline int32_t rows(TextField f, const char* fn) {
	const auto measure = [&] {
		const int32_t height = surface_height(surface(f));
		return divide(height, line_height(f), fn);
	};
	if (measure() < 1) return 1;
	return measure();
}

// The text as asterisks, in the buffer at `at` (an strcat onto it emptied,
// then each character replaced): the original's local, whose address it
// passes on.
inline void mask(TextField f, gaddr<char> at) {
	const Bytes text(f.text());
	const Bytes buffer(at);
	const size_t n = text.str().size();
	buffer.at<uint8_t>(0) = 0;
	buffer.copy(text, n + 1);
	for (uint32_t k = 0; k < n; ++k) buffer.at<uint8_t>(k) = '*';
}

inline bool masked(TextField f) { return f.flags() & TextField::masked; }

} // namespace civ3::edit_field
