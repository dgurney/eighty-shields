// Continents (CONT records), landmass lists, and sorting.

#include "civ3/crt/runtime.h"
#include "civ3/net/state.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/continents.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/guest/global.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"

namespace {
namespace source_literals {

CIV3_STRING(str_cont, "CONT");

} // namespace source_literals
} // namespace

namespace {

using civ3::Continent;
using civ3::IdList;
using civ3::IdSlot;
using civ3::Map;
using civ3::Tile;

CIV3_GLOBAL(landmass_sort_map, landmass_sort_map, Map*);

constexpr int32_t first_capacity = 100;
constexpr uint32_t delete_array = 3;

void clear_slots(IdList* list) {
	for (int32_t i = 0; i < list->capacity; ++i) {
		list->slots[i].next_free = -1;
		list->slots[i].item = 0;
	}
}

void release_slots(IdList* list) {
	for (int32_t i = 0; i < list->capacity; ++i) {
		IdSlot* slot = &list->slots[i];
		slot->next_free = -1;
		if (civ3::IdItem* item = slot->item) item->deferred_delete();
		slot->item = 0;
	}
}

void reset_counts(IdList* list) {
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
}

// Header count preceding Continent[] allocations (new[] cookie).
struct ContinentArray {
	int32_t count;
	civ3::Continent first;
	CIV3_FIELDS(count, first)
};

Continent* new_continents(uint32_t count) {
	using namespace civ3;
	const auto block = crt::operator_new(count * sizeof(Continent) + offsetof(ContinentArray, first));
	if (!block) return nullptr;
	ContinentArray* array = static_cast<ContinentArray*>(block);
	array->count = static_cast<int32_t>(count);
	Continent* first = &array->first;
	crt::eh_vector_constructor_iterator(first, sizeof(Continent), static_cast<int32_t>(count), &continent::construct, &map_object::destruct);
	return first;
}

void copy_landmass(Continent* to, Continent* from) {
	to->tile_count = from->tile_count;
	to->is_land = from->is_land != 0 ? 1 : 0;
}

} // namespace

// A continent: its DataIO and list-item bases, land, no tiles, "CONT" and
// its block.
civ3::Continent::Continent() {
	is_land = 1;
	tile_count = 0;
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_cont.get()), true);
	set_block(this, civ3::continent_block);
}

namespace civ3::continent {

Continent* construct(Continent* self) { return new (self) Continent; }

} // namespace civ3::continent

void civ3::Continent::reset(int32_t water) {
	Continent* self = this;
	self->is_land = water == 0 ? 1 : 0;
	self->tile_count = 0;
}

// Reads fields byte-by-byte; defaults to land with 0 tiles if truncated.
int32_t civ3::Continent::read_biq(CrtFile* file) {
	Continent* self = this;
	uint32_t length_at{};
	crt::fread(&length_at, 4, 1, file);
	self->is_land = 1;
	self->tile_count = 0;
	uint32_t left = length_at;
	for (int32_t* field : {&self->is_land, &self->tile_count}) {
		if (left < 4) break;
		left -= crt::fread(field, 1, 4, file);
		length_at = left;
	}
	return crt::fseek(file, static_cast<int32_t>(left), 1);
}

namespace civ3::map_object {

void destruct(Continent* self) {
	civ3::engine::dataio_destruct(self);
}

Continent* scalar_deleting_destructor(Continent* self, uint32_t flags) {
	destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}

Continent* vector_deleting_destructor(Continent* self, uint32_t flags) {
	if (flags & 2) {
		crt::ArrayHeader* array = crt::array_header<Continent>(self);
		crt::eh_vector_destructor_iterator(self, sizeof(Continent), array->count, &map_object::destruct);
		if (flags & 1) crt::operator_delete(array);
		return reinterpret_cast<Continent*>(array);
	}
	destruct(self);
	if (flags & 1) crt::operator_delete(self);
	return self;
}

Continent* continent_item_delete(IdItem* item, uint32_t flags) {
	return vector_deleting_destructor(static_cast<Continent*>(item), flags);
}

Continent* item_delete(IdItem* item, uint32_t flags) {
	return scalar_deleting_destructor(static_cast<Continent*>(item), flags);
}

int32_t record_size(Continent* self) {
	return static_cast<int32_t>(civ3::engine::dataio_record_size(self));
}

} // namespace civ3::map_object

Continent* civ3::LandmassList::add(int32_t* id_out) {
	LandmassList* list = this;
	if (!list->slots) {
		list->capacity = first_capacity;
		list->slots = static_cast<civ3::IdSlot*>(crt::operator_new(static_cast<uint32_t>(first_capacity) * sizeof(IdSlot)));
		reset_counts(list);
		clear_slots(list);
	}
	const int32_t capacity = list->capacity;
	if (list->last == capacity - 1 && list->free_count == 0) {
		IdSlot* old = list->slots;
		list->capacity = capacity * 2;
		list->slots = static_cast<civ3::IdSlot*>(crt::operator_new(static_cast<uint32_t>(list->capacity) * sizeof(IdSlot)));
		for (int32_t i = 0; i < list->capacity; ++i) {
			IdSlot* slot = &list->slots[i];
			if (i < capacity) {
				IdSlot* from((old + i));
				slot->next_free = from->next_free;
				slot->item = from->item;
			} else {
				slot->next_free = -1;
				slot->item = nullptr;
			}
		}
		crt::operator_delete(old);
	}
	int32_t id;
	if (list->free_count > 0) {
		id = list->free_head;
		--list->free_count;
		list->free_head = list->slots[id].next_free;
	} else {
		id = ++list->last;
	}
	IdItem* item = nullptr;
	if (Continent* block{static_cast<Continent*>(crt::operator_new(sizeof(Continent)))})
		if (Continent* made = continent::construct(block))
			item = made;
	list->slots[id].item = item;
	list->slots[id].next_free = -1;
	if (id_out) (*id_out) = static_cast<uint32_t>(id);
	IdItem* held = list->slots[id].item;
	return static_cast<Continent*>(held);
}

