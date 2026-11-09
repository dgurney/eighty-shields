// The Civilopedia's sections' heads (civ3/include/civ3/ui/civilopedia_section.h).

#include "civ3/ui/civilopedia_section.h"

#include <cstring>

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/civilopedia_entry.h"
#include "civ3/ui/civilopedia_form.h"
#include "civ3/ui/civilopedia_page.h"

CIV3_HAND_WRITTEN(list_part_set_bounds_rect);
CIV3_HAND_WRITTEN(list_set_alternate_text_style);
CIV3_HAND_WRITTEN(list_set_selected_text_style);
CIV3_HAND_WRITTEN(popup_1bec_destruct);
CIV3_HAND_WRITTEN(popup_part_destruct);
CIV3_HAND_WRITTEN(window_blit);
CIV3_HAND_WRITTEN(window_scroll_v_range);
CIV3_HAND_WRITTEN(window_scroll_v_to);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(window_set_margin);
CIV3_HAND_WRITTEN(window_set_text_color);
CIV3_RECOMPILED(scroll_bar_defaults_large);
CIV3_RECOMPILED(tagged_list_box_construct);
CIV3_RECOMPILED(tagged_list_box_destruct);

namespace civ3::ui {

namespace {

using namespace civilopedia_page;

Civilopedia the_form(rc::Cpu& c) { return {c, globals::civilopedia}; }

uint32_t rgb565(rc::Cpu& c, uint32_t depth) { return virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0xb4); }

// The form at 0x74 of the list, where its destructors take it, and its
// list's part.
constexpr uint32_t list_form_at = 0x74, list_part_at = 0x5ec;
// A list box's window's slots that show and close it.
constexpr uint32_t show_slot = 0x4, close_slot = 0x8;
// The rows a page shows.
constexpr int32_t page_rows = 0xf;

// The sections' pictures, by number.
constexpr uint32_t large_icons[0x11] = {
    globals::str_civilopedia_menu_large,      globals::str_civilopedia_races_large,
    globals::str_civilopedia_tech_large,      globals::str_civilopedia_wonders_large,
    globals::str_civilopedia_swonder_large,   globals::str_civilopedia_cityimps_large,
    globals::str_civilopedia_govt_large,      globals::str_civilopedia_unit_large,
    globals::str_civilopedia_worker_large,    globals::str_civilopedia_terrain_large,
    globals::str_civilopedia_resources_large, globals::str_concepts_large,
    globals::str_civilopedia_menu_large,      globals::str_civilopedia_bonus_large,
    globals::str_civilopedia_lux_large,       globals::str_civilopedia_resources_large,
    globals::str_civilopedia_resources_large};
constexpr uint32_t small_icons[0x11] = {
    globals::str_civilopedia_menu_small,      globals::str_civilopedia_races_small,
    globals::str_civilopedia_tech_small,      globals::str_civilopedia_wonders_small,
    globals::str_civilopedia_swonder_small,   globals::str_civilopedia_cityimps_small,
    globals::str_civilopedia_govt_small,      globals::str_civilopedia_unit_small,
    globals::str_civilopedia_worker_small,    globals::str_civilopedia_terrain_small,
    globals::str_civilopedia_resources_small, globals::str_concepts_small,
    globals::str_civilopedia_menu_small,      globals::str_civilopedia_bonus_small,
    globals::str_civilopedia_lux_small,       globals::str_civilopedia_resources_small,
    globals::str_civilopedia_resources_small};

// The title's green and the small picture's red, each in the display's two
// formats.
constexpr uint32_t green565 = 0x80008000, green555 = 0x80004000, red565 = 0x8000f800, red555 = 0x80007c00;

} // namespace

