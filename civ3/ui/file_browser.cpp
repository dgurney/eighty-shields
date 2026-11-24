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

#include "civ3/ui/file_browser.h"

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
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

CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(text_param_string);
CIV3_HAND_WRITTEN(string_trim);

namespace civ3::ui {

namespace {

namespace file = platform::file;
using rc::Cpu;

uint8_t rd8(const Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
std::string text(const Cpu& c, uint32_t a) { return ptr(c, a); }

// strcpy's, as the original's string_clear and string_append leave it: the
// bytes and the NUL.
void put(Cpu& c, uint32_t to, std::string_view s) {
	civ3::guest_copy(c, to, s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// strcat's.
void append(Cpu& c, uint32_t to, std::string_view s) {
	put(c, to + static_cast<uint32_t>(std::strlen(ptr(c, to))), s);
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
file::Found find(Cpu& c, uint32_t at, std::string_view name) {
	put(c, at, name);
	return file::find_first(c, at);
}

// The current directory moved to the string at `to` (SetCurrentDirectoryA's).
bool move_to(Cpu& c, uint32_t to) { return file::set_current_directory(c, to); }

// The last '.' of the string at `s` but its first byte (a search back from
// the NUL), or 0.
uint32_t last_dot(const Cpu& c, uint32_t s) {
	for (uint32_t p = s + static_cast<uint32_t>(std::strlen(ptr(c, s))); p != s; --p)
		if (rd8(c, p) == '.') return p;
	return 0;
}

// Opens the browser for `state` and runs it (file_browser_save and _load,
// which differ in what they do with the file they open on).
gaddr<char> run(Cpu& c, FileBrowser self, FileBrowser::State state) {
	// The name of the file found, where the original's find data has it;
	// the file's path given to the platform, and the calls, below the frame.
	constexpr uint32_t depth = 0x3b8;
	const uint32_t found = c.esp - 0x120, path = c.esp - depth;
	if (!self.window()) return gaddr<char>(0);
	const ListBox box = self.list();
	const TextField field = self.field();
	self.state() = state;
	put(c, self.opened_in().addr, file::current_directory(c));
	put(c, self.folder().addr, self.opened_in().get());
	direct_at<file_browser_list>(c, depth, self, gaddr<const char>(self.start_folder().addr));
	if (rd8(c, self.file().addr)) {
		const uint32_t file = self.file().addr;
		if (const uint32_t dot = last_dot(c, file)) {
			bool shown = false;
			for (int32_t k = 0; k < self.extension_count() && !shown; ++k)
				shown = !strcasecmp(ptr(c, dot), ptr(c, self.extension(k)));
			if (!shown) put(c, file, "");
		} else {
			append(c, file, text(c, self.extension(0)));
		}
		const file::Found f = find(c, path, text(c, file));
		if (f.error != file::Error::none) {
			if (state == FileBrowser::saving) {
				direct_at<text_field_set_text>(c, depth, field, gaddr<int8_t>(file));
				text_field_caret_to_end(c, field, depth);
			}
		} else {
			put(c, found, f.entry.name);
			const int32_t row = direct_at<list_box_find>(c, depth, box, gaddr<const char>(found));
			if (state == FileBrowser::loading) file::find_close(c, f.search);
			if (row >= 0) {
				direct_at<list_box_select_row>(c, depth, box, row, 1);
				if (state == FileBrowser::saving) virtual_at(c, depth, box.window().addr, Window::refresh_slot);
			}
			if (state == FileBrowser::saving) file::find_close(c, f.search);
		}
	}
	rc::wr32(c.mem, globals::file_browser_running, self.addr);
	const std::optional<uint64_t> outer = g_run_writes;
	g_run_writes = focus_lost_writes();
	virtual_at(c, depth, self.window(), Window::run_slot, {1, 0, 0});
	g_run_writes = outer;
	virtual_at(c, depth, self.window(), Window::close_slot);
	if (self.state() != FileBrowser::cancelled) {
		put(c, self.folder().addr, file::current_directory(c));
		direct_at<file_browser_set_start_folder>(c, depth, self, gaddr<const char>(self.folder().addr));
	}
	move_to(c, self.opened_in().addr);
	if (self.state() == FileBrowser::cancelled) return gaddr<char>(0);
	return gaddr<char>(self.path().addr);
}

} // namespace

gaddr<char> file_browser_save(Cpu& c, FileBrowser self) { return run(c, self, FileBrowser::saving); }

gaddr<char> file_browser_load(Cpu& c, FileBrowser self) { return run(c, self, FileBrowser::loading); }

int32_t file_browser_list(Cpu& c, FileBrowser self, gaddr<const char> to) {
	// The lists of the folders and of the files, the name of each entry
	// found, which the lists copy, and the search's pattern, where the
	// original's frame has them (it searches ".\*"); the calls go below.
	constexpr uint32_t depth = 0x330;
	const NameList files(c, c.esp - 0x298), folders(c, c.esp - 0x2c8);
	const uint32_t found = c.esp - 0x234, pattern = c.esp - 0x120;
	direct_at<name_list_construct>(c, depth, files, 1);
	direct_at<name_list_construct>(c, depth, folders, 1);
	const auto done = [&](int32_t result) {
		direct_at<name_list_destruct_base>(c, depth, folders);
		direct_at<name_list_destruct_base>(c, depth, files);
		return result;
	};
	if (!to.addr) return done(0);
	// The folder that `to` names, moved to; else the one the browser shows
	// is listed again, where it can be moved back to.
	int32_t result = 1;
	put(c, self.folder().addr, file::current_directory(c));
	if (!move_to(c, to.addr)) {
		result = 0;
		if (!move_to(c, self.folder().addr)) return done(0);
	}
	const file::Found f = find(c, pattern, ".\\*");

	const ListBox box = self.list();
	const ListBoxBase base = box.base();
	method_at(c, depth, civ3_name_list_clear, base.rows().addr);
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
				else if (e.name != ".") name_list_add_named(c, folders, gaddr<const char>(found), 0, 0, 0, depth);
			} else if (!file_browser_hides(c, self, gaddr<const char>(found))) {
				name_list_add_named(c, files, gaddr<const char>(found), 1, 0, 0, depth);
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
			direct_at<list_box_add>(c, depth, box, gaddr<const char>(name.addr), id, 0);
		}
	};
	if (!(self.flags() & FileBrowser::files_only)) {
		if (above) {
			direct_at<list_box_add>(c, depth, box, gaddr<const char>(globals::str_dot_dot), 2, 0);
			direct_at<text_field_set_text>(c, depth, self.field(), gaddr<int8_t>(globals::str_dot_dot));
		}
		add_rows(folders);
	}
	add_rows(files);

	// The box set up in the window the first time, while its surface has no
	// pixels, and drawn anew after.
	int32_t error;
	const uint32_t jgl = surface.jgl_surface();
	if (!jgl || !virtual_at(c, depth, jgl, jgl_surface::lock)) {
		const uint32_t settings = rc::rd32(c.mem, globals::file_browser_settings);
		error = list_box_set_up(c, box, self.window(), settings ? settings : default_list_flags, depth);
	} else {
		virtual_at(c, depth, jgl, jgl_surface::unlock, {1});
		error = direct_at<list_box_refresh>(c, depth, box);
	}
	if (error) return done(1);
	virtual_at(c, depth, box.window().addr, Window::open_slot, {0});
	return done(result);
}

void file_browser_accept(Cpu& c, FileBrowser self) {
	// The popup, the name checked and the popups' script, where the
	// original's frame has them; the paths given to the platform, and the
	// calls, below the frame.
	constexpr uint32_t depth = 0x2720;
	const Popup popup(c, c.esp - 0x2148);
	const uint32_t checked = c.esp - 0x2260, script = c.esp - 0x2364, path = c.esp - depth;
	direct_at<popup_construct>(c, depth, popup);
	const auto say = [&](uint32_t key, uint32_t flags) {
		put(c, script, std::string(self.opened_in().get()) + "\\jackal");
		direct_at<popup_set_text_key>(c, depth, popup, gaddr<const char>(script), gaddr<const char>(key), -1, 0, flags);
		return direct_at<popup_show>(c, depth, popup, 0, 0);
	};
	const Window window(c, self.window());
	const ListBox box = self.list();
	const ListBoxBase base = box.base();
	const TextField field = self.field();
	const bool typed = control_list_current(c, window.controls()) == field.addr;

	// The name: the text field's (trimmed), or the chosen row's, and what
	// the row is (its id: 0 for a folder, 1 for a file, 2 for the folder
	// above). A name typed is a folder until it is known to be a file.
	int32_t kind;
	uint32_t name;
	if (typed || self.state() != FileBrowser::saving || direct_at<list_box_selected_id>(c, depth, base) == 1) {
		kind = 0;
		name = text_field_text(c, field).addr;
		text_field_caret_to_end(c, field, depth);
		call_at(c, depth, civ3_string_trim, {name});
	} else {
		const int32_t row = list_box_selected(c, base);
		kind = direct_at<list_box_selected_id>(c, depth, base);
		direct_at<name_list_seek>(c, depth, base.rows(), row);
		name = name_list_cursor_name(c, base.rows()).addr;
	}
	if (!rd8(c, name)) {
		say(globals::str_filewin_illegalchar, text_flags);
		destruct_popup<GamePopupInlines{.choices = Inline::once}>(c, depth, GamePopup(c, popup.addr));
		return;
	}
	if (text(c, name) == "..") kind = 2;

	// A name with an extension is a folder where it names one, else a file;
	// one without is a file with the first extension it is found with.
	if (kind != 2) {
		put(c, checked, text(c, name));
		const uint32_t dot = last_dot(c, checked);
		bool folder = false;
		put(c, path, text(c, checked));
		if (direct_at<crt::_access>(c, depth, gaddr<const char>(path), 0) == 0) {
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
					if (const uint32_t d = last_dot(c, checked)) rc::wr8(c.mem, d, 0);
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
		const uint32_t to = self.path().addr, alone = self.name().addr;
		put(c, to, "");
		put(c, alone, "");
		const std::string checked_name = text(c, checked);
		if (checked_name.find('\\') != std::string::npos) {
			if (rd8(c, checked + 1) != ':') {
				put(c, to, file::current_directory(c));
				if (rd8(c, checked) != '\\') append(c, to, "\\");
			}
			append(c, to, checked_name);
			const std::string full = text(c, to);
			put(c, alone, full.substr(full.rfind('\\') + 1));
		} else {
			put(c, to, file::current_directory(c));
			if (rd8(c, checked) != '\\' && rd8(c, to + static_cast<uint32_t>(std::strlen(ptr(c, to))) - 1) != '\\')
				append(c, to, "\\");
			append(c, to, checked_name);
			put(c, alone, checked_name);
		}
		const file::Found f = find(c, path, checked_name);
		const bool exists = f.error == file::Error::none;
		if (exists) file::find_close(c, f.search);
		const auto param = [&] { call_at(c, depth, civ3_text_param_string, {0, checked, ~0u, ~0u}); };
		if (self.state() == FileBrowser::loading) {
			if (exists) {
				virtual_at(c, depth, window.addr, Window::end_modal_slot);
			} else {
				param();
				say(globals::str_filewin_load, text_flags);
			}
		} else if (self.state() == FileBrowser::saving) {
			const std::string alone_name = text(c, alone);
			if (exists) {
				param();
				if (!say(globals::str_filewin_saveexists, ask_flags)) virtual_at(c, depth, window.addr, Window::end_modal_slot);
			} else if (std::strcspn(alone_name.c_str(), illegal_characters) == alone_name.size()) {
				virtual_at(c, depth, window.addr, Window::end_modal_slot);
			} else {
				say(globals::str_filewin_illegalchar, illegal_flags);
			}
		}
	};
	switch (kind) {
	case 0:
		// A folder, unless the browser shows none or the name is no folder
		// to move to.
		if (self.flags() & FileBrowser::files_only) break;
		if (direct_at<file_browser_list>(c, depth, self, gaddr<const char>(name))) break;
		choose();
		break;
	case 1:
		choose();
		break;
	case 2:
		if (self.flags() & FileBrowser::files_only) break;
		put(c, checked, "..");
		direct_at<file_browser_list>(c, depth, self, gaddr<const char>(checked));
		break;
	default:
		break;
	}
	virtual_at(c, depth, window.addr, Window::focus_slot, {typed ? field.addr : box.window().addr});
	// The popup's destructor as the original inlines it at each end: here
	// the choices' list, its members and the name lists whole, the buttons
	// a level (0x0062a817); above, the choices' list a level alone
	// (0x0062a153).
	destruct_popup<GamePopupInlines{Inline::whole, Inline::all, Inline::all, Inline::once, Inline::once}>(
	    c, depth, GamePopup(c, popup.addr));
}

void file_browser_clicked(Cpu& c, FileBrowser self, int32_t id) {
	switch (id) {
	case FileBrowser::cancel:
		self.state() = FileBrowser::cancelled;
		call_virtual(c, self.window(), Window::end_modal_slot);
		break;
	case FileBrowser::ok:
		// The focus taken back by the text field, where it lost it while the
		// browser runs: a control lost before is gone or another window's,
		// whatever its address (docs/re/departures.md, "The file browser's
		// lost focus").
		if ((!g_run_writes || focus_lost_writes() != *g_run_writes) &&
		    rc::rd32(c.mem, globals::focus_lost) == self.addr + FileBrowser::field_at)
			control_list_has(c, Window(c, self.window()).controls(), self.addr + FileBrowser::field_at);
		direct<file_browser_accept>(c, self);
		break;
	case FileBrowser::up:
		move_to(c, globals::str_dot_dot);
		direct<file_browser_list>(c, self, gaddr<const char>(globals::str_dot));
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
