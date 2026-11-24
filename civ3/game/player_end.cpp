// A player's end (civ3/include/civ3/game/player.h): whether a player that
// lost a city or a unit is out of the game, and if so its end: its contacts,
// cities, buildings and units gone, an AI's new start where the game's rules
// give one, its deals ended, the game's end for the person playing or the
// message of it for the others.
//
// The original reads the players' fields through the players_ globals of
// the first player's where it indexes them by a player, and through a
// player's address where it has one; the hand-written code does the same,
// as the tester keeps the two apart. neighbor_offset's offsets stay where
// the original's frame has them, and the calls are below them.

#include "civ3/ui/front_end.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/ai.h"
#include "civ3/game/clamp.h"
#include "civ3/game/trade_net.h"
#include "civ3/game/source_literals.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/net/layer.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/net/mp_player.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/game/victory.h"
#include "civ3/net/mp_queries.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"
#include "civ3/net/layer_globals.h"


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
// The game's flags of regicide and mass regicide (a king keeps a player in
// the game, and is placed with a new start), of the latter alone (seven
// kings), of the AI's new start, and of the flag games (a flag unit with
// one).
constexpr uint32_t regicide_games = 0x1800, mass_regicide = 0x1000, respawn_games = 0x80, flag_games = 0x24000;
// The kings of mass regicide and of regicide.
constexpr int32_t mass_kings = 7, one_king = 1;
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
// players (mp_player.h).
constexpr int32_t end_destroyed = 1;
constexpr uint32_t mp_players = 8;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }
int32_t times(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) * u32(b)); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }

