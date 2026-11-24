// The military advisor's screen (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/guest/code.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/scenario.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/advisor_military.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/bytes.h"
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
uint32_t text_length(rc::Cpu& c, uint32_t text) { return static_cast<uint32_t>(Bytes(c, text).str().size()); }

} // namespace

void advisor_say_snippet(rc::Cpu& c, AdvisorWords self, int32_t advisor, uint32_t snippet) {
	if (advisor == 6) return;
	const Text<0x100> word = self.words()[u32(advisor)];
	word.bytes()[0] = 0;
	civ3::direct<civ3::engine::process_text_snippet>(c, snippet, word.addr);
}

void military_advisor_lay_out_rows(rc::Cpu& c, uint32_t self) {
	const MilitaryAdvisor screen(c, self);
	for (uint32_t k = 0; k < 6; ++k) {
		const int32_t y = 0x190 + 0x2d * static_cast<int32_t>(k);
		const auto place = [&](const Array<Field<int32_t>, 2>& point, int32_t x) {
			point[0] = x;
			point[1] = y;
		};
		place(screen.our_city_scrolls()[k], 0x1e8);
		place(screen.shown_city_scrolls()[k], 0x3bf);
		place(screen.our_type_scrolls()[k], 0xbc);
		place(screen.shown_type_scrolls()[k], 0x27f);
	}
	const auto edge = [](UiRect rect, int32_t x) {
		rect.left() = x;
		rect.top() = 0x162;
		rect.right() = x;
		rect.bottom() = 0x280;
	};
	edge(screen.left_list_edge(), 0x4a);
	edge(screen.right_list_edge(), 0x3cc);
}

bool military_unit_captured(rc::Cpu& c, uint32_t, int32_t p, Unit unit) {
	return unit.owner() == p && unit.race() != player(c, p).race();
}

void military_draw_text_in(rc::Cpu& c, uint32_t surface, uint32_t font, uint32_t text, uint32_t rect) {
	if (text) civ3::direct<civ3::engine::surface_draw_text_rect_with_font>(c, civ3::Surface(c, surface),
		civ3::DrawingFont(c, font), text, civ3::Clip(c, rect), static_cast<int32_t>(text_length(c, text)));
}

void unit_rows_clear(rc::Cpu& c, uint32_t rows) {
	const UnitRows entries(c, rows);
	const uint32_t first = entries.first().get(), end = entries.last().get();
	for (uint32_t row = first; row != end; row += row_size) civ3::direct<civ3::units::int_vector_destruct>(c,
		civ3::biq::IntVector(c, row));
	entries.last().set(first);
}

