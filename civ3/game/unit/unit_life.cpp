// Unit lifecycle: upgrades, disbanding, sacrifice, healing, turn start, despawn, and static cleanup.

#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/text.h"
#include "civ3/engine/unit_art.h"
#include "civ3/game/int_vector.h"
#include "civ3/engine/snippets.h"
#include "civ3/globals.h"
#include "civ3/game/replay.h"
#include "civ3/game/unit.h"
#include "civ3/game/unit_state.h"
#include "civ3/game/scenario.h"
#include "civ3/net/multiplayer.h"
#include "civ3/game/source_literals.h"
#include "civ3/exe_names.h"
#include "platform/timer.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/animation_queue.h"
#include "civ3/game/biq/civilization.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/government.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/fighter.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/tile.h"
#include "civ3/net/mp_queries.h"
#include "civ3/game/state.h"
#include <algorithm>

namespace {
namespace source_literals {

CIV3_LITERAL(sacrifice_culture_rate, int32_t, 20);

CIV3_STRING(str_disband_shields, "DISBANDSHIELDS");
CIV3_STRING(str_jungle_disease, "UNITJUNGLEDISEASE");
CIV3_STRING(str_sacrifice_report, "SACRIFICE_REPORT");
CIV3_STRING(str_ship_sunk, "SHIPSUNK");

} // namespace source_literals
} // namespace

