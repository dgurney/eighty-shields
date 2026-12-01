// Continents (CONT records), landmass lists, and sorting.

#include "civ3/crt/runtime.h"
#include "civ3/net/state.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/map.h"
#include "civ3/game/tile.h"
#include "civ3/globals.h"
#include "civ3/exe_names.h"
#include "civ3/classes.h"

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

void release_slots(civ3::GameState& rules_state, IdList* list) {
	for (int32_t i = 0; i < list->capacity; ++i) {
		IdSlot* slot = &list->slots[i];
		slot->next_free = -1;
		if (civ3::IdItem* item = slot->item) civ3::id_list::deferred_delete(rules_state, item);
		slot->item = 0;
	}
}

void reset_counts(IdList* list) {
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
}

// The map's continents, new[]'s array of them.
Continent* new_continents(uint32_t count) { return civ3::crt::new_array<Continent>(count); }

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

// The vector deleting destructor, slot 0 of both its vtables: for `flags`
// bit 1 the array that it begins ended (each continent's destructor, from the
// last) and for bit 0 freed with its count; else the continent's own
// destructor and for bit 0 its free.
void civ3::Continent::vector_delete(uint32_t flags) {
	if (!(flags & 2)) {
		delete_object(flags);
		return;
	}
	if (flags & 1) crt::delete_array(this);
	else crt::destroy_array_elements(this);
}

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
	if (void* const block = crt::operator_new(sizeof(Continent))) item = new (block) Continent;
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

civ3::Continent* civ3::Map::add_continent(civ3::GameState& rules_state, Continent* from) {
	Map* map = this;
	LandmassList* list = &map->landmasses;
	if (!static_cast<uint32_t>(map->continent_count())) {
		if (list->slots) {
			reset_counts(list);
			release_slots(rules_state, list);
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

void civ3::Map::finish_continents(civ3::GameState& rules_state) {
	Map* map = this;
	map->make_continents(static_cast<int32_t>(map->continent_count()));
	IdList* list = &map->landmasses;
	uint32_t k = 0;
	for (int32_t i = 0; i <= list->last; ++i) {
		if (Continent* at = static_cast<Continent*>(list->object(i))) copy_landmass(&map->continents[static_cast<int32_t>(k++)], at);
	}
	reset_counts(list);
	if (list->slots) release_slots(rules_state, list);
}

void civ3::Map::finish_sorted_continents(civ3::GameState& rules_state) {
	Map* map = this;
	map->finish_continents(rules_state);
	map->MapBase::finish_sorted_continents(rules_state);
}

void civ3::MapBase::finish_sorted_continents(civ3::GameState&) {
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

