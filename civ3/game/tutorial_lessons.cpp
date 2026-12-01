// The tutorial's lessons of a selected unit (civ3/include/civ3/game/tutorial.h).

#include "civ3/game/image_strings.h"
#include "civ3/game/interface.h"
#include "civ3/engine/state.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/window.h"
#include "civ3/game/scenario.h"
#include "civ3/game/ai.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/map_queries.h"
#include "civ3/game/paths.h"
#include "civ3/game/tile.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/city.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tutorial.h"
#include "civ3/game/unit.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace civ3::image_strings {
namespace {

CIV3_GLOBAL_INIT(tutorial_keys, tutorial_keys, const char*[22], {
	str_tutorial_keys_0.ptr(),
	str_tutorial_keys_1.ptr(),
	str_tutorial_keys_2.ptr(),
	str_tutorial_keys_3.ptr(),
	str_tutorial_keys_4.ptr(),
	str_tutorial_keys_5.ptr(),
	str_tutorial_keys_6.ptr(),
	str_tutorial_keys_7.ptr(),
	str_tutorial_keys_8.ptr(),
	str_tutorial_keys_9.ptr(),
	str_tutorial_keys_10.ptr(),
	str_tutorial_keys_11.ptr(),
	str_tutorial_keys_12.ptr(),
	str_tutorial_keys_13.ptr(),
	str_tutorial_keys_14.ptr(),
	str_tutorial_keys_15.ptr(),
	str_tutorial_keys_16.ptr(),
	str_tutorial_keys_17.ptr(),
	str_tutorial_keys_18.ptr(),
	str_tutorial_keys_19.ptr(),
	str_tutorial_keys_20.ptr(),
	str_tutorial_keys_21.ptr()
});

} // namespace
} // namespace civ3::image_strings

