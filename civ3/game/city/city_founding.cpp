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
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/globals.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/replay.h"
#include "civ3/net/mp_object.h"
#include "civ3/engine/text.h"
#include "civ3/engine/files.h"
#include "civ3/game/city.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/game/trade_net.h"
#include "civ3/text.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/worker_job.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/labels.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/territory.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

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
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Building;
using civ3::biq::Civilization;
using civ3::biq::Difficulty;
using civ3::biq::WorkerJob;
constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t city_size = sizeof(City);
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

Civilization* civ_of(civ3::GameState& rules_state, int32_t race) {
	return &rules_state.scenario.civilizations[race];
}

// The tile's index, as the original inlines tile_at's: unchecked.
// A coordinate plus an offset, wrapped once around a size, as the grace
// inlines map::wrap_x and wrap_y.
// The n-th tile around (x, y), by neighbor_offset's offsets at dx and dy,
// through map::wrap_x and wrap_y.
std::pair<int32_t, int32_t> around(civ3::GameState& rules_state, int32_t& dx, int32_t& dy, int32_t n, int32_t x, int32_t y) {
	Map* map = &rules_state.scenario.map;
	civ3::map::neighbor_offset(n, &dx, &dy);
	const int32_t nx = map->wrap_x(x + dx);
	const int32_t ny = map->wrap_y(y + dy);
	return {nx, ny};
}
// Whether (x, y) is on the main screen, and whether the screen player
// sees all or has explored the tile of a place.
bool on_screen(int32_t x, int32_t y) {
	return civ3::game::the_interface().tile_on_screen(x, y, 0, 0) != 0;
}
bool sees_everything(civ3::GameState& rules_state) {
	Game* game = &rules_state.game;
	if (civ3::net::is_multiplayer()) game->debug_bits = game->debug_bits & ~network_cleared;
	return (game->debug_bits & see_everything) == see_everything;
}

// The C runtime's strcat into the game's temporary string, of a guest
// string or of host text.
void append(const char* s) { civ3::temp_str().append(s); }
void append(std::string_view s) { civ3::temp_str().append(s); }
// lstrcpynA's: at most n - 1 bytes, a byte at a time, and a NUL after them.
void lstrcpyn(char* to, const char* from, uint32_t n) {
	char* const dst = to;
	const char* const src = from;
	uint32_t i = 0;
	for (; i + 1 < n && src[i]; ++i) dst[i] = src[i];
	dst[i] = 0;
}
bool same_name(char* a, const char* b) { return strcasecmp(civ3::cstr::view(a).data(), civ3::cstr::view(b).data()) == 0; }

// idiv's: a divide error for none and for the one quotient that does not fit.

void spawn(civ3::GameState& rules_state, Player* p, uint32_t type, int32_t x, int32_t y) {
	p->spawn_unit(rules_state, static_cast<int32_t>(type), x, y, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
}

} // namespace

