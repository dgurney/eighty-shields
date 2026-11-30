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
#include "civ3/ui/ui_styles.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/timer.h"
#include "civ3/engine/text.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/list_box.h"
#include "civ3/source_literals.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/edit_field.h"
#include "civ3/ui/file_browser.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/text_field.h"
#include "civ3/guest/override.h"
#include "civ3/text.h"
#include "civ3/guest/global.h"

namespace {
namespace source_literals {

CIV3_STRING(str_file_window_icons, "art\\file.pcx");

} // namespace source_literals
} // namespace

#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/state.h"
#include "civ3/game/state.h"

#include <cstring>

namespace {

using civ3::FileBrowser;
using civ3::FileWindow;

// The text field's destructor as both destructors inline it, with its
// scroll bar's (`whole_last`: its last button's destructor inlined, the
// first it destroys, as the browser's has it).
void destruct_field(civ3::TextField* field, bool whole_last) {
	civ3::Form* form = field;
	new (form) civ3::TextField;
	field->clear_field();
	civ3::engine::timer_destruct(&field->blink_timer);
	civ3::ScrollBar* bar = &field->scroll_bar;
	new (bar) civ3::ScrollBar;
	bar->reset_bar();
	if (whole_last) civ3::ui::button_destruct(&bar->last);
	else civ3::ui::button_destruct(&bar->last);
	civ3::ui::button_destruct(&bar->first);
	civ3::engine::form_destruct(bar);
	civ3::engine::form_destruct(form);
}

// The browser's destructor, as its own and the window's have it.
void destruct_browser(FileBrowser* browser, bool own) {
	browser->close();
	civ3::ListBox* list = &browser->list;
	civ3::ui::list_box_destruct(list->window());
	civ3::ui::list_part_destruct(list->base());
	civ3::engine::form_destruct(list->window());
	destruct_field(&browser->field, own);
	civ3::ui::button_destruct(&browser->cancel_button);
	civ3::ui::button_destruct(&browser->ok_button);
	civ3::Sprite* sprite = &browser->sprite;
	civ3::engine::sprite_release(sprite);
}

} // namespace

namespace civ3::ui {

FileWindow* file_window_construct(FileWindow* self) {
	civ3::engine::form_construct(static_cast<civ3::Form*>(self));
	file_browser_construct(&self->browser);
	civ3::ui::scroll_bar_construct(&self->scroll_bar);
	new (self) civ3::FileWindow;
	return self;
}

} // namespace civ3::ui

