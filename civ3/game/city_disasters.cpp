// A city's disasters (civ3/include/civ3/game/city.h): the disease, its
// terrain's chance to infect it each turn, the citizens it loses while it is
// diseased and the screen's player's popup of it; and the meltdown of a
// nuclear plant in disorder.

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/terrain.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/override.h"
#include "civ3/ui/game_popup.h"

#include <cstring>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(player_leader_gender);
CIV3_HAND_WRITTEN(government_leader_title);
CIV3_HAND_WRITTEN(scenario_researcher_name);
CIV3_HAND_WRITTEN(terrain_name);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(main_screen_map_message);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Tile;
using civ3::biq::Terrain;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
constexpr uint32_t none = 0xFFFFFFFFu;
// The players' flag that the screen's player has seen the disease's popup,
// after which it hears of it in the map's messages.
constexpr uint32_t disease_told = 0x10;
// The multiplayer requests of the disease's and the meltdown's popups, which
// the network game shows later (mp_diplomacy_request's kind).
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
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
Field<uint32_t> player_flags(const Cpu& c, int32_t p) { return {c.mem, civ3::globals::players_flags + u32(p) * player_size}; }
Terrain terrain(const Cpu& c, int32_t t) { return civ3::Ptr<Terrain>(c.mem, civ3::globals::scenario_terrains)[u32(t)]; }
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
	const uint32_t entry = c.esp;
	const uint8_t own = city.owner();
	if (int32_t{own} != screen_player(c)) return;
	// Its test of a network game is before two of its pushes.
	if (static_cast<uint8_t>(call_at(c, depth - 8, civ3_is_multiplayer))) {
		const uint32_t r = globals::mp_diplomacy_request;
		rc::wr32(c.mem, r, mp_request_disease);
		rc::wr32(c.mem, r + 4, u32(city.id()));
		rc::wr32(c.mem, r + 8, none);
		rc::wr32(c.mem, r + 0xc, none);
		rc::wr32(c.mem, r + 0x10, none);
		return;
	}
	const auto text = [&](uint32_t i, uint32_t s) { call_at(c, depth, civ3_text_param_string, {i, s, none, none}); };
	text(0, city.name().addr);
	const int32_t government = Field<int32_t>(c.mem, globals::players_government + u32(own) * player_size);
	const uint32_t gender = method_at(c, depth, civ3_player_leader_gender, player(c, own).addr, {none, none});
	text(1, method_at(c, depth, civ3_government_leader_title, globals::leader_titles, {u32(government), gender}));
	const int32_t era = Field<int32_t>(c.mem, globals::players_era + u32(own) * player_size);
	text(2, method_at(c, depth, civ3_scenario_researcher_name, globals::scenario, {u32(era)}));
	rc::wr8(c.mem, globals::temp_str, 0);
	const auto terrain_text = [&](int32_t t) {
		text(3, method_at(c, depth, civ3_terrain_name, terrain(c, t).addr, {none, none}));
	};
	uint32_t key = 0;
	switch (city.disease_kind()) {
	case 0: key = globals::str_verbose_disease_unknown; break;
	case 1:
		terrain_text(jungle);
		key = globals::str_verbose_disease_terrain;
		break;
	case 2:
		terrain_text(terrain_index == -1 ? flood_plain : terrain_index);
		key = globals::str_verbose_disease_terrain;
		break;
	case 3:
		if (terrain_index != -1) {
			terrain_text(terrain_index);
		} else {
			const uint32_t label = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + labels::terrain);
			text(3, method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {label}));
		}
		key = globals::str_verbose_disease_terrain;
		break;
	default: break;
	}
	if (key) std::strcpy(ptr<char>(c, globals::temp_str), ptr<char>(c, key));
	const GamePopup popup(c, entry - 0x26c0);
	ui::construct_game_popup(c, depth, popup);
	virtual_at(c, depth, popup.addr, Popup::text_slot, {globals::script_path, globals::temp_str, none, 0, 0, 0});
	if (method_at(c, depth, civ3_popup_show, popup.addr, {0, 0}) == 0) Field<uint8_t>(c.mem, globals::zoom_to_city) = 1;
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
	const uint32_t entry = c.esp;
	const gaddr<int32_t> dx(entry - 0x40), dy(entry - 0x3c);
	const bool screens = int32_t{city.owner()} == screen_player(c);
	const auto tell = [&] {
		call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
		method_at(c, depth, civ3_main_screen_map_message, globals::main_screen,
		          {u32(int32_t{city.x()}), u32(int32_t{city.y()}), globals::str_summary_disease, 1});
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
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const int32_t x = direct_at<map::wrap_x>(c, depth, map, static_cast<int32_t>(u32(city.x()) + u32(Field<int32_t>(c.mem, dx.addr))));
		const int32_t y = direct_at<map::wrap_y>(c, depth, map, static_cast<int32_t>(u32(city.y()) + u32(Field<int32_t>(c.mem, dy.addr))));
		if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
		const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + (u32(x) >> 1)) & 0xffff);
		const Tile t = direct_at<map::tile>(c, depth, map, index);
		if (int32_t{direct_at<map::tile>(c, depth, map, index).city_area()} != city.id()) continue;
		const auto kind = [&] { return static_cast<int32_t>(virtual_at(c, depth, t.addr, Tile::terrain_type)); };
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
					    !static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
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
	const uint32_t entry = c.esp;
	if (!(city.status() & 1)) return;
	int32_t plants = 0;
	const civ3::Ptr<biq::Building> buildings(c.mem, globals::scenario_buildings);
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
		const gaddr<int32_t> dx(entry - 0x26c8), dy(entry - 0x26c4);
		const Map map = the_map(c);
		for (int32_t n = 1; n < 9; ++n) {
			direct_at<map::neighbor_offset>(c, loop, n, dx, dy);
			const int32_t x = direct_at<map::wrap_x>(c, loop, map, static_cast<int32_t>(u32(city.x()) + u32(Field<int32_t>(c.mem, dx.addr))));
			const int32_t y = direct_at<map::wrap_y>(c, loop, map, static_cast<int32_t>(u32(city.y()) + u32(Field<int32_t>(c.mem, dy.addr))));
			if (x < 0 || x >= map.width() || y < 0 || y >= map.height()) continue;
			const int32_t index = static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + (u32(x) >> 1)) & 0xffff);
			if (static_cast<uint8_t>(virtual_at(c, loop, direct_at<map::tile>(c, loop, map, index).addr, Tile::is_water))) continue;
			virtual_at(c, loop, direct_at<map::tile>(c, loop, map, index).addr, Tile::set_flags,
			           {0, Tile::pollution, u32(x), u32(y)});
		}
	}
	if (int32_t{city.owner()} != screen_player(c)) return;
	if (static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer))) {
		const uint32_t r = globals::mp_diplomacy_request;
		rc::wr32(c.mem, r, mp_request_meltdown);
		rc::wr32(c.mem, r + 4, u32(city.id()));
		rc::wr32(c.mem, r + 8, none);
		rc::wr32(c.mem, r + 0xc, none);
		rc::wr32(c.mem, r + 0x10, none);
		return;
	}
	const GamePopup popup(c, entry - 0x26c0);
	ui::construct_game_popup(c, depth, popup);
	call_at(c, depth, civ3_text_param_string, {0, city.name().addr, none, none});
	virtual_at(c, depth, popup.addr, Popup::text_slot, {globals::script_path, globals::str_meltdown, none, 0, 0, 0});
	if (method_at(c, depth, civ3_popup_show, popup.addr, {0, 0}) == 1) Field<uint8_t>(c.mem, globals::zoom_to_city) = 1;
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
