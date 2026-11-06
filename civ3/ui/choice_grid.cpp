// The popups' picture grid (docs/re/engine-controls.md, "The picture
// grid"): a grid of pictures, each with an optional caption, of which one
// is selected: the choices of a popup that shows pictures (its constructor
// is called by popup_choices_construct, 0x00619150). An MSVC class with two
// virtual bases, as the list box: a form at +0xe0 and a list part at
// +0x658, which hold its window and its captions; its own name list (+0x78)
// holds the pictures, each a node's id and its item's "name" the sprite.
// Its region table (+0x10) maps the grid's cells to the pictures' ids.
//
// The methods reached through the virtual bases' vtables are entered at the
// base, past its vtordisp (the word before it, which the thunks subtract).
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/list_box.h"

#include <cstdlib>
#include <cstring>

CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(list_part_construct);
CIV3_HAND_WRITTEN(popup_1bec_destruct);
CIV3_HAND_WRITTEN(list_part_reset);
CIV3_HAND_WRITTEN(list_part_set_allocation);
CIV3_HAND_WRITTEN(list_part_set_arena);
CIV3_HAND_WRITTEN(table_construct);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(region_map_clear);
CIV3_HAND_WRITTEN(region_map_reset);
CIV3_HAND_WRITTEN(region_map_add);
CIV3_HAND_WRITTEN(region_map_at);
CIV3_HAND_WRITTEN(cursor_refresh);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style_braces);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(choice_grid_reset);
CIV3_HAND_WRITTEN(choice_grid_layout);
CIV3_HAND_WRITTEN(choice_grid_draw_item);
CIV3_HAND_WRITTEN(choice_grid_find);
CIV3_HAND_WRITTEN(choice_grid_names_clear);
CIV3_HAND_WRITTEN(choice_grid_attach);
CIV3_RECOMPILED(window_create);
CIV3_RECOMPILED(name_list_add);
CIV3_RECOMPILED(name_list_add_item);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_draw_frame);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_line_height);