void tagged_list_box_set_up(rc::Cpu& c, TaggedListBox self, gaddr<void> rect, int32_t capacity, gaddr<void> parent) {
	self.parent() = parent.addr;
	self.capacity() = capacity;
	if (!self.values()) self.values() = direct<crt::operator_new>(c, u32(capacity) * 4).addr;
	self.count() = 0;
	direct<list_box_clear>(c, self.box());
	call_method(c, civ3_list_part_set_bounds_rect, self.box().base().addr, {rect.addr, 0});
}

void tagged_list_box_add(rc::Cpu& c, TaggedListBox self, gaddr<const char> text, int32_t id, uint32_t value, uint32_t tag) {
	if (self.capacity() <= self.count()) return;
	rc::wr32(c.mem, self.values() + 4 * u32(self.count()), value);
	++self.count();
	direct<list_box_add>(c, self.box(), text, id, 1u);
	// The row added, which the rows' cursor is on.
	const NameList rows = self.box().base().rows();
	(rows.first() ? rows.current() : NameItem(c, 0)).unknown_8() = tag;
}

CivilopediaSection civilopedia_section_construct(rc::Cpu& c, CivilopediaSection self, int32_t number, uint32_t kinds,
                                                 gaddr<const char> name, int32_t kind) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = globals::civilopedia_entry_vtable;
	call_method(c, civ3_tagged_list_box_construct, self.list().addr, {1});
	e.kind() = kind;
	e.more_count() = -1;
	e.line_count() = -1;
	e.vtable() = globals::civilopedia_section_vtable;
	e.allowed().set(0);
	e.allowed_count() = 0;
	self.kinds() = kinds;
	e.record() = number;
	e.lines() = 0;
	e.more_lines() = 0;
	self.paged() = 0;
	self.listed() = 0;
	// The original leaves this as the heap had it, and its first choice
	// reads it (docs/re/departures.md, "A section's head's chosen row").
	self.chosen() = -1;
	// Its name and key copied whole, then cut to their fields.
	copy_str(c, e.name().addr, name.addr);
	rc::wr8(c.mem, e.name().addr + 0x3f, 0);
	copy_str(c, e.key().addr, globals::civilopedia_section_keys + 0x40 * u32(number));
	rc::wr8(c.mem, e.key().addr + 0x3f, 0);
	return self;
}

