#pragma once

#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/guest/native.h"

// Text substitution records that the popups and the drawing code share.
namespace civ3 {

struct SnippetLinkLayout {
	char text[0x104];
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

CIV3_GLOBAL(strings, entered_text, char[text_count][text_size]);
CIV3_GLOBAL(numbers, text_param_numbers, int32_t[number_count]);
CIV3_GLOBAL(genders, text_param_colors, uint32_t[text_count]);
CIV3_GLOBAL(plurals, text_param_plurals, uint32_t[text_count]);
CIV3_GLOBAL(links, text_param_links, embed<SnippetLink>[text_count]);
CIV3_GLOBAL(choices, text_param_choices, embed<SnippetChoice>[text_count]);
CIV3_GLOBAL(lists, text_param_lists, embed<SnippetList>[text_count]);
CIV3_GLOBAL(default_gender, text_param_default_gender, int32_t);
CIV3_GLOBAL(default_plural, text_param_default_plural, int32_t);
CIV3_GLOBAL(saved_strings, text_param_saved_strings, char[text_count][text_size]);
CIV3_GLOBAL(saved_genders, text_param_saved_genders, uint32_t[text_count]);
// Save and restore copy all 20 numbers starting here (0x0061bb80 and 0x0061bc10).
// The last ten overlap the start of saved_links, which each routine copies later.
CIV3_GLOBAL(saved_numbers, text_param_saved_numbers, int32_t[number_count]);
CIV3_GLOBAL(saved_plurals, text_param_saved_plurals, uint32_t[text_count]);
CIV3_GLOBAL(saved_choices, text_param_saved_choices, embed<SnippetChoice>[text_count]);
CIV3_GLOBAL(saved_links, text_param_saved_links, embed<SnippetLink>[text_count]);
CIV3_GLOBAL(saved_gender, text_param_saved_gender, int32_t);
CIV3_GLOBAL(saved_plural, text_param_saved_plural, int32_t);
CIV3_GLOBAL(language, language, uint32_t);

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
