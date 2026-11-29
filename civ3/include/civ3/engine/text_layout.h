// The shared cursor used while measuring and drawing paragraphs.
#pragma once

#include "civ3/guest/override.h"

namespace civ3 {
struct TextFlowLayout {
	int32_t x, y, width, used;
};
static_assert(offsetof(TextFlowLayout, y) == 4);
static_assert(offsetof(TextFlowLayout, width) == 8);
static_assert(offsetof(TextFlowLayout, used) == 12);
static_assert(sizeof(TextFlowLayout) == 16);
struct TextFlow : View<TextFlow, TextFlowLayout> {
	using View::View;
	CIV3_FIELDS(x, y, width, used)
};
} // namespace civ3
