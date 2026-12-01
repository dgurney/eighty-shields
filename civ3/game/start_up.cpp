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
#include "civ3/exe_names.h"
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
void make_anew(civ3::GameState& rules_state, IdList* list) {
	if (list->slots) {
		list->clear(rules_state, true);
		crt::operator_delete(static_cast<void*>(list->slots));
		list->slots = 0;
	}
	list->capacity = list_capacity;
	list->slots = static_cast<civ3::IdSlot*>(crt::operator_new(list_bytes));
	list->free_head = -1;
	list->free_count = 0;
	list->last = -1;
	for (int32_t k = 0; k < list->capacity; ++k) {
		list->slots[k].next_free = -1;
		list->slots[k].item = 0;
	}
}

} // namespace

} // namespace civ3::game

bool civ3::Scenario::start_up(civ3::GameState& rules_state) {
	Scenario* self = this;
	if (install::startup_init(rules_state)) return true;
	prefs::read_setup(rules_state, 0);
	self->map_zoomed = prefs::read_int(rules_state, ::civ3::source_literals::str_map_zoom.ptr(), 0, 0) != 0;
	if (!platform::input::is_key_down(game::vk_shift) &&
	    prefs::read_int(rules_state, ::civ3::source_literals::str_no_sound.ptr(), 0, 0) == 0)
		game::sound_set_up(rules_state, reinterpret_cast<uint16_t*>(&rules_state.sound_system));
	game::the_interface().start_up_screens(self);
	game::make_anew(rules_state, &rules_state.unit_list);
	// The tiles' units, whose slots hold values rather than objects.
	TileUnits* tile_units = &rules_state.tile_units;
	if (tile_units->slots) crt::operator_delete(static_cast<void*>(tile_units->slots));
	tile_units->capacity = game::list_capacity;
	tile_units->no_unit = -1;
	tile_units->slots = static_cast<civ3::TileUnitSlot*>(crt::operator_new(game::list_capacity * sizeof(TileUnitSlot)));
	tile_units->reset();
	for (IdList* list : std::initializer_list<IdList*>{&rules_state.city_list, &rules_state.colony_list, &rules_state.airbase_list, &rules_state.radar_tower_list})
		game::make_anew(rules_state, list);
	rules_state.outpost_list.reset(rules_state, game::list_capacity);
	rules_state.victory_location_list.reset(rules_state, game::list_capacity);
	game::the_interface().start_up_advisor_words();
	for (uint32_t p = 0; p < Player::count; ++p) player(rules_state, p)->id = static_cast<int32_t>(p);
	self->flavors->reset(rules_state);
	return false;
}

void civ3::TileUnits::reset() {
	TileUnits* self = this;
	self->free_head = -1;
	self->free_count = 0;
	self->last = -1;
	for (int32_t k = 0; k < self->capacity; ++k) {
		self->slots[k].next = -1;
		self->slots[k].unit = 0;
	}
}