City* civ3::Unit::found_city(civ3::GameState& rules_state, const char* name, int32_t id) {
	Unit* u = this;
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const int32_t viewer = civ3::game::the_interface().screen_player();
	if (rules_state.game.has_debug_bit(see_everything) ||
	    civ3::player(rules_state, viewer)->sees_tile(rules_state, u->x, u->y) ||
	    static_cast<uint8_t>(u->owner_on_military_map_of(rules_state, viewer))) {
		civ3::game::the_interface().show_tile(u->x, u->y);
		if (u->animation.holds_art && !civ3::net::is_multiplayer()) {
			civ3::game::the_interface().set_animating(true);
			u->unknown_1dc = 1;
			civ3::game::the_interface().play_unit(u, static_cast<int32_t>(kind_found), 0);
			u->unknown_1dc = 0;
			civ3::game::the_interface().set_animating(false);
		}
	}
	const auto territory = static_cast<uint8_t>(civ3::map::tile_at(rules_state, u->x, u->y)->get_territory());
	u->may_declare_war(rules_state, int32_t{territory}, true);
	City* city = civ3::player(rules_state, u->owner)->create_city(rules_state, u->x, u->y, u->race, id, name, true);
	if (!city) {
		if (u->owner != civ3::game::the_interface().screen_player()) return city;
		const uint32_t network = civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u;
		popup.text(::source_literals::str_toomanycities.ptr(), -1, nullptr, network);
		popup.show();
		return city;
	}
	// Where the screen player sees the place or has the unit's owner's
	// military map, the unit's byte at 0x400 is cleared.
	const int32_t now = civ3::game::the_interface().screen_player();
	if (sees_everything(rules_state) || civ3::player(rules_state, now)->sees_tile(rules_state, u->x, u->y) ||
	    (civ3::player(rules_state, now)->contact[u->owner] & Player::military_map))
		u->animation.unknown_184 = 0;
	u->despawn(rules_state, 0, true, false, false, false, false, false);
	if (!civ3::net::is_multiplayer()) city->ai_set_production(rules_state, 1);
	return city;
}

City* civ3::Player::create_city(civ3::GameState& rules_state, int32_t x, int32_t y, int32_t race, int32_t id, const char* name, bool recompute_borders) {
	Player* p = this;
	IdList* cities = &rules_state.city_list;
	if (cities->last - cities->free_count + 1 >= most_cities) return nullptr;
	Map* map = &rules_state.scenario.map;
	const int32_t index = map->tile_index(x, y);
	const auto here = [&] { return map->tile(rules_state, index); };
	if (here()->has_city()) return nullptr;
	const auto landmass =
		static_cast<int16_t>(map::tile_at(rules_state, x, y)->get_landmass());

	// At an id the original inlines the city's constructor.
	City* city = static_cast<City*>(cities->insert(rules_state, id, [&]() -> void* {
		void* const mem = crt::operator_new(city_size);
		return mem ? new (mem) City(rules_state) : nullptr;
	}));
	if (!city) return city;
	// Until its set-up the city is no player's: the corruption of the city
	// that stops working the tile counts its owner's cities in the list,
	// where the original leaves this new city's owner unset on the heap.
	city->owner = no_player;

	// Others' units there leave the game.
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* u = find_unit(units, i);
		if (!u || u->owner == p->id || u->x != x || u->y != y) continue;
		if (civ3::net::is_multiplayer())
			the_mp_object().MpObject::despawn(u->id, p->id, 0, 0, 0, 1);
		else
			u->despawn(rules_state, p->id, false, false, false, true, false, false);
	}

	// The terrain that a worker's job would clear goes but for a landmark's,
	// and the improvements a city does not keep.
	if (!static_cast<uint8_t>(here()->is_landmark()) &&
	    static_cast<int32_t>(here()->terrain_rule_70(rules_state)) != -1) {
		const auto base = static_cast<int32_t>(here()->base_terrain());
		map->change_tile_terrain(rules_state, base, x, y);
	}
	here()->clear_flags(rules_state, overlays, cleared_overlays, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	Game* game = &rules_state.game;
	game->city_count += 1;
	game->per_continent[int32_t{landmass}] += 1;
	p->city_count += 1;
	p->cities_on_landmass[int32_t{landmass}] += 1;

	// The city whose area the tile was in stops working it, and the tile is
	// the new city's.
	City* area = find_city(cities, here()->city_area);
	if (area) {
		const uint32_t n = static_cast<uint32_t>(rules_state.scenario.map.neighbor_index(int32_t{area->x}, int32_t{area->y}, x, y, static_cast<int32_t>(area_tiles)));
		area->stop_working_tile(rules_state, static_cast<int32_t>(n));
	}
	here()->set_city(static_cast<uint32_t>(id));
	here()->city_area = static_cast<int16_t>(id);
	if (area) area->assign_citizens(rules_state, 0);

	city->set_up(rules_state, id, x, y, p->id, race, name, recompute_borders);
	const int32_t viewer = civ3::game::the_interface().screen_player();
	if ((sees_everything(rules_state) || (map::tile_at(rules_state, city->x, city->y)->explored &
	                                   civ3::bit(civ3::player(rules_state, viewer & 0xff)->id))) &&
	    on_screen(x, y))
		civ3::game::the_interface().redraw_map();
	return city;
}

