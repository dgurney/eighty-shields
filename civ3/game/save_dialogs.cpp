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

std::string text(const rc::Cpu& c, uint32_t a) { return std::string(civ3::Bytes(c, a).str()); }

void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	const civ3::Bytes bytes(c, to);
	bytes.copy(s.data(), s.size());
	bytes.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

// lstrcpynA's: at most n - 1 bytes, and a NUL after them.
void put_at_most(rc::Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	const std::string s = text(c, from);
	put(c, to, std::string_view(s).substr(0, n - 1));
}

constexpr uint32_t none = 0xffffffff;
constexpr uint32_t path_size = 0x100;

// The save files' extension, "SAV".
std::string extension(const rc::Cpu& c) { return text(c, ::civ3::image_strings::save_extension(c).get()); }

// A label (labels.h), checked in the text buffer as every reader of one
// checks it.
uint32_t label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	const gaddr<const char> at = civ3::Bytes(civ3::text_labels(c)).at<gaddr<const char>>(offset).get();
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::StringPool(c, civ3::the_text_buffer(c).addr), at).addr;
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
	const int32_t windows = civ3::direct_at<prefs::read_int>(c, depth, ::source_literals::str_windows_file_box.ptr().addr, 0, 0);
	civ3::direct_at<prefs::write_int>(c, depth, ::source_literals::str_windows_file_box.ptr().addr, static_cast<uint32_t>(windows), 0);
	return windows != 0;
}

// The cursor back to the game's, which a long task's leaves busy.
void restore_cursor(rc::Cpu& c, uint32_t depth) {
	const civ3::MainScreen screen = civ3::the_main_screen(c);
	const civ3::Form cursor(c, screen.cursor_object().addr);
	if (screen.cursor_busy_flag() || civ3::direct_at<civ3::engine::window_shown>(c, depth, cursor.window())) {
		civ3::platform_at<platform::input::set_cursor>(c, depth, screen.cursor_handle().get());
		screen.cursor_busy_flag() = 0;
	}
	civ3::direct_at<civ3::engine::form_reset>(c, depth, cursor);
}

// The game's popup's text set to the script's `key` (Popup::text_slot), not
// to be shown in a network game's AI turn there.
void popup_text(rc::Cpu& c, uint32_t depth, civ3::Popup popup, uint32_t key) {
	const uint32_t flags = multiplayer(c, depth) ? civ3::Popup::not_now : 0u;
	popup.set_script_text_at(c, depth, civ3::script_path(c).addr, key, static_cast<int32_t>(none), 0, flags, 0);
}

// ------------------------------------------------------------ the file window's destructor

// Its first steps, which every inlining has: its vtables, and its form reset
// (0x004a0640, a jmp to form_reset).
void destruct_window_start(rc::Cpu& c, uint32_t depth, FileWindow window) {
	window.form().window().vtable() = CIV3_VTABLE(file_window_vtable).addr;
	window.form().surface().vtable() = CIV3_VTABLE(file_window_surface_vtable).addr;
	civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::Form(c, window.addr));
}

// A scroll bar, inlined whole: its vtables and reset, its buttons, then its
// form's part.
void destruct_scroll_bar(rc::Cpu& c, uint32_t depth, civ3::ScrollBar bar) {
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable).addr;
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable).addr;
	civ3::direct_at<civ3::ui::scroll_bar_reset>(c, depth, civ3::ScrollBar(c, bar.addr));
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, bar.last());
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, bar.first());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, civ3::Form(c, bar.addr));
}

// The browser's list box's parts (its virtual bases, list_box.h): its form,
// whose destructor list_box_destruct is and which ends with the form's
// part, and the list's part.
constexpr uint32_t list_form_at = 0x64;