namespace {

using civ3::City;
using civ3::Game;
using civ3::IdList;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::Unit;
using civ3::biq::IntVector;
using civ3::biq::UnitType;
constexpr uint32_t none = 0xFFFFFFFFu;
constexpr int32_t land = 0, sea = 1, air = 2;
constexpr int32_t sea_terrain = 0xc, ocean = 0xd, jungle = 8;
constexpr int32_t air_superiority = 0xf;
constexpr uint32_t has_attacked = 4, recon_out = 8, turn_bits = 0x47, healed_moving = 1;
constexpr uint32_t safe_at_sea = 0x2000, safe_in_ocean = 0x4000, safe_ships = 1, heals = 0x100, sailors = 7;
constexpr uint32_t heals_land = 2, heals_sea = 0x20000, heals_air = 0x40000;
constexpr uint32_t king_games = 0x1800, regicide_landmass = 0x800, flag_games = 0x24000, kill_score_games = 0x26000;
constexpr uint32_t replay_king = 7, replay_flag = 10;
constexpr uint32_t kind_death = 6, watch_deaths = 0x10, upgrade_kind = 7;
constexpr uint32_t outside_shields = 0x10;
constexpr uint32_t sacrifice_tech = 0x100000;
constexpr int32_t most_experience = 2;
constexpr uint32_t ship_loss = 2, ship_loss_trait = 4, jungle_loss = 1000;
constexpr int32_t most_hp = 9999;
constexpr uint32_t units_lost = 17;

int32_t screen_id(civ3::GameState& rules_state) { return civ3::player(rules_state, civ3::game::the_interface().screen_player())->id; }
char* name_of(civ3::GameState& rules_state, Unit* u) {
	return u->name[0] ? u->name.ptr() : civ3::scenario::unit_type(rules_state, u->type)->name.ptr();
}

bool has(civ3::GameState& rules_state, Unit* u, int32_t ability) {
	return u->has_ability(rules_state, ability);
}
bool type_has(civ3::GameState& rules_state, int32_t type, int32_t ability) {
	return civ3::scenario::unit_type(rules_state, type)->has_ability(ability);
}
int32_t draw(civ3::GameState& rules_state, uint32_t limit) {
	return rules_state.game.random.draw(limit) & 0xffff;
}
void text_param(char* text) {
	civ3::engine::text_param_string(0, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}
void play_death(Unit* u) {
	civ3::game::the_interface().set_animating(true);
	civ3::game::the_interface().play_unit(u, static_cast<int32_t>(kind_death), 0);
	civ3::game::the_interface().set_animating(false);
}
void queue_death(Unit* u) {
	const uint32_t now = platform::timer::milliseconds();
	civ3::mp::queue_animation(u->id, kind_death, 0, now);
}
int32_t hp_left(civ3::GameState& rules_state, Unit* u) {
	const int32_t left = u->max_hit_points(rules_state) - u->damage;
	return left < 0 ? 0 : left > most_hp ? most_hp : left;
}
void redraw_if_explored(civ3::GameState& rules_state, Unit* u) {
	if (civ3::map::tile_at(rules_state, u->x, u->y)->explored & civ3::bit(screen_id(rules_state)))
		civ3::game::the_interface().redraw_map();
}
void add_shields(civ3::GameState& rules_state, City* city, int32_t sum) {
	const auto cost = [&] { return city->order_cost(rules_state); };
	city->shields = sum < cost() ? sum : cost();
}

} // namespace

bool civ3::City::not_capped_or_starving(civ3::GameState& rules_state) {
	City* city = this;
	if (city->requires_improvement_to_grow(rules_state) != -1) return false;
	return city->yields[City::food_surplus] >= 0;
}

Unit* civ3::Unit::upgrade(civ3::GameState& rules_state, bool free) {
	Unit* u = this;
	if (!free) {
		Player* p = civ3::player(rules_state, u->owner);
		const int32_t cost = u->upgrade_cost(rules_state);
		civ3::player(rules_state, u->owner)->set_treasury(p->gold_rest + p->gold_key - cost);
	}
	const int32_t x = u->x, y = u->y;
	City* city = map::city_at(rules_state, x, y);
	const uint32_t type = city ? static_cast<uint32_t>(city->upgrade_type(rules_state, u->type)) : none;
	Unit* made = civ3::player(rules_state, u->owner)->spawn_unit(rules_state, static_cast<int32_t>(type), x, y, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (made) {
		if (u->state == fortified) {
			made->set_state(rules_state, 0);
			if (made->animation.holds_art) {
				made->animation.direction = 3;
				made->animation.queued_kind = upgrade_kind;
			}
			made->set_state(rules_state, fortified);
		}
		char* from = u->name.ptr(), *to = made->name.ptr();
		civ3::cstr::copy(to, from);
		const int32_t level = u->experience;
		made->experience = level < 0 ? 0 : level > most_experience ? most_experience : level;
		made->race = u->race;
		made->moves_used = made->max_move_points(rules_state);
	}
	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* v{static_cast<Unit*>(units->object(i))};
		if (!v || v->container != u->id) continue;
		v->disembark(rules_state, static_cast<int32_t>(none), static_cast<int32_t>(none));
		if (!made || !made->can_load(rules_state, v)) continue;
		v->container = made->id;
		v->set_state(rules_state, fortified);
		if (type_has(rules_state, made->type, UnitType::army)) made->load_into_army(rules_state, v);
	}
	u->despawn(rules_state, 0, false, false, false, false, true, false);
	return made;
}

void civ3::Unit::disband(civ3::GameState& rules_state) {
	Unit* u = this;
	if (civ3::net::is_multiplayer() && hp_left(rules_state, u) == 0) return;
	City* city = map::city_at(rules_state, u->x, u->y);
	if (city && static_cast<uint8_t>(city->can_take_outside_shields(rules_state, 0))) {
		const auto cost = static_cast<int32_t>(
			static_cast<uint32_t>(civ3::player(rules_state, u->owner)->unit_cost(rules_state, u->type, false)));
		const int32_t shields = cost / 4;
		if (shields > 0) {
			city->status |= outside_shields;
			add_shields(rules_state, city, shields + city->shields);
			if (u->owner == civ3::game::the_interface().screen_player()) {
				text_param(name_of(rules_state, u));
				civ3::engine::text_param_int(0, shields);
				civ3::game::the_interface().map_message(u->x, u->y, ::source_literals::str_disband_shields.ptr(), 0);
				civ3::game::the_interface().redraw_map();
			}
		}
	}
	const bool watched = rules_state.game.preferences_for(civ3::scenario::unit_type(rules_state, u->type)->unit_class) &
	                     watch_deaths;
	if (watched || civ3::net::is_multiplayer()) {
		if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id))
			queue_death(u);
		else if (!civ3::net::is_multiplayer())
			play_death(u);
	}
	if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id)) {
		if (civ3::net::is_multiplayer()) u->damage = std::max<int32_t>(u->max_hit_points(rules_state), 0);
		return;
	}
	u->despawn(rules_state, 0, true, false, false, false, false, false);
}