// The window over the main screen, centred, framed with the popups' frame;
// the browser opened in it with its layout (the list box's, the text
// field's, OK's and Cancel's rectangles, OK's and Cancel's widths by their
// sprites' trimmed widths) and the icons of Art\file.pcx; then its list's and
// text field's looks and its buttons shown. The frame is drawn in the
// rectangle the surface's JGL surface gives, and skip it without one (where
// the original uses an unset stack rectangle).
void civ3::FileWindow::create() {
	FileWindow* self = this;

	Surface surface_storage{};
	Surface* surface = &surface_storage;
	UiRect rect_storage{};
	UiRect* rect = &rect_storage;
	FileBrowserSettings layout_storage{};
	FileBrowserSettings* layout = &layout_storage;
	FileBrowser* browser = &self->browser;
		civ3::engine::surface_construct(surface);
	civ3::ui::scroll_bar_defaults_large();
	self->title[0] = 0;
	civ3::engine::window_create(self, (civ3::the_scenario().screen_width - 0x13c) / 2, static_cast<int32_t>(static_cast<uint32_t>(civ3::the_scenario().screen_height) - 0x25a), 0x156, 0x192, ::civ3::source_literals::str_none.ptr(), 0, static_cast<civ3::Window*>(&civ3::the_main_screen()), nullptr, nullptr);
	civ3::engine::window_center(self);
	if (engine::WindowSurface* drawing = static_cast<engine::WindowSurface*>(self->jgl_surface)) {
		drawing->get_bounds(rect);
		engine::surface_draw_sprite_frame(self, static_cast<Clip*>(rect), &the_popup_frame());
	}
	const uint32_t ok = ok_button_sprites()[0].trimmed_width;
	const uint32_t cancel = close_button_sprites()[0].trimmed_width;
	layout->flags = 0x80020;
	const auto place = [](UiRect* area, int32_t left, int32_t top, int32_t right, int32_t bottom) {
		area->left = left;
		area->top = top;
		area->right = right;
		area->bottom = bottom;
	};
	place(&layout->list, 0xe, 0x2a, 0x13f, 0x14a);
	place(&layout->field, 0x11, 0x14c, 0x13d, 0x160);
	place(&layout->ok, 0x110, 0x16a, static_cast<int32_t>(ok + 0x110), 0x184);
	place(&layout->cancel, static_cast<int32_t>(ok + 0x116), 0x16a, static_cast<int32_t>(ok + cancel + 0x116), 0x184);
	browser->open(0, self, layout, 2);
	ListBox* box = &browser->list;
	Surface* list_surface = box->window();
	JglSurface* list_drawing(list_surface->jgl_surface);
	Clip* list_frame = list_drawing ? list_drawing->bounds_rect() : nullptr;
	engine::surface_draw_sprite_frame(list_surface, list_frame, &the_popup_frame());
	char* const file = civ3::the_scenario().resolve(::source_literals::str_file_window_icons.ptr(), true)
	                          ;
	civ3::engine::pcx_read(surface, file, nullptr, 0, 0x100, 2);
	const struct {
		civ3::Sprite* sprite;
		uint32_t x;
	} icons[] = {{&file_browser_up_icon(), 1}, {&file_browser_folder_icon(), 0x11}, {&file_browser_file_icon(), 0x21}};
	for (const auto& i : icons) civ3::engine::sprite_from_surface(i.sprite, surface, static_cast<int32_t>(i.x), 1, 0x10, 0xe, 1, 1);
	browser->list.base()->text_indent = file_browser_folder_icon().width * 3 / 2;
	// The palette values use RGB555 as reported by this JGL surface.
	ui::list_set_normal_text_style(browser->list.base(), static_cast<int32_t>(0x80000000u), -1, 1, 1);
	box->unknown_18 = static_cast<int32_t>(0x80007c00u);
	browser->list.base()->unknown_4c = 0x18;
	browser->list.base()->column_count = 1;
	browser->list.base()->unknown_b8 = 0;
	box->row_draw = &ui::file_window_row_icon;
	box->unknown_40 = 2;
	box->row_color = 0xffffffffu;
	box->unknown_20 = 0;
	browser->list.base()->flags = browser->list.base()->flags & ~4u;
	TextField* field = &browser->field;
	Form* field_form = static_cast<Form*>(field);
	field->background = static_cast<int32_t>(0x80007fdbu);
	engine::surface_set_style0(field_form, 0x80000000u, 0xffffffffu, 2, 2);
	field->set_limit(0x40);
	field->frame_light = static_cast<int32_t>(0x800056b2u);
	field->frame_dark = static_cast<int32_t>(0x800056b2u);
	field->selected_text = static_cast<int32_t>(0x80000000u);
	field->selected_background = static_cast<int32_t>(0x80005b36u);
	field_form->set_focus(1);
	engine::surface_set_font(field_form, file_field_font(), nullptr, nullptr, nullptr);
	browser->ok_button.close();
	browser->cancel_button.close();
	civ3::engine::surface_destruct(surface);
}

// Shown (its vtable's slot 4, where it is not shown already): opened, its
// buttons, scroll bar and list box's window shown and redrawn (slot 0x124)
// with the field, the browser traced, the list box's own scroll bars
// redrawn, and the window the open file window. A scratch surface is made
// and ended in the frame, as the original does.
void civ3::FileWindow::show(uint32_t) {
	FileWindow* self = this;

	Surface surface_storage{};
	Surface* surface = &surface_storage;
	FileBrowser* browser = &self->browser;
	engine::surface_construct(surface);
	if (!engine::window_shown(self)) {
		ui::window_open(self, 2);
		browser->ok_button.open(0);
		browser->cancel_button.open(0);
		self->scroll_bar.open(0);
		browser->list.window()->refresh();
		browser->field.refresh();
		engine::debug_trace();
		Window* window = browser->list.window();
		for (Window* address : {window->scroll_v, window->scroll_h})
			if (Window* bar(address); bar) bar->refresh();
		open_file_window() = self;
	}
	engine::surface_destruct(surface);
}

// Closed (slot 8) where it shows: no open file window.
void civ3::FileWindow::hide() {
	FileWindow* self = this;
	if (!civ3::engine::window_shown(static_cast<civ3::Window*>(self))) return;
	open_file_window() = nullptr;
	civ3::ui::window_close(static_cast<civ3::Window*>(self));
}

