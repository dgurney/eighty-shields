// The scenario's start-up (civ3/include/civ3/game/start_up.h).

#include "civ3/ui/main_screen.h"
#include "civ3/source_literals.h"
#include "civ3/game/biq/flavor.h"
#include "platform/input.h"
#include "civ3/game/start_up.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/id_list.h"
#include "civ3/game/tile.h"
#include "civ3/game/install.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/guest/override.h"
#include "civ3/ui/screens_start_up.h"

namespace civ3::game {

namespace {

CIV3_GLOBAL(the_advisors, advisors, AdvisorsForm);
CIV3_GLOBAL_ALIAS(advice_value, advisors, (the_advisors)(::civ3::GlobalMemory{}).native().mood);
CIV3_GLOBAL_ALIAS(advisor_map_view, advisors, (the_advisors)(::civ3::GlobalMemory{}).native().advisor_map);
CIV3_GLOBAL_ALIAS(advisor_sprites, advisors, (the_advisors)(::civ3::GlobalMemory{}).native().advisor_pictures);
CIV3_GLOBAL(the_palace_view, palace_view, PalaceView);
CIV3_GLOBAL(the_demographics, demographics, Demographics);
CIV3_GLOBAL(the_aerial_view, aerial_view, AerialView);
CIV3_GLOBAL(the_city_form, city_form, CityForm);
CIV3_GLOBAL_ALIAS(building_icons, city_form, (the_city_form)(::civ3::GlobalMemory{}).native().improvement_icons_small);
CIV3_GLOBAL_ALIAS(city_form_open, city_form, (the_city_form)(::civ3::GlobalMemory{}).native().open);
CIV3_GLOBAL_ALIAS(wonder_splash_eye_sprite, city_form, (the_city_form)(::civ3::GlobalMemory{}).native().city_view_pictures);
CIV3_GLOBAL(the_diplomacy_form, diplomacy_form, DiplomacyForm);
CIV3_GLOBAL_ALIAS(diplomacy_form_is_open, diplomacy_form, (the_diplomacy_form)(::civ3::GlobalMemory{}).native().open);
CIV3_GLOBAL(the_advisor_words, advisor_words, AdvisorWords);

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
		direct<id_list::clear>(c, list, true);
		direct<crt::operator_delete>(c, gaddr<void>(list.slots().get()));
		list.slots().set(0);
	}
	list.capacity() = list_capacity;
	list.slots().set(direct<crt::operator_new>(c, list_bytes).as<civ3::IdSlot>());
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
	self.map_zoomed() = direct<prefs::read_int>(c, ::civ3::source_literals::str_map_zoom.ptr().as<const char>(), 0, 0) != 0;
	if (!(platform::input::asynchronous_key_state(c, vk_shift) & key_down) &&
	    direct<prefs::read_int>(c, ::civ3::source_literals::str_no_sound.ptr().as<const char>(), 0, 0) == 0)
		direct<sound_set_up>(c, sound_system(c).ptr().as<uint16_t>());
	direct<ui::main_screen_init>(c, civ3::the_main_screen(c));
	direct<ui::map_renderer_init>(c, civ3::cast<MapRenderer>(c, self.map().renderer()), 0, 0, self.screen_width().get(),
	                              self.screen_height().get(), self.map());
	direct<ui::advisors_init>(c, the_advisors(c));
	direct<ui::palace_view_init>(c, the_palace_view(c));
	direct<ui::demographics_init>(c, the_demographics(c));
	direct<ui::aerial_view_init>(c, the_aerial_view(c));
	direct<ui::city_form_init>(c, the_city_form(c));
	direct<ui::diplomacy_form_init>(c, the_diplomacy_form(c));
	make_anew(c, the_unit_list(c));
	// The tiles' units, whose slots hold values rather than objects.
	const TileUnits tile_units = the_tile_units(c);
	if (tile_units.slots().get()) direct<crt::operator_delete>(c, gaddr<void>(tile_units.slots().get()));
	tile_units.capacity() = list_capacity;
	tile_units.no_unit() = -1;
	tile_units.slots().set(direct<crt::operator_new>(c, list_capacity * sizeof(TileUnitSlotLayout)).as<civ3::TileUnitSlot>());
	direct<tile_units_reset>(c, tile_units);
	for (const IdList& list : {the_city_list(c), colonies(c), airbases(c), radar_towers(c)})
		make_anew(c, list);
	civ3::direct<civ3::id_list::reset>(c, outposts(c), list_capacity);
	civ3::direct<civ3::id_list::reset>(c, victory_locations(c), list_capacity);
	direct<ui::advisor_words_init>(c, the_advisor_words(c));
	for (uint32_t p = 0; p < Player::count; ++p) player(c, p).id() = static_cast<int32_t>(p);
	direct<biq::flavors::reset>(c, *self.flavors());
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
