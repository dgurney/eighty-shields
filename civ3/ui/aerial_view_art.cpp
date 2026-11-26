// The City View's art (civ3/include/civ3/ui/aerial_view.h): the pictures of
// the terrain, the roads and the buildings, each cut from a sheet of the
// art's folder (art\city view\) into the view's sprites.

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_city_view_imp_ages1, "art\\city view\\Buildings\\IMP-Ages1.pcx");
CIV3_STRING(str_city_view_imp_ages1_sh, "art\\city view\\Buildings\\IMP-Ages1_Sh.pcx");
CIV3_STRING(str_city_view_imp_ages2_up, "art\\city view\\Buildings\\IMP-Ages2-UP.pcx");
CIV3_STRING(str_city_view_imp_ages2_up_sh, "art\\city view\\Buildings\\IMP-Ages2-UP_Sh.pcx");
CIV3_STRING(str_city_view_imp_ages4, "art\\city view\\Buildings\\IMP-Ages4.pcx");
CIV3_STRING(str_city_view_imp_ages4_sh, "art\\city view\\Buildings\\IMP-Ages4_Sh.pcx");
CIV3_STRING(str_city_view_imp_aqueduct_anc_sh, "art\\city view\\Buildings\\IMP-Aqueduct-ANC_Sh.pcx");
CIV3_STRING(str_city_view_imp_aqueduct_mod_sh, "art\\city view\\Buildings\\IMP-Aqueduct-MOD_Sh.pcx");
CIV3_STRING(str_city_view_imp_cultures1, "art\\city view\\Buildings\\IMP-Cultures1.pcx");
CIV3_STRING(str_city_view_imp_cultures1_sh, "art\\city view\\Buildings\\IMP-Cultures1_Sh.pcx");
CIV3_STRING(str_city_view_imp_offshore, "art\\city view\\Buildings\\IMP-Offshore.pcx");
CIV3_STRING(str_city_view_imp_offshore_sh, "art\\city view\\Buildings\\IMP-Offshore_Sh.pcx");
CIV3_STRING(str_city_view_imp_palace_cave, "art\\city view\\Buildings\\Imp-Palace-CAVE.pcx");
CIV3_STRING(str_city_view_imp_palace_cave_sh, "art\\city view\\Buildings\\Imp-Palace-CAVE_Sh.pcx");
CIV3_STRING(str_city_view_imp_planthydro_sh, "art\\city view\\Buildings\\IMP-PlantHydro_Sh.pcx");
CIV3_STRING(str_city_view_imp_plantnuke_sh, "art\\city view\\Buildings\\IMP-PlantNuke_Sh.pcx");
CIV3_STRING(str_city_view_imp_plantsolar_sh, "art\\city view\\Buildings\\IMP-PlantSolar_Sh.pcx");
CIV3_STRING(str_city_view_roads_anc, "Art\\City View\\Miscellaneous\\ROADS-ANC.pcx");
CIV3_STRING(str_city_view_roads_ind, "Art\\City View\\Miscellaneous\\ROADS-IND.pcx");
CIV3_STRING(str_city_view_roads_mod, "Art\\City View\\Miscellaneous\\ROADS-MOD.pcx");
CIV3_STRING(str_city_view_roads_ren, "Art\\City View\\Miscellaneous\\ROADS-REN.pcx");
CIV3_STRING(str_city_view_ruins, "art\\city view\\Miscellaneous\\Ruins.pcx");
CIV3_STRING(str_city_view_ruins_sh, "art\\city view\\Miscellaneous\\Ruins_sh.pcx");
CIV3_STRING(str_city_view_swon_ages2_down, "art\\city view\\Buildings\\SWON-Ages2-DOWN.pcx");
CIV3_STRING(str_city_view_swon_ages2_down_sh, "art\\city view\\Buildings\\SWON-Ages2-DOWN_Sh.pcx");
CIV3_STRING(str_city_view_swon_ages2_up, "art\\city view\\Buildings\\SWON-Ages2-UP.pcx");
CIV3_STRING(str_city_view_swon_ages2_up_sh, "art\\city view\\Buildings\\SWON-Ages2-UP_Sh.pcx");
CIV3_STRING(str_city_view_swon_cultures4, "art\\city view\\Buildings\\SWON-Cultures4.pcx");
CIV3_STRING(str_city_view_swon_cultures4_sh, "art\\city view\\Buildings\\SWON-Cultures4_Sh.pcx");
CIV3_STRING(str_city_view_swon_monuments1, "art\\city view\\Buildings\\SWON-Monuments1.pcx");
CIV3_STRING(str_city_view_swon_monuments1_sh, "art\\city view\\Buildings\\SWON-Monuments1_Sh.pcx");
CIV3_STRING(str_city_view_swon_pentagon_sh, "art\\city view\\Buildings\\SWON-Pentagon_Sh.pcx");
CIV3_STRING(str_city_view_swon_sdi, "art\\city view\\Buildings\\SWON-SDI.pcx");
CIV3_STRING(str_city_view_swon_sdi_sh, "art\\city view\\Buildings\\SWON-SDI_Sh.pcx");
CIV3_STRING(str_city_view_wall0_fort_sh, "art\\city view\\City Walls\\Wall0-Fort_Sh.pcx");
CIV3_STRING(str_city_view_wall0_nofort_sh, "art\\city view\\City Walls\\Wall0-NOFort_Sh.pcx");
CIV3_STRING(str_city_view_wall0_noharb_sh, "art\\city view\\City Walls\\Wall0-NOHarb_Sh.pcx");
CIV3_STRING(str_city_view_wall0sml_sh, "art\\city view\\City Walls\\Wall0SML_Sh.pcx");
CIV3_STRING(str_city_view_wall0smlold_sh, "art\\city view\\City Walls\\Wall0SMLold_Sh.pcx");
CIV3_STRING(str_city_view_won_ages3, "art\\city view\\Buildings\\WON-Ages3.pcx");
CIV3_STRING(str_city_view_won_ages3_sh, "art\\city view\\Buildings\\WON-Ages3_Sh.pcx");
CIV3_STRING(str_city_view_won_ages4, "art\\city view\\Buildings\\WON-Ages4.pcx");
CIV3_STRING(str_city_view_won_ages4_sh, "art\\city view\\Buildings\\WON-Ages4_Sh.pcx");
CIV3_STRING(str_city_view_won_apollo_sh, "art\\city view\\Buildings\\WON-Apollo_Sh.pcx");
CIV3_STRING(str_city_view_won_colossus_sh, "art\\city view\\Buildings\\WON-Colossus_Sh.pcx");
CIV3_STRING(str_city_view_won_cultures1, "art\\city view\\Buildings\\WON-Cultures1.pcx");
CIV3_STRING(str_city_view_won_cultures1_sh, "art\\city view\\Buildings\\WON-Cultures1_sh.pcx");
CIV3_STRING(str_city_view_won_cultures2_down, "art\\city view\\Buildings\\WON-Cultures2-DOWN.pcx");
CIV3_STRING(str_city_view_won_cultures2_down_sh, "art\\city view\\Buildings\\WON-Cultures2-DOWN_Sh.pcx");
CIV3_STRING(str_city_view_won_cultures2_up, "art\\city view\\Buildings\\WON-Cultures2-UP.pcx");
CIV3_STRING(str_city_view_won_cultures2_up_sh, "art\\city view\\Buildings\\WON-Cultures2-UP_Sh.pcx");
CIV3_STRING(str_city_view_won_cultures4, "art\\city view\\Buildings\\WON-Cultures4.pcx");
CIV3_STRING(str_city_view_won_cultures4_sh, "art\\city view\\Buildings\\WON-Cultures4_Sh.pcx");
CIV3_STRING(str_city_view_won_dam_sh, "art\\city view\\Buildings\\WON-Dam_Sh.pcx");
CIV3_STRING(str_city_view_won_gardens_sh, "art\\city view\\Buildings\\WON-Gardens_Sh.pcx");
CIV3_STRING(str_city_view_won_lhalex, "art\\city view\\Buildings\\WON-LHAlex.pcx");
CIV3_STRING(str_city_view_won_lhalex_sh, "art\\city view\\Buildings\\WON-LHAlex_Sh.pcx");
CIV3_STRING(str_city_view_won_monuments1, "art\\city view\\Buildings\\WON-Monuments1.pcx");
CIV3_STRING(str_city_view_won_monuments1_sh, "art\\city view\\Buildings\\WON-Monuments1_Sh.pcx");
CIV3_STRING(str_city_view_won_oracle_sh, "art\\city view\\Buildings\\WON-Oracle_Sh.pcx");
CIV3_STRING(str_city_view_won_pyramid_sh, "art\\city view\\Buildings\\WON-Pyramid_Sh.pcx");
CIV3_STRING(str_city_view_won_solarsys_sh, "art\\city view\\Buildings\\WON-SolarSys_Sh.pcx");
CIV3_STRING(str_city_view_won_tradingco_sh, "art\\city view\\Buildings\\WON-TradingCo_Sh.pcx");
CIV3_STRING(str_city_view_x_civildefence, "art\\city view\\Buildings\\x_civildefence.pcx");
CIV3_STRING(str_city_view_x_civildefence_shadow, "art\\city view\\Buildings\\x_civildefence_shadow.pcx");
CIV3_STRING(str_city_view_x_commdock, "art\\city view\\Buildings\\x_commdock.pcx");
CIV3_STRING(str_city_view_x_commdock_shadow, "art\\city view\\Buildings\\x_commdock_shadow.pcx");
CIV3_STRING(str_city_view_x_internet, "art\\city view\\Buildings\\x_internet.pcx");
CIV3_STRING(str_city_view_x_internet_shadow, "art\\city view\\Buildings\\x_internet_shadow.pcx");
CIV3_STRING(str_city_view_x_stockexchange, "art\\city view\\Buildings\\x_stockexchange.pcx");
CIV3_STRING(str_city_view_x_stockexchange_shadow, "art\\city view\\Buildings\\x_stockexchange_shadow.pcx");

} // namespace source_literals
} // namespace

