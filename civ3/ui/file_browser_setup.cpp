#include "platform/lifetime.h"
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

uint32_t length(gaddr<const char> s) { return static_cast<uint32_t>(Bytes(s).str().size()); }

// strcat as the compiler inlines it.
void append(gaddr<char> to, gaddr<const char> s) { (Bytes(to) + length(to)).copy_forward(Bytes(s), length(s) + 1); }

// The longest file and folder the browser takes, without the NUL.
constexpr uint32_t path_max = 0x104;

// The browser's three icons, each a static Sprite with a bit of its own in
// the guard of their exit callbacks: a folder's, a file's and the folder
// above's, in jackal.pcx's first row from x = 1, 18 and 35.
struct Icon {
	Sprite (*sprite)();
	uint8_t bit;
};
CIV3_GLOBAL(folder_sprite, file_browser_folder_icon, Sprite);
CIV3_GLOBAL(file_sprite, file_browser_file_icon, Sprite);
CIV3_GLOBAL(up_sprite, file_browser_up_icon, Sprite);
CIV3_GLOBAL(icons_destructed, file_browser_icons_destructed, uint8_t);
CIV3_GLOBAL(popup_images, popup_button_images, gaddr<Sprite>[6]);

const Icon folder_icon{folder_sprite, 1}, file_icon{file_sprite, 2},
	up_icon{up_sprite, 4};

Sprite construct_icon(const Icon& icon) { return civ3::engine::sprite_construct(icon.sprite()); }

uint32_t destroy_icon(const Icon& icon) {
	auto guard = icons_destructed();
	const uint8_t old = guard.get();
	if (old & icon.bit) return 0u;
	guard = old | icon.bit;
	icon.sprite().vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(icon.sprite());
	return 0u;
}

} // namespace

namespace {

// What the constructor and the close leave of its strings: no file, no
// extensions, and "." to start in.
void clear_strings(FileBrowser self) {
	self.path().bytes()[0].set(0);
	self.name().bytes()[0].set(0);
	self.file().bytes()[0].set(0);
	self.extension_count() = 0;
	self.start_folder().bytes()[0].set(0);
	append(self.start_folder().ptr(), ::civ3::source_literals::str_dot.ptr());
}

} // namespace

FileBrowser file_browser_construct(FileBrowser self) {
	civ3::engine::sprite_construct(self.sprite());
	button_construct(self.ok_button());
	button_construct(self.cancel_button());
	civ3::ui::text_field_construct(self.field());
	civ3::ui::list_box_construct(self.list(), 1);
	self.vtable() = CIV3_VTABLE(file_browser_vtable);
	clear_strings(self);
	self.window() = 0;
	self.hwnd() = 0;
	return self;
}

void file_browser_close(FileBrowser self) {
	self.ok_button().control().form().window().reset();
	self.cancel_button().control().form().window().reset();
	civ3::ui::text_field_destroy(self.field());
	list_box_clear(self.list());
	clear_strings(self);
	for (const Icon* icon : {&folder_icon, &file_icon, &up_icon}) civ3::engine::sprite_release(icon->sprite());
	self.window() = 0;
	if (const uint32_t hwnd = self.hwnd()) {
		platform::window::destroy(hwnd);
		self.hwnd() = 0;
	}
}

int32_t file_browser_load_icons() {
	// The scratch surface jackal.pcx is read into, where the original's
	// frame has it; the calls go below it.
	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	const uint32_t error = civ3::engine::pcx_read(surface, ::civ3::source_literals::str_jackal_pcx.ptr(), civ3::Palette::none(), 10, 0xec, 0);
	uint32_t result = 0;
	if (error) {
		// Blank icons where the file cannot be read.
		for (const Icon* icon : {&folder_icon, &file_icon, &up_icon})
			if ((result = civ3::engine::sprite_create_screen(icon->sprite(), 16, 16))) break;
	} else {
		// 16 by 16 pixels each, from the first row at x 1, 18 and 35.
		uint32_t x = 1;
		for (const Icon* icon : {&folder_icon, &file_icon, &up_icon}) {
			if ((result = civ3::engine::sprite_from_surface(icon->sprite(), surface, x, 1, 16, 16, 1, 1)))
				break;
			x += 17;
		}
	}
	civ3::engine::surface_destruct(surface);
	return static_cast<int32_t>(result);
}

int32_t file_browser_add_extension(FileBrowser self, gaddr<const char> extension) {
	if (self.extension_count() == 4) return 1;
	if (!extension) return 0x10;
	const gaddr<char> slot = self.extension(self.extension_count());
	Bytes(slot).at<uint8_t>(0) = 0;
	if (length(extension) > FileBrowser::extension_size - 1) return 3;
	append(slot, extension);
	self.extension_count() += 1;
	return 0;
}

int32_t file_browser_set_start_folder(FileBrowser self, gaddr<const char> folder) {
	const gaddr<char> to = self.start_folder().ptr();
	if (!folder) {
		Bytes(to).at<uint8_t>(0) = 0;
		return 0;
	}
	if (length(folder) > path_max) return 3;
	Bytes(to).at<uint8_t>(0) = 0;
	append(to, folder);
	return 0;
}

