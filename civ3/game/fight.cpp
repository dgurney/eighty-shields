// The battle (C3X's Fighter_fight; civ3/include/civ3/game/fighter.h): its
// set-up, the defensive bombard, the
// rounds between the two units (or the members of their armies), and the
// death, retreat or survival that ends it, with the screen's animations and
// a network game's messages. The original asks the units' hit points,
// abilities and the network state
// again and again; those read only and are asked where it asks them.

#include "civ3/guest/bytes.h"
#include "civ3/crt/format.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/game/map_queries.h"
#include "civ3/ui/animator.h"
#include "platform/timer.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/senders.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/experience.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"

#include <cstdint>


namespace {

using civ3::Fighter;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

// The status bit of a unit that has attacked this turn.
constexpr uint32_t attacked = 0x04;
// The special action of collateral damage (UnitType::actions[1]).
constexpr uint32_t collateral_damage_action = 0x10080000;
// The states a defender keeps, fortified and sentry, and the animations: idle,
// attack, death and fortify (civ3::Animation::Kind), and the direction a
// fortified unit faces (3) [guess: why].
constexpr int32_t fortified = Unit::fortified, sentry = Unit::sentry;
constexpr int32_t idle = civ3::Animation::idle, attack = civ3::Animation::attack, death = 6,
                  fortify = civ3::Animation::fortify;
constexpr int32_t fortified_facing = 3;
constexpr int32_t most_hit_points = 9999;
// The pauses of the animations, in milliseconds, and the sound of a battle
// met out of sight in a network game.
constexpr uint32_t defender_changed = 100, attacker_changed = 200, round_pause = 0x28a, no_animation = 250;
constexpr uint32_t battle_sound = 0x2f;
// The text labels of the messages, by their offsets in the labels: a
// network game's battle met near a city or not, and its end won or lost,
// near a city or not.
constexpr uint32_t attacked_near = 0xa4, attacked_far = 0xa0, won_near = 0x3c, won_far = 0x40, lost_near = 0x44,
                   lost_far = 0x48;
// A city found by find_nearest_city names a message only this near, in
// moves.
constexpr int32_t near_city = 6;

// The calls go below the Surface the original constructs at 0x2c4 below the
// entry esp, as its own calls do.
constexpr uint32_t depth = 0x300, surface_at = 0x2c4;

UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::the_scenario(c).unit_types()[static_cast<uint32_t>(u.type().get())];
}
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }

// The battle's calls, from below its locals.
struct Battle {
	Cpu& c;
	Fighter f;

	Unit att() const { return *f.attacker(); }
	Unit def() const { return *f.defender(); }
	bool shows() const { return f.play_animations() != 0; }

