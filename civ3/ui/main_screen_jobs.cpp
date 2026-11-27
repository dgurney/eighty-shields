// The main screen's mode of a worker's job to a tile and its production menu
// of a city (civ3/include/civ3/ui/main_screen.h).

#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/ui/city_citizens.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/context_menu.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/popup.h"

namespace civ3::ui {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }


// The worker job's tech (TFRM's 3: a road, 4: a railroad).
int32_t job_tech(rc::Cpu& c, int32_t job) {
	return civ3::the_scenario(c).worker_jobs()[u32(job)].required_tech();
}

} // namespace

void main_screen_job_to_tile(rc::Cpu& c, MainScreen self, Unit u, int32_t mode) {
	civ3::storage_t<int32_t> tile_y_storage{};
	int32_t mode_slot_storage = mode;
	direct<get_popup_form>(c);
	if (!u) return;
	// A worker by the AI's strategy (bit 12) does every job; else the road's
	// and railroad's by the type's worker actions.
	const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(u.type())];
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
		direct<main_screen_mode_cursor>(c, self, cursor, cursor_hot_x(c)[u32(cursor)].get(), cursor_hot_y(c)[u32(cursor)].get());
	self.unknown_4ed4() = -1;
	// The tile under the mouse, which the callee writes into the argument
	// slots, where the original has them: x in `mode`'s, y in `u`'s. The
	// target is set only where it is off the map, where the callee answers 1.
	constexpr uint32_t depth = 0xc;

	const Local<int32_t> tile_x = civ3::local_view<int32_t>(mode_slot_storage), tile_y = civ3::local_view<int32_t>(tile_y_storage);
	if (!static_cast<uint32_t>(civ3::direct_at<civ3::ui::main_screen_tile_from_point>(c, depth, self,
		self.mouse_x(), self.mouse_y(), tile_x.ptr(), tile_y.ptr())))
		return;
	civ3::direct_at<civ3::ui::main_screen_mode_target>(c, depth, self,
		tile_x.get(), tile_y.get());
	if (self.mode() && self.mode() != MainScreen::mode_7f00) civ3::direct_at<civ3::ui::main_screen_mode_path>(c,
		depth, self);
}

void main_screen_production_menu(rc::Cpu& c, MainScreen self, City city, int32_t sx, int32_t sy) {
	int32_t sx_slot_storage = sx;
	// The point turned into the screen's, which the callee writes where the
	// original has it: x below the return address, y in `sx`'s slot.
	constexpr uint32_t depth = 0x14;

	civ3::storage_t<int32_t> px_storage{};
	Local<int32_t> px = civ3::local_view<int32_t>(px_storage), py = civ3::local_view<int32_t>(sx_slot_storage);
	py = sy;
	px = sx;
	const ContextMenu menu = civ3::the_right_click_menu(c);
	direct_at<city_production_menu>(c, depth, city, menu);
	direct_at<engine::window_to_screen>(c, depth, self.as<Window>(), px.ptr(), py.ptr());
	if (menu.count() > 0x16) civ3::direct_at<civ3::ui::context_menu_split>(c, depth,
		menu, 0, menu.count() - 1, 0x16);
	direct_at<context_menu_open>(c, depth, menu, px.get(), py.get(), 0);
	const int32_t chosen = direct_at<context_menu_chosen>(c, depth, menu);
	const int32_t id = chosen < 0x100 && chosen >= 0 ? menu.items()[u32(chosen)].id().get() : -1;
	right_click_scroll(c).reset();
	if (id < 0) return;
	// The item's link: a unit type's (kind 9, order kind 2) or an
	// improvement's (1).
	const Civilopedia pedia = civ3::the_civilopedia(c);
	const int32_t record = direct_at<civilopedia_link_record>(c, depth, pedia, id);
	const int32_t kind = direct_at<civilopedia_link_kind>(c, depth, pedia, id) != 9 ? 1 : 2;
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		direct_at<net::send_production>(c, depth, the_mp_object(c), city, kind, record);
		return;
	}
	direct_at<cities::set_production>(c, depth, city, kind, record, 1u);
	civ3::cast<Animator>(c, self.animator()).map_redraw() = 1;
}

} // namespace civ3::ui

CIV3_ADAPTER(main_screen_job_to_tile, civ3::ui::main_screen_job_to_tile);
CIV3_ADAPTER(main_screen_production_menu, civ3::ui::main_screen_production_menu);