#include <cstring>
#include <initializer_list>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "civ3/crt/runtime.h"
#include "civ3/game/palace.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/aerial_view.h"
#include "civ3/ui/aerial_view_parts.h"


namespace civ3::ui {

CIV3_GLOBAL_INIT(background_paths, aerial_view_background_paths, char[0x1b0],
	"art\\city view\\Backgrounds\\P-SML.pcx\0"
	"art\\city view\\Backgrounds\\P-MED.pcx\0"
	"art\\city view\\Backgrounds\\P-LRG.pcx\0"
	"art\\city view\\Backgrounds\\T-SML.pcx\0"
	"art\\city view\\Backgrounds\\T-MED.pcx\0"
	"art\\city view\\Backgrounds\\T-LRG.pcx\0"
	"art\\city view\\Backgrounds\\D-SML.pcx\0"
	"art\\city view\\Backgrounds\\D-MED.pcx\0"
	"art\\city view\\Backgrounds\\D-LRG.pcx\0"
	"art\\city view\\Backgrounds\\G-SML.pcx\0"
	"art\\city view\\Backgrounds\\G-MED.pcx\0"
	"art\\city view\\Backgrounds\\G-LRG.pcx");

using namespace aerial;

namespace {

// The work of one loader: its surface and its buffer for a path, where the
// original's frame has them (the calls go below its frame), on the view.
struct Loader {
	rc::Cpu& c;
	AerialView self;
	uint32_t depth;   // the original's frame
	Surface surface;  // a Surface, constructed by the loader
	gaddr<char> path; // a path built here, where one is

	Loader(rc::Cpu& cpu, AerialView view, uint32_t frame, uint32_t surface_at, uint32_t path_at)
	    : c(cpu), self(view), depth(frame), surface(Frame(cpu).local<Surface>(surface_at)), path(path_at ? Frame(cpu).local<uint8_t>(path_at).ptr().as<char>() : gaddr<char>(nullptr)) {
		civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	}
	void finish() {
		civ3::direct_at<civ3::engine::surface_release>(c, depth, surface);
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
	}

	// A picture read where the scenario resolves `name` (`fatal`: a missing
	// file ends the game): whether it was read.
	bool read(gaddr<const char> name, bool fatal = false) {
		const gaddr<char> file =
		    direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c), gaddr<const char>(name), fatal)
		        ;
		return civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, file, civ3::Palette::none(c), 0, 0x100, 1) == 0;
	}
	// The same through the view's forwarders, as the later sheets read.
	bool read_forwarded(gaddr<const char> name) {
		const gaddr<char> file =
		    direct_at<aerial_view_resolve>(c, depth, the_scenario(c), gaddr<const char>(name), 0u);
		return direct_at<aerial_view_pcx_read>(c, depth, surface, gaddr<const char>(file), 0, 0x100, 1) == 0;
	}
	// A path of the folder and the name, built in the buffer.
	gaddr<char> build(std::string_view folder, std::string_view name) {
		Bytes(c, path).copy(folder.data(), folder.size());
		(Bytes(c, path) + static_cast<uint32_t>(folder.size())).copy(name.data(), name.size());
		Bytes(c, path).at<uint8_t>(static_cast<uint32_t>(folder.size() + name.size())) = 0;
		return path;
	}

	void copy(Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_copy_surface>(c, depth, sprite, surface, u32(x), u32(y), u32(w), u32(h), 1, 1);
	}
	void cut(Sprite sprite, int32_t x, int32_t y, int32_t w, int32_t h) {
		civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, sprite, surface, u32(x), u32(y), u32(w), u32(h), 1, 1);
	}
	// The whole picture (its jgl surface's height, slot 0xdc, asked first,
	// then its width; none without one).
	void copy_whole(Sprite sprite) {
		int32_t w = 0, h = 0;
		if (const JglSurface jgl = *surface.jgl_surface()) {
			h = jgl.height_at(c, depth);
			if (const JglSurface again = *surface.jgl_surface()) w = again.width_at(c, depth);
		}
		copy(sprite, 0, 0, w, h);
	}
};

