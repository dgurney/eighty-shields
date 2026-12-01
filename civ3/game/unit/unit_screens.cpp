// What a unit shows (civ3/include/civ3/game/unit.h): its selection on the
// main screen, and its type's icon in the Civilopedia's icons.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/globals.h"
#include "civ3/engine/text.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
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
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_already_moved, "ALREADYMOVED");
CIV3_STRING(str_confirm_cancel_terraform, "CONFIRMCANCELTERRAFORM");
CIV3_STRING(str_unit_icon, "UNITICON_");

} // namespace source_literals
} // namespace

namespace {

using civ3::Map;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
// The flag of unit_icon_index's third argument that asks for a scientific
// leader's icon.
constexpr uint32_t scientific_icon = 2;

} // namespace

// The frame: its question's game popup 0x26c0 below the entry esp. Its
// selection by the screen's player: none of a unit in an army (its
// container's ability 0x12). A worker at a job is first asked whether to
// cut it short (the job's order and turns left; the first answer goes on,
// another ends it); in a network game its waking is sent instead; else it leaves
// its group and its orders, a ship fortified or on sentry updates its
// sight, a unit leaves its transport where it stands on its own element,
// and it is selected, or told it has already moved.
void civ3::Unit::select(civ3::GameState& rules_state) {
	Unit* u = this;
	if (Unit* army = find_unit(&rules_state.unit_list, u->container); army && army->has_ability(rules_state, UnitType::army))
		return;
	if (const int32_t job = u->job; job != -1) {
		civ3::game::Popup popup(civ3::game::PopupKind::own);
		auto& record = rules_state.scenario.worker_jobs[job];
		civ3::engine::text_param_string(0, record.order.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		const int32_t turns = u->job_turns_left(rules_state, job);
		engine::text_param_int(0, turns);
		popup.text(::source_literals::str_confirm_cancel_terraform.ptr(), none, nullptr, 0);
		const auto choice = static_cast<uint32_t>(popup.show());
		popup.end(civ3::game::PopupEnd::destroy);
		if (choice != 0) return;
	}
	if (civ3::net::is_multiplayer()) {
		the_mp_object().MpObject::unit_wake(u);
		return;
	}
	if (u->group_move) u->leave_group(rules_state);
	const bool ship = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea;
	const bool watching = ship && (u->state == Unit::fortified || u->state == Unit::sentry);
	u->clear_orders(rules_state);
	if (watching) u->update_sight(rules_state, false, false, true);
	if (u->container != -1) {
		Map* map = &rules_state.scenario.map;
		const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xFFFF) >> 1)) & 0xFFFF);
		Tile* here = map->tile(rules_state, index);
		const bool sea = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea;
		if (static_cast<uint8_t>(here->is_water()) == (sea ? 1 : 0))
			u->disembark(rules_state, -1, -1);
	}
	const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(u->max_move_points(rules_state)) - static_cast<uint32_t>(u->moves_used));
	if (left <= 0) {
		civ3::game::the_interface().redraw_explored_tile(u->x, u->y);
		civ3::game::the_interface().map_message(u->x, u->y, ::source_literals::str_already_moved.ptr(), 0);
		return;
	}
	civ3::game::the_interface().select_unit(u, 1);
}

// Its waking, where it is in no network battle (unknown_22c) and no army:
// it leaves its group and its orders, a ship fortified or on sentry updates
// its sight, a unit leaves its transport where it stands on its own
// element, and the screen's player's is selected, or told it has already
// moved.
void civ3::Unit::activate(civ3::GameState& rules_state) {
	Unit* u = this;
	if (u->unknown_22c != 0) return;
	if (Unit* army = find_unit(&rules_state.unit_list, u->container); army && army->has_ability(rules_state, UnitType::army))
		return;
	if (u->group_move) u->leave_group(rules_state);
	const bool ship = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea;
	const bool watching = ship && (u->state == Unit::fortified || u->state == Unit::sentry);
	u->clear_orders(rules_state);
	if (watching) u->update_sight(rules_state, false, false, true);
	if (u->container != -1) {
		Map* map = &rules_state.scenario.map;
		const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xFFFF) >> 1)) & 0xFFFF);
		Tile* here = map->tile(rules_state, index);
		const bool sea = civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea;
		if (static_cast<uint8_t>(here->is_water()) == (sea ? 1 : 0))
			u->disembark(rules_state, -1, -1);
	}
	if (u->owner != civ3::game::the_interface().screen_player()) return;
	const int32_t used = u->moves_used;
	const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(u->max_move_points(rules_state)) - static_cast<uint32_t>(used));
	if (left <= 0) {
		civ3::game::the_interface().redraw_explored_tile(u->x, u->y);
		civ3::game::the_interface().map_message(u->x, u->y, ::source_literals::str_already_moved.ptr(), 0);
		return;
	}
	civ3::game::the_interface().select_unit(u, 0);
}

namespace civ3::units {

// The frame: the entry's name 0x104 below the entry esp. The icon of a
// type for a player (cdecl): the number of its PediaIcons entry
// UNITICON_<the type's Civilopedia entry>, with _SCI for a scientific
// leader's (`flags` 2), then _<the player's era's Civilopedia entry>, else
// without the era, else the type's own icon.
int32_t icon_index(civ3::GameState& rules_state, int32_t type, int32_t player, uint32_t flags) {
	civ3::FixedString<260> name{};
	char* const file = rules_state.scenario.resolve(rules_state, ::civ3::source_literals::str_pedia_icons.ptr(), true);
	UnitType* t = civ3::scenario::unit_type(rules_state, type);
	const auto start = [&] {
		name.assign((::source_literals::str_unit_icon.ptr()));
		name.append(t->civilopedia_entry);
		if (flags & scientific_icon) name.append((::civ3::source_literals::str_unit_icon_scientific.ptr()));
	};
	// Its entry's number: the line after the entry's.
	const auto number = [&]() -> int32_t {
		civ3::engine::text_read_line();
		return static_cast<int32_t>(civ3::engine::text_read_number());
	};
	start();
	name.append((::civ3::source_literals::str_pedia_separator.ptr()));
	auto& era = rules_state.scenario.eras[civ3::player(rules_state, player)->era];
	name.append(era.civilopedia_entry);
	if (!civ3::engine::text_open(file, name.ptr())) return number();
	start();
	if (!civ3::engine::text_open(file, name.ptr())) return number();
	return t->icon;
}

} // namespace civ3::units

