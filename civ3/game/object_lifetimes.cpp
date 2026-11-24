// The ends of the game's objects that the players, the game and the cities
// hold, and the players' arrays by record: the deleting destructors of
// their classes' vtables (slot 0: the destructor, then the object freed for
// flags bit 0), the destructors under them, the player's arrays allocated,
// cleared and freed, a date of a turn and an espionage constructed. The
// originals' exception registrations are left out, as everywhere
// ("Hand-written functions" in docs/ARCHITECTURE.md).

#include "civ3/game/native/object_lifetimes.h"
#include "civ3/engine/native/lines.h"
#include "civ3/engine/native/animation_ends.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/guest/code.h"
#include "civ3/ui/main_screen.h"
#include "civ3/engine/native/dataio.h"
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
#include "civ3/guest/bytes.h"
#include "civ3/game/player.h"

#include <array>

namespace {

namespace source_literals {

CIV3_STRING(str_espn, "Espn");

} // namespace source_literals
} // namespace


CIV3_GLOBAL(lifetime_line_renderer, opengl_renderer, civ3::LineRenderer);

namespace {

using civ3::Field;
using civ3::Player;
using rc::Cpu;

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

void free_block(Cpu& c, uint32_t block) { civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(block)); }
uint32_t new_block(Cpu& c, uint32_t size) { return civ3::direct<civ3::crt::operator_new>(c, size).addr; }

template <class T>
uint32_t free_field(Cpu& c, civ3::Ptr<T> field) {
	const uint32_t block = field.get();
	uint32_t result = block;
	if (block) {
		result = civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(block));
		field = nullptr;
	}
	return result;
}

// The deleting destructors free the object when bit 0 is set.
void delete_if(Cpu& c, uint32_t self, uint32_t flags) {
	if (flags & 1) free_block(c, self);
}

// An IdList's end (civ3/include/civ3/game/id_list.h): its vtable, and where it
// has slots, its last and free ones none and its count 0, each slot's id
// none and object deleted (its slot 0 with 1) and cleared, and the slots
// freed.
void id_list_end(Cpu& c, civ3::IdList list, civ3::Vtable vtable) {
	list.vtable() = vtable.addr;
	if (!list.slots()) return;
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	for (int32_t i = 0; i < list.capacity(); ++i) {
		list.slots()[u32(i)].next_free() = -1;
		if (const uint32_t object = list.slots()[u32(i)].item()) civ3::IdItem(c, object).delete_with(c, 1u);
		list.slots()[u32(i)].item() = 0;
	}
	free_block(c, list.slots().get());
	list.slots() = nullptr;
}

// A list of three-dword nodes emptied (civ3/game/diplomacy_deals.cpp's
// TripleList, and the like): each node deleted (its slot 0 with 1), the next
// read first, then its head, tail and count cleared.
void node_list_end(Cpu& c, civ3::TripleList list, civ3::Vtable vtable) {
	list.vtable() = vtable;
	for (civ3::TripleNode node = *list.head(); node;) {
		const civ3::TripleNode next = *node.next();
		node.delete_with(c, 1u);
		node = next;
	}
	list.head() = nullptr;
	list.tail() = nullptr;
	list.count() = 0;
}

void release_array(Cpu& c, auto array) {
	if (!array) return;
	free_block(c, array.get());
	array = nullptr;
}

std::array<civ3::Ptr<civ3::Field<int32_t>>, 5> landmass_arrays(Player p) {
	return {p.unknown_1600(), p.unknown_1604(), p.unknown_1608(), p.unknown_160c(), p.cities_on_landmass()};
}

} // namespace

using civ3::direct;
using civ3::DataIO;
using civ3::Espionage;
using civ3::Game;
using civ3::Ring;
using civ3::TripleList;

// The list item base's destructor and its deleting destructor
// (CIV3_VTABLE(list_item_vtable).addr).
void civ3::game::list_item_destruct(rc::Cpu&, IdItem self) {
	self.vtable() = CIV3_VTABLE(list_item_vtable);
}
CIV3_ADAPTER(list_item_destruct, civ3::game::list_item_destruct);

