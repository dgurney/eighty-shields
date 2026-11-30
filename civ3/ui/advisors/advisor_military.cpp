// The military advisor's screen (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/engine/text.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/scenario.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/advisor_military.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/text.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screen_lifetimes.h"
#include "civ3/game/state.h"

#include <cstring>

namespace civ3::ui {

namespace {

// The strlen of what guest memory holds there.
uint32_t text_length(const char* text) { return static_cast<uint32_t>(std::strlen(text)); }

} // namespace

} // namespace civ3::ui

void civ3::AdvisorWords::say_snippet(int32_t advisor, const char* snippet) {
	AdvisorWords* self = this;
	if (advisor == 6) return;
	civ3::FixedString<0x100>& word = self->words[advisor];
	word[0] = 0;
	civ3::engine::process_text_snippet(snippet, word.ptr());
}

namespace civ3::ui {

void MilitaryAdvisor::lay_out_rows() {
	MilitaryAdvisor* self = this;
	MilitaryAdvisor* screen = self;
	for (uint32_t k = 0; k < 6; ++k) {
		const int32_t y = 0x190 + 0x2d * static_cast<int32_t>(k);
		const auto place = [&](int32_t (&point)[2], int32_t x) {
			point[0] = x;
			point[1] = y;
		};
		place(screen->our_city_scrolls[k], 0x1e8);
		place(screen->shown_city_scrolls[k], 0x3bf);
		place(screen->our_type_scrolls[k], 0xbc);
		place(screen->shown_type_scrolls[k], 0x27f);
	}
	const auto edge = [](UiRect* rect, int32_t x) {
		rect->left = x;
		rect->top = 0x162;
		rect->right = x;
		rect->bottom = 0x280;
	};
	edge(&screen->left_list_edge, 0x4a);
	edge(&screen->right_list_edge, 0x3cc);
}

bool MilitaryAdvisor::unit_captured(int32_t p, Unit* unit) {
	return unit->owner == p && unit->race != player(p)->race;
}

void military_draw_text_in(Surface* surface, DrawingFont* font, const char* text, Clip* rect) {
	if (text) civ3::engine::surface_draw_text_rect_with_font(surface, font, text, rect, static_cast<int32_t>(text_length(text)));
}

MilitaryAdvisor* military_advisor_construct(MilitaryAdvisor* self) {
	MilitaryAdvisor* screen = self;
	civ3::engine::form_construct(screen->form());
	civ3::engine::sprite_construct(&static_cast<Advisor*>(self)->sprite);
	new (screen->form()) civ3::Advisor;
	// Its tables: a blank row per unit type.
	for (UnitRows* rows : {&screen->our_rows.value, &screen->shown_rows.value}) {
		new (rows) UnitRows;
		unit_rows_reset(rows);
	}
	civ3::ui::button_construct(&screen->close_button);
	const auto construct_buttons = [&](auto& buttons) {
		crt::eh_vector_constructor_iterator(buttons, Button::size, std::size(buttons), &civ3::ui::button_construct, &civ3::ui::button_destruct);
	};
	construct_buttons(screen->our_city_buttons);
	construct_buttons(screen->shown_city_buttons);
	construct_buttons(screen->our_type_buttons);
	construct_buttons(screen->shown_type_buttons);
	construct_buttons(screen->our_list_buttons);
	construct_buttons(screen->shown_list_buttons);
	civ3::ui::table_construct(&screen->hit_regions);
	crt::eh_vector_constructor_iterator(&screen->sprites_before_navigation, Sprite::size, std::size(screen->sprites_before_navigation) + std::size(screen->navigation), &civ3::engine::sprite_construct, &civ3::engine::sprite_destruct);
	for (uint32_t k = 0; k < std::size(screen->page_bars); ++k)
		civ3::ui::scroll_bar_construct(&screen->page_bars[k]);
	for (uint32_t k = 0; k < std::size(screen->row_bars); ++k)
		crt::eh_vector_constructor_iterator(&screen->row_bars[k], uint32_t{sizeof(ScrollBar)}, std::size(screen->row_bars[k]), &civ3::ui::scroll_bar_construct, &civ3::ui::scroll_bar_destruct);
	for (uint32_t k = 0; k < std::size(screen->capture_bars); ++k)
		civ3::ui::scroll_bar_construct(&screen->capture_bars[k]);
	new (screen->form()) civ3::ui::MilitaryAdvisor;
	screen->leader_count = 0;
	screen->first_leader = nullptr;
	// Both tables emptied and made anew.
	for (UnitRows* rows : {&screen->our_rows.value, &screen->shown_rows.value}) unit_rows_reset(rows);
	return self;
}

namespace {

// A scroll bar's destructor inlined with both its buttons' called.
void destruct_bar_calling(ScrollBar* bar) {
	new (bar) civ3::ScrollBar;
	bar->reset_bar();
	destruct_button(&bar->last);
	destruct_button(&bar->first);
	civ3::engine::form_destruct(bar);
}

} // namespace

// Its members' destructors, in the reverse of their construction, as the
// original inlines them.
void MilitaryAdvisor::destruct() {
	MilitaryAdvisor* self = this;
	MilitaryAdvisor* screen = self;
	new (screen->form()) civ3::ui::MilitaryAdvisor;
	destruct_scroll_bar(&screen->capture_bars[3]);
	destruct_scroll_bar(&screen->capture_bars[2]);
	destruct_bar_calling(&screen->capture_bars[1]);
	destruct_bar_calling(&screen->capture_bars[0]);
	for (ScrollBar* bars : {screen->row_bars[1], screen->row_bars[0]})
		crt::eh_vector_destructor_iterator(bars, uint32_t{sizeof(ScrollBar)}, std::size(screen->row_bars[0]), &civ3::ui::scroll_bar_destruct);
	for (int k = 3; k >= 0; --k) destruct_bar_calling(&screen->page_bars[k]);
	crt::eh_vector_destructor_iterator(&screen->sprites_before_navigation, Sprite::size, std::size(screen->sprites_before_navigation) + std::size(screen->navigation), &civ3::engine::sprite_destruct);
	destruct_table(&screen->hit_regions);
	const auto destruct_buttons = [&](auto& buttons) {
		crt::eh_vector_destructor_iterator(buttons, Button::size, std::size(buttons), &civ3::ui::button_destruct);
	};
	destruct_buttons(screen->shown_list_buttons);
	destruct_buttons(screen->our_list_buttons);
	destruct_buttons(screen->shown_type_buttons);
	destruct_buttons(screen->our_type_buttons);
	destruct_buttons(screen->shown_city_buttons);
	destruct_buttons(screen->our_city_buttons);
	button_destruct(&screen->close_button);
	std::destroy_at(&screen->shown_rows.value);
	std::destroy_at(&screen->our_rows.value);
	destruct_sprite(&static_cast<Advisor*>(self)->sprite);
	civ3::engine::form_destruct(screen->form());
}

int32_t MilitaryAdvisor::kind() { return 2; }

uint32_t MilitaryAdvisor::frame_extent() { return closing != 0; }

void MilitaryAdvisor::delete_instance(uint32_t a0) {
	MilitaryAdvisor* self = this;
	int32_t flags = static_cast<int32_t>(a0);
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void MilitaryAdvisor::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<MilitaryAdvisor*>(Form::from_surface(surface))->MilitaryAdvisor::delete_instance(a0);
}

} // namespace civ3::ui

