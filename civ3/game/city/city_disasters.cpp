// A city's disasters (civ3/include/civ3/game/city.h): the disease, its
// terrain's chance to infect it each turn, the citizens it loses while it is
// diseased and the screen's player's popup of it; and the meltdown of a
// nuclear plant in disorder.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/city.h"
#include "civ3/globals.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/government.h"
#include "civ3/text.h"
#include "civ3/exe_names.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/scenario.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/state.h"

#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_summary_disease, "SUMMARY_DISEASE");
CIV3_STRING(str_verbose_disease_terrain, "VERBOSE_DISEASE_TERRAIN");
CIV3_STRING(str_verbose_disease_unknown, "VERBOSE_DISEASE_UNKNOWN");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Tile;
using civ3::biq::Terrain;
constexpr uint32_t none = 0xFFFFFFFFu;
// The players' flag that the screen's player has seen the disease's popup,
// after which it hears of it in the map's messages.
constexpr uint32_t disease_told = 0x10;
// The multiplayer requests of the disease's and the meltdown's popups, which
// the network game shows later (mp_deferred_popup's kind).
constexpr uint32_t mp_request_disease = 4, mp_request_meltdown = 8;
// The tech that lets the cities of terrains that the cure spares escape
// their disease [guess: Medicine].
constexpr int32_t disease_cure_tech = 8;
// The tiles of a city's area (neighbor_offset's 0 to 20), and the terrains
// the disease counts by.
constexpr int32_t area_tiles = 21, terrain_slots = 14;
// The terrains a disease's kind names in its popup: jungle's, and flood
// plain's where its terrain is none.
constexpr int32_t jungle = 8, flood_plain = 4;

uint32_t& player_flags(civ3::GameState& rules_state, int32_t p) { return civ3::player(rules_state, p)->flags; }
int32_t draw(civ3::GameState& rules_state, int32_t range) {
	return rules_state.game.random.draw(static_cast<uint32_t>(range)) & 0xffff;
}

} // namespace

