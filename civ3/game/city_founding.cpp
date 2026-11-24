// The founding of a city (civ3/include/civ3/game/city.h, player.h, unit.h):
// a unit's founding, a player's new
// city (C3X's Leader_create_city) and its set-up, the name of a player's
// next city, a city's grace from the culture flip and its governor's
// settings.
//
// The original reads the players' fields through the player's address
// where it has one and through the players_ globals where it indexes them
// by a player; the hand-written code does the same, as the tester keeps the
// two apart. neighbor_offset's offsets and the set-up's local of the new
// citizen's index (which the timers' resize also takes as its zero) stay
// where the original's frame has them, and the calls are below them.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/guest/override.h"
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>
#include <string_view>
#ifdef _WIN32
// The UCRT's names for them; they fold ASCII only in the C locale.
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif

CIV3_HAND_WRITTEN(get_popup_form);
CIV3_HAND_WRITTEN(popup_show);
CIV3_HAND_WRITTEN(game_has_debug_bit);
CIV3_HAND_WRITTEN(unit_owner_on_military_map_of);
CIV3_HAND_WRITTEN(main_screen_show_tile);
CIV3_HAND_WRITTEN(main_screen_tile_on_screen);
CIV3_HAND_WRITTEN(animator_play_unit);
CIV3_HAND_WRITTEN(map_neighbor_index);
CIV3_HAND_WRITTEN(map_view_refresh);
CIV3_HAND_WRITTEN(city_stop_working_tile);
CIV3_HAND_WRITTEN(city_reset_specialists);
CIV3_HAND_WRITTEN(city_add_or_remove_tile_yield);
CIV3_HAND_WRITTEN(city_recompute_food_and_yields);
CIV3_HAND_WRITTEN(citizen_list_add);
CIV3_HAND_WRITTEN(citizen_init);
CIV3_HAND_WRITTEN(int_vector_insert);
CIV3_HAND_WRITTEN(int_vector_size);
CIV3_HAND_WRITTEN(int_vector_erase);
CIV3_HAND_WRITTEN(player_set_capital);
CIV3_HAND_WRITTEN(player_spawn_unit);
CIV3_HAND_WRITTEN(replay_add);
CIV3_HAND_WRITTEN(tile_road_bonus);
CIV3_HAND_WRITTEN(trade_net_add_city);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(city_base_construct);
CIV3_HAND_WRITTEN(city_construct);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(rand);

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Ptr;
using civ3::Tile;
using civ3::Unit;
using civ3::gaddr;
using civ3::biq::Building;
using civ3::biq::Civilization;
using civ3::biq::Difficulty;
using civ3::biq::WorkerJob;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
constexpr uint32_t city_size = sizeof(City::Layout);
// The cities a game holds at most (C3X's ADDR_CITY_LIM_CMP_IN_CREATE_CITY).
constexpr int32_t most_cities = 0x200;
// The debug bit of seeing everything and those a network game clears
// (Game::debug_bits).
constexpr uint32_t see_everything = 8, network_cleared = 0xc;
// The unit's byte of an animation it plays [guess], and its byte that the
// founding clears where the screen player sees it [guess: what it is].
constexpr uint32_t unit_byte_38d = 0x38d, unit_byte_400 = 0x400;
// The animation of a founding (Animation::Kind) [guess: its name].
constexpr uint32_t kind_found = 0xc;
// The overlays a new city's tile loses (Tile::overlays): the mine, the
// irrigation, the fortress and the pollution; the features' bit of the
// tiles of a city's area (Tile::Flags' 2) [guess: what it means]; the roads
// it gets: the road, and the railroad with its worker job's tech.
constexpr uint32_t cleared_overlays = 0x5c, area_feature = 0x20000, road = 1, road_and_railroad = 3;
constexpr uint32_t overlays = 0, features = 2;
constexpr int32_t railroad_job = 4;
// The tiles of a city's area (neighbor_offset's first 21), and those whose
// cities a new city's grace reaches (the first 77).
constexpr int32_t area_tiles = 21, flip_tiles = 77;
// An owner that is no player's (they are 0 to 31).
constexpr uint8_t no_player = 0xff;
// The grace of a new city, its cultural level (City::culture_level), its
// production queue's largest count and the size up to which it gets its
// citizen.
constexpr int32_t new_city_grace = 10, new_city_culture_level = 1, queue_most = 9, citizens_most = 0xff;
// The game's flags of the flag games (capture the flag, return it), and of
// those that give a new city of the AI's a defender beyond the second
// difficulty [guess: which modes].
constexpr uint32_t flag_games = 0x24000, defended_games = 0x25c00;
constexpr int32_t defended_difficulty = 2;
// The best_defender arguments of a defensive unit type [guess].
constexpr uint32_t defensive_0 = 0, defensive_1 = 1;
// The replay's kinds of a new city.
constexpr uint32_t replay_city_0 = 0, replay_city = 1;
// The map view's flag of a refresh [guess].
constexpr uint32_t map_view_refresh_bit = 2;
// The variants a new city draws, distinct, of 8, and of them those it
// copies.
constexpr int32_t variant_count = 6, variants_copied = 4, variant_kinds = 8;
// The city names' length.
constexpr uint32_t name_size = 24;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