uint32_t military_advisor_construct(rc::Cpu& c, uint32_t self) {
	// The blank row its tables grow with and the allocator's byte it is made
	// with, where the original's frame has them; the calls go below the frame.
	constexpr uint32_t depth = 0x4c;
	const Frame frame(c);
	const UnitRow blank = frame.local<UnitRow>(0x28);
	const auto allocator = frame.local<uint8_t>(0x39);
	const MilitaryAdvisor screen(c, self);
	civ3::direct_at<civ3::engine::form_construct>(c, depth, screen.form());
	civ3::direct_at<civ3::engine::sprite_construct>(c, depth, Advisor(c, self).sprite());
	set_form_vtables(screen.form(), CIV3_VTABLE(advisor_vtable), CIV3_VTABLE(advisor_part_vtable));
	// The original's allocators are a byte of its frame that nothing set: an
	// empty class's, which nothing reads; the rewrite's are 0.
	allocator.set(0);
	const auto types = [&] { return static_cast<uint32_t>(civ3::the_scenario(c).unit_type_count().get()); };
	const auto blank_row = [&] {
		civ3::direct_at<civ3::units::int_vector_construct>(c, depth, civ3::biq::IntVector(c, blank.addr), allocator.addr);
		civ3::direct_at<civ3::ui::unit_row_reset>(c, depth, blank);
	};
	for (const UnitRows& rows : {screen.our_rows(), screen.shown_rows()}) {
		rows.allocator() = 0;
		dead_stack_copied(c, rows.allocator().addr, 1);
		rows.first().set(0);
		rows.last().set(0);
		rows.end().set(0);
		rows.row_count() = 0;
		rows.player() = -1;
		civ3::direct_at<civ3::ui::unit_rows_erase>(c, depth, rows.addr, 0, 0);
		blank_row();
		const uint32_t n = types();
		const uint32_t size = static_cast<uint32_t>(civ3::direct_at<civ3::ui::unit_rows_size>(c, depth, rows.addr));
		if (size < n) {
			const uint32_t last = rows.last().get();
			const uint32_t remaining = n - static_cast<uint32_t>(direct_at<unit_rows_size>(c, depth, rows.addr));
			direct_at<unit_rows_insert>(c, depth, rows.addr, last, remaining, blank.addr);
		} else if (n < static_cast<uint32_t>(civ3::direct_at<civ3::ui::unit_rows_size>(c, depth, rows.addr))) {
			civ3::direct_at<civ3::ui::unit_rows_erase>(c, depth, rows.addr, rows.first()[n].addr,
				rows.last().get());
		}
		civ3::direct_at<civ3::units::int_vector_destruct>(c, depth, civ3::biq::IntVector(c, blank.addr));
		rows.listed() = 0;
	}
	civ3::direct_at<civ3::ui::button_construct>(c, depth, screen.close_button());
	const auto construct_buttons = [&](const auto& buttons) {
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(buttons.addr), Button::size, buttons.count,
			::civ3::code_of<&civ3::ui::button_construct>().addr, ::civ3::code_of<&civ3::ui::button_destruct>().addr);
	};
	construct_buttons(screen.our_city_buttons());
	construct_buttons(screen.shown_city_buttons());
	construct_buttons(screen.our_type_buttons());
	construct_buttons(screen.shown_type_buttons());
	construct_buttons(screen.our_list_buttons());
	construct_buttons(screen.shown_list_buttons());
	civ3::direct_at<civ3::ui::table_construct>(c, depth, screen.hit_regions());
	direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(screen.sprites_before_navigation().addr),
		Sprite::size, screen.sprites_before_navigation().count + screen.navigation().count, ::civ3::code_of<&civ3::engine::sprite_construct>().addr,
	                                               ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	for (uint32_t k = 0; k < screen.page_bars().count; ++k)
		civ3::direct_at<civ3::ui::scroll_bar_construct>(c, depth, screen.page_bars()[k]);
	for (uint32_t k = 0; k < screen.row_bars().count; ++k)
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, gaddr<void>(screen.row_bars()[k].addr),
			uint32_t{sizeof(ScrollBarLayout)}, screen.row_bars()[k].count,
		                                               ::civ3::code_of<&civ3::ui::scroll_bar_construct>().addr, ::civ3::code_of<&civ3::ui::scroll_bar_destruct>().addr);
	for (uint32_t k = 0; k < screen.capture_bars().count; ++k)
		civ3::direct_at<civ3::ui::scroll_bar_construct>(c, depth, screen.capture_bars()[k]);
	set_form_vtables(screen.form(), CIV3_VTABLE(military_advisor_vtable), CIV3_VTABLE(military_advisor_part_vtable));
	screen.leader_count() = 0;
	screen.first_leader() = 0;
	// Both tables emptied and made anew, as many rows as the unit types: the
	// first from a blank row made as before, the second from a new one.
	for (const UnitRows& rows : {screen.our_rows(), screen.shown_rows()}) {
		rows.row_count() = 0;
		rows.player() = -1;
		civ3::direct_at<civ3::ui::unit_rows_erase>(c, depth, rows.addr, rows.first().get(), rows.last().get());
		uint32_t value = blank.addr;
		if (rows.addr == screen.our_rows().addr)
			blank_row();
		else
			value = civ3::direct_at<civ3::ui::unit_row_make>(c, depth, blank).addr;
		civ3::direct_at<civ3::ui::unit_rows_resize>(c, depth, rows.addr, types(), value);
		civ3::direct_at<civ3::units::int_vector_destruct>(c, depth, civ3::biq::IntVector(c, blank.addr));
		rows.listed() = 0;
	}
	return self;
}

