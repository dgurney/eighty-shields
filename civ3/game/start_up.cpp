// The scenario's start-up (civ3/include/civ3/game/start_up.h).

#include "civ3/source_literals.h"
#include "civ3/game/biq/flavor.h"
#include "platform/input.h"
#include "civ3/game/start_up.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/id_list.h"
#include "civ3/game/tile.h"
#include "civ3/game/install.h"
#include "civ3/game/audio.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/guest/override.h"
#include "civ3/game/interface.h"
#include "civ3/game/state.h"
#include "civ3/net/state.h"

namespace civ3::game {

namespace {

// The slots each list by id starts with.
constexpr int32_t list_capacity = 100;
constexpr uint32_t list_bytes = list_capacity * sizeof(IdSlot);
// The key that, held at start-up, leaves the sound off.
constexpr platform::input::Key vk_shift = platform::input::Key::shift;

// A list by id made anew as the start-up inlines it: its old slots, with
// their objects deleted (id_list_clear's 1), freed, then 100 new ones,
// none in use and none free. The static constructors leave each list
// without slots (0x00537c14 and the others), and nothing else runs before
// the start-up, which runs once, so the old ones are never there.
void make_anew(IdList* list) {
	if (list->slots) {
		id_list::clear(list, true);
		crt::operator_delete(static_cast<void*>(list->slots));
		list->slots = 0;
	}
	list->capacity = list_capacity;
	list->slots = civ3::cast<civ3::IdSlot*>(crt::operator_new(list_bytes));
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
	for (int32_t k = 0; k < list->capacity; ++k) {
		list->slots[k].next_free = -1;
		list->slots[k].item = 0;
	}
}

} // namespace

bool scenario_start_up(Scenario* self) {
	if (install::startup_init()) return true;
	prefs::read_setup(0);
	self->map_zoomed = prefs::read_int(civ3::cast<const char*>(::civ3::source_literals::str_map_zoom.ptr()), 0, 0) != 0;
	if (!platform::input::is_key_down(vk_shift) &&
	    prefs::read_int(civ3::cast<const char*>(::civ3::source_literals::str_no_sound.ptr()), 0, 0) == 0)
		sound_set_up(reinterpret_cast<uint16_t*>(&sound_system()));
	game::the_interface().start_up_screens(self);
	make_anew(&the_unit_list());
	// The tiles' units, whose slots hold values rather than objects.
	TileUnits* tile_units = &the_tile_units();
	if (tile_units->slots) crt::operator_delete(static_cast<void*>(tile_units->slots));
	tile_units->capacity = list_capacity;
	tile_units->no_unit = -1;
	tile_units->slots = civ3::cast<civ3::TileUnitSlot*>(crt::operator_new(list_capacity * sizeof(TileUnitSlot)));
	tile_units_reset(tile_units);
	for (IdList* list : std::initializer_list<IdList*>{&the_city_list(), &the_colony_list(), &the_airbase_list(), &the_radar_tower_list()})
		make_anew(list);
	civ3::id_list::reset(&the_outpost_list(), list_capacity);
	civ3::id_list::reset(&the_victory_location_list(), list_capacity);
	game::the_interface().start_up_advisor_words();
	for (uint32_t p = 0; p < Player::count; ++p) player(p)->id = static_cast<int32_t>(p);
	biq::flavors::reset(self->flavors);
	return false;
}

void tile_units_reset(TileUnits* self) {
	self->free_head = -1;
	self->free_count = 0;
	self->last = -1;
	for (int32_t k = 0; k < self->capacity; ++k) {
		self->slots[k].next = -1;
		self->slots[k].unit = 0;
	}
}

} // namespace civ3::game

