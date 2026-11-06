// The file browser's setting up (civ3/include/civ3/ui/file_browser.h,
// docs/re/interface.md, "The file browser"): what the Save and Load screens
// set before they open it, its icons, and its OK and Cancel.
//
// The compiler inlines strlen, strcpy and strcat as string instructions,
// which copy forwards a dword at a time; the setters copy as they do.

#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
#include "civ3/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/file_browser.h"

#include <array>
#include <cstring>
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

CIV3_HAND_WRITTEN(atexit);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(sprite_create_screen);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(text_field_construct);
CIV3_HAND_WRITTEN(text_field_destroy);
CIV3_RECOMPILED(list_box_construct);
CIV3_HAND_WRITTEN(file_browser_folder_icon_construct);
CIV3_HAND_WRITTEN(file_browser_folder_icon_register);
CIV3_HAND_WRITTEN(file_browser_file_icon_construct);
CIV3_HAND_WRITTEN(file_browser_file_icon_register);
CIV3_HAND_WRITTEN(file_browser_up_icon_construct);
CIV3_HAND_WRITTEN(file_browser_up_icon_register);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(file_browser_row_icon);
CIV3_HAND_WRITTEN(button_create);
CIV3_HAND_WRITTEN(text_field_set_limit);
CIV3_HAND_WRITTEN(list_part_set_bounds_rect);
CIV3_HAND_WRITTEN(text_field_create);

namespace civ3::ui {

namespace {

using rc::Cpu;

uint32_t length(const Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(ptr(c, s))); }

// strcat as the compiler inlines it.
void append(Cpu& c, uint32_t to, uint32_t s) { copy_forward(c, to + length(c, to), s, length(c, s) + 1); }

// The longest file and folder the browser takes, without the NUL.
constexpr uint32_t path_max = 0x104;

// The browser's three icons, each a static Sprite with a bit of its own in
// the guard of their exit callbacks: a folder's, a file's and the folder
// above's, in jackal.pcx's first row from x = 1, 18 and 35.
struct Icon {
	uint32_t sprite;
	uint8_t bit;
};
const Icon folder_icon{globals::file_browser_folder_icon, 1}, file_icon{globals::file_browser_file_icon, 2},
	up_icon{globals::file_browser_up_icon, 4};

uint32_t construct_icon(Cpu& c, const Icon& icon) { return call_method(c, civ3_sprite_construct, icon.sprite); }

uint32_t destroy_icon(Cpu& c, const Icon& icon) {
	const uint32_t guard = globals::file_browser_icons_destructed;
	const uint8_t old = rc::rd8(c.mem, guard);
	if (old & icon.bit) return c.eax;
	rc::wr8(c.mem, guard, old | icon.bit);
	Sprite(c, icon.sprite).vtable() = globals::sprite_vtable;
	return call_method(c, civ3_sprite_release, icon.sprite);
}

} // namespace

namespace {

// What the constructor and the close leave of its strings: no file, no
// extensions, and "." to start in.
void clear_strings(Cpu& c, FileBrowser self) {
	rc::wr8(c.mem, self.path().addr, 0);
	rc::wr8(c.mem, self.name().addr, 0);
	rc::wr8(c.mem, self.file().addr, 0);
	self.extension_count() = 0;
	rc::wr8(c.mem, self.start_folder().addr, 0);
	append(c, self.start_folder().addr, globals::str_dot);
}

} // namespace

FileBrowser file_browser_construct(Cpu& c, FileBrowser self) {
	call_method(c, civ3_sprite_construct, self.addr + FileBrowser::sprite_at);
	direct<button_construct>(c, Button(c, self.addr + FileBrowser::ok_at));
	direct<button_construct>(c, Button(c, self.addr + FileBrowser::cancel_at));
	call_method(c, civ3_text_field_construct, self.field().addr);
	call_method(c, civ3_list_box_construct, self.list().addr, {1});
	self.vtable() = globals::file_browser_vtable;
	clear_strings(c, self);
	self.window() = 0;
	self.hwnd() = 0;
	return self;
}

void file_browser_close(Cpu& c, FileBrowser self) {
	call_virtual(c, self.addr + FileBrowser::ok_at, Window::reset);
	call_virtual(c, self.addr + FileBrowser::cancel_at, Window::reset);
	call_method(c, civ3_text_field_destroy, self.field().addr);
	direct<list_box_clear>(c, self.list());
	clear_strings(c, self);
	for (const Icon* icon : {&folder_icon, &file_icon, &up_icon}) call_method(c, civ3_sprite_release, icon->sprite);
	self.window() = 0;
	if (const uint32_t hwnd = self.hwnd()) {
		call_import(c, imports::DestroyWindow, {hwnd});
		self.hwnd() = 0;
	}
}