namespace civ3::tutorial {

namespace {

constexpr uint32_t none = 0xffffffff;

// The popup's flag that the lessons set as they show.
constexpr uint32_t lesson_flag = 0x4000;

// The worker jobs the lessons ask a player can do on the unit's tile.
constexpr uint32_t job_mine = 0, job_irrigate = 1, job_road = 3;

// A lesson's key (tutorial_keys).
const char* key(int32_t lesson) {
	return image_strings::tutorial_keys()[lesson];
}

// The tutorial's text file resolved in the scenario's folders.
char* script(civ3::GameState& rules_state) {
	return rules_state.scenario.resolve(rules_state, rules_state.tutorial_file, true);
}

// A lesson as the lessons inline it where the tutorial runs: its text set
// by the popup's text slot (0x170), the lesson's flag (where `flag`) and
// the popup shown.
void show(civ3::GameState& rules_state, Tutorial* self, int32_t lesson, bool flag) {
	if (!self->on) return;
	civ3::game::Popup popup(civ3::game::PopupKind::tutorial_lesson);
	char* const path = script(rules_state);
	const char* const lesson_key = key(lesson);
	popup.text(path, lesson_key, -1, nullptr, 0);
	if (flag) popup.add_flags(lesson_flag);
	popup.show();
}

// A unit's tile's index on the map, as the original inlines it.
uint32_t index_of(civ3::GameState& rules_state, Unit* u) {
	return (static_cast<uint32_t>(rules_state.scenario.map.width >> 1) * static_cast<uint32_t>(u->y) + ((static_cast<uint32_t>(u->x) & 0xffff) >> 1)) & 0xffff;
}

// The unit's tile.
Tile* tile_of(civ3::GameState& rules_state, Unit* u) { return rules_state.scenario.map.tile(rules_state, static_cast<int32_t>(index_of(rules_state, u))); }

// The city nearest the unit of its owner on its landmass (find_nearest_city),
// or 0. The original pushes only the first four of its seven arguments: the
// last three are the landmass's, which the tile's slot 0xb8 leaves pushed.
// Here all seven are passed, which puts the same values in the same slots.
City* nearest_city(civ3::GameState& rules_state, Unit* u) {
	Tile* tile = tile_of(rules_state, u);
	const int16_t landmass = tile->get_landmass();
	return civ3::map::nearest_city(rules_state, u->x, u->y, u->owner, int32_t{landmass}, static_cast<int32_t>(none), static_cast<int32_t>(none), nullptr);
}

// Whether the unit's owner can do the job on its tile.
bool can_do(civ3::GameState& rules_state, Unit* u, uint32_t job) {
	return static_cast<uint8_t>(civ3::player(rules_state, u->owner)->can_do_worker_job(rules_state, static_cast<int32_t>(job), u->x, u->y, false)) != 0;
}

// A text parameter set (text_param_string) to `text`.
void param(uint32_t index, char* text) {
	civ3::engine::text_param_string(index, text, static_cast<int32_t>(none), static_cast<int32_t>(none));
}

// Of the tutorial's texts, the one of a lake within the unit's reach or not
// (its 2788 and 2784).
char* lake_text(civ3::GameState& rules_state, Tutorial* self, Unit* u) {
	const bool lake = static_cast<uint8_t>(static_cast<bool>(rules_state.scenario.map.lake_within(u->x, u->y, 9))) != 0;
	return self->texts[lake ? 1 : 0];
}

// The GOOD record of a resource.

// The first resource of the unit's eight neighbours and its tile, in
// neighbour order, that is a luxury or not (by `luxury`), tradable and of a
// tech its owner knows; the neighbours' offsets written to the unit's
// argument slot (its x) and below the original's frame, as their addresses
// are passed on.
int32_t resource_near(civ3::GameState& rules_state, Unit* u, bool luxury) {
	int32_t dx_storage{};

	int32_t dy_storage{};
	int32_t& dx = dx_storage, &dy = dy_storage;
	Map* map = &rules_state.scenario.map;
	const auto wrap = [&](int32_t v, int32_t size, uint32_t flag) {
		if (!(map->wrap_flags & flag)) return v;
		return v < 0 ? size + v : v >= size ? v - size : v;
	};
	for (int32_t k = 0; k < 9; ++k) {
		civ3::map::neighbor_offset(k, &dx, &dy);
		const int32_t x = wrap(u->x + dx, map->width, Map::wraps_x);
		const int32_t y = wrap(u->y + dy, map->height, Map::wraps_y);
		if (x < 0 || x >= map->width || y < 0 || y >= map->height) continue;
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(y) + ((static_cast<uint32_t>(x) & 0xffff) >> 1)) & 0xffff;
		Tile* tile = rules_state.scenario.map.tile(rules_state, static_cast<int32_t>(index));
		const auto r = static_cast<int32_t>(tile->get_resource());
		if (r == -1) continue;
		if ((static_cast<uint8_t>(civ3::scenario::resource(rules_state, r)->is_luxury()) != 0) != luxury) continue;
		if (!civ3::scenario::resource(rules_state, r)->is_tradable()) continue;
		const int32_t tech = civ3::scenario::resource(rules_state, r)->required_tech;
		if (civ3::player(rules_state, u->owner)->has_tech(rules_state, tech))
			return r;
	}
	return -1;
}

} // namespace

} // namespace civ3::tutorial

// (0x005b0cf0) A lesson where the tutorial runs: its text by `lesson_key`,
// the popup's window moved to where the popup wants to be where `flags`'
// bit 0 says, the flags joined to the popup's, and the popup shown.
void civ3::Tutorial::show_lesson(civ3::GameState& rules_state, const char* lesson_key, uint32_t flags) {
	Tutorial* self = this;
	if (!self->on) return;
	civ3::game::Popup popup(civ3::game::PopupKind::tutorial_lesson);
	popup.text(tutorial::script(rules_state), lesson_key, -1, nullptr, 0);
	if (flags & 1) popup.place();
	popup.add_flags(flags);
	popup.show();
}

