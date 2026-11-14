// What a unit shows (civ3/include/civ3/game/unit.h): its selection on the
// main screen, and its type's icon in the Civilopedia's icons.

#include <cstring>

#include "civ3/game/biq/era.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/paths.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_RECOMPILED(mp_unit_wake);
CIV3_HAND_WRITTEN(main_screen_redraw_explored_tile);
CIV3_HAND_WRITTEN(text_open);
CIV3_HAND_WRITTEN(text_read_line);
CIV3_HAND_WRITTEN(text_read_number);

namespace {

using civ3::GamePopup;
using civ3::Map;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
constexpr uint32_t none = 0xFFFFFFFFu;
// The flag of unit_icon_index's third argument that asks for a scientific
// leader's icon.
constexpr uint32_t scientific_icon = 2;

UnitType type_of(const Cpu& c, int32_t type) { return Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(type)]; }

} // namespace

namespace civ3::units {

// The frame: its question's game popup 0x26c0 below the entry esp. Its
// selection by the screen's player: none of a unit in an army (its
// container's ability 0x12). A worker at a job is first asked whether to
// cut it short (the job's order and turns left; the first answer goes on,
// another ends it); in a network game its waking is sent instead; else it leaves
// its group and its orders, a ship fortified or on sentry updates its
// sight, a unit leaves its transport where it stands on its own element,
// and it is selected, or told it has already moved.
void select(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 0x26c8;
	const uint32_t popup = c.esp - 0x26c0;
	if (const Unit army = find_unit(the_unit_list(c), u.container()); army && direct_at<has_ability>(c, depth, army, UnitType::army))
		return;
	if (const int32_t job = u.job(); job != -1) {
		ui::construct_game_popup(c, depth, GamePopup(c, popup));
		const auto record = Ptr<biq::WorkerJob>(c.mem, globals::scenario_worker_jobs)[u32(job)];
		call_at(c, depth, civ3_text_param_string, {0, record.order().addr, none, none});
		call_at(c, depth, civ3_text_param_int, {0, u32(direct_at<job_turns_left>(c, depth, u, job))});
		virtual_at(c, depth, popup, Popup::text_slot, {globals::script_path, globals::str_confirm_cancel_terraform, none, 0, 0, 0});
		const auto choice = method_at(c, depth, civ3_popup_show, popup, {0, 0});
		ui::destroy_game_popup(c, depth, GamePopup(c, popup));
		if (choice != 0) return;
	}
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
		method_at(c, depth, civ3_mp_unit_wake, globals::mp_object, {u.addr});
		return;
	}
	if (u.group_move()) direct_at<leave_group>(c, depth, u);
	const bool ship = type_of(c, u.type()).unit_class() == UnitType::sea;
	const bool watching = ship && (u.state() == Unit::fortified || u.state() == Unit::sentry);
	virtual_at(c, depth, u.addr, Unit::clear_orders);
	if (watching) direct_at<update_sight>(c, depth, u, false, false, true);
	if (u.container() != -1) {
		const Map map = the_map(c);
		const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const Tile here = direct_at<map::tile>(c, depth, map, index);
		const bool sea = type_of(c, u.type()).unit_class() == UnitType::sea;
		if (static_cast<uint8_t>(virtual_at(c, depth, here.addr, Tile::is_water)) == (sea ? 1 : 0))
			direct_at<disembark>(c, depth, u, -1, -1);
	}
	const int32_t left = static_cast<int32_t>(u32(direct_at<max_move_points>(c, depth, u)) - u32(u.moves_used()));
	if (left <= 0) {
		method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {u32(u.x()), u32(u.y())});
		direct_at<ui::main_screen_map_message>(c, depth, MainScreen(c, globals::main_screen), u.x(), u.y(),
		                                       gaddr<const char>(globals::str_already_moved), 0);
		return;
	}
	direct_at<ui::main_screen_select_unit>(c, depth, MainScreen(c, globals::main_screen), u.addr, 1);
}

