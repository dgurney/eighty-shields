// The picture grid's methods of its form's vtable and their thunks
// (docs/re/engine-controls.md, "The picture grid"): its paint, its
// mouse's presses and its keys. A body takes `this` as the grid plus 0xe0,
// which a thunk leaves from the form less its vtordisp, or from the list
// part (whose draw is the paint) less its vtordisp and 0x578. The game's
// thunks (0x00426d60 to 0x00426e40) reach the same bodies through the
// popup choices' dispatch (0x00619400 to 0x00619860), so the bodies are
// entries of the metadata of their own.

#include "civ3/override.h"
#include "civ3/ui/regions.h"

CIV3_HAND_WRITTEN(region_map_at);
CIV3_HAND_WRITTEN(choice_grid_draw_item);
CIV3_HAND_WRITTEN(choice_grid_find);
CIV3_HAND_WRITTEN(surface_copy_area);

namespace {

uint32_t rd32(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
int32_t rds(const rc::Cpu& c, uint32_t a) { return static_cast<int32_t>(rc::rd32(c.mem, a)); }
void wr32(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

// The grid of a body's `this`, and its virtual bases through its vbtable.
uint32_t grid_of(uint32_t self) { return self - 0xe0; }
uint32_t form_of(const rc::Cpu& c, uint32_t grid) { return grid + rd32(c, rd32(c, grid) + 4); }
uint32_t part_of(const rc::Cpu& c, uint32_t grid) { return grid + rd32(c, rd32(c, grid) + 8); }

// The grid's fields: its region table, the pictures' count (its name
// list's), and the cdecl callbacks of the mouse's slots, given the id of
// the picture under the pointer.
constexpr uint32_t regions = 0x10, count = 0x88;
constexpr uint32_t chosen_hook = 0xbc;
// The list part's fields: its place in the parent, its columns, its rows
// per column, and the selected picture.
constexpr uint32_t part_x = 0x28, part_y = 0x2c, columns = 0x58, rows = 0x5c, selected = 0xf0;
// The form's slot that shows its surface's drawing.
constexpr uint32_t show_slot = 0x128;

// The picture under the point (x, y): its id in the y argument's slot, as
// the original's, or -1 off every picture.
int32_t picture_at(rc::Cpu& c, uint32_t grid) {
	return civ3::direct<civ3::ui::region_map_at>(c, civ3::RegionMap(c, grid + regions), static_cast<int32_t>(rd32(c, c.esp + 4)),
	                                             static_cast<int32_t>(rd32(c, c.esp + 8)),
	                                             civ3::gaddr<uint32_t>(c.esp + 8), civ3::gaddr<uint32_t>(0));
}

// The pictures `old` and the selected one drawn again, and the form shown.
uint32_t redraw_selection(rc::Cpu& c, uint32_t grid, uint32_t old) {
	civ3::call_method(c, civ3_choice_grid_draw_item, grid, {old});
	civ3::call_method(c, civ3_choice_grid_draw_item, grid, {rd32(c, part_of(c, grid) + selected)});
	return civ3::call_virtual(c, form_of(c, grid), show_slot);
}

// A press's callback (at `hook`), given the id, where the press is on a
// picture.
uint32_t press(rc::Cpu& c, uint32_t hook) {
	const uint32_t grid = grid_of(c.ecx);
	const int32_t at = picture_at(c, grid);
	if (at == -1) return static_cast<uint32_t>(at);
	const uint32_t f = rd32(c, grid + hook);
	if (!f) return f;
	return civ3::call_indirect(c, f, {rd32(c, c.esp + 8)});
}

} // namespace

// paint(): the parent's background under the grid copied to its surface,
// then every picture drawn.
CIV3_THISCALL(choice_grid_paint, 0) {
	const uint32_t grid = grid_of(c.ecx);
	const uint32_t form = form_of(c, grid);
	const uint32_t parent = rd32(c, form + 0x130);
	// Without a parent, eax is left the form plus 0xe0 that the original
	// reached its fields through.
	if (!parent) return form + 0xe0;
	// The surface's jgl surface's height (slot 0xdc) and width (0xd8).
	uint32_t height = 0, width = 0;
	if (const uint32_t jgl = rd32(c, form + 0x278)) height = civ3::call_virtual(c, jgl, 0xdc);
	if (const uint32_t jgl = rd32(c, form + 0x278)) width = civ3::call_virtual(c, jgl, 0xd8);
	const uint32_t part = part_of(c, grid);
	civ3::call_method(c, civ3_surface_copy_area, parent + 0x274,
	                  {form + 0x274, rd32(c, part + part_x), rd32(c, part + part_y), 0, 0, width, height});
	for (int32_t i = 0; i < rds(c, grid + count); ++i) civ3::call_method(c, civ3_choice_grid_draw_item, grid, {static_cast<uint32_t>(i)});
	return rd32(c, grid + count);
}

// The left press (slot 0x74, x, y): on a picture, its callback (+0xbc)
// given its id, and the picture selected.
CIV3_THISCALL(choice_grid_select_at, 2) {
	const uint32_t grid = grid_of(c.ecx);
	const int32_t at = picture_at(c, grid);
	if (at == -1) return static_cast<uint32_t>(at);
	const uint32_t id = rd32(c, c.esp + 8);
	if (const uint32_t f = rd32(c, grid + chosen_hook)) civ3::call_indirect(c, f, {id});
	const uint32_t part = part_of(c, grid);
	const uint32_t old = rd32(c, part + selected);
	const uint32_t index = civ3::call_method(c, civ3_choice_grid_find, grid, {rd32(c, c.esp + 8)});
	wr32(c, part_of(c, grid) + selected, index);
	return redraw_selection(c, grid, old);
}

// The other mouse slots (x, y), each only the callback of its own given
// the id of the picture under the pointer: slots 0x78 to 0x88 (+0xc0 to
// +0xd0), 0x98 (+0xd4) and 0x9c (+0xd8).
CIV3_THISCALL(choice_grid_press_78, 2) { return press(c, 0xc0); }
CIV3_THISCALL(choice_grid_press_7c, 2) { return press(c, 0xc4); }
CIV3_THISCALL(choice_grid_press_80, 2) { return press(c, 0xc8); }
CIV3_THISCALL(choice_grid_press_84, 2) { return press(c, 0xcc); }
CIV3_THISCALL(choice_grid_press_88, 2) { return press(c, 0xd0); }
CIV3_THISCALL(choice_grid_press_98, 2) { return press(c, 0xd4); }
CIV3_THISCALL(choice_grid_press_9c, 2) { return press(c, 0xd8); }

// key(vk): the arrows and the keypad's 8, 2, 4 and 6 move the selection by
// a picture (up and down) or a column (left and right), within the
// pictures; 1 for those keys, 0 for the others. Right past the last full
// column puts the selection back where there is no picture there.
CIV3_THISCALL(choice_grid_key, 1) {
	const uint32_t grid = grid_of(c.ecx);
	enum Move { left, up, right, down, other };
	Move move = other;
	switch (A(0)) {
	case 0x25: case 0x64: move = left; break;
	case 0x26: case 0x68: move = up; break;
	case 0x27: case 0x66: move = right; break;
	case 0x28: case 0x62: move = down; break;
	default: return 0;
	}
	const uint32_t part = part_of(c, grid);
	const int32_t sel = rds(c, part + selected);
	switch (move) {
	case up:
		if (sel == 0) return 1;
		wr32(c, part + selected, static_cast<uint32_t>(sel - 1));
		break;
	case down:
		if (sel == rds(c, grid + count) - 1) return 1;
		wr32(c, part + selected, static_cast<uint32_t>(sel + 1));
		break;
	case left: {
		if (rds(c, part + columns) == 1) return 1;
		const int32_t per = rds(c, part + rows);
		if (sel < per) return 1;
		wr32(c, part + selected, static_cast<uint32_t>(sel - per));
		break;
	}
	case right: {
		const int32_t cols = rds(c, part + columns);
		if (cols == 1) return 1;
		const int32_t per = rds(c, part + rows);
		if (sel >= (cols - 1) * per) return 1;
		wr32(c, part + selected, static_cast<uint32_t>(per + sel));
		if (rds(c, part + selected) > rds(c, grid + count) - 1) {
			wr32(c, part + selected, static_cast<uint32_t>(sel));
			return 1;
		}
		break;
	}
	case other: break;
	}
	redraw_selection(c, grid, static_cast<uint32_t>(sel));
	return 1;
}

// Slot 0xf0 (has): the form refreshed (its slot 0x124).
CIV3_THISCALL(choice_grid_refresh, 1) {
	return civ3::call_virtual(c, form_of(c, grid_of(c.ecx)), 0x124);
}

// The no-op of two arguments that many classes' vtables share.
CIV3_THISCALL(engine_noop_2, 2) { return c.eax; }

// The thunks of the grid's vtables: the form's, `this` less the vtordisp
// before the form; the list part's draw, less its vtordisp and 0x578.
namespace {
uint32_t form_thunk(rc::Cpu& c) { return c.ecx - rd32(c, c.ecx - 4); }
} // namespace
CIV3_THISCALL(choice_grid_slot_58, 0) { return civ3::call_method(c, civ3_choice_grid_paint, form_thunk(c)); }
CIV3_THISCALL(choice_grid_slot_6c, 2) { return civ3::call_method(c, civ3_engine_noop_2, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_74, 2) { return civ3::call_method(c, civ3_choice_grid_select_at, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_78, 2) { return civ3::call_method(c, civ3_choice_grid_press_78, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_7c, 2) { return civ3::call_method(c, civ3_choice_grid_press_7c, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_80, 2) { return civ3::call_method(c, civ3_choice_grid_press_80, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_84, 2) { return civ3::call_method(c, civ3_choice_grid_press_84, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_88, 2) { return civ3::call_method(c, civ3_choice_grid_press_88, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_90, 1) { return civ3::call_method(c, civ3_choice_grid_key, form_thunk(c), {A(0)}); }
CIV3_THISCALL(choice_grid_slot_98, 2) { return civ3::call_method(c, civ3_choice_grid_press_98, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_9c, 2) { return civ3::call_method(c, civ3_choice_grid_press_9c, form_thunk(c), {A(0), A(1)}); }
CIV3_THISCALL(choice_grid_slot_f0, 1) { return civ3::call_method(c, civ3_choice_grid_refresh, form_thunk(c), {A(0)}); }
CIV3_THISCALL(choice_grid_part_paint, 0) {
	return civ3::call_method(c, civ3_choice_grid_paint, form_thunk(c) - 0x578);
}
