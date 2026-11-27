// The picture grid's methods of its form's vtable and their thunks: its
// paint, its mouse's presses and its keys. A body takes `this` as the grid
// plus 0xe0, which a thunk leaves from the form less its vtordisp, or from
// the list part (whose draw is the paint) less its vtordisp and 0x578. The
// game's thunks (0x00426d60 to 0x00426e40) reach the same bodies through the
// popup choices' dispatch (0x00619400 to 0x00619860), so the bodies are
// entries of the metadata of their own.

#include "civ3/guest/frame.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/native/choice_grid_input.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/guest/override.h"
#include "civ3/ui/regions.h"


namespace {

using civ3::ChoiceGrid;
using civ3::ListBoxBase;

ChoiceGrid grid_of(rc::Cpu&, civ3::Form self) { return ChoiceGrid::from_form(self); }

// The picture under the point (x, y): its id in the y argument's slot, as
// the original's, or -1 off every picture.
int32_t picture_at(rc::Cpu& c, ChoiceGrid grid, int32_t x, int32_t y, civ3::Local<uint32_t> id) {
	return civ3::direct<civ3::ui::region_map_at>(c, grid.regions(), x, y, id.ptr(),
	                                             civ3::gaddr<uint32_t>(nullptr));
}

// The pictures `old` and the selected one drawn again, and the form shown.
uint32_t redraw_selection(rc::Cpu& c, ChoiceGrid grid, uint32_t old) {
	const ChoiceGrid self = grid;
	civ3::direct<civ3::ui::choice_grid_draw_item>(c, self, static_cast<int32_t>(old));
	civ3::direct<civ3::ui::choice_grid_draw_item>(c, self, self.part().selected().get());
	return self.form().window().present(c);
}

// A press's callback (at `hook`), given the id, where the press is on a
// picture.
uint32_t press(rc::Cpu& c, ChoiceGrid grid, int32_t x, int32_t y, uint32_t handler) {
	civ3::storage_t<uint32_t> id_slot_storage = static_cast<uint32_t>(x);
	const civ3::Local<uint32_t> id_slot = civ3::local_view<uint32_t>(id_slot_storage);
	const int32_t at = picture_at(c, grid, x, y, id_slot);
	if (at == -1) return static_cast<uint32_t>(at);
	const civ3::Code<uint32_t(uint32_t)> on_press = grid.press_handlers()[handler];
	return on_press ? on_press(c, id_slot.get()) : 0;
}

} // namespace

// paint(): the parent's background under the grid copied to its surface,
// then every picture drawn.
civ3::Word civ3::ui::choice_grid_paint(rc::Cpu& c, Form input) {
	const ChoiceGrid grid = grid_of(c, input);
	const civ3::Form form = grid.form();
	const Form parent = *form.window().parent();
	// Without a parent, eax is left the form plus 0xe0 that the original
	// reached its fields through.
	if (!parent) return form.ptr().as<uint8_t>() + static_cast<int32_t>(ChoiceGrid::form_at);
	// The surface's jgl surface's height (slot 0xdc) and width (0xd8).
	uint32_t height = 0, width = 0;
	if (const JglSurface jgl = drawing_surface(c, form.surface()); jgl) height = static_cast<uint32_t>(jgl.height(c));
	if (const JglSurface jgl = drawing_surface(c, form.surface()); jgl) width = static_cast<uint32_t>(jgl.width(c));
	const ListBoxBase part = grid.part();
	civ3::direct<civ3::engine::surface_copy_area>(c, parent.surface(), form.surface(),
		static_cast<uint32_t>(part.x().get()), static_cast<uint32_t>(part.y().get()), 0, 0, width, height);
	const ChoiceGrid self = grid;
	for (int32_t i = 0; i < self.pictures().count().get(); ++i)
		civ3::direct<civ3::ui::choice_grid_draw_item>(c, self, i);
	return static_cast<uint32_t>(grid.pictures().count().get());
}
CIV3_ADAPTER(choice_grid_paint, civ3::ui::choice_grid_paint);

