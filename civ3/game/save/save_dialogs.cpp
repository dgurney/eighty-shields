// The Save dialog's file and the load of a saved game (civ3/include/civ3/game/save.h).
//
// Both keep the Windows file box (civ3/engine/file_dialog.cpp) and the game's file
// window (civ3/ui/controls/file_window_dialogs.cpp) on their stacks, which they make
// whether they show them or not, and which stay where the originals' frames have
// them, as do the buffers whose addresses go to callees: the path chosen, the default
// the preferences are asked with, the filter and the extension; the calls go below
// them. The copy the load makes of the saved game's search folder is a host string,
// as nothing but the code here reads it.
//
// Use host strchr and strstr on the path; the string copies and
// lstrcpynA, which the originals inline or import, are written out here.

#include "civ3/game/image_strings.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/engine/snippets.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/globals.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/audio.h"
#include "civ3/game/dates.h"
#include "civ3/game/interface.h"
#include "civ3/exe_names.h"
#include "civ3/game/save.h"

#include "civ3/engine/file_dialog.h"
#include "civ3/engine/flc.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/game/state.h"
#include "platform/dialog.h"

#include <cstring>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_loadgame, "LOADGAME");

} // namespace source_literals
} // namespace

namespace {

using civ3::FileDialog;

std::string text(const char* a) { return std::string(civ3::cstr::view(a)); }

void put(char* to, std::string_view s) { civ3::cstr::copy(to, s); }

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void put_at_most(char* to, const char* from, uint32_t n) {
	const std::string s = text(from);
	put(to, std::string_view(s).substr(0, n - 1));
}

constexpr uint32_t none = 0xffffffff;
constexpr uint32_t path_size = 0x100;

// The save files' extension, "SAV".
std::string extension(civ3::GameState& rules_state) { return text(rules_state.save_extension); }

// A label (labels.h), checked in the text buffer as every reader of one
// checks it.
char* label(civ3::GameState& rules_state, uint32_t offset) {
	const char* const at = rules_state.text_labels[offset / sizeof(uint32_t)];
	return civ3::the_text_buffer().check_ptr(at);
}

// Whether the Windows file box shows instead of the file window: conquests.ini's
// WindowsFileBox, which is written back as it was read. A host without file
// dialogs (iOS) would cancel every one, leaving no way to save or load, so it
// shows the file window whatever WindowsFileBox says.
bool windows_file_box(civ3::GameState& rules_state) {
	namespace prefs = civ3::prefs;
	const int32_t windows = prefs::read_int(rules_state, ::civ3::source_literals::str_windows_file_box.ptr(), 0, 0);
	prefs::write_int(rules_state, ::civ3::source_literals::str_windows_file_box.ptr(), static_cast<uint32_t>(windows), 0);
	return windows != 0 && platform::dialog::has_file_box();
}

using civ3::game::FileWindowEnd;

civ3::game::Interface& the_ui() { return civ3::game::the_interface(); }

// The game's popup's text set to the script's `key`, not to be shown in a
// network game's AI turn there.
void popup_text(civ3::game::Popup& popup, const char* key) {
	const uint32_t flags = civ3::net::is_multiplayer() ? civ3::game::Popup::not_now : 0u;
	popup.text(key, static_cast<int32_t>(none), nullptr, flags);
}

// The window, which both open once they have made the dialog.
void open_window() { the_ui().file_window_open(); }

// The window as the load's cancel, the save and the load leave it, before
// the dialog's destructor, which only restores its vtable.
void close_window(FileWindowEnd how) { the_ui().file_window_close(how); }

} // namespace

// ------------------------------------------------------------ the Save dialog's file

namespace {

// save_file_dialog's locals, where the original's frame has them: the filter
// and then the extension, the Windows file box and the file window.

// Labels: the windows' captions, the default name's "of the" and the filter's
// "Save Files".
constexpr uint32_t save_game_label = 0x2fc, of_the_label = 0x398, save_files_label = 0x3e0, load_game_label = 0x474;

// Whether the game's file window can show: over the main screen, in a game.
bool window_can_show() {
	return the_ui().shown(civ3::game::Screen::main) && the_ui().in_game();
}

// The screen player's name of a kind (its leader's, its civilization's noun),
// appended to the temporary string.
template <auto Name> void add_player_text(civ3::GameState& rules_state) {
	civ3::Player* p = civ3::player(rules_state, static_cast<uint32_t>(the_ui().screen_player()));
	char* const name = (p->*Name)(rules_state);
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + text(name));
}

} // namespace