// A sprite made in a block of the heap, or none.
Sprite new_sprite(rc::Cpu& c, uint32_t depth) {
	const Sprite sprite = civ3::cast<Sprite>(c, direct_at<crt::operator_new>(c, depth, 0x2cu));
	return sprite ? civ3::direct_at<civ3::engine::sprite_construct>(c, depth, sprite) : Sprite::none(c);
}
// The sprite of a slot, made where it is none.
void ensure(rc::Cpu& c, uint32_t depth, Ptr<Sprite> slot) {
	if (!slot) slot = new_sprite(c, depth);
}

// A cell of a sheet: the art it is of, and its place and size.
struct Cell {
	int32_t art;
	int32_t x, y, w, h;
};

// How a sheet's cells are cut: the first one claimed copied and the others
// cut from it (the sheet's own sprite), or each copied.
enum class Cut { first_copied, each_copied };

// Of the buildings' pictures or their shadows.
enum class Into { pictures, shadows };

Ptr<Sprite> building_slot(AerialView self, Into into, int32_t b) {
	return into == Into::pictures ? self.building_sprites()[u32(b)] : self.building_shadows()[u32(b)];
}

// Each cell's art claimed by its building (aerial_view_claim_art, as the
// original inlines it here), and its picture cut into the building's.
void cut_cells(Loader& l, std::span<const Cell> cells, Into into, Cut how) {
	bool first = true;
	for (const Cell& cell : cells) {
		const int32_t b = building_of(l.c, l.depth, l.self, cell.art);
		if (!direct_at<aerial_view_claim_art>(l.c, l.depth, l.self, b, cell.art)) continue;
		const Sprite sprite = *building_slot(l.self, into, b);
		if (first || how == Cut::each_copied) l.copy(sprite, cell.x, cell.y, cell.w, cell.h);
		else l.cut(sprite, cell.x, cell.y, cell.w, cell.h);
		first = false;
	}
}

// Whether the city has any of the arts.
bool any_art(rc::Cpu& c, uint32_t depth, AerialView self, std::span<const Cell> cells) {
	for (const Cell& cell : cells)
		if (has_art(c, depth, self, cell.art)) return true;
	return false;
}

// A sheet and its shadow's, where the city has one of its arts.
void sheet(Loader& l, gaddr<const char> name, gaddr<const char> shadow, std::span<const Cell> cells, Cut how = Cut::first_copied,
           Cut shadow_how = Cut::first_copied) {
	if (!any_art(l.c, l.depth, l.self, cells)) return;
	if (l.read(name)) cut_cells(l, cells, Into::pictures, how);
	if (l.read(shadow)) cut_cells(l, cells, Into::shadows, shadow_how);
}

// The same of the later sheets, read through the forwarders.
void forwarded_sheet(Loader& l, gaddr<const char> name, gaddr<const char> shadow, std::span<const Cell> cells) {
	if (!any_art(l.c, l.depth, l.self, cells)) return;
	if (l.read_forwarded(name)) cut_cells(l, cells, Into::pictures, Cut::first_copied);
	if (l.read_forwarded(shadow)) cut_cells(l, cells, Into::shadows, Cut::first_copied);
}

// A building of a sheet of its own, claimed: its picture and its shadow, of
// the size given, into the building's slots (or, for the stock exchange's,
// its art's: the original's constant).
void single(Loader& l, int32_t art, gaddr<const char> name, gaddr<const char> shadow, int32_t w, int32_t h, int32_t slot = -1) {
	const int32_t b = building_of(l.c, l.depth, l.self, art);
	if (l.self.art_taken()[u32(b)] && b != art && l.self.art_of()[u32(b)] != art) return;
	if (!city_has(l.c, l.depth, l.self, b)) return;
	l.self.art_of()[u32(b)] = art;
	l.self.art_taken()[u32(b)] = 1;
	const int32_t at = slot < 0 ? b : slot;
	if (l.read(name)) l.copy(*l.self.building_sprites()[u32(at)], 0, 0, w, h);
	if (l.read(shadow)) l.copy(*l.self.building_shadows()[u32(at)], 0, 0, w, h);
}

// The cultures' folder suffixes (Civilization::culture_group: American,
// European, Roman, Middle Eastern, Far Eastern).
constexpr std::string_view culture_names[5] = {"AMR", "EUR", "ROM", "MEA", "FEA"};

} // namespace

int32_t aerial_view_pcx_read(rc::Cpu& c, Surface surface, gaddr<const char> path, int32_t first, int32_t count,
                             int32_t flags) {
	return s32(civ3::direct<civ3::engine::pcx_read>(c, surface, path, civ3::Palette::none(c), u32(first), u32(count), u32(flags)));
}

gaddr<char> aerial_view_resolve(rc::Cpu& c, Scenario scenario, gaddr<const char> name, uint32_t fatal) {
	return direct<paths::scenario_resolve>(c, scenario, name, static_cast<uint8_t>(fatal) != 0);
}

void aerial_view_load_terrain(rc::Cpu& c, AerialView self) {
	Loader l(c, self, 0x35c, 0x2c4, 0x344);
	const int32_t water = self.water();
	if (water <= AerialView::inland) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, l.depth, l.surface);
		return;
	}
	// The terrain's folder of its pictures by water (the terrain is one of
	// the four: the site's reading set it).
	const int32_t terrain = self.terrain();
	constexpr std::string_view letters = "GDTP";
	std::string folder = "art\\city view\\Backgrounds\\";
	folder += letters[u32(terrain)];
	folder += "-H2O-";
	const auto part = [&](uint32_t k) { return self.terrain_sprites()[u32(terrain)][k]; };
	enum : uint32_t { river_front, river_back, no_river, coast_right, coast_back, island_left, harbor };
	const auto load = [&](std::string_view name, uint32_t k) {
		const gaddr<char> file = l.build(folder, name);
		const gaddr<char> resolved =
		    direct_at<paths::scenario_resolve>(c, l.depth, civ3::the_scenario(c), gaddr<const char>(file), true);
		civ3::direct_at<civ3::engine::pcx_read>(c, l.depth, l.surface, resolved, civ3::Palette::none(c), 0, 0x100, 1);
		l.copy_whole(part(k));
	};
	const bool flood_plain = water == AerialView::flood_plain || water == AerialView::flood_plain + AerialView::water_trade;
	load(flood_plain ? "RiverFore-FP.pcx" : "RiverFore.pcx", river_front);
	if (water == AerialView::by_river || water == AerialView::river_and_sea) {
		load("RiverBack.pcx", river_back);
		if (water == AerialView::river_and_sea) load("IslandLeft.pcx", island_left);
	} else {
		load("NOTtheRiver.pcx", no_river);
		load("CoastRight.pcx", coast_right);
		if (water > 3) load("CoastBack.pcx", coast_back);
		if (water > 5) load("IslandLeft.pcx", island_left);
		if (water == 3 || water == 5 || water == 7 || water == 10) load("Harbor.pcx", harbor);
	}
	l.finish();
}