int32_t file_browser_load_icons(Cpu& c) {
	// The scratch surface jackal.pcx is read into, where the original's
	// frame has it; the calls go below it.
	constexpr uint32_t depth = 0x2c8;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const uint32_t error = method_at(c, depth, civ3_pcx_read, surface, {globals::str_jackal_pcx, 0, 10, 0xec, 0});
	uint32_t result = 0;
	if (error) {
		// Blank icons where the file cannot be read.
		for (const Icon* icon : {&folder_icon, &file_icon, &up_icon})
			if ((result = method_at(c, depth, civ3_sprite_create_screen, icon->sprite, {16, 16}))) break;
	} else {
		// 16 by 16 pixels each, from the first row at x 1, 18 and 35.
		uint32_t x = 1;
		for (const Icon* icon : {&folder_icon, &file_icon, &up_icon}) {
			if ((result = method_at(c, depth, civ3_sprite_from_surface, icon->sprite, {surface, x, 1, 16, 16, 1, 1})))
				break;
			x += 17;
		}
	}
	method_at(c, depth, civ3_surface_destruct, surface);
	return static_cast<int32_t>(result);
}

int32_t file_browser_add_extension(Cpu& c, FileBrowser self, gaddr<const char> extension) {
	if (self.extension_count() == 4) return 1;
	if (!extension.addr) return 0x10;
	const uint32_t slot = self.extension(self.extension_count());
	rc::wr8(c.mem, slot, 0);
	if (length(c, extension.addr) > FileBrowser::extension_size - 1) return 3;
	append(c, slot, extension.addr);
	self.extension_count() += 1;
	return 0;
}

int32_t file_browser_set_start_folder(Cpu& c, FileBrowser self, gaddr<const char> folder) {
	const uint32_t to = self.start_folder().addr;
	if (!folder.addr) {
		rc::wr8(c.mem, to, 0);
		return 0;
	}
	if (length(c, folder.addr) > path_max) return 3;
	rc::wr8(c.mem, to, 0);
	append(c, to, folder.addr);
	return 0;
}

int32_t file_browser_set_file(Cpu& c, FileBrowser self, gaddr<const char> path) {
	if (!path.addr) {
		rc::wr8(c.mem, self.file().addr, 0);
		return 0;
	}
	if (length(c, path.addr) > path_max) return 3;
	// The path's copy, cut at its last '\' (but its first byte), stays where
	// the original's frame has it: its folder goes to the start folder's
	// setter, whose call goes below it.
	constexpr uint32_t depth = 0x108;
	const uint32_t copy = c.esp - 0x104;
	rc::wr8(c.mem, copy, 0);
	append(c, copy, path.addr);
	uint32_t slash = copy + length(c, copy);
	while (slash != copy && rc::rd8(c.mem, slash) != '\\') --slash;
	uint32_t name = copy, folder = 0;
	if (slash != copy) {
		rc::wr8(c.mem, slash, 0);
		name = slash + 1;
		folder = copy;
	}
	rc::wr8(c.mem, self.file().addr, 0);
	append(c, self.file().addr, name);
	// A drive's folder ends with its '\' again.
	if (folder && rc::rd8(c.mem, folder + 1) == ':') append(c, folder, globals::str_backslash);
	direct_at<file_browser_set_start_folder>(c, depth, self, gaddr<const char>(folder));
	return 0;
}

bool file_browser_hides(Cpu& c, FileBrowser self, gaddr<const char> name) {
	if (!self.extension_count()) return false;
	const char* dot = std::strrchr(ptr(c, name.addr), '.');
	if (!dot) return true;
	for (int32_t k = 0; k < self.extension_count(); ++k)
		if (!strcasecmp(dot, ptr(c, self.extension(k)))) return false;
	return true;
}

uint32_t file_browser_cancel(Cpu& c, FileBrowser self) {
	self.state() = FileBrowser::cancelled;
	return call_virtual(c, self.window(), Window::end_modal);
}

void file_browser_ok(Cpu& c, FileBrowser self, uint32_t) { direct<file_browser_accept>(c, self); }

} // namespace civ3::ui

