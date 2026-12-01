// The scenario's load and what goes with it (civ3/include/civ3/game/scenario_load.h):
// the BIQ data emptied, a scenario or the default rules loaded through the
// load sequence (civ3/game/biq/scenario_file.cpp), the interface's art and
// texts read anew after it, and the "BIC " record's size.
//
// The section masks that the load sequence and the BIQ file's write take
// are in the originals' frames, whose addresses they get: they are where
// the originals have them, the calls below the frame.

#include "civ3/game/audio.h"
#include "civ3/engine/state.h"
#include "civ3/globals.h"
#include "civ3/text.h"
#include "civ3/image_strings.h"
#include "civ3/engine/dataio.h"
#include "civ3/engine/window.h"
#include "civ3/engine/text.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/interface.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "platform/input.h"
#include "civ3/game/scenario_load.h"
#include "civ3/engine/files.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/map.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/game/state.h"

namespace {
namespace source_literals {

CIV3_STRING(str_fdt_prefs, "FDTPrefs");

} // namespace source_literals
} // namespace

namespace {
using civ3::Scenario;
using civ3::ScenarioBase;

constexpr uint32_t none = 0xffffffffu;
// The cursor while the scenario loads.
constexpr platform::input::SystemCursor idc_wait = platform::input::SystemCursor::wait;
// The steps of the load's progress bar, which the art's read advances.
constexpr uint32_t load_steps = 0xd;
// The masks' words (biq::load_sequence's and biq::write_file's).
constexpr uint32_t mask_words = 5;

// The scenario's sections emptied, in the original's order, each by its
// resize to 0.
namespace biq = civ3::biq;
void empty_rules_sections(ScenarioBase* s) {
	s->resize_buildings(0);
	s->resize_citizens(0);
	s->resize_cultures(0);
	s->resize_difficulties(0);
	s->resize_eras(0);
	s->resize_espionage(0);
	s->resize_experience(0);
	s->resources_resize(0);
	s->resize_governments(0);
	s->unit_types_resize(0);
	s->resize_civilizations(0);
	s->resize_techs(0);
	s->resize_worker_jobs(0);
	s->terrains_resize(0);
	s->resize_world_sizes(0);
}

void empty_map_sections(ScenarioBase* s) {
	s->resize_start_locations(0);
	s->resize_cities(0);
	s->resize_units(0);
	s->resize_colonies(0);
}

// The default rules that the scenario has are those it loaded last.
bool rules_current(Scenario* s) { return s->loaded && s->rules_kind && s->default_rules_kind == s->rules_kind; }

// The BIQ file's write's mask of the sections to write: all but the second
// word's (the map's), and none of the first where the rules are current.
void write_mask(Scenario* s, uint32_t* mask) {
	for (uint32_t k = 0; k < mask_words; ++k) mask[k] = none;
	mask[1] = 0;
	if (rules_current(s)) mask[0] = 0;
}

void write_biq(civ3::GameState& rules_state, Scenario* s, uint32_t* mask) {
	s->write_file(rules_state, ::civ3::image_strings::bic_out_tmp_name(), static_cast<uint32_t*>(mask));
}

void progress(uint32_t step, const char* text) { civ3::game::the_interface().progress(step, text); }

// The leaders, the setup and the map's sections emptied, as both the set-up
// and the default rules' load do.
void empty_players(Scenario* s) {
	s->resize_leaders(0);
	s->first_human_player = -1;
	s->game_setup.reset();
	empty_map_sections(s);
}

// How the loads end, where the rules were current before them and still
// are (`current`): the BIQ file written where the folder is the same, else
// the art read again (0x0059a760) keeping what it can; where they were not,
// the art read anew.
void after_load(civ3::GameState& rules_state, Scenario* s, bool current, uint32_t* mask) {
	if (current && !s->path_changed) {
		if (civ3::game::the_interface().busy()) progress(load_steps, 0);
		write_mask(s, mask);
		write_biq(rules_state, s, mask);
		return;
	}
	s->load_art(rules_state, current);
}

} // namespace

void civ3::ScenarioBase::set_up(civ3::GameState& rules_state) {
	ScenarioBase* s = this;
	s->old_format = 0;
	s->set_folder(::civ3::image_strings::ansi_empty.ptr());
	s->biq_size = 0;
	empty_rules_sections(s);
	s->renew_flavors(rules_state);
	s->dated_tech_count = 0;
	s->base_unit_type_count = 0;
	s->default_citizen = 0;
	s->lowest_culture_ratio = 0;
	s->lowest_culture_ratio_index = -1;
	s->game_setup.reset();
	s->default_government = 0;
	s->transition_government = -1;
	s->rules.reset();
	BiqVersion* version = &s->version;
	version->unread = 0;
	version->unknown_8 = 0;
	version->major = 12;
	version->minor = 8;
	crt::strncpy_msvc(version->description.ptr(), ::civ3::image_strings::ansi_empty.ptr(), uint32_t{sizeof(BiqVersion::description) - 1});
	version->description[sizeof(BiqVersion::description) - 1] = 0;
	crt::strncpy_msvc(version->title.ptr(), ::civ3::image_strings::ansi_empty.ptr(), uint32_t{sizeof(BiqVersion::title) - 1});
	version->title[sizeof(BiqVersion::title) - 1] = 0;
	for (uint32_t k = 0; k < mask_words; ++k) s->sections_loaded[k] = 0;
	s->resize_leaders(0);
	s->first_human_player = -1;
	s->game_setup.reset();
	empty_map_sections(s);
	s->rules_kind = 0;
}

