// The military advisor's screen (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/ui/advisor_military.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"

#include <cstring>

CIV3_HAND_WRITTEN(process_text_snippet);
CIV3_HAND_WRITTEN(int_vector_destruct);
CIV3_HAND_WRITTEN(military_advisor_destruct);
CIV3_HAND_WRITTEN(int_vector_construct);
CIV3_HAND_WRITTEN(unit_row_make);
CIV3_HAND_WRITTEN(unit_row_reset);
CIV3_HAND_WRITTEN(unit_rows_erase);
CIV3_HAND_WRITTEN(unit_rows_insert);
CIV3_HAND_WRITTEN(unit_rows_resize);
CIV3_HAND_WRITTEN(unit_rows_size);
CIV3_HAND_WRITTEN(table_construct);
CIV3_HAND_WRITTEN(button_construct);
CIV3_HAND_WRITTEN(unit_rows_free);
CIV3_HAND_WRITTEN(surface_draw_text_rect_with_font);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

constexpr uint32_t row_size = 0x1c;

// The strlen of what guest memory holds there.
uint32_t text_length(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(std::strlen(ptr(c, text))); }

} // namespace

void advisor_say_snippet(rc::Cpu& c, AdvisorWords self, int32_t advisor, uint32_t snippet) {
	if (advisor == 6) return;
	const uint32_t text = self.addr + 0x108 + 0x100 * u32(advisor);
	rc::wr8(c.mem, text, 0);
	call(c, civ3_process_text_snippet, {snippet, text});
}

void military_advisor_lay_out_rows(rc::Cpu& c, uint32_t self) {
	const auto put = [&](uint32_t at, uint32_t v) { rc::wr32(c.mem, self + at, v); };
	for (uint32_t k = 0; k < 6; ++k) {
		const uint32_t y = 0x190 + 0x2d * k;
		for (const auto& [at, x] : {std::pair{0x6640u, 0x1e8u}, std::pair{0x8f68u, 0x3bfu}, std::pair{0xb890u, 0xbcu}, std::pair{0xe1b8u, 0x27fu}}) {
			put(at + 8 * k, x);
			put(at + 8 * k + 4, y);
		}
	}
	put(0xef90, 0x4a);
	put(0xef94, 0x162);
	put(0xef98, 0x4a);
	put(0xef9c, 0x280);
	put(0xfd48, 0x3cc);
	put(0xfd4c, 0x162);
	put(0xfd50, 0x3cc);
	put(0xfd54, 0x280);
}

bool military_unit_captured(rc::Cpu& c, uint32_t, int32_t p, Unit unit) {
	return unit.owner() == p && unit.race() != player(c, p).race();
}

void military_draw_text_in(rc::Cpu& c, uint32_t surface, uint32_t font, uint32_t text, uint32_t rect) {
	if (text) call_method(c, civ3_surface_draw_text_rect_with_font, surface, {font, text, rect, text_length(c, text)});
}

void unit_rows_clear(rc::Cpu& c, uint32_t rows) {
	const uint32_t first = rc::rd32(c.mem, rows + 4), end = rc::rd32(c.mem, rows + 8);
	for (uint32_t row = first; row != end; row += row_size) call_method(c, civ3_int_vector_destruct, row);
	rc::wr32(c.mem, rows + 8, first);
}

namespace {

// The screen's members: its two tables of rows; its buttons, one and five
// arrays of them; the region map of its hot areas and five sprites; and its
// scroll bars, four, two arrays of six and four more.
constexpr uint32_t rows_mine = 0x5b8, rows_shown = 0x5d4;
constexpr uint32_t button_at = 0x3604, regions_at = 0x100a8, sprites_at = 0x10108;
constexpr struct { uint32_t at, n; } button_arrays[] = {{0x3d48, 6}, {0x6670, 6}, {0x8f98, 6}, {0xb8c0, 6}, {0xe1e8, 2}, {0xefa0, 2}};
constexpr uint32_t bars_before[] = {0x101e4, 0x115a4, 0x12964, 0x13d24}, bar_arrays[] = {0x150e4, 0x1c764},
                   bars_after[] = {0x23de4, 0x251a4, 0x26564, 0x27924};

} // namespace

