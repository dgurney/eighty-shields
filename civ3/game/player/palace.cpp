// The players' palaces (civ3/include/civ3/game/palace.h): a palace's stage,
// and the levels a player's achievements earn it at its turn.

#include "civ3/game/scenario.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/sprites.h"
#include "civ3/game/interface.h"
#include "civ3/game/palace.h"

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/player.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::Player;
namespace biq = civ3::biq;

// The most levels a palace has, built and to build.
constexpr int32_t most_levels = 32;
// The achievements (Palace::achievements), a bit each, as this checks them.
enum Achievement : uint32_t {
	rich = 0x10,                     // a GNP above 500
	capital_luxuries = 0x20,         // every luxury imported, with a capital
	capital_has_luxuries = 0x40,     // every luxury in its capital
	resource_cornered = 0x80,        // all of a tradable resource's on the map (palace_earn_upgrade)
	capital_strategics = 0x100,      // every strategic resource imported
	capital_has_strategics = 0x200,  // every strategic resource in its capital
	capital_size_10 = 0x400,
	capital_size_20 = 0x800,
	capital_size_30 = 0x1000,
	capital_wonders = 0x2000,        // five wonders in its capital
	capital_celebrating = 0x4000,    // its capital celebrating (City::celebrating)
	city_size_10 = 0x8000,
	city_size_20 = 0x10000,
	city_size_30 = 0x20000,
	city_wonders = 0x40000,          // five wonders in another city
	many_wonders = 0x80000,          // more than ten great wonders
	all_celebrating = 0x100000,      // more than five cities, all celebrating
	capital_level_4 = 0x200000,      // its capital of culture level 4 or more (City::culture_level)
	cities_level_2 = 0x400000,       // more than twenty cities of culture level 2 or more
	cities_level_3 = 0x800000,       // more than ten of level 3 or more
	cities_level_4 = 0x1000000,      // more than ten of level 4 or more
	culture_5000 = 0x2000000,
	culture_10000 = 0x4000000,       // (also, with two cities, at the difficulty 2)
	world_discovered = 0x20000000,   // every tile of the map discovered
	allied = 0x40000000,             // an alliance with a player in the game (palace_earn_upgrade)
	at_peace = 0x80000000,           // a treaty of bit 0 or 2 with one (palace_earn_upgrade)
};

civ3::biq::Resource* good_at(civ3::GameState& rules_state, int32_t g) {
	return &rules_state.scenario.resources[g];
}

} // namespace

int32_t civ3::Palace::stage() {
	Palace* self = this;
	const uint32_t built = self->built;
	// Places 1 to 16; the original tests them one by one from 16 down.
	constexpr uint32_t all = 0x1fffe;
	if ((built & all) == all) return 3;
	constexpr uint32_t some = 1u << 3 | 1u << 4 | 1u << 7 | 1u << 8 | 1u << 11 | 1u << 14;
	if (built & some) return 2;
	// The original adds them as the machine's integers wrap.
	const int32_t earned = static_cast<int32_t>(static_cast<uint32_t>(self->levels_to_build) +
	                                            static_cast<uint32_t>(self->levels_built));
	return earned > 0 ? 1 : 0;
}

// A level earned for achievement `a` (a bit), once, and while the levels
// built and to build are fewer than 32.
void civ3::Palace::earn_upgrade(uint32_t a) {
	Palace* self = this;
	if (self->achievements & a) return;
	if (self->levels_built + self->levels_to_build >= most_levels) return;
	self->levels_to_build = self->levels_to_build + 1;
	self->achievements = self->achievements | a;
}

