// Kill credit, promotions, leaders and enslavement.

#include "civ3/engine/animation.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

#include <cstring>

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(player_count_aggression);
CIV3_HAND_WRITTEN(player_start_golden_age);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(game_preferences_for);
CIV3_RECOMPILED(animator_play_unit);
CIV3_RECOMPILED(mp_send_unit_experience);
CIV3_RECOMPILED(mp_send_unit_status);
CIV3_HAND_WRITTEN(player_spawn_unit);
CIV3_HAND_WRITTEN(replay_add);
CIV3_HAND_WRITTEN(main_screen_name_unit);
CIV3_HAND_WRITTEN(play_sound_effect);

namespace {

using civ3::Field;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
bool host(Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer_host)) != 0; }
int32_t screen(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::screen_player); }
UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::Ptr<UnitType>(c.mem, civ3::globals::scenario_unit_types)[u32(type)];
}
uint32_t name_of(const Cpu& c, Unit u) {
	return rc::rd8(c.mem, u.name().addr) ? u.name().addr : type_of(c, u.type()).name().addr;
}
void text(Cpu& c, uint32_t index, uint32_t value) {
	civ3::call(c, civ3_text_param_string, {index, value, ~0u, ~0u});
}
void message(Cpu& c, int32_t x, int32_t y, uint32_t key, bool hidden) {
	civ3::call_method(c, civ3_main_screen_map_message, civ3::globals::main_screen, {u32(x), u32(y), key, hidden});
}
int32_t draw(Cpu& c, uint32_t n) { return civ3::direct<civ3::random::draw>(c, civ3::the_game(c).random(), n); }
// A winner that will advance uses the loser's place only when that place
// has at most one defender left; otherwise its own place is shown.
bool at_loser(Cpu& c, Unit loser, bool advancing) {
	if (!advancing) return false;
	const bool water = civ3::direct<civ3::tile::is_water>(c, civ3::direct<civ3::map::tile_at>(c, loser.x(), loser.y()));
	return civ3::direct<civ3::map::count_units_at>(c, loser.x(), loser.y(), 6, -1, water, -1) <= 1;
}
void status(Cpu& c, Unit u, uint32_t flag) {
	if (!multiplayer(c)) u.status() |= flag;
	else if (host(c)) civ3::call_method(c, civ3_mp_send_unit_status, civ3::globals::mp_object, {u32(u.id()), flag});
}
Unit spawn(Cpu& c, Unit u, int32_t type, int32_t x, int32_t y, bool leader, int32_t race) {
	return {c, civ3::call_method(c, civ3_player_spawn_unit, civ3::player(c, u32(u.owner())).addr,
	                             {u32(type), u32(x), u32(y), ~0u, ~0u, 1, leader, u32(race)})};
}

} // namespace

