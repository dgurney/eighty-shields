#pragma once

#include "civ3/guest/bytes.h"
#include "civ3/engine/text.h"
#include "civ3/guest/override.h"
#include "civ3/ui/text_field.h"
#include <climits>
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"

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

inline int32_t rows(TextField f, const char* fn) {
	const auto measure = [&] {
		const int32_t height = surface_height(surface(f));
		return divide(height, line_height(f), fn);
	};
	if (measure() < 1) return 1;
	return measure();
}

// Writes the field's text as '*' characters into buffer at.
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

namespace civ3::ui {

civ3::Word text_field_set_limit(TextField f, uint32_t limit);

uint32_t text_field_blink(TextField field);
civ3::TextField text_field_construct(civ3::TextField f);
uint32_t text_field_destroy(civ3::TextField f);
uint32_t edit_field_focus_next(civ3::TextField f);
uint32_t text_field_destruct(civ3::TextField self);
uint32_t text_field_redraw_2(TextField self, uint32_t unused_arg_0, uint32_t unused_arg_1);
uint32_t text_field_create(civ3::TextField f, uint32_t x, uint32_t y, int32_t width, uint32_t height, civ3::Window parent, uint32_t tab_out);

void edit_field_set_focus(TextField field, uint32_t has_focus);
bool edit_field_focused(TextField field);
TextField edit_field_delete(TextField field, uint32_t flags);
TextField edit_field_surface_delete(Surface surface, uint32_t flags);

} // namespace civ3::ui
