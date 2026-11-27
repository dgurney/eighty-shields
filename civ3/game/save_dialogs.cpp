// The Save dialog's file and the load of a saved game (civ3/include/civ3/game/save.h), and
// the file window that both show (civ3/include/civ3/ui/file_window.h).
//
// Both keep the Windows file box (civ3/engine/file_dialog.cpp) and the game's file
// window on their stacks, which they make whether they show them or not, and which
// stay where the originals' frames have them, as do the buffers whose addresses go to
// callees: the path chosen, the default the preferences are asked with, the filter
// and the extension; the calls go below them. The copy the load makes of the saved
// game's search folder is a host string, as nothing but the code here reads it. The
// file window's destructor is
// inlined by both, the load's twice and to two depths: each calls what its original
// calls, in its order.
//
// The C runtime's strchr and strstr, which the originals call on the path, are the
// host's (docs/ARCHITECTURE.md, "Native functions"); the string copies and
// lstrcpynA, which the originals inline or import, are written out here.

#include "civ3/game/image_strings.h"
#include "civ3/engine/files.h"
#include "civ3/engine/native/snippets.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/message_pump.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/timer.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/guest/frame.h"
#include "civ3/net/multiplayer.h"
#include "civ3/source_literals.h"
#include "civ3/game/native/audio_policy.h"
#include "civ3/game/native/dates.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/map_view.h"
#include "civ3/guest/override.h"
#include "platform/input.h"
#include "civ3/game/save.h"
#include "civ3/net/session.h"

#include "civ3/engine/file_dialog.h"
#include "civ3/engine/flc.h"
#include "civ3/game/game.h"
#include "civ3/net/screen_views.h"
#include "civ3/game/labels.h"
#include "civ3/game/player.h"
#include "civ3/game/prefs.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/popup.h"

#include <cstring>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_loadgame, "LOADGAME");
CIV3_STRING(str_windows_file_box, "WindowsFileBox");

} // namespace source_literals
} // namespace

namespace {

using civ3::FileDialog;
using civ3::FileWindow;
using civ3::gaddr;
using civ3::ui::Inline;

CIV3_GLOBAL(saved_folder, saved_search_folder, char[0x100]);
CIV3_GLOBAL(file_window_open, file_window_open, civ3::gaddr<FileWindow>);
CIV3_GLOBAL(game_absent, no_game_running, uint32_t);
CIV3_GLOBAL(advisor_map_view, advisor_map_view, civ3::MapView);
CIV3_GLOBAL(game_start_pending, start_pending, int32_t);
CIV3_GLOBAL(multiplayer_running, mp_running, uint8_t);
CIV3_GLOBAL(multiplayer_load_path, mp_load_path, int8_t);

std::string text(gaddr<const char> a) { return std::string(civ3::Bytes(a).str()); }

void put(gaddr<char> to, std::string_view s) {
	const civ3::Bytes bytes(to);
	bytes.copy(s.data(), s.size());
	bytes.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void put_at_most(gaddr<char> to, civ3::gaddr<const char> from, uint32_t n) {
	const std::string s = text(from);
	put(to, std::string_view(s).substr(0, n - 1));
}

constexpr uint32_t none = 0xffffffff;
constexpr uint32_t path_size = 0x100;

// The save files' extension, "SAV".
std::string extension() { return text(::civ3::image_strings::save_extension().get()); }

// A label (labels.h), checked in the text buffer as every reader of one
// checks it.
civ3::gaddr<char> label(uint32_t offset) {
	const gaddr<const char> at = civ3::text_labels()[offset / sizeof(uint32_t)].get();
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), at);
}

bool multiplayer() { return static_cast<uint8_t>(civ3::net::is_multiplayer()); }
bool host() {
	return civ3::net::is_multiplayer_host();
}

// Whether the Windows file box shows instead of the file window: conquests.ini's
// WindowsFileBox, which is written back as it was read.
bool windows_file_box() {
	namespace prefs = civ3::prefs;
	const int32_t windows = prefs::read_int(::source_literals::str_windows_file_box.ptr(), 0, 0);
	prefs::write_int(::source_literals::str_windows_file_box.ptr(), static_cast<uint32_t>(windows), 0);
	return windows != 0;
}

