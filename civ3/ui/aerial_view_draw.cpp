// The City View's drawing (civ3/include/civ3/ui/aerial_view.h): its terrain,
// its roads and its lots, and the buildings' art by building.

#include "civ3/guest/bytes.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/guest/override.h"
#include "civ3/guest/platform.h"

namespace {
namespace source_literals {

CIV3_STRING(str_building_failed_to_draw, "building failed to draw\n");

} // namespace source_literals
} // namespace

#include "platform/process.h"
#include <bit>
#include <cmath>
#include <initializer_list>
#include <iterator>
#include <span>

#include "civ3/crt/runtime.h"
#include "civ3/crt/strings.h"
#include "civ3/game/random.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/aerial_view_parts.h"
#include "civ3/ui/city_form.h"


namespace civ3::ui {

CIV3_GLOBAL_INIT(art_keys, aerial_view_art_keys, char[0x52c],
	"BLDG_Empty\0\0"
	"BLDG_Commercial_Dock\0\0\0\0"
	"BLDG_Stock_Exchange\0"
	"BLDG_Civil_Defense\0\0"
	"BLDG_Internet\0\0\0"
	"BLDG_Battlefield_Medicine\0\0\0"
	"BLDG_Intelligence_Center\0\0\0\0"
	"BLDG_SDI\0\0\0\0"
	"BLDG_Apollo_Project\0"
	"BLDG_Wall_Street\0\0\0\0"
	"BLDG_Pentagon\0\0\0"
	"BLDG_Military_Academy\0\0\0"
	"BLDG_Forbidden_Palace\0\0\0"
	"BLDG_Great_Ironworks\0\0\0\0"
	"BLDG_Epic\0\0\0"
	"BLDG_SETI_Program\0\0\0"
	"BLDG_Longevity\0\0"
	"BLDG_Cure_for_Cancer\0\0\0\0"
	"BLDG_Manhattan_Project\0\0"
	"BLDG_United_Nations\0"
	"BLDG_Theory_of_Evolution\0\0\0\0"
	"BLDG_Hoover_Dam\0"
	"BLDG_Universal_Suffrage\0"
	"BLDG_Trading_Company\0\0\0\0"
	"BLDG_Great_University\0\0\0"
	"BLDG_Grand_Cathedral\0\0\0\0"
	"BLDG_Inventor's_Workshop\0\0\0\0"
	"BLDG_Great_Playhouse\0\0\0\0"
	"BLDG_Solar_System\0\0\0"
	"BLDG_Circumnavigation\0\0\0"
	"BLDG_Cistine_Chapel\0"
	"BLDG_Art_of_War\0"
	"BLDG_Great_Wall\0"
	"BLDG_Oracle\0"
	"BLDG_Great_Library\0\0"
	"BLDG_Lighthouse\0"
	"BLDG_Colossus\0\0\0"
	"BLDG_Hanging_Gardens\0\0\0\0"
	"BLDG_Pyramids\0\0\0"
	"BLDG_Police_Station\0"
	"BLDG_Airport\0\0\0\0"
	"BLDG_Offshore_Platform\0\0"
	"BLDG_Harbor\0"
	"BLDG_Solar_Plant\0\0\0\0"
	"BLDG_Coastal_Fortress\0\0\0"
	"BLDG_SAM_Missile_Battery\0\0\0\0"
	"BLDG_Mass_Transit_System\0\0\0\0"
	"BLDG_Research_Lab\0\0\0"
	"BLDG_Hospital\0\0\0"
	"BLDG_Nuclear_Plant\0\0"
	"BLDG_Hydro_Plant\0\0\0\0"
	"BLDG_Coal_Plant\0"
	"BLDG_Recycling_Center\0\0\0"
	"BLDG_Manufacturing_Plant\0\0\0\0"
	"BLDG_Factory\0\0\0\0"
	"BLDG_Colosseum\0\0"
	"BLDG_University\0"
	"BLDG_Cathedral\0\0"
	"BLDG_Bank\0\0\0"
	"BLDG_Aqueduct\0\0\0"
	"BLDG_Walls\0\0"
	"BLDG_Courthouse\0"
	"BLDG_Library\0\0\0\0"
	"BLDG_Marketplace\0\0\0\0"
	"BLDG_Temple\0"
	"BLDG_Granary\0\0\0\0"
	"BLDG_Barracks\0\0\0"
	"BLDG_Palace");

using namespace aerial;

namespace {


// The drawing calls, each `depth` below the caller's esp, under the locals
// of its frame.
void draw(rc::Cpu& c, uint32_t depth, AerialView self, Sprite sprite, int32_t x, int32_t y) {
	civ3::direct_at<civ3::engine::sprite_draw>(c, depth, sprite, self.form().surface(), u32(x), u32(y), civ3::Palette::none(c));
}
void draw_direct(rc::Cpu& c, uint32_t depth, AerialView self, Sprite sprite, int32_t x, int32_t y) {
	civ3::direct_at<civ3::engine::sprite_draw_direct>(c, depth, sprite, self.form().surface(), u32(x), u32(y), civ3::Palette::none(c));
}
// A shadow, through the shade tables.
void draw_shadow(rc::Cpu& c, uint32_t depth, AerialView self, Sprite sprite, int32_t x, int32_t y) {
	civ3::direct_at<civ3::engine::sprite_draw_filtered>(c, depth, sprite, self.form().surface(), u32(x), u32(y), civ3::the_scenario(c).explosion_palette().get(), civ3::Palette::none(c));
}
// The building's index in the hit map's pixels.
void draw_hit(rc::Cpu& c, uint32_t depth, AerialView self, Sprite sprite, int32_t x, int32_t y, int32_t b) {
	civ3::direct_at<civ3::engine::sprite_draw_keyed>(c, depth, sprite, self.hit_map(), u32(x), u32(y), u32(b), civ3::Palette::none(c));
}

gaddr<const char> art_key(rc::Cpu& c, int32_t art) { return direct<aerial_view_art_key>(c, art); }

// The scenario's building `b` stands where it may: the city is by water,
// or it needs no river.
bool sited(const rc::Cpu& c, AerialView self, int32_t b) {
	return !(building(c, b).flags() & biq::Building::must_be_near_river) || self.water() != AerialView::inland;
}

// The city has the scenario's building `b` (cities::has_improvement, of
// one the scenario has and that may stand here).
bool has_sited(rc::Cpu& c, uint32_t depth, AerialView self, int32_t b) {
	return building_count(c) > b && sited(c, self, b) && direct_at<cities::has_improvement>(c, depth, *self.city(), b, true);
}

// A town (the first city level) whose walls are its palisade: one that
// defends itself against bombardment (city_bombard_defence).
bool palisaded(rc::Cpu& c, uint32_t depth, AerialView self) {
	const int32_t size = self.city()->population().size();
	const auto max_size = [&](uint32_t level) {
		return city_level_max_sizes(c)[u32(level)].get();
	};
	return size <= max_size(1) && size <= max_size(0) &&
	       s32(static_cast<uint32_t>(civ3::direct_at<civ3::cities::bombard_defence>(c, depth, civ3::City(c, self.city().get())))) > 0;
}

// The city's walls (building 7) standing and giving a bombard defence and
// a defence bonus.
bool walled(rc::Cpu& c, uint32_t depth, AerialView self) {
	constexpr int32_t walls = 7;
	if (!direct_at<cities::has_improvement>(c, depth, *self.city(), walls, true)) return false;
	const biq::Building rec = building(c, walls);
	return rec.bombard_defence() > 0 && rec.defence_bonus() > 0;
}

// The pieces of the walls (AerialView::pieces) by their place.
// AerialView::pieces, by the pictures the loaders put there: the walls'
// (Wall*SMLold) and the palisade's (Wall*SML) in their three parts, the
// trees by the walls (load_wonders), the shadows by the harbour, and the
// pieces with and without the coastal fortress and the harbour.
enum Piece : uint32_t {
	walls_left_shadow = 0,    // Wall0SMLold_Sh
	palisade_left_shadow = 1, // Wall0SML_Sh
	trees = 2,                // Wall5SML-?Tree
	trees_shadow = 3,         // Wall5SML-?Tree_Sh
	no_harbor_shadow = 4,     // Wall0_NOHarb_Sh
	harbor_shadow = 5,        // Wall<culture>0-Harb_Sh
	palisade_back = 6,        // 1-SML
	walls_back = 7,           // 1-SMLold
	fortress = 8,             // 2-Fort
	no_fortress = 9,          // 2-NOFort
	front_harbor = 10,        // 3-Harb
	front_no_harbor = 11,     // 3-NOHarb
	palisade_front = 12,      // 4-SML
	walls_front = 13,         // 4-SMLold
};
Sprite piece(AerialView self, Piece p) { return *self.pieces()[p]; }

constexpr int32_t art_harbor = 0x19, art_coastal_fortress = 0x17;

// The keys' offsets in the image's run of them (aerial_view_art_keys) by
// art, 0 to 0x4e, as the original's switch gives them; any other art's is
// BLDG_Empty's, the run's first.
constexpr uint16_t art_key_offsets[0x4f] = {
    0x520, 0x510, 0x500, 0x4f4, 0x4e0, 0x4d0, 0x4c0, 0x4b4, 0x4a4, 0x498, 0x488, 0x478, 0x468, 0x458, 0x43c, 0x424,
    0x414, 0x400, 0x3ec, 0x3dc, 0x3c8, 0x3ac, 0x390, 0x378, 0x364, 0x358, 0x340, 0x330, 0x31c, 0x000, 0x30c, 0x2f4,
    0x2e4, 0x2d4, 0x2c0, 0x2b4, 0x2a4, 0x294, 0x280, 0x268, 0x254, 0x23c, 0x220, 0x208, 0x1f0, 0x1d8, 0x1c0, 0x1b0,
    0x194, 0x180, 0x168, 0x150, 0x140, 0x12c, 0x120, 0x108, 0x0f0, 0x0d8, 0x0c8, 0x0b4, 0x0a0, 0x094, 0x078, 0x05c,
    0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x000, 0x04c, 0x038, 0x024, 0x00c, 0x520,
};

} // namespace

gaddr<const char> aerial_view_art_key(rc::Cpu& c, int32_t art) {
	const uint32_t k = u32(art);
	return gaddr<const char>(art_keys(c).ptr() + (k < std::size(art_key_offsets) ? art_key_offsets[k] : 0u));
}

int32_t aerial_view_building_of_key(rc::Cpu& c, gaddr<const char> key, int32_t art) {
	for (int32_t b = 0; b < building_count(c); ++b)
		if (crt::same_ignoring_case(c, key.as<char>(), building(c, b).civilopedia().ptr())) return b;
	return art + 0x4f;
}

int32_t aerial_view_building_of(rc::Cpu& c, AerialView self, int32_t art) {
	for (int32_t b = 0; b < AerialView::art_slots; ++b)
		if (self.art_of()[u32(b)] == art) return b;
	return direct<aerial_view_building_of_key>(c, direct<aerial_view_art_key>(c, art), art);
}

bool aerial_view_city_has(rc::Cpu& c, AerialView self, int32_t b) {
	if (b < 0) return false;
	// The second palace's art goes with the palace, the building of art 0.
	if (b == 0x4e) return direct<cities::has_improvement>(c, *self.city(), direct<aerial_view_building_of>(c, self, 0), true);
	return has_sited(c, 0, self, b);
}

int32_t aerial_view_art_of(rc::Cpu& c, AerialView, int32_t b) {
	if (b >= building_count(c)) return AerialView::no_art;
	const gaddr<char> key = building(c, b).civilopedia().ptr();
	if (crt::same_ignoring_case(c, art_key(c, b).as<char>(), key)) return b;
	for (int32_t art = -0xb; art <= 0x4e; ++art)
		if (crt::same_ignoring_case(c, art_key(c, art).as<char>(), key)) return art;
	return AerialView::no_art;
}

bool aerial_view_claim_art(rc::Cpu& c, AerialView self, int32_t b, int32_t art) {
	// (No locals of the original's frame: its calls go from its esp.)
	constexpr uint32_t depth = 0;
	if (self.art_taken()[u32(b)] && b != art && self.art_of()[u32(b)] != art) return false;
	if (b < 0) return false;
	// The second palace's art goes with the palace (the building that took
	// art 0).
	const bool has = b == 0x4e ? direct_at<cities::has_improvement>(c, depth, *self.city(), building_of(c, depth, self, 0), true)
	                           : has_sited(c, depth, self, b);
	if (!has) return false;
	self.art_of()[u32(b)] = art;
	self.art_taken()[u32(b)] = 1;
	return true;
}

bool aerial_view_has_art(rc::Cpu& c, AerialView self, int32_t art) { return has_art(c, 0, self, art); }

void aerial_view_draw_terrain(rc::Cpu& c, AerialView self, int32_t terrain, int32_t water) {
	// (No locals of the original's frame: its calls go from its esp.)
	constexpr uint32_t depth = 0;
	if (water < 1) return;
	const auto part = [&](uint32_t k) { return self.terrain_sprites()[u32(terrain)][k]; };
	enum : uint32_t { river_front, river_back, no_river, coast_right, coast_back, island_left, harbor };
	draw_direct(c, depth, self, part(river_front), 0xcf, 0x1c8);
	if (water == AerialView::by_river || water == AerialView::river_and_sea) {
		draw_direct(c, depth, self, part(river_back), 0x35f, 0x8d);
		if (water == AerialView::river_and_sea) draw_direct(c, depth, self, part(island_left), 0, 0x1f8);
		return;
	}
	if (water == AerialView::flood_plain || water == AerialView::flood_plain + AerialView::water_trade) {
		draw_direct(c, depth, self, part(river_back), 0x35f, 0x8d);
		draw_direct(c, depth, self, part(river_front), 0xcf, 0x1c8);
		if (self.river_mouth()) draw_direct(c, depth, self, part(coast_right), 0x25b, 0);
	} else {
		draw_direct(c, depth, self, part(coast_right), 0x25b, 0);
		if (!self.near_river()) draw_direct(c, depth, self, part(no_river), 0xcf, 0x23e);
	}
	if (water >= AerialView::coast && water < AerialView::flood_plain) draw_direct(c, depth, self, part(coast_back), 0, 0);
	if (water >= AerialView::wide_coast && water < AerialView::flood_plain)
		draw_direct(c, depth, self, part(island_left), 0, 0x1f8);
	// A city that trades over water, by the coast or the flood plain.
	if (water == 3 || water == 5 || water == 7 || water == 10) draw_direct(c, depth, self, part(harbor), 0x286, 0x1c9);
}

void aerial_view_draw_water(rc::Cpu& c, AerialView self) {
	// (No locals of the original's frame: its calls go from its esp.)
	constexpr uint32_t depth = 0;
	for (int32_t row = 0; row < AerialView::rows; ++row) {
		for (int32_t column = AerialView::columns - 1; column >= 0; --column) {
			const int32_t what = lot(c, self, row, column);
			uint32_t k;
			if (what == AerialView::road_end) k = 16;
			else if (what == AerialView::road_piece) k = 17;
			else if (what == AerialView::road_main) k = 15;
			else continue;
			draw(c, depth, self, *self.road_sprites()[k], corner_x(c, row, column), corner_y(c, row, column));
		}
	}
}

void aerial_view_draw_walls_behind(rc::Cpu& c, AerialView self) {
	// (No locals of the original's frame: its calls go from its esp.)
	constexpr uint32_t depth = 0;
	const bool town = palisaded(c, depth, self) && !(palisaded(c, depth, self) && self.layout() > 0);
	if (!town && !walled(c, depth, self)) return;
	draw_shadow(c, depth, self, *self.building_shadows()[7], 0x31f, 0x16d);
	draw_shadow(c, depth, self, piece(self, has_sited(c, depth, self, art_harbor) ? harbor_shadow : no_harbor_shadow),
	            0x2ba, 0x1bb);
	draw_shadow(c, depth, self, piece(self, town ? palisade_left_shadow : walls_left_shadow), 0x9a, 0x150);
	draw_direct(c, depth, self, piece(self, town ? palisade_back : walls_back), 0xc2, 0x13f);
}

void aerial_view_draw_walls_front(rc::Cpu& c, AerialView self) {
	// (No locals of the original's frame: its calls go from its esp.)
	constexpr uint32_t depth = 0;
	const bool town = palisaded(c, depth, self) && !(palisaded(c, depth, self) && self.layout() > 0);
	if (town) {
		if (!has_art(c, depth, self, art_coastal_fortress)) draw_direct(c, depth, self, piece(self, no_fortress), 0x31f, 0x16d);
		draw_direct(c, depth, self, piece(self, has_art(c, depth, self, art_harbor) ? front_harbor : front_no_harbor), 0x2ba, 0x1bb);
	} else {
		if (!walled(c, depth, self)) return;
		if (!has_sited(c, depth, self, art_coastal_fortress)) draw_direct(c, depth, self, piece(self, no_fortress), 0x31f, 0x16d);
		draw_direct(c, depth, self, piece(self, has_sited(c, depth, self, art_harbor) ? front_harbor : front_no_harbor), 0x2ba, 0x1bb);
	}
	draw_direct(c, depth, self, piece(self, town ? palisade_front : walls_front), 0xb0, 0x1d1);
	draw_shadow(c, depth, self, piece(self, trees_shadow), 0xbf, 0x1eb);
	draw_direct(c, depth, self, piece(self, trees), 0xbf, 0x1eb);
}

void aerial_view_draw_landmark(rc::Cpu& c, AerialView self, int32_t art) {
	// (No locals of the original's frame: its calls go from its esp.)
	constexpr uint32_t depth = 0;
	// The building that took the art; none draws nothing.
	int32_t b = 0;
	while (self.art_of()[u32(b)] != art)
		if (++b >= AerialView::art_slots) return;
	// Where the original game's landmark stands.
	int32_t x = 0, y = 0;
	switch (art) {
	case 0x08: y = 0x124; break;
	case 0x11: x = 0x25a, y = 0x233; break;
	case 0x12: x = 0x26d, y = 0xd1; break;
	case 0x18: x = 0x175, y = 0x82; break;
	case 0x19: x = 0x281, y = 0x1b1; break;
	case 0x1a: x = 0x389, y = 0x1c5; break;
	case 0x1b: y = 0xb7; break;
	case 0x1e: x = 0x6a, y = 0x24; break;
	case 0x1f: x = 0x1f5, y = 0x204; break;
	case 0x20: x = 0x255, y = 0x10d; break;
	case 0x21: x = 0x328, y = 0xcc; break;
	case 0x23: x = 0xbe, y = 0x247; break;
	case 0x28: x = 0xc0, y = 0xd7; break;
	case 0x2d: x = 0x2a1, y = 0x245; break;
	case 0x2f: x = 0x21f, y = 0x2b8; break;
	case 0x35: x = 0x24c, y = 0x46; break;
	case 0x3a: x = 0x14c, y = 0xd4; break;
	case 0x3c: x = 0x185, y = 0x64; break;
	case 0x3d: x = 0x269, y = 0x26; break;
	case 0x4d: x = 0x32f, y = 0x131; break;
	default: break;
	}
	const auto draw_it = [&] {
		draw_shadow(c, depth, self, *self.building_shadows()[u32(b)], x, y);
		draw_direct(c, depth, self, *self.building_sprites()[u32(b)], x, y);
		draw_hit(c, depth, self, *self.building_sprites()[u32(b)], x, y, b);
	};
	if (self.landmark_twice()[u32(b)] > 0) draw_it();
	if (city_has(c, depth, self, b)) draw_it();
}

void aerial_view_draw_roads(rc::Cpu& c, AerialView self) {
	// (No locals of the original's frame: its calls go from its esp.)
	constexpr uint32_t depth = 0;
	// A corner's road and its neighbours' (read by address: the bottom
	// row's below runs on past the grid, into the view's fields after it
	// and beyond it, as the original's does).
	const auto road = [&](int32_t i) -> int32_t {
		constexpr int32_t count = decltype(self.roads())::count;
		if (i < count) return self.roads()[u32(i)].get();
		// Below the last row the neighbour test compares the next
		// 18 words with one. Addresses of allocated objects and vtables
		// cannot equal one. The other live words are these fields.
		switch (i - count) {
		case 0: return self.unknown_2948();
		case 1: return self.terrain();
		case 2: return self.water();
		case 4: return the_luxury_list(c).allocator();
		case 8: return city_form_shift_held(c) && !city_form_kept_military_advisor(c) &&
		               !city_form_kept_domestic_advisor(c) && !city_form_kept_zoom(c);
		case 9: return city_form_kept_log(c);
		default: return 0;
		}
	};
	for (int32_t row = 0; row < 14; ++row) {
		for (int32_t column = 0; column < 18; ++column) {
			const int32_t i = row * 18 + column;
			// The ways it leaves: right, down, left and up.
			uint32_t ways = 0;
			if (road(i + 1) == 1) ways = 1;
			if (road(i + 18) == 1) ways |= 2;
			if (column > 0 && road(i - 1) == 1) ways |= 4;
			if (row > 0 && road(i - 18) == 1) ways |= 8;
			if (road(i) == -1 || road(i) == 0) ways = 0;
			// The main road's lots, to its right and left, take the roads
			// that would run on down or up.
			const auto keep_off = [&](int32_t what) {
				if (what == AerialView::road_main || what == AerialView::road_piece) ways &= ~0xau;
				else if (what == AerialView::road_end) ways &= ~2u;
			};
			keep_off(lot(c, self, row, column));
			if (column > 0) keep_off(lot(c, self, row, column - 1));
			if (column == 0x11) ways &= ~0xau;
			if (ways)
				draw(c, depth, self, *self.road_sprites()[ways - 1], corner_x(c, row, column), corner_y(c, row, column) - 0xf);
		}
	}
}

void aerial_view_nearest_road(rc::Cpu& c, AerialView self, int32_t row, int32_t column, gaddr<int32_t> road_row,
                              gaddr<int32_t> road_column) {
	int32_t best = 0xfffffff;
	const auto take = [&](int32_t r, int32_t k, int32_t distance) {
		if (distance >= best) return;
		best = distance;
		deref(c, road_row) = r;
		deref(c, road_column) = k;
	};
	for (int32_t r = 0; r < AerialView::rows; ++r) {
		for (int32_t k = 0; k < AerialView::columns; ++k) {
			const int32_t what = lot(c, self, r, k);
			if (what != AerialView::road_main && what != AerialView::road_end) continue;
			// The lot's two upper corners, on an odd row only the even ones.
			const int32_t dr = row - r, dk = column - k;
			if (!(r & 1) || !((k - 1) & 1)) take(r, k + 1, dr * dr + (dk - 1) * (dk - 1));
			if (!(r & 1) || !(k & 1)) take(r, k, dr * dr + dk * dk);
		}
	}
}

uint32_t aerial_view_route(rc::Cpu& c, AerialView self, int32_t row, int32_t column, int32_t to_row,
                           int32_t to_column, int32_t from_row, int32_t from_column, int32_t row_done,
                           int32_t column_done) {
	if (row == -1 || row == 14 || column == -1 || column == 18) return 0;
	Field<int32_t> corner = self.roads()[u32(row * 18 + column)];
	if (corner == -1 || corner == AerialView::empty) return 0;
	if (row == to_row && column == to_column) {
		corner = 1;
		return 1;
	}
	const int32_t row_step = row > to_row ? -1 : 1, column_step = column > to_column ? -1 : 1;
	if (to_row == from_row) row_done = 1;
	if (to_column == from_column) column_done = 1;
	const int32_t rows_left = to_row - row, columns_left = to_column - column;
	// The four ways to try in order, and whether each is still open: along
	// the longer way first, toward the target, then back from it.
	struct Way {
		int32_t dr, dk;
		bool open;
	} ways[4];
	if ((rows_left * row_step < columns_left * column_step && rows_left != 0) || columns_left == 0) {
		ways[0] = {row_step, 0, !(row_done && column != to_column)};
		ways[1] = {0, column_step, !(column_done && row != to_row)};
		ways[2] = {-row_step, 0, ways[0].open};
		ways[3] = {0, -column_step, ways[1].open};
	} else {
		ways[0] = {0, column_step, !(column_done && row != to_row)};
		ways[1] = {row_step, 0, !(row_done && column != to_column)};
		ways[2] = {0, -column_step, ways[0].open};
		ways[3] = {-row_step, 0, ways[1].open};
	}
	for (const Way& w : ways) {
		const int32_t r = row + w.dr, k = column + w.dk;
		if (!w.open || (r == from_row && k == from_column)) continue;
		if (direct<aerial_view_route>(c, self, r, k, to_row, to_column, row, column, row_done, column_done)) {
			corner = 1;
			return 1;
		}
	}
	return 0;
}


namespace {

// The seed of a lot's own generator: of its place among the lots, from 1,
// and of the city's.
uint32_t lot_seed(const City city, int32_t row, int32_t column) {
	const uint32_t place = u32(row * AerialView::columns + column + 1);
	return place * u32(int32_t{city.y()}) * u32(int32_t{city.x()}) * 0x130d907a;
}
// The seed of the city's generator, which draws the chances of its lots.
uint32_t city_seed(const City city) { return u32(int32_t{city.y()}) * u32(int32_t{city.x()}) * 0x16062; }

// A generator whose state is at `at` (a local or an argument slot of the
// original's that it lives in), seeded and stepped twice.
Random seeded(rc::Cpu& c, uint32_t depth, Random at, uint32_t seed) {
	const Random rng = at;
	rng.state() = seed;
	direct_at<random::step>(c, depth, rng);
	direct_at<random::step>(c, depth, rng);
	return rng;
}

// One chance in 12 of 8 (random_int's low word).
bool likely(rc::Cpu& c, uint32_t depth, Random rng) { return (u32(direct_at<random::draw>(c, depth, rng, 0xc)) & 0xffff) <= 7; }

// A lot of a road shape (aerial_view_road_to), by the corner of the roads'
// grid it checks and the lot of the layouts it checks.
struct ShapeLot {
	int8_t dr, dk;        // the lot, from the shape's top left
	int8_t lot_dr, lot_dk; // the lot whose layout it checks
};
// The shapes' lots, as the original checks them: shape 2's last lot checks
// the layout of the lot above it.
constexpr ShapeLot shape0[] = {{0, 0, 0, 0}, {1, 0, 1, 0}, {0, 1, 0, 1}, {1, 1, 1, 1}};
constexpr ShapeLot shape1[] = {{0, 0, 0, 0}, {1, 0, 1, 0}, {0, 1, 0, 1}, {1, 1, 1, 1}, {0, 2, 0, 2}, {1, 2, 1, 2}};
constexpr ShapeLot shape2[] = {{0, 0, 0, 0}, {0, 1, 0, 1}, {1, 0, 1, 0}, {1, 1, 1, 1},
                               {0, 2, 0, 2}, {1, 2, 1, 2}, {0, 3, 0, 3}, {1, 3, 0, 3}};
constexpr ShapeLot shape3[] = {{0, 0, 0, 0}, {1, 0, 1, 0}, {0, 1, 0, 1}, {1, 1, 1, 1}, {2, 0, 2, 0}, {2, 1, 2, 1}};
constexpr ShapeLot shape4[] = {{0, 0, 0, 0}, {1, 0, 1, 0}, {2, 0, 2, 0}, {0, 1, 0, 1},
                               {0, 2, 0, 2}, {1, 2, 1, 2}, {2, 2, 2, 2}, {2, 1, 2, 1}};
constexpr ShapeLot shape5[] = {{0, 0, 0, 0}, {0, 1, 0, 1}, {1, 0, 1, 0}, {1, 1, 1, 1},
                               {2, 0, 2, 0}, {2, 1, 2, 1}, {3, 0, 3, 0}, {3, 1, 3, 1}};

} // namespace

void aerial_view_road_to(rc::Cpu& c, AerialView self, int32_t shape, int32_t row, int32_t column) {
	int32_t column_slot_storage = column;
	int32_t row_slot_storage = row;
	std::span<const ShapeLot> lots;
	switch (shape) {
	case 0: lots = shape0; break;
	case 1: lots = shape1; break;
	case 2: lots = shape2; break;
	case 3: lots = shape3; break;
	case 4: lots = shape4; break;
	case 5: lots = shape5; break;
	default: return;
	}
	// The nearest road's corner, which the original writes into its
	// arguments' slots: the row into the column's, the column into the
	// row's; its calls go below its frame.
	constexpr uint32_t depth = 0x10;
	const gaddr<int32_t> road_row = civ3::local_view<int32_t>(column_slot_storage).ptr(), road_column = civ3::local_view<int32_t>(row_slot_storage).ptr();
	for (const ShapeLot& l : lots) {
		const int32_t r = row + l.dr, k = column + l.dk;
		if (self.roads()[u32(row * 18 + column + l.dr * 18 + l.dk)] == -1) continue;
		if (lot(c, self, row + l.lot_dr, column + l.lot_dk) == AerialView::empty) continue;
		direct_at<aerial_view_nearest_road>(c, depth, self, r, k, road_row, road_column);
		direct_at<aerial_view_route>(c, depth, self, r, k, deref(c, road_row).get(),
		                             deref(c, road_column).get(), -1, -1, 0, 0);
	}
}

void aerial_view_draw_lot(rc::Cpu& c, AerialView self, int32_t row, int32_t column, int32_t what, uint32_t kind) {
	// The lot's generator, where the original's frame has it.
	constexpr uint32_t depth = 0x18;
	civ3::storage_t<Random> rng_storage{};
	const Random rng = seeded(c, depth, civ3::local_view<Random>(rng_storage), lot_seed(*self.city(), row, column));
	if (!self.city().get()) return;
	// The shape of the building's art, for an empty plot.
	int32_t shape = 0;
	if (what == AerialView::empty_plot) {
		shape = shape_of_art(c, direct_at<aerial_view_art_of>(c, depth, self, lot(c, self, row, column)));
	} else if (what == AerialView::house) {
		// A kind of house from 1 to 12, or one at random.
		kind = kind ? kind - 1 : u32(direct_at<random::draw>(c, depth, rng, 0xc));
	} else if (what != AerialView::tower_low && what != AerialView::tower_high) {
		// The Longevity's art stands where its lot is (a road's end); any
		// other building where its lot's layout has it.
		const int32_t longevity = building_of(c, depth, self, 0x34);
		kind = u32(what == longevity ? longevity : lot(c, self, row, column));
		shape = shape_of_art(c, direct_at<aerial_view_art_of>(c, depth, self, s32(kind)));
	}
	const int32_t x = corner_x(c, row, column), y = corner_y(c, row, column);
	const auto picture = [&](Sprite shadow, Sprite sprite, int32_t at_y) {
		if (shadow) draw_shadow(c, depth, self, shadow, x, at_y);
		if (sprite) draw(c, depth, self, sprite, x, at_y);
	};
	// The towers' storeys, the lower in the industrial and modern eras, the
	// upper in the modern, each picture in turn.
	const auto storey = [&](Field<int32_t> next, Array<Ptr<Sprite>, 6> shadows, Array<Ptr<Sprite>, 6> sprites,
	                        int32_t at_y) {
		draw_shadow(c, depth, self, *shadows[u32(next.get())], x, at_y);
		draw(c, depth, self, *sprites[u32(next.get())], x, at_y);
		++next;
	};
	switch (what) {
	case AerialView::tower_low:
		if (self.era() == 3) storey(self.low_towers_drawn(), self.low_tower_shadows(), self.low_tower_sprites(), y - 0x6d);
		return;
	case AerialView::tower_high:
		if (self.era() == 2) {
			storey(self.low_towers_drawn(), self.low_tower_shadows(), self.low_tower_sprites(), y - 0x6d);
		} else if (self.era() == 3) {
			const int32_t next = self.high_towers_drawn();
			draw_shadow(c, depth, self, *self.high_tower_shadows()[u32(next)], x, y - 0xda);
			draw(c, depth, self, *self.high_tower_sprites()[u32(next)], x, y - 0xda);
			++self.high_towers_drawn();
		}
		return;
	case AerialView::house: {
		const uint32_t k = kind & 0xffff;
		picture(*self.house_shadows()[k], *self.house_sprites()[k], y);
		return;
	}
	case AerialView::empty_plot:
		picture(*self.plot_shadows()[u32(shape)], *self.plot_sprites()[u32(shape)], y);
		return;
	default: break;
	}
	const int32_t b = s32(kind);
	if (const Sprite shadow = *self.building_shadows()[kind]) draw_shadow(c, depth, self, shadow, x, y);
	const Sprite sprite = *self.building_sprites()[kind];
	if (!sprite) {
		platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_building_failed_to_draw.ptr()));
		return;
	}
	draw(c, depth, self, sprite, x, y);
	// The mouse finds the buildings up to Battlefield Medicine's and from
	// the Internet's to the Commercial Dock's.
	if (b > building_of(c, depth, self, 0x3f) && (b < building_of(c, depth, self, 0x4a) || b > building_of(c, depth, self, 0x4d))) return;
	draw_hit(c, depth, self, sprite, x, y, what);
}

