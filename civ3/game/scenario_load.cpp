// The scenario's load and what goes with it (civ3/include/civ3/game/scenario_load.h):
// the BIQ data emptied, a scenario or the default rules loaded through the
// load sequence (civ3/game/biq/scenario_file.cpp), the interface's art and
// texts read anew after it, and the "BIC " record's size.
//
// The section masks that the load sequence and the BIQ file's write take
// are in the originals' frames, whose addresses they get: they are where
// the originals have them, the calls below the frame.

#include "platform/input.h"
#include "civ3/game/scenario_load.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/map.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/override.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/scenario_art.h"

CIV3_HAND_WRITTEN(scenario_resize_buildings);
CIV3_HAND_WRITTEN(scenario_resize_citizens);
CIV3_HAND_WRITTEN(scenario_resize_cultures);
CIV3_HAND_WRITTEN(scenario_resize_difficulties);
CIV3_HAND_WRITTEN(scenario_resize_eras);
CIV3_HAND_WRITTEN(scenario_resize_espionage);
CIV3_HAND_WRITTEN(scenario_resize_experience);
CIV3_HAND_WRITTEN(resources_resize);
CIV3_HAND_WRITTEN(scenario_resize_governments);
CIV3_HAND_WRITTEN(unit_types_resize);
CIV3_HAND_WRITTEN(scenario_resize_civilizations);
CIV3_HAND_WRITTEN(scenario_resize_techs);
CIV3_HAND_WRITTEN(scenario_resize_worker_jobs);
CIV3_HAND_WRITTEN(terrains_resize);
CIV3_HAND_WRITTEN(scenario_resize_world_sizes);
CIV3_HAND_WRITTEN(scenario_resize_leaders);
CIV3_HAND_WRITTEN(scenario_resize_start_locations);
CIV3_HAND_WRITTEN(scenario_resize_cities);
CIV3_HAND_WRITTEN(scenario_resize_units);
CIV3_HAND_WRITTEN(scenario_resize_colonies);
CIV3_HAND_WRITTEN(biq_game_setup_reset);
CIV3_HAND_WRITTEN(biq_rules_reset);
CIV3_HAND_WRITTEN(strncpy);
CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_HAND_WRITTEN(interface_sound_load);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(script_set_path);
CIV3_HAND_WRITTEN(message_log_begin_progress);
CIV3_HAND_WRITTEN(message_log_progress);
CIV3_HAND_WRITTEN(labels_load);
CIV3_HAND_WRITTEN(scenario_screen_construct);
CIV3_HAND_WRITTEN(scenario_screen_destruct);
CIV3_HAND_WRITTEN(scenario_screen_run);
CIV3_HAND_WRITTEN(biq_leader_reset);
CIV3_HAND_WRITTEN(biq_leader_set_start_tech_count);
CIV3_HAND_WRITTEN(biq_leader_set_start_unit_count);
CIV3_HAND_WRITTEN(biq_leader_assign);

