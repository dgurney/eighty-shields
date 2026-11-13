// The ends of the game's objects that the players, the game and the cities
// hold, and the players' arrays by record: the deleting destructors of
// their classes' vtables (slot 0: the destructor, then the object freed for
// flags bit 0), the destructors under them, the player's arrays allocated,
// cleared and freed, a date of a turn and an espionage constructed. The
// originals' exception registrations are left out, as everywhere
// ("Hand-written functions" in docs/ARCHITECTURE.md).

#include "civ3/crt/runtime.h"
#include "civ3/engine/dataio.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/id_list.h"
#include "civ3/game/player.h"
#include "civ3/override.h"

CIV3_HAND_WRITTEN(dataio_construct);
CIV3_HAND_WRITTEN(dataio_destruct);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(date_construct);
CIV3_HAND_WRITTEN(date_set_turn);
CIV3_HAND_WRITTEN(player_destruct);
CIV3_HAND_WRITTEN(game_destruct);
CIV3_HAND_WRITTEN(opengl_destruct);

namespace {

using civ3::Field;
using civ3::Player;
using rc::Cpu;

constexpr uint32_t none = 0xFFFFFFFFu;
// A city's list item and a citizen's are 0x1c into their objects.
constexpr uint32_t item_offset = 0x1c;
// The campaign screen's form part, 0x274 into it; the citizens' art's
// sprites (city.h's CitizenArt) and its two flags.
constexpr uint32_t campaign_part_offset = 0x274;
constexpr uint32_t citizen_art_sprites_at = 0x1044, citizen_art_flag_a = 0xe3c, citizen_art_flag_b = 0xf40;
constexpr uint32_t sprite_size = 0x2c;
constexpr int32_t citizen_art_sprite_count = 0x208;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }
uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

void free_block(Cpu& c, uint32_t block) { civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(block)); }
uint32_t new_block(Cpu& c, uint32_t size) { return civ3::direct<civ3::crt::operator_new>(c, size).addr; }

// A field that holds a block: freed and cleared where it is set. The
// original loads it into eax, which a destructor's caller gets back where it
// is none.
void free_field(Cpu& c, uint32_t field) {
	c.eax = rd(c, field);
	if (const uint32_t block = rd(c, field)) {
		free_block(c, block);
		wr(c, field, 0);
	}
}

// What a deleting destructor does after its destructor: the object freed
// where the flags' bit 0 asks; it returns the object.
uint32_t delete_if(Cpu& c, uint32_t self, uint32_t flags) {
	if (flags & 1) free_block(c, self);
	return self;
}

// An IdList's end (civ3/include/civ3/game/id_list.h): its vtable, and where it
// has slots, its last and free ones none and its count 0, each slot's id
// none and object deleted (its slot 0 with 1) and cleared, and the slots
// freed.
void id_list_end(Cpu& c, uint32_t self, uint32_t vtable) {
	wr(c, self, vtable);
	c.eax = rd(c, self + 4);
	if (!c.eax) return;
	wr(c, self + 8, none);
	wr(c, self + 0xc, 0);
	wr(c, self + 0x10, none);
	for (int32_t i = 0; i < static_cast<int32_t>(rd(c, self + 0x14)); ++i) {
		const uint32_t slot = rd(c, self + 4) + u32(i) * 8;
		wr(c, slot, none);
		if (const uint32_t object = rd(c, rd(c, self + 4) + u32(i) * 8 + 4)) civ3::call_virtual(c, object, 0, {1});
		wr(c, rd(c, self + 4) + u32(i) * 8 + 4, 0);
	}
	free_block(c, rd(c, self + 4));
	wr(c, self + 4, 0);
}

// A list of three-dword nodes emptied (civ3/game/diplomacy_deals.cpp's
// TripleList, and the like): each node deleted (its slot 0 with 1), the next
// read first, then its head, tail and count cleared.
void node_list_end(Cpu& c, uint32_t self, uint32_t vtable) {
	wr(c, self, vtable);
	for (uint32_t node = rd(c, self + 8); node;) {
		const uint32_t next = rd(c, node + 0x10);
		civ3::call_virtual(c, node, 0, {1});
		node = next;
	}
	wr(c, self + 8, 0);
	wr(c, self + 0xc, 0);
	wr(c, self + 4, 0);
}

