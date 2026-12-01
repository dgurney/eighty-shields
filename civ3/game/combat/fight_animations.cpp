// A battle's animations: the units facing each other or the attacker's
// advance, the defender's fortifying, the attacker's return and the attack
// of a bombarder, and a network game's queued fortifying.

#include "civ3/globals.h"
#include "civ3/game/interface.h"
#include "civ3/game/unit.h"
#include "civ3/engine/animation.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/map.h"
#include "civ3/exe_names.h"
#include "platform/timer.h"
#include "civ3/game/state.h"

namespace civ3 {

namespace {

using biq::UnitType;

void play(Unit* u, int32_t kind) {
	civ3::game::the_interface().play_unit(u, kind, 0);
}
bool complete(Animation* a) {
	return static_cast<uint8_t>(a->summary()->AnimationSummary::complete()) != 0;
}
bool type_has(civ3::GameState& rules_state, Unit* u, uint32_t ability) {
	return civ3::scenario::unit_type(rules_state, u->type)->has_ability(static_cast<int32_t>(ability));
}
// A unit's art has the animation of a kind.
bool art_has(Unit* u, int32_t kind) {
	return static_cast<uint8_t>(static_cast<civ3::UnitTypeArt*>(u->animation.info)->has(static_cast<uint32_t>(kind))) != 0;
}
void set_moving(Unit* u, bool moving) { civ3::game::unit_set_moving(u, static_cast<uint8_t>(moving)); }

// The map's pixels of a tile's x and y, before the animation's setters add
// half a tile.
int32_t pixel_x(int32_t x) { return static_cast<int32_t>(static_cast<uint32_t>(x) << 7) / 2; }
int32_t pixel_y(int32_t y) { return static_cast<int32_t>(static_cast<uint32_t>(y) << 6) / 2; }

constexpr int32_t walk = Animation::idle, fortify = Animation::fortify;

void queue_fortify(Unit* u, uint8_t flag_b) {
	const uint32_t now = platform::timer::milliseconds();
	mp::queue_animation(u->id, fortify, -1, now, ~0u, ~0u, ~0u, flag_b);
}

} // namespace

} // namespace civ3

// 0x004a51e0: Rotate units step-by-step toward combat facing.
void civ3::Fighter::animate_turn(civ3::GameState& rules_state, Unit* first, Unit* second, int32_t direction) {
	const auto ship = [&](Unit* u) { return civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea; };
	const auto wrapped = [](int32_t d, int32_t by, int32_t back) { return d + by <= 8 ? d + by : d + back; };
	const int32_t first_to = ship(first) ? wrapped(direction, 6, -2) : wrapped(direction, 7, -1);
	int32_t second_to = 0, second_steps = 0;
	bool first_up = false, second_up = false;
	// The steps from a direction to another, and whether they go up.
	const auto steps = [](int32_t from, int32_t to, bool& up) {
		int32_t n = from - to;
		if (n < 0) n += 8;
		if (n > 4) {
			up = true;
			n = 8 - n;
		}
		return n;
	};
	if (second) {
		second_to = ship(second) ? wrapped(direction, 2, -6) : wrapped(direction, 1, -7);
		second_steps = steps(second->animation.playing_direction, second_to, second_up);
	}
	const int32_t first_steps = steps(first->animation.playing_direction, first_to, first_up);
	// A step of a unit's facing from where its animation plays, round 1 to 8.
	const auto turn = [](Unit* u, int32_t to, bool up) {
		Animation* a = &u->animation;
		const int32_t from = a->playing_direction;
		if (from == to) return;
		a->direction = up ? (from + 1 > 8 ? from + 1 - 8 : from + 1) : (from - 1 == 0 ? 8 : from - 1);
	};
	for (int32_t i = 0; i < (first_steps > second_steps ? first_steps : second_steps); ++i) {
		turn(first, first_to, first_up);
		if (second) turn(second, second_to, second_up);
		civ3::game::the_interface().run_animations();
	}
}

// 0x004a4ee0: Face attacker and defender toward each other and fortify defender if applicable.
void civ3::Fighter::animate_face(civ3::GameState& rules_state, Unit* attacker, Unit* defender, int32_t) {
	Fighter* f = this;
	if (type_has(rules_state, attacker, UnitType::rotate_before_attack)) {
		if (type_has(rules_state, defender, UnitType::rotate_before_attack)) {
			f->animate_turn(rules_state, attacker, defender, f->attack_direction);
		} else {
			defender->animation.direction = f->defence_direction;
			f->animate_turn(rules_state, attacker, nullptr, f->attack_direction);
		}
	} else {
		attacker->animation.direction = f->attack_direction;
		if (type_has(rules_state, defender, UnitType::rotate_before_attack))
			f->animate_turn(rules_state, defender, nullptr, f->defence_direction);
		else
			defender->animation.direction = f->defence_direction;
	}
	if (civ3::scenario::unit_type(rules_state, attacker->type)->unit_class == UnitType::sea || civ3::scenario::unit_type(rules_state, defender->type)->unit_class == UnitType::sea ||
	    defender->state == Unit::fortified || !art_has(defender, fortify))
		return;
	if (civ3::net::is_multiplayer()) return queue_fortify(defender, 0);
	play(defender, fortify);
}