namespace {

namespace globals = civ3::globals;
using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

constexpr uint32_t none = 0xffffffffu;
// LoadCursorA's IDC_WAIT.
constexpr uint32_t idc_wait = 0x7f02;
// The steps of the load's progress bar, which the art's read advances.
constexpr uint32_t load_steps = 0xd;
// The masks' words (biq::load_sequence's and biq::write_file's).
constexpr uint32_t mask_words = 5;
constexpr uint32_t leader_size = static_cast<uint32_t>(sizeof(civ3::biq::Leader::Layout));

// The scenario's sections emptied, in the original's order, each by its
// resize to 0.
constexpr rc::HostFn first_resizes[] = {
	civ3_scenario_resize_buildings,   civ3_scenario_resize_citizens,    civ3_scenario_resize_cultures,
	civ3_scenario_resize_difficulties, civ3_scenario_resize_eras,       civ3_scenario_resize_espionage,
	civ3_scenario_resize_experience,  civ3_resources_resize,            civ3_scenario_resize_governments,
	civ3_unit_types_resize,           civ3_scenario_resize_civilizations, civ3_scenario_resize_techs,
	civ3_scenario_resize_worker_jobs, civ3_terrains_resize,             civ3_scenario_resize_world_sizes,
};
// The map's sections, emptied last, after the leaders.
constexpr rc::HostFn map_resizes[] = {civ3_scenario_resize_start_locations, civ3_scenario_resize_cities,
                                      civ3_scenario_resize_units, civ3_scenario_resize_colonies};

// The default rules that the scenario has are those it loaded last.
bool rules_current(const Scenario& s) { return s.loaded() && s.rules_kind() && s.default_rules_kind() == s.rules_kind(); }

// The BIQ file's write's mask of the sections to write: all but the second
// word's (the map's), and none of the first where the rules are current.
void write_mask(Cpu& c, const Scenario& s, uint32_t mask) {
	for (uint32_t k = 0; k < mask_words; ++k) wr(c, mask + 4 * k, none);
	wr(c, mask + 4, 0);
	if (rules_current(s)) wr(c, mask, 0);
}

void write_biq(Cpu& c, uint32_t depth, const Scenario& s, uint32_t mask) {
	civ3::direct_at<civ3::biq::write_file>(c, depth, s, gaddr<const char>(rd(c, globals::bic_out_tmp_name)),
	                                       gaddr<uint32_t>(mask));
}

void progress(Cpu& c, uint32_t depth, uint32_t steps, uint32_t step) {
	civ3::method_at(c, depth, civ3_message_log_progress, globals::main_gui, {steps, step});
}

// The leaders, the setup and the map's sections emptied, as both the set-up
// and the default rules' load do.
void empty_players(Cpu& c, uint32_t depth, const Scenario& s) {
	civ3::method_at(c, depth, civ3_scenario_resize_leaders, s.addr, {0});
	s.first_human_player() = -1;
	civ3::method_at(c, depth, civ3_biq_game_setup_reset, s.game_setup().addr);
	for (const rc::HostFn resize : map_resizes) civ3::method_at(c, depth, resize, s.addr, {0});
}

// How the loads end, where the rules were current before them and still
// are (`current`): the BIQ file written where the folder is the same, else
// the art read again (0x0059a760) keeping what it can; where they were not,
// the art read anew.
void after_load(Cpu& c, uint32_t depth, const Scenario& s, bool current, uint32_t mask) {
	if (current && !s.path_changed()) {
		if (rd(c, globals::cursor_busy_flag) & 0xff) progress(c, depth, load_steps, 0);
		write_mask(c, s, mask);
		write_biq(c, depth, s, mask);
		return;
	}
	civ3::direct_at<civ3::scenario::load_art>(c, depth, s, current);
}

} // namespace

