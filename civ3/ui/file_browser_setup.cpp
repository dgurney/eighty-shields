#include "civ3/engine/window_graphics.h"
#include "civ3/crt/strings.h"
#include "civ3/guest/code.h"
#include "civ3/guest/frame.h"
#include "civ3/guest/bytes.h"
#include "civ3/crt/host.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/list_box.h"
// The file browser's setting up (civ3/include/civ3/ui/file_browser.h): what
// the Save and Load screens set before they open it, its icons, and its OK
// and Cancel.
//
// The compiler inlines strlen, strcpy and strcat as string instructions,
// which copy forwards a dword at a time; the setters copy as they do.

#include "civ3/ui/native/file_browser_setup.h"
#include "civ3/ui/file_window.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_listbox, "LISTBOX");

} // namespace source_literals
} // namespace

#include "platform/window.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/pcx.h"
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


namespace civ3::ui {

namespace {

using rc::Cpu;

uint32_t length(const Cpu& c, uint32_t s) { return static_cast<uint32_t>(Bytes(c, s).str().size()); }

// strcat as the compiler inlines it.
void append(Cpu& c, uint32_t to, uint32_t s) { (Bytes(c, to) + length(c, to)).copy_forward(c, Bytes(c, s), length(c, s) + 1); }

// The longest file and folder the browser takes, without the NUL.
constexpr uint32_t path_max = 0x104;

// The browser's three icons, each a static Sprite with a bit of its own in
// the guard of their exit callbacks: a folder's, a file's and the folder
// above's, in jackal.pcx's first row from x = 1, 18 and 35.
struct Icon {
	Sprite (*sprite)(GlobalMemory);
	uint8_t bit;
};
CIV3_GLOBAL(folder_sprite, file_browser_folder_icon, Sprite);
CIV3_GLOBAL(file_sprite, file_browser_file_icon, Sprite);
CIV3_GLOBAL(up_sprite, file_browser_up_icon, Sprite);
CIV3_GLOBAL(icons_destructed, file_browser_icons_destructed, uint8_t);
CIV3_GLOBAL(popup_images, popup_button_images, uint32_t[6]);

const Icon folder_icon{folder_sprite, 1}, file_icon{file_sprite, 2},
	up_icon{up_sprite, 4};

uint32_t construct_icon(Cpu& c, const Icon& icon) { return civ3::direct<civ3::engine::sprite_construct>(c, icon.sprite(c)).addr; }

uint32_t destroy_icon(Cpu& c, const Icon& icon) {
	auto guard = icons_destructed(c);
	const uint8_t old = guard.get();
	if (old & icon.bit) return previous_result(c);
	guard = old | icon.bit;
	icon.sprite(c).vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, icon.sprite(c));
	return previous_result(c);
}

} // namespace

namespace {

// What the constructor and the close leave of its strings: no file, no
// extensions, and "." to start in.
void clear_strings(Cpu& c, FileBrowser self) {
	self.path().bytes()[0].set(0);
	self.name().bytes()[0].set(0);
	self.file().bytes()[0].set(0);
	self.extension_count() = 0;
	self.start_folder().bytes()[0].set(0);
	append(c, self.start_folder().addr, ::civ3::source_literals::str_dot.ptr().addr);
}

} // namespace

FileBrowser file_browser_construct(Cpu& c, FileBrowser self) {
	civ3::direct<civ3::engine::sprite_construct>(c, self.sprite());
	direct<button_construct>(c, self.ok_button());
	direct<button_construct>(c, self.cancel_button());
	civ3::direct<civ3::ui::text_field_construct>(c, civ3::TextField(c, self.field().addr));
	civ3::direct<civ3::ui::list_box_construct>(c, self.list(), 1);
	self.vtable() = CIV3_VTABLE(file_browser_vtable);
	clear_strings(c, self);
	self.window() = 0;
	self.hwnd() = 0;
	return self;
}

void file_browser_close(Cpu& c, FileBrowser self) {
	self.ok_button().control().form().window().reset(c);
	self.cancel_button().control().form().window().reset(c);
	civ3::direct<civ3::ui::text_field_destroy>(c, civ3::TextField(c, self.field().addr));
	direct<list_box_clear>(c, self.list());
	clear_strings(c, self);
	for (const Icon* icon : {&folder_icon, &file_icon, &up_icon}) civ3::direct<civ3::engine::sprite_release>(c, icon->sprite(c));
	self.window() = 0;
	if (const uint32_t hwnd = self.hwnd()) {
		platform::window::destroy(c, hwnd);
		self.hwnd() = 0;
	}
}