int32_t aerial_view_load_background(rc::Cpu& c, AerialView self, int32_t, uint8_t keep_roads) {
	// Two surfaces, where the original's frame has them; the second is only
	// made and released.
	Loader l(c, self, 0x58c, 0x57c, 0);
	const Surface unused = Frame(c).local<Surface>(0x2c4);
	civ3::direct_at<civ3::engine::surface_construct>(c, l.depth, unused);
	const int32_t layout = self.layout();
	// The pictures by terrain, from plains' back to grassland's, each of the
	// three sizes (aerial_view_background_paths), and their loaded flags by
	// terrain and size.
	const int32_t terrain = self.terrain();
	if (terrain >= 0 && terrain < 4) {
		const int32_t size = layout == 0 ? 0 : layout == 1 ? 1 : 2;
		constexpr uint32_t path_size = 0x24;
		l.read(background_paths(c).ptr() + path_size * u32(3 * (3 - terrain) + size), true);
		self.backgrounds_loaded()[u32(3 * terrain + size)] = 1;
	}
	l.copy_whole(self.background());
	if (!keep_roads) {
		// No road but around the houses', parks' and towers' lots, then the
		// main road's corners: both where it may turn (an even row, or an
		// odd corner), else the left one open and the right one closed.
		Array<Field<int32_t>, 14 * 18> roads = self.roads();
		for (uint32_t k = 0; k < 14 * 18; ++k) roads[k] = -1;
		const auto corner = [&](int32_t row, int32_t column) { return roads[u32(row * 18 + column)]; };
		for (int32_t row = 0; row < AerialView::rows; ++row) {
			for (int32_t column = 0; column < AerialView::columns; ++column) {
				const int32_t what = lot(c, self, row, column);
				if (what != AerialView::houses && what != AerialView::park && what != AerialView::tower_low &&
				    what != AerialView::tower_high)
					continue;
				const bool even_row = (row & 1) == 0, odd_row = ((row - 1) & 1) == 0;
				const bool even_column = (column & 1) == 0, odd_column = ((column - 1) & 1) == 0;
				if (even_row || even_column) corner(row, column) = 0;
				if (odd_row || even_column) corner(row + 1, column) = 0;
				if (even_row || odd_column) corner(row, column + 1) = 0;
				if (odd_row || odd_column) corner(row + 1, column + 1) = 0;
			}
		}
		for (int32_t row = 0; row < AerialView::rows; ++row) {
			for (int32_t column = 0; column < AerialView::columns; ++column) {
				const int32_t what = lot(c, self, row, column);
				if (what != AerialView::road_main && what != AerialView::road_end) continue;
				const bool turns = (row & 1) == 0 || ((column - 1) & 1) == 0;
				corner(row, column) = turns ? 1 : 0;
				corner(row, column + 1) = turns ? 1 : -1;
			}
		}
	}
	civ3::direct_at<civ3::engine::surface_release>(c, l.depth, l.surface);
	civ3::direct_at<civ3::engine::surface_release>(c, l.depth, unused);
	civ3::direct_at<civ3::engine::surface_destruct>(c, l.depth, unused);
	civ3::direct_at<civ3::engine::surface_destruct>(c, l.depth, l.surface);
	return layout;
}

void aerial_view_load_roads(rc::Cpu& c, AerialView self) {
	Loader l(c, self, 0x2dc, 0x2c4, 0);
	for (uint32_t k = 0; k < 18; ++k) ensure(c, l.depth, self.road_sprites()[k]);
	// The sheet of the city's era (the ancient era's without a city), and
	// its row of the terrain.
	int32_t y = 1;
	if (!self.city().get()) {
		l.read(::source_literals::str_city_view_roads_anc.ptr(), true);
	} else {
		const gaddr<const char> sheets[4] = {::source_literals::str_city_view_roads_anc.ptr(), ::source_literals::str_city_view_roads_ren.ptr(),
		                                ::source_literals::str_city_view_roads_ind.ptr(), ::source_literals::str_city_view_roads_mod.ptr()};
		const int32_t era = owner_era(c, self);
		if (era >= 0 && era < 4) l.read(sheets[era], true);
		constexpr int32_t rows[4] = {1, 0xdb, 0x1b5, 0x28f};
		const int32_t terrain = self.terrain();
		y = terrain >= 0 && terrain < 4 ? rows[terrain] : 1;
	}
	// The cells in the sheet's order: the roads by their ways less one,
	// then the main road's lots (15 to 17).
	constexpr uint32_t order[18] = {14, 9, 4, 7, 3, 1, 0, 8, 11, 5, 2, 12, 13, 6, 10, 15, 16, 17};
	for (uint32_t k = 0; k < 18; ++k) {
		const int32_t x = 1 + 0x4c * s32(k % 9), at_y = k < 9 ? y : y + 0x6d;
		const Sprite sprite = *self.road_sprites()[order[k]];
		if (k == 0) l.copy(sprite, x, at_y, 0x4b, 0x6c);
		else l.cut(sprite, x, at_y, 0x4b, 0x6c);
	}
	l.finish();
}

