// The military advisor's captured and lost panels and its scroll bars'
// positions (civ3/include/civ3/ui/advisor_military.h).

#include "civ3/engine/files.h"
#include "civ3/engine/native/text_alignment.h"
#include "civ3/engine/native/text_markup.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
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

CIV3_HAND_WRITTEN(player_civ_adjective);
CIV3_HAND_WRITTEN(player_civ_noun);
CIV3_HAND_WRITTEN(race_player);
CIV3_HAND_WRITTEN(scroll_bar_set_position);
CIV3_HAND_WRITTEN(scroll_bar_set_range);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(surface_draw_text_centered_in);

namespace civ3::ui {

using namespace military;

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

void set_position(rc::Cpu& c, MilitaryAdvisor self, int32_t id, uint32_t v) {
	const MilitaryAdvisor screen = self;
	const int32_t position = static_cast<int32_t>(v);
	if (id < 0 || id > 0x17) return;
	if (id < 4) {
		if (id < 2) screen.first_city_row()[u32(id)] = position;
		else screen.first_type_row()[u32(id - 2)] = position;
		for (uint32_t list = 0; list < 4; ++list)
			for (uint32_t row = 0; row < 6; ++row) screen.row_columns()[list][row] = 0;
	} else if (id < 20) {
		// The notification IDs reserve eight per side, although each list
		// has only six scroll slots. Keep the adjacent slots they address.
		const uint32_t index = id < 12
		    ? u32(id - 4) + (screen.our_cities() ? 0u : 12u)
		    : u32(id - 12) + (screen.shown_cities() ? 6u : 18u);
		if (index < 24) screen.row_columns()[index / 6][index % 6] = position;
		else screen.panel_columns()[index - 24] = position;
	} else {
		screen.panel_columns()[u32(id - 20)] = position;
	}
	self.as<::civ3::Window>().refresh(c);
}

} // namespace

void military_advisor_scroll_tracked(rc::Cpu& c, MilitaryAdvisor self, int32_t id, uint32_t v) { set_position(c, self, id, v); }
void military_advisor_scroll_set(rc::Cpu& c, MilitaryAdvisor self, int32_t id, uint32_t v) { set_position(c, self, id, v); }

void military_advisor_draw_panel_headings(rc::Cpu& c, MilitaryAdvisor self) {
	constexpr uint32_t depth = 0x14;
	const Surface surface = self.form().surface();
	const DrawingFont font = get_font(c, depth, 0xa);
	const auto centered = [&](uint32_t x, uint32_t w) {
		civ3::direct_at<civ3::engine::surface_draw_text_centered_in>(c, depth, surface,
			font, civ3::temp_str(c).ptr(), x, 0x294, w,
			static_cast<int32_t>(text_length(c, civ3::temp_str(c).ptr())));
	};
	style_black(c, depth, surface);
	text_clear(c);
	text_add(c, self.capture_text()[0].ptr());
	centered(0x86, 0xb8);
	text_clear(c);
	text_add(c, self.capture_text()[1].ptr());
	centered(0x13e, 0xa8);
	const int32_t shown = self.shown_player().get();
	if (shown < 1) return;
	const auto heading = [&](uint32_t label) {
		text_clear(c);
		text_add(c, self.capture_text()[2].ptr());
		text_add(c, ::civ3::source_literals::str_space.ptr());
		text_add(c, civ3::direct_at<civ3::players::civ_noun>(c, depth,
			player(c, self.shown_player().get())));
		text_add(c, ::civ3::source_literals::str_space.ptr());
		text_add(c, self.capture_text()[label].ptr());
	};
	heading(3);
	centered(0x24c, 0xb8);
	heading(4);
	centered(0x304, 0xa8);
}

void military_advisor_draw_taken_units(rc::Cpu& c, MilitaryAdvisor self) {
	// The four palettes, where the original's frame has them.
	constexpr uint32_t depth = 0xc34;

	const MilitaryAdvisor screen = self;
	const Surface surface = self.form().surface();
	const DrawingFont font = get_font(c, depth, 0xa);
	civ3::direct_at<civ3::engine::surface_set_font>(c, depth, surface, font,
		civ3::DrawingFont::none(c), civ3::DrawingFont::none(c), civ3::DrawingFont::none(c));
	const auto race_owner = [&](Unit u) {
		return civ3::direct_at<civ3::biq::civilization::player>(c, depth, the_scenario(c).civilizations()[u32(u.race())]);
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
		text_clear(c);
		const gaddr<char> said = adjective ? civ3::direct_at<civ3::players::civ_adjective>(c, depth,
			player(c, race_owner(u)))
		                                : civ3::direct_at<civ3::players::civ_noun>(c, depth,
			player(c, u.owner()));
		text_add(c, said);
		if (static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
			surface, civ3::temp_str(c).ptr())) > 0x3a) {
			do {
				civ3::temp_str(c).bytes()[text_length(c, civ3::temp_str(c).ptr()) - 1] = 0;
			} while (static_cast<int32_t>(civ3::direct_at<civ3::engine::surface_text_width>(c, depth,
				surface, civ3::temp_str(c).ptr())) > 0x3a);
			civ3::bytes_of(temp_str(c)).strcat(source_literals::str_ellipsis.get());
		}
		const uint32_t x = u32((panel.count - page) * 62 + panel.left);
		civ3::direct_at<civ3::engine::surface_draw_text_at>(c, depth, surface,
			font, civ3::temp_str(c).ptr(), x, 0x2ce,
			static_cast<int32_t>(text_length(c, civ3::temp_str(c).ptr())));
		const int32_t scheme_of = race_owner(u);
		const Sprite icon = unit_icon(c, depth, u.type(), u.owner());
		give_owner_palette(c, depth, scheme_of, icon, panel.palette);
		if (icon) civ3::direct_at<civ3::engine::sprite_draw>(c, depth, icon,
			surface, x, 0x2a8, civ3::Palette::none(c));
		++panel.count;
	};
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const Unit at = units.at_address<Unit>(units.object(id));
		if (!at) continue;
		const Unit u = at;
		if (u.race() == player(c, u.owner()).race()) continue;
		const int32_t shown = self.shown_player().get();
		if (u.owner() == me(c)) row(ours_taken, u, true);
		if (u.race() == player(c, me(c)).race()) row(ours_lost, u, false);
		if (u.owner() == shown) row(theirs_taken, u, true);
		if (u.race() == player(c, shown).race()) row(theirs_lost, u, false);
	}
	for (Panel* panel : {&ours_taken, &ours_lost, &theirs_taken, &theirs_lost}) {
		const ScrollBar bar = panel->bar;
		if (panel->more) {
			const int32_t range = panel->count - panel->shows;
			civ3::direct_at<civ3::ui::scroll_bar_set_range>(c, depth, bar, 0,
				range);
			panel->range = range;
			civ3::direct_at<civ3::ui::scroll_bar_set_position>(c, depth, bar,
				panel->page.get());
			if (!civ3::direct_at<civ3::engine::window_shown>(c, depth, bar.as<Window>())) bar.as<Window>().open_at(c, depth, 0);
		} else {
			bar.as<Window>().close_at(c, depth);
			panel->range = 0;
		}
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_scroll_tracked, civ3::ui::military_advisor_scroll_tracked);
CIV3_ADAPTER(military_advisor_scroll_set, civ3::ui::military_advisor_scroll_set);
CIV3_ADAPTER(military_advisor_draw_panel_headings, civ3::ui::military_advisor_draw_panel_headings);
CIV3_ADAPTER(military_advisor_draw_taken_units, civ3::ui::military_advisor_draw_taken_units);
