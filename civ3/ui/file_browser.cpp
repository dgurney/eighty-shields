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
uint8_t rd8(gaddr<const char> a) { return Bytes(a).at<uint8_t>(0).get(); }
std::string text(gaddr<const char> a) { return std::string(Bytes(a).str()); }

// strcpy's, as the original's string_clear and string_append leave it: the
// bytes and the NUL.
void put(gaddr<char> to, std::string_view s) {
	Bytes(to).copy(s.data(), s.size());
	Bytes(to + static_cast<int32_t>(s.size())).at<uint8_t>(0) = 0;
}

// strcat's.
void append(gaddr<char> to, std::string_view s) {
	put(to + static_cast<int32_t>(Bytes(to).str().size()), s);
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
file::Found find(gaddr<char> at, std::string_view name) {
	put(at, name);
	return file::find_first(civ3::Bytes(at).str());
}

// The current directory moved to the string at `to` (SetCurrentDirectoryA's).
bool move_to(gaddr<const char> to) { return file::set_current_directory(civ3::Bytes(to).str()); }

// The last '.' of the string at `s` but its first byte (a search back from
// the NUL), or 0.
gaddr<char> last_dot(gaddr<char> s) {
	for (gaddr<char> p = s + static_cast<int32_t>(Bytes(s).str().size()); p != s; p -= 1)
		if (rd8(p) == '.') return p;
	return nullptr;
}

// Opens the browser for `state` and runs it (file_browser_save and _load,
// which differ in what they do with the file they open on).
gaddr<char> run(FileBrowser self, FileBrowser::State state) {
	uint8_t found_storage[0x104]{};
	uint8_t path_storage[0x104]{};
	// The name of the file found, where the original's find data has it;
	// the file's path given to the platform, and the calls, below the frame.
	const gaddr<char> found = civ3::local_view<uint8_t[0x104]>(found_storage).ptr().as<char>(), path = civ3::local_view<uint8_t[0x104]>(path_storage).ptr().as<char>();
	if (!self.window()) return gaddr<char>(nullptr);
	const ListBox box = self.list();
	const TextField field = self.field();
	self.state() = state;
	put(self.opened_in().ptr(), file::current_directory());
	put(self.folder().ptr(), self.opened_in().get());
	file_browser_list(self, self.start_folder().ptr().as<const char>());
	if (rd8(self.file().ptr())) {
		const gaddr<char> file = self.file().ptr();
		if (const gaddr<char> dot = last_dot(file).as<char>()) {
			bool shown = false;
			for (int32_t k = 0; k < self.extension_count() && !shown; ++k)
				shown = crt::same_ignoring_case(dot, self.extension(k));
			if (!shown) put(file, "");
		} else {
			append(file, text(self.extension(0)));
		}
		const file::Found f = find(path, text(file));
		if (f.error != file::Error::none) {
			if (state == FileBrowser::saving) {
				text_field_set_text(field, file.as<int8_t>());
				text_field_caret_to_end(field);
			}
		} else {
			put(found, f.entry.name);
			const int32_t row = list_box_find(box, found);
			if (state == FileBrowser::loading) file::find_close(f.search);
			if (row >= 0) {
				list_box_select_row(box, row, 1);
				if (state == FileBrowser::saving) box.window().as<::civ3::Window>().refresh();
			}
			if (state == FileBrowser::saving) file::find_close(f.search);
		}
	}
	running_browser() = self;
	const std::optional<uint64_t> outer = g_run_writes;
	g_run_writes = focus_lost_writes();
	::civ3::Window(self.window()).run(1, 0, 0);
	g_run_writes = outer;
	::civ3::Window(self.window()).close();
	if (self.state() != FileBrowser::cancelled) {
		put(self.folder().ptr(), file::current_directory());
		file_browser_set_start_folder(self, self.folder().ptr().as<const char>());
	}
	move_to(self.opened_in().ptr());
	if (self.state() == FileBrowser::cancelled) return gaddr<char>(nullptr);
	return self.path().ptr().as<char>();
}

} // namespace

gaddr<char> file_browser_save(FileBrowser self) { return run(self, FileBrowser::saving); }

gaddr<char> file_browser_load(FileBrowser self) { return run(self, FileBrowser::loading); }