void aerial_view_load_buildings(rc::Cpu& c, AerialView self) {
	constexpr uint32_t depth = 0x3e0;
	// The towers' storeys of the industrial and modern eras, by the plan's
	// size (counted again for each, as the original does).
	const auto low_towers = [&] {
		const int32_t era = self.era(), layout = self.layout();
		if (era == 2) return layout == 0 ? 1 : layout == 1 ? 2 : 4;
		if (era == 3) return layout == 0 ? 2 : layout == 1 ? 3 : 6;
		return 0;
	};
	const auto high_towers = [&] {
		if (self.era() < 3) return 0;
		const int32_t layout = self.layout();
		return layout == 0 ? 1 : layout == 1 ? 2 : 4;
	};
	for (uint32_t k = 0; s32(k) < low_towers(); ++k) {
		ensure(c, depth, self.low_tower_sprites()[k]);
		ensure(c, depth, self.low_tower_shadows()[k]);
	}
	for (uint32_t k = 0; s32(k) < high_towers(); ++k) {
		ensure(c, depth, self.high_tower_sprites()[k]);
		ensure(c, depth, self.high_tower_shadows()[k]);
	}
	for (uint32_t k = 0; k < 8; ++k) {
		ensure(c, depth, self.plot_sprites()[k]);
		ensure(c, depth, self.plot_shadows()[k]);
	}
	// Every building's picture made anew (the old ones are kept nowhere),
	// and no art taken.
	for (uint32_t k = 0; k < u32(AerialView::art_slots); ++k) {
		self.building_sprites()[k] = new_sprite(c, depth);
		self.building_shadows()[k] = new_sprite(c, depth);
		self.art_taken()[k] = 0;
		self.art_of()[k] = AerialView::no_art;
	}
	for (uint32_t k = 0; k < 12; ++k) {
		ensure(c, depth, self.house_sprites()[k]);
		ensure(c, depth, self.house_shadows()[k]);
	}
	for (uint32_t k = 0; k < 14; ++k) ensure(c, depth, self.pieces()[k]);

	Loader l(c, self, depth, 0x3c4, 0x10c);
	// The houses of the culture, in the era's row.
	{
		const int32_t y = self.era() * 0x6d + 1;
		const int32_t culture = self.culture();
		const std::string_view folder = "art\\city view\\Miscellaneous\\FILLER-";
		const auto houses = [&](std::string_view suffix, Array<Ptr<Sprite>, 12> sprites) {
			std::string name;
			if (culture >= 0 && culture < 5) name = std::string(culture_names[culture]) + std::string(suffix);
			if (!l.read(l.build(folder, name))) return;
			for (uint32_t k = 0; k < 12; ++k) l.copy(*sprites[k], 1 + 0x4c * s32(k), y, 0x4b, 0x6c);
		};
		houses(".pcx", self.house_sprites());
		houses("_sh.pcx", self.house_shadows());
	}
	// The Conquests' buildings, each of a sheet of its own.
	single(l, 0x4a, ::source_literals::str_city_view_x_internet.ptr(), ::source_literals::str_city_view_x_internet_shadow.ptr(), 0x4b, 0x6c);
	single(l, 0x4d, ::source_literals::str_city_view_x_commdock.ptr(), ::source_literals::str_city_view_x_commdock_shadow.ptr(), 0x99, 0x7c);
	single(l, 0x4c, ::source_literals::str_city_view_x_stockexchange.ptr(), ::source_literals::str_city_view_x_stockexchange_shadow.ptr(), 0x4b, 0x6c,
	       0x4c);
	single(l, 0x4b, ::source_literals::str_city_view_x_civildefence.ptr(), ::source_literals::str_city_view_x_civildefence_shadow.ptr(), 0x99, 0x7c);

	// The improvements of the ages, in the era's column.
	{
		const int32_t x = self.era() * 0x4c + 1;
		const Cell cells[] = {{0xf, x, 1, 0x4b, 0x6c},     {0xd, x, 0x6e, 0x4b, 0x6c},  {2, x, 0xdb, 0x4b, 0x6c},
		                      {6, x, 0x148, 0x4b, 0x6c},   {5, x, 0x1b5, 0x4b, 0x6c},   {9, x, 0x222, 0x4b, 0x6c},
		                      {0x13, x, 0x28f, 0x4b, 0x6c}, {0x1c, x, 0x2fc, 0x4b, 0x6c}, {0x10, x, 0x369, 0x4b, 0x6c},
		                      {0xe, x, 0x3d6, 0x4b, 0x6c}, {0x15, x, 0x443, 0x4b, 0x6c}, {0x14, x, 0x4b0, 0x4b, 0x6c},
		                      {0x16, x, 0x51d, 0x4b, 0x6c}};
		sheet(l, ::source_literals::str_city_view_imp_ages1.ptr(), ::source_literals::str_city_view_imp_ages1_sh.ptr(), cells);
	}
	// The monuments, small wonders and wonders.
	{
		constexpr Cell small[] = {{0x36, 1, 1, 0x4b, 0x6c}, {0x32, 0x4d, 1, 0x4b, 0x6c}, {0x3f, 0x99, 1, 0x4b, 0x6c}};
		sheet(l, ::source_literals::str_city_view_swon_monuments1.ptr(), ::source_literals::str_city_view_swon_monuments1_sh.ptr(), small);
		constexpr Cell great[] = {{0x25, 1, 1, 0x4b, 0x6c},
		                          {0x34, 0x4d, 1, 0x4b, 0x6c},
		                          {0x30, 0x99, 1, 0x4b, 0x6c},
		                          {0x2e, 0xe5, 1, 0x4b, 0x6c},
		                          {0x33, 0x131, 1, 0x4b, 0x6c}};
		// (The original asks of these in another order than it cuts them.)
		const auto has_any = [&] {
			for (const int32_t art : {0x25, 0x2e, 0x33, 0x34, 0x30})
				if (has_art(c, depth, self, art)) return true;
			return false;
		};
		if (has_any()) {
			if (l.read(::source_literals::str_city_view_won_monuments1.ptr())) cut_cells(l, great, Into::pictures, Cut::first_copied);
			if (l.read(::source_literals::str_city_view_won_monuments1_sh.ptr())) cut_cells(l, great, Into::shadows, Cut::first_copied);
		}
	}
	// The second age's: two columns, wider, in the era's.
	{
		const int32_t x = self.era() * 0x73 + 1;
		const Cell up[] = {{1, x, 1, 0x70, 0x6c}, {4, x, 0x6e, 0x70, 0x6c}};
		sheet(l, ::source_literals::str_city_view_imp_ages2_up.ptr(), ::source_literals::str_city_view_imp_ages2_up_sh.ptr(), up);
		const Cell down[] = {{0x37, x, 1, 0x70, 0x7c}, {0x3b, x, 0x7e, 0x70, 0x7c}};
		sheet(l, ::source_literals::str_city_view_swon_ages2_down.ptr(), ::source_literals::str_city_view_swon_ages2_down_sh.ptr(), down);
		const Cell small_up[] = {{0x3e, x, 1, 0x70, 0x6c}, {0x39, x, 0x6e, 0x70, 0x6c}};
		sheet(l, ::source_literals::str_city_view_swon_ages2_up.ptr(), ::source_literals::str_city_view_swon_ages2_up_sh.ptr(), small_up, Cut::each_copied);
	}
	// The Great Library, of the third age, where it is claimed.
	{
		const int32_t b = building_of(c, l.depth, self, 0x22);
		if (direct_at<aerial_view_claim_art>(c, depth, self, b, 0x22)) {
			if (l.read_forwarded(::source_literals::str_city_view_won_ages3.ptr())) l.copy(*self.building_sprites()[u32(b)], 1, 1, 0x96, 0x8c);
			if (l.read_forwarded(::source_literals::str_city_view_won_ages3_sh.ptr())) l.copy(*self.building_shadows()[u32(b)], 1, 1, 0x96, 0x8c);
		}
	}
	// The fourth age's, wider again, in the era's column.
	{
		const int32_t x = self.era() * 0x9a + 1;
		const Cell improvements[] = {{0xc, x, 1, 0x96, 0x7c}, {0xb, x, 0x7e, 0x96, 0x7c}};
		forwarded_sheet(l, ::source_literals::str_city_view_imp_ages4.ptr(), ::source_literals::str_city_view_imp_ages4_sh.ptr(), improvements);
		const Cell wonders[] = {{0x2c, x, 1, 0x96, 0x7c}, {0x2a, x, 0x7e, 0x96, 0x7c}};
		forwarded_sheet(l, ::source_literals::str_city_view_won_ages4.ptr(), ::source_literals::str_city_view_won_ages4_sh.ptr(), wonders);
	}
	// The empty plots by shape and the ruins.
	{
		constexpr Cell plots[8] = {{0, 1, 1, 0x4b, 0x6c},      {0, 0x4d, 1, 0x72, 0x6c},  {0, 0xc0, 1, 0x96, 0x6c},
		                           {0, 1, 0x6e, 0x72, 0x7c},   {0, 0x74, 0x6e, 0x96, 0x7c}, {0, 1, 0xeb, 0x96, 0x8c},
		                           {0, 1, 0x178, 0x7c, 0x36},  {0, 0x7d, 0x178, 0x7c, 0x36}};
		const auto cut_plots = [&](Array<Ptr<Sprite>, 8> sprites) {
			for (uint32_t k = 0; k < 8; ++k) {
				const Cell& p = plots[k];
				if (k == 0) l.copy(*sprites[k], p.x, p.y, p.w, p.h);
				else l.cut(*sprites[k], p.x, p.y, p.w, p.h);
			}
		};
		if (l.read_forwarded(::source_literals::str_city_view_ruins.ptr())) cut_plots(self.plot_sprites());
		if (l.read_forwarded(::source_literals::str_city_view_ruins_sh.ptr())) cut_plots(self.plot_shadows());
	}
	direct_at<aerial_view_load_harbor_towers>(c, depth, self);
	direct_at<aerial_view_load_walls>(c, depth, self);
	direct_at<aerial_view_load_wonders>(c, depth, self);
	if (self.culture() > -1) direct_at<aerial_view_load_cultures>(c, depth, self);
	l.finish();
}


