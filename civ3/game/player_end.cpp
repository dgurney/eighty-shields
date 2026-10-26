// A player's end (civ3/include/civ3/game/player.h, docs/re/players.md, "A
// player's end"): whether a player that lost a city or a unit is out of the
// game, and if so its end: its contacts, cities, buildings and units gone,
// an AI's new start where the game's rules give one, its deals ended, the
// game's end for the person playing or the message of it for the others.
// The code is the same in both releases but for where the frame keeps two
// flags, the network's array of players, whose entries are of another size,
// and the order of a few reads.
//
// The original reads the players' fields through the players_ globals of
// the first player's where it indexes them by a player, and through a
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. neighbor_offset's offsets stay where
// the original's frame has them, and the calls are below them.

#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(game_city_site_ok);
CIV3_RECOMPILED(game_end);
CIV3_RECOMPILED(main_screen_civ_destroyed);
CIV3_RECOMPILED(mp_close);
CIV3_RECOMPILED(mp_drop_player);
CIV3_RECOMPILED(player_cancel_deals);
CIV3_RECOMPILED(player_cancel_pact);
CIV3_RECOMPILED(player_spawn_unit);
CIV3_RECOMPILED(race_player);
CIV3_RECOMPILED(trade_net_recompute_resources);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(clamp_int);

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
using civ3::biq::Civilization;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
constexpr uint32_t player_size = sizeof(Player::Layout);
// The game's flags of regicide and mass regicide (a king keeps a player in
// the game, and is placed with a new start), of the latter alone (seven
// kings), of the AI's new start, and of the flag games (a flag unit with
// one).
constexpr uint32_t regicide_games = 0x1800, mass_regicide = 0x1000, respawn_games = 0x80, flag_games = 0x24000;
// The kings of mass regicide and of regicide.
constexpr int32_t mass_kings = 7, one_king = 1;
// The unit abilities of a king, of a unit that a player's end leaves
// [guess: which], and of one it despawns whatever its hit points [guess].
constexpr int32_t king = 0x1d, kept_ability = 0xd, despawned_ability = 0x12;
// The worker actions' bit of founding a city (Settlers).
constexpr uint32_t founds_cities = 1u << 1;
// The AI strategy of a flag unit [guess].
constexpr uint32_t flag_strategy = 1u << 18;
// A player's flag of a new start already had.
constexpr uint32_t respawned = 2;
// The tiles around a new start that no one else may hold or own, and the
// hit points that units' are clamped to.
constexpr int32_t start_tiles = 0x79, most_hit_points = 9999;
// A treasury's start: ten times the RULE's.
constexpr int32_t start_gold_times = 10;
// The kinds of deals that a player's end cancels between the others,
// against it [guess: a military alliance and a trade embargo].
constexpr uint32_t pact_alliance = 1, pact_embargo = 2;
// The game's end's kind of a player destroyed [guess], and the network's
// players (the array's entries are 0x644 bytes in Steam, 0x63c in GOG).
constexpr int32_t end_destroyed = 1;
constexpr uint32_t mp_players = 8, mp_player_size = civ3::off(0x644, 0x63c);

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

template <class T> Field<T> of_player(const Cpu& c, uint32_t first, int32_t p) {
	return {c.mem, first + u32(p) * player_size};
}
int32_t screen_player(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
UnitType type_of(const Cpu& c, int32_t t) { return Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(t)]; }
Civilization civ_of(const Cpu& c, int32_t race) {
	return Ptr<Civilization>(c.mem, civ3::globals::scenario_civilizations)[u32(race)];
}
bool on_map(const Map& m, int32_t x, int32_t y) { return x >= 0 && x < m.width() && y >= 0 && y < m.height(); }
// The tile's index, as the original inlines tile_at's: unchecked.
int32_t tile_index(const Map& map, int32_t x, int32_t y) {
	return static_cast<int32_t>((u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF);
}
Tile tile_there(Cpu& c, uint32_t depth, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	return civ3::direct_at<civ3::map::tile>(c, depth, map, tile_index(map, x, y));
}

// idiv's: a divide error for none and for the one quotient that does not fit.
int32_t quotient(Cpu& c, int32_t a, int32_t b, const char* fn) {
	if (b == 0 || (a == INT32_MIN && b == -1)) civ3::divide_error(c, fn);
	return a / b;
}

// The buildings of a list of the player's removed: whether any was.
template <class Remove> bool remove_buildings(Cpu& c, uint32_t list_addr, int32_t owner, Remove remove) {
	const IdList list{c, list_addr};
	bool any = false;
	for (int32_t i = 0; i <= list.last(); ++i) {
		const MapBuilding b{c.mem, list.object(i)};
		if (!b || int32_t{b.owner()} != owner) continue;
		remove(b);
		any = true;
	}
	return any;
}

} // namespace