CivilopediaSection civilopedia_section_delete(rc::Cpu& c, CivilopediaSection self, uint32_t flags) {
	direct<civilopedia_section_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void civilopedia_section_destruct(rc::Cpu& c, CivilopediaSection self) {
	const CivilopediaEntry e = self.entry();
	e.vtable() = globals::civilopedia_section_vtable;
	self.paged() = 0;
	self.listed() = 0;
	free_texts(c, e);
	free_allowed(c, e);
	const uint32_t list = self.list().addr;
	direct<list_box_clear>(c, self.list().box());
	call_method(c, civ3_tagged_list_box_destruct, list + list_form_at);
	call_method(c, civ3_popup_1bec_destruct, list + list_part_at);
	call_method(c, civ3_popup_part_destruct, list + list_form_at);
	e.vtable() = globals::civilopedia_entry_vtable;
}

void civilopedia_section_draw_row(rc::Cpu& c, uint32_t form, int32_t id, int32_t, int32_t left, int32_t top) {
	call_virtual(c, the_form(c).entry(id).addr, CivilopediaEntry::icon_slot, {u32(left), u32(top), form});
}

void civilopedia_section_choose(rc::Cpu& c, int32_t id) {
	const Civilopedia form = the_form(c);
	const CivilopediaSection self(c, form.entry(form.current()).addr);
	if (self.chosen() == id) {
		self.chosen() = -1;
		call_virtual(c, self.list().box().window().addr, close_slot);
		direct<civilopedia_show_entry>(c, form, id, uint8_t{1});
		return;
	}
	self.paged() = 1;
	self.page() = civilopedia_first_letter(c, form.entry(id).name().addr);
	self.chosen() = id;
	form.step()->page() = self.page();
	direct<civilopedia_draw_alphabet>(c, form);
	call_method(c, civ3_window_blit, form.addr);
}

void civilopedia_section_page(rc::Cpu& c, CivilopediaSection self) {
	// The list's rectangle, where the original's frame has it; the calls go
	// below it.
	constexpr uint32_t depth = 0x78;
	const uint32_t rect = c.esp - 0x50;
	const Civilopedia form = the_form(c);
	const CivilopediaEntry e = self.entry();
	const ListBox list = self.list().box();
	const Page p(c, depth);
	p.head(e, green565, green555);
	p.plain_blue_links();
	if (form.step()->page() != 0) {
		self.paged() = 1;
		self.page() = static_cast<int8_t>(form.step()->page());
	}
	// The rows counted, and the first at or past the letter: its row and
	// what chooses it.
	int32_t rows = -1, row = 0, last = -1, chosen = -1;
	bool found = false;
	const auto count = [&](int32_t id, CivilopediaEntry entry) {
		const int8_t letter = civilopedia_first_letter(c, entry.name().addr);
		++rows;
		if (self.paged() && letter >= self.page() && !found) {
			self.page() = letter;
			found = true;
			row = rows;
			chosen = id;
		}
		last = id;
	};
	const auto lists = [&](int32_t i) {
		return i != e.place() && (self.kinds() & 1u << (u32(form.entry(i).kind()) & 0x1f)) != 0;
	};
	if (self.listed()) {
		for (int32_t i = 0; i < form.count(); ++i)
			if (lists(i)) count(i, form.entry(i));
	} else {
		call_at(c, depth, civ3_scroll_bar_defaults_large);
		const int32_t bounds[4] = {0x36, 0x77, 0x1d9, 0x2b1};
		std::memcpy(ptr(c, rect), bounds, sizeof bounds);
		direct_at<tagged_list_box_set_up>(c, depth, self.list(), gaddr<void>(rect), form.count().get(), gaddr<void>(form.addr));
		list.row_draw() = entries::civilopedia_section_draw_row;
		const uint32_t part = list.base().addr;
		method_at(c, depth, civ3_window_set_font, part, {form.fonts()[2], 0, 0});
		rgb565(c, depth);
		method_at(c, depth, civ3_window_set_text_color, part, {0x80000000, ~0u, 1, 1});
		rgb565(c, depth);
		method_at(c, depth, civ3_list_set_selected_text_style, part, {0x80000000, ~0u, 1, 1});
		rgb565(c, depth);
		method_at(c, depth, civ3_list_set_alternate_text_style, part, {0x80000000, ~0u, 1, 1});
		const uint32_t format = rgb565(c, depth);
		list.unknown_40() = 0;
		list.unknown_18() = static_cast<int32_t>(format == 1 ? 0x8000b2e0 : 0x80005960);
		list.row_color() = ~0u;
		list.unknown_20() = 0;
		method_at(c, depth, civ3_window_set_margin, list.window().addr, {0});
		list.base().gap() = 0;
		list.look() |= 1;
		list.selecting() = 1;
		direct_at<list_box_select_row>(c, depth, list, -1, 1);
		list.on_select() = entries::civilopedia_section_choose;
		list.base().unknown_4c() = 0x26;
		list.base().text_indent() = 0x2f;
		const auto add = [&](int32_t i) {
			direct_at<tagged_list_box_add>(c, depth, self.list(), gaddr<const char>(form.entry(i).name().addr), i, 0u, 0u);
		};
		if (e.kind() == CivilopediaEntry::main_section) {
			// The sections that list entries. What chooses a row here is
			// the section's number, not its entry, as the original has it.
			for (uint32_t number = 0; number < 0x11; ++number) {
				const int32_t i = form.section(number);
				if (form.entry(i).kind() != CivilopediaEntry::section) continue;
				add(i);
				count(static_cast<int32_t>(number), form.entry(i));
			}
		} else {
			for (int32_t i = 0; i < form.count(); ++i)
				if (lists(i)) {
					add(i);
					count(i, form.entry(i));
				}
		}
	}
	if (self.paged() && !found) {
		self.page() = civilopedia_first_letter(c, form.entry(last).name().addr);
		row = rows - 1;
		chosen = last;
	}
	// The list's first row: the letter's, as far as the list scrolls.
	int32_t first = 0;
	if (rows >= page_rows) {
		const int32_t most = list.lines() - page_rows;
		first = row <= most ? row : most < -1 ? -1 : most;
	}
	direct_at<list_box_select>(c, depth, list, chosen);
	list.top() = first;
	list_box_set_up(c, list, form.addr, ListBox::always, depth);
	const int32_t range = list.lines() - page_rows;
	const uint32_t window = list.window().addr;
	method_at(c, depth, civ3_window_scroll_v_range, window, {0, u32(range < 0 ? 0 : range)});
	method_at(c, depth, civ3_window_scroll_v_to, window, {u32(first)});
	list.window().window().flags() |= 0x80000;
	virtual_at(c, depth, window, show_slot, {0});
	if (!self.listed()) self.listed() = 1;
}

// As civilopedia_page::draw_file, but the sprite is released before the
// surface.
void civilopedia_section_picture(rc::Cpu& c, CivilopediaSection self, int32_t x, int32_t y) {
	constexpr uint32_t depth = icon_depth;
	const uint32_t surface = c.esp - icon_surface_at, sprite = c.esp - icon_sprite_at;
	method_at(c, depth, civ3_surface_construct, surface);
	method_at(c, depth, civ3_sprite_construct, sprite);
	method_at(c, depth, civ3_surface_init, surface, {0x80, 0x80, 0, 1, 0, 0});
	cut_whole(c, depth, surface, sprite, large_icons[u32(self.entry().record())]);
	method_at(c, depth, civ3_sprite_draw, sprite, {form_surface(c), u32(x + 1), u32(y + 1), 0});
	method_at(c, depth, civ3_sprite_release, sprite);
	method_at(c, depth, civ3_surface_release, surface);
	end_sprite(c, depth, sprite);
	method_at(c, depth, civ3_surface_destruct, surface);
}

void civilopedia_section_icon(rc::Cpu& c, CivilopediaSection self, int32_t x, int32_t y, uint32_t form) {
	small_ground(c, form, x, y, red565, red555);
	draw_file_sized(c, small_icons[u32(self.entry().record())], 0x20, window_surface(form), x + 2, y + 2);
}

void civilopedia_section_leave(rc::Cpu& c, CivilopediaSection self) {
	self.chosen() = -1;
	call_virtual(c, self.list().box().window().addr, close_slot);
}

} // namespace civ3::ui

CIV3_ADAPTER(tagged_list_box_set_up, civ3::ui::tagged_list_box_set_up);
CIV3_ADAPTER(tagged_list_box_add, civ3::ui::tagged_list_box_add);
CIV3_ADAPTER(civilopedia_section_construct, civ3::ui::civilopedia_section_construct);
CIV3_ADAPTER(civilopedia_section_delete, civ3::ui::civilopedia_section_delete);
CIV3_ADAPTER(civilopedia_section_destruct, civ3::ui::civilopedia_section_destruct);
CIV3_ADAPTER(civilopedia_section_draw_row, civ3::ui::civilopedia_section_draw_row);
CIV3_ADAPTER(civilopedia_section_choose, civ3::ui::civilopedia_section_choose);
CIV3_ADAPTER(civilopedia_section_page, civ3::ui::civilopedia_section_page);
CIV3_ADAPTER(civilopedia_section_picture, civ3::ui::civilopedia_section_picture);
CIV3_ADAPTER(civilopedia_section_icon, civ3::ui::civilopedia_section_icon);
CIV3_ADAPTER(civilopedia_section_leave, civ3::ui::civilopedia_section_leave);
