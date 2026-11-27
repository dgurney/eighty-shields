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

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The strlen of what guest memory holds there.
uint32_t text_length(gaddr<const char> text) { return static_cast<uint32_t>(Bytes(text).str().size()); }

} // namespace

void advisor_say_snippet(AdvisorWords self, int32_t advisor, gaddr<const char> snippet) {
	if (advisor == 6) return;
	const Text<0x100> word = self.words()[u32(advisor)];
	word.bytes()[0] = 0;
	civ3::engine::process_text_snippet(snippet, word.ptr());
}

void military_advisor_lay_out_rows(MilitaryAdvisor self) {
	const MilitaryAdvisor screen = self;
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

bool military_unit_captured(MilitaryAdvisor, int32_t p, Unit unit) {
	return unit.owner() == p && unit.race() != player(p).race();
}

void military_draw_text_in(Surface surface, DrawingFont font, gaddr<const char> text, Clip rect) {
	if (text) civ3::engine::surface_draw_text_rect_with_font(surface, font, text, rect, static_cast<int32_t>(text_length(text)));
}

void unit_rows_clear(UnitRows rows) {
	const UnitRows entries = rows;
	const gaddr<UnitRow> first = entries.first().get(), end = entries.last().get();
	for (gaddr<UnitRow> row = first; row != end; row = row.plus(1)) civ3::units::int_vector_destruct(civ3::cast<biq::IntVector>(row));
	entries.last().set(first);
}

MilitaryAdvisor military_advisor_construct(MilitaryAdvisor self) {
	civ3::storage_t<uint8_t> allocator_storage{};
	// The blank row its tables grow with and the allocator's byte it is made
	// with, where the original's frame has them; the calls go below the frame.

	civ3::storage_t<UnitRow> blank_storage{};
	const UnitRow blank = civ3::local_view<UnitRow>(blank_storage);
	const auto allocator = civ3::local_view<uint8_t>(allocator_storage);
	const MilitaryAdvisor screen = self;
	civ3::engine::form_construct(screen.form());
	civ3::engine::sprite_construct(self.as<Advisor>().sprite());
	set_form_vtables(screen.form(), CIV3_VTABLE(advisor_vtable), CIV3_VTABLE(advisor_part_vtable));
	// The original's allocators are a byte of its frame that nothing set: an
	// empty class's, which nothing reads; the rewrite's are 0.
	allocator.set(0);
	const auto types = [&] { return static_cast<uint32_t>(civ3::the_scenario().unit_type_count().get()); };
	const auto blank_row = [&] {
		civ3::units::int_vector_construct(blank.as<civ3::biq::IntVector>(), allocator.ptr());
		civ3::ui::unit_row_reset(blank);
	};
	for (const UnitRows& rows : {screen.our_rows(), screen.shown_rows()}) {
		rows.allocator() = 0;

		rows.first().set(nullptr);
		rows.last().set(nullptr);
		rows.end().set(nullptr);
		rows.row_count() = 0;
		rows.player() = -1;
		civ3::ui::unit_rows_erase(rows, gaddr<UnitRow>(nullptr), gaddr<UnitRow>(nullptr));
		blank_row();
		const uint32_t n = types();
		const uint32_t size = static_cast<uint32_t>(civ3::ui::unit_rows_size(rows));
		if (size < n) {
			const gaddr<UnitRow> last = rows.last().get();
			const uint32_t remaining = n - static_cast<uint32_t>(unit_rows_size(rows));
			unit_rows_insert(rows, last, remaining, blank);
		} else if (n < static_cast<uint32_t>(civ3::ui::unit_rows_size(rows))) {
			civ3::ui::unit_rows_erase(rows, rows.first().get().plus(static_cast<int32_t>(n)), rows.last().get());
		}
		civ3::units::int_vector_destruct(blank.as<civ3::biq::IntVector>());
		rows.listed() = 0;
	}
	civ3::ui::button_construct(screen.close_button());
	const auto construct_buttons = [&](const auto& buttons) {
		crt::eh_vector_constructor_iterator(buttons.ptr(), Button::size, buttons.count, ::civ3::code_of<&civ3::ui::button_construct>(), ::civ3::code_of<&civ3::ui::button_destruct>());
	};
	construct_buttons(screen.our_city_buttons());
	construct_buttons(screen.shown_city_buttons());
	construct_buttons(screen.our_type_buttons());
	construct_buttons(screen.shown_type_buttons());
	construct_buttons(screen.our_list_buttons());
	construct_buttons(screen.shown_list_buttons());
	civ3::ui::table_construct(screen.hit_regions());
	crt::eh_vector_constructor_iterator(screen.sprites_before_navigation().ptr(), Sprite::size, screen.sprites_before_navigation().count + screen.navigation().count, ::civ3::code_of<&civ3::engine::sprite_construct>(), ::civ3::code_of<&civ3::engine::sprite_destruct>());
	for (uint32_t k = 0; k < screen.page_bars().count; ++k)
		civ3::ui::scroll_bar_construct(screen.page_bars()[k]);
	for (uint32_t k = 0; k < screen.row_bars().count; ++k)
		crt::eh_vector_constructor_iterator(screen.row_bars()[k].ptr(), uint32_t{sizeof(ScrollBarLayout)}, screen.row_bars()[k].count, ::civ3::code_of<&civ3::ui::scroll_bar_construct>(), ::civ3::code_of<&civ3::ui::scroll_bar_destruct>());
	for (uint32_t k = 0; k < screen.capture_bars().count; ++k)
		civ3::ui::scroll_bar_construct(screen.capture_bars()[k]);
	set_form_vtables(screen.form(), CIV3_VTABLE(military_advisor_vtable), CIV3_VTABLE(military_advisor_part_vtable));
	screen.leader_count() = 0;
	screen.first_leader() = nullptr;
	// Both tables emptied and made anew, as many rows as the unit types: the
	// first from a blank row made as before, the second from a new one.
	for (const UnitRows& rows : {screen.our_rows(), screen.shown_rows()}) {
		rows.row_count() = 0;
		rows.player() = -1;
		civ3::ui::unit_rows_erase(rows, rows.first().get(), rows.last().get());
		UnitRow value = blank;
		if (rows == screen.our_rows())
			blank_row();
		else
			value = civ3::ui::unit_row_make(blank);
		civ3::ui::unit_rows_resize(rows, types(), value);
		civ3::units::int_vector_destruct(blank.as<civ3::biq::IntVector>());
		rows.listed() = 0;
	}
	return self;
}

namespace {

// A scroll bar's destructor inlined with both its buttons' called.
void destruct_bar_calling(ScrollBar bar) {
	set_form_vtables(bar.form(), CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	civ3::ui::scroll_bar_reset(bar);
	destruct_button(bar.last());
	destruct_button(bar.first());
	civ3::engine::form_destruct(bar.form());
}

} // namespace

// Its members' destructors, in the reverse of their construction, as the
// original inlines them.
void military_advisor_destruct(MilitaryAdvisor self) {
	const MilitaryAdvisor screen = self;
	set_form_vtables(screen.form(), CIV3_VTABLE(military_advisor_vtable), CIV3_VTABLE(military_advisor_part_vtable));
	destruct_scroll_bar(screen.capture_bars()[3]);
	destruct_scroll_bar(screen.capture_bars()[2]);
	destruct_bar_calling(screen.capture_bars()[1]);
	destruct_bar_calling(screen.capture_bars()[0]);
	for (const auto& bars : {screen.row_bars()[1], screen.row_bars()[0]})
		crt::eh_vector_destructor_iterator(bars.ptr(), uint32_t{sizeof(ScrollBarLayout)}, bars.count, ::civ3::code_of<&civ3::ui::scroll_bar_destruct>());
	for (int k = 3; k >= 0; --k) destruct_bar_calling(screen.page_bars()[u32(k)]);
	crt::eh_vector_destructor_iterator(screen.sprites_before_navigation().ptr(), Sprite::size, screen.sprites_before_navigation().count + screen.navigation().count, ::civ3::code_of<&civ3::engine::sprite_destruct>());
	destruct_table(screen.hit_regions());
	const auto destruct_buttons = [&](const auto& buttons) {
		crt::eh_vector_destructor_iterator(buttons.ptr(), Button::size, buttons.count, ::civ3::code_of<&civ3::ui::button_destruct>());
	};
	destruct_buttons(screen.shown_list_buttons());
	destruct_buttons(screen.our_list_buttons());
	destruct_buttons(screen.shown_type_buttons());
	destruct_buttons(screen.our_type_buttons());
	destruct_buttons(screen.shown_city_buttons());
	destruct_buttons(screen.our_city_buttons());
	destruct_button_inline(screen.close_button());
	civ3::ui::unit_rows_free(screen.shown_rows());
	civ3::ui::unit_rows_free(screen.our_rows());
	destruct_sprite(self.as<Advisor>().sprite());
	civ3::engine::form_destruct(screen.form());
}

int32_t military_advisor_kind(MilitaryAdvisor) { return 2; }

bool military_advisor_closing(MilitaryAdvisor self) { return self.closing().get() != 0; }

MilitaryAdvisor military_advisor_delete(MilitaryAdvisor self, int32_t flags) {
	civ3::ui::military_advisor_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

MilitaryAdvisor military_advisor_surface_delete(Surface surface, int32_t flags) {
	return military_advisor_delete(Form::from_surface(surface).as<MilitaryAdvisor>(), flags);
}

} // namespace civ3::ui