int32_t civ3::save::save_file_dialog(civ3::GameState& rules_state, char* out, uint32_t) {
	civ3::ZeroFilled<FileDialog> dialog_storage;
	FileDialog* dialog = dialog_storage.get();
	open_window();
	if (window_can_show()) the_ui().file_window_create(save_game_label);
	// The name it starts with: saves\<leader> of the <civilization>, <date>.SAV.
	put(civ3::temp_str().ptr(), "saves\\");
	add_player_text<&civ3::Player::leader_name>(rules_state);
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + " ");
	char* const of_the = label(rules_state, of_the_label);
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + text(of_the) + " ");
	add_player_text<&civ3::Player::civ_noun>(rules_state);
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + ", ");
	civ3::game::date_append_text(rules_state);
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + "." + extension(rules_state));
	dialog->set_title(civ3::temp_str().ptr());
	the_ui().file_window_set_file(civ3::temp_str().ptr());
	dialog->set_extension(rules_state.save_extension);
	civ3::FixedString<path_size> scratch_storage{};
	char* const scratch = scratch_storage.ptr();
	put(scratch, "*." + extension(rules_state));
	dialog->add_filter(scratch, label(rules_state, save_files_label));
	put(scratch, "." + extension(rules_state));
	the_ui().file_window_add_extension(scratch);
	const bool windows = windows_file_box(rules_state);
	char* const chosen = window_can_show() && !windows
	                               ? the_ui().file_window_choose(true)
	                               : dialog->save(false, 1u);
	civ3::engine::flush_paint_messages();
	if (chosen) put(out, text(chosen));
	close_window(FileWindowEnd::saved);
	return chosen ? 0 : 1;
}

// ------------------------------------------------------------ the load