namespace {

// A building of a picture of its own (claimed as aerial_view_claim_art,
// which the original inlines here): its picture and its shadow, whole, into
// the building's slots.
void whole_single(Loader& l, int32_t art, gaddr<const char> name, gaddr<const char> shadow) {
	const int32_t b = building_of(l.c, l.depth, l.self, art);
	if (!direct_at<aerial_view_claim_art>(l.c, l.depth, l.self, b, art)) return;
	if (l.read(name)) l.copy_whole(*l.self.building_sprites()[u32(b)]);
	if (l.read(shadow)) l.copy_whole(*l.self.building_shadows()[u32(b)]);
}

// The walls' pieces, whole, by their place among AerialView::pieces.
void whole_piece(Loader& l, gaddr<const char> name, uint32_t k) {
	if (l.read(name)) l.copy_whole(*l.self.pieces()[k]);
}

// The city's owner's palace's stage (0 to 3): palace_stage, called directly.
int32_t owner_palace_stage(rc::Cpu& c, uint32_t depth, AerialView self) {
	return direct_at<palaces::stage>(c, depth, the_palaces(c)[uint32_t{self.city()->owner()}]);
}

} // namespace

void aerial_view_load_walls(rc::Cpu& c, AerialView self) {
	Loader l(c, self, 0x2d8, 0x2c4, 0);
	whole_single(l, 0x1a, ::source_literals::str_city_view_imp_offshore.ptr(), ::source_literals::str_city_view_imp_offshore_sh.ptr());
	whole_single(l, 0x21, ::source_literals::str_city_view_won_lhalex.ptr(), ::source_literals::str_city_view_won_lhalex_sh.ptr());
	whole_single(l, 0x3d, ::source_literals::str_city_view_swon_sdi.ptr(), ::source_literals::str_city_view_swon_sdi_sh.ptr());
	whole_piece(l, ::source_literals::str_city_view_wall0smlold_sh.ptr(), 0);
	whole_piece(l, ::source_literals::str_city_view_wall0sml_sh.ptr(), 1);
	// The walls' shadow without the coastal fortress, where the city lacks
	// its art, into the walls' shadow (building 7's), made where it is none.
	const auto walls_shadow = [&] {
		ensure(c, l.depth, self.building_shadows()[7]);
		l.copy_whole(*self.building_shadows()[7]);
	};
	if (l.read(::source_literals::str_city_view_wall0_nofort_sh.ptr()) && !has_art(c, l.depth, self, 0x17)) walls_shadow();
	whole_piece(l, ::source_literals::str_city_view_wall0_noharb_sh.ptr(), 4);
	// With it, where the city has its art (claimed).
	const int32_t fortress = building_of(c, l.depth, self, 0x17);
	if (direct_at<aerial_view_claim_art>(c, l.depth, self, fortress, 0x17) && l.read(::source_literals::str_city_view_wall0_fort_sh.ptr()))
		walls_shadow();
	l.finish();
}

