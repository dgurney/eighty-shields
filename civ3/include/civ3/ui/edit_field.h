#pragma once

#include "civ3/text.h"
#include "civ3/engine/text.h"
#include "civ3/guest/override.h"
#include "civ3/ui/text_field.h"
#include <climits>
#include <cstring>
#include "civ3/guest/native.h"
#include "civ3/guest/word.h"


namespace civ3::edit_field {

struct EditFieldStyle {
	int32_t background, frame_width, padding, text_shadow, shadow_dx, shadow_dy, selected_background, selected_text;
	CIV3_FIELDS(background, frame_width, padding, text_shadow, shadow_dx, shadow_dy, selected_background, selected_text)
};
static_assert(offsetof(EditFieldStyle, padding) == 8);
static_assert(offsetof(EditFieldStyle, text_shadow) == 0xc);
static_assert(offsetof(EditFieldStyle, selected_background) == 0x18);
static_assert(sizeof(EditFieldStyle) == 0x20);

struct EditFieldColors {
	int32_t frame_light, frame_dark, text;
	CIV3_FIELDS(frame_light, frame_dark, text)
};
static_assert(offsetof(EditFieldColors, text) == 8);
static_assert(sizeof(EditFieldColors) == 0xc);

constexpr uint32_t mask_size = 0x100, line_capacity = 0x400;

inline Surface* surface(TextField* f) { return f; }

inline int32_t surface_width(Surface* at) {
	JglSurface* jgl = drawing_surface(at);
	return jgl ? jgl->get_width() : 0;
}
inline int32_t surface_height(Surface* at) {
	JglSurface* jgl = drawing_surface(at);
	return jgl ? jgl->get_height() : 0;
}

inline int32_t line_height(TextField* f) {
	return static_cast<int32_t>(civ3::engine::surface_line_height(surface(f)));
}

inline int32_t rows(TextField* f, const char* fn) {
	const auto measure = [&] {
		const int32_t height = surface_height(surface(f));
		return civ3::checked_div(height, line_height(f), fn);
	};
	if (measure() < 1) return 1;
	return measure();
}

// Writes the field's text as '*' characters into buffer at.
inline void mask(TextField* f, char* at) {
	const char* const text = (reinterpret_cast<char*>(f->text));
	char* const buffer = at;
	const size_t n = std::strlen(text);
	buffer[0] = 0;
	std::memmove(buffer, text, n + 1);
	for (uint32_t k = 0; k < n; ++k) buffer[k] = '*';
}

inline bool masked(TextField* f) { return f->flags & TextField::masked; }

} // namespace civ3::edit_field

namespace civ3::ui {

// The caret's timer's callback, its word the field.
uint32_t text_field_blink(Word field);
civ3::TextField* text_field_construct(civ3::TextField* f);


} // namespace civ3::ui
