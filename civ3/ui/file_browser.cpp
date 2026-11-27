#include "civ3/engine/native/sprites.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/crt/strings.h"
#include "civ3/guest/code.h"
#include "civ3/guest/bytes.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/snippets.h"
// The file browser (civ3/include/civ3/ui/file_browser.h).
//
// It moves between folders as the original does, by the platform's current
// directory (SetCurrentDirectoryA's and GetCurrentDirectoryA's,
// file::set_current_directory and current_directory): it takes the current
// directory as it opens (`opened_in`) and sets it back as it closes, keeps a
// copy of it before each move (`folder`) to go back to where the move fails,
// and lists and looks up the names it is given relative to it. #169 had it
// keep its folder to itself unless something opens a relative name while it
// is open. None is known (the modal loop's timers open no file by their
// direct calls; their calls through pointers are not all followed), but
// moving it as the original does leaves no such case to rule out, and lets
// the shadow check run the originals on what it leaves.
//
// The searches, `_access` and the last errors they leave are those of the
// original's calls, one for one: a search of an existing file that is no
// folder is left open, as the original leaves it.
//
// The locals whose addresses go to callees stay in frames of their own, with
// the calls below them: the popup, the name being checked, the popups'
// script and the lists. The paths given to the platform, which takes guest
// paths, are built below the frames. The compiler inlines the getters, the
// list box's clear and set-up, the surface's lock and unlock and the control
// list's search.

#include "civ3/guest/frame.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_dot_dot, "..");
CIV3_STRING(str_filewin_illegalchar, "FILEWIN_ILLEGALCHAR");
CIV3_STRING(str_filewin_load, "FILEWIN_LOAD");
CIV3_STRING(str_filewin_saveexists, "FILEWIN_SAVEEXISTS");

} // namespace source_literals
} // namespace

#include "civ3/ui/file_browser.h"

#include "civ3/crt/runtime.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/popup.h"
#include "platform/file.h"

#include <cstring>
#include <optional>
#include <string>
#include <string_view>
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif


namespace civ3::ui {

CIV3_GLOBAL(running_browser, file_browser_running, gaddr<FileBrowser>);
CIV3_GLOBAL(lost_focus, focus_lost, gaddr<Window>);

namespace {

namespace file = platform::file;
using rc::Cpu;

uint8_t rd8(const Cpu& c, gaddr<const char> a) { return Bytes(c, a).at<uint8_t>(0).get(); }
std::string text(const Cpu& c, gaddr<const char> a) { return std::string(Bytes(c, a).str()); }

// strcpy's, as the original's string_clear and string_append leave it: the
// bytes and the NUL.
void put(Cpu& c, gaddr<char> to, std::string_view s) {
	Bytes(c, to).copy(s.data(), s.size());
	Bytes(c, to + static_cast<int32_t>(s.size())).at<uint8_t>(0) = 0;
}

// strcat's.
void append(Cpu& c, gaddr<char> to, std::string_view s) {
	put(c, to + static_cast<int32_t>(Bytes(c, to).str().size()), s);
}

// The count of focus_lost's writes as the running browser's modal loop
// began, none where no browser runs.
std::optional<uint64_t> g_run_writes;

// The list box's window's flags where the browser's settings give none.
constexpr uint32_t default_list_flags = 0x80060;

// What a popup's text says, from jackal.txt (in `opened_in`), with its flags.
constexpr uint32_t text_flags = 0x1200000, ask_flags = 0x1200040, illegal_flags = 0x200040;

// The characters a file's name cannot have.
constexpr const char* illegal_characters = "\\\"/[]:;=";

// The search of `name`, from the current directory, whose path is put at
// `at`.
file::Found find(Cpu& c, gaddr<char> at, std::string_view name) {
	put(c, at, name);
	return file::find_first(civ3::Bytes(c, at).str());
}

// The current directory moved to the string at `to` (SetCurrentDirectoryA's).
bool move_to(Cpu& c, gaddr<const char> to) { return file::set_current_directory(civ3::Bytes(c, to).str()); }

// The last '.' of the string at `s` but its first byte (a search back from
// the NUL), or 0.
gaddr<char> last_dot(const Cpu& c, gaddr<char> s) {
	for (gaddr<char> p = s + static_cast<int32_t>(Bytes(c, s).str().size()); p != s; p -= 1)
		if (rd8(c, p) == '.') return p;
	return nullptr;
}

// Opens the browser for `state` and runs it (file_browser_save and _load,
// which differ in what they do with the file they open on).
gaddr<char> run(Cpu& c, FileBrowser self, FileBrowser::State state) {
	uint8_t found_storage[0x104]{};
	uint8_t path_storage[0x104]{};
	// The name of the file found, where the original's find data has it;
	// the file's path given to the platform, and the calls, below the frame.
	constexpr uint32_t depth = 0x3b8;
	const gaddr<char> found = civ3::local_view<uint8_t[0x104]>(found_storage).ptr().as<char>(), path = civ3::local_view<uint8_t[0x104]>(path_storage).ptr().as<char>();
	if (!self.window()) return gaddr<char>(nullptr);
	const ListBox box = self.list();
	const TextField field = self.field();
	self.state() = state;
	put(c, self.opened_in().ptr(), file::current_directory(c));
	put(c, self.folder().ptr(), self.opened_in().get());
	direct_at<file_browser_list>(c, depth, self, self.start_folder().ptr().as<const char>());
	if (rd8(c, self.file().ptr())) {
		const gaddr<char> file = self.file().ptr();
		if (const gaddr<char> dot = last_dot(c, file).as<char>()) {
			bool shown = false;
			for (int32_t k = 0; k < self.extension_count() && !shown; ++k)
				shown = crt::same_ignoring_case(c, dot, self.extension(k));
			if (!shown) put(c, file, "");
		} else {
			append(c, file, text(c, self.extension(0)));
		}
		const file::Found f = find(c, path, text(c, file));
		if (f.error != file::Error::none) {
			if (state == FileBrowser::saving) {
				direct_at<text_field_set_text>(c, depth, field, file.as<int8_t>());
				text_field_caret_to_end(c, field, depth);
			}
		} else {
			put(c, found, f.entry.name);
			const int32_t row = direct_at<list_box_find>(c, depth, box, found);
			if (state == FileBrowser::loading) file::find_close(c, f.search);
			if (row >= 0) {
				direct_at<list_box_select_row>(c, depth, box, row, 1);
				if (state == FileBrowser::saving) box.window().as<::civ3::Window>().refresh_at(c, depth);
			}
			if (state == FileBrowser::saving) file::find_close(c, f.search);
		}
	}
	running_browser(c) = self;
	const std::optional<uint64_t> outer = g_run_writes;
	g_run_writes = focus_lost_writes();
	::civ3::Window(c, self.window()).run_at(c, depth, 1, 0, 0);
	g_run_writes = outer;
	::civ3::Window(c, self.window()).close_at(c, depth);
	if (self.state() != FileBrowser::cancelled) {
		put(c, self.folder().ptr(), file::current_directory(c));
		direct_at<file_browser_set_start_folder>(c, depth, self, self.folder().ptr().as<const char>());
	}
	move_to(c, self.opened_in().ptr());
	if (self.state() == FileBrowser::cancelled) return gaddr<char>(nullptr);
	return self.path().ptr().as<char>();
}

} // namespace

gaddr<char> file_browser_save(Cpu& c, FileBrowser self) { return run(c, self, FileBrowser::saving); }

gaddr<char> file_browser_load(Cpu& c, FileBrowser self) { return run(c, self, FileBrowser::loading); }

int32_t file_browser_list(Cpu& c, FileBrowser self, gaddr<const char> to) {
	uint8_t found_storage[0x104]{};
	uint8_t pattern_storage[0x104]{};
	// The lists of the folders and of the files, the name of each entry
	// found, which the lists copy, and the search's pattern, where the
	// original's frame has them (it searches ".\*"); the calls go below.
	constexpr uint32_t depth = 0x330;
	civ3::storage_t<NameList> folders_storage{};
	civ3::storage_t<NameList> files_storage{};
	const NameList files = civ3::local_view<NameList>(files_storage), folders = civ3::local_view<NameList>(folders_storage);
	const gaddr<char> found = civ3::local_view<uint8_t[0x104]>(found_storage).ptr().as<char>(), pattern = civ3::local_view<uint8_t[0x104]>(pattern_storage).ptr().as<char>();
	direct_at<name_list_construct>(c, depth, files, 1);
	direct_at<name_list_construct>(c, depth, folders, 1);
	const auto done = [&](int32_t result) {
		direct_at<name_list_destruct_base>(c, depth, folders);
		direct_at<name_list_destruct_base>(c, depth, files);
		return result;
	};
	if (!to) return done(0);
	// The folder that `to` names, moved to; else the one the browser shows
	// is listed again, where it can be moved back to.
	int32_t result = 1;
	put(c, self.folder().ptr(), file::current_directory(c));
	if (!move_to(c, to)) {
		result = 0;
		if (!move_to(c, self.folder().ptr())) return done(0);
	}
	const file::Found f = find(c, pattern, ".\\*");

	const ListBox box = self.list();
	const ListBoxBase base = box.base();
	civ3::direct_at<civ3::ui::name_list_clear>(c, depth, base.rows());
	base.selected() = 0;
	box.top() = 0;
	box.lines() = 0;
	bool above = false;
	if (f.error == file::Error::none) {
		file::Entry e = f.entry;
		do {
			put(c, found, e.name);
			if (e.directory) {
				if (e.name == "..") above = true;
				else if (e.name != ".") name_list_add_named(c, folders, found, 0, 0, 0, depth);
			} else if (!file_browser_hides(c, self, found)) {
				name_list_add_named(c, files, found, 1, 0, 0, depth);
			}
		} while (file::find_next(c, f.search, e) == file::Error::none);
		file::find_close(c, f.search);
	} else {
		file::find_close(c, ~0u);
	}

	const Surface surface = box.window().surface();
	surface_set_markup(c, surface, 0);
	// Each list's rows, sorted without case, their ids the lists' (0 for a
	// folder, 1 for a file, 2 for the folder above).
	const auto add_rows = [&](NameList list) {
		direct_at<name_list_sort>(c, depth, list, 1);
		direct_at<name_list_seek>(c, depth, list, -1);
		for (int32_t k = 0; k < list.count(); ++k) {
			direct_at<name_list_next>(c, depth, list);
			const int32_t id = name_list_cursor_id(c, list);
			const gaddr<char> name = name_list_cursor_name(c, list);
			direct_at<list_box_add>(c, depth, box, name.as<const char>(), id, 0);
		}
	};
	if (!(self.flags() & FileBrowser::files_only)) {
		if (above) {
			direct_at<list_box_add>(c, depth, box, ::source_literals::str_dot_dot.ptr().as<const char>(), 2, 0);
			direct_at<text_field_set_text>(c, depth, self.field(), ::source_literals::str_dot_dot.ptr().as<int8_t>());
		}
		add_rows(folders);
	}
	add_rows(files);

	// The box set up in the window the first time, while its surface has no
	// pixels, and drawn anew after.
	int32_t error;
	const JglSurface jgl = *surface.jgl_surface();
	if (!jgl || !jgl.lock_at(c, depth)) {
		const uint32_t settings = the_file_browser_settings(c).flags().get();
		error = list_box_set_up(c, box, *self.window(), settings ? settings : default_list_flags, depth);
	} else {
		jgl.unlock_at(c, depth, 1);
		error = direct_at<list_box_refresh>(c, depth, box);
	}
	if (error) return done(1);
	box.window().as<::civ3::Window>().open_at(c, depth, 0);
	return done(result);
}

void file_browser_accept(Cpu& c, FileBrowser self) {
	uint8_t checked_storage[0x104]{};
	uint8_t script_storage[0x104]{};
	uint8_t path_storage[0x104]{};
	// The popup, the name checked and the popups' script, where the
	// original's frame has them; the paths given to the platform, and the
	// calls, below the frame.
	constexpr uint32_t depth = 0x2720;
	civ3::storage_t<Popup> popup_storage{};
	const Popup popup = civ3::local_view<Popup>(popup_storage);
	const gaddr<char> checked = civ3::local_view<uint8_t[0x104]>(checked_storage).ptr().as<char>(), script = civ3::local_view<uint8_t[0x104]>(script_storage).ptr().as<char>(), path = civ3::local_view<uint8_t[0x104]>(path_storage).ptr().as<char>();
	direct_at<popup_construct>(c, depth, popup);
	const auto say = [&](gaddr<const char> key, uint32_t flags) {
		put(c, script, std::string(self.opened_in().get()) + "\\jackal");
		direct_at<popup_set_text_key>(c, depth, popup, script, key, -1, nullptr, flags);
		return direct_at<popup_show>(c, depth, popup, 0, 0);
	};
	const Window window(c, self.window());
	const ListBox box = self.list();
	const ListBoxBase base = box.base();
	const TextField field = self.field();
	const bool typed = civ3::same_place(control_list_current(c, window.controls()), field);

	// The name: the text field's (trimmed), or the chosen row's, and what
	// the row is (its id: 0 for a folder, 1 for a file, 2 for the folder
	// above). A name typed is a folder until it is known to be a file.
	int32_t kind;
	gaddr<char> name;
	if (typed || self.state() != FileBrowser::saving || direct_at<list_box_selected_id>(c, depth, base) == 1) {
		kind = 0;
		name = text_field_text(c, field).as<char>();
		text_field_caret_to_end(c, field, depth);
		civ3::direct_at<civ3::engine::string_trim>(c, depth, name);
	} else {
		const int32_t row = list_box_selected(c, base);
		kind = direct_at<list_box_selected_id>(c, depth, base);
		direct_at<name_list_seek>(c, depth, base.rows(), row);
		name = name_list_cursor_name(c, base.rows());
	}
	if (!rd8(c, name)) {
		say(::source_literals::str_filewin_illegalchar.ptr(), text_flags);
		destruct_popup<GamePopupInlines{.choices = Inline::once}>(c, depth, popup.as<GamePopup>());
		return;
	}
	if (text(c, name) == "..") kind = 2;

	// A name with an extension is a folder where it names one, else a file;
	// one without is a file with the first extension it is found with.
	if (kind != 2) {
		put(c, checked, text(c, name));
		const gaddr<char> dot = last_dot(c, checked);
		bool folder = false;
		put(c, path, text(c, checked));
		if (direct_at<crt::_access>(c, depth, path, 0) == 0) {
			const file::Found f = find(c, path, text(c, checked));
			if (f.error == file::Error::none && f.entry.directory) {
				folder = true;
				kind = 0;
				file::find_close(c, f.search);
			}
		}
		if (!folder) {
			kind = 0;
			for (int32_t k = 0; k < self.extension_count(); ++k) {
				if (!dot) {
					if (const gaddr<char> d = last_dot(c, checked)) Bytes(c, d).at<uint8_t>(0) = 0;
					append(c, checked, text(c, self.extension(k)));
				}
				const file::Found f = find(c, path, text(c, checked));
				if (f.error == file::Error::none) {
					kind = 1;
					file::find_close(c, f.search);
					break;
				}
				file::find_close(c, ~0u);
			}
		}
	}

	// A file: its path and name, then the browser closed with it, or a
	// popup that says why not.
	const auto choose = [&] {
		const gaddr<char> to = self.path().ptr(), alone = self.name().ptr();
		put(c, to, "");
		put(c, alone, "");
		const std::string checked_name = text(c, checked);
		if (checked_name.find('\\') != std::string::npos) {
			if (Bytes(c, checked).at<uint8_t>(1).get() != ':') {
				put(c, to, file::current_directory(c));
				if (rd8(c, checked) != '\\') append(c, to, "\\");
			}
			append(c, to, checked_name);
			const std::string full = text(c, to);
			put(c, alone, full.substr(full.rfind('\\') + 1));
		} else {
			put(c, to, file::current_directory(c));
			if (rd8(c, checked) != '\\' && self.path().bytes()[static_cast<uint32_t>(civ3::bytes_of(self.path()).str().size()) - 1] != '\\')
				append(c, to, "\\");
			append(c, to, checked_name);
			put(c, alone, checked_name);
		}
		const file::Found f = find(c, path, checked_name);
		const bool exists = f.error == file::Error::none;
		if (exists) file::find_close(c, f.search);
		const auto param = [&] { civ3::direct_at<civ3::engine::text_param_string>(c, depth, 0, checked, ~0u, ~0u); };
		if (self.state() == FileBrowser::loading) {
			if (exists) {
				window.end_modal_at(c, depth);
			} else {
				param();
				say(::source_literals::str_filewin_load.ptr(), text_flags);
			}
		} else if (self.state() == FileBrowser::saving) {
			const std::string alone_name = text(c, alone);
			if (exists) {
				param();
				if (!say(::source_literals::str_filewin_saveexists.ptr(), ask_flags)) window.end_modal_at(c, depth);
			} else if (std::strcspn(alone_name.c_str(), illegal_characters) == alone_name.size()) {
				window.end_modal_at(c, depth);
			} else {
				say(::source_literals::str_filewin_illegalchar.ptr(), illegal_flags);
			}
		}
	};
	switch (kind) {
	case 0:
		// A folder, unless the browser shows none or the name is no folder
		// to move to.
		if (self.flags() & FileBrowser::files_only) break;
		if (direct_at<file_browser_list>(c, depth, self, name)) break;
		choose();
		break;
	case 1:
		choose();
		break;
	case 2:
		if (self.flags() & FileBrowser::files_only) break;
		put(c, checked, "..");
		direct_at<file_browser_list>(c, depth, self, checked);
		break;
	default:
		break;
	}
	window.focus_at(c, depth, typed ? field.form().window() : box.window().window());
	// The popup's destructor as the original inlines it at each end: here
	// the choices' list, its members and the name lists whole, the buttons
	// a level (0x0062a817); above, the choices' list a level alone
	// (0x0062a153).
	destruct_popup<GamePopupInlines{Inline::whole, Inline::all, Inline::all, Inline::once, Inline::once}>(
	    c, depth, popup.as<GamePopup>());
}

void file_browser_clicked(Cpu& c, FileBrowser self, int32_t id) {
	switch (id) {
	case FileBrowser::cancel:
		self.state() = FileBrowser::cancelled;
		::civ3::Window(c, self.window()).end_modal(c);
		break;
	case FileBrowser::ok:
		// The focus taken back by the text field, where it lost it while the
		// browser runs: a control lost before is gone or another window's,
		// whatever its address (docs/re/departures.md, "The file browser's
		// lost focus").
		if ((!g_run_writes || focus_lost_writes() != *g_run_writes) &&
		    civ3::same_place(lost_focus(c).get(), self.field()))
			control_list_has(c, Window(c, self.window()).controls(), self.field());
		direct<file_browser_accept>(c, self);
		break;
	case FileBrowser::up:
		move_to(c, ::source_literals::str_dot_dot.ptr());
		direct<file_browser_list>(c, self, ::civ3::source_literals::str_dot.ptr().as<const char>());
		break;
	default:
		break;
	}
}

} // namespace civ3::ui

CIV3_ADAPTER(file_browser_save, civ3::ui::file_browser_save);
CIV3_ADAPTER(file_browser_load, civ3::ui::file_browser_load);
CIV3_ADAPTER(file_browser_list, civ3::ui::file_browser_list);
CIV3_ADAPTER(file_browser_accept, civ3::ui::file_browser_accept);
CIV3_ADAPTER(file_browser_clicked, civ3::ui::file_browser_clicked);