civ3::IdItem civ3::game::list_item_delete(rc::Cpu& c, IdItem self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(list_item_vtable);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(list_item_delete, civ3::game::list_item_delete);

// A date of a turn: the DataIO, the date's vtable and its reset, then the
// turn's date.
civ3::Date civ3::game::date_construct_turn(rc::Cpu& c, Date date, int32_t turn) {
	direct<engine::dataio_construct>(c, date.io());
	date.io().vtable() = CIV3_VTABLE(date_vtable).addr;
	direct<civ3::date::construct>(c, date);
	direct<civ3::date::set_turn>(c, date, turn);
	return date;
}
CIV3_ADAPTER(date_construct_turn, civ3::game::date_construct_turn);

// The city's citizens' list (an IdList of its citizens) ended, and deleted.
void civ3::game::citizens_list_destruct(rc::Cpu& c, IdList self) {
	id_list_end(c, self, CIV3_VTABLE(citizens_list_vtable));
}
CIV3_ADAPTER(citizens_list_destruct, civ3::game::citizens_list_destruct);

civ3::IdList civ3::game::citizens_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(citizens_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(citizens_list_delete, civ3::game::citizens_list_delete);

// A citizen's list item's slot 0: the citizen's deleting destructor, from the
// item 0x1c into it.
uint32_t civ3::game::citizen_item_delete(rc::Cpu& c, IdItem part, uint32_t flags) {
	return direct<citizen_delete>(c, Citizen::from_list_item(part), flags).addr;
}
CIV3_ADAPTER(citizen_item_delete, civ3::game::citizen_item_delete);

// A citizen's destructor: its vtables, its item's as it ends, then the
// DataIO's.
uint32_t civ3::game::citizen_destruct(rc::Cpu& c, Citizen self) {
	self.io().vtable() = CIV3_VTABLE(citizen_vtable).addr;
	self.list_item().vtable() = CIV3_VTABLE(citizen_item_vtable);
	self.list_item().vtable() = CIV3_VTABLE(list_item_vtable);
	return (civ3::direct<civ3::engine::dataio_destruct>(c, self.io()), civ3::previous_result(c));
}
CIV3_ADAPTER(citizen_destruct, civ3::game::citizen_destruct);

civ3::Citizen civ3::game::citizen_delete(rc::Cpu& c, Citizen self, uint32_t flags) {
	direct<citizen_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(citizen_delete, civ3::game::citizen_delete);

// A city's buildings' record: its block freed, then the DataIO's
// destructor.
uint32_t civ3::game::city_buildings_destruct(rc::Cpu& c, CityBuildings self) {
	self.io().vtable() = CIV3_VTABLE(city_buildings_vtable).addr;
	const uint32_t result = free_field(c, self.entries());
	direct<engine::dataio_destruct>(c, self.io());
	return result;
}
CIV3_ADAPTER(city_buildings_destruct, civ3::game::city_buildings_destruct);

civ3::CityBuildings civ3::game::city_buildings_delete(rc::Cpu& c, CityBuildings self, uint32_t flags) {
	direct<city_buildings_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(city_buildings_delete, civ3::game::city_buildings_delete);

// A city's population's record: the DataIO's destructor; its size and write
// with its block, the two dwords at 0x1c, set first.
uint32_t civ3::game::city_population_destruct(rc::Cpu& c, CityPopulation self) {
	self.io().vtable() = CIV3_VTABLE(city_population_vtable).addr;
	direct<engine::dataio_destruct>(c, self.io());
	return previous_result(c);
}
CIV3_ADAPTER(city_population_destruct, civ3::game::city_population_destruct);

uint32_t civ3::game::city_population_record_size(rc::Cpu& c, const civ3::CityPopulation p) {
	p.io().set_block(c, p, civ3::city_population_block);
	return civ3::direct<civ3::engine::dataio_record_size>(c, p.io());
}
CIV3_ADAPTER(city_population_record_size, civ3::game::city_population_record_size);

uint32_t civ3::game::city_population_write(rc::Cpu& c, const civ3::CityPopulation p, const uint32_t bytes) {
	p.io().set_block(c, p, civ3::city_population_block);
	return civ3::direct<civ3::engine::dataio_write>(c, p.io(), bytes);
}
CIV3_ADAPTER(city_population_write, civ3::game::city_population_write);

civ3::CityPopulation civ3::game::city_population_delete(rc::Cpu& c, CityPopulation self, uint32_t flags) {
	direct<city_population_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(city_population_delete, civ3::game::city_population_delete);

// The game's lists by id (cities, colonies, airbases, radar towers,
// outposts, victory locations, units) deleted, each an IdList of its own
// vtable; the tiles' units' list's block freed.
civ3::IdList civ3::game::city_id_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(city_id_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(city_id_list_delete, civ3::game::city_id_list_delete);

civ3::IdList civ3::game::colony_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(colony_id_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(colony_list_delete, civ3::game::colony_list_delete);

civ3::IdList civ3::game::airbase_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(airbase_id_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(airbase_list_delete, civ3::game::airbase_list_delete);

civ3::IdList civ3::game::outpost_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(outpost_id_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(outpost_list_delete, civ3::game::outpost_list_delete);

civ3::IdList civ3::game::radar_tower_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(radar_tower_id_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(radar_tower_list_delete, civ3::game::radar_tower_list_delete);

civ3::IdList civ3::game::victory_location_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(victory_location_id_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(victory_location_list_delete, civ3::game::victory_location_list_delete);

civ3::IdList civ3::game::unit_list_delete(rc::Cpu& c, IdList self, uint32_t flags) {
	id_list_end(c, self, CIV3_VTABLE(unit_id_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(unit_list_delete, civ3::game::unit_list_delete);

civ3::TileUnits civ3::game::tile_units_delete(rc::Cpu& c, TileUnits self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(tile_units_vtable).addr;
	if (self.slots()) free_block(c, self.slots().get());
	self.slots() = nullptr;
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(tile_units_delete, civ3::game::tile_units_delete);

// The exit's destroyers of the game's lists by id (civ3/game/game_statics.cpp
// constructs them): each list's end on its global, and the tiles' units'
// block freed. What they leave in eax no caller reads.
void civ3::game::city_list_destroy(rc::Cpu& c) {
	id_list_end(c, the_city_list(c), CIV3_VTABLE(city_id_list_vtable));
	return;
}
CIV3_ADAPTER(city_list_destroy, civ3::game::city_list_destroy);
void civ3::game::colony_list_destroy(rc::Cpu& c) {
	id_list_end(c, civ3::colonies(c), CIV3_VTABLE(colony_id_list_vtable));
	return;
}
CIV3_ADAPTER(colony_list_destroy, civ3::game::colony_list_destroy);
void civ3::game::airbase_list_destroy(rc::Cpu& c) {
	id_list_end(c, civ3::airbases(c), CIV3_VTABLE(airbase_id_list_vtable));
	return;
}
CIV3_ADAPTER(airbase_list_destroy, civ3::game::airbase_list_destroy);
void civ3::game::radar_tower_list_destroy(rc::Cpu& c) {
	id_list_end(c, civ3::radar_towers(c), CIV3_VTABLE(radar_tower_id_list_vtable));
	return;
}
CIV3_ADAPTER(radar_tower_list_destroy, civ3::game::radar_tower_list_destroy);
void civ3::game::outpost_list_destroy(rc::Cpu& c) {
	id_list_end(c, civ3::outposts(c), CIV3_VTABLE(outpost_id_list_vtable));
	return;
}
CIV3_ADAPTER(outpost_list_destroy, civ3::game::outpost_list_destroy);
void civ3::game::victory_location_list_destroy(rc::Cpu& c) {
	id_list_end(c, civ3::victory_locations(c), CIV3_VTABLE(victory_location_id_list_vtable));
	return;
}
CIV3_ADAPTER(victory_location_list_destroy, civ3::game::victory_location_list_destroy);
void civ3::game::unit_list_destroy(rc::Cpu& c) {
	id_list_end(c, the_unit_list(c), CIV3_VTABLE(unit_id_list_vtable));
	return;
}
CIV3_ADAPTER(unit_list_destroy, civ3::game::unit_list_destroy);
void civ3::game::tile_units_destroy(rc::Cpu& c) {
	const TileUnits self = the_tile_units(c);
	self.vtable() = CIV3_VTABLE(tile_units_vtable).addr;
	if (self.slots()) free_block(c, self.slots().get());
	self.slots() = nullptr;
	return;
}
CIV3_ADAPTER(tile_units_destroy, civ3::game::tile_units_destroy);

// The players' and the cursor's sprites' arrays, each element's destructor
// through the C runtime's iterator, and the game's and the renderer's
// destructors on their globals.
void civ3::game::players_destroy(rc::Cpu& c) {
	direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(the_players(c).addr), sizeof(Player::Layout), Player::count,
	                                                 code_of<&players::destruct>().addr);
	return;
}
CIV3_ADAPTER(players_destroy, civ3::game::players_destroy);
void civ3::game::cursor_sprites_destroy(rc::Cpu& c) {
	direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(screen_cursor_sprites(c).addr), sizeof(Sprite::Layout), 23,
	                                                 code_of<&engine::sprite_destruct>().addr);
	return;
}
CIV3_ADAPTER(cursor_sprites_destroy, civ3::game::cursor_sprites_destroy);
uint32_t civ3::game::game_destroy(rc::Cpu& c) { return direct<game_destruct>(c, the_game(c)); }
CIV3_ADAPTER(game_destroy, civ3::game::game_destroy);
uint32_t civ3::game::opengl_renderer_destroy(rc::Cpu& c) { return (civ3::direct<civ3::engine::opengl_destruct>(c,
	lifetime_line_renderer(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(opengl_renderer_destroy, civ3::game::opengl_renderer_destroy);

// The game's base class's destructor: its arrays by continent (with their
// count), tech and building freed, the rest of its arrays, then its date's,
// plague's and its records' DataIO destructors. The game's own destructor
// (0x00539860) is the same code.
namespace {
uint32_t destruct_game_base(Cpu& c, Game g) {
	g.io().vtable() = CIV3_VTABLE(game_base_vtable).addr;
	if (g.per_continent().get()) {
		free_block(c, g.per_continent().get());
		g.per_continent() = nullptr;
		g.continent_count() = 0;
	}
	free_field(c, g.per_tech_1());
	free_field(c, g.wonder_cities());
	const uint32_t wonders_result = free_field(c, g.wonders_built());
	const bool has_kinds = g.building_kinds() || g.building_kinds_often()
		|| g.unit_type_kinds() || g.unit_type_kinds_often() || g.tech_kinds();
	direct<civ3::game::free_kind_arrays>(c, g);
	const civ3::Plague plague = g.plague();
	civ3::direct<civ3::engine::dataio_destruct>(c, plague.checked().io());
	civ3::direct<civ3::engine::dataio_destruct>(c, plague.start().io());
	civ3::direct<civ3::engine::dataio_destruct>(c, plague.io());
	civ3::direct<civ3::engine::dataio_destruct>(c, g.date().io());
	direct<civ3::engine::dataio_destruct>(c, g.io());
	return has_kinds ? civ3::previous_result(c) : wonders_result;
}
} // namespace
uint32_t civ3::game::game_base_destruct(rc::Cpu& c, Game self) { return destruct_game_base(c, self); }
CIV3_ADAPTER(game_base_destruct, civ3::game::game_base_destruct);

uint32_t civ3::game::game_destruct(rc::Cpu& c, Game self) { return destruct_game_base(c, self); }
CIV3_ADAPTER(game_destruct, civ3::game::game_destruct);

civ3::Game civ3::game::game_base_delete(rc::Cpu& c, Game self, uint32_t flags) {
	direct<game_base_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(game_base_delete, civ3::game::game_base_delete);

civ3::Game civ3::game::game_delete(rc::Cpu& c, Game self, uint32_t flags) {
	direct<game_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(game_delete, civ3::game::game_delete);

// A player's table of improvements without building them, as its base
// class: its buckets freed.
civ3::PlayerHash civ3::game::player_hash_base_delete(rc::Cpu& c, PlayerHash self, uint32_t flags) {
	direct<player_hash_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(player_hash_base_delete, civ3::game::player_hash_base_delete);

// A player's culture: the DataIO's destructor.
uint32_t civ3::game::culture_destruct(rc::Cpu& c, Culture self) {
	self.io().vtable() = CIV3_VTABLE(culture_vtable).addr;
	direct<engine::dataio_destruct>(c, self.io());
	return previous_result(c);
}
CIV3_ADAPTER(culture_destruct, civ3::game::culture_destruct);

civ3::Culture civ3::game::culture_delete(rc::Cpu& c, Culture self, uint32_t flags) {
	direct<culture_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(culture_delete, civ3::game::culture_delete);

// The DataIO base's deleting destructor (CIV3_VTABLE(dataio_vtable).addr's slot 0).
civ3::DataIO civ3::game::dataio_delete(rc::Cpu& c, DataIO self, uint32_t flags) {
	direct<engine::dataio_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(dataio_delete, civ3::game::dataio_delete);

// A player's table of improvements without building them: its destructor
// leaves it its base's, its buckets freed; and its deleting destructor.
uint32_t civ3::game::player_hash_destruct(rc::Cpu& c, PlayerHash self) {
	self.vtable() = CIV3_VTABLE(player_hash_base_vtable).addr;
	const uint32_t buckets = self.buckets();
	const uint32_t result = buckets ? direct<crt::operator_delete>(c, gaddr<void>(buckets)) : 0;
	self.buckets() = 0;
	return result;
}
CIV3_ADAPTER(player_hash_destruct, civ3::game::player_hash_destruct);

civ3::PlayerHash civ3::game::player_hash_delete(rc::Cpu& c, PlayerHash self, uint32_t flags) {
	direct<player_hash_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(player_hash_delete, civ3::game::player_hash_delete);

// A player's espionage: its base's vtable, then the DataIO's destructor;
// and its deleting destructor, which its two kinds' vtables share.
uint32_t civ3::game::espionage_destruct(rc::Cpu& c, Espionage self) {
	self.io().vtable() = CIV3_VTABLE(espionage_base_vtable).addr;
	direct<engine::dataio_destruct>(c, self.io());
	return previous_result(c);
}
CIV3_ADAPTER(espionage_destruct, civ3::game::espionage_destruct);

civ3::Espionage civ3::game::espionage_delete(rc::Cpu& c, Espionage self, uint32_t flags) {
	direct<espionage_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(espionage_delete, civ3::game::espionage_delete);

// The table's fill: too full for more than half its buckets' count of
// keys, too sparse past 64 buckets for fewer than a sixteenth of them; and
// a key's bucket, by the mask of the buckets' count less one.
uint32_t civ3::game::player_hash_too_full(rc::Cpu&, PlayerHash self) {
	const uint32_t twice = 2 * static_cast<uint32_t>(self.count().get());
	const bool full = static_cast<int32_t>(twice) > self.bucket_count();
	return (twice & ~0xffu) | static_cast<uint32_t>(full);
}
CIV3_ADAPTER(player_hash_too_full, civ3::game::player_hash_too_full);

uint32_t civ3::game::player_hash_too_sparse(rc::Cpu&, PlayerHash self) {
	const int32_t buckets = self.bucket_count();
	if (buckets <= 64) return 0;
	const uint32_t scaled = static_cast<uint32_t>(self.count().get()) << 4;
	return static_cast<int32_t>(scaled) < buckets;
}
CIV3_ADAPTER(player_hash_too_sparse, civ3::game::player_hash_too_sparse);

uint32_t civ3::game::player_hash_key_index(rc::Cpu&, PlayerHash self, uint32_t key) {
	return self.mask() & key;
}
CIV3_ADAPTER(player_hash_key_index, civ3::game::player_hash_key_index);

// The campaign screen's deleting destructor, and its form part's (0x274
// into it).
civ3::CampaignScreen civ3::game::campaign_screen_delete(rc::Cpu& c, CampaignScreen self, uint32_t flags) {
	direct<hall_of_fame::screen_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(campaign_screen_delete, civ3::game::campaign_screen_delete);
uint32_t civ3::game::campaign_screen_part_delete(rc::Cpu& c, Surface part, uint32_t flags) {
	return direct<campaign_screen_delete>(c, CampaignScreen(c, Form::from_surface(part).addr), flags).addr;
}
CIV3_ADAPTER(campaign_screen_part_delete, civ3::game::campaign_screen_part_delete);

// The constructor at 0x004ac290 builds the 0x208 sprites and empties the
// two cached paths that the art loaders check.
civ3::CitizenArt civ3::game::citizen_art_construct(rc::Cpu& c, CitizenArt self) {
	direct<civ3::crt::eh_vector_constructor_iterator>(c, civ3::gaddr<void>(self.sprites().addr), sizeof(Sprite::Layout),
	                                                   CitizenArt::sprite_count, code_of<&engine::sprite_construct>().addr,
	                                                   code_of<&engine::sprite_destruct>().addr);
	self.vtable() = CIV3_VTABLE(citizen_art_vtable);
	self.heads_file().bytes()[0] = 0;
	self.texts_file().bytes()[0] = 0;
	return self;
}
CIV3_ADAPTER(citizen_art_construct, civ3::game::citizen_art_construct);

void civ3::game::citizen_art_destruct(rc::Cpu& c, CitizenArt self) {
	self.vtable() = CIV3_VTABLE(citizen_art_vtable);
	direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(self.sprites().addr), sizeof(Sprite::Layout),
	                                                  CitizenArt::sprite_count, code_of<&engine::sprite_destruct>().addr);
	return;
}
CIV3_ADAPTER(citizen_art_destruct, civ3::game::citizen_art_destruct);

civ3::CitizenArt civ3::game::citizen_art_delete(rc::Cpu& c, CitizenArt self, uint32_t flags) {
	direct<citizen_art_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(citizen_art_delete, civ3::game::citizen_art_delete);

uint32_t civ3::game::citizen_art_destroy(rc::Cpu& c) { return (civ3::direct<civ3::game::citizen_art_destruct>(c,
	the_citizen_art(c)), civ3::previous_result(c)); }
CIV3_ADAPTER(citizen_art_destroy, civ3::game::citizen_art_destroy);

// The city base's destructor: its vtables the base's, its animation's end,
// its CTPG's DataIO, its timers' storage freed, its date's and bitmaps'
// DataIOs, its population's, its citizens' list ended (each citizen
// deleted), its buildings' entries freed and their DataIO's, then its own,
// its item's vtable the list item's.
uint32_t civ3::game::city_base_destruct(rc::Cpu& c, const civ3::City city) {
	city.io().vtable() = CIV3_VTABLE(city_base_vtable).addr;
	city.item_vtable() = CIV3_VTABLE(city_base_item_vtable).addr;
	civ3::direct<civ3::engine::animation_destruct>(c, civ3::Animation(c, city.animation().addr));
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, city.ctpg().addr));
	free_block(c, city.timers().get());
	city.timers().set(0);
	city.timers_last().set(0);
	city.timers_end().set(0);
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, city.founded().addr));
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, city.improvements_too().addr));
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, city.improvements().addr));
	city.population().io().vtable() = CIV3_VTABLE(city_population_vtable).addr;
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, city.population().addr));
	id_list_end(c, city.citizens(), CIV3_VTABLE(citizens_list_vtable));
	const civ3::CityBuildings buildings = city.buildings();
	buildings.io().vtable() = CIV3_VTABLE(city_buildings_vtable).addr;
	const uint32_t result = free_field(c, buildings.entries());
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, buildings.addr));
	city.item_vtable() = CIV3_VTABLE(list_item_vtable).addr;
	direct<engine::dataio_destruct>(c, city.io());
	return result;
}
CIV3_ADAPTER(city_base_destruct, civ3::game::city_base_destruct);

civ3::City civ3::game::city_base_delete(rc::Cpu& c, City self, uint32_t flags) {
	direct<city_base_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(city_base_delete, civ3::game::city_base_delete);

// The city's destructor: its vtables the city's, then the base's; its
// deleting destructor, and its list item's (0x1c into it). A unit's list
// item's is the unit's deleting destructor the same way.
uint32_t civ3::game::city_destruct(rc::Cpu& c, const civ3::City city) {
	city.io().vtable() = CIV3_VTABLE(city_vtable).addr;
	city.item_vtable() = CIV3_VTABLE(city_item_vtable).addr;
	return civ3::direct<civ3::game::city_base_destruct>(c, civ3::City(c, city.addr));
}
CIV3_ADAPTER(city_destruct, civ3::game::city_destruct);

civ3::City civ3::game::city_delete(rc::Cpu& c, City self, uint32_t flags) {
	direct<city_destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(city_delete, civ3::game::city_delete);

uint32_t civ3::game::city_item_delete(rc::Cpu& c, IdItem part, uint32_t flags) {
	return direct<city_delete>(c, City::from_list_item(part), flags).addr;
}
CIV3_ADAPTER(city_item_delete, civ3::game::city_item_delete);

uint32_t civ3::game::unit_item_delete(rc::Cpu& c, IdItem part, int32_t flags) {
	return direct<units::delete_unit>(c, Unit(c, part.addr - IdList::item_base), flags);
}
CIV3_ADAPTER(unit_item_delete, civ3::game::unit_item_delete);

// The player's base class's destructor: its arrays freed, its table's
// buckets, its lists' of three kinds by their destructor, the ring's fields
// cleared, its espionages' and culture's DataIO destructors, then its own.
// The player's own destructor (0x005399b0) is the same code.
namespace {
uint32_t destruct_player_base(Cpu& c, Player p) {
	p.io().vtable() = CIV3_VTABLE(player_base_vtable).addr;
	direct<civ3::players::free_arrays>(c, p);
	direct<civ3::players::free_landmass_arrays>(c, p);
	p.hash().vtable() = CIV3_VTABLE(player_hash_base_vtable).addr;
	if (p.hash().buckets()) free_block(c, p.hash().buckets());
	p.hash().buckets() = 0;
	const auto lists = [&](uint32_t at) {
		direct<civ3::crt::eh_vector_destructor_iterator>(c, civ3::gaddr<void>(at), uint32_t{sizeof(TripleList::Layout)},
		                                                  int32_t{Player::count}, civ3::code_of<&civ3::triple_list::destruct>().addr);
	};
	lists(p.lists_1ed0()[0].addr);
	lists(p.hotseat_offers()[0].addr);
	const Ring ring = p.research_goals();
	ring.vtable() = CIV3_VTABLE(ring_vtable).addr;
	ring.start() = 0;
	ring.count() = 0;
	ring.changed() = 0;
	for (uint32_t k = 2; k-- > 0;) {
		p.espionage()[k].io().vtable() = CIV3_VTABLE(espionage_base_vtable).addr;
		civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, p.espionage()[k].addr));
	}
	p.culture().io().vtable() = CIV3_VTABLE(culture_vtable).addr;
	civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, p.culture().addr));
	lists(p.lists()[0].addr);
	return (civ3::direct<civ3::engine::dataio_destruct>(c, civ3::DataIO(c, p.addr)), civ3::previous_result(c));
}
} // namespace
uint32_t civ3::players::destruct_base(rc::Cpu& c, Player self) { return destruct_player_base(c, self); }
uint32_t civ3::players::destruct(rc::Cpu& c, Player self) { return destruct_player_base(c, self); }

civ3::Player civ3::players::delete_base(rc::Cpu& c, Player self, uint32_t flags) {
	direct<destruct_base>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}

civ3::Player civ3::players::delete_with(rc::Cpu& c, Player self, uint32_t flags) {
	direct<destruct>(c, self);
	delete_if(c, self.addr, flags);
	return self;
}

CIV3_ADAPTER(player_base_destruct, civ3::players::destruct_base);
CIV3_ADAPTER(player_destruct, civ3::players::destruct);
CIV3_ADAPTER(player_base_delete, civ3::players::delete_base);
CIV3_ADAPTER(player_delete, civ3::players::delete_with);

// The deleting destructors of a deal's node and list (triple_list's).
civ3::TripleNode civ3::game::triple_node_delete(rc::Cpu& c, TripleNode self, uint32_t flags) {
	self.vtable() = CIV3_VTABLE(triple_node_vtable);
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(triple_node_delete, civ3::game::triple_node_delete);

civ3::TripleList civ3::game::triple_list_delete(rc::Cpu& c, TripleList self, uint32_t flags) {
	node_list_end(c, self, CIV3_VTABLE(triple_list_vtable));
	delete_if(c, self.addr, flags);
	return self;
}
CIV3_ADAPTER(triple_list_delete, civ3::game::triple_list_delete);

// An espionage of a kind (1 the diplomat's, 2 the spy's): the DataIO, the
// base's vtable, no owner, its kind, "ESPN" and its block, 0x1c to 0x3b.
civ3::Espionage civ3::game::espionage_construct(rc::Cpu& c, Espionage e, int32_t kind) {
	civ3::direct<civ3::engine::dataio_construct>(c, e.io());
	e.io().vtable() = CIV3_VTABLE(espionage_base_vtable).addr;
	e.owner() = -1;
	e.kind() = kind;
	e.io().fourcc() = civ3::record_code(reinterpret_cast<const uint8_t*>(::source_literals::str_espn.get()), true);
	e.io().set_block(c, e, CIV3_SAVED(Espionage, owner, cost));
	return e;
}
CIV3_ADAPTER(espionage_construct, civ3::game::espionage_construct);

namespace civ3::players {

void free_arrays(rc::Cpu& c, Player p) {
	release_array(c, p.building_counts());
	release_array(c, p.improvements_ordered());
	release_array(c, p.improvement_weights());
	release_array(c, p.small_wonder_cities());
	release_array(c, p.small_wonders_announced());
	release_array(c, p.unit_type_counts());
	release_array(c, p.units_ordered());
	release_array(c, p.unit_weights());
	release_array(c, p.spaceship_parts());
	release_array(c, p.unknown_1614());
	release_array(c, p.spare_resources());
	p.arrays_allocated() = 0;
}

// Its arrays by record, unfilled but for the resources' trades, each of the
// three bytes 0, 0, 1 (a trade with none of its own); none for a count of
// none, and the trades' none where the allocation failed.
void allocate_arrays(rc::Cpu& c, Player p) {
	const Scenario scenario = the_scenario(c);
	if (const int32_t n = scenario.building_count().get()) {
		p.building_counts().set(new_block(c, u32(n) * 2));
		p.improvements_ordered().set(new_block(c, u32(scenario.building_count().get()) * 2));
		p.improvement_weights().set(new_block(c, u32(scenario.building_count().get()) * 2));
		p.small_wonder_cities().set(new_block(c, u32(scenario.building_count().get()) * 4));
		p.small_wonders_announced().set(new_block(c, u32(scenario.building_count().get())));
	}
	if (scenario.unit_type_count().get()) {
		p.unit_type_counts().set(new_block(c, u32(scenario.unit_type_count().get()) * 2));
		p.units_ordered().set(new_block(c, u32(scenario.unit_type_count().get()) * 2));
		p.unit_weights().set(new_block(c, u32(scenario.unit_type_count().get()) * 2));
	}
	if (const int32_t n = scenario.rules().spaceship_part_count().get()) p.spaceship_parts().set(new_block(c, u32(n) * 2));
	if (const int32_t goods = scenario.resource_count().get()) {
		const uint32_t entries = u32(goods) * Player::count;
		const uint32_t trades = new_block(c, entries * 3);
		if (trades && static_cast<int32_t>(entries - 1) >= 0) {
			for (uint32_t i = 0; i < entries; ++i) {
				const Bytes trade = Bytes(c, trades) + 3 * i;
				trade.at<uint8_t>(0) = 0;
				trade.at<uint8_t>(1) = 0;
				trade.at<uint8_t>(2) = 1;
			}
		}
		p.unknown_1614().set(trades);
		p.spare_resources().set(new_block(c, u32(scenario.resource_count().get())));
	}
	p.arrays_allocated() = 1;
}

// Its arrays emptied: counts, orders and weights 0, the small wonders' cities
// none, the resources' trades and spares 0.
void clear_arrays(rc::Cpu& c, Player p) {
	const Scenario scenario = the_scenario(c);
	for (int32_t b = 0; b < scenario.building_count().get(); ++b) {
		p.building_counts()[u32(b)] = 0;
		p.improvements_ordered()[u32(b)] = 0;
		p.improvement_weights()[u32(b)] = 0;
		p.small_wonder_cities()[u32(b)] = -1;
		p.small_wonders_announced()[u32(b)] = 0;
	}
	for (int32_t t = 0; t < scenario.unit_type_count().get(); ++t) {
		p.unit_type_counts()[u32(t)] = 0;
		p.units_ordered()[u32(t)] = 0;
		p.unit_weights()[u32(t)] = 0;
	}
	for (int32_t k = 0; k < scenario.rules().spaceship_part_count().get(); ++k) p.spaceship_parts()[u32(k)] = 0;
	for (int32_t g = 0; g < scenario.resource_count().get(); ++g) {
		for (uint32_t q = 0; q < Player::count; ++q) {
			const uint32_t at = (u32(g) * Player::count + q) * 3;
			p.unknown_1614()[at + 1] = 0;
			p.unknown_1614()[at].set(0);
			p.unknown_1614()[at + 2] = 0;
		}
		p.spare_resources()[u32(g)] = 0;
	}
}

// Its five arrays by landmass, of `count` dwords each, unfilled; none for
// none.
void allocate_landmass_arrays(rc::Cpu& c, Player p, int32_t count) {
	p.landmass_count() = count;
	if (count == 0) return;
	for (const Ptr<Field<int32_t>>& array : landmass_arrays(p)) array.set(new_block(c, u32(count) * sizeof(int32_t)));
}

void free_landmass_arrays(rc::Cpu& c, Player p) {
	for (const Ptr<Field<int32_t>>& array : landmass_arrays(p)) release_array(c, array);
	p.landmass_count() = 0;
}

} // namespace civ3::players

CIV3_ADAPTER(player_free_arrays, civ3::players::free_arrays);
CIV3_ADAPTER(player_allocate_arrays, civ3::players::allocate_arrays);
CIV3_ADAPTER(player_clear_arrays, civ3::players::clear_arrays);
CIV3_ADAPTER(player_allocate_landmass_arrays, civ3::players::allocate_landmass_arrays);
CIV3_ADAPTER(player_free_landmass_arrays, civ3::players::free_landmass_arrays);