// The levels a player's achievements earn its palace at its turn, each
// once and up to 32 levels in all, as palace_earn_upgrade earns them (the
// original inlines it but for the last three). Its cities' are counted
// over the city list: its capital's luxuries and strategic resources
// (imported, and in the capital), sizes, level and status, and the others'
// sizes and status, their levels and their wonders. The original keeps the
// count of a resource's holders in the player's argument slot.
void civ3::Palace::add_levels(civ3::GameState& rules_state, int32_t player) {
	Palace* self = this;
	int32_t slot = player;
	Player* p = civ3::player(rules_state, player);
	const auto earn = [&](uint32_t a) { self->earn_upgrade(a); };
	const auto earn_call = [&](uint32_t a) { self->earn_upgrade(a); };

	if (p->gnp(rules_state) > 500) earn(rich);
	const int32_t culture = p->culture.total;
	if (culture >= 5000) earn(culture_5000);
	if (culture >= 10000) earn(culture_10000);

	int32_t cities = 0, great = 0, level_2 = 0, level_3 = 0, level_4 = 0;
	bool all_celebrate = true;
	IdList* list = &rules_state.city_list;
	for (int32_t id = 0; id <= list->last; ++id) {
		City* city(static_cast<City*>(list->object(id)));
		if (!city || int32_t{city->owner} != player) continue;
		++cities;
		const int32_t size = city->population.size, level = city->culture_level;
		const auto capital_of = [&] { return city->id == civ3::player(rules_state, city->owner)->capital; };
		const bool celebrating = (city->status & City::celebrating) != 0;
		if (capital_of()) {
			bool luxuries = true, has_luxuries = true, strategics = true, has_strategics = true;
			for (int32_t g = 0; g < rules_state.scenario.resource_count; ++g) {
				const bool luxury = static_cast<uint8_t>(good_at(rules_state, g)->is_luxury()) != 0;
				if (!luxury && !static_cast<uint8_t>(good_at(rules_state, g)->is_strategic())) continue;
				if (!p->imports_resource(rules_state, g)) (luxury ? luxuries : strategics) = false;
				if (!(city->resources & civ3::bit(g))) (luxury ? has_luxuries : has_strategics) = false;
			}
			if (luxuries) earn(capital_luxuries);
			if (has_luxuries) earn(capital_has_luxuries);
			if (strategics) earn(capital_strategics);
			if (has_strategics) earn(capital_has_strategics);
			if (size >= 10) earn(capital_size_10);
			if (size >= 20) earn(capital_size_20);
			if (size >= 30) earn(capital_size_30);
			if (level >= 4) earn(capital_level_4);
			if (celebrating) earn(capital_celebrating);
		} else {
			if (size >= 10) earn(city_size_10);
			if (size >= 20) earn(city_size_20);
			if (size >= 30) earn(city_size_30);
		}
		if (!celebrating) all_celebrate = false;
		if (level >= 2) ++level_2;
		if (level >= 3) ++level_3;
		if (level >= 4) ++level_4;
		int32_t wonders = 0;
		for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
			if (!city->has_improvement(rules_state, b, true)) continue;
			const uint32_t kind = rules_state.scenario.buildings[b].characteristics;
			if ((kind & biq::Building::wonder) == biq::Building::wonder) ++wonders, ++great;
			else if ((kind & biq::Building::small_wonder) == biq::Building::small_wonder) ++wonders;
		}
		if (wonders >= 5) earn(capital_of() ? capital_wonders : city_wonders);
	}
	if (cities >= 2 && p->difficulty == 2) earn(culture_10000);
	if (great > 10) earn(many_wonders);
	if (all_celebrate && cities > 5) earn(all_celebrating);
	if (level_2 > 20) earn(cities_level_2);
	if (level_3 > 10) earn(cities_level_3);
	if (level_4 > 10) earn(cities_level_4);
	if (p->tiles_discovered ==
	    int32_t{rules_state.scenario.map.tile_count})
		earn(world_discovered);

	for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
		const int32_t id = civ3::player(rules_state, q)->id;
		if (!(rules_state.game.player_bits & civ3::bit(id)) || q == player || id == 0) continue;
		const uint32_t treaty = p->treaties[q];
		if ((treaty & 4) || (treaty & 1)) earn_call(at_peace);
		if (p->alliances[q]) earn_call(allied);
	}

	for (int32_t g = 0; g < rules_state.scenario.resource_count; ++g) {
		if (!good_at(rules_state, g)->is_tradable()) continue;
		slot = 0;
		if (p->count_resource_spare(rules_state, g) != 0) continue;
		if (p->imports_resource(rules_state, g)) slot = 1;
		slot = static_cast<int32_t>(static_cast<uint32_t>(slot) + p->spare_resources[g]);
		if (p->count_resource_offers(rules_state, g) != 0) {
			for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
				if (!civ3::game::player_in_game(rules_state, civ3::player(rules_state, q)->id)) continue;
				if (p->unknown_1614[static_cast<int32_t>(static_cast<uint32_t>(g * 32 + q) * 3)]) slot = slot + 1;
			}
		}
		const int32_t held = slot;
		if (held != 0 && held == rules_state.scenario.map.resource_count(g)) earn_call(resource_cornered);
	}
}

void civ3::Palace::upgrade() {
	Palace* self = this;
	self->levels_offered = static_cast<int32_t>(static_cast<uint32_t>(self->levels_to_build) +
	                                             static_cast<uint32_t>(self->levels_built));
}

bool civ3::Palace::can_upgrade() {
	Palace* self = this;
	// The original adds them as the machine's integers wrap.
	const int32_t earned = static_cast<int32_t>(static_cast<uint32_t>(self->levels_to_build) +
	                                            static_cast<uint32_t>(self->levels_built));
	if (self->levels_offered >= earned) return false;
	// The view's places, the most parts of a style its last load read, but
	// at least 17: they are 0 until it first loads (PalaceView::init,
	// 0x0057b524), and the game's Text\PalaceView.txt has 17 of each style.
	constexpr int32_t least_places = 0x11;
	int32_t places = civ3::game::the_interface().palace_view_parts();
	if (places <= least_places) places = least_places;
	return self->levels_offered < places;
}

void civ3::Palace::reset() {
	Palace* self = this;
	self->achievements = 0;
	for (uint32_t k = 0; k < Palace::count; ++k) self->parts[k] = -1;
	self->levels_built = 0;
	self->levels_to_build = 0;
	self->built = 0;
}

