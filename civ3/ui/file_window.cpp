// The game's file window (civ3/include/civ3/ui/file_window.h): its
// constructor and window, its vtable's slots (shown, closed, the browser's
// click and OK, a key, the list's choice, the scroll bar, the paint, the
// list box's two slots), its destructor and deleting destructors, and the
// browser's destructor and deleting destructor (its vtable's slot 0).
//
// The scratch surface of the window's making is where the original's frame
// has it, the calls below the frame.

#include "civ3/engine/debug_trace.h"
#include "civ3/engine/window_graphics.h"
#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/native/frame_draw.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/engine/native/timer.h"
#include "civ3/engine/native/window_create.h"
#include "civ3/engine/native/text_flow.h"
#include "civ3/engine/native/window_input.h"
#include "civ3/engine/native/window_manager.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/list_box.h"
#include "civ3/source_literals.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/native/edit_field.h"
#include "civ3/ui/native/file_browser_setup.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/frame.h"

namespace {
namespace source_literals {

CIV3_STRING(str_file_window_icons, "art\\file.pcx");

} // namespace source_literals
} // namespace

#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/name_list.h"

#include <cstring>


namespace {

CIV3_GLOBAL(close_button_sprites_art, close_button_sprites, civ3::embed<civ3::Sprite>[3]);
CIV3_GLOBAL(file_browser_file_icon_art, file_browser_file_icon, civ3::Sprite);
CIV3_GLOBAL(file_browser_folder_icon_art, file_browser_folder_icon, civ3::Sprite);
CIV3_GLOBAL(file_browser_up_icon_art, file_browser_up_icon, civ3::Sprite);
CIV3_GLOBAL(ok_button_sprites_art, ok_button_sprites, civ3::embed<civ3::Sprite>[3]);

CIV3_GLOBAL(popup_border, popup_frame, civ3::SurfaceFrame);

using civ3::FileBrowser;
using civ3::FileWindow;
using civ3::gaddr;
using rc::Cpu;

CIV3_GLOBAL(file_field_font, file_field_font, gaddr<civ3::DrawingFont>);

// The text field's destructor as both destructors inline it, with its
// scroll bar's (`whole_last`: its last button's destructor inlined, the
// first it destroys, as the browser's has it).
void destruct_field(Cpu& c, uint32_t depth, civ3::TextField field, bool whole_last) {
	const civ3::Form form = field.form();
	form.window().vtable() = CIV3_VTABLE(edit_field_vtable);
	form.surface().vtable() = CIV3_VTABLE(edit_field_surface_vtable);
	civ3::direct_at<civ3::ui::text_field_destroy>(c, depth, field);
	civ3::direct_at<civ3::engine::timer_destruct>(c, depth, field.blink_timer());
	const civ3::ScrollBar bar = field.scroll_bar();
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::direct_at<civ3::ui::scroll_bar_reset>(c, depth, bar);
	if (whole_last) civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, depth, bar.last());
	else civ3::ui::destruct_popup_button<civ3::ui::Inline::none>(c, depth, bar.last());
	civ3::ui::destruct_popup_button<civ3::ui::Inline::none>(c, depth, bar.first());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, bar.form());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, form);
}

// The browser's destructor, as its own and the window's have it.
void destruct_browser(Cpu& c, uint32_t depth, FileBrowser browser, bool own) {
	browser.vtable() = CIV3_VTABLE(file_browser_vtable);
	civ3::direct_at<civ3::ui::file_browser_close>(c, depth, browser);
	const civ3::ListBox list = browser.list();
	civ3::direct_at<civ3::ui::list_box_destruct>(c, depth, list.standalone_form());
	civ3::direct_at<civ3::ui::list_part_destruct>(c, depth, list.standalone_part());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, list.standalone_form());
	destruct_field(c, depth, browser.field(), own);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, depth, browser.cancel_button());
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, depth, browser.ok_button());
	const civ3::Sprite sprite = browser.sprite();
	sprite.vtable() = CIV3_VTABLE(sprite_vtable);
	civ3::direct_at<civ3::engine::sprite_release>(c, depth, sprite);
}

} // namespace

