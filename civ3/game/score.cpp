// The score and its history (civ3/include/civ3/game/score.h,
// docs/re/players.md, "The score"), the same code in both releases but for
// GOG's record of a turn, which tail-jumps to the turn's addition.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/score.h"
#include "civ3/game/tile.h"
#include "civ3/override.h"

CIV3_RECOMPILED(city_citizens_in_state);
CIV3_RECOMPILED(game_setup_has_alliances);
CIV3_RECOMPILED(replay_add);
CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_RECOMPILED(date_construct);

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
using rc::Cpu;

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
// The citizens' moods that city_citizens_in_state counts.
constexpr uint32_t mood_happy = 0, mood_unhappy = 2, mood_resisting = 3;
// The players' loops of the history, all 32 slots.
constexpr uint32_t player_slots = Player::count;

int32_t citizens_in(Cpu& c, City city, uint32_t mood) {
	return static_cast<int32_t>(civ3::call_method(c, civ3_city_citizens_in_state, city.addr, {mood}));
}

// Where the victories go to alliances: the scenario has alliances and an
// alliance_victory_type.
// The calls go `depth` below the entry esp.
bool alliance_victories(Cpu& c, uint32_t depth) {
	return static_cast<uint8_t>(civ3::method_at(c, depth, civ3_game_setup_has_alliances, civ3::globals::game_setup)) &&
	       Field<int32_t>(c.mem, civ3::globals::game_setup_alliance_victory_type) != 0;
}

int32_t alliance_of(Cpu& c, uint32_t depth, const Player& p) {
	return civ3::direct_at<civ3::biq::game_setup::civ_alliance>(
		c, depth, civ3::biq::GameSetup{c.mem, civ3::globals::game_setup}, p.race());
}

bool in_game(Cpu& c, const Player& p) {
	return civ3::the_game(c).player_bits() & (1u << (u32(p.id()) & 31));
}

// The score, truncated by _ftol as the original's fld and call.
int32_t truncated_score(Cpu& c, uint32_t depth, const Player& p) {
	rc::fpush(c, rc::ldf32(c.mem, p.score().addr));
	return static_cast<int32_t>(civ3::direct_at<civ3::crt::_ftol>(c, depth));
}

// A running average, (old × turn + value) / (turn + 1) on the x87 as the
// original computes it, stored as a float.
void average(Cpu& c, Field<float> avg, int32_t value) {
	rc::fpush(c, rc::ldf32(c.mem, avg.addr));
	rc::farith(c, 0, FST(2), '*', false);
	rc::farith(c, 0, static_cast<double>(value), '+', false);
	rc::farith(c, 0, FST(1), '/', false);
	avg = static_cast<float>(FST(0));
	rc::fpop(c);
}

// A victory location's holder: the word at 0x2c, which the original
// compares as a word and writes as a dword.
int32_t holder_of(const MapBuilding& place) { return Field<int16_t>(place.mem, place.addr + 0x2c); }
void set_holder(const MapBuilding& place, int32_t holder) { Field<int32_t>(place.mem, place.addr + 0x2c) = holder; }

void replay(Cpu& c, uint32_t kind, int32_t player, const MapBuilding& place) {
	civ3::call_method(c, civ3_replay_add, civ3::globals::replay,
	                  {kind, u32(player), u32(int32_t{place.x()}), u32(int32_t{place.y()}), 0, 0});
}

// The victory location's turn: its holder is the occupier of its tile where
// a unit stands there, with replay entries of the holders lost and taken,
// and the holder earns its points; a tile without units loses its holder.
// The barbarians (occupier 0) hold none.
void hold_location(Cpu& c, Game game, const MapBuilding& place) {
	const int32_t x = place.x(), y = place.y();
	const civ3::Map map = civ3::the_map(c);
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	const Tile tile = civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
	const bool water = static_cast<uint8_t>(tile.call_virtual(c, Tile::is_water)) != 0;
	const int32_t holder = holder_of(place);
	if (civ3::direct<civ3::map::count_units_at>(c, x, y, 6, -1, water ? 1 : 0, -1) <= 0) {
		if (holder == -1) return;
		replay(c, replay_location_lost, holder, place);
		set_holder(place, -1);
		return;
	}
	const int32_t occupier = civ3::direct<civ3::map::occupier_at>(c, x, y, -1, true);
	if (occupier == 0) {
		if (holder != -1) replay(c, replay_location_lost, holder, place);
		set_holder(place, -1);
		return;
	}
	if (occupier != holder) {
		if (holder != -1) replay(c, replay_location_lost, holder, place);
		replay(c, replay_location_taken, occupier, place);
		set_holder(place, int16_t(occupier));
	}
	const Player p = civ3::player(c, u32(occupier));
	p.victory_points()[0] += game.unknown_340()[location_points];
	p.victory_points()[2] += game.unknown_340()[location_points];
}

} // namespace

