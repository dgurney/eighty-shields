// The score and its history (civ3/include/civ3/game/score.h). The record of a
// turn tail-jumps to the turn's addition.

#include "civ3/game/replay.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/dataio.h"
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
#include "civ3/guest/override.h"

namespace {

using civ3::City;
using civ3::Field;
using civ3::Game;
using civ3::History;
using civ3::HistoryTurn;
using civ3::IdList;
using civ3::MapBuilding;
using civ3::Player;
using civ3::Tile;
using civ3::gaddr;
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }
int32_t minus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) - u32(b)); }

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

int32_t citizens_in(City city, uint32_t mood) {
	return civ3::cities::citizens_in_mood(city, static_cast<int32_t>(mood));
}

// Where the victories go to alliances: the scenario has alliances and an
// alliance_victory_type.
// The calls go `depth` below the entry esp.
bool alliance_victories() {
	return civ3::biq::game_setup::has_alliances(civ3::the_scenario().game_setup()) &&
	       civ3::the_scenario().game_setup().alliance_victory_type() != 0;
}

int32_t alliance_of(const Player& p) {
	return civ3::biq::game_setup::civ_alliance(civ3::the_scenario().game_setup(), p.race());
}

bool in_game(const Player& p) {
	return civ3::the_game().player_bits() & (1u << (u32(p.id()) & 31));
}

// The score, truncated by ftol.
int32_t truncated_score(uint32_t, const Player& p) { return civ3::ftol(static_cast<double>(p.score().get())); }

// A running average, (old * turn + value) / (turn + 1), stored as a float.
void average(Field<float> avg, int32_t value, double turn, double next_turn) {
	avg = static_cast<float>((static_cast<double>(avg.get()) * turn + static_cast<double>(value)) / next_turn);
}

void replay(uint8_t kind, int32_t player, const MapBuilding& place) {
	civ3::replay::add(civ3::the_replay(), kind, player, place.x(), place.y(), civ3::gaddr<const char>(nullptr), 0);
}

// The victory location's turn: its holder is the occupier of its tile where
// a unit stands there, with replay entries of the holders lost and taken,
// and the holder earns its points; a tile without units loses its holder.
// The barbarians (occupier 0) hold none.
void hold_location(Game game, const MapBuilding& place) {
	const int32_t x = place.x(), y = place.y();
	const civ3::Map map = civ3::the_map();
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const Tile tile = civ3::map::tile(map, static_cast<int32_t>(index));
	const bool water = static_cast<uint8_t>(tile.is_water()) != 0;
	const int32_t holder = place.holder();
	if (civ3::map::count_units_at(x, y, 6, -1, water ? 1 : 0, -1) <= 0) {
		if (holder == -1) return;
		replay(replay_location_lost, holder, place);
		place.owner_word() = -1;
		return;
	}
	const int32_t occupier = civ3::map::occupier_at(x, y, -1, true);
	if (occupier == 0) {
		if (holder != -1) replay(replay_location_lost, holder, place);
		place.owner_word() = -1;
		return;
	}
	if (occupier != holder) {
		if (holder != -1) replay(replay_location_lost, holder, place);
		replay(replay_location_taken, occupier, place);
		place.owner_word() = static_cast<int16_t>(occupier);
	}
	const Player p = civ3::player(u32(occupier));
	p.victory_points()[0] += game.unknown_340()[location_points];
	p.victory_points()[2] += game.unknown_340()[location_points];
}

} // namespace

namespace civ3::score {

int32_t turn_score(int32_t player, gaddr<int32_t> happy, gaddr<int32_t> content, gaddr<int32_t> territory, gaddr<int32_t> future_techs) {
	for (const gaddr<int32_t> part : {happy, content, territory, future_techs})
		if (part) deref(part) = 0;
	int32_t score = 0;
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{cities.object(id).as<City>()};
		if (!city || u32(city.owner()) != u32(player)) continue;
		const int32_t citizens = city.population().size();
		const int32_t resisting = citizens_in(city, mood_resisting), unhappy = citizens_in(city, mood_unhappy);
		const int32_t glad = citizens_in(city, mood_happy);
		score = plus(score, plus(minus(minus(citizens, resisting), unhappy), glad));
		if (happy) deref(happy) += glad;
		if (content) deref(content) += minus(minus(minus(citizens, resisting), unhappy), glad);
	}
	const Map map = the_map();
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = map::tile(map, i);
		if (static_cast<uint8_t>(t.is_water()) && static_cast<int32_t>(t.terrain_type()) != lake)
			continue;
		if ((static_cast<uint32_t>(t.get_territory()) & 0xFF) != u32(player)) continue;
		++score;
		if (territory) deref(territory) += 1;
	}
	const int32_t future = civ3::player(u32(player)).future_techs();
	score = plus(score, future);
	if (future_techs) deref(future_techs) = future;
	return static_cast<int32_t>((u32(the_game().difficulty()) + 1) * u32(score));
}

