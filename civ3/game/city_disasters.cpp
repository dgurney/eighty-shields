// A city's disasters (civ3/include/civ3/game/city.h): the disease, its
// terrain's chance to infect it each turn, the citizens it loses while it is
// diseased and the screen's player's popup of it; and the meltdown of a
// nuclear plant in disorder.

#include "civ3/guest/bytes.h"
#include "civ3/net/mp_object.h"
#include "civ3/game/native/city.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/files.h"
#include "civ3/source_literals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/government.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "civ3/guest/override.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/ui/game_popup.h"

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
using civ3::Field;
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t screen_player() { return civ3::the_main_screen().screen_player(); }
Field<uint32_t> player_flags(int32_t p) { return civ3::player(p).flags(); }
Terrain terrain(int32_t t) { return civ3::the_scenario().terrains()[u32(t)]; }
int32_t draw(int32_t range) {
	return civ3::random::draw(civ3::the_game().random(), u32(range)) & 0xffff;
}

} // namespace

namespace civ3::cities {

// The screen's player's popup of its city's disease, of the disease's kind
// (City::disease_kind): of a cause not known, of jungle, or of `terrain`
// (flood plain's, or the word "Terrain", where it is -1), with the city's
// name, the leader's title and the era's name. A network game's request
// instead. Closed by OK, the map zooms to the city; the player is told of
// it from then on in the map's messages. The first argument is not read;
// the game popup is at its place in the original's frame.
void disease_popup(City city, uint32_t, int32_t terrain_index) {

	const uint8_t own = city.owner();
	if (int32_t{own} != screen_player()) return;
	// Its test of a network game is before two of its pushes.
	if (civ3::net::is_multiplayer()) {
		const MpObject mp = the_mp_object();
		mp.deferred_popup() = mp_request_disease;
		mp.deferred_args()[0] = city.id();
		for (uint32_t i = 1; i < 4; ++i) mp.deferred_args()[i] = -1;
		return;
	}
	const auto text = [&](uint32_t i, gaddr<const char> s) { civ3::engine::text_param_string(i, s, static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	text(0, city.name().ptr());
	const int32_t government = civ3::player(own).government();
	const int32_t gender = civ3::players::leader_gender(player(own));
	text(1, civ3::biq::government::leader_title(civ3::biq::government::leader_title_receiver().ptr(), government, static_cast<int32_t>(gender)));
	const int32_t era = civ3::player(own).era();
	text(2, biq::researcher_name(the_scenario(), u32(era)));
	civ3::temp_str().bytes()[0] = 0;
	const auto terrain_text = [&](int32_t t) {
		text(3, biq::terrain::name(terrain(t)));
	};
	gaddr<const char> key = nullptr;
	switch (city.disease_kind()) {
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
			const gaddr<const char> label = civ3::text_labels()[labels::terrain / 4].get();
			text(3, civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), label));
		}
		key = ::source_literals::str_verbose_disease_terrain.ptr();
		break;
	default: break;
	}
	if (key) civ3::bytes_of(civ3::temp_str()).strcpy(civ3::Bytes(key));
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(popup);
	popup.as<::civ3::Popup>().set_script_text(civ3::script_path().ptr(), civ3::temp_str().ptr(), static_cast<int32_t>(none), 0, 0, 0);
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0)) == 0) civ3::zoom_to_city() = 1;
	player_flags(screen_player()) |= disease_told;
	ui::destruct_game_popup<ui::GamePopupInlines{.choices = ui::Inline::once,
	                                             .texts = ui::Inline::whole,
	                                             .name_list = ui::Inline::whole,
	                                             .cancel_button = ui::Inline::once,
	                                             .ok_button = ui::Inline::once}>(popup);
}

