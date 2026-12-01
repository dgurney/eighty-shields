// Battle execution (C3X's Fighter_fight): setup, defensive bombard, rounds, and outcome.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/crt/format.h"
#include "civ3/globals.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/text.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/clamp.h"
#include "civ3/game/map_queries.h"
#include "civ3/text.h"
#include "platform/timer.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/senders.h"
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
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

#include <cstdint>

namespace {
using civ3::Fighter;
using civ3::Unit;
using civ3::biq::UnitType;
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

struct Battle {
	Fighter* f;

	Unit* att() const { return f->attacker; }
	Unit* def() const { return f->defender; }
	bool shows() const { return f->play_animations != 0; }

	bool sees(civ3::GameState& rules_state, Unit* a, Unit* d) {
		return f->shows_battle(rules_state, a, d, true);
	}
	bool has(civ3::GameState& rules_state, Unit* u, int32_t ability) { return u->has_ability(rules_state, ability); }
	int32_t hit_points_left(civ3::GameState& rules_state, Unit* u) {
		return u->max_hit_points(rules_state) - u->damage;
	}
	int32_t draw(civ3::GameState& rules_state, uint32_t limit) {
		return rules_state.game.random.draw(limit) & 0xFFFF;
	}

	void wait(uint32_t ms) { civ3::game::the_interface().wait(static_cast<int32_t>(ms), 0); }
	void collect_units() { civ3::game::the_interface().collect_units(); }
	void play(Unit* u, int32_t kind) {
		civ3::game::the_interface().play_unit(u, kind, 0);
	}
	void sleep(uint32_t ms) { platform::timer::sleep(ms); }
	static void set_kind(Unit* u, int32_t kind) { u->animation.queued_kind = kind; }
	void animate_end(civ3::GameState& rules_state, Unit* u) { f->animate_end(rules_state, u); }
	void set_ready(Unit* u, bool ready) { u->set_network_ready(ready); }
	static void set_opponent(Unit* u, Unit* other) { u->opponent = other ? other->id : -1; }
	Unit* opponent(civ3::GameState& rules_state, Unit* u) const { return civ3::find_unit(&rules_state.unit_list, u->opponent); }

	// The death of a unit: its animation, or in a network game its entry in
	// the queue of animations, with the time asked before it whether there is
	// a unit or not.
	void die(Unit* u, int32_t player) {
		if (civ3::net::is_multiplayer()) {
			const uint32_t now = platform::timer::milliseconds();
			if (u) civ3::mp::queue_animation(u->id, death, player, now);
		} else {
			play(u, death);
		}
	}