uint32_t military_advisor_construct(rc::Cpu& c, uint32_t self) {
	// The blank row its tables grow with and the allocator's byte it is made
	// with, where the original's frame has them; the calls go below the frame.
	constexpr uint32_t depth = 0x4c;
	const uint32_t blank = c.esp - 0x28, allocator = c.esp - 0x39;
	const uint32_t a = self;
	method_at(c, depth, civ3_form_construct, a);
	method_at(c, depth, civ3_sprite_construct, a + 0x580);
	set_form_vtables(c, a, globals::advisor_vtable, globals::advisor_part_vtable);
	// The original's allocators are a byte of its frame that nothing set: an
	// empty class's, which nothing reads; the rewrite's are 0.
	rc::wr8(c.mem, allocator, 0);
	const auto types = [&] { return rc::rd32(c.mem, globals::scenario_unit_type_count); };
	const auto blank_row = [&] {
		method_at(c, depth, civ3_int_vector_construct, blank, {allocator});
		method_at(c, depth, civ3_unit_row_reset, blank);
	};
	for (const uint32_t at : {rows_mine, rows_shown}) {
		const UnitRows rows(c, a + at);
		rows.allocator() = 0;
		dead_stack_copied(c, rows.allocator().addr, 1);
		rows.first().set(0);
		rows.last().set(0);
		rows.end().set(0);
		rows.row_count() = 0;
		rows.player() = -1;
		method_at(c, depth, civ3_unit_rows_erase, rows.addr, {0, 0});
		blank_row();
		const uint32_t n = types();
		const uint32_t size = method_at(c, depth, civ3_unit_rows_size, rows.addr);
		if (size < n) {
			const uint32_t last = rows.last().get();
			method_at(c, depth, civ3_unit_rows_insert, rows.addr, {last, n - method_at(c, depth, civ3_unit_rows_size, rows.addr), blank});
		} else if (n < method_at(c, depth, civ3_unit_rows_size, rows.addr)) {
			method_at(c, depth, civ3_unit_rows_erase, rows.addr, {rows.first().get() + n * UnitRow::size, rows.last().get()});
		}
		method_at(c, depth, civ3_int_vector_destruct, blank);
		rows.listed() = 0;
	}
	method_at(c, depth, civ3_button_construct, a + button_at);
	for (const auto& b : button_arrays)
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(a + b.at), Button::size, b.n, entries::button_construct,
		                                               entries::button_destruct);
	method_at(c, depth, civ3_table_construct, a + regions_at);
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(a + sprites_at), Sprite::size, 5u, entries::sprite_construct,
	                                               entries::sprite_destruct);
	for (const uint32_t at : bars_before) method_at(c, depth, civ3_scroll_bar_construct, a + at);
	for (const uint32_t at : bar_arrays)
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(a + at), uint32_t{sizeof(ScrollBarLayout)}, 6u,
		                                               entries::scroll_bar_construct, entries::scroll_bar_destruct);
	for (const uint32_t at : bars_after) method_at(c, depth, civ3_scroll_bar_construct, a + at);
	set_form_vtables(c, a, globals::military_advisor_vtable, globals::military_advisor_part_vtable);
	rc::wr32(c.mem, a + 0x5f4, 0);
	rc::wr32(c.mem, a + 0x5f0, 0);
	// Both tables emptied and made anew, as many rows as the unit types: the
	// first from a blank row made as before, the second from a new one.
	for (const uint32_t at : {rows_mine, rows_shown}) {
		const UnitRows rows(c, a + at);
		rows.row_count() = 0;
		rows.player() = -1;
		method_at(c, depth, civ3_unit_rows_erase, rows.addr, {rows.first().get(), rows.last().get()});
		uint32_t value = blank;
		if (at == rows_mine)
			blank_row();
		else
			value = method_at(c, depth, civ3_unit_row_make, blank);
		method_at(c, depth, civ3_unit_rows_resize, rows.addr, {types(), value});
		method_at(c, depth, civ3_int_vector_destruct, blank);
		rows.listed() = 0;
	}
	return self;
}