// The original formats its numbers into buffers of its frame and adds them
// from there.
void civ3::Player::name_next_city(civ3::GameState& rules_state, char* name, City* city) {
	Player* p = this;
	char* const temp = civ3::temp_str().ptr();
	const auto language = [&] { return civ3::language(); };
	const auto label = [&] {
		return civ3::the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(civ3::labels::new_city / 4)]);
	};
	name[0] = 0;
	int32_t n = p->next_city_name;
	for (bool unique = false; !unique; ++n) {
		civ3::temp_str()[0] = 0;
		const int32_t count = civ_of(rules_state, p->race)->city_name_count;
		if (count == 0) {
			append(std::to_string(n / 2 + 1));
		} else {
			const int32_t k = civ3::checked_rem(n, count, "Player::name_next_city"), round = civ3::checked_div(n, count, "Player::name_next_city");
			char* const listed = civ_of(rules_state, p->race)->city_names[k].text.ptr();
			// An odd round's names are new: Neo-Tokyo, else "New" and the
			// name, but for a name that starts with it.
			if (round & 1) {
				civ3::temp_str()[0] = 0;
				if (language() == 0 && same_name(listed, ::source_literals::str_tokyo.ptr())) {
					append(::source_literals::str_neo.ptr());
				} else {
					char* const first = label();
					if (strncasecmp(civ3::cstr::view(first).data(), civ3::cstr::view(listed).data(), civ3::cstr::view(first).size()) != 0) {
						append(label());
						append(::civ3::source_literals::str_space.ptr());
					}
				}
			}
			append(listed);
			if (round == 1) {
				if (language() == 0) {
					if (same_name(listed, ::source_literals::str_istanbul.ptr())) {
						civ3::temp_str()[0] = 0;
						append(::source_literals::str_not_constantinople.ptr());
					} else if (same_name(listed, ::source_literals::str_tenochtitlan.ptr())) {
						civ3::temp_str()[0] = 0;
						append(::source_literals::str_mingapulco.ptr());
					}
				}
			} else if (round > 1) {
				append(::civ3::source_literals::str_space.ptr());
				append(std::to_string(round / 2 + 1));
			}
		}
		lstrcpyn(name, temp, name_size);
		// An empty name is taken by any other city.
		unique = true;
		IdList* cities = &rules_state.city_list;
		for (int32_t i = 0; unique && i <= cities->last; ++i) {
			City* other = find_city(cities, i);
			if (!other || other == city) continue;
			if (!name[0] || same_name(other->name.ptr(), name)) unique = false;
		}
	}
	p->next_city_name = civ3::checked_rem(n, civ_of(rules_state, p->race)->city_name_count, "Player::name_next_city");
}

