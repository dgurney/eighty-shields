// Kill credit, promotions, leaders and enslavement.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/game/audio.h"
#include "civ3/engine/files.h"
#include "civ3/game/replay.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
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

#include <cstring>

namespace {
namespace source_literals {

CIV3_STRING(str_new_military_leader, "NEWMILLEADER");
CIV3_STRING(str_normal_enslave, "NORM_ENSLAVE");
CIV3_STRING(str_prince_enslave, "PRINCE_ENSLAVE");

} // namespace source_literals
} // namespace


namespace {

using civ3::Field;
using civ3::Unit;
using civ3::biq::UnitType;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
bool multiplayer(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer>(c)) != 0; }
bool host(Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer_host>(c)) != 0; }
int32_t screen(const Cpu& c) { return civ3::the_main_screen(c).screen_player(); }
UnitType type_of(const Cpu& c, int32_t type) {
	return civ3::the_scenario(c).unit_types()[u32(type)];
}
uint32_t name_of(const Cpu& c, Unit u) {
	return u.name().bytes()[0] ? u.name().addr : type_of(c, u.type()).name().addr;
}
void text(Cpu& c, uint32_t index, uint32_t value) {
	civ3::direct<civ3::engine::text_param_string>(c, index, value, -1, -1);
}
void message(Cpu& c, int32_t x, int32_t y, uint32_t key, bool hidden) {
	civ3::direct<civ3::ui::main_screen_map_message>(c, civ3::the_main_screen(c), x, y, key,
		static_cast<int32_t>(hidden));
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
	else if (host(c)) civ3::direct<civ3::net::send_unit_status>(c, civ3::the_mp_object(c), u.id(), flag);
}
Unit spawn(Cpu& c, Unit u, int32_t type, int32_t x, int32_t y, bool leader, int32_t race) {
	return {c, civ3::direct<civ3::players::spawn_unit>(c, civ3::Player(c, civ3::player(c, u32(u.owner())).addr),
		type, x, y, -1, -1, 1, static_cast<int32_t>(leader), race).addr};
}

} // namespace

