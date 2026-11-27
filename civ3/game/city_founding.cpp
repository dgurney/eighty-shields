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

#include "civ3/game/int_vector.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/replay.h"
#include "civ3/net/screen_views.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/files.h"
#include "civ3/game/native/city.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/game/trade_net.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_istanbul, "Istanbul");
CIV3_STRING(str_mingapulco, "Mingapulco");
CIV3_STRING(str_neo, "Neo-");
CIV3_STRING(str_not_constantinople, "Not Constantinople");
CIV3_STRING(str_tenochtitlan, "Tenochtitlan");
CIV3_STRING(str_tokyo, "Tokyo");
CIV3_STRING(str_toomanycities, "TOOMANYCITIES");

} // namespace source_literals
} // namespace
#ifdef _WIN32
// The UCRT's names for them; they fold ASCII only in the C locale.
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif

namespace {

using civ3::City;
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
constexpr uint32_t city_size = sizeof(City::Layout);
// The cities a game holds at most (C3X's ADDR_CITY_LIM_CMP_IN_CREATE_CITY).
constexpr int32_t most_cities = 0x200;
// The debug bit of seeing everything and those a network game clears
// (Game::debug_bits).
constexpr uint32_t see_everything = 8, network_cleared = 0xc;
// The unit's byte of an animation it plays [guess], and its byte that the
// founding clears where the screen player sees it [guess: what it is].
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
int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
bool human(const Cpu& c, int32_t player) {
	return (civ3::the_game(c).human_players() & bit(civ3::player(c, player).id())) != 0;
}
Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)];
}

// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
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
std::pair<int32_t, int32_t> around(Cpu& c, uint32_t depth, civ3::Local<int32_t> dx, civ3::Local<int32_t> dy, int32_t n, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	civ3::direct_at<civ3::map::neighbor_offset>(c, depth, n, dx.ptr(), dy.ptr());
	const int32_t nx = civ3::direct_at<civ3::map::wrap_x>(c, depth, map, plus(x, dx));
	const int32_t ny = civ3::direct_at<civ3::map::wrap_y>(c, depth, map, plus(y, dy));
	return {nx, ny};
}
// Whether (x, y) is on the main screen, and whether the screen player
// sees all or has explored the tile of a place.
bool on_screen(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	return civ3::direct_at<civ3::ui::main_screen_tile_on_screen>(c, depth,
		civ3::the_main_screen(c), x, y, 0, 0) != 0;
}
bool sees_everything(Cpu& c, uint32_t depth) {
	const Game game = civ3::the_game(c);
	if (multiplayer(c, depth)) game.debug_bits() = game.debug_bits() & ~network_cleared;
	return (game.debug_bits() & see_everything) == see_everything;
}

// The C runtime's strcat into the game's temporary string, of a guest
// string or of host text.
gaddr<char> temp_end(const Cpu& c) {
	gaddr<char> at = civ3::temp_str(c).ptr();
	while (civ3::Bytes(c, at).at<uint8_t>(0).get()) at += 1;
	return at;
}
void append(Cpu& c, gaddr<const char> s) {
	gaddr<char> to = temp_end(c);
	for (uint8_t b = 1; b; to += 1, s += 1) civ3::Bytes(c, to).at<uint8_t>(0).set(b = civ3::Bytes(c, s).at<uint8_t>(0).get());
}
void append(Cpu& c, std::string_view s) {
	const gaddr<char> to = temp_end(c);
	for (uint32_t i = 0; i < s.size(); ++i) (civ3::Bytes(c, to) + i).at<uint8_t>(0).set(static_cast<uint8_t>(s[i]));
	(civ3::Bytes(c, to) + static_cast<uint32_t>(s.size())).at<uint8_t>(0).set(0);
}
// lstrcpynA's: at most n - 1 bytes, a byte at a time, and a NUL after them.
void lstrcpyn(Cpu& c, gaddr<char> to, gaddr<const char> from, uint32_t n) {
	const civ3::Bytes dst(c, to), src(c, from);
	uint32_t i = 0;
	for (; i + 1 < n && (src + i).at<uint8_t>(0).get(); ++i) (dst + i).at<uint8_t>(0).set((src + i).at<uint8_t>(0).get());
	(dst + i).at<uint8_t>(0).set(0);
}
bool same_name(const Cpu& c, gaddr<char> a, gaddr<const char> b) { return strcasecmp(civ3::Bytes(c, a).str().data(), civ3::Bytes(c, b).str().data()) == 0; }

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
	civ3::direct_at<civ3::players::spawn_unit>(c, depth, p, static_cast<int32_t>(type), x, y,
		static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
}

} // namespace

