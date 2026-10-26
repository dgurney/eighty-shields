// The battle (C3X's Fighter_fight; civ3/include/civ3/game/fighter.h,
// docs/re/combat.md, "The battle"): its set-up, the defensive bombard, the
// rounds between the two units (or the members of their armies), and the
// death, retreat or survival that ends it, with the screen's animations and
// a network game's messages. The code is the same in both releases. The
// original asks the units' hit points, abilities and the network state
// again and again; those read only and are asked where it asks them.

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
#include "civ3/override.h"

#include <cstdint>

CIV3_RECOMPILED(player_count_aggression);
CIV3_HAND_WRITTEN(unit_set_state);
CIV3_RECOMPILED(unit_score_kill);
CIV3_HAND_WRITTEN(unit_despawn);
CIV3_RECOMPILED(unit_play_attack_animation);
CIV3_RECOMPILED(unit_animate_battle_move);
CIV3_RECOMPILED(unit_send_animation);
CIV3_RECOMPILED(fighter_animate_end);
CIV3_RECOMPILED(fighter_animate_start);
CIV3_RECOMPILED(main_screen_unit_on_screen);
CIV3_RECOMPILED(main_screen_show_tile);
CIV3_RECOMPILED(animator_start_battle);
CIV3_RECOMPILED(animator_run);
CIV3_RECOMPILED(animator_wait);
CIV3_RECOMPILED(animator_play_unit);
CIV3_RECOMPILED(find_nearest_city);
CIV3_RECOMPILED(text_buffer_check_ptr);
CIV3_RECOMPILED(message_log_add);
CIV3_RECOMPILED(play_sound_effect);
CIV3_RECOMPILED(mp_despawn);
CIV3_RECOMPILED(mp_forget_unit);
CIV3_RECOMPILED(mp_send_battle);
CIV3_RECOMPILED(mp_send_defensive_bombard);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(clamp_int);
CIV3_HAND_WRITTEN(sprintf);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);

namespace {

using civ3::Fighter;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::PlayerLayout);
constexpr int32_t army = static_cast<int32_t>(UnitType::army);
// The ability of a unit whose nationality is hidden, which keeps a network
// game's battle of a player's own units from being refused.
constexpr int32_t hidden_nationality = 0x11;
// The status bit of a unit that has attacked this turn.
constexpr uint32_t attacked = 0x04;
// The special action of collateral damage (UnitType::actions[1]).
constexpr uint32_t collateral_damage_action = 0x10080000;
// The states a defender keeps, fortified and 0xf, and the animations: idle,
// attack, death and fortify (civ3::Animation::Kind), and the direction a
// fortified unit faces (3) [guess: why].
constexpr int32_t fortified = 1, kept_state = 0x0f;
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
// entry esp, and below the kind of animation at 0x2d4, a local it reads
// before it sets it on some paths, as its own calls do.
constexpr uint32_t depth = 0x300, surface_at = 0x2c4, kind_at = 0x2d4;

UnitType type_of(const Cpu& c, const Unit& u) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[static_cast<uint32_t>(u.type().get())];
}
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(static_cast<uint32_t>(a) + static_cast<uint32_t>(b)); }

// The battle's calls, from below its locals.
struct Battle {
	Cpu& c;
	Fighter f;
	uint32_t entry;

	Unit att() const { return *f.attacker(); }
	Unit def() const { return *f.defender(); }
	bool shows() const { return f.play_animations() != 0; }

	bool multiplayer() { return static_cast<uint8_t>(civ3::call_at(c, depth, civ3_is_multiplayer)) != 0; }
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

	void wait(uint32_t ms) { civ3::method_at(c, depth, civ3_animator_wait, civ3::globals::tile_effects, {ms, 0}); }
	void run() { civ3::method_at(c, depth, civ3_animator_run, civ3::globals::tile_effects); }
	void start_battle() { civ3::method_at(c, depth, civ3_animator_start_battle, civ3::globals::tile_effects); }
	void play(const Unit& u, int32_t kind) {
		civ3::method_at(c, depth, civ3_animator_play_unit, civ3::globals::tile_effects,
		                {u.addr, static_cast<uint32_t>(kind), 0});
	}
	void sleep(uint32_t ms) { civ3::import_at(c, depth, civ3::imports::Sleep, {ms}); }
	// The animation's next kind (set through a function that the tile's
	// set_resource shares, which writes the field).
	static void set_kind(const Unit& u, int32_t kind) { u.animation().queued_kind() = kind; }
	void animate_end(const Unit& u) { civ3::method_at(c, depth, civ3_fighter_animate_end, f.addr, {u.addr}); }
	void send_animation(const Unit& u, bool now) {
		civ3::method_at(c, depth, civ3_unit_send_animation, u.addr, {static_cast<uint32_t>(now)});
	}
	// The unit a network game's battle pairs with another [guess], by its id
	// at 0x248, which the original keeps in an object of the unit's at 0x22c.
	static void set_opponent(const Unit& u, const Unit& other) { u.unknown_248() = other ? other.id().get() : -1; }
	Unit opponent(const Unit& u) const { return civ3::find_unit(civ3::the_unit_list(c), u.unknown_248()); }