void aerial_view_load_harbor_towers(rc::Cpu& c, AerialView self) {
	Loader l(c, self, 0x3e0, 0x2c4, 0x3c8);
	// The era's tag of the pictures' names.
	constexpr std::string_view tags[4] = {"ANC", "REN", "IND", "MOD"};
	const int32_t era = self.era();
	std::string tag(era == -1 ? tags[0] : tags[u32(era)]);
	// The harbour, where it is claimed.
	{
		const int32_t b = building_of(c, l.depth, self, 0x19);
		if (direct_at<aerial_view_claim_art>(c, l.depth, self, b, 0x19)) {
			const std::string name = std::string("art\\city view\\Buildings\\IMP-Harbor-") + std::string(tag);
			if (l.read(l.build(name, ".pcx"))) l.copy_whole(*self.building_sprites()[u32(b)]);
			if (l.read(l.build(name, "_Sh.pcx"))) l.copy_whole(*self.building_shadows()[u32(b)]);
		}
	}
	// The towers, the city's variants of them (City::variants for the lower
	// storeys, variants_too for the upper) in the sheet's columns, as many
	// as the plan has (counted again for each).
	// The upper storeys' pictures count their columns in the tag's own
	// four bytes (0x0040f5b5 to 0x0040f64d), so that their shadows' name
	// after it has the count (1, 2 or 4) for its tag, of no file: the
	// original never loads those shadows.
	const auto towers = [&](std::string_view folder, std::string_view suffix, auto count, auto variants,
	                        auto sprites, int32_t h, bool counts_in_tag = false) {
		if (!l.read(l.build(std::string(folder) + tag, suffix))) return;
		uint32_t k = 0;
		for (; s32(k) < count(); ++k) {
			const int32_t x = variants[k] * 0x4c + 1;
			if (k == 0) l.copy(*sprites[k], x, 1, 0x4b, h);
			else l.cut(*sprites[k], x, 1, 0x4b, h);
		}
		if (counts_in_tag) {
			char bytes[5] = {char(k), char(k >> 8), char(k >> 16), char(k >> 24), 0};
			tag = bytes;
		}
	};
	const auto low = [&] {
		const int32_t e = self.era(), layout = self.layout();
		if (e == 2) return layout == 0 ? 1 : layout == 1 ? 2 : 4;
		if (e == 3) return layout == 0 ? 2 : layout == 1 ? 3 : 6;
		return 0;
	};
	const auto high = [&] {
		if (self.era() < 3) return 0;
		const int32_t layout = self.layout();
		return layout == 0 ? 1 : layout == 1 ? 2 : 4;
	};
	const City city = *self.city();
	// (The upper storeys' variants are the first four of the six.)
	const Array<Field<int32_t>, 4> upper = city.variants_too();
	if (self.era() > 1) {
		towers("art\\city view\\Miscellaneous\\Filler-HIGH-", ".pcx", low, city.variants(), self.low_tower_sprites(), 0xd8);
		towers("art\\city view\\Miscellaneous\\Filler-HIGH-", "_Sh.pcx", low, city.variants(), self.low_tower_shadows(), 0xd8);
	}
	if (self.era() > 2) {
		towers("art\\city view\\Miscellaneous\\Filler-SKY-", ".pcx", high, upper, self.high_tower_sprites(), 0x144, true);
		towers("art\\city view\\Miscellaneous\\Filler-SKY-", "_Sh.pcx", high, upper, self.high_tower_shadows(), 0x144);
	}
	l.finish();
}

void aerial_view_load_wonders(rc::Cpu& c, AerialView self) {
	Loader l(c, self, 0x3e0, 0x2c4, 0x3c8);
	// The terrain's tag of the pictures' names (grassland's for one of none).
	constexpr std::string_view tags[4] = {"G.pcx", "D.pcx", "T.pcx", "P.pcx"};
	const int32_t terrain = self.terrain();
	const std::string_view tag = terrain >= 0 && terrain < 4 ? tags[terrain] : tags[0];
	const std::string_view buildings = "art\\city view\\Buildings\\";
	// A wonder claimed: its picture of the terrain, then its shadow's
	// (none for the SETI program's); the aqueduct's shadow first.
	const auto wonder = [&](int32_t art, std::string_view name, gaddr<const char> shadow, bool shadow_first = false) {
		const int32_t b = building_of(c, l.depth, self, art);
		if (!direct_at<aerial_view_claim_art>(c, l.depth, self, b, art)) return;
		const auto picture = [&] {
			if (l.read(l.build(std::string(buildings) + std::string(name), tag))) l.copy_whole(*self.building_sprites()[u32(b)]);
		};
		const auto shade = [&] {
			if (shadow && l.read(shadow)) l.copy_whole(*self.building_shadows()[u32(b)]);
		};
		if (shadow_first) shade();
		picture();
		if (!shadow_first) shade();
	};
	wonder(0x35, "WON-SETI-", 0);
	if (self.era() < 3) wonder(8, "IMP-Aqueduct-ANC-", ::source_literals::str_city_view_imp_aqueduct_anc_sh.ptr(), true);
	else wonder(8, "IMP-Aqueduct-MOD-", ::source_literals::str_city_view_imp_aqueduct_mod_sh.ptr(), true);
	wonder(0x18, "IMP-PlantSolar-", ::source_literals::str_city_view_imp_plantsolar_sh.ptr());
	wonder(0x11, "IMP-PlantHydro-", ::source_literals::str_city_view_imp_planthydro_sh.ptr());
	wonder(0x12, "IMP-PlantNuke-", ::source_literals::str_city_view_imp_plantnuke_sh.ptr());
	// The airport, by the screen player's era (not the city's owner's).
	{
		const int32_t b = building_of(c, l.depth, self, 0x1b);
		if (direct_at<aerial_view_claim_art>(c, l.depth, self, b, 0x1b)) {
			const bool industrial = player(c, u32(civ3::the_main_screen(c).screen_player().get())).era() < 3;
			const std::string name = std::string(buildings) + (industrial ? "IMP-Airport-IND" : "IMP-Airport-MOD");
			if (l.read(l.build(name + "-", tag))) l.copy_whole(*self.building_sprites()[u32(b)]);
			if (l.read(l.build(name, "_Sh.pcx"))) l.copy_whole(*self.building_shadows()[u32(b)]);
		}
	}
	wonder(0x3a, "SWON-Pentagon-", ::source_literals::str_city_view_swon_pentagon_sh.ptr());
	wonder(0x3c, "WON-Apollo-", ::source_literals::str_city_view_won_apollo_sh.ptr());
	wonder(0x2f, "WON-Dam-", ::source_literals::str_city_view_won_dam_sh.ptr());
	wonder(0x23, "WON-Oracle-", ::source_literals::str_city_view_won_oracle_sh.ptr());
	wonder(0x1e, "WON-Pyramid-", ::source_literals::str_city_view_won_pyramid_sh.ptr());
	wonder(0x1f, "WON-Gardens-", ::source_literals::str_city_view_won_gardens_sh.ptr());
	wonder(0x20, "WON-Colossus-", ::source_literals::str_city_view_won_colossus_sh.ptr());
	wonder(0x2d, "WON-TradingCo-", ::source_literals::str_city_view_won_tradingco_sh.ptr());
	wonder(0x28, "WON-SolarSys-", ::source_literals::str_city_view_won_solarsys_sh.ptr());
	wonder(0x24, "WON-GreatWall-", 0);
	// The trees by the walls, of the terrain, made where they are none.
	ensure(c, l.depth, self.pieces()[2]);
	ensure(c, l.depth, self.pieces()[3]);
	constexpr std::string_view letters[4] = {"G", "D", "T", "P"};
	const std::string trees =
	    std::string("art\\city view\\City Walls\\Wall5SML-") + std::string(terrain >= 0 && terrain < 4 ? letters[terrain] : letters[0]);
	if (l.read(l.build(trees, "Tree_Sh.pcx"))) l.copy_whole(*self.pieces()[3]);
	if (l.read(l.build(trees, "Tree.pcx"))) l.copy_whole(*self.pieces()[2]);
	l.finish();
}

