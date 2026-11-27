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

CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(text_param_int);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(flush_paint_messages);
CIV3_HAND_WRITTEN(search_path_set_folder);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(text_field_destroy);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(text_field_destruct);
CIV3_HAND_WRITTEN(scroll_bar_destruct);
CIV3_HAND_WRITTEN(player_leader_title);
CIV3_HAND_WRITTEN(player_leader_name);
CIV3_HAND_WRITTEN(player_civ_noun);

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

std::string text(const rc::Cpu& c, gaddr<const char> a) { return std::string(civ3::Bytes(c, a).str()); }

void put(rc::Cpu& c, gaddr<char> to, std::string_view s) {
	const civ3::Bytes bytes(c, to);
	bytes.copy(s.data(), s.size());
	bytes.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void put_at_most(rc::Cpu& c, gaddr<char> to, civ3::gaddr<const char> from, uint32_t n) {
	const std::string s = text(c, from);
	put(c, to, std::string_view(s).substr(0, n - 1));
}

constexpr uint32_t none = 0xffffffff;
constexpr uint32_t path_size = 0x100;

// The save files' extension, "SAV".
std::string extension(const rc::Cpu& c) { return text(c, ::civ3::image_strings::save_extension(c).get()); }

// A label (labels.h), checked in the text buffer as every reader of one
// checks it.
civ3::gaddr<char> label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	const gaddr<const char> at = civ3::text_labels(c)[offset / sizeof(uint32_t)].get();
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), at);
}

bool multiplayer(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer>(c,
	depth)); }
bool host(rc::Cpu& c, uint32_t depth) {
	return civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth);
}

// Whether the Windows file box shows instead of the file window: conquests.ini's
// WindowsFileBox, which is written back as it was read.
bool windows_file_box(rc::Cpu& c, uint32_t depth) {
	namespace prefs = civ3::prefs;
	const int32_t windows = civ3::direct_at<prefs::read_int>(c, depth, ::source_literals::str_windows_file_box.ptr(), 0, 0);
	civ3::direct_at<prefs::write_int>(c, depth, ::source_literals::str_windows_file_box.ptr(), static_cast<uint32_t>(windows), 0);
	return windows != 0;
}

// The cursor back to the game's, which a long task's leaves busy.
void restore_cursor(rc::Cpu& c, uint32_t depth) {
	const civ3::MainScreen screen = civ3::the_main_screen(c);
	const civ3::Form cursor = civ3::cast<civ3::Form>(c, screen.cursor_object());
	if (screen.cursor_busy_flag() || civ3::direct_at<civ3::engine::window_shown>(c, depth, cursor.window())) {
		civ3::platform_at<platform::input::set_cursor>(c, depth, screen.cursor_handle().get());
		screen.cursor_busy_flag() = 0;
	}
	civ3::direct_at<civ3::engine::form_reset>(c, depth, cursor);
}

// The game's popup's text set to the script's `key` (Popup::text_slot), not
// to be shown in a network game's AI turn there.
void popup_text(rc::Cpu& c, uint32_t depth, civ3::Popup popup, gaddr<const char> key) {
	const uint32_t flags = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
	popup.set_script_text_at(c, depth, civ3::script_path(c).ptr(), key, static_cast<int32_t>(none), 0, flags, 0);
}

// ------------------------------------------------------------ the file window's destructor

// Its first steps, which every inlining has: its vtables, and its form reset
// (0x004a0640, a jmp to form_reset).
void destruct_window_start(rc::Cpu& c, uint32_t depth, FileWindow window) {
	window.form().window().vtable() = CIV3_VTABLE(file_window_vtable);
	window.form().surface().vtable() = CIV3_VTABLE(file_window_surface_vtable);
	civ3::direct_at<civ3::engine::form_reset>(c, depth, window.as<civ3::Form>());
}

// A scroll bar, inlined whole: its vtables and reset, its buttons, then its
// form's part.
void destruct_scroll_bar(rc::Cpu& c, uint32_t depth, civ3::ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::direct_at<civ3::ui::scroll_bar_reset>(c, depth, bar);
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, bar.last());
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, bar.first());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, bar.as<civ3::Form>());
}

// The browser's list box's parts (its virtual bases, list_box.h): its form,
// whose destructor list_box_destruct is and which ends with the form's
// part, and the list's part.


