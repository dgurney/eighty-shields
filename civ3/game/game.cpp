// Game object queries, integer clamp, and LCG random number generator.

#include "civ3/crt/runtime.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/clamp.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/state.h"

#include <climits>

namespace {

constexpr uint32_t rng_multiplier = 0x41C64E6D, rng_increment = 0x3039;

uint32_t rng_advance(civ3::Random* rng) {
	rng->state = rng->state * rng_multiplier + rng_increment;
	return rng->state >> 16 & 0x7FFF;
}

} // namespace

// Signed clamp; when high < low, low wins to match original branch order.
int32_t civ3::clamp_int(int32_t value, int32_t low, int32_t high) {
	if (high < low || value < low) return low;
	if (value > high) return high;
	return value;
}

double civ3::Random::step() {
	Random* rng = this;
	return rng_advance(rng) * 0x1p-15;
}

int32_t civ3::Random::draw(uint32_t limit) {
	Random* rng = this;
	limit &= 0xFFFF;
	return civ3::ftol(rng->step() * static_cast<double>(limit));
}

int32_t civ3::Game::wonder_city(int32_t building) {
	Game* g = this;
	return g->wonder_cities[building];
}

namespace civ3::game {

int32_t year_to_turn(civ3::GameState& rules_state, int32_t year) {
	biq::GameSetup* setup = &rules_state.scenario.game_setup;
	if (setup->base_time_unit != 0) return -1;
	auto left = static_cast<int32_t>(static_cast<uint32_t>(year) - static_cast<uint32_t>(setup->start_year));
	if (left < 0) return -1;
	uint32_t turns = 0;
	for (uint32_t k = 0; k < 7; ++k) {
		const int32_t part = setup->turns_per_timescale_part[k], per_turn = setup->time_units_per_turn[k];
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

} // namespace civ3::game

void civ3::Game::set_wonder_city(int32_t building, int32_t city) {
	Game* g = this;
	g->wonder_cities[building] = city;
}

void civ3::Game::set_wonder_built(int32_t building, uint8_t built) {
	Game* g = this;
	g->wonders_built[building] = built;
}

uint8_t civ3::Game::wonder_built(int32_t building) {
	Game* g = this;
	return g->wonders_built[building];
}

// Checks bit 0 (>8 civs) and bit 1 (custom scenario rules, inlined 0x0059b680).
bool civ3::Game::has_setup_kind(civ3::GameState& rules_state, uint8_t kinds) {
	bool has = false;
	if ((kinds & 1) && rules_state.scenario.map.civ_count > 8) has = true;
	Scenario* s = &rules_state.scenario;
	if ((kinds & 2) && !(s->loaded && s->rules_kind && s->default_rules_kind == s->rules_kind)) has = true;
	return has;
}

bool civ3::Game::has_debug_bit(uint32_t bits) {
	Game* self = this;
	if (net::is_multiplayer()) self->debug_bits &= ~0xcu;
	return (self->debug_bits & bits) == bits;
}

uint32_t civ3::Game::preferences_for(int32_t unit_class) {
	Game* g = this;
	uint32_t prefs = g->preferences;
	if (!net::is_single_player() && unit_class == 2) prefs &= 0xfe7ff80fu;
	return prefs;
}

void civ3::Game::ai_diplomacy(civ3::GameState& rules_state) {
	Game* g = &rules_state.game;
	int32_t last = g->last_player;
	const int32_t turn = g->turn;
	if (last == 0 || (turn == INT32_MIN && last == -1)) divide_error("Game::ai_diplomacy");
	const int32_t start = turn % last;
	for (int32_t i = 0; i < last; ++i) {
		const int32_t sum = static_cast<int32_t>(static_cast<uint32_t>(i) + static_cast<uint32_t>(start));
		if (sum == INT32_MIN && last == -1) divide_error("Game::ai_diplomacy");
		Player* p = &rules_state.players[sum % last + 1];
		const uint32_t bit = 1u << (static_cast<uint32_t>(p->id) & 31);
		if ((g->player_bits & bit) && !(g->human_players & bit)) {
			p->negotiate_all(rules_state);
			last = g->last_player;
		}
	}
}

int32_t civ3::Game::ai_trade_margin(civ3::GameState& rules_state) {
	Game* g = this;
	return rules_state.scenario.difficulties[static_cast<uint32_t>(g->difficulty)].ai_trade_rate;
}

civ3::game::Order civ3::Date::compare_founding(Date* b) {
	Date* a = this;
	const auto year = [](Date* date) { return date->year ? date->year : 1; };
	const auto next = [](int32_t v) { return static_cast<int32_t>(static_cast<uint32_t>(v) + 1); };
	const bool same_year = year(a) == year(b);
	switch (a->unit) {
	case Date::years:
		if (year(a) < year(b)) return game::Order::earlier;
		return same_year ? game::Order::same : game::Order::later;
	case Date::months:
		if (year(a) < year(b) || (same_year && next(a->month) < next(b->month))) return game::Order::earlier;
		return same_year && next(a->month) == next(b->month) ? game::Order::same : game::Order::later;
	case Date::weeks: return same_year ? game::Order::earlier : game::Order::later;
	default: return game::Order::later;
	}
}