namespace civ3::scenario {

void set_up(Cpu& c, Scenario s) {
	s.old_format() = 0;
	direct<paths::scenario_set_folder>(c, s, gaddr<const char>(globals::ansi_empty));
	s.biq_size() = 0;
	for (const rc::HostFn resize : first_resizes) call_method(c, resize, s.addr, {0});
	direct<renew_flavors>(c, s);
	s.dated_tech_count() = 0;
	s.base_unit_type_count() = 0;
	s.default_citizen() = 0;
	s.lowest_culture_ratio() = 0;
	s.lowest_culture_ratio_index() = -1;
	call_method(c, civ3_biq_game_setup_reset, s.game_setup().addr);
	s.default_government() = 0;
	s.transition_government() = -1;
	call_method(c, civ3_biq_rules_reset, s.rules().addr);
	const BiqVersion version = s.version();
	version.unread() = 0;
	version.unknown_8() = 0;
	version.major() = 12;
	version.minor() = 8;
	call(c, civ3_strncpy, {version.description().addr, globals::ansi_empty, sizeof(BiqVersion::Layout::description) - 1});
	version.description().bytes()[sizeof(BiqVersion::Layout::description) - 1] = 0;
	call(c, civ3_strncpy, {version.title().addr, globals::ansi_empty, sizeof(BiqVersion::Layout::title) - 1});
	version.title().bytes()[sizeof(BiqVersion::Layout::title) - 1] = 0;
	for (uint32_t k = 0; k < mask_words; ++k) s.sections_loaded()[k] = 0;
	call_method(c, civ3_scenario_resize_leaders, s.addr, {0});
	s.first_human_player() = -1;
	call_method(c, civ3_biq_game_setup_reset, s.game_setup().addr);
	for (const rc::HostFn resize : map_resizes) call_method(c, resize, s.addr, {0});
	s.rules_kind() = 0;
}

void renew_flavors(Cpu& c, Scenario s) {
	if (const uint32_t old = s.flavors().get()) call_virtual(c, old, 0, {1});
	uint32_t made = direct_at<crt::operator_new>(c, 0x14, 0x1cu).addr;
	if (made) made = direct_at<biq::flavors::construct>(c, 0x14, biq::Flavors(c, made)).addr;
	s.flavors().set(made);
}

uint32_t record_size(Cpu& c, Scenario s) {
	s.io().set_block(c, s.biq_size().addr, s.file().addr, sizeof(Scenario::Layout::file));
	return call_method(c, civ3_dataio_record_size, s.addr) + s.biq_size();
}

int32_t reload(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask) {
	direct_at<set_up>(c, 4, s);
	return direct_at<biq::load_sequence>(c, 4, s, path, mask);
}

void load_art(Cpu& c, Scenario s, bool keep) {
	constexpr uint32_t depth = 0x24;
	const uint32_t mask = c.esp - 0x14;
	const uint32_t old_cursor = civ3::platform_at<platform::input::cursor>(c, depth);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait));
	const bool shown = (rd(c, globals::cursor_busy_flag) & 0xff) == 0;
	if (shown) method_at(c, depth, civ3_message_log_begin_progress, globals::main_gui, {load_steps, 1, 0});
	write_mask(c, s, mask);
	write_biq(c, depth, s, mask);
	call_at(c, depth, civ3_labels_load);
	progress(c, depth, 1, 0);
	direct_at<set_script_path>(c, depth);
	progress(c, depth, 1, 0);
	method_at(c, depth, civ3_interface_sound_load, globals::sound_system);
	progress(c, depth, 1, 0);
	direct_at<ui::unit_art_load_palettes>(c, depth, globals::unit_art);
	progress(c, depth, 1, 0);
	direct_at<ui::interface_load_art>(c, depth);
	progress(c, depth, 1, 0);
	direct_at<ui::citizen_art_load>(c, depth, globals::citizen_art);
	progress(c, depth, 1, 0);
	direct_at<ui::main_screen_load_leaders>(c, depth, globals::main_screen);
	progress(c, depth, 1, 0);
	direct_at<ui::city_form_load_art>(c, depth, CityForm(c, globals::city_form));
	progress(c, depth, 1, 0);
	direct_at<ui::advisors_load_all>(c, depth, AdvisorsForm(c, globals::advisors));
	progress(c, depth, 1, 0);
	direct_at<ui::diplomacy_form_load_tables>(c, depth, globals::diplomacy_form);
	progress(c, depth, 1, 0);
	direct_at<ui::civilopedia_read>(c, depth, Civilopedia(c, globals::civilopedia), globals::str_civilopedia_file,
	                                globals::str_pedia_icons, static_cast<uint8_t>(keep));
	progress(c, depth, 1, 0);
	direct_at<ui::history_book_load_art>(c, depth, HistoryBook(c, globals::history_book));
	progress(c, depth, 1, 0);
	direct_at<ui::main_gui_load_art>(c, depth, MainGui(c, globals::main_gui));
	progress(c, depth, 1, 0);
	if (shown) {
		if ((rd(c, globals::cursor_busy_flag) & 0xff) || method_at(c, depth, civ3_window_shown, globals::cursor_object)) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, rd(c, globals::cursor_handle));
			rc::wr8(c.mem, globals::cursor_busy_flag, 0);
		}
		method_at(c, depth, civ3_form_reset, globals::cursor_object);
	}
	civ3::platform_at<platform::input::set_cursor>(c, depth, old_cursor);
}

// The default rules' file: the scenario's rules file where it names one,
// else its rules kind's (scenario_rules_file_name, 0x0059b650, with its
// argument set).
int32_t load_default(Cpu& c, Scenario s, bool with_third) {
	constexpr uint32_t depth = 0x24;
	const uint32_t mask = c.esp - 0x14;
	direct_at<paths::scenario_set_folder>(c, depth, s, gaddr<const char>(globals::ansi_empty));
	empty_players(c, depth, s);
	// The original's loop skips the first word.
	for (uint32_t k = 1; k < mask_words; ++k) s.sections_loaded()[k] = 0;
	const bool was_current = rules_current(s);
	int32_t r = 0;
	if (!rules_current(s) || s.rules_file().bytes()[0]) {
		s.default_rules_kind() = s.rules_kind().get();
		for (uint32_t k = 0; k < mask_words; ++k) wr(c, mask + 4 * k, 0);
		wr(c, mask, none);
		if (with_third) wr(c, mask + 8, 1);
		const uint32_t file = s.rules_file().bytes()[0] ? s.rules_file().addr
		                      : s.rules_kind() == 2 ? globals::str_civ3f_bix
		                                           : globals::str_conquests_biq;
		r = direct_at<biq::load_sequence>(c, depth, s, gaddr<const char>(file), gaddr<const uint32_t>(mask));
		s.default_rules_kind() = s.rules_kind().get();
	}
	// Whatever the load did, by the rules before it.
	after_load(c, depth, s, was_current, mask);
	return r;
}

