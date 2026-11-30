// The ends of the game's objects that the players, the game and the cities
// hold, and the players' arrays by record: the deleting destructors of
// their classes' vtables (slot 0: the destructor, then the object freed for
// flags bit 0), the destructors under them, the player's arrays allocated,
// cleared and freed, a date of a turn and an espionage constructed. The
// originals' exception registrations are omitted because guest C++ exceptions
// are never dispatched.

#include "civ3/engine/saved_fields.h"
#include "civ3/engine/state.h"
#include "civ3/raw.h"
#include "civ3/game/object_lifetimes.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/animation.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/hall_of_fame.h"
#include "civ3/game/unit.h"
#include "civ3/guest/override.h"
#include "civ3/guest/view.h"
#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/scenario.h"
#include "civ3/game/tile.h"
#include "civ3/guest/global.h"
#include "civ3/game/player.h"
#include "civ3/game/state.h"

#include <array>

namespace {

namespace source_literals {

CIV3_STRING(str_espn, "Espn");

} // namespace source_literals
} // namespace

namespace {

using civ3::Player;

void* new_block(uint32_t size) { return civ3::crt::operator_new(size); }

template <class P> struct pointee;
template <class T> struct pointee<T*> {
	using type = T;
};
// A pointer field set to a new block of `size` bytes, of the field's type.
template <class T> void allocate(T*& field, uint32_t size) {
	field = static_cast<T*>(new_block(size));
}

template <class T>
civ3::Word free_field(T*& field) {
	void* const block = field;
	// operator delete's eax, or the null block's 0.
	civ3::Word result = 0;
	if (block) {
		result = civ3::crt::operator_delete(block);
		field = nullptr;
	}
	return result;
}

// The deleting destructors free the object when bit 0 is set.
template <class V> void delete_if(V* self, uint32_t flags) {
	if (flags & 1) civ3::crt::operator_delete(self);
}

// An IdList's end (civ3/include/civ3/game/id_list.h): where it has slots, its last and free ones none and its count 0, each slot's id
// none and object deleted (its slot 0 with 1) and cleared, and the slots
// freed.
void id_list_end(civ3::IdList* list) {
	if (!list->slots) return;
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
	for (int32_t i = 0; i < list->capacity; ++i) {
		list->slots[i].next_free = -1;
		if (civ3::IdItem* object = list->slots[i].item) object->delete_with(1u);
		list->slots[i].item = 0;
	}
	civ3::crt::operator_delete(list->slots);
	list->slots = nullptr;
}

// A list of three-dword nodes emptied (civ3/game/diplomacy_deals.cpp's
// TripleList, and the like): each node deleted (its slot 0 with 1), the next
// read first, then its head, tail and count cleared.
void node_list_end(civ3::TripleList* list) {
	for (civ3::TripleNode* node = list->head; node;) {
		civ3::TripleNode* next = node->next;
		node->delete_with(1u);
		node = next;
	}
	list->head = nullptr;
	list->tail = nullptr;
	list->count = 0;
}

void release_array(auto& array) {
	if (!array) return;
	civ3::crt::operator_delete(array);
	array = nullptr;
}

std::array<int32_t**, 5> landmass_arrays(Player* p) {
	return {&p->unknown_1600, &p->unknown_1604, &p->unknown_1608, &p->unknown_160c, &p->cities_on_landmass};
}

} // namespace

using civ3::DataIO;
using civ3::Espionage;
using civ3::Game;
using civ3::Ring;
using civ3::TripleList;