	bool multiplayer() { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c, depth)) != 0; }
	bool sees(const Unit& a, const Unit& d) {
		return civ3::direct_at<civ3::fighter::shows_battle>(c, depth, f, a, d, true);
	}
	bool has(const Unit& u, int32_t ability) { return civ3::direct_at<civ3::units::has_ability>(c, depth, u, ability); }
	int32_t hit_points_left(const Unit& u) {
		return plus(civ3::direct_at<civ3::units::max_hit_points>(c, depth, u), -u.damage());
	}
	int32_t draw(uint32_t limit) {
		return civ3::direct_at<civ3::random::draw>(c, depth, civ3::the_game(c).random(), limit) & 0xFFFF;
	}

	void wait(uint32_t ms) { civ3::direct_at<civ3::ui::animator_wait>(c, depth,
		civ3::the_animator(c), static_cast<int32_t>(ms), 0); }
	void run() { civ3::direct_at<civ3::ui::animator_run>(c, depth, civ3::the_animator(c)); }
	void collect_units() { civ3::direct_at<civ3::ui::animator_collect_units>(c, depth,
		civ3::the_animator(c)); }
	void play(const Unit& u, int32_t kind) {
		civ3::direct_at<civ3::ui::animator_play_unit>(c, depth, civ3::the_animator(c),
			u, kind, 0);
	}
	void sleep(uint32_t ms) { civ3::platform_at<platform::timer::sleep>(c, depth, ms); }
	// The animation's next kind (set through a function that the tile's
	// set_resource shares, which writes the field).
	static void set_kind(const Unit& u, int32_t kind) { u.animation().queued_kind() = kind; }
	void animate_end(const Unit& u) { civ3::direct_at<civ3::fighter::animate_end>(c, depth, f, u); }
	void set_ready(const Unit& u, bool ready) { civ3::direct_at<civ3::units::set_network_ready>(c, depth, u, ready); }
	// The unit a network game's battle pairs with another [guess], by its id
	// at 0x248, which the original keeps in an object of the unit's at 0x22c.
	static void set_opponent(const Unit& u, const Unit& other) { u.opponent() = other ? other.id().get() : -1; }
	Unit opponent(const Unit& u) const { return civ3::find_unit(civ3::the_unit_list(c), u.opponent()); }

	// The death of a unit: its animation, or in a network game its entry in
	// the queue of animations, with the time asked before it whether there is
	// a unit or not.
	void die(const Unit& u, int32_t player) {
		if (multiplayer()) {
			const uint32_t now = civ3::platform_at<platform::timer::milliseconds>(c, depth);
			if (u) civ3::mp::queue_animation(c, u.id(), death, player, now);
		} else {
			play(u, death);
		}
	}

	uint32_t text(uint32_t label) {

		return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
			civ3::the_text_buffer(c), civ3::text_labels(c)[label / 4].get()).addr;
	}
	// The retreat bonus of a unit's experience level.
	int32_t retreat_bonus(const Unit& u) const {
		return civ3::the_scenario(c).experience()
			[static_cast<uint32_t>(u.experience().get())]
				.retreat_bonus();
	}
	// A unit's own name, or its type's.
	uint32_t name(const Unit& u) const {
		return u.name().bytes()[0] ? u.name().addr : type_of(c, u).name().addr;
	}
	// The city nearest a unit on its landmass, of its owner, and whether it
	// is near enough to name.
	civ3::City nearest_city(const Unit& u, bool& near) {
		const civ3::Map map = civ3::the_map(c);
		const auto index = static_cast<int32_t>(
			(static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(u.y().get()) +
			 ((static_cast<uint32_t>(u.x().get()) & 0xFFFF) >> 1)) & 0xFFFF);
		const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, index);
		const auto landmass = static_cast<int16_t>(t.get_landmass_at(c, depth));
		const civ3::City city = civ3::direct_at<civ3::map::nearest_city>(c, depth, u.x().get(), u.y().get(),
			u.owner().get(), landmass, -1, -1, civ3::City(c, 0));
		near = city && civ3::map::nearest_city_steps(c) < near_city;
		return city;
	}
	void log(int32_t x, int32_t y) {
		civ3::direct_at<civ3::ui::message_log_add>(c, depth, civ3::the_main_gui(c),
			civ3::temp_str(c).addr, x, y);
	}
	// A network game's message of the end of a battle out of sight of the
	// screen: to the winner's or the loser's player at the screen, naming the
	// city nearest the loser, of the loser's owner, if it is near.
	void tell_end(const Unit& winner, const Unit& loser) {
		if (civ3::direct_at<civ3::ui::main_screen_unit_on_screen>(c, depth,
			civ3::the_main_screen(c), loser, 0, 0))
			return;
		const int32_t screen = civ3::the_main_screen(c).screen_player();
		const bool won = winner.owner() == screen;
		if (!won && loser.owner() != screen) return;
		bool near = false;
		const civ3::City city = nearest_city(loser, near);
		const Unit& us = won ? winner : loser;
		const Unit& them = won ? loser : winner;
		const uint32_t ours = name(us), theirs = name(them);
		if (near) {
			const uint32_t format = text(won ? won_near : lost_near);
			civ3::crt::sprintf_msvc(c, depth, civ3::temp_str(c).addr, format,
			                   civ3::gaddr<const char>(ours), civ3::gaddr<const char>(theirs), city.name().addr);
		} else {
			const uint32_t format = text(won ? won_far : lost_far);
			civ3::crt::sprintf_msvc(c, depth, civ3::temp_str(c).addr, format,
			                   civ3::gaddr<const char>(ours), civ3::gaddr<const char>(theirs));
		}
		log(loser.x(), loser.y());
	}
	// The end of a network game's battle for both units: idle, without an
	// opponent, and the animation sent.
	void forget(const Unit& a, const Unit& d) {
		set_opponent(a, Unit{c, 0});
		set_opponent(d, Unit{c, 0});
		set_ready(a, true);
		set_ready(d, true);
	}
	// The animation's end of the winner of an army's member's death, where
	// the loser's tile still has units of the kind the battle counts.
	void animate_end_if_more(const Unit& u) {
		if (!has(att(), UnitType::army) || !f.unknown_0b()) {
			const civ3::Map map = civ3::the_map(c);
			const int32_t x = f.defender_x(), y = f.defender_y();
			const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
			                                         ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
			const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, index);
			const bool water = static_cast<uint8_t>(t.is_water_at(c, depth)) != 0;
			// The count's last argument is the -1 the original pushes before
			// is_water, which it leaves on the stack.
			if (civ3::direct_at<civ3::map::count_units_at>(c, depth, f.defender_x(), f.defender_y(), 6u, -1,
			                                               water ? 1 : 0, -1) <= 0)
				return;
		}
		animate_end(u);
	}
};

} // namespace