int32_t load(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const char> folder, gaddr<const uint32_t> mask,
             uint32_t screen_arg) {
	constexpr uint32_t depth = 0x293c;
	const uint32_t screen = c.esp - 0x2918, write = c.esp - 0x292c;
	method_at(c, depth, civ3_scenario_screen_construct, screen, {screen_arg});
	int32_t r = 1;
	uint32_t file = path.addr;
	bool chosen = file && rc::rd8(c.mem, file);
	if (!chosen) {
		method_at(c, depth, civ3_scenario_screen_run, screen);
		file = screen + 0x854;
		if (rc::rd8(c.mem, file)) {
			direct_at<prefs::write_string>(c, depth, gaddr<const char>(globals::str_latest_scenario), gaddr<const char>(file));
			chosen = rc::rd8(c.mem, file) != 0;
		}
	}
	if (chosen) {
		if (!s.from_saved_game()) {
			if (folder.addr) direct_at<paths::scenario_find_folder>(c, depth, s, folder);
			else direct_at<paths::scenario_set_folder>(c, depth, s, gaddr<const char>(file));
		}
		const bool was_current = rules_current(s);
		r = direct_at<biq::load_sequence>(c, depth, s, gaddr<const char>(file), mask);
		if (s.loaded()) after_load(c, depth, s, was_current && rules_current(s), write);
	}
	method_at(c, depth, civ3_scenario_screen_destruct, screen);
	return r;
}

// Its folder's script file as the scripts' path (0x0054d380): Script.txt
// through the scenario's folders, by way of the game's temporary string.
void set_script_path(Cpu& c) {
	rc::wr8(c.mem, globals::temp_str, 0);
	copy_str(c, globals::temp_str, rd(c, globals::script_file));
	const uint32_t path =
	    direct<paths::scenario_resolve>(c, Scenario(c, globals::scenario), gaddr<const char>(globals::temp_str), true).addr;
	call(c, civ3_script_set_path, {path});
}

// The preferences' FDTPrefs, the dates' calendar: 0 but for its four
// numbers 3152, 7594, 3 and 9461, which give 1 to 4.
void read_calendar(Cpu& c) {
	const int32_t v = direct<prefs::read_int>(c, gaddr<const char>(globals::str_fdt_prefs), 0, 0);
	int32_t calendar = 0;
	if (v == 0xc50) calendar = 1;
	else if (v == 0x1daa) calendar = 2;
	else if (v == 3) calendar = 3;
	else if (v == 0x24f5) calendar = 4;
	Field<int32_t>(c.mem, globals::date_calendar) = calendar;
}

// The two players' LEAD records swapped through a copy of the frame
// (0x00599cf0's, 0x78 below the entry), where the scenario has leaders and
// a human one; then every start location, city, unit and colony of either
// player's (owner type 3) the other's.
void swap_players(Cpu& c, Scenario s, int32_t a, int32_t b) {
	constexpr uint32_t depth = 0x88;
	const biq::Leader temp(c, c.esp - 0x78);
	temp.start_units() = nullptr;
	temp.start_techs() = nullptr;
	method_at(c, depth + 4, civ3_biq_leader_reset, temp.addr, {0});
	if (s.leader_count() > 0 && s.first_human_player() > -1) {
		const auto leader = [&](int32_t i) -> uint32_t { return s.leaders().get() + static_cast<uint32_t>(i) * leader_size; };
		method_at(c, depth + 4, civ3_biq_leader_assign, temp.addr, {leader(a)});
		method_at(c, depth + 4, civ3_biq_leader_assign, leader(a), {leader(b)});
		method_at(c, depth + 4, civ3_biq_leader_assign, leader(b), {temp.addr});
	}
	constexpr int32_t player_owner = 3;
	const auto swap = [&](auto owner_type, auto owner) {
		if (owner_type != player_owner) return;
		if (owner == a) owner = b;
		else if (owner == b) owner = a;
	};
	for (int32_t i = 0; i < s.start_location_count(); ++i) {
		const biq::StartLocation l = s.start_locations()[static_cast<uint32_t>(i)];
		swap(l.owner_type().get(), l.owner());
	}
	for (int32_t i = 0; i < s.city_count(); ++i) {
		const biq::City city = s.cities()[static_cast<uint32_t>(i)];
		swap(city.owner_type().get(), city.owner());
	}
	for (int32_t i = 0; i < s.unit_count(); ++i) {
		const biq::Unit u = s.units()[static_cast<uint32_t>(i)];
		swap(u.owner_type().get(), u.owner());
	}
	for (int32_t i = 0; i < s.colony_count(); ++i) {
		const biq::Colony col = s.colonies()[static_cast<uint32_t>(i)];
		swap(col.owner_type().get(), col.owner());
	}
	method_at(c, depth + 4, civ3_biq_leader_set_start_tech_count, temp.addr, {0});
	method_at(c, depth + 4, civ3_biq_leader_set_start_unit_count, temp.addr, {0});
}