// The icons' static constructors, the exit callbacks they register and those
// callbacks, which release each icon once.
CIV3_CDECL(file_browser_folder_icon_initialize) {
	civ3::call(c, civ3_file_browser_folder_icon_construct);
	return civ3::call(c, civ3_file_browser_folder_icon_register);
}
CIV3_CDECL(file_browser_folder_icon_construct) { return civ3::ui::construct_icon(c, civ3::ui::folder_icon); }
CIV3_CDECL(file_browser_folder_icon_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::file_browser_folder_icon_destroy});
}
CIV3_CDECL(file_browser_folder_icon_destroy) { return civ3::ui::destroy_icon(c, civ3::ui::folder_icon); }
CIV3_CDECL(file_browser_file_icon_initialize) {
	civ3::call(c, civ3_file_browser_file_icon_construct);
	return civ3::call(c, civ3_file_browser_file_icon_register);
}
CIV3_CDECL(file_browser_file_icon_construct) { return civ3::ui::construct_icon(c, civ3::ui::file_icon); }
CIV3_CDECL(file_browser_file_icon_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::file_browser_file_icon_destroy});
}
CIV3_CDECL(file_browser_file_icon_destroy) { return civ3::ui::destroy_icon(c, civ3::ui::file_icon); }
CIV3_CDECL(file_browser_up_icon_initialize) {
	civ3::call(c, civ3_file_browser_up_icon_construct);
	return civ3::call(c, civ3_file_browser_up_icon_register);
}
CIV3_CDECL(file_browser_up_icon_construct) { return civ3::ui::construct_icon(c, civ3::ui::up_icon); }
CIV3_CDECL(file_browser_up_icon_register) {
	return civ3::call(c, civ3_atexit, {civ3::entries::file_browser_up_icon_destroy});
}
CIV3_CDECL(file_browser_up_icon_destroy) { return civ3::ui::destroy_icon(c, civ3::ui::up_icon); }

CIV3_ADAPTER(file_browser_construct, civ3::ui::file_browser_construct);
CIV3_ADAPTER(file_browser_close, civ3::ui::file_browser_close);
CIV3_ADAPTER(file_browser_load_icons, civ3::ui::file_browser_load_icons);
CIV3_ADAPTER(file_browser_add_extension, civ3::ui::file_browser_add_extension);
CIV3_ADAPTER(file_browser_set_start_folder, civ3::ui::file_browser_set_start_folder);
CIV3_ADAPTER(file_browser_set_file, civ3::ui::file_browser_set_file);
CIV3_ADAPTER(file_browser_hides, civ3::ui::file_browser_hides);
CIV3_ADAPTER(file_browser_cancel, civ3::ui::file_browser_cancel);
CIV3_ADAPTER(file_browser_ok, civ3::ui::file_browser_ok);

// row_icon(form, kind, _, x, y, height): the list box's row callback, while
// a list box draws a row: the icon of a folder (0), a file (1) or the
// folder above (2) into the form's surface, a quarter of the folder icon's
// width into the row and centred in the row's height by its own, after
// jgl's slot 0x9c.
CIV3_CDECL(file_browser_row_icon) {
	if (!rc::rd32(c.mem, civ3::globals::list_box_drawing)) return c.eax;
	if (const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl)) civ3::call_virtual(c, jgl, 0x9c, {1, 1, 1});
	const uint32_t form = A(0);
	uint32_t sprite;
	switch (A(1)) {
	case 0: sprite = civ3::ui::folder_icon.sprite; break;
	case 1: sprite = civ3::ui::file_icon.sprite; break;
	case 2: sprite = civ3::ui::up_icon.sprite; break;
	default: return c.eax;
	}
	const auto x = static_cast<int32_t>(A(3)), y = static_cast<int32_t>(A(4)), height = static_cast<int32_t>(A(5));
	const civ3::Sprite icon(c, sprite);
	const int32_t left = civ3::Sprite(c, civ3::ui::folder_icon.sprite).width() / 4 + x;
	const int32_t top = (height - icon.height()) / 2 + y;
	return civ3::call_method(c, civ3_sprite_draw, sprite,
	                   {form ? form + civ3::Form::surface_at : 0, static_cast<uint32_t>(left), static_cast<uint32_t>(top), 0});
}

// The game's file window's row callback: the browser's while the window is
// open (a tail jump).
CIV3_CDECL(file_window_row_icon) {
	if (!rc::rd32(c.mem, civ3::globals::list_box_drawing) || !rc::rd32(c.mem, civ3::globals::file_window_open)) return c.eax;
	return civ3::call(c, civ3_file_browser_row_icon, {A(0), A(1), A(2), A(3), A(4), A(5)});
}

