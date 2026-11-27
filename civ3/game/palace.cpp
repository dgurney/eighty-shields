// The players' palaces (civ3/include/civ3/game/palace.h): a palace's stage,
// and the levels a player's achievements earn it at its turn.

#include "civ3/game/scenario.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/game/palace.h"

#include "civ3/game/biq/building.h"
#include "civ3/game/biq/resource.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/map_slots.h"
#include "civ3/game/player.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/override.h"


namespace {

using civ3::City;
using civ3::Player;
using rc::Cpu;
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

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t bit(int32_t id) { return 1u << (u32(id) & 31); }
bool in_game(const Cpu& c, int32_t q) {
	return (civ3::the_game(c).player_bits() & bit(civ3::player(c, q).id())) != 0;
}
civ3::biq::Resource good_at(const Cpu& c, int32_t g) {
	return civ3::the_scenario(c).resources()[u32(g)];
}

} // namespace

namespace civ3::palaces {

int32_t stage(rc::Cpu&, Palace self) {
	const uint32_t built = self.built();
	// Places 1 to 16; the original tests them one by one from 16 down.
	constexpr uint32_t all = 0x1fffe;
	if ((built & all) == all) return 3;
	constexpr uint32_t some = 1u << 3 | 1u << 4 | 1u << 7 | 1u << 8 | 1u << 11 | 1u << 14;
	if (built & some) return 2;
	// The original adds them as the machine's integers wrap.
	const int32_t earned = static_cast<int32_t>(static_cast<uint32_t>(self.levels_to_build().get()) +
	                                            static_cast<uint32_t>(self.levels_built().get()));
	return earned > 0 ? 1 : 0;
}

// A level earned for achievement `a` (a bit), once, and while the levels
// built and to build are fewer than 32.
void earn_upgrade(Cpu&, Palace self, uint32_t a) {
	if (self.achievements() & a) return;
	if (self.levels_built() + self.levels_to_build() >= most_levels) return;
	self.levels_to_build() = self.levels_to_build() + 1;
	self.achievements() = self.achievements() | a;
}

// The levels a player's achievements earn its palace at its turn, each
// once and up to 32 levels in all, as palace_earn_upgrade earns them (the
// original inlines it but for the last three). Its cities' are counted
// over the city list: its capital's luxuries and strategic resources
// (imported, and in the capital), sizes, level and status, and the others'
// sizes and status, their levels and their wonders. The original keeps the
// count of a resource's holders in the player's argument slot.
void add_levels(Cpu& c, Palace self, int32_t player) {
	int32_t player_slot_storage = player;
	constexpr uint32_t depth = 0x40;
	Local<int32_t> slot = civ3::local_view<int32_t>(player_slot_storage);
	const Player p = civ3::player(c, player);
	const auto earn = [&](uint32_t a) { earn_upgrade(c, self, a); };
	const auto earn_call = [&](uint32_t a) { direct_at<earn_upgrade>(c, depth, self, a); };

	if (direct_at<players::gnp>(c, depth, p) > 500) earn(rich);
	const int32_t culture = p.culture().total();
	if (culture >= 5000) earn(culture_5000);
	if (culture >= 10000) earn(culture_10000);

	int32_t cities = 0, great = 0, level_2 = 0, level_3 = 0, level_4 = 0;
	bool all_celebrate = true;
	const IdList list = the_city_list(c);
	for (int32_t id = 0; id <= list.last(); ++id) {
		const City city(c, list.object(id).as<City>());
		if (!city || int32_t{city.owner()} != player) continue;
		++cities;
		const int32_t size = city.population().size(), level = city.culture_level();
		const auto capital_of = [&] { return city.id() == civ3::player(c, city.owner()).capital(); };
		const bool celebrating = (city.status() & City::celebrating) != 0;
		if (capital_of()) {
			bool luxuries = true, has_luxuries = true, strategics = true, has_strategics = true;
			for (int32_t g = 0; g < civ3::the_scenario(c).resource_count(); ++g) {
				const bool luxury = static_cast<uint8_t>(civ3::direct_at<civ3::biq::resource::is_luxury>(c, depth,
					good_at(c, g))) != 0;
				if (!luxury && !static_cast<uint8_t>(civ3::direct_at<civ3::biq::resource::is_strategic>(c, depth,
					good_at(c, g)))) continue;
				if (!direct_at<players::imports_resource>(c, depth, p, g)) (luxury ? luxuries : strategics) = false;
				if (!(city.resources() & bit(g))) (luxury ? has_luxuries : has_strategics) = false;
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
		for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
			if (!direct_at<cities::has_improvement>(c, depth, city, b, true)) continue;
			const uint32_t kind = civ3::the_scenario(c).buildings()[u32(b)].characteristics();
			if ((kind & biq::Building::wonder) == biq::Building::wonder) ++wonders, ++great;
			else if ((kind & biq::Building::small_wonder) == biq::Building::small_wonder) ++wonders;
		}
		if (wonders >= 5) earn(capital_of() ? capital_wonders : city_wonders);
	}
	if (cities >= 2 && p.difficulty() == 2) earn(culture_10000);
	if (great > 10) earn(many_wonders);
	if (all_celebrate && cities > 5) earn(all_celebrating);
	if (level_2 > 20) earn(cities_level_2);
	if (level_3 > 10) earn(cities_level_3);
	if (level_4 > 10) earn(cities_level_4);
	if (p.tiles_discovered() ==
	    int32_t{the_map(c).tile_count()})
		earn(world_discovered);

	for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
		const int32_t id = civ3::player(c, q).id();
		if (!(the_game(c).player_bits() & bit(id)) || q == player || id == 0) continue;
		const uint32_t treaty = p.treaties()[q].get();
		if ((treaty & 4) || (treaty & 1)) earn_call(at_peace);
		if (p.alliances()[q]) earn_call(allied);
	}

	for (int32_t g = 0; g < civ3::the_scenario(c).resource_count(); ++g) {
		if (!civ3::direct_at<civ3::biq::resource::is_tradable>(c, depth,
			good_at(c, g))) continue;
		slot = 0;
		if (direct_at<players::count_resource_spare>(c, depth, p, g) != 0) continue;
		if (direct_at<players::imports_resource>(c, depth, p, g)) slot = 1;
		slot = static_cast<int32_t>(u32(slot) + p.spare_resources()[g].get());
		if (direct_at<players::count_resource_offers>(c, depth, p, g) != 0) {
			for (int32_t q = 0; q < int32_t{Player::count}; ++q) {
				if (!in_game(c, q)) continue;
				if (p.unknown_1614()[u32(g * 32 + q) * 3]) slot = slot + 1;
			}
		}
		const int32_t held = slot;
		if (held != 0 && held == direct_at<map::resource_count>(c, depth, the_map(c), g)) earn_call(resource_cornered);
	}
}

// The palace's view drawn with the parts its palace may build next, where it
// has levels to build: its surface cleared (to colour 0xff), then each part
// of the style shown that is not built at its place and whose places to be
// built first all are, at its place on the picture, which is centred on the
// screen. The style and the palace are read anew for each part, and the
// style's arrays by it whatever it is, as the original's.
void draw_choices(rc::Cpu& c, PalaceView self) {
	constexpr uint32_t depth = 0x1c;
	const int32_t sw = civ3::the_scenario(c).screen_width(), sh = civ3::the_scenario(c).screen_height();
	const int32_t ox = (sw - self.picture().width()) / 2, oy = (sh - self.picture().height()) / 2;
	if (!Palace(c, self.palace()).levels_to_build()) return;
	const Surface surface = self.surface();
	direct_at<engine::surface_fill>(c, depth, surface, 0, 0, u32(sw), u32(sh), 0xff);
	for (int32_t i = 0; i < self.part_counts()[self.style().get()]; ++i) {
		const int32_t count = self.part_counts()[self.style().get()];
		const uint32_t built = Palace(c, self.palace()).built();
		if (built & (1u << (static_cast<uint32_t>(i) & 31)) || i < 0 || i > count) continue;
		const uint32_t needs = Bytes(c, self.part_needs()[self.style().get()].get()).at<uint32_t>(4 * u32(i)).get();
		if ((needs & built) != needs) continue;
		const Bytes place = Bytes(c, self.places().get()) + 8 * u32(i);
		const Sprite sprite(c, self.style_sprites()[self.style().get()].get().plus(u32(i)));
		direct_at<engine::sprite_draw_keyed>(c, depth, sprite, surface,
			u32(place.at<int32_t>(0).get() + ox), u32(place.at<int32_t>(4).get() + oy), u32(i), Palette(c, 0));
	}
}

} // namespace civ3::palaces

CIV3_ADAPTER(palace_stage, civ3::palaces::stage);
CIV3_ADAPTER(palace_earn_upgrade, civ3::palaces::earn_upgrade);
CIV3_ADAPTER(palace_add_levels, civ3::palaces::add_levels);
CIV3_ADAPTER(palace_view_draw_choices, civ3::palaces::draw_choices);