namespace civ3::ui {

FileWindow file_window_construct(Cpu& c, FileWindow self) {
	civ3::direct_at<civ3::engine::form_construct>(c, 0x14, self.as<civ3::Form>());
	direct_at<file_browser_construct>(c, 0x14, self.browser());
	civ3::direct_at<civ3::ui::scroll_bar_construct>(c, 0x14, self.scroll_bar());
	self.form().window().vtable() = CIV3_VTABLE(file_window_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(file_window_surface_vtable);
	return self;
}

// The window over the main screen, centred, framed with the popups' frame;
// the browser opened in it with its layout (the list box's, the text
// field's, OK's and Cancel's rectangles, OK's and Cancel's widths by their
// sprites' trimmed widths) and the icons of Art\file.pcx; then its list's and
// text field's looks and its buttons shown. The frame is drawn in the
// rectangle the surface's JGL surface gives, and not without one, where the
// original's rectangle is what its stack held (docs/re/departures.md, "The
// file window's frame without a JGL surface").
void file_window_create(Cpu& c, FileWindow self) {
	constexpr uint32_t depth = 0x328;

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	civ3::storage_t<UiRect> rect_storage{};
	const UiRect rect = civ3::local_view<UiRect>(rect_storage);
	civ3::storage_t<FileBrowserSettings> layout_storage{};
	const FileBrowserSettings layout = civ3::local_view<FileBrowserSettings>(layout_storage);
	const FileBrowser browser = self.browser();
		civ3::direct_at<civ3::engine::surface_construct>(c, depth, surface);
	civ3::direct_at<civ3::ui::scroll_bar_defaults_large>(c, depth);
	self.title().bytes()[0] = 0;
	civ3::direct_at<civ3::engine::window_create>(c, depth, self.form(),
		(civ3::the_scenario(c).screen_width().get() - 0x13c) / 2,
		static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario(c).screen_height().get()) - 0x25a), 0x156,
		0x192, ::civ3::source_literals::str_none.ptr(), 0, civ3::the_main_screen(c).as<civ3::Window>(),
		civ3::Window(c, 0), civ3::engine::WindowFrameMetrics(c, 0));
	civ3::direct_at<civ3::engine::window_center>(c, depth, self.form().window());
	if (const engine::WindowSurface drawing = self.form().surface().jgl_surface()->as<engine::WindowSurface>()) {
		drawing.get_bounds_at(c, depth, rect);
		direct_at<engine::surface_draw_sprite_frame>(c, depth, self.form().surface(), rect.as<Clip>(), popup_border(c));
	}
	const uint32_t ok = ok_button_sprites_art(c)[0].trimmed_width();
	const uint32_t cancel = close_button_sprites_art(c)[0].trimmed_width();
	layout.flags() = 0x80020;
	const auto place = [](UiRect area, int32_t left, int32_t top, int32_t right, int32_t bottom) {
		area.left() = left;
		area.top() = top;
		area.right() = right;
		area.bottom() = bottom;
	};
	place(layout.list(), 0xe, 0x2a, 0x13f, 0x14a);
	place(layout.field(), 0x11, 0x14c, 0x13d, 0x160);
	place(layout.ok(), 0x110, 0x16a, static_cast<int32_t>(ok + 0x110), 0x184);
	place(layout.cancel(), static_cast<int32_t>(ok + 0x116), 0x16a, static_cast<int32_t>(ok + cancel + 0x116), 0x184);
	direct_at<ui::file_browser_open>(c, depth, browser, 0, self.form().window(), layout, 2);
	const ListBox box = browser.list();
	const Surface list_surface = box.window().surface();
	const JglSurface list_drawing(c, list_surface.jgl_surface());
	const Clip list_frame = list_drawing ? list_drawing.bounds_at(c, depth) : Clip(c, 0);
	direct_at<engine::surface_draw_sprite_frame>(c, depth, list_surface, list_frame, popup_border(c));
	const gaddr<char> file = direct_at<paths::scenario_resolve>(c, depth, civ3::the_scenario(c),
	                                                        ::source_literals::str_file_window_icons.ptr().as<const char>(), true)
	                          ;
	civ3::direct_at<civ3::engine::pcx_read>(c, depth, surface, file, civ3::Palette::none(c), 0, 0x100, 2);
	const struct {
		civ3::Sprite sprite;
		uint32_t x;
	} icons[] = {{file_browser_up_icon_art(c), 1}, {file_browser_folder_icon_art(c), 0x11}, {file_browser_file_icon_art(c), 0x21}};
	for (const auto& i : icons) civ3::direct_at<civ3::engine::sprite_from_surface>(c, depth,
		i.sprite, surface, static_cast<int32_t>(i.x), 1, 0x10, 0xe, 1, 1);
	browser.list().base().text_indent() = file_browser_folder_icon_art(c).width() * 3 / 2;
	// The palette values use RGB555 as reported by this JGL surface.
	direct_at<ui::list_set_normal_text_style>(c, depth, browser.list().base(), static_cast<int32_t>(0x80000000u), -1, 1, 1);
	box.unknown_18() = static_cast<int32_t>(0x80007c00u);
	browser.list().base().unknown_4c() = 0x18;
	browser.list().base().column_count() = 1;
	browser.list().base().unknown_b8() = 0;
	box.row_draw() = code_of<&file_window_row_icon>().as<void(Form, int32_t, int32_t, int32_t, int32_t, int32_t)>();
	box.unknown_40() = 2;
	box.row_color() = 0xffffffffu;
	box.unknown_20() = 0;
	browser.list().base().flags() = browser.list().base().flags() & ~4u;
	const TextField field = browser.field();
	const Form field_form = field.as<Form>();
	field.background() = static_cast<int32_t>(0x80007fdbu);
	direct_at<engine::surface_set_style0>(c, depth, field_form.surface(), 0x80000000u, 0xffffffffu, 2, 2);
	direct_at<ui::text_field_set_limit>(c, depth, field, 0x40);
	field.frame_light() = static_cast<int32_t>(0x800056b2u);
	field.frame_dark() = static_cast<int32_t>(0x800056b2u);
	field.selected_text() = static_cast<int32_t>(0x80000000u);
	field.selected_background() = static_cast<int32_t>(0x80005b36u);
	field_form.window().set_focus_at(c, depth, 1);
	direct_at<engine::surface_set_font>(c, depth, field_form.surface(), *file_field_font(c),
		DrawingFont(c, 0), DrawingFont(c, 0), DrawingFont(c, 0));
	browser.ok_button().control().form().window().close_at(c, depth);
	browser.cancel_button().control().form().window().close_at(c, depth);
	civ3::direct_at<civ3::engine::surface_destruct>(c, depth, surface);
}