Player player_of(const Cpu& c, int32_t p) { return civ3::player(c, u32(p)); }
template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
bool human(const Cpu& c, int32_t player) {
	return (civ3::the_game(c).human_players() & bit(of_player<int32_t>(c, civ3::globals::players_id, player))) != 0;
}
Civilization civ_of(const Cpu& c, int32_t race) {
	return Ptr<Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}
uint32_t tile_call(Cpu& c, uint32_t depth, const Tile& t, uint32_t slot, std::initializer_list<uint32_t> args = {}) {
	return civ3::virtual_at(c, depth, t.addr, slot, args);
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
// A coordinate plus an offset, wrapped once around a size, as the grace
// inlines map::wrap_x and wrap_y.
int32_t wrapped(int32_t v, int32_t size, bool wraps) {
	if (!wraps) return v;
	return v < 0 ? plus(v, size) : v >= size ? minus(v, size) : v;
}
// The n-th tile around (x, y), by neighbor_offset's offsets at dx and dy,
// through map::wrap_x and wrap_y.
std::pair<int32_t, int32_t> around(Cpu& c, uint32_t depth, uint32_t dx, uint32_t dy, int32_t n, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
	const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(x, Field<int32_t>(c.mem, dx)));
	const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(y, Field<int32_t>(c.mem, dy)));
	return {nx, ny};
}
// Whether (x, y) is on the main screen, and whether the screen player
// sees all or has explored the tile of a place.
bool on_screen(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_main_screen_tile_on_screen, civ3::globals::main_screen,
	                                            {u32(x), u32(y), 0, 0})) != 0;
}
bool sees_everything(Cpu& c, uint32_t depth) {
	const Game game = civ3::the_game(c);
	if (multiplayer(c, depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
	return (game.debug_bits() & see_everything) == see_everything;
}

// The C runtime's strcat into the game's temporary string, of a guest
// string or of host text.
uint32_t temp_end(const Cpu& c) {
	uint32_t at = civ3::globals::temp_str;
	while (rc::rd8(c.mem, at)) ++at;
	return at;
}
void append(Cpu& c, uint32_t s) {
	uint32_t to = temp_end(c);
	for (uint8_t b = 1; b;) rc::wr8(c.mem, to++, b = rc::rd8(c.mem, s++));
}
void append(Cpu& c, std::string_view s) {
	const uint32_t to = temp_end(c);
	for (uint32_t i = 0; i < s.size(); ++i) rc::wr8(c.mem, to + i, static_cast<uint8_t>(s[i]));
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
}
// lstrcpynA's: at most n - 1 bytes, a byte at a time, and a NUL after them.
void lstrcpyn(Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t i = 0;
	for (; i + 1 < n && rc::rd8(c.mem, from + i); ++i) rc::wr8(c.mem, to + i, rc::rd8(c.mem, from + i));
	rc::wr8(c.mem, to + i, 0);
}
bool same_name(const Cpu& c, uint32_t a, uint32_t b) { return strcasecmp(civ3::ptr(c, a), civ3::ptr(c, b)) == 0; }

// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "player_next_city_name");
	return a / b;
}
int32_t remainder(Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, "player_next_city_name");
	return a % b;
}