namespace civ3::fighter {

bool fight(rc::Cpu& c, Fighter f, Unit attacker, int32_t direction, Unit candidate) {
	Battle b{c, f};
	const civ3::Surface surface = civ3::Frame(c).local<civ3::Surface>(surface_at);
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface.addr));
	const auto end = [&](bool result) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface.addr));
		return result;
	};

	bool began = false, decided = false, won = false;
	if (b.multiplayer() && b.opponent(attacker)) {
		if (b.multiplayer()) direct_at<begin_against>(c, depth, f, attacker, b.opponent(attacker), direction);
	} else {
		direct_at<begin>(c, depth, f, attacker, direction, candidate);
		began = true;
		const Unit d = b.def();
		if (b.multiplayer() && d && d.owner() == civ3::the_main_screen(c).screen_player() &&
		    !civ3::direct_at<civ3::ui::main_screen_unit_on_screen>(c, depth,
				civ3::the_main_screen(c), d, 0, 0)) {
			civ3::temp_str(c).bytes()[0] = 0;
			bool near = false;
			const City city = b.nearest_city(b.def(), near);
			if (near) {
				const uint32_t format = b.text(attacked_near);
				crt::sprintf_msvc(c, depth, temp_str(c).addr, format, gaddr<const char>(city.name().addr));
			} else {
				const uint32_t message = b.text(attacked_far);
				Bytes(c, temp_str(c).addr).strcpy(Bytes(c, message));
			}
			b.log(b.att().x(), b.att().y());
			civ3::direct_at<civ3::game::play_sound_effect>(c, depth, battle_sound);
		}
		if (b.multiplayer()) {
			direct_at<units::animate_battle_move>(c, depth, b.att(), f.attacker_x().get(), f.attacker_y().get(), 1, 1);
			if (b.def()) direct_at<units::animate_battle_move>(c, depth, b.def(), f.defender_x().get(), f.defender_y().get(), 1, 1);
		}
	}

	// A network game's battle of a player's own units, or of a unit that
	// may not attack this one, is not fought here.
	if (b.multiplayer() && b.def()) {
		const Unit a = b.att(), d = b.def();
		const bool own = a.owner() == d.owner();
		if (own || (a.attack_target_holder() != d.owner() &&
		            !b.has(d, UnitType::hidden_nationality) && !b.has(a, UnitType::hidden_nationality))) {
			const int32_t owner = b.att().owner();
			const uint32_t id = civ3::player(c, static_cast<uint32_t>(owner)).id();
			if (!(civ3::the_game(c).human_players() & 1u << (id & 31)) &&
			    owner == b.def().owner() && static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c,
			        depth)))
				direct_at<net::send_battle>(c, depth, the_mp_object(c), b.att(), static_cast<uint32_t>(direction));
			b.set_ready(b.att(), true);
			return end(false);
		}
	}
	if (!b.def()) return end(true);

	b.att().status() = b.att().status() | attacked;
	if (b.multiplayer()) {
		direct_at<net::forget_unit>(c, depth, the_mp_object(c), b.att().id());
		direct_at<net::forget_unit>(c, depth, the_mp_object(c), b.def().id());
	}
	// The animation the defender returns to: its fortification, or idle. A
	// sentry keeps its orders, and the original never sets its animation,
	// taking what its frame held (0x004a6f28, 0x004a706c): the rewrite takes
	// idle (docs/re/departures.md, "A sentry's animation after a battle").
	int32_t kind = idle;
	if (b.def().state() == fortified)
		kind = fortify;
	else if (b.def().state() != sentry)
		civ3::direct_at<civ3::units::set_state>(c, depth, civ3::Unit(c, b.def().addr), 0);

	// The defensive bombard, before the battle that begin set up.
	const Unit bombarder = direct_at<defensive_bombarder>(c, depth, f, b.att(), b.def());
	if (bombarder && began && !b.att().unknown_244()) {
		if (b.multiplayer()) {
			direct_at<net::send_defensive_bombard>(c, depth, the_mp_object(c), bombarder.id(), b.att().id());
		} else {
			if (b.shows()) {
				b.def().unknown_1dc() = 0;
				bombarder.unknown_1dc() = 1;
				b.collect_units();
				if (b.sees(b.att(), b.def()))
					direct_at<units::play_attack_animation>(c, depth, bombarder, f.defence_direction().get());
				else
					b.sleep(no_animation);
				bombarder.unknown_1dc() = 0;
				b.def().unknown_1dc() = 1;
				b.collect_units();
			}
			direct_at<defensive_bombard_damage>(c, depth, f, bombarder, b.att());
		}
	}
	if (b.multiplayer() && b.att().unknown_244()) return end(false);

	if (b.shows()) {
		if (!b.multiplayer())
			civ3::direct_at<civ3::ui::main_screen_show_tile>(c, depth, civ3::the_main_screen(c),
				f.defender_x().get(), f.defender_y().get());
		civ3::the_animator(c).animating() = 1;
		if (b.has(b.att(), UnitType::army)) b.att().animation().direction() = f.attack_direction();
		if (b.has(b.def(), UnitType::army)) b.def().animation().direction() = f.defence_direction();
		if (b.sees(b.att(), b.def())) {
			Battle::set_kind(b.att(), attack);
			Battle::set_kind(b.def(), attack);
		}
	}

	const auto clamp = [&](int32_t v) {
		return civ3::direct_at<civ3::clamp_int>(c, depth, v, 0,
			static_cast<int32_t>(most_hit_points));
	};
	const int32_t attacker_hit_points = clamp(b.hit_points_left(b.att()));
	const int32_t defender_hit_points = clamp(b.hit_points_left(b.def()));
	// The units of the armies (or the units themselves) that fight the round,
	// whether the attack's animation has started, and whether the attacker's
	// collateral damage is done.
	Unit fighting{c, 0}, defending{c, 0};
	// Whether the attack's animation has started, which only decides the
	// animator's round pauses. The original tests it before it first sets
	// it, so its first value is the compiler's: the build keeps it in the
	// slot of its copy of began, which holds began then. It starts as began.
	bool started = began;
	bool collateral = false, done = false;
	int32_t odds_ = -1;
	do {
		if (b.multiplayer()) {
			// A network game fights one round a call.
			done = true;
			Battle::set_opponent(b.att(), b.def());
			Battle::set_opponent(b.def(), b.att());
			b.set_ready(b.att(), false);
			b.set_ready(b.def(), false);
		}
		bool changed = false;
		const Unit next_fighting = direct_at<units::army_fighter>(c, depth, b.att(), attacker_hit_points, 1u);
		const Unit next_defending = direct_at<units::army_fighter>(c, depth, b.def(), defender_hit_points, 0u);
		if (next_defending.addr != defending.addr) {
			if (b.shows()) {
				if (fighting && b.sees(fighting, defending)) Battle::set_kind(fighting, idle);
				const Unit in = direct_at<units::containing_army>(c, depth, next_defending);
				if (!defending) {
					if (in) in.army_top_defender() = next_defending.id();
				} else {
					if (b.multiplayer()) in.army_top_defender() = next_defending.id();
					defending.animation().direction() = f.attack_direction();
					if (!b.multiplayer()) b.wait(defender_changed);
					if (!b.multiplayer()) in.army_top_defender() = next_defending.id();
				}
			}
			defending = next_defending;
			changed = true;
		}
		if (next_fighting.addr != fighting.addr || changed) {
			if (next_fighting.addr != fighting.addr) {
				if (b.shows()) {
					if (defending && b.sees(fighting, defending) && !b.multiplayer()) Battle::set_kind(defending, idle);
					const Unit in = direct_at<units::containing_army>(c, depth, next_fighting);
					if (!fighting) {
						if (in) in.army_top_defender() = next_fighting.id();
					} else {
						if (b.multiplayer()) in.army_top_defender() = next_fighting.id();
						b.animate_end(fighting);
						if (!b.multiplayer()) b.wait(attacker_changed);
						if (!b.multiplayer()) in.army_top_defender() = next_fighting.id();
					}
				}
				fighting = next_fighting;
			}
			if (b.shows() && began) {
				direct_at<animate_start>(c, depth, f, fighting, defending);
				started = true;
			}
			odds_ = direct_at<odds>(c, depth, f, fighting, defending, false, false);
		}
		if (b.shows() && !b.sees(b.att(), b.def()) && !b.multiplayer()) {
			b.sleep(no_animation);
			b.run();
		}

		if (b.draw(0x400) >= odds_) {
			// The attacker wins the round.
			if (b.shows() && b.sees(b.att(), b.def()) && started) {
				if (!b.multiplayer()) b.wait(round_pause);
				started = false;
			}
			const Unit d = b.def();
			const int32_t damage = plus(d.damage(), 1);
			d.damage() = damage < 0 ? 0 : damage;
			if (!collateral) {
				const UnitType t = type_of(c, b.att());
				if (t.bombard_strength() > 0 && (t.actions()[1] & collateral_damage_action)) {
					bool at_city = direct_at<units::attack_strength>(c, depth, b.att()) <= 0;
					if (!at_city) {
						const Map map = the_map(c);
						const int32_t x = f.defender_x(), y = f.defender_y();
						at_city = x >= 0 && x < map.width() && y >= 0 && y < map.height() &&
						          direct_at<map::city_at>(c, depth, x, y);
					}
					if (at_city) collateral = direct_at<collateral_damage>(c, depth, f, b.att(), b.def());
				}
			}
			if (b.hit_points_left(b.def()) <= 0) {
				// The defender dies.
				if (b.multiplayer()) {
					b.tell_end(b.att(), b.def());
					Battle::set_kind(b.att(), idle);
					Battle::set_kind(b.def(), idle);
					if (b.has(b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
					b.forget(b.att(), b.def());
				}
				decided = true;
				if (b.shows() && b.sees(b.att(), b.def())) {
					Battle::set_kind(b.att(), idle);
					if (b.has(b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
					Battle::set_kind(b.def(), idle);
					b.die(defending, -1);
					if (b.has(b.def(), UnitType::army)) b.die(b.def(), b.att().owner());
				}
				direct_at<units::score_kill>(c, depth, fighting, defending, true);
				if (b.multiplayer())
					direct_at<net::despawn>(c, depth, the_mp_object(c), b.def().id(), b.att().owner(), 0, 0, 0, 0);
				else
					civ3::direct_at<civ3::units::despawn>(c, depth, civ3::Unit(c, b.def().addr),
						b.att().owner().get(), false, false, false, false, false, false);
				if (b.shows() || b.multiplayer()) b.animate_end_if_more(fighting);
				won = true;
				done = true;
			} else if (f.defender_may_retreat() && b.def().owner() != 0 && b.hit_points_left(b.def()) == 1 &&
			           b.hit_points_left(b.att()) > 1) {
				// The defender, at its last hit point, may retreat, by the
				// experience of both.
				const int32_t chance = b.retreat_bonus(b.def());
				if (b.draw(static_cast<uint32_t>(plus(b.retreat_bonus(b.att()), 50))) < chance) {
					decided = true;
					if (direct_at<units::retreat>(c, depth, b.def(), f.attack_direction())) {
						if (b.shows()) {
							if (b.sees(b.att(), b.def())) {
								Battle::set_kind(b.att(), idle);
								if (b.has(b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
							}
							b.run();
							b.run();
							b.animate_end_if_more(fighting);
						}
						if (b.multiplayer()) {
							Battle::set_kind(b.att(), idle);
							Battle::set_kind(b.def(), idle);
							if (b.has(b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
							b.forget(b.att(), b.def());
						}
						civ3::direct_at<civ3::players::count_aggression>(c, depth,
							civ3::player(c, static_cast<uint32_t>(b.att().owner().get())),
							b.def().owner().get(), 1);
						won = true;
						done = true;
					}
				}
			}
		} else {
			// The defender wins the round.
			if (b.shows() && b.sees(b.att(), b.def()) && !started) {
				if (!b.multiplayer()) b.wait(round_pause);
				started = true;
			}
			const Unit a = b.att();
			const int32_t damage = plus(a.damage(), 1);
			a.damage() = damage < 0 ? 0 : damage;
			if (b.hit_points_left(b.att()) <= 0) {
				// The attacker dies.
				if (b.multiplayer()) {
					b.tell_end(b.def(), b.att());
					b.forget(b.att(), b.def());
					Battle::set_kind(b.att(), idle);
					Battle::set_kind(b.def(), idle);
					if (b.has(b.def(), UnitType::army)) Battle::set_kind(defending, idle);
				}
				decided = true;
				if (b.shows() && b.sees(b.att(), b.def())) {
					Battle::set_kind(b.att(), idle);
					Battle::set_kind(b.def(), idle);
					if (b.has(b.def(), UnitType::army)) Battle::set_kind(defending, idle);
					if (b.multiplayer()) {
						const Unit d = b.def();
						if (d.state() == fortified && d.animation().holds_art()) {
							d.animation().direction() = fortified_facing;
							Battle::set_kind(d, fortify);
						}
					}
					b.die(fighting, -1);
					if (b.has(b.att(), UnitType::army)) b.die(b.att(), b.def().owner());
				}
				direct_at<units::score_kill>(c, depth, defending, fighting, false);
				if (b.multiplayer())
					direct_at<net::despawn>(c, depth, the_mp_object(c), b.att().id(), b.def().owner(), 0, 0, 0, 0);
				else
					civ3::direct_at<civ3::units::despawn>(c, depth, civ3::Unit(c, b.att().addr),
						b.def().owner().get(), false, false, false, false, false, false);
				if (b.shows() && !b.multiplayer() && b.sees(b.att(), b.def())) {
					if (kind == fortify) b.def().animation().direction() = fortified_facing;
					Battle::set_kind(b.def(), kind);
					if (b.has(b.def(), UnitType::army)) {
						if (kind == fortify) defending.animation().direction() = fortified_facing;
						Battle::set_kind(defending, kind);
					}
				}
				won = false;
				done = true;
			} else if (f.attacker_may_retreat() && b.att().owner() != 0 && b.hit_points_left(b.att()) == 1 &&
			           b.hit_points_left(b.def()) > 1) {
				// The attacker, at its last hit point, may break off the
				// battle, by the experience of both.
				const int32_t chance = b.retreat_bonus(b.att());
				if (b.draw(static_cast<uint32_t>(plus(b.retreat_bonus(b.def()), 50))) < chance) {
					decided = true;
					if (b.shows() || b.multiplayer()) {
						if (b.sees(b.att(), b.def()) && !b.multiplayer()) {
							Battle::set_kind(b.att(), idle);
							if (kind == fortify) b.def().animation().direction() = fortified_facing;
							Battle::set_kind(b.def(), kind);
							if (b.has(b.def(), UnitType::army)) {
								if (kind == fortify) defending.animation().direction() = fortified_facing;
								Battle::set_kind(defending, kind);
							}
						}
						b.animate_end(fighting);
					}
					civ3::direct_at<civ3::players::count_aggression>(c, depth,
						civ3::player(c, static_cast<uint32_t>(b.def().owner().get())),
						b.att().owner().get(), 1);
					if (b.multiplayer()) {
						Battle::set_kind(b.att(), idle);
						Battle::set_kind(b.def(), idle);
						if (b.has(b.def(), UnitType::army)) Battle::set_kind(defending, idle);
						b.forget(b.att(), b.def());
					}
					won = false;
					done = true;
				}
			}
		}
		if (b.shows() && b.sees(b.att(), b.def())) {
			if (!b.multiplayer()) b.wait(round_pause);
			started = !started;
		}
	} while (!done);

	if (b.shows()) {
		the_main_screen(c).unknown_4e94() = 1;
		civ3::the_animator(c).battle_shown() &= ~1;
		b.att().unknown_1dc() = 0;
		b.def().unknown_1dc() = 0;
		civ3::the_animator(c).animating() = 0;
	}
	if (!b.multiplayer() || decided) {
		f.attacker() = 0;
		f.defender() = 0;
		f.attack_direction() = -1;
		f.defence_direction() = -1;
		f.attacker_may_retreat() = 0;
		f.defender_may_retreat() = 0;
		f.unknown_0b() = 0;
		f.play_animations() = 0;
		f.defender_y() = -1;
		f.defender_x() = -1;
		f.attacker_y() = -1;
		f.attacker_x() = -1;
	}
	return end(won);
}

} // namespace civ3::fighter

CIV3_ADAPTER(fighter_fight, civ3::fighter::fight);
