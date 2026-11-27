// The scenario's load and what goes with it (civ3/include/civ3/game/scenario_load.h):
// the BIQ data emptied, a scenario or the default rules loaded through the
// load sequence (civ3/game/biq/scenario_file.cpp), the interface's art and
// texts read anew after it, and the "BIC " record's size.
//
// The section masks that the load sequence and the BIQ file's write take
// are in the originals' frames, whose addresses they get: they are where
// the originals have them, the calls below the frame.

#include "civ3/game/native/audio_policy.h"
#include "civ3/image_strings.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/biq/game_rules.h"
#include "civ3/game/biq/native/game_rules.h"
#include "civ3/game/biq/native/leader.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/native/popup_setters.h"
#include "civ3/ui/native/scenario_screen.h"
#include "civ3/ui/scenario_screen.h"
#include "civ3/engine/unit_art.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/advisors_form.h"
#include "civ3/game/scenario.h"
#include "civ3/game/source_literals.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "platform/input.h"
#include "civ3/game/scenario_load.h"
#include "civ3/game/scenario_list.h"
#include "civ3/engine/files.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/biq/flavor.h"
#include "civ3/game/biq/leader.h"
#include "civ3/game/biq/map_objects.h"
#include "civ3/game/map.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/paths.h"
#include "civ3/game/prefs.h"
#include "civ3/ui/city_form.h"
#include "civ3/ui/civilopedia.h"
#include "civ3/ui/history_book.h"
#include "civ3/ui/interface_art.h"
#include "civ3/ui/scenario_art.h"

namespace {
namespace source_literals {

CIV3_STRING(str_fdt_prefs, "FDTPrefs");

} // namespace source_literals
} // namespace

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
CIV3_HAND_WRITTEN(dataio_record_size);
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

using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

CIV3_GLOBAL(calendar_format, date_calendar, int32_t);
CIV3_GLOBAL(history_book, history_book, civ3::HistoryBook);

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
namespace biq = civ3::biq;
void empty_rules_sections(Cpu& c, Scenario s) {
	civ3::direct<biq::resize_buildings>(c, s, 0);
	civ3::direct<biq::resize_citizens>(c, s, 0);
	civ3::direct<biq::resize_cultures>(c, s, 0);
	civ3::direct<biq::resize_difficulties>(c, s, 0);
	civ3::direct<biq::resize_eras>(c, s, 0);
	civ3::direct<biq::resize_espionage>(c, s, 0);
	civ3::direct<biq::resize_experience>(c, s, 0);
	civ3::direct<biq::resources_resize>(c, s, 0);
	civ3::direct<biq::resize_governments>(c, s, 0);
	civ3::direct<biq::unit_types_resize>(c, s, 0);
	civ3::direct<biq::resize_civilizations>(c, s, 0);
	civ3::direct<biq::resize_techs>(c, s, 0);
	civ3::direct<biq::resize_worker_jobs>(c, s, 0);
	civ3::direct<biq::terrains_resize>(c, s, 0);
	civ3::direct<biq::resize_world_sizes>(c, s, 0);
}

void empty_map_sections(Cpu& c, uint32_t depth, Scenario s) {
	civ3::direct_at<biq::resize_start_locations>(c, depth, s, 0);
	civ3::direct_at<biq::resize_cities>(c, depth, s, 0);
	civ3::direct_at<biq::resize_units>(c, depth, s, 0);
	civ3::direct_at<biq::resize_colonies>(c, depth, s, 0);
}

// The default rules that the scenario has are those it loaded last.
bool rules_current(const Scenario& s) { return s.loaded() && s.rules_kind() && s.default_rules_kind() == s.rules_kind(); }

// The BIQ file's write's mask of the sections to write: all but the second
// word's (the map's), and none of the first where the rules are current.
void write_mask(const Scenario& s, civ3::proxy_t<uint32_t[5]> mask) {
	for (uint32_t k = 0; k < mask_words; ++k) mask[k] = none;
	mask[1] = 0;
	if (rules_current(s)) mask[0] = 0;
}