void spawn(Cpu& c, uint32_t depth, const Player& p, uint32_t type, int32_t x, int32_t y) {
	civ3::method_at(c, depth, civ3_player_spawn_unit, p.addr, {type, u32(x), u32(y), none, none, 0, 0, none});
}

} // namespace

namespace civ3::units {

City found_city(rc::Cpu& c, Unit u, gaddr<const char> name, int32_t id) {
	constexpr uint32_t depth = 0;
	const uint32_t popup = call_at(c, depth, civ3_get_popup_form);
	const int32_t viewer = screen_player(c);
	if (static_cast<uint8_t>(method_at(c, depth, civ3_game_has_debug_bit, globals::game, {see_everything})) ||
	    direct_at<players::sees_tile>(c, depth, player_of(c, viewer), u.x(), u.y()) ||
	    static_cast<uint8_t>(method_at(c, depth, civ3_unit_owner_on_military_map_of, u.addr, {u32(viewer)}))) {
		method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen, {u32(u.x()), u32(u.y())});
		if (Field<uint8_t>(c.mem, u.addr + unit_byte_38d) && !multiplayer(c, depth)) {
			Field<uint8_t>(c.mem, globals::animating) = 1;
			u.unknown_1dc() = 1;
			method_at(c, depth, civ3_animator_play_unit, globals::animator, {u.addr, kind_found, 0});
			u.unknown_1dc() = 0;
			Field<uint8_t>(c.mem, globals::animating) = 0;
		}
	}
	const auto territory = static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, u.x(), u.y()), Tile::get_territory_slot));
	direct_at<may_declare_war>(c, depth, u, int32_t{territory}, true);
	const City city = direct_at<players::create_city>(c, depth, player_of(c, u.owner()), u.x(), u.y(), u.race(), id,
	                                                  name, true);
	if (!city) {
		if (u.owner() != screen_player(c)) return city;
		const uint32_t network = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
		virtual_at(c, depth, popup, civ3::Popup::text_slot, {globals::script_path, globals::str_toomanycities, none, 0, network, 0});
		method_at(c, depth, civ3_popup_show, popup, {0, 0});
		return city;
	}
	// Where the screen player sees the place or has the unit's owner's
	// military map, the unit's byte at 0x400 is cleared.
	const int32_t now = screen_player(c);
	if (sees_everything(c, depth) || direct_at<players::sees_tile>(c, depth, player_of(c, now), u.x(), u.y()) ||
	    (of_player<uint32_t>(c, globals::players_contact + 4 * u32(u.owner()), now) & Player::military_map))
		Field<uint8_t>(c.mem, u.addr + unit_byte_400) = 0;
	direct_at<despawn>(c, depth, u, 0, true, false, false, false, false, false);
	if (!multiplayer(c, depth)) virtual_at(c, depth, city.addr, City::ai_set_production_slot, {1});
	return city;
}

} // namespace civ3::units