// 0x004a4be0: Advance attacker halfway toward defender's tile.
void civ3::Fighter::animate_advance(civ3::GameState& rules_state, Unit* attacker, Unit* defender) {
	Fighter* f = this;
	int32_t dx{};
	int32_t dy{};
	map::neighbor_offset(f->attack_direction, &dx, &dy);
	const int32_t ax = f->attacker_x, ay = f->attacker_y;
	const int32_t x = (pixel_x(ax) + pixel_x(ax + dx)) / 2;
	const int32_t y = (pixel_y(ay) + pixel_y(ay + dy)) / 2;
	Animation* a = &attacker->animation;
	a->set_target(x, y);
	a->queued_kind = walk;
	a->direction = f->attack_direction;
	if (!f->shows_battle(rules_state, attacker, defender, true)) {
		a->set_position(x, y);
		civ3::game::the_interface().run_animations();
		return;
	}
	set_moving(attacker, true);
	if (defender->state != Unit::fortified && art_has(defender, fortify)) {
		if (civ3::net::is_multiplayer()) {
			queue_fortify(defender, 1);
		} else {
			play(defender, fortify);
			defender->animation.queued_kind = walk;
		}
	}
	while (!complete(a)) {
		civ3::game::the_interface().run_animations();
		civ3::net::is_multiplayer();
	}
}

// 0x004a8240: Begin combat animation (ranged facing or melee advance).
void civ3::Fighter::animate_start(civ3::GameState& rules_state, Unit* attacker, Unit* defender) {
	Fighter* f = this;
	if (attacker->has_ability(rules_state, UnitType::ranged_attack_animations) &&
	    defender->has_ability(rules_state, UnitType::ranged_attack_animations) && !f->attacker_may_retreat) {
		f->animate_face(rules_state, attacker, defender, f->attack_direction);
		f->unknown_0b = 0;
	} else {
		attacker->animation.direction = f->attack_direction;
		defender->animation.direction = f->defence_direction;
		f->animate_advance(rules_state, attacker, defender);
		f->unknown_0b = 1;
	}
	if (!f->shows_battle(rules_state, attacker, defender, true)) return;
	const auto fighting = [](Unit* u) {
		const int32_t kind = u->animation.kind;
		return kind == 3 || kind == 4 || kind == 5;
	};
	if (!fighting(defender)) defender->animation.queued_kind = Animation::attack;
	if (!fighting(attacker)) attacker->animation.queued_kind = fortify;
	if (!civ3::net::is_multiplayer()) civ3::game::the_interface().wait(650, 0);
	attacker->animation.queued_kind = Animation::attack;
}

// 0x004a4b30: Walk attacker back to its own tile.
void civ3::Fighter::animate_end(civ3::GameState& rules_state, Unit* u) {
	Fighter* f = this;
	const int32_t x = pixel_x(f->attacker_x), y = pixel_y(f->attacker_y);
	Animation* a = &u->animation;
	a->set_target(x, y);
	a->direction = f->defence_direction;
	if (!f->shows_battle(rules_state, u, static_cast<Unit*>(f->defender), true)) {
		a->set_position(x, y);
		civ3::game::the_interface().run_animations();
		return;
	}
	a->queued_kind = walk;
	set_moving(u, true);
	while (!complete(a)) {
		civ3::game::the_interface().run_animations();
		civ3::net::is_multiplayer();
	}
}

// 0x005c8180: Play a bombarder's attack animation facing `direction`.
void civ3::Unit::play_attack_animation(civ3::GameState& rules_state, int32_t direction) {
	Unit* u = this;
	Animation* a = &u->animation;
	if (static_cast<uint8_t>(a->show_attack_once())) return;
	civ3::game::the_interface().set_animating(true);
	const int32_t army = u->army_type(rules_state);
	const auto rotates = [&](int32_t type) {
		return rules_state.scenario.unit_types[type].has_ability(static_cast<int32_t>(biq::UnitType::rotate_before_attack));
	};
	if (army != -1 ? rotates(u->type) || rotates(army) : rotates(u->type))
		rules_state.scenario.fighter.animate_turn(rules_state, u, nullptr, direction);
	else
		a->direction = direction;
	biq::UnitType* type = &rules_state.scenario.unit_types[u->type];
	if (type->unit_class != biq::UnitType::sea)
		civ3::game::the_interface().play_unit(u, Animation::fortify, 0);
	civ3::game::the_interface().play_unit(u, Animation::attack, 0);
	a->queued_kind = Animation::idle;
	civ3::game::the_interface().run_animations();
	civ3::game::the_interface().set_animating(false);
}

// 0x005cd490: Update multiplayer readiness and queue fortify animation if needed.
void civ3::Unit::set_network_ready(bool ready) {
	Unit* u = this;
	u->network_ready = ready;
	if (!ready || u->state != Unit::fortified || !static_cast<uint8_t>(civ3::net::is_multiplayer())) return;
	if (mp::animation_queued(u->id) || mp::move_queued(u->id)) return;
	const uint32_t now = platform::timer::milliseconds();
	mp::queue_animation(u->id, Animation::fortify, -1, now);
}