// (0x005b0da0) Where the tutorial runs, the lesson of the selected unit, any
// lesson's popup taken down first: a settler's first message, then its city
// site's; a worker's first move, then its jobs' (irrigation, mines, roads),
// a strategic resource near it with the unit type that needs it, a strategic
// luxury near it, and connecting cities once its owner has two; another
// unit's of the first military unit, if it can attack, then one city's.
void civ3::Tutorial::unit_lessons(civ3::GameState& rules_state) {
	Tutorial* self = this;
	if (!self->on) return;
	civ3::game::the_interface().take_down_lesson();
	Unit* u = civ3::game::the_interface().selected_unit();
	if (!u) return;
	civ3::game::Popup own_popup(civ3::game::PopupKind::tutorial_lesson);
	// The first lessons' own showing: their text by Popup::set_text_key (or
	// for the first military unit Popup::form_set_text, the same slot), the
	// lesson's flag and the popup shown.
	const auto first = [&](int32_t lesson) {
		if (self->on) {
			char* const path = tutorial::script(rules_state);
			own_popup.text(path, tutorial::key(lesson), static_cast<int32_t>(tutorial::none), nullptr, 0);
			own_popup.add_flags(tutorial::lesson_flag);
			own_popup.show();
		}
		self->given[lesson] += 1;
	};
	const int32_t type = u->type;
	if (type == 0) {
		if (!self->given[Tutorial::first_message]) return first(Tutorial::first_message);
		self->city_site_lesson(rules_state, u);
		return;
	}
	if (type != 1) {
		biq::UnitType* t = &rules_state.scenario.unit_types[type];
		if (t->attack && !self->given[Tutorial::first_military_unit])
			return first(Tutorial::first_military_unit);
		self->one_city_lesson(rules_state, u);
		return;
	}
	if (!self->given[Tutorial::first_move]) return first(Tutorial::first_move);
	if (self->irrigate_lesson(rules_state, u)) return;
	if (self->mine_lesson(rules_state, u)) return;
	if (self->road_lesson(rules_state, u)) return;
	if (!self->given[Tutorial::strategic_resource]) {
		const int32_t r = self->strategic_resource_near(rules_state, u);
		if (r != -1) {
			tutorial::param(0, civ3::scenario::resource(rules_state, r)->name.ptr());
			const int32_t needing = self->unit_type_needing(rules_state, r);
			if (needing != -1) {
				tutorial::param(1, rules_state.scenario.unit_types[needing].name.ptr());
				self->show_lesson(rules_state, tutorial::key(Tutorial::strategic_resource), tutorial::lesson_flag);
				self->given[Tutorial::strategic_resource] += 1;
				return;
			}
		}
	}
	if (self->luxury_lesson(rules_state, u)) return;
	if (self->given[Tutorial::connect_cities]) return;
	if (civ3::player(rules_state, u->owner)->city_count < 2) return;
	self->show_lesson(rules_state, tutorial::key(Tutorial::connect_cities), tutorial::lesson_flag);
	self->given[Tutorial::connect_cities] += 1;
}

// (0x005b1050) Of a settler, while fewer than two of the good city site's
// lessons were given: the one its tile's site value (game_city_site_value)
// calls for (city_site_kind), the fresh water's with whether a lake is near;
// whether one was. The kind writes its other answer over the unit's
// argument slot, as the original passes it.
bool civ3::Tutorial::city_site_lesson(civ3::GameState& rules_state, Unit* u) {
	Tutorial* self = this;
	int32_t other{};

	int32_t site_storage[11]{};
	const auto site = site_storage;
	for (uint32_t k = 0; k < 11; ++k) site[k] = 0;
	int32_t given = 0;
	for (int32_t k = Tutorial::good_city_site; k < Tutorial::good_city_site + 5; ++k) given += self->given[k];
	if (given >= 2) return false;
	rules_state.game.city_site_value(rules_state, u->x, u->y, u->owner, false, static_cast<int32_t*>(site));
	const int32_t lesson = self->city_site_kind(static_cast<int32_t*>(site), &other);
	if (lesson >= 22) return false;
	if (lesson == Tutorial::good_city_site + 3) tutorial::param(0, tutorial::lake_text(rules_state, self, u));
	tutorial::show(rules_state, self, lesson, true);
	return true;
}