// The disease's turn. A diseased city of more than one citizen loses one,
// which the screen's player hears of (the popup the first time); then it
// recovers where a draw below 128 passes its size. Else each tile of its
// area that is of a terrain that causes disease counts toward its terrain,
// but those the cure spares where the owner has its tech; each counted tile
// draws, below 768 less 512 per cent of its terrain's strength, until one
// draws at most the city's size: then a city of more than one citizen is
// diseased (of kind 3) and loses one, as above.
void disease(City city) {

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const bool screens = int32_t{city.owner()} == screen_player();
	const auto tell = [&] {
		civ3::engine::text_param_string(0, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), int32_t{city.x()}, int32_t{city.y()}, ::source_literals::str_summary_disease.ptr(), 1);
	};
	if (city.diseased()) {
		if (city.population().size() > 1) {
			remove_population(city, 1, -1, false);
			if (screens) {
				if (player_flags(screen_player()) & disease_told) tell();
				else disease_popup(city, 0u, -1);
			}
		}
		if (draw(0x80) > city.population().size()) {
			city.diseased() = 0;
			city.disease_kind() = 0;
		}
		return;
	}
	int32_t counts[terrain_slots] = {};
	int32_t total = 0;
	const Map map = the_map();
	for (int32_t n = 0; n < area_tiles; ++n) {
		map::neighbor_offset(n, dx.ptr(), dy.ptr());
		const int32_t x = map::wrap_x(map, static_cast<int32_t>(u32(city.x()) + u32(dx)));
		const int32_t y = map::wrap_y(map, static_cast<int32_t>(u32(city.y()) + u32(dy)));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + (u32(x) >> 1)) & 0xffff);
		const Tile t = map::tile(map, index);
		if (int32_t{map::tile(map, index).city_area()} != city.id()) continue;
		const auto kind = [&] { return static_cast<int32_t>(t.terrain_type()); };
		// The original's bound passes one past the last terrain, whose
		// record it reads past the scenario's 14; where that counts, the
		// original's count lands on its return address (docs/re/departures.md,
		// "A disease of a terrain past the records"), and the rewrite counts
		// nothing.
		if (kind() < 0 || kind() > the_scenario().terrain_count()) continue;
		if (!biq::terrain::causes_disease(terrain(kind()))) continue;
		// One call for the bound and the count, as the original's one call
		// for its count.
		const int32_t counted = kind();
		if (counted >= terrain_slots) continue;
		++counts[counted];
		++total;
	}
	if (players::has_tech(player(city.owner()), disease_cure_tech)) {
		for (int32_t k = 0; k < terrain_slots; ++k) {
			if (k >= the_scenario().terrain_count() || !biq::terrain::disease_cured(terrain(k))) continue;
			total -= counts[k];
			counts[k] = 0;
		}
	}
	if (total <= 0) return;
	for (int32_t k = 0; k < terrain_slots; ++k) {
		while (counts[k] > 0) {
			if (biq::terrain::disease_strength(terrain(k)) <= 0) {
				counts[k] = 0;
				break;
			}
			// The original asks the strength again.
			const int32_t strength = biq::terrain::disease_strength(terrain(k));
			const int32_t odds = 0x300 - static_cast<int32_t>(u32(strength) << 9) / 100;
			if (draw(odds) <= city.population().size()) {
				if (city.population().size() <= 1) return;
				city.diseased() = 1;
				city.disease_kind() = 3;
				if (screens) {
					if ((player_flags(screen_player()) & disease_told) &&
					    !static_cast<uint8_t>(civ3::net::is_multiplayer())) {
						tell();
					} else {
						disease_popup(city, 0u, k);
					}
				}
				remove_population(city, 1, -1, false);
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
void meltdown(City city) {

	if (!(city.status() & 1)) return;
	int32_t plants = 0;
	const civ3::Ptr<biq::Building> buildings = civ3::the_scenario().buildings();
	for (int32_t b = 0; b < the_scenario().building_count(); ++b) {
		if (!has_improvement(city, b, true)) continue;
		if (improvement_obsolete(city, b)) continue;
		if (buildings[u32(b)].flags() & biq::Building::melts_down) ++plants;
	}
	bool melts = false;
	for (int32_t k = 0; k < plants && !melts; ++k) melts = draw(100) < 10;
	if (!melts) return;
	the_game().nuclear_events() += 1;
	const int32_t size = city.population().size();
	if (size / 2 < size) remove_population(city, size / 2, -1, true);
	{
		// Its loop's push of ebp, below which the offsets and the calls go.
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
		const Map map = the_map();
		for (int32_t n = 1; n < 9; ++n) {
			map::neighbor_offset(n, dx.ptr(), dy.ptr());
			const int32_t x = map::wrap_x(map, static_cast<int32_t>(u32(city.x()) + u32(dx)));
			const int32_t y = map::wrap_y(map, static_cast<int32_t>(u32(city.y()) + u32(dy)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + (u32(x) >> 1)) & 0xffff);
			if (static_cast<uint8_t>(map::tile(map, index).is_water())) continue;
			map::tile(map, index).set_flags(0, Tile::pollution, x, y);
		}
	}
	if (int32_t{city.owner()} != screen_player()) return;
	if (civ3::net::is_multiplayer()) {
		const MpObject mp = the_mp_object();
		mp.deferred_popup() = mp_request_meltdown;
		mp.deferred_args()[0] = city.id();
		for (uint32_t i = 1; i < 4; ++i) mp.deferred_args()[i] = -1;
		return;
	}
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(popup);
	civ3::engine::text_param_string(0, city.name().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	popup.popup().set_script_text(civ3::script_path().ptr().as<const char>(), ::civ3::source_literals::str_meltdown.ptr(), -1, 0, 0, 0);
	if (static_cast<uint32_t>(civ3::ui::popup_show(popup.as<civ3::Popup>(), 0, 0)) == 1) civ3::zoom_to_city() = 1;
	ui::destruct_game_popup<ui::GamePopupInlines{.choices = ui::Inline::once,
	                                             .texts = ui::Inline::once,
	                                             .name_list = ui::Inline::once,
	                                             .cancel_button = ui::Inline::once,
	                                             .ok_button = ui::Inline::once}>(popup);
}

} // namespace civ3::cities

