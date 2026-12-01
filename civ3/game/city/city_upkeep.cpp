// A city's turn (civ3/include/civ3/game/city.h): the parts of its upkeep
// that city_do_upkeep takes in turn, and the experience of the units it
// makes.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/engine/unit_art.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/game/city.h"
#include "civ3/game/scenario.h"
#include "civ3/engine/snippets.h"
#include "civ3/crt/runtime.h"
#include "civ3/net/multiplayer.h"
#include "civ3/exe_names.h"
#include "civ3/engine/animation.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/game.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_bldg_prods_unit, "BLDG_PRODS_UNIT");
CIV3_STRING(str_resistancequelled, "RESISTANCEQUELLED");
CIV3_STRING(str_summary_new_small_wonder, "SUMMARY_NEW_SMALL_WONDER");

} // namespace source_literals
} // namespace

namespace {

using civ3::Animation;
using civ3::Citizen;
using civ3::City;
using civ3::IdList;
using civ3::biq::Building;
using civ3::biq::UnitType;
// The units that quell resistance (count_units_at's filter 4), and the
// pause of the map's messages.
constexpr uint32_t quelling_units = 4, message_pause = 1;
constexpr uint32_t none = 0xFFFFFFFFu;
// The experience levels of a new unit: regular and veteran, of the EXPR
// records 0 to 3.
constexpr int32_t regular = 1, veteran = 2, most_experienced = 3;

bool on_screen(City* city) {
	return int32_t{city->owner} == civ3::game::the_interface().screen_player();
}
// Whether the city has a building, not obsolete for its owner, of the flag.
bool has_with(civ3::GameState& rules_state, City* city, uint32_t flag) {
	bool found = false;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		if (!(civ3::scenario::building(rules_state, b)->flags & flag)) continue;
		const int32_t tech = civ3::scenario::building(rules_state, b)->obsolete_by;
		if (tech < 0 || !civ3::player(rules_state, city->owner)->has_tech(rules_state, tech)) found = true;
	}
	return found;
}

} // namespace

// A veteran of a building for its class, a regular else; a type of no class
// of the three is regular.
int32_t civ3::City::unit_experience(civ3::GameState& rules_state, UnitType* type) {
	City* city = this;
	uint32_t flag;
	switch (type->unit_class) {
	case 0: flag = Building::veteran_land_units; break;
	case 1: flag = Building::veteran_sea_units; break;
	case 2: flag = Building::veteran_air_units; break;
	default: return regular;
	}
	return has_with(rules_state, city, flag) ? veteran : regular;
}

// Its units that quell resistance, each as many times as its owner's
// difficulty's quelled citizens, ask the first resisting citizen again
// whether it resists; the screen's player hears how many stopped where some
// still resist.
void civ3::City::quell_resistance(civ3::GameState& rules_state) {
	City* city = this;
	IdList* zs = &city->citizens;
	int32_t resisting = 0;
	for (int32_t i = 0; i <= zs->last; ++i) {
		Citizen* z(static_cast<Citizen*>(zs->object(i)));
		if (z && z->status) ++resisting;
	}
	const int32_t per_unit = rules_state.scenario.difficulties[
		civ3::player(rules_state, city->owner)->difficulty].quelled_citizens;
	const int32_t units = map::count_units_at(rules_state, int32_t{city->x}, int32_t{city->y}, quelling_units, -1, 0, -1);
	const auto tries = static_cast<int32_t>(static_cast<uint32_t>(units) * static_cast<uint32_t>(per_unit));
	int32_t ended = 0;
	for (int32_t k = 0; k < tries; ++k) {
		if (resisting <= 0) return;
		for (int32_t i = 0; i <= zs->last; ++i) {
			Citizen* z(static_cast<Citizen*>(zs->object(i)));
			if (!z || !z->status) continue;
			if (!z->update_resistance(rules_state, false)) {
				--resisting;
				++ended;
			}
			break;
		}
	}
	if (resisting <= 0 || ended <= 0 || !on_screen(city)) return;
	civ3::engine::text_param_int(0, ended);
	civ3::game::the_interface().map_message(city->x, city->y, ::source_literals::str_resistancequelled.ptr(), static_cast<int32_t>(message_pause));
}

