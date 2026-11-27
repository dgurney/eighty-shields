// The players' scan for an enemy near a tile, which the path search's
// movement cost calls for every tile it explores (#63).

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"

namespace {

using civ3::Tile;
// dx and dy, which neighbor_offset writes, are in the frame, and the calls
// below them.
// What count_units_at takes for any unit kind.
constexpr int32_t any = -1;
constexpr uint32_t barbarians = 0;

// The tile at (x, y), as tile_at computes its index: the original inlines it.
Tile tile(const civ3::Map& map, uint32_t x, uint32_t y) {
	const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * y + ((x & 0xFFFF) >> 1)) & 0xFFFF;
	return civ3::map::tile(map, static_cast<int32_t>(index));
}

int16_t landmass(const Tile& t) { return static_cast<int16_t>(t.get_landmass()); }

bool has_camp(const Tile& t, uint32_t player) {
	return static_cast<uint8_t>(t.has_camp(player)) != 0;
}

} // namespace

// find_enemy_near(x, y, by_sight, at_war_only, at_peace_only, barbarians,
// camps_need_units, neighbours, int* found): whether a tile of the first
// `neighbours` around (x, y) (in neighbor_offset's order, (x, y) itself not
// among them), on the same landmass, is held by a player other than this one
// that the flags let count, and its index in `found`. A human player sees
// only the tiles it has explored, and on those it does not see now only
// cities, buildings and barbarian camps; the others see every unit,
// `by_sight` as their combat would. A camp counts with `camps_need_units`
// only where more than one unit holds it. The result is in al; the rest of
// eax is what the original leaves there.
uint32_t civ3::players::find_enemy_near(Player p, uint32_t x, uint32_t y, bool by_sight, bool at_war_only, bool at_peace_only, bool with_barbarians, bool camps_need_units, int32_t neighbours, gaddr<int32_t> found) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const civ3::Map map = civ3::the_map();
	const civ3::Game game = civ3::the_game();
	if (found) deref(found) = 0;
	const int16_t home = landmass(tile(map, x, y));
	int32_t i = 1;
	for (; i < neighbours; ++i) {
		civ3::map::neighbor_offset(i, dx.ptr(), dy.ptr());
		const auto nx = static_cast<uint32_t>(
			civ3::map::wrap_x(map, static_cast<int32_t>(x + static_cast<uint32_t>(dx.get()))));
		const auto ny = static_cast<uint32_t>(
			civ3::map::wrap_y(map, static_cast<int32_t>(y + static_cast<uint32_t>(dy.get()))));
		if (static_cast<int32_t>(nx) < 0 || static_cast<int32_t>(nx) >= map.width() || static_cast<int32_t>(ny) < 0 ||
		    static_cast<int32_t>(ny) >= map.height())
			continue;
		if (landmass(tile(map, nx, ny)) != home) continue;
		const uint32_t id = static_cast<uint32_t>(p.id().get());
		const uint32_t bit = 1u << (id & 31);
		const bool human = game.human_players() & bit;
		if (human && !(tile(map, nx, ny).explored() & bit)) continue;
		uint32_t owner;
		bool in_sight = !human;
		const auto x_at = static_cast<int32_t>(nx), y_at = static_cast<int32_t>(ny);
		if (human) {
			// The tile's sight, from tile_at's calls.
			const uint32_t v0 = tile(map, nx, ny).visible()[0];
			const uint32_t v1 = civ3::map::tile_at(x_at, y_at).visible()[1];
			const uint32_t v2 = civ3::map::tile_at(x_at, y_at).visible()[2];
			in_sight = (v0 | v1 | v2 | civ3::map::tile_at(x_at, y_at).visible_by_recon()) & bit;
		}
		if (in_sight) {
			const auto player = static_cast<int32_t>(id);
			owner = static_cast<uint32_t>(
				by_sight ? civ3::map::combat_occupier_at(x_at, y_at, player, true)
				         : civ3::map::occupier_at(x_at, y_at, player, true));
			if (owner == 0xFFFFFFFFu) continue;
		} else {
			owner = static_cast<uint32_t>(civ3::map::city_owner_at(x_at, y_at));
			if (owner == 0xFFFFFFFFu) owner = static_cast<uint32_t>(civ3::map::building_owner_at(x_at, y_at));
			if (owner == 0xFFFFFFFFu) {
				if (!has_camp(tile(map, nx, ny), id)) continue;
				owner = barbarians;
			}
		}
		if (owner == id) continue;
		if (at_war_only && !p.at_war()[owner]) continue;
		if (at_peace_only && p.at_war()[owner]) continue;
		if (!with_barbarians && owner == barbarians) continue;
		if (camps_need_units && owner == barbarians && has_camp(tile(map, nx, ny), barbarians) &&
		    civ3::map::count_units_at(x_at, y_at, barbarians, any, any, any) <= 1)
			continue;
		if (found) deref(found) = i;
		return 1;
	}
	// i, at the loop's end, or 1 if it never ran.
	return static_cast<uint32_t>(i) & 0xFFFFFF00u;
}