namespace civ3::units {

void score_kill(Cpu& c, Unit u, Unit loser, bool advancing) {
	if (!loser || Field<int32_t>(c.mem, globals::players_id + u32(u.owner()) * sizeof(PlayerLayout)) == 0) return;
	const int32_t race = loser.race();
	call_method(c, civ3_player_count_aggression, player(c, u32(u.owner())).addr, {u32(loser.owner()), 2});
	const Unit container = find_unit(the_unit_list(c), u.container());
	if (container && direct<has_ability>(c, container, 0x12))
		Field<uint32_t>(c.mem, globals::players_flags + u32(u.owner()) * sizeof(PlayerLayout)) |= 1;
	if (direct<has_ability>(c, u, 0xf) && loser.owner() != 0 &&
	    Field<int32_t>(c.mem, globals::players_golden_age_end + u32(u.owner()) * sizeof(PlayerLayout)) == -1)
		direct<players::start_golden_age>(c, player(c, u32(u.owner())));
	const int32_t experience = u.experience();
	if (experience < 3) {
		int32_t chance = experience == 0 ? 2 : experience == 1 ? 4 : 8;
		if (loser.owner() == 0) chance *= 2;
		const int32_t owner_race = Field<int32_t>(c.mem, globals::players_race + u32(u.owner()) * sizeof(PlayerLayout));
		const biq::Civilization civ = Ptr<biq::Civilization>(c.mem, globals::scenario_civilizations)[u32(owner_race)];
		if (static_cast<uint8_t>(call_virtual(c, civ.addr, biq::Civilization::has_trait, {0}))) chance /= 2;
		if ((u.status() & 2) || draw(c, u32(chance)) == 0) {
			if (!multiplayer(c)) {
				u.experience() += 1;
				if (u.owner() == screen(c)) {
					const uint32_t key = u.experience() == 1 ? globals::str_unit_promotion_regular :
					                     u.experience() == 2 ? globals::str_unit_promotion_veteran : globals::str_unit_promotion_elite;
					std::strcpy(ptr(c, globals::temp_str), ptr(c, key));
					text(c, 0, name_of(c, u));
					const bool there = at_loser(c, loser, advancing);
					message(c, there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), globals::temp_str, false);
					if (u.animation().unknown_111() &&
					    (call_method(c, civ3_game_preferences_for, globals::game, {u32(type_of(c, u.type()).unit_class())}) & 0x400) &&
					    type_of(c, u.type()).unit_class() != UnitType::air) {
						call_method(c, civ3_animator_play_unit, globals::animator, {u.addr, 9, 0});
					}
				}
			} else if (host(c)) {
				call_method(c, civ3_mp_send_unit_experience, globals::mp_object, {u32(u.id()), u32(experience + 1)});
			}
		} else {
			status(c, u, 2);
		}
	} else if (type_of(c, u.type()).unit_class() == UnitType::land && loser.owner() != 0 && !(u.status() & Unit::made_leader) &&
	           (!container || !direct<has_ability>(c, container, 0x12))) {
		const int32_t leader_type = Field<int32_t>(c.mem, globals::scenario_battle_created_unit);
		const uint32_t counts = Field<uint32_t>(c.mem, globals::players_unit_type_counts + u32(u.owner()) * sizeof(PlayerLayout));
		if (Field<int16_t>(c.mem, counts + u32(leader_type) * 2) == 0) {
			const bool wonder = direct<players::count_wonders_with_small_flag>(c, player(c, u32(u.owner())), 1, City{c, 0}) > 0;
			const uint32_t chance = (wonder ? 12u : 16u) * (advancing ? 1u : 2u);
			if (draw(c, chance) == 0) {
				const bool there = at_loser(c, loser, advancing);
				const Unit leader = spawn(c, u, leader_type, there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), true, -1);
				if (leader) {
					if (u.owner() == screen(c)) {
						text(c, 0, name_of(c, leader));
						message(c, there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), globals::str_new_military_leader, false);
						if (!multiplayer(c)) call_method(c, civ3_main_screen_name_unit, globals::main_screen, {u.addr, 1});
					}
					call_method(c, civ3_replay_add, globals::replay, {0xd, u32(leader.owner()), u32(leader.x()), u32(leader.y()), name_of(c, leader), 0});
				}
				status(c, u, Unit::made_leader);
			}
		}
	}
	const UnitType type = type_of(c, u.type());
	if ((type.actions()[1] & 0x10040000) && type.enslave_results_in() != -1) {
		Unit captured{c, 0};
		const bool water = direct<tile::is_water>(c, direct<map::tile_at>(c, u.x(), u.y()));
		if (water && (the_game(c).flags() & 0x24000) && Field<uint8_t>(c.mem, globals::game_setup_capture_any_flag) &&
		    type_of(c, loser.type()).unit_class() == UnitType::sea) {
			for (int32_t id = 0; id <= the_unit_list(c).last(); ++id) {
				const Unit flag = find_unit(the_unit_list(c), id);
				if (!flag || flag.captive_race() == -1 || flag.container() != loser.id()) continue;
				if (!captured) captured = spawn(c, u, loser.type(), u.x(), u.y(), false, loser.race());
				const Unit made = spawn(c, u, flag.type(), u.x(), u.y(), false, -1);
				made.captive_race() = flag.captive_race();
				made.container() = captured.id();
				direct<set_state>(c, made, 1);
				if (direct<has_ability>(c, captured, 0x12)) direct<load_into_army>(c, captured, made);
				if (u.owner() == screen(c)) {
					text(c, 0, type_of(c, u.type()).name().addr);
					text(c, 1, type_of(c, flag.type()).name().addr);
					message(c, u.x(), u.y(), globals::str_prince_enslave, true);
					call(c, civ3_play_sound_effect, {0x35});
				}
			}
		}
		if (!captured && draw(c, 100) < 33 && type_of(c, u.type()).enslave_results_in() != -1) {
			const int32_t enslaved_type = type_of(c, u.type()).enslave_results_in();
			const Unit made = spawn(c, u, enslaved_type, u.x(), u.y(), false, race);
			if (made && u.owner() == screen(c)) {
				text(c, 0, type_of(c, u.type()).name().addr);
				text(c, 1, type_of(c, enslaved_type).name().addr);
				message(c, u.x(), u.y(), globals::str_normal_enslave, true);
				call(c, civ3_play_sound_effect, {type_of(c, loser.type()).unit_class() == UnitType::sea ? 0x35u : 0x34u});
			}
		}
	}
	if (u.experience() == 3 && type_of(c, u.type()).unit_class() == UnitType::sea)
		Field<uint32_t>(c.mem, globals::players_flags + u32(u.owner()) * sizeof(PlayerLayout)) |= 0x100;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_score_kill, civ3::units::score_kill);