	// The death of a unit: its animation, or in a network game its entry in
	// the queue of animations, with the time asked before it whether there is
	// a unit or not.
	void die(const Unit& u, int32_t player) {
		if (multiplayer()) {
			const uint32_t now = civ3::import_at(c, depth, civ3::imports::timeGetTime);
			if (u) civ3::mp::queue_animation(c, u.id(), death, player, now);
		} else {
			play(u, death);
		}
	}

	uint32_t text(uint32_t label) {
		const uint32_t labels = rc::rd32(c.mem, civ3::globals::text_labels);
		return civ3::method_at(c, depth, civ3_text_buffer_check_ptr, civ3::globals::text_buffer,
		                       {rc::rd32(c.mem, labels + label)});
	}
	// The retreat bonus of a unit's experience level.
	int32_t retreat_bonus(const Unit& u) const {
		return civ3::Ptr<civ3::biq::Experience>(c.mem, civ3::globals::scenario_experience)
			[static_cast<uint32_t>(u.experience().get())]
				.retreat_bonus();
	}
	// A unit's own name, or its type's.
	uint32_t name(const Unit& u) const {
		return rc::rd8(c.mem, u.addr + static_cast<uint32_t>(offsetof(Unit::Layout, name))) ? u.addr + static_cast<uint32_t>(offsetof(Unit::Layout, name))
		                   : type_of(c, u).addr + static_cast<uint32_t>(offsetof(UnitType::Layout, name));
	}
	// The city nearest a unit on its landmass, of its owner, and whether it
	// is near enough to name.
	uint32_t nearest_city(const Unit& u, bool& near) {
		const civ3::Map map = civ3::the_map(c);
		const auto index = static_cast<int32_t>(
			(static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(u.y().get()) +
			 ((static_cast<uint32_t>(u.x().get()) & 0xFFFF) >> 1)) & 0xFFFF);
		const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, index);
		const auto landmass = static_cast<int16_t>(civ3::virtual_at(c, depth, t.addr, civ3::Tile::get_landmass));
		const uint32_t city = civ3::call_at(c, depth, civ3_find_nearest_city,
		                                    {static_cast<uint32_t>(u.x().get()), static_cast<uint32_t>(u.y().get()),
		                                     static_cast<uint32_t>(u.owner().get()),
		                                     static_cast<uint32_t>(static_cast<int32_t>(landmass)), ~0u, ~0u, 0});
		near = city && civ3::Field<int32_t>(c.mem, civ3::globals::nearest_city_steps) < near_city;
		return city;
	}
	void log(int32_t x, int32_t y) {
		civ3::method_at(c, depth, civ3_message_log_add, civ3::globals::message_log,
		                {civ3::globals::temp_str, static_cast<uint32_t>(x), static_cast<uint32_t>(y)});
	}
	// A network game's message of the end of a battle out of sight of the
	// screen: to the winner's or the loser's player at the screen, naming the
	// city nearest the loser, of the loser's owner, if it is near.
	void tell_end(const Unit& winner, const Unit& loser) {
		if (static_cast<uint8_t>(civ3::method_at(c, depth, civ3_main_screen_unit_on_screen, civ3::globals::main_screen,
		                                         {loser.addr, 0, 0})))
			return;
		const int32_t screen = civ3::Field<int32_t>(c.mem, civ3::globals::screen_player);
		const bool won = winner.owner() == screen;
		if (!won && loser.owner() != screen) return;
		bool near = false;
		const uint32_t city = nearest_city(loser, near);
		const Unit& us = won ? winner : loser;
		const Unit& them = won ? loser : winner;
		const uint32_t ours = name(us), theirs = name(them);
		if (near) {
			civ3::call_at(c, depth, civ3_sprintf,
			              {civ3::globals::temp_str, text(won ? won_near : lost_near), ours, theirs,
			               city + static_cast<uint32_t>(offsetof(civ3::City::Layout, name))});
		} else {
			civ3::call_at(c, depth, civ3_sprintf, {civ3::globals::temp_str, text(won ? won_far : lost_far), ours, theirs});
		}
		log(loser.x(), loser.y());
	}
	// The end of a network game's battle for both units: idle, without an
	// opponent, and the animation sent.
	void forget(const Unit& a, const Unit& d) {
		set_opponent(a, Unit{c, 0});
		set_opponent(d, Unit{c, 0});
		send_animation(a, true);
		send_animation(d, true);
	}
	// The animation's end of the winner of an army's member's death, where
	// the loser's tile still has units of the kind the battle counts.
	void animate_end_if_more(const Unit& u) {
		if (!has(att(), army) || !f.unknown_0b()) {
			const civ3::Map map = civ3::the_map(c);
			const int32_t x = f.defender_x(), y = f.defender_y();
			const auto index = static_cast<int32_t>((static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(y) +
			                                         ((static_cast<uint32_t>(x) & 0xFFFF) >> 1)) & 0xFFFF);
			const civ3::Tile t = civ3::direct_at<civ3::map::tile>(c, depth, map, index);
			const bool water = static_cast<uint8_t>(civ3::virtual_at(c, depth, t.addr, civ3::Tile::is_water)) != 0;
			// The count's last argument is the -1 the original pushes before
			// is_water, which it leaves on the stack.
			if (civ3::direct_at<civ3::map::count_units_at>(c, depth, f.defender_x(), f.defender_y(), 6u, -1,
			                                               water ? 1 : 0, -1) <= 0)
				return;
		}
		animate_end(u);
	}
	// The kind of animation the defender returns to: its fortification, or
	// idle. For a defender in state 0xf the original never sets it, and takes
	// what its frame holds there from earlier code, at the same place in both
	// releases: it goes into the defender's animation, which outlives the
	// battle.
	int32_t defender_kind(int32_t kind, bool set) const {
		return set ? kind : civ3::Field<int32_t>(c.mem, entry - kind_at);
	}
};

} // namespace

