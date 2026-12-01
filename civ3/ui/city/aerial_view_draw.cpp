// The City View's drawing (civ3/include/civ3/ui/aerial_view.h): its terrain,
// its roads and its lots, and the buildings' art by building.

#include "civ3/engine/sprites.h"
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/game/city.h"
#include "civ3/exe_names.h"
#include "civ3/host_pointers.h"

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
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::ui {

namespace {

CIV3_GLOBAL_INIT(art_keys, aerial_view_art_keys, ::civ3::FixedString<0x52c>,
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

} // namespace

using namespace aerial;

namespace {

// The drawing calls, each `depth` below the caller's esp, under the locals
// of its frame.
void draw(AerialView* self, Sprite* sprite, int32_t x, int32_t y) {
	sprite->draw(self, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
}
void draw_direct(AerialView* self, Sprite* sprite, int32_t x, int32_t y) {
	sprite->draw_direct(self, static_cast<uint32_t>(x), static_cast<uint32_t>(y), nullptr);
}
// A shadow, through the shade tables.
void draw_shadow(AerialView* self, Sprite* sprite, int32_t x, int32_t y) {
	sprite->draw_filtered(self, static_cast<uint32_t>(x), static_cast<uint32_t>(y), civ3::the_scenario().explosion_palette, nullptr);
}
// The building's index in the hit map's pixels.
void draw_hit(AerialView* self, Sprite* sprite, int32_t x, int32_t y, int32_t b) {
	sprite->draw_keyed(&self->hit_map, static_cast<uint32_t>(x), static_cast<uint32_t>(y), static_cast<uint32_t>(b), nullptr);
}

const char* art_key(int32_t art) { return aerial_view_art_key(art); }

// The scenario's building `b` stands where it may: the city is by water,
// or it needs no river.
bool sited(AerialView* self, int32_t b) {
	return !(civ3::scenario::building(civ3::game_state, b)->flags & biq::Building::must_be_near_river) || self->water != AerialView::inland;
}

// The city has the scenario's building `b` (cities::has_improvement, of
// one the scenario has and that may stand here).
bool has_sited(AerialView* self, int32_t b) {
	return civ3::the_scenario().building_count > b && sited(self, b) && self->city->has_improvement(civ3::game_state, b, true);
}

// A town (the first city level) whose walls are its palisade: one that
// defends itself against bombardment (city_bombard_defence).
bool palisaded(AerialView* self) {
	const int32_t size = self->city->population.size;
	const auto max_size = [&](uint32_t level) {
		return city_level_max_sizes()[static_cast<int32_t>(level)];
	};
	return size <= max_size(1) && size <= max_size(0) &&
	       static_cast<int32_t>(static_cast<uint32_t>(static_cast<civ3::City*>(self->city)->bombard_defence(civ3::game_state))) > 0;
}

// The city's walls (building 7) standing and giving a bombard defence and
// a defence bonus.
bool walled(AerialView* self) {
	constexpr int32_t walls = 7;
	if (!self->city->has_improvement(civ3::game_state, walls, true)) return false;
	biq::Building* rec = civ3::scenario::building(civ3::game_state, walls);
	return rec->bombard_defence > 0 && rec->defence_bonus > 0;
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
Sprite* piece(AerialView* self, Piece p) { return self->pieces[p]; }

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

const char* aerial_view_art_key(int32_t art) {
	const uint32_t k = static_cast<uint32_t>(art);
	return static_cast<const char*>(art_keys().ptr() + static_cast<int32_t>((k < std::size(art_key_offsets) ? art_key_offsets[k] : 0u)));
}

int32_t aerial_view_building_of_key(const char* key, int32_t art) {
	for (int32_t b = 0; b < civ3::the_scenario().building_count; ++b)
		if (crt::same_ignoring_case(const_cast<char*>(key), civ3::scenario::building(civ3::game_state, b)->civilopedia.ptr())) return b;
	return art + 0x4f;
}

} // namespace civ3::ui

int32_t civ3::AerialView::building_of(int32_t art) {
	AerialView* self = this;
	for (int32_t b = 0; b < AerialView::art_slots; ++b)
		if (self->art_of[b] == art) return b;
	return ui::aerial_view_building_of_key(ui::aerial_view_art_key(art), art);
}

bool civ3::AerialView::city_has(int32_t b) {
	AerialView* self = this;
	if (b < 0) return false;
	// The second palace's art goes with the palace, the building of art 0.
	if (b == 0x4e) return self->city->has_improvement(civ3::game_state, building_of(0), true);
	return ui::has_sited(self, b);
}

int32_t civ3::AerialView::building_art(int32_t b) {
	if (b >= civ3::the_scenario().building_count) return AerialView::no_art;
	char* const key = civ3::scenario::building(civ3::game_state, b)->civilopedia.ptr();
	if (crt::same_ignoring_case(const_cast<char*>(ui::art_key(b)), key)) return b;
	for (int32_t art = -0xb; art <= 0x4e; ++art)
		if (crt::same_ignoring_case(const_cast<char*>(ui::art_key(art)), key)) return art;
	return AerialView::no_art;
}

bool civ3::AerialView::claim_art(int32_t b, int32_t art) {
	AerialView* self = this;
	if (self->art_taken[b] && b != art && self->art_of[b] != art) return false;
	if (b < 0) return false;
	// The second palace's art goes with the palace (the building that took
	// art 0).
	const bool has = b == 0x4e ? self->city->has_improvement(civ3::game_state, ui::aerial::building_of(self, 0), true)
	                           : ui::has_sited(self, b);
	if (!has) return false;
	self->art_of[b] = art;
	self->art_taken[b] = 1;
	return true;
}

bool civ3::AerialView::has_art(int32_t art) {
	AerialView* self = this;
	return ui::aerial::has_art(self, art);
}

void civ3::AerialView::draw_terrain(int32_t terrain, int32_t water) {
	AerialView* self = this;
	if (water < 1) return;
	const auto part = [&](uint32_t k) -> auto& { return self->terrain_sprites[terrain][static_cast<int32_t>(k)]; };
	enum : uint32_t { river_front, river_back, no_river, coast_right, coast_back, island_left, harbor };
	ui::draw_direct(self, &part(river_front), 0xcf, 0x1c8);
	if (water == AerialView::by_river || water == AerialView::river_and_sea) {
		ui::draw_direct(self, &part(river_back), 0x35f, 0x8d);
		if (water == AerialView::river_and_sea) ui::draw_direct(self, &part(island_left), 0, 0x1f8);
		return;
	}
	if (water == AerialView::flood_plain || water == AerialView::flood_plain + AerialView::water_trade) {
		ui::draw_direct(self, &part(river_back), 0x35f, 0x8d);
		ui::draw_direct(self, &part(river_front), 0xcf, 0x1c8);
		if (self->river_mouth) ui::draw_direct(self, &part(coast_right), 0x25b, 0);
	} else {
		ui::draw_direct(self, &part(coast_right), 0x25b, 0);
		if (!self->near_river) ui::draw_direct(self, &part(no_river), 0xcf, 0x23e);
	}
	if (water >= AerialView::coast && water < AerialView::flood_plain) ui::draw_direct(self, &part(coast_back), 0, 0);
	if (water >= AerialView::wide_coast && water < AerialView::flood_plain)
		ui::draw_direct(self, &part(island_left), 0, 0x1f8);
	// A city that trades over water, by the coast or the flood plain.
	if (water == 3 || water == 5 || water == 7 || water == 10) ui::draw_direct(self, &part(harbor), 0x286, 0x1c9);
}

void civ3::AerialView::draw_water() {
	AerialView* self = this;
	for (int32_t row = 0; row < AerialView::rows; ++row) {
		for (int32_t column = AerialView::columns - 1; column >= 0; --column) {
			const int32_t what = ui::aerial::lot(self, row, column);
			uint32_t k;
			if (what == AerialView::road_end) k = 16;
			else if (what == AerialView::road_piece) k = 17;
			else if (what == AerialView::road_main) k = 15;
			else continue;
			ui::draw(self, self->road_sprites[static_cast<int32_t>(k)], ui::aerial::corner_x(row, column), ui::aerial::corner_y(row, column));
		}
	}
}

void civ3::AerialView::draw_walls_behind() {
	AerialView* self = this;
	const bool town = ui::palisaded(self) && !(ui::palisaded(self) && self->layout > 0);
	if (!town && !ui::walled(self)) return;
	ui::draw_shadow(self, self->building_shadows[7], 0x31f, 0x16d);
	ui::draw_shadow(self, ui::piece(self, ui::has_sited(self, ui::art_harbor) ? ui::harbor_shadow : ui::no_harbor_shadow), 0x2ba, 0x1bb);
	ui::draw_shadow(self, ui::piece(self, town ? ui::palisade_left_shadow : ui::walls_left_shadow), 0x9a, 0x150);
	ui::draw_direct(self, ui::piece(self, town ? ui::palisade_back : ui::walls_back), 0xc2, 0x13f);
}

void civ3::AerialView::draw_walls_front() {
	AerialView* self = this;
	const bool town = ui::palisaded(self) && !(ui::palisaded(self) && self->layout > 0);
	if (town) {
		if (!ui::aerial::has_art(self, ui::art_coastal_fortress)) ui::draw_direct(self, ui::piece(self, ui::no_fortress), 0x31f, 0x16d);
		ui::draw_direct(self, ui::piece(self, ui::aerial::has_art(self, ui::art_harbor) ? ui::front_harbor : ui::front_no_harbor), 0x2ba, 0x1bb);
	} else {
		if (!ui::walled(self)) return;
		if (!ui::has_sited(self, ui::art_coastal_fortress)) ui::draw_direct(self, ui::piece(self, ui::no_fortress), 0x31f, 0x16d);
		ui::draw_direct(self, ui::piece(self, ui::has_sited(self, ui::art_harbor) ? ui::front_harbor : ui::front_no_harbor), 0x2ba, 0x1bb);
	}
	ui::draw_direct(self, ui::piece(self, town ? ui::palisade_front : ui::walls_front), 0xb0, 0x1d1);
	ui::draw_shadow(self, ui::piece(self, ui::trees_shadow), 0xbf, 0x1eb);
	ui::draw_direct(self, ui::piece(self, ui::trees), 0xbf, 0x1eb);
}

void civ3::AerialView::draw_landmark(int32_t art) {
	AerialView* self = this;
	// The building that took the art; none draws nothing.
	int32_t b = 0;
	while (self->art_of[b] != art)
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
		ui::draw_shadow(self, self->building_shadows[b], x, y);
		ui::draw_direct(self, self->building_sprites[b], x, y);
		ui::draw_hit(self, self->building_sprites[b], x, y, b);
	};
	if (self->landmark_twice[b] > 0) draw_it();
	if (ui::aerial::city_has(self, b)) draw_it();
}

void civ3::AerialView::draw_roads() {
	AerialView* self = this;
	// A corner's road and its neighbours' (read by address: the bottom
	// row's below runs on past the grid, into the view's fields after it
	// and beyond it, as the original's does).
	const auto road = [&](int32_t i) -> int32_t {
		constexpr int32_t count = std::extent_v<decltype(AerialView::roads)>;
		if (i < count) return self->roads[i];
		// Below the last row the neighbour test compares the next
		// 18 words with one. Addresses of allocated objects and vtables
		// cannot equal one. The other live words are these fields.
		switch (i - count) {
		case 0: return self->unknown_2948;
		case 1: return self->terrain;
		case 2: return self->water;
		// The luxury list's first word, its allocator's byte, which the
		// original copies from an unset byte of its constructor's frame
		// (0x0041c868), taken as 0.
		case 4: return 0;
		case 8: return city_form_shift_held() && !city_form_kept_military_advisor() &&
		               !city_form_kept_domestic_advisor() && !city_form_kept_zoom();
		case 9: return city_form_kept_log();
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
			keep_off(ui::aerial::lot(self, row, column));
			if (column > 0) keep_off(ui::aerial::lot(self, row, column - 1));
			if (column == 0x11) ways &= ~0xau;
			if (ways)
				ui::draw(self, self->road_sprites[static_cast<int32_t>(ways - 1)], ui::aerial::corner_x(row, column), ui::aerial::corner_y(row, column) - 0xf);
		}
	}
}

void civ3::AerialView::nearest_road(int32_t row, int32_t column, int32_t* road_row, int32_t* road_column) {
	AerialView* self = this;
	int32_t best = 0xfffffff;
	const auto take = [&](int32_t r, int32_t k, int32_t distance) {
		if (distance >= best) return;
		best = distance;
		(*road_row) = r;
		(*road_column) = k;
	};
	for (int32_t r = 0; r < AerialView::rows; ++r) {
		for (int32_t k = 0; k < AerialView::columns; ++k) {
			const int32_t what = ui::aerial::lot(self, r, k);
			if (what != AerialView::road_main && what != AerialView::road_end) continue;
			// The lot's two upper corners, on an odd row only the even ones.
			const int32_t dr = row - r, dk = column - k;
			if (!(r & 1) || !((k - 1) & 1)) take(r, k + 1, dr * dr + (dk - 1) * (dk - 1));
			if (!(r & 1) || !(k & 1)) take(r, k, dr * dr + dk * dk);
		}
	}
}

uint32_t civ3::AerialView::route(int32_t row, int32_t column, int32_t to_row, int32_t to_column, int32_t from_row, int32_t from_column, int32_t row_done, int32_t column_done) {
	AerialView* self = this;
	if (row == -1 || row == 14 || column == -1 || column == 18) return 0;
	int32_t& corner = self->roads[row * 18 + column];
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
		if (route(r, k, to_row, to_column, row, column, row_done, column_done)) {
			corner = 1;
			return 1;
		}
	}
	return 0;
}

namespace civ3::ui {

namespace {

// The seed of a lot's own generator: of its place among the lots, from 1,
// and of the city's.
uint32_t lot_seed(const City* city, int32_t row, int32_t column) {
	const uint32_t place = static_cast<uint32_t>(row * AerialView::columns + column + 1);
	return place * static_cast<uint32_t>(int32_t{city->y}) * static_cast<uint32_t>(int32_t{city->x}) * 0x130d907a;
}
// The seed of the city's generator, which draws the chances of its lots.
uint32_t city_seed(const City* city) { return static_cast<uint32_t>(int32_t{city->y}) * static_cast<uint32_t>(int32_t{city->x}) * 0x16062; }

// A generator whose state is at `at` (a local or an argument slot of the
// original's that it lives in), seeded and stepped twice.
Random* seeded(Random* at, uint32_t seed) {
	Random* rng = at;
	rng->state = seed;
	rng->step();
	rng->step();
	return rng;
}

// One chance in 12 of 8 (random_int's low word).
bool likely(Random* rng) { return (static_cast<uint32_t>(rng->draw(0xc)) & 0xffff) <= 7; }

// A lot of a road shape (AerialView::road_to), by the corner of the roads'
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

} // namespace civ3::ui

void civ3::AerialView::road_to(int32_t shape, int32_t row, int32_t column) {
	AerialView* self = this;
	int32_t column_slot_storage = column;
	int32_t row_slot_storage = row;
	std::span<const ui::ShapeLot> lots;
	switch (shape) {
	case 0: lots = ui::shape0; break;
	case 1: lots = ui::shape1; break;
	case 2: lots = ui::shape2; break;
	case 3: lots = ui::shape3; break;
	case 4: lots = ui::shape4; break;
	case 5: lots = ui::shape5; break;
	default: return;
	}
	// The nearest road's corner, which the original writes into its
	// arguments' slots: the row into the column's, the column into the
	// row's; its calls go below its frame.
	int32_t* const road_row = &column_slot_storage, *road_column = &row_slot_storage;
	for (const ui::ShapeLot& l : lots) {
		const int32_t r = row + l.dr, k = column + l.dk;
		if (self->roads[row * 18 + column + l.dr * 18 + l.dk] == -1) continue;
		if (ui::aerial::lot(self, row + l.lot_dr, column + l.lot_dk) == AerialView::empty) continue;
		nearest_road(r, k, road_row, road_column);
		route(r, k, (*road_row), (*road_column), -1, -1, 0, 0);
	}
}

void civ3::AerialView::draw_lot(int32_t row, int32_t column, int32_t what, uint32_t kind) {
	AerialView* self = this;
	// The lot's generator, where the original's frame has it.
	Random rng_storage{};
	Random* rng = ui::seeded(&rng_storage, ui::lot_seed(self->city, row, column));
	if (!self->city) return;
	// The shape of the building's art, for an empty plot.
	int32_t shape = 0;
	if (what == AerialView::empty_plot) {
		shape = ui::aerial::shape_of_art(building_art(ui::aerial::lot(self, row, column)));
	} else if (what == AerialView::house) {
		// A kind of house from 1 to 12, or one at random.
		kind = kind ? kind - 1 : static_cast<uint32_t>(rng->draw(0xc));
	} else if (what != AerialView::tower_low && what != AerialView::tower_high) {
		// The Longevity's art stands where its lot is (a road's end); any
		// other building where its lot's layout has it.
		const int32_t longevity = ui::aerial::building_of(self, 0x34);
		kind = static_cast<uint32_t>(what == longevity ? longevity : ui::aerial::lot(self, row, column));
		shape = ui::aerial::shape_of_art(building_art(static_cast<int32_t>(kind)));
	}
	const int32_t x = ui::aerial::corner_x(row, column), y = ui::aerial::corner_y(row, column);
	const auto picture = [&](Sprite* shadow, Sprite* sprite, int32_t at_y) {
		if (shadow) ui::draw_shadow(self, shadow, x, at_y);
		if (sprite) ui::draw(self, sprite, x, at_y);
	};
	// The towers' storeys, the lower in the industrial and modern eras, the
	// upper in the modern, each picture in turn.
	const auto storey = [&](int32_t& next, Sprite* (&shadows)[6], Sprite* (&sprites)[6],
	                        int32_t at_y) {
		ui::draw_shadow(self, shadows[next], x, at_y);
		ui::draw(self, sprites[next], x, at_y);
		++next;
	};
	switch (what) {
	case AerialView::tower_low:
		if (self->era == 3) storey(self->low_towers_drawn, self->low_tower_shadows, self->low_tower_sprites, y - 0x6d);
		return;
	case AerialView::tower_high:
		if (self->era == 2) {
			storey(self->low_towers_drawn, self->low_tower_shadows, self->low_tower_sprites, y - 0x6d);
		} else if (self->era == 3) {
			const int32_t next = self->high_towers_drawn;
			ui::draw_shadow(self, self->high_tower_shadows[next], x, y - 0xda);
			ui::draw(self, self->high_tower_sprites[next], x, y - 0xda);
			++self->high_towers_drawn;
		}
		return;
	case AerialView::house: {
		const uint32_t k = kind & 0xffff;
		picture(self->house_shadows[static_cast<int32_t>(k)], self->house_sprites[static_cast<int32_t>(k)], y);
		return;
	}
	case AerialView::empty_plot:
		picture(self->plot_shadows[shape], self->plot_sprites[shape], y);
		return;
	default: break;
	}
	const int32_t b = static_cast<int32_t>(kind);
	if (Sprite* shadow = self->building_shadows[static_cast<int32_t>(kind)]) ui::draw_shadow(self, shadow, x, y);
	Sprite* sprite = self->building_sprites[static_cast<int32_t>(kind)];
	if (!sprite) {
		platform::process::debug_output(civ3::host_text(::source_literals::str_building_failed_to_draw.ptr()));
		return;
	}
	ui::draw(self, sprite, x, y);
	// The mouse finds the buildings up to Battlefield Medicine's and from
	// the Internet's to the Commercial Dock's.
	if (b > ui::aerial::building_of(self, 0x3f) && (b < ui::aerial::building_of(self, 0x4a) || b > ui::aerial::building_of(self, 0x4d))) return;
	ui::draw_hit(self, sprite, x, y, what);
}

void civ3::AerialView::draw_houses(int32_t row, int32_t column, int32_t spread, uint32_t chance, uint8_t roads) {
	AerialView* self = this;
	// The generators live in the original's argument slots and a local:
	// each lot's in one of the slots, the spread's chances' below them.
	City* city = self->city;
	Random spread_at_storage{};
	Random* spread_at = &spread_at_storage;
	const int32_t what = ui::aerial::lot(self, row, column);
	if (what == AerialView::road_main || what == AerialView::road_end || what == AerialView::road_piece) return;
	const bool modern = self->era >= 2;
	const bool tower = what == AerialView::tower_low || what == AerialView::tower_high;
	if (modern && roads && tower) road_to(0, row, column);
	// Houses next to a tower's lots (below and to the right) always stand.
	if (modern && !tower) {
		constexpr int8_t around[8][2] = {{1, 0}, {0, 1}, {1, 1}, {2, 0}, {0, 2}, {2, 1}, {1, 2}, {2, 2}};
		for (const auto& d : around) {
			const int32_t next = ui::aerial::lot(self, row + d[0], column + d[1]);
			if (next == AerialView::tower_low || next == AerialView::tower_high) chance = std::bit_cast<uint32_t>(2.0f);
		}
	}
	// A lot drawn: its road where the roads are planned, else its house.
	const auto house = [&](int32_t r, int32_t k) {
		if (roads) {
			Random rng_storage{};
			Random* rng = ui::seeded(&rng_storage, ui::lot_seed(city, r, k));
			if (ui::likely(rng)) road_to(0, r, k);
		} else {
			draw_lot(r, k, int32_t{AerialView::house}, 0u);
		}
	};
	if (lot_drawn(row, column, chance)) house(row, column);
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
	Random* spread_rng = ui::seeded(spread_at, ui::lot_seed(city, row, column));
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
		const auto next = static_cast<float>(spread_rng->step());
		if (lot_drawn(r, k, std::bit_cast<uint32_t>(next))) house(r, k);
	}
}

void civ3::AerialView::plan_roads() {
	AerialView* self = this;
	// The city's generator, where the original's frame has it.
	Random rng_storage{};
	Random* rng = ui::seeded(&rng_storage, ui::city_seed(self->city));
	for (int32_t diagonal = 0; diagonal < 29; ++diagonal) {
		// From the top right's diagonal to the bottom left's: each from its
		// top to its bottom.
		int32_t left = diagonal < 17 ? diagonal : 16;
		int32_t column = 16 - left, row = diagonal - left;
		do {
			const auto chance = static_cast<float>(rng->step());
			const int32_t what = ui::aerial::lot(self, row, column);
			if (what < 0) {
				if (what == AerialView::houses || what == AerialView::tower_low || what == AerialView::tower_high)
					draw_houses(row, column, 0, std::bit_cast<uint32_t>(chance), uint8_t{1});
			} else if (what != ui::aerial::building_of(self, 8) && what != ui::aerial::building_of(self, 0x19)) {
				// A building the city has gets its roads; one it lacks, its
				// footprint's houses.
				const int32_t shape = ui::aerial::shape_of_art(building_art(what));
				bool has = false;
				if (what == 0x4e) has = self->city->has_improvement(civ3::game_state, ui::aerial::building_of(self, 0), true);
				else if (what < civ3::the_scenario().building_count && ui::sited(self, what))
					has = self->city->has_improvement(civ3::game_state, what, true);
				if (has) road_to(shape, row, column);
				else draw_houses(row, column, shape, std::bit_cast<uint32_t>(chance), uint8_t{1});
			}
			++row, ++column;
		} while (row < AerialView::rows && --left >= 0);
	}
}

uint8_t civ3::AerialView::lot_drawn(int32_t row, int32_t column, uint32_t chance_bits) {
	AerialView* self = this;
	const float chance = std::bit_cast<float>(chance_bits);
	// Column rounded to float as the original stores it in its row's slot.
	const double left = static_cast<float>(column);
	if (chance == 2.0f) return 1;
	// How fast the chance falls off away from the plan's middle (row 9,
	// column 7), by its size.
	const double falloff = self->layout == 0 ? double{0.33f} : (self->layout == 1 || self->layout == 2) ? double{0.12f}
	                                                                                                        : double{chance};
	const auto distance = [](double place, double middle) {
		// Its absolute value as the original's cdq, xor and sub give it.
		const auto v = static_cast<uint32_t>(civ3::ftol(place - middle));
		const uint32_t sign = v >> 31 ? ~0u : 0u;
		return static_cast<int32_t>((v ^ sign) - sign);
	};
	const int32_t across = distance(left, 7.0);
	const int32_t down = distance(row, 9.0);
	const double steps = static_cast<double>(across) + static_cast<double>(down);
	const double weight = 1.0 - steps * falloff;
	const double boost = weight > 0.0 || std::isnan(weight) ? 1.0 / weight : 0.0;
	const double value = (static_cast<double>(chance) * boost) * 10.0;
	return value > 9.0 ? 1 : 0;
}

void civ3::AerialView::draw_city() {
	AerialView* self = this;
	// The city's generator, where the original's frame has it.
	Random rng_storage{};
	Random* rng = ui::seeded(&rng_storage, ui::city_seed(self->city));
	// The original asks some things of the global view rather than of this
	// one (which is it, in the game): whether the city has a building, and
	// the city and its water for a building it lacks.
	AerialView* global = &the_aerial_view();
	const auto global_has = [&](int32_t b) { return ui::aerial::city_has(global, b); };
	// The ruins of a landmark the city built but no longer has.
	const auto ruins = [&](int32_t art, int32_t x, int32_t y, uint32_t which) {
		for (int32_t b = 0; b < AerialView::art_slots; ++b) {
			if (self->art_of[b] != art) continue;
			if (self->city->improvements_too.contains(b) && !global_has(b)) {
				ui::draw_shadow(self, self->plot_shadows[static_cast<int32_t>(which)], x, y);
				ui::draw(self, self->plot_sprites[static_cast<int32_t>(which)], x, y);
			}
			return;
		}
	};
	const auto landmarks = [&](std::initializer_list<int32_t> arts) {
		for (const int32_t art : arts) draw_landmark(art);
	};
	constexpr uint32_t small_ruins = AerialView::small_ruins, large_ruins = AerialView::large_ruins;
	landmarks({0x24, 0x35, 0x1e, 0x1b});
	ruins(0x1b, 0, 0xdf, small_ruins);
	landmarks({0x28, 0x3a, 0x3c, 0x18});
	ruins(0x18, 0x2d5, 0xd8, small_ruins);
	landmarks({0x21, 0x12});
	ruins(0x12, 0x2c1, 0x119, small_ruins);
	landmarks({0x4d});
	self->low_towers_drawn = 0;
	self->high_towers_drawn = 0;
	for (int32_t pass = 0; pass < 3; ++pass) {
		if (pass == 1) {
			draw_walls_behind();
		} else if (pass == 2) {
			if (ui::aerial::has_art(self, ui::art_coastal_fortress)) {
				const int32_t b = ui::aerial::building_of(self, ui::art_coastal_fortress);
				ui::draw_shadow(self, self->building_shadows[7], 0x31f, 0x16d);
				ui::draw_direct(self, ui::piece(self, ui::fortress), 0x31f, 0x16d);
				ui::draw_hit(self, ui::piece(self, ui::fortress), 0x31f, 0x16d, b);
			}
			draw_walls_front();
		}
		for (int32_t diagonal = 0; diagonal < 29; ++diagonal) {
			int32_t left = diagonal < 17 ? diagonal : 16;
			int32_t row = diagonal - left;
			do {
				const int32_t column = 16 - left;
				const int32_t layer = ui::aerial::lot_layer(row, column);
				const int32_t at = row * AerialView::columns + column;
				// A lot of the pass, or a building of the back layer that the
				// city has, in the middle pass.
				if (layer != pass) {
					const int32_t what = ui::aerial::lot(self, row, column);
					if (what < 0) continue;
					if (what == 0x4e) {
						if (!self->city->has_improvement(civ3::game_state, ui::aerial::building_of(self, 0), true)) continue;
					} else if (what >= civ3::the_scenario().building_count || !ui::sited(self, what) ||
					           !self->city->has_improvement(civ3::game_state, what, true)) {
						continue;
					}
					if (layer != 3 || pass != 1) continue;
				}
				// A lot whose picture was chosen before (never: nothing sets
				// one): a house of its kind, or its own building.
				const int32_t chosen = self->lot_override[at];
				if (chosen != AerialView::empty) {
					if (chosen < 0) draw_lot(row, column, int32_t{AerialView::house}, static_cast<uint32_t>(-chosen));
					else draw_lot(row, column, ui::aerial::lot(self, row, column), 0u);
					continue;
				}
				const auto chance = static_cast<float>(rng->step());
				const int32_t what = ui::aerial::lot(self, row, column);
				const bool listed = what < civ3::the_scenario().building_count;
				if (what == AerialView::road_end) {
					// The Longevity's art stands on the main road's end.
					if (ui::aerial::has_art(self, 0x34))
						draw_lot(row, column, ui::aerial::building_of(self, 0x34), 0u);
				} else if (what < 0) {
					if (what == AerialView::houses) {
						draw_houses(row, column, 0, std::bit_cast<uint32_t>(chance), uint8_t{0});
					} else if (what == AerialView::tower_low || what == AerialView::tower_high) {
						draw_lot(row, column, what, 0u);
					} else if (what == AerialView::park && row >= 2) {
						// Wall Street, where the lot above the park has it.
						const int32_t above = ui::aerial::lot(self, row - 1, column);
						if (above == ui::aerial::building_of(self, 0x3b))
							draw_lot(row - 1, column, above, 0u);
					}
				} else {
					if (what == ui::aerial::building_of(self, 8)) {
						draw_landmark(8);
						ruins(8, -0x3e, 0x1ab, small_ruins);
					} else if (what == ui::aerial::building_of(self, ui::art_harbor)) {
						draw_landmark(ui::art_harbor);
					} else if (listed) {
						const bool has = what == 0x4e ? self->city->has_improvement(civ3::game_state, ui::aerial::building_of(self, 0), true)
						                              : what < civ3::the_scenario().building_count && ui::sited(self, what) &&
						                                    self->city->has_improvement(civ3::game_state, what, true);
						if (has) {
							draw_lot(row, column, what, 0u);
						} else {
							// Built but lacking (obsolete): an empty plot, unless the
							// global view's city has it after all; never built: its
							// footprint's houses.
							bool houses = true;
							if (what != -1 && self->city->improvements_too.contains(what)) {
								houses = what == 0x4e ? global->city->has_improvement(civ3::game_state, ui::aerial::building_of(global, 0), true)
								                      : what < civ3::the_scenario().building_count &&
								                            (!(civ3::scenario::building(civ3::game_state, what)->flags & biq::Building::must_be_near_river) ||
								                             global->water != AerialView::inland) &&
								                            global->city->has_improvement(civ3::game_state, what, true);
							}
							if (houses) {
								const int32_t shape = ui::aerial::shape_of_art(building_art(what));
								draw_houses(row, column, shape, std::bit_cast<uint32_t>(chance), uint8_t{0});
							} else {
								draw_lot(row, column, int32_t{AerialView::empty_plot}, 0u);
							}
						}
					}
					// The United Nations' lot draws the harbour too, where the
					// city has both arts.
					if (what == ui::aerial::building_of(self, 0x31) && ui::aerial::has_art(self, 0x31) && ui::aerial::has_art(self, ui::art_harbor))
						draw_landmark(ui::art_harbor);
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