// The browser inlined as far as its text field: its vtable and close, its
// list box's parts.
void destruct_browser_start(rc::Cpu& c, uint32_t depth, civ3::FileBrowser browser) {
	browser.vtable() = CIV3_VTABLE(file_browser_vtable);
	civ3::direct_at<civ3::ui::file_browser_close>(c, depth, browser);
	const civ3::ListBox list = browser.list();
	civ3::direct_at<civ3::ui::list_box_destruct>(c, depth, list.standalone_form());
	civ3::direct_at<civ3::ui::list_part_destruct>(c, depth, list.member_at<civ3::ListBoxBase>(civ3::ListBox::base_at));
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, list.standalone_form());
}

// The browser's sprite, the last of its parts.
void destruct_browser_sprite(rc::Cpu& c, uint32_t depth, civ3::FileBrowser browser) {
	const civ3::Sprite sprite = browser.member_at<civ3::Sprite>(civ3::FileBrowser::sprite_at);
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, sprite);
}

// The window and the dialog as the load's cancel leaves them: the scroll bar's
// and the browser's destructors called.
void destruct_called(rc::Cpu& c, uint32_t depth, FileWindow window, FileDialog dialog) {
	destruct_window_start(c, depth, window);
	civ3::direct_at<civ3::ui::scroll_bar_destruct>(c, depth, window.scroll_bar());
	civ3::direct_at<civ3::ui::file_browser_destruct>(c, depth, window.browser());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, window.as<civ3::Form>());
	civ3::direct_at<civ3::file_dialog::destruct>(c, depth, dialog);
}

// As the Save dialog leaves them: the scroll bar inlined, and the browser as far
// as its text field, whose destructor and its buttons' it calls.
void destruct_save(rc::Cpu& c, uint32_t depth, FileWindow window, FileDialog dialog) {
	destruct_window_start(c, depth, window);
	destruct_scroll_bar(c, depth, window.scroll_bar());
	const civ3::FileBrowser browser = window.browser();
	destruct_browser_start(c, depth, browser);
	civ3::direct_at<civ3::ui::text_field_destruct>(c, depth,
		browser.member_at<civ3::TextField>(civ3::FileBrowser::field_at));
	civ3::ui::destruct_popup_button<Inline::none>(c, depth, browser.member_at<civ3::Button>(civ3::FileBrowser::cancel_at));
	civ3::ui::destruct_popup_button<Inline::none>(c, depth, browser.member_at<civ3::Button>(civ3::FileBrowser::ok_at));
	destruct_browser_sprite(c, depth, browser);
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, window.as<civ3::Form>());
	civ3::direct_at<civ3::file_dialog::destruct>(c, depth, dialog);
}

// The text field's scroll bar, after its form.
constexpr uint32_t field_scroll_bar_at = sizeof(civ3::FormLayout);

// As the load leaves them after a load: everything inlined.
void destruct_load(rc::Cpu& c, uint32_t depth, FileWindow window, FileDialog dialog) {
	destruct_window_start(c, depth, window);
	destruct_scroll_bar(c, depth, window.scroll_bar());
	const civ3::FileBrowser browser = window.browser();
	destruct_browser_start(c, depth, browser);
	const civ3::TextField field = browser.field();
	const civ3::Form form = field.as<civ3::Form>();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::direct_at<civ3::ui::text_field_destroy>(c, depth, field);
	civ3::direct_at<civ3::engine::timer_destruct>(c, depth, field.blink_timer());
	destruct_scroll_bar(c, depth, field.member_at<civ3::ScrollBar>(field_scroll_bar_at));
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, field.as<civ3::Form>());
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, browser.member_at<civ3::Button>(civ3::FileBrowser::cancel_at));
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, browser.member_at<civ3::Button>(civ3::FileBrowser::ok_at));
	destruct_browser_sprite(c, depth, browser);
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, window.as<civ3::Form>());
	civ3::direct_at<civ3::file_dialog::destruct>(c, depth, dialog);
}

// The dialog and the window as both make them.
void construct(rc::Cpu& c, uint32_t depth, FileWindow window, FileDialog dialog) {
	civ3::direct_at<civ3::file_dialog::construct>(c, depth, dialog);
	civ3::direct_at<civ3::ui::file_window_construct>(c, depth, window);
}

// The window made over the main screen, with its caption.
void create(rc::Cpu& c, uint32_t depth, FileWindow window, uint32_t caption) {
	civ3::direct_at<civ3::ui::file_window_create>(c, depth, window);
	put_at_most(c, window.title().ptr(), label(c, depth, caption), path_size);
}

} // namespace

// ------------------------------------------------------------ the file window

civ3::gaddr<char> civ3::ui::file_window_save(rc::Cpu& c, FileWindow self) {
	file_window_open(c) = self;
	return direct<file_browser_save>(c, self.browser());
}