namespace civ3::units {

City found_city(rc::Cpu& c, Unit u, gaddr<const char> name, int32_t id) {
	constexpr uint32_t depth = 0;
	const Popup popup(c, civ3::direct_at<civ3::ui::get_popup_form>(c, depth));
	const int32_t viewer = screen_player(c);
	if (civ3::direct_at<civ3::game::has_debug_bit>(c, depth, civ3::the_game(c),
		see_everything) ||
	    direct_at<players::sees_tile>(c, depth, player_of(c, viewer), u.x(), u.y()) ||
	    static_cast<uint8_t>(civ3::direct_at<civ3::units::owner_on_military_map_of>(c, depth, u,
			viewer))) {
		civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth, civ3::the_main_screen(c), u.x(),
			u.y());
		if (u.animation().holds_art() && !multiplayer(c, depth)) {
			civ3::the_animator(c).animating() = 1;
			u.unknown_1dc() = 1;
			civ3::direct_at<civ3::ui::animator_play_unit>(c, depth, civ3::the_animator(c),
				u, static_cast<int32_t>(kind_found), 0);
			u.unknown_1dc() = 0;
			civ3::the_animator(c).animating() = 0;
		}
	}
	const auto territory = static_cast<uint8_t>(tile_there(c, depth, u.x(), u.y()).get_territory_at(c, depth));
	direct_at<may_declare_war>(c, depth, u, int32_t{territory}, true);
	const City city = direct_at<players::create_city>(c, depth, player_of(c, u.owner()), u.x(), u.y(), u.race(), id,
	                                                  name, true);
	if (!city) {
		if (u.owner() != screen_player(c)) return city;
		const uint32_t network = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
		popup.set_script_text_at(c, depth, civ3::script_path(c).ptr().as<const char>(), ::source_literals::str_toomanycities.ptr(), -1, 0, network, 0);
		civ3::direct_at<civ3::ui::popup_show>(c, depth, popup, 0, 0);
		return city;
	}
	// Where the screen player sees the place or has the unit's owner's
	// military map, the unit's byte at 0x400 is cleared.
	const int32_t now = screen_player(c);
	if (sees_everything(c, depth) || direct_at<players::sees_tile>(c, depth, player_of(c, now), u.x(), u.y()) ||
	    (civ3::player(c, now).contact()[u32(u.owner())] & Player::military_map))
		u.animation().unknown_184() = 0;
	direct_at<despawn>(c, depth, u, 0, true, false, false, false, false, false);
	if (!multiplayer(c, depth)) city.ai_set_production_at(c, depth, 1);
	return city;
}

} // namespace civ3::units