namespace civ3::players {

City create_city(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t race, int32_t id, gaddr<const char> name,
                 bool recompute_borders) {
	constexpr uint32_t depth = 0;
	const IdList cities = the_city_list(c);
	if (plus(minus(cities.last(), cities.free_count()), 1) >= most_cities) return {c.mem, 0};
	const Map map = the_map(c);
	const int32_t index = tile_index(map, x, y);
	const auto here = [&] { return direct_at<map::tile>(c, depth, map, index); };
	if (direct_at<tile::has_city>(c, depth, here())) return {c.mem, 0};
	const auto landmass =
		static_cast<int16_t>(tile_call(c, depth, direct_at<map::tile_at>(c, depth, x, y), Tile::get_landmass_slot));

	// At an id the original inlines the city's constructor: the base's and
	// the vptrs.
	const bool at_id = id >= 0;
	const City city{c.mem, id_list::insert(c, depth, cities, id, [&]() -> uint32_t {
		const uint32_t mem = direct_at<crt::operator_new>(c, depth, city_size).addr;
		if (!mem) return 0;
		if (!at_id) return method_at(c, depth, civ3_city_construct, mem);
		method_at(c, depth, civ3_city_base_construct, mem);
		const City made{c.mem, mem};
		made.io().vtable() = globals::city_vtable;
		made.item_vtable() = globals::city_item_vtable;
		return mem;
	})};
	if (!city) return city;
	// Until its set-up the city is no player's: the corruption of the city
	// that stops working the tile counts its owner's cities in the list,
	// which holds this one, whose owner the original leaves as the heap had
	// it (docs/re/departures.md, "A new city's owner before its set-up").
	city.owner() = no_player;

	// Others' units there leave the game.
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (!u || u.owner() == p.id() || u.x() != x || u.y() != y) continue;
		if (multiplayer(c, depth))
			direct_at<net::despawn>(c, depth, the_mp_object(c), u.id(), p.id(), 0, 0, 0, 1);
		else
			direct_at<units::despawn>(c, depth, u, p.id(), false, false, false, true, false, false);
	}

	// The terrain that a worker's job would clear goes but for a landmark's,
	// and the improvements a city does not keep.
	if (!static_cast<uint8_t>(tile_call(c, depth, here(), Tile::is_landmark_slot)) &&
	    static_cast<int32_t>(tile_call(c, depth, here(), Tile::terrain_rule_70_slot)) != -1) {
		const auto base = static_cast<int32_t>(tile_call(c, depth, here(), Tile::base_terrain_slot));
		direct_at<map::change_tile_terrain>(c, depth, map, base, x, y);
	}
	tile_call(c, depth, here(), Tile::clear_flags_slot, {overlays, cleared_overlays, u32(x), u32(y)});
	const Game game = the_game(c);
	game.city_count() += 1;
	game.per_continent()[u32(int32_t{landmass})] += 1;
	p.city_count() += 1;
	p.cities_on_landmass()[u32(int32_t{landmass})] += 1;

	// The city whose area the tile was in stops working it, and the tile is
	// the new city's.
	const City area = find_city(cities, here().city_area());
	if (area) {
		const uint32_t n = method_at(c, depth, civ3_map_neighbor_index, globals::map,
		                             {u32(int32_t{area.x()}), u32(int32_t{area.y()}), u32(x), u32(y), area_tiles});
		method_at(c, depth, civ3_city_stop_working_tile, area.addr, {n});
	}
	tile_call(c, depth, here(), Tile::set_city_slot, {u32(id)});
	here().city_area() = static_cast<int16_t>(id);
	if (area) virtual_at(c, depth, area.addr, City::assign_citizens_slot, {0});

	direct_at<cities::set_up>(c, depth, city, id, x, y, p.id(), race, name, recompute_borders);
	const int32_t viewer = screen_player(c);
	if ((sees_everything(c, depth) || (direct_at<map::tile_at>(c, depth, city.x(), city.y()).explored() &
	                                   bit(of_player<int32_t>(c, globals::players_id, viewer & 0xff)))) &&
	    on_screen(c, depth, x, y))
		Field<uint8_t>(c.mem, globals::map_redraw) = 1;
	return city;
}