namespace {

// A scroll bar's destructor inlined with both its buttons' called.
void destruct_bar_calling(rc::Cpu& c, ScrollBar bar) {
	set_form_vtables(bar.form(), CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	civ3::direct<civ3::ui::scroll_bar_reset>(c, bar);
	destruct_button(c, bar.last().addr);
	destruct_button(c, bar.first().addr);
	civ3::direct<civ3::engine::form_destruct>(c, bar.form());
}

} // namespace

// Its members' destructors, in the reverse of their construction, as the
// original inlines them.
void military_advisor_destruct(rc::Cpu& c, uint32_t self) {
	const MilitaryAdvisor screen(c, self);
	set_form_vtables(screen.form(), CIV3_VTABLE(military_advisor_vtable), CIV3_VTABLE(military_advisor_part_vtable));
	destruct_scroll_bar(c, screen.capture_bars()[3].addr);
	destruct_scroll_bar(c, screen.capture_bars()[2].addr);
	destruct_bar_calling(c, screen.capture_bars()[1]);
	destruct_bar_calling(c, screen.capture_bars()[0]);
	for (const auto& bars : {screen.row_bars()[1], screen.row_bars()[0]})
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(bars.addr), uint32_t{sizeof(ScrollBarLayout)}, bars.count,
		                                           ::civ3::code_of<&civ3::ui::scroll_bar_destruct>().addr);
	for (int k = 3; k >= 0; --k) destruct_bar_calling(c, screen.page_bars()[u32(k)]);
	direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(screen.sprites_before_navigation().addr),
		Sprite::size, screen.sprites_before_navigation().count + screen.navigation().count, ::civ3::code_of<&civ3::engine::sprite_destruct>().addr);
	destruct_table(c, screen.hit_regions().addr);
	const auto destruct_buttons = [&](const auto& buttons) {
		direct<crt::eh_vector_destructor_iterator>(c, gaddr<void>(buttons.addr), Button::size, buttons.count,
			::civ3::code_of<&civ3::ui::button_destruct>().addr);
	};
	destruct_buttons(screen.shown_list_buttons());
	destruct_buttons(screen.our_list_buttons());
	destruct_buttons(screen.shown_type_buttons());
	destruct_buttons(screen.our_type_buttons());
	destruct_buttons(screen.shown_city_buttons());
	destruct_buttons(screen.our_city_buttons());
	destruct_button_inline(c, screen.close_button().addr);
	civ3::direct<civ3::ui::unit_rows_free>(c, screen.shown_rows().addr);
	civ3::direct<civ3::ui::unit_rows_free>(c, screen.our_rows().addr);
	destruct_sprite(c, Advisor(c, self).sprite().addr);
	civ3::direct<civ3::engine::form_destruct>(c, screen.form());
}

int32_t military_advisor_kind(rc::Cpu&, uint32_t) { return 2; }

bool military_advisor_closing(rc::Cpu& c, uint32_t self) { return MilitaryAdvisor(c, self).closing().get() != 0; }

uint32_t military_advisor_delete(rc::Cpu& c, uint32_t self, int32_t flags) {
	civ3::direct<civ3::ui::military_advisor_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self));
	return self;
}

uint32_t military_advisor_surface_delete(rc::Cpu& c, uint32_t surface, int32_t flags) {
	return direct<military_advisor_delete>(c, Form::from_surface(Surface(c, surface)).addr, flags);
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