void aerial_view_draw_houses(rc::Cpu& c, AerialView self, int32_t row, int32_t column, int32_t spread,
                             uint32_t chance, uint8_t roads) {
	// The generators live in the original's argument slots and a local:
	// each lot's in one of the slots, the spread's chances' below them.
	constexpr uint32_t depth = 0x14;
	const City city = *self.city();
	civ3::storage_t<Random> spread_at_storage{};
	const Random spread_at = civ3::local_view<Random>(spread_at_storage);
	const int32_t what = lot(c, self, row, column);
	if (what == AerialView::road_main || what == AerialView::road_end || what == AerialView::road_piece) return;
	const bool modern = self.era() >= 2;
	const bool tower = what == AerialView::tower_low || what == AerialView::tower_high;
	if (modern && roads && tower) direct_at<aerial_view_road_to>(c, depth, self, 0, row, column);
	// Houses next to a tower's lots (below and to the right) always stand.
	if (modern && !tower) {
		constexpr int8_t around[8][2] = {{1, 0}, {0, 1}, {1, 1}, {2, 0}, {0, 2}, {2, 1}, {1, 2}, {2, 2}};
		for (const auto& d : around) {
			const int32_t next = lot(c, self, row + d[0], column + d[1]);
			if (next == AerialView::tower_low || next == AerialView::tower_high) chance = std::bit_cast<uint32_t>(2.0f);
		}
	}
	// A lot drawn: its road where the roads are planned, else its house.
	const auto house = [&](int32_t r, int32_t k) {
		if (roads) {
			Random::Layout rng_storage{};
			const Random rng = seeded(c, depth, local_view<Random>(rng_storage), lot_seed(city, r, k));
			if (likely(c, depth, rng)) direct_at<aerial_view_road_to>(c, depth, self, 0, r, k);
		} else {
			direct_at<aerial_view_draw_lot>(c, depth, self, r, k, int32_t{AerialView::house}, 0u);
		}
	};
	if (direct_at<aerial_view_lot_drawn>(c, depth, self, row, column, chance)) house(row, column);
	if (spread < 1) return;
	// The lots it spills onto, each by its chance, and the argument slot
	// each one's generator is in.
	struct Spill {
		int8_t dr, dk;
	};
	constexpr Spill right[] = {{0, 1}};
	constexpr Spill right_two[] = {{0, 1}, {0, 2}};
	constexpr Spill down[] = {{1, 0}};
	constexpr Spill square[] = {{0, 1}, {1, 0}, {1, 1}};
	constexpr Spill down_two[] = {{1, 0}, {2, 0}};
	const Random spread_rng = seeded(c, depth, spread_at, lot_seed(city, row, column));
	std::span<const Spill> spills;
	switch (spread) {
	case 1: spills = right; break;
	case 2: spills = right_two; break;
	case 3: spills = down; break;
	case 4: spills = square; break;
	case 5:
		if (column <= 1) return;
		spills = down_two;
		break;
	default: return;
	}
	for (const Spill& s : spills) {
		const int32_t r = row + s.dr, k = column + s.dk;
		const auto next = static_cast<float>(direct_at<random::step>(c, depth, spread_rng));
		if (direct_at<aerial_view_lot_drawn>(c, depth, self, r, k, std::bit_cast<uint32_t>(next))) house(r, k);
	}
}