int32_t civ3::Unit::sacrifice_culture(civ3::GameState& rules_state) {
	Unit* u = this;
	constexpr uint32_t doubles_sacrifice = 0x20000000;
	const int32_t cost = civ3::player(rules_state, u->owner)->unit_cost(rules_state, u->type, false);
	int32_t culture = static_cast<int32_t>(static_cast<uint32_t>(cost) * static_cast<uint32_t>(::source_literals::sacrifice_culture_rate.get())) / 10;
	City* city = map::city_at(rules_state, u->x, u->y);
	if (!city) return culture;
	biq::Government* gov = &rules_state.scenario.governments[
		civ3::player(rules_state, city->owner)->government];
	if (gov->xenophobic) {
		const double share = city->nationals_share(rules_state);
		if (share < static_cast<double>(::civ3::source_literals::float_0_51.get())) return 0;
	}
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		if (city->improvement_obsolete(rules_state, b)) continue;
		if (rules_state.scenario.buildings[b].flags & doubles_sacrifice)
			culture = static_cast<int32_t>(static_cast<uint32_t>(culture) * 2);
	}
	return culture;
}

bool civ3::Unit::sacrifice(civ3::GameState& rules_state) {
	Unit* u = this;
	civ3::FixedString<260> name{};
	if (u->owner == 0 || has(rules_state, u, UnitType::flag_unit) || hp_left(rules_state, u) == 0) return false;
	if (!civ3::player(rules_state, u->owner)->knows_tech_with_flags(rules_state, sacrifice_tech)) return false;
	if (civ3::player(rules_state, u->owner)->race == u->race) return false;
	if (!map::city_at(rules_state, u->x, u->y)) return false;
	const int32_t x = u->x, y = u->y, owner = u->owner;
	City* city = map::city_at(rules_state, x, y);
	const auto worth = static_cast<int32_t>(u->sacrifice_culture(rules_state));
	// Capped at the one-city cultural victory threshold.
	const int32_t most = rules_state.game.unknown_340[1];
	int32_t culture = worth + city->culture[city->owner];
	if (culture >= most) culture = most;
	const bool watched = rules_state.game.preferences_for(civ3::scenario::unit_type(rules_state, u->type)->unit_class) &
	                     watch_deaths;
	if (watched || civ3::net::is_multiplayer()) {
		if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id))
			queue_death(u);
		else if (!civ3::net::is_multiplayer())
			play_death(u);
	}
	name.assign((name_of(rules_state, u)));
	if (civ3::net::is_multiplayer() && civ3::game::player_is_human(rules_state, civ3::player(rules_state, owner)->id)) {
		if (civ3::net::is_multiplayer()) u->damage = std::max<int32_t>(u->max_hit_points(rules_state), 0);
	} else {
		u->despawn(rules_state, 0, true, false, false, false, false, false);
	}
	city->culture[city->owner] = std::max<int32_t>(culture, 0);
	city->recompute_cultural_level(rules_state, false, false, false);
	(&civ3::player(rules_state, owner)->culture)->add(worth);
	if (civ3::game::the_interface().screen_player() == owner) {
		civ3::engine::text_param_string(0, name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_int(1, worth);
		civ3::engine::text_param_string(2, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::game::the_interface().map_message(x, y, ::source_literals::str_sacrifice_report.ptr(), 1);
	}
	return true;
}

void civ3::Unit::join_city(civ3::GameState& rules_state, City* city) {
	Unit* u = this;
	for (int32_t k = 0; k < civ3::scenario::unit_type(rules_state, u->type)->population_cost; ++k)
		if (city->requires_improvement_to_grow(rules_state) == -1)
			city->add_population(rules_state, 1, u->race);
	if (civ3::game::the_interface().unit_on_screen(u, 0, 0))
		redraw_if_explored(rules_state, u);
	u->despawn(rules_state, 0, false, false, false, false, false, false);
}

void civ3::Unit::hurry_production(civ3::GameState& rules_state) {
	Unit* u = this;
	if (City* city = map::city_at(rules_state, u->x, u->y)) {
		city->status |= outside_shields;
		const auto cost = [&] { return city->order_cost(rules_state); };
		const int32_t first = cost();
		city->shields = first < cost() ? first : cost();
		if (int32_t{city->owner} == civ3::game::the_interface().screen_player()) civ3::game::the_interface().redraw_map();
	}
	u->despawn(rules_state, 0, true, false, false, false, false, false);
}

// Original quirk: compares unit id against screen player index.
void civ3::Unit::start_science_age(civ3::GameState& rules_state) {
	Unit* u = this;
	if (map::city_at(rules_state, u->x, u->y)) {
		civ3::player(rules_state, u->owner)->set_science_age(rules_state, true);
		if (u->id == civ3::game::the_interface().screen_player())
			civ3::game::the_interface().notice(::civ3::source_literals::str_summary_golden_age.ptr(), civ3::game::NoticeAction::none);
	}
	u->despawn(rules_state, 0, true, false, false, false, false, false);
}

Unit* civ3::Unit::form_army(civ3::GameState& rules_state) {
	Unit* u = this;
	Unit* made = civ3::player(rules_state, u->owner)->spawn_unit(rules_state, rules_state.scenario.rules.build_army_unit, u->x, u->y, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
	if (made) made->race = u->race;
	u->despawn(rules_state, 0, false, false, false, false, false, false);
	return made;
}

void civ3::Unit::load_into_army(civ3::GameState& rules_state, Unit* u) {
	Unit* army = this;
	if (army->moves_used <= u->moves_used) army->moves_used = u->moves_used;
	army->damage = std::max<int32_t>(u->damage + army->damage, 0);
	const bool attacked = (u->status & has_attacked) != 0;
	u->moves_used = 0;
	u->damage = 0;
	if (attacked) army->status |= has_attacked;
	army->army_size += 1;
	Unit* top = find_unit(&rules_state.unit_list, army->army_top_defender);
	if (!top) {
		army->army_top_defender = u->id;
		return;
	}
	const auto fortification = [&](Unit* v) {
		return v->fortification_bonus(rules_state);
	};
	const int32_t top_hp = hp_left(rules_state, top);
	const int32_t top_strength =
		((fortification(top) + 100) * top->defence_strength(rules_state) * top_hp) / 100;
	const int32_t hp = hp_left(rules_state, u);
	int32_t bonus = 0;
	if (Unit* holder = u->containing_army(rules_state)) {
		bonus = fortification(holder);
	} else if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == land &&
	           !(map::tile_at(rules_state, u->x, u->y)->is_water() != 0) && u->state == fortified &&
	           u->moves_left(rules_state) > 0) {
		bonus = rules_state.scenario.rules.fortification_defence_bonus;
	}
	const int32_t strength = (u->defence_strength(rules_state) * (bonus + 100) * hp) / 100;
	if (rules_state.scenario.fighter.prefer_defender(rules_state, u, strength, top, top_strength, true))
		army->army_top_defender = u->id;
}

bool civ3::Unit::can_heal_at(civ3::GameState& rules_state, int32_t x, int32_t y) {
	Unit* u = this;
	if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == sea && (civ3::map::tile_at(rules_state, x, y)->is_water() != 0)) return false;
	const int32_t holder = map::holder_at(rules_state, x, y, -1, true);
	if (holder != -1 && holder != u->owner) return false;
	const int32_t territory = static_cast<uint8_t>(civ3::map::tile_at(rules_state, x, y)->get_territory());
	if (territory == 0 || territory == u->owner) return true;
	if (type_has(rules_state, u->type, UnitType::army)) return true;
	if (Unit* holding{static_cast<Unit*>(rules_state.unit_list.object(u->container))}; holding && has(rules_state, holding, UnitType::army))
		return true;
	if (civ3::player(rules_state, u->owner)->treaties[territory] & 2) return true;
	return civ3::player(rules_state, u->owner)->count_wonders_with_small_flag(rules_state, heals, nullptr) > 0;
}

