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
using rc::Cpu;

uint32_t u32(int32_t n) { return static_cast<uint32_t>(n); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }

// The original clamps the damage after adding, and the remaining hit
// points after subtracting, both in 32 bits.
bool hit(Cpu& c, Unit u) {
	const int32_t damage = static_cast<int32_t>(u32(u.damage()) + 1);
	u.damage() = damage < 0 ? 0 : damage;
	const int32_t maximum = civ3::direct<civ3::units::max_hit_points>(c, u);
	return static_cast<int32_t>(u32(maximum) - u32(u.damage())) <= 0;
}

} // namespace

namespace civ3::fighter {

void finish_air_combat(Cpu& c, Fighter, Unit interceptor, Unit bomber, int32_t, int32_t, bool won) {
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	civ3::gaddr<const char> message = nullptr;
	Unit shown = interceptor;
	if (interceptor.owner() == screen) {
		message = won ? ::source_literals::str_air_intercept_success.ptr() : ::source_literals::str_air_intercept_failure.ptr();
	} else if (bomber.owner() == screen) {
		shown = bomber;
		message = won ? ::source_literals::str_air_intercepted.ptr() : ::source_literals::str_air_interceptor_destroyed.ptr();
	}
	if (message)
		civ3::direct<civ3::ui::main_screen_map_message>(c, civ3::the_main_screen(c), shown.x(),
			shown.y(), message, 0);
	const Unit winner = won ? interceptor : bomber;
	const Unit loser = won ? bomber : interceptor;
	direct<units::score_kill>(c, winner, loser, false);
	if (multiplayer(c))
		direct<net::despawn>(c, the_mp_object(c), loser.id(), winner.owner(), 0, 1, 0, 0);
	else
		civ3::direct<civ3::units::despawn>(c, loser, winner.owner(), false, true, false, false,
			false, false);
}

void air_combat(Cpu& c, Fighter f, Unit interceptor, Unit bomber, int32_t x, int32_t y) {
	if (direct<units::attack_strength>(c, interceptor) == 0 &&
	    direct<units::defence_strength>(c, bomber) == 0)
		return;
	bool won;
	for (;;) {
		const int32_t chance = direct<odds>(c, f, interceptor, bomber, false, true);
		const int32_t roll = direct<random::draw>(c, the_game(c).random(), 1024u);
		if (roll < chance) {
			if (hit(c, interceptor)) { won = false; break; }
		} else if (hit(c, bomber)) {
			won = true;
			break;
		}
	}
	if (!multiplayer(c)) {
		if (civ3::direct<civ3::ui::main_screen_watches_unit_at>(c,
			civ3::the_main_screen(c), x, y, bomber))
			direct<units::animate_air_combat>(c, bomber, x, y, interceptor, won);
		direct<finish_air_combat>(c, f, interceptor, bomber, x, y, won);
		return;
	}
	const int32_t owner = interceptor.owner();
	const int32_t screen = civ3::the_main_screen(c).screen_player();
	if (owner != screen) {
		if (!civ3::direct<civ3::net::is_multiplayer_host>(c)) return;
		const uint32_t id = civ3::player(c, u32(owner)).id();
		if (the_game(c).human_players() & (1u << (id & 31))) return;
	}
	direct<net::send_unit_action>(c, the_mp_object(c), interceptor.id(), 0, ~0u, won, 6, x, y, 0, bomber.id());
}

} // namespace civ3::fighter

CIV3_ADAPTER(fighter_air_combat, civ3::fighter::air_combat);
CIV3_ADAPTER(fighter_finish_air_combat, civ3::fighter::finish_air_combat);