// The screen's player's popup of its city's disease, of the disease's kind
// (City::disease_kind): of a cause not known, of jungle, or of `terrain`
// (flood plain's, or the word "Terrain", where it is -1), with the city's
// name, the leader's title and the era's name. A network game's request
// instead. Closed by OK, the map zooms to the city; the player is told of
// it from then on in the map's messages. The first argument is not read;
// the game popup is at its place in the original's frame.
void civ3::City::disease_popup(civ3::GameState& rules_state, uint32_t, int32_t terrain_index) {
	City* city = this;

	const uint8_t own = city->owner;
	if (int32_t{own} != civ3::game::the_interface().screen_player()) return;
	// Its test of a network game is before two of its pushes.
	if (civ3::net::is_multiplayer()) {
		MpObject* mp = &the_mp_object();
		mp->deferred_popup = mp_request_disease;
		mp->deferred_args[0] = city->id;
		for (uint32_t i = 1; i < 4; ++i) mp->deferred_args[i] = -1;
		return;
	}
	const auto text = [&](uint32_t i, const char* s) { civ3::engine::text_param_string(i, s, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	text(0, city->name.ptr());
	const int32_t government = civ3::player(rules_state, own)->government;
	const int32_t gender = player(rules_state, own)->leader_gender(rules_state);
	text(1, civ3::biq::government::leader_title(rules_state, &rules_state.leader_titles, government, static_cast<int32_t>(gender)));
	const int32_t era = civ3::player(rules_state, own)->era;
	text(2, rules_state.scenario.researcher_name(static_cast<uint32_t>(era)));
	civ3::temp_str()[0] = 0;
	const auto terrain_text = [&](int32_t t) {
		text(3, civ3::scenario::terrain(rules_state, t)->get_name());
	};
	const char* key = nullptr;
	switch (city->disease_kind) {
	case 0: key = ::source_literals::str_verbose_disease_unknown.ptr(); break;
	case 1:
		terrain_text(jungle);
		key = ::source_literals::str_verbose_disease_terrain.ptr();
		break;
	case 2:
		terrain_text(terrain_index == -1 ? flood_plain : terrain_index);
		key = ::source_literals::str_verbose_disease_terrain.ptr();
		break;
	case 3:
		if (terrain_index != -1) {
			terrain_text(terrain_index);
		} else {
			const char* const label = rules_state.text_labels[static_cast<int32_t>(labels::terrain / 4)];
			text(3, civ3::the_text_buffer().check_ptr(label));
		}
		key = ::source_literals::str_verbose_disease_terrain.ptr();
		break;
	default: break;
	}
	if (key) civ3::temp_str().assign(key);
	civ3::game::Popup popup(civ3::game::PopupKind::own);
	popup.text(civ3::temp_str().ptr(), static_cast<int32_t>(none), nullptr, 0);
	if (static_cast<uint32_t>(popup.show()) == 0) rules_state.zoom_to_city = 1;
	player_flags(rules_state, civ3::game::the_interface().screen_player()) |= disease_told;
	popup.end(civ3::game::PopupEnd::destruct);
}

// The disease's turn. A diseased city of more than one citizen loses one,
// which the screen's player hears of (the popup the first time); then it
// recovers where a draw below 128 passes its size. Else each tile of its
// area that is of a terrain that causes disease counts toward its terrain,
// but those the cure spares where the owner has its tech; each counted tile
// draws, below 768 less 512 per cent of its terrain's strength, until one
// draws at most the city's size: then a city of more than one citizen is
// diseased (of kind 3) and loses one, as above.
void civ3::City::disease(civ3::GameState& rules_state) {
	City* city = this;

	int32_t dy_storage{};
	int32_t dx_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	const bool screens = int32_t{city->owner} == civ3::game::the_interface().screen_player();
	const auto tell = [&] {
		civ3::engine::text_param_string(0, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::game::the_interface().map_message(int32_t{city->x}, int32_t{city->y}, ::source_literals::str_summary_disease.ptr(), 1);
	};
	if (city->diseased) {
		if (city->population.size > 1) {
			city->remove_population(rules_state, 1, -1, false);
			if (screens) {
				if (player_flags(rules_state, civ3::game::the_interface().screen_player()) & disease_told) tell();
				else city->disease_popup(rules_state, 0u, -1);
			}
		}
		if (draw(rules_state, 0x80) > city->population.size) {
			city->diseased = 0;
			city->disease_kind = 0;
		}
		return;
	}
	int32_t counts[terrain_slots] = {};
	int32_t total = 0;
	Map* map = &rules_state.scenario.map;
	for (int32_t n = 0; n < area_tiles; ++n) {
		map::neighbor_offset(n, &dx, &dy);
		const int32_t x = map->wrap_x(static_cast<int32_t>(static_cast<uint32_t>(city->x) + static_cast<uint32_t>(dx)));
		const int32_t y = map->wrap_y(static_cast<int32_t>(static_cast<uint32_t>(city->y) + static_cast<uint32_t>(dy)));
		if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
		const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + (static_cast<uint32_t>(x) >> 1)) & 0xffff);
		Tile* t = map->tile(rules_state, index);
		if (int32_t{map->tile(rules_state, index)->city_area} != city->id) continue;
		const auto kind = [&] { return static_cast<int32_t>(t->terrain_type()); };
		// The original's bound passes one past the last terrain, reading past
		// the scenario's 14 records and corrupting its return address if
		// counted; ignore out-of-range terrain kinds.
		if (kind() < 0 || kind() > rules_state.scenario.terrain_count) continue;
		if (!civ3::scenario::terrain(rules_state, kind())->get_causes_disease()) continue;
		// One call for the bound and the count, as the original's one call
		// for its count.
		const int32_t counted = kind();
		if (counted >= terrain_slots) continue;
		++counts[counted];
		++total;
	}
	if (player(rules_state, city->owner)->has_tech(rules_state, disease_cure_tech)) {
		for (int32_t k = 0; k < terrain_slots; ++k) {
			if (k >= rules_state.scenario.terrain_count || !civ3::scenario::terrain(rules_state, k)->get_disease_cured()) continue;
			total -= counts[k];
			counts[k] = 0;
		}
	}
	if (total <= 0) return;
	for (int32_t k = 0; k < terrain_slots; ++k) {
		while (counts[k] > 0) {
			if (civ3::scenario::terrain(rules_state, k)->get_disease_strength() <= 0) {
				counts[k] = 0;
				break;
			}
			// The original asks the strength again.
			const int32_t strength = civ3::scenario::terrain(rules_state, k)->get_disease_strength();
			const int32_t odds = 0x300 - static_cast<int32_t>(static_cast<uint32_t>(strength) << 9) / 100;
			if (draw(rules_state, odds) <= city->population.size) {
				if (city->population.size <= 1) return;
				city->diseased = 1;
				city->disease_kind = 3;
				if (screens) {
					if ((player_flags(rules_state, civ3::game::the_interface().screen_player()) & disease_told) &&
					    !static_cast<uint8_t>(civ3::net::is_multiplayer())) {
						tell();
					} else {
						city->disease_popup(rules_state, 0u, k);
					}
				}
				city->remove_population(rules_state, 1, -1, false);
				return;
			}
			--counts[k];
		}
	}
}

// In disorder, each of its nuclear plants (buildings it has, not obsolete,
// that melt down) draws below 100 until one draws under 10: then the world
// counts a nuclear event, the city loses half its citizens (rounded down)
// and each of its eight neighbouring land tiles is polluted; the screen's
// player sees MELTDOWN (OK zooms to the city), a network game's request
// instead. The game popup and the neighbours' offsets are at their places
// in the original's frame.
void civ3::City::meltdown(civ3::GameState& rules_state) {
	City* city = this;

	if (!(city->status & 1)) return;
	int32_t plants = 0;
	biq::Building* buildings = rules_state.scenario.buildings;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		if (city->improvement_obsolete(rules_state, b)) continue;
		if (buildings[b].flags & biq::Building::melts_down) ++plants;
	}
	bool melts = false;
	for (int32_t k = 0; k < plants && !melts; ++k) melts = draw(rules_state, 100) < 10;
	if (!melts) return;
	rules_state.game.nuclear_events += 1;
	const int32_t size = city->population.size;
	if (size / 2 < size) city->remove_population(rules_state, size / 2, -1, true);
	{
		// Its loop's push of ebp, below which the offsets and the calls go.
		int32_t dy_storage{};
		int32_t dx_storage{};
		int32_t& dx = dx_storage, &dy = dy_storage;
		Map* map = &rules_state.scenario.map;
		for (int32_t n = 1; n < 9; ++n) {
			map::neighbor_offset(n, &dx, &dy);
			const int32_t x = map->wrap_x(static_cast<int32_t>(static_cast<uint32_t>(city->x) + static_cast<uint32_t>(dx)));
			const int32_t y = map->wrap_y(static_cast<int32_t>(static_cast<uint32_t>(city->y) + static_cast<uint32_t>(dy)));
			if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
			const int32_t index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + (static_cast<uint32_t>(x) >> 1)) & 0xffff);
			if (static_cast<uint8_t>(map->tile(rules_state, index)->is_water())) continue;
			map->tile(rules_state, index)->set_flags(rules_state, 0, Tile::pollution, x, y);
		}
	}
	if (int32_t{city->owner} != civ3::game::the_interface().screen_player()) return;
	if (civ3::net::is_multiplayer()) {
		MpObject* mp = &the_mp_object();
		mp->deferred_popup = mp_request_meltdown;
		mp->deferred_args[0] = city->id;
		for (uint32_t i = 1; i < 4; ++i) mp->deferred_args[i] = -1;
		return;
	}
	civ3::game::Popup popup(civ3::game::PopupKind::own);
	civ3::engine::text_param_string(0, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	popup.text(::civ3::source_literals::str_meltdown.ptr(), -1, nullptr, 0);
	if (static_cast<uint32_t>(popup.show()) == 1) rules_state.zoom_to_city = 1;
	popup.end(civ3::game::PopupEnd::destruct);
}

