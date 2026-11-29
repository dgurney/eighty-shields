// The players' scan for an enemy near a tile, which the path search's
// movement cost calls for every tile it explores, and the memo of its
// work that one path search keeps (civ3/include/civ3/game/enemy_scan.h).

#include "civ3/game/enemy_scan.h"

#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"
#include "civ3/game/game.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/guest/override.h"
#include "platform/clock.h"
#include "platform/log.h"
#include "civ3/game/state.h"

#include <array>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace {

using civ3::Map;
using civ3::Player;
using civ3::Tile;
using civ3::players::EnemyScanMemo;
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

// What a scan holds still: its arguments but the centre, and what it reads of
// the map, the player and the game. The original reads the map's size and
// the player's id, bit and humanity each round; nothing in its loop writes
// them.
struct Scan {
	Player p;
	Map map;
	bool by_sight, at_war_only, at_peace_only, with_barbarians, camps_need_units;
	int32_t width, height;
	bool wraps_x, wraps_y;
	uint32_t id, bit;
	bool human;
};

Scan scan_of(Player p, bool by_sight, bool at_war_only, bool at_peace_only, bool with_barbarians, bool camps_need_units) {
	const Map map = civ3::the_map();
	const uint32_t id = static_cast<uint32_t>(p.id().get());
	const uint32_t bit = 1u << (id & 31);
	const bool human = civ3::the_game().human_players() & bit;
	return Scan{p, map, by_sight, at_war_only, at_peace_only, with_barbarians, camps_need_units, map.width(), map.height(),
	            (map.wrap_flags() & Map::wraps_x) != 0, (map.wrap_flags() & Map::wraps_y) != 0, id, bit, human};
}

// Whether the tile at (nx, ny), on the map and on the centre's landmass, holds
// an enemy the scan takes: the loop's body after its landmass test, which
// depends on nothing of the centre.
bool verdict(const Scan& s, uint32_t nx, uint32_t ny) {
	const Map& map = s.map;
	const uint32_t id = s.id, bit = s.bit;
	if (s.human && !(tile(map, nx, ny).explored() & bit)) return false;
	uint32_t owner;
	bool in_sight = !s.human;
	const auto x_at = static_cast<int32_t>(nx), y_at = static_cast<int32_t>(ny);
	if (s.human) {
		// The tile's sight, from tile_at's calls.
		const uint32_t v0 = tile(map, nx, ny).visible()[0];
		const uint32_t v1 = civ3::map::tile_at(x_at, y_at).visible()[1];
		const uint32_t v2 = civ3::map::tile_at(x_at, y_at).visible()[2];
		in_sight = (v0 | v1 | v2 | civ3::map::tile_at(x_at, y_at).visible_by_recon()) & bit;
	}
	if (in_sight) {
		const auto player = static_cast<int32_t>(id);
		owner = static_cast<uint32_t>(
			s.by_sight ? civ3::map::combat_occupier_at(x_at, y_at, player, true)
			           : civ3::map::occupier_at(x_at, y_at, player, true));
		if (owner == 0xFFFFFFFFu) return false;
	} else {
		owner = static_cast<uint32_t>(civ3::map::city_owner_at(x_at, y_at));
		if (owner == 0xFFFFFFFFu) owner = static_cast<uint32_t>(civ3::map::building_owner_at(x_at, y_at));
		if (owner == 0xFFFFFFFFu) {
			if (!has_camp(tile(map, nx, ny), id)) return false;
			owner = barbarians;
		}
	}
	if (owner == id) return false;
	if (s.at_war_only && !s.p.at_war()[owner]) return false;
	if (s.at_peace_only && s.p.at_war()[owner]) return false;
	if (!s.with_barbarians && owner == barbarians) return false;
	if (s.camps_need_units && owner == barbarians && has_camp(tile(map, nx, ny), barbarians) &&
	    civ3::map::count_units_at(x_at, y_at, barbarians, any, any, any) <= 1)
		return false;
	return true;
}

// The scan as the original makes it: the first `neighbours` tiles around
// (x, y) on its landmass, in neighbor_offset's order, up to the first whose
// verdict is yes. 1 if it finds one (its number in `found`), else the loop's
// counter with its low byte cleared (1 if the loop never ran, so 0).
uint32_t scan_in_full(const Scan& s, uint32_t x, uint32_t y, int32_t neighbours, civ3::gaddr<int32_t> found) {
	civ3::storage_t<int32_t> dx_storage{};
	const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage{};
	const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
	const Map& map = s.map;
	if (found) civ3::deref(found) = 0;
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
		if (!verdict(s, nx, ny)) continue;
		if (found) civ3::deref(found) = i;
		return 1;
	}
	return static_cast<uint32_t>(i) & 0xFFFFFF00u;
}

