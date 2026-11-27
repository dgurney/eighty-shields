// The picture grid's own fields. Its two virtual bases provide the window
// and captions, and the name list's items hold the picture sprites.
#pragma once

#include "civ3/ui/list_box.h"
#include "civ3/ui/regions.h"

namespace civ3 {

CIV3_GLOBAL(choice_grid_frame_color, choice_grid_frame_color, uint32_t);

struct ChoiceGridLayout {
	vptr vbtable;
	uint32_t selected_frame;
	uint32_t frame_color;
	uint8_t pad0[4];
	embed<RegionMap> regions;
	int32_t scale_num;
	int32_t scale_den;
	embed<NameList> pictures;
	int32_t cell_width;
	int32_t cell_height;
	int32_t caption_width;
	int32_t line_height;
	// Of the picture, the grid's form, the picture's id and its place.
	Code<void(Sprite, Form, uint32_t, int32_t, int32_t)> draw_picture;
	Code<uint32_t(uint32_t)> select_picture;
	Code<uint32_t(uint32_t)> press_handlers[7];
};
// Original ChoiceGridLayout.regions = 0x10.
// Original ChoiceGridLayout.scale_num = 0x70.
// Original ChoiceGridLayout.pictures = 0x78.
// Original ChoiceGridLayout.cell_width = 0xa8.
// Original ChoiceGridLayout.draw_picture = 0xb8.
// Original ChoiceGridLayout.press_handlers = 0xc0.
// Original ChoiceGridLayout size = 0xdc.
struct ChoiceGrid : View<ChoiceGrid, ChoiceGridLayout> {
	using View::View;
	CIV3_FIELDS(vbtable, selected_frame, frame_color, regions, scale_num, scale_den, pictures, cell_width, cell_height,
	            caption_width, line_height, draw_picture, select_picture, press_handlers)

	static constexpr uint32_t form_at = offsetof(CompleteListControl<ChoiceGridLayout>, form),
	                          part_at = offsetof(CompleteListControl<ChoiceGridLayout>, part);
	Form fixed_form() const { return member_at<Form>(form_at); }
	ListBoxBase fixed_part() const { return member_at<ListBoxBase>(part_at); }
	static ChoiceGrid from_form(Form form) { return civ3::containing<ChoiceGrid>(form, form_at); }
	static ChoiceGrid from_part(ListBoxBase part) { return civ3::containing<ChoiceGrid>(part, part_at); }
	Form form() const { return vbtable().virtual_base<Form>(1); }
	ListBoxBase part() const { return vbtable().virtual_base<ListBoxBase>(2); }
};

} // namespace civ3
