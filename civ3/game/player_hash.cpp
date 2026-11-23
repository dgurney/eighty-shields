// The players' tables of the improvements their cities have without
// building them (civ3/include/civ3/game/player.h's PlayerHash): the
// table's allocation and its growth and shrinking, which put its keys back
// in, and the table filled from the great wonders a player has. The
// table's other slots (its destructor, whether it is too full or too empty,
// a key's first bucket) are #331's.

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/guest/override.h"

namespace {

using civ3::City;
using civ3::Field;
using civ3::Player;
using civ3::PlayerHash;
using civ3::biq::Building;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
// A new table's buckets, and the least the shrinking leaves.
constexpr int32_t first_buckets = 0x20, least_shrunk = 0x40;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t key_at(const Cpu& c, uint32_t buckets, uint32_t i) { return rc::rd32(c.mem, buckets + i * PlayerHash::bucket_size); }

// Every bucket emptied: its value 0 and its key -1.
void empty(Cpu& c, const PlayerHash& h) {
	h.count() = 0;
	for (int32_t i = 0; i < h.bucket_count(); ++i) {
		rc::wr32(c.mem, h.buckets() + u32(i) * PlayerHash::bucket_size + 4, 0);
		rc::wr32(c.mem, h.buckets() + u32(i) * PlayerHash::bucket_size, none);
	}
}

// A key put in with its value, through the table's slots as the original
// inlines it: the buckets allocated where there are none, grown where the
// table is too full, then the key's bucket or the first empty one after it,
// round to the start; a key there already is left as it is.
void insert(Cpu& c, const PlayerHash& h, int32_t key, uint32_t value) {
	if (!h.buckets()) h.call_virtual(c, PlayerHash::allocate);
	if (static_cast<uint8_t>(h.call_virtual(c, PlayerHash::too_full))) h.call_virtual(c, PlayerHash::grow);
	uint32_t i = h.call_virtual(c, PlayerHash::key_index, {u32(key)});
	for (uint32_t k = key_at(c, h.buckets(), i); k != none; k = key_at(c, h.buckets(), i)) {
		if (static_cast<int32_t>(k) == key) return;
		i = static_cast<int32_t>(i + 1) < h.bucket_count() ? i + 1 : 0;
	}
	rc::wr32(c.mem, h.buckets() + i * PlayerHash::bucket_size + 4, value);
	rc::wr32(c.mem, h.buckets() + i * PlayerHash::bucket_size, u32(key));
	h.count() += 1;
}

// The buckets anew at a size, and the old ones' keys put back and freed.
void rehash(Cpu& c, const PlayerHash& h, int32_t size) {
	const int32_t old_count = h.bucket_count();
	const uint32_t old = h.buckets();
	h.bucket_count() = size;
	h.mask() = u32(size - 1);
	h.buckets() = civ3::direct<civ3::crt::operator_new>(c, u32(size) * PlayerHash::bucket_size).addr;
	if (h.buckets()) empty(c, h);
	for (int32_t i = 0; i < old_count; ++i) {
		const uint32_t key = key_at(c, old, u32(i));
		if (key != none) insert(c, h, static_cast<int32_t>(key), rc::rd32(c.mem, old + u32(i) * PlayerHash::bucket_size + 4));
	}
	civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(old));
}

} // namespace

namespace civ3::player_hash {

// Its first 32 buckets, empty, the old ones freed.
void allocate(rc::Cpu& c, PlayerHash h) {
	h.bucket_count() = first_buckets;
	h.mask() = u32(first_buckets - 1);
	if (h.buckets()) direct<crt::operator_delete>(c, gaddr<void>(h.buckets()));
	h.buckets() = direct<crt::operator_new>(c, u32(h.bucket_count()) * PlayerHash::bucket_size).addr;
	if (h.buckets()) empty(c, h);
}

void grow(rc::Cpu& c, PlayerHash h) { rehash(c, h, static_cast<int32_t>(u32(h.bucket_count()) * 2)); }

// Halved where it has 64 buckets or more, of which its keys fill half or
// less.
void shrink(rc::Cpu& c, PlayerHash h) {
	if (h.bucket_count() < least_shrunk) return;
	if (static_cast<int32_t>(u32(h.count()) * 2) > h.bucket_count()) return;
	rehash(c, h, h.bucket_count() / 2);
}

} // namespace civ3::player_hash

namespace civ3::players {

// The table anew: for each great wonder of its government that it has and
// whose obsolete_by tech it does not know, the improvement it gives every
// city, and the one it gives its continent's, keyed by the landmass.
void recompute_auto_improvements(rc::Cpu& c, Player p) {
	const PlayerHash h = p.hash();
	if (h.buckets()) empty(c, h);
	const auto buildings = Ptr<Building>(c.mem, globals::scenario_buildings);
	for (int32_t b = 0; b < Field<int32_t>(c.mem, globals::scenario_building_count); ++b) {
		if (!(buildings[u32(b)].characteristics() & Building::wonder)) continue;
		if (buildings[u32(b)].gain_in_every_city() == -1 && buildings[u32(b)].gain_on_continent() == -1) continue;
		if (const int32_t gov = buildings[u32(b)].required_government(); gov != -1 && gov != p.government()) continue;
		if (const int32_t obsolete = buildings[u32(b)].obsolete_by(); obsolete != -1 && direct<has_tech>(c, p, obsolete))
			continue;
		const City city = find_city(the_city_list(c), direct<game::wonder_city>(c, the_game(c), b));
		if (!city || int32_t{city.owner()} != p.id()) continue;
		if (const int32_t gain = buildings[u32(b)].gain_in_every_city(); gain != -1) insert(c, h, gain, 0);
		if (buildings[u32(b)].gain_on_continent() == -1) continue;
		const Map map = the_map(c);
		const uint32_t index = (u32(map.width() >> 1) * u32(int32_t{city.y()}) + ((u32(int32_t{city.x()}) & 0xFFFF) >> 1)) & 0xFFFF;
		const Tile tile = direct<map::tile>(c, map, static_cast<int32_t>(index));
		const int32_t gain = buildings[u32(b)].gain_on_continent();
		const int32_t landmass = tile.landmass_of(c);
		insert(c, h, static_cast<int32_t>(u32(landmass + 1) * u32(Field<int32_t>(c.mem, globals::scenario_building_count)) + u32(gain)), 0);
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_hash_allocate, civ3::player_hash::allocate);
CIV3_ADAPTER(player_hash_grow, civ3::player_hash::grow);
CIV3_ADAPTER(player_hash_shrink, civ3::player_hash::shrink);
CIV3_ADAPTER(player_recompute_auto_improvements, civ3::players::recompute_auto_improvements);