void write_biq(Cpu& c, uint32_t depth, const Scenario& s, civ3::proxy_t<uint32_t[5]> mask) {
	civ3::direct_at<civ3::biq::write_file>(c, depth, s, ::civ3::image_strings::bic_out_tmp_name(c).get(),
	                                       mask.ptr().as<uint32_t>());
}

void progress(Cpu& c, uint32_t depth, uint32_t step, gaddr<const char> text) {
	civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), step, text);
}

// The leaders, the setup and the map's sections emptied, as both the set-up
// and the default rules' load do.
void empty_players(Cpu& c, uint32_t depth, const Scenario& s) {
	civ3::direct_at<civ3::biq::resize_leaders>(c, depth, s, 0);
	s.first_human_player() = -1;
	civ3::direct_at<civ3::biq::game_setup::reset>(c, depth, s.game_setup());
	empty_map_sections(c, depth, s);
}

// How the loads end, where the rules were current before them and still
// are (`current`): the BIQ file written where the folder is the same, else
// the art read again (0x0059a760) keeping what it can; where they were not,
// the art read anew.
void after_load(Cpu& c, uint32_t depth, const Scenario& s, bool current, civ3::proxy_t<uint32_t[5]> mask) {
	if (current && !s.path_changed()) {
		if (civ3::the_main_screen(c).cursor_busy_flag()) progress(c, depth, load_steps, 0);
		write_mask(s, mask);
		write_biq(c, depth, s, mask);
		return;
	}
	civ3::direct_at<civ3::scenario::load_art>(c, depth, s, current);
}

} // namespace