// The player's arrays by BLDG record, PRTO record, spaceship part and GOOD
// record, at the order allocate_arrays makes them.
constexpr uint32_t record_arrays[] = {0x15dc, 0x15e0, 0x15e4, 0x15e8, 0x15ec, 0x15f0, 0x15f4, 0x15f8, 0x15fc, 0x1614, 0x1618};
constexpr uint32_t landmass_arrays[] = {0x1600, 0x1604, 0x1608, 0x160c, 0x1610};

int32_t count_of(const Cpu& c, uint32_t global) { return Field<int32_t>(c.mem, global); }

} // namespace

namespace globals = civ3::globals;
using civ3::call_import;
using civ3::call_method;
using civ3::call_virtual;
using civ3::direct;
using civ3::DataIO;
using civ3::Espionage;
using civ3::Game;
using civ3::Ring;
using civ3::TripleList;

// The list item base's destructor and its deleting destructor
// (globals::list_item_vtable).
CIV3_THISCALL(list_item_destruct, 0) {
	wr(c, c.ecx, globals::list_item_vtable);
	return c.eax;
}

CIV3_THISCALL(list_item_delete, 1) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::list_item_vtable);
	return delete_if(c, self, A(0));
}

// A date of a turn: the DataIO, the date's vtable and its reset, then the
// turn's date.
CIV3_THISCALL(date_construct_turn, 1) {
	const uint32_t self = c.ecx, turn = A(0);
	call_method(c, civ3_dataio_construct, self);
	wr(c, self, globals::date_vtable);
	call_method(c, civ3_date_construct, self);
	call_method(c, civ3_date_set_turn, self, {turn});
	return self;
}

// The city's citizens' list (an IdList of its citizens) ended, and deleted.
CIV3_THISCALL(citizens_list_destruct, 0) {
	id_list_end(c, c.ecx, globals::citizens_list_vtable);
	return c.eax;
}

CIV3_THISCALL(citizens_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::citizens_list_vtable);
	return delete_if(c, self, A(0));
}

// A citizen's list item's slot 0: the citizen's deleting destructor, from the
// item 0x1c into it.
CIV3_HAND_WRITTEN(citizen_delete);
CIV3_THISCALL(citizen_item_delete, 1) { return call_method(c, civ3_citizen_delete, c.ecx - item_offset, {A(0)}); }

// A citizen's destructor: its vtables, its item's as it ends, then the
// DataIO's.
CIV3_THISCALL(citizen_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::citizen_vtable);
	wr(c, self + item_offset, globals::citizen_item_vtable);
	wr(c, self + item_offset, globals::list_item_vtable);
	return call_method(c, civ3_dataio_destruct, self);
}

CIV3_HAND_WRITTEN(citizen_destruct);
CIV3_THISCALL(citizen_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_citizen_destruct, self);
	return delete_if(c, self, A(0));
}

// A city's buildings' record: its block freed, then the DataIO's
// destructor.
CIV3_THISCALL(city_buildings_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::city_buildings_vtable);
	free_field(c, self + 0x1c);
	return call_method(c, civ3_dataio_destruct, self);
}

CIV3_THISCALL(city_buildings_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_city_buildings_destruct, self);
	return delete_if(c, self, A(0));
}

// A city's population's record: the DataIO's destructor; its size and write
// with its block, the two dwords at 0x1c, set first.
CIV3_THISCALL(city_population_destruct, 0) {
	wr(c, c.ecx, globals::city_population_vtable);
	return call_method(c, civ3_dataio_destruct, c.ecx);
}

CIV3_THISCALL(city_population_record_size, 0) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_dataio_set_block, self, {self + 0x1c, self + 0x20, 4});
	return call_method(c, civ3_dataio_record_size, self);
}

CIV3_THISCALL(city_population_write, 1) {
	const uint32_t self = c.ecx, bytes = A(0);
	call_method(c, civ3_dataio_set_block, self, {self + 0x1c, self + 0x20, 4});
	return call_method(c, civ3_dataio_write, self, {bytes});
}

