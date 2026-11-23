// The scenario's start-up (civ3/include/civ3/game/start_up.h).

#include "platform/input.h"
#include "civ3/game/start_up.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/id_list.h"
#include "civ3/game/install.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screens_start_up.h"

CIV3_HAND_WRITTEN(id_list_clear);
CIV3_HAND_WRITTEN(id_list_reset);
CIV3_HAND_WRITTEN(flavors_reset);
CIV3_HAND_WRITTEN(sound_set_up);

namespace civ3::game {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The slots each list by id starts with.
constexpr int32_t list_capacity = 100;
constexpr uint32_t list_bytes = list_capacity * sizeof(IdSlotLayout);
// GetAsyncKeyState's key and the bit of its answer while the key is down.
constexpr uint32_t vk_shift = 0x10, key_down = 0x8000;

// A list by id made anew as the start-up inlines it: its old slots, with
// their objects deleted (id_list_clear's 1), freed, then 100 new ones,
// none in use and none free. The static constructors leave each list
// without slots (0x00537c14 and the others), and nothing else runs before
// the start-up, which runs once, so the old ones are never there.
void make_anew(rc::Cpu& c, IdList list) {
	if (list.slots().get()) {
		call_method(c, civ3_id_list_clear, list.addr, {1});
		direct<crt::operator_delete>(c, gaddr<void>(list.slots().get()));
		list.slots().set(0);
	}
	list.capacity() = list_capacity;
	list.slots().set(direct<crt::operator_new>(c, list_bytes).addr);
	list.free_head() = -1;
	list.free_count() = 0;
	list.last() = -1;
	for (int32_t k = 0; k < list.capacity(); ++k) {
		list.slots()[u32(k)].next_free() = -1;
		list.slots()[u32(k)].item() = 0;
	}
}

} // namespace

bool scenario_start_up(rc::Cpu& c, Scenario self) {
	if (direct<install::startup_init>(c)) return true;
	direct<prefs::read_setup>(c, 0);
	self.map_zoomed() = direct<prefs::read_int>(c, gaddr<const char>(globals::str_map_zoom), 0, 0) != 0;
	if (!(platform::input::asynchronous_key_state(c, vk_shift) & key_down) &&
	    direct<prefs::read_int>(c, gaddr<const char>(globals::str_no_sound), 0, 0) == 0)
		call_method(c, civ3_sound_set_up, globals::sound_system);
	direct<ui::main_screen_init>(c, MainScreen(c, globals::main_screen));
	direct<ui::map_renderer_init>(c, MapRenderer(c, self.map().addr + Map::renderer_at), 0, 0, self.screen_width().get(),
	                              self.screen_height().get(), self.map());
	direct<ui::advisors_init>(c, AdvisorsForm(c, globals::advisors));
	direct<ui::palace_view_init>(c, PalaceView(c, globals::palace_view));
	direct<ui::demographics_init>(c, Demographics(c, globals::demographics));
	direct<ui::aerial_view_init>(c, AerialView(c, globals::aerial_view));
	direct<ui::city_form_init>(c, CityForm(c, globals::city_form));
	direct<ui::diplomacy_form_init>(c, DiplomacyForm(c, globals::diplomacy_form));
	make_anew(c, the_unit_list(c));
	// The tiles' units, whose slots hold values rather than objects.
	const TileUnits tile_units = the_tile_units(c);
	if (tile_units.slots().get()) direct<crt::operator_delete>(c, gaddr<void>(tile_units.slots().get()));
	tile_units.capacity() = list_capacity;
	tile_units.no_unit() = -1;
	tile_units.slots().set(direct<crt::operator_new>(c, list_bytes).addr);
	direct<tile_units_reset>(c, tile_units);
	for (const uint32_t list : {globals::city_list, globals::colony_list, globals::airbase_list, globals::radar_tower_list})
		make_anew(c, IdList(c, list));
	call_method(c, civ3_id_list_reset, globals::outpost_list, {u32(list_capacity)});
	call_method(c, civ3_id_list_reset, globals::victory_location_list, {u32(list_capacity)});
	direct<ui::advisor_words_init>(c, AdvisorWords(c, globals::advisor_words));
	for (uint32_t p = 0; p < Player::count; ++p) player(c, p).id() = static_cast<int32_t>(p);
	call_method(c, civ3_flavors_reset, self.flavors().get());
	return false;
}

void tile_units_reset(rc::Cpu&, TileUnits self) {
	self.free_head() = -1;
	self.free_count() = 0;
	self.last() = -1;
	for (int32_t k = 0; k < self.capacity(); ++k) {
		self.slots()[u32(k)].next() = -1;
		self.slots()[u32(k)].unit() = 0;
	}
}

} // namespace civ3::game

CIV3_ADAPTER(scenario_start_up, civ3::game::scenario_start_up);
CIV3_ADAPTER(tile_units_reset, civ3::game::tile_units_reset);