void aerial_view_plan_roads(rc::Cpu& c, AerialView self) {
	// The city's generator, where the original's frame has it.
	constexpr uint32_t depth = 0x30;
	civ3::storage_t<Random> rng_storage{};
	const Random rng = seeded(c, depth, civ3::local_view<Random>(rng_storage), city_seed(*self.city()));
	for (int32_t diagonal = 0; diagonal < 29; ++diagonal) {
		// From the top right's diagonal to the bottom left's: each from its
		// top to its bottom.
		int32_t left = diagonal < 17 ? diagonal : 16;
		int32_t column = 16 - left, row = diagonal - left;
		do {
			const auto chance = static_cast<float>(direct_at<random::step>(c, depth, rng));
			const int32_t what = lot(c, self, row, column);
			if (what < 0) {
				if (what == AerialView::houses || what == AerialView::tower_low || what == AerialView::tower_high)
					direct_at<aerial_view_draw_houses>(c, depth, self, row, column, 0, std::bit_cast<uint32_t>(chance), uint8_t{1});
			} else if (what != building_of(c, depth, self, 8) && what != building_of(c, depth, self, 0x19)) {
				// A building the city has gets its roads; one it lacks, its
				// footprint's houses.
				const int32_t shape = shape_of_art(c, direct_at<aerial_view_art_of>(c, depth, self, what));
				bool has = false;
				if (what == 0x4e) has = direct_at<cities::has_improvement>(c, depth, *self.city(), building_of(c, depth, self, 0), true);
				else if (what < building_count(c) && sited(c, self, what))
					has = direct_at<cities::has_improvement>(c, depth, *self.city(), what, true);
				if (has) direct_at<aerial_view_road_to>(c, depth, self, shape, row, column);
				else direct_at<aerial_view_draw_houses>(c, depth, self, row, column, shape, std::bit_cast<uint32_t>(chance), uint8_t{1});
			}
			++row, ++column;
		} while (row < AerialView::rows && --left >= 0);
	}
}