CIV3_THISCALL(city_population_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_city_population_destruct, self);
	return delete_if(c, self, A(0));
}

// The game's lists by id (cities, colonies, airbases, radar towers,
// outposts, victory locations, units) deleted, each an IdList of its own
// vtable; the tiles' units' list's block freed.
CIV3_THISCALL(city_id_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::city_id_list_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(colony_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::colony_id_list_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(airbase_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::airbase_id_list_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(outpost_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::outpost_id_list_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(radar_tower_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::radar_tower_id_list_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(victory_location_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::victory_location_id_list_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(unit_list_delete, 1) {
	const uint32_t self = c.ecx;
	id_list_end(c, self, globals::unit_id_list_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(tile_units_delete, 1) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::tile_units_vtable);
	if (const uint32_t block = rd(c, self + 4)) free_block(c, block);
	wr(c, self + 4, 0);
	return delete_if(c, self, A(0));
}

// The exit's destroyers of the game's lists by id (civ3/game/game_statics.cpp
// constructs them): each list's end on its global, and the tiles' units'
// block freed. What they leave in eax no caller reads.
CIV3_CDECL(city_list_destroy) {
	id_list_end(c, globals::city_list, globals::city_id_list_vtable);
	return c.eax;
}
CIV3_CDECL(colony_list_destroy) {
	id_list_end(c, globals::colony_list, globals::colony_id_list_vtable);
	return c.eax;
}
CIV3_CDECL(airbase_list_destroy) {
	id_list_end(c, globals::airbase_list, globals::airbase_id_list_vtable);
	return c.eax;
}
CIV3_CDECL(radar_tower_list_destroy) {
	id_list_end(c, globals::radar_tower_list, globals::radar_tower_id_list_vtable);
	return c.eax;
}
CIV3_CDECL(outpost_list_destroy) {
	id_list_end(c, globals::outpost_list, globals::outpost_id_list_vtable);
	return c.eax;
}
CIV3_CDECL(victory_location_list_destroy) {
	id_list_end(c, globals::victory_location_list, globals::victory_location_id_list_vtable);
	return c.eax;
}
CIV3_CDECL(unit_list_destroy) {
	id_list_end(c, globals::unit_list, globals::unit_id_list_vtable);
	return c.eax;
}
CIV3_CDECL(tile_units_destroy) {
	const uint32_t self = globals::tile_units;
	wr(c, self, globals::tile_units_vtable);
	if (const uint32_t block = rd(c, self + 4)) free_block(c, block);
	wr(c, self + 4, 0);
	return c.eax;
}

// The players' and the cursor's sprites' arrays, each element's destructor
// through the C runtime's iterator, and the game's and the renderer's
// destructors on their globals.
CIV3_CDECL(players_destroy) {
	direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(globals::players), 0x20e4, 32,
	                                                 civ3::entries::player_destruct);
	return c.eax;
}
CIV3_CDECL(cursor_sprites_destroy) {
	direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(globals::cursor_sprites), 0x2c, 23,
	                                                 civ3::entries::sprite_destruct);
	return c.eax;
}
CIV3_CDECL(game_destroy) { return call_method(c, civ3_game_destruct, globals::game); }
CIV3_CDECL(opengl_renderer_destroy) { return call_method(c, civ3_opengl_destruct, globals::opengl_renderer); }

// The game's base class's destructor: its arrays by continent (with their
// count), tech and building freed, the rest of its arrays, then its date's,
// plague's and its records' DataIO destructors. The game's own destructor
// (0x00539860) is the same code.
namespace {
uint32_t destruct_game_base(Cpu& c, Game g) {
	g.io().vtable() = globals::game_base_vtable;
	if (g.per_continent().get()) {
		free_block(c, g.per_continent().get());
		g.per_continent() = nullptr;
		g.continent_count() = 0;
	}
	free_field(c, g.per_tech_1().addr);
	free_field(c, g.wonder_cities().addr);
	free_field(c, g.wonders_built().addr);
	direct<civ3::game::free_kind_arrays>(c, g);
	const uint32_t plague = g.plague().addr;
	call_method(c, civ3_dataio_destruct, plague + 0x98);
	call_method(c, civ3_dataio_destruct, plague + 0x28);
	call_method(c, civ3_dataio_destruct, plague);
	call_method(c, civ3_dataio_destruct, g.date().addr);
	return call_method(c, civ3_dataio_destruct, g.addr);
}
} // namespace
CIV3_THISCALL(game_base_destruct, 0) { return destruct_game_base(c, Game(c, c.ecx)); }
CIV3_THISCALL(game_destruct, 0) { return destruct_game_base(c, Game(c, c.ecx)); }

CIV3_THISCALL(game_base_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_game_base_destruct, self);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(game_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_game_destruct, self);
	return delete_if(c, self, A(0));
}

// A player's table of improvements without building them, as its base
// class: its buckets freed.
CIV3_THISCALL(player_hash_base_delete, 1) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::player_hash_base_vtable);
	if (const uint32_t buckets = rd(c, self + 4)) free_block(c, buckets);
	wr(c, self + 4, 0);
	return delete_if(c, self, A(0));
}

// A player's culture: the DataIO's destructor.
CIV3_THISCALL(culture_destruct, 0) {
	wr(c, c.ecx, globals::culture_vtable);
	return call_method(c, civ3_dataio_destruct, c.ecx);
}

CIV3_THISCALL(culture_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_culture_destruct, self);
	return delete_if(c, self, A(0));
}