// neighbor_offset's offsets of the tiles a scan looks at, below the widest
// reach any scan asks for (0x51), filled once by the function itself in the
// order a scan asks for them.
struct Offset {
	int32_t dx, dy;
};
constexpr int32_t tabled_offsets = 0x51;
const std::array<Offset, tabled_offsets>& offsets() {
	static const std::array<Offset, tabled_offsets> table = [] {
		std::array<Offset, tabled_offsets> t{};
		civ3::storage_t<int32_t> dx_storage{};
		const civ3::Local<int32_t> dx = civ3::local_view<int32_t>(dx_storage);
		civ3::storage_t<int32_t> dy_storage{};
		const civ3::Local<int32_t> dy = civ3::local_view<int32_t>(dy_storage);
		for (int32_t n = 1; n < tabled_offsets; ++n) {
			civ3::map::neighbor_offset(n, dx.ptr(), dy.ptr());
			t[static_cast<size_t>(n)] = {dx.get(), dy.get()};
		}
		return t;
	}();
	return table;
}

uint32_t key_flags(const Scan& s) {
	return uint32_t{s.by_sight} | uint32_t{s.at_war_only} << 1 | uint32_t{s.at_peace_only} << 2 |
	       uint32_t{s.with_barbarians} << 3 | uint32_t{s.camps_need_units} << 4;
}

// The scan with the memo: a centre seen before in this search answers as it
// did; a new one walks its neighbours in the original's order, each tile's
// landmass and verdict asked once per search. `found` is always written.
uint32_t scan_remembered(EnemyScanMemo& m, const Scan& s, uint32_t x, uint32_t y, int32_t neighbours, int32_t& found) {
	const EnemyScanMemo::Key key{&s.p.native(), key_flags(s), neighbours};
	if (m.key != key) m.restart(key);
	const auto on_map = [&](uint32_t px, uint32_t py) {
		return static_cast<int32_t>(px) >= 0 && static_cast<int32_t>(px) < s.width && static_cast<int32_t>(py) >= 0 &&
		       static_cast<int32_t>(py) < s.height;
	};
	if (!on_map(x, y)) {
		civ3::storage_t<int32_t> found_storage{};
		const civ3::Local<int32_t> full_found = civ3::local_view<int32_t>(found_storage);
		const uint32_t word = scan_in_full(s, x, y, neighbours, full_found.ptr());
		found = full_found.get();
		return word;
	}
	// A place on the map, told apart from the other place a tile index can
	// stand for.
	const auto place = [&](uint32_t px, uint32_t py) { return py * static_cast<uint32_t>(s.width) + px; };
	const auto index = [&](uint32_t px, uint32_t py) {
		return static_cast<uint32_t>(civ3::map::tile_index(s.map, static_cast<int32_t>(px), static_cast<int32_t>(py)));
	};
	const uint32_t generation = m.generation;
	EnemyScanMemo::Entry& centre = m.entries[index(x, y)];
	if (centre.centre_generation == generation && centre.centre_place == place(x, y)) {
		found = centre.found;
		return centre.word;
	}
	const auto landmass_of = [&](uint32_t i) {
		EnemyScanMemo::Entry& e = m.entries[i];
		if (e.landmass_generation != generation) {
			e.landmass = landmass(civ3::map::tile(s.map, static_cast<int32_t>(i)));
			e.landmass_generation = generation;
		}
		return e.landmass;
	};
	const int16_t home = landmass_of(index(x, y));
	const std::array<Offset, tabled_offsets>& table = offsets();
	// Past the table, the function, from where the table leaves off.
	civ3::storage_t<int32_t> dx_storage = table[tabled_offsets - 1].dx;
	const civ3::Local<int32_t> far_dx = civ3::local_view<int32_t>(dx_storage);
	civ3::storage_t<int32_t> dy_storage = table[tabled_offsets - 1].dy;
	const civ3::Local<int32_t> far_dy = civ3::local_view<int32_t>(dy_storage);
	uint32_t word = 0;
	found = 0;
	int32_t i = 1;
	for (; i < neighbours; ++i) {
		int32_t dx, dy;
		if (i < tabled_offsets) {
			dx = table[static_cast<size_t>(i)].dx;
			dy = table[static_cast<size_t>(i)].dy;
		} else {
			civ3::map::neighbor_offset(i, far_dx.ptr(), far_dy.ptr());
			dx = far_dx.get();
			dy = far_dy.get();
		}
		const auto nx = static_cast<uint32_t>(
			civ3::map::wrap_coord(static_cast<int32_t>(x + static_cast<uint32_t>(dx)), s.width, s.wraps_x));
		const auto ny = static_cast<uint32_t>(
			civ3::map::wrap_coord(static_cast<int32_t>(y + static_cast<uint32_t>(dy)), s.height, s.wraps_y));
		if (!on_map(nx, ny)) continue;
		const uint32_t n = index(nx, ny);
		if (landmass_of(n) != home) continue;
		EnemyScanMemo::Entry& e = m.entries[n];
		if (e.verdict_generation != generation || e.verdict_place != place(nx, ny)) {
			e.verdict = verdict(s, nx, ny) ? EnemyScanMemo::yes : EnemyScanMemo::no;
			e.verdict_generation = generation;
			e.verdict_place = place(nx, ny);
		}
		if (e.verdict == EnemyScanMemo::yes) {
			found = i;
			word = 1;
			break;
		}
	}
	if (!word) word = static_cast<uint32_t>(i) & 0xFFFFFF00u;
	centre.centre_generation = generation;
	centre.centre_place = place(x, y);
	centre.word = word;
	centre.found = found;
	return word;
}