// The cursor back to the game's, which a long task's leaves busy.
void restore_cursor() {
	const civ3::MainScreen screen = civ3::the_main_screen();
	const civ3::Form cursor = civ3::cast<civ3::Form>(screen.cursor_object());
	if (screen.cursor_busy_flag() || civ3::engine::window_shown(cursor.window())) {
		platform::input::set_cursor(screen.cursor_handle().get());
		screen.cursor_busy_flag() = 0;
	}
	civ3::engine::form_reset(cursor);
}

// The game's popup's text set to the script's `key` (Popup::text_slot), not
// to be shown in a network game's AI turn there.
void popup_text(civ3::Popup popup, gaddr<const char> key) {
	const uint32_t flags = multiplayer() ? civ3::Popup::not_now : 0u;
	popup.set_script_text(civ3::script_path().ptr(), key, static_cast<int32_t>(none), 0, flags, 0);
}

// ------------------------------------------------------------ the file window's destructor

// Its first steps, which every inlining has: its vtables, and its form reset
// (0x004a0640, a jmp to form_reset).
void destruct_window_start(FileWindow window) {
	window.form().window().vtable() = CIV3_VTABLE(file_window_vtable);
	window.form().surface().vtable() = CIV3_VTABLE(file_window_surface_vtable);
	civ3::engine::form_reset(window.as<civ3::Form>());
}

// A scroll bar, inlined whole: its vtables and reset, its buttons, then its
// form's part.
void destruct_scroll_bar(civ3::ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::ui::scroll_bar_reset(bar);
	civ3::ui::destruct_popup_button<Inline::once>(bar.last());
	civ3::ui::destruct_popup_button<Inline::once>(bar.first());
	civ3::engine::form_destruct(bar.as<civ3::Form>());
}

// The browser's list box's parts (its virtual bases, list_box.h): its form,
// whose destructor list_box_destruct is and which ends with the form's
// part, and the list's part.

// The browser inlined as far as its text field: its vtable and close, its
// list box's parts.
void destruct_browser_start(civ3::FileBrowser browser) {
	browser.vtable() = CIV3_VTABLE(file_browser_vtable);
	civ3::ui::file_browser_close(browser);
	const civ3::ListBox list = browser.list();
	civ3::ui::list_box_destruct(list.standalone_form());
	civ3::ui::list_part_destruct(list.member_at<civ3::ListBoxBase>(civ3::ListBox::base_at));
	civ3::engine::form_destruct(list.standalone_form());
}

// The browser's sprite, the last of its parts.
void destruct_browser_sprite(civ3::FileBrowser browser) {
	const civ3::Sprite sprite = browser.member_at<civ3::Sprite>(civ3::FileBrowser::sprite_at);
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::engine::sprite_release(sprite);
}

// The window and the dialog as the load's cancel leaves them: the scroll bar's
// and the browser's destructors called.
void destruct_called(FileWindow window, FileDialog dialog) {
	destruct_window_start(window);
	civ3::ui::scroll_bar_destruct(window.scroll_bar());
	civ3::ui::file_browser_destruct(window.browser());
	civ3::engine::form_destruct(window.as<civ3::Form>());
	civ3::file_dialog::destruct(dialog);
}

// As the Save dialog leaves them: the scroll bar inlined, and the browser as far
// as its text field, whose destructor and its buttons' it calls.
void destruct_save(FileWindow window, FileDialog dialog) {
	destruct_window_start(window);
	destruct_scroll_bar(window.scroll_bar());
	const civ3::FileBrowser browser = window.browser();
	destruct_browser_start(browser);
	civ3::ui::text_field_destruct(browser.member_at<civ3::TextField>(civ3::FileBrowser::field_at));
	civ3::ui::destruct_popup_button<Inline::none>(browser.member_at<civ3::Button>(civ3::FileBrowser::cancel_at));
	civ3::ui::destruct_popup_button<Inline::none>(browser.member_at<civ3::Button>(civ3::FileBrowser::ok_at));
	destruct_browser_sprite(browser);
	civ3::engine::form_destruct(window.as<civ3::Form>());
	civ3::file_dialog::destruct(dialog);
}

// The text field's scroll bar, after its form.
constexpr uint32_t field_scroll_bar_at = sizeof(civ3::FormLayout);