// The DataIO base's deleting destructor (globals::dataio_vtable's slot 0).
CIV3_THISCALL(dataio_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_dataio_destruct, self);
	return delete_if(c, self, A(0));
}

// A player's table of improvements without building them: its destructor
// leaves it its base's, its buckets freed; and its deleting destructor.
CIV3_THISCALL(player_hash_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::player_hash_base_vtable);
	c.eax = rd(c, self + 4);
	if (c.eax) free_block(c, c.eax);
	wr(c, self + 4, 0);
	return c.eax;
}

CIV3_THISCALL(player_hash_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_player_hash_destruct, self);
	return delete_if(c, self, A(0));
}

// A player's espionage: its base's vtable, then the DataIO's destructor;
// and its deleting destructor, which its two kinds' vtables share.
CIV3_THISCALL(espionage_destruct, 0) {
	wr(c, c.ecx, globals::espionage_base_vtable);
	return call_method(c, civ3_dataio_destruct, c.ecx);
}

CIV3_THISCALL(espionage_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_espionage_destruct, self);
	return delete_if(c, self, A(0));
}

// The table's fill: too full for more than half its buckets' count of
// keys, too sparse past 64 buckets for fewer than a sixteenth of them; and
// a key's bucket, by the mask of the buckets' count less one.
CIV3_THISCALL(player_hash_too_full, 0) {
	const uint32_t twice = 2 * rd(c, c.ecx + 8);
	c.edx = static_cast<int32_t>(twice) > static_cast<int32_t>(rd(c, c.ecx + 0xc)) ? 1 : 0;
	return (twice & ~0xffu) | c.edx;
}

CIV3_THISCALL(player_hash_too_sparse, 0) {
	constexpr int32_t least = 0x40;
	const auto buckets = static_cast<int32_t>(rd(c, c.ecx + 0xc));
	if (buckets <= least) return 0;
	c.ecx = rd(c, c.ecx + 8) << 4;
	return static_cast<int32_t>(c.ecx) < buckets ? 1 : 0;
}

CIV3_THISCALL(player_hash_key_index, 1) { return rd(c, c.ecx + 0x10) & A(0); }

// The campaign screen's deleting destructor, and its form part's (0x274
// into it).
CIV3_HAND_WRITTEN(campaign_screen_destruct);
CIV3_THISCALL(campaign_screen_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_campaign_screen_destruct, self);
	return delete_if(c, self, A(0));
}
CIV3_HAND_WRITTEN(campaign_screen_delete);
CIV3_THISCALL(campaign_screen_part_delete, 1) {
	return call_method(c, civ3_campaign_screen_delete, c.ecx - campaign_part_offset, {A(0)});
}