namespace {

// load_game_dialog's locals, where the original's frame has them: the path
// chosen, the default it is asked with (then the extension), its copy without
// the extension, the filter, the Windows file box and the file window.

// What the load gives where the player cancels: 1, as for a file that
// cannot be opened.
constexpr int32_t cancelled = 1;
// The label of the LOADGAME popup's date, "Date".
constexpr uint32_t date_label = 0x310;

// The load's result's popup's key: "LOAD" and the result's word.
std::string failure_key(int32_t r) {
	switch (r) {
	case civ3::save::cannot_open: return "LOADNONE";
	case civ3::save::bad_magic: return "LOADNOT";
	case civ3::save::refused: return "LOADOLD";
	case civ3::save::bad_records: return "LOADERROR";
	// The original has "LOADSECURITY" for a 5, which load_game never gives
	// (civ3/game/save.cpp, Load).
	default: return "LOAD";
	}
}

// The message log's steps of the load.
constexpr uint32_t load_steps = 0x31, rules_steps = 0xd, view_steps = 4;

// The saved game's maps' views set up anew after a load in a game, each a
// step of the progress; outside a game, their steps at once.
void views_steps() {
	if (the_ui().in_game()) the_ui().lay_out_loaded_views();
	else the_ui().progress(view_steps, nullptr);
}

// The LOADGAME popup's parameters: "Date <date>" (4), the game's difficulty
// (0) and the screen player's leader's title (1), name (2) and civilization
// (3).
void loaded_texts(civ3::GameState& rules_state) {
	char* const date = label(rules_state, date_label);
	put(civ3::temp_str().ptr(), text(date) + " ");
	civ3::game::date_append_text(rules_state);
	civ3::engine::text_param_string(4, civ3::temp_str().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t difficulty = rules_state.game.difficulty;
	char* const name = rules_state.scenario.difficulties[difficulty].name.ptr();
	civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const auto add_name = [&]<auto Name>(uint32_t slot) {
		civ3::Player* p = civ3::player(rules_state, static_cast<uint32_t>(the_ui().screen_player()));
		char* const name = (p->*Name)(rules_state);
		civ3::engine::text_param_string(slot, static_cast<const char*>(name), -1, -1);
	};
	add_name.template operator()<&civ3::Player::leader_title>(1);
	add_name.template operator()<&civ3::Player::leader_name>(2);
	add_name.template operator()<&civ3::Player::civ_noun>(3);
}

} // namespace

int32_t civ3::save::load_game_dialog(civ3::GameState& rules_state, char* path) {
	civ3::ZeroFilled<FileDialog> dialog_storage;
	FileDialog* dialog = dialog_storage.get();
	civ3::FixedString<path_size> chosen_storage{};
	char* const chosen = chosen_storage.ptr();
	open_window();
	civ3::game::Popup popup(civ3::game::PopupKind::shared);
	const auto given = [&] { return path && path[0]; };
	// The saved game's search folder as it was, which the dialog takes. A
	// network game's path given compares with what the original's frame
	// holds there, unset; but the comparison's result is cleared after the
	// load, as is_multiplayer, which chose that path, still holds: nothing the
	// load reads writes multiplayer_state.
	std::string folder_before;
	if (!civ3::net::is_multiplayer() || (civ3::net::is_multiplayer_host() && !given())) {
		the_ui().file_window_create(load_game_label);
		const std::string ext = extension(rules_state);
		civ3::FixedString<path_size> fallback_storage{};
		char* const fallback = fallback_storage.ptr();
		civ3::FixedString<path_size> filter_storage{};
		char* const filter = filter_storage.ptr();
		put(fallback, "saves\\*." + ext);
		put(filter, "*." + ext);
		put_at_most(chosen, prefs::read_string(rules_state, ::civ3::source_literals::str_latest_save.ptr(), fallback, 0), path_size);
		if (!chosen_storage[0]) put(chosen, text(fallback));
		dialog->set_title(chosen);
		dialog->set_extension(rules_state.save_extension);
		dialog->add_filter(filter, label(rules_state, save_files_label));
		put(fallback, "." + ext);
		the_ui().file_window_set_file(chosen);
		the_ui().file_window_add_extension(fallback);
		char* file = nullptr;
		if (windows_file_box(rules_state)) {
			file = dialog->open(false, 1u);
		} else {
			file = the_ui().file_window_choose(false);
			the_ui().file_window_reset();
		}
		civ3::engine::flush_paint_messages();
		if (!file) {
			close_window(FileWindowEnd::cancelled);
			return cancelled;
		}
		const std::string name = text(file);
		put(chosen, name);
		// "Latest Save": the path without its extension, unless an autosave's.
		civ3::FixedString<path_size> latest_storage{};
		char* const latest = latest_storage.ptr();
		put(latest, name.substr(0, name.find('.')));
		if (text(latest).find("auto\\") == std::string::npos)
			prefs::write_string(rules_state, ::civ3::source_literals::str_latest_save.ptr(), latest);
		folder_before = text(rules_state.saved_search_folder.ptr());
		const bool network = civ3::net::is_multiplayer();
		if (network && !civ3::mp_running()) {
			put(reinterpret_cast<char*>(&civ3::mp_setup::mp_load_path()), name);
			civ3::game::the_interface().send_session_setup();
			put(path, name);
		}
	}
	// A network game's path is the one given; the host's its choice, which
	// the players are given.
	if (civ3::net::is_multiplayer() && (!civ3::net::is_multiplayer_host() || given())) put(chosen, text(path));
	if (civ3::net::is_multiplayer() && civ3::net::is_multiplayer_host()) {
		put(path, text(chosen));
		put(civ3::mp_setup::the_mp_setup().load_path.ptr(), text(path));
	}
	the_ui().progress_begin(load_steps);
	const int32_t r = load_game(rules_state, chosen);
	// Whether the saved game's files are searched for elsewhere than before,
	// as strcmp's sign.
	const int cmp = rules_state.saved_search_folder.view().compare(folder_before);
	rules_state.start_pending = cmp < 0 ? -1 : cmp > 0 ? 1 : 0;
	civ3::engine::search_path_set_folder(rules_state.saved_search_folder.ptr());
	if (civ3::net::is_multiplayer()) {
		rules_state.start_pending = 0;
		rules_state.saved_search_folder[0] = 0;
	}
	if (r != loaded) {
		rules_state.scenario.clear_loaded();
		civ3::engine::text_param_string(0, chosen, static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_int(0, r);
		put(civ3::temp_str().ptr(), failure_key(r));
		the_ui().end_busy();
		popup_text(popup, civ3::temp_str().ptr());
		popup.show();
	} else {
		// The original first reloads the default rules for a save of a format
		// before 0x0d, keeping its scenario's title and description, unless the
		// game is a scenario's (game_has_setup_kind(2)). No load leaves such a
		// format: load_game refuses the formats before 0x0e (save.h's
		// oldest_major, 0x005921cd) before it sets save_major, which only it
		// (0x005921df), save_game (0x18) and 0x00593f00 (0x18) write.
		the_ui().progress(rules_steps, nullptr);
		views_steps();
		loaded_texts(rules_state);
		if (!civ3::net::is_multiplayer()) {
			popup_text(popup, ::source_literals::str_loadgame.ptr());
			the_ui().end_busy();
			civ3::engine::flush_paint_messages();
			popup.show();
		} else {
			the_ui().end_busy();
			civ3::engine::flush_paint_messages();
		}
		civ3::game::map_music_next_track(rules_state);
	}
	civ3::engine::flush_paint_messages();
	close_window(FileWindowEnd::loaded);
	return r;
}

// ------------------------------------------------------------ small helpers

void civ3::Scenario::clear_loaded() {
	Scenario* self = this;
		self->loaded = 0;
}

int32_t civ3::save::save_read_magic(char* to, const char* from) {
	const std::string s = text(from);
	put(to, s);
	return static_cast<int32_t>(s.size()) + 2;
}