namespace {

namespace crt = civ3::crt;

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
int32_t rds(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The grid's places: its virtual bases through its vbtable (+0), as the
// original reaches them each time.
uint32_t form_of(const rc::Cpu& c, uint32_t grid) { return grid + rd32(c, rd32(c, grid) + 4); }
uint32_t part_of(const rc::Cpu& c, uint32_t grid) { return grid + rd32(c, rd32(c, grid) + 8); }
uint32_t surface_of(const rc::Cpu& c, uint32_t grid) { return form_of(c, grid) + 0x274; }

// Its own fields.
constexpr uint32_t selected_frame = 0x04, frame_color = 0x08, regions = 0x10, scale_num = 0x70, scale_den = 0x74;
constexpr uint32_t names = 0x78, cell_width = 0xa8, cell_height = 0xac, caption_width = 0xb0, line_height = 0xb4;
constexpr uint32_t draw_hook = 0xb8, click_hooks = 0xbc;
// The name list's fields, from the list.
constexpr uint32_t l_first = 0x08, l_cursor = 0x0c, l_count = 0x10, l_index = 0x14;

int32_t divide(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

// The list's cursor moved to `at` (from the end for a negative one) and its
// index set, as the inlined seek does; nothing for one past either end.
bool seek(rc::Cpu& c, uint32_t list, int32_t at) {
	const int32_t n = rds(c, list + l_count);
	if (at > n - 1) return false;
	wr32(c, list + l_cursor, rd32(c, list + l_first));
	int32_t idx = at;
	if (at < 0) {
		int32_t steps = -at;
		if (steps > n) return false;
		for (; steps > 0; --steps) wr32(c, list + l_cursor, rd32(c, rd32(c, list + l_cursor) + 0x10));
		idx = n + at;
	} else {
		for (int32_t steps = at; steps > 0; --steps) wr32(c, list + l_cursor, rd32(c, rd32(c, list + l_cursor) + 0x0c));
	}
	wr32(c, list + l_index, u32(idx));
	return true;
}

// The cursor's picture, or null for a list without nodes.
uint32_t sprite_of(const rc::Cpu& c, uint32_t list) {
	return rd32(c, list + l_first) ? rd32(c, rd32(c, rd32(c, list + l_cursor) + 8) + 4) : 0;
}

// The cursor's item's word at +4 (a picture's sprite, a row's text), or a
// read of 4 for a list without nodes, as the original's.
uint32_t cursor_item_word(const rc::Cpu& c, uint32_t list) {
	if (!rd32(c, list + l_first)) return rd32(c, 4);
	return rd32(c, rd32(c, rd32(c, list + l_cursor) + 8) + 4);
}

// The surface's three text styles and its fonts from the list part's.
void styles_from_part(rc::Cpu& c, uint32_t grid, uint32_t depth = 0) {
	const civ3::ListBoxBase part(c, part_of(c, grid));
	const auto set = [&](rc::HostFn fn, uint32_t k) {
		civ3::method_at(c, depth, fn, surface_of(c, grid),
		                  {u32(part.text_colors()[k]), u32(part.shadow_colors()[k]), u32(part.shadow_dx()[k]),
		                   u32(part.shadow_dy()[k])});
	};
	set(civ3_surface_set_style0, 0);
	set(civ3_surface_set_style_braces, 1);
	set(civ3_surface_set_style_brackets, 2);
	civ3::method_at(c, depth, civ3_surface_set_font, surface_of(c, grid),
	                  {part.fonts()[0], part.fonts()[1], part.fonts()[2], 0});
}

// The same from the list parts' defaults (list_color_defaults and
// list_font_defaults), with the given last font word.
void styles_from_defaults(rc::Cpu& c, uint32_t grid, bool font_too) {
	const uint32_t colors = civ3::globals::list_color_defaults;
	const auto set = [&](rc::HostFn fn, uint32_t k) {
		civ3::call_method(c, fn, surface_of(c, grid),
		                  {rd32(c, colors + 4 * k), rd32(c, colors + 0xc + 4 * k), rd32(c, colors + 0x18 + 4 * k),
		                   rd32(c, colors + 0x24 + 4 * k)});
	};
	set(civ3_surface_set_style0, 0);
	set(civ3_surface_set_style_braces, 1);
	set(civ3_surface_set_style_brackets, 2);
	if (!font_too) return;
	const uint32_t fonts = civ3::globals::list_font_defaults;
	civ3::call_method(c, civ3_surface_set_font, surface_of(c, grid),
	                  {rd32(c, fonts), rd32(c, fonts + 4), rd32(c, fonts + 8), 0});
}

// The deletes of the name list's clear, through the virtual bases.
void delete_through_base(rc::Cpu& c, uint32_t object) {
	civ3::call_virtual(c, object + rd32(c, rd32(c, object) + 4), 0, {1});
}
void clear_names(rc::Cpu& c, uint32_t list) {
	if (rd32(c, list + l_first)) {
		for (int32_t i = 0; i < rds(c, list + l_count); ++i) {
			const uint32_t node = rd32(c, list + l_first);
			wr32(c, list + l_cursor, rd32(c, node + 0x0c));
			const uint32_t item = rd32(c, node + 8);
			civ3::call_virtual(c, list, 4, {item});
			if (item) delete_through_base(c, item);
			wr32(c, rd32(c, list + l_first) + 8, 0);
			if (const uint32_t n = rd32(c, list + l_first)) delete_through_base(c, n);
			wr32(c, list + l_first, rd32(c, list + l_cursor));
		}
		wr32(c, list + l_first, 0);
		wr32(c, list + l_index, 0);
		wr32(c, list + l_count, 0);
	}
	wr32(c, list + l_index, 0);
}

// The vtables of the grid's class, set by its constructor and destructor.
void set_vtables(rc::Cpu& c, uint32_t grid) {
	const uint32_t vbtable = rd32(c, grid);
	wr32(c, grid + rd32(c, vbtable + 4), civ3::globals::choice_grid_form_vtable);
	wr32(c, grid + rd32(c, vbtable + 4) + 0x274, civ3::globals::choice_grid_surface_vtable);
	wr32(c, grid + rd32(c, vbtable + 8), civ3::globals::choice_grid_part_vtable);
	wr32(c, grid + rd32(c, vbtable + 4) - 4, rd32(c, vbtable + 4) - 0xe0);
	wr32(c, grid + rd32(c, vbtable + 8) - 4, rd32(c, vbtable + 8) - 0x658);
}

// The grid of a method entered at its form (past the vtordisp).
uint32_t grid_at_form(uint32_t form) { return form - 0xe0; }

} // namespace

// ------------------------------------------------------------ making and unmaking

// The constructor (complete: also the virtual bases).
CIV3_THISCALL(choice_grid_construct, 1) {
	const uint32_t grid = c.ecx;
	if (A(0)) {
		wr32(c, grid, civ3::globals::choice_grid_vbtable);
		civ3::call_method(c, civ3_popup_part_construct, grid + 0xe0);
		civ3::call_method(c, civ3_list_part_construct, grid + 0x658);
	}
	civ3::call_method(c, civ3_table_construct, grid + regions);
	const uint32_t list = grid + names;
	wr32(c, list + 4, civ3::globals::choice_grid_names_vbtable);
	wr32(c, list + 0x28, civ3::globals::arena_object_vtable);
	wr32(c, list + 0x2c, rd32(c, civ3::globals::object_arena));
	wr32(c, civ3::globals::object_arena, 0);
	wr32(c, list, civ3::globals::name_list_base_vtable2);
	wr32(c, list + 4 + rd32(c, rd32(c, list + 4) + 4), civ3::globals::name_list_base_vbase_vtable2);
	for (uint32_t at = l_first; at <= 0x18; at += 4) wr32(c, list + at, 0);
	wr32(c, list, civ3::globals::choice_grid_names_vtable);
	wr32(c, list + 4 + rd32(c, rd32(c, list + 4) + 4), civ3::globals::choice_grid_names_vbase_vtable);
	set_vtables(c, grid);
	wr32(c, grid + selected_frame, 0);
	wr32(c, grid + scale_num, 1);
	wr32(c, grid + scale_den, 1);
	for (uint32_t at = cell_width; at <= 0xd8; at += 4) wr32(c, grid + at, 0);
	wr32(c, grid + frame_color, rd32(c, civ3::globals::choice_grid_frame_color));
	styles_from_defaults(c, grid, true);
	return grid;
}

// The reset: the cursor, the list part, the fields, the pictures and the
// regions cleared, and the default styles; no fonts.
CIV3_THISCALL(choice_grid_reset, 0) {
	const uint32_t grid = c.ecx;
	civ3::call_method(c, civ3_cursor_refresh, form_of(c, grid));
	civ3::call_method(c, civ3_list_part_reset, part_of(c, grid));
	wr32(c, grid + selected_frame, 0);
	wr32(c, grid + scale_num, 1);
	wr32(c, grid + scale_den, 1);
	for (uint32_t at = cell_width; at <= 0xd8; at += 4) wr32(c, grid + at, 0);
	clear_names(c, grid + names);
	civ3::call_method(c, civ3_region_map_clear, grid + regions);
	wr32(c, grid + frame_color, rd32(c, civ3::globals::choice_grid_frame_color));
	styles_from_defaults(c, grid, false);
	civ3::call_method(c, civ3_surface_set_font, surface_of(c, grid), {0, 0, 0, 0});
	return c.eax;
}

// The destructor, entered at the form.
CIV3_THISCALL(popup_15e8_destruct, 0) {
	const uint32_t grid = grid_at_form(c.ecx);
	set_vtables(c, grid);
	civ3::call_method(c, civ3_choice_grid_reset, grid);
	const uint32_t list = grid + names;
	wr32(c, list, civ3::globals::name_list_base_vtable2);
	wr32(c, list + 4 + rd32(c, rd32(c, list + 4) + 4), civ3::globals::name_list_base_vbase_vtable2);
	clear_names(c, list);
	wr32(c, list + 0x28, civ3::globals::arena_object_vtable);
	wr32(c, civ3::globals::object_arena, rd32(c, list + 0x2c));
	return civ3::call_method(c, civ3_table_destruct, grid + regions);
}

// The pictures' list's clear (its class's), entered at its virtual base.
CIV3_THISCALL(choice_grid_names_clear, 0) {
	const uint32_t list = c.ecx - 0x28;
	wr32(c, list, civ3::globals::name_list_base_vtable2);
	wr32(c, list + 4 + rd32(c, rd32(c, list + 4) + 4), civ3::globals::name_list_base_vbase_vtable2);
	clear_names(c, list);
	return c.eax;
}

// Its deleting destructor, at the virtual base: freed from the heap when
// its arena object held no arena.
CIV3_THISCALL(choice_grid_names_delete, 1) {
	const uint32_t list = c.ecx - 0x28, base = list + 0x28;
	civ3::call_method(c, civ3_choice_grid_names_clear, base);
	wr32(c, base, civ3::globals::arena_object_vtable);
	const uint32_t arena = rd32(c, base + 4);
	wr32(c, civ3::globals::object_arena, arena);
	if (A(0) & 1 && list) {
		if (!arena) civ3::direct<crt::free>(c, civ3::gaddr<void>(list));
		wr32(c, civ3::globals::object_arena, 0);
	}
	return list;
}

// ------------------------------------------------------------ filling

// The reset, the default styles and fonts, and the captions' arena of
// `bytes`.
CIV3_THISCALL(choice_grid_prepare, 1) {
	const uint32_t grid = c.ecx;
	civ3::call_method(c, civ3_choice_grid_reset, grid);
	styles_from_defaults(c, grid, true);
	return civ3::call_method(c, civ3_list_part_set_allocation, part_of(c, grid), {A(0)});
}

// The reset and the captions made in an arena of the owner's.
CIV3_THISCALL(choice_grid_set_arena, 1) {
	const uint32_t grid = c.ecx;
	civ3::call_method(c, civ3_choice_grid_reset, grid);
	return civ3::call_method(c, civ3_list_part_set_arena, part_of(c, grid), {A(0)});
}

// add(picture, caption, id): a picture (3 for none) and its caption, if it
// has one: 0, or 4 if a list cannot add one.
CIV3_THISCALL(popup_picture_set, 3) {
	const uint32_t grid = c.ecx;
	if (!A(0)) return 3;
	const uint32_t list = grid + names;
	wr32(c, list + 0x1c, A(0));
	wr32(c, list + 0x20, 0);
	wr32(c, list + 0x24, 0);
	if (civ3::call_method(c, civ3_name_list_add_item, list, {A(2)})) return 4;
	if (!A(1)) return 0;
	const uint32_t rows = part_of(c, grid) + 0xc0;
	wr32(c, rows + 0x1c, A(1));
	wr32(c, rows + 0x20, 0);
	wr32(c, rows + 0x24, 0);
	return civ3::call_method(c, civ3_name_list_add, rows, {A(2)}) ? 4 : 0;
}

// The layout: the cells' size from the pictures' (scaled) and the
// captions' widths, the part's rows and columns from its flags (1: rows from
// its height; 2: columns from its width) or the count. 7 without pictures.
CIV3_THISCALL(choice_grid_layout, 0) {
	const uint32_t grid = c.ecx;
	const uint32_t list = grid + names;
	if (!rd32(c, list + l_count)) return 7;
	styles_from_part(c, grid);
	wr32(c, grid + caption_width, 0);
	wr32(c, grid + cell_width, 0);
	wr32(c, grid + cell_height, 0);
	for (int32_t left = rds(c, list + l_count); left > 0; --left) {
		if (rd32(c, list + l_first)) {
			wr32(c, list + l_cursor, rd32(c, rd32(c, list + l_cursor) + 0x0c));
			const uint32_t i = rd32(c, list + l_index) + 1;
			wr32(c, list + l_index, i == rd32(c, list + l_count) ? 0 : i);
		}
		uint32_t sprite = 0;
		if (rd32(c, list + l_cursor)) sprite = cursor_item_word(c, list);
		const uint32_t rows = part_of(c, grid) + 0xc0;
		if (rd32(c, rows + l_first)) {
			wr32(c, rows + l_cursor, rd32(c, rd32(c, rows + l_cursor) + 0x0c));
			const uint32_t i = rd32(c, rows + l_index) + 1;
			wr32(c, rows + l_index, i == rd32(c, rows + l_count) ? 0 : i);
		}
		uint32_t caption = 0;
		if (const uint32_t node = rd32(c, rows + l_cursor)) caption = rd32(c, (rd32(c, rows + l_first) ? rd32(c, node + 8) : 0) + 4);
		const int32_t num = rds(c, grid + scale_num), den = rds(c, grid + scale_den);
		const int32_t w = divide(c, rds(c, sprite + 0x18) * num, den, "choice_grid_layout");
		if (rds(c, grid + cell_width) <= w) wr32(c, grid + cell_width, u32(w));
		const int32_t h = divide(c, rds(c, sprite + 0x1c) * num, den, "choice_grid_layout");
		if (rds(c, grid + cell_height) <= h) wr32(c, grid + cell_height, u32(h));
		const int32_t tw = static_cast<int32_t>(civ3::call_method(c, civ3_surface_text_width, surface_of(c, grid), {caption}));
		if (rds(c, grid + caption_width) <= tw) wr32(c, grid + caption_width, u32(tw));
	}
	const int32_t lh = static_cast<int32_t>(civ3::call_method(c, civ3_surface_line_height, surface_of(c, grid)));
	wr32(c, grid + line_height, u32(lh));
	const int32_t tall = lh > rds(c, grid + cell_height) ? lh : rds(c, grid + cell_height);
	const civ3::ListBoxBase part(c, part_of(c, grid));
	const uint32_t p = part.addr;
	wr32(c, p + 0x6c, u32(rds(c, p + 0x48) + tall));
	wr32(c, p + 0x68, u32(rds(c, grid + cell_width) + 2 * rds(c, p + 0x44) + rds(c, grid + caption_width)));
	const int32_t n = rds(c, list + l_count);
	wr32(c, p + 0x5c, u32(n < rds(c, p + 0x54) ? n : rds(c, p + 0x54)));
	if (rd32(c, p + 0x24) & 1 && rds(c, p + 0x34)) {
		wr32(c, p + 0x5c, u32(divide(c, rds(c, p + 0x34), rds(c, p + 0x6c), "choice_grid_layout")));
		wr32(c, p + 0x64, rd32(c, p + 0x34));
	} else {
		wr32(c, p + 0x64, u32(rds(c, p + 0x6c) * rds(c, p + 0x5c) + rds(c, p + 0x48)));
	}
	if (rd32(c, p + 0x24) & 2 && rds(c, p + 0x30)) {
		wr32(c, p + 0x58, u32(divide(c, rds(c, p + 0x30), rds(c, p + 0x68), "choice_grid_layout")));
		wr32(c, p + 0x60, rd32(c, p + 0x30));
		return 0;
	}
	const int32_t per = rds(c, p + 0x5c);
	wr32(c, p + 0x58, u32(divide(c, per + n - 1, per, "choice_grid_layout")));
	const int32_t wide = (rds(c, p + 0x68) + rds(c, p + 0x48)) * rds(c, p + 0x58) - rds(c, p + 0x48);
	wr32(c, p + 0x60, u32(rds(c, p + 0x30) > wide ? rds(c, p + 0x30) : wide));
	return 0;
}

// The attach (the list part's slot 4): the layout, the window made in
// `parent` at x, y (a child unless the parent has flag 0x1000), and a
// region per picture, in columns.
CIV3_THISCALL(choice_grid_attach, 4) {
	const uint32_t parent = A(0);
	if (!parent) return 3;
	const uint32_t part = c.ecx, grid = part - 0x658;
	civ3::call_method(c, civ3_choice_grid_layout, grid);
	wr32(c, part_of(c, grid) + 0x28, A(1));
	wr32(c, part_of(c, grid) + 0x2c, A(2));
	uint32_t style = A(3);
	if (!(rd32(c, parent + 0x9c) & 0x1000)) style |= 0x100000;
	const uint32_t p = part_of(c, grid);
	if (const uint32_t error = civ3::call_method(c, civ3_window_create, form_of(c, grid),
	                                             {A(1), A(2), rd32(c, p + 0x60), rd32(c, p + 0x64), 0, style, parent, 0,
	                                              0}))
		return error;
	const uint32_t list = grid + names;
	civ3::call_method(c, civ3_region_map_reset, grid + regions, {rd32(c, list + l_count)});
	int32_t left = 0, right = rds(c, grid + cell_width);
	int32_t top = std::abs(rds(c, p + 0x6c) - rds(c, grid + cell_height)) >> 1;
	int32_t bottom = rds(c, p + 0x6c) + top;
	seek(c, list, -1);
	for (int32_t col = 0; col < rds(c, p + 0x58); ++col) {
		for (int32_t row = 0; row < rds(c, p + 0x5c); ++row) {
			uint32_t id = 0;
			if (rd32(c, list + l_first)) {
				wr32(c, list + l_cursor, rd32(c, rd32(c, list + l_cursor) + 0x0c));
				const uint32_t i = rd32(c, list + l_index) + 1;
				wr32(c, list + l_index, i == rd32(c, list + l_count) ? 0 : i);
				id = rd32(c, rd32(c, list + l_cursor) + 4);
			}
			civ3::call_method(c, civ3_region_map_add, grid + regions,
			                  {id, 0, u32(left), u32(top), u32(right - left), u32(bottom - top), 0});
			top += rds(c, p + 0x6c);
			bottom += rds(c, p + 0x6c);
			if (rds(c, list + l_index) == rds(c, list + l_count) - 1) break;
		}
		if (rds(c, list + l_index) == rds(c, list + l_count) - 1) break;
		// The next column's top restarts, but its bottom is the cells'
		// height, as the original sets it.
		bottom = rds(c, grid + cell_height);
		top = std::abs(rds(c, p + 0x6c) - bottom) >> 1;
		const int32_t step = rds(c, p + 0x48) + rds(c, p + 0x68);
		left += step;
		right += step;
	}
	styles_from_part(c, grid);
	return 0;
}

// The attach through the list part's vtable, past its vtordisp.
CIV3_THISCALL(choice_grid_attach_thunk, 4) {
	return civ3::call_method(c, civ3_choice_grid_attach, c.ecx - rd32(c, c.ecx - 4), {A(0), A(1), A(2), A(3)});
}

// ------------------------------------------------------------ drawing

// One picture's cell: its background copied from the parent, its picture
// (scaled, centred) or the draw hook's (given the form), its frame if it is the selected one
// and the grid frames it, and its caption.
CIV3_THISCALL(choice_grid_draw_item, 1) {
	const uint32_t grid = c.ecx;
	const int32_t at = static_cast<int32_t>(A(0));
	const uint32_t form = form_of(c, grid);
	const uint32_t parent = rd32(c, form + 0x130);
	if (!parent) return c.eax;
	if (const uint32_t jgl = rd32(c, civ3::globals::jgl))
		civ3::call_virtual(c, jgl, 0x9c, {rd32(c, grid + scale_num), rd32(c, grid + scale_num), rd32(c, grid + scale_den)});
	uint32_t p = part_of(c, grid);
	const int32_t per = rds(c, p + 0x5c);
	const int32_t col = divide(c, at, per, "choice_grid_draw_item");
	int32_t x = col * (rds(c, p + 0x68) + rds(c, p + 0x48));
	int32_t y = (at - per * col) * rds(c, p + 0x6c) + (rds(c, p + 0x48) >> 1);
	const uint32_t list = grid + names;
	if (!seek(c, list, at)) return c.eax;
	const uint32_t rows = part_of(c, grid) + 0xc0;
	if (!seek(c, rows, at)) return c.eax;
	p = part_of(c, grid);
	// The caption's rectangle, a local whose address the text draw takes.
	const civ3::UiRect rect(c, c.esp - 0x10);
	rect.left() = x + rds(c, grid + cell_width) + 4;
	rect.top() = y;
	rect.right() = rds(c, p + 0x68) + x;
	rect.bottom() = rds(c, p + 0x6c) + y;
	civ3::method_at(c, 0x24, civ3_surface_copy_area, parent + 0x274,
	                {surface_of(c, grid), u32(rds(c, p + 0x28) + x), u32(rds(c, p + 0x2c) + y), u32(x), u32(y),
	                 rd32(c, p + 0x68), rd32(c, p + 0x6c)});
	const int32_t num = rds(c, grid + scale_num), den = rds(c, grid + scale_den);
	const uint32_t sprite = sprite_of(c, list);
	const int32_t h = divide(c, rds(c, sprite + 0x1c) * num, den, "choice_grid_draw_item");
	y += (rds(c, part_of(c, grid) + 0x6c) - h) / 2;
	const uint32_t sprite2 = sprite_of(c, list);
	const int32_t w = divide(c, rds(c, sprite2 + 0x18) * num, den, "choice_grid_draw_item");
	x += (rds(c, grid + cell_width) - w) / 2;
	if (const uint32_t hook = rd32(c, grid + draw_hook)) {
		const uint32_t id = rd32(c, list + l_first) ? rd32(c, rd32(c, list + l_cursor) + 4) : 0;
		const uint32_t picture = sprite_of(c, list);
		civ3::call_indirect_at(c, 0x24, hook, {picture, form_of(c, grid), id, u32(x), u32(y)});
		styles_from_part(c, grid, 0x24);
	} else {
		const uint32_t picture = sprite_of(c, list);
		civ3::method_at(c, 0x24, civ3_sprite_draw, picture, {surface_of(c, grid), u32(x), u32(y), 0});
	}
	p = part_of(c, grid);
	if (rds(c, p + 0xf0) == at && rd32(c, grid + selected_frame)) {
		const uint32_t picture = sprite_of(c, list);
		const int32_t fw = divide(c, rds(c, picture + 0x18) * rds(c, grid + scale_num), rds(c, grid + scale_den),
		                          "choice_grid_draw_item");
		const uint32_t color = rd32(c, grid + frame_color);
		civ3::method_at(c, 0x24, civ3_surface_draw_frame, surface_of(c, grid),
		                {u32(x), u32(y + 1), u32(fw + x - 1), u32(rds(c, p + 0x6c) + y + 1 - 3), color, color});
	}
	const uint32_t rows2 = part_of(c, grid) + 0xc0;
	if (!rd32(c, rows2 + l_first)) return c.eax;
	const uint32_t text = rd32(c, rd32(c, rd32(c, rows2 + l_cursor) + 8) + 4);
	if (!text) return c.eax;
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, text)));
	return civ3::method_at(c, 0x24, civ3_surface_draw_text_left_in_rect, surface_of(c, grid), {text, rect.addr, n});
}

// ------------------------------------------------------------ input

// The index of the picture of `id` (the cursor left on it), or the count.
CIV3_THISCALL(choice_grid_find, 1) {
	const uint32_t list = c.ecx + names;
	if (!rd32(c, list + l_first)) return rd32(c, list + l_index);
	wr32(c, list + l_index, 0);
	wr32(c, list + l_cursor, rd32(c, list + l_first));
	for (int32_t k = 0; k < rds(c, list + l_count); ++k) {
		if (rd32(c, rd32(c, list + l_cursor) + 4) == A(0)) break;
		wr32(c, list + l_index, rd32(c, list + l_index) + 1);
		wr32(c, list + l_cursor, rd32(c, rd32(c, list + l_cursor) + 0x0c));
	}
	return rd32(c, list + l_index);
}

// The id of the picture `at` (from the end for a negative one), or 0
// without pictures.
CIV3_THISCALL(choice_grid_id_at, 1) {
	const uint32_t list = c.ecx + names;
	seek(c, list, static_cast<int32_t>(A(0)));
	if (!rd32(c, list + l_first)) return 0;
	return rd32(c, rd32(c, list + l_cursor) + 4);
}