// Each building it has, not obsolete, that makes a unit counts its timer up
// to its frequency, then makes the unit where the city has the building's
// resources, of the experience of the city's buildings, which the screen's
// player hears of.
void civ3::City::produce_units(civ3::GameState& rules_state) {
	City* city = this;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!city->has_improvement(rules_state, b, true)) continue;
		const int32_t tech = civ3::scenario::building(rules_state, b)->obsolete_by;
		if (tech >= 0 && player(rules_state, city->owner)->has_tech(rules_state, tech)) continue;
		Building* bldg = civ3::scenario::building(rules_state, b);
		if (!(bldg->flags & Building::produces_unit)) continue;
		int32_t& timer = city->timers()[b];
		if (timer < bldg->unit_frequency - 1) {
			timer += 1;
			continue;
		}
		const int32_t type = bldg->unit_produced;
		if (type == -1) continue;
		bool has = true;
		for (uint32_t k = 0; k < 2 && has; ++k) {
			const int32_t r = bldg->required_resources[k];
			if (r != -1 && !city->has_resource(rules_state, r)) has = false;
		}
		if (!has) continue;
		timer = 0;
		Unit* u = player(rules_state, city->owner)->spawn_unit(rules_state, type, city->x, city->y, static_cast<int32_t>(none), static_cast<int32_t>(none), 0, 0, static_cast<int32_t>(none));
		if (!u) continue;
		auto& record = rules_state.scenario.unit_types[type];
		const int32_t level = city->unit_experience(rules_state, &record);
		u->experience = level < 0 ? 0 : level > most_experienced ? most_experienced : level;
		if (!on_screen(city)) continue;
		civ3::engine::text_param_string(0, bldg->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_string(1, city->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_string(2, record.name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::game::the_interface().map_message(city->x, city->y, ::source_literals::str_bldg_prods_unit.ptr(), static_cast<int32_t>(message_pause));
	}
}

// Its animation on the map made anew as the city's of `kind`
// (effect_animation_load): the one it has released where it animates
// (the zone of control's flag) and has one; at the city's tile, facing 5, its
// 0x24 3 [guess: as set_state's end of orders sets 1], nothing queued; with
// `random_start`, from a frame at random below the attack's count. The
// third argument is not read. The calls are below its two pushes.
void civ3::City::animation_setup(int32_t kind, bool random_start, uint32_t) {
	City* city = this;
	constexpr int32_t facing = 5;
	Animation* a = &city->animation;
	if (a->holds_art && city->animation_id) {
		the_unit_art().release_animation(a);
		city->animation_id = 0;
	}
	city->animation_id = kind;
	the_unit_art().load_effect(a, kind);
	a->tile_x = city->x;
	a->tile_y = city->y;
	// The map's pixels of the tile, halved as the original divides them.
	const auto px = [](int32_t v, int shift) { return static_cast<int32_t>(static_cast<uint32_t>(v) << shift) / 2; };
	a->set_position(px(city->x, 7), px(city->y, 6));
	a->set_target(px(city->x, 7), px(city->y, 6));
	a->direction = facing;
	if (!random_start) return;
	a->kind = Animation::attack;
	const int32_t frames = static_cast<civ3::UnitTypeArt*>(a->info)->frame_count(int32_t{Animation::attack});
	const auto drawn = static_cast<int32_t>(civ3::crt::rand());
	// The count is the art's info's (UnitTypeArt::frame_count), which nothing here
	// keeps above 0; the original divides in the guest.
	if (frames == 0) civ3::divide_error("City::animation_setup");
	a->frame = drawn % frames;
	// The original clears it through a 4-byte setter that the linker folded
	// with method_set_dword_at_8 (0x00403cc0), of the object at its 4.
	a->queued_kind = 0;
}

// Its turn (C3X's City_do_upkeep): its citizens put to work, its culture
// flip (which ends the turn where it flips), its counters of this turn and
// of unhappy turns counted down and its buildings' units made; each small
// wonder it is the first of its owner's cities to be able to build
// announced (SUMMARY_NEW_SMALL_WONDER to the screen's player outside a
// network game); its citizens assimilated, resistance quelled, pollution,
// disease, a meltdown, disorder and celebration; the food it eats, its
// yields and happiness, its growth; for an AI, its sales of replaced
// buildings and its management; its production and its culture; the
// plague's animation released where the plague is over; the aerial view
// redrawn where it shows the city; and the city screen opened where a popup
// asked to zoom to it.
void civ3::City::do_upkeep(civ3::GameState& rules_state) {
	City* city = this;
	// Its status bit that the upkeep clears [what: not known], and the
	// plague's animation.
	constexpr uint32_t status_4 = 4;
	constexpr int32_t plague_animation = 0xb;
	rules_state.zoom_to_city = 0;
	city->assign_citizens(rules_state, 0);
	if (city->culture_flip(rules_state)) return;
	city->status &= ~status_4;
	city->teleports = 0;
	city->draft_count = 0;
	const auto count_down = [](auto& f) {
		if (f > 0) f = f - 1;
	};
	count_down(city->draft_unhappy_turns);
	count_down(city->rush_unhappy_turns);
	count_down(city->propaganda_unhappy);
	city->produce_units(rules_state);
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!(civ3::scenario::building(rules_state, b)->characteristics & Building::small_wonder)) continue;
		if (civ3::player(rules_state, city->owner)->small_wonders_announced[b]) continue;
		if (!city->can_build_improvement(rules_state, b, 1u)) continue;
		civ3::player(rules_state, city->owner)->small_wonders_announced[b] = 1;
		if (!on_screen(city) || static_cast<uint8_t>(civ3::net::is_multiplayer())) continue;
		civ3::engine::text_param_string(0, civ3::scenario::building(rules_state, b)->name.ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::game::the_interface().notice(::source_literals::str_summary_new_small_wonder.ptr(), civ3::game::NoticeAction::none);
	}
	for (int32_t i = 0; i <= city->citizens.last; ++i) {
		Citizen* z{static_cast<Citizen*>(city->citizens.object(i))};
		if (z) z->assimilate(rules_state);
	}
	city->quell_resistance(rules_state);
	city->spawn_pollution(rules_state);
	city->disease(rules_state);
	city->meltdown(rules_state);
	city->disorder(rules_state);
	city->celebration(rules_state);
	if (city->status & City::civil_disorder) {
		city->yields[City::food_eaten] = city->tile_yields[0];
	} else {
		const int32_t resisting = city->resisting_citizens(-1);
		city->yields[City::food_eaten] = static_cast<int32_t>(static_cast<uint32_t>(city->population.size - resisting) *
		                                                       static_cast<uint32_t>(rules_state.scenario.rules.food_per_citizen));
	}
	city->yields[City::food_surplus] = static_cast<int32_t>(static_cast<uint32_t>(city->tile_yields[0]) - static_cast<uint32_t>(city->yields[City::food_eaten]));
	city->recompute_production(rules_state);
	city->recompute_commerce(rules_state);
	city->recompute_happiness(rules_state);
	city->grow(rules_state);
	if (city->population.size == 0) return;
	const int32_t id = civ3::player(rules_state, city->owner)->id;
	if (!(rules_state.game.human_players & 1u << (static_cast<uint32_t>(id) & 31))) {
		city->sell_replaced(rules_state);
		city->ai_manage(rules_state);
	}
	city->do_production(rules_state);
	if (city->population.size == 0) return;
	city->update_culture(rules_state);
	if (!city->ctpg.infected && city->animation_id == plague_animation) {
		the_unit_art().release_animation(&city->animation);
		city->animation_id = 0;
	}
	if (civ3::game::the_interface().aerial_city() == city && !rules_state.scenario.game_setup.unknown_1a72)
		civ3::game::the_interface().refresh(civ3::game::Screen::aerial);
	if (rules_state.zoom_to_city)
		civ3::game::the_interface().open_city(city, 0);
}

