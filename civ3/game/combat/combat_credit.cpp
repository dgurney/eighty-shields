// Kill credit, promotions, leaders and enslavement.

#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/globals.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/text.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/engine/animation.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/net/senders.h"
#include "civ3/game/state.h"

#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_new_military_leader, "NEWMILLEADER");
CIV3_STRING(str_normal_enslave, "NORM_ENSLAVE");
CIV3_STRING(str_prince_enslave, "PRINCE_ENSLAVE");

} // namespace source_literals
} // namespace

namespace {
using civ3::Unit;
using civ3::biq::UnitType;
char* name_of(civ3::GameState& rules_state, Unit* u) {
	return u->name[0] ? u->name.ptr() : civ3::scenario::unit_type(rules_state, u->type)->name.ptr();
}
void text(uint32_t index, char* value) {
	civ3::engine::text_param_string(index, value, -1, -1);
}
void message(int32_t x, int32_t y, const char* key, bool hidden) {
	civ3::game::the_interface().map_message(x, y, key, static_cast<int32_t>(hidden));
}
int32_t draw(civ3::GameState& rules_state, uint32_t n) { return rules_state.game.random.draw(n); }
// A winner that will advance uses the loser's place only when that place
// has at most one defender left; otherwise its own place is shown.
bool at_loser(civ3::GameState& rules_state, Unit* loser, bool advancing) {
	if (!advancing) return false;
	const bool water = static_cast<bool>(civ3::map::tile_at(rules_state, loser->x, loser->y)->is_water());
	return civ3::map::count_units_at(rules_state, loser->x, loser->y, 6, -1, water, -1) <= 1;
}
void status(Unit* u, uint32_t flag) {
	if (!civ3::net::is_multiplayer()) u->status |= flag;
	else if (civ3::net::is_multiplayer_host()) civ3::the_mp_object().MpObject::send_unit_status(u->id, flag);
}
Unit* spawn(civ3::GameState& rules_state, Unit* u, int32_t type, int32_t x, int32_t y, bool leader, int32_t race) {
	return civ3::player(rules_state, u->owner)->spawn_unit(rules_state, type, x, y, -1, -1, 1, static_cast<int32_t>(leader), race);
}

} // namespace

