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
bool on_screen(const Player& p) {
	return p.id() == civ3::the_main_screen().screen_player();
}

Tile tile_there(int32_t x, int32_t y) {
	const Map map = civ3::the_map();
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::map::tile(map, static_cast<int32_t>(index));
}

void redraw(int32_t x, int32_t y) {
	civ3::ui::main_screen_redraw_tile(civ3::the_main_screen(), x, y);
}

// What the player was last shown of the tile's overlays: as they are now.
void remember(const Player& p, int32_t x, int32_t y) {
	const Tile t = tile_there(x, y);
	t.seen_overlays()[u32(p.id()) & 0xFF] = static_cast<uint8_t>(t.get_overlays(0));
}

// The setters set the player's bit of one word and reveal the tile, the
// clearers redraw it for the main screen's player, clear the bit and
// remember the overlays.
template <class Word> void see(const Player& p, int32_t x, int32_t y, Word word) {
	word(tile_there(x, y)) |= bit(p);
	civ3::players::reveal_tile(p, x, y);
}
template <class Word> void unsee(const Player& p, int32_t x, int32_t y, Word word) {
	if (on_screen(p)) redraw(x, y);
	word(tile_there(x, y)) &= ~bit(p);
	remember(p, x, y);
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

bool owns_building(const Player& p, const Tile& t) {
	return static_cast<int32_t>(t.building_owner()) == p.id();
}

} // namespace

namespace civ3::players {

// For the main screen's player, a tile with a city, a goody hut, a camp, a
// road or a railroad marks the map for a redraw, and the tile is redrawn.
void reveal_tile(Player p, int32_t x, int32_t y) {
	if (on_screen(p)) {
		const auto marks = [&] {
			if (tile::has_city(tile_there(x, y))) return true;
			return tile_there(x, y).has_goody_hut(0) || tile_there(x, y).has_camp(0) ||
			       tile_there(x, y).has_road(0) || tile_there(x, y).has_railroad(0);
		};
		if (marks()) the_animator().map_redraw() = 1;
		redraw(x, y);
		civ3::ui::main_screen_extend_dirty(civ3::the_main_screen(), x, y);
	}
	if (!(tile_there(x, y).explored() & bit(p))) {
		tile_there(x, y).explored() |= bit(p);
		++p.tiles_discovered();
		if (on_screen(p)) {
			the_main_screen().map_view_flags() |= 1;
			for (const int32_t n : closing_counts)
				if (p.tiles_discovered() == n) civ3::game::advisor_close();
		}
	}
	remember(p, x, y);
}

void see_by_units(Player p, int32_t x, int32_t y) { see(p, x, y, by_units); }
void unsee_by_units(Player p, int32_t x, int32_t y) { unsee(p, x, y, by_units); }
void see_by_buildings(Player p, int32_t x, int32_t y) { see(p, x, y, by_buildings); }
void unsee_by_buildings(Player p, int32_t x, int32_t y) { unsee(p, x, y, by_buildings); }
void see_by_territory(Player p, int32_t x, int32_t y) { see(p, x, y, by_territory); }
void unsee_by_territory(Player p, int32_t x, int32_t y) { unsee(p, x, y, by_territory); }
void see_by_air_recon(Player p, int32_t x, int32_t y) { see(p, x, y, by_air_recon); }
void unsee_by_air_recon(Player p, int32_t x, int32_t y) { unsee(p, x, y, by_air_recon); }

void set_radar_cover(Player p, int32_t x, int32_t y) { tile_there(x, y).radar_cover() |= bit(p); }
void clear_radar_cover(Player p, int32_t x, int32_t y) { tile_there(x, y).radar_cover() &= ~bit(p); }

// neighbor_offset's offsets are locals 8 and 4 below the entry esp. The
// original asks the terrain again for an outpost off mountains.
bool building_sees_tile(Player p, int32_t x, int32_t y, bool radar_only) {
	civ3::storage_t<int32_t> dy_storage{};
	civ3::storage_t<int32_t> dx_storage{};
	const gaddr<int32_t> dx = civ3::local_view<int32_t>(dx_storage).ptr(), dy = civ3::local_view<int32_t>(dy_storage).ptr();
	for (int32_t n = 0; n < searched; ++n) {
		map::neighbor_offset(n, dx, dy);
		const Map map = the_map();
		const uint32_t wraps = map.wrap_flags();
		const int32_t nx = wrapped(plus(civ3::deref(dx), x), wraps & Map::wraps_x, map.width());
		const int32_t ny = wrapped(plus(civ3::deref(dy), y), wraps & Map::wraps_y, map.height());
		if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
		const Tile t = tile_there(nx, ny);
		if (n < within_2 && t.has_radar(0) && owns_building(p, t)) return true;
		if (radar_only) continue;
		if (n < within_1 && (tile::has_colony(t) || t.has_airfield(0)) &&
		    owns_building(p, t))
			return true;
		if (t.has_outpost(0) && owns_building(p, t)) {
			if (t.terrain_type() == mountains) {
				if (n < within_3) return true;
			} else {
				t.terrain_type();
				if (n < within_2) return true;
			}
		}
	}
	return false;
}

// The unit list's slots and last are read again after each unit's sight,
// which can change them.
void refresh_unit_sight(Player p) {
	const IdList units = the_unit_list();
	for (int32_t i = 0; i <= units.last(); ++i) {
		const Unit u = find_unit(units, i);
		if (u && u.owner() == p.id()) civ3::units::update_sight(u, false, false, false);
	}
	if (!on_screen(p)) return;
	if (the_game().player_bits() & bit(p)) civ3::ui::window_refresh(civ3::the_main_gui().as<civ3::Form>());
}

} // namespace civ3::players