namespace civ3::players {

City create_city(rc::Cpu& c, Player p, int32_t x, int32_t y, int32_t race, int32_t id, gaddr<const char> name,
                 bool recompute_borders) {
	constexpr uint32_t depth = 0;
	const IdList cities = the_city_list(c);
	if (plus(minus(cities.last(), cities.free_count()), 1) >= most_cities) return {c, 0};
	const Map map = the_map(c);
	const int32_t index = tile_index(map, x, y);
	const auto here = [&] { return direct_at<map::tile>(c, depth, map, index); };
	if (direct_at<tile::has_city>(c, depth, here())) return {c, 0};
	const auto landmass =
		static_cast<int16_t>(direct_at<map::tile_at>(c, depth, x, y).get_landmass_at(c, depth));

	// At an id the original inlines the city's constructor: the base's and
	// the vptrs.
	const bool at_id = id >= 0;
	const City city(c, id_list::insert(c, depth, cities, id, [&]() -> gaddr<void> {
		const City mem(c, direct_at<crt::operator_new>(c, depth, city_size).as<City>());
		if (!mem) return nullptr;
		if (!at_id) return civ3::direct_at<civ3::game::city_construct>(c, depth, mem).ptr();
		civ3::direct_at<civ3::game::city_base_construct>(c, depth, mem);
		const City made = mem;
		made.io().vtable() = CIV3_VTABLE(city_vtable);
		made.item_vtable() = CIV3_VTABLE(city_item_vtable);
		return mem.ptr();
	}).as<City>());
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
	if (!static_cast<uint8_t>(here().is_landmark_at(c, depth)) &&
	    static_cast<int32_t>(here().terrain_rule_70_at(c, depth)) != -1) {
		const auto base = static_cast<int32_t>(here().base_terrain_at(c, depth));
		direct_at<map::change_tile_terrain>(c, depth, map, base, x, y);
	}
	here().clear_flags_at(c, depth, overlays, cleared_overlays, u32(x), u32(y));
	const Game game = the_game(c);
	game.city_count() += 1;
	game.per_continent()[u32(int32_t{landmass})] += 1;
	p.city_count() += 1;
	p.cities_on_landmass()[u32(int32_t{landmass})] += 1;

	// The city whose area the tile was in stops working it, and the tile is
	// the new city's.
	const City area = find_city(cities, here().city_area());
	if (area) {
		const uint32_t n = static_cast<uint32_t>(civ3::direct_at<civ3::map::neighbor_index>(c, depth, civ3::the_map(c),
			int32_t{area.x()}, int32_t{area.y()}, x, y, static_cast<int32_t>(area_tiles)));
		civ3::direct_at<civ3::cities::stop_working_tile>(c, depth, area,
			static_cast<int32_t>(n));
	}
	here().set_city_at(c, depth, u32(id));
	here().city_area() = static_cast<int16_t>(id);
	if (area) area.assign_citizens_at(c, depth, 0);

	direct_at<cities::set_up>(c, depth, city, id, x, y, p.id(), race, name, recompute_borders);
	const int32_t viewer = screen_player(c);
	if ((sees_everything(c, depth) || (direct_at<map::tile_at>(c, depth, city.x(), city.y()).explored() &
	                                   bit(civ3::player(c, viewer & 0xff).id()))) &&
	    on_screen(c, depth, x, y))
		civ3::the_animator(c).map_redraw() = 1;
	return city;
}

// The original formats its numbers into buffers of its frame and adds them
// from there.
void next_city_name(rc::Cpu& c, Player p, gaddr<char> name, City city) {
	constexpr uint32_t depth = 0;
	const gaddr<char> temp = civ3::temp_str(c).ptr();
	const auto language = [&] { return civ3::snippet_state::language(c).get(); };
	const auto label = [&] {
		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c), civ3::text_labels(c)[civ3::labels::new_city / 4].get());
	};
	civ3::Bytes(c, name).at<uint8_t>(0).set(0);
	int32_t n = p.next_city_name();
	for (bool unique = false; !unique; ++n) {
		civ3::temp_str(c).bytes()[0] = 0;
		const int32_t count = civ_of(c, p.race()).city_name_count();
		if (count == 0) {
			append(c, std::to_string(n / 2 + 1));
		} else {
			const int32_t k = remainder(c, n, count), round = quotient(c, n, count);
			const gaddr<char> listed = civ_of(c, p.race()).city_names()[u32(k)].text().ptr();
			// An odd round's names are new: Neo-Tokyo, else "New" and the
			// name, but for a name that starts with it.
			if (round & 1) {
				civ3::temp_str(c).bytes()[0] = 0;
				if (language() == 0 && same_name(c, listed, ::source_literals::str_tokyo.ptr())) {
					append(c, ::source_literals::str_neo.ptr());
				} else {
					const gaddr<char> first = label();
					if (strncasecmp(civ3::Bytes(c, first).str().data(), civ3::Bytes(c, listed).str().data(), civ3::Bytes(c, first).str().size()) != 0) {
						append(c, label());
						append(c, ::civ3::source_literals::str_space.ptr());
					}
				}
			}
			append(c, listed);
			if (round == 1) {
				if (language() == 0) {
					if (same_name(c, listed, ::source_literals::str_istanbul.ptr())) {
						civ3::temp_str(c).bytes()[0] = 0;
						append(c, ::source_literals::str_not_constantinople.ptr());
					} else if (same_name(c, listed, ::source_literals::str_tenochtitlan.ptr())) {
						civ3::temp_str(c).bytes()[0] = 0;
						append(c, ::source_literals::str_mingapulco.ptr());
					}
				}
			} else if (round > 1) {
				append(c, ::civ3::source_literals::str_space.ptr());
				append(c, std::to_string(round / 2 + 1));
			}
		}
		lstrcpyn(c, name, temp, name_size);
		// An empty name is taken by any other city.
		unique = true;
		const IdList cities = the_city_list(c);
		for (int32_t i = 0; unique && i <= cities.last(); ++i) {
			const City other = find_city(cities, i);
			if (!other || other == city) continue;
			if (!civ3::Bytes(c, name).at<uint8_t>(0).get() || same_name(c, other.name().ptr(), name)) unique = false;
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
	civ3::storage_t<int32_t> dx_storage = static_cast<int32_t>(race);
	civ3::storage_t<int32_t> local_storage{};
	constexpr uint32_t depth = 4;

	civ3::storage_t<int32_t> dy_storage{};
	const auto dx = civ3::local_view<int32_t>(dx_storage), dy = civ3::local_view<int32_t>(dy_storage);
	const auto local = civ3::local_view<int32_t>(local_storage);
	city.id() = id;
	city.y() = static_cast<int16_t>(y);
	city.rally_x() = -1;
	city.rally_y() = -1;
	city.x() = static_cast<int16_t>(x);
	city.owner() = static_cast<uint8_t>(owner);
	city.name().bytes()[0] = 0;
	if (name && civ3::Bytes(c, name).at<uint8_t>(0).get())
		lstrcpyn(c, city.name().ptr(), name, name_size);
	else
		direct_at<players::next_city_name>(c, depth, player_of(c, owner), city.name().ptr().as<char>(), city);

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
	// The original leaves the order's id (City+0x4c) unset until
	// ai_set_production calls set_production(0, -1, 0): stale heap bytes
	// of -1 make set_production return early. Use -2 ("no order yet") so
	// nothing reads unset heap bytes and the first set_production runs
	// (docs/re/departures.md, "A new city's order").
	city.order().type() = City::nothing;
	city.order().id() = -2;
	city.queue_count() = civ3::direct_at<civ3::clamp_int>(c, depth, 0, 0,
		static_cast<int32_t>(queue_most));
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
	civ3::direct_at<civ3::cities::reset_specialists>(c, depth, city,
		city.population().specialists(), static_cast<int32_t>(none));
	for (uint32_t k = 0; k < 32; ++k) city.improvements().bits()[k] = 0;
	for (uint32_t k = 0; k < 32; ++k) city.improvements_too().bits()[k] = 0;
	for (uint32_t k = 0; k < 12; ++k) city.yields()[k] = 0;
	// add_or_remove_improvement below calls recompute_production before tile
	// yields are tallied (docs/re/heap.md, "What the game reads").
	for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
	for (uint32_t k = 0; k < 9; ++k) city.hud_icons()[k] = -1;
	city.hud_drawn() = 0;
	const Map map = the_map(c);
	for (int32_t k = 0; k < area_tiles; ++k) {
		const auto [nx, ny] = around(c, depth, dx, dy, k, city.x(), city.y());
		if (!direct_at<map::in_bounds>(c, depth, map, nx, ny)) continue;
		tile_there(c, depth, nx, ny).set_flags_at(c, depth, features, area_feature, none, none);
	}

	// A player's first city is its capital, with the first building that is
	// the centre of an empire, and in a flag game a flag unit owed.
	const Player p = player_of(c, owner);
	if (civ3::player(c, owner).city_count() == 1) {
		civ3::direct_at<civ3::players::set_capital>(c, depth, p, city);
		const auto buildings = civ3::the_scenario(c).buildings();
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
			if (!(buildings[u32(b)].flags() & Building::center_of_empire)) continue;
			direct_at<add_or_remove_improvement>(c, depth, city, b, 1u, 0u);
			break;
		}
		if ((the_game(c).flags() & flag_games) && civ3::player(c, owner).victory_points()[1] != 0)
			spawn(c, depth, p, civ3::the_scenario(c).rules().flag_unit(), x, y);
	}
	if (recompute_borders) direct_at<territory::recompute_borders>(c, depth, map);
	civ3::direct_at<civ3::ui::map_view_refresh>(c, depth, civ3::net::screens::map_view(c), x, y,
		city.culture_level());
	// The pushes at 0x004ae618–0x004ae61a use the full incoming coordinates and player ID.
	direct_at<replay::add>(c, depth, the_replay(c), map.unknown_210() ? replay_city_0 : replay_city, owner,
	                      x, y, city.name().ptr(), 0);

	// Its tile's roads, with the railroad where the owner knows its tech.
	if (static_cast<uint32_t>(civ3::direct_at<civ3::tile::road_bonus>(c, depth, tile_there(c, depth, x, y)))) {
		const int32_t own = city.owner();
		const auto jobs = civ3::the_scenario(c).worker_jobs();
		const bool railroad = direct_at<players::has_tech>(c, depth, player_of(c, own), jobs[railroad_job].required_tech());
		tile_there(c, depth, x, y).set_flags_at(c, depth, overlays, railroad ? road_and_railroad : road, u32(x), u32(y));
	}
	civ3::direct_at<civ3::trade_net::add_city>(c, depth, civ3::the_trade_net(c),
		city);

	// The timers, one per improvement, 0: the vector grown by inserts of the
	// local's 0 at its end, or cut by an erase.
	city.extra_shields() = 0;
	city.timer_count() = civ3::the_scenario(c).building_count();
	const uint32_t count = static_cast<uint32_t>(civ3::the_scenario(c).building_count().get());
	local.set(0);
	const auto size = [&] {
		const gaddr<int32_t> first = city.timers().get();
		return first ? static_cast<uint32_t>(city.timers_last().get().as<uint8_t>() - first.as<uint8_t>()) >> 2 : 0u;
	};
	// The vector is its allocator byte and the three pointers after it.
	const biq::IntVector timers = city.timer_vector();
	if (size() < count)
		direct_at<int_vector::insert>(c, depth, timers, city.timers_last().get(), count - size(), local.ptr());
	else if (count < direct_at<int_vector::size>(c, depth, timers))
		direct_at<int_vector::erase>(c, depth, timers, city.timers()[count].ptr(), city.timers_last().get());
	for (int32_t k = 0; k < civ3::the_scenario(c).building_count(); ++k) city.timers()[u32(k)] = 0;

	// The yields of its tile and of those of its area that are its.
	for (uint32_t k = 0; k < 3; ++k) city.tile_yields()[k] = 0;
	civ3::direct_at<civ3::cities::add_or_remove_tile_yield>(c, depth, city, 0, true);
	for (int32_t k = 1; k < area_tiles; ++k) {
		const auto [nx, ny] = around(c, depth, dx, dy, k, city.x(), city.y());
		if (!direct_at<map::in_bounds>(c, depth, map, nx, ny)) continue;
		if (direct_at<map::tile_at>(c, depth, nx, ny).city_area() == city.id())
			civ3::direct_at<civ3::cities::add_or_remove_tile_yield>(c, depth, city, k, true);
	}
	civ3::direct_at<civ3::cities::recompute_food_and_yields>(c, depth, city);

	// Its citizen.
	if (city.population().size() < citizens_most) {
		const Citizen z = civ3::direct_at<civ3::citizens::add_to>(c, depth, city.citizens(),
			local.ptr());
		if (z) {
			const int32_t nationality = race == -1 ? civ3::player(c, city.owner()).race().get() : race;
			civ3::direct_at<civ3::citizens::init>(c, depth, z,
				local.get(), city.id(), nationality);
			const int32_t more = plus(city.population().size(), 1);
			city.population().size() = more >= INT32_MAX ? INT32_MAX : more;
			direct_at<recompute_yields_and_happiness>(c, depth, city);
			city.assign_citizens_at(c, depth, 0);
		}
	}

	// An AI's first city gets the units of its difficulty, and in the games
	// that give them, a city of the AI's a defender above the second.
	const Game game = the_game(c);
	const auto difficulty = [&] {
		return civ3::the_scenario(c).difficulties()[u32(game.difficulty())];
	};
	const auto defender = [&] { return static_cast<uint32_t>(city.best_defender_at(c, depth, defensive_0, defensive_1)); };
	if (civ3::player(c, owner).city_count() == 1 && !human(c, owner)) {
		for (int32_t i = 0; i < difficulty().ai_defensive_start_units(); ++i) spawn(c, depth, p, defender(), x, y);
		for (int32_t i = 0; i < difficulty().ai_offensive_start_units(); ++i)
			spawn(c, depth, p, static_cast<uint32_t>(city.best_attacker_at(c, depth)), x, y);
		for (int32_t i = 0; i < difficulty().extra_start_unit_1(); ++i)
			spawn(c, depth, p, civ3::the_scenario(c).rules().start_unit_1(), x, y);
		for (int32_t i = 0; i < difficulty().extra_start_unit_2(); ++i)
			spawn(c, depth, p, civ3::the_scenario(c).rules().start_unit_2(), x, y);
	}
	if (!human(c, owner) && (game.flags() & defended_games) && game.difficulty() > defended_difficulty)
		spawn(c, depth, p, defender(), x, y);
	city.ai_set_production_at(c, depth, 1);
	city.assign_citizens_at(c, depth, 1);

	// The colony, airbase, radar tower or outpost that was there goes.
	if (direct_at<tile::has_colony>(c, depth, tile_there(c, depth, x, y))) {
		const auto at = static_cast<int16_t>(tile_there(c, depth, x, y).get_building_at(c, depth));
		const MapBuilding colony{c, colonies(c).object(at).as<MapBuilding>()};
		if (colony) direct_at<buildings::remove_colony>(c, depth, colony, true);
	}
	if (static_cast<uint8_t>(tile_there(c, depth, x, y).has_airfield_at(c, depth, 0))) {
		const auto at = static_cast<int16_t>(tile_there(c, depth, x, y).get_building_at(c, depth));
		const MapBuilding airbase{c, airbases(c).object(at).as<MapBuilding>()};
		if (airbase) direct_at<buildings::remove_airbase>(c, depth, airbase, true);
	}
	if (static_cast<uint8_t>(tile_there(c, depth, x, y).has_radar_at(c, depth, 0)))
		direct_at<map::remove_radar_tower>(c, depth, map, x, y);
	if (static_cast<uint8_t>(tile_there(c, depth, x, y).has_outpost_at(c, depth, 0)))
		direct_at<map::remove_outpost>(c, depth, map, x, y);
	the_main_screen(c).map_view_flags() |= map_view_refresh_bit;

	// Its variants, distinct draws of the C runtime's rand.
	for (int32_t k = 0; k < variant_count; ++k) {
		city.variants()[u32(k)] = -1;
		if (k < variants_copied) city.variants_too()[u32(k)] = -1;
	}
	for (int32_t drawn = 0; drawn < variant_count;) {
		const int32_t v = (static_cast<int32_t>(civ3::direct_at<civ3::crt::rand>(c, depth)) % variant_kinds) & 0xffff;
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
	int32_t turns_slot_storage = turns;
	constexpr uint32_t depth = 4;

	civ3::storage_t<int32_t> dy_storage{};
	const auto dx = civ3::local_view<int32_t>(turns_slot_storage), dy = civ3::local_view<int32_t>(dy_storage);
	city.flip_grace() = turns;
	for (int32_t k = 1; k < flip_tiles; ++k) {
		direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
		const Map map = the_map(c);
		const int32_t x = wrapped(plus(city.x(), dx), map.width(), map.wrap_flags() & Map::wraps_x);
		const int32_t y = wrapped(plus(city.y(), dy), map.height(), map.wrap_flags() & Map::wraps_y);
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
			const City capital = find_city(the_city_list(c), civ3::player(c, owner).capital());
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
	const auto race = [&] { return civ3::player(c, owner).race().get(); };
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