int32_t file_browser_set_file(FileBrowser self, gaddr<const char> path) {
	uint8_t copy_storage[0x104]{};
	if (!path) {
		self.file().bytes()[0].set(0);
		return 0;
	}
	if (length(path) > path_max) return 3;
	// The path's copy, cut at its last '\' (but its first byte), stays where
	// the original's frame has it: its folder goes to the start folder's
	// setter, whose call goes below it.
	const gaddr<char> copy = civ3::local_view<uint8_t[0x104]>(copy_storage).ptr().as<char>();
	Bytes(copy).at<uint8_t>(0) = 0;
	append(copy, path);
	gaddr<char> slash = copy + static_cast<int32_t>(length(copy));
	while (slash != copy && Bytes(slash).at<uint8_t>(0).get() != '\\') slash -= 1;
	gaddr<char> name = copy, folder = nullptr;
	if (slash != copy) {
		Bytes(slash).at<uint8_t>(0) = 0;
		name = slash + 1;
		folder = copy;
	}
	self.file().bytes()[0].set(0);
	append(self.file().ptr(), name);
	// A drive's folder ends with its '\' again.
	if (folder && Bytes(folder + 1).at<uint8_t>(0).get() == ':') append(folder, ::civ3::source_literals::str_backslash.ptr());
	file_browser_set_start_folder(self, gaddr<const char>(folder));
	return 0;
}

bool file_browser_hides(FileBrowser self, gaddr<const char> name) {
	if (!self.extension_count()) return false;
	const auto dot = Bytes(name).str().rfind('.');
	if (dot == std::string_view::npos) return true;
	for (int32_t k = 0; k < self.extension_count(); ++k)
		if (crt::same_ignoring_case(name.as<char>() + static_cast<uint32_t>(dot), self.extension(k))) return false;
	return true;
}

uint32_t file_browser_cancel(FileBrowser self) {
	self.state() = FileBrowser::cancelled;
	return ::civ3::Window(self.window()).end_modal();
}

void file_browser_ok(FileBrowser self, uint32_t) { file_browser_accept(self); }

} // namespace civ3::ui

// The icons' static constructors, the exit callbacks they register and those
// callbacks, which release each icon once.
uint32_t civ3::ui::file_browser_folder_icon_initialize() {
	civ3::ui::file_browser_folder_icon_construct();
	return civ3::ui::file_browser_folder_icon_register();
}
civ3::Sprite civ3::ui::file_browser_folder_icon_construct() { return civ3::ui::construct_icon(civ3::ui::folder_icon); }
uint32_t civ3::ui::file_browser_folder_icon_register() {
	return platform::lifetime::on_exit(&civ3::ui::file_browser_folder_icon_destroy);
}
uint32_t civ3::ui::file_browser_folder_icon_destroy() { return civ3::ui::destroy_icon(civ3::ui::folder_icon); }
uint32_t civ3::ui::file_browser_file_icon_initialize() {
	civ3::ui::file_browser_file_icon_construct();
	return civ3::ui::file_browser_file_icon_register();
}
civ3::Sprite civ3::ui::file_browser_file_icon_construct() { return civ3::ui::construct_icon(civ3::ui::file_icon); }
uint32_t civ3::ui::file_browser_file_icon_register() {
	return platform::lifetime::on_exit(&civ3::ui::file_browser_file_icon_destroy);
}
uint32_t civ3::ui::file_browser_file_icon_destroy() { return civ3::ui::destroy_icon(civ3::ui::file_icon); }
uint32_t civ3::ui::file_browser_up_icon_initialize() {
	civ3::ui::file_browser_up_icon_construct();
	return civ3::ui::file_browser_up_icon_register();
}
civ3::Sprite civ3::ui::file_browser_up_icon_construct() { return civ3::ui::construct_icon(civ3::ui::up_icon); }
uint32_t civ3::ui::file_browser_up_icon_register() {
	return platform::lifetime::on_exit(&civ3::ui::file_browser_up_icon_destroy);
}
uint32_t civ3::ui::file_browser_up_icon_destroy() { return civ3::ui::destroy_icon(civ3::ui::up_icon); }
// row_icon(form, kind, _, x, y, height): the list box's row callback, while
// a list box draws a row: the icon of a folder (0), a file (1) or the
// folder above (2) into the form's surface, a quarter of the folder icon's
// width into the row and centred in the row's height by its own, after
// jgl's slot 0x9c.
namespace {
CIV3_GLOBAL(drawing_list_box, list_box_drawing, civ3::gaddr<civ3::ListBox>);
}