// As the load leaves them after a load: everything inlined.
void destruct_load(FileWindow window, FileDialog dialog) {
	destruct_window_start(window);
	destruct_scroll_bar(window.scroll_bar());
	const civ3::FileBrowser browser = window.browser();
	destruct_browser_start(browser);
	const civ3::TextField field = browser.field();
	const civ3::Form form = field.as<civ3::Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::ui::text_field_destroy(field);
	civ3::engine::timer_destruct(field.blink_timer());
	destruct_scroll_bar(field.member_at<civ3::ScrollBar>(field_scroll_bar_at));
	civ3::engine::form_destruct(field.as<civ3::Form>());
	civ3::ui::destruct_popup_button<Inline::once>(browser.member_at<civ3::Button>(civ3::FileBrowser::cancel_at));
	civ3::ui::destruct_popup_button<Inline::once>(browser.member_at<civ3::Button>(civ3::FileBrowser::ok_at));
	destruct_browser_sprite(browser);
	civ3::engine::form_destruct(window.as<civ3::Form>());
	civ3::file_dialog::destruct(dialog);
}

// The dialog and the window as both make them.
void construct(FileWindow window, FileDialog dialog) {
	civ3::file_dialog::construct(dialog);
	civ3::ui::file_window_construct(window);
}

// The window made over the main screen, with its caption.
void create(FileWindow window, uint32_t caption) {
	civ3::ui::file_window_create(window);
	put_at_most(window.title().ptr(), label(caption), path_size);
}

} // namespace

// ------------------------------------------------------------ the file window

civ3::gaddr<char> civ3::ui::file_window_save(FileWindow self) {
	file_window_open() = self;
	return file_browser_save(self.browser());
}

civ3::gaddr<char> civ3::ui::file_window_load(FileWindow self) {
	file_window_open() = self;
	return file_browser_load(self.browser());
}

// ------------------------------------------------------------ the Save dialog's file

namespace {

// save_file_dialog's locals, where the original's frame has them: the filter
// and then the extension, the Windows file box and the file window.

// Labels: the windows' captions, the default name's "of the" and the filter's
// "Save Files".
constexpr uint32_t save_game_label = 0x2fc, of_the_label = 0x398, save_files_label = 0x3e0, load_game_label = 0x474;

// Whether the game's file window can show: over the main screen, in a game.
bool window_can_show() {
	return civ3::engine::window_shown(civ3::the_main_screen().as<civ3::Window>()) &&
	       game_absent() == 0;
}

// The screen player's name of a kind (its leader's, its civilization's noun),
// appended to the temporary string.
template <auto Name> void add_player_text() {
	const civ3::Player p = civ3::player(static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()));
	const gaddr<char> name = Name(p);
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + text(name));
}

} // namespace

int32_t civ3::save::save_file_dialog(gaddr<char> out, uint32_t) {
	civ3::storage_t<FileDialog> dialog_storage{};
	const FileDialog dialog = civ3::local_view<FileDialog>(dialog_storage);
	civ3::storage_t<FileWindow> window_storage{};
	const FileWindow window = civ3::local_view<FileWindow>(window_storage);
	construct(window, dialog);
	if (window_can_show()) create(window, save_game_label);
	// The name it starts with: saves\<leader> of the <civilization>, <date>.SAV.
	put(civ3::temp_str().ptr(), "saves\\");
	add_player_text<players::leader_name>();
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + " ");
	const gaddr<char> of_the = label(of_the_label);
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + text(of_the) + " ");
	add_player_text<players::civ_noun>();
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + ", ");
	civ3::game::date_append_text();
	put(civ3::temp_str().ptr(), text(civ3::temp_str().ptr()) + "." + extension());
	file_dialog::set_title(dialog, civ3::temp_str().ptr());
	ui::file_browser_set_file(window.browser(), civ3::temp_str().ptr());
	file_dialog::set_extension(dialog, ::civ3::image_strings::save_extension().get());
	civ3::storage_t<char[path_size]> scratch_storage{};
	const gaddr<char> scratch = civ3::local_view<char[path_size]>(scratch_storage).ptr();
	put(scratch, "*." + extension());
	file_dialog::add_filter(dialog, scratch, label(save_files_label));
	put(scratch, "." + extension());
	ui::file_browser_add_extension(window.browser(), scratch);
	const bool windows = windows_file_box();
	const gaddr<char> chosen = window_can_show() && !windows
	                               ? ui::file_window_save(window)
	                               : file_dialog::save(dialog, false, 1u);
	civ3::engine::flush_paint_messages();
	if (chosen) put(out, text(chosen));
	destruct_save(window, dialog);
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