int32_t file_browser_load_icons(Cpu& c) {
	// The scratch surface jackal.pcx is read into, where the original's
	// frame has it; the calls go below it.
	constexpr uint32_t depth = 0x2c8;
	const uint32_t surface = Frame(c).local<uint8_t>(0x2c4).addr;
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface));
	const uint32_t error = civ3::direct_at<civ3::engine::pcx_read>(c, depth, civ3::Surface(c, surface), ::civ3::source_literals::str_jackal_pcx.ptr().addr, 0, 10, 0xec, 0);
	uint32_t result = 0;
	if (error) {
		// Blank icons where the file cannot be read.
		for (const Icon* icon : {&folder_icon, &file_icon, &up_icon})
			if ((result = civ3::direct_at<civ3::engine::sprite_create_screen>(c, depth, icon->sprite(c), 16, 16))) break;
	} else {
		// 16 by 16 pixels each, from the first row at x 1, 18 and 35.
		uint32_t x = 1;
		for (const Icon* icon : {&folder_icon, &file_icon, &up_icon}) {
			if ((result = civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth, icon->sprite(c), civ3::Surface(c, surface), x, 1, 16, 16, 1, 1)))
				break;
			x += 17;
		}
	}
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
	return static_cast<int32_t>(result);
}

int32_t file_browser_add_extension(Cpu& c, FileBrowser self, gaddr<const char> extension) {
	if (self.extension_count() == 4) return 1;
	if (!extension.addr) return 0x10;
	const uint32_t slot = self.extension(self.extension_count());
	Bytes(c, slot).at<uint8_t>(0) = 0;
	if (length(c, extension.addr) > FileBrowser::extension_size - 1) return 3;
	append(c, slot, extension.addr);
	self.extension_count() += 1;
	return 0;
}

int32_t file_browser_set_start_folder(Cpu& c, FileBrowser self, gaddr<const char> folder) {
	const uint32_t to = self.start_folder().addr;
	if (!folder.addr) {
		Bytes(c, to).at<uint8_t>(0) = 0;
		return 0;
	}
	if (length(c, folder.addr) > path_max) return 3;
	Bytes(c, to).at<uint8_t>(0) = 0;
	append(c, to, folder.addr);
	return 0;
}

int32_t file_browser_set_file(Cpu& c, FileBrowser self, gaddr<const char> path) {
	if (!path.addr) {
		self.file().bytes()[0].set(0);
		return 0;
	}
	if (length(c, path.addr) > path_max) return 3;
	// The path's copy, cut at its last '\' (but its first byte), stays where
	// the original's frame has it: its folder goes to the start folder's
	// setter, whose call goes below it.
	constexpr uint32_t depth = 0x108;
	const uint32_t copy = Frame(c).local<uint8_t>(0x104).addr;
	Bytes(c, copy).at<uint8_t>(0) = 0;
	append(c, copy, path.addr);
	uint32_t slash = copy + length(c, copy);
	while (slash != copy && Bytes(c, slash).at<uint8_t>(0).get() != '\\') --slash;
	uint32_t name = copy, folder = 0;
	if (slash != copy) {
		Bytes(c, slash).at<uint8_t>(0) = 0;
		name = slash + 1;
		folder = copy;
	}
	self.file().bytes()[0].set(0);
	append(c, self.file().addr, name);
	// A drive's folder ends with its '\' again.
	if (folder && Bytes(c, folder + 1).at<uint8_t>(0).get() == ':') append(c, folder, ::civ3::source_literals::str_backslash.ptr().addr);
	direct_at<file_browser_set_start_folder>(c, depth, self, gaddr<const char>(folder));
	return 0;
}

bool file_browser_hides(Cpu& c, FileBrowser self, gaddr<const char> name) {
	if (!self.extension_count()) return false;
	const auto dot = Bytes(c, name).str().rfind('.');
	if (dot == std::string_view::npos) return true;
	for (int32_t k = 0; k < self.extension_count(); ++k)
		if (crt::same_ignoring_case(c, name.addr + static_cast<uint32_t>(dot), self.extension(k))) return false;
	return true;
}

uint32_t file_browser_cancel(Cpu& c, FileBrowser self) {
	self.state() = FileBrowser::cancelled;
	return ::civ3::Window(c, self.window()).end_modal(c);
}

void file_browser_ok(Cpu& c, FileBrowser self, uint32_t) { direct<file_browser_accept>(c, self); }

} // namespace civ3::ui

