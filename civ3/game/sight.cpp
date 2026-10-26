// What a player knows and sees of the map (civ3/include/civ3/game/sight.h,
// docs/re/players.md, "Sight"). The code is the same in both releases but
// for the registers and Steam's branch for hills in building_sees_tile,
// which ends as GOG's does.
//
// The original looks the tile up again for each of its reads and writes,
// as tile_at's index without a check; the redraws are the main screen's
// methods. A player's bit is its id modulo 32, as `shl` takes the count.

#include "civ3/game/sight.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/game/unit.h"
#include "civ3/override.h"

CIV3_RECOMPILED(main_screen_redraw_tile);
CIV3_RECOMPILED(main_screen_extend_dirty);
CIV3_RECOMPILED(advisor_close);
CIV3_RECOMPILED(unit_update_sight);
CIV3_RECOMPILED(message_log_refresh);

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
	return p.id() == Field<int32_t>(c.mem, civ3::globals::screen_player);
}

Tile tile_there(Cpu& c, int32_t x, int32_t y) {
	const Map map = civ3::the_map(c);
	const uint32_t index = (u32(map.width() >> 1) * u32(y) + ((u32(x) & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::direct<civ3::map::tile>(c, map, static_cast<int32_t>(index));
}

void redraw(Cpu& c, int32_t x, int32_t y) {
	civ3::call_method(c, civ3_main_screen_redraw_tile, civ3::globals::main_screen, {u32(x), u32(y)});
}

// What the player was last shown of the tile's overlays: as they are now.
void remember(Cpu& c, const Player& p, int32_t x, int32_t y) {
	const Tile t = tile_there(c, x, y);
	t.seen_overlays()[u32(p.id()) & 0xFF] = static_cast<uint8_t>(t.overlays_seen_by(c, 0));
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
	return static_cast<int32_t>(t.call_virtual(c, Tile::building_owner)) == p.id();
}

} // namespace

namespace civ3::players {

// For the main screen's player, a tile with a city, a goody hut, a camp, a
// road or a railroad marks the map for a redraw, and the tile is redrawn.
void reveal_tile(Cpu& c, Player p, int32_t x, int32_t y) {
	if (on_screen(c, p)) {
		const auto marks = [&] {
			if (direct<tile::has_city>(c, tile_there(c, x, y))) return true;
			for (const Tile::Slot has : {Tile::has_goody_hut, Tile::has_camp, Tile::has_road, Tile::has_railroad})
				if (tile_there(c, x, y).overlay(c, has, 0)) return true;
			return false;
		};
		if (marks()) Field<uint8_t>(c.mem, globals::map_redraw) = 1;
		redraw(c, x, y);
		call_method(c, civ3_main_screen_extend_dirty, globals::main_screen, {u32(x), u32(y)});
	}
	if (!(tile_there(c, x, y).explored() & bit(p))) {
		tile_there(c, x, y).explored() |= bit(p);
		++p.tiles_discovered();
		if (on_screen(c, p)) {
			Field<uint32_t>(c.mem, globals::map_view_flags) |= 1;
			for (const int32_t n : closing_counts)
				if (p.tiles_discovered() == n) call(c, civ3_advisor_close);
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
// original asks the terrain again for an outpost off mountains (Steam to
// tell hills, which it then treats as any other).
bool building_sees_tile(Cpu& c, Player p, int32_t x, int32_t y, bool radar_only) {
	constexpr uint32_t depth = 8;
	const gaddr<int32_t> dx(c.esp - 8), dy(c.esp - 4);
	for (int32_t n = 0; n < searched; ++n) {
		direct_at<map::neighbor_offset>(c, depth, n, dx, dy);
		const Map map = the_map(c);
		const uint32_t wraps = map.wrap_flags();
		const int32_t nx = wrapped(plus(Field<int32_t>(c.mem, dx.addr), x), wraps & Map::wraps_x, map.width());
		const int32_t ny = wrapped(plus(Field<int32_t>(c.mem, dy.addr), y), wraps & Map::wraps_y, map.height());
		if (nx < 0 || nx >= map.width() || ny < 0 || ny >= map.height()) continue;
		const Tile t = tile_there(c, nx, ny);
		if (n < within_2 && t.overlay(c, Tile::has_radar, 0) && owns_building(c, p, t)) return true;
		if (radar_only) continue;
		if (n < within_1 && (direct<tile::has_colony>(c, t) || t.overlay(c, Tile::has_airfield, 0)) &&
		    owns_building(c, p, t))
			return true;
		if (t.overlay(c, Tile::has_outpost, 0) && owns_building(c, p, t)) {
			if (t.terrain_of(c) == mountains) {
				if (n < within_3) return true;
			} else {
				t.terrain_of(c);
				if (n < within_2) return true;
			}
		}
	}
	return false;
}

// The unit list's slots and last are read again after each unit's sight,
// which can change them. Its callers read the upper half of edx: the
// slots, then the player's bit for the main screen's player, or what the
// redraw leaves.
void refresh_unit_sight(Cpu& c, Player p) {
	const IdList units = the_unit_list(c);
	for (int32_t i = 0; i <= units.last(); ++i) {
		c.edx = units.slots().get();
		const Unit u = find_unit(units, i);
		if (u && u.owner() == p.id()) call_method(c, civ3_unit_update_sight, u.addr, {0, 0, 0});
		c.edx = units.slots().get();
	}
	if (!on_screen(c, p)) return;
	c.edx = bit(p);
	if (the_game(c).player_bits() & bit(p)) call_method(c, civ3_message_log_refresh, globals::message_log);
}

} // namespace civ3::players

CIV3_ADAPTER(player_reveal_tile, civ3::players::reveal_tile);
CIV3_ADAPTER(player_see_by_units, civ3::players::see_by_units);
CIV3_ADAPTER(player_unsee_by_units, civ3::players::unsee_by_units);
CIV3_ADAPTER(player_see_by_buildings, civ3::players::see_by_buildings);
CIV3_ADAPTER(player_unsee_by_buildings, civ3::players::unsee_by_buildings);
CIV3_ADAPTER(player_see_by_territory, civ3::players::see_by_territory);
CIV3_ADAPTER(player_unsee_by_territory, civ3::players::unsee_by_territory);
CIV3_ADAPTER(player_see_by_air_recon, civ3::players::see_by_air_recon);
CIV3_ADAPTER(player_unsee_by_air_recon, civ3::players::unsee_by_air_recon);
CIV3_ADAPTER(player_set_radar_cover, civ3::players::set_radar_cover);
CIV3_ADAPTER(player_clear_radar_cover, civ3::players::clear_radar_cover);
CIV3_ADAPTER(player_building_sees_tile, civ3::players::building_sees_tile);
CIV3_ADAPTER(player_refresh_unit_sight, civ3::players::refresh_unit_sight);