// Shown (its vtable's slot 4, where it is not shown already): opened, its
// buttons, scroll bar and list box's window shown and redrawn (slot 0x124)
// with the field, the browser traced, the list box's own scroll bars
// redrawn, and the window the open file window. A scratch surface is made
// and ended in the frame, as the original does.
void file_window_show(Cpu& c, FileWindow self, uint32_t) {
	constexpr uint32_t depth = 0x2c8;

	civ3::storage_t<Surface> surface_storage{};
	const Surface surface = civ3::local_view<Surface>(surface_storage);
	const FileBrowser browser = self.browser();
	direct_at<engine::surface_construct>(c, depth, surface);
	if (!direct_at<engine::window_shown>(c, depth, self.form().window())) {
		direct_at<ui::window_open>(c, depth, self.form().window(), 2);
		browser.ok_button().control().form().window().open_at(c, depth, 0);
		browser.cancel_button().control().form().window().open_at(c, depth, 0);
		self.scroll_bar().form().window().open_at(c, depth, 0);
		browser.list().window().window().refresh_at(c, depth);
		browser.field().redraw_field_at(c, depth);
		direct_at<engine::debug_trace>(c, depth);
		const Window window = browser.list().window().window();
		for (const gaddr<Window> address : {window.scroll_v().get(), window.scroll_h().get()})
			if (const Window bar(c, address); bar) bar.refresh_at(c, depth);
		open_file_window(c) = self;
	}
	direct_at<engine::surface_destruct>(c, depth, surface);
}