// (0x005b1170) Of a worker whose owner can irrigate its tile, the first
// time: with the nearest city's name and whether a lake is near. The unit's
// x is written over its argument slot, as the original keeps it there.
bool civ3::Tutorial::irrigate_lesson(civ3::GameState& rules_state, Unit* u) {
	Tutorial* self = this;
	[[maybe_unused]] int32_t result_storage{};
	if (self->given[Tutorial::irrigate]) return false;
	if (!tutorial::can_do(rules_state, u, tutorial::job_irrigate)) return false;
	result_storage = u->x;
	City* city = tutorial::nearest_city(rules_state, u);
	if (!city) return false;
	tutorial::param(0, city->name.ptr());
	tutorial::param(1, tutorial::lake_text(rules_state, self, u));
	tutorial::show(rules_state, self, Tutorial::irrigate, true);
	self->given[Tutorial::irrigate] += 1;
	return true;
}

// (0x005b12d0) Of a worker whose owner can mine its tile of mountains or
// hills, the first time: with the terrain's text (its 2790 and 278c) and
// the nearest city's name.
bool civ3::Tutorial::mine_lesson(civ3::GameState& rules_state, Unit* u) {
	Tutorial* self = this;
	if (self->given[Tutorial::mine]) return false;
	if (!tutorial::can_do(rules_state, u, tutorial::job_mine)) return false;
	const auto terrain = [&] { return static_cast<int32_t>(tutorial::tile_of(rules_state, u)->terrain_type()); };
	char* text;
	if (terrain() == Tile::mountains) text = self->texts[3];
	else if (terrain() == Tile::hills) text = self->texts[2];
	else return false;
	tutorial::param(0, text);
	City* city = tutorial::nearest_city(rules_state, u);
	if (!city) return false;
	tutorial::param(1, city->name.ptr());
	tutorial::show(rules_state, self, Tutorial::mine, true);
	self->given[Tutorial::mine] += 1;
	return true;
}

// (0x005b1480) Of a worker off a city whose owner can build a road on its
// tile, the first time: with the nearest city's name.
bool civ3::Tutorial::road_lesson(civ3::GameState& rules_state, Unit* u) {
	Tutorial* self = this;
	if (civ3::map::city_at(rules_state, u->x, u->y)) return false;
	if (self->given[Tutorial::road]) return false;
	if (!tutorial::can_do(rules_state, u, tutorial::job_road)) return false;
	if (tutorial::tile_of(rules_state, u)->has_city()) return false;
	City* city = tutorial::nearest_city(rules_state, u);
	if (!city) return false;
	tutorial::param(0, city->name.ptr());
	tutorial::show(rules_state, self, Tutorial::road, true);
	self->given[Tutorial::road] += 1;
	return true;
}

// (0x005b15f0) Of a worker near a strategic luxury (luxury_near), the first
// time: with its name and the nearest city's.
bool civ3::Tutorial::luxury_lesson(civ3::GameState& rules_state, Unit* u) {
	Tutorial* self = this;
	if (self->given[Tutorial::strategic_luxury]) return false;
	const int32_t r = self->luxury_near(rules_state, u);
	if (r == -1) return false;
	tutorial::param(0, civ3::scenario::resource(rules_state, r)->name.ptr());
	City* city = tutorial::nearest_city(rules_state, u);
	if (!city) return false;
	tutorial::param(1, city->name.ptr());
	tutorial::show(rules_state, self, Tutorial::strategic_luxury, true);
	self->given[Tutorial::strategic_luxury] += 1;
	return true;
}