namespace civ3::fighter {

bool fight(rc::Cpu& c, Fighter f, Unit attacker, int32_t direction, Unit candidate) {
	Battle b{c, f, c.esp};
	const uint32_t surface = c.esp - surface_at;
	method_at(c, depth, civ3_surface_construct, surface);
	const auto end = [&](bool result) {
		method_at(c, depth, civ3_surface_destruct, surface);
		return result;
	};

	bool began = false, decided = false, won = false;
	if (b.multiplayer() && b.opponent(attacker)) {
		if (b.multiplayer()) direct_at<begin_against>(c, depth, f, attacker, b.opponent(attacker), direction);
	} else {
		direct_at<begin>(c, depth, f, attacker, direction, candidate);
		began = true;
		const Unit d = b.def();
		if (b.multiplayer() && d && d.owner() == Field<int32_t>(c.mem, globals::screen_player) &&
		    !static_cast<uint8_t>(method_at(c, depth, civ3_main_screen_unit_on_screen, globals::main_screen,
		                                    {d.addr, 0, 0}))) {
			rc::wr8(c.mem, globals::temp_str, 0);
			bool near = false;
			const uint32_t city = b.nearest_city(b.def(), near);
			if (near)
				call_at(c, depth, civ3_sprintf,
				        {globals::temp_str, b.text(attacked_near),
				         city + static_cast<uint32_t>(offsetof(City::Layout, name))});
			else
				copy_str(c, globals::temp_str, b.text(attacked_far));
			b.log(b.att().x(), b.att().y());
			call_at(c, depth, civ3_play_sound_effect, {battle_sound});
		}
		if (b.multiplayer()) {
			method_at(c, depth, civ3_unit_animate_battle_move, b.att().addr,
			          {static_cast<uint32_t>(f.attacker_x().get()), static_cast<uint32_t>(f.attacker_y().get()), 1, 1});
			if (b.def())
				method_at(c, depth, civ3_unit_animate_battle_move, b.def().addr,
				          {static_cast<uint32_t>(f.defender_x().get()), static_cast<uint32_t>(f.defender_y().get()), 1,
				           1});
		}
	}

	// A network game's battle of a player's own units, or of a unit that
	// may not attack this one, is not fought here.
	if (b.multiplayer() && b.def()) {
		const Unit a = b.att(), d = b.def();
		const bool own = a.owner() == d.owner();
		if (own || (a.unknown_254() != d.owner() && !b.has(d, hidden_nationality) && !b.has(a, hidden_nationality))) {
			const int32_t owner = b.att().owner();
			const uint32_t id = Field<uint32_t>(c.mem, globals::players_id + static_cast<uint32_t>(owner) * player_size);
			if (!(Field<uint32_t>(c.mem, globals::game + offsetof(GameLayout, human_players)) & 1u << (id & 31)) &&
			    owner == b.def().owner() && static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host)))
				method_at(c, depth, civ3_mp_send_battle, globals::mp_object,
				          {b.att().addr, static_cast<uint32_t>(direction)});
			b.send_animation(b.att(), true);
			return end(false);
		}
	}
	if (!b.def()) return end(true);

	b.att().status() = b.att().status() | attacked;
	if (b.multiplayer()) {
		method_at(c, depth, civ3_mp_forget_unit, globals::mp_object, {static_cast<uint32_t>(b.att().id().get())});
		method_at(c, depth, civ3_mp_forget_unit, globals::mp_object, {static_cast<uint32_t>(b.def().id().get())});
	}
	int32_t kind = 0;
	bool kind_set = true;
	if (b.def().state() == fortified) {
		kind = fortify;
	} else if (b.def().state() != fortified && b.def().state() != kept_state) {
		method_at(c, depth, civ3_unit_set_state, b.def().addr, {0});
		kind = idle;
	} else {
		kind_set = false;
	}

	// The defensive bombard, before the battle that begin set up.
	const Unit bombarder = direct_at<defensive_bombarder>(c, depth, f, b.att(), b.def());
	if (bombarder && began && !b.att().unknown_244()) {
		if (b.multiplayer()) {
			method_at(c, depth, civ3_mp_send_defensive_bombard, globals::mp_object,
			          {static_cast<uint32_t>(bombarder.id().get()), static_cast<uint32_t>(b.att().id().get())});
		} else {
			if (b.shows()) {
				b.def().unknown_1dc() = 0;
				bombarder.unknown_1dc() = 1;
				b.start_battle();
				if (b.sees(b.att(), b.def()))
					method_at(c, depth, civ3_unit_play_attack_animation, bombarder.addr,
					          {static_cast<uint32_t>(f.defence_direction().get())});
				else
					b.sleep(no_animation);
				bombarder.unknown_1dc() = 0;
				b.def().unknown_1dc() = 1;
				b.start_battle();
			}
			direct_at<defensive_bombard_damage>(c, depth, f, bombarder, b.att());
		}
	}
	if (b.multiplayer() && b.att().unknown_244()) return end(false);

	if (b.shows()) {
		if (!b.multiplayer())
			method_at(c, depth, civ3_main_screen_show_tile, globals::main_screen,
			          {static_cast<uint32_t>(f.defender_x().get()), static_cast<uint32_t>(f.defender_y().get())});
		rc::wr8(c.mem, globals::battle_animating, 1);
		if (b.has(b.att(), army)) b.att().animation().direction() = f.attack_direction();
		if (b.has(b.def(), army)) b.def().animation().direction() = f.defence_direction();
		if (b.sees(b.att(), b.def())) {
			Battle::set_kind(b.att(), attack);
			Battle::set_kind(b.def(), attack);
		}
	}

	const auto clamp = [&](int32_t v) {
		return static_cast<int32_t>(call_at(c, depth, civ3_clamp_int, {static_cast<uint32_t>(v), 0, most_hit_points}));
	};
	const int32_t attacker_hit_points = clamp(b.hit_points_left(b.att()));
	const int32_t defender_hit_points = clamp(b.hit_points_left(b.def()));
	// The units of the armies (or the units themselves) that fight the round,
	// whether the attack's animation has started, and whether the attacker's
	// collateral damage is done.
	Unit fighting{c, 0}, defending{c, 0};
	// Whether the attack's animation has started, which only decides the
	// animator's round pauses. The original tests it before it first sets
	// it, so its first value is the compiler's: GOG's build keeps it in the
	// slot of its copy of began, which holds began then, Steam's in a slot
	// that holds what earlier code left there (docs/re/combat.md, "The
	// battle"). It starts as began in both.
	bool started = began;
	bool collateral = false, done = false;
	int32_t odds_ = -1;
	do {
		if (b.multiplayer()) {
			// A network game fights one round a call.
			done = true;
			Battle::set_opponent(b.att(), b.def());
			Battle::set_opponent(b.def(), b.att());
			b.send_animation(b.att(), false);
			b.send_animation(b.def(), false);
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
				method_at(c, depth, civ3_fighter_animate_start, f.addr, {fighting.addr, defending.addr});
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
					if (b.has(b.att(), army)) Battle::set_kind(fighting, idle);
					b.forget(b.att(), b.def());
				}
				decided = true;
				if (b.shows() && b.sees(b.att(), b.def())) {
					Battle::set_kind(b.att(), idle);
					if (b.has(b.att(), army)) Battle::set_kind(fighting, idle);
					Battle::set_kind(b.def(), idle);
					b.die(defending, -1);
					if (b.has(b.def(), army)) b.die(b.def(), b.att().owner());
				}
				method_at(c, depth, civ3_unit_score_kill, fighting.addr, {defending.addr, 1});
				if (b.multiplayer())
					method_at(c, depth, civ3_mp_despawn, globals::mp_object,
					          {static_cast<uint32_t>(b.def().id().get()), static_cast<uint32_t>(b.att().owner().get()), 0,
					           0, 0, 0});
				else
					method_at(c, depth, civ3_unit_despawn, b.def().addr,
					          {static_cast<uint32_t>(b.att().owner().get()), 0, 0, 0, 0, 0, 0});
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
								if (b.has(b.att(), army)) Battle::set_kind(fighting, idle);
							}
							b.run();
							b.run();
							b.animate_end_if_more(fighting);
						}
						if (b.multiplayer()) {
							Battle::set_kind(b.att(), idle);
							Battle::set_kind(b.def(), idle);
							if (b.has(b.att(), army)) Battle::set_kind(fighting, idle);
							b.forget(b.att(), b.def());
						}
						method_at(c, depth, civ3_player_count_aggression,
						          globals::players + static_cast<uint32_t>(b.att().owner().get()) * player_size,
						          {static_cast<uint32_t>(b.def().owner().get()), 1});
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
					if (b.has(b.def(), army)) Battle::set_kind(defending, idle);
				}
				decided = true;
				if (b.shows() && b.sees(b.att(), b.def())) {
					Battle::set_kind(b.att(), idle);
					Battle::set_kind(b.def(), idle);
					if (b.has(b.def(), army)) Battle::set_kind(defending, idle);
					if (b.multiplayer()) {
						const Unit d = b.def();
						if (d.state() == fortified && d.animation().unknown_111()) {
							d.animation().direction() = fortified_facing;
							Battle::set_kind(d, fortify);
						}
					}
					b.die(fighting, -1);
					if (b.has(b.att(), army)) b.die(b.att(), b.def().owner());
				}
				method_at(c, depth, civ3_unit_score_kill, defending.addr, {fighting.addr, 0});
				if (b.multiplayer())
					method_at(c, depth, civ3_mp_despawn, globals::mp_object,
					          {static_cast<uint32_t>(b.att().id().get()), static_cast<uint32_t>(b.def().owner().get()), 0,
					           0, 0, 0});
				else
					method_at(c, depth, civ3_unit_despawn, b.att().addr,
					          {static_cast<uint32_t>(b.def().owner().get()), 0, 0, 0, 0, 0, 0});
				if (b.shows() && !b.multiplayer() && b.sees(b.att(), b.def())) {
					const int32_t k = b.defender_kind(kind, kind_set);
					if (k == fortify) b.def().animation().direction() = fortified_facing;
					Battle::set_kind(b.def(), k);
					if (b.has(b.def(), army)) {
						if (k == fortify) defending.animation().direction() = fortified_facing;
						Battle::set_kind(defending, k);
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
							const int32_t k = b.defender_kind(kind, kind_set);
							if (k == fortify) b.def().animation().direction() = fortified_facing;
							Battle::set_kind(b.def(), k);
							if (b.has(b.def(), army)) {
								if (k == fortify) defending.animation().direction() = fortified_facing;
								Battle::set_kind(defending, k);
							}
						}
						b.animate_end(fighting);
					}
					method_at(c, depth, civ3_player_count_aggression,
					          globals::players + static_cast<uint32_t>(b.def().owner().get()) * player_size,
					          {static_cast<uint32_t>(b.att().owner().get()), 1});
					if (b.multiplayer()) {
						Battle::set_kind(b.att(), idle);
						Battle::set_kind(b.def(), idle);
						if (b.has(b.def(), army)) Battle::set_kind(defending, idle);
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
		rc::wr8(c.mem, globals::main_screen_redraw, 1);
		rc::wr8(c.mem, globals::battle_shown, rc::rd8(c.mem, globals::battle_shown) & ~1u);
		b.att().unknown_1dc() = 0;
		b.def().unknown_1dc() = 0;
		rc::wr8(c.mem, globals::battle_animating, 0);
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