namespace civ3::score {

int32_t turn_score(Cpu& c, int32_t player, gaddr<int32_t> happy, gaddr<int32_t> content, gaddr<int32_t> territory,
                   gaddr<int32_t> future_techs) {
	for (const gaddr<int32_t> part : {happy, content, territory, future_techs})
		if (part.addr) Field<int32_t>(c.mem, part.addr) = 0;
	int32_t score = 0;
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (!city || u32(city.owner()) != u32(player)) continue;
		const int32_t citizens = city.population().size();
		const int32_t resisting = citizens_in(c, city, mood_resisting), unhappy = citizens_in(c, city, mood_unhappy);
		const int32_t glad = citizens_in(c, city, mood_happy);
		score = plus(score, plus(minus(minus(citizens, resisting), unhappy), glad));
		if (happy.addr) Field<int32_t>(c.mem, happy.addr) += glad;
		if (content.addr) Field<int32_t>(c.mem, content.addr) += minus(minus(minus(citizens, resisting), unhappy), glad);
	}
	const Map map = the_map(c);
	for (int32_t i = 0; i < int32_t{map.tile_count()}; ++i) {
		const Tile t = direct<map::tile>(c, map, i);
		if (static_cast<uint8_t>(t.call_virtual(c, Tile::is_water)) && static_cast<int32_t>(t.call_virtual(c, Tile::terrain_type)) != lake)
			continue;
		if ((t.call_virtual(c, Tile::get_territory) & 0xFF) != u32(player)) continue;
		++score;
		if (territory.addr) Field<int32_t>(c.mem, territory.addr) += 1;
	}
	const int32_t future = civ3::player(c, u32(player)).future_techs();
	score = plus(score, future);
	if (future_techs.addr) Field<int32_t>(c.mem, future_techs.addr) = future;
	return static_cast<int32_t>((u32(the_game(c).difficulty()) + 1) * u32(score));
}

// The parts go to four locals of the frame, whose addresses the score takes,
// and the score's call goes below them. The original reads the game's count
// of players, turn and flags at its address, and its points of a victory
// location at `game`.
void update_averages(Cpu& c, Game game) {
	const Game global = the_game(c);
	constexpr uint32_t depth = 0x28;
	const gaddr<int32_t> parts[4] = {c.esp - 0x1c, c.esp - 0x18, c.esp - 0x14, c.esp - 0x10};
	for (int32_t i = 1; i <= global.unknown_144(); ++i) {
		const Player p = player(c, u32(i));
		const int32_t score = direct_at<turn_score>(c, depth, i, parts[0], parts[1], parts[2], parts[3]);
		const int32_t turn = global.turn();
		if (turn == 0) {
			for (uint32_t k = 0; k < 4; ++k)
				p.score_parts()[k] = static_cast<float>(static_cast<double>(Field<int32_t>(c.mem, parts[k].addr).get()));
			p.score() = static_cast<float>(static_cast<double>(score));
			continue;
		}
		rc::fpush(c, static_cast<double>(turn));
		rc::fpush(c, static_cast<double>(plus(turn, 1)));
		for (uint32_t k = 0; k < 4; ++k) average(c, p.score_parts()[k], Field<int32_t>(c.mem, parts[k].addr));
		average(c, p.score(), score);
		rc::fpop(c);
		rc::fpop(c);
	}
	if (!(global.flags() & location_games)) return;
	const IdList places(c, globals::victory_location_list);
	for (int32_t id = 0; id <= places.last(); ++id) {
		const MapBuilding place{c.mem, places.object(id)};
		if (place) hold_location(c, game, place);
	}
}

// Game::unknown_340[2] where the GAME has unknown_1a72, else the map's width
// and height times that as a percentage, halved and rounded to thousands,
// from 5000 to 500000. The original's sum of the two is the other way round
// in GOG, which an exact integer sum does not see. Its factors are the
// image's floats 0.01f and -0.5f.
int32_t culture_to_win(Cpu& c, Game game) {
	const int32_t culture = game.unknown_340()[2];
	if (Field<uint8_t>(c.mem, globals::game_setup_unknown_1a72)) return culture;
	const Map map = the_map(c);
	rc::fpush(c, static_cast<double>(map.width().get()) + static_cast<double>(map.height().get()));
	rc::fpush(c, static_cast<double>(culture));
	rc::farith(c, 0, static_cast<double>(0.01f), '*', false);
	rc::farith(c, 1, FST(0), '*', false);
	rc::fpop(c);
	rc::farith(c, 0, static_cast<double>(-0.5f), '*', false);
	const int32_t half = static_cast<int32_t>(direct<crt::_ftol>(c));
	const int32_t needed = minus(499, half) / 1000 * 1000;
	if (needed < 5000) return 5000;
	return needed > 500000 ? 500000 : needed;
}

} // namespace civ3::score

