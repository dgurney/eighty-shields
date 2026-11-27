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
CIV3_GLOBAL(text_flow_state, text_flow, TextFlow);
CIV3_GLOBAL_ALIAS(text_flow_used, text_flow, text_flow_state(::civ3::GlobalMemory{}).native().used);
CIV3_GLOBAL(text_flow_used, text_flow_used, int32_t);
CIV3_GLOBAL(text_flow_buffer, text_flow_buffer, char[1024]);
CIV3_GLOBAL(last_text_x, last_text_x, uint32_t);
} // namespace civ3