void civ3::Map::make_continents(int32_t count) {
	Map* map = this;
	if (map->continents) {
		map->continents->delete_this(delete_array);
		map->continents = 0;
	}
	map->stored_continent_count = static_cast<uint16_t>(count);
	if (!static_cast<uint32_t>(map->continent_count())) return;
	const uint32_t n = static_cast<uint32_t>(map->continent_count());
	map->continents = new_continents(n);
}

void civ3::Map::clear_continents() {
	Map* map = this;
	map->make_continents(0);
	map->largest_sea = -1;
}

civ3::Continent* civ3::Map::add_continent(Continent* from) {
	Map* map = this;
	LandmassList* list = &map->landmasses;
	if (!static_cast<uint32_t>(map->continent_count())) {
		if (list->slots) {
			reset_counts(list);
			release_slots(list);
			crt::operator_delete(static_cast<void*>(list->slots));
			list->slots = 0;
		}
		list->capacity = 1;
		list->slots = static_cast<civ3::IdSlot*>(crt::operator_new(sizeof(IdSlot)));
		reset_counts(list);
		clear_slots(list);
	}
	Continent* made = list->add(static_cast<int32_t*>(nullptr));
	copy_landmass(made, from);
	return made;
}

void civ3::Map::finish_continents() {
	Map* map = this;
	map->make_continents(static_cast<int32_t>(map->continent_count()));
	IdList* list = &map->landmasses;
	uint32_t k = 0;
	for (int32_t i = 0; i <= list->last; ++i) {
		if (Continent* at = static_cast<Continent*>(list->object(i))) copy_landmass(&map->continents[static_cast<int32_t>(k++)], at);
	}
	reset_counts(list);
	if (list->slots) release_slots(list);
}

void civ3::Map::finish_sorted_continents() {
	Map* map = this;
	map->finish_continents();
	map->MapBase::finish_sorted_continents();
}

void civ3::MapBase::finish_sorted_continents() {
	Map* map = static_cast<civ3::Map*>(this);
	const auto count = [&] { return map->continent_count(); };
	int32_t* const order = static_cast<int32_t*>(crt::operator_new(static_cast<uint32_t>(count()) * 4));
	for (int32_t i = 0; i < count(); ++i) order[i] = i;
	landmass_sort_map() = map;
	crt::qsort(order, static_cast<uint32_t>(count()), 4, &map::compare_continents);
	map->reorder_continents(order);
	for (int32_t t = 0; t < int32_t{map->tile_count}; ++t) {
		for (int32_t j = 0; j < count(); ++j) {
			Tile* tile = map->tile_unchecked(t);
			const auto landmass = static_cast<int16_t>(tile->get_landmass());
			if (int32_t{landmass} != order[j]) continue;
			Tile* again = map->tile_unchecked(t);
			again->set_landmass(static_cast<uint32_t>(j));
			break;
		}
	}
	crt::operator_delete(order);
}

namespace civ3::map {

int32_t compare_continents(const void* a, const void* b) {
	const auto continent = [&](const void* number) {
		Map* map = landmass_sort_map();
		return map->continent((*static_cast<const int32_t*>(number)));
	};
	Continent* x = continent(a), *y = continent(b);
	if (y->is_land < x->is_land || (y->is_land == x->is_land && y->tile_count < x->tile_count)) return -1;
	if (y->is_land > x->is_land || (y->is_land == x->is_land && y->tile_count > x->tile_count)) return 1;
	return 0;
}

} // namespace civ3::map

void civ3::Map::reorder_continents(const int32_t* order) {
	Map* map = this;
	const auto count = [&] { return static_cast<int32_t>(map->continent_count()); };
	const uint32_t n = static_cast<uint32_t>(count());
	Continent* copy = new_continents(n);
	Continent* copies = copy;
	for (int32_t i = 0; i < count(); ++i)
		copy_landmass(&copies[i], map->continent(i));
	for (int32_t i = 0; i < count(); ++i) {
		copy_landmass(&map->continents[i], &copies[order[i]]);
		if (map->largest_sea == -1 && !map->continents[i].is_land) map->largest_sea = i;
	}
	if (copy) copy->delete_this(delete_array);
}

void civ3::Game::resize_continents(int32_t count) {
	Game* game = this;
	if (game->per_continent) {
		crt::operator_delete(static_cast<void*>(game->per_continent));
		game->per_continent = 0;
		game->continent_count = 0;
	}
	game->continent_count = count;
	if (count) game->per_continent = static_cast<int32_t*>(crt::operator_new(static_cast<uint32_t>(count) * 4));
	for (int32_t i = 0; i < count; ++i) game->per_continent[i] = 0;
}