// Its waking, where it is in no network battle (unknown_22c) and no army:
// it leaves its group and its orders, a ship fortified or on sentry updates
// its sight, a unit leaves its transport where it stands on its own
// element, and the screen's player's is selected, or told it has already
// moved.
void activate(rc::Cpu& c, Unit u) {
	constexpr uint32_t depth = 8;
	if (u.unknown_22c() != 0) return;
	if (const Unit army = find_unit(the_unit_list(c), u.container()); army && direct_at<has_ability>(c, depth, army, UnitType::army))
		return;
	if (u.group_move()) direct_at<leave_group>(c, depth, u);
	const bool ship = type_of(c, u.type()).unit_class() == UnitType::sea;
	const bool watching = ship && (u.state() == Unit::fortified || u.state() == Unit::sentry);
	virtual_at(c, depth + 4, u.addr, Unit::clear_orders);
	if (watching) direct_at<update_sight>(c, depth, u, false, false, true);
	if (u.container() != -1) {
		const Map map = the_map(c);
		const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const Tile here = direct_at<map::tile>(c, depth, map, index);
		const bool sea = type_of(c, u.type()).unit_class() == UnitType::sea;
		if (static_cast<uint8_t>(virtual_at(c, depth, here.addr, Tile::is_water)) == (sea ? 1 : 0))
			direct_at<disembark>(c, depth, u, -1, -1);
	}
	if (u.owner() != Field<int32_t>(c.mem, globals::screen_player)) return;
	const int32_t used = u.moves_used();
	const int32_t left = static_cast<int32_t>(u32(direct_at<max_move_points>(c, depth, u)) - u32(used));
	if (left <= 0) {
		method_at(c, depth, civ3_main_screen_redraw_explored_tile, globals::main_screen, {u32(u.x()), u32(u.y())});
		direct_at<ui::main_screen_map_message>(c, depth, MainScreen(c, globals::main_screen), u.x(), u.y(),
		                                       gaddr<const char>(globals::str_already_moved), 0);
		return;
	}
	direct_at<ui::main_screen_select_unit>(c, depth, MainScreen(c, globals::main_screen), u.addr, 0);
}

// The frame: the entry's name 0x104 below the entry esp. The icon of a
// type for a player (cdecl): the number of its PediaIcons entry
// UNITICON_<the type's Civilopedia entry>, with _SCI for a scientific
// leader's (`flags` 2), then _<the player's era's Civilopedia entry>, else
// without the era, else the type's own icon.
int32_t icon_index(rc::Cpu& c, int32_t type, int32_t player, uint32_t flags) {
	constexpr uint32_t depth = 0x11c;
	const uint32_t name = c.esp - 0x104;
	const uint32_t file = method_at(c, depth, civ3_scenario_resolve, globals::scenario, {globals::str_pedia_icons, 1});
	char* const text = ptr(c, name);
	const UnitType t = type_of(c, type);
	const auto start = [&] {
		text[0] = 0;
		std::strcat(text, ptr(c, globals::str_unit_icon));
		std::strcat(text, ptr(c, t.civilopedia_entry().addr));
		if (flags & scientific_icon) std::strcat(text, ptr(c, globals::str_unit_icon_scientific));
	};
	// Its entry's number: the line after the entry's.
	const auto number = [&]() -> int32_t {
		call_at(c, depth, civ3_text_read_line);
		return static_cast<int32_t>(call_at(c, 0, civ3_text_read_number));
	};
	start();
	std::strcat(text, ptr(c, globals::str_pedia_separator));
	const auto era = Ptr<biq::Era>(c.mem, globals::scenario_eras)[u32(civ3::player(c, u32(player)).era())];
	std::strcat(text, ptr(c, era.civilopedia_entry().addr));
	if (!call_at(c, depth, civ3_text_open, {file, name})) return number();
	start();
	if (!call_at(c, depth, civ3_text_open, {file, name})) return number();
	return t.icon();
}

} // namespace civ3::units

CIV3_ADAPTER(unit_select, civ3::units::select);
CIV3_ADAPTER(unit_activate, civ3::units::activate);
CIV3_ADAPTER(unit_icon_index, civ3::units::icon_index);
