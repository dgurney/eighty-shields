// The military advisor's captured and lost panels and its scroll bars'
// positions (civ3/include/civ3/ui/advisor_military.h).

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

void set_position(rc::Cpu& c, uint32_t self, int32_t id, uint32_t v) {
	const auto reset_rows = [&] {
		for (const uint32_t at : {0x3cd8u, 0x3cf0u, 0x3d08u, 0x3d20u})
			for (uint32_t k = 0; k < 6; ++k) rc::wr32(c.mem, self + at + 4 * k, 0);
	};
	const uint32_t scaled = 4 * u32(id);
	if (id < 0 || id > 0x17) return;
	if (id < 4) {
		static constexpr uint32_t pages[] = {0x35d8, 0x35dc, 0x35c8, 0x35cc};
		rc::wr32(c.mem, self + pages[id], v);
		reset_rows();
	} else if (id < 12) {
		rc::wr32(c.mem, self + scaled + (rc::rd8(c.mem, self + 0x35f2) ? 0x3cc8 : 0x3cf8), v);
	} else if (id < 20) {
		rc::wr32(c.mem, self + scaled + (rc::rd8(c.mem, self + 0x35f3) ? 0x3cc0 : 0x3cf0), v);
	} else {
		rc::wr32(c.mem, self + 0x3d38 + 4 * u32(id - 20), v);
	}
	call_virtual(c, self, Window::refresh_slot);
}

} // namespace

void military_advisor_scroll_tracked(rc::Cpu& c, uint32_t self, int32_t id, uint32_t v) { set_position(c, self, id, v); }
void military_advisor_scroll_set(rc::Cpu& c, uint32_t self, int32_t id, uint32_t v) { set_position(c, self, id, v); }

void military_advisor_draw_panel_headings(rc::Cpu& c, uint32_t self) {
	constexpr uint32_t depth = 0x14;
	const uint32_t surface = self + Form::surface_at;
	const uint32_t font = get_font(c, depth, 0xa);
	const auto centered = [&](uint32_t x, uint32_t w) {
		method_at(c, depth, civ3_surface_draw_text_centered_in, surface, {font, temp, x, 0x294, w, text_length(c, temp)});
	};
	style_black(c, depth, surface);
	text_clear(c);
	text_add(c, self + 0x277c);
	centered(0x86, 0xb8);
	text_clear(c);
	text_add(c, self + 0x2880);
	centered(0x13e, 0xa8);
	const int32_t shown = static_cast<int32_t>(rc::rd32(c.mem, self + 0x35c4));
	if (shown < 1) return;
	const auto heading = [&](uint32_t label) {
		text_clear(c);
		text_add(c, self + 0x2984);
		text_add(c, globals::str_space);
		text_add(c, method_at(c, depth, civ3_player_civ_noun, player(c, static_cast<int32_t>(rc::rd32(c.mem, self + 0x35c4))).addr));
		text_add(c, globals::str_space);
		text_add(c, self + label);
	};
	heading(0x2a88);
	centered(0x24c, 0xb8);
	heading(0x2b8c);
	centered(0x304, 0xa8);
}

