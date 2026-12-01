// The score and its history (civ3/include/civ3/game/score.h). The record of a
// turn tail-jumps to the turn's addition.

#include "civ3/game/replay.h"
#include "civ3/globals.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::Game;
using civ3::History;
using civ3::HistoryTurn;
using civ3::IdList;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;

// Game::flags: victory points (victory locations, kills, advances and the
// rest of the score's 0x26000), and the victory locations' points alone.
constexpr uint32_t point_games = 0x26000, location_games = 0x2000;
// The terrain type of a lake, which counts as land.
constexpr int32_t lake = 0xb;
// The victory locations' points a turn, Game::unknown_340's tenth.
constexpr uint32_t location_points = 9;
// The kinds of replay entries of a victory location: taken and lost.
constexpr uint32_t replay_location_taken = 0xb, replay_location_lost = 0xc;
// The citizens' moods that city_citizens_in_mood counts.
constexpr uint32_t mood_happy = 0, mood_unhappy = 2, mood_resisting = 3;
// The players' loops of the history, all 32 slots.
constexpr uint32_t player_slots = Player::count;

int32_t citizens_in(City* city, uint32_t mood) {
	return city->citizens_in_mood(static_cast<int32_t>(mood));
}

// Where the victories go to alliances: the scenario has alliances and an
// alliance_victory_type.
// The calls go `depth` below the entry esp.
bool alliance_victories(civ3::GameState& rules_state) {
	return rules_state.scenario.game_setup.has_alliances() &&
	       rules_state.scenario.game_setup.alliance_victory_type != 0;
}

int32_t alliance_of(civ3::GameState& rules_state, Player* p) {
	return rules_state.scenario.game_setup.civ_alliance(p->race);
}

bool in_game(civ3::GameState& rules_state, Player* p) {
	return rules_state.game.player_bits & (1u << (static_cast<uint32_t>(p->id) & 31));
}

// The score, truncated by ftol.
int32_t truncated_score(uint32_t, Player* p) { return civ3::ftol(static_cast<double>(p->score)); }

// A running average, (old * turn + value) / (turn + 1), stored as a float.
void average(civ3::Float<float>& avg, int32_t value, double turn, double next_turn) {
	avg = static_cast<float>((static_cast<double>(avg) * turn + static_cast<double>(value)) / next_turn);
}

void replay(civ3::GameState& rules_state, uint8_t kind, int32_t player, MapBuilding* place) {
	rules_state.replay.add(rules_state, kind, player, place->x, place->y, static_cast<const char*>(nullptr), 0);
}

// The victory location's turn: its holder is the occupier of its tile where
// a unit stands there, with replay entries of the holders lost and taken,
// and the holder earns its points; a tile without units loses its holder.
// The barbarians (occupier 0) hold none.
void hold_location(civ3::GameState& rules_state, Game* game, MapBuilding* place) {
	const int32_t x = place->x, y = place->y;
	civ3::Map* map = &rules_state.scenario.map;
	const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF;
	Tile* tile = map->tile(rules_state, static_cast<int32_t>(index));
	const bool water = static_cast<uint8_t>(tile->is_water()) != 0;
	const int32_t holder = place->holder;
	if (civ3::map::count_units_at(rules_state, x, y, 6, -1, water ? 1 : 0, -1) <= 0) {
		if (holder == -1) return;
		replay(rules_state, replay_location_lost, holder, place);
		place->owner_word = -1;
		return;
	}
	const int32_t occupier = civ3::map::occupier_at(rules_state, x, y, -1, true);
	if (occupier == 0) {
		if (holder != -1) replay(rules_state, replay_location_lost, holder, place);
		place->owner_word = -1;
		return;
	}
	if (occupier != holder) {
		if (holder != -1) replay(rules_state, replay_location_lost, holder, place);
		replay(rules_state, replay_location_taken, occupier, place);
		place->owner_word = static_cast<int16_t>(occupier);
	}
	Player* p = civ3::player(rules_state, occupier);
	p->victory_points[0] += game->unknown_340[static_cast<int32_t>(location_points)];
	p->victory_points[2] += game->unknown_340[static_cast<int32_t>(location_points)];
}

} // namespace