void civ3::Unit::heal_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	if (civ3::net::is_multiplayer() &&
	    static_cast<uint8_t>(the_mp_object().MpObject::unit_busy(u->id)))
		return;
	const bool bonus = has(rules_state, u, UnitType::army) &&
	                   civ3::player(rules_state, u->owner)->count_wonders_with_small_flag(rules_state, heals, nullptr) > 0;
	int32_t hp = has(rules_state, u, UnitType::army)
	                 ? u->max_hit_points(rules_state)
	                 : rules_state.scenario.experience[3].base_hit_points;
	hp = hp - 1;
	const auto healed = [&](int32_t amount) { u->damage = std::max<int32_t>(u->damage - amount, 0); };
	if (City* city = map::city_at(rules_state, u->x, u->y)) {
		const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
		const uint32_t building = cls == land ? heals_land : cls == sea ? heals_sea : cls == air ? heals_air : 0;
		if (building &&
		    city->count_improvements_with_flag(rules_state, building) > 0) {
			healed(hp);
			return;
		}
		healed(bonus ? (hp * 2) / 3 : hp / 2);
		return;
	}
	if (!has(rules_state, u, UnitType::army)) {
		healed(hp / 4);
		return;
	}
	const int32_t territory =
		static_cast<uint8_t>(civ3::map::tile_at(rules_state, u->x, u->y)->get_territory());
	if (territory != 0 && territory != u->owner && !(civ3::player(rules_state, u->owner)->treaties[territory] & 2))
		healed(bonus ? hp / 3 : hp / 4);
	else
		healed(bonus ? hp / 2 : hp / 3);
}