// The saved game's maps' views set up anew after a load in a game: the main
// GUI's map view and the advisors', each a step of the progress.
void views_steps() {
	if (game_absent() == 0) {
		civ3::ui::map_view_lay_out(civ3::net::screens::map_view(), static_cast<int32_t>(none), static_cast<int32_t>(none), 1);
		civ3::ui::message_log_progress(civ3::the_main_gui(), 1, nullptr);
		civ3::ui::map_view_update(civ3::net::screens::map_view());
		civ3::ui::message_log_progress(civ3::the_main_gui(), 1, nullptr);
		civ3::ui::map_view_lay_out(advisor_map_view(), 0x12c, 0x91, 1);
		civ3::ui::message_log_progress(civ3::the_main_gui(), 1, nullptr);
		civ3::ui::map_view_update(advisor_map_view());
		civ3::ui::message_log_progress(civ3::the_main_gui(), 1, nullptr);
	} else {
		civ3::ui::message_log_progress(civ3::the_main_gui(), view_steps, nullptr);
	}
}

// The LOADGAME popup's parameters: "Date <date>" (4), the game's difficulty
// (0) and the screen player's leader's title (1), name (2) and civilization
// (3).
void loaded_texts() {
	const gaddr<char> date = label(date_label);
	put(civ3::temp_str().ptr(), text(date) + " ");
	civ3::game::date_append_text();
	civ3::engine::text_param_string(4, civ3::temp_str().ptr(), static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t difficulty = civ3::the_game().difficulty();
	const gaddr<char> name = civ3::the_scenario().difficulties()[difficulty].name().ptr();
	civ3::engine::text_param_string(0, name, static_cast<int32_t>(none), static_cast<int32_t>(none));
	const auto add_name = [&]<auto Name>(uint32_t slot) {
		const civ3::Player p = civ3::player(static_cast<uint32_t>(civ3::the_main_screen().screen_player().get()));
		const gaddr<char> name = Name(p);
		civ3::engine::text_param_string(slot, name.as<const char>(), -1, -1);
	};
	add_name.template operator()<civ3::players::leader_title>(1);
	add_name.template operator()<civ3::players::leader_name>(2);
	add_name.template operator()<civ3::players::civ_noun>(3);
}

} // namespace