// The left press (slot 0x74, x, y): on a picture, its callback (+0xbc)
// given its id, and the picture selected.
uint32_t civ3::ui::choice_grid_select_at(rc::Cpu& c, Form input, int32_t x, int32_t y) {
	civ3::storage_t<uint32_t> id_slot_storage = static_cast<uint32_t>(y);
	const ChoiceGrid grid = grid_of(c, input);

	const civ3::Local<uint32_t> id_slot = civ3::local_view<uint32_t>(id_slot_storage);
	const int32_t at = picture_at(c, grid, x, y, id_slot);
	if (at == -1) return static_cast<uint32_t>(at);
	const uint32_t id = id_slot.get();
	if (const civ3::Code<uint32_t(uint32_t)> select = grid.select_picture(); select) select(c, id);
	const ListBoxBase part = grid.part();
	const uint32_t old = static_cast<uint32_t>(part.selected().get());
	const uint32_t index = static_cast<uint32_t>(civ3::direct<civ3::ui::choice_grid_find>(c, grid,
		static_cast<int32_t>(id_slot.get())));
	grid.part().selected() = static_cast<int32_t>(index);
	return redraw_selection(c, grid, old);
}
CIV3_ADAPTER(choice_grid_select_at, civ3::ui::choice_grid_select_at);

// The other mouse slots (x, y), each only the callback of its own given
// the id of the picture under the pointer: slots 0x78 to 0x88 (+0xc0 to
// +0xd0), 0x98 (+0xd4) and 0x9c (+0xd8).
uint32_t civ3::ui::choice_grid_press_78(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return press(c, grid_of(c, self), x, y, 0);
}
CIV3_ADAPTER(choice_grid_press_78, civ3::ui::choice_grid_press_78);
uint32_t civ3::ui::choice_grid_press_7c(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return press(c, grid_of(c, self), x, y, 1);
}
CIV3_ADAPTER(choice_grid_press_7c, civ3::ui::choice_grid_press_7c);
uint32_t civ3::ui::choice_grid_press_80(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return press(c, grid_of(c, self), x, y, 2);
}
CIV3_ADAPTER(choice_grid_press_80, civ3::ui::choice_grid_press_80);
uint32_t civ3::ui::choice_grid_press_84(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return press(c, grid_of(c, self), x, y, 3);
}
CIV3_ADAPTER(choice_grid_press_84, civ3::ui::choice_grid_press_84);
uint32_t civ3::ui::choice_grid_press_88(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return press(c, grid_of(c, self), x, y, 4);
}
CIV3_ADAPTER(choice_grid_press_88, civ3::ui::choice_grid_press_88);
uint32_t civ3::ui::choice_grid_press_98(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return press(c, grid_of(c, self), x, y, 5);
}
CIV3_ADAPTER(choice_grid_press_98, civ3::ui::choice_grid_press_98);
uint32_t civ3::ui::choice_grid_press_9c(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return press(c, grid_of(c, self), x, y, 6);
}
CIV3_ADAPTER(choice_grid_press_9c, civ3::ui::choice_grid_press_9c);

// key(vk): the arrows and the keypad's 8, 2, 4 and 6 move the selection by
// a picture (up and down) or a column (left and right), within the
// pictures; 1 for those keys, 0 for the others. Right past the last full
// column puts the selection back where there is no picture there.
uint32_t civ3::ui::choice_grid_key(rc::Cpu& c, Form input, uint32_t key) {
	const ChoiceGrid grid = grid_of(c, input);
	enum Move { left, up, right, down, other };
	Move move = other;
	switch (key) {
	case 0x25: case 0x64: move = left; break;
	case 0x26: case 0x68: move = up; break;
	case 0x27: case 0x66: move = right; break;
	case 0x28: case 0x62: move = down; break;
	default: return 0;
	}
	const ListBoxBase part = grid.part();
	const int32_t sel = part.selected().get();
	switch (move) {
	case up:
		if (sel == 0) return 1;
		part.selected() = sel - 1;
		break;
	case down:
		if (sel == grid.pictures().count().get() - 1) return 1;
		part.selected() = sel + 1;
		break;
	case left: {
		if (part.columns().get() == 1) return 1;
		const int32_t per = part.column_rows().get();
		if (sel < per) return 1;
		part.selected() = sel - per;
		break;
	}
	case right: {
		const int32_t cols = part.columns().get();
		if (cols == 1) return 1;
		const int32_t per = part.column_rows().get();
		if (sel >= (cols - 1) * per) return 1;
		part.selected() = per + sel;
		if (part.selected().get() > grid.pictures().count().get() - 1) {
			part.selected() = sel;
			return 1;
		}
		break;
	}
	case other: break;
	}
	redraw_selection(c, grid, static_cast<uint32_t>(sel));
	return 1;
}
CIV3_ADAPTER(choice_grid_key, civ3::ui::choice_grid_key);