namespace civ3::score {

int32_t turn_score(civ3::GameState& rules_state, int32_t player, int32_t* happy, int32_t* content, int32_t* territory, int32_t* future_techs) {
	for (int32_t* const part : {happy, content, territory, future_techs})
		if (part) (*part) = 0;
	int32_t score = 0;
	IdList* cities = &rules_state.city_list;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city{static_cast<City*>(cities->object(id))};
		if (!city || static_cast<uint32_t>(city->owner) != static_cast<uint32_t>(player)) continue;
		const int32_t citizens = city->population.size;
		const int32_t resisting = citizens_in(city, mood_resisting), unhappy = citizens_in(city, mood_unhappy);
		const int32_t glad = citizens_in(city, mood_happy);
		score = score + citizens - resisting - unhappy + glad;
		if (happy) (*happy) += glad;
		if (content) (*content) += citizens - resisting - unhappy - glad;
	}
	Map* map = &rules_state.scenario.map;
	for (int32_t i = 0; i < int32_t{map->tile_count}; ++i) {
		Tile* t = map->tile(rules_state, i);
		if (static_cast<uint8_t>(t->is_water()) && static_cast<int32_t>(t->terrain_type()) != lake)
			continue;
		if ((static_cast<uint32_t>(t->get_territory()) & 0xFF) != static_cast<uint32_t>(player)) continue;
		++score;
		if (territory) (*territory) += 1;
	}
	const int32_t future = civ3::player(rules_state, player)->future_techs;
	score = score + future;
	if (future_techs) (*future_techs) = future;
	return static_cast<int32_t>((static_cast<uint32_t>(rules_state.game.difficulty) + 1) * static_cast<uint32_t>(score));
}

} // namespace civ3::score

// The parts go to four locals of the frame, whose addresses the score takes,
// and the score's call goes below them. The original reads the game's count
// of players, turn and flags at its address, and its points of a victory
// location at `game`.
void civ3::Game::update_averages(civ3::GameState& rules_state) {
	Game* game = this;
	Game* global = &rules_state.game;
	int32_t parts[4]{};
	for (int32_t i = 1; i <= global->last_player; ++i) {
		Player* p = player(rules_state, i);
		const int32_t score = score::turn_score(rules_state, i, &(parts[0]), &(parts[1]), &(parts[2]), &(parts[3]));
		const int32_t turn = global->turn;
		if (turn == 0) {
			for (uint32_t k = 0; k < 4; ++k)
				p->score_parts[k] = static_cast<float>(static_cast<double>(parts[k]));
			p->score = static_cast<float>(static_cast<double>(score));
			continue;
		}
		const double turn_d = static_cast<double>(turn), next_d = static_cast<double>(turn + 1);
		for (uint32_t k = 0; k < 4; ++k) average(p->score_parts[k], parts[k], turn_d, next_d);
		average(p->score, score, turn_d, next_d);
	}
	if (!(global->flags & location_games)) return;
	IdList* places = &rules_state.victory_location_list;
	for (int32_t id = 0; id <= places->last; ++id) {
		MapBuilding* place{static_cast<MapBuilding*>(places->object(id))};
		if (place) hold_location(rules_state, game, place);
	}
}

// Game::unknown_340[2] where the GAME has unknown_1a72, else the map's width
// and height times that as a percentage, halved and rounded to thousands,
// from 5000 to 500000. The original sums the two the other way round, which
// an exact integer sum does not see. Its factors are the
// image's floats 0.01f and -0.5f.
int32_t civ3::Game::culture_to_win(civ3::GameState& rules_state) {
	Game* game = this;
	const int32_t culture = game->unknown_340[2];
	if (rules_state.scenario.game_setup.unknown_1a72) return culture;
	Map* map = &rules_state.scenario.map;
	const double size = static_cast<double>(map->width) + static_cast<double>(map->height);
	const double pct = static_cast<double>(culture) * static_cast<double>(0.01f);
	const int32_t half = civ3::ftol((size * pct) * static_cast<double>(-0.5f));
	const int32_t needed = (499 - half) / 1000 * 1000;
	if (needed < 5000) return 5000;
	return needed > 500000 ? 500000 : needed;
}

// The addition runs at this function's esp, as the original's tail jump to
// it does.
void civ3::History::record_turn(civ3::GameState& rules_state) {
	History* h = this;
	h->rank_cities(rules_state);
	h->add_turn(rules_state);
}

