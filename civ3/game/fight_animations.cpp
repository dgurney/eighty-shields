// A battle's animations: the units facing each other or the attacker's
// advance, the defender's fortifying, the attacker's return and the attack
// of a bombarder, and a network game's queued fortifying.

#include "civ3/guest/frame.h"
#include "civ3/game/native/unit_life.h"
#include "civ3/engine/native/animation.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/animator.h"
#include "civ3/engine/animation.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/fighter.h"
#include "civ3/game/map.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "platform/timer.h"

namespace civ3 {

namespace {

using biq::UnitType;
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()) != 0; }
void run() { civ3::ui::animator_run(civ3::the_animator()); }
void play(Unit u, int32_t kind) {
	civ3::ui::animator_play_unit(civ3::the_animator(), u, kind, 0);
}
bool complete(Animation a) {
	return static_cast<uint8_t>(civ3::engine::animation_complete(a.summary())) != 0;
}
UnitType type_of(Unit u) { return civ3::the_scenario().unit_types()[u32(u.type())]; }
bool type_has(Unit u, uint32_t ability) {
	return biq::unit_type::has_ability(type_of(u), static_cast<int32_t>(ability));
}
// A unit's art has the animation of a kind.
bool art_has(Unit u, int32_t kind) {
	return static_cast<uint8_t>(civ3::engine::unit_type_art_has(civ3::UnitTypeArt(u.animation().info().get().as<civ3::UnitTypeArt>()), u32(kind))) != 0;
}
void set_moving(Unit u, bool moving) { civ3::game::unit_set_moving(u, static_cast<uint8_t>(moving)); }

// The map's pixels of a tile's x and y, before the animation's setters add
// half a tile.
int32_t pixel_x(int32_t x) { return static_cast<int32_t>(u32(x) << 7) / 2; }
int32_t pixel_y(int32_t y) { return static_cast<int32_t>(u32(y) << 6) / 2; }

// The kinds the battle's animations queue (animation 4's folded setter of
// its dword at 8, method_set_dword_at_8, on the summary) and play.
constexpr int32_t walk = Animation::idle, fortify = Animation::fortify;

// The fortifying a network game queues for the other players: of the unit
// of an id, for all of them.
void queue_fortify(Unit u, uint8_t flag_b) {
	const uint32_t now = platform::timer::milliseconds();
	mp::queue_animation(u.id(), fortify, -1, now, ~0u, ~0u, ~0u, flag_b);
}

} // namespace

} // namespace civ3

namespace civ3::fighter {

// The units' turn toward a battle (0x004a51e0): `first` to face the
// direction a quarter or an eighth (a ship) of the way round from it, and
// `second` (or none) the other way, each a step at a time from the direction
// its animation plays in, the shorter way round, the animator run after each
// step until both face it.
void animate_turn(Fighter, Unit first, Unit second, int32_t direction) {
	const auto ship = [&](Unit u) { return type_of(u).unit_class() == UnitType::sea; };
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
		second_steps = steps(second.animation().unknown_20(), second_to, second_up);
	}
	const int32_t first_steps = steps(first.animation().unknown_20(), first_to, first_up);
	// A step of a unit's facing from where its animation plays, round 1 to 8.
	const auto turn = [](Unit u, int32_t to, bool up) {
		const Animation a = u.animation();
		const int32_t from = a.unknown_20();
		if (from == to) return;
		a.direction() = up ? (from + 1 > 8 ? from + 1 - 8 : from + 1) : (from - 1 == 0 ? 8 : from - 1);
	};
	for (int32_t i = 0; i < (first_steps > second_steps ? first_steps : second_steps); ++i) {
		turn(first, first_to, first_up);
		if (second) turn(second, second_to, second_up);
		run();
	}
}

// The units facing each other before a battle of units that turn before an
// attack (0x004a4ee0), the attacker toward the defender and the defender
// back, each turned (animate_turn) where its type turns or set facing at
// once; then, but at sea or for a fortified defender, the defender's
// fortifying where its art has it: queued for a network game, else played.
void animate_face(Fighter f, Unit attacker, Unit defender, int32_t) {
	if (type_has(attacker, UnitType::rotate_before_attack)) {
		if (type_has(defender, UnitType::rotate_before_attack)) {
			animate_turn(f, attacker, defender, f.attack_direction());
		} else {
			defender.animation().direction() = f.defence_direction();
			animate_turn(f, attacker, Unit(0), f.attack_direction());
		}
	} else {
		attacker.animation().direction() = f.attack_direction();
		if (type_has(defender, UnitType::rotate_before_attack))
			animate_turn(f, defender, Unit(0), f.defence_direction());
		else
			defender.animation().direction() = f.defence_direction();
	}
	if (type_of(attacker).unit_class() == UnitType::sea || type_of(defender).unit_class() == UnitType::sea ||
	    defender.state() == Unit::fortified || !art_has(defender, fortify))
		return;
	if (multiplayer()) return queue_fortify(defender, 0);
	play(defender, fortify);
}