// Closed (slot 8) where it shows: no open file window.
void file_window_hide(Cpu& c, FileWindow self) {
	if (!civ3::direct_at<civ3::engine::window_shown>(c, 4, self.as<civ3::Window>())) return;
	open_file_window(c) = nullptr;
	civ3::direct<civ3::ui::window_close>(c, self.as<civ3::Window>());
}

// A key (slot 0x8c): Page Up, Page Down, Up and Down to the list box's
// window, the rest to the text field.
void file_window_key_down(Cpu& c, FileWindow self, uint32_t arg, uint32_t key) {
	if (key == 0x21 || key == 0x22 || key == 0x26 || key == 0x28)
		civ3::direct_at<civ3::engine::window_raw_key_down>(c, 4, self.browser().list().window().window(), key);
	else
		civ3::direct_at<civ3::engine::window_key_down>(c, 4, self.browser().field().as<Window>(), arg, key);
}

// The list's chosen row (its selection) put in the text field, and the
// field redrawn twice.
void file_window_chosen(Cpu& c, FileWindow self, uint32_t) {
	const ListBoxBase part = self.browser().list().base();
	const NameList list = part.rows();
	name_list_seek(c, list, part.selected());
	const gaddr<int8_t> name(list.first() ? list.current().name().get() : 0);
	const TextField field = self.browser().field();
	direct_at<ui::text_field_set_text>(c, 0xc, field, name);
	field.selection() = 0;
	field.caret() = static_cast<int32_t>(Bytes(field.text()).str().size());
	field.redraw_field_at(c, 0xc);
	field.redraw_field_at(c, 0xc);
}

// Its scroll bar made (slot 0x20), after the JGL's rectangle of its
// surface is asked (into the frame, which nothing reads).
ScrollBar file_window_make_scroll_bar(Cpu& c, FileWindow self) {
	civ3::storage_t<UiRect> ui_rect_storage{};
	constexpr uint32_t depth = 0x18;
	civ3::direct_at<civ3::ui::scroll_bar_defaults_large>(c, depth);
	if (const engine::WindowSurface drawing = self.form().surface().jgl_surface()->as<engine::WindowSurface>())
		drawing.get_bounds_at(c, depth, civ3::local_view<UiRect>(ui_rect_storage));
	civ3::direct_at<civ3::ui::scroll_bar_create>(c, depth, self.scroll_bar(), 0x147, 0x15,
		0x14, 0xd8, self.as<Window>().ptr(), static_cast<int32_t>(0xffffffffu), 1);
	self.scroll_bar().form().window().close_at(c, depth);
	return self.scroll_bar();
}

// The paint (slot 0x58): its title in a font of 24 in its caption's box.
void file_window_paint(Cpu& c, FileWindow self) {
	const Surface surface = self.form().surface();
	direct_at<engine::surface_set_font>(c, 8, surface, ui::font_get_at(c, 8, 0x18, 0, 0), DrawingFont(c, 0),
		DrawingFont(c, 0), DrawingFont(c, 0));
	const Bytes title = civ3::bytes_of(self.title());
	direct_at<engine::surface_draw_text_in>(c, 0xc, surface, title.ptr<const char>(),
		0, 4, 0x156, 0x16, static_cast<int32_t>(title.str().size()));
}

