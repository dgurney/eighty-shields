// The popups' picture grid: a grid of pictures, each with an optional
// caption, of which one is selected: the choices of a popup that shows
// pictures (its constructor is called by popup_choices_construct,
// 0x00619150). An MSVC class with two virtual bases, as the list box: a form
// at +0xe0 and a list part at +0x658, which hold its window and its
// captions; its own name list (+0x78) holds the pictures, each a node's id
// and its item's "name" the sprite. Its region table (+0x10) maps the grid's
// cells to the pictures' ids.
//
// The methods reached through the virtual bases' vtables are entered at the
// base, past its vtordisp (the word before it, which the thunks subtract).
#include "civ3/engine/arena.h"
#include "civ3/ui/native/name_list.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/ui/name_list.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/flc.h"
#include "civ3/ui/native/choice_grid.h"
#include "civ3/ui/choice_grid.h"
#include "civ3/guest/bytes.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/regions.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/list_box.h"

#include <cstdlib>
#include <cstring>


namespace {

namespace crt = civ3::crt;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

using civ3::ChoiceGrid;
using civ3::NameList;

civ3::ListBoxBase part_of(const rc::Cpu&, ChoiceGrid grid) { return grid.part(); }
civ3::Surface surface_of(const rc::Cpu&, ChoiceGrid grid) { return grid.form().surface(); }

CIV3_GLOBAL(staged_object_arena, object_arena, civ3::gaddr<civ3::Arena>);

int32_t divide(rc::Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

// The list's cursor moved to `at` (from the end for a negative one).
bool seek(NameList list, int32_t at) {
	const int32_t count = list.count();
	if (at > count - 1) return false;
	list.cursor() = list.first();
	if (at < 0) {
		int32_t steps = -at;
		if (steps > count) return false;
		for (; steps > 0; --steps) list.cursor() = list.at_cursor().prev().get();
		list.index() = count + at;
	} else {
		for (int32_t steps = at; steps > 0; --steps) list.cursor() = list.at_cursor().next().get();
		list.index() = at;
	}
	return true;
}

// The pictures' list holds sprites in its items' name words, the captions'
// list strings.
civ3::Sprite sprite_of(rc::Cpu& c, NameList list) {
	return civ3::cast<civ3::Sprite>(c, list.first() ? list.current().name().get() : civ3::gaddr<int8_t>(nullptr));
}

// With no nodes the original reads the name field of a null item.
civ3::gaddr<int8_t> cursor_item_word(const rc::Cpu& c, NameList list) {
	return list.first() ? list.current().name().get() : civ3::NameItem::none(c).name().get();
}

// The surface's three text styles and its fonts from the list part's.
void styles_from_part(rc::Cpu& c, ChoiceGrid grid, uint32_t depth = 0) {
	const civ3::ListBoxBase part = part_of(c, grid);
	const auto set = [&]<auto fn>(uint32_t k) {
		civ3::direct_at<fn>(c, depth, surface_of(c, grid),
			u32(part.text_colors()[k]), u32(part.shadow_colors()[k]), u32(part.shadow_dx()[k]),
			u32(part.shadow_dy()[k]));
	};
	set.operator()<civ3::engine::surface_set_style0>(0);
	set.operator()<civ3::engine::surface_set_style_braces>(1);
	set.operator()<civ3::engine::surface_set_style_brackets>(2);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface_of(c, grid),
		civ3::DrawingFont(c, part.fonts()[0]), civ3::DrawingFont(c, part.fonts()[1]),
		civ3::DrawingFont(c, part.fonts()[2]), civ3::DrawingFont::none(c));
}

// The same from the list parts' defaults.
void styles_from_defaults(rc::Cpu& c, ChoiceGrid grid, bool font_too) {
	const civ3::ListPartImageDefaults image = civ3::list_image_defaults(c);
	const auto set = [&]<auto fn>(uint32_t k) {
		civ3::direct<fn>(c, surface_of(c, grid),
			u32(image.colors()[k]), u32(image.shadows()[k]), u32(image.dx()[k]), u32(image.dy()[k]));
	};
	set.operator()<civ3::engine::surface_set_style0>(0);
	set.operator()<civ3::engine::surface_set_style_braces>(1);
	set.operator()<civ3::engine::surface_set_style_brackets>(2);
	if (!font_too) return;
	const civ3::ListPartLiveDefaults live = civ3::list_live_defaults(c);
	civ3::direct<civ3::engine::surface_set_font>(c, surface_of(c, grid),
		civ3::DrawingFont(c, live.fonts()[0]), civ3::DrawingFont(c, live.fonts()[1]),
		civ3::DrawingFont(c, live.fonts()[2]), civ3::DrawingFont::none(c));
}

void set_name_vtables(rc::Cpu&, NameList list, civ3::Vtable instance, civ3::Vtable virtual_base) {
	list.vtable() = instance;
	list.vbtable().virtual_base<civ3::ArenaVirtualBase>(1).vtable() = virtual_base;
}

// The vtables of the grid's class, set by its constructor and destructor.
void set_vtables(rc::Cpu&, ChoiceGrid grid) {
	const civ3::Form form = grid.form();
	const civ3::ListBoxBase part = grid.part();
	form.window().vtable() = CIV3_VTABLE(choice_grid_form_vtable);
	form.surface().vtable() = CIV3_VTABLE(choice_grid_surface_vtable);
	part.vtable() = CIV3_VTABLE(choice_grid_part_vtable);
	form.vtordisp() = static_cast<int32_t>(civ3::bytes_of(form) - civ3::bytes_of(grid.fixed_form()));
	part.vtordisp() = static_cast<int32_t>(civ3::bytes_of(part) - civ3::bytes_of(grid.fixed_part()));
}

// The grid of a method entered at its form (past the vtordisp).

void reset_picture_settings(ChoiceGrid grid) {
	grid.selected_frame() = 0;
	grid.scale_num() = 1;
	grid.scale_den() = 1;
	grid.cell_width() = 0;
	grid.cell_height() = 0;
	grid.caption_width() = 0;
	grid.line_height() = 0;
	grid.draw_picture() = nullptr;
	grid.select_picture() = nullptr;
	for (uint32_t k = 0; k < 7; ++k) grid.press_handlers()[k] = nullptr;
}

} // namespace

