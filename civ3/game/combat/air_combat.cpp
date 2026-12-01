// Air interception combat and AI tile vulnerability estimation.

#include "civ3/exe_names.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/unit.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <cstdint>

namespace {
namespace source_literals {

CIV3_STRING(str_air_intercept_failure, "AIRINTERCEPTFAILURE");
CIV3_STRING(str_air_intercept_success, "AIRINTERCEPTSUCCESS");
CIV3_STRING(str_air_intercepted, "AIRINTERCEPTED");
CIV3_STRING(str_air_interceptor_destroyed, "AIRINTERCEPTORDESTROYED");

} // namespace source_literals

using civ3::Unit;

bool hit(civ3::GameState& rules_state, Unit* u) {
	const int32_t damage = static_cast<int32_t>(static_cast<uint32_t>(u->damage) + 1);
	u->damage = damage < 0 ? 0 : damage;
	const int32_t maximum = u->max_hit_points(rules_state);
	return static_cast<int32_t>(static_cast<uint32_t>(maximum) - static_cast<uint32_t>(u->damage)) <= 0;
}

int32_t hit_points(civ3::GameState& rules_state, Unit* u) {
	const int32_t maximum = u->max_hit_points(rules_state);
	const int32_t left = static_cast<int32_t>(static_cast<uint32_t>(maximum) - static_cast<uint32_t>(u->damage));
	return std::clamp(left, 0, 9999);
}

// Chance of `hits` successes before `losses` failures (both <= 16).
// Keep per-term integer truncation to match AI attack selection.
int32_t series(int32_t hits, int32_t losses, int32_t chance) {
	int64_t probability = 1024, combinations = 1;
	uint32_t total = 0;
	for (int32_t lost = 0; lost < losses; ++lost) {
		if (lost == 0) {
			for (int32_t h = 0; h < hits; ++h) probability = probability * chance / 1024;
		} else {
			combinations = combinations * (hits - 1 + lost) / lost;
			probability = probability * (1024 - chance) / 1024;
		}
		total += static_cast<uint32_t>(probability * combinations);
	}
	return static_cast<int32_t>(total);
}

} // namespace

void civ3::Fighter::finish_air_combat(civ3::GameState& rules_state, Unit* interceptor, Unit* bomber, int32_t, int32_t, bool won) {
	const int32_t screen = civ3::game::the_interface().screen_player();
	const char* message = nullptr;
	Unit* shown = interceptor;
	if (interceptor->owner == screen) {
		message = won ? ::source_literals::str_air_intercept_success.ptr() : ::source_literals::str_air_intercept_failure.ptr();
	} else if (bomber->owner == screen) {
		shown = bomber;
		message = won ? ::source_literals::str_air_intercepted.ptr() : ::source_literals::str_air_interceptor_destroyed.ptr();
	}
	if (message)
		civ3::game::the_interface().map_message(shown->x, shown->y, message, 0);
	Unit* winner = won ? interceptor : bomber;
	Unit* loser = won ? bomber : interceptor;
	winner->score_kill(rules_state, loser, false);
	if (civ3::net::is_multiplayer())
		the_mp_object().MpObject::despawn(loser->id, winner->owner, 0, 1, 0, 0);
	else
		loser->despawn(rules_state, winner->owner, false, true, false, false, false, false);
}

void civ3::Fighter::air_combat(civ3::GameState& rules_state, Unit* interceptor, Unit* bomber, int32_t x, int32_t y) {
	Fighter* f = this;
	if (interceptor->attack_strength(rules_state) == 0 &&
	    bomber->defence_strength(rules_state) == 0)
		return;
	bool won;
	for (;;) {
		const int32_t chance = f->odds(rules_state, interceptor, bomber, false, true);
		const int32_t roll = rules_state.game.random.draw(1024u);
		if (roll < chance) {
			if (hit(rules_state, interceptor)) { won = false; break; }
		} else if (hit(rules_state, bomber)) {
			won = true;
			break;
		}
	}
	if (!civ3::net::is_multiplayer()) {
		if (civ3::game::the_interface().watches(x, y, bomber))
			bomber->animate_air_combat(rules_state, x, y, interceptor, won);
		f->finish_air_combat(rules_state, interceptor, bomber, x, y, won);
		return;
	}
	const int32_t owner = interceptor->owner;
	const int32_t screen = civ3::game::the_interface().screen_player();
	if (owner != screen) {
		if (!civ3::net::is_multiplayer_host()) return;
		const uint32_t id = civ3::player(rules_state, owner)->id;
		if (rules_state.game.human_players & (1u << (id & 31))) return;
	}
	the_mp_object().MpObject::send_unit_action(interceptor->id, 0, ~0u, won, 6, x, y, 0, bomber->id);
}

int32_t civ3::Fighter::eval_tile_vulnerability(civ3::GameState& rules_state, Unit* attacker, int32_t x, int32_t y) {
	Fighter* f = this;
	f->attack_direction = -1;
	f->attacker_x = attacker->x;
	f->attacker_y = attacker->y;
	f->defender_x = x;
	f->defender_y = y;
	f->attacker = attacker;
	Unit* defender = f->choose_defender(rules_state, x, y);
	f->defender = defender;
	if (!defender) return 1024;

	int32_t defending = hit_points(rules_state, defender);
	int32_t attacking = hit_points(rules_state, attacker);
	const int32_t chance = f->odds(rules_state, attacker, defender, false, false);
	Unit* bombarder = f->defensive_bombarder(rules_state, attacker, defender);
	const int32_t bombard_damage = bombarder &&
	                                     1024 - f->odds(rules_state, bombarder, attacker, true, true) >= 512
	                                 ? 1 : 0;
	attacking = std::max(attacking - bombard_damage, 1);

	if (attacking < defending) {
		if (defending > 16) {
			attacking = attacking * 16 / defending;
			defending = 16;
		}
		return series(defending, attacking, 1024 - chance);
	}
	if (attacking > 16) {
		defending = defending * 16 / attacking;
		attacking = 16;
	}
	return 1024 - series(attacking, defending, chance);
}