// The attacker's advance to the edge of its tile toward the defender
// (0x004a4be0), where the screen shows the battle, and the defender's
// fortifying there but for a fortified one, where its art has it: queued
// for a network game (with its byte at 0x1e268 set), else played and then
// walking; then the animator run until the advance is complete. Where the
// screen does not show it, the attacker is put there at once.
void animate_advance(Fighter f, Unit attacker, Unit defender) {
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	map::neighbor_offset(f.attack_direction(), dx.ptr(), dy.ptr());
	const int32_t ax = f.attacker_x(), ay = f.attacker_y();
	const int32_t x = (pixel_x(ax) + pixel_x(ax + dx)) / 2;
	const int32_t y = (pixel_y(ay) + pixel_y(ay + dy)) / 2;
	const Animation a = attacker.animation();
	animations::set_target(a, x, y);
	a.queued_kind() = walk;
	a.direction() = f.attack_direction();
	if (!shows_battle(f, attacker, defender, true)) {
		civ3::engine::animation_set_position(a, x, y);
		run();
		return;
	}
	set_moving(attacker, true);
	if (defender.state() != Unit::fortified && art_has(defender, fortify)) {
		if (multiplayer()) {
			queue_fortify(defender, 1);
		} else {
			play(defender, fortify);
			defender.animation().queued_kind() = walk;
		}
	}
	while (!complete(a)) {
		run();
		multiplayer();
	}
}

// A battle's start (0x004a8240): units of ranged attacks both face each
// other where the attacker may not retreat (unknown_0b cleared), else the
// attacker advances (set); then where the screen shows the battle, the
// defender attacks and the attacker fortifies but where either is attacking
// or dying already, a pause outside a network game, and the attacker
// attacks.
void animate_start(Fighter f, Unit attacker, Unit defender) {
	if (units::has_ability(attacker, UnitType::ranged_attack_animations) &&
	    units::has_ability(defender, UnitType::ranged_attack_animations) && !f.attacker_may_retreat()) {
		animate_face(f, attacker, defender, f.attack_direction());
		f.unknown_0b() = 0;
	} else {
		attacker.animation().direction() = f.attack_direction();
		defender.animation().direction() = f.defence_direction();
		animate_advance(f, attacker, defender);
		f.unknown_0b() = 1;
	}
	if (!shows_battle(f, attacker, defender, true)) return;
	const auto fighting = [](Unit u) {
		const int32_t kind = u.animation().kind();
		return kind == 3 || kind == 4 || kind == 5;
	};
	if (!fighting(defender)) defender.animation().queued_kind() = Animation::attack;
	if (!fighting(attacker)) attacker.animation().queued_kind() = fortify;
	if (!multiplayer()) civ3::ui::animator_wait(civ3::the_animator(), 650, 0);
	attacker.animation().queued_kind() = Animation::attack;
}

// A battle's end for the attacker (0x004a4b30): its walk back to its tile,
// facing the defence's direction, the animator run until it is there where
// the screen shows the battle, else put there at once.
void animate_end(Fighter f, Unit u) {
	const int32_t x = pixel_x(f.attacker_x()), y = pixel_y(f.attacker_y());
	const Animation a = u.animation();
	animations::set_target(a, x, y);
	a.direction() = f.defence_direction();
	if (!shows_battle(f, u, Unit(f.defender().get()), true)) {
		civ3::engine::animation_set_position(a, x, y);
		run();
		return;
	}
	a.queued_kind() = walk;
	set_moving(u, true);
	while (!complete(a)) {
		run();
		multiplayer();
	}
}

} // namespace civ3::fighter

namespace civ3::units {

// A bombarder's attack facing `direction` (0x005c8180), but for a unit
// whose attack is shown only once: turned (fighter::animate_turn) where its
// type or its army's turns before an attack, else set facing; its
// fortifying first but for a ship, then its attack, and the animator run
// once it walks again.
void play_attack_animation(Unit u, int32_t direction) {
	const Animation a = u.animation();
	if (static_cast<uint8_t>(civ3::engine::animation_show_attack_once(a))) return;
	civ3::the_animator().animating() = 1;
	const int32_t army = army_type(u);
	const auto rotates = [&](int32_t type) {
		return biq::unit_type::has_ability(civ3::the_scenario().unit_types()[u32(type)], static_cast<int32_t>(biq::UnitType::rotate_before_attack));
	};
	if (army != -1 ? rotates(u.type()) || rotates(army) : rotates(u.type()))
		fighter::animate_turn(the_fighter(), u, Unit(0), direction);
	else
		a.direction() = direction;
	const biq::UnitType type = civ3::the_scenario().unit_types()[u32(u.type())];
	if (type.unit_class() != biq::UnitType::sea)
		civ3::ui::animator_play_unit(civ3::the_animator(), u, Animation::fortify, 0);
	civ3::ui::animator_play_unit(civ3::the_animator(), u, Animation::attack, 0);
	a.queued_kind() = Animation::idle;
	civ3::ui::animator_run(civ3::the_animator());
	civ3::the_animator().animating() = 0;
}

// The unit ready to act in a network game or not (0x005cd490), and a
// fortified unit made ready there has its fortifying queued for the other
// players, but where an animation or a move of it is queued already.
void set_network_ready(Unit u, bool ready) {
	u.network_ready() = ready;
	if (!ready || u.state() != Unit::fortified || !static_cast<uint8_t>(civ3::net::is_multiplayer())) return;
	if (mp::animation_queued(u.id()) || mp::move_queued(u.id())) return;
	const uint32_t now = platform::timer::milliseconds();
	mp::queue_animation(u.id(), Animation::fortify, -1, now);
}

} // namespace civ3::units