int32_t screen_player(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
UnitType type_of(const Cpu& c, int32_t t) { return civ3::the_scenario(c).unit_types()[u32(t)]; }
Civilization civ_of(const Cpu& c, int32_t race) {
	return civ3::the_scenario(c).civilizations()[u32(race)];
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
template <class Remove> bool remove_buildings(Cpu& c, IdList list, int32_t owner, Remove remove) {
	bool any = false;
	for (int32_t i = 0; i <= list.last(); ++i) {
		const MapBuilding b{c, list.object(i)};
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
	const Local<int32_t> dx = Frame(c).local<int32_t>(8);
	const Local<int32_t> dy = Frame(c).local<int32_t>(4);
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
					if (direct_at<units::has_ability>(c, depth, u, UnitType::king)) return false;
				} else if (type_of(c, u.type()).actions()[UnitType::worker_actions] & founds_cities) {
					return false;
				}
			}
		}

		// Its contacts both ways, and its bits in the game's.
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (k == p.id() || !(game.player_bits() & bit(civ3::player(c, k).id()))) continue;
			p.embassy()[u32(k)] = 0;
			player(c, u32(k)).embassy()[u32(p.id())] = 0;
			p.spy()[u32(k)] = 0;
			player(c, u32(k)).spy()[u32(p.id())] = 0;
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
		bool removed = remove_buildings(c, colonies(c), p.id(), [&](MapBuilding b) {
			direct_at<buildings::remove_colony>(c, depth, b, false);
		});
		removed = remove_buildings(c, airbases(c), p.id(), [&](MapBuilding b) {
			direct_at<buildings::remove_airbase>(c, depth, b, false);
		}) || removed;
		remove_buildings(c, radar_towers(c), p.id(),
		                 [&](MapBuilding b) { direct_at<buildings::remove_radar_tower>(c, depth, b); });
		remove_buildings(c, outposts(c), p.id(), [&](MapBuilding b) { direct_at<buildings::remove_outpost>(c, depth, b); });
		for (int32_t i = 0; i <= units.last(); ++i) {
			const Unit u = find_unit(units, i);
			if (!u || u.owner() != p.id()) continue;
			if (direct_at<units::has_ability>(c, depth, u, UnitType::flag_unit)) continue;
			if (!direct_at<units::has_ability>(c, depth, u, UnitType::army)) {
				const int32_t most = direct_at<units::max_hit_points>(c, depth, u);
				const int32_t left = minus(most, u.damage());
				if (!static_cast<uint32_t>(civ3::direct_at<civ3::clamp_int>(c, depth, left, 0, most_hit_points))) continue;
			}
			direct_at<units::despawn>(c, depth, u, killer, false, false, true, false, false, false);
		}
		if (removed) civ3::direct_at<civ3::trade_net::recompute_resources>(c, depth,
			civ3::the_trade_net(c), false);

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
				if (static_cast<int16_t>(::civ3::Tile(c, t.addr).get_landmass_at(c, depth)) != landmass) continue;
				const int32_t sx = x & 0xffff, sy = row & 0xffff;
				if (direct_at<map::holder_at>(c, depth, sx, sy, -1, true) != -1) continue;
				bool free = true;
				for (int32_t k = 0; k < start_tiles && free; ++k) {
					direct_at<map::neighbor_offset>(c, depth, k, dx.ptr(), dy.ptr());
					const int32_t ax = direct_at<map::wrap_x>(c, depth, map, plus(sx, dx));
					const int32_t ay = direct_at<map::wrap_y>(c, depth, map, plus(sy, dy));
					if (!on_map(map, ax, ay)) continue;
					if (static_cast<uint32_t>(::civ3::Tile(c, tile_there(c, depth, ax, ay).addr).get_territory_at(c, depth)) & 0xff) {
						free = false;
						continue;
					}
					const int32_t holder = direct_at<map::occupier_at>(c, depth, ax, ay, -1, true);
					if (holder > 0 && holder != p.id()) free = false;
				}
				if (!free) continue;
				const int32_t score = static_cast<int32_t>(
					static_cast<uint32_t>(civ3::direct_at<civ3::ai::city_site_value>(c, depth, game, sx, sy,
						p.id(), false, 0)));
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
						civ3::direct_at<civ3::players::spawn_unit>(c, depth, civ3::Player(c, p.addr),
							static_cast<int32_t>(type), best_x, best_y, static_cast<int32_t>(none),
							static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
					};
					for (int32_t k = 0; k < 3; ++k) spawn(static_cast<uint32_t>(::civ3::City(c, city.addr).best_defender_at(c, depth, 0, 1)));
					spawn(static_cast<uint32_t>(::civ3::City(c, city.addr).best_attacker_at(c, depth)));
					spawn(u32(the_scenario(c).rules().start_unit_1()));
					spawn(u32(the_scenario(c).rules().start_unit_2()));
					if ((game.flags() & regicide_games) && civ3::the_scenario(c).game_setup().auto_place_kings()) {
						for (int32_t k = 0; k < ((game.flags() & mass_regicide) ? mass_kings : one_king); ++k)
							spawn(u32(civ_of(c, p.race()).king_unit()));
					}
					if ((game.flags() & flag_games) && civ3::the_scenario(c).game_setup().place_captured_units()) {
						bool has_flag = false;
						for (int32_t i = 0; i <= units.last() && !has_flag; ++i) {
							const Unit u = find_unit(units, i);
							if (!u) continue;
							int8_t captor = -1;
							if (u.captive_race() != -1)
								captor = static_cast<int8_t>(
									static_cast<uint32_t>(civ3::direct_at<civ3::biq::civilization::player>(c, depth,
										civ3::biq::Civilization(c, civ_of(c, u.captive_race()).addr))));
							if (captor == p.id()) has_flag = true;
							else if (u.race() == p.race() && (type_of(c, u.type()).ai_strategies() & flag_strategy))
								has_flag = true;
						}
						if (!has_flag) spawn(u32(the_scenario(c).rules().flag_unit()));
					}
					const int32_t start = times(civ3::the_scenario(c).rules().starting_treasury(), start_gold_times);
					split_treasury(c, depth, p.gold_key(), p.gold_rest(), plus(plus(p.gold_rest(), start), p.gold_key()));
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
			direct_at<cancel_deals>(c, depth, p, j, false);
			for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
				if (k == p.id() || k == j || !(game.player_bits() & bit(player(c, u32(k)).id()))) continue;
				direct_at<cancel_pact>(c, depth, q, k, pact_alliance, p.id(), false);
				direct_at<cancel_pact>(c, depth, q, k, pact_embargo, p.id(), false);
			}
		}
		// The others at war with it and mobilized are no longer.
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (k == p.id()) continue;
			const int32_t id = civ3::player(c, k).id();
			if (!(game.player_bits() & bit(id))) continue;
			if (!player(c, u32(k)).at_war()[u32(p.id())]) continue;
			Field<int32_t> mobilized = civ3::player(c, k).mobilized();
			if (mobilized != 1) continue;
			mobilized = 0;
			for (int32_t i = 0; i <= cities.last(); ++i) {
				const City city = find_city(cities, i);
				if (city && int32_t{city.owner()} == civ3::player(c, k).id())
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
				double best = static_cast<double>(::civ3::source_literals::float_minus_1.get());
				for (int32_t k = static_cast<int32_t>(Player::count) - 1; k >= 1; --k) {
					if (k == p.id() || k > game.last_player()) continue;
					const double s = static_cast<double>(player(c, u32(k)).score().get());
					if (!(s > best)) continue;
					best = s;
					winner = k;
				}
			}
			if (!game.is_offline_mp()) {
				const int32_t was = game.end_kind();
				game.end_kind() = end_destroyed;
				game.winner() = winner;
				net::net_globals::back_to_menu(c) = 1;
				civ3::quit_game(c) = 1;
				if (was == -1) {
					if (multiplayer(c, depth)) direct_at<civ3::net::close>(c, depth);
					direct_at<victory::end>(c, depth, int32_t{end_destroyed}, winner);
				}
			}
		} else {
			direct_at<ui::main_screen_civ_destroyed>(c, depth, the_main_screen(c), p.id(), killer);
		}
	}

	// A network game's players of its, dropped.
	if (multiplayer(c, depth)) {
		for (uint32_t k = 0; k < mp_players; ++k)
			if (mp_player::record(c, k + 1).player() == p.id())
				direct_at<net::drop_player>(c, depth, the_mp_object(c), k + 1);
	}
	return true;
}

} // namespace civ3::players

CIV3_ADAPTER(player_check_elimination, civ3::players::check_elimination);