namespace {

// A scroll bar's destructor inlined with both its buttons' called.
void destruct_bar_calling(rc::Cpu& c, uint32_t at) {
	const ScrollBar bar(c, at);
	set_form_vtables(c, at, globals::scroll_bar_vtable, globals::scroll_bar_part_vtable);
	call_method(c, civ3_scroll_bar_reset, at);
	destruct_button(c, bar.last().addr);
	destruct_button(c, bar.first().addr);
	call_method(c, civ3_form_destruct, at);
}

} // namespace

// Its members' destructors, in the reverse of their construction, as the
// original inlines them.
void military_advisor_destruct(rc::Cpu& c, uint32_t self) {
	const uint32_t a = self;
	set_form_vtables(c, a, globals::military_advisor_vtable, globals::military_advisor_part_vtable);
	destruct_scroll_bar(c, a + bars_after[3]);
	destruct_scroll_bar(c, a + bars_after[2]);
	destruct_bar_calling(c, a + bars_after[1]);
	destruct_bar_calling(c, a + bars_after[0]);
	for (const uint32_t at : {bar_arrays[1], bar_arrays[0]})
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(a + at), uint32_t{sizeof(ScrollBarLayout)}, 6u,
		                                           entries::scroll_bar_destruct);
	for (int k = 3; k >= 0; --k) destruct_bar_calling(c, a + bars_before[k]);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(a + sprites_at), Sprite::size, 5u, entries::sprite_destruct);
	destruct_table(c, a + regions_at);
	for (int k = 5; k >= 0; --k)
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(a + button_arrays[k].at), Button::size, button_arrays[k].n,
		                                           entries::button_destruct);
	destruct_button_inline(c, a + button_at);
	call_method(c, civ3_unit_rows_free, a + rows_shown);
	call_method(c, civ3_unit_rows_free, a + rows_mine);
	destruct_sprite(c, a + 0x580);
	call_method(c, civ3_form_destruct, a);
}

int32_t military_advisor_kind(rc::Cpu&, uint32_t) { return 2; }

bool military_advisor_closing(rc::Cpu& c, uint32_t self) { return rc::rd8(c.mem, self + 0x28d35) != 0; }

uint32_t military_advisor_delete(rc::Cpu& c, uint32_t self, int32_t flags) {
	call_method(c, civ3_military_advisor_destruct, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self));
	return self;
}

uint32_t military_advisor_surface_delete(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<military_advisor_delete>(c, surface - Form::surface_at, flags);
}

} // namespace civ3::ui

CIV3_ADAPTER(advisor_say_snippet, civ3::ui::advisor_say_snippet);
CIV3_ADAPTER(military_advisor_lay_out_rows, civ3::ui::military_advisor_lay_out_rows);
CIV3_ADAPTER(military_unit_captured, civ3::ui::military_unit_captured);
CIV3_ADAPTER(military_draw_text_in, civ3::ui::military_draw_text_in);
CIV3_ADAPTER(unit_rows_clear, civ3::ui::unit_rows_clear);
CIV3_ADAPTER(military_advisor_construct, civ3::ui::military_advisor_construct);
CIV3_ADAPTER(military_advisor_destruct, civ3::ui::military_advisor_destruct);
CIV3_ADAPTER(military_advisor_kind, civ3::ui::military_advisor_kind);
CIV3_ADAPTER(military_advisor_closing, civ3::ui::military_advisor_closing);
CIV3_ADAPTER(military_advisor_delete, civ3::ui::military_advisor_delete);
CIV3_ADAPTER(military_advisor_surface_delete, civ3::ui::military_advisor_surface_delete);