// The list item base's deleting destructor (list_item_vtable), whose
// destructor does nothing else.
void civ3::IdItem::delete_with(uint32_t flags) {
	IdItem* self = this;
	delete_if(self, flags);
}
// A date of a turn: the DataIO, the date's vtable and its reset, then the
// turn's date.
civ3::Date* civ3::game::date_construct_turn(Date* date, int32_t turn) {
	new (date) Date;
	date->set_turn(turn);
	return date;
}
// The city's citizens' list (an IdList of its citizens) ended, and deleted.
void civ3::CitizensList::destruct() {
	CitizensList* self = this;
	id_list_end(self);
}
void civ3::CitizensList::delete_with(uint32_t flags) {
	CitizensList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
// A citizen's list item's slot 0: the citizen's deleting destructor, from the
// item 0x1c into it.
void civ3::Citizen::delete_with(uint32_t flags) {
	IdItem* part = this;
	Citizen::from_list_item(part)->delete_this(flags);
}
// A citizen's destructor: its vtables, its item's as it ends, then the
// DataIO's.
uint32_t civ3::Citizen::destruct() {
	Citizen* self = this;
	return (civ3::engine::dataio_destruct(self), 0u);
}
civ3::DataIO* civ3::Citizen::delete_this(uint32_t flags) {
	Citizen* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// A city's buildings' record: its block freed, then the DataIO's
// destructor.
civ3::Word civ3::CityBuildings::destruct() {
	CityBuildings* self = this;
	const civ3::Word result = free_field(self->entries);
	engine::dataio_destruct(self);
	return result;
}
civ3::DataIO* civ3::CityBuildings::delete_this(uint32_t flags) {
	CityBuildings* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// A city's population's record: the DataIO's destructor; its size and write
// with its block, the two dwords at 0x1c, set first.
uint32_t civ3::CityPopulation::destruct() {
	CityPopulation* self = this;
	engine::dataio_destruct(self);
	return 0u;
}
uint32_t civ3::CityPopulation::record_size() {
	civ3::CityPopulation* p = this;
	p->set_block(p, civ3::city_population_block);
	return civ3::engine::dataio_record_size(p);
}
uint32_t civ3::CityPopulation::write(void* a0) {
	civ3::CityPopulation* p = this;
	void* const bytes = a0;
	return civ3::write_saved_record(p, p, civ3::city_population_block, civ3::raw_bytes(bytes));
}
civ3::DataIO* civ3::CityPopulation::delete_this(uint32_t flags) {
	CityPopulation* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// The game's lists by id (cities, colonies, airbases, radar towers,
// outposts, victory locations, units) deleted, each an IdList of its own
// vtable; the tiles' units' list's block freed.
void civ3::CityIdList::delete_with(uint32_t flags) {
	CityIdList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
void civ3::ColonyIdList::delete_with(uint32_t flags) {
	ColonyIdList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
void civ3::AirbaseIdList::delete_with(uint32_t flags) {
	AirbaseIdList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
void civ3::OutpostIdList::delete_with(uint32_t flags) {
	OutpostIdList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
void civ3::RadarTowerIdList::delete_with(uint32_t flags) {
	RadarTowerIdList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
void civ3::VictoryLocationIdList::delete_with(uint32_t flags) {
	VictoryLocationIdList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
void civ3::UnitList::delete_with(uint32_t flags) {
	UnitList* self = this;
	id_list_end(self);
	delete_if(self, flags);
}
civ3::TileUnits* civ3::TileUnits::delete_with(uint32_t flags) {
	TileUnits* self = this;
	if (self->slots) civ3::crt::operator_delete(self->slots);
	self->slots = nullptr;
	delete_if(self, flags);
	return self;
}
// The exit's destroyers of the game's lists by id (civ3/game/game_statics.cpp
// constructs them): each list's end on its global, and the tiles' units'
// block freed. What they leave in eax no caller reads.
void civ3::game::city_list_destroy() {
	id_list_end(&the_city_list());
	return;
}
void civ3::game::colony_list_destroy() {
	id_list_end(&civ3::the_colony_list());
	return;
}
void civ3::game::airbase_list_destroy() {
	id_list_end(&civ3::the_airbase_list());
	return;
}
void civ3::game::radar_tower_list_destroy() {
	id_list_end(&civ3::the_radar_tower_list());
	return;
}
void civ3::game::outpost_list_destroy() {
	id_list_end(&civ3::the_outpost_list());
	return;
}
void civ3::game::victory_location_list_destroy() {
	id_list_end(&civ3::the_victory_location_list());
	return;
}
void civ3::game::unit_list_destroy() {
	id_list_end(&the_unit_list());
	return;
}
void civ3::game::tile_units_destroy() {
	TileUnits* self = &the_tile_units();
	if (self->slots) civ3::crt::operator_delete(self->slots);
	self->slots = nullptr;
	return;
}
// The players' array, each element's destructor through the C runtime's
// iterator, and the game's and the renderer's destructors on their globals.
void civ3::game::players_destroy() {
	civ3::crt::eh_vector_destructor_iterator(&the_players(), sizeof(Player), Player::count, &players::destruct);
	return;
}
civ3::Word civ3::game::game_destroy() { return the_game().destruct(); }
uint32_t civ3::game::opengl_renderer_destroy() { return (civ3::engine::opengl_destruct(&civ3::the_line_renderer()), 0u); }
// The game's base class's destructor: its arrays by continent (with their
// count), tech and building freed, the rest of its arrays, then its date's,
// plague's and its records' DataIO destructors. The game's own destructor
// (0x00539860) is the same code.
namespace {
civ3::Word destruct_game_base(Game* g) {
	if (g->per_continent) {
		civ3::crt::operator_delete(g->per_continent);
		g->per_continent = nullptr;
		g->continent_count = 0;
	}
	free_field(g->per_tech_1);
	free_field(g->wonder_cities);
	const civ3::Word wonders_result = free_field(g->wonders_built);
	const bool has_kinds = g->building_kinds || g->building_kinds_often
		|| g->unit_type_kinds || g->unit_type_kinds_often || g->tech_kinds;
	g->free_kind_arrays();
	civ3::Plague* plague = &g->plague;
	civ3::engine::dataio_destruct(&plague->checked);
	civ3::engine::dataio_destruct(&plague->start);
	civ3::engine::dataio_destruct(plague);
	civ3::engine::dataio_destruct(&g->date);
	civ3::engine::dataio_destruct(g);
	return has_kinds ? civ3::Word(0u) : wonders_result;
}
} // namespace
civ3::Word civ3::Game::base_destruct() {
	Game* self = this;
	return destruct_game_base(self);
}
civ3::Word civ3::Game::destruct() {
	Game* self = this;
	return destruct_game_base(self);
}
civ3::DataIO* civ3::GameBase::delete_this(uint32_t flags) {
	Game* self = static_cast<civ3::Game*>(this);
	self->base_destruct();
	delete_if(self, flags);
	return self;
}
civ3::DataIO* civ3::Game::delete_this(uint32_t flags) {
	Game* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// A player's table of improvements without building them, as its base
// class: its buckets freed.
civ3::PlayerHash* civ3::PlayerHash::base_delete_with(uint32_t flags) {
	PlayerHash* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// A player's culture: the DataIO's destructor.
uint32_t civ3::Culture::destruct() {
	Culture* self = this;
	engine::dataio_destruct(self);
	return 0u;
}
civ3::DataIO* civ3::Culture::delete_this(uint32_t flags) {
	Culture* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// The DataIO base's deleting destructor (dataio_vtable's slot 0).
civ3::DataIO* civ3::game::dataio_delete(DataIO* self, uint32_t flags) {
	engine::dataio_destruct(self);
	delete_if(self, flags);
	return self;
}
// A player's table of improvements without building them: its destructor
// leaves it its base's, its buckets freed; and its deleting destructor.
civ3::Word civ3::PlayerHash::destruct() {
	PlayerHash* self = this;
	void* const buckets = self->buckets;
	const civ3::Word result = buckets ? crt::operator_delete(buckets) : civ3::Word(0);
	self->buckets = 0;
	return result;
}
civ3::PlayerHash* civ3::PlayerHash::delete_with(uint32_t flags) {
	PlayerHash* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// A player's espionage: its base's vtable, then the DataIO's destructor;
// and its deleting destructor, which its two kinds' vtables share.
uint32_t civ3::Espionage::destruct() {
	Espionage* self = this;
	engine::dataio_destruct(self);
	return 0u;
}
civ3::DataIO* civ3::Espionage::delete_this(uint32_t flags) {
	Espionage* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
// The table's fill: too full for more than half its buckets' count of
// keys, too sparse past 64 buckets for fewer than a sixteenth of them; and
// a key's bucket, by the mask of the buckets' count less one.
uint32_t civ3::game::player_hash_too_full(PlayerHash* self) {
	const uint32_t twice = 2 * static_cast<uint32_t>(self->count);
	const bool full = static_cast<int32_t>(twice) > self->bucket_count;
	return (twice & ~0xffu) | static_cast<uint32_t>(full);
}
uint32_t civ3::PlayerHash::too_sparse() {
	PlayerHash* self = this;
	const int32_t buckets = self->bucket_count;
	if (buckets <= 64) return 0;
	const uint32_t scaled = static_cast<uint32_t>(self->count) << 4;
	return static_cast<int32_t>(scaled) < buckets;
}
uint32_t civ3::PlayerHash::bucket_for(int32_t a0) {
	PlayerHash* self = this;
	uint32_t key = static_cast<uint32_t>(a0);
	return self->mask & key;
}
// The city base's destructor: its vtables the base's, its animation's end,
// its CTPG's DataIO, its timers' storage freed, its date's and bitmaps'
// DataIOs, its population's, its citizens' list ended (each citizen
// deleted), its buildings' entries freed and their DataIO's, then its own,
// its item's vtable the list item's.
civ3::Word civ3::City::base_destruct() {
	civ3::City* city = this;
	civ3::engine::animation_destruct(&city->animation);
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(&city->ctpg));
	civ3::crt::operator_delete(city->timers());
	city->timers() = 0;
	city->timers_last() = 0;
	city->timers_end() = 0;
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(&city->founded));
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(&city->improvements_too));
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(&city->improvements));
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(&city->population));
	id_list_end(&city->citizens);
	civ3::CityBuildings* buildings = &city->buildings;
	const civ3::Word result = free_field(buildings->entries);
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(buildings));
	engine::dataio_destruct(city);
	return result;
}
civ3::DataIO* civ3::CityBase::delete_this(uint32_t flags) {
	City* self = static_cast<civ3::City*>(this);
	self->base_destruct();
	delete_if(self, flags);
	return self;
}
// The city's destructor: its vtables the city's, then the base's; its
// deleting destructor, and its list item's (0x1c into it). A unit's list
// item's is the unit's deleting destructor the same way.
civ3::Word civ3::City::destruct() {
	civ3::City* city = this;
	return city->base_destruct();
}
civ3::DataIO* civ3::City::delete_this(uint32_t flags) {
	City* self = this;
	self->destruct();
	delete_if(self, flags);
	return self;
}
void civ3::City::delete_with(uint32_t flags) {
	IdItem* part = this;
	City::from_list_item(part)->delete_this(flags);
}
void civ3::Unit::delete_with(uint32_t flags) {
	IdItem* part = this;
	static_cast<Unit*>(part)->delete_this(flags);
}
// The player's base class's destructor: its arrays freed, its table's
// buckets, its lists' of three kinds by their destructor, the ring's fields
// cleared, its espionages' and culture's DataIO* destructors, then its own.
// The player's own destructor (0x005399b0) is the same code.
namespace {
uint32_t destruct_player_base(Player* p) {
	p->free_arrays();
	p->free_landmass_arrays();
	if (p->hash.buckets) civ3::crt::operator_delete(p->hash.buckets);
	p->hash.buckets = 0;
	const auto lists = [&](civ3::TripleList* at) {
		civ3::crt::eh_vector_destructor_iterator(at, uint32_t{sizeof(TripleList)}, int32_t{Player::count}, &civ3::triple_list::destruct);
	};
	lists(&p->lists_1ed0[0]);
	lists(&p->hotseat_offers[0]);
	Ring* ring = &p->research_goals;
	ring->start = 0;
	ring->count = 0;
	ring->changed = 0;
	for (uint32_t k = 2; k-- > 0;) {
		civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(p->espionage_record(static_cast<int32_t>(k))));
	}
	civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(&p->culture));
	lists(&p->lists[0]);
	return (civ3::engine::dataio_destruct(static_cast<civ3::DataIO*>(p)), 0u);
}
} // namespace
uint32_t civ3::Player::destruct_base() {
	Player* self = this;
	return destruct_player_base(self);
}
uint32_t civ3::players::destruct(Player* self) { return destruct_player_base(self); }

civ3::DataIO* civ3::PlayerBase::delete_this(uint32_t flags) {
	Player* self = static_cast<civ3::Player*>(this);
	self->destruct_base();
	delete_if(self, flags);
	return self;
}

civ3::DataIO* civ3::Player::delete_this(uint32_t flags) {
	Player* self = this;
	players::destruct(self);
	delete_if(self, flags);
	return self;
}

// The deleting destructors of a deal's node and list (triple_list's).
void civ3::TripleNode::delete_with(uint32_t flags) {
	TripleNode* self = this;
	delete_if(self, flags);
}
civ3::TripleList* civ3::TripleList::delete_with(uint32_t flags) {
	TripleList* self = this;
	node_list_end(self);
	delete_if(self, flags);
	return self;
}
// An espionage of a kind (1 the diplomat's, 2 the spy's): the DataIO, the
// base's vtable, no owner, its kind, "ESPN" and its block, 0x1c to 0x3b.
civ3::Espionage::Espionage(int32_t kind) {
	owner = -1;
	this->kind = kind;
	fourcc = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_espn.get()), true);
	set_block(this, civ3::espionage_block);
}
civ3::DiplomatEspionage::DiplomatEspionage() : Espionage(1) {}
civ3::SpyEspionage::SpyEspionage() : Espionage(2) {}
civ3::Espionage* civ3::game::espionage_construct(Espionage* e, int32_t kind) { return new (e) Espionage(kind); }

void civ3::Player::free_arrays() {
	Player* p = this;
	release_array(p->building_counts);
	release_array(p->improvements_ordered);
	release_array(p->improvement_weights);
	release_array(p->small_wonder_cities);
	release_array(p->small_wonders_announced);
	release_array(p->unit_type_counts);
	release_array(p->units_ordered);
	release_array(p->unit_weights);
	release_array(p->spaceship_parts);
	release_array(p->unknown_1614);
	release_array(p->spare_resources);
	p->arrays_allocated = 0;
}

// Its arrays by record, unfilled but for the resources' trades, each of the
// three bytes 0, 0, 1 (a trade with none of its own); none for a count of
// none, and the trades' none where the allocation failed.
void civ3::Player::allocate_arrays() {
	Player* p = this;
	Scenario* scenario = &the_scenario();
	if (const int32_t n = scenario->building_count) {
		allocate(p->building_counts, static_cast<uint32_t>(n) * 2);
		allocate(p->improvements_ordered, static_cast<uint32_t>(scenario->building_count) * 2);
		allocate(p->improvement_weights, static_cast<uint32_t>(scenario->building_count) * 2);
		allocate(p->small_wonder_cities, static_cast<uint32_t>(scenario->building_count) * 4);
		allocate(p->small_wonders_announced, static_cast<uint32_t>(scenario->building_count));
	}
	if (scenario->unit_type_count) {
		allocate(p->unit_type_counts, static_cast<uint32_t>(scenario->unit_type_count) * 2);
		allocate(p->units_ordered, static_cast<uint32_t>(scenario->unit_type_count) * 2);
		allocate(p->unit_weights, static_cast<uint32_t>(scenario->unit_type_count) * 2);
	}
	if (const int32_t n = scenario->rules.spaceship_part_count) allocate(p->spaceship_parts, static_cast<uint32_t>(n) * 2);
	if (const int32_t goods = scenario->resource_count) {
		const uint32_t entries = static_cast<uint32_t>(goods) * Player::count;
		uint8_t* const trades = static_cast<uint8_t*>(new_block(entries * 3));
		if (trades && static_cast<int32_t>(entries - 1) >= 0) {
			auto&& trade = trades;
			for (uint32_t i = 0; i < entries; ++i) {
				trade[static_cast<int32_t>(3 * i)] = 0;
				trade[static_cast<int32_t>(3 * i + 1)] = 0;
				trade[static_cast<int32_t>(3 * i + 2)] = 1;
			}
		}
		p->unknown_1614 = trades;
		allocate(p->spare_resources, static_cast<uint32_t>(scenario->resource_count));
	}
	p->arrays_allocated = 1;
}

// Its arrays emptied: counts, orders and weights 0, the small wonders' cities
// none, the resources' trades and spares 0.
void civ3::Player::clear_arrays() {
	Player* p = this;
	Scenario* scenario = &the_scenario();
	for (int32_t b = 0; b < scenario->building_count; ++b) {
		p->building_counts[b] = 0;
		p->improvements_ordered[b] = 0;
		p->improvement_weights[b] = 0;
		p->small_wonder_cities[b] = -1;
		p->small_wonders_announced[b] = 0;
	}
	for (int32_t t = 0; t < scenario->unit_type_count; ++t) {
		p->unit_type_counts[t] = 0;
		p->units_ordered[t] = 0;
		p->unit_weights[t] = 0;
	}
	for (int32_t k = 0; k < scenario->rules.spaceship_part_count; ++k) p->spaceship_parts[k] = 0;
	for (int32_t g = 0; g < scenario->resource_count; ++g) {
		for (uint32_t q = 0; q < Player::count; ++q) {
			const uint32_t at = (static_cast<uint32_t>(g) * Player::count + q) * 3;
			p->unknown_1614[static_cast<int32_t>(at + 1)] = 0;
			p->unknown_1614[static_cast<int32_t>(at)] = 0;
			p->unknown_1614[static_cast<int32_t>(at + 2)] = 0;
		}
		p->spare_resources[g] = 0;
	}
}

// Its five arrays by landmass, of `count` dwords each, unfilled; none for
// none.
void civ3::Player::allocate_landmass_arrays(int32_t count) {
	Player* p = this;
	p->landmass_count = count;
	if (count == 0) return;
	for (int32_t** array : landmass_arrays(p)) allocate(*array, static_cast<uint32_t>(count) * sizeof(int32_t));
}

void civ3::Player::free_landmass_arrays() {
	Player* p = this;
	for (int32_t** array : landmass_arrays(p)) release_array(*array);
	p->landmass_count = 0;
}

