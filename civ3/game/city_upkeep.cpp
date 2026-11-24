// A city's turn (civ3/include/civ3/game/city.h): the parts of its upkeep
// that city_do_upkeep takes in turn, and the experience of the units it
// makes.
//
// The original reads the players' fields at their players_ globals,
// indexed by the player, as the tester keeps them.

#include "civ3/engine/animation.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/game.h"
#include "civ3/game/biq/difficulty.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/city_form.h"

CIV3_HAND_WRITTEN(main_screen_map_message);
CIV3_HAND_WRITTEN(player_spawn_unit);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(unit_animation_release);
CIV3_HAND_WRITTEN(animation_set_position);
CIV3_HAND_WRITTEN(rand);
CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(main_gui_show_notice);
CIV3_HAND_WRITTEN(window_refresh);
CIV3_HAND_WRITTEN(city_form_show);

namespace {

using civ3::Animation;
using civ3::Citizen;
using civ3::City;
using civ3::Field;
using civ3::IdList;
using civ3::biq::Building;
using civ3::biq::UnitType;
using rc::Cpu;

constexpr uint32_t player_size = sizeof(civ3::Player::Layout);
// The units that quell resistance (count_units_at's filter 4), and the
// pause of the map's messages.
constexpr uint32_t quelling_units = 4, message_pause = 1;
constexpr uint32_t none = 0xFFFFFFFFu;
// The experience levels of a new unit: regular and veteran, of the EXPR
// records 0 to 3.
constexpr int32_t regular = 1, veteran = 2, most_experienced = 3;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

template <class T> Field<T> of(const Cpu& c, uint32_t global, int32_t player, uint32_t offset = 0) {
	return {c.mem, global + u32(player) * player_size + offset};
}
int32_t building_count(const Cpu& c) { return Field<int32_t>(c.mem, civ3::globals::scenario_building_count); }
Building building(const Cpu& c, int32_t b) {
	return civ3::Ptr<Building>(c.mem, civ3::globals::scenario_buildings)[u32(b)];
}
bool on_screen(const Cpu& c, const City& city) {
	return int32_t{city.owner()} == Field<int32_t>(c.mem, civ3::globals::screen_player);
}
// Whether the city has a building, not obsolete for its owner, of the flag.
bool has_with(Cpu& c, const City& city, uint32_t flag) {
	bool found = false;
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!civ3::direct<civ3::cities::has_improvement>(c, city, b, true)) continue;
		if (!(building(c, b).flags() & flag)) continue;
		const int32_t tech = building(c, b).obsolete_by();
		if (tech < 0 || !civ3::direct<civ3::players::has_tech>(c, civ3::player(c, city.owner()), tech)) found = true;
	}
	return found;
}

} // namespace