namespace civ3::scenario {

void set_up(Cpu& c, Scenario s) {
	s.old_format() = 0;
	direct<paths::scenario_set_folder>(c, s, ::civ3::image_strings::ansi_empty.ptr().as<const char>());
	s.biq_size() = 0;
	empty_rules_sections(c, s);
	direct<renew_flavors>(c, s);
	s.dated_tech_count() = 0;
	s.base_unit_type_count() = 0;
	s.default_citizen() = 0;
	s.lowest_culture_ratio() = 0;
	s.lowest_culture_ratio_index() = -1;
	civ3::direct<civ3::biq::game_setup::reset>(c, s.game_setup());
	s.default_government() = 0;
	s.transition_government() = -1;
	civ3::direct<civ3::game::biq_rules_reset>(c, s.rules());
	const BiqVersion version = s.version();
	version.unread() = 0;
	version.unknown_8() = 0;
	version.major() = 12;
	version.minor() = 8;
	direct<crt::strncpy_msvc>(c, version.description().ptr(), ::civ3::image_strings::ansi_empty.ptr(),
	                     uint32_t{sizeof(BiqVersion::Layout::description) - 1});
	version.description().bytes()[sizeof(BiqVersion::Layout::description) - 1] = 0;
	direct<crt::strncpy_msvc>(c, version.title().ptr(), ::civ3::image_strings::ansi_empty.ptr(),
	                     uint32_t{sizeof(BiqVersion::Layout::title) - 1});
	version.title().bytes()[sizeof(BiqVersion::Layout::title) - 1] = 0;
	for (uint32_t k = 0; k < mask_words; ++k) s.sections_loaded()[k] = 0;
	civ3::direct<civ3::biq::resize_leaders>(c, s, 0);
	s.first_human_player() = -1;
	civ3::direct<civ3::biq::game_setup::reset>(c, s.game_setup());
	empty_map_sections(c, 0, s);
	s.rules_kind() = 0;
}

void renew_flavors(Cpu& c, Scenario s) {
	if (const biq::Flavors old = *s.flavors()) (void)old.delete_with(c, 1);
	biq::Flavors made{c, (direct_at<crt::operator_new>(c, 0x14, sizeof(civ3::storage_t<biq::Flavors>))).as<biq::Flavors>()};
	if (made) made = direct_at<biq::flavors::construct>(c, 0x14, made);
	s.flavors().set(made);
}

uint32_t record_size(Cpu& c, Scenario s) {
	s.io().set_block(c, s, scenario_block);
	return civ3::direct<civ3::engine::dataio_record_size>(c, s.as<civ3::DataIO>()) + s.biq_size();
}

int32_t reload(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask) {
	direct_at<set_up>(c, 4, s);
	return direct_at<biq::load_sequence>(c, 4, s, path, mask);
}

void load_art(Cpu& c, Scenario s, bool keep) {
	constexpr uint32_t depth = 0x24;
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const auto mask = civ3::local_view<uint32_t[5]>(mask_storage);
	const uint32_t old_cursor = civ3::platform_at<platform::input::cursor>(c, depth);
	civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::platform_at<platform::input::load_cursor>(c, depth, 0, idc_wait));
	const bool shown = (civ3::the_main_screen(c).cursor_busy_flag()) == 0;
	if (shown) civ3::direct_at<civ3::ui::message_log_begin_progress>(c, depth, civ3::the_main_gui(c),
		load_steps, 1, civ3::DrawingFont::none(c));
	write_mask(s, mask);
	write_biq(c, depth, s, mask);
	civ3::direct_at<civ3::engine::labels_load>(c, depth);
	progress(c, depth, 1, 0);
	direct_at<set_script_path>(c, depth);
	progress(c, depth, 1, 0);
	direct_at<game::interface_sound_load>(c, depth, game::sound_system(c).ptr().as<uint16_t>());
	progress(c, depth, 1, 0);
	direct_at<ui::unit_art_load_palettes>(c, depth, the_unit_art(c));
	progress(c, depth, 1, 0);
	direct_at<ui::interface_load_art>(c, depth);
	progress(c, depth, 1, 0);
	direct_at<ui::citizen_art_load>(c, depth, the_citizen_art(c));
	progress(c, depth, 1, 0);
	direct_at<ui::main_screen_load_leaders>(c, depth, the_main_screen(c));
	progress(c, depth, 1, 0);
	direct_at<ui::city_form_load_art>(c, depth, civ3::the_city_form(c));
	progress(c, depth, 1, 0);
	direct_at<ui::advisors_load_all>(c, depth, civ3::the_advisors(c));
	progress(c, depth, 1, 0);
	direct_at<ui::diplomacy_form_load_tables>(c, depth, the_diplomacy_form(c));
	progress(c, depth, 1, 0);
	direct_at<ui::civilopedia_read>(c, depth, civ3::the_civilopedia(c), ::civ3::source_literals::str_civilopedia_file.ptr(),
	                                ::civ3::source_literals::str_pedia_icons.ptr(), static_cast<uint8_t>(keep));
	progress(c, depth, 1, 0);
	direct_at<ui::history_book_load_art>(c, depth, history_book(c));
	progress(c, depth, 1, 0);
	direct_at<ui::main_gui_load_art>(c, depth, the_main_gui(c));
	progress(c, depth, 1, 0);
	if (shown) {
		if ((civ3::the_main_screen(c).cursor_busy_flag()) || civ3::direct_at<civ3::engine::window_shown>(c, depth,
			civ3::cast<civ3::Window>(c, the_main_screen(c).cursor_object()))) {
			civ3::platform_at<platform::input::set_cursor>(c, depth, civ3::the_main_screen(c).cursor_handle().get());
			civ3::the_main_screen(c).cursor_busy_flag() = 0;
		}
		civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::cast<civ3::Form>(c, the_main_screen(c).cursor_object()));
	}
	civ3::platform_at<platform::input::set_cursor>(c, depth, old_cursor);
}

