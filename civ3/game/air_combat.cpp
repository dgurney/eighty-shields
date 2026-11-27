// Interceptions: the fighter and bomber use the same
// round odds as an ordinary battle, without its terrain bonuses.

#include "civ3/guest/override.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/unit.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/net/senders.h"

namespace {
namespace source_literals {

CIV3_STRING(str_air_intercept_failure, "AIRINTERCEPTFAILURE");
CIV3_STRING(str_air_intercept_success, "AIRINTERCEPTSUCCESS");
CIV3_STRING(str_air_intercepted, "AIRINTERCEPTED");
CIV3_STRING(str_air_interceptor_destroyed, "AIRINTERCEPTORDESTROYED");

} // namespace source_literals
} // namespace

namespace {

using civ3::Field;
using civ3::Unit;
uint32_t u32(int32_t n) { return static_cast<uint32_t>(n); }
bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }

// The original clamps the damage after adding, and the remaining hit
// points after subtracting, both in 32 bits.
bool hit(Unit u) {
	const int32_t damage = static_cast<int32_t>(u32(u.damage()) + 1);
	u.damage() = damage < 0 ? 0 : damage;
	const int32_t maximum = civ3::units::max_hit_points(u);
	return static_cast<int32_t>(u32(maximum) - u32(u.damage())) <= 0;
}

} // namespace

namespace civ3::fighter {

void finish_air_combat(Fighter, Unit interceptor, Unit bomber, int32_t, int32_t, bool won) {
	const int32_t screen = civ3::the_main_screen().screen_player();
	civ3::gaddr<const char> message = nullptr;
	Unit shown = interceptor;
	if (interceptor.owner() == screen) {
		message = won ? ::source_literals::str_air_intercept_success.ptr() : ::source_literals::str_air_intercept_failure.ptr();
	} else if (bomber.owner() == screen) {
		shown = bomber;
		message = won ? ::source_literals::str_air_intercepted.ptr() : ::source_literals::str_air_interceptor_destroyed.ptr();
	}
	if (message)
		civ3::ui::main_screen_map_message(civ3::the_main_screen(), shown.x(), shown.y(), message, 0);
	const Unit winner = won ? interceptor : bomber;
	const Unit loser = won ? bomber : interceptor;
	units::score_kill(winner, loser, false);
	if (multiplayer())
		net::despawn(the_mp_object(), loser.id(), winner.owner(), 0, 1, 0, 0);
	else
		civ3::units::despawn(loser, winner.owner(), false, true, false, false, false, false);
}

void air_combat(Fighter f, Unit interceptor, Unit bomber, int32_t x, int32_t y) {
	if (units::attack_strength(interceptor) == 0 &&
	    units::defence_strength(bomber) == 0)
		return;
	bool won;
	for (;;) {
		const int32_t chance = odds(f, interceptor, bomber, false, true);
		const int32_t roll = random::draw(the_game().random(), 1024u);
		if (roll < chance) {
			if (hit(interceptor)) { won = false; break; }
		} else if (hit(bomber)) {
			won = true;
			break;
		}
	}
	if (!multiplayer()) {
		if (civ3::ui::main_screen_watches_unit_at(civ3::the_main_screen(), x, y, bomber))
			units::animate_air_combat(bomber, x, y, interceptor, won);
		finish_air_combat(f, interceptor, bomber, x, y, won);
		return;
	}
	const int32_t owner = interceptor.owner();
	const int32_t screen = civ3::the_main_screen().screen_player();
	if (owner != screen) {
		if (!civ3::net::is_multiplayer_host()) return;
		const uint32_t id = civ3::player(u32(owner)).id();
		if (the_game().human_players() & (1u << (id & 31))) return;
	}
	net::send_unit_action(the_mp_object(), interceptor.id(), 0, ~0u, won, 6, x, y, 0, bomber.id());
}

} // namespace civ3::fighter