int32_t civ3::save::load_game_dialog(gaddr<char> path) {
	civ3::storage_t<FileDialog> dialog_storage{};
	const FileDialog dialog = civ3::local_view<FileDialog>(dialog_storage);
	civ3::storage_t<FileWindow> window_storage{};
	const FileWindow window = civ3::local_view<FileWindow>(window_storage);
	civ3::storage_t<char[path_size]> chosen_storage{};
	const gaddr<char> chosen = civ3::local_view<char[path_size]>(chosen_storage).ptr();
	construct(window, dialog);
	const Popup popup = Popup(ui::get_popup_form());
	const auto given = [&] { return path && Bytes(path).at<uint8_t>(0).get(); };
	// The saved game's search folder as it was, which the dialog takes. A
	// network game's path given compares with what the original's frame
	// holds there, unset; but the comparison's result is cleared after the
	// load, as is_multiplayer, which chose that path, still holds: nothing the
	// load reads writes multiplayer_state.
	std::string folder_before;
	if (!multiplayer() || (host() && !given())) {
		create(window, load_game_label);
		const std::string ext = extension();
		civ3::storage_t<char[path_size]> fallback_storage{};
		const gaddr<char> fallback = civ3::local_view<char[path_size]>(fallback_storage).ptr();
		civ3::storage_t<char[path_size]> filter_storage{};
		const gaddr<char> filter = civ3::local_view<char[path_size]>(filter_storage).ptr();
		put(fallback, "saves\\*." + ext);
		put(filter, "*." + ext);
		put_at_most(chosen, prefs::read_string(::civ3::source_literals::str_latest_save.ptr(), fallback, 0), path_size);
		if (!Bytes(chosen).at<uint8_t>(0).get()) put(chosen, text(fallback));
		file_dialog::set_title(dialog, chosen);
		file_dialog::set_extension(dialog, ::civ3::image_strings::save_extension().get());
		file_dialog::add_filter(dialog, filter, label(save_files_label));
		put(fallback, "." + ext);
		ui::file_browser_set_file(window.browser(), chosen);
		ui::file_browser_add_extension(window.browser(), fallback);
		gaddr<char> file = nullptr;
		if (windows_file_box()) {
			file = file_dialog::open(dialog, false, 1u);
		} else {
			file = ui::file_window_load(window);
			civ3::engine::form_reset(window.as<civ3::Form>());
		}
		civ3::engine::flush_paint_messages();
		if (!file) {
			destruct_called(window, dialog);
			return cancelled;
		}
		const std::string name = text(file);
		put(chosen, name);
		// "Latest Save": the path without its extension, unless an autosave's.
		civ3::storage_t<char[path_size]> latest_storage{};
		const gaddr<char> latest = civ3::local_view<char[path_size]>(latest_storage).ptr();
		put(latest, name.substr(0, name.find('.')));
		if (text(latest).find("auto\\") == std::string::npos)
			prefs::write_string(::civ3::source_literals::str_latest_save.ptr(), latest);
		folder_before = text(saved_folder().ptr());
		const bool network = multiplayer();
		if (network && !multiplayer_running()) {
			put(multiplayer_load_path().ptr().as<char>(), name);
			net::send_game_setup(net::the_mp_session(), 0);
			put(path, name);
		}
	}
	// A network game's path is the one given; the host's its choice, which
	// the players are given.
	if (multiplayer() && (!host() || given())) put(chosen, text(path));
	if (multiplayer() && host()) {
		put(path, text(chosen));
		put(multiplayer_load_path().ptr().as<char>(), text(path));
	}
	civ3::ui::message_log_begin_progress(civ3::the_main_gui(), load_steps, 1, civ3::DrawingFont::none());
	const int32_t r = load_game(chosen);
	// Whether the saved game's files are searched for elsewhere than before,
	// as strcmp's sign.
	const int cmp = civ3::bytes_of(saved_folder()).str().compare(folder_before);
	game_start_pending() = cmp < 0 ? -1 : cmp > 0 ? 1 : 0;
	civ3::engine::search_path_set_folder(saved_folder().ptr());
	if (multiplayer()) {
		game_start_pending() = 0;
		saved_folder().bytes()[0] = 0;
	}
	if (r != loaded) {
		scenario_clear_loaded(the_scenario());
		civ3::engine::text_param_string(0, chosen, static_cast<int32_t>(none), static_cast<int32_t>(none));
		civ3::engine::text_param_int(0, r);
		put(civ3::temp_str().ptr(), failure_key(r));
		restore_cursor();
		popup_text(popup, civ3::temp_str().ptr());
		ui::popup_show(popup, 0, 0);
	} else {
		// The original first reloads the default rules for a save of a format
		// before 0x0d, keeping its scenario's title and description, unless the
		// game is a scenario's (game_has_setup_kind(2)). No load leaves such a
		// format: load_game refuses the formats before 0x0e (save.h's
		// oldest_major, 0x005921cd) before it sets save_major, which only it
		// (0x005921df), save_game (0x18) and 0x00593f00 (0x18) write.
		civ3::ui::message_log_progress(civ3::the_main_gui(), rules_steps, nullptr);
		views_steps();
		loaded_texts();
		if (!multiplayer()) {
			popup_text(popup, ::source_literals::str_loadgame.ptr());
			restore_cursor();
			civ3::engine::flush_paint_messages();
			ui::popup_show(popup, 0, 0);
		} else {
			restore_cursor();
			civ3::engine::flush_paint_messages();
		}
		civ3::game::advisor_close();
	}
	civ3::engine::flush_paint_messages();
	destruct_load(window, dialog);
	return r;
}

// ------------------------------------------------------------ small helpers

void civ3::save::scenario_clear_loaded(Scenario self) {
		self.loaded() = 0;
}

int32_t civ3::save::save_read_magic(gaddr<char> to, gaddr<const char> from) {
	const std::string s = text(from);
	put(to, s);
	return static_cast<int32_t>(s.size()) + 2;
}