// The icons' static constructors, the exit callbacks they register and those
// callbacks, which release each icon once.
uint32_t civ3::ui::file_browser_folder_icon_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::file_browser_folder_icon_construct>(c);
	return civ3::direct<civ3::ui::file_browser_folder_icon_register>(c);
}
CIV3_ADAPTER(file_browser_folder_icon_initialize, civ3::ui::file_browser_folder_icon_initialize);
uint32_t civ3::ui::file_browser_folder_icon_construct(rc::Cpu& c) { return civ3::ui::construct_icon(c, civ3::ui::folder_icon); }
CIV3_ADAPTER(file_browser_folder_icon_construct, civ3::ui::file_browser_folder_icon_construct);
uint32_t civ3::ui::file_browser_folder_icon_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::ui::file_browser_folder_icon_destroy>().addr));
}
CIV3_ADAPTER(file_browser_folder_icon_register, civ3::ui::file_browser_folder_icon_register);
uint32_t civ3::ui::file_browser_folder_icon_destroy(rc::Cpu& c) { return civ3::ui::destroy_icon(c, civ3::ui::folder_icon); }
CIV3_ADAPTER(file_browser_folder_icon_destroy, civ3::ui::file_browser_folder_icon_destroy);
uint32_t civ3::ui::file_browser_file_icon_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::file_browser_file_icon_construct>(c);
	return civ3::direct<civ3::ui::file_browser_file_icon_register>(c);
}
CIV3_ADAPTER(file_browser_file_icon_initialize, civ3::ui::file_browser_file_icon_initialize);
uint32_t civ3::ui::file_browser_file_icon_construct(rc::Cpu& c) { return civ3::ui::construct_icon(c, civ3::ui::file_icon); }
CIV3_ADAPTER(file_browser_file_icon_construct, civ3::ui::file_browser_file_icon_construct);
uint32_t civ3::ui::file_browser_file_icon_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::ui::file_browser_file_icon_destroy>().addr));
}
CIV3_ADAPTER(file_browser_file_icon_register, civ3::ui::file_browser_file_icon_register);
uint32_t civ3::ui::file_browser_file_icon_destroy(rc::Cpu& c) { return civ3::ui::destroy_icon(c, civ3::ui::file_icon); }
CIV3_ADAPTER(file_browser_file_icon_destroy, civ3::ui::file_browser_file_icon_destroy);
uint32_t civ3::ui::file_browser_up_icon_initialize(rc::Cpu& c) {
	civ3::direct<civ3::ui::file_browser_up_icon_construct>(c);
	return civ3::direct<civ3::ui::file_browser_up_icon_register>(c);
}
CIV3_ADAPTER(file_browser_up_icon_initialize, civ3::ui::file_browser_up_icon_initialize);
uint32_t civ3::ui::file_browser_up_icon_construct(rc::Cpu& c) { return civ3::ui::construct_icon(c, civ3::ui::up_icon); }
CIV3_ADAPTER(file_browser_up_icon_construct, civ3::ui::file_browser_up_icon_construct);
uint32_t civ3::ui::file_browser_up_icon_register(rc::Cpu& c) {
	return civ3::direct<civ3::crt::atexit>(c, civ3::Code<void()>(civ3::code_of<&civ3::ui::file_browser_up_icon_destroy>().addr));
}
CIV3_ADAPTER(file_browser_up_icon_register, civ3::ui::file_browser_up_icon_register);
uint32_t civ3::ui::file_browser_up_icon_destroy(rc::Cpu& c) { return civ3::ui::destroy_icon(c, civ3::ui::up_icon); }
CIV3_ADAPTER(file_browser_up_icon_destroy, civ3::ui::file_browser_up_icon_destroy);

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
namespace {
CIV3_GLOBAL(drawing_list_box, list_box_drawing, civ3::gaddr<civ3::ListBox>);
}

void civ3::ui::file_browser_row_icon(rc::Cpu& c, Form form, uint32_t kind, uint32_t, int32_t x, int32_t y, int32_t height) {
	if (!drawing_list_box(c)) return;
	if (const JglObject jgl = *jgl_object_ptr(c)) jgl.set_sprite_scale(c, 1, 1, 1);
	uint32_t sprite;
	switch (kind) {
	case 0: sprite = folder_icon.sprite(c).addr; break;
	case 1: sprite = file_icon.sprite(c).addr; break;
	case 2: sprite = up_icon.sprite(c).addr; break;
	default: return;
	}
	const Sprite icon(c, sprite);
	const int32_t left = folder_sprite(c).width() / 4 + x;
	const int32_t top = (height - icon.height()) / 2 + y;
	direct<engine::sprite_draw>(c, icon, form ? form.surface() : Surface(c, 0),
		static_cast<uint32_t>(left), static_cast<uint32_t>(top), Palette(c, 0));
}
CIV3_ADAPTER(file_browser_row_icon, civ3::ui::file_browser_row_icon);

// The game's file window's row callback: the browser's while the window is open.
void civ3::ui::file_window_row_icon(rc::Cpu& c, Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height) {
	if (drawing_list_box(c) && open_file_window(c))
		direct<file_browser_row_icon>(c, form, kind, row, x, y, height);
}
CIV3_ADAPTER(file_window_row_icon, civ3::ui::file_window_row_icon);

