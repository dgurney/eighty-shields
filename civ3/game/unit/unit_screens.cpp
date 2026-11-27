// What a unit shows (civ3/include/civ3/game/unit.h): its selection on the
// main screen, and its type's icon in the Civilopedia's icons.

#include "civ3/guest/bytes.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/text.h"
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
constexpr uint32_t none = 0xFFFFFFFFu;
// The flag of unit_icon_index's third argument that asks for a scientific
// leader's icon.
constexpr uint32_t scientific_icon = 2;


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
void select(Unit u) {
	civ3::storage_t<civ3::GamePopup> popup_storage{};
	const civ3::GamePopup popup = civ3::local_view<civ3::GamePopup>(popup_storage);
	if (const Unit army = find_unit(the_unit_list(), u.container()); army && has_ability(army, UnitType::army))
		return;
	if (const int32_t job = u.job(); job != -1) {
		ui::construct_game_popup(popup);
		const auto record = civ3::the_scenario().worker_jobs()[job];
		civ3::engine::text_param_string(0, record.order().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		const int32_t turns = job_turns_left(u, job);
		engine::text_param_int(0, turns);
		popup.as<civ3::Popup>().set_script_text(civ3::script_path().ptr(), ::source_literals::str_confirm_cancel_terraform.ptr(), none, 0, 0, 0);
		const auto choice = static_cast<uint32_t>(civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0));
		ui::destroy_game_popup(popup);
		if (choice != 0) return;
	}
	if (civ3::net::is_multiplayer()) {
		net::unit_wake(the_mp_object(), u);
		return;
	}
	if (u.group_move()) leave_group(u);
	const bool ship = civ3::scenario::unit_type(u.type()).unit_class() == UnitType::sea;
	const bool watching = ship && (u.state() == Unit::fortified || u.state() == Unit::sentry);
	u.clear_orders();
	if (watching) update_sight(u, false, false, true);
	if (u.container() != -1) {
		const Map map = the_map();
		const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(u.y()) + ((static_cast<uint32_t>(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const Tile here = map::tile(map, index);
		const bool sea = civ3::scenario::unit_type(u.type()).unit_class() == UnitType::sea;
		if (static_cast<uint8_t>(here.is_water()) == (sea ? 1 : 0))
			disembark(u, -1, -1);
	}
	const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(max_move_points(u)) - static_cast<uint32_t>(u.moves_used()));
	if (left <= 0) {
		civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), u.x(), u.y());
		ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), ::source_literals::str_already_moved.ptr().as<const char>(), 0);
		return;
	}
	ui::main_screen_select_unit(civ3::the_main_screen(), u, 1);
}

// Its waking, where it is in no network battle (unknown_22c) and no army:
// it leaves its group and its orders, a ship fortified or on sentry updates
// its sight, a unit leaves its transport where it stands on its own
// element, and the screen's player's is selected, or told it has already
// moved.
void activate(Unit u) {
	if (u.unknown_22c() != 0) return;
	if (const Unit army = find_unit(the_unit_list(), u.container()); army && has_ability(army, UnitType::army))
		return;
	if (u.group_move()) leave_group(u);
	const bool ship = civ3::scenario::unit_type(u.type()).unit_class() == UnitType::sea;
	const bool watching = ship && (u.state() == Unit::fortified || u.state() == Unit::sentry);
	u.clear_orders();
	if (watching) update_sight(u, false, false, true);
	if (u.container() != -1) {
		const Map map = the_map();
		const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(u.y()) + ((static_cast<uint32_t>(u.x()) & 0xFFFF) >> 1)) & 0xFFFF);
		const Tile here = map::tile(map, index);
		const bool sea = civ3::scenario::unit_type(u.type()).unit_class() == UnitType::sea;
		if (static_cast<uint8_t>(here.is_water()) == (sea ? 1 : 0))
			disembark(u, -1, -1);
	}
	if (u.owner() != civ3::the_main_screen().screen_player()) return;
	const int32_t used = u.moves_used();
	const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(max_move_points(u)) - static_cast<uint32_t>(used));
	if (left <= 0) {
		civ3::ui::main_screen_redraw_explored_tile(civ3::the_main_screen(), u.x(), u.y());
		ui::main_screen_map_message(civ3::the_main_screen(), u.x(), u.y(), ::source_literals::str_already_moved.ptr().as<const char>(), 0);
		return;
	}
	ui::main_screen_select_unit(civ3::the_main_screen(), u, 0);
}

// The frame: the entry's name 0x104 below the entry esp. The icon of a
// type for a player (cdecl): the number of its PediaIcons entry
// UNITICON_<the type's Civilopedia entry>, with _SCI for a scientific
// leader's (`flags` 2), then _<the player's era's Civilopedia entry>, else
// without the era, else the type's own icon.
int32_t icon_index(int32_t type, int32_t player, uint32_t flags) {
	civ3::storage_t<char[260]> name_storage{};
	const civ3::Text<260> name = civ3::local_view<char[260]>(name_storage);
	const gaddr<char> file = civ3::paths::scenario_resolve(civ3::the_scenario(), ::civ3::source_literals::str_pedia_icons.ptr(), true);
	const UnitType t = civ3::scenario::unit_type(type);
	const auto start = [&] {
		civ3::bytes_of(name).strcpy(civ3::Bytes(::source_literals::str_unit_icon.ptr()));
		civ3::bytes_of(name).strcat(civ3::bytes_of(t.civilopedia_entry()));
		if (flags & scientific_icon) civ3::bytes_of(name).strcat(civ3::Bytes(::civ3::source_literals::str_unit_icon_scientific.ptr()));
	};
	// Its entry's number: the line after the entry's.
	const auto number = [&]() -> int32_t {
		civ3::engine::text_read_line();
		return static_cast<int32_t>(civ3::engine::text_read_number());
	};
	start();
	civ3::bytes_of(name).strcat(civ3::Bytes(::civ3::source_literals::str_pedia_separator.ptr()));
	const auto era = civ3::the_scenario().eras()[civ3::player(player).era()];
	civ3::bytes_of(name).strcat(civ3::bytes_of(era.civilopedia_entry()));
	if (!civ3::engine::text_open(file, name.ptr())) return number();
	start();
	if (!civ3::engine::text_open(file, name.ptr())) return number();
	return t.icon();
}

} // namespace civ3::units