uint8_t aerial_view_lot_drawn(rc::Cpu&, AerialView self, int32_t row, int32_t column, uint32_t chance_bits) {
	const float chance = std::bit_cast<float>(chance_bits);
	// Column rounded to float as the original stores it in its row's slot.
	const double left = static_cast<float>(column);
	if (chance == 2.0f) return 1;
	// How fast the chance falls off away from the plan's middle (row 9,
	// column 7), by its size.
	const double falloff = self.layout() == 0 ? double{0.33f} : (self.layout() == 1 || self.layout() == 2) ? double{0.12f}
	                                                                                                        : double{chance};
	const auto distance = [](double place, double middle) {
		// Its absolute value as the original's cdq, xor and sub give it.
		const auto v = static_cast<uint32_t>(civ3::ftol(place - middle));
		const uint32_t sign = v >> 31 ? ~0u : 0u;
		return s32((v ^ sign) - sign);
	};
	const int32_t across = distance(left, 7.0);
	const int32_t down = distance(row, 9.0);
	const double steps = static_cast<double>(across) + static_cast<double>(down);
	const double weight = 1.0 - steps * falloff;
	const double boost = weight > 0.0 || std::isnan(weight) ? 1.0 / weight : 0.0;
	const double value = (static_cast<double>(chance) * boost) * 10.0;
	return value > 9.0 ? 1 : 0;
}