// Slot 0xf0 (has): the form refreshed (its slot 0x124).
uint32_t civ3::ui::choice_grid_refresh(rc::Cpu& c, Form input, uint32_t) {
	return grid_of(c, input).form().window().refresh(c);
}
CIV3_ADAPTER(choice_grid_refresh, civ3::ui::choice_grid_refresh);

// The no-op of two arguments that many classes' vtables share.
uint32_t civ3::ui::engine_noop_2(rc::Cpu&, gaddr<const void>, uint32_t, uint32_t) { return 0u; }
CIV3_ADAPTER(engine_noop_2, civ3::ui::engine_noop_2);

// The thunks of the grid's vtables: the form's, `this` less the vtordisp
// before the form; the list part's draw, less its vtordisp and 0x578.
namespace {
civ3::Form form_thunk(rc::Cpu& c, civ3::Form self) { return civ3::Form::of_vtordisp(c, self); }
} // namespace
civ3::Word civ3::ui::choice_grid_slot_58(rc::Cpu& c, Form self) {
	return civ3::direct<choice_grid_paint>(c, form_thunk(c, self));
}
CIV3_ADAPTER(choice_grid_slot_58, civ3::ui::choice_grid_slot_58);
uint32_t civ3::ui::choice_grid_slot_6c(rc::Cpu& c, Form self, uint32_t x, uint32_t y) {
	return civ3::direct<civ3::ui::engine_noop_2>(c, form_thunk(c, self).ptr(), x, y);
}
CIV3_ADAPTER(choice_grid_slot_6c, civ3::ui::choice_grid_slot_6c);
uint32_t civ3::ui::choice_grid_slot_74(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_select_at>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_74, civ3::ui::choice_grid_slot_74);
uint32_t civ3::ui::choice_grid_slot_78(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_press_78>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_78, civ3::ui::choice_grid_slot_78);
uint32_t civ3::ui::choice_grid_slot_7c(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_press_7c>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_7c, civ3::ui::choice_grid_slot_7c);
uint32_t civ3::ui::choice_grid_slot_80(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_press_80>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_80, civ3::ui::choice_grid_slot_80);
uint32_t civ3::ui::choice_grid_slot_84(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_press_84>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_84, civ3::ui::choice_grid_slot_84);
uint32_t civ3::ui::choice_grid_slot_88(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_press_88>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_88, civ3::ui::choice_grid_slot_88);
uint32_t civ3::ui::choice_grid_slot_90(rc::Cpu& c, Form self, uint32_t key) {
	return civ3::direct<civ3::ui::choice_grid_key>(c, form_thunk(c, self), key);
}
CIV3_ADAPTER(choice_grid_slot_90, civ3::ui::choice_grid_slot_90);
uint32_t civ3::ui::choice_grid_slot_98(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_press_98>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_98, civ3::ui::choice_grid_slot_98);
uint32_t civ3::ui::choice_grid_slot_9c(rc::Cpu& c, Form self, int32_t x, int32_t y) {
	return civ3::direct<civ3::ui::choice_grid_press_9c>(c, form_thunk(c, self), x, y);
}
CIV3_ADAPTER(choice_grid_slot_9c, civ3::ui::choice_grid_slot_9c);
uint32_t civ3::ui::choice_grid_slot_f0(rc::Cpu& c, Form self, uint32_t has_focus) {
	return civ3::direct<civ3::ui::choice_grid_refresh>(c, form_thunk(c, self), has_focus);
}
CIV3_ADAPTER(choice_grid_slot_f0, civ3::ui::choice_grid_slot_f0);
civ3::Word civ3::ui::choice_grid_part_paint(rc::Cpu& c, ListBoxBase self) {
	return civ3::direct<choice_grid_paint>(c, ChoiceGrid::from_part(self.adjusted_this()).fixed_form());
}
CIV3_ADAPTER(choice_grid_part_paint, civ3::ui::choice_grid_part_paint);