void civ3::ScenarioBase::renew_flavors(civ3::GameState& rules_state) {
	ScenarioBase* s = this;
	if (biq::Flavors* old = s->flavors) (void)old->delete_with(1);
	void* const made = crt::operator_new(sizeof(biq::Flavors));
	s->flavors = made ? new (made) biq::Flavors(rules_state) : nullptr;
}

uint32_t civ3::ScenarioBase::record_size(civ3::GameState&) {
	Scenario* s = static_cast<civ3::Scenario*>(this);
	s->set_block(s, scenario_block);
	return static_cast<civ3::DataIO*>(s)->DataIO::block_record_size() + s->biq_size;
}

int32_t civ3::Scenario::reload(civ3::GameState& rules_state, const char* path, const uint32_t* mask) {
	Scenario* s = this;
	s->set_up(rules_state);
	return s->load_sequence(rules_state, path, mask);
}

void civ3::Scenario::load_art(civ3::GameState& rules_state, bool keep) {
	Scenario* s = this;
	uint32_t mask_storage[5]{};
	const auto mask = mask_storage;
	const platform::input::SystemCursor old_cursor = platform::input::cursor();
	platform::input::set_cursor(idc_wait);
	civ3::game::Interface& ui = civ3::game::the_interface();
	const bool shown = !ui.busy();
	if (shown) ui.progress_begin(load_steps);
	write_mask(s, mask);
	write_biq(rules_state, s, mask);
	civ3::engine::labels_load();
	progress(1, 0);
	scenario::set_script_path(rules_state);
	progress(1, 0);
	game::interface_sound_load(rules_state, reinterpret_cast<uint16_t*>(&rules_state.sound_system));
	progress(1, 0);
	ui.load_scenario_art(keep);
	if (shown) ui.end_busy();
	platform::input::set_cursor(old_cursor);
}

// The default rules' file: the scenario's rules file where it names one,
// else its rules kind's (scenario_rules_file_name, 0x0059b650, with its
// argument set).
int32_t civ3::Scenario::load_default(civ3::GameState& rules_state, bool with_third) {
	Scenario* s = this;
	uint32_t mask_storage[5]{};
	const auto mask = mask_storage;
	s->set_folder(::civ3::image_strings::ansi_empty.ptr());
	empty_players(s);
	// The original's loop skips the first word.
	for (uint32_t k = 1; k < mask_words; ++k) s->sections_loaded[k] = 0;
	const bool was_current = rules_current(s);
	int32_t r = 0;
	if (!rules_current(s) || s->rules_file[0]) {
		s->default_rules_kind = s->rules_kind;
		for (uint32_t k = 0; k < mask_words; ++k) mask[k] = 0;
		mask[0] = none;
		if (with_third) mask[2] = 1;
		const char* const file = s->rules_file[0] ? s->rules_file.ptr()
		                      : s->rules_kind == 2 ? ::civ3::source_literals::str_civ3f_bix.ptr()
		                                           : ::civ3::source_literals::str_conquests_biq.ptr();
		r = s->load_sequence(rules_state, static_cast<const char*>(file), static_cast<const uint32_t*>(mask));
		s->default_rules_kind = s->rules_kind;
	}
	// Whatever the load did, by the rules before it.
	after_load(rules_state, s, was_current, mask);
	return r;
}

int32_t civ3::Scenario::load(civ3::GameState& rules_state, const char* path, const char* folder, const uint32_t* mask, uint32_t screen_arg) {
	Scenario* s = this;
	uint32_t write_storage[5]{};
	const auto write = write_storage;
	civ3::game::Interface& ui = civ3::game::the_interface();
	ui.scenario_screen_open(static_cast<int32_t>(screen_arg));
	int32_t r = 1;
	const char* file = path;
	bool chosen = file && file[0];
	if (!chosen) {
		file = ui.scenario_screen_run();
		if (file[0]) {
			prefs::write_string(rules_state, ::civ3::source_literals::str_latest_scenario.ptr(), file);
			chosen = file[0] != 0;
		}
	}
	if (chosen) {
		if (!s->from_saved_game) {
			if (folder) s->find_folder(folder);
			else s->set_folder(file);
		}
		const bool was_current = rules_current(s);
		r = s->load_sequence(rules_state, file, mask);
		if (s->loaded) after_load(rules_state, s, was_current && rules_current(s), write);
	}
	ui.scenario_screen_close();
	return r;
}

