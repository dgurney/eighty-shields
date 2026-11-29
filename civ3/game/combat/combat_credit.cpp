// Kill credit, promotions, leaders and enslavement.

#include "civ3/guest/bytes.h"
#include "civ3/game/interface.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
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

using civ3::gaddr;
using civ3::Field;
using civ3::Unit;
using civ3::biq::UnitType;
gaddr<char> name_of(Unit u) {
	return u.name().bytes()[0] ? u.name().ptr() : civ3::scenario::unit_type(u.type()).name().ptr();
}
void text(uint32_t index, gaddr<char> value) {
	civ3::engine::text_param_string(index, value, -1, -1);
}
void message(int32_t x, int32_t y, gaddr<const char> key, bool hidden) {
	civ3::game::the_interface().map_message(x, y, key, static_cast<int32_t>(hidden));
}
int32_t draw(uint32_t n) { return civ3::random::draw(civ3::the_game().random(), n); }
// A winner that will advance uses the loser's place only when that place
// has at most one defender left; otherwise its own place is shown.
bool at_loser(Unit loser, bool advancing) {
	if (!advancing) return false;
	const bool water = civ3::tile::is_water(civ3::map::tile_at(loser.x(), loser.y()));
	return civ3::map::count_units_at(loser.x(), loser.y(), 6, -1, water, -1) <= 1;
}
void status(Unit u, uint32_t flag) {
	if (!civ3::net::is_multiplayer()) u.status() |= flag;
	else if (civ3::net::is_multiplayer_host()) civ3::net::send_unit_status(civ3::the_mp_object(), u.id(), flag);
}
Unit spawn(Unit u, int32_t type, int32_t x, int32_t y, bool leader, int32_t race) {
	return civ3::players::spawn_unit(civ3::player(u.owner()), type, x, y, -1, -1, 1, static_cast<int32_t>(leader), race);
}

} // namespace