void civ3::Unit::score_kill(civ3::GameState& rules_state, Unit* loser, bool advancing) {
	Unit* u = this;
	if (!loser || civ3::player(rules_state, u->owner)->id == 0) return;
	const int32_t race = loser->race;
	player(rules_state, u->owner)->count_aggression(rules_state, loser->owner, 2);
	Unit* container = find_unit(&rules_state.unit_list, u->container);
	if (container && container->has_ability(rules_state, 0x12))
		civ3::player(rules_state, u->owner)->flags |= 1;
	if (u->has_ability(rules_state, 0xf) && loser->owner != 0 &&
	    civ3::player(rules_state, u->owner)->golden_age_end == -1)
		player(rules_state, u->owner)->start_golden_age(rules_state);
	const int32_t experience = u->experience;
	if (experience < 3) {
		int32_t chance = experience == 0 ? 2 : experience == 1 ? 4 : 8;
		if (loser->owner == 0) chance *= 2;
		const int32_t owner_race = civ3::player(rules_state, u->owner)->race;
		biq::Civilization* civ = &rules_state.scenario.civilizations[owner_race];
		if (static_cast<uint8_t>(civ->has_trait(0))) chance /= 2;
		if ((u->status & 2) || draw(rules_state, static_cast<uint32_t>(chance)) == 0) {
			if (!civ3::net::is_multiplayer()) {
				u->experience += 1;
				if (u->owner == civ3::game::the_interface().screen_player()) {
					const char* const key = u->experience == 1 ? ::civ3::source_literals::str_unit_promotion_regular.ptr() :
					                     u->experience == 2 ? ::civ3::source_literals::str_unit_promotion_veteran.ptr() : ::civ3::source_literals::str_unit_promotion_elite.ptr();
					civ3::temp_str().assign(key);
					text(0, name_of(rules_state, u));
					const bool there = at_loser(rules_state, loser, advancing);
					message(there ? loser->x : u->x, there ? loser->y : u->y, civ3::temp_str().ptr(), false);
					if (u->animation.holds_art &&
					    (rules_state.game.preferences_for(civ3::scenario::unit_type(rules_state, u->type)->unit_class) & 0x400) &&
					    civ3::scenario::unit_type(rules_state, u->type)->unit_class != UnitType::air) {
						civ3::game::the_interface().play_unit(u, 9, 0);
					}
				}
			} else if (civ3::net::is_multiplayer_host()) {
				the_mp_object().MpObject::send_unit_experience(u->id, experience + 1);
			}
		} else {
			::status(u, 2);
		}
	} else if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::land && loser->owner != 0 && !(u->status & Unit::made_leader) &&
	           (!container || !container->has_ability(rules_state, 0x12))) {
		const int32_t leader_type = rules_state.scenario.rules.battle_created_unit;
		if (civ3::player(rules_state, u->owner)->unit_type_counts[leader_type] == 0) {
			const bool wonder = player(rules_state, u->owner)->count_wonders_with_small_flag(rules_state, 1, nullptr) > 0;
			const uint32_t chance = (wonder ? 12u : 16u) * (advancing ? 1u : 2u);
			if (draw(rules_state, chance) == 0) {
				const bool there = at_loser(rules_state, loser, advancing);
				Unit* leader = spawn(rules_state, u, leader_type, there ? loser->x : u->x, there ? loser->y : u->y, true, -1);
				if (leader) {
					if (u->owner == civ3::game::the_interface().screen_player()) {
						text(0, name_of(rules_state, leader));
						message(there ? loser->x : u->x, there ? loser->y : u->y, ::source_literals::str_new_military_leader.ptr(), false);
						if (!civ3::net::is_multiplayer()) civ3::game::the_interface().name_unit(u, 1);
					}
					// 0x005bf780 pushes all three of the leader's fields as dwords.
					rules_state.replay.add(rules_state, 0xd, leader->owner, leader->x, leader->y, name_of(rules_state, leader), 0);
				}
				::status(u, Unit::made_leader);
			}
		}
	}
	UnitType* type = civ3::scenario::unit_type(rules_state, u->type);
	if ((type->actions[1] & 0x10040000) && type->enslave_results_in != -1) {
		Unit* captured = nullptr;
		const bool water = static_cast<bool>(map::tile_at(rules_state, u->x, u->y)->is_water());
		if (water && (rules_state.game.flags & 0x24000) && rules_state.scenario.game_setup.capture_any_flag &&
		    civ3::scenario::unit_type(rules_state, loser->type)->unit_class == UnitType::sea) {
			for (int32_t id = 0; id <= rules_state.unit_list.last; ++id) {
				Unit* flag = find_unit(&rules_state.unit_list, id);
				if (!flag || flag->captive_race == -1 || flag->container != loser->id) continue;
				if (!captured) captured = spawn(rules_state, u, loser->type, u->x, u->y, false, loser->race);
				Unit* made = spawn(rules_state, u, flag->type, u->x, u->y, false, -1);
				made->captive_race = flag->captive_race;
				made->container = captured->id;
				made->set_state(rules_state, 1);
				if (captured->has_ability(rules_state, 0x12)) captured->load_into_army(rules_state, made);
				if (u->owner == civ3::game::the_interface().screen_player()) {
					text(0, civ3::scenario::unit_type(rules_state, u->type)->name.ptr());
					text(1, civ3::scenario::unit_type(rules_state, flag->type)->name.ptr());
					message(u->x, u->y, ::source_literals::str_prince_enslave.ptr(), true);
					civ3::game::play_sound_effect(rules_state, 0x35);
				}
			}
		}
		if (!captured && draw(rules_state, 100) < 33 && civ3::scenario::unit_type(rules_state, u->type)->enslave_results_in != -1) {
			const int32_t enslaved_type = civ3::scenario::unit_type(rules_state, u->type)->enslave_results_in;
			Unit* made = spawn(rules_state, u, enslaved_type, u->x, u->y, false, race);
			if (made && u->owner == civ3::game::the_interface().screen_player()) {
				text(0, civ3::scenario::unit_type(rules_state, u->type)->name.ptr());
				text(1, civ3::scenario::unit_type(rules_state, enslaved_type)->name.ptr());
				message(u->x, u->y, ::source_literals::str_normal_enslave.ptr(), true);
				civ3::game::play_sound_effect(rules_state, civ3::scenario::unit_type(rules_state, loser->type)->unit_class == UnitType::sea ? 0x35u : 0x34u);
			}
		}
	}
	if (u->experience == 3 && civ3::scenario::unit_type(rules_state, u->type)->unit_class == UnitType::sea)
		civ3::player(rules_state, u->owner)->flags |= 0x100;
}