// The original formats its numbers into buffers of its frame and adds them
// from there.
void next_city_name(rc::Cpu& c, Player p, gaddr<char> name, City city) {
	constexpr uint32_t depth = 0;
	const uint32_t temp = globals::temp_str;
	const auto language = [&] { return Field<int32_t>(c.mem, globals::language).get(); };
	const auto label = [&] {
		const uint32_t labels = rc::rd32(c.mem, globals::text_labels);
		return method_at(c, depth, civ3_text_buffer_check_ptr, globals::text_buffer, {rc::rd32(c.mem, labels + civ3::labels::new_city)});
	};
	rc::wr8(c.mem, name.addr, 0);
	int32_t n = p.next_city_name();
	for (bool unique = false; !unique; ++n) {
		rc::wr8(c.mem, temp, 0);
		const int32_t count = civ_of(c, p.race()).city_name_count();
		if (count == 0) {
			append(c, std::to_string(n / 2 + 1));
		} else {
			const int32_t k = remainder(c, n, count), round = quotient(c, n, count);
			const uint32_t listed = civ_of(c, p.race()).city_names().get() + u32(k) * name_size;
			// An odd round's names are new: Neo-Tokyo, else "New" and the
			// name, but for a name that starts with it.
			if (round & 1) {
				rc::wr8(c.mem, temp, 0);
				if (language() == 0 && same_name(c, listed, globals::str_tokyo)) {
					append(c, globals::str_neo);
				} else {
					const uint32_t first = label();
					if (strncasecmp(civ3::ptr(c, first), civ3::ptr(c, listed), std::strlen(civ3::ptr(c, first))) != 0) {
						append(c, label());
						append(c, globals::str_space);
					}
				}
			}
			append(c, listed);
			if (round == 1) {
				if (language() == 0) {
					if (same_name(c, listed, globals::str_istanbul)) {
						rc::wr8(c.mem, temp, 0);
						append(c, globals::str_not_constantinople);
					} else if (same_name(c, listed, globals::str_tenochtitlan)) {
						rc::wr8(c.mem, temp, 0);
						append(c, globals::str_mingapulco);
					}
				}
			} else if (round > 1) {
				append(c, globals::str_space);
				append(c, std::to_string(round / 2 + 1));
			}
		}
		lstrcpyn(c, name.addr, temp, name_size);
		// An empty name is taken by any other city.
		unique = true;
		const IdList cities = the_city_list(c);
		for (int32_t i = 0; unique && i <= cities.last(); ++i) {
			const City other = find_city(cities, i);
			if (!other || other == city) continue;
			if (!rc::rd8(c.mem, name.addr) || same_name(c, other.name().addr, name.addr)) unique = false;
		}
	}
	p.next_city_name() = remainder(c, n, civ_of(c, p.race()).city_name_count());
}

} // namespace civ3::players

