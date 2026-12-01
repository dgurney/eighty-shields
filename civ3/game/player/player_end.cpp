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

#include "civ3/net/state.h"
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
#include "civ3/game/interface.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/net/layer_globals.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::Civilization;
using civ3::biq::UnitType;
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

Civilization* civ_of(civ3::GameState& rules_state, int32_t race) {
	return &rules_state.scenario.civilizations[race];
}
// The tile's index, as the original inlines tile_at's: unchecked.

// idiv's: a divide error for none and for the one quotient that does not fit.

// The buildings of a list of the player's removed: whether any was.
template <class Remove> bool remove_buildings(IdList* list, int32_t owner, Remove remove) {
	bool any = false;
	for (int32_t i = 0; i <= list->last; ++i) {
		MapBuilding* b{static_cast<MapBuilding*>(list->object(i))};
		if (!b || int32_t{b->owner} != owner) continue;
		remove(b);
		any = true;
	}
	return any;
}

} // namespace

// neighbor_offset's offsets are at -8 and -4.
bool civ3::Player::check_elimination(civ3::GameState& rules_state, int32_t landmass, int32_t killer, bool forced) {
	Player* p = this;
	int32_t dx{};
	int32_t dy{};
	if (p->id == 0) return false;
	Game* game = &rules_state.game;
	IdList* units = &rules_state.unit_list;
	if (game->player_bits & civ3::bit(p->id)) {
		// Not forced, a player of a city, or a unit that founds cities, stays;
		// in regicide, one of a king, whatever its cities.
		if (!forced) {
			if (!(game->flags & regicide_games) && p->city_count > 0) return false;
			for (int32_t i = 0; i <= units->last; ++i) {
				Unit* u = find_unit(units, i);
				if (!u || u->owner != p->id) continue;
				if (game->flags & regicide_games) {
					if (u->has_ability(rules_state, UnitType::king)) return false;
				} else if (civ3::scenario::unit_type(rules_state, u->type)->actions[UnitType::worker_actions] & founds_cities) {
					return false;
				}
			}
		}

		// Its contacts both ways, and its bits in the game's.
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (k == p->id || !(game->player_bits & civ3::bit(civ3::player(rules_state, k)->id))) continue;
			p->embassy[k] = 0;
			player(rules_state, k)->embassy[p->id] = 0;
			p->spy[k] = 0;
			player(rules_state, k)->spy[p->id] = 0;
		}
		const bool was_human = (game->human_players & civ3::bit(p->id)) != 0;
		game->human_players &= ~civ3::bit(p->id);
		game->player_bits &= ~civ3::bit(p->id);
		game->races &= ~civ3::bit(p->race);

		// Its cities razed, its colonies, airbases, radar towers and outposts
		// removed, and its units despawned but those of one ability, and those
		// without hit points that another does not take.
		IdList* cities = &rules_state.city_list;
		for (int32_t i = 0; i <= cities->last; ++i) {
			City* city = find_city(cities, i);
			if (city && int32_t{city->owner} == p->id && city->population.size != 0)
				city->raze(rules_state, killer, true);
		}
		bool removed = remove_buildings(&rules_state.colony_list, p->id, [&](MapBuilding* b) {
			b->remove_colony(rules_state, false);
		});
		removed = remove_buildings(&rules_state.airbase_list, p->id, [&](MapBuilding* b) {
			b->remove_airbase(rules_state, false);
		}) || removed;
		remove_buildings(&rules_state.radar_tower_list, p->id, [&](MapBuilding* b) { b->remove_radar_tower(rules_state); });
		remove_buildings(&rules_state.outpost_list, p->id, [&](MapBuilding* b) { b->remove_outpost(rules_state); });
		for (int32_t i = 0; i <= units->last; ++i) {
			Unit* u = find_unit(units, i);
			if (!u || u->owner != p->id) continue;
			if (u->has_ability(rules_state, UnitType::flag_unit)) continue;
			if (!u->has_ability(rules_state, UnitType::army)) {
				const int32_t most = u->max_hit_points(rules_state);
				const int32_t left = most - u->damage;
				if (!static_cast<uint32_t>(civ3::clamp_int(left, 0, most_hit_points))) continue;
			}
			u->despawn(rules_state, killer, false, false, true, false, false, false);
		}
		if (removed) rules_state.trade_net.recompute_resources(rules_state, false);

		// An AI's new start, once: a city at the best place of its landmass
		// that no one holds, with no one's territory or units around, and its
		// units and gold.
		if (!was_human && landmass != -1 && !(p->flags & respawned) && (game->flags & respawn_games)) {
			Map* map = &rules_state.scenario.map;
			int32_t best = 0, best_x = -1, best_y = -1;
			for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
				const int32_t half = map->width >> 1;
				const int32_t row = civ3::checked_div(i & 0xffff, half, "Player::check_elimination");
				const int32_t x = (row & 1) + ((i & 0xffff) - row * half) * 2;
				Tile* t = map->tile_at(rules_state, x, row);
				if (static_cast<int16_t>(t->get_landmass()) != landmass) continue;
				const int32_t sx = x & 0xffff, sy = row & 0xffff;
				if (map::holder_at(rules_state, sx, sy, -1, true) != -1) continue;
				bool free = true;
				for (int32_t k = 0; k < start_tiles && free; ++k) {
					map::neighbor_offset(k, &dx, &dy);
					const int32_t ax = map->wrap_x(sx + dx);
					const int32_t ay = map->wrap_y(sy + dy);
					if (!map->in_bounds(ax, ay)) continue;
					if (static_cast<uint32_t>(civ3::map::tile_at(rules_state, ax, ay)->get_territory()) & 0xff) {
						free = false;
						continue;
					}
					const int32_t holder = map::occupier_at(rules_state, ax, ay, -1, true);
					if (holder > 0 && holder != p->id) free = false;
				}
				if (!free) continue;
				const int32_t score = static_cast<int32_t>(
					static_cast<uint32_t>(game->city_site_value(rules_state, sx, sy, p->id, false, nullptr)));
				if (score > best) {
					best = score;
					best_x = sx;
					best_y = sy;
				}
			}
			if (map->in_bounds(best_x, best_y)) {
				City* city = p->create_city(rules_state, best_x, best_y, -1, -1, static_cast<const char*>(nullptr), true);
				if (city) {
					const auto spawn = [&](uint32_t type) {
						p->spawn_unit(rules_state, static_cast<int32_t>(type), best_x, best_y, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
					};
					for (int32_t k = 0; k < 3; ++k) spawn(static_cast<uint32_t>(city->best_defender(rules_state, 0, 1)));
					spawn(static_cast<uint32_t>(city->best_attacker(rules_state)));
					spawn(static_cast<uint32_t>(rules_state.scenario.rules.start_unit_1));
					spawn(static_cast<uint32_t>(rules_state.scenario.rules.start_unit_2));
					if ((game->flags & regicide_games) && rules_state.scenario.game_setup.auto_place_kings) {
						for (int32_t k = 0; k < ((game->flags & mass_regicide) ? mass_kings : one_king); ++k)
							spawn(static_cast<uint32_t>(civ_of(rules_state, p->race)->king_unit));
					}
					if ((game->flags & flag_games) && rules_state.scenario.game_setup.place_captured_units) {
						bool has_flag = false;
						for (int32_t i = 0; i <= units->last && !has_flag; ++i) {
							Unit* u = find_unit(units, i);
							if (!u) continue;
							int8_t captor = -1;
							if (u->captive_race != -1)
								captor = static_cast<int8_t>(
									static_cast<uint32_t>(civ_of(rules_state, u->captive_race)->player(rules_state)));
							if (captor == p->id) has_flag = true;
							else if (u->race == p->race && (civ3::scenario::unit_type(rules_state, u->type)->ai_strategies & flag_strategy))
								has_flag = true;
						}
						if (!has_flag) spawn(static_cast<uint32_t>(rules_state.scenario.rules.flag_unit));
					}
					const int32_t start = rules_state.scenario.rules.starting_treasury * start_gold_times;
					players::split_treasury(p->gold_key, p->gold_rest, p->gold_rest + start + p->gold_key);
					p->flags |= respawned;
					game->player_bits |= civ3::bit(p->id);
					game->races |= civ3::bit(p->race);
					return false;
				}
			}
		}

		// Its deals with the others, and theirs against it.
		for (int32_t j = 1; j < static_cast<int32_t>(Player::count); ++j) {
			Player* q = player(rules_state, j);
			if (j == p->id || !(game->player_bits & civ3::bit(q->id))) continue;
			p->cancel_deals(rules_state, j, false);
			for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
				if (k == p->id || k == j || !(game->player_bits & civ3::bit(player(rules_state, k)->id))) continue;
				q->cancel_pact(rules_state, k, pact_alliance, p->id, false);
				q->cancel_pact(rules_state, k, pact_embargo, p->id, false);
			}
		}
		// The others at war with it and mobilized are no longer.
		for (int32_t k = 1; k < static_cast<int32_t>(Player::count); ++k) {
			if (k == p->id) continue;
			const int32_t id = civ3::player(rules_state, k)->id;
			if (!(game->player_bits & civ3::bit(id))) continue;
			if (!player(rules_state, k)->at_war[p->id]) continue;
			int32_t& mobilized = civ3::player(rules_state, k)->mobilized;
			if (mobilized != 1) continue;
			mobilized = 0;
			for (int32_t i = 0; i <= cities->last; ++i) {
				City* city = find_city(cities, i);
				if (city && int32_t{city->owner} == civ3::player(rules_state, k)->id)
					city->recompute_yields_and_happiness(rules_state);
			}
		}

		// The person's end is the game's, won by the killer, or by the
		// barbarians by the best score of the others; another's is a message.
		p->destroyed_by = static_cast<int8_t>(killer);
		if (p->id == civ3::game::the_interface().screen_player()) {
			int32_t winner = killer;
			if (killer == 0) {
				winner = -1;
				double best = static_cast<double>(::civ3::source_literals::float_minus_1.get());
				for (int32_t k = static_cast<int32_t>(Player::count) - 1; k >= 1; --k) {
					if (k == p->id || k > game->last_player) continue;
					const double s = static_cast<double>(player(rules_state, k)->score);
					if (!(s > best)) continue;
					best = s;
					winner = k;
				}
			}
			if (!game->is_offline_mp) {
				const int32_t was = game->end_kind;
				game->end_kind = end_destroyed;
				game->winner = winner;
				net::net_globals::back_to_menu() = 1;
				rules_state.quit_game = 1;
				if (was == -1) {
					if (civ3::net::is_multiplayer()) civ3::net::close();
					victory::end(rules_state, int32_t{end_destroyed}, winner);
				}
			}
		} else {
			civ3::game::the_interface().civ_destroyed(p->id, killer);
		}
	}

	// A network game's players of its, dropped.
	if (civ3::net::is_multiplayer()) {
		for (uint32_t k = 0; k < mp_players; ++k)
			if (mp_player::record(k + 1)->player == p->id)
				the_mp_object().MpObject::drop_player(k + 1);
	}
	return true;
}