civ3::gaddr<char> civ3::ui::file_window_load(rc::Cpu& c, FileWindow self) {
	file_window_open(c) = self;
	return direct<file_browser_load>(c, self.browser());
}

// ------------------------------------------------------------ the Save dialog's file

namespace {

// save_file_dialog's locals, where the original's frame has them: the filter
// and then the extension, the Windows file box and the file window.
constexpr uint32_t save_scratch_at = 0x551c;

// Labels: the windows' captions, the default name's "of the" and the filter's
// "Save Files".
constexpr uint32_t save_game_label = 0x2fc, of_the_label = 0x398, save_files_label = 0x3e0, load_game_label = 0x474;

// Whether the game's file window can show: over the main screen, in a game.
bool window_can_show(rc::Cpu& c, uint32_t depth) {
	return civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::the_main_screen(c).as<civ3::Window>()) &&
	       game_absent(c) == 0;
}

// The screen player's name of a kind (its leader's, its civilization's noun),
// appended to the temporary string.
template <auto Name> void add_player_text(rc::Cpu& c, uint32_t depth) {
	const civ3::Player p = civ3::player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
	const gaddr<char> name = civ3::direct_at<Name>(c, depth, p);
	put(c, civ3::temp_str(c).ptr(), text(c, civ3::temp_str(c).ptr()) + text(c, name));
}

} // namespace

int32_t civ3::save::save_file_dialog(rc::Cpu& c, gaddr<char> out, uint32_t) {
	constexpr uint32_t depth = save_scratch_at;
	civ3::storage_t<FileDialog> dialog_storage{};
	const FileDialog dialog = civ3::local_view<FileDialog>(dialog_storage);
	civ3::storage_t<FileWindow> window_storage{};
	const FileWindow window = civ3::local_view<FileWindow>(window_storage);
	construct(c, depth, window, dialog);
	if (window_can_show(c, depth)) create(c, depth, window, save_game_label);
	// The name it starts with: saves\<leader> of the <civilization>, <date>.SAV.
	put(c, civ3::temp_str(c).ptr(), "saves\\");
	add_player_text<players::leader_name>(c, depth);
	put(c, civ3::temp_str(c).ptr(), text(c, civ3::temp_str(c).ptr()) + " ");
	const gaddr<char> of_the = label(c, depth, of_the_label);
	put(c, civ3::temp_str(c).ptr(), text(c, civ3::temp_str(c).ptr()) + text(c, of_the) + " ");
	add_player_text<players::civ_noun>(c, depth);
	put(c, civ3::temp_str(c).ptr(), text(c, civ3::temp_str(c).ptr()) + ", ");
	civ3::direct_at<civ3::game::date_append_text>(c, depth);
	put(c, civ3::temp_str(c).ptr(), text(c, civ3::temp_str(c).ptr()) + "." + extension(c));
	direct_at<file_dialog::set_title>(c, depth, dialog, civ3::temp_str(c).ptr());
	direct_at<ui::file_browser_set_file>(c, depth, window.browser(), civ3::temp_str(c).ptr());
	direct_at<file_dialog::set_extension>(c, depth, dialog, ::civ3::image_strings::save_extension(c).get());
	civ3::storage_t<char[path_size]> scratch_storage{};
	const gaddr<char> scratch = civ3::local_view<char[path_size]>(scratch_storage).ptr();
	put(c, scratch, "*." + extension(c));
	direct_at<file_dialog::add_filter>(c, depth, dialog, scratch, label(c, depth, save_files_label));
	put(c, scratch, "." + extension(c));
	direct_at<ui::file_browser_add_extension>(c, depth, window.browser(), scratch);
	const bool windows = windows_file_box(c, depth);
	const gaddr<char> chosen = window_can_show(c, depth) && !windows
	                               ? direct_at<ui::file_window_save>(c, depth, window)
	                               : direct_at<file_dialog::save>(c, depth, dialog, false, 1u);
	civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
	if (chosen) put(c, out, text(c, chosen));
	destruct_save(c, depth, window, dialog);
	return chosen ? 0 : 1;
}

// ------------------------------------------------------------ the load