void file_window_destruct(Cpu& c, FileWindow self) {
	constexpr uint32_t depth = 0x2c;
	self.form().window().vtable() = CIV3_VTABLE(file_window_vtable);
	self.form().surface().vtable() = CIV3_VTABLE(file_window_surface_vtable);
	civ3::direct_at<civ3::engine::form_reset>(c, depth, self.as<civ3::Form>());
	const ScrollBar bar = self.scroll_bar();
	bar.form().window().vtable() = CIV3_VTABLE(scroll_bar_vtable);
	bar.form().surface().vtable() = CIV3_VTABLE(scroll_bar_part_vtable);
	civ3::direct_at<civ3::ui::scroll_bar_reset>(c, depth, bar);
	destruct_popup_button<Inline::once>(c, depth, bar.last());
	destruct_popup_button<Inline::once>(c, depth, bar.first());
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, bar.form());
	destruct_browser(c, depth, self.browser(), false);
	civ3::direct_at<civ3::engine::form_destruct>(c, depth, self.as<civ3::Form>());
}

FileWindow file_window_delete(Cpu& c, FileWindow self, uint32_t flags) {
	direct_at<file_window_destruct>(c, 4, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

void file_browser_destruct(Cpu& c, FileBrowser self) { destruct_browser(c, 0x2c, self, true); }

FileBrowser file_browser_delete(Cpu& c, FileBrowser self, uint32_t flags) {
	direct_at<file_browser_destruct>(c, 4, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

} // namespace civ3::ui

// The thunks of its vtables: the browser's click and OK (`this` the
// browser), the list box's window's slots 0xe4 and 0xe8, and the surface
// part's deleting destructor (`this` moved back to the window).
void civ3::ui::file_window_clicked(rc::Cpu& c, FileWindow self, int32_t id) {
	civ3::direct<civ3::ui::file_browser_clicked>(c, self.browser(), id);
}
void civ3::ui::file_window_ok(rc::Cpu& c, FileWindow self, uint32_t flags) {
	civ3::direct<civ3::ui::file_browser_ok>(c, self.browser(), flags);
}
uint32_t civ3::ui::file_window_list_slot_e4(rc::Cpu& c, FileWindow self, int32_t how, int32_t value) {
	return self.browser().list().window().window().scroll_tracked(c, how, value);
}
uint32_t civ3::ui::file_window_list_slot_e8(rc::Cpu& c, FileWindow self, int32_t how, int32_t value) {
	return self.browser().list().window().window().scroll(c, how, value);
}
civ3::FileWindow civ3::ui::file_window_surface_delete(rc::Cpu& c, Surface surface, uint32_t flags) {
	return civ3::direct<civ3::ui::file_window_delete>(c, Form::from_surface(surface).as<FileWindow>(), flags);
}

CIV3_ADAPTER(file_window_clicked, civ3::ui::file_window_clicked);
CIV3_ADAPTER(file_window_ok, civ3::ui::file_window_ok);
CIV3_ADAPTER(file_window_list_slot_e4, civ3::ui::file_window_list_slot_e4);
CIV3_ADAPTER(file_window_list_slot_e8, civ3::ui::file_window_list_slot_e8);
CIV3_ADAPTER(file_window_surface_delete, civ3::ui::file_window_surface_delete);

CIV3_ADAPTER(file_window_construct, civ3::ui::file_window_construct);
CIV3_ADAPTER(file_window_create, civ3::ui::file_window_create);
CIV3_ADAPTER(file_window_show, civ3::ui::file_window_show);
CIV3_ADAPTER(file_window_hide, civ3::ui::file_window_hide);
CIV3_ADAPTER(file_window_key_down, civ3::ui::file_window_key_down);
CIV3_ADAPTER(file_window_chosen, civ3::ui::file_window_chosen);
CIV3_ADAPTER(file_window_make_scroll_bar, civ3::ui::file_window_make_scroll_bar);
CIV3_ADAPTER(file_window_paint, civ3::ui::file_window_paint);
CIV3_ADAPTER(file_window_destruct, civ3::ui::file_window_destruct);
CIV3_ADAPTER(file_window_delete, civ3::ui::file_window_delete);
CIV3_ADAPTER(file_browser_destruct, civ3::ui::file_browser_destruct);
CIV3_ADAPTER(file_browser_delete, civ3::ui::file_browser_delete);
