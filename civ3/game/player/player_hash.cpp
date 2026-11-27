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
constexpr int32_t none = -1;
// A new table's buckets, and the least the shrinking leaves.
constexpr int32_t first_buckets = 0x20, least_shrunk = 0x40;


PlayerHashBucket bucket(const Bytes& buckets, uint32_t i) {
	return buckets.at<PlayerHashBucket>(i * PlayerHash::bucket_size);
}

// Every bucket emptied: its value 0 and its key -1.
void empty(const PlayerHash& h) {
	h.count() = 0;
	for (int32_t i = 0; i < h.bucket_count(); ++i) {
		const PlayerHashBucket entry = bucket(Bytes(h.buckets().get()), static_cast<uint32_t>(i));
		entry.value() = 0;
		entry.key() = none;
	}
}

// A key put in with its value, through the table's slots as the original
// inlines it: the buckets allocated where there are none, grown where the
// table is too full, then the key's bucket or the first empty one after it,
// round to the start; a key there already is left as it is.
void insert(const PlayerHash& h, int32_t key, uint32_t value) {
	if (!h.buckets().get()) h.allocate_buckets();
	if (h.is_too_full()) h.grow_buckets();
	uint32_t i = h.bucket_for(key);
	const auto key_at = [&] { return bucket(Bytes(h.buckets().get()), i).key().get(); };
	for (int32_t k = key_at(); k != none; k = key_at()) {
		if (k == key) return;
		i = static_cast<int32_t>(i + 1) < h.bucket_count() ? i + 1 : 0;
	}
	const PlayerHashBucket entry = bucket(Bytes(h.buckets().get()), i);
	entry.value() = value;
	entry.key() = key;
	h.count() += 1;
}

// The buckets anew at a size, and the old ones' keys put back and freed.
void rehash(const PlayerHash& h, int32_t size) {
	const int32_t old_count = h.bucket_count();
	const Bytes old(h.buckets().get());
	h.bucket_count() = size;
	h.mask() = static_cast<uint32_t>(size - 1);
	h.buckets() = civ3::crt::operator_new(static_cast<uint32_t>(size) * PlayerHash::bucket_size);
	if (h.buckets().get()) empty(h);
	for (int32_t i = 0; i < old_count; ++i) {
		const PlayerHashBucket entry = bucket(old, static_cast<uint32_t>(i));
		const int32_t key = entry.key();
		if (key != none) insert(h, key, entry.value());
	}
	civ3::crt::operator_delete(old.ptr());
}

} // namespace

namespace civ3::player_hash {

// Its first 32 buckets, empty, the old ones freed.
void allocate(PlayerHash h) {
	h.bucket_count() = first_buckets;
	h.mask() = static_cast<uint32_t>(first_buckets - 1);
	if (h.buckets().get()) crt::operator_delete(h.buckets().get());
	h.buckets() = crt::operator_new(static_cast<uint32_t>(h.bucket_count()) * PlayerHash::bucket_size);
	if (h.buckets().get()) empty(h);
}

void grow(PlayerHash h) { rehash(h, static_cast<int32_t>(static_cast<uint32_t>(h.bucket_count()) * 2)); }

// Halved where it has 64 buckets or more, of which its keys fill half or
// less.
void shrink(PlayerHash h) {
	if (h.bucket_count() < least_shrunk) return;
	if (static_cast<int32_t>(static_cast<uint32_t>(h.count()) * 2) > h.bucket_count()) return;
	rehash(h, h.bucket_count() / 2);
}

} // namespace civ3::player_hash

namespace civ3::players {

// The table anew: for each great wonder of its government that it has and
// whose obsolete_by tech it does not know, the improvement it gives every
// city, and the one it gives its continent's, keyed by the landmass.
void recompute_auto_improvements(Player p) {
	const PlayerHash h = p.hash();
	if (h.buckets().get()) empty(h);
	const Ptr<biq::Building> buildings = the_scenario().buildings();
	for (int32_t b = 0; b < civ3::the_scenario().building_count(); ++b) {
		if (!(buildings[b].characteristics() & Building::wonder)) continue;
		if (buildings[b].gain_in_every_city() == -1 && buildings[b].gain_on_continent() == -1) continue;
		if (const int32_t gov = buildings[b].required_government(); gov != -1 && gov != p.government()) continue;
		if (const int32_t obsolete = buildings[b].obsolete_by(); obsolete != -1 && has_tech(p, obsolete))
			continue;
		const City city = find_city(the_city_list(), game::wonder_city(the_game(), b));
		if (!city || int32_t{city.owner()} != p.id()) continue;
		if (const int32_t gain = buildings[b].gain_in_every_city(); gain != -1) insert(h, gain, 0);
		if (buildings[b].gain_on_continent() == -1) continue;
		const Map map = the_map();
		const uint32_t index = (static_cast<uint32_t>(map.width() >> 1) * static_cast<uint32_t>(int32_t{city.y()}) + ((static_cast<uint32_t>(int32_t{city.x()}) & 0xFFFF) >> 1)) & 0xFFFF;
		const Tile tile = map::tile(map, static_cast<int32_t>(index));
		const int32_t gain = buildings[b].gain_on_continent();
		const int32_t landmass = tile.get_landmass();
		insert(h, static_cast<int32_t>(static_cast<uint32_t>(landmass + 1) * static_cast<uint32_t>(civ3::the_scenario().building_count()) + static_cast<uint32_t>(gain)), 0);
	}
}

} // namespace civ3::players