// The citizens' art (globals::citizen_art): its 0x208 sprites (the heads)
// made and ended by their vector iterators, its two flags [what: not known]
// clear; its deleting destructor, and its end at exit.
CIV3_THISCALL(citizen_art_construct, 0) {
	const uint32_t self = c.ecx;
	direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(self + citizen_art_sprites_at), sprite_size,
	                                                   citizen_art_sprite_count, civ3::entries::sprite_construct,
	                                                   civ3::entries::sprite_destruct);
	wr(c, self, globals::citizen_art_vtable);
	rc::wr8(c.mem, self + citizen_art_flag_a, 0);
	rc::wr8(c.mem, self + citizen_art_flag_b, 0);
	return self;
}

CIV3_THISCALL(citizen_art_destruct, 0) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::citizen_art_vtable);
	direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(self + citizen_art_sprites_at), sprite_size,
	                                                  citizen_art_sprite_count, civ3::entries::sprite_destruct);
	return c.eax;
}

CIV3_THISCALL(citizen_art_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_citizen_art_destruct, self);
	return delete_if(c, self, A(0));
}

CIV3_CDECL(citizen_art_destroy) { return call_method(c, civ3_citizen_art_destruct, globals::citizen_art); }

// The city base's destructor: its vtables the base's, its animation's end,
// its CTPG's DataIO, its timers' storage freed, its date's and bitmaps'
// DataIOs, its population's, its citizens' list ended (each citizen
// deleted), its buildings' entries freed and their DataIO's, then its own,
// its item's vtable the list item's.
CIV3_RECOMPILED(animation_destruct);
CIV3_THISCALL(city_base_destruct, 0) {
	const civ3::City city(c, c.ecx);
	city.io().vtable() = globals::city_base_vtable;
	city.item_vtable() = globals::city_base_item_vtable;
	call_method(c, civ3_animation_destruct, city.animation().addr);
	call_method(c, civ3_dataio_destruct, city.ctpg().addr);
	free_block(c, city.timers().get());
	city.timers().set(0);
	city.timers_last().set(0);
	city.timers_end().set(0);
	call_method(c, civ3_dataio_destruct, city.founded().addr);
	call_method(c, civ3_dataio_destruct, city.improvements_too().addr);
	call_method(c, civ3_dataio_destruct, city.improvements().addr);
	city.population().io().vtable() = globals::city_population_vtable;
	call_method(c, civ3_dataio_destruct, city.population().addr);
	id_list_end(c, city.citizens().addr, globals::citizens_list_vtable);
	const civ3::CityBuildings buildings = city.buildings();
	buildings.io().vtable() = globals::city_buildings_vtable;
	free_field(c, buildings.entries().addr);
	call_method(c, civ3_dataio_destruct, buildings.addr);
	city.item_vtable() = globals::list_item_vtable;
	return call_method(c, civ3_dataio_destruct, city.addr);
}

CIV3_THISCALL(city_base_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_city_base_destruct, self);
	return delete_if(c, self, A(0));
}

// The city's destructor: its vtables the city's, then the base's; its
// deleting destructor, and its list item's (0x1c into it). A unit's list
// item's is the unit's deleting destructor the same way.
CIV3_THISCALL(city_destruct, 0) {
	const civ3::City city(c, c.ecx);
	city.io().vtable() = globals::city_vtable;
	city.item_vtable() = globals::city_item_vtable;
	return call_method(c, civ3_city_base_destruct, city.addr);
}

CIV3_THISCALL(city_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_city_destruct, self);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(city_item_delete, 1) { return call_method(c, civ3_city_delete, c.ecx - item_offset, {A(0)}); }

CIV3_HAND_WRITTEN(unit_delete);
CIV3_THISCALL(unit_item_delete, 1) { return call_method(c, civ3_unit_delete, c.ecx - item_offset, {A(0)}); }