// The parts go to four locals of the frame, whose addresses the score takes,
// and the score's call goes below them. The original reads the game's count
// of players, turn and flags at its address, and its points of a victory
// location at `game`.
void update_averages(Game game) {
	const Game global = the_game();
	int32_t parts[4]{};
	for (int32_t i = 1; i <= global.last_player(); ++i) {
		const Player p = player(u32(i));
		const int32_t score = turn_score(i, civ3::local_view<int32_t>(parts[0]).ptr(), civ3::local_view<int32_t>(parts[1]).ptr(), civ3::local_view<int32_t>(parts[2]).ptr(), civ3::local_view<int32_t>(parts[3]).ptr());
		const int32_t turn = global.turn();
		if (turn == 0) {
			for (uint32_t k = 0; k < 4; ++k)
				p.score_parts()[k] = static_cast<float>(static_cast<double>(parts[k]));
			p.score() = static_cast<float>(static_cast<double>(score));
			continue;
		}
		const double turn_d = static_cast<double>(turn), next_d = static_cast<double>(plus(turn, 1));
		for (uint32_t k = 0; k < 4; ++k) average(p.score_parts()[k], parts[k], turn_d, next_d);
		average(p.score(), score, turn_d, next_d);
	}
	if (!(global.flags() & location_games)) return;
	const IdList places = victory_locations();
	for (int32_t id = 0; id <= places.last(); ++id) {
		const MapBuilding place{places.object(id).as<MapBuilding>()};
		if (place) hold_location(game, place);
	}
}

// Game::unknown_340[2] where the GAME has unknown_1a72, else the map's width
// and height times that as a percentage, halved and rounded to thousands,
// from 5000 to 500000. The original sums the two the other way round, which
// an exact integer sum does not see. Its factors are the
// image's floats 0.01f and -0.5f.
int32_t culture_to_win(Game game) {
	const int32_t culture = game.unknown_340()[2];
	if (civ3::the_scenario().game_setup().unknown_1a72()) return culture;
	const Map map = the_map();
	const double size = static_cast<double>(map.width().get()) + static_cast<double>(map.height().get());
	const double pct = static_cast<double>(culture) * static_cast<double>(0.01f);
	const int32_t half = civ3::ftol((size * pct) * static_cast<double>(-0.5f));
	const int32_t needed = minus(499, half) / 1000 * 1000;
	if (needed < 5000) return 5000;
	return needed > 500000 ? 500000 : needed;
}

} // namespace civ3::score

namespace civ3::history {

// The addition runs at this function's esp, as the original's tail jump to
// it does.
void record_turn(History h) {
	rank_cities(h);
	add_turn(h);
}

// The five cities of the most culture of their owners, by the city list's
// order among equals: a city above one of the list's goes before it, the
// rest moving down. A listed id whose city is gone reads the culture of the
// object at 0, as the original does.
void rank_cities(History h) {
	const civ3::Array<civ3::Field<int32_t>, 5> top = h.top_cities();
	for (uint32_t k = 0; k < 5; ++k) top[k] = -1;
	const IdList cities = the_city_list();
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{cities.object(id).as<City>()};
		if (!city) continue;
		uint32_t k = 0;
		for (; k < 5; ++k) {
			const int32_t listed = top[k];
			if (listed == -1) break;
			const City other{cities.object(listed).as<City>()};
			if (city.culture()[city.owner()] > other.culture()[other.owner()]) break;
		}
		if (k == 5) continue;
		if (top[k] != -1)
			for (uint32_t j = 4; j > k; --j) top[j] = top[j - 1].get();
		top[k] = id;
	}
}