namespace civ3::players {

// neighbor_offset's offsets are at -8 and -4.
bool check_elimination(rc::Cpu& c, Player p, int32_t landmass, int32_t killer, bool forced) {
	constexpr uint32_t depth = 8;
	const uint32_t dx = c.esp - 8, dy = c.esp - 4;
	if (p.id() == 0) return false;
	const Game game = the_game(c);
	const IdList units = the_unit_list(c);
	if (game.player_bits() & bit(p.id())) {
		// Not forced, a player of a city, or a unit that founds cities, stays;
		// in regicide, one of a king, whatever its cities.
		if (!forced) {
			if (!(game.flags() & regicide_games) && p.city_count() > 0) return false;
			for (int32_t i = 0; i <= units.last(); ++i) {
				const Unit u = find_unit(units, i);
				if (!u || u.owner() != p.id()) continue;
				if (game.flags() & regicide_games) {
					if (direct_at<units::has_ability>(c, depth, u, king)) return false;
				} else if (type_of(c, u.type()).actions()[UnitType::worker_actions] & founds_cities) {
					return false;
				}
			}
		}

		// Its contacts both ways, and its bits in the game's.
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (k == p.id() || !(game.player_bits() & bit(of_player<int32_t>(c, globals::players_id, k)))) continue;
			p.unknown_d50()[u32(k)] = 0;
			Field<uint8_t>(c.mem, globals::players_unknown_d50 + u32(k) * player_size + u32(p.id())) = 0;
			p.unknown_d70()[u32(k)] = 0;
			Field<uint8_t>(c.mem, globals::players_unknown_d70 + u32(k) * player_size + u32(p.id())) = 0;
		}
		const bool was_human = (game.human_players() & bit(p.id())) != 0;
		game.human_players() &= ~bit(p.id());
		game.player_bits() &= ~bit(p.id());
		game.races() &= ~bit(p.race());

		// Its cities razed, its colonies, airbases, radar towers and outposts
		// removed, and its units despawned but those of one ability, and those
		// without hit points that another does not take.
		const IdList cities = the_city_list(c);
		for (int32_t i = 0; i <= cities.last(); ++i) {
			const City city = find_city(cities, i);
			if (city && int32_t{city.owner()} == p.id() && city.population().size() != 0)
				direct_at<cities::raze>(c, depth, city, killer, true);
		}
		bool removed = remove_buildings(c, globals::colony_list, p.id(), [&](MapBuilding b) {
			direct_at<buildings::remove_colony>(c, depth, b, false);
		});
		removed = remove_buildings(c, globals::airbase_list, p.id(), [&](MapBuilding b) {
			direct_at<buildings::remove_airbase>(c, depth, b, false);
		}) || removed;
		remove_buildings(c, globals::radar_tower_list, p.id(),
		                 [&](MapBuilding b) { direct_at<buildings::remove_radar_tower>(c, depth, b); });
		remove_buildings(c, globals::outpost_list, p.id(), [&](MapBuilding b) { direct_at<buildings::remove_outpost>(c, depth, b); });
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u = find_unit(units, i);
			if (!u || u.owner() != p.id()) continue;
			if (direct_at<units::has_ability>(c, depth, u, kept_ability)) continue;
			if (!direct_at<units::has_ability>(c, depth, u, despawned_ability)) {
				const int32_t most = direct_at<units::max_hit_points>(c, depth, u);
				const int32_t left = minus(most, u.damage());
				if (!call_at(c, depth, civ3_clamp_int, {u32(left), 0, u32(most_hit_points)})) continue;
			}
			direct_at<units::despawn>(c, depth, u, killer, false, false, true, false, false, false);
		}
		if (removed) method_at(c, depth, civ3_trade_net_recompute_resources, globals::trade_net, {0});

