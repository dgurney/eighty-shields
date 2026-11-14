// The game's file window (civ3/include/civ3/ui/file_window.h): its
// constructor and window, its vtable's slots (shown, closed, the browser's
// click and OK, a key, the list's choice, the scroll bar, the paint, the
// list box's two slots), its destructor and deleting destructors, and the
// browser's destructor and deleting destructor (its vtable's slot 0).
//
// The scratch surface of the window's making is where the original's frame
// has it, the calls below the frame.

#include "civ3/override.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/file_window.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/name_list.h"

#include <cstring>

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(scroll_bar_construct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(scroll_bar_create);
CIV3_HAND_WRITTEN(scroll_bar_defaults_large);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_draw_sprite_frame);
CIV3_HAND_WRITTEN(surface_draw_text_in);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(pcx_read);
CIV3_HAND_WRITTEN(sprite_from_surface);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(window_center);
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_open);
CIV3_HAND_WRITTEN(window_close);
CIV3_HAND_WRITTEN(window_set_text_color);
CIV3_HAND_WRITTEN(window_key_down);
CIV3_HAND_WRITTEN(window_raw_key_down);
CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(debug_trace);
CIV3_HAND_WRITTEN(file_browser_open);
CIV3_HAND_WRITTEN(file_window_row_icon);
CIV3_HAND_WRITTEN(text_field_set_text);
CIV3_HAND_WRITTEN(text_field_set_limit);
CIV3_HAND_WRITTEN(text_field_destroy);
CIV3_HAND_WRITTEN(timer_destruct);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(list_part_destruct);

namespace {

namespace globals = civ3::globals;
using civ3::FileBrowser;
using civ3::FileWindow;
using civ3::gaddr;
using rc::Cpu;

uint32_t rd(const Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
void wr(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The window's parts by its offsets: the browser's OK and Cancel buttons,
// its text field (and its surface), and its list box's vbptr, whose
// vbtable gives its window (the first virtual base) and its list (the
// second).
constexpr uint32_t ok_at = 0xd08, cancel_at = 0x13dc, field_at = 0x1ab0, field_surface_at = 0x1d24, vbptr_at = 0x3458;
uint32_t list_window(const Cpu& c, uint32_t self) { return self + vbptr_at + rd(c, rd(c, self + vbptr_at) + 4); }
uint32_t list_part(const Cpu& c, uint32_t self) { return self + vbptr_at + rd(c, rd(c, self + vbptr_at) + 8); }

// A colour that the screen's RGB 565 (the JGL's slot 0xb4, asked each time)
// makes `on`, else `off`.
uint32_t by_565(Cpu& c, uint32_t on, uint32_t off) {
	return civ3::call_virtual(c, rd(c, globals::jgl), 0xb4) == 1 ? on : off;
}

// The text field's destructor as both destructors inline it, with its
// scroll bar's (`whole_last`: its last button's destructor inlined, the
// first it destroys, as the browser's has it).
void destruct_field(Cpu& c, uint32_t depth, uint32_t field, bool whole_last) {
	const civ3::Form form(c, field);
	form.window().vtable() = globals::edit_field_vtable;
	form.surface().vtable() = globals::edit_field_surface_vtable;
	civ3::method_at(c, depth, civ3_text_field_destroy, field);
	civ3::method_at(c, depth, civ3_timer_destruct, field + 0x1974);
	const civ3::ScrollBar bar(c, field + 0x574);
	bar.form().window().vtable() = globals::scroll_bar_vtable;
	bar.form().surface().vtable() = globals::scroll_bar_part_vtable;
	civ3::method_at(c, depth, civ3_scroll_bar_reset, bar.addr);
	if (whole_last) civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, depth, bar.last());
	else civ3::ui::destruct_popup_button<civ3::ui::Inline::none>(c, depth, bar.last());
	civ3::ui::destruct_popup_button<civ3::ui::Inline::none>(c, depth, bar.first());
	civ3::method_at(c, depth, civ3_form_destruct, bar.addr);
	civ3::method_at(c, depth, civ3_form_destruct, field);
}

// The browser's destructor, as its own and the window's have it.
void destruct_browser(Cpu& c, uint32_t depth, FileBrowser browser, bool own) {
	browser.vtable() = globals::file_browser_vtable;
	civ3::direct_at<civ3::ui::file_browser_close>(c, depth, browser);
	const uint32_t list = browser.list().addr;
	civ3::method_at(c, depth, civ3_list_box_destruct, list + 0x64);
	civ3::method_at(c, depth, civ3_list_part_destruct, list + civ3::ListBox::base_at);
	civ3::method_at(c, depth, civ3_form_destruct, list + 0x64);
	destruct_field(c, depth, browser.field().addr, own);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, depth, civ3::Button(c, browser.addr + FileBrowser::cancel_at));
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, depth, civ3::Button(c, browser.addr + FileBrowser::ok_at));
	const civ3::Sprite sprite(c, browser.addr + FileBrowser::sprite_at);
	sprite.vtable() = globals::sprite_vtable;
	civ3::method_at(c, depth, civ3_sprite_release, sprite.addr);
}

} // namespace

