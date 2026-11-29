// The military advisor's captured and lost panels and its scroll bars'
// positions (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/engine/files.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/ui/controls.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_military.h"
#include "civ3/ui/advisor_military_text.h"
#include "civ3/game/state.h"

namespace civ3::ui {

using namespace military;

namespace {

void set_position(MilitaryAdvisor self, int32_t id, uint32_t v) {
	const MilitaryAdvisor screen = self;
	const int32_t position = static_cast<int32_t>(v);
	if (id < 0 || id > 0x17) return;
	if (id < 4) {
		if (id < 2) screen.first_city_row()[id] = position;
		else screen.first_type_row()[id - 2] = position;
		for (uint32_t list = 0; list < 4; ++list)
			for (uint32_t row = 0; row < 6; ++row) screen.row_columns()[list][row] = 0;
	} else if (id < 20) {
		// The notification IDs reserve eight per side, although each list
		// has only six scroll slots. Keep the adjacent slots they address.
		const uint32_t index = id < 12
		    ? static_cast<uint32_t>(id - 4) + (screen.our_cities() ? 0u : 12u)
		    : static_cast<uint32_t>(id - 12) + (screen.shown_cities() ? 6u : 18u);
		if (index < 24) screen.row_columns()[index / 6][index % 6] = position;
		else screen.panel_columns()[index - 24] = position;
	} else {
		screen.panel_columns()[id - 20] = position;
	}
	self.as<::civ3::Window>().refresh();
}

} // namespace

void military_advisor_scroll_tracked(MilitaryAdvisor self, int32_t id, uint32_t v) { set_position(self, id, v); }
void military_advisor_scroll_set(MilitaryAdvisor self, int32_t id, uint32_t v) { set_position(self, id, v); }

void military_advisor_draw_panel_headings(MilitaryAdvisor self) {
	const Surface surface = self.form().surface();
	const DrawingFont font = get_font(0xa);
	const auto centered = [&](uint32_t x, uint32_t w) {
		civ3::engine::surface_draw_text_centered_in(surface, font, civ3::temp_str().ptr(), x, 0x294, w, static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
	};
	style_black(surface);
	text_clear();
	text_add(self.capture_text()[0].ptr());
	centered(0x86, 0xb8);
	text_clear();
	text_add(self.capture_text()[1].ptr());
	centered(0x13e, 0xa8);
	const int32_t shown = self.shown_player().get();
	if (shown < 1) return;
	const auto heading = [&](uint32_t label) {
		text_clear();
		text_add(self.capture_text()[2].ptr());
		text_add(::civ3::source_literals::str_space.ptr());
		text_add(civ3::players::civ_noun(player(self.shown_player().get())));
		text_add(::civ3::source_literals::str_space.ptr());
		text_add(self.capture_text()[label].ptr());
	};
	heading(3);
	centered(0x24c, 0xb8);
	heading(4);
	centered(0x304, 0xa8);
}

void military_advisor_draw_taken_units(MilitaryAdvisor self) {
	// The four palettes, where the original's frame has them.

	const MilitaryAdvisor screen = self;
	const Surface surface = self.form().surface();
	const DrawingFont font = get_font(0xa);
	civ3::engine::surface_set_font(surface, font, civ3::DrawingFont::none(), civ3::DrawingFont::none(), civ3::DrawingFont::none());
	const auto race_owner = [&](Unit u) {
		return civ3::biq::civilization::player(the_scenario().civilizations()[u.race()]);
	};
	// A panel's four rows or two, each a unit's picture under what it says,
	// from the panel's page, and whether more than fit (with the count).
	struct Panel {
		Field<int32_t> page, range;
		ScrollBar bar;
		gaddr<uint8_t> palette;
		int32_t shows, left;
		int32_t count = 0;
		bool more = false;
	};
	civ3::storage_t<uint8_t[0x100]> ours_taken_storage{};
	Panel ours_taken{screen.panel_columns()[0], screen.capture_ranges()[0], screen.capture_bars()[0],
	                civ3::local_view<uint8_t[0x100]>(ours_taken_storage).ptr(), 3, 0x95};
	civ3::storage_t<uint8_t[0x100]> ours_lost_storage{};
	Panel ours_lost{screen.panel_columns()[1], screen.capture_ranges()[1], screen.capture_bars()[1],
	                civ3::local_view<uint8_t[0x100]>(ours_lost_storage).ptr(), 2, 0x14d};
	civ3::storage_t<uint8_t[0x100]> theirs_taken_storage{};
	Panel theirs_taken{screen.panel_columns()[2], screen.capture_ranges()[2], screen.capture_bars()[2],
	                civ3::local_view<uint8_t[0x100]>(theirs_taken_storage).ptr(), 3, 0x25b};
	civ3::storage_t<uint8_t[0x100]> theirs_lost_storage{};
	Panel theirs_lost{screen.panel_columns()[3], screen.capture_ranges()[3], screen.capture_bars()[3],
	                civ3::local_view<uint8_t[0x100]>(theirs_lost_storage).ptr(), 2, 0x313};
	const auto row = [&](Panel& panel, Unit u, bool adjective) {
		const int32_t page = panel.page.get();
		if (panel.count < page || panel.count >= page + panel.shows) {
			panel.more = true;
			++panel.count;
			return;
		}
		text_clear();
		const gaddr<char> said = adjective ? civ3::players::civ_adjective(player(race_owner(u)))
		                                : civ3::players::civ_noun(player(u.owner()));
		text_add(said);
		if (static_cast<int32_t>(civ3::engine::surface_text_width(surface, civ3::temp_str().ptr())) > 0x3a) {
			do {
				civ3::temp_str().data()[static_cast<int32_t>(text_length(civ3::temp_str().ptr())) - 1] = 0;
			} while (static_cast<int32_t>(civ3::engine::surface_text_width(surface, civ3::temp_str().ptr())) > 0x3a);
			civ3::temp_str().append(source_literals::str_ellipsis.get());
		}
		const uint32_t x = static_cast<uint32_t>((panel.count - page) * 62 + panel.left);
		civ3::engine::surface_draw_text_at(surface, font, civ3::temp_str().ptr(), x, 0x2ce, static_cast<int32_t>(text_length(civ3::temp_str().ptr())));
		const int32_t scheme_of = race_owner(u);
		const Sprite icon = unit_icon(u.type(), u.owner());
		give_owner_palette(scheme_of, icon, panel.palette);
		if (icon) civ3::engine::sprite_draw(icon, surface, x, 0x2a8, civ3::Palette::none());
		++panel.count;
	};
	const IdList units = the_unit_list();
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit at = units.at_address<Unit>(units.object(id));
		if (!at) continue;
		const Unit u = at;
		if (u.race() == player(u.owner()).race()) continue;
		const int32_t shown = self.shown_player().get();
		if (u.owner() == civ3::screen_player().get()) row(ours_taken, u, true);
		if (u.race() == player(civ3::screen_player().get()).race()) row(ours_lost, u, false);
		if (u.owner() == shown) row(theirs_taken, u, true);
		if (u.race() == player(shown).race()) row(theirs_lost, u, false);
	}
	for (Panel* panel : {&ours_taken, &ours_lost, &theirs_taken, &theirs_lost}) {
		const ScrollBar bar = panel->bar;
		if (panel->more) {
			const int32_t range = panel->count - panel->shows;
			civ3::ui::scroll_bar_set_range(bar, 0, range);
			panel->range = range;
			civ3::ui::scroll_bar_set_position(bar, panel->page.get());
			if (!civ3::engine::window_shown(bar.as<Window>())) bar.as<Window>().open(0);
		} else {
			bar.as<Window>().close();
			panel->range = 0;
		}
	}
}

} // namespace civ3::ui

