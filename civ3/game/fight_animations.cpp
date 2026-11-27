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
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool multiplayer(Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)) != 0; }
void run(Cpu& c, uint32_t depth) { civ3::direct_at<civ3::ui::animator_run>(c, depth,
	civ3::the_animator(c)); }
void play(Cpu& c, uint32_t depth, Unit u, int32_t kind) {
	civ3::direct_at<civ3::ui::animator_play_unit>(c, depth, civ3::the_animator(c),
		u, kind, 0);
}
bool complete(Cpu& c, uint32_t depth, Animation a) {
	return static_cast<uint8_t>(civ3::direct_at<civ3::engine::animation_complete>(c, depth,
		a.summary())) != 0;
}
UnitType type_of(const Cpu& c, Unit u) { return civ3::the_scenario(c).unit_types()[u32(u.type())]; }
bool type_has(Cpu& c, uint32_t depth, Unit u, uint32_t ability) {
	return direct_at<biq::unit_type::has_ability>(c, depth, type_of(c, u), static_cast<int32_t>(ability));
}
// A unit's art has the animation of a kind.
bool art_has(Cpu& c, uint32_t depth, Unit u, int32_t kind) {
	return static_cast<uint8_t>(civ3::direct_at<civ3::engine::unit_type_art_has>(c, depth,
		civ3::UnitTypeArt(c, u.animation().info().get().as<civ3::UnitTypeArt>()), u32(kind))) != 0;
}
void set_moving(Cpu& c, uint32_t depth, Unit u, bool moving) { civ3::direct_at<civ3::game::unit_set_moving>(c,
	depth, u, static_cast<uint8_t>(moving)); }

// The map's pixels of a tile's x and y, before the animation's setters add
// half a tile.
int32_t pixel_x(int32_t x) { return static_cast<int32_t>(u32(x) << 7) / 2; }
int32_t pixel_y(int32_t y) { return static_cast<int32_t>(u32(y) << 6) / 2; }

// The kinds the battle's animations queue (animation 4's folded setter of
// its dword at 8, method_set_dword_at_8, on the summary) and play.
constexpr int32_t walk = Animation::idle, fortify = Animation::fortify;

// The fortifying a network game queues for the other players: of the unit
// of an id, for all of them.
void queue_fortify(Cpu& c, uint32_t depth, Unit u, uint8_t flag_b) {
	const uint32_t now = platform_at<platform::timer::milliseconds>(c, depth);
	mp::queue_animation(c, u.id(), fortify, -1, now, ~0u, ~0u, ~0u, flag_b);
}

} // namespace

} // namespace civ3

namespace civ3::fighter {

// The units' turn toward a battle (0x004a51e0): `first` to face the
// direction a quarter or an eighth (a ship) of the way round from it, and
// `second` (or none) the other way, each a step at a time from the direction
// its animation plays in, the shorter way round, the animator run after each
// step until both face it.
void animate_turn(Cpu& c, Fighter, Unit first, Unit second, int32_t direction) {
	constexpr uint32_t depth = 0;
	const auto ship = [&](Unit u) { return type_of(c, u).unit_class() == UnitType::sea; };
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
		run(c, depth);
	}
}

// The units facing each other before a battle of units that turn before an
// attack (0x004a4ee0), the attacker toward the defender and the defender
// back, each turned (animate_turn) where its type turns or set facing at
// once; then, but at sea or for a fortified defender, the defender's
// fortifying where its art has it: queued for a network game, else played.
void animate_face(Cpu& c, Fighter f, Unit attacker, Unit defender, int32_t) {
	constexpr uint32_t depth = 0;
	if (type_has(c, depth, attacker, UnitType::rotate_before_attack)) {
		if (type_has(c, depth, defender, UnitType::rotate_before_attack)) {
			direct_at<animate_turn>(c, depth, f, attacker, defender, f.attack_direction());
		} else {
			defender.animation().direction() = f.defence_direction();
			direct_at<animate_turn>(c, depth, f, attacker, Unit(c, 0), f.attack_direction());
		}
	} else {
		attacker.animation().direction() = f.attack_direction();
		if (type_has(c, depth, defender, UnitType::rotate_before_attack))
			direct_at<animate_turn>(c, depth, f, defender, Unit(c, 0), f.defence_direction());
		else
			defender.animation().direction() = f.defence_direction();
	}
	if (type_of(c, attacker).unit_class() == UnitType::sea || type_of(c, defender).unit_class() == UnitType::sea ||
	    defender.state() == Unit::fortified || !art_has(c, depth, defender, fortify))
		return;
	if (multiplayer(c, depth)) return queue_fortify(c, depth, defender, 0);
	play(c, depth, defender, fortify);
}