// The default rules' file: the scenario's rules file where it names one,
// else its rules kind's (scenario_rules_file_name, 0x0059b650, with its
// argument set).
int32_t load_default(Cpu& c, Scenario s, bool with_third) {
	constexpr uint32_t depth = 0x24;
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const auto mask = civ3::local_view<uint32_t[5]>(mask_storage);
	direct_at<paths::scenario_set_folder>(c, depth, s, ::civ3::image_strings::ansi_empty.ptr().as<const char>());
	empty_players(c, depth, s);
	// The original's loop skips the first word.
	for (uint32_t k = 1; k < mask_words; ++k) s.sections_loaded()[k] = 0;
	const bool was_current = rules_current(s);
	int32_t r = 0;
	if (!rules_current(s) || s.rules_file().bytes()[0]) {
		s.default_rules_kind() = s.rules_kind().get();
		for (uint32_t k = 0; k < mask_words; ++k) mask[k] = 0;
		mask[0] = none;
		if (with_third) mask[2] = 1;
		const gaddr<const char> file = s.rules_file().bytes()[0] ? s.rules_file().ptr()
		                      : s.rules_kind() == 2 ? ::civ3::source_literals::str_civ3f_bix.ptr()
		                                           : ::civ3::source_literals::str_conquests_biq.ptr();
		r = direct_at<biq::load_sequence>(c, depth, s, gaddr<const char>(file), mask.ptr().as<const uint32_t>());
		s.default_rules_kind() = s.rules_kind().get();
	}
	// Whatever the load did, by the rules before it.
	after_load(c, depth, s, was_current, mask);
	return r;
}

int32_t load(Cpu& c, Scenario s, gaddr<const char> path, gaddr<const char> folder, gaddr<const uint32_t> mask,
             uint32_t screen_arg) {
	constexpr uint32_t depth = 0x293c;
	civ3::storage_t<ScenarioScreen> screen_storage{};
	const ScenarioScreen screen = civ3::local_view<ScenarioScreen>(screen_storage);
	civ3::storage_t<uint32_t[5]> write_storage{};
	const auto write = civ3::local_view<uint32_t[5]>(write_storage);
	direct_at<ui::scenario_screen_construct>(c, depth, screen, static_cast<int32_t>(screen_arg));
	int32_t r = 1;
	Bytes file(c, path);
	bool chosen = file && file.at<uint8_t>(0).get();
	if (!chosen) {
		civ3::direct_at<civ3::ui::scenario_screen_run>(c, depth, screen);
		file = civ3::bytes_of(screen.path());
		if (file.at<uint8_t>(0).get()) {
			direct_at<prefs::write_string>(c, depth, ::civ3::source_literals::str_latest_scenario.ptr().as<const char>(), file.ptr<const char>());
			chosen = file.at<uint8_t>(0).get() != 0;
		}
	}
	if (chosen) {
		if (!s.from_saved_game()) {
			if (folder) direct_at<paths::scenario_find_folder>(c, depth, s, folder);
			else direct_at<paths::scenario_set_folder>(c, depth, s, file.ptr<const char>());
		}
		const bool was_current = rules_current(s);
		r = direct_at<biq::load_sequence>(c, depth, s, file.ptr<const char>(), mask);
		if (s.loaded()) after_load(c, depth, s, was_current && rules_current(s), write);
	}
	civ3::direct_at<civ3::ui::scenario_screen_destruct>(c, depth, screen);
	return r;
}

// Its folder's script file as the scripts' path (0x0054d380): Script.txt
// through the scenario's folders, by way of the game's temporary string.
void set_script_path(Cpu& c) {
	const Bytes script = civ3::bytes_of(temp_str(c));
	script.at<uint8_t>(0) = 0;
	script.strcpy(Bytes(c, image_strings::script_file(c).get()));
	const gaddr<char> path = direct<paths::scenario_resolve>(c, the_scenario(c), script.ptr<const char>(), true);
	civ3::direct<civ3::ui::script_set_path>(c, path.as<const char>());
}

// The preferences' FDTPrefs, the dates' calendar: 0 but for its four
// numbers 3152, 7594, 3 and 9461, which give 1 to 4.
void read_calendar(Cpu& c) {
	const int32_t v = direct<prefs::read_int>(c, ::source_literals::str_fdt_prefs.ptr().as<const char>(), 0, 0);
	int32_t calendar = 0;
	if (v == 0xc50) calendar = 1;
	else if (v == 0x1daa) calendar = 2;
	else if (v == 3) calendar = 3;
	else if (v == 0x24f5) calendar = 4;
	calendar_format(c) = calendar;
}