// open(_, parent, layout, flags): the browser made in `parent` (the file
// window's form) from the layout its one caller passes (0x004a034c: the
// settings word, which it keeps at file_browser_settings with the rest, and
// the list box's, the text field's, OK's and Cancel's rectangles), after
// its close: its icons read where flags has 1, its text field of up to
// 0x104 characters, its buttons with the popups' images, its list box in
// its rectangle with the row icons, and its LISTBOX. 0x10 without a parent
// or layout, a part's error, or 1 where the LISTBOX cannot be made.
CIV3_THISCALL(file_browser_open, 4) {
	using namespace civ3;
	const FileBrowser self(c, c.ecx);
	// The scratch surface the original constructs (and nothing uses), where
	// its frame has it; the calls go below it.
	constexpr uint32_t depth = 0x2d8;
	const uint32_t surface = c.esp - 0x2c4;
	method_at(c, depth, civ3_surface_construct, surface);
	const auto done = [&](uint32_t result) {
		method_at(c, depth, civ3_surface_destruct, surface);
		return result;
	};
	const uint32_t parent = A(1), layout = A(2), flags = A(3);
	if (!layout || !parent) return done(0x10);
	direct_at<ui::file_browser_close>(c, depth, self);
	for (uint32_t k = 0; k < 0x44; k += 4) rc::wr32(c.mem, globals::file_browser_settings + k, rc::rd32(c.mem, layout + k));
	self.window() = parent;
	if (const uint32_t jgl = rc::rd32(c.mem, globals::jgl)) virtual_at(c, depth, jgl, 0x9c, {1, 1, 1});
	if (flags & FileBrowser::own_icons) {
		if (const auto error = static_cast<uint32_t>(direct_at<ui::file_browser_load_icons>(c, depth))) return done(error);
	}
	self.flags() = flags;
	// The list box's and the text field's rectangles.
	constexpr uint32_t list_rect = 0x674, field_rect = 0x684;
	for (uint32_t k = 0; k < 16; k += 4) {
		rc::wr32(c.mem, self.addr + field_rect + k, rc::rd32(c.mem, layout + 0x14 + k));
		rc::wr32(c.mem, self.addr + list_rect + k, rc::rd32(c.mem, layout + 4 + k));
	}
	// A rectangle's left, top, width and height.
	const auto place = [&](uint32_t rect) -> std::array<uint32_t, 4> {
		const uint32_t l = rc::rd32(c.mem, rect), t = rc::rd32(c.mem, rect + 4);
		return {l, t, rc::rd32(c.mem, rect + 8) - l, rc::rd32(c.mem, rect + 12) - t};
	};
	const uint32_t field = self.addr + FileBrowser::field_at;
	const auto [fx, fy, fw, fh] = place(self.addr + field_rect);
	method_at(c, depth, civ3_text_field_create, field, {fx, fy, fw, fh, parent, 0});
	method_at(c, depth, civ3_text_field_set_limit, field, {0x104});
	virtual_at(c, depth, field, 4, {0});
	// OK (-1) and Cancel (-2), each with three of the popups' button images.
	const auto button = [&](uint32_t at, uint32_t id, uint32_t rect) {
		const auto [x, y, w, h] = place(rect);
		return method_at(c, depth, civ3_button_create, self.addr + at, {0, id, x, y, w, h, parent, 0});
	};
	const auto images = [&](uint32_t at, uint32_t first) {
		for (uint32_t k = 0; k < 3; ++k)
			rc::wr32(c.mem, self.addr + at + 0x654 + 4 * k, rc::rd32(c.mem, globals::popup_button_images + 4 * (first + k)));
	};
	if (const uint32_t error = button(FileBrowser::ok_at, ~0u, layout + 0x24)) return done(error);
	images(FileBrowser::ok_at, 0);
	const uint32_t error = button(FileBrowser::cancel_at, ~1u, layout + 0x34);
	images(FileBrowser::cancel_at, 3);
	if (error) return done(error);
	direct_at<ui::list_box_clear>(c, depth, self.list());
	// The list box's list part, through its vbtable.
	const uint32_t list = self.list().addr;
	const auto part = [&] { return list + 4 + rc::rd32(c.mem, rc::rd32(c.mem, list + 4) + 8); };
	if (const uint32_t e = method_at(c, depth, civ3_list_part_set_bounds_rect, part(), {self.addr + list_rect, 0}))
		return done(e);
	// The rows' text starts one and a half file icons in.
	rc::wr32(c.mem, part() + 0x38, static_cast<uint32_t>(Sprite(c, globals::file_browser_file_icon).width() * 3 / 2));
	rc::wr32(c.mem, list + 0x4c, entries::file_browser_row_icon);
	const uint32_t instance = virtual_at(c, depth, rc::rd32(c.mem, globals::jgl), 0x24);
	const uint32_t hwnd = import_at(c, depth, imports::CreateWindowExA,
	                                {0, globals::str_listbox, globals::str_none, 0x40000040, 0, 0, 0x80000000, 0x80000000, 0,
	                                 1, instance, 0});
	self.hwnd() = hwnd;
	return done(hwnd ? 0 : 1);
}