// The turn's date and the alliances' counts are locals of the frame: the
// date's address goes to its methods, and the counts are indexed by the
// scenario's alliances unchecked.
void add_turn(History h) {
	civ3::storage_t<Date> now_storage{};
	const Date now = civ3::local_view<Date>(now_storage);
	civ3::storage_t<int32_t[5]> counts_storage{};
	const auto counts = civ3::local_view<int32_t[5]>(counts_storage);
	const int32_t turn = the_game().turn();
	civ3::engine::dataio_construct(now.as<civ3::DataIO>());
	now.io().vtable() = CIV3_VTABLE(date_vtable);
	civ3::date::construct(now);
	date::set_turn(now, turn);
	for (uint32_t k = 0; k < 5; ++k) counts[k] = 0;
	int32_t count = 0;
	const bool alliances = alliance_victories();
	for (uint32_t i = 0; i < player_slots; ++i) {
		const Player p = player(i);
		if (!in_game(p) || p.id() == 0) continue;
		if (alliances) {
			const int32_t a = alliance_of(p);
			Field<int32_t> members = counts[u32(a)];
			members += 1;
			if (a != 0 && members > 1) continue;
		}
		h.players() |= 1u << i;
		++count;
	}
	h.turn_count() += 1;
	const gaddr<void> block = crt::operator_new(sizeof(HistoryTurn::Layout));
	gaddr<HistoryTurn> added = nullptr;
	if (block) {
		const int32_t year = now.year();
		added = construct_turn(HistoryTurn{block.as<HistoryTurn>()}, the_game().turn(), year ? year : 1, count).ptr();
	}
	if (!h.first()) h.first().set(added);
	else h.last()->next().set(added);
	h.last().set(added);
	civ3::engine::dataio_destruct(now.as<civ3::DataIO>());
}

// An entry per player in the game but the barbarians; where the victories go
// to alliances, an alliance's first player's entry takes its later members'
// sums but for their index. The alliances' entries are a frame's locals,
// indexed by the scenario's alliances unchecked.
HistoryTurn construct_turn(HistoryTurn t, int32_t turn, int32_t year, int32_t count) {
	constexpr uint32_t depth = 0x28;
	civ3::storage_t<int32_t[5]> entries_storage{};
	const auto entries = civ3::local_view<int32_t[5]>(entries_storage);
	const uint32_t size = u32(count) * 4;
	t.vtable() = CIV3_VTABLE(history_turn_vtable);
	t.next().set(0);
	t.count() = count;
	t.turn() = turn;
	t.year() = year;
	t.players().set(crt::operator_new(size).as<int32_t>());
	t.power().set(crt::operator_new(size).as<int32_t>());
	t.scores().set(crt::operator_new(size).as<int32_t>());
	t.cultures().set(crt::operator_new(size).as<int32_t>());
	t.victory_points().set(the_game().flags() & point_games ? crt::operator_new(size).as<int32_t>() : gaddr<int32_t>(nullptr));
	const bool alliances = alliance_victories();
	for (uint32_t k = 0; k < 5; ++k) entries[k] = -1;
	int32_t n = 0;
	for (uint32_t i = 0; i < player_slots; ++i) {
		const Player p = player(i);
		if (!in_game(p) || p.id() == 0) continue;
		if (alliances) {
			const int32_t a = alliance_of(p);
			if (a != 0) {
				Field<int32_t> entry = entries[u32(a)];
				const int32_t e = entry;
				if (e != -1) {
					t.power()[u32(e)] += p.unknown_28();
					t.scores()[u32(e)] += truncated_score(depth, p);
					t.cultures()[u32(e)] += p.culture().total();
					if (the_game().flags() & point_games) t.victory_points()[u32(e)] += p.victory_points()[0];
					continue;
				}
				entry = n;
			}
		}
		t.players()[u32(n)] = static_cast<int32_t>(i);
		t.power()[u32(n)] = p.unknown_28();
		t.scores()[u32(n)] = truncated_score(depth, p);
		t.cultures()[u32(n)] = p.culture().total();
		if (the_game().flags() & point_games) t.victory_points()[u32(n)] = p.victory_points()[0];
		++n;
	}
	return t;
}

} // namespace civ3::history

