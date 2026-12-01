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
#include "civ3/exe_names.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/radio_list.h"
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
	return unit->owner == p && unit->race != player(civ3::game_state, p)->race;
}

void military_draw_text_in(Surface* surface, DrawingFont* font, const char* text, Clip* rect) {
	if (text) surface->Surface::draw_text_rect_with_font(font, text, rect, static_cast<int32_t>(text_length(text)));
}

// Its advisor's base, its two tables (a blank row per unit type), its
// buttons, its regions, its sprites and its scroll bars; then no leaders,
// and both tables emptied and made anew. Its destructor is its members',
// in the reverse of their construction.
MilitaryAdvisor::MilitaryAdvisor() {
	for (UnitRows* rows : {&our_rows, &shown_rows}) unit_rows_reset(rows);
	leader_count = 0;
	first_leader = nullptr;
	for (UnitRows* rows : {&our_rows, &shown_rows}) unit_rows_reset(rows);
}

int32_t MilitaryAdvisor::kind() { return 2; }

uint32_t MilitaryAdvisor::frame_extent() { return closing != 0; }

void MilitaryAdvisor::delete_instance(uint32_t a0) {
	MilitaryAdvisor* self = this;
	int32_t flags = static_cast<int32_t>(a0);
	this->~MilitaryAdvisor();
	if (flags & 1) crt::operator_delete(self);
}

void MilitaryAdvisor::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<MilitaryAdvisor*>(Form::from_surface(surface))->MilitaryAdvisor::delete_instance(a0);
}

} // namespace civ3::ui