void civ3::ui::file_browser_row_icon(Form form, uint32_t kind, uint32_t, int32_t x, int32_t y, int32_t height) {
	if (!drawing_list_box()) return;
	if (const JglObject jgl = *jgl_object_ptr()) jgl.set_sprite_scale(1, 1, 1);
	Sprite sprite = Sprite::none();
	switch (kind) {
	case 0: sprite = folder_icon.sprite(); break;
	case 1: sprite = file_icon.sprite(); break;
	case 2: sprite = up_icon.sprite(); break;
	default: return;
	}
	const Sprite icon = sprite;
	const int32_t left = folder_sprite().width() / 4 + x;
	const int32_t top = (height - icon.height()) / 2 + y;
	engine::sprite_draw(icon, form ? form.surface() : Surface(0), static_cast<uint32_t>(left), static_cast<uint32_t>(top), Palette(0));
}
// The game's file window's row callback: the browser's while the window is open.
void civ3::ui::file_window_row_icon(Form form, uint32_t kind, uint32_t row, int32_t x, int32_t y, int32_t height) {
	if (drawing_list_box() && open_file_window())
		file_browser_row_icon(form, kind, row, x, y, height);
}
// open(_, parent, layout, flags): the browser made in `parent` (the file
// window's form) from the layout its one caller passes (0x004a034c: the
// settings word, which it keeps at file_browser_settings with the rest, and
// the list box's, the text field's, OK's and Cancel's rectangles), after
// its close: its icons read where flags has 1, its text field of up to
// 0x104 characters, its buttons with the popups' images, its list box in
// its rectangle with the row icons, and its LISTBOX. 0x10 without a parent
// or layout, a part's error, or 1 where the LISTBOX cannot be made.
uint32_t civ3::ui::file_browser_open(FileBrowser self, uint32_t, Window owner, FileBrowserSettings settings, uint32_t flags) {
	// The scratch surface the original constructs (and nothing uses), where
	// its frame has it; the calls go below it.
	civ3::storage_t<Surface> surface_storage{};
	const civ3::Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::engine::surface_construct(surface);
	const auto done = [&](uint32_t result) {
		civ3::engine::surface_destruct(surface);
		return result;
	};
	const Window parent = owner;
	const FileBrowserSettings layout = settings;
	if (!layout || !parent) return done(0x10);
	ui::file_browser_close(self);
	civ3::bytes_of(the_file_browser_settings()).copy_forward(civ3::bytes_of(settings), sizeof(FileBrowserSettingsLayout));
	self.window() = parent;
	if (const JglObject jgl = *jgl_object_ptr()) jgl.set_sprite_scale(1, 1, 1);
	if (flags & FileBrowser::own_icons) {
		if (const auto error = static_cast<uint32_t>(ui::file_browser_load_icons())) return done(error);
	}
	self.flags() = flags;
	civ3::bytes_of(self.field_rect()).copy_forward(civ3::bytes_of(settings.field()), sizeof(UiRectLayout));
	civ3::bytes_of(self.list_rect()).copy_forward(civ3::bytes_of(settings.list()), sizeof(UiRectLayout));
	const auto place = [](UiRect rect) -> std::array<uint32_t, 4> {
		const uint32_t left = rect.left(), top = rect.top();
		return {left, top, static_cast<uint32_t>(rect.right()) - left, static_cast<uint32_t>(rect.bottom()) - top};
	};
	const TextField field = self.field();
	const auto [fx, fy, fw, fh] = place(self.field_rect());
	ui::text_field_create(field, fx, fy, fw, fh, parent, 0);
	ui::text_field_set_limit(field, 0x104);
	field.as<Window>().open(0);
	const auto button = [&](Button button, int32_t id, UiRect rect) {
		const auto [x, y, w, h] = place(rect);
		return static_cast<uint32_t>(ui::button_create(button, nullptr, id, static_cast<int32_t>(x), static_cast<int32_t>(y), static_cast<int32_t>(w), static_cast<int32_t>(h), parent.ptr(), 0u));
	};
	const auto images = [&](Button button, uint32_t first) {
		for (uint32_t k = 0; k < 3; ++k)
			button.images()[k] = popup_images()[first + k].get();
	};
	if (const uint32_t error = button(self.ok_button(), -1, settings.ok())) return done(error);
	images(self.ok_button(), 0);
	const uint32_t error = button(self.cancel_button(), -2, settings.cancel());
	images(self.cancel_button(), 3);
	if (error) return done(error);
	ui::list_box_clear(self.list());
	if (const uint32_t e = ui::list_part_set_bounds_rect(self.list().base(), self.list_rect(), 0))
		return done(e);
	// The rows' text starts one and a half file icons in.
	self.list().base().text_indent() = file_sprite().width() * 3 / 2;
	self.list().row_draw() = code_of<&file_browser_row_icon>().as<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)>();
	const uint32_t instance = (*engine::window_graphics()).instance();
	const uint32_t hwnd = platform::window::create(0u, host_text(::source_literals::str_listbox.ptr()), host_text(::civ3::source_literals::str_none.ptr()), 0x40000040u, 0, 0, static_cast<int32_t>(0x80000000u), static_cast<int32_t>(0x80000000u), 0u, 1u, instance, nullptr);
	self.hwnd() = hwnd;
	return done(hwnd ? 0 : 1);
}