	char* text(civ3::GameState& rules_state, uint32_t label) {

		return civ3::the_text_buffer().check_ptr(rules_state.text_labels[static_cast<int32_t>(label / 4)]);
	}
	// The retreat bonus of a unit's experience level.
	int32_t retreat_bonus(civ3::GameState& rules_state, Unit* u) const {
		return rules_state.scenario.experience
			[static_cast<uint32_t>(u->experience)]
				.retreat_bonus;
	}
	// A unit's own name, or its type's.
	char* name(civ3::GameState& rules_state, Unit* u) const {
		return u->name[0] ? u->name.ptr() : civ3::scenario::unit_type(rules_state, u->type)->name.ptr();
	}
	// The city nearest a unit on its landmass, of its owner, and whether it
	// is near enough to name.
	civ3::City* nearest_city(civ3::GameState& rules_state, Unit* u, bool& near) {
		civ3::Map* map = &rules_state.scenario.map;
		const auto index = static_cast<int32_t>(
			(static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(u->y) +
			 ((static_cast<uint32_t>(u->x) & 0xFFFF) >> 1)) & 0xFFFF);
		civ3::Tile* t = map->tile(rules_state, index);
		const auto landmass = static_cast<int16_t>(t->get_landmass());
		civ3::City* city = civ3::map::nearest_city(rules_state, u->x, u->y, u->owner, landmass, -1, -1, nullptr);
		near = city && rules_state.nearest_city_steps < near_city;
		return city;
	}
	void log(int32_t x, int32_t y) {
		civ3::game::the_interface().log(civ3::temp_str().ptr(), x, y);
	}
	// A network game's message of the end of a battle out of sight of the
	// screen: to the winner's or the loser's player at the screen, naming the
	// city nearest the loser, of the loser's owner, if it is near.
	void tell_end(civ3::GameState& rules_state, Unit* winner, Unit* loser) {
		if (civ3::game::the_interface().unit_on_screen(loser, 0, 0))
			return;
		const int32_t screen = civ3::game::the_interface().screen_player();
		const bool won = winner->owner == screen;
		if (!won && loser->owner != screen) return;
		bool near = false;
		civ3::City* city = nearest_city(rules_state, loser, near);
		Unit* us = won ? winner : loser;
		Unit* them = won ? loser : winner;
		char* const ours = name(rules_state, us), *theirs = name(rules_state, them);
		if (near) {
			char* const format = text(rules_state, won ? won_near : lost_near);
			civ3::crt::sprintf_msvc(civ3::temp_str().ptr(), format, static_cast<const char*>(ours), static_cast<const char*>(theirs), city->name.ptr());
		} else {
			char* const format = text(rules_state, won ? won_far : lost_far);
			civ3::crt::sprintf_msvc(civ3::temp_str().ptr(), format, static_cast<const char*>(ours), static_cast<const char*>(theirs));
		}
		log(loser->x, loser->y);
	}
	// The end of a network game's battle for both units: idle, without an
	// opponent, and the animation sent.
	void forget(Unit* a, Unit* d) {
		set_opponent(a, nullptr);
		set_opponent(d, nullptr);
		set_ready(a, true);
		set_ready(d, true);
	}
	// The animation's end of the winner of an army's member's death, where
	// the loser's tile still has units of the kind the battle counts.
	void animate_end_if_more(civ3::GameState& rules_state, Unit* u) {
		if (!has(rules_state, att(), UnitType::army) || !f->unknown_0b) {
			civ3::Map* map = &rules_state.scenario.map;
			const int32_t x = f->defender_x, y = f->defender_y;
			const auto index = static_cast<int32_t>((static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) +
			                                         ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
			civ3::Tile* t = map->tile(rules_state, index);
			const bool water = static_cast<uint8_t>(t->is_water()) != 0;
			if (civ3::map::count_units_at(rules_state, f->defender_x, f->defender_y, 6u, -1, water ? 1 : 0, -1) <= 0)
				return;
		}
		animate_end(rules_state, u);
	}
};

} // namespace

bool civ3::Fighter::fight(civ3::GameState& rules_state, Unit* attacker, int32_t direction, Unit* candidate) {
	Fighter* f = this;
	Battle b{f};
	// A surface the original makes in its frame and never uses; its
	// constructor and destructor still run around the battle.
	ZeroFilled<civ3::Surface> unused_surface;
	bool began = false, decided = false, won = false;
	if (civ3::net::is_multiplayer() && b.opponent(rules_state, attacker)) {
		if (civ3::net::is_multiplayer()) f->begin_against(rules_state, attacker, b.opponent(rules_state, attacker), direction);
	} else {
		f->begin(rules_state, attacker, direction, candidate);
		began = true;
		Unit* d = b.def();
		if (civ3::net::is_multiplayer() && d && d->owner == civ3::game::the_interface().screen_player() &&
		    !civ3::game::the_interface().unit_on_screen(d, 0, 0)) {
			civ3::temp_str()[0] = 0;
			bool near = false;
			City* city = b.nearest_city(rules_state, b.def(), near);
			if (near) {
				char* const format = b.text(rules_state, attacked_near);
				crt::sprintf_msvc(temp_str().ptr(), format, static_cast<const char*>(city->name.ptr()));
			} else {
				char* const message = b.text(rules_state, attacked_far);
				temp_str().assign(message);
			}
			b.log(b.att()->x, b.att()->y);
			civ3::game::play_sound_effect(rules_state, battle_sound);
		}
		if (civ3::net::is_multiplayer()) {
			b.att()->animate_battle_move(rules_state, f->attacker_x, f->attacker_y, 1, 1);
			if (b.def()) b.def()->animate_battle_move(rules_state, f->defender_x, f->defender_y, 1, 1);
		}
	}

	// A network game's battle of a player's own units, or of a unit that
	// may not attack this one, is not fought here.
	if (civ3::net::is_multiplayer() && b.def()) {
		Unit* a = b.att(), *d = b.def();
		const bool own = a->owner == d->owner;
		if (own || (a->attack_target_holder != d->owner &&
		            !b.has(rules_state, d, UnitType::hidden_nationality) && !b.has(rules_state, a, UnitType::hidden_nationality))) {
			const int32_t owner = b.att()->owner;
			const uint32_t id = civ3::player(rules_state, static_cast<uint32_t>(owner))->id;
			if (!(rules_state.game.human_players & 1u << (id & 31)) &&
			    owner == b.def()->owner && static_cast<uint8_t>(civ3::net::is_multiplayer_host()))
				the_mp_object().MpObject::send_battle(b.att(), static_cast<uint32_t>(direction));
			b.set_ready(b.att(), true);
			return false;
		}
	}
	if (!b.def()) return true;

	b.att()->status = b.att()->status | attacked;
	if (civ3::net::is_multiplayer()) {
		the_mp_object().MpObject::forget_unit(b.att()->id);
		the_mp_object().MpObject::forget_unit(b.def()->id);
	}
	// The animation the defender returns to: its fortification, or idle. A
	// sentry keeps its orders, and the original never sets its animation
	// (0x004a6f28, 0x004a706c), reading an unset stack local; default to idle.
	int32_t kind = idle;
	if (b.def()->state == fortified)
		kind = fortify;
	else if (b.def()->state != sentry)
		b.def()->set_state(rules_state, 0);

	// The defensive bombard, before the battle that begin set up.
	Unit* bombarder = f->defensive_bombarder(rules_state, b.att(), b.def());
	if (bombarder && began && !b.att()->unknown_244) {
		if (civ3::net::is_multiplayer()) {
			the_mp_object().MpObject::send_defensive_bombard(bombarder->id, b.att()->id);
		} else {
			if (b.shows()) {
				b.def()->unknown_1dc = 0;
				bombarder->unknown_1dc = 1;
				b.collect_units();
				if (b.sees(rules_state, b.att(), b.def()))
					bombarder->play_attack_animation(rules_state, f->defence_direction);
				else
					b.sleep(no_animation);
				bombarder->unknown_1dc = 0;
				b.def()->unknown_1dc = 1;
				b.collect_units();
			}
			f->defensive_bombard_damage(rules_state, bombarder, b.att());
		}
	}
	if (civ3::net::is_multiplayer() && b.att()->unknown_244) return false;

	if (b.shows()) {
		if (!civ3::net::is_multiplayer())
			civ3::game::the_interface().show_tile(f->defender_x, f->defender_y);
		civ3::game::the_interface().set_animating(true);
		if (b.has(rules_state, b.att(), UnitType::army)) b.att()->animation.direction = f->attack_direction;
		if (b.has(rules_state, b.def(), UnitType::army)) b.def()->animation.direction = f->defence_direction;
		if (b.sees(rules_state, b.att(), b.def())) {
			Battle::set_kind(b.att(), attack);
			Battle::set_kind(b.def(), attack);
		}
	}

	const auto clamp = [&](int32_t v) {
		return civ3::clamp_int(v, 0, static_cast<int32_t>(most_hit_points));
	};
	const int32_t attacker_hit_points = clamp(b.hit_points_left(rules_state, b.att()));
	const int32_t defender_hit_points = clamp(b.hit_points_left(rules_state, b.def()));
	// The units of the armies (or the units themselves) that fight the round,
	// whether the attack's animation has started, and whether the attacker's
	// collateral damage is done.
	Unit* fighting = nullptr, *defending = nullptr;
	// Whether the attack's animation has started, which only decides the
	// animator's round pauses. The original tests it before it first sets
	// it, so its first value is the compiler's: the build keeps it in the
	// slot of its copy of began, which holds began then. It starts as began.
	bool started = began;
	bool collateral = false, done = false;
	int32_t odds_ = -1;
	do {
		if (civ3::net::is_multiplayer()) {
			// A network game fights one round a call.
			done = true;
			Battle::set_opponent(b.att(), b.def());
			Battle::set_opponent(b.def(), b.att());
			b.set_ready(b.att(), false);
			b.set_ready(b.def(), false);
		}
		bool changed = false;
		Unit* next_fighting = b.att()->army_fighter(rules_state, attacker_hit_points, 1u);
		Unit* next_defending = b.def()->army_fighter(rules_state, defender_hit_points, 0u);
		if (next_defending != defending) {
			if (b.shows()) {
				if (fighting && b.sees(rules_state, fighting, defending)) Battle::set_kind(fighting, idle);
				Unit* in = next_defending->containing_army(rules_state);
				if (!defending) {
					if (in) in->army_top_defender = next_defending->id;
				} else {
					if (civ3::net::is_multiplayer()) in->army_top_defender = next_defending->id;
					defending->animation.direction = f->attack_direction;
					if (!civ3::net::is_multiplayer()) b.wait(defender_changed);
					if (!civ3::net::is_multiplayer()) in->army_top_defender = next_defending->id;
				}
			}
			defending = next_defending;
			changed = true;
		}
		if (next_fighting != fighting || changed) {
			if (next_fighting != fighting) {
				if (b.shows()) {
					if (defending && b.sees(rules_state, fighting, defending) && !civ3::net::is_multiplayer()) Battle::set_kind(defending, idle);
					Unit* in = next_fighting->containing_army(rules_state);
					if (!fighting) {
						if (in) in->army_top_defender = next_fighting->id;
					} else {
						if (civ3::net::is_multiplayer()) in->army_top_defender = next_fighting->id;
						b.animate_end(rules_state, fighting);
						if (!civ3::net::is_multiplayer()) b.wait(attacker_changed);
						if (!civ3::net::is_multiplayer()) in->army_top_defender = next_fighting->id;
					}
				}
				fighting = next_fighting;
			}
			if (b.shows() && began) {
				f->animate_start(rules_state, fighting, defending);
				started = true;
			}
			odds_ = f->odds(rules_state, fighting, defending, false, false);
		}
		if (b.shows() && !b.sees(rules_state, b.att(), b.def()) && !civ3::net::is_multiplayer()) {
			b.sleep(no_animation);
			civ3::game::the_interface().run_animations();
		}

		if (b.draw(rules_state, 0x400) >= odds_) {
			// The attacker wins the round.
			if (b.shows() && b.sees(rules_state, b.att(), b.def()) && started) {
				if (!civ3::net::is_multiplayer()) b.wait(round_pause);
				started = false;
			}
			Unit* d = b.def();
			const int32_t damage = d->damage + 1;
			d->damage = damage < 0 ? 0 : damage;
			if (!collateral) {
				UnitType* t = civ3::scenario::unit_type(rules_state, b.att()->type);
				if (t->bombard_strength > 0 && (t->actions[1] & collateral_damage_action)) {
					bool at_city = b.att()->attack_strength(rules_state) <= 0;
					if (!at_city) {
						Map* map = &rules_state.scenario.map;
						const int32_t x = f->defender_x, y = f->defender_y;
						at_city = x >= 0 && x < map->width && y >= 0 && y < map->height &&
						          map::city_at(rules_state, x, y);
					}
					if (at_city) collateral = f->collateral_damage(rules_state, b.att(), b.def());
				}
			}
			if (b.hit_points_left(rules_state, b.def()) <= 0) {
				// The defender dies.
				if (civ3::net::is_multiplayer()) {
					b.tell_end(rules_state, b.att(), b.def());
					Battle::set_kind(b.att(), idle);
					Battle::set_kind(b.def(), idle);
					if (b.has(rules_state, b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
					b.forget(b.att(), b.def());
				}
				decided = true;
				if (b.shows() && b.sees(rules_state, b.att(), b.def())) {
					Battle::set_kind(b.att(), idle);
					if (b.has(rules_state, b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
					Battle::set_kind(b.def(), idle);
					b.die(defending, -1);
					if (b.has(rules_state, b.def(), UnitType::army)) b.die(b.def(), b.att()->owner);
				}
				fighting->score_kill(rules_state, defending, true);
				if (civ3::net::is_multiplayer())
					the_mp_object().MpObject::despawn(b.def()->id, b.att()->owner, 0, 0, 0, 0);
				else
					b.def()->despawn(rules_state, b.att()->owner, false, false, false, false, false, false);
				if (b.shows() || civ3::net::is_multiplayer()) b.animate_end_if_more(rules_state, fighting);
				won = true;
				done = true;
			} else if (f->defender_may_retreat && b.def()->owner != 0 && b.hit_points_left(rules_state, b.def()) == 1 &&
			           b.hit_points_left(rules_state, b.att()) > 1) {
				// The defender, at its last hit point, may retreat, by the
				// experience of both.
				const int32_t chance = b.retreat_bonus(rules_state, b.def());
				if (b.draw(rules_state, static_cast<uint32_t>(b.retreat_bonus(rules_state, b.att()) + 50)) < chance) {
					decided = true;
					if (b.def()->retreat(rules_state, f->attack_direction)) {
						if (b.shows()) {
							if (b.sees(rules_state, b.att(), b.def())) {
								Battle::set_kind(b.att(), idle);
								if (b.has(rules_state, b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
							}
							civ3::game::the_interface().run_animations();
							civ3::game::the_interface().run_animations();
							b.animate_end_if_more(rules_state, fighting);
						}
						if (civ3::net::is_multiplayer()) {
							Battle::set_kind(b.att(), idle);
							Battle::set_kind(b.def(), idle);
							if (b.has(rules_state, b.att(), UnitType::army)) Battle::set_kind(fighting, idle);
							b.forget(b.att(), b.def());
						}
						civ3::player(rules_state, static_cast<uint32_t>(b.att()->owner))->count_aggression(rules_state, b.def()->owner, 1);
						won = true;
						done = true;
					}
				}
			}
		} else {
			// The defender wins the round.
			if (b.shows() && b.sees(rules_state, b.att(), b.def()) && !started) {
				if (!civ3::net::is_multiplayer()) b.wait(round_pause);
				started = true;
			}
			Unit* a = b.att();
			const int32_t damage = a->damage + 1;
			a->damage = damage < 0 ? 0 : damage;
			if (b.hit_points_left(rules_state, b.att()) <= 0) {
				// The attacker dies.
				if (civ3::net::is_multiplayer()) {
					b.tell_end(rules_state, b.def(), b.att());
					b.forget(b.att(), b.def());
					Battle::set_kind(b.att(), idle);
					Battle::set_kind(b.def(), idle);
					if (b.has(rules_state, b.def(), UnitType::army)) Battle::set_kind(defending, idle);
				}
				decided = true;
				if (b.shows() && b.sees(rules_state, b.att(), b.def())) {
					Battle::set_kind(b.att(), idle);
					Battle::set_kind(b.def(), idle);
					if (b.has(rules_state, b.def(), UnitType::army)) Battle::set_kind(defending, idle);
					if (civ3::net::is_multiplayer()) {
						Unit* d = b.def();
						if (d->state == fortified && d->animation.holds_art) {
							d->animation.direction = fortified_facing;
							Battle::set_kind(d, fortify);
						}
					}
					b.die(fighting, -1);
					if (b.has(rules_state, b.att(), UnitType::army)) b.die(b.att(), b.def()->owner);
				}
				defending->score_kill(rules_state, fighting, false);
				if (civ3::net::is_multiplayer())
					the_mp_object().MpObject::despawn(b.att()->id, b.def()->owner, 0, 0, 0, 0);
				else
					b.att()->despawn(rules_state, b.def()->owner, false, false, false, false, false, false);
				if (b.shows() && !civ3::net::is_multiplayer() && b.sees(rules_state, b.att(), b.def())) {
					if (kind == fortify) b.def()->animation.direction = fortified_facing;
					Battle::set_kind(b.def(), kind);
					if (b.has(rules_state, b.def(), UnitType::army)) {
						if (kind == fortify) defending->animation.direction = fortified_facing;
						Battle::set_kind(defending, kind);
					}
				}
				won = false;
				done = true;
			} else if (f->attacker_may_retreat && b.att()->owner != 0 && b.hit_points_left(rules_state, b.att()) == 1 &&
			           b.hit_points_left(rules_state, b.def()) > 1) {
				// The attacker, at its last hit point, may break off the
				// battle, by the experience of both.
				const int32_t chance = b.retreat_bonus(rules_state, b.att());
				if (b.draw(rules_state, static_cast<uint32_t>(b.retreat_bonus(rules_state, b.def()) + 50)) < chance) {
					decided = true;
					if (b.shows() || civ3::net::is_multiplayer()) {
						if (b.sees(rules_state, b.att(), b.def()) && !civ3::net::is_multiplayer()) {
							Battle::set_kind(b.att(), idle);
							if (kind == fortify) b.def()->animation.direction = fortified_facing;
							Battle::set_kind(b.def(), kind);
							if (b.has(rules_state, b.def(), UnitType::army)) {
								if (kind == fortify) defending->animation.direction = fortified_facing;
								Battle::set_kind(defending, kind);
							}
						}
						b.animate_end(rules_state, fighting);
					}
					civ3::player(rules_state, static_cast<uint32_t>(b.def()->owner))->count_aggression(rules_state, b.att()->owner, 1);
					if (civ3::net::is_multiplayer()) {
						Battle::set_kind(b.att(), idle);
						Battle::set_kind(b.def(), idle);
						if (b.has(rules_state, b.def(), UnitType::army)) Battle::set_kind(defending, idle);
						b.forget(b.att(), b.def());
					}
					won = false;
					done = true;
				}
			}
		}
		if (b.shows() && b.sees(rules_state, b.att(), b.def())) {
			if (!civ3::net::is_multiplayer()) b.wait(round_pause);
			started = !started;
		}
	} while (!done);

	if (b.shows()) {
		civ3::game::the_interface().end_shown_battle();
		b.att()->unknown_1dc = 0;
		b.def()->unknown_1dc = 0;
		civ3::game::the_interface().set_animating(false);
	}
	if (!civ3::net::is_multiplayer() || decided) {
		f->attacker = 0;
		f->defender = 0;
		f->attack_direction = -1;
		f->defence_direction = -1;
		f->attacker_may_retreat = 0;
		f->defender_may_retreat = 0;
		f->unknown_0b = 0;
		f->play_animations = 0;
		f->defender_y = -1;
		f->defender_x = -1;
		f->attacker_y = -1;
		f->attacker_x = -1;
	}
	return won;
}