int32_t file_browser_list(FileBrowser self, gaddr<const char> to) {
	uint8_t found_storage[0x104]{};
	uint8_t pattern_storage[0x104]{};
	// The lists of the folders and of the files, the name of each entry
	// found, which the lists copy, and the search's pattern, where the
	// original's frame has them (it searches ".\*"); the calls go below.
	civ3::storage_t<NameList> folders_storage{};
	civ3::storage_t<NameList> files_storage{};
	const NameList files = civ3::local_view<NameList>(files_storage), folders = civ3::local_view<NameList>(folders_storage);
	const gaddr<char> found = civ3::local_view<uint8_t[0x104]>(found_storage).ptr().as<char>(), pattern = civ3::local_view<uint8_t[0x104]>(pattern_storage).ptr().as<char>();
	name_list_construct(files, 1);
	name_list_construct(folders, 1);
	const auto done = [&](int32_t result) {
		name_list_destruct_base(folders);
		name_list_destruct_base(files);
		return result;
	};
	if (!to) return done(0);
	// The folder that `to` names, moved to; else the one the browser shows
	// is listed again, where it can be moved back to.
	int32_t result = 1;
	put(self.folder().ptr(), file::current_directory());
	if (!move_to(to)) {
		result = 0;
		if (!move_to(self.folder().ptr())) return done(0);
	}
	const file::Found f = find(pattern, ".\\*");

	const ListBox box = self.list();
	const ListBoxBase base = box.base();
	civ3::ui::name_list_clear(base.rows());
	base.selected() = 0;
	box.top() = 0;
	box.lines() = 0;
	bool above = false;
	if (f.error == file::Error::none) {
		file::Entry e = f.entry;
		do {
			put(found, e.name);
			if (e.directory) {
				if (e.name == "..") above = true;
				else if (e.name != ".") name_list_add_named(folders, found, 0, 0, 0);
			} else if (!file_browser_hides(self, found)) {
				name_list_add_named(files, found, 1, 0, 0);
			}
		} while (file::find_next(f.search, e) == file::Error::none);
		file::find_close(f.search);
	} else {
		file::find_close(~0u);
	}

	const Surface surface = box.window().surface();
	surface_set_markup(surface, 0);
	// Each list's rows, sorted without case, their ids the lists' (0 for a
	// folder, 1 for a file, 2 for the folder above).
	const auto add_rows = [&](NameList list) {
		name_list_sort(list, 1);
		name_list_seek(list, -1);
		for (int32_t k = 0; k < list.count(); ++k) {
			name_list_next(list);
			const int32_t id = name_list_cursor_id(list);
			const gaddr<char> name = name_list_cursor_name(list);
			list_box_add(box, name.as<const char>(), id, 0);
		}
	};
	if (!(self.flags() & FileBrowser::files_only)) {
		if (above) {
			list_box_add(box, ::source_literals::str_dot_dot.ptr().as<const char>(), 2, 0);
			text_field_set_text(self.field(), ::source_literals::str_dot_dot.ptr().as<int8_t>());
		}
		add_rows(folders);
	}
	add_rows(files);

	// The box set up in the window the first time, while its surface has no
	// pixels, and drawn anew after.
	int32_t error;
	const JglSurface jgl = *surface.jgl_surface();
	if (!jgl || !jgl.lock()) {
		const uint32_t settings = the_file_browser_settings().flags().get();
		error = list_box_set_up(box, *self.window(), settings ? settings : default_list_flags);
	} else {
		jgl.unlock(1);
		error = list_box_refresh(box);
	}
	if (error) return done(1);
	box.window().as<::civ3::Window>().open(0);
	return done(result);
}

