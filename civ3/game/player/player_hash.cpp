// The players' tables of the improvements their cities have without
// building them (civ3/include/civ3/game/player.h's PlayerHash): allocation,
// growth and shrinking, and populating from the player's great wonders.

#include "civ3/game/scenario.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/biq/building.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/player.h"
#include "civ3/game/tile.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/game/state.h"

namespace {

using civ3::City;
using civ3::Player;
using civ3::PlayerHash;
using civ3::PlayerHashBucket;
using civ3::biq::Building;
constexpr int32_t none = -1;
// A new table's buckets, and the least the shrinking leaves.
constexpr int32_t first_buckets = 0x20, least_shrunk = 0x40;

// Every bucket emptied: its value 0 and its key -1.
void empty(PlayerHash* h) {
	h->count = 0;
	for (int32_t i = 0; i < h->bucket_count; ++i) {
		PlayerHashBucket* entry = &h->buckets[i];
		entry->value = 0;
		entry->key = none;
	}
}

// A key put in with its value, through the table's slots as the original
// inlines it: the buckets allocated where there are none, grown where the
// table is too full, then the key's bucket or the first empty one after it,
// round to the start; a key there already is left as it is.
void insert(PlayerHash* h, int32_t key, uint32_t value) {
	if (!h->buckets) h->allocate_buckets();
	if (h->is_too_full()) h->grow_buckets();
	uint32_t i = h->bucket_for(key);
	const auto key_at = [&] { return h->buckets[static_cast<int32_t>(i)].key; };
	for (int32_t k = key_at(); k != none; k = key_at()) {
		if (k == key) return;
		i = static_cast<int32_t>(i + 1) < h->bucket_count ? i + 1 : 0;
	}
	PlayerHashBucket* entry = &h->buckets[static_cast<int32_t>(i)];
	entry->value = value;
	entry->key = key;
	h->count += 1;
}

// The buckets anew at a size, and the old ones' keys put back and freed.
void rehash(PlayerHash* h, int32_t size) {
	const int32_t old_count = h->bucket_count;
	PlayerHashBucket* old = h->buckets;
	h->bucket_count = size;
	h->mask = static_cast<uint32_t>(size - 1);
	h->buckets = static_cast<PlayerHashBucket*>(civ3::crt::operator_new(static_cast<uint32_t>(size) * PlayerHash::bucket_size));
	if (h->buckets) empty(h);
	for (int32_t i = 0; i < old_count; ++i) {
		PlayerHashBucket* entry = &old[i];
		const int32_t key = entry->key;
		if (key != none) insert(h, key, entry->value);
	}
	civ3::crt::operator_delete(old);
}

} // namespace

// Its first 32 buckets, empty, the old ones freed.
void civ3::PlayerHash::allocate_buckets() {
	PlayerHash* h = this;
	h->bucket_count = first_buckets;
	h->mask = static_cast<uint32_t>(first_buckets - 1);
	if (h->buckets) crt::operator_delete(h->buckets);
	h->buckets = static_cast<PlayerHashBucket*>(crt::operator_new(static_cast<uint32_t>(h->bucket_count) * PlayerHash::bucket_size));
	if (h->buckets) empty(h);
}

void civ3::PlayerHash::grow_buckets() {
	PlayerHash* h = this;
	rehash(h, static_cast<int32_t>(static_cast<uint32_t>(h->bucket_count) * 2));
}

// Halved where it has 64 buckets or more, of which its keys fill half or
// less.
void civ3::PlayerHash::shrink() {
	PlayerHash* h = this;
	if (h->bucket_count < least_shrunk) return;
	if (static_cast<int32_t>(static_cast<uint32_t>(h->count) * 2) > h->bucket_count) return;
	rehash(h, h->bucket_count / 2);
}

// The table anew: for each great wonder of its government that it has and
// whose obsolete_by tech it does not know, the improvement it gives every
// city, and the one it gives its continent's, keyed by the landmass.
void civ3::Player::recompute_auto_improvements(civ3::GameState& rules_state) {
	Player* p = this;
	PlayerHash* h = &p->hash;
	if (h->buckets) empty(h);
	biq::Building* buildings = rules_state.scenario.buildings;
	for (int32_t b = 0; b < rules_state.scenario.building_count; ++b) {
		if (!(buildings[b].characteristics & Building::wonder)) continue;
		if (buildings[b].gain_in_every_city == -1 && buildings[b].gain_on_continent == -1) continue;
		if (const int32_t gov = buildings[b].required_government; gov != -1 && gov != p->government) continue;
		if (const int32_t obsolete = buildings[b].obsolete_by; obsolete != -1 && p->has_tech(rules_state, obsolete))
			continue;
		City* city = find_city(&rules_state.city_list, rules_state.game.wonder_city(b));
		if (!city || int32_t{city->owner} != p->id) continue;
		if (const int32_t gain = buildings[b].gain_in_every_city; gain != -1) insert(h, gain, 0);
		if (buildings[b].gain_on_continent == -1) continue;
		Map* map = &rules_state.scenario.map;
		const uint32_t index = (static_cast<uint32_t>(map->width >> 1) * static_cast<uint32_t>(int32_t{city->y}) + ((static_cast<uint32_t>(int32_t{city->x}) & 0xFFFF) >> 1)) & 0xFFFF;
		Tile* tile = map->tile(rules_state, static_cast<int32_t>(index));
		const int32_t gain = buildings[b].gain_on_continent;
		const int32_t landmass = tile->get_landmass();
		insert(h, static_cast<int32_t>(static_cast<uint32_t>(landmass + 1) * static_cast<uint32_t>(rules_state.scenario.building_count) + static_cast<uint32_t>(gain)), 0);
	}
}