// The player's base class's destructor: its arrays freed, its table's
// buckets, its lists' of three kinds by their destructor, the ring's fields
// cleared, its espionages' and culture's DataIO destructors, then its own.
// The player's own destructor (0x005399b0) is the same code.
namespace {
uint32_t destruct_player_base(Cpu& c, Player p) {
	p.io().vtable() = globals::player_base_vtable;
	direct<civ3::players::free_arrays>(c, p);
	direct<civ3::players::free_landmass_arrays>(c, p);
	p.hash().vtable() = globals::player_hash_base_vtable;
	if (p.hash().buckets()) free_block(c, p.hash().buckets());
	p.hash().buckets() = 0;
	const auto lists = [&](uint32_t at) {
		direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(at), uint32_t{sizeof(TripleList::Layout)},
		                                                  int32_t{Player::count}, civ3::entries::triple_list_destruct);
	};
	lists(p.lists_1ed0()[0].addr);
	lists(p.hotseat_offers()[0].addr);
	const Ring ring = p.ring();
	ring.vtable() = globals::ring_vtable;
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	for (uint32_t k = 2; k-- > 0;) {
		p.espionage()[k].io().vtable() = globals::espionage_base_vtable;
		call_method(c, civ3_dataio_destruct, p.espionage()[k].addr);
	}
	p.culture().io().vtable() = globals::culture_vtable;
	call_method(c, civ3_dataio_destruct, p.culture().addr);
	lists(p.lists()[0].addr);
	return call_method(c, civ3_dataio_destruct, p.addr);
}
} // namespace
CIV3_THISCALL(player_base_destruct, 0) { return destruct_player_base(c, Player(c, c.ecx)); }
CIV3_THISCALL(player_destruct, 0) { return destruct_player_base(c, Player(c, c.ecx)); }

CIV3_THISCALL(player_base_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_player_base_destruct, self);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(player_delete, 1) {
	const uint32_t self = c.ecx;
	call_method(c, civ3_player_destruct, self);
	return delete_if(c, self, A(0));
}

// The deleting destructors of a deal's node and list (triple_list's).
CIV3_THISCALL(triple_node_delete, 1) {
	const uint32_t self = c.ecx;
	wr(c, self, globals::triple_node_vtable);
	return delete_if(c, self, A(0));
}

CIV3_THISCALL(triple_list_delete, 1) {
	const uint32_t self = c.ecx;
	node_list_end(c, self, globals::triple_list_vtable);
	return delete_if(c, self, A(0));
}

// An espionage of a kind (1 the diplomat's, 2 the spy's): the DataIO, the
// base's vtable, no owner, its kind, "ESPN" and its block, 0x1c to 0x3b.
CIV3_THISCALL(espionage_construct, 1) {
	const Espionage e(c, c.ecx);
	call_method(c, civ3_dataio_construct, e.addr);
	e.io().vtable() = globals::espionage_base_vtable;
	e.owner() = -1;
	e.kind() = static_cast<int32_t>(A(0));
	e.io().fourcc() = call_import(c, civ3::imports::mmioStringToFOURCCA, {globals::str_espn, DataIO::mmio_toupper});
	call_method(c, civ3_dataio_set_block, e.addr, {e.owner().addr, e.cost().addr, 4});
	return e.addr;
}