void civ3::Unit::wake(civ3::GameState& rules_state) {
	Unit* u = this;
	const bool sight = civ3::scenario::unit_type(rules_state, u->type)->unit_class == sea && (u->state == fortified || u->state == air_superiority);
	u->clear_orders(rules_state);
	if (sight) u->update_sight(rules_state, false, false, true);
}

void civ3::Unit::start_turn(civ3::GameState& rules_state) {
	Unit* u = this;
	u->unknown_1ed = 0;
	const auto lost = [&](const char* key, bool show_tile) {
		if (u->owner == civ3::game::the_interface().screen_player()) {
			if (civ3::net::is_multiplayer()) {
				queue_death(u);
			} else {
				if (show_tile)
					civ3::game::the_interface().show_tile(u->x, u->y);
				text_param(name_of(rules_state, u));
				civ3::game::the_interface().map_message(u->x, u->y, key, 1);
				play_death(u);
			}
		}
		if (!civ3::net::is_multiplayer()) u->despawn(rules_state, 0, true, false, false, false, false, false);
	};
	const auto terrain = [&] {
		return static_cast<int32_t>(civ3::map::tile_at(rules_state, u->x, u->y)->terrain_type());
	};
	if (u->container == -1) {
		const auto at_risk = [&] {
			Player* p = civ3::player(rules_state, u->owner);
			if (has(rules_state, u, UnitType::sinks_at_sea) && !p->knows_tech_with_flags(rules_state, safe_at_sea) &&
			    p->count_wonders_with_flag(rules_state, safe_ships, nullptr) == 0 &&
			    terrain() == sea_terrain)
				return true;
			return has(rules_state, u, UnitType::sinks_in_ocean) && !p->knows_tech_with_flags(rules_state, safe_in_ocean) &&
			       terrain() == ocean;
		};
		if (at_risk()) {
			auto& civ = rules_state.scenario.civilizations[
				civ3::player(rules_state, u->owner)->race];
			const bool trait = static_cast<uint8_t>(civ.has_trait(sailors)) != 0;
			if (draw(rules_state, trait ? ship_loss_trait : ship_loss) == 0) {
				lost(::source_literals::str_ship_sunk.ptr(), true);
				return;
			}
		}
		if (civ3::scenario::unit_type(rules_state, u->type)->population_cost == 0 && u->state == fortified && terrain() == jungle &&
		    draw(rules_state, jungle_loss) == 0) {
			lost(::source_literals::str_jungle_disease.ptr(), false);
			return;
		}
	}
	if (u->damage > 0 && (u->moves_used == 0 || (u->status & healed_moving)) &&
	    u->can_heal_at(rules_state, u->x, u->y)) {
		u->heal_turn(rules_state);
		if (civ3::game::player_is_human(rules_state, civ3::player(rules_state, u->owner)->id) && !civ3::net::is_multiplayer() && u->damage == 0 && u->state == fortified &&
		    u->container == -1) {
			if (civ3::scenario::unit_type(rules_state, u->type)->unit_class != land ||
			    (!(map::tile_at(rules_state, u->x, u->y)->is_water() != 0) &&
			     !civ3::map::tile_at(rules_state, u->x, u->y)->has_city() &&
			     !civ3::map::tile_at(rules_state, u->x, u->y)->has_colony()))
				u->wake(rules_state);
		}
	}
	if (civ3::scenario::unit_type(rules_state, u->type)->unit_class == sea && (u->state == fortified || u->state == air_superiority))
		u->update_sight(rules_state, false, false, true);
	if (u->status & recon_out) u->clear_air_recon(rules_state);
	u->moves_used = 0;
	u->status &= ~turn_bits;
}