// Off, checked against the full scan, or trusted.
enum class Mode { off, check, on };
Mode mode() {
	static const Mode m = [] {
		const Mode usual = platform::clock::deterministic() ? Mode::check : Mode::on;
		const char* v = std::getenv("CIV3R_SCAN_MEMO");
		if (!v) return usual;
		if (std::strcmp(v, "off") == 0) {
			PLATFORM_INFO("CIV3R_SCAN_MEMO=off: the path search's enemy scans are made in full");
			return Mode::off;
		}
		if (std::strcmp(v, "check") == 0) {
			PLATFORM_INFO("CIV3R_SCAN_MEMO=check: the path search's remembered enemy scans are checked against full ones");
			return Mode::check;
		}
		if (std::strcmp(v, "on") == 0) {
			PLATFORM_INFO("CIV3R_SCAN_MEMO=on: the path search's remembered enemy scans are trusted");
			return Mode::on;
		}
		PLATFORM_WARN("CIV3R_SCAN_MEMO=%s is not off, check or on; ignored", v);
		return usual;
	}();
	return m;
}

// The installed memo, and one memo for each depth of searches inside
// searches, made on first use. The game runs on one thread.
EnemyScanMemo* installed = nullptr;
constexpr uint32_t depths = 4;
std::unique_ptr<EnemyScanMemo> memos[depths];
uint32_t depth = 0;

} // namespace

namespace civ3::players {

void EnemyScanMemo::restart(const Key& k) {
	key = k;
	if (++generation == 0) {
		std::memset(static_cast<void*>(entries), 0, sizeof entries);
		generation = 1;
	}
}

EnemyScanMemo::Scope::Scope() : previous(installed) {
	EnemyScanMemo* memo = nullptr;
	if (depth < depths && mode() != Mode::off) {
		std::unique_ptr<EnemyScanMemo>& slot = memos[depth];
		if (!slot) slot = std::make_unique<EnemyScanMemo>();
		memo = slot.get();
		memo->restart(memo->key);
	}
	++depth;
	installed = memo;
}

EnemyScanMemo::Scope::~Scope() {
	--depth;
	installed = previous;
}

uint32_t find_enemy_near_memo(Player p, uint32_t x, uint32_t y, bool by_sight, bool at_war_only, bool at_peace_only, bool with_barbarians, bool camps_need_units, int32_t neighbours, gaddr<int32_t> found) {
	const Scan s = scan_of(p, by_sight, at_war_only, at_peace_only, with_barbarians, camps_need_units);
	if (!installed) return scan_in_full(s, x, y, neighbours, found);
	int32_t remembered_found;
	const uint32_t word = scan_remembered(*installed, s, x, y, neighbours, remembered_found);
	if (mode() == Mode::check) {
		civ3::storage_t<int32_t> found_storage{};
		const civ3::Local<int32_t> full_found = civ3::local_view<int32_t>(found_storage);
		const uint32_t full = scan_in_full(s, x, y, neighbours, full_found.ptr());
		if (word != full || remembered_found != full_found.get())
			platform::fatal("enemy scan memo: at (%d, %d) for player %u (flags %#x, %d neighbours) remembered %#x found %d, "
			                "the full scan %#x found %d",
			                static_cast<int32_t>(x), static_cast<int32_t>(y), s.id, key_flags(s), neighbours, word,
			                remembered_found, full, full_found.get());
	}
	if (found) deref(found) = remembered_found;
	return word;
}

// Scan the first `neighbours` tiles around (x, y) on the same landmass for a qualifying enemy
// (0x00449810). Returns 1 if found (writing its index to `found`), else 0 in the low byte (high
// bytes preserve loop counter).
uint32_t find_enemy_near(Player p, uint32_t x, uint32_t y, bool by_sight, bool at_war_only, bool at_peace_only, bool with_barbarians, bool camps_need_units, int32_t neighbours, gaddr<int32_t> found) {
	return scan_in_full(scan_of(p, by_sight, at_war_only, at_peace_only, with_barbarians, camps_need_units), x, y, neighbours, found);
}

} // namespace civ3::players