void aerial_view_draw_city(rc::Cpu& c, AerialView self) {
	// The city's generator, where the original's frame has it.
	constexpr uint32_t depth = 0x34;
	civ3::storage_t<Random> rng_storage{};
	const Random rng = seeded(c, depth, civ3::local_view<Random>(rng_storage), city_seed(*self.city()));
	// The original asks some things of the global view rather than of this
	// one (which is it, in the game): whether the city has a building, and
	// the city and its water for a building it lacks.
	const AerialView global = the_aerial_view(c);
	const auto global_has = [&](int32_t b) { return city_has(c, depth, global, b); };
	// The ruins of a landmark the city built but no longer has.
	const auto ruins = [&](int32_t art, int32_t x, int32_t y, uint32_t which) {
		for (int32_t b = 0; b < AerialView::art_slots; ++b) {
			if (self.art_of()[u32(b)] != art) continue;
			if (direct_at<bitmap::contains>(c, depth, self.city()->improvements_too(), b) && !global_has(b)) {
				draw_shadow(c, depth, self, *self.plot_shadows()[which], x, y);
				draw(c, depth, self, *self.plot_sprites()[which], x, y);
			}
			return;
		}
	};
	const auto landmarks = [&](std::initializer_list<int32_t> arts) {
		for (const int32_t art : arts) direct_at<aerial_view_draw_landmark>(c, depth, self, art);
	};
	constexpr uint32_t small_ruins = AerialView::small_ruins, large_ruins = AerialView::large_ruins;
	landmarks({0x24, 0x35, 0x1e, 0x1b});
	ruins(0x1b, 0, 0xdf, small_ruins);
	landmarks({0x28, 0x3a, 0x3c, 0x18});
	ruins(0x18, 0x2d5, 0xd8, small_ruins);
	landmarks({0x21, 0x12});
	ruins(0x12, 0x2c1, 0x119, small_ruins);
	landmarks({0x4d});
	self.low_towers_drawn() = 0;
	self.high_towers_drawn() = 0;
	for (int32_t pass = 0; pass < 3; ++pass) {
		if (pass == 1) {
			direct_at<aerial_view_draw_walls_behind>(c, depth, self);
		} else if (pass == 2) {
			if (has_art(c, depth, self, art_coastal_fortress)) {
				const int32_t b = building_of(c, depth, self, art_coastal_fortress);
				draw_shadow(c, depth, self, *self.building_shadows()[7], 0x31f, 0x16d);
				draw_direct(c, depth, self, piece(self, fortress), 0x31f, 0x16d);
				draw_hit(c, depth, self, piece(self, fortress), 0x31f, 0x16d, b);
			}
			direct_at<aerial_view_draw_walls_front>(c, depth, self);
		}
		for (int32_t diagonal = 0; diagonal < 29; ++diagonal) {
			int32_t left = diagonal < 17 ? diagonal : 16;
			int32_t row = diagonal - left;
			do {
				const int32_t column = 16 - left;
				const int32_t layer = lot_layer(c, row, column);
				const int32_t at = row * AerialView::columns + column;
				// A lot of the pass, or a building of the back layer that the
				// city has, in the middle pass.
				if (layer != pass) {
					const int32_t what = lot(c, self, row, column);
					if (what < 0) continue;
					if (what == 0x4e) {
						if (!direct_at<cities::has_improvement>(c, depth, *self.city(), building_of(c, depth, self, 0), true)) continue;
					} else if (what >= building_count(c) || !sited(c, self, what) ||
					           !direct_at<cities::has_improvement>(c, depth, *self.city(), what, true)) {
						continue;
					}
					if (layer != 3 || pass != 1) continue;
				}
				// A lot whose picture was chosen before (never: nothing sets
				// one): a house of its kind, or its own building.
				const int32_t chosen = self.lot_override()[u32(at)];
				if (chosen != AerialView::empty) {
					if (chosen < 0) direct_at<aerial_view_draw_lot>(c, depth, self, row, column, int32_t{AerialView::house}, u32(-chosen));
					else direct_at<aerial_view_draw_lot>(c, depth, self, row, column, lot(c, self, row, column), 0u);
					continue;
				}
				const auto chance = static_cast<float>(direct_at<random::step>(c, depth, rng));
				const int32_t what = lot(c, self, row, column);
				const bool listed = what < building_count(c);
				if (what == AerialView::road_end) {
					// The Longevity's art stands on the main road's end.
					if (has_art(c, depth, self, 0x34))
						direct_at<aerial_view_draw_lot>(c, depth, self, row, column, building_of(c, depth, self, 0x34), 0u);
				} else if (what < 0) {
					if (what == AerialView::houses) {
						direct_at<aerial_view_draw_houses>(c, depth, self, row, column, 0, std::bit_cast<uint32_t>(chance), uint8_t{0});
					} else if (what == AerialView::tower_low || what == AerialView::tower_high) {
						direct_at<aerial_view_draw_lot>(c, depth, self, row, column, what, 0u);
					} else if (what == AerialView::park && row >= 2) {
						// Wall Street, where the lot above the park has it.
						const int32_t above = lot(c, self, row - 1, column);
						if (above == building_of(c, depth, self, 0x3b))
							direct_at<aerial_view_draw_lot>(c, depth, self, row - 1, column, above, 0u);
					}
				} else {
					if (what == building_of(c, depth, self, 8)) {
						direct_at<aerial_view_draw_landmark>(c, depth, self, 8);
						ruins(8, -0x3e, 0x1ab, small_ruins);
					} else if (what == building_of(c, depth, self, art_harbor)) {
						direct_at<aerial_view_draw_landmark>(c, depth, self, art_harbor);
					} else if (listed) {
						const bool has = what == 0x4e ? direct_at<cities::has_improvement>(c, depth, *self.city(), building_of(c, depth, self, 0), true)
						                              : what < building_count(c) && sited(c, self, what) &&
						                                    direct_at<cities::has_improvement>(c, depth, *self.city(), what, true);
						if (has) {
							direct_at<aerial_view_draw_lot>(c, depth, self, row, column, what, 0u);
						} else {
							// Built but lacking (obsolete): an empty plot, unless the
							// global view's city has it after all; never built: its
							// footprint's houses.
							bool houses = true;
							if (what != -1 && direct_at<bitmap::contains>(c, depth, self.city()->improvements_too(), what)) {
								houses = what == 0x4e ? direct_at<cities::has_improvement>(c, depth, *global.city(), building_of(c, depth, global, 0), true)
								                      : what < building_count(c) &&
								                            (!(building(c, what).flags() & biq::Building::must_be_near_river) ||
								                             global.water() != AerialView::inland) &&
								                            direct_at<cities::has_improvement>(c, depth, *global.city(), what, true);
							}
							if (houses) {
								const int32_t shape = shape_of_art(c, direct_at<aerial_view_art_of>(c, depth, self, what));
								direct_at<aerial_view_draw_houses>(c, depth, self, row, column, shape, std::bit_cast<uint32_t>(chance), uint8_t{0});
							} else {
								direct_at<aerial_view_draw_lot>(c, depth, self, row, column, int32_t{AerialView::empty_plot}, 0u);
							}
						}
					}
					// The United Nations' lot draws the harbour too, where the
					// city has both arts.
					if (what == building_of(c, depth, self, 0x31) && has_art(c, depth, self, 0x31) && has_art(c, depth, self, art_harbor))
						direct_at<aerial_view_draw_landmark>(c, depth, self, art_harbor);
				}
			} while (++row < AerialView::rows && --left >= 0);
		}
	}
	landmarks({0x1a});
	ruins(0x1a, 0x3b1, 0x216, large_ruins);
	landmarks({0x20, 0x1f, 0x2d, 0x11});
	ruins(0x11, 0x293, 0x2a7, small_ruins);
	landmarks({0x2f, 0x23, 0x3d});
}

} // namespace civ3::ui