// neighbor_offset's offsets are in the name's argument slot and in the slot
// of the original's push ecx, for both rings of tiles (the original's second
// ring has them in other argument slots, which nothing reads after it); the
// new citizen's index, and before it the timers'
// zero, in the argument slot of recompute_borders.
void civ3::City::set_up(civ3::GameState& rules_state, int32_t id, int32_t x, int32_t y, int32_t owner, int32_t race, const char* name, bool recompute_borders) {
	City* city = this;
	int32_t dx_storage = static_cast<int32_t>(race);
	int32_t local{};

	int32_t dy_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	city->id = id;
	city->y = static_cast<int16_t>(y);
	city->rally_x = -1;
	city->rally_y = -1;
	city->x = static_cast<int16_t>(x);
	city->owner = static_cast<uint8_t>(owner);
	city->name[0] = 0;
	if (name && name[0])
		lstrcpyn(city->name.ptr(), name, name_size);
	else
		civ3::player(rules_state, owner)->name_next_city(rules_state, city->name.ptr(), city);

	city->resources = 0;
	city->renew_citizens(rules_state);
	city->culture_income = 0;
	for (uint32_t k = 0; k < 32; ++k) city->culture[k] = 0;
	city->propaganda_unhappy = 0;
	city->rush_unhappy_turns = 0;
	city->status = 0;
	city->set_default_governor(rules_state);
	city->upkeep = 0;
	city->food = 0;
	city->shields = 0;
	city->pollution = 0;
	city->animation_id = 0;
	// The original leaves the order's id (City+0x4c) unset until
	// ai_set_production calls set_production(0, -1, 0): stale heap bytes
	// of -1 make set_production return early. Use -2 ("no order yet") so
	// nothing reads unset heap bytes and the first set_production runs.
	city->order.type = City::nothing;
	city->order.id = -2;
	city->queue_count = civ3::clamp_int(0, 0, static_cast<int32_t>(queue_most));
	for (uint32_t k = 0; k < queue_most; ++k) city->queue[k].type = City::nothing;
	city->founded.set_turn(rules_state, rules_state.game.turn);
	city->set_flip_grace(rules_state, new_city_grace);
	city->culture_level = new_city_culture_level;
	city->diseased = 0;
	city->disease_kind = 0;
	city->draft_count = 0;
	city->draft_unhappy_turns = 0;
	// The original leaves teleports unset on the heap until the first upkeep.
	city->teleports = 0;
	city->reset_specialists(rules_state, city->population.specialists, static_cast<int32_t>(none));
	for (uint32_t k = 0; k < 32; ++k) city->improvements.bits[k] = 0;
	for (uint32_t k = 0; k < 32; ++k) city->improvements_too.bits[k] = 0;
	for (uint32_t k = 0; k < 12; ++k) city->yields[k] = 0;
	// add_or_remove_improvement below calls recompute_production before tile
	// yields are tallied.
	for (uint32_t k = 0; k < 3; ++k) city->tile_yields[k] = 0;
	for (uint32_t k = 0; k < 9; ++k) city->hud_icons[k] = -1;
	city->hud_drawn = 0;
	Map* map = &rules_state.scenario.map;
	for (int32_t k = 0; k < area_tiles; ++k) {
		const auto [nx, ny] = around(rules_state, dx, dy, k, city->x, city->y);
		if (!map->in_bounds(nx, ny)) continue;
		civ3::map::tile_at(rules_state, nx, ny)->set_flags(rules_state, features, area_feature, none, none);
	}

	// A player's first city is its capital, with the first building that is
	// the centre of an empire, and in a flag game a flag unit owed.
	Player* p = civ3::player(rules_state, owner);
	if (civ3::player(rules_state, owner)->city_count == 1) {
		p->set_capital(rules_state, city);
		const auto buildings = rules_state.scenario.buildings;
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			if (!(buildings[b].flags & Building::center_of_empire)) continue;
			city->add_or_remove_improvement(rules_state, b, 1u, 0u);
			break;
		}
		if ((rules_state.game.flags & flag_games) && civ3::player(rules_state, owner)->victory_points[1] != 0)
			spawn(rules_state, p, rules_state.scenario.rules.flag_unit, x, y);
	}
	if (recompute_borders) map->recompute_borders(rules_state);
	civ3::game::the_interface().refresh_map(x, y, city->culture_level);
	// The pushes at 0x004ae618–0x004ae61a use the full incoming coordinates and player ID.
	rules_state.replay.add(rules_state, map->unknown_210 ? replay_city_0 : replay_city, owner, x, y, city->name.ptr(), 0);

	// Its tile's roads, with the railroad where the owner knows its tech.
	if (static_cast<uint32_t>(civ3::map::tile_at(rules_state, x, y)->road_bonus(rules_state))) {
		const int32_t own = city->owner;
		const auto jobs = rules_state.scenario.worker_jobs;
		const bool railroad = civ3::player(rules_state, own)->has_tech(rules_state, jobs[railroad_job].required_tech);
		civ3::map::tile_at(rules_state, x, y)->set_flags(rules_state, overlays, railroad ? road_and_railroad : road, static_cast<uint32_t>(x), static_cast<uint32_t>(y));
	}
	rules_state.trade_net.add_city(rules_state, city);

	// The timers, one per improvement, 0: the vector grown by inserts of the
	// local's 0 at its end, or cut by an erase.
	city->extra_shields = 0;
	city->timer_count = rules_state.scenario.building_count;
	const uint32_t count = static_cast<uint32_t>(rules_state.scenario.building_count);
	local = 0;
	const auto size = [&] {
		int32_t* const first = city->timers();
		return first ? static_cast<uint32_t>(reinterpret_cast<uint8_t*>(city->timers_last()) - reinterpret_cast<uint8_t*>(first)) >> 2 : 0u;
	};
	// The vector is its allocator byte and the three pointers after it.
	biq::IntVector* timers = &city->timer_vector;
	if (size() < count)
		timers->insert(city->timers_last(), count - size(), &local);
	else if (count < timers->size())
		timers->erase(&city->timers()[static_cast<int32_t>(count)], city->timers_last());
	for (int32_t k = 0; k < rules_state.scenario.building_count; ++k) city->timers()[k] = 0;

	// The yields of its tile and of those of its area that are its.
	for (uint32_t k = 0; k < 3; ++k) city->tile_yields[k] = 0;
	city->add_or_remove_tile_yield(rules_state, 0, true);
	for (int32_t k = 1; k < area_tiles; ++k) {
		const auto [nx, ny] = around(rules_state, dx, dy, k, city->x, city->y);
		if (!map->in_bounds(nx, ny)) continue;
		if (map::tile_at(rules_state, nx, ny)->city_area == city->id)
			city->add_or_remove_tile_yield(rules_state, k, true);
	}
	city->recompute_food_and_yields(rules_state);

	// Its citizen.
	if (city->population.size < citizens_most) {
		Citizen* z = city->citizens.add(&local);
		if (z) {
			const int32_t nationality = race == -1 ? civ3::player(rules_state, city->owner)->race : race;
			z->init(rules_state, local, city->id, nationality);
			const int32_t more = city->population.size + 1;
			city->population.size = more >= INT32_MAX ? INT32_MAX : more;
			city->recompute_yields_and_happiness(rules_state);
			city->assign_citizens(rules_state, 0);
		}
	}

	// An AI's first city gets the units of its difficulty, and in the games
	// that give them, a city of the AI's a defender above the second.
	Game* game = &rules_state.game;
	const auto difficulty = [&]() -> auto& {
		return rules_state.scenario.difficulties[game->difficulty];
	};
	const auto defender = [&] { return static_cast<uint32_t>(city->best_defender(rules_state, defensive_0, defensive_1)); };
	if (civ3::player(rules_state, owner)->city_count == 1 && !civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id)) {
		for (int32_t i = 0; i < difficulty().ai_defensive_start_units; ++i) spawn(rules_state, p, defender(), x, y);
		for (int32_t i = 0; i < difficulty().ai_offensive_start_units; ++i)
			spawn(rules_state, p, static_cast<uint32_t>(city->best_attacker(rules_state)), x, y);
		for (int32_t i = 0; i < difficulty().extra_start_unit_1; ++i)
			spawn(rules_state, p, rules_state.scenario.rules.start_unit_1, x, y);
		for (int32_t i = 0; i < difficulty().extra_start_unit_2; ++i)
			spawn(rules_state, p, rules_state.scenario.rules.start_unit_2, x, y);
	}
	if (!civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id) && (game->flags & defended_games) && game->difficulty > defended_difficulty)
		spawn(rules_state, p, defender(), x, y);
	city->ai_set_production(rules_state, 1);
	city->assign_citizens(rules_state, 1);

	// The colony, airbase, radar tower or outpost that was there goes.
	if (civ3::map::tile_at(rules_state, x, y)->has_colony()) {
		const auto at = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_building());
		MapBuilding* colony{static_cast<MapBuilding*>(rules_state.colony_list.object(at))};
		if (colony) colony->remove_colony(rules_state, true);
	}
	if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_airfield(0))) {
		const auto at = static_cast<int16_t>(civ3::map::tile_at(rules_state, x, y)->get_building());
		MapBuilding* airbase{static_cast<MapBuilding*>(rules_state.airbase_list.object(at))};
		if (airbase) airbase->remove_airbase(rules_state, true);
	}
	if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_radar(0)))
		map->remove_radar_tower(rules_state, x, y);
	if (static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->has_outpost(0)))
		map->remove_outpost(rules_state, x, y);
	civ3::game::the_interface().refresh_map_view(map_view_refresh_bit);

	// Its variants, distinct draws of the C runtime's rand.
	for (int32_t k = 0; k < variant_count; ++k) {
		city->variants[k] = -1;
		if (k < variants_copied) city->variants_too[k] = -1;
	}
	for (int32_t drawn = 0; drawn < variant_count;) {
		const int32_t v = (static_cast<int32_t>(civ3::crt::rand()) % variant_kinds) & 0xffff;
		bool seen = false;
		for (int32_t k = 0; k < drawn; ++k)
			if (city->variants[k] == v) seen = true;
		if (seen) continue;
		city->variants[drawn] = v;
		if (drawn < variants_copied) city->variants_too[drawn] = v;
		++drawn;
	}
}