namespace civ3::cities {

// A veteran of a building for its class, a regular else; a type of no class
// of the three is regular.
int32_t unit_experience(rc::Cpu& c, City city, gaddr<UnitType> type) {
	uint32_t flag;
	switch (UnitType(c, type.addr).unit_class()) {
	case 0: flag = Building::veteran_land_units; break;
	case 1: flag = Building::veteran_sea_units; break;
	case 2: flag = Building::veteran_air_units; break;
	default: return regular;
	}
	return has_with(c, city, flag) ? veteran : regular;
}

// Its units that quell resistance, each as many times as its owner's
// difficulty's quelled citizens, ask the first resisting citizen again
// whether it resists; the screen's player hears how many stopped where some
// still resist.
void quell_resistance(rc::Cpu& c, City city) {
	const IdList zs = city.citizens();
	int32_t resisting = 0;
	for (int32_t i = 0; i <= zs.last(); ++i) {
		const Citizen z(c, zs.object(i));
		if (z && z.status()) ++resisting;
	}
	const int32_t per_unit = Ptr<biq::Difficulty>(c.mem, globals::scenario_difficulties)[u32(
		of<int32_t>(c, globals::players_difficulty, city.owner()))].quelled_citizens();
	const int32_t units = direct<map::count_units_at>(c, int32_t{city.x()}, int32_t{city.y()}, quelling_units, -1, 0, -1);
	const auto tries = static_cast<int32_t>(u32(units) * u32(per_unit));
	int32_t ended = 0;
	for (int32_t k = 0; k < tries; ++k) {
		if (resisting <= 0) return;
		for (int32_t i = 0; i <= zs.last(); ++i) {
			const Citizen z(c, zs.object(i));
			if (!z || !z.status()) continue;
			if (!direct<citizens::update_resistance>(c, z, false)) {
				--resisting;
				++ended;
			}
			break;
		}
	}
	if (resisting <= 0 || ended <= 0 || !on_screen(c, city)) return;
	call(c, civ3_text_param_int, {0, u32(ended)});
	call_method(c, civ3_main_screen_map_message, globals::main_screen,
	            {u32(city.x()), u32(city.y()), globals::str_resistancequelled, message_pause});
}

// Each building it has, not obsolete, that makes a unit counts its timer up
// to its frequency, then makes the unit where the city has the building's
// resources, of the experience of the city's buildings, which the screen's
// player hears of.
void produce_units(rc::Cpu& c, City city) {
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!direct<has_improvement>(c, city, b, true)) continue;
		const int32_t tech = building(c, b).obsolete_by();
		if (tech >= 0 && direct<players::has_tech>(c, player(c, city.owner()), tech)) continue;
		const Building bldg = building(c, b);
		if (!(bldg.flags() & Building::produces_unit)) continue;
		Field<int32_t> timer = city.timers()[u32(b)];
		if (timer < bldg.unit_frequency() - 1) {
			timer += 1;
			continue;
		}
		const int32_t type = bldg.unit_produced();
		if (type == -1) continue;
		bool has = true;
		for (uint32_t k = 0; k < 2 && has; ++k) {
			const int32_t r = bldg.required_resources()[k];
			if (r != -1 && !direct<has_resource>(c, city, r)) has = false;
		}
		if (!has) continue;
		timer = 0;
		const Unit u(c, call_method(c, civ3_player_spawn_unit, player(c, city.owner()).addr,
		                            {u32(type), u32(city.x()), u32(city.y()), none, none, 0, 0, none}));
		if (!u) continue;
		const auto record = Ptr<UnitType>(c.mem, globals::scenario_unit_types)[u32(type)];
		const int32_t level = direct<unit_experience>(c, city, gaddr<UnitType>(record.addr));
		u.experience() = level < 0 ? 0 : level > most_experienced ? most_experienced : level;
		if (!on_screen(c, city)) continue;
		call(c, civ3_text_param_string, {0, bldg.name().addr, none, none});
		call(c, civ3_text_param_string, {1, city.name().addr, none, none});
		call(c, civ3_text_param_string, {2, record.name().addr, none, none});
		call_method(c, civ3_main_screen_map_message, globals::main_screen,
		            {u32(city.x()), u32(city.y()), globals::str_bldg_prods_unit, message_pause});
	}
}