namespace civ3::units {

void score_kill(Unit u, Unit loser, bool advancing) {
	if (!loser || civ3::player(u.owner()).id() == 0) return;
	const int32_t race = loser.race();
	civ3::players::count_aggression(player(u.owner()), loser.owner(), 2);
	const Unit container = find_unit(the_unit_list(), u.container());
	if (container && has_ability(container, 0x12))
		civ3::player(u.owner()).flags() |= 1;
	if (has_ability(u, 0xf) && loser.owner() != 0 &&
	    civ3::player(u.owner()).golden_age_end() == -1)
		players::start_golden_age(player(u.owner()));
	const int32_t experience = u.experience();
	if (experience < 3) {
		int32_t chance = experience == 0 ? 2 : experience == 1 ? 4 : 8;
		if (loser.owner() == 0) chance *= 2;
		const int32_t owner_race = civ3::player(u.owner()).race();
		const biq::Civilization civ = civ3::the_scenario().civilizations()[owner_race];
		if (static_cast<uint8_t>(civ.has_trait(0))) chance /= 2;
		if ((u.status() & 2) || draw(static_cast<uint32_t>(chance)) == 0) {
			if (!civ3::net::is_multiplayer()) {
				u.experience() += 1;
				if (u.owner() == civ3::game::the_interface().screen_player()) {
					const gaddr<const char> key = u.experience() == 1 ? ::civ3::source_literals::str_unit_promotion_regular.ptr() :
					                     u.experience() == 2 ? ::civ3::source_literals::str_unit_promotion_veteran.ptr() : ::civ3::source_literals::str_unit_promotion_elite.ptr();
					civ3::bytes_of(civ3::temp_str()).strcpy(civ3::Bytes(key));
					text(0, name_of(u));
					const bool there = at_loser(loser, advancing);
					message(there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), civ3::temp_str().ptr(), false);
					if (u.animation().holds_art() &&
					    (civ3::game::preferences_for(civ3::the_game(), civ3::scenario::unit_type(u.type()).unit_class()) & 0x400) &&
					    civ3::scenario::unit_type(u.type()).unit_class() != UnitType::air) {
						civ3::game::the_interface().play_unit(u, 9, 0);
					}
				}
			} else if (civ3::net::is_multiplayer_host()) {
				net::send_unit_experience(the_mp_object(), u.id(), experience + 1);
			}
		} else {
			status(u, 2);
		}
	} else if (civ3::scenario::unit_type(u.type()).unit_class() == UnitType::land && loser.owner() != 0 && !(u.status() & Unit::made_leader) &&
	           (!container || !has_ability(container, 0x12))) {
		const int32_t leader_type = civ3::the_scenario().rules().battle_created_unit();
		if (civ3::player(u.owner()).unit_type_counts()[leader_type] == 0) {
			const bool wonder = players::count_wonders_with_small_flag(player(u.owner()), 1, City{0}) > 0;
			const uint32_t chance = (wonder ? 12u : 16u) * (advancing ? 1u : 2u);
			if (draw(chance) == 0) {
				const bool there = at_loser(loser, advancing);
				const Unit leader = spawn(u, leader_type, there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), true, -1);
				if (leader) {
					if (u.owner() == civ3::game::the_interface().screen_player()) {
						text(0, name_of(leader));
						message(there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), ::source_literals::str_new_military_leader.ptr(), false);
						if (!civ3::net::is_multiplayer()) civ3::game::the_interface().name_unit(u, 1);
					}
					// 0x005bf780 pushes all three of the leader's fields as dwords.
					civ3::replay::add(civ3::the_replay(), 0xd, leader.owner(), leader.x(), leader.y(), name_of(leader), 0);
				}
				status(u, Unit::made_leader);
			}
		}
	}
	const UnitType type = civ3::scenario::unit_type(u.type());
	if ((type.actions()[1] & 0x10040000) && type.enslave_results_in() != -1) {
		Unit captured{0};
		const bool water = tile::is_water(map::tile_at(u.x(), u.y()));
		if (water && (the_game().flags() & 0x24000) && civ3::the_scenario().game_setup().capture_any_flag() &&
		    civ3::scenario::unit_type(loser.type()).unit_class() == UnitType::sea) {
			for (int32_t id = 0; id <= the_unit_list().last(); ++id) {
				const Unit flag = find_unit(the_unit_list(), id);
				if (!flag || flag.captive_race() == -1 || flag.container() != loser.id()) continue;
				if (!captured) captured = spawn(u, loser.type(), u.x(), u.y(), false, loser.race());
				const Unit made = spawn(u, flag.type(), u.x(), u.y(), false, -1);
				made.captive_race() = flag.captive_race();
				made.container() = captured.id();
				set_state(made, 1);
				if (has_ability(captured, 0x12)) load_into_army(captured, made);
				if (u.owner() == civ3::game::the_interface().screen_player()) {
					text(0, civ3::scenario::unit_type(u.type()).name().ptr());
					text(1, civ3::scenario::unit_type(flag.type()).name().ptr());
					message(u.x(), u.y(), ::source_literals::str_prince_enslave.ptr(), true);
					civ3::game::play_sound_effect(0x35);
				}
			}
		}
		if (!captured && draw(100) < 33 && civ3::scenario::unit_type(u.type()).enslave_results_in() != -1) {
			const int32_t enslaved_type = civ3::scenario::unit_type(u.type()).enslave_results_in();
			const Unit made = spawn(u, enslaved_type, u.x(), u.y(), false, race);
			if (made && u.owner() == civ3::game::the_interface().screen_player()) {
				text(0, civ3::scenario::unit_type(u.type()).name().ptr());
				text(1, civ3::scenario::unit_type(enslaved_type).name().ptr());
				message(u.x(), u.y(), ::source_literals::str_normal_enslave.ptr(), true);
				civ3::game::play_sound_effect(civ3::scenario::unit_type(loser.type()).unit_class() == UnitType::sea ? 0x35u : 0x34u);
			}
		}
	}
	if (u.experience() == 3 && civ3::scenario::unit_type(u.type()).unit_class() == UnitType::sea)
		civ3::player(u.owner()).flags() |= 0x100;
}

} // namespace civ3::units

