// What a player knows and sees of the map (civ3/include/civ3/game/sight.h).
//
// The original looks the tile up again for each of its reads and writes,
// as tile_at's index without a check; the redraws are the main screen's
// methods. A player's bit is its id modulo 32, as `shl` takes the count.

#include "civ3/ui/animator.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/sight.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"


namespace {

using civ3::Field;
using civ3::Map;
using civ3::Player;
using civ3::Tile;
using rc::Cpu;

// The terrain whose outposts see farther, and the counts of tiles explored
// at which the main screen's player's advisor closes.
constexpr int32_t mountains = 6;
constexpr int32_t closing_counts[] = {35, 55, 75};
// neighbor_offset's tiles around a tile: the ring of 1 (9 with the tile), of
// 2 (25), of 3 (49), and the last the building search looks at.
constexpr int32_t within_1 = 9, within_2 = 25, within_3 = 49, searched = 81;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
int32_t plus(int32_t a, int32_t b) { return static_cast<int32_t>(u32(a) + u32(b)); }

uint32_t bit(const Player& p) { return 1u << (u32(p.id()) & 31); }
bool on_screen(const Cpu& c, const Player& p) {
	return p.id() == civ3::the_main_screen(c).screen_player();
}

Tile tile_there(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}

void redraw(Cpu& c, int32_t x, int32_t y) {
	civ3::direct<civ3::ui::main_screen_redraw_tile>(c, civ3::the_main_screen(c), x, y);
}

// What the player was last shown of the tile's overlays: as they are now.
void remember(Cpu& c, const Player& p, int32_t x, int32_t y) {
	const Tile t = tile_there(c, x, y);
	t.seen_overlays()[u32(p.id()) & 0xFF] = static_cast<uint8_t>(t.get_overlays(c, 0));
}

// The setters set the player's bit of one word and reveal the tile, the
// clearers redraw it for the main screen's player, clear the bit and
// remember the overlays.
template <class Word> void see(Cpu& c, const Player& p, int32_t x, int32_t y, Word word) {
	word(tile_there(c, x, y)) |= bit(p);
	civ3::direct<civ3::players::reveal_tile>(c, p, x, y);
}
template <class Word> void unsee(Cpu& c, const Player& p, int32_t x, int32_t y, Word word) {
	if (on_screen(c, p)) redraw(c, x, y);
	word(tile_there(c, x, y)) &= ~bit(p);
	remember(c, p, x, y);
}

Field<uint32_t> by_units(const Tile& t) { return t.visible()[0]; }
Field<uint32_t> by_buildings(const Tile& t) { return t.visible()[1]; }
Field<uint32_t> by_territory(const Tile& t) { return t.visible()[2]; }
Field<uint32_t> by_air_recon(const Tile& t) { return t.visible_by_recon(); }

int32_t wrapped(int32_t v, bool wraps, int32_t size) {
	if (!wraps) return v;
	if (v < 0) return plus(size, v);
	return v >= size ? v - size : v;
}

bool owns_building(Cpu& c, const Player& p, const Tile& t) {
	return static_cast<int32_t>(t.building_owner(c)) == p.id();
}

} // namespace

