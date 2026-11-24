// What a unit shows (civ3/include/civ3/game/unit.h): its selection on the
// main screen, and its type's icon in the Civilopedia's icons.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/net/senders.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"

namespace {
namespace source_literals {

CIV3_STRING(str_already_moved, "ALREADYMOVED");
CIV3_STRING(str_confirm_cancel_terraform, "CONFIRMCANCELTERRAFORM");
CIV3_STRING(str_unit_icon, "UNITICON_");

} // namespace source_literals
} // namespace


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

UnitType type_of(const Cpu& c, int32_t type) { return civ3::the_scenario(c).unit_types()[u32(type)]; }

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
	const civ3::GamePopup popup = civ3::Frame(c).local<civ3::GamePopup>(0x26c0);
	if (const Unit army = find_unit(the_unit_list(c), u.container()); army && direct_at<has_ability>(c, depth, army, UnitType::army))
		return;
	if (const int32_t job = u.job(); job != -1) {
		ui::construct_game_popup(c, depth, GamePopup(c, popup.addr));
		const auto record = civ3::the_scenario(c).worker_jobs()[u32(job)];
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, record.order().addr,
			static_cast<int32_t>(none), static_cast<int32_t>(none));
		const int32_t turns = direct_at<job_turns_left>(c, depth, u, job);
		direct_at<engine::text_param_int>(c, depth, 0, turns);
		civ3::Popup(c, popup.addr).set_script_text_at(c, depth, civ3::script_path(c).addr, ::source_literals::str_confirm_cancel_terraform.ptr().addr, none, 0, 0, 0);
		const auto choice = static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, civ3::Popup(c, popup.addr), 0, 0));
		ui::destroy_game_popup(c, depth, GamePopup(c, popup.addr));
		if (choice != 0) return;
	}
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		direct_at<net::unit_wake>(c, depth, the_mp_object(c), u);
		return;
	}
	if (u.group_move()) direct_at<leave_group>(c, depth, u);
	const bool ship = type_of(c, u.type()).unit_class() == UnitType::sea;
	const bool watching = ship && (u.state() == Unit::fortified || u.state() == Unit::sentry);
	u.clear_orders_at(c, depth);
	if (watching) direct_at<update_sight>(c, depth, u, false, false, true);
	if (u.container() != -1) {
		const Map map = the_map(c);
		const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const Tile here = direct_at<map::tile>(c, depth, map, index);
		const bool sea = type_of(c, u.type()).unit_class() == UnitType::sea;
		if (static_cast<uint8_t>(here.is_water_at(c, depth)) == (sea ? 1 : 0))
			direct_at<disembark>(c, depth, u, -1, -1);
	}
	const int32_t left = static_cast<int32_t>(u32(direct_at<max_move_points>(c, depth, u)) - u32(u.moves_used()));
	if (left <= 0) {
		civ3::direct_at<civ3::ui::main_screen_redraw_explored_tile>(c, depth,
			civ3::the_main_screen(c), u.x(), u.y());
		direct_at<ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c), u.x(), u.y(),
		                                       gaddr<const char>(::source_literals::str_already_moved.ptr().addr), 0);
		return;
	}
	direct_at<ui::main_screen_select_unit>(c, depth, civ3::the_main_screen(c), u.addr, 1);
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
	u.clear_orders_at(c, depth + 4);
	if (watching) direct_at<update_sight>(c, depth, u, false, false, true);
	if (u.container() != -1) {
		const Map map = the_map(c);
		const auto index = static_cast<int32_t>((u32(map.width() >> 1) * u32(u.y()) + ((u32(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const Tile here = direct_at<map::tile>(c, depth, map, index);
		const bool sea = type_of(c, u.type()).unit_class() == UnitType::sea;
		if (static_cast<uint8_t>(here.is_water_at(c, depth)) == (sea ? 1 : 0))
			direct_at<disembark>(c, depth, u, -1, -1);
	}
	if (u.owner() != civ3::the_main_screen(c).screen_player()) return;
	const int32_t used = u.moves_used();
	const int32_t left = static_cast<int32_t>(u32(direct_at<max_move_points>(c, depth, u)) - u32(used));
	if (left <= 0) {
		civ3::direct_at<civ3::ui::main_screen_redraw_explored_tile>(c, depth,
			civ3::the_main_screen(c), u.x(), u.y());
		direct_at<ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c), u.x(), u.y(),
		                                       gaddr<const char>(::source_literals::str_already_moved.ptr().addr), 0);
		return;
	}
	direct_at<ui::main_screen_select_unit>(c, depth, civ3::the_main_screen(c), u.addr, 0);
}

// The frame: the entry's name 0x104 below the entry esp. The icon of a
// type for a player (cdecl): the number of its PediaIcons entry
// UNITICON_<the type's Civilopedia entry>, with _SCI for a scientific
// leader's (`flags` 2), then _<the player's era's Civilopedia entry>, else
// without the era, else the type's own icon.
int32_t icon_index(rc::Cpu& c, int32_t type, int32_t player, uint32_t flags) {
	constexpr uint32_t depth = 0x11c;
	const civ3::Text<260> name = civ3::Frame(c).local<char[260]>(0x104);
	const uint32_t file = civ3::direct_at<civ3::paths::scenario_resolve>(c, depth,
		civ3::the_scenario(c), ::civ3::source_literals::str_pedia_icons.ptr().addr, true).addr;
	const UnitType t = type_of(c, type);
	const auto start = [&] {
		civ3::Bytes(c, name.addr).strcpy(civ3::Bytes(c, ::source_literals::str_unit_icon.ptr().addr));
		civ3::Bytes(c, name.addr).strcat(civ3::Bytes(c, t.civilopedia_entry().addr));
		if (flags & scientific_icon) civ3::Bytes(c, name.addr).strcat(civ3::Bytes(c, ::civ3::source_literals::str_unit_icon_scientific.ptr().addr));
	};
	// Its entry's number: the line after the entry's.
	const auto number = [&]() -> int32_t {
		civ3::direct_at<civ3::engine::text_read_line>(c, depth);
		return static_cast<int32_t>(civ3::direct_at<civ3::engine::text_read_number>(c, 0));
	};
	start();
	civ3::Bytes(c, name.addr).strcat(civ3::Bytes(c, ::civ3::source_literals::str_pedia_separator.ptr().addr));
	const auto era = civ3::the_scenario(c).eras()[u32(civ3::player(c, u32(player)).era())];
	civ3::Bytes(c, name.addr).strcat(civ3::Bytes(c, era.civilopedia_entry().addr));
	if (!civ3::direct_at<civ3::engine::text_open>(c, depth, file, name.addr)) return number();
	start();
	if (!civ3::direct_at<civ3::engine::text_open>(c, depth, file, name.addr)) return number();
	return t.icon();
}

} // namespace civ3::units

CIV3_ADAPTER(unit_select, civ3::units::select);
CIV3_ADAPTER(unit_activate, civ3::units::activate);
CIV3_ADAPTER(unit_icon_index, civ3::units::icon_index);