		// An AI's new start, once: a city at the best place of its landmass
		// that no one holds, with no one's territory or units around, and its
		// units and gold.
		if (!was_human && landmass != -1 && !(p.flags() & respawned) && (game.flags() & respawn_games)) {
			const Map map = the_map(c);
			int32_t best = 0, best_x = -1, best_y = -1;
			for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
				const int32_t half = map.width() >> 1;
				const int32_t row = quotient(c, i & 0xffff, half, "player_check_elimination");
				const int32_t x = (row & 1) + ((i & 0xffff) - row * half) * 2;
				const Tile t = direct_at<map::tile>(c, depth, map, tile_index(map, x, row));
				if (static_cast<int16_t>(virtual_at(c, depth, t.addr, Tile::get_landmass)) != landmass) continue;
				const int32_t sx = x & 0xffff, sy = row & 0xffff;
				if (direct_at<map::holder_at>(c, depth, sx, sy, -1, true) != -1) continue;
				bool free = true;
				for (int32_t k = 0; k < start_tiles && free; ++k) {
					direct_at<map::neighbor_offset>(c, depth, k, gaddr<int32_t>(dx), gaddr<int32_t>(dy));
					const int32_t ax = direct_at<map::wrap_x>(c, depth, map, plus(sx, Field<int32_t>(c.mem, dx)));
					const int32_t ay = direct_at<map::wrap_y>(c, depth, map, plus(sy, Field<int32_t>(c.mem, dy)));
					if (!on_map(map, ax, ay)) continue;
					if (virtual_at(c, depth, tile_there(c, depth, ax, ay).addr, Tile::get_territory) & 0xff) {
						free = false;
						continue;
					}
					const int32_t holder = direct_at<map::occupier_at>(c, depth, ax, ay, -1, true);
					if (holder > 0 && holder != p.id()) free = false;
				}
				if (!free) continue;
				const int32_t score = static_cast<int32_t>(
					method_at(c, depth, civ3_game_city_site_ok, globals::game, {u32(sx), u32(sy), u32(p.id()), 0, 0}));
				if (score > best) {
					best = score;
					best_x = sx;
					best_y = sy;
				}
			}
			if (on_map(map, best_x, best_y)) {
				const City city = direct_at<create_city>(c, depth, p, best_x, best_y, -1, -1, gaddr<const char>(0), true);
				if (city) {
					const auto spawn = [&](uint32_t type) {
						method_at(c, depth, civ3_player_spawn_unit, p.addr,
						          {type, u32(best_x), u32(best_y), none, none, 0, 0, none});
					};
					for (int32_t k = 0; k < 3; ++k) spawn(virtual_at(c, depth, city.addr, City::method_20, {0, 1}));
					spawn(virtual_at(c, depth, city.addr, City::best_unit_type));
					spawn(Field<uint32_t>(c.mem, globals::scenario_start_unit_1));
					spawn(Field<uint32_t>(c.mem, globals::scenario_start_unit_2));
					if ((game.flags() & regicide_games) && Field<int32_t>(c.mem, globals::game_setup_auto_place_kings)) {
						for (int32_t k = 0; k < ((game.flags() & mass_regicide) ? mass_kings : one_king); ++k)
							spawn(u32(civ_of(c, p.race()).king_unit()));
					}
					if ((game.flags() & flag_games) && Field<int32_t>(c.mem, globals::game_setup_place_captured_units)) {
						bool has_flag = false;
						for (int32_t i = 0; i <= units.last() && !has_flag; ++i) {
							const Unit u = find_unit(units, i);
							if (!u) continue;
							int8_t captor = -1;
							if (u.captive_race() != -1)
								captor = static_cast<int8_t>(
									method_at(c, depth, civ3_race_player, civ_of(c, u.captive_race()).addr));
							if (captor == p.id()) has_flag = true;
							else if (u.race() == p.race() && (type_of(c, u.type()).ai_strategies() & flag_strategy))
								has_flag = true;
						}
						if (!has_flag) spawn(Field<uint32_t>(c.mem, globals::scenario_flag_unit));
					}
					const int32_t start = times(Field<int32_t>(c.mem, globals::scenario_start_gold), start_gold_times);
					const int32_t total = plus(plus(p.gold_rest(), start), p.gold_key());
					const int32_t kept = total < 0 ? 0 : total;
					const uint32_t time = import_at(c, depth, imports::timeGetTime);
					const int32_t key = kept > 0 ? minus(static_cast<int32_t>(time % u32(kept)), 0x3039)
					                             : minus(static_cast<int32_t>(time % 0xd431u), 0x8235);
					p.gold_key() = key;
					p.gold_rest() = minus(kept, key);
					p.flags() |= respawned;
					game.player_bits() |= bit(p.id());
					game.races() |= bit(p.race());
					return false;
				}
			}
		}

		// Its deals with the others, and theirs against it.
		for (int32_t j = 1; j < static_cast<int32_t>(Player::count); ++j) {
			const Player q = player(c, u32(j));
			if (j == p.id() || !(game.player_bits() & bit(q.id()))) continue;
			method_at(c, depth, civ3_player_cancel_deals, p.addr, {u32(j), 0});
			for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
				if (k == p.id() || k == j || !(game.player_bits() & bit(player(c, u32(k)).id()))) continue;
				method_at(c, depth, civ3_player_cancel_pact, q.addr, {u32(k), pact_alliance, u32(p.id()), 0});
				method_at(c, depth, civ3_player_cancel_pact, q.addr, {u32(k), pact_embargo, u32(p.id()), 0});
			}
		}
		// The others at war with it and mobilized are no longer.
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (k == p.id()) continue;
			const int32_t id = of_player<int32_t>(c, globals::players_id, k);
			if (!(game.player_bits() & bit(id))) continue;
			if (!Field<uint8_t>(c.mem, globals::players_at_war + u32(k) * player_size + u32(p.id()))) continue;
			Field<int32_t> mobilized = of_player<int32_t>(c, globals::players_mobilized, k);
			if (mobilized != 1) continue;
			mobilized = 0;
			for (int32_t i = 0; i <= cities.last(); ++i) {
				const City city = find_city(cities, i);
				if (city && int32_t{city.owner()} == of_player<int32_t>(c, globals::players_id, k))
					direct_at<cities::recompute_yields_and_happiness>(c, depth, city);
			}
		}

		// The person's end is the game's, won by the killer, or by the
		// barbarians by the best score of the others; another's is a message.
		p.destroyed_by() = static_cast<int8_t>(killer);
		if (p.id() == screen_player(c)) {
			int32_t winner = killer;
			if (killer == 0) {
				winner = -1;
				rc::fpush(c, rc::ldf32(c.mem, globals::float_minus_1));
				for (int32_t k = static_cast<int32_t>(Player::count) - 1; k >= 1; --k) {
					if (k == p.id() || k > game.unknown_144()) continue;
					rc::fpush(c, rc::ldf32(c.mem, player(c, u32(k)).score().addr));
					rc::fcom(c, FST(0), FST(1));
					rc::fpop(c);
					if (c.fpu.sw & 0x4100) continue;
					rc::fpop(c);
					rc::fpush(c, rc::ldf32(c.mem, player(c, u32(k)).score().addr));
					winner = k;
				}
				rc::fpop(c);
			}
			if (!game.is_offline_mp()) {
				const int32_t was = game.end_kind();
				game.end_kind() = end_destroyed;
				game.winner() = winner;
				Field<uint8_t>(c.mem, globals::back_to_menu) = 1;
				Field<int32_t>(c.mem, globals::quit_game) = 1;
				if (was == -1) {
					if (multiplayer(c, depth)) call_at(c, depth, civ3_mp_close);
					call_at(c, depth, civ3_game_end, {u32(end_destroyed), u32(winner)});
				}
			}
		} else {
			method_at(c, depth, civ3_main_screen_civ_destroyed, globals::main_screen, {u32(p.id()), u32(killer)});
		}
	}

	// A network game's players of its, dropped.
	if (multiplayer(c, depth)) {
		for (uint32_t k = 0; k < mp_players; ++k)
			if (Field<int32_t>(c.mem, globals::mp_player_ids + k * mp_player_size) == p.id())
				method_at(c, depth, civ3_mp_drop_player, globals::mp_object, {k + 1});
	}
	return true;
}

} // namespace civ3::players

CIV3_ADAPTER(player_check_elimination, civ3::players::check_elimination);