// The attacker's advance to the edge of its tile toward the defender
// (0x004a4be0), where the screen shows the battle, and the defender's
// fortifying there but for a fortified one, where its art has it: queued
// for a network game (with its byte at 0x1e268 set), else played and then
// walking; then the animator run until the advance is complete. Where the
// screen does not show it, the attacker is put there at once.
void animate_advance(Cpu& c, Fighter f, Unit attacker, Unit defender) {
	// The neighbour's offsets, where the original's frame has them, as their
	// addresses are passed on.
	constexpr uint32_t depth = 0xc;
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	direct_at<map::neighbor_offset>(c, depth, f.attack_direction(), dx.ptr(), dy.ptr());
	const int32_t ax = f.attacker_x(), ay = f.attacker_y();
	const int32_t x = (pixel_x(ax) + pixel_x(ax + dx)) / 2;
	const int32_t y = (pixel_y(ay) + pixel_y(ay + dy)) / 2;
	const Animation a = attacker.animation();
	direct_at<animations::set_target>(c, depth, a, x, y);
	a.queued_kind() = walk;
	a.direction() = f.attack_direction();
	if (!direct_at<shows_battle>(c, depth, f, attacker, defender, true)) {
		civ3::direct_at<civ3::engine::animation_set_position>(c, depth, a, x, y);
		run(c, depth);
		return;
	}
	set_moving(c, depth, attacker, true);
	if (defender.state() != Unit::fortified && art_has(c, depth, defender, fortify)) {
		if (multiplayer(c, depth)) {
			queue_fortify(c, depth, defender, 1);
		} else {
			play(c, depth, defender, fortify);
			defender.animation().queued_kind() = walk;
		}
	}
	while (!complete(c, depth, a)) {
		run(c, depth);
		multiplayer(c, depth);
	}
}

// A battle's start (0x004a8240): units of ranged attacks both face each
// other where the attacker may not retreat (unknown_0b cleared), else the
// attacker advances (set); then where the screen shows the battle, the
// defender attacks and the attacker fortifies but where either is attacking
// or dying already, a pause outside a network game, and the attacker
// attacks.
void animate_start(Cpu& c, Fighter f, Unit attacker, Unit defender) {
	constexpr uint32_t depth = 0;
	if (direct_at<units::has_ability>(c, depth, attacker, UnitType::ranged_attack_animations) &&
	    direct_at<units::has_ability>(c, depth, defender, UnitType::ranged_attack_animations) && !f.attacker_may_retreat()) {
		direct_at<animate_face>(c, depth, f, attacker, defender, f.attack_direction());
		f.unknown_0b() = 0;
	} else {
		attacker.animation().direction() = f.attack_direction();
		defender.animation().direction() = f.defence_direction();
		direct_at<animate_advance>(c, depth, f, attacker, defender);
		f.unknown_0b() = 1;
	}
	if (!direct_at<shows_battle>(c, depth, f, attacker, defender, true)) return;
	const auto fighting = [](Unit u) {
		const int32_t kind = u.animation().kind();
		return kind == 3 || kind == 4 || kind == 5;
	};
	if (!fighting(defender)) defender.animation().queued_kind() = Animation::attack;
	if (!fighting(attacker)) attacker.animation().queued_kind() = fortify;
	if (!multiplayer(c, depth)) civ3::direct_at<civ3::ui::animator_wait>(c, depth,
		civ3::the_animator(c), 650, 0);
	attacker.animation().queued_kind() = Animation::attack;
}