// The browser inlined as far as its text field: its vtable and close, its
// list box's parts.
void destruct_browser_start(rc::Cpu& c, uint32_t depth, civ3::FileBrowser browser) {
	browser.vtable() = CIV3_VTABLE(file_browser_vtable);
	civ3::direct_at<civ3::ui::file_browser_close>(c, depth, browser);
	const uint32_t list = browser.list().addr;
	civ3::direct_at<civ3::ui::list_box_destruct>(c, depth, civ3::Form(c, list + list_form_at));
	civ3::direct_at<civ3::ui::list_part_destruct>(c, depth, civ3::ListBoxBase(c, list + civ3::ListBox::base_at));
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, civ3::Form(c, list + list_form_at));
}

// The browser's sprite, the last of its parts.
void destruct_browser_sprite(rc::Cpu& c, uint32_t depth, civ3::FileBrowser browser) {
	const civ3::Sprite sprite(c, browser.addr + civ3::FileBrowser::sprite_at);
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, civ3::Sprite(c, sprite.addr));
}

// The window and the dialog as the load's cancel leaves them: the scroll bar's
// and the browser's destructors called.
void destruct_called(rc::Cpu& c, uint32_t depth, FileWindow window, FileDialog dialog) {
	destruct_window_start(c, depth, window);
	civ3::direct_at<civ3::ui::scroll_bar_destruct>(c, depth, civ3::ScrollBar(c, window.scroll_bar().addr));
	civ3::direct_at<civ3::ui::file_browser_destruct>(c, depth, civ3::FileBrowser(c, window.browser().addr));
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, civ3::Form(c, window.addr));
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
		civ3::TextField(c, browser.addr + civ3::FileBrowser::field_at));
	civ3::ui::destruct_popup_button<Inline::none>(c, depth, civ3::Button(c, browser.addr + civ3::FileBrowser::cancel_at));
	civ3::ui::destruct_popup_button<Inline::none>(c, depth, civ3::Button(c, browser.addr + civ3::FileBrowser::ok_at));
	destruct_browser_sprite(c, depth, browser);
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, civ3::Form(c, window.addr));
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
	const civ3::Form form(c, field.addr);
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable).addr;
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable).addr;
	civ3::direct_at<civ3::ui::text_field_destroy>(c, depth, civ3::TextField(c, field.addr));
	civ3::direct_at<civ3::engine::timer_destruct>(c, depth, civ3::EngineTimer(c, field.blink_timer().addr));
	destruct_scroll_bar(c, depth, civ3::ScrollBar(c, field.addr + field_scroll_bar_at));
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, civ3::Form(c, field.addr));
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, civ3::Button(c, browser.addr + civ3::FileBrowser::cancel_at));
	civ3::ui::destruct_popup_button<Inline::once>(c, depth, civ3::Button(c, browser.addr + civ3::FileBrowser::ok_at));
	destruct_browser_sprite(c, depth, browser);
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, civ3::Form(c, window.addr));
	civ3::direct_at<civ3::file_dialog::destruct>(c, depth, dialog);
}

// The dialog and the window as both make them.
void construct(rc::Cpu& c, uint32_t depth, FileWindow window, FileDialog dialog) {
	civ3::direct_at<civ3::file_dialog::construct>(c, depth, dialog);
	civ3::direct_at<civ3::ui::file_window_construct>(c, depth, civ3::FileWindow(c, window.addr));
}

// The window made over the main screen, with its caption.
void create(rc::Cpu& c, uint32_t depth, FileWindow window, uint32_t caption) {
	civ3::direct_at<civ3::ui::file_window_create>(c, depth, civ3::FileWindow(c, window.addr));
	put_at_most(c, window.title().addr, label(c, depth, caption), path_size);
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
constexpr uint32_t save_scratch_at = 0x551c, save_dialog_at = 0x541c, window_at = 0x4efc;

// Labels: the windows' captions, the default name's "of the" and the filter's
// "Save Files".
constexpr uint32_t save_game_label = 0x2fc, of_the_label = 0x398, save_files_label = 0x3e0, load_game_label = 0x474;

// Whether the game's file window can show: over the main screen, in a game.
bool window_can_show(rc::Cpu& c, uint32_t depth) {
	return civ3::direct_at<civ3::engine::window_shown>(c, depth, civ3::Window(c, civ3::the_main_screen(c).addr)) &&
	       game_absent(c) == 0;
}

// The screen player's name of a kind (its leader's, its civilization's noun),
// appended to the temporary string.
template <auto Name> void add_player_text(rc::Cpu& c, uint32_t depth) {
	const civ3::Player p = civ3::player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
	const gaddr<char> name = civ3::direct_at<Name>(c, depth, p);
	put(c, civ3::temp_str(c).addr, text(c, civ3::temp_str(c).addr) + text(c, name.addr));
}

} // namespace