void civ3::Unit::despawn(civ3::GameState& rules_state, int32_t killer, bool count_loss, bool lose_aircraft_passengers, bool keep_landmass, bool keep_landmass_too, bool quiet, bool flag_home) {
	Unit* u = this;
	Game* game = &rules_state.game;
	if (civ3::net::is_multiplayer() &&
	    static_cast<uint8_t>(the_mp_object().MpObject::holds_unit(u)))
		the_mp_object().MpObject::forget_unit(u->id);
	const auto landmass = static_cast<int16_t>(
		map::tile_at(rules_state, u->x, u->y)->get_landmass());
	const int32_t id = u->id, owner = u->owner, type = u->type;
	const bool is_king = has(rules_state, u, UnitType::king);
	has(rules_state, u, UnitType::flag_unit);
	const auto replay = [&](uint32_t kind, int32_t who, char* what) {
		rules_state.replay.add(rules_state, static_cast<uint8_t>(kind), who, u->x, u->y, what, 0);
	};
	if (!quiet && is_king && (game->flags & king_games)) replay(replay_king, u->owner, name_of(rules_state, u));
	if (u->moving) {
		civ3::game::the_interface().drop_moving(u);
		u->moving = 0;
	}
	if (u->group_move) u->leave_group(rules_state);
	const auto race_player = [&](int32_t race) {
		auto& civ = rules_state.scenario.civilizations[race];
		return int32_t{static_cast<int8_t>(civ.player(rules_state))};
	};
	if (count_loss) {
		const auto rp = rules_state.scenario.civilizations[u->race].player(rules_state);
		if (rp != u->owner) civ3::player(rules_state, rp)->relations[u->owner][static_cast<int32_t>(units_lost)] += 1;
	}

	if (game->flags & flag_games) {
		const bool captured_elsewhere = rules_state.scenario.game_setup.capture_any_flag && killer != 0 &&
		                                killer != owner;
		if (u->captive_race != -1) {
			const auto home = [&] {
				const int32_t to = u->captive_race == -1 ? -1 : race_player(u->captive_race);
				rules_state.replay.add(rules_state, static_cast<uint8_t>(replay_flag), to, u->x, u->y, nullptr, 0);
				const int16_t captive = u->captive_type;
				const int32_t at = u->captive_race == -1 ? -1 : race_player(u->captive_race);
				civ3::player(rules_state, at)->spawn_at_capital(rules_state, int32_t{captive});
			};
			if ((civ3::map::tile_at(rules_state, u->x, u->y)->is_water() != 0)) {
				if (!captured_elsewhere) home();
			} else if (flag_home || civ3::player(rules_state, owner)->id == 0) {
				home();
			} else {
				Unit* made = civ3::player(rules_state, owner)->spawn_unit(rules_state, int32_t{u->captive_type}, u->x, u->y, static_cast<int32_t>(none), static_cast<int32_t>(none), 1, 0, static_cast<int32_t>(none));
				if (made) made->race = u->captive_race;
			}
		} else if (has(rules_state, u, UnitType::flag_unit) && flag_home && !captured_elsewhere) {
			const int32_t race = u->race;
			replay(replay_flag, race, 0);
			civ3::player(rules_state, race)->spawn_at_capital(rules_state, u->type);
		}
	}
	civ3::game::the_interface().forget_unit(u);
	u->damage = std::max<int32_t>(u->max_hit_points(rules_state), 0);
	u->set_escortee(rules_state, static_cast<int32_t>(none));
	if ((game->flags & kill_score_games) && killer != 0 && killer != owner) {
		const int32_t rate = game->unknown_340[6];
		civ3::player(rules_state, killer)->victory_points[0] +=
			civ3::scenario::unit_type(rules_state, u->type)->shield_cost / 10 * rate;
		civ3::player(rules_state, killer)->unknown_15b8[1] +=
			civ3::scenario::unit_type(rules_state, u->type)->shield_cost / 10 * rate;
	}

	IdList* units = &rules_state.unit_list;
	for (int32_t i = 0; i <= units->last; ++i) {
		Unit* v{static_cast<Unit*>(units->object(i))};
		if (!v) continue;
		if (v->escortee == id) v->set_escortee(rules_state, static_cast<int32_t>(none));
		if (v->container != id) continue;
		const int32_t cls = civ3::scenario::unit_type(rules_state, u->type)->unit_class;
		if (has(rules_state, u, UnitType::army) || (cls == air && lose_aircraft_passengers) ||
		    (cls == sea && (civ3::map::tile_at(rules_state, u->x, u->y)->is_water() != 0)))
			v->despawn(rules_state, killer, false, false, false, false, false, false);
		else
			v->disembark(rules_state, static_cast<int32_t>(none), static_cast<int32_t>(none));
	}
	u->move(rules_state, static_cast<int32_t>(none), static_cast<int32_t>(none));

	game->unit_count -= 1;
	civ3::player(rules_state, owner)->unit_count -= 1;
	const auto bombards = [&] { return civ3::scenario::unit_type(rules_state, u->type)->bombard_strength > 0; };
	const bool is_military = [&] {
		if (u->attack_strength(rules_state) > 0 || u->defence_strength(rules_state) > 0) return true;
		if (bombards() && !has(rules_state, u, UnitType::cruise_missile)) return true;
		const int32_t of_army = u->army_type(rules_state);
		if (type_has(rules_state, u->type, UnitType::nuclear)) return true;
		if (of_army != -1 && type_has(rules_state, of_army, UnitType::nuclear)) return true;
		return bombards() && has(rules_state, u, UnitType::cruise_missile);
	}();
	if (is_military) civ3::player(rules_state, owner)->military_unit_count -= 1;
	Player* p = civ3::player(rules_state, owner);
	p->unit_type_lost(rules_state, type, 1);
	int16_t& count = p->unit_type_counts[type];
	if (count) {
		count -= 1;
		if (type_has(rules_state, type, UnitType::army)) {
			int16_t& armies = p->army_count;
			armies = static_cast<int16_t>(std::max<int32_t>(int32_t{armies} - 1, 0));
		}
	}
	civ3::game::the_interface().forget_unit(u);
	civ3::the_unit_art().release_animation(&u->animation);
	u->unknown_1dc = 0;
	if (units->slots && id >= 0 && id <= units->last && units->slots[id].item) {
		id_list::deferred_delete(rules_state, units->slots[id].item);
		units->slots[id].item = 0;
		units->slots[id].next_free = units->free_head;
		units->free_head = id;
		units->free_count += 1;
	}
	if (civ3::game::the_interface().selected_unit() == u)
		civ3::game::the_interface().select_unit(nullptr, 0);
	if (!keep_landmass && !keep_landmass_too && !quiet) {
		const bool regicide = is_king && (game->flags & regicide_landmass);
		p->check_elimination(rules_state, int32_t{landmass}, killer, regicide);
	}
}