// ------------------------------------------------------------ making and unmaking

// The constructor (complete: also the virtual bases).
ChoiceGrid civ3::ui::choice_grid_construct(rc::Cpu& c, ChoiceGrid self, uint32_t most_derived) {
	if (most_derived) {
		self.vbtable() = CIV3_VTABLE(choice_grid_vbtable);
		civ3::direct<civ3::engine::form_construct>(c, self.fixed_form());
		direct<list_part_construct>(c, self.fixed_part());
	}
	direct<table_construct>(c, self.regions());
	const NameList list = self.pictures();
	list.vbtable() = CIV3_VTABLE(choice_grid_names_vbtable);
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	list.base_arena() = staged_object_arena(c);
	staged_object_arena(c) = nullptr;
	set_name_vtables(c, list, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
	list.first() = 0;
	list.cursor() = 0;
	list.count() = 0;
	list.index() = 0;
	list.arena() = 0;
	set_name_vtables(c, list, CIV3_VTABLE(choice_grid_names_vtable), CIV3_VTABLE(choice_grid_names_vbase_vtable));
	set_vtables(c, self);
	reset_picture_settings(self);
	self.frame_color() = choice_grid_frame_color(c);
	styles_from_defaults(c, self, true);
	return self;
}
CIV3_ADAPTER(choice_grid_construct, civ3::ui::choice_grid_construct);

// The reset: the cursor, the list part, the fields, the pictures and the
// regions cleared, and the default styles; no fonts.
void civ3::ui::choice_grid_reset(rc::Cpu& c, ChoiceGrid self) {
	civ3::direct<civ3::engine::form_reset>(c, self.form());
	direct<list_part_reset>(c, self.part());
	reset_picture_settings(self);
	name_list_clear_inline(c, self.pictures());
	direct<region_map_clear>(c, self.regions());
	self.frame_color() = choice_grid_frame_color(c);
	styles_from_defaults(c, self, false);
	civ3::direct<civ3::engine::surface_set_font>(c, self.form().surface(),
		civ3::DrawingFont::none(c), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
}
CIV3_ADAPTER(choice_grid_reset, civ3::ui::choice_grid_reset);

// The destructor, entered at the form.
void civ3::ui::choice_grid_destruct(rc::Cpu& c, Form form) {
	const ChoiceGrid self = ChoiceGrid::from_form(form);
	set_vtables(c, self);
	direct<choice_grid_reset>(c, self);
	const NameList list = self.pictures();
	set_name_vtables(c, list, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
	name_list_clear_inline(c, list);
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	staged_object_arena(c) = list.base_arena();
	direct<table_destruct>(c, self.regions());
}
CIV3_ADAPTER(choice_grid_destruct, civ3::ui::choice_grid_destruct);

// The pictures' list's clear, entered at its virtual base.
void civ3::ui::choice_grid_names_clear(rc::Cpu& c, gaddr<void> base) {
	const NameList list = NameList::from_arena_base(civ3::ArenaVirtualBase(c, base.as<civ3::ArenaVirtualBase>()));
	set_name_vtables(c, list, CIV3_VTABLE(name_list_base_vtable2), CIV3_VTABLE(name_list_base_vbase_vtable2));
	name_list_clear_inline(c, list);
}
CIV3_ADAPTER(choice_grid_names_clear, civ3::ui::choice_grid_names_clear);

// The deleting destructor frees the pictures' list when it has no arena.
NameList civ3::ui::choice_grid_names_delete(rc::Cpu& c, gaddr<void> base, uint32_t flags) {
	const NameList list = NameList::from_arena_base(civ3::ArenaVirtualBase(c, base.as<civ3::ArenaVirtualBase>()));
	direct<choice_grid_names_clear>(c, base);
	list.base_vtable() = CIV3_VTABLE(arena_object_vtable);
	const gaddr<civ3::Arena> arena = list.base_arena();
	staged_object_arena(c) = arena;
	if ((flags & 1) && list) {
		if (!arena) direct<crt::free>(c, list.ptr());
		staged_object_arena(c) = nullptr;
	}
	return list;
}
CIV3_ADAPTER(choice_grid_names_delete, civ3::ui::choice_grid_names_delete);

// ------------------------------------------------------------ filling

// The reset, the default styles and fonts, and the captions' arena of
// `bytes`.
uint32_t civ3::ui::choice_grid_prepare(rc::Cpu& c, ChoiceGrid self, int32_t bytes) {
	direct<choice_grid_reset>(c, self);
	styles_from_defaults(c, self, true);
	return direct<list_part_set_allocation>(c, self.part(), bytes);
}
CIV3_ADAPTER(choice_grid_prepare, civ3::ui::choice_grid_prepare);

// The reset and the captions made in an arena of the owner's.
uint32_t civ3::ui::choice_grid_set_arena(rc::Cpu& c, ChoiceGrid self, gaddr<Arena> arena) {
	direct<choice_grid_reset>(c, self);
	return direct<list_part_set_arena>(c, self.part(), arena);
}
CIV3_ADAPTER(choice_grid_set_arena, civ3::ui::choice_grid_set_arena);

// A picture (3 for none) and its caption, if it has one. The lists give
// 4 when either add fails.
uint32_t civ3::ui::popup_picture_set(rc::Cpu& c, ChoiceGrid self, gaddr<Sprite> picture, gaddr<const char> caption, int32_t id) {
	if (!picture) return 3;
	const NameList list = self.pictures();
	list.name().set(picture.as<int8_t>());
	list.unknown_20() = 0;
	list.tag() = 0;
	if (civ3::direct<civ3::ui::picture_list_add>(c, list, u32(id))) return 4;
	if (!caption) return 0;
	const NameList rows = self.part().rows();
	rows.name().set(caption.as<int8_t>());
	rows.unknown_20() = 0;
	rows.tag() = 0;
	return civ3::direct<civ3::ui::name_list_add>(c, rows, id) ? 4 : 0;
}
CIV3_ADAPTER(popup_picture_set, civ3::ui::popup_picture_set);

// The layout: the cells' size from the pictures' (scaled) and the
// captions' widths, the part's rows and columns from its flags (1: rows from
// its height; 2: columns from its width) or the count. 7 without pictures.
uint32_t civ3::ui::choice_grid_layout(rc::Cpu& c, ChoiceGrid self) {
	const NameList list = self.pictures();
	if (!u32(list.count())) return 7;
	styles_from_part(c, self);
	self.caption_width() = 0;
	self.cell_width() = 0;
	self.cell_height() = 0;
	for (int32_t left = list.count().get(); left > 0; --left) {
		list.advance();
		civ3::Sprite sprite = civ3::Sprite::none(c);
		if (list.cursor().get()) sprite = civ3::cast<civ3::Sprite>(c, cursor_item_word(c, list));
		const NameList rows = self.part().rows();
		rows.advance();
		gaddr<const char> caption = nullptr;
		if (rows.cursor()) caption = cursor_item_word(c, rows).as<const char>();
		const int32_t num = self.scale_num().get(), den = self.scale_den().get();
		const int32_t w = divide(c, sprite.width() * num, den, "choice_grid_layout");
		if (self.cell_width().get() <= w) self.cell_width() = w;
		const int32_t h = divide(c, sprite.height() * num, den, "choice_grid_layout");
		if (self.cell_height().get() <= h) self.cell_height() = h;
		const int32_t tw = static_cast<int32_t>(civ3::direct<civ3::engine::surface_text_width>(c,
			self.form().surface(), caption));
		if (self.caption_width().get() <= tw) self.caption_width() = tw;
	}
	const int32_t lh = static_cast<int32_t>(civ3::direct<civ3::engine::surface_line_height>(c,
		self.form().surface()));
	self.line_height() = lh;
	const int32_t tall = lh > self.cell_height().get() ? lh : self.cell_height().get();
	const ListBoxBase part = self.part();
	part.row_height() = part.gap().get() + tall;
	part.column_width() = u32(self.cell_width().get() + 2 * part.margin().get() + self.caption_width().get());
	const int32_t n = list.count().get();
	part.column_rows() = u32(n < part.most_column_rows().get() ? n : part.most_column_rows().get());
	if (part.flags().get() & 1 && part.height().get()) {
		part.column_rows() = divide(c, part.height().get(), part.row_height().get(), "choice_grid_layout");
		part.window_height() = part.height();
	} else {
		part.window_height() = u32(part.row_height().get() * part.column_rows().get() + part.gap().get());
	}
	if (part.flags().get() & 2 && part.width().get()) {
		part.columns() = divide(c, part.width().get(), part.column_width().get(), "choice_grid_layout");
		part.window_width() = part.width();
		return 0;
	}
	const int32_t per = part.column_rows().get();
	part.columns() = divide(c, per + n - 1, per, "choice_grid_layout");
	const int32_t wide = (part.column_width().get() + part.gap().get()) * part.columns().get() - part.gap().get();
	part.window_width() = part.width().get() > wide ? part.width().get() : wide;
	return 0;
}
CIV3_ADAPTER(choice_grid_layout, civ3::ui::choice_grid_layout);

// The attach (the list part's slot 4): the layout, the window made in
// `parent` at x, y (a child unless the parent has flag 0x1000), and a
// region per picture, in columns.
uint32_t civ3::ui::choice_grid_attach(rc::Cpu& c, ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t style) {
	if (!parent) return 3;
	const ChoiceGrid self = ChoiceGrid::from_part(entry);
	direct<choice_grid_layout>(c, self);
	self.part().x() = x;
	self.part().y() = y;
	if (!(parent.flags().get() & 0x1000)) style |= 0x100000;
	const civ3::ListBoxBase columns = self.part();
	if (const uint32_t error = civ3::direct<civ3::engine::window_create>(c, self.form(), x, y,
		columns.window_width(), columns.window_height(), civ3::gaddr<const char>(nullptr), style, parent, civ3::Window::none(c),
		civ3::engine::WindowFrameMetrics::none(c)))
		return error;
	const NameList list = self.pictures();
	civ3::direct<civ3::ui::region_map_reset>(c, self.regions(), u32(list.count()));
	int32_t left = 0, right = self.cell_width().get();
	int32_t top = std::abs(columns.row_height().get() - self.cell_height().get()) >> 1;
	int32_t bottom = columns.row_height().get() + top;
	seek(list, -1);
	for (int32_t col = 0; col < columns.columns().get(); ++col) {
		for (int32_t row = 0; row < columns.column_rows().get(); ++row) {
			uint32_t id = 0;
			if (list.first()) {
				list.advance();
				id = u32(list.at_cursor().id());
			}
			civ3::direct<civ3::ui::region_map_add>(c, self.regions(), static_cast<int32_t>(id),
				0, left, top, right - left, bottom - top, civ3::gaddr<const char>(nullptr));
			top += columns.row_height().get();
			bottom += columns.row_height().get();
			if (list.index().get() == list.count().get() - 1) break;
		}
		if (list.index().get() == list.count().get() - 1) break;
		// The next column's top restarts, but its bottom is the cells'
		// height, as the original sets it.
		bottom = self.cell_height().get();
		top = std::abs(columns.row_height().get() - bottom) >> 1;
		const int32_t step = columns.gap().get() + columns.column_width().get();
		left += step;
		right += step;
	}
	styles_from_part(c, self);
	return 0;
}
CIV3_ADAPTER(choice_grid_attach, civ3::ui::choice_grid_attach);

// The attach through the list part's vtable, past its vtordisp.
uint32_t civ3::ui::choice_grid_attach_thunk(rc::Cpu& c, ListBoxBase entry, Window parent, int32_t x, int32_t y, uint32_t style) {
	return direct<choice_grid_attach>(c, entry.adjusted_this(), parent, x, y, style);
}
CIV3_ADAPTER(choice_grid_attach_thunk, civ3::ui::choice_grid_attach_thunk);

// ------------------------------------------------------------ drawing

// One picture's cell: its background copied from the parent, its picture
// (scaled, centred) or the draw hook's (given the form), its frame if it is the selected one
// and the grid frames it, and its caption.
void civ3::ui::choice_grid_draw_item(rc::Cpu& c, ChoiceGrid self, int32_t at) {
	const Form parent = *self.form().window().parent();
	if (!parent) return;
	if (const civ3::JglObject jgl = *civ3::jgl_object_ptr(c); jgl)
		jgl.set_sprite_scale(c, u32(self.scale_num()), u32(self.scale_num()), u32(self.scale_den()));
	civ3::ListBoxBase part = self.part();
	const int32_t per = part.column_rows().get();
	const int32_t col = divide(c, at, per, "choice_grid_draw_item");
	int32_t x = col * (part.column_width().get() + part.gap().get());
	int32_t y = (at - per * col) * part.row_height().get() + (part.gap().get() >> 1);
	const NameList list = self.pictures();
	if (!seek(list, at)) return;
	const NameList rows = self.part().rows();
	if (!seek(rows, at)) return;
	part = self.part();
	// The caption's rectangle, a local whose address the text draw takes.
	civ3::storage_t<civ3::UiRect> rect_storage{};
	const civ3::UiRect rect = civ3::local_view<civ3::UiRect>(rect_storage);
	rect.left() = x + self.cell_width().get() + 4;
	rect.top() = y;
	rect.right() = part.column_width().get() + x;
	rect.bottom() = part.row_height().get() + y;
	civ3::direct_at<civ3::engine::surface_copy_area>(c, 0x24, parent.surface(), self.form().surface(),
		u32(part.x().get() + x), u32(part.y().get() + y), u32(x), u32(y), u32(part.column_width()),
		u32(part.row_height()));
	const int32_t num = self.scale_num().get(), den = self.scale_den().get();
	const civ3::Sprite sprite = sprite_of(c, list);
	const int32_t h = divide(c, sprite.height() * num, den, "choice_grid_draw_item");
	y += (self.part().row_height().get() - h) / 2;
	const civ3::Sprite sprite2 = sprite_of(c, list);
	const int32_t w = divide(c, sprite2.width() * num, den, "choice_grid_draw_item");
	x += (self.cell_width().get() - w) / 2;
	if (const civ3::Code<void(civ3::Sprite, Form, uint32_t, int32_t, int32_t)> hook = self.draw_picture(); hook) {
		const uint32_t id = list.first() ? u32(list.at_cursor().id()) : 0;
		const civ3::Sprite picture = sprite_of(c, list);
		hook.at(c, 0x24, picture, self.form(), id, x, y);
		styles_from_part(c, self, 0x24);
	} else {
		const civ3::Sprite picture = sprite_of(c, list);
		civ3::direct_at<civ3::engine::sprite_draw>(c, 0x24, picture,
			self.form().surface(), u32(x), u32(y), civ3::Palette::none(c));
	}
	part = self.part();
	if (part.selected().get() == at && self.selected_frame().get()) {
		const civ3::Sprite picture = sprite_of(c, list);
		const int32_t fw = divide(c, picture.width() * self.scale_num().get(), self.scale_den().get(),
		                          "choice_grid_draw_item");
		const uint32_t color = self.frame_color().get();
		civ3::direct_at<civ3::engine::surface_draw_frame>(c, 0x24, self.form().surface(), u32(x), u32(y + 1),
			u32(fw + x - 1), u32(part.row_height().get() + y + 1 - 3), color, color);
	}
	const NameList rows2 = self.part().rows();
	if (!rows2.first().get()) return;
	const gaddr<int8_t> text = rows2.current().name().get();
	if (!text) return;
	const uint32_t n = static_cast<uint32_t>(civ3::Bytes(c, text).str().size());
	civ3::direct_at<civ3::engine::surface_draw_text_left_in_rect>(c, 0x24,
		self.form().surface(), text.as<const char>(), rect.as<civ3::Clip>(), static_cast<int32_t>(n));
}
CIV3_ADAPTER(choice_grid_draw_item, civ3::ui::choice_grid_draw_item);

// ------------------------------------------------------------ input

// The index of the picture of `id` (the cursor left on it), or the count.
int32_t civ3::ui::choice_grid_find(rc::Cpu&, ChoiceGrid self, int32_t id) {
	const NameList list = self.pictures();
	if (!list.first()) return list.index();
	list.index() = 0;
	list.cursor() = list.first();
	for (int32_t k = 0; k < list.count(); ++k) {
		if (list.at_cursor().id() == id) break;
		list.index() += 1;
		list.cursor() = list.at_cursor().next().get();
	}
	return list.index();
}
CIV3_ADAPTER(choice_grid_find, civ3::ui::choice_grid_find);

// The id of picture `at`, counted from the end when negative.
int32_t civ3::ui::choice_grid_id_at(rc::Cpu&, ChoiceGrid self, int32_t at) {
	const NameList list = self.pictures();
	seek(list, at);
	return list.first() ? list.at_cursor().id().get() : 0;
}
CIV3_ADAPTER(choice_grid_id_at, civ3::ui::choice_grid_id_at);