void aerial_view_load_cultures(rc::Cpu& c, AerialView self) {
	Loader l(c, self, 0x4e8, 0x3c8, 0x4cc);
	const int32_t culture = self.culture();
	// Whether it is one of the five that have names. Its caller passes any
	// culture above -1 (0x0040cf53), and a scenario's RACE record may give
	// another, unchecked: the original then names the palace's and the
	// walls' files from a buffer nothing set, which loads none here
	// (docs/re/departures.md, "The City View's unnamed culture").
	const bool named = u32(culture) < 5;
	// The culture's column of each sheet.
	{
		const int32_t x = culture * 0x4c + 1;
		const Cell cells[] = {{3, x, 1, 0x4b, 0x6c}, {0xa, x, 0x6e, 0x4b, 0x6c}};
		sheet(l, ::source_literals::str_city_view_imp_cultures1.ptr(), ::source_literals::str_city_view_imp_cultures1_sh.ptr(), cells);
		const int32_t b = building_of(c, l.depth, self, 0x27);
		if (direct_at<aerial_view_claim_art>(c, l.depth, self, b, 0x27)) {
			if (l.read(::source_literals::str_city_view_won_cultures1.ptr())) l.copy(*self.building_sprites()[u32(b)], x, 1, 0x4b, 0x6c);
			if (l.read(::source_literals::str_city_view_won_cultures1_sh.ptr())) l.copy(*self.building_shadows()[u32(b)], x, 1, 0x4b, 0x6c);
		}
	}
	{
		const int32_t x = culture * 0x73 + 1;
		const auto one = [&](int32_t art, gaddr<const char> name, gaddr<const char> shadow, int32_t h) {
			const int32_t b = building_of(c, l.depth, self, art);
			if (!direct_at<aerial_view_claim_art>(c, l.depth, self, b, art)) return;
			if (l.read(name)) l.copy(*self.building_sprites()[u32(b)], x, 1, 0x70, h);
			if (l.read(shadow)) l.copy(*self.building_shadows()[u32(b)], x, 1, 0x70, h);
		};
		one(0x26, ::source_literals::str_city_view_won_cultures2_up.ptr(), ::source_literals::str_city_view_won_cultures2_up_sh.ptr(), 0x6c);
		one(0x31, ::source_literals::str_city_view_won_cultures2_down.ptr(), ::source_literals::str_city_view_won_cultures2_down_sh.ptr(), 0x7c);
	}
	// The palace and the second palace's art (building 0x4e's), by the
	// stage of the owner's palace: the cave before it has one.
	if (has_art(c, l.depth, self, 0)) {
		const auto palace = [&](Into into) {
			const auto slot = [&](int32_t b) -> Sprite { return *building_slot(self, into, b); };
			return std::pair{slot(0), slot(0x4e)};
		};
		if (owner_palace_stage(c, l.depth, self) < 1) {
			if (self.building_sprites()[0] && self.building_sprites()[0x4e]) {
				if (l.read(::source_literals::str_city_view_imp_palace_cave.ptr())) {
					const auto [first, second] = palace(Into::pictures);
					l.copy(first, 1, 1, 0x96, 0x6c);
					l.cut(second, 1, 0x6e, 0x4b, 0x6c);
				}
				if (l.read(::source_literals::str_city_view_imp_palace_cave_sh.ptr())) {
					const auto [first, second] = palace(Into::shadows);
					l.copy(first, 1, 1, 0x96, 0x6c);
					l.cut(second, 1, 0x6e, 0x4b, 0x6c);
				}
			}
		} else {
			const auto staged = [&](std::string_view suffix, Into into) {
				const std::string name = std::string(culture_names[culture]) + std::string(suffix);
				if (!l.read(l.build(".\\art\\city view\\Buildings\\Imp-Palace-", name))) return;
				const auto [first, second] = palace(into);
				l.copy(first, owner_palace_stage(c, l.depth, self) * 0x9a - 0x99, 1, 0x96, 0x6c);
				const int32_t x = owner_palace_stage(c, l.depth, self) * 0x4c - 0x4b;
				if (second) l.cut(second, x, 0x6e, 0x4b, 0x6c);
			};
			if (named) {
				staged(".pcx", Into::pictures);
				staged("_sh.pcx", Into::shadows);
			}
		}
	}
	{
		const int32_t x = culture * 0x9a + 1;
		const int32_t b = building_of(c, l.depth, self, 0x38);
		if (direct_at<aerial_view_claim_art>(c, l.depth, self, b, 0x38)) {
			if (l.read(::source_literals::str_city_view_swon_cultures4.ptr())) l.copy(*self.building_sprites()[u32(b)], x, 1, 0x96, 0x7c);
			if (l.read(::source_literals::str_city_view_swon_cultures4_sh.ptr())) l.copy(*self.building_shadows()[u32(b)], x, 1, 0x96, 0x7c);
		}
		const Cell cells[] = {{0x2b, x, 1, 0x96, 0x7c}, {0x29, x, 0x7e, 0x96, 0x7c}};
		sheet(l, ::source_literals::str_city_view_won_cultures4.ptr(), ::source_literals::str_city_view_won_cultures4_sh.ptr(), cells);
	}
	// The culture's walls: their pieces 5 to 13 (AerialView::pieces).
	if (named) {
		const std::string folder = std::string("art\\city view\\City Walls\\Wall") + std::string(culture_names[culture]);
		constexpr std::string_view parts[9] = {"0-Harb_Sh.pcx", "1-SML.pcx",    "1-SMLold.pcx", "2-Fort.pcx", "2-NOFort.pcx",
		                                       "3-Harb.pcx",    "3-NOHarb.pcx", "4-SML.pcx",    "4-SMLold.pcx"};
		for (uint32_t k = 0; k < 9; ++k)
			if (l.read(l.build(folder, parts[k]))) l.copy_whole(*self.pieces()[5 + k]);
	}
	l.finish();
}

} // namespace civ3::ui

CIV3_ADAPTER(aerial_view_pcx_read, civ3::ui::aerial_view_pcx_read);
CIV3_ADAPTER(aerial_view_resolve, civ3::ui::aerial_view_resolve);
CIV3_ADAPTER(aerial_view_load_background, civ3::ui::aerial_view_load_background);
CIV3_ADAPTER(aerial_view_load_terrain, civ3::ui::aerial_view_load_terrain);
CIV3_ADAPTER(aerial_view_load_roads, civ3::ui::aerial_view_load_roads);
CIV3_ADAPTER(aerial_view_load_buildings, civ3::ui::aerial_view_load_buildings);
CIV3_ADAPTER(aerial_view_load_walls, civ3::ui::aerial_view_load_walls);
CIV3_ADAPTER(aerial_view_load_harbor_towers, civ3::ui::aerial_view_load_harbor_towers);
CIV3_ADAPTER(aerial_view_load_wonders, civ3::ui::aerial_view_load_wonders);
CIV3_ADAPTER(aerial_view_load_cultures, civ3::ui::aerial_view_load_cultures);
