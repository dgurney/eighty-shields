// The game object's queries (civ3/include/civ3/game/game.h).

#include "civ3/game/biq/game_rules.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"

#include <climits>

namespace civ3::game {

// The original reads the array without checking the index.
int32_t wonder_city(Game g, int32_t building) {
	return g.wonder_cities()[static_cast<uint32_t>(building)];
}

int32_t year_to_turn(int32_t year) {
	const biq::GameSetup setup = civ3::the_scenario().game_setup();
	if (setup.base_time_unit() != 0) return -1;
	auto left = static_cast<int32_t>(static_cast<uint32_t>(year) - static_cast<uint32_t>(setup.start_year().get()));
	if (left < 0) return -1;
	uint32_t turns = 0;
	for (uint32_t k = 0; k < 7; ++k) {
		const int32_t part = setup.turns_per_timescale_part()[k], per_turn = setup.time_units_per_turn()[k];
		const auto years = static_cast<int32_t>(static_cast<uint32_t>(part) * static_cast<uint32_t>(per_turn));
		if (left < years) {
			if (per_turn == 0 || (left == INT32_MIN && per_turn == -1)) divide_error("year_to_turn");
			return left / per_turn;
		}
		left = static_cast<int32_t>(static_cast<uint32_t>(left) - static_cast<uint32_t>(years));
		turns += static_cast<uint32_t>(part);
	}
	return static_cast<int32_t>(static_cast<uint32_t>(left) + turns);
}

void set_wonder_city(Game g, int32_t building, int32_t city) {
	g.wonder_cities()[static_cast<uint32_t>(building)] = city;
}

void set_wonder_built(Game g, int32_t building, uint8_t built) {
	g.wonders_built()[static_cast<uint32_t>(building)] = built;
}

uint8_t wonder_built(Game g, int32_t building) {
	return g.wonders_built()[static_cast<uint32_t>(building)];
}

// A scenario's rules of its own are any but the default rules it has, as
// the load sequence loaded them last (0x0059b680, which the original
// inlines; civ3/game/biq/scenario_file.cpp's default_rules_loaded).
bool has_setup_kind(Game, uint8_t kinds) {
	bool has = false;
	if ((kinds & 1) && the_map().civ_count() > 8) has = true;
	const Scenario s = the_scenario();
	if ((kinds & 2) && !(s.loaded() && s.rules_kind() && s.default_rules_kind() == s.rules_kind())) has = true;
	return has;
}

bool has_debug_bit(Game self, uint32_t bits) {
	if (net::is_multiplayer()) self.debug_bits() &= ~0xcu;
	return (self.debug_bits() & bits) == bits;
}

// The preferences' bits that an air unit's battle in a network game leaves
// out.
uint32_t preferences_for(Game g, int32_t unit_class) {
	uint32_t prefs = g.preferences();
	if (!net::is_single_player() && unit_class == 2) prefs &= 0xfe7ff80fu;
	return prefs;
}

// The players by index, from 1: the turn's place among the last player's
// indices starts the round, and each player in the game that no person
// plays negotiates. A last player of 0 divides by zero, as the original's
// first division does; a game always has a player besides the barbarians.
void ai_diplomacy(Game) {
	const Game g = the_game();
	int32_t last = g.last_player();
	const int32_t turn = g.turn();
	if (last == 0 || (turn == INT32_MIN && last == -1)) divide_error("game_ai_diplomacy");
	const int32_t start = turn % last;
	for (int32_t i = 0; i < last; ++i) {
		const int32_t sum = static_cast<int32_t>(static_cast<uint32_t>(i) + static_cast<uint32_t>(start));
		if (sum == INT32_MIN && last == -1) divide_error("game_ai_diplomacy");
		const Player p = the_players()[static_cast<uint32_t>(sum % last + 1)];
		const uint32_t bit = 1u << (static_cast<uint32_t>(p.id().get()) & 31);
		if ((g.player_bits() & bit) && !(g.human_players() & bit)) {
			players::negotiate_all(p);
			last = g.last_player();
		}
	}
}

// The original reads the record without checking the index.
int32_t ai_trade_margin(Game g) {
	return civ3::the_scenario().difficulties()[static_cast<uint32_t>(g.difficulty().get())].ai_trade_rate();
}

Order compare_founding(const Date& a, const Date& b) {
	const auto year = [](const Date& date) { return date.year() ? date.year().get() : 1; };
	// The months and weeks are compared one up, wrapping as the original's do.
	const auto next = [](int32_t v) { return static_cast<int32_t>(static_cast<uint32_t>(v) + 1); };
	const bool same_year = year(a) == year(b);
	switch (a.unit()) {
	case Date::years:
		if (year(a) < year(b)) return Order::earlier;
		return same_year ? Order::same : Order::later;
	case Date::months:
		if (year(a) < year(b) || (same_year && next(a.month()) < next(b.month()))) return Order::earlier;
		return same_year && next(a.month()) == next(b.month()) ? Order::same : Order::later;
	case Date::weeks: return same_year ? Order::earlier : Order::later;
	default: return Order::later;
	}
}

} // namespace civ3::game