// (0x005b1710) Of a unit whose owner has one city, of more than three
// citizens, the first time: with the city's name; the only lesson that
// leaves the popup's flags.
bool civ3::Tutorial::one_city_lesson(civ3::GameState& rules_state, Unit* u) {
	Tutorial* self = this;
	if (self->given[Tutorial::one_city]) return false;
	if (civ3::player(rules_state, u->owner)->city_count != 1) return false;
	City* city = tutorial::nearest_city(rules_state, u);
	if (!city) return false;
	IdList* citizens = &city->citizens;
	if (citizens->last - citizens->free_count + 1 <= 3) return false;
	tutorial::param(0, city->name.ptr());
	tutorial::show(rules_state, self, Tutorial::one_city, false);
	self->given[Tutorial::one_city] += 1;
	return true;
}

// (0x005b1d10) The first unit type that needs `resource` among its three,
// or -1; its tutorial is unread.
int32_t civ3::Tutorial::unit_type_needing(civ3::GameState& rules_state, int32_t resource) {
	Scenario* scenario = &rules_state.scenario;
	const int32_t count = scenario->unit_type_count;
	for (int32_t t = 0; t < count; ++t) {
		biq::UnitType* type = &scenario->unit_types[t];
		for (uint32_t k = 0; k < 3; ++k)
			if (type->required_resources[k] == resource) return t;
	}
	return -1;
}

// (0x005b1d60) Of a site's value's counts (game_city_site_value's record),
// the lesson of the good city site that the largest of its first five calls
// for, or 22 for none: none where they make fewer than 3; where its next
// three make less than its last two and more than one lesson was given,
// none, and its fresh water's for `other`; else `other` the largest of its next
// three, and the lesson by the largest of the five (or the next three's
// first above 3): the resources', the food's, the commerce's, the fresh
// water's, the coast's, or for a first count of the three the resources'
// where it is set.
int32_t civ3::Tutorial::city_site_kind(int32_t* site, int32_t* other) {
	Tutorial* self = this;
	const auto values = site;
	const auto at = [&](uint32_t k) -> decltype(auto) { return values[static_cast<int32_t>(k)]; };
	int32_t best = 0, sum = at(0);
	for (uint32_t k = 1; k < 5; ++k) {
		if (at(static_cast<uint32_t>(best)) < at(k)) best = static_cast<int32_t>(k);
		sum += at(k);
	}
	constexpr int32_t no_lesson = 22;
	if (sum == 0 || sum < 3) return no_lesson;
	if (at(5) > 3) best = 5;
	if (at(8) + at(7) + at(6) < at(10) + at(9)) {
		int32_t given = 0;
		for (uint32_t k = 0; k < 22; ++k) given += self->given[k];
		if (given > 1) {
			(*other) = 4;
			return no_lesson;
		}
	}
	int32_t most = 0;
	for (uint32_t k = 0; k < 3; ++k)
		if (at(5 + static_cast<uint32_t>(most)) < at(5 + k)) most = static_cast<int32_t>(k);
	(*other) = most;
	switch (best) {
	case 0: return 2;
	case 2: return 3;
	case 3: return 4;
	case 4: return 5;
	case 1:
	case 5: return at(5) ? 1 : no_lesson;
	default: return no_lesson;
	}
}

// (0x005b1e90, 0x005b1fd0) A strategic resource or luxury near the unit.
int32_t civ3::Tutorial::strategic_resource_near(civ3::GameState& rules_state, Unit* u) {
	return tutorial::resource_near(rules_state, u, false);
}

int32_t civ3::Tutorial::luxury_near(civ3::GameState& rules_state, Unit* u) {
	return tutorial::resource_near(rules_state, u, true);
}