// Its animation on the map made anew as the city's of `kind`
// (effect_animation_load): the one it has released where it animates
// (the zone of control's flag) and has one; at the city's tile, facing 5, its
// 0x24 3 [guess: as set_state's end of orders sets 1], nothing queued; with
// `random_start`, from a frame at random below the attack's count. The
// third argument is not read. The calls are below its two pushes.
void animation_setup(rc::Cpu& c, City city, int32_t kind, bool random_start, uint32_t) {
	constexpr uint32_t depth = 8;
	constexpr int32_t facing = 5;
	const Animation a = city.animation();
	if (a.holds_art() && city.animation_id()) {
		method_at(c, depth, civ3_unit_animation_release, globals::unit_art, {a.addr});
		city.animation_id() = 0;
	}
	city.animation_id() = kind;
	direct_at<animations::load_effect>(c, depth, globals::unit_art, a, kind);
	a.tile_x() = city.x();
	a.tile_y() = city.y();
	// The map's pixels of the tile, halved as the original divides them.
	const auto px = [](int32_t v, int shift) { return static_cast<int32_t>(u32(v) << shift) / 2; };
	method_at(c, depth, civ3_animation_set_position, a.addr, {u32(px(city.x(), 7)), u32(px(city.y(), 6))});
	direct_at<animations::set_target>(c, depth, a, px(city.x(), 7), px(city.y(), 6));
	a.direction() = facing;
	if (!random_start) return;
	a.kind() = Animation::attack;
	const int32_t frames = direct_at<animations::art_frame_count>(c, depth, a.info().get(), int32_t{Animation::attack});
	const auto drawn = static_cast<int32_t>(call_at(c, depth, civ3_rand));
	// The count is the art's info's (art_frame_count), which nothing here
	// keeps above 0; the original divides in the guest.
	if (frames == 0) civ3::divide_error(c, "city_animation_setup");
	a.frame() = drawn % frames;
	// The original clears it through a 4-byte setter that the linker folded
	// with method_set_dword_at_8 (0x00403cc0), of the object at its 4.
	a.queued_kind() = 0;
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
void do_upkeep(rc::Cpu& c, City city) {
	constexpr uint32_t depth = 8;
	// Its status bit that the upkeep clears [what: not known], and the
	// plague's animation.
	constexpr uint32_t status_4 = 4;
	constexpr int32_t plague_animation = 0xb;
	Field<uint8_t>(c.mem, globals::zoom_to_city) = 0;
	virtual_at(c, depth - 4, city.addr, City::assign_citizens_slot, {0});
	if (direct_at<culture_flip>(c, depth - 4, city)) return;
	city.status() &= ~status_4;
	city.teleports() = 0;
	city.draft_count() = 0;
	const auto count_down = [](auto f) {
		if (f > 0) f = f - 1;
	};
	count_down(city.draft_unhappy_turns());
	count_down(city.rush_unhappy_turns());
	count_down(city.propaganda_unhappy());
	direct_at<produce_units>(c, depth, city);
	for (int32_t b = 0; b < building_count(c); ++b) {
		if (!(building(c, b).characteristics() & Building::small_wonder)) continue;
		const uint32_t announced = civ3::player(c, city.owner()).small_wonders_announced().get() + u32(b);
		if (rc::rd8(c.mem, announced)) continue;
		if (!direct_at<can_build_improvement>(c, depth + 4, city, b, 1u)) continue;
		rc::wr8(c.mem, civ3::player(c, city.owner()).small_wonders_announced().get() + u32(b), 1);
		if (!on_screen(c, city) || static_cast<uint8_t>(call_at(c, depth + 4, civ3_is_multiplayer))) continue;
		call_at(c, depth + 4, civ3_text_param_string, {0, building(c, b).name().addr, none, none});
		method_at(c, depth + 4, civ3_main_gui_show_notice, globals::main_gui, {globals::str_summary_new_small_wonder, 0});
	}
	for (int32_t i = 0; i <= city.citizens().last(); ++i) {
		const Citizen z{c.mem, city.citizens().object(i)};
		if (z) direct_at<citizens::assimilate>(c, depth, z);
	}
	direct_at<quell_resistance>(c, depth, city);
	direct_at<spawn_pollution>(c, depth, city);
	direct_at<disease>(c, depth, city);
	direct_at<meltdown>(c, depth, city);
	direct_at<disorder>(c, depth, city);
	direct_at<celebration>(c, depth, city);
	if (city.status() & City::civil_disorder) {
		city.yields()[City::food_eaten] = city.tile_yields()[0];
	} else {
		const int32_t resisting = direct_at<resisting_citizens>(c, depth - 4, city, -1);
		city.yields()[City::food_eaten] = static_cast<int32_t>(u32(city.population().size() - resisting) *
		                                                       u32(Field<int32_t>(c.mem, globals::scenario_food_per_citizen)));
	}
	city.yields()[City::food_surplus] = static_cast<int32_t>(u32(city.tile_yields()[0]) - u32(city.yields()[City::food_eaten]));
	direct_at<recompute_production>(c, depth - 4, city);
	direct_at<recompute_commerce>(c, depth - 4, city);
	direct_at<recompute_happiness>(c, depth - 4, city);
	direct_at<grow>(c, depth - 4, city);
	if (city.population().size() == 0) return;
	const int32_t id = of<int32_t>(c, globals::players_id, city.owner());
	if (!(civ3::the_game(c).human_players() & 1u << (u32(id) & 31))) {
		virtual_at(c, depth - 4, city.addr, City::sell_replaced_slot, {});
		virtual_at(c, depth - 4, city.addr, City::ai_manage_slot, {});
	}
	direct_at<do_production>(c, depth - 4, city);
	if (city.population().size() == 0) return;
	direct_at<update_culture>(c, depth - 4, city);
	if (!city.ctpg().infected() && city.animation_id() == plague_animation) {
		method_at(c, depth - 4, civ3_unit_animation_release, globals::unit_art, {city.animation().addr});
		city.animation_id() = 0;
	}
	if (civ3::AerialView(c, globals::aerial_view).city().addr == city.addr && !rc::rd8(c.mem, globals::game_setup_unknown_1a72))
		method_at(c, depth - 4, civ3_window_refresh, globals::aerial_view);
	if (Field<uint8_t>(c.mem, globals::zoom_to_city))
		direct_at<civ3::ui::city_form_show>(c, depth - 4, civ3::CityForm(c, globals::city_form), city.addr, 0);
}

} // namespace civ3::cities

CIV3_ADAPTER(city_do_upkeep, civ3::cities::do_upkeep);
CIV3_ADAPTER(city_animation_setup, civ3::cities::animation_setup);
CIV3_ADAPTER(city_unit_experience, civ3::cities::unit_experience);
CIV3_ADAPTER(city_quell_resistance, civ3::cities::quell_resistance);
CIV3_ADAPTER(city_produce_units, civ3::cities::produce_units);
