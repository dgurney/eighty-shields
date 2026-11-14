// The main screen's mode of a worker's job to a tile and its production menu
// of a city (civ3/include/civ3/ui/main_screen.h).

#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(main_screen_tile_from_point);
CIV3_HAND_WRITTEN(main_screen_mode_target);
CIV3_HAND_WRITTEN(main_screen_mode_path);
CIV3_HAND_WRITTEN(context_menu_split);
CIV3_RECOMPILED(mp_send_production);

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t hot(const rc::Cpu& c, uint32_t table, int32_t mode) { return Field<int32_t>(c.mem, table + 4 * u32(mode)); }

// The worker job's tech (TFRM's 3: a road, 4: a railroad).
int32_t job_tech(rc::Cpu& c, int32_t job) {
	return Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[u32(job)].required_tech();
}

} // namespace

void main_screen_job_to_tile(rc::Cpu& c, MainScreen self, Unit u, int32_t mode) {
	direct<get_popup_form>(c);
	if (!u) return;
	// A worker by the AI's strategy (bit 12) does every job; else the road's
	// and railroad's by the type's worker actions.
	const biq::UnitType type = Ptr<biq::UnitType>(c.mem, globals::scenario_unit_types)[u32(u.type())];
	const bool worker = type.ai_strategies() >> 12 & 1;
	const uint32_t actions = type.actions()[biq::UnitType::worker_actions];
	const bool railroad = worker || (actions >> 3 & 1), road = worker || (actions >> 2 & 1);
	if (!railroad && !road && !worker) return;
	const Player owner = player(c, u32(u.owner()));
	const int32_t x = u.x(), y = u.y();
	const auto can = [&](int32_t job) {
		return direct<players::has_tech>(c, owner, job_tech(c, job)) && direct<players::has_resources_for_job>(c, owner, job, x, y);
	};
	// The mode for a road (mode 0x11, cursor 2), a railroad (0x12, cursor 3)
	// or a colony that either leads to (0x13, cursor 0xe).
	int32_t cursor;
	if (mode == 0x11) {
		if (!road || !can(3)) return;
		cursor = 2;
	} else if (mode == 0x12) {
		if (!railroad || !can(4)) return;
		cursor = 3;
	} else if (mode == 0x13) {
		if (!worker) return;
		if (!can(3) && !can(4)) return;
		cursor = 0xe;
	} else {
		return;
	}
	if (self.mode() != cursor)
		direct<main_screen_mode_cursor>(c, self, cursor, hot(c, globals::cursor_hot_x, cursor), hot(c, globals::cursor_hot_y, cursor));
	self.unknown_4ed4() = -1;
	// The tile under the mouse, which the callee writes into the argument
	// slots, where the original has them: x in `mode`'s, y in `u`'s. The
	// target is set only where it is off the map, where the callee answers 1.
	constexpr uint32_t depth = 0xc;
	const uint32_t tile_x = c.esp + 8, tile_y = c.esp + 4;
	if (!method_at(c, depth, civ3_main_screen_tile_from_point, self.addr, {u32(self.mouse_x()), u32(self.mouse_y()), tile_x, tile_y}))
		return;
	method_at(c, depth, civ3_main_screen_mode_target, self.addr, {rc::rd32(c.mem, tile_x), rc::rd32(c.mem, tile_y)});
	if (self.mode() && self.mode() != MainScreen::mode_7f00) method_at(c, depth, civ3_main_screen_mode_path, self.addr);
}

void main_screen_production_menu(rc::Cpu& c, MainScreen self, City city, int32_t sx, int32_t sy) {
	// The point turned into the screen's, which the callee writes where the
	// original has it: x below the return address, y in `sx`'s slot.
	constexpr uint32_t depth = 0x14;
	const uint32_t px = c.esp - 4, py = c.esp + 8;
	rc::wr32(c.mem, py, u32(sy));
	rc::wr32(c.mem, px, u32(sx));
	const ContextMenu menu(c, globals::right_click_menu);
	direct_at<city_production_menu>(c, depth, city, menu);
	method_at(c, depth, civ3_window_to_screen, self.addr, {px, py});
	if (menu.count() > 0x16) method_at(c, depth, civ3_context_menu_split, menu.addr, {0, u32(menu.count() - 1), 0x16});
	direct_at<context_menu_open>(c, depth, menu, Field<int32_t>(c.mem, px).get(), Field<int32_t>(c.mem, py).get(), 0);
	const int32_t chosen = direct_at<context_menu_chosen>(c, depth, menu);
	const int32_t id = chosen < 0x100 && chosen >= 0 ? menu.items()[u32(chosen)].id().get() : -1;
	// The menu's drag reset (right_click_menu_scroll).
	rc::wr32(c.mem, globals::right_click_menu_scroll, 0);
	rc::wr32(c.mem, globals::right_click_menu_scroll + 4, 1);
	rc::wr8(c.mem, globals::right_click_menu_scroll + 8, 0);
	rc::wr32(c.mem, globals::right_click_menu_scroll + 0xc, 0);
	rc::wr32(c.mem, globals::right_click_menu_scroll + 0x10, 0);
	rc::wr32(c.mem, globals::right_click_menu_scroll + 0x14, 0);
	rc::wr8(c.mem, globals::right_click_menu_scroll + 0x18, 1);
	if (id < 0) return;
	// The item's link: a unit type's (kind 9, order kind 2) or an
	// improvement's (1).
	const Civilopedia pedia(c, globals::civilopedia);
	const int32_t record = direct_at<civilopedia_link_record>(c, depth, pedia, id);
	const int32_t kind = direct_at<civilopedia_link_kind>(c, depth, pedia, id) != 9 ? 1 : 2;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
		method_at(c, depth, civ3_mp_send_production, globals::mp_object, {city.addr, u32(kind), u32(record)});
		return;
	}
	direct_at<cities::set_production>(c, depth, city, kind, record, 1u);
	Animator(c, self.addr + MainScreen::animator_at).map_redraw() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_job_to_tile, civ3::ui::main_screen_job_to_tile);
CIV3_ADAPTER(main_screen_production_menu, civ3::ui::main_screen_production_menu);
