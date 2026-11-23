// Text substitution records that the popups and the drawing code share.
#pragma once

#include "civ3/guest/view.h"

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

struct SnippetPopupRowLayout {
	uint8_t pad0[0x578];
	uint32_t text;
};
static_assert(offsetof(SnippetPopupRowLayout, text) == 0x578);
static_assert(sizeof(SnippetPopupRowLayout) == 0x57c);

// A shifted view: row n is this view at popup + n * 0x1c.
struct SnippetPopupRow : View<SnippetPopupRow, SnippetPopupRowLayout> {
	using View::View;
	CIV3_FIELDS(text)
};

struct SnippetPickerLayout {
	uint8_t pad0[0x1c];
	int32_t selected;
};
static_assert(offsetof(SnippetPickerLayout, selected) == 0x1c);
static_assert(sizeof(SnippetPickerLayout) == 0x20);

struct SnippetPicker : View<SnippetPicker, SnippetPickerLayout> {
	using View::View;
	CIV3_FIELDS(selected)
};

} // namespace civ3

namespace civ3 {
struct TextListStagingLayout {
	uint8_t pad0[0x18];
	uint32_t arena;
	uint32_t key;
	uint32_t text;
	uint32_t kind;
};
static_assert(offsetof(TextListStagingLayout, text) == 0x20);
static_assert(sizeof(TextListStagingLayout) == 0x28);
struct TextListStaging : View<TextListStaging, TextListStagingLayout> {
	using View::View;
	CIV3_FIELDS(arena, key, text, kind)
};
struct TextListItemLayout {
	uint32_t next;
	uint32_t key;
	uint32_t text;
	uint32_t kind;
};
static_assert(offsetof(TextListItemLayout, text) == 8);
static_assert(sizeof(TextListItemLayout) == 0x10);
struct TextListItem : View<TextListItem, TextListItemLayout> {
	using View::View;
	CIV3_FIELDS(next, key, text, kind)
};
} // namespace civ3
