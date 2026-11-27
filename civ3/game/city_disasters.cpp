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
using rc::Cpu;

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
int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
Field<uint32_t> player_flags(const Cpu& c, int32_t p) { return civ3::player(c, p).flags(); }
Terrain terrain(const Cpu& c, int32_t t) { return civ3::the_scenario(c).terrains()[u32(t)]; }
int32_t draw(Cpu& c, uint32_t depth, int32_t range) {
	return direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), u32(range)) & 0xffff;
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
void disease_popup(rc::Cpu& c, City city, uint32_t, int32_t terrain_index) {
	constexpr uint32_t depth = 0x26d4;

	const uint8_t own = city.owner();
	if (int32_t{own} != screen_player(c)) return;
	// Its test of a network game is before two of its pushes.
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth - 8)) {
		const MpObject mp = the_mp_object(c);
		mp.deferred_popup() = mp_request_disease;
		mp.deferred_args()[0] = city.id();
		for (uint32_t i = 1; i < 4; ++i) mp.deferred_args()[i] = -1;
		return;
	}
	const auto text = [&](uint32_t i, gaddr<const char> s) { civ3::direct_at<civ3::engine::text_param_string>(c, depth, i, s,
		static_cast<int32_t>(none), static_cast<int32_t>(none)); };
	text(0, city.name().ptr());
	const int32_t government = civ3::player(c, own).government();
	const int32_t gender = direct_at<civ3::players::leader_gender>(c, depth + 8, player(c, own));
	text(1, civ3::direct_at<civ3::biq::government::leader_title>(c, depth, civ3::biq::government::leader_title_receiver(c).ptr(), government,
		static_cast<int32_t>(gender)));
	const int32_t era = civ3::player(c, own).era();
	text(2, direct_at<biq::researcher_name>(c, depth, the_scenario(c), u32(era)));
	civ3::temp_str(c).bytes()[0] = 0;
	const auto terrain_text = [&](int32_t t) {
		text(3, direct_at<biq::terrain::name>(c, depth + 8, terrain(c, t)));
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
			const gaddr<const char> label = civ3::text_labels(c)[labels::terrain / 4].get();
			text(3, civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
				civ3::the_text_buffer(c), label));
		}
		key = ::source_literals::str_verbose_disease_terrain.ptr();
		break;
	default: break;
	}
	if (key) civ3::bytes_of(civ3::temp_str(c)).strcpy(civ3::Bytes(c, key));
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(c, depth, popup);
	popup.as<::civ3::Popup>().set_script_text_at(c, depth, civ3::script_path(c).ptr(), civ3::temp_str(c).ptr(), static_cast<int32_t>(none), 0, 0, 0);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup.as<civ3::Popup>(), 0, 0)) == 0) civ3::zoom_to_city(c) = 1;
	player_flags(c, screen_player(c)) |= disease_told;
	ui::destruct_game_popup<ui::GamePopupInlines{.choices = ui::Inline::once,
	                                             .texts = ui::Inline::whole,
	                                             .name_list = ui::Inline::whole,
	                                             .cancel_button = ui::Inline::once,
	                                             .ok_button = ui::Inline::once}>(c, depth, popup);
}

