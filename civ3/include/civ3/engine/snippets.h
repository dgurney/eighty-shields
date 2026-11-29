#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/guest/native.h"

// Text substitution records that the popups and the drawing code share.
namespace civ3 {

struct SnippetLinkLayout {
	FixedString<0x104> text;
	int32_t target;
};
static_assert(offsetof(SnippetLinkLayout, target) == 0x104);
static_assert(sizeof(SnippetLinkLayout) == 0x108);

struct SnippetLink : View<SnippetLink, SnippetLinkLayout> {
	using View::View;
	CIV3_FIELDS(text, target)
};

struct Picker;
using SnippetPicker = Picker;

} // namespace civ3

namespace civ3 {

struct ContextMenu;

struct SnippetChoiceLayout {
	gaddr<ContextMenu> menu;
	int32_t id;
};
// Original SnippetChoiceLayout size = 8.
struct SnippetChoice : View<SnippetChoice, SnippetChoiceLayout> {
	using View::View;
	CIV3_FIELDS(menu, id)
};

struct SnippetListLayout {
	gaddr<SnippetPicker> picker;
	int32_t target;
};
// Original SnippetListLayout size = 8.
struct SnippetList : View<SnippetList, SnippetListLayout> {
	using View::View;
	CIV3_FIELDS(picker, target)
};

namespace snippet_state {

inline constexpr uint32_t text_count = 10;
inline constexpr uint32_t text_size = 0x1000;
inline constexpr uint32_t number_count = 20;

} // namespace snippet_state
} // namespace civ3

namespace civ3::engine {

gaddr<const char> text_first_digit(gaddr<const char> text);
uint32_t append_newline(gaddr<char> text);
uint32_t text_param_int(uint32_t index, int32_t value);
uint32_t text_param_string(uint32_t index, gaddr<const char> source, int32_t gender, int32_t plural);
uint32_t text_param_link(uint32_t index, gaddr<const char> source, int32_t target);
uint32_t text_param_list(uint32_t index, gaddr<SnippetPicker> list, int32_t target);
int32_t text_params_save();
int32_t text_params_restore();
uint32_t process_text_snippet(gaddr<const char> input, gaddr<char> output);

} // namespace civ3::engine