namespace civ3::players {

// For the main screen's player, a tile with a city, a goody hut, a camp, a
// road or a railroad marks the map for a redraw, and the tile is redrawn.
void reveal_tile(Cpu& c, Player p, int32_t x, int32_t y) {
	if (on_screen(c, p)) {
		const auto marks = [&] {
			if (direct<tile::has_city>(c, tile_there(c, x, y))) return true;
			return tile_there(c, x, y).has_goody_hut(c, 0) || tile_there(c, x, y).has_camp(c, 0) ||
			       tile_there(c, x, y).has_road(c, 0) || tile_there(c, x, y).has_railroad(c, 0);
		};
		if (marks()) the_animator(c).map_redraw() = 1;
		redraw(c, x, y);
		civ3::direct<civ3::ui::main_screen_extend_dirty>(c, civ3::the_main_screen(c), x, y);
	}
	if (!(tile_there(c, x, y).explored() & bit(p))) {
		tile_there(c, x, y).explored() |= bit(p);
		++p.tiles_discovered();
		if (on_screen(c, p)) {
			the_main_screen(c).map_view_flags() |= 1;
			for (const int32_t n : closing_counts)
				if (p.tiles_discovered() == n) civ3::direct<civ3::game::advisor_close>(c);
		}
	}
	remember(c, p, x, y);
}

void see_by_units(Cpu& c, Player p, int32_t x, int32_t y) { see(c, p, x, y, by_units); }
void unsee_by_units(Cpu& c, Player p, int32_t x, int32_t y) { unsee(c, p, x, y, by_units); }
void see_by_buildings(Cpu& c, Player p, int32_t x, int32_t y) { see(c, p, x, y, by_buildings); }
void unsee_by_buildings(Cpu& c, Player p, int32_t x, int32_t y) { unsee(c, p, x, y, by_buildings); }
void see_by_territory(Cpu& c, Player p, int32_t x, int32_t y) { see(c, p, x, y, by_territory); }
void unsee_by_territory(Cpu& c, Player p, int32_t x, int32_t y) { unsee(c, p, x, y, by_territory); }
void see_by_air_recon(Cpu& c, Player p, int32_t x, int32_t y) { see(c, p, x, y, by_air_recon); }
void unsee_by_air_recon(Cpu& c, Player p, int32_t x, int32_t y) { unsee(c, p, x, y, by_air_recon); }

void set_radar_cover(Cpu& c, Player p, int32_t x, int32_t y) { tile_there(c, x, y).radar_cover() |= bit(p); }
void clear_radar_cover(Cpu& c, Player p, int32_t x, int32_t y) { tile_there(c, x, y).radar_cover() &= ~bit(p); }

// neighbor_offset's offsets are locals 8 and 4 below the entry esp. The
// original asks the terrain again for an outpost off mountains.
bool building_sees_tile(Cpu& c, Player p, int32_t x, int32_t y, bool radar_only) {
	constexpr uint32_t depth = 8;
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	for (int32_t n = 0; n < searched; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const Map map = the_map(c);
		const uint32_t wraps = map.wrap_flags();
		const int32_t nx = wrapped(plus(civ3::deref(c, dx), x), wraps & Map::wraps_x, map.width());
		const int32_t ny = wrapped(plus(civ3::deref(c, dy), y), wraps & Map::wraps_y, map.height());
		if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
		const Tile t = tile_there(c, nx, ny);
		if (n < within_2 && t.has_radar(c, 0) && owns_building(c, p, t)) return true;
		if (radar_only) continue;
		if (n < within_1 && (direct<tile::has_colony>(c, t) || t.has_airfield(c, 0)) &&
		    owns_building(c, p, t))
			return true;
		if (t.has_outpost(c, 0) && owns_building(c, p, t)) {
			if (t.terrain_type(c) == mountains) {
				if (n < within_3) return true;
			} else {
				t.terrain_type(c);
				if (n < within_2) return true;
			}
		}
	}
	return false;
}

// The unit list's slots and last are read again after each unit's sight,
// which can change them.
void refresh_unit_sight(Cpu& c, Player p) {
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (u && u.owner() == p.id()) civ3::direct<civ3::units::update_sight>(c, u, false,
			false, false);
	}
	if (!on_screen(c, p)) return;
	if (the_game(c).player_bits() & bit(p)) civ3::direct<civ3::ui::window_refresh>(c,
		civ3::the_main_gui(c).as<civ3::Form>());
}

} // namespace civ3::players

CIV3_ADAPTER(sight_reveal_tile, civ3::players::reveal_tile);
CIV3_ADAPTER(sight_see_by_units, civ3::players::see_by_units);
CIV3_ADAPTER(sight_unsee_by_units, civ3::players::unsee_by_units);
CIV3_ADAPTER(sight_see_by_buildings, civ3::players::see_by_buildings);
CIV3_ADAPTER(sight_unsee_by_buildings, civ3::players::unsee_by_buildings);
CIV3_ADAPTER(sight_see_by_territory, civ3::players::see_by_territory);
CIV3_ADAPTER(sight_unsee_by_territory, civ3::players::unsee_by_territory);
CIV3_ADAPTER(sight_see_by_air_recon, civ3::players::see_by_air_recon);
CIV3_ADAPTER(sight_unsee_by_air_recon, civ3::players::unsee_by_air_recon);
CIV3_ADAPTER(sight_set_radar_cover, civ3::players::set_radar_cover);
CIV3_ADAPTER(sight_clear_radar_cover, civ3::players::clear_radar_cover);
CIV3_ADAPTER(sight_building_sees_tile, civ3::players::building_sees_tile);
CIV3_ADAPTER(sight_refresh_unit_sight, civ3::players::refresh_unit_sight);