void file_browser_accept(FileBrowser self) {
	uint8_t checked_storage[0x104]{};
	uint8_t script_storage[0x104]{};
	uint8_t path_storage[0x104]{};
	// The popup, the name checked and the popups' script, where the
	// original's frame has them; the paths given to the platform, and the
	// calls, below the frame.
	civ3::storage_t<Popup> popup_storage{};
	const Popup popup = civ3::local_view<Popup>(popup_storage);
	const gaddr<char> checked = civ3::local_view<uint8_t[0x104]>(checked_storage).ptr().as<char>(), script = civ3::local_view<uint8_t[0x104]>(script_storage).ptr().as<char>(), path = civ3::local_view<uint8_t[0x104]>(path_storage).ptr().as<char>();
	popup_construct(popup);
	const auto say = [&](gaddr<const char> key, uint32_t flags) {
		put(script, std::string(self.opened_in().get()) + "\\jackal");
		popup_set_text_key(popup, script, key, -1, nullptr, flags);
		return popup_show(popup, 0, 0);
	};
	const Window window(self.window());
	const ListBox box = self.list();
	const ListBoxBase base = box.base();
	const TextField field = self.field();
	const bool typed = civ3::same_place(control_list_current(window.controls()), field);

	// The name: the text field's (trimmed), or the chosen row's, and what
	// the row is (its id: 0 for a folder, 1 for a file, 2 for the folder
	// above). A name typed is a folder until it is known to be a file.
	int32_t kind;
	gaddr<char> name;
	if (typed || self.state() != FileBrowser::saving || list_box_selected_id(base) == 1) {
		kind = 0;
		name = text_field_text(field).as<char>();
		text_field_caret_to_end(field);
		civ3::engine::string_trim(name);
	} else {
		const int32_t row = list_box_selected(base);
		kind = list_box_selected_id(base);
		name_list_seek(base.rows(), row);
		name = name_list_cursor_name(base.rows());
	}
	if (!rd8(name)) {
		say(::source_literals::str_filewin_illegalchar.ptr(), text_flags);
		destruct_popup<GamePopupInlines{.choices = Inline::once}>(popup.as<GamePopup>());
		return;
	}
	if (text(name) == "..") kind = 2;

	// A name with an extension is a folder where it names one, else a file;
	// one without is a file with the first extension it is found with.
	if (kind != 2) {
		put(checked, text(name));
		const gaddr<char> dot = last_dot(checked);
		bool folder = false;
		put(path, text(checked));
		if (crt::_access(path, 0) == 0) {
			const file::Found f = find(path, text(checked));
			if (f.error == file::Error::none && f.entry.directory) {
				folder = true;
				kind = 0;
				file::find_close(f.search);
			}
		}
		if (!folder) {
			kind = 0;
			for (int32_t k = 0; k < self.extension_count(); ++k) {
				if (!dot) {
					if (const gaddr<char> d = last_dot(checked)) Bytes(d).at<uint8_t>(0) = 0;
					append(checked, text(self.extension(k)));
				}
				const file::Found f = find(path, text(checked));
				if (f.error == file::Error::none) {
					kind = 1;
					file::find_close(f.search);
					break;
				}
				file::find_close(~0u);
			}
		}
	}

	// A file: its path and name, then the browser closed with it, or a
	// popup that says why not.
	const auto choose = [&] {
		const gaddr<char> to = self.path().ptr(), alone = self.name().ptr();
		put(to, "");
		put(alone, "");
		const std::string checked_name = text(checked);
		if (checked_name.find('\\') != std::string::npos) {
			if (Bytes(checked).at<uint8_t>(1).get() != ':') {
				put(to, file::current_directory());
				if (rd8(checked) != '\\') append(to, "\\");
			}
			append(to, checked_name);
			const std::string full = text(to);
			put(alone, full.substr(full.rfind('\\') + 1));
		} else {
			put(to, file::current_directory());
			if (rd8(checked) != '\\' && self.path().bytes()[static_cast<uint32_t>(civ3::bytes_of(self.path()).str().size()) - 1] != '\\')
				append(to, "\\");
			append(to, checked_name);
			put(alone, checked_name);
		}
		const file::Found f = find(path, checked_name);
		const bool exists = f.error == file::Error::none;
		if (exists) file::find_close(f.search);
		const auto param = [&] { civ3::engine::text_param_string(0, checked, ~0u, ~0u); };
		if (self.state() == FileBrowser::loading) {
			if (exists) {
				window.end_modal();
			} else {
				param();
				say(::source_literals::str_filewin_load.ptr(), text_flags);
			}
		} else if (self.state() == FileBrowser::saving) {
			const std::string alone_name = text(alone);
			if (exists) {
				param();
				if (!say(::source_literals::str_filewin_saveexists.ptr(), ask_flags)) window.end_modal();
			} else if (std::strcspn(alone_name.c_str(), illegal_characters) == alone_name.size()) {
				window.end_modal();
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
		if (file_browser_list(self, name)) break;
		choose();
		break;
	case 1:
		choose();
		break;
	case 2:
		if (self.flags() & FileBrowser::files_only) break;
		put(checked, "..");
		file_browser_list(self, checked);
		break;
	default:
		break;
	}
	window.focus(typed ? field.form().window() : box.window().window());
	// The popup's destructor as the original inlines it at each end: here
	// the choices' list, its members and the name lists whole, the buttons
	// a level (0x0062a817); above, the choices' list a level alone
	// (0x0062a153).
	destruct_popup<GamePopupInlines{Inline::whole, Inline::all, Inline::all, Inline::once, Inline::once}>(popup.as<GamePopup>());
}

void file_browser_clicked(FileBrowser self, int32_t id) {
	switch (id) {
	case FileBrowser::cancel:
		self.state() = FileBrowser::cancelled;
		::civ3::Window(self.window()).end_modal();
		break;
	case FileBrowser::ok:
		// The focus taken back by the text field, where it lost it while the
		// browser runs: a control lost before is gone or another window's,
		// whatever its address (docs/re/departures.md, "The file browser's
		// lost focus").
		if ((!g_run_writes || focus_lost_writes() != *g_run_writes) &&
		    civ3::same_place(lost_focus().get(), self.field()))
			control_list_has(Window(self.window()).controls(), self.field());
		file_browser_accept(self);
		break;
	case FileBrowser::up:
		move_to(::source_literals::str_dot_dot.ptr());
		file_browser_list(self, ::civ3::source_literals::str_dot.ptr().as<const char>());
		break;
	default:
		break;
	}
}

} // namespace civ3::ui