CIV3_ADAPTER(aerial_view_art_key, civ3::ui::aerial_view_art_key);
CIV3_ADAPTER(aerial_view_building_of_key, civ3::ui::aerial_view_building_of_key);
CIV3_ADAPTER(aerial_view_building_of, civ3::ui::aerial_view_building_of);
CIV3_ADAPTER(aerial_view_city_has, civ3::ui::aerial_view_city_has);
CIV3_ADAPTER(aerial_view_art_of, civ3::ui::aerial_view_art_of);
CIV3_ADAPTER(aerial_view_claim_art, civ3::ui::aerial_view_claim_art);
CIV3_ADAPTER(aerial_view_has_art, civ3::ui::aerial_view_has_art);
CIV3_ADAPTER(aerial_view_draw_terrain, civ3::ui::aerial_view_draw_terrain);
CIV3_ADAPTER(aerial_view_draw_water, civ3::ui::aerial_view_draw_water);
CIV3_ADAPTER(aerial_view_draw_walls_behind, civ3::ui::aerial_view_draw_walls_behind);
CIV3_ADAPTER(aerial_view_draw_walls_front, civ3::ui::aerial_view_draw_walls_front);
CIV3_ADAPTER(aerial_view_draw_landmark, civ3::ui::aerial_view_draw_landmark);
CIV3_ADAPTER(aerial_view_draw_roads, civ3::ui::aerial_view_draw_roads);
CIV3_ADAPTER(aerial_view_nearest_road, civ3::ui::aerial_view_nearest_road);
CIV3_ADAPTER(aerial_view_route, civ3::ui::aerial_view_route);
CIV3_ADAPTER(aerial_view_road_to, civ3::ui::aerial_view_road_to);
CIV3_ADAPTER(aerial_view_draw_lot, civ3::ui::aerial_view_draw_lot);
CIV3_ADAPTER(aerial_view_draw_houses, civ3::ui::aerial_view_draw_houses);
CIV3_ADAPTER(aerial_view_plan_roads, civ3::ui::aerial_view_plan_roads);
CIV3_ADAPTER(aerial_view_lot_drawn, civ3::ui::aerial_view_lot_drawn);
CIV3_ADAPTER(aerial_view_draw_city, civ3::ui::aerial_view_draw_city);