// The disease's turn. A diseased city of more than one citizen loses one,
// which the screen's player hears of (the popup the first time); then it
// recovers where a draw below 128 passes its size. Else each tile of its
// area that is of a terrain that causes disease counts toward its terrain,
// but those the cure spares where the owner has its tech; each counted tile
// draws, below 768 less 512 per cent of its terrain's strength, until one
// draws at most the city's size: then a city of more than one citizen is
// diseased (of kind 3) and loses one, as above.
void disease(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x58;

	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const bool screens = int32_t{city.owner()} == screen_player(c);
	const auto tell = [&] {
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, city.name().ptr(), static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		civ3::direct_at<civ3::ui::main_screen_map_message>(c, depth, civ3::the_main_screen(c),
			int32_t{city.x()}, int32_t{city.y()}, ::source_literals::str_summary_disease.ptr(), 1);
	};
	if (city.diseased()) {
		if (city.population().size() > 1) {
			direct_at<remove_population>(c, depth, city, 1, -1, false);
			if (screens) {
				if (player_flags(c, screen_player(c)) & disease_told) tell();
				else direct_at<disease_popup>(c, depth, city, 0u, -1);
			}
		}
		if (draw(c, depth, 0x80) > city.population().size()) {
			city.diseased() = 0;
			city.disease_kind() = 0;
		}
		return;
	}
	int32_t counts[terrain_slots] = {};
	int32_t total = 0;
	const Map map = the_map(c);
	for (int32_t n = 0; n < area_tiles; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx.ptr(), dy.ptr());
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, static_cast<int32_t>(u32(city.x()) + u32(dx)));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, static_cast<int32_t>(u32(city.y()) + u32(dy)));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + (u32(x) >> 1)) & 0xffff);
		const Tile t = direct_at<map::tile>(c, depth, map, index);
		if (int32_t{direct_at<map::tile>(c, depth, map, index).city_area()} != city.id()) continue;
		const auto kind = [&] { return static_cast<int32_t>(t.terrain_type_at(c, depth)); };
		// The original's bound passes one past the last terrain, whose
		// record it reads past the scenario's 14; where that counts, the
		// original's count lands on its return address (docs/re/departures.md,
		// "A disease of a terrain past the records"), and the rewrite counts
		// nothing.
		if (kind() < 0 || kind() > the_scenario(c).terrain_count()) continue;
		if (!direct_at<biq::terrain::causes_disease>(c, depth, terrain(c, kind()))) continue;
		// One call for the bound and the count, as the original's one call
		// for its count.
		const int32_t counted = kind();
		if (counted >= terrain_slots) continue;
		++counts[counted];
		++total;
	}
	if (direct_at<players::has_tech>(c, depth, player(c, city.owner()), disease_cure_tech)) {
		for (int32_t k = 0; k < terrain_slots; ++k) {
			if (k >= the_scenario(c).terrain_count() || !direct_at<biq::terrain::disease_cured>(c, depth, terrain(c, k))) continue;
			total -= counts[k];
			counts[k] = 0;
		}
	}
	if (total <= 0) return;
	for (int32_t k = 0; k < terrain_slots; ++k) {
		while (counts[k] > 0) {
			if (direct_at<biq::terrain::disease_strength>(c, depth, terrain(c, k)) <= 0) {
				counts[k] = 0;
				break;
			}
			// The original asks the strength again.
			const int32_t strength = direct_at<biq::terrain::disease_strength>(c, depth, terrain(c, k));
			const int32_t odds = 0x300 - static_cast<int32_t>(u32(strength) << 9) / 100;
			if (draw(c, depth, odds) <= city.population().size()) {
				if (city.population().size() <= 1) return;
				city.diseased() = 1;
				city.disease_kind() = 3;
				if (screens) {
					if ((player_flags(c, screen_player(c)) & disease_told) &&
					    !static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth))) {
						tell();
					} else {
						direct_at<disease_popup>(c, depth, city, 0u, k);
					}
				}
				direct_at<remove_population>(c, depth, city, 1, -1, false);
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
void meltdown(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0x26dc;

	if (!(city.status() & 1)) return;
	int32_t plants = 0;
	const civ3::Ptr<biq::Building> buildings = civ3::the_scenario(c).buildings();
	for (int32_t b = 0; b < the_scenario(c).building_count(); ++b) {
		if (!direct_at<has_improvement>(c, depth, city, b, true)) continue;
		if (direct_at<improvement_obsolete>(c, depth, city, b)) continue;
		if (buildings[u32(b)].flags() & biq::Building::melts_down) ++plants;
	}
	bool melts = false;
	for (int32_t k = 0; k < plants && !melts; ++k) melts = draw(c, depth, 100) < 10;
	if (!melts) return;
	the_game(c).nuclear_events() += 1;
	const int32_t size = city.population().size();
	if (size / 2 < size) direct_at<remove_population>(c, depth, city, size / 2, -1, true);
	{
		// Its loop's push of ebp, below which the offsets and the calls go.
		constexpr uint32_t loop = depth + 4;
		civ3::storage_t<int32_t> dy_storage{};
		civ3::storage_t<int32_t> dx_storage{};
		const Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
		const Map map = the_map(c);
		for (int32_t n = 1; n < 9; ++n) {
			direct_at<map::neighbor_offset>(c, loop, n, dx.ptr(), dy.ptr());
			const int32_t x = direct_at<map::wrap_x>(c, loop, map, static_cast<int32_t>(u32(city.x()) + u32(dx)));
			const int32_t y = direct_at<map::wrap_y>(c, loop, map, static_cast<int32_t>(u32(city.y()) + u32(dy)));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + (u32(x) >> 1)) & 0xffff);
			if (static_cast<uint8_t>(direct_at<map::tile>(c, loop, map, index).is_water_at(c, loop))) continue;
			direct_at<map::tile>(c, loop, map, index).set_flags_at(c, loop, 0, Tile::pollution, x, y);
		}
	}
	if (int32_t{city.owner()} != screen_player(c)) return;
	if (civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) {
		const MpObject mp = the_mp_object(c);
		mp.deferred_popup() = mp_request_meltdown;
		mp.deferred_args()[0] = city.id();
		for (uint32_t i = 1; i < 4; ++i) mp.deferred_args()[i] = -1;
		return;
	}
	civ3::storage_t<GamePopup> popup_storage{};
	const GamePopup popup = civ3::local_view<GamePopup>(popup_storage);
	ui::construct_game_popup(c, depth, popup);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, city.name().ptr(), static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	popup.popup().set_script_text_at(c, depth, civ3::script_path(c).ptr().as<const char>(), ::civ3::source_literals::str_meltdown.ptr(), -1, 0, 0, 0);
	if (static_cast<uint32_t>(civ3::direct_at<civ3::ui::popup_show>(c, depth, popup.as<civ3::Popup>(), 0, 0)) == 1) civ3::zoom_to_city(c) = 1;
	ui::destruct_game_popup<ui::GamePopupInlines{.choices = ui::Inline::once,
	                                             .texts = ui::Inline::once,
	                                             .name_list = ui::Inline::once,
	                                             .cancel_button = ui::Inline::once,
	                                             .ok_button = ui::Inline::once}>(c, depth, popup);
}

} // namespace civ3::cities

CIV3_ADAPTER(city_meltdown, civ3::cities::meltdown);
CIV3_ADAPTER(city_disease_popup, civ3::cities::disease_popup);
CIV3_ADAPTER(city_disease, civ3::cities::disease);