namespace civ3::units {

void score_kill(Cpu& c, Unit u, Unit loser, bool advancing) {
	if (!loser || civ3::player(c, u32(u.owner())).id() == 0) return;
	const int32_t race = loser.race();
	civ3::direct<civ3::players::count_aggression>(c, civ3::Player(c, player(c, u32(u.owner())).addr), loser.owner(),
		2);
	const Unit container = find_unit(the_unit_list(c), u.container());
	if (container && direct<has_ability>(c, container, 0x12))
		civ3::player(c, u32(u.owner())).flags() |= 1;
	if (direct<has_ability>(c, u, 0xf) && loser.owner() != 0 &&
	    civ3::player(c, u32(u.owner())).golden_age_end() == -1)
		direct<players::start_golden_age>(c, player(c, u32(u.owner())));
	const int32_t experience = u.experience();
	if (experience < 3) {
		int32_t chance = experience == 0 ? 2 : experience == 1 ? 4 : 8;
		if (loser.owner() == 0) chance *= 2;
		const int32_t owner_race = civ3::player(c, u32(u.owner())).race();
		const biq::Civilization civ = civ3::the_scenario(c).civilizations()[u32(owner_race)];
		if (static_cast<uint8_t>(civ.has_trait(c, 0))) chance /= 2;
		if ((u.status() & 2) || draw(c, u32(chance)) == 0) {
			if (!multiplayer(c)) {
				u.experience() += 1;
				if (u.owner() == screen(c)) {
					const uint32_t key = u.experience() == 1 ? ::civ3::source_literals::str_unit_promotion_regular.ptr().addr :
					                     u.experience() == 2 ? ::civ3::source_literals::str_unit_promotion_veteran.ptr().addr : ::civ3::source_literals::str_unit_promotion_elite.ptr().addr;
					civ3::Bytes(c, civ3::temp_str(c).addr).strcpy(civ3::Bytes(c, key));
					text(c, 0, name_of(c, u));
					const bool there = at_loser(c, loser, advancing);
					message(c, there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), civ3::temp_str(c).addr, false);
					if (u.animation().holds_art() &&
					    (civ3::direct<civ3::game::preferences_for>(c, civ3::the_game(c),
							type_of(c, u.type()).unit_class()) & 0x400) &&
					    type_of(c, u.type()).unit_class() != UnitType::air) {
						civ3::direct<civ3::ui::animator_play_unit>(c, civ3::the_animator(c),
							u, 9, 0);
					}
				}
			} else if (host(c)) {
				direct<net::send_unit_experience>(c, the_mp_object(c), u.id(), experience + 1);
			}
		} else {
			status(c, u, 2);
		}
	} else if (type_of(c, u.type()).unit_class() == UnitType::land && loser.owner() != 0 && !(u.status() & Unit::made_leader) &&
	           (!container || !direct<has_ability>(c, container, 0x12))) {
		const int32_t leader_type = civ3::the_scenario(c).rules().battle_created_unit();
		if (civ3::player(c, u32(u.owner())).unit_type_counts()[u32(leader_type)] == 0) {
			const bool wonder = direct<players::count_wonders_with_small_flag>(c, player(c, u32(u.owner())), 1, City{c, 0}) > 0;
			const uint32_t chance = (wonder ? 12u : 16u) * (advancing ? 1u : 2u);
			if (draw(c, chance) == 0) {
				const bool there = at_loser(c, loser, advancing);
				const Unit leader = spawn(c, u, leader_type, there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), true, -1);
				if (leader) {
					if (u.owner() == screen(c)) {
						text(c, 0, name_of(c, leader));
						message(c, there ? loser.x().get() : u.x().get(), there ? loser.y().get() : u.y().get(), ::source_literals::str_new_military_leader.ptr().addr, false);
						if (!multiplayer(c)) civ3::direct<civ3::ui::main_screen_name_unit>(c,
							civ3::the_main_screen(c), u, 1);
					}
					// 0x005bf780 pushes all three of the leader's fields as dwords.
					civ3::direct<civ3::replay::add>(c, civ3::the_replay(c), 0xd,
						leader.owner(), leader.x(), leader.y(), name_of(c, leader), 0);
				}
				status(c, u, Unit::made_leader);
			}
		}
	}
	const UnitType type = type_of(c, u.type());
	if ((type.actions()[1] & 0x10040000) && type.enslave_results_in() != -1) {
		Unit captured{c, 0};
		const bool water = direct<tile::is_water>(c, direct<map::tile_at>(c, u.x(), u.y()));
		if (water && (the_game(c).flags() & 0x24000) && civ3::the_scenario(c).game_setup().capture_any_flag() &&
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
					message(c, u.x(), u.y(), ::source_literals::str_prince_enslave.ptr().addr, true);
					civ3::direct<civ3::game::play_sound_effect>(c, 0x35);
				}
			}
		}
		if (!captured && draw(c, 100) < 33 && type_of(c, u.type()).enslave_results_in() != -1) {
			const int32_t enslaved_type = type_of(c, u.type()).enslave_results_in();
			const Unit made = spawn(c, u, enslaved_type, u.x(), u.y(), false, race);
			if (made && u.owner() == screen(c)) {
				text(c, 0, type_of(c, u.type()).name().addr);
				text(c, 1, type_of(c, enslaved_type).name().addr);
				message(c, u.x(), u.y(), ::source_literals::str_normal_enslave.ptr().addr, true);
				civ3::direct<civ3::game::play_sound_effect>(c,
					type_of(c, loser.type()).unit_class() == UnitType::sea ? 0x35u : 0x34u);
			}
		}
	}
	if (u.experience() == 3 && type_of(c, u.type()).unit_class() == UnitType::sea)
		civ3::player(c, u32(u.owner())).flags() |= 0x100;
}

} // namespace civ3::units

CIV3_ADAPTER(unit_score_kill, civ3::units::score_kill);