namespace civ3::ui {

FileWindow file_window_construct(Cpu& c, FileWindow self) {
	method_at(c, 0x14, civ3_form_construct, self.addr);
	direct_at<file_browser_construct>(c, 0x14, self.browser());
	method_at(c, 0x14, civ3_scroll_bar_construct, self.scroll_bar().addr);
	self.form().window().vtable() = globals::file_window_vtable;
	self.form().surface().vtable() = globals::file_window_surface_vtable;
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
	const uint32_t surface = c.esp - 0x2c4, rect = c.esp - 0x318, layout = c.esp - 0x308;
	const uint32_t s = self.addr;
	method_at(c, depth, civ3_surface_construct, surface);
	call_at(c, depth, civ3_scroll_bar_defaults_large);
	std::memset(ptr(c, self.title().addr), 0, 1);
	method_at(c, depth, civ3_window_create, s,
	          {u32((static_cast<int32_t>(rd(c, globals::screen_width)) - 0x13c) / 2), rd(c, globals::screen_height) - 0x25a, 0x156, 0x192,
	           globals::str_none, 0, globals::main_screen, 0, 0});
	method_at(c, depth, civ3_window_center, s);
	if (const uint32_t jgl = rd(c, s + 0x278)) {
		virtual_at(c, depth, jgl, 0xd0, {rect});
		method_at(c, depth, civ3_surface_draw_sprite_frame, s + Form::surface_at, {rect, globals::popup_frame});
	}
	const uint32_t ok = rd(c, globals::ok_button_sprites + 0x10), cancel = rd(c, globals::close_button_sprites + 0x10);
	const uint32_t words[17] = {0x80020, 0xe, 0x2a, 0x13f, 0x14a, 0x11, 0x14c, 0x13d, 0x160,
	                            0x110, 0x16a, ok + 0x110, 0x184, ok + 0x116, 0x16a, ok + cancel + 0x116, 0x184};
	for (uint32_t k = 0; k < 17; ++k) wr(c, layout + 4 * k, words[k]);
	method_at(c, depth, civ3_file_browser_open, self.browser().addr, {0, s, layout, 2});
	const uint32_t window = list_window(c, s);
	const uint32_t jgl = rd(c, window + Form::surface_at + 4);
	const uint32_t frame = jgl ? virtual_at(c, depth, jgl, 0xd4) : 0;
	method_at(c, depth, civ3_surface_draw_sprite_frame, window + Form::surface_at, {frame, globals::popup_frame});
	const uint32_t file = direct_at<paths::scenario_resolve>(c, depth, Scenario(c, globals::scenario),
	                                                        gaddr<const char>(globals::str_file_window_icons), true)
	                          .addr;
	method_at(c, depth, civ3_pcx_read, surface, {file, 0, 0, 0x100, 2});
	const struct {
		uint32_t sprite, x;
	} icons[] = {{globals::file_browser_up_icon, 1}, {globals::file_browser_folder_icon, 0x11}, {globals::file_browser_file_icon, 0x21}};
	for (const auto& i : icons) method_at(c, depth, civ3_sprite_from_surface, i.sprite, {surface, i.x, 1, 0x10, 0xe, 1, 1});
	const uint32_t part = list_part(c, s);
	wr(c, part + 0x38, u32(static_cast<int32_t>(rd(c, globals::file_browser_folder_icon + 0x18)) * 3 / 2));
	call_virtual(c, rd(c, globals::jgl), 0xb4);
	method_at(c, depth, civ3_window_set_text_color, list_part(c, s), {0x80000000u, 0xffffffffu, 1, 1});
	wr(c, s + 0x346c, by_565(c, 0x8000f800u, 0x80007c00u));
	wr(c, list_part(c, s) + 0x4c, 0x18);
	wr(c, list_part(c, s) + 0x50, 1);
	wr(c, list_part(c, s) + 0xb8, 0);
	wr(c, s + 0x34a0, entries::file_window_row_icon);
	wr(c, s + 0x3494, 2);
	wr(c, s + 0x3470, 0xffffffffu);
	wr(c, s + 0x3474, 0);
	wr(c, list_part(c, s) + 0x24, rd(c, list_part(c, s) + 0x24) & ~4u);
	wr(c, s + 0x33f4, by_565(c, 0x8000ffbbu, 0x80007fdbu));
	call_virtual(c, rd(c, globals::jgl), 0xb4);
	method_at(c, depth, civ3_surface_set_style0, s + field_surface_at, {0x80000000u, 0xffffffffu, 2, 2});
	method_at(c, depth, civ3_text_field_set_limit, s + field_at, {0x40});
	wr(c, s + 0x3400, by_565(c, 0x8000ad72u, 0x800056b2u));
	wr(c, s + 0x3404, by_565(c, 0x8000ad72u, 0x800056b2u));
	call_virtual(c, rd(c, globals::jgl), 0xb4);
	wr(c, s + 0x33f8, 0x80000000u);
	wr(c, s + 0x33fc, by_565(c, 0x8000b676u, 0x80005b36u));
	virtual_at(c, depth, s + field_at, 0xf0, {1});
	method_at(c, depth, civ3_surface_set_font, s + field_surface_at, {rd(c, globals::file_field_font), 0, 0, 0});
	virtual_at(c, depth, s + ok_at, 8);
	virtual_at(c, depth, s + cancel_at, 8);
	method_at(c, depth, civ3_surface_destruct, surface);
}

// Shown (its vtable's slot 4, where it is not shown already): opened, its
// buttons, scroll bar and list box's window shown and redrawn (slot 0x124)
// with the field, the browser traced, the list box's own scroll bars
// redrawn, and the window the open file window. A scratch surface is made
// and ended in the frame, as the original does.
void file_window_show(Cpu& c, FileWindow self, uint32_t) {
	constexpr uint32_t depth = 0x2c8;
	const uint32_t surface = c.esp - 0x2c4, s = self.addr;
	method_at(c, depth, civ3_surface_construct, surface);
	if (!method_at(c, depth, civ3_window_shown, s)) {
		method_at(c, depth, civ3_window_open, s, {2});
		virtual_at(c, depth, s + ok_at, 4, {0});
		virtual_at(c, depth, s + cancel_at, 4, {0});
		virtual_at(c, depth, s + 0x3b30, 4, {0});
		virtual_at(c, depth, list_window(c, s), 0x124);
		virtual_at(c, depth, s + field_at, 0x124);
		method_at(c, depth, civ3_debug_trace, self.browser().addr);
		const uint32_t window = list_window(c, s);
		for (const uint32_t at : {0x26cu, 0x270u})
			if (const uint32_t bar = rd(c, window + at)) virtual_at(c, depth, bar, 0x124);
		wr(c, globals::file_window_open, s);
	}
	method_at(c, depth, civ3_surface_destruct, surface);
}

// Closed (slot 8) where it shows: no open file window.
void file_window_hide(Cpu& c, FileWindow self) {
	if (!method_at(c, 4, civ3_window_shown, self.addr)) return;
	wr(c, globals::file_window_open, 0);
	call_method(c, civ3_window_close, self.addr);
}

// A key (slot 0x8c): Page Up, Page Down, Up and Down to the list box's
// window, the rest to the text field.
void file_window_key_down(Cpu& c, FileWindow self, uint32_t arg, uint32_t key) {
	if (key == 0x21 || key == 0x22 || key == 0x26 || key == 0x28)
		method_at(c, 4, civ3_window_raw_key_down, list_window(c, self.addr), {key});
	else
		method_at(c, 4, civ3_window_key_down, self.addr + field_at, {arg, key});
}

// The list's chosen row (its selection) put in the text field, and the
// field redrawn twice.
void file_window_chosen(Cpu& c, FileWindow self, uint32_t) {
	const uint32_t part = list_part(c, self.addr);
	const NameList list(c.mem, part + 0xc0);
	name_list_seek(c, list, static_cast<int32_t>(rd(c, part + 0xf0)));
	const uint32_t name = list.first() ? rd(c, rd(c, list.cursor() + 8) + 4) : 0;
	const uint32_t field = self.addr + field_at;
	method_at(c, 0xc, civ3_text_field_set_text, field, {name});
	wr(c, field + 0x1968, 0);
	wr(c, field + 0x196c, static_cast<uint32_t>(std::strlen(ptr(c, rd(c, field + 0x1934)))));
	virtual_at(c, 0xc, field, 0x124);
	virtual_at(c, 0xc, field, 0x124);
}

// Its scroll bar made (slot 0x20), after the JGL's rectangle of its
// surface is asked (into the frame, which nothing reads).
ScrollBar file_window_make_scroll_bar(Cpu& c, FileWindow self) {
	constexpr uint32_t depth = 0x18;
	call_at(c, depth, civ3_scroll_bar_defaults_large);
	if (const uint32_t jgl = rd(c, self.addr + 0x278)) virtual_at(c, depth, jgl, 0xd0, {c.esp - 0x10});
	method_at(c, depth, civ3_scroll_bar_create, self.scroll_bar().addr, {0x147, 0x15, 0x14, 0xd8, self.addr, 0xffffffffu, 1});
	virtual_at(c, depth, self.scroll_bar().addr, 8);
	return self.scroll_bar();
}

// The paint (slot 0x58): its title in a font of 24 in its caption's box.
void file_window_paint(Cpu& c, FileWindow self) {
	const uint32_t surface = self.addr + Form::surface_at;
	method_at(c, 8, civ3_surface_set_font, surface, {call_at(c, 8, civ3_font_get, {0x18, 0, 0}), 0, 0, 0});
	const uint32_t title = self.title().addr;
	method_at(c, 0xc, civ3_surface_draw_text_in, surface,
	          {title, 0, 4, 0x156, 0x16, static_cast<uint32_t>(std::strlen(ptr(c, title)))});
}

void file_window_destruct(Cpu& c, FileWindow self) {
	constexpr uint32_t depth = 0x2c;
	self.form().window().vtable() = globals::file_window_vtable;
	self.form().surface().vtable() = globals::file_window_surface_vtable;
	method_at(c, depth, civ3_form_reset, self.addr);
	const ScrollBar bar = self.scroll_bar();
	bar.form().window().vtable() = globals::scroll_bar_vtable;
	bar.form().surface().vtable() = globals::scroll_bar_part_vtable;
	method_at(c, depth, civ3_scroll_bar_reset, bar.addr);
	destruct_popup_button<Inline::once>(c, depth, bar.last());
	destruct_popup_button<Inline::once>(c, depth, bar.first());
	method_at(c, depth, civ3_form_destruct, bar.addr);
	destruct_browser(c, depth, self.browser(), false);
	method_at(c, depth, civ3_form_destruct, self.addr);
}

FileWindow file_window_delete(Cpu& c, FileWindow self, uint32_t flags) {
	direct_at<file_window_destruct>(c, 4, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

void file_browser_destruct(Cpu& c, FileBrowser self) { destruct_browser(c, 0x2c, self, true); }

FileBrowser file_browser_delete(Cpu& c, FileBrowser self, uint32_t flags) {
	direct_at<file_browser_destruct>(c, 4, self);
	if (flags & 1) direct<crt::operator_delete>(c, gaddr<void>(self.addr));
	return self;
}

} // namespace civ3::ui

// The thunks of its vtables: the browser's click and OK (`this` the
// browser), the list box's window's slots 0xe4 and 0xe8, and the surface
// part's deleting destructor (`this` moved back to the window).
CIV3_THISCALL(file_window_clicked, 1) {
	civ3::direct<civ3::ui::file_browser_clicked>(c, civ3::FileBrowser(c, c.ecx + 0x674), static_cast<int32_t>(A(0)));
	return c.eax;
}
CIV3_THISCALL(file_window_ok, 1) {
	civ3::direct<civ3::ui::file_browser_ok>(c, civ3::FileBrowser(c, c.ecx + 0x674), A(0));
	return c.eax;
}
CIV3_THISCALL(file_window_list_slot_e4, 0) { return civ3::call_virtual(c, list_window(c, c.ecx), 0xe4); }
CIV3_THISCALL(file_window_list_slot_e8, 0) { return civ3::call_virtual(c, list_window(c, c.ecx), 0xe8); }
CIV3_THISCALL(file_window_surface_delete, 1) {
	return civ3::direct<civ3::ui::file_window_delete>(c, civ3::FileWindow(c, c.ecx - civ3::Form::surface_at), A(0)).addr;
}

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