// A key (slot 0x8c): Page Up, Page Down, Up and Down to the list box's
// window, the rest to the text field.
void civ3::FileWindow::on_key(uint32_t arg, uint32_t key) {
	FileWindow* self = this;
	if (key == 0x21 || key == 0x22 || key == 0x26 || key == 0x28)
		civ3::engine::window_raw_key_down(self->browser.list.window(), key);
	else
		civ3::engine::window_key_down(static_cast<Window*>(&self->browser.field), arg, key);
}

// The list's chosen row (its selection) put in the text field, and the
// field redrawn twice.
void civ3::FileWindow::chosen(uint32_t) {
	FileWindow* self = this;
	ListBoxBase* part = self->browser.list.base();
	NameList* list = &part->rows;
	list->seek(part->selected);
	int8_t* const name(list->first ? list->current()->name : 0);
	TextField* field = &self->browser.field;
	field->set_text(name);
	field->selection = 0;
	field->caret = static_cast<int32_t>(std::strlen((reinterpret_cast<char*>(field->text))));
	field->refresh();
	field->refresh();
}

// Its scroll bar made (slot 0x20), after the JGL's rectangle of its
// surface is asked (into the frame, which nothing reads).
civ3::ScrollBar* civ3::FileWindow::make_scroll_bar() {
	FileWindow* self = this;
	UiRect ui_rect_storage{};
	civ3::ui::scroll_bar_defaults_large();
	if (engine::WindowSurface* drawing = static_cast<engine::WindowSurface*>(self->jgl_surface))
		drawing->get_bounds(&ui_rect_storage);
	self->scroll_bar.create(0x147, 0x15, 0x14, 0xd8, static_cast<Window*>(self), static_cast<int32_t>(0xffffffffu), 1);
	self->scroll_bar.close();
	return &self->scroll_bar;
}

// The paint (slot 0x58): its title in a font of 24 in its caption's box.
void civ3::FileWindow::paint() {
	FileWindow* self = this;
	Surface* surface = self;
	engine::surface_set_font(surface, ui::font_get(0x18, 0), nullptr, nullptr, nullptr);
	engine::surface_draw_text_in(surface, static_cast<const char*>(self->title.ptr()), 0, 4, 0x156, 0x16, static_cast<int32_t>(self->title.size()));
}

void civ3::FileWindow::destruct() {
	FileWindow* self = this;
	new (self) civ3::FileWindow;
	civ3::engine::form_reset(static_cast<civ3::Form*>(self));
	ScrollBar* bar = &self->scroll_bar;
	new (bar) civ3::ScrollBar;
	bar->reset_bar();
	ui::button_destruct(&bar->last);
	ui::button_destruct(&bar->first);
	civ3::engine::form_destruct(bar);
	destruct_browser(&self->browser, false);
	civ3::engine::form_destruct(static_cast<civ3::Form*>(self));
}

void civ3::FileWindow::delete_instance(uint32_t a0) {
	FileWindow* self = this;
	uint32_t flags = a0;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

void civ3::FileBrowser::destruct() {
	FileBrowser* self = this;
	destruct_browser(self, true);
}

void civ3::FileBrowser::delete_with(uint32_t flags) {
	FileBrowser* self = this;
	destruct();
	if (flags & 1) crt::operator_delete(self);
}

// The thunks of its vtables: the browser's click and OK (`this` the
// browser), the list box's window's slots 0xe4 and 0xe8, and the surface
// part's deleting destructor (`this` moved back to the window).
void civ3::FileWindow::clicked(int32_t id) {
	FileWindow* self = this;
	self->browser.clicked(id);
}
void civ3::FileWindow::ok(uint32_t flags) {
	FileWindow* self = this;
	self->browser.ok_pressed(flags);
}
uint32_t civ3::FileWindow::list_slot_e4(int32_t how, int32_t value) {
	FileWindow* self = this;
	return self->browser.list.window()->scroll_tracked(how, value);
}
uint32_t civ3::FileWindow::list_slot_e8(int32_t how, int32_t value) {
	FileWindow* self = this;
	return self->browser.list.window()->scroll_moved(how, value);
}
void civ3::FileWindow::delete_owned(uint32_t a0) {
	Surface* surface = static_cast<civ3::Surface*>(this);
	static_cast<FileWindow*>(Form::from_surface(surface))->FileWindow::delete_instance(a0);
}