namespace civ3::history {

// The addition runs at this function's esp, as GOG's tail jump to it does.
void record_turn(Cpu& c, History h) {
	direct<rank_cities>(c, h);
	add_turn(c, h);
}

// The five cities of the most culture of their owners, by the city list's
// order among equals: a city above one of the list's goes before it, the
// rest moving down. A listed id whose city is gone reads the culture of the
// object at 0, as the original does.
void rank_cities(Cpu& c, History h) {
	const auto top = h.top_cities();
	for (uint32_t k = 0; k < 5; ++k) top[k] = -1;
	const IdList cities = the_city_list(c);
	for (int32_t id = 0; id <= cities.last(); ++id) {
		const City city{c.mem, cities.object(id)};
		if (!city) continue;
		uint32_t k = 0;
		for (; k < 5; ++k) {
			const int32_t listed = top[k];
			if (listed == -1) break;
			const City other{c.mem, cities.object(listed)};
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
void add_turn(Cpu& c, History h) {
	constexpr uint32_t depth = 0xa8;
	const Date now{c.mem, c.esp - 0x7c};
	const uint32_t counts = c.esp - 0x90;
	const int32_t turn = the_game(c).turn();
	method_at(c, depth, civ3_dataio_construct, now.addr);
	now.io().vtable() = globals::date_vtable;
	method_at(c, depth, civ3_date_construct, now.addr);
	direct_at<date::set_turn>(c, depth, now, turn);
	for (uint32_t k = 0; k < 5; ++k) Field<int32_t>(c.mem, counts + 4 * k) = 0;
	int32_t count = 0;
	const bool alliances = alliance_victories(c, depth);
	for (uint32_t i = 0; i < player_slots; ++i) {
		const Player p = player(c, i);
		if (!in_game(c, p) || p.id() == 0) continue;
		if (alliances) {
			const int32_t a = alliance_of(c, depth, p);
			Field<int32_t> members(c.mem, counts + 4 * u32(a));
			members += 1;
			if (a != 0 && members > 1) continue;
		}
		h.players() |= 1u << i;
		++count;
	}
	h.turn_count() += 1;
	const gaddr<void> block = direct_at<crt::operator_new>(c, depth, sizeof(HistoryTurn::Layout));
	uint32_t added = 0;
	if (block.addr) {
		const int32_t year = now.year();
		added = direct_at<construct_turn>(c, depth, HistoryTurn{c.mem, block.addr}, the_game(c).turn(),
		                                 year ? year : 1, count).addr;
	}
	if (!h.first()) h.first().set(added);
	else h.last()->next().set(added);
	h.last().set(added);
	method_at(c, depth, civ3_dataio_destruct, now.addr);
}

// An entry per player in the game but the barbarians; where the victories go
// to alliances, an alliance's first player's entry takes its later members'
// sums but for their index. The alliances' entries are a frame's locals,
// indexed by the scenario's alliances unchecked.
HistoryTurn construct_turn(Cpu& c, HistoryTurn t, int32_t turn, int32_t year, int32_t count) {
	constexpr uint32_t depth = 0x28;
	const uint32_t entries = c.esp - 0x14;
	const uint32_t size = u32(count) * 4;
	t.vtable() = globals::history_turn_vtable;
	t.next().set(0);
	t.count() = count;
	t.turn() = turn;
	t.year() = year;
	t.players().set(direct<crt::operator_new>(c, size).addr);
	t.unknown_28().set(direct<crt::operator_new>(c, size).addr);
	t.scores().set(direct<crt::operator_new>(c, size).addr);
	t.cultures().set(direct<crt::operator_new>(c, size).addr);
	t.victory_points().set(the_game(c).flags() & point_games ? direct<crt::operator_new>(c, size).addr : 0);
	const bool alliances = alliance_victories(c, depth);
	for (uint32_t k = 0; k < 5; ++k) Field<int32_t>(c.mem, entries + 4 * k) = -1;
	int32_t n = 0;
	for (uint32_t i = 0; i < player_slots; ++i) {
		const Player p = player(c, i);
		if (!in_game(c, p) || p.id() == 0) continue;
		if (alliances) {
			const int32_t a = alliance_of(c, depth, p);
			if (a != 0) {
				Field<int32_t> entry(c.mem, entries + 4 * u32(a));
				const int32_t e = entry;
				if (e != -1) {
					t.unknown_28()[u32(e)] += p.unknown_28();
					t.scores()[u32(e)] += truncated_score(c, depth, p);
					t.cultures()[u32(e)] += p.culture().total();
					if (the_game(c).flags() & point_games) t.victory_points()[u32(e)] += p.victory_points()[0];
					continue;
				}
				entry = n;
			}
		}
		t.players()[u32(n)] = static_cast<int32_t>(i);
		t.unknown_28()[u32(n)] = p.unknown_28();
		t.scores()[u32(n)] = truncated_score(c, depth, p);
		t.cultures()[u32(n)] = p.culture().total();
		if (the_game(c).flags() & point_games) t.victory_points()[u32(n)] = p.victory_points()[0];
		++n;
	}
	return t;
}

} // namespace civ3::history

CIV3_ADAPTER(game_turn_score, civ3::score::turn_score);
CIV3_ADAPTER(game_update_score_averages, civ3::score::update_averages);
CIV3_ADAPTER(game_culture_to_win, civ3::score::culture_to_win);
CIV3_ADAPTER(history_record_turn, civ3::history::record_turn);
CIV3_ADAPTER(history_rank_cities, civ3::history::rank_cities);
CIV3_ADAPTER(history_add_turn, civ3::history::add_turn);
CIV3_ADAPTER(history_construct_turn, civ3::history::construct_turn);