// dx is in the argument's slot and dy in that of the original's push ecx;
// the original inlines the wraps.
void civ3::City::set_flip_grace(civ3::GameState& rules_state, int32_t turns) {
	City* city = this;
	int32_t turns_slot_storage = turns;

	int32_t dy_storage{};
	int32_t& dx = turns_slot_storage, &dy = dy_storage;
	city->flip_grace = turns;
	for (int32_t k = 1; k < flip_tiles; ++k) {
		map::neighbor_offset(k, &dx, &dy);
		Map* map = &rules_state.scenario.map;
		const int32_t x = civ3::map::wrap_coord(city->x + dx, map->width, map->wrap_flags & Map::wraps_x);
		const int32_t y = civ3::map::wrap_coord(city->y + dy, map->height, map->wrap_flags & Map::wraps_y);
		if (!map->in_bounds(x, y)) continue;
		City* other = map::city_at(rules_state, x, y);
		if (!other || other->owner == city->owner) continue;
		if (turns > other->flip_grace) other->flip_grace = turns;
	}
}

void civ3::City::set_default_governor(civ3::GameState& rules_state) {
	City* city = this;
	const int32_t owner = city->owner;
	if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id) && !civ3::net::is_multiplayer()) {
		if (rules_state.game.preferences & Game::capital_governor) {
			City* capital = find_city(&rules_state.city_list, civ3::player(rules_state, owner)->capital);
			if (capital) {
				city->governor = capital->governor;
				city->build_never = capital->build_never;
				city->build_often = capital->build_often;
				return;
			}
		}
		NewGame* setup = &rules_state.new_game;
		city->governor = setup->governor;
		city->build_never = setup->governor_never;
		city->build_often = setup->governor_often;
		return;
	}
	const auto race = [&] { return civ3::player(rules_state, owner)->race; };
	city->governor = civ_of(rules_state, race())->governor_settings;
	city->build_never = civ_of(rules_state, race())->build_never;
	city->build_often = civ_of(rules_state, race())->build_often;
}