void civ3::Unit::leave_group(civ3::GameState& rules_state) {
	Unit* u = this;
	int32_t local{};
	UnitEscorters* e = &u->escorters;
	civ3::biq::IntVector* ids = &e->ids;
	const auto size = [&] { return ids->size(); };
	const auto first_escorter = [&] {
		return civ3::find_unit(rules_state, e->next(&local, true));
	};
	for (uint32_t i = 0; i < size(); ++i) {
		if (e->first()[static_cast<int32_t>(i)] == -1) continue;
		if (Unit* v = first_escorter()) v->set_escortee(rules_state, u->escortee);
		break;
	}
	if (u->escortee == -1) {
		if (Unit* v = first_escorter()) {
			const int32_t gx = u->goto_x, gy = u->goto_y;
			v->set_state(rules_state, Unit::go_to);
			v->goto_x = gx;
			v->goto_y = gy;
		}
	}
	for (uint32_t i = 0; e->first() && i < (static_cast<uint32_t>(static_cast<int32_t>(reinterpret_cast<uint8_t*>(e->last()) - reinterpret_cast<uint8_t*>(e->first())) >> 2)); ++i) {
		const int32_t id = e->first()[static_cast<int32_t>(i)];
		if (id == -1) continue;
		if (Unit* v = civ3::find_unit(rules_state, id)) v->set_escortee(rules_state, -1);
	}
	local = 0;
	ids->resize_entry(10, &local);
	for (uint32_t i = 0; i < 10; ++i) e->first()[i] = static_cast<int32_t>(0xFFFFFFFFu);
	e->count = e->first() ? static_cast<int32_t>(static_cast<int32_t>(reinterpret_cast<uint8_t*>(e->last()) - reinterpret_cast<uint8_t*>(e->first())) >> 2) : 0;
	u->set_escortee(rules_state, -1);
	u->group_move = 0;
	u->set_state(rules_state, Unit::no_orders);
}

namespace civ3::units {

// try_flying_over_tile clears and uses four candidates (0x005c68a0).
void flak_units_clear(civ3::GameState& rules_state) {
	for (uint32_t i = 0; i < flak_slots; ++i) rules_state.flak_units[i] = nullptr;
}

} // namespace civ3::units

int32_t civ3::Culture::add(int32_t n) {
	Culture* self = this;
	const int32_t total = static_cast<int32_t>(static_cast<uint32_t>(self->total) + static_cast<uint32_t>(n));
	self->total = total < 0 ? 0 : total;
	return self->total;
}

namespace civ3::game {

void unit_set_moving(civ3::Unit* u, const uint8_t moving) {
	if (!u->moving && moving) {
		civ3::game::the_interface().add_moving(u);
	} else if (u->moving && !moving) {
		civ3::game::the_interface().drop_moving(u);
	}
	u->moving = moving;
}

uint32_t flak_units_destroy() {
	units::flak_units_clear(civ3::game_state);
	return 0;
}
uint32_t stealth_target_candidates_destroy() {
	std::destroy_at(&civ3::game_state.stealth_target_candidates);
	return 0;
}

} // namespace civ3::game