namespace {

// load_game_dialog's locals, where the original's frame has them: the path
// chosen, the default it is asked with (then the extension), its copy without
// the extension, the filter, the Windows file box and the file window.
constexpr uint32_t chosen_at = 0x5bdc;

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
void views_steps(rc::Cpu& c, uint32_t depth) {
	if (game_absent(c) == 0) {
		civ3::direct_at<civ3::ui::map_view_lay_out>(c, depth, civ3::net::screens::map_view(c),
			static_cast<int32_t>(none), static_cast<int32_t>(none), 1);
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, nullptr);
		civ3::direct_at<civ3::ui::map_view_update>(c, depth, civ3::net::screens::map_view(c));
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, nullptr);
		civ3::direct_at<civ3::ui::map_view_lay_out>(c, depth, advisor_map_view(c), 0x12c,
			0x91, 1);
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, nullptr);
		civ3::direct_at<civ3::ui::map_view_update>(c, depth, advisor_map_view(c));
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, nullptr);
	} else {
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), view_steps,
			nullptr);
	}
}

// The LOADGAME popup's parameters: "Date <date>" (4), the game's difficulty
// (0) and the screen player's leader's title (1), name (2) and civilization
// (3).
void loaded_texts(rc::Cpu& c, uint32_t depth) {
	const gaddr<char> date = label(c, depth, date_label);
	put(c, civ3::temp_str(c).ptr(), text(c, date) + " ");
	civ3::direct_at<civ3::game::date_append_text>(c, depth);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 4, civ3::temp_str(c).ptr(),
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t difficulty = civ3::the_game(c).difficulty();
	const gaddr<char> name = civ3::the_scenario(c).difficulties()[difficulty].name().ptr();
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	const auto add_name = [&]<auto Name>(uint32_t slot) {
		const civ3::Player p = civ3::player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
		const gaddr<char> name = civ3::direct_at<Name>(c, depth, p);
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, slot, name.as<const char>(), -1, -1);
	};
	add_name.template operator()<civ3::players::leader_title>(1);
	add_name.template operator()<civ3::players::leader_name>(2);
	add_name.template operator()<civ3::players::civ_noun>(3);
}

} // namespace