namespace civ3::scenario {

// Its folder's script file as the scripts' path (0x0054d380): Script.txt
// through the scenario's folders, by way of the game's temporary string.
void set_script_path(civ3::GameState& rules_state) {
	temp_str()[0] = 0;
	temp_str().assign((image_strings::script_file()));
	char* const path = rules_state.scenario.resolve(rules_state, temp_str().ptr(), true);
	civ3::game::the_interface().set_popup_script(static_cast<const char*>(path));
}

// The preferences' FDTPrefs, the dates' calendar: 0 but for its four
// numbers 3152, 7594, 3 and 9461, which give 1 to 4.
void read_calendar(civ3::GameState& rules_state) {
	const int32_t v = prefs::read_int(rules_state, ::source_literals::str_fdt_prefs.ptr(), 0, 0);
	int32_t calendar = 0;
	if (v == 0xc50) calendar = 1;
	else if (v == 0x1daa) calendar = 2;
	else if (v == 3) calendar = 3;
	else if (v == 0x24f5) calendar = 4;
	rules_state.date_calendar = calendar;
}

} // namespace civ3::scenario

// The two players' LEAD records swapped through a copy of the frame
// (0x00599cf0's, 0x78 below the entry), where the scenario has leaders and
// a human one; then every start location, city, unit and colony of either
// player's (owner type 3) the other's.
void civ3::Scenario::swap_players(int32_t a, int32_t b) {
	Scenario* s = this;
	ZeroFilled<biq::Leader> temp_storage;
	biq::Leader* temp = temp_storage.get();
	if (s->leader_count > 0 && s->first_human_player > -1) {
		const auto leader = [&](int32_t i) -> biq::Leader* { return (s->leaders + static_cast<uint32_t>(i)); };
		temp->assign(leader(a));
		leader(a)->assign(leader(b));
		leader(b)->assign(temp);
	}
	constexpr int32_t player_owner = 3;
	const auto swap = [&](auto owner_type, auto& owner) {
		if (owner_type != player_owner) return;
		if (owner == a) owner = b;
		else if (owner == b) owner = a;
	};
	for (int32_t i = 0; i < s->start_location_count; ++i) {
		biq::StartLocation* l = &s->start_locations[static_cast<uint32_t>(i)];
		swap(l->owner_type, l->owner);
	}
	for (int32_t i = 0; i < s->city_count; ++i) {
		biq::City* city = &s->cities[static_cast<uint32_t>(i)];
		swap(city->owner_type, city->owner);
	}
	for (int32_t i = 0; i < s->unit_count; ++i) {
		biq::Unit* u = &s->units[static_cast<uint32_t>(i)];
		swap(u->owner_type, u->owner);
	}
	for (int32_t i = 0; i < s->colony_count; ++i) {
		biq::Colony* col = &s->colonies[static_cast<uint32_t>(i)];
		swap(col->owner_type, col->owner);
	}
}

// The LEAD records cut to the playable civilizations' count (GAME's, else
// the RACE records'), where the scenario has more of them and a human one:
// the first ones copied into a new array, the old one destroyed, and the BIQ
// file written; then the map's count of civilizations kept to it, 1 to 31.
void civ3::Scenario::set_up_leaders(civ3::GameState& rules_state) {
	Scenario* s = this;
	uint32_t mask_storage[5]{};
	const auto mask = mask_storage;
	int32_t civs = s->game_setup.playable_civ_count;
	if (!civs) civs = s->civilization_count;
	if (s->leader_count > 0 && s->first_human_player > -1 && s->leader_count > civs) {
		biq::Leader* old = s->leaders;
		s->leaders = nullptr;
		s->resize_leaders(civs);
		for (int32_t i = 0; i < s->leader_count; ++i) {
			const uint32_t at = static_cast<uint32_t>(i);
			((s->leaders + at))->assign((old + at));
		}
		if (old) crt::delete_array(old);
		write_mask(s, mask);
		write_biq(rules_state, s, mask);
	}
	Map* map = &rules_state.scenario.map;
	if (map->civ_count > civs) map->civ_count = civs < 1 ? 1 : civs > 31 ? 31 : civs;
}

// The rules part of a scenario (its 0x1c on: rules_kind, then rules_file at
// 3 into it). A loader's request mask of its five words, every section
// asked (0x0059b630); and the file of its default rules (0x0059b650): with
// `own`, its rules_file where it names one, else civ3F.bix's for a
// rules_kind of 2 and conquests.biq's for any other. The scenario's loads
// inline both.
void civ3::scenario::set_all_sections(uint32_t* mask) {
	const auto words = mask;
	for (uint32_t k = 0; k < mask_words; ++k) words[k] = none;
}
const char* civ3::scenario::RulesHeader::file_name(bool own) {
	RulesHeader* header = this;
	if (own && header->file[0]) return static_cast<const char*>(header->file.ptr());
	return header->kind == 2 ? source_literals::str_civ3f_bix.ptr() : source_literals::str_conquests_biq.ptr();
}