// The two players' LEAD records swapped through a copy of the frame
// (0x00599cf0's, 0x78 below the entry), where the scenario has leaders and
// a human one; then every start location, city, unit and colony of either
// player's (owner type 3) the other's.
void swap_players(Cpu& c, Scenario s, int32_t a, int32_t b) {
	constexpr uint32_t depth = 0x88;
	civ3::storage_t<biq::Leader> temp_storage{};
	const biq::Leader temp = civ3::local_view<biq::Leader>(temp_storage);
	temp.start_units() = nullptr;
	temp.start_techs() = nullptr;
	civ3::direct_at<civ3::game::biq_leader_reset>(c, depth + 4, temp, 0);
	if (s.leader_count() > 0 && s.first_human_player() > -1) {
		const auto leader = [&](int32_t i) -> gaddr<biq::Leader> { return s.leaders().get().plus(static_cast<uint32_t>(i)); };
		civ3::direct_at<civ3::game::biq_leader_assign>(c, depth + 4, temp,
			civ3::biq::Leader(c, leader(a)));
		civ3::direct_at<civ3::game::biq_leader_assign>(c, depth + 4, civ3::biq::Leader(c, leader(a)),
			civ3::biq::Leader(c, leader(b)));
		civ3::direct_at<civ3::game::biq_leader_assign>(c, depth + 4, civ3::biq::Leader(c, leader(b)),
			temp);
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
	civ3::direct_at<civ3::game::biq_leader_set_start_tech_count>(c, depth + 4, temp, 0);
	civ3::direct_at<civ3::game::biq_leader_set_start_unit_count>(c, depth + 4, temp, 0);
}

// The LEAD records cut to the playable civilizations' count (GAME's, else
// the RACE records'), where the scenario has more of them and a human one:
// the first ones copied into a new array, the old one destroyed, and the BIQ
// file written; then the map's count of civilizations kept to it, 1 to 31.
void set_up_leaders(Cpu& c, Scenario s) {
	constexpr uint32_t header = std::max(alignof(biq::LeaderLayout), sizeof(uint32_t));
	constexpr uint32_t depth = 0x28;
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const auto mask = civ3::local_view<uint32_t[5]>(mask_storage);
	int32_t civs = s.game_setup().playable_civ_count();
	if (!civs) civs = s.civilization_count();
	if (s.leader_count() > 0 && s.first_human_player() > -1 && s.leader_count() > civs) {
		const gaddr<biq::Leader> old = s.leaders().get();
		s.leaders() = nullptr;
		civ3::direct_at<civ3::biq::resize_leaders>(c, depth, s, civs);
		for (int32_t i = 0; i < s.leader_count(); ++i) {
			const uint32_t at = static_cast<uint32_t>(i);
			civ3::direct_at<civ3::game::biq_leader_assign>(c, depth + 4,
				civ3::biq::Leader(c, s.leaders().get().plus(at)), civ3::biq::Leader(c, old.plus(at)));
		}
		if (old) {
			direct_at<crt::eh_vector_destructor_iterator>(c, depth, gaddr<void>(old), leader_size,
			                                              Bytes(c, old.as<uint8_t>() - header).at<int32_t>(0).get(), code_of<&game::biq_leader_destruct>());
			direct_at<crt::operator_delete>(c, depth, old.as<uint8_t>() - header);
		}
		write_mask(s, mask);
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
void civ3::scenario::set_all_sections(Cpu& c, gaddr<uint32_t> mask) {
	const auto words = elements(c, mask);
	for (uint32_t k = 0; k < mask_words; ++k) words[k] = none;
}
CIV3_ADAPTER(section_mask_set_all, civ3::scenario::set_all_sections);

civ3::gaddr<const char> civ3::scenario::rules_file_name(Cpu&, RulesHeader header, bool own) {
	if (own && header.file().bytes()[0]) return header.file().ptr().as<const char>();
	return header.kind() == 2 ? source_literals::str_civ3f_bix.ptr() : source_literals::str_conquests_biq.ptr();
}
CIV3_ADAPTER(scenario_rules_file_name, civ3::scenario::rules_file_name);