// open(_, parent, layout, flags): the browser made in `parent` (the file
// window's form) from the layout its one caller passes (0x004a034c: the
// settings word, which it keeps at file_browser_settings with the rest, and
// the list box's, the text field's, OK's and Cancel's rectangles), after
// its close: its icons read where flags has 1, its text field of up to
// 0x104 characters, its buttons with the popups' images, its list box in
// its rectangle with the row icons, and its LISTBOX. 0x10 without a parent
// or layout, a part's error, or 1 where the LISTBOX cannot be made.
uint32_t civ3::ui::file_browser_open(rc::Cpu& c, FileBrowser self, uint32_t, Window owner, FileBrowserSettings settings, uint32_t flags) {
	// The scratch surface the original constructs (and nothing uses), where
	// its frame has it; the calls go below it.
	constexpr uint32_t depth = 0x2d8;
	const uint32_t surface = Frame(c).local<uint8_t>(0x2c4).addr;
	civ3::direct_at<civ3::engine::surface_construct>(c, depth, civ3::Surface(c, surface));
	const auto done = [&](uint32_t result) {
		civ3::direct_at<civ3::engine::surface_destruct>(c, depth, civ3::Surface(c, surface));
		return result;
	};
	const uint32_t parent = owner.addr, layout = settings.addr;
	if (!layout || !parent) return done(0x10);
	direct_at<ui::file_browser_close>(c, depth, self);
	Bytes(c, the_file_browser_settings(c).addr).copy_forward(c, Bytes(c, settings.addr), sizeof(FileBrowserSettingsLayout));
	self.window() = parent;
	if (const JglObject jgl = *jgl_object_ptr(c)) jgl.set_sprite_scale_at(c, depth, 1, 1, 1);
	if (flags & FileBrowser::own_icons) {
		if (const auto error = static_cast<uint32_t>(direct_at<ui::file_browser_load_icons>(c, depth))) return done(error);
	}
	self.flags() = flags;
	Bytes(c, self.field_rect().addr).copy_forward(c, Bytes(c, settings.field().addr), sizeof(UiRectLayout));
	Bytes(c, self.list_rect().addr).copy_forward(c, Bytes(c, settings.list().addr), sizeof(UiRectLayout));
	const auto place = [](UiRect rect) -> std::array<uint32_t, 4> {
		const uint32_t left = rect.left(), top = rect.top();
		return {left, top, static_cast<uint32_t>(rect.right()) - left, static_cast<uint32_t>(rect.bottom()) - top};
	};
	const TextField field = self.field();
	const auto [fx, fy, fw, fh] = place(self.field_rect());
	direct_at<ui::text_field_create>(c, depth, field, fx, fy, fw, fh, parent, 0);
	direct_at<ui::text_field_set_limit>(c, depth, field, 0x104);
	Window(c, field.addr).open_at(c, depth, 0);
	const auto button = [&](Button button, int32_t id, UiRect rect) {
		const auto [x, y, w, h] = place(rect);
		return static_cast<uint32_t>(direct_at<ui::button_create>(c, depth, button, 0, id,
			static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w),
			static_cast<int32_t>(h), parent, 0));
	};
	const auto images = [&](Button button, uint32_t first) {
		for (uint32_t k = 0; k < 3; ++k)
			button.images()[k] = popup_images(c)[first + k].get();
	};
	if (const uint32_t error = button(self.ok_button(), -1, settings.ok())) return done(error);
	images(self.ok_button(), 0);
	const uint32_t error = button(self.cancel_button(), -2, settings.cancel());
	images(self.cancel_button(), 3);
	if (error) return done(error);
	direct_at<ui::list_box_clear>(c, depth, self.list());
	if (const uint32_t e = direct_at<ui::list_part_set_bounds_rect>(c, depth, self.list().base(), self.list_rect(), 0))
		return done(e);
	// The rows' text starts one and a half file icons in.
	self.list().base().text_indent() = file_sprite(c).width() * 3 / 2;
	self.list().row_draw() = code_of<&file_browser_row_icon>().addr;
	const uint32_t instance = (*engine::window_graphics(c)).instance_at(c, depth);
	const uint32_t hwnd = civ3::platform_at<platform::window::create>(
	    c, depth, 0u, ::source_literals::str_listbox.ptr().addr, ::civ3::source_literals::str_none.ptr().addr, 0x40000040u, 0, 0, static_cast<int32_t>(0x80000000u),
	    static_cast<int32_t>(0x80000000u), 0u, 1u, instance, 0u);
	self.hwnd() = hwnd;
	return done(hwnd ? 0 : 1);
}

CIV3_ADAPTER(file_browser_open, civ3::ui::file_browser_open);
