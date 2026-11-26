// The players' tables of the improvements their cities have without
// building them (civ3/include/civ3/game/player.h's PlayerHash): the
// table's allocation and its growth and shrinking, which put its keys back
// in, and the table filled from the great wonders a player has. The
// table's other slots (its destructor, whether it is too full or too empty,
// a key's first bucket) are #331's.

#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"

namespace {

using civ3::City;
using civ3::Bytes;
using civ3::Player;
using civ3::PlayerHash;
using civ3::PlayerHashBucket;
using civ3::biq::Building;
using rc::Cpu;

constexpr int32_t none = -1;
// A new table's buckets, and the least the shrinking leaves.
constexpr int32_t first_buckets = 0x20, least_shrunk = 0x40;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

PlayerHashBucket bucket(const Bytes& buckets, uint32_t i) {
	return buckets.at<PlayerHashBucket>(i * PlayerHash::bucket_size);
}

// Every bucket emptied: its value 0 and its key -1.
void empty(Cpu& c, const PlayerHash& h) {
	h.count() = 0;
	for (int32_t i = 0; i < h.bucket_count(); ++i) {
		const PlayerHashBucket entry = bucket(Bytes(c, h.buckets().get()), u32(i));
		entry.value() = 0;
		entry.key() = none;
	}
}

// A key put in with its value, through the table's slots as the original
// inlines it: the buckets allocated where there are none, grown where the
// table is too full, then the key's bucket or the first empty one after it,
// round to the start; a key there already is left as it is.
void insert(Cpu& c, const PlayerHash& h, int32_t key, uint32_t value) {
	if (!h.buckets().get()) h.allocate_buckets(c);
	if (h.is_too_full(c)) h.grow_buckets(c);
	uint32_t i = h.bucket_for(c, key);
	const auto key_at = [&] { return bucket(Bytes(c, h.buckets().get()), i).key().get(); };
	for (int32_t k = key_at(); k != none; k = key_at()) {
		if (k == key) return;
		i = static_cast<int32_t>(i + 1) < h.bucket_count() ? i + 1 : 0;
	}
	const PlayerHashBucket entry = bucket(Bytes(c, h.buckets().get()), i);
	entry.value() = value;
	entry.key() = key;
	h.count() += 1;
}

// The buckets anew at a size, and the old ones' keys put back and freed.
void rehash(Cpu& c, const PlayerHash& h, int32_t size) {
	const int32_t old_count = h.bucket_count();
	const Bytes old(c, h.buckets().get());
	h.bucket_count() = size;
	h.mask() = u32(size - 1);
	h.buckets() = civ3::direct<civ3::crt::operator_new>(c, u32(size) * PlayerHash::bucket_size);
	if (h.buckets().get()) empty(c, h);
	for (int32_t i = 0; i < old_count; ++i) {
		const PlayerHashBucket entry = bucket(old, u32(i));
		const int32_t key = entry.key();
		if (key != none) insert(c, h, key, entry.value());
	}
	civ3::direct<civ3::crt::operator_delete>(c, old.ptr());
}

} // namespace

namespace civ3::player_hash {

// Its first 32 buckets, empty, the old ones freed.
void allocate(rc::Cpu& c, PlayerHash h) {
	h.bucket_count() = first_buckets;
	h.mask() = u32(first_buckets - 1);
	if (h.buckets().get()) direct<crt::operator_delete>(c, h.buckets().get());
	h.buckets() = direct<crt::operator_new>(c, u32(h.bucket_count()) * PlayerHash::bucket_size);
	if (h.buckets().get()) empty(c, h);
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
	if (h.buckets().get()) empty(c, h);
	const Ptr<biq::Building> buildings = the_scenario(c).buildings();
	for (int32_t b = 0; b < civ3::the_scenario(c).building_count(); ++b) {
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
		const int32_t landmass = tile.get_landmass(c);
		insert(c, h, static_cast<int32_t>(u32(landmass + 1) * u32(civ3::the_scenario(c).building_count()) + u32(gain)), 0);
	}
}

} // namespace civ3::players

CIV3_ADAPTER(player_hash_allocate, civ3::player_hash::allocate);
CIV3_ADAPTER(player_hash_grow, civ3::player_hash::grow);
CIV3_ADAPTER(player_hash_shrink, civ3::player_hash::shrink);
CIV3_ADAPTER(player_recompute_auto_improvements, civ3::players::recompute_auto_improvements);