// The five cities of the most culture of their owners, by the city list's
// order among equals: a city above one of the list's goes before it, the
// rest moving down. A listed id whose city is gone reads the culture of the
// object at 0, as the original does.
void civ3::History::rank_cities(civ3::GameState& rules_state) {
	History* h = this;
	auto& top = h->top_cities;
	for (uint32_t k = 0; k < 5; ++k) top[k] = -1;
	IdList* cities = &rules_state.city_list;
	for (int32_t id = 0; id <= cities->last; ++id) {
		City* city{static_cast<City*>(cities->object(id))};
		if (!city) continue;
		uint32_t k = 0;
		for (; k < 5; ++k) {
			const int32_t listed = top[static_cast<int32_t>(k)];
			if (listed == -1) break;
			City* other{static_cast<City*>(cities->object(listed))};
			if (city->culture[city->owner] > other->culture[other->owner]) break;
		}
		if (k == 5) continue;
		if (top[static_cast<int32_t>(k)] != -1)
			for (uint32_t j = 4; j > k; --j) top[static_cast<int32_t>(j)] = top[static_cast<int32_t>(j - 1)];
		top[static_cast<int32_t>(k)] = id;
	}
}

// The turn's date and the alliances' counts are locals of the frame: the
// date's address goes to its methods, and the counts are indexed by the
// scenario's alliances unchecked.
void civ3::History::add_turn(civ3::GameState& rules_state) {
	History* h = this;
	Date now_storage(rules_state, rules_state.game.turn);
	Date* now = &now_storage;
	int32_t counts_storage[5]{};
	const auto counts = counts_storage;
	for (uint32_t k = 0; k < 5; ++k) counts[k] = 0;
	int32_t count = 0;
	const bool alliances = alliance_victories(rules_state);
	for (uint32_t i = 0; i < player_slots; ++i) {
		Player* p = player(rules_state, i);
		if (!in_game(rules_state, p) || p->id == 0) continue;
		if (alliances) {
			const int32_t a = alliance_of(rules_state, p);
			auto&& members = counts[a];
			members += 1;
			if (a != 0 && members > 1) continue;
		}
		h->players |= 1u << i;
		++count;
	}
	h->turn_count += 1;
	void* const block = crt::operator_new(sizeof(HistoryTurn));
	HistoryTurn* added = nullptr;
	if (block) {
		const int32_t year = now->year;
		added = new (block) HistoryTurn(rules_state, rules_state.game.turn, year ? year : 1, count);
	}
	if (!h->first) h->first = added;
	else h->last->next = added;
	h->last = added;
}

// An entry per player in the game but the barbarians; where the victories go
// to alliances, an alliance's first player's entry takes its later members'
// sums but for their index. The alliances' entries are a frame's locals,
// indexed by the scenario's alliances unchecked.
civ3::HistoryTurn::HistoryTurn(civ3::GameState& rules_state, int32_t of_turn, int32_t of_year, int32_t player_count) {
	HistoryTurn* t = this;
	constexpr uint32_t depth = 0x28;
	int32_t entries_storage[5]{};
	const auto entries = entries_storage;
	const uint32_t size = static_cast<uint32_t>(player_count) * 4;
	t->next = 0;
	t->count = player_count;
	t->turn = of_turn;
	t->year = of_year;
	t->players = static_cast<int32_t*>(crt::operator_new(size));
	t->power = static_cast<int32_t*>(crt::operator_new(size));
	t->scores = static_cast<int32_t*>(crt::operator_new(size));
	t->cultures = static_cast<int32_t*>(crt::operator_new(size));
	t->victory_points = rules_state.game.flags & point_games ? static_cast<int32_t*>(crt::operator_new(size)) : static_cast<int32_t*>(nullptr);
	const bool alliances = alliance_victories(rules_state);
	for (uint32_t k = 0; k < 5; ++k) entries[k] = -1;
	int32_t n = 0;
	for (uint32_t i = 0; i < player_slots; ++i) {
		Player* p = player(rules_state, i);
		if (!in_game(rules_state, p) || p->id == 0) continue;
		if (alliances) {
			const int32_t a = alliance_of(rules_state, p);
			if (a != 0) {
				auto&& entry = entries[a];
				const int32_t e = entry;
				if (e != -1) {
					t->power[e] += p->unknown_28;
					t->scores[e] += truncated_score(depth, p);
					t->cultures[e] += p->culture.total;
					if (rules_state.game.flags & point_games) t->victory_points[e] += p->victory_points[0];
					continue;
				}
				entry = n;
			}
		}
		t->players[n] = static_cast<int32_t>(i);
		t->power[n] = p->unknown_28;
		t->scores[n] = truncated_score(depth, p);
		t->cultures[n] = p->culture.total;
		if (rules_state.game.flags & point_games) t->victory_points[n] = p->victory_points[0];
		++n;
	}
}