int32_t civ3::save::load_game_dialog(rc::Cpu& c, gaddr<char> path) {
	constexpr uint32_t depth = chosen_at;
	civ3::storage_t<FileDialog> dialog_storage{};
	const FileDialog dialog = civ3::local_view<FileDialog>(dialog_storage);
	civ3::storage_t<FileWindow> window_storage{};
	const FileWindow window = civ3::local_view<FileWindow>(window_storage);
	civ3::storage_t<char[path_size]> chosen_storage{};
	const gaddr<char> chosen = civ3::local_view<char[path_size]>(chosen_storage).ptr();
	construct(c, depth, window, dialog);
	const Popup popup = Popup(c, direct_at<ui::get_popup_form>(c, depth));
	const auto given = [&] { return path && Bytes(c, path).at<uint8_t>(0).get(); };
	// The saved game's search folder as it was, which the dialog takes. A
	// network game's path given compares with what the original's frame
	// holds there, unset; but the comparison's result is cleared after the
	// load, as is_multiplayer, which chose that path, still holds: nothing the
	// load reads writes multiplayer_state.
	std::string folder_before;
	if (!multiplayer(c, depth) || (host(c, depth) && !given())) {
		create(c, depth, window, load_game_label);
		const std::string ext = extension(c);
		civ3::storage_t<char[path_size]> fallback_storage{};
		const gaddr<char> fallback = civ3::local_view<char[path_size]>(fallback_storage).ptr();
		civ3::storage_t<char[path_size]> filter_storage{};
		const gaddr<char> filter = civ3::local_view<char[path_size]>(filter_storage).ptr();
		put(c, fallback, "saves\\*." + ext);
		put(c, filter, "*." + ext);
		put_at_most(c, chosen, direct_at<prefs::read_string>(c, depth, ::civ3::source_literals::str_latest_save.ptr(), fallback, 0),
		            path_size);
		if (!Bytes(c, chosen).at<uint8_t>(0).get()) put(c, chosen, text(c, fallback));
		direct_at<file_dialog::set_title>(c, depth, dialog, chosen);
		direct_at<file_dialog::set_extension>(c, depth, dialog, ::civ3::image_strings::save_extension(c).get());
		direct_at<file_dialog::add_filter>(c, depth, dialog, filter, label(c, depth, save_files_label));
		put(c, fallback, "." + ext);
		direct_at<ui::file_browser_set_file>(c, depth, window.browser(), chosen);
		direct_at<ui::file_browser_add_extension>(c, depth, window.browser(), fallback);
		gaddr<char> file = nullptr;
		if (windows_file_box(c, depth)) {
			file = direct_at<file_dialog::open>(c, depth, dialog, false, 1u);
		} else {
			file = direct_at<ui::file_window_load>(c, depth, window);
			civ3::direct_at<civ3::engine::form_reset>(c, depth, window.as<civ3::Form>());
		}
		civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
		if (!file) {
			destruct_called(c, depth, window, dialog);
			return cancelled;
		}
		const std::string name = text(c, file);
		put(c, chosen, name);
		// "Latest Save": the path without its extension, unless an autosave's.
		civ3::storage_t<char[path_size]> latest_storage{};
		const gaddr<char> latest = civ3::local_view<char[path_size]>(latest_storage).ptr();
		put(c, latest, name.substr(0, name.find('.')));
		if (text(c, latest).find("auto\\") == std::string::npos)
			direct_at<prefs::write_string>(c, depth, ::civ3::source_literals::str_latest_save.ptr(), latest);
		folder_before = text(c, saved_folder(c).ptr());
		const bool network = multiplayer(c, depth);
		if (network && !multiplayer_running(c)) {
			put(c, multiplayer_load_path(c).ptr().as<char>(), name);
			direct_at<net::send_game_setup>(c, depth, net::the_mp_session(c), 0);
			put(c, path, name);
		}
	}
	// A network game's path is the one given; the host's its choice, which
	// the players are given.
	if (multiplayer(c, depth) && (!host(c, depth) || given())) put(c, chosen, text(c, path));
	if (multiplayer(c, depth) && host(c, depth)) {
		put(c, path, text(c, chosen));
		put(c, multiplayer_load_path(c).ptr().as<char>(), text(c, path));
	}
	civ3::direct_at<civ3::ui::message_log_begin_progress>(c, depth, civ3::the_main_gui(c), load_steps,
		1, civ3::DrawingFont::none(c));
	const int32_t r = direct_at<load_game>(c, depth, chosen);
	// Whether the saved game's files are searched for elsewhere than before,
	// as strcmp's sign.
	const int cmp = civ3::bytes_of(saved_folder(c)).str().compare(folder_before);
	game_start_pending(c) = cmp < 0 ? -1 : cmp > 0 ? 1 : 0;
	civ3::direct_at<civ3::engine::search_path_set_folder>(c, depth, saved_folder(c).ptr());
	if (multiplayer(c, depth)) {
		game_start_pending(c) = 0;
		saved_folder(c).bytes()[0] = 0;
	}
	if (r != loaded) {
		direct_at<scenario_clear_loaded>(c, depth, the_scenario(c));
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, chosen, static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, r);
		put(c, civ3::temp_str(c).ptr(), failure_key(r));
		restore_cursor(c, depth);
		popup_text(c, depth, popup, civ3::temp_str(c).ptr());
		direct_at<ui::popup_show>(c, depth, popup, 0, 0);
	} else {
		// The original first reloads the default rules for a save of a format
		// before 0x0d, keeping its scenario's title and description, unless the
		// game is a scenario's (game_has_setup_kind(2)). No load leaves such a
		// format: load_game refuses the formats before 0x0e (save.h's
		// oldest_major, 0x005921cd) before it sets save_major, which only it
		// (0x005921df), save_game (0x18) and 0x00593f00 (0x18) write.
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), rules_steps,
			nullptr);
		views_steps(c, depth);
		loaded_texts(c, depth);
		if (!multiplayer(c, depth)) {
			popup_text(c, depth, popup, ::source_literals::str_loadgame.ptr());
			restore_cursor(c, depth);
			civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
			direct_at<ui::popup_show>(c, depth, popup, 0, 0);
		} else {
			restore_cursor(c, depth);
			civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
		}
		civ3::direct_at<civ3::game::advisor_close>(c, depth);
	}
	civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
	destruct_load(c, depth, window, dialog);
	return r;
}

// ------------------------------------------------------------ small helpers

void civ3::save::scenario_clear_loaded(rc::Cpu& c, Scenario self) {
	(void)c;
	self.loaded() = 0;
}

int32_t civ3::save::save_read_magic(rc::Cpu& c, gaddr<char> to, gaddr<const char> from) {
	const std::string s = text(c, from);
	put(c, to, s);
	return static_cast<int32_t>(s.size()) + 2;
}

CIV3_ADAPTER(file_window_save, civ3::ui::file_window_save);
CIV3_ADAPTER(file_window_load, civ3::ui::file_window_load);
CIV3_ADAPTER(save_file_dialog, civ3::save::save_file_dialog);
CIV3_ADAPTER(load_game_dialog, civ3::save::load_game_dialog);
CIV3_ADAPTER(scenario_clear_loaded, civ3::save::scenario_clear_loaded);
CIV3_ADAPTER(save_read_magic, civ3::save::save_read_magic);
