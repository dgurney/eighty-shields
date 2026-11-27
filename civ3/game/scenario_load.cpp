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

namespace {

using civ3::gaddr;
using civ3::Scenario;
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
void empty_rules_sections(Scenario s) {
	biq::resize_buildings(s, 0);
	biq::resize_citizens(s, 0);
	biq::resize_cultures(s, 0);
	biq::resize_difficulties(s, 0);
	biq::resize_eras(s, 0);
	biq::resize_espionage(s, 0);
	biq::resize_experience(s, 0);
	biq::resources_resize(s, 0);
	biq::resize_governments(s, 0);
	biq::unit_types_resize(s, 0);
	biq::resize_civilizations(s, 0);
	biq::resize_techs(s, 0);
	biq::resize_worker_jobs(s, 0);
	biq::terrains_resize(s, 0);
	biq::resize_world_sizes(s, 0);
}

void empty_map_sections(Scenario s) {
	biq::resize_start_locations(s, 0);
	biq::resize_cities(s, 0);
	biq::resize_units(s, 0);
	biq::resize_colonies(s, 0);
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

void write_biq(const Scenario& s, civ3::proxy_t<uint32_t[5]> mask) {
	civ3::biq::write_file(s, ::civ3::image_strings::bic_out_tmp_name().get(), mask.ptr().as<uint32_t>());
}

void progress(uint32_t step, gaddr<const char> text) {
	civ3::ui::message_log_progress(civ3::the_main_gui(), step, text);
}

// The leaders, the setup and the map's sections emptied, as both the set-up
// and the default rules' load do.
void empty_players(const Scenario& s) {
	civ3::biq::resize_leaders(s, 0);
	s.first_human_player() = -1;
	civ3::biq::game_setup::reset(s.game_setup());
	empty_map_sections(s);
}

// How the loads end, where the rules were current before them and still
// are (`current`): the BIQ file written where the folder is the same, else
// the art read again (0x0059a760) keeping what it can; where they were not,
// the art read anew.
void after_load(const Scenario& s, bool current, civ3::proxy_t<uint32_t[5]> mask) {
	if (current && !s.path_changed()) {
		if (civ3::the_main_screen().cursor_busy_flag()) progress(load_steps, 0);
		write_mask(s, mask);
		write_biq(s, mask);
		return;
	}
	civ3::scenario::load_art(s, current);
}

} // namespace

namespace civ3::scenario {

void set_up(Scenario s) {
	s.old_format() = 0;
	paths::scenario_set_folder(s, ::civ3::image_strings::ansi_empty.ptr().as<const char>());
	s.biq_size() = 0;
	empty_rules_sections(s);
	renew_flavors(s);
	s.dated_tech_count() = 0;
	s.base_unit_type_count() = 0;
	s.default_citizen() = 0;
	s.lowest_culture_ratio() = 0;
	s.lowest_culture_ratio_index() = -1;
	civ3::biq::game_setup::reset(s.game_setup());
	s.default_government() = 0;
	s.transition_government() = -1;
	civ3::game::biq_rules_reset(s.rules());
	const BiqVersion version = s.version();
	version.unread() = 0;
	version.unknown_8() = 0;
	version.major() = 12;
	version.minor() = 8;
	crt::strncpy_msvc(version.description().ptr(), ::civ3::image_strings::ansi_empty.ptr(), uint32_t{sizeof(BiqVersion::Layout::description) - 1});
	version.description().bytes()[sizeof(BiqVersion::Layout::description) - 1] = 0;
	crt::strncpy_msvc(version.title().ptr(), ::civ3::image_strings::ansi_empty.ptr(), uint32_t{sizeof(BiqVersion::Layout::title) - 1});
	version.title().bytes()[sizeof(BiqVersion::Layout::title) - 1] = 0;
	for (uint32_t k = 0; k < mask_words; ++k) s.sections_loaded()[k] = 0;
	civ3::biq::resize_leaders(s, 0);
	s.first_human_player() = -1;
	civ3::biq::game_setup::reset(s.game_setup());
	empty_map_sections(s);
	s.rules_kind() = 0;
}

void renew_flavors(Scenario s) {
	if (const biq::Flavors old = *s.flavors()) (void)old.delete_with(1);
	biq::Flavors made{(crt::operator_new(sizeof(civ3::storage_t<biq::Flavors>))).as<biq::Flavors>()};
	if (made) made = biq::flavors::construct(made);
	s.flavors().set(made);
}

uint32_t record_size(Scenario s) {
	s.io().set_block(s, scenario_block);
	return civ3::engine::dataio_record_size(s.as<civ3::DataIO>()) + s.biq_size();
}

int32_t reload(Scenario s, gaddr<const char> path, gaddr<const uint32_t> mask) {
	set_up(s);
	return biq::load_sequence(s, path, mask);
}

void load_art(Scenario s, bool keep) {
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const auto mask = civ3::local_view<uint32_t[5]>(mask_storage);
	const uint32_t old_cursor = platform::input::cursor();
	platform::input::set_cursor(platform::input::load_cursor(0, idc_wait));
	const bool shown = (civ3::the_main_screen().cursor_busy_flag()) == 0;
	if (shown) civ3::ui::message_log_begin_progress(civ3::the_main_gui(), load_steps, 1, civ3::DrawingFont::none());
	write_mask(s, mask);
	write_biq(s, mask);
	civ3::engine::labels_load();
	progress(1, 0);
	set_script_path();
	progress(1, 0);
	game::interface_sound_load(game::sound_system().ptr().as<uint16_t>());
	progress(1, 0);
	ui::unit_art_load_palettes(the_unit_art());
	progress(1, 0);
	ui::interface_load_art();
	progress(1, 0);
	ui::citizen_art_load(the_citizen_art());
	progress(1, 0);
	ui::main_screen_load_leaders(the_main_screen());
	progress(1, 0);
	ui::city_form_load_art(civ3::the_city_form());
	progress(1, 0);
	ui::advisors_load_all(civ3::the_advisors());
	progress(1, 0);
	ui::diplomacy_form_load_tables(the_diplomacy_form());
	progress(1, 0);
	ui::civilopedia_read(civ3::the_civilopedia(), ::civ3::source_literals::str_civilopedia_file.ptr(), ::civ3::source_literals::str_pedia_icons.ptr(), static_cast<uint8_t>(keep));
	progress(1, 0);
	ui::history_book_load_art(history_book());
	progress(1, 0);
	ui::main_gui_load_art(the_main_gui());
	progress(1, 0);
	if (shown) {
		if ((civ3::the_main_screen().cursor_busy_flag()) || civ3::engine::window_shown(civ3::cast<civ3::Window>(the_main_screen().cursor_object()))) {
			platform::input::set_cursor(civ3::the_main_screen().cursor_handle().get());
			civ3::the_main_screen().cursor_busy_flag() = 0;
		}
		civ3::engine::form_reset(civ3::cast<civ3::Form>(the_main_screen().cursor_object()));
	}
	platform::input::set_cursor(old_cursor);
}

// The default rules' file: the scenario's rules file where it names one,
// else its rules kind's (scenario_rules_file_name, 0x0059b650, with its
// argument set).
int32_t load_default(Scenario s, bool with_third) {
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const auto mask = civ3::local_view<uint32_t[5]>(mask_storage);
	paths::scenario_set_folder(s, ::civ3::image_strings::ansi_empty.ptr().as<const char>());
	empty_players(s);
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
		r = biq::load_sequence(s, gaddr<const char>(file), mask.ptr().as<const uint32_t>());
		s.default_rules_kind() = s.rules_kind().get();
	}
	// Whatever the load did, by the rules before it.
	after_load(s, was_current, mask);
	return r;
}

int32_t load(Scenario s, gaddr<const char> path, gaddr<const char> folder, gaddr<const uint32_t> mask, uint32_t screen_arg) {
	civ3::storage_t<ScenarioScreen> screen_storage{};
	const ScenarioScreen screen = civ3::local_view<ScenarioScreen>(screen_storage);
	civ3::storage_t<uint32_t[5]> write_storage{};
	const auto write = civ3::local_view<uint32_t[5]>(write_storage);
	ui::scenario_screen_construct(screen, static_cast<int32_t>(screen_arg));
	int32_t r = 1;
	Bytes file(path);
	bool chosen = file && file.at<uint8_t>(0).get();
	if (!chosen) {
		civ3::ui::scenario_screen_run(screen);
		file = civ3::bytes_of(screen.path());
		if (file.at<uint8_t>(0).get()) {
			prefs::write_string(::civ3::source_literals::str_latest_scenario.ptr().as<const char>(), file.ptr<const char>());
			chosen = file.at<uint8_t>(0).get() != 0;
		}
	}
	if (chosen) {
		if (!s.from_saved_game()) {
			if (folder) paths::scenario_find_folder(s, folder);
			else paths::scenario_set_folder(s, file.ptr<const char>());
		}
		const bool was_current = rules_current(s);
		r = biq::load_sequence(s, file.ptr<const char>(), mask);
		if (s.loaded()) after_load(s, was_current && rules_current(s), write);
	}
	civ3::ui::scenario_screen_destruct(screen);
	return r;
}

// Its folder's script file as the scripts' path (0x0054d380): Script.txt
// through the scenario's folders, by way of the game's temporary string.
void set_script_path() {
	const Bytes script = civ3::bytes_of(temp_str());
	script.at<uint8_t>(0) = 0;
	script.strcpy(Bytes(image_strings::script_file().get()));
	const gaddr<char> path = paths::scenario_resolve(the_scenario(), script.ptr<const char>(), true);
	civ3::ui::script_set_path(path.as<const char>());
}

// The preferences' FDTPrefs, the dates' calendar: 0 but for its four
// numbers 3152, 7594, 3 and 9461, which give 1 to 4.
void read_calendar() {
	const int32_t v = prefs::read_int(::source_literals::str_fdt_prefs.ptr().as<const char>(), 0, 0);
	int32_t calendar = 0;
	if (v == 0xc50) calendar = 1;
	else if (v == 0x1daa) calendar = 2;
	else if (v == 3) calendar = 3;
	else if (v == 0x24f5) calendar = 4;
	calendar_format() = calendar;
}

// The two players' LEAD records swapped through a copy of the frame
// (0x00599cf0's, 0x78 below the entry), where the scenario has leaders and
// a human one; then every start location, city, unit and colony of either
// player's (owner type 3) the other's.
void swap_players(Scenario s, int32_t a, int32_t b) {
	civ3::storage_t<biq::Leader> temp_storage{};
	const biq::Leader temp = civ3::local_view<biq::Leader>(temp_storage);
	temp.start_units() = nullptr;
	temp.start_techs() = nullptr;
	civ3::game::biq_leader_reset(temp, 0);
	if (s.leader_count() > 0 && s.first_human_player() > -1) {
		const auto leader = [&](int32_t i) -> gaddr<biq::Leader> { return s.leaders().get().plus(static_cast<uint32_t>(i)); };
		civ3::game::biq_leader_assign(temp, civ3::biq::Leader(leader(a)));
		civ3::game::biq_leader_assign(civ3::biq::Leader(leader(a)), civ3::biq::Leader(leader(b)));
		civ3::game::biq_leader_assign(civ3::biq::Leader(leader(b)), temp);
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
	civ3::game::biq_leader_set_start_tech_count(temp, 0);
	civ3::game::biq_leader_set_start_unit_count(temp, 0);
}

// The LEAD records cut to the playable civilizations' count (GAME's, else
// the RACE records'), where the scenario has more of them and a human one:
// the first ones copied into a new array, the old one destroyed, and the BIQ
// file written; then the map's count of civilizations kept to it, 1 to 31.
void set_up_leaders(Scenario s) {
	constexpr uint32_t header = std::max(alignof(biq::LeaderLayout), sizeof(uint32_t));
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const auto mask = civ3::local_view<uint32_t[5]>(mask_storage);
	int32_t civs = s.game_setup().playable_civ_count();
	if (!civs) civs = s.civilization_count();
	if (s.leader_count() > 0 && s.first_human_player() > -1 && s.leader_count() > civs) {
		const gaddr<biq::Leader> old = s.leaders().get();
		s.leaders() = nullptr;
		civ3::biq::resize_leaders(s, civs);
		for (int32_t i = 0; i < s.leader_count(); ++i) {
			const uint32_t at = static_cast<uint32_t>(i);
			civ3::game::biq_leader_assign(civ3::biq::Leader(s.leaders().get().plus(at)), civ3::biq::Leader(old.plus(at)));
		}
		if (old) {
			crt::eh_vector_destructor_iterator(gaddr<void>(old), leader_size, Bytes(old.as<uint8_t>() - header).at<int32_t>(0).get(), code_of<&game::biq_leader_destruct>());
			crt::operator_delete(old.as<uint8_t>() - header);
		}
		write_mask(s, mask);
		write_biq(s, mask);
	}
	const Map map = the_map();
	if (map.civ_count() > civs) map.civ_count() = civs < 1 ? 1 : civs > 31 ? 31 : civs;
}

} // namespace civ3::scenario

// The rules part of a scenario (its 0x1c on: rules_kind, then rules_file at
// 3 into it). A loader's request mask of its five words, every section
// asked (0x0059b630); and the file of its default rules (0x0059b650): with
// `own`, its rules_file where it names one, else civ3F.bix's for a
// rules_kind of 2 and conquests.biq's for any other. The scenario's loads
// inline both.
void civ3::scenario::set_all_sections(gaddr<uint32_t> mask) {
	const auto words = elements(mask);
	for (uint32_t k = 0; k < mask_words; ++k) words[k] = none;
}
civ3::gaddr<const char> civ3::scenario::rules_file_name(RulesHeader header, bool own) {
	if (own && header.file().bytes()[0]) return header.file().ptr().as<const char>();
	return header.kind() == 2 ? source_literals::str_civ3f_bix.ptr() : source_literals::str_conquests_biq.ptr();
}