// The LEAD records cut to the playable civilizations' count (GAME's, else
// the RACE records'), where the scenario has more of them and a human one:
// the first ones copied into a new array, the old one destroyed, and the BIQ
// file written; then the map's count of civilizations kept to it, 1 to 31.
void set_up_leaders(Cpu& c, Scenario s) {
	constexpr uint32_t depth = 0x28;
	const uint32_t mask = c.esp - 0x14;
	int32_t civs = s.game_setup().playable_civ_count();
	if (!civs) civs = s.civilization_count();
	if (s.leader_count() > 0 && s.first_human_player() > -1 && s.leader_count() > civs) {
		const uint32_t old = s.leaders().get();
		s.leaders() = nullptr;
		method_at(c, depth, civ3_scenario_resize_leaders, s.addr, {static_cast<uint32_t>(civs)});
		for (int32_t i = 0; i < s.leader_count(); ++i) {
			const uint32_t at = static_cast<uint32_t>(i) * leader_size;
			method_at(c, depth + 4, civ3_biq_leader_assign, s.leaders().get() + at, {old + at});
		}
		if (old) {
			direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(old), leader_size,
			                                              static_cast<int32_t>(rd(c, old - 4)), entries::biq_leader_destruct);
			direct_at<crt::operator_delete>(c, depth, gaddr<void>(old - 4));
		}
		write_mask(c, s, mask);
		write_biq(c, depth - 4, s, mask);
	}
	const Map map = the_map(c);
	if (map.civ_count() > civs) map.civ_count() = civs < 1 ? 1 : civs > 31 ? 31 : civs;
}

} // namespace civ3::scenario

CIV3_ADAPTER(scenario_swap_players, civ3::scenario::swap_players);
CIV3_ADAPTER(scenario_set_up_leaders, civ3::scenario::set_up_leaders);
CIV3_ADAPTER(scenario_set_up, civ3::scenario::set_up);
CIV3_ADAPTER(scenario_renew_flavors, civ3::scenario::renew_flavors);
CIV3_ADAPTER(scenario_record_size, civ3::scenario::record_size);
CIV3_ADAPTER(scenario_reload, civ3::scenario::reload);
CIV3_ADAPTER(scenario_load_art, civ3::scenario::load_art);
CIV3_ADAPTER(scenario_load_default, civ3::scenario::load_default);
CIV3_ADAPTER(scenario_load, civ3::scenario::load);
CIV3_ADAPTER(scenario_set_script_path, civ3::scenario::set_script_path);
CIV3_ADAPTER(prefs_read_fdt, civ3::scenario::read_calendar);

// The rules part of a scenario (its 0x1c on: rules_kind, then rules_file at
// 3 into it). A loader's request mask of its five words, every section
// asked (0x0059b630); and the file of its default rules (0x0059b650): with
// `own`, its rules_file where it names one, else civ3F.bix's for a
// rules_kind of 2 and conquests.biq's for any other. The scenario's loads
// inline both.
CIV3_THISCALL(section_mask_set_all, 0) {
	for (uint32_t k = 0; k < 5; ++k) rc::wr32(c.mem, c.ecx + 4 * k, 0xffffffff);
	return c.eax;
}
CIV3_THISCALL(scenario_rules_file_name, 1) {
	if (static_cast<uint8_t>(A(0)) && rc::rd8(c.mem, c.ecx + 3)) return c.ecx + 3;
	return rc::rd8(c.mem, c.ecx) == 2 ? globals::str_civ3f_bix : globals::str_conquests_biq;
}