namespace civ3::players {

void free_arrays(rc::Cpu& c, Player p) {
	for (const uint32_t at : record_arrays) free_field(c, p.addr + at);
	p.arrays_allocated() = 0;
}

// Its arrays by record, unfilled but for the resources' trades, each of the
// three bytes 0, 0, 1 (a trade with none of its own); none for a count of
// none, and the trades' none where the allocation failed.
void allocate_arrays(rc::Cpu& c, Player p) {
	if (const int32_t n = count_of(c, globals::scenario_building_count)) {
		p.building_counts().set(new_block(c, u32(n) * 2));
		p.improvements_ordered().set(new_block(c, u32(count_of(c, globals::scenario_building_count)) * 2));
		p.improvement_weights().set(new_block(c, u32(count_of(c, globals::scenario_building_count)) * 2));
		p.small_wonder_cities().set(new_block(c, u32(count_of(c, globals::scenario_building_count)) * 4));
		p.small_wonders_announced().set(new_block(c, u32(count_of(c, globals::scenario_building_count))));
	}
	if (count_of(c, globals::scenario_unit_type_count)) {
		p.unit_type_counts().set(new_block(c, u32(count_of(c, globals::scenario_unit_type_count)) * 2));
		p.units_ordered().set(new_block(c, u32(count_of(c, globals::scenario_unit_type_count)) * 2));
		p.unit_weights().set(new_block(c, u32(count_of(c, globals::scenario_unit_type_count)) * 2));
	}
	if (const int32_t n = count_of(c, globals::scenario_spaceship_part_count)) p.spaceship_parts().set(new_block(c, u32(n) * 2));
	if (const int32_t goods = count_of(c, globals::scenario_good_count)) {
		const uint32_t entries = u32(goods) * Player::count;
		const uint32_t trades = new_block(c, entries * 3);
		if (trades && static_cast<int32_t>(entries - 1) >= 0) {
			for (uint32_t i = 0; i < entries; ++i) {
				rc::wr8(c.mem, trades + 3 * i, 0);
				rc::wr8(c.mem, trades + 3 * i + 1, 0);
				rc::wr8(c.mem, trades + 3 * i + 2, 1);
			}
		}
		p.unknown_1614().set(trades);
		p.spare_resources().set(new_block(c, u32(count_of(c, globals::scenario_good_count))));
	}
	p.arrays_allocated() = 1;
}

// Its arrays emptied: counts, orders and weights 0, the small wonders' cities
// none, the resources' trades and spares 0.
void clear_arrays(rc::Cpu& c, Player p) {
	for (int32_t b = 0; b < count_of(c, globals::scenario_building_count); ++b) {
		p.building_counts()[u32(b)] = 0;
		p.improvements_ordered()[u32(b)] = 0;
		p.improvement_weights()[u32(b)] = 0;
		p.small_wonder_cities()[u32(b)] = -1;
		p.small_wonders_announced()[u32(b)] = 0;
	}
	for (int32_t t = 0; t < count_of(c, globals::scenario_unit_type_count); ++t) {
		p.unit_type_counts()[u32(t)] = 0;
		p.units_ordered()[u32(t)] = 0;
		p.unit_weights()[u32(t)] = 0;
	}
	for (int32_t k = 0; k < count_of(c, globals::scenario_spaceship_part_count); ++k) p.spaceship_parts()[u32(k)] = 0;
	for (int32_t g = 0; g < count_of(c, globals::scenario_good_count); ++g) {
		for (uint32_t q = 0; q < Player::count; ++q) {
			const uint32_t at = (u32(g) * Player::count + q) * 3;
			rc::wr8(c.mem, p.unknown_1614().get() + at + 1, 0);
			rc::wr8(c.mem, p.unknown_1614().get() + at, 0);
			rc::wr8(c.mem, p.unknown_1614().get() + at + 2, 0);
		}
		p.spare_resources()[u32(g)] = 0;
	}
}

// Its five arrays by landmass, of `count` dwords each, unfilled; none for
// none.
void allocate_landmass_arrays(rc::Cpu& c, Player p, int32_t count) {
	p.landmass_count() = count;
	if (count == 0) return;
	for (const uint32_t at : landmass_arrays) Field<uint32_t>(c.mem, p.addr + at) = new_block(c, u32(count) * 4);
}

void free_landmass_arrays(rc::Cpu& c, Player p) {
	for (const uint32_t at : landmass_arrays) free_field(c, p.addr + at);
	p.landmass_count() = 0;
}

} // namespace civ3::players

CIV3_ADAPTER(player_free_arrays, civ3::players::free_arrays);
CIV3_ADAPTER(player_allocate_arrays, civ3::players::allocate_arrays);
CIV3_ADAPTER(player_clear_arrays, civ3::players::clear_arrays);
CIV3_ADAPTER(player_allocate_landmass_arrays, civ3::players::allocate_landmass_arrays);
CIV3_ADAPTER(player_free_landmass_arrays, civ3::players::free_landmass_arrays);