namespace civ3::cities {

// neighbor_offset's offsets are in the name's argument slot and in the slot
// of the original's push ecx, for both rings of tiles (the original's second
// ring has them in other argument slots, which nothing reads after it); the
// new citizen's index, and before it the timers'
// zero, in the argument slot of recompute_borders.
void set_up(rc::Cpu& c, City city, int32_t id, int32_t x, int32_t y, int32_t owner, int32_t race,
            gaddr<const char> name, bool recompute_borders) {
	constexpr uint32_t depth = 4;
	const uint32_t dx = c.esp + 0x18, dy = c.esp - 4, local = c.esp + 0x1c;
	city.id() = id;
	city.y() = static_cast<int16_t>(y);
	city.rally_x() = -1;
	city.rally_y() = -1;
	city.x() = static_cast<int16_t>(x);
	city.owner() = static_cast<uint8_t>(owner);
	rc::wr8(c.mem, city.name().addr, 0);
	if (name.addr && rc::rd8(c.mem, name.addr))
		lstrcpyn(c, city.name().addr, name.addr, name_size);
	else
		direct_at<players::next_city_name>(c, depth, player_of(c, owner), gaddr<char>(city.name().addr), city);

	city.resources() = 0;
	renew_citizens(c, depth, city);
	city.culture_income() = 0;
	for (uint32_t k = 0; k < 32; ++k) city.culture()[k] = 0;
	city.propaganda_unhappy() = 0;
	city.rush_unhappy_turns() = 0;
	city.status() = 0;
	direct_at<set_default_governor>(c, depth, city);
	city.upkeep() = 0;
	city.food() = 0;
	city.shields() = 0;
	city.pollution() = 0;
	city.animation_id() = 0;
	city.order().type() = City::nothing;
	city.queue_count() = static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {0, 0, queue_most}));
	for (uint32_t k = 0; k < queue_most; ++k) city.queue()[k].type() = City::nothing;
	direct_at<date::set_turn>(c, depth, city.founded(), the_game(c).turn());
	direct_at<set_flip_grace>(c, depth, city, new_city_grace);
	city.culture_level() = new_city_culture_level;
	city.diseased() = 0;
	city.disease_kind() = 0;
	city.draft_count() = 0;
	city.draft_unhappy_turns() = 0;
	// Not set by the original, which leaves the heap's bytes until the
	// first upkeep (docs/re/departures.md, "A new city's teleports").
	city.teleports() = 0;
	method_at(c, depth, civ3_city_reset_specialists, city.addr, {u32(city.population().specialists()), none});
	for (uint32_t k = 0; k < 32; ++k) city.improvements().bits()[k] = 0;
	for (uint32_t k = 0; k < 32; ++k) city.improvements_too().bits()[k] = 0;
	for (uint32_t k = 0; k < 12; ++k) city.yields()[k] = 0;
	for (uint32_t k = 0; k < 9; ++k) city.hud_icons()[k] = -1;
	city.hud_drawn() = 0;
	const Map map = the_map(c);
	for (int32_t k = 0; k < area_tiles; ++k) {
		const auto [nx, ny] = around(c, depth, dx, dy, k, city.x(), city.y());
		if (!direct_at<map::in_bounds>(c, depth, map, nx, ny)) continue;
		tile_call(c, depth, tile_there(c, depth, nx, ny), Tile::set_flags_slot, {features, area_feature, none, none});
	}

	// A player's first city is its capital, with the first building that is
	// the centre of an empire, and in a flag game a flag unit owed.
	const Player p = player_of(c, owner);
	if (of_player<int32_t>(c, globals::players_city_count, owner) == 1) {
		method_at(c, depth, civ3_player_set_capital, p.addr, {city.addr});
		const auto buildings = Ptr<Building>(c.mem, globals::scenario_buildings);
		for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
			if (!(buildings[u32(b)].flags() & Building::center_of_empire)) continue;
			direct_at<add_or_remove_improvement>(c, depth, city, b, 1u, 0u);
			break;
		}
		if ((the_game(c).flags() & flag_games) && of_player<int32_t>(c, globals::players_victory_points + 4, owner) != 0)
			spawn(c, depth, p, Field<uint32_t>(c.mem, globals::scenario_flag_unit), x, y);
	}
	if (recompute_borders) direct_at<territory::recompute_borders>(c, depth, map);
	method_at(c, depth, civ3_map_view_refresh, globals::map_view, {u32(x), u32(y), u32(city.culture_level())});
	method_at(c, depth, civ3_replay_add, globals::replay,
	          {map.unknown_210() ? replay_city_0 : replay_city, u32(owner), u32(x), u32(y), city.name().addr, 0});

	// Its tile's roads, with the railroad where the owner knows its tech.
	if (method_at(c, depth, civ3_tile_road_bonus, tile_there(c, depth, x, y).addr)) {
		const int32_t own = city.owner();
		const auto jobs = Ptr<WorkerJob>(c.mem, globals::scenario_worker_jobs);
		const bool railroad = direct_at<players::has_tech>(c, depth, player_of(c, own), jobs[railroad_job].required_tech());
		tile_call(c, depth, tile_there(c, depth, x, y), Tile::set_flags_slot,
		          {overlays, railroad ? road_and_railroad : road, u32(x), u32(y)});
	}
	method_at(c, depth, civ3_trade_net_add_city, globals::trade_net, {city.addr});

	// The timers, one per improvement, 0: the vector grown by inserts of the
	// local's 0 at its end, or cut by an erase.
	city.extra_shields() = 0;
	city.timer_count() = Field<int32_t>(c.mem, globals::scenario_building_count);
	const auto count = Field<uint32_t>(c.mem, globals::scenario_building_count).get();
	Field<int32_t>(c.mem, local) = 0;
	const auto size = [&] {
		const uint32_t first = city.timers().get();
		return first ? (city.timers_last().get() - first) >> 2 : 0u;
	};
	// The vector is its allocator byte and the three pointers after it.
	const uint32_t timers = city.timers_allocator().addr;
	if (size() < count)
		method_at(c, depth, civ3_int_vector_insert, timers, {city.timers_last().get(), count - size(), local});
	else if (count < method_at(c, depth, civ3_int_vector_size, timers))
		method_at(c, depth, civ3_int_vector_erase, timers, {city.timers().get() + count * 4, city.timers_last().get()});
	for (int32_t k = 0; k < Field<int32_t>(c.mem, globals::scenario_building_count); ++k) city.timers()[u32(k)] = 0;

	// The yields of its tile and of those of its area that are its.
	for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
	method_at(c, depth, civ3_city_add_or_remove_tile_yield, city.addr, {0, 1});
	for (int32_t k = 1; k < area_tiles; ++k) {
		const auto [nx, ny] = around(c, depth, dx, dy, k, city.x(), city.y());
		if (!direct_at<map::in_bounds>(c, depth, map, nx, ny)) continue;
		if (direct_at<map::tile_at>(c, depth, nx, ny).city_area() == city.id())
			method_at(c, depth, civ3_city_add_or_remove_tile_yield, city.addr, {u32(k), 1});
	}
	method_at(c, depth, civ3_city_recompute_food_and_yields, city.addr);

	// Its citizen.
	if (city.population().size() < citizens_most) {
		const uint32_t z = method_at(c, depth, civ3_citizen_list_add, city.citizens().addr, {local});
		if (z) {
			const int32_t nationality = race == -1 ? of_player<int32_t>(c, globals::players_race, city.owner()).get() : race;
			method_at(c, depth, civ3_citizen_init, z, {rc::rd32(c.mem, local), u32(city.id()), u32(nationality)});
			const int32_t more = plus(city.population().size(), 1);
			city.population().size() = more >= INT32_MAX ? INT32_MAX : more;
			direct_at<recompute_yields_and_happiness>(c, depth, city);
			virtual_at(c, depth, city.addr, City::assign_citizens_slot, {0});
		}
	}

	// An AI's first city gets the units of its difficulty, and in the games
	// that give them, a city of the AI's a defender above the second.
	const Game game = the_game(c);
	const auto difficulty = [&] {
		return Ptr<Difficulty>(c.mem, globals::scenario_difficulties)[u32(game.difficulty())];
	};
	const auto defender = [&] { return virtual_at(c, depth, city.addr, City::best_defender_slot, {defensive_0, defensive_1}); };
	if (of_player<int32_t>(c, globals::players_city_count, owner) == 1 && !human(c, owner)) {
		for (int32_t i = 0; i < difficulty().ai_defensive_start_units(); ++i) spawn(c, depth, p, defender(), x, y);
		for (int32_t i = 0; i < difficulty().ai_offensive_start_units(); ++i)
			spawn(c, depth, p, virtual_at(c, depth, city.addr, City::best_attacker_slot), x, y);
		for (int32_t i = 0; i < difficulty().extra_start_unit_1(); ++i)
			spawn(c, depth, p, Field<uint32_t>(c.mem, globals::scenario_start_unit_1), x, y);
		for (int32_t i = 0; i < difficulty().extra_start_unit_2(); ++i)
			spawn(c, depth, p, Field<uint32_t>(c.mem, globals::scenario_start_unit_2), x, y);
	}
	if (!human(c, owner) && (game.flags() & defended_games) && game.difficulty() > defended_difficulty)
		spawn(c, depth, p, defender(), x, y);
	virtual_at(c, depth, city.addr, City::ai_set_production_slot, {1});
	virtual_at(c, depth, city.addr, City::assign_citizens_slot, {1});

	// The colony, airbase, radar tower or outpost that was there goes.
	if (direct_at<tile::has_colony>(c, depth, tile_there(c, depth, x, y))) {
		const auto at = static_cast<int16_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::get_building_slot));
		const MapBuilding colony{c.mem, IdList(c, globals::colony_list).object(at)};
		if (colony) direct_at<buildings::remove_colony>(c, depth, colony, true);
	}
	if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::has_airfield_slot, {0}))) {
		const auto at = static_cast<int16_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::get_building_slot));
		const MapBuilding airbase{c.mem, IdList(c, globals::airbase_list).object(at)};
		if (airbase) direct_at<buildings::remove_airbase>(c, depth, airbase, true);
	}
	if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::has_radar_slot, {0})))
		direct_at<map::remove_radar_tower>(c, depth, map, x, y);
	if (static_cast<uint8_t>(tile_call(c, depth, tile_there(c, depth, x, y), Tile::has_outpost, {0})))
		direct_at<map::remove_outpost>(c, depth, map, x, y);
	Field<uint32_t>(c.mem, globals::map_view_flags) |= map_view_refresh_bit;

	// Its variants, distinct draws of the C runtime's rand.
	for (int32_t k = 0; k < variant_count; ++k) {
		city.variants()[u32(k)] = -1;
		if (k < variants_copied) city.variants_too()[u32(k)] = -1;
	}
	for (int32_t drawn = 0; drawn < variant_count;) {
		const int32_t v = (static_cast<int32_t>(call_at(c, depth, civ3_rand)) % variant_kinds) & 0xffff;
		bool seen = false;
		for (int32_t k = 0; k < drawn; ++k)
			if (city.variants()[u32(k)] == v) seen = true;
		if (seen) continue;
		city.variants()[u32(drawn)] = v;
		if (drawn < variants_copied) city.variants_too()[u32(drawn)] = v;
		++drawn;
	}
}