int32_t civ3::save::save_file_dialog(rc::Cpu& c, gaddr<char> out, uint32_t) {
	constexpr uint32_t depth = save_scratch_at;
	const FileDialog dialog = civ3::Frame(c).local<FileDialog>(save_dialog_at);
	const FileWindow window = civ3::Frame(c).local<FileWindow>(window_at);
	construct(c, depth, window, dialog);
	if (window_can_show(c, depth)) create(c, depth, window, save_game_label);
	// The name it starts with: saves\<leader> of the <civilization>, <date>.SAV.
	put(c, civ3::temp_str(c).addr, "saves\\");
	add_player_text<players::leader_name>(c, depth);
	put(c, civ3::temp_str(c).addr, text(c, civ3::temp_str(c).addr) + " ");
	const uint32_t of_the = label(c, depth, of_the_label);
	put(c, civ3::temp_str(c).addr, text(c, civ3::temp_str(c).addr) + text(c, of_the) + " ");
	add_player_text<players::civ_noun>(c, depth);
	put(c, civ3::temp_str(c).addr, text(c, civ3::temp_str(c).addr) + ", ");
	civ3::direct_at<civ3::game::date_append_text>(c, depth);
	put(c, civ3::temp_str(c).addr, text(c, civ3::temp_str(c).addr) + "." + extension(c));
	direct_at<file_dialog::set_title>(c, depth, dialog, civ3::temp_str(c).addr);
	direct_at<ui::file_browser_set_file>(c, depth, window.browser(), civ3::temp_str(c).addr);
	direct_at<file_dialog::set_extension>(c, depth, dialog, ::civ3::image_strings::save_extension(c).get());
	const uint32_t scratch = Frame(c).local<char[path_size]>(save_scratch_at).addr;
	put(c, scratch, "*." + extension(c));
	direct_at<file_dialog::add_filter>(c, depth, dialog, scratch, label(c, depth, save_files_label));
	put(c, scratch, "." + extension(c));
	direct_at<ui::file_browser_add_extension>(c, depth, window.browser(), scratch);
	const bool windows = windows_file_box(c, depth);
	const gaddr<char> chosen = window_can_show(c, depth) && !windows
	                               ? direct_at<ui::file_window_save>(c, depth, window)
	                               : direct_at<file_dialog::save>(c, depth, dialog, false, 1u);
	civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
	if (chosen.addr) put(c, out.addr, text(c, chosen.addr));
	destruct_save(c, depth, window, dialog);
	return chosen.addr ? 0 : 1;
}

// ------------------------------------------------------------ the load

namespace {

// load_game_dialog's locals, where the original's frame has them: the path
// chosen, the default it is asked with (then the extension), its copy without
// the extension, the filter, the Windows file box and the file window.
constexpr uint32_t chosen_at = 0x5bdc, default_at = 0x5adc, latest_at = 0x599c, filter_at = 0x589c,
                   load_dialog_at = 0x569c;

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
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, 0);
		civ3::direct_at<civ3::ui::map_view_update>(c, depth, civ3::net::screens::map_view(c));
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, 0);
		civ3::direct_at<civ3::ui::map_view_lay_out>(c, depth, advisor_map_view(c), 0x12c,
			0x91, 1);
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, 0);
		civ3::direct_at<civ3::ui::map_view_update>(c, depth, advisor_map_view(c));
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), 1, 0);
	} else {
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), view_steps,
			0);
	}
}