void military_advisor_draw_taken_units(rc::Cpu& c, uint32_t self) {
	// The four palettes, where the original's frame has them.
	constexpr uint32_t depth = 0xc34;
	const uint32_t base = c.esp - depth;
	const uint32_t surface = self + Form::surface_at;
	const uint32_t font = get_font(c, depth, 0xa);
	method_at(c, depth, civ3_surface_set_font, surface, {font, 0, 0, 0});
	const auto race_owner = [&](Unit u) {
		const uint32_t race = rc::rd32(c.mem, globals::scenario_civilizations) + u32(u.race()) * sizeof(biq::Civilization::Layout);
		return static_cast<int32_t>(method_at(c, depth, civ3_race_player, race));
	};
	// A panel's four rows or two, each a unit's picture under what it says,
	// from the panel's page, and whether more than fit (with the count).
	struct Panel {
		uint32_t page_at, bar, range_at, palette;
		int32_t shows, left;
		int32_t count = 0;
		bool more = false;
	};
	Panel ours_taken{0x3d38, 0x23de4, 0x28d24, base + 0x634, 3, 0x95};
	Panel ours_lost{0x3d3c, 0x251a4, 0x28d28, base + 0x34, 2, 0x14d};
	Panel theirs_taken{0x3d40, 0x26564, 0x28d2c, base + 0x334, 3, 0x25b};
	Panel theirs_lost{0x3d44, 0x27924, 0x28d30, base + 0x934, 2, 0x313};
	const auto row = [&](Panel& panel, Unit u, bool adjective) {
		const int32_t page = static_cast<int32_t>(rc::rd32(c.mem, self + panel.page_at));
		if (panel.count < page || panel.count >= page + panel.shows) {
			panel.more = true;
			++panel.count;
			return;
		}
		text_clear(c);
		const uint32_t said = adjective ? method_at(c, depth, civ3_player_civ_adjective, player(c, race_owner(u)).addr)
		                                : method_at(c, depth, civ3_player_civ_noun, player(c, u.owner()).addr);
		text_add(c, said);
		if (static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {temp})) > 0x3a) {
			do {
				rc::wr8(c.mem, temp + text_length(c, temp) - 1, 0);
			} while (static_cast<int32_t>(method_at(c, depth, civ3_surface_text_width, surface, {temp})) > 0x3a);
			civ3::guest_copy(c, temp + text_length(c, temp), globals::str_ellipsis, 4);
		}
		const uint32_t x = u32((panel.count - page) * 62 + panel.left);
		method_at(c, depth, civ3_surface_draw_text_at, surface, {font, temp, x, 0x2ce, text_length(c, temp)});
		const int32_t scheme_of = race_owner(u);
		const uint32_t icon = unit_icon(c, depth, u.type(), u.owner());
		give_owner_palette(c, depth, scheme_of, icon, panel.palette);
		if (icon) method_at(c, depth, civ3_sprite_draw, icon, {surface, x, 0x2a8, 0});
		++panel.count;
	};
	const IdList units = the_unit_list(c);
	for (int32_t id = 0; id <= units.last(); ++id) {
		const uint32_t at = units.object(id);
		if (!at) continue;
		const Unit u(c, at);
		if (u.race() == player(c, u.owner()).race()) continue;
		const int32_t shown = static_cast<int32_t>(rc::rd32(c.mem, self + 0x35c4));
		if (u.owner() == me(c)) row(ours_taken, u, true);
		if (u.race() == player(c, me(c)).race()) row(ours_lost, u, false);
		if (u.owner() == shown) row(theirs_taken, u, true);
		if (u.race() == player(c, shown).race()) row(theirs_lost, u, false);
	}
	for (const Panel* panel : {&ours_taken, &ours_lost, &theirs_taken, &theirs_lost}) {
		const uint32_t bar = self + panel->bar;
		if (panel->more) {
			const uint32_t range = u32(panel->count - panel->shows);
			method_at(c, depth, civ3_scroll_bar_set_range, bar, {0, range});
			rc::wr32(c.mem, self + panel->range_at, range);
			method_at(c, depth, civ3_scroll_bar_set_position, bar, {rc::rd32(c.mem, self + panel->page_at)});
			if (!method_at(c, depth, civ3_window_shown, bar)) virtual_at(c, depth, bar, 4, {0});
		} else {
			virtual_at(c, depth, bar, 8);
			rc::wr32(c.mem, self + panel->range_at, 0);
		}
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(military_advisor_scroll_tracked, civ3::ui::military_advisor_scroll_tracked);
CIV3_ADAPTER(military_advisor_scroll_set, civ3::ui::military_advisor_scroll_set);
CIV3_ADAPTER(military_advisor_draw_panel_headings, civ3::ui::military_advisor_draw_panel_headings);
CIV3_ADAPTER(military_advisor_draw_taken_units, civ3::ui::military_advisor_draw_taken_units);