// dx is in the argument's slot and dy in that of the original's push ecx;
// the original inlines the wraps.
void set_flip_grace(rc::Cpu& c, City city, int32_t turns) {
	constexpr uint32_t depth = 4;
	const uint32_t dx = c.esp + 4, dy = c.esp - 4;
	city.flip_grace() = turns;
	for (int32_t k = 1; k < flip_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
		const Map map = the_map(c);
		const int32_t x = wrapped(plus(city.x(), Field<int32_t>(c.mem, dx)), map.width(), map.wrap_flags() & Map::wraps_x);
		const int32_t y = wrapped(plus(city.y(), Field<int32_t>(c.mem, dy)), map.height(), map.wrap_flags() & Map::wraps_y);
		if (!on_map(map, x, y)) continue;
		const City other = direct_at<map::city_at>(c, depth, x, y);
		if (!other || other.owner() == city.owner()) continue;
		if (turns > other.flip_grace()) other.flip_grace() = turns;
	}
}

void set_default_governor(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 0;
	const int32_t owner = city.owner();
	if (human(c, owner) && !multiplayer(c, depth)) {
		if (the_game(c).preferences() & Game::capital_governor) {
			const City capital = find_city(the_city_list(c), of_player<int32_t>(c, globals::players_capital, owner));
			if (capital) {
				city.governor() = capital.governor();
				city.build_never() = capital.build_never();
				city.build_often() = capital.build_often();
				return;
			}
		}
		const NewGame setup = the_new_game(c);
		city.governor() = setup.governor();
		city.build_never() = setup.governor_never();
		city.build_often() = setup.governor_often();
		return;
	}
	const auto race = [&] { return of_player<int32_t>(c, globals::players_race, owner).get(); };
	city.governor() = civ_of(c, race()).governor_settings();
	city.build_never() = civ_of(c, race()).build_never();
	city.build_often() = civ_of(c, race()).build_often();
}

} // namespace civ3::cities

CIV3_ADAPTER(unit_found_city, civ3::units::found_city);
CIV3_ADAPTER(player_create_city, civ3::players::create_city);
CIV3_ADAPTER(player_next_city_name, civ3::players::next_city_name);
CIV3_ADAPTER(city_set_up, civ3::cities::set_up);
CIV3_ADAPTER(city_set_flip_grace, civ3::cities::set_flip_grace);
CIV3_ADAPTER(city_set_default_governor, civ3::cities::set_default_governor);