// The LOADGAME popup's parameters: "Date <date>" (4), the game's difficulty
// (0) and the screen player's leader's title (1), name (2) and civilization
// (3).
void loaded_texts(rc::Cpu& c, uint32_t depth) {
	const uint32_t date = label(c, depth, date_label);
	put(c, civ3::temp_str(c).addr, text(c, date) + " ");
	civ3::direct_at<civ3::game::date_append_text>(c, depth);
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 4, civ3::temp_str(c).addr,
		static_cast<int32_t>(none), static_cast<int32_t>(none));
	const int32_t difficulty = civ3::the_game(c).difficulty();
	const uint32_t name = civ3::the_scenario(c).difficulties()[difficulty].name().addr;
	civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, name, static_cast<int32_t>(none),
		static_cast<int32_t>(none));
	const auto add_name = [&]<auto Name>(uint32_t slot) {
		const civ3::Player p = civ3::player(c, static_cast<uint32_t>(civ3::the_main_screen(c).screen_player().get()));
		const gaddr<char> name = civ3::direct_at<Name>(c, depth, p);
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, slot, gaddr<const char>(name.addr), -1, -1);
	};
	add_name.template operator()<civ3::players::leader_title>(1);
	add_name.template operator()<civ3::players::leader_name>(2);
	add_name.template operator()<civ3::players::civ_noun>(3);
}

} // namespace