// A battle's end for the attacker (0x004a4b30): its walk back to its tile,
// facing the defence's direction, the animator run until it is there where
// the screen shows the battle, else put there at once.
void animate_end(Cpu& c, Fighter f, Unit u) {
	constexpr uint32_t depth = 0;
	const int32_t x = pixel_x(f.attacker_x()), y = pixel_y(f.attacker_y());
	const Animation a = u.animation();
	direct_at<animations::set_target>(c, depth, a, x, y);
	a.direction() = f.defence_direction();
	if (!direct_at<shows_battle>(c, depth, f, u, Unit(c, f.defender().get()), true)) {
		civ3::direct_at<civ3::engine::animation_set_position>(c, depth, a, x, y);
		run(c, depth);
		return;
	}
	a.queued_kind() = walk;
	set_moving(c, depth, u, true);
	while (!complete(c, depth, a)) {
		run(c, depth);
		multiplayer(c, depth);
	}
}

} // namespace civ3::fighter

namespace civ3::units {

// A bombarder's attack facing `direction` (0x005c8180), but for a unit
// whose attack is shown only once: turned (fighter::animate_turn) where its
// type or its army's turns before an attack, else set facing; its
// fortifying first but for a ship, then its attack, and the animator run
// once it walks again.
void play_attack_animation(rc::Cpu& c, Unit u, int32_t direction) {
	constexpr uint32_t depth = 0;
	const Animation a = u.animation();
	if (static_cast<uint8_t>(civ3::direct_at<civ3::engine::animation_show_attack_once>(c, depth,
		a))) return;
	civ3::the_animator(c).animating() = 1;
	const int32_t army = direct_at<army_type>(c, depth, u);
	const auto rotates = [&](int32_t type) {
		return direct_at<biq::unit_type::has_ability>(c, depth, civ3::the_scenario(c).unit_types()[u32(type)],
		                                              static_cast<int32_t>(biq::UnitType::rotate_before_attack));
	};
	if (army != -1 ? rotates(u.type()) || rotates(army) : rotates(u.type()))
		direct_at<fighter::animate_turn>(c, depth, the_fighter(c), u, Unit(c, 0), direction);
	else
		a.direction() = direction;
	const biq::UnitType type = civ3::the_scenario(c).unit_types()[u32(u.type())];
	if (type.unit_class() != biq::UnitType::sea)
		civ3::direct_at<civ3::ui::animator_play_unit>(c, depth, civ3::the_animator(c),
			u, Animation::fortify, 0);
	civ3::direct_at<civ3::ui::animator_play_unit>(c, depth, civ3::the_animator(c),
		u, Animation::attack, 0);
	a.queued_kind() = Animation::idle;
	civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c));
	civ3::the_animator(c).animating() = 0;
}

// The unit ready to act in a network game or not (0x005cd490), and a
// fortified unit made ready there has its fortifying queued for the other
// players, but where an animation or a move of it is queued already.
void set_network_ready(rc::Cpu& c, Unit u, bool ready) {
	constexpr uint32_t depth = 0;
	u.network_ready() = ready;
	if (!ready || u.state() != Unit::fortified || !static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
		depth))) return;
	if (mp::animation_queued(c, u.id()) || mp::move_queued(c, u.id())) return;
	const uint32_t now = platform_at<platform::timer::milliseconds>(c, depth);
	mp::queue_animation(c, u.id(), Animation::fortify, -1, now);
}

} // namespace civ3::units

CIV3_ADAPTER(fighter_animate_turn, civ3::fighter::animate_turn);
CIV3_ADAPTER(fighter_animate_face, civ3::fighter::animate_face);
CIV3_ADAPTER(fighter_animate_advance, civ3::fighter::animate_advance);
CIV3_ADAPTER(fighter_animate_start, civ3::fighter::animate_start);
CIV3_ADAPTER(fighter_animate_end, civ3::fighter::animate_end);
CIV3_ADAPTER(unit_play_attack_animation, civ3::units::play_attack_animation);
CIV3_ADAPTER(unit_set_network_ready, civ3::units::set_network_ready);