int32_t civ3::save::load_game_dialog(rc::Cpu& c, gaddr<char> path) {
	constexpr uint32_t depth = chosen_at;
	const FileDialog dialog = civ3::Frame(c).local<FileDialog>(load_dialog_at);
	const FileWindow window = civ3::Frame(c).local<FileWindow>(window_at);
	const uint32_t chosen = Frame(c).local<char[path_size]>(chosen_at).addr;
	construct(c, depth, window, dialog);
	const Popup popup(c, direct_at<ui::get_popup_form>(c, depth).addr);
	const auto given = [&] { return path.addr && Bytes(c, path).at<uint8_t>(0).get(); };
	// The saved game's search folder as it was, which the dialog takes. A
	// network game's path given compares with what the original's frame
	// holds there, unset; but the comparison's result is cleared after the
	// load, as is_multiplayer, which chose that path, still holds: nothing the
	// load reads writes multiplayer_state.
	std::string folder_before;
	if (!multiplayer(c, depth) || (host(c, depth) && !given())) {
		create(c, depth, window, load_game_label);
		const std::string ext = extension(c);
		const uint32_t fallback = Frame(c).local<char[path_size]>(default_at).addr;
		const uint32_t filter = Frame(c).local<char[path_size]>(filter_at).addr;
		put(c, fallback, "saves\\*." + ext);
		put(c, filter, "*." + ext);
		put_at_most(c, chosen, direct_at<prefs::read_string>(c, depth, ::civ3::source_literals::str_latest_save.ptr().addr, fallback, 0).addr,
		            path_size);
		if (!Bytes(c, chosen).at<uint8_t>(0).get()) put(c, chosen, text(c, fallback));
		direct_at<file_dialog::set_title>(c, depth, dialog, chosen);
		direct_at<file_dialog::set_extension>(c, depth, dialog, ::civ3::image_strings::save_extension(c).get());
		direct_at<file_dialog::add_filter>(c, depth, dialog, filter, label(c, depth, save_files_label));
		put(c, fallback, "." + ext);
		direct_at<ui::file_browser_set_file>(c, depth, window.browser(), chosen);
		direct_at<ui::file_browser_add_extension>(c, depth, window.browser(), fallback);
		gaddr<char> file{0u};
		if (windows_file_box(c, depth)) {
			file = direct_at<file_dialog::open>(c, depth, dialog, false, 1u);
		} else {
			file = direct_at<ui::file_window_load>(c, depth, window);
			civ3::direct_at<civ3::engine::form_reset>(c, depth, civ3::Form(c, window.addr));
		}
		civ3::direct_at<civ3::engine::flush_paint_messages>(c, depth);
		if (!file.addr) {
			destruct_called(c, depth, window, dialog);
			return cancelled;
		}
		const std::string name = text(c, file.addr);
		put(c, chosen, name);
		// "Latest Save": the path without its extension, unless an autosave's.
		const uint32_t latest = Frame(c).local<char[path_size]>(latest_at).addr;
		put(c, latest, name.substr(0, name.find('.')));
		if (text(c, latest).find("auto\\") == std::string::npos)
			direct_at<prefs::write_string>(c, depth, ::civ3::source_literals::str_latest_save.ptr().addr, latest);
		folder_before = text(c, saved_folder(c).addr);
		const bool network = multiplayer(c, depth);
		if (network && !multiplayer_running(c)) {
			put(c, multiplayer_load_path(c).addr, name);
			direct_at<net::send_game_setup>(c, depth, net::the_mp_session(c), 0);
			put(c, path.addr, name);
		}
	}
	// A network game's path is the one given; the host's its choice, which
	// the players are given.
	if (multiplayer(c, depth) && (!host(c, depth) || given())) put(c, chosen, text(c, path.addr));
	if (multiplayer(c, depth) && host(c, depth)) {
		put(c, path.addr, text(c, chosen));
		put(c, multiplayer_load_path(c).addr, text(c, path.addr));
	}
	civ3::direct_at<civ3::ui::message_log_begin_progress>(c, depth, civ3::the_main_gui(c), load_steps,
		1, 0);
	const int32_t r = direct_at<load_game>(c, depth, chosen);
	// Whether the saved game's files are searched for elsewhere than before,
	// as strcmp's sign.
	const int cmp = Bytes(c, saved_folder(c).addr).str().compare(folder_before);
	game_start_pending(c) = cmp < 0 ? -1 : cmp > 0 ? 1 : 0;
	civ3::direct_at<civ3::engine::search_path_set_folder>(c, depth, saved_folder(c).addr);
	if (multiplayer(c, depth)) {
		game_start_pending(c) = 0;
		saved_folder(c).bytes()[0] = 0;
	}
	if (r != loaded) {
		direct_at<scenario_clear_loaded>(c, depth, the_scenario(c));
		civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, chosen, static_cast<int32_t>(none),
			static_cast<int32_t>(none));
		civ3::direct_at<civ3::engine::text_param_int>(c, depth, 0, r);
		put(c, civ3::temp_str(c).addr, failure_key(r));
		restore_cursor(c, depth);
		popup_text(c, depth, popup, civ3::temp_str(c).addr);
		direct_at<ui::popup_show>(c, depth, popup, 0, 0);
	} else {
		// The original first reloads the default rules for a save of a format
		// before 0x0d, keeping its scenario's title and description, unless the
		// game is a scenario's (game_has_setup_kind(2)). No load leaves such a
		// format: load_game refuses the formats before 0x0e (save.h's
		// oldest_major, 0x005921cd) before it sets save_major, which only it
		// (0x005921df), save_game (0x18) and 0x00593f00 (0x18) write.
		civ3::direct_at<civ3::ui::message_log_progress>(c, depth, civ3::the_main_gui(c), rules_steps,
			0);
		views_steps(c, depth);
		loaded_texts(c, depth);
		if (!multiplayer(c, depth)) {
			popup_text(c, depth, popup, ::source_literals::str_loadgame.ptr().addr);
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
	const std::string s = text(c, from.addr);
	put(c, to.addr, s);
	return static_cast<int32_t>(s.size()) + 2;
}

CIV3_ADAPTER(file_window_save, civ3::ui::file_window_save);
CIV3_ADAPTER(file_window_load, civ3::ui::file_window_load);
CIV3_ADAPTER(save_file_dialog, civ3::save::save_file_dialog);
CIV3_ADAPTER(load_game_dialog, civ3::save::load_game_dialog);
CIV3_ADAPTER(scenario_clear_loaded, civ3::save::scenario_clear_loaded);
CIV3_ADAPTER(save_read_magic, civ3::save::save_read_magic);
