// The picker's small methods (civ3/include/civ3/ui/picker.h): its parent,
// its field's and button's show and hide, the id of its current choice, its
// close, the default sprites of every picker's field and button, and its
// field's constructor and destructors.
#include "platform/guest_rect.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/picker.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/popup.h"

#include <cstring>

CIV3_HAND_WRITTEN(form_reset);
CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);

namespace {

using civ3::Picker;
using civ3::PickerField;
using civ3::Window;

// A virtual base of the sub-object whose vbptr is at `vbptr`, by the
// vbtable's entry at `entry` (4 the form, 8 the list's part).
uint32_t vbase(rc::Cpu& c, uint32_t vbptr, uint32_t entry) {
	return vbptr + rc::rd32(c.mem, rc::rd32(c.mem, vbptr) + entry);
}

// The rows of the list its choices are in: its popup's choices' where it
// has a parent, else its drop list's.
civ3::NameList rows(rc::Cpu& c, Picker p) {
	const uint32_t vbptr = p.addr + ((p.flags() & Picker::with_popup) ? Picker::popup_choices_vbptr
	                                                                   : Picker::drop_list_vbptr);
	return civ3::NameList(c, vbase(c, vbptr, 8) + Picker::part_rows);
}

// The defaults of every picker's field and button sprites, three each.
void set_defaults(rc::Cpu& c, uint32_t defaults, uint32_t from) {
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, defaults + 4 * k, rc::rd32(c.mem, from + 4 * k));
}
void free_defaults(rc::Cpu& c, uint32_t defaults) {
	for (uint32_t k = 0; k < 3; ++k) {
		const uint32_t at = defaults + 4 * k;
		if (const uint32_t sprite = rc::rd32(c.mem, at)) {
			civ3::call_virtual(c, sprite, 0, {1});
			rc::wr32(c.mem, at, 0);
		}
	}
}

PickerField field_destruct(rc::Cpu& c, PickerField f) {
	f.form().window().vtable() = civ3::globals::picker_field_vtable;
	f.form().surface().vtable() = civ3::globals::picker_field_surface_vtable;
	f.picker() = 0;
	civ3::call_method(c, civ3_form_destruct, f.addr);
	return f;
}

} // namespace

// Its popup's parent, which makes it show its choices in the popup.
CIV3_THISCALL(picker_set_parent, 1) {
	const Picker p(c, c.ecx);
	p.flags() |= Picker::with_popup;
	p.parent() = A(0);
	return A(0);
}

// Its field closed (the field's slot 8); the close's result.
CIV3_THISCALL(picker_field_close, 0) {
	return civ3::call_virtual(c, Picker(c, c.ecx).field().addr, Window::close_slot);
}

// Its field's cursor refreshed; the refresh's result.
CIV3_THISCALL(picker_field_refresh, 0) {
	return civ3::call_method(c, civ3_form_reset, Picker(c, c.ecx).field().addr);
}

// Its field's width, its jgl surface's (slot 0xd8), or 0 without one.
CIV3_THISCALL(picker_field_width, 0) {
	const uint32_t surface = Picker(c, c.ecx).field().form().surface().jgl_surface();
	return surface ? civ3::call_virtual(c, surface, 0xd8) : 0;
}

// Its choices closed: its popup or its drop list's form.
CIV3_THISCALL(picker_close, 0) {
	const Picker p(c, c.ecx);
	if (p.flags() & Picker::with_popup) civ3::call_virtual(c, p.addr + Picker::popup_at, Window::close_slot);
	else civ3::call_virtual(c, vbase(c, p.addr + Picker::drop_list_vbptr, 4), Window::close_slot);
	const uint8_t flags = p.flags() & static_cast<uint8_t>(~Picker::open);
	p.flags() = flags;
	// The original leaves the new flags in al.
	return (c.eax & ~0xffu) | flags;
}

// The id of the row its list's cursor is on, or 0 for an empty list.
CIV3_THISCALL(picker_chosen_id, 0) {
	const civ3::NameList list = rows(c, Picker(c, c.ecx));
	if (!list.first()) return 0;
	return rc::rd32(c.mem, list.cursor() + 4);
}

// The name of the row its list's cursor is on. With its popup, the
// cursor is first put back on the first row of its own id (the choices'
// list may have moved it). An empty list reads address 4, as the
// original's null item does; the game draws no picker without choices.
CIV3_THISCALL(picker_selected_text, 0) {
	const Picker p(c, c.ecx);
	const civ3::NameList list = rows(c, p);
	if (p.flags() & Picker::with_popup) {
		const uint32_t id = list.first() ? rc::rd32(c.mem, list.cursor() + 4) : 0;
		if (list.first()) {
			list.index() = 0;
			list.cursor() = list.first().get();
			for (int32_t k = 0; k < list.count() && rc::rd32(c.mem, list.cursor() + 4) != id; ++k) {
				list.index() += 1;
				list.cursor() = rc::rd32(c.mem, list.cursor() + 0xc);
			}
		}
	}
	const uint32_t item = list.first() ? rc::rd32(c.mem, list.cursor() + 8) : 0;
	return rc::rd32(c.mem, item + 4);
}

// The name of the row of `id` in its list (snippet_picker_text, the
// text snippets' choice of a picker's), the list's cursor left on it; 0
// where no row has it. The cursor is left on the first row then, or past
// the last.
CIV3_THISCALL(snippet_picker_text, 1) {
	const civ3::NameList list = rows(c, Picker(c, c.ecx));
	if (!list.first()) return 0;
	const int32_t id = static_cast<int32_t>(A(0));
	list.index() = 0;
	list.cursor() = list.first().get();
	for (int32_t k = 0; k < list.count(); ++k) {
		if (static_cast<int32_t>(rc::rd32(c.mem, list.cursor() + 4)) == id)
			return rc::rd32(c.mem, rc::rd32(c.mem, list.cursor() + 8) + 4);
		list.index() += 1;
		list.cursor() = rc::rd32(c.mem, list.cursor() + 0xc);
	}
	return 0;
}

// Its button shown and enabled, or hidden (its style's bit 8), and the
// picker's `enabled` set as `on`.
CIV3_THISCALL(picker_enable, 1) {
	const Picker p(c, c.ecx);
	const uint8_t on = static_cast<uint8_t>(A(0));
	const Window button = p.button().control().form().window();
	if (on) {
		button.style() &= ~0x8u;
		civ3::call_virtual(c, button.addr, Window::open_slot, {0});
	} else {
		button.style() |= 0x8u;
		civ3::call_virtual(c, button.addr, Window::close_slot);
	}
	p.enabled() = on;
	return c.eax;
}

CIV3_CDECL(combo_set_topbar) {
	set_defaults(c, civ3::globals::picker_field_defaults, A(0));
	return civ3::globals::picker_field_defaults + 12;
}
CIV3_CDECL(combo_free_topbar) {
	free_defaults(c, civ3::globals::picker_field_defaults);
	return c.eax;
}
CIV3_CDECL(combo_set_buttons) {
	set_defaults(c, civ3::globals::picker_button_defaults, A(0));
	return civ3::globals::picker_button_defaults + 12;
}
CIV3_CDECL(combo_free_buttons) {
	free_defaults(c, civ3::globals::picker_button_defaults);
	return c.eax;
}

// The field's constructor: the form's, then its vtables and fields.
CIV3_THISCALL(picker_field_construct, 0) {
	const PickerField f(c, c.ecx);
	civ3::call_method(c, civ3_form_construct, f.addr);
	f.form().window().vtable() = civ3::globals::picker_field_vtable;
	f.form().surface().vtable() = civ3::globals::picker_field_surface_vtable;
	f.picker() = 0;
	for (uint32_t k = 0; k < 4; ++k) f.unknown_578()[k] = 0;
	return f.addr;
}

// Its destructor: its vtables back, then the form's.
CIV3_THISCALL(picker_field_destruct, 0) {
	const PickerField f(c, c.ecx);
	field_destruct(c, f);
	return c.eax;
}

// Its deleting destructor, through the form's vtable or (`this` its
// surface's part) through the surface's.
CIV3_THISCALL(picker_field_delete, 1) {
	const PickerField f = field_destruct(c, PickerField(c, c.ecx));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(f.addr));
	return f.addr;
}
CIV3_THISCALL(picker_field_surface_delete, 1) {
	const PickerField f = field_destruct(c, PickerField(c, c.ecx - civ3::Form::surface_at));
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(f.addr));
	return f.addr;
}

// Its constructor.
CIV3_HAND_WRITTEN(popup_construct);
CIV3_HAND_WRITTEN(list_part_construct);
CIV3_HAND_WRITTEN(list_box_construct);
CIV3_HAND_WRITTEN(picker_field_construct);

namespace {

// Its drop list's vtables and the vtordisps before its virtual bases, as
// its constructor sets them.
void drop_list_vtables(rc::Cpu& c, uint32_t drop) {
	const uint32_t vbtable = rc::rd32(c.mem, drop + 4);
	const uint32_t form = rc::rd32(c.mem, vbtable + 4), part = rc::rd32(c.mem, vbtable + 8);
	rc::wr32(c.mem, drop, civ3::globals::drop_list_vtable);
	rc::wr32(c.mem, drop + 4 + form, civ3::globals::drop_list_form_vtable);
	rc::wr32(c.mem, drop + 4 + form + civ3::Form::surface_at, civ3::globals::drop_list_surface_vtable);
	rc::wr32(c.mem, drop + 4 + part, civ3::globals::drop_list_part_vtable);
	rc::wr32(c.mem, drop + form, form - 0x64);
	rc::wr32(c.mem, drop + part, part - 0x5dc);
}

// The drop list's own picker, below its form.
constexpr uint32_t drop_list_picker = 0x60;
// The popup's picker, its field's and the button's owner [guess].
constexpr uint32_t popup_picker = Picker::popup_at + 0x2134;

} // namespace

CIV3_THISCALL(picker_construct, 0) {
	const Picker p(c, c.ecx);
	const uint32_t popup = p.addr + Picker::popup_at, drop = p.addr + Picker::drop_list_at;
	civ3::call_method(c, civ3_popup_construct, popup);
	rc::wr32(c.mem, popup, civ3::globals::picker_popup_vtable);
	rc::wr32(c.mem, popup + civ3::Form::surface_at, civ3::globals::picker_popup_surface_vtable);
	rc::wr32(c.mem, p.addr + popup_picker, 0);
	civ3::call_method(c, civ3_picker_field_construct, p.field().addr);
	civ3::direct<civ3::ui::button_construct>(c, p.button());
	rc::wr32(c.mem, drop + 4, civ3::globals::drop_list_vbtable);
	civ3::call_method(c, civ3_form_construct, drop + 0x68);
	civ3::call_method(c, civ3_list_part_construct, drop + 0x5e0);
	civ3::call_method(c, civ3_list_box_construct, drop, {0});
	drop_list_vtables(c, drop);
	rc::wr32(c.mem, drop + drop_list_picker, 0);
	p.vtable() = civ3::globals::engine_picker_vtable;
	p.enabled() = 1;
	p.flags() = 0;
	for (uint32_t k = 0; k < 3; ++k) p.field_sprites()[k] = 0;
	for (uint32_t k = 0; k < 3; ++k) p.button_sprites()[k] = 0;
	p.field().picker() = p.addr;
	rc::wr32(c.mem, drop + drop_list_picker, p.addr);
	rc::wr32(c.mem, p.addr + popup_picker, p.addr);
	p.unknown_20() = 0;
	for (uint32_t k = 0; k < 3; ++k) p.unknown_08()[k] = 0;
	p.unknown_18() = 0;
	p.window() = 0;
	p.chosen() = -1;
	for (uint32_t k = 0; k < 2; ++k) p.unknown_34b4()[k] = 0;
	return p.addr;
}

// The rest of its methods: its draw, its choices' place and open, its
// sprites, its creation, its adds and choice, its field's input, its popup's
// and drop list's slot 0x74, and its destructors.
CIV3_HAND_WRITTEN(window_shown);
CIV3_HAND_WRITTEN(window_blit);
CIV3_HAND_WRITTEN(window_move);
CIV3_HAND_WRITTEN(window_set_rect);
CIV3_HAND_WRITTEN(window_set_border);
CIV3_HAND_WRITTEN(window_set_font);
CIV3_HAND_WRITTEN(window_set_cursor);
CIV3_HAND_WRITTEN(window_to_screen);
CIV3_HAND_WRITTEN(popup_set_position);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_draw_text);
CIV3_HAND_WRITTEN(surface_draw_text_in);
CIV3_HAND_WRITTEN(surface_tile_sprite);
CIV3_HAND_WRITTEN(sprite_draw);
CIV3_HAND_WRITTEN(list_box_destruct);
CIV3_HAND_WRITTEN(picker_field_destruct);
CIV3_HAND_WRITTEN(picker_close);
CIV3_HAND_WRITTEN(picker_selected_text);
CIV3_HAND_WRITTEN(picker_chosen_id);
CIV3_HAND_WRITTEN(picker_field_width);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(picker_open);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_HAND_WRITTEN(picker_draw);
CIV3_HAND_WRITTEN(picker_draw_field);
CIV3_HAND_WRITTEN(picker_place);
CIV3_HAND_WRITTEN(picker_set_field_sprites);
CIV3_HAND_WRITTEN(picker_set_button_sprites);
CIV3_HAND_WRITTEN(picker_popup_destruct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(arena_destruct);
CIV3_HAND_WRITTEN(table_destruct);
CIV3_HAND_WRITTEN(popup_choices_destruct_members);
CIV3_HAND_WRITTEN(list_part_destruct);
CIV3_HAND_WRITTEN(arena_list_destruct);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(name_list_base_destruct);
CIV3_HAND_WRITTEN(button_destruct_members);
CIV3_HAND_WRITTEN(button_base_destruct);

namespace {

using civ3::Button;
using civ3::Form;
using civ3::NameList;

// The field's surface and the width and height of its jgl surface (slots
// 0xd8 and 0xdc), 0 without one.
uint32_t field_surface(Picker p) { return p.field().addr + Form::surface_at; }
uint32_t jgl_size(rc::Cpu& c, uint32_t surface, uint32_t slot) {
	const uint32_t jgl = rc::rd32(c.mem, surface + 4);
	return jgl ? civ3::call_virtual(c, jgl, slot) : 0;
}
constexpr uint32_t width_slot = 0xd8, height_slot = 0xdc;
// A sprite's width and height.
int32_t sprite_width(rc::Cpu& c, uint32_t sprite) { return static_cast<int32_t>(rc::rd32(c.mem, sprite + 0x18)); }
int32_t sprite_height(rc::Cpu& c, uint32_t sprite) { return static_cast<int32_t>(rc::rd32(c.mem, sprite + 0x1c)); }

// The picker's colours are RGB555's: the originals ask jgl's IsRGB565 (slot
// 0xb4) for each, even for one of both formats, which answers 0
// (jgl/include/jgl/surface.h, SurfaceFormat).

// The field's text style and font, where its flags have draws_background.
// Its calls go `depth` below c.esp, under the caller's locals.
void style_field(rc::Cpu& c, Picker p, uint32_t depth = 0) {
	civ3::method_at(c, depth, civ3_surface_set_style0, field_surface(p), {0x8000001f, 0xffffffffu, 2, 2});
	civ3::method_at(c, depth, civ3_surface_set_font, field_surface(p),
	                {rc::rd32(c.mem, civ3::globals::popup_fonts + 0xc), 0, 0, 0});
}

// The list of its choices' rows: its cursor put on the first row of `id`,
// or past the last, as the list's inlined seek leaves it.
void seek(rc::Cpu& c, NameList list, int32_t id) {
	if (!list.first()) return;
	list.index() = 0;
	list.cursor() = list.first().get();
	for (int32_t k = 0; k < list.count(); ++k) {
		if (static_cast<int32_t>(rc::rd32(c.mem, list.cursor() + 4)) == id) return;
		list.index() += 1;
		list.cursor() = rc::rd32(c.mem, list.cursor() + 0xc);
	}
}

// A sprite array of three copied from `from`.
void copy_sprites(rc::Cpu& c, uint32_t to, uint32_t from) {
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, to + 4 * k, rc::rd32(c.mem, from + 4 * k));
}

// Where its sprites, its button's images and its field's own area are.
constexpr uint32_t field_sprites_at = 0x3494, button_sprites_at = 0x34a0, button_images_at = 0x654, field_area_at = 0x578;
static_assert(offsetof(civ3::PickerLayout, field_sprites) == field_sprites_at);
static_assert(offsetof(civ3::PickerLayout, button_sprites) == button_sprites_at);
static_assert(offsetof(civ3::ButtonLayout, images) == button_images_at);
static_assert(offsetof(civ3::PickerFieldLayout, unknown_578) == field_area_at);

// Its drop list's parts.
uint32_t drop_form(rc::Cpu& c, Picker p) { return vbase(c, p.addr + Picker::drop_list_vbptr, 4); }
uint32_t drop_part(rc::Cpu& c, Picker p) { return vbase(c, p.addr + Picker::drop_list_vbptr, 8); }

// The popup's flags (Popup::flags, at 0x1f80 in it).
constexpr uint32_t popup_flags = Picker::popup_at + 0x1f80;

// Its popup's destructor (0x00622010), which the picker's inlines: the
// popup base's vtables and destructor, its table, its choices' members, its
// two name lists, its sprite at 0x13a8, its two buttons, its arena and its
// form. The lists are destroyed by arena_list_destruct where `whole` is
// false, as the picker's inlined copy does, else with it inlined.
template <bool whole>
uint32_t destruct_popup(rc::Cpu& c, uint32_t popup) {
	namespace ui = civ3::ui;
	rc::wr32(c.mem, popup + 0x2134, 0);
	const Form form(c, popup);
	form.window().vtable() = civ3::globals::popup_base_vtable;
	form.surface().vtable() = civ3::globals::popup_part_base_vtable;
	civ3::direct<ui::popup_reset>(c, civ3::Popup(c, popup));
	civ3::call_method(c, civ3_table_destruct, popup + civ3::Popup::table_at);
	const uint32_t choices = popup + civ3::Popup::choices_at;
	civ3::call_method(c, civ3_popup_choices_destruct_members, choices + 0x20c);
	civ3::call_method(c, civ3_list_part_destruct, choices + 0x784);
	civ3::call_method(c, civ3_form_destruct, choices + 0x20c);
	constexpr auto how = whole ? ui::Inline::whole : ui::Inline::once;
	ui::destruct_popup_list<how>(c, 0, NameList(c, popup + civ3::Popup::texts_at));
	ui::destruct_popup_list<how>(c, 0, NameList(c, popup + civ3::Popup::name_list_13e8_at));
	rc::wr32(c.mem, popup + civ3::Popup::unknown_13a8_at, civ3::globals::sprite_vtable);
	civ3::call_method(c, civ3_sprite_release, popup + civ3::Popup::unknown_13a8_at);
	const civ3::Popup pp(c, popup);
	ui::destruct_popup_button<ui::Inline::once>(c, 0, pp.cancel_button());
	ui::destruct_popup_button<ui::Inline::once>(c, 0, pp.ok_button());
	civ3::call_method(c, civ3_arena_destruct, popup + civ3::Popup::unknown_5a4_at);
	return civ3::call_method(c, civ3_form_destruct, popup);
}

} // namespace

// Its draw (0x00621050): its chosen id from its list's cursor, its field's
// sprites, then its current choice's name in the field (at (4, 4) where
// centred, else in the field's area less the button's width), and the field
// blitted.
CIV3_THISCALL(picker_draw, 0) {
	const Picker p(c, c.ecx);
	const uint32_t text = civ3::call_method(c, civ3_picker_selected_text, p.addr);
	p.chosen() = static_cast<int32_t>(civ3::call_method(c, civ3_picker_chosen_id, p.addr));
	civ3::call_method(c, civ3_picker_draw_field, p.addr);
	if (p.flags() & Picker::draws_background) style_field(c, p);
	const civ3::Window field = p.field().form().window();
	const int32_t left = field.area_left(), top = field.area_top();
	const int32_t right = field.area_right(), bottom = field.area_bottom();
	// The button's jgl surface's rectangle (its slot 0xd4); without a
	// surface the original reads address 0.
	const uint32_t jgl = p.button().control().form().surface().jgl_surface();
	const uint32_t rect = jgl ? civ3::call_virtual(c, jgl, 0xd4) : 0;
	const int32_t end = right + static_cast<int32_t>(rc::rd32(c.mem, rect) - rc::rd32(c.mem, rect + 8));
	if (text) {
		const uint32_t length = static_cast<uint32_t>(std::strlen(civ3::ptr<const char>(c, text)));
		if (p.flags() & Picker::centred)
			civ3::call_method(c, civ3_surface_draw_text, field_surface(p), {text, 4, 4, length});
		else
			civ3::call_method(c, civ3_surface_draw_text_in, field_surface(p),
			                  {text, 0, 0, static_cast<uint32_t>(end - left), static_cast<uint32_t>(bottom - top), length});
	}
	return civ3::call_method(c, civ3_window_blit, p.field().addr);
}

// Its reset (0x00621010): drawn, its field opened, and its button where it
// is enabled. No caller reads what it leaves in eax.
CIV3_THISCALL(picker_reset, 0) {
	const Picker p(c, c.ecx);
	civ3::call_method(c, civ3_picker_draw, p.addr);
	civ3::call_virtual(c, p.field().addr, Window::open_slot, {0});
	if (p.enabled()) civ3::call_virtual(c, p.button().addr, Window::open_slot, {0});
	return c.eax;
}

// Its field's sprites drawn (0x006217f0): the defaults where it has none,
// the left end at 0, the middle tiled where the field is wider than the
// two ends, and the right end at the field's right.
CIV3_THISCALL(picker_draw_field, 0) {
	const Picker p(c, c.ecx);
	const uint32_t sprites = p.addr + field_sprites_at;
	if (!p.field_sprites()[0]) copy_sprites(c, sprites, civ3::globals::picker_field_defaults);
	const uint32_t surface = field_surface(p);
	civ3::call_method(c, civ3_sprite_draw, p.field_sprites()[0], {surface, 0, 0, 0});
	const int32_t ends = sprite_width(c, p.field_sprites()[2]) + sprite_width(c, p.field_sprites()[0]);
	if (static_cast<int32_t>(jgl_size(c, surface, width_slot)) > ends) {
		const uint32_t middle = p.field_sprites()[1];
		const int32_t h = sprite_height(c, middle);
		const uint32_t w = jgl_size(c, surface, width_slot);
		civ3::call_method(c, civ3_surface_tile_sprite, surface, {middle, 0, 0, 2, 0, w - 4, static_cast<uint32_t>(h)});
	}
	const uint32_t w = jgl_size(c, surface, width_slot);
	const uint32_t right = p.field_sprites()[2];
	return civ3::call_method(c, civ3_sprite_draw, right, {surface, w - sprite_width(c, right), 0, 0});
}

// Its field's sprites set (0x00621790) from `sprites`: the field resized
// (slot 0xc) to its width by the left end's height, then drawn.
CIV3_THISCALL(picker_set_field_sprites, 1) {
	const Picker p(c, c.ecx);
	copy_sprites(c, p.addr + field_sprites_at, A(0));
	const int32_t h = sprite_height(c, p.field_sprites()[0]);
	const uint32_t w = jgl_size(c, field_surface(p), width_slot);
	civ3::call_virtual(c, p.field().addr, 0xc, {w, static_cast<uint32_t>(h), 0, 0});
	return civ3::call_method(c, civ3_picker_draw_field, p.addr);
}

// Its button's sprites set (0x006218e0) from `sprites`: the button's
// images, the button moved to the field's right end, centred on its
// height, and drawn (slot 0x124) where the picker is enabled.
CIV3_THISCALL(picker_set_button_sprites, 1) {
	const Picker p(c, c.ecx);
	copy_sprites(c, p.addr + button_sprites_at, A(0));
	const Button button = p.button();
	for (uint32_t k = 0; k < 3; ++k) button.images()[k] = p.button_sprites()[k];
	const int32_t h = static_cast<int32_t>(jgl_size(c, field_surface(p), height_slot));
	const uint32_t first = p.button_sprites()[0];
	const int32_t bh = sprite_height(c, first);
	const int32_t w = static_cast<int32_t>(jgl_size(c, field_surface(p), width_slot));
	const uint32_t result = civ3::call_method(c, civ3_window_move, button.addr,
	                                          {static_cast<uint32_t>(w - sprite_width(c, first) - 4),
	                                           static_cast<uint32_t>((h - bh) / 2)});
	if (!p.enabled()) return result;
	return civ3::call_virtual(c, button.addr, 0x124);
}

// Its choices placed (0x00621170, `width` and `height` the button's and the
// drop list's height its creation gave): its popup under the field, on the
// screen, its right edge at the field's, or its drop list's form there, its
// list part's size, colours, border and font, and the picker drawn. 0.
CIV3_THISCALL(picker_place, 2) {
	const Picker p(c, c.ecx);
	const uint32_t width = A(0), height = A(1);
	const civ3::Window field = p.field().form().window();
	// The point the original passes on by address, its left at -4 and its
	// bottom at -8: the field's, made the screen's for the popup.
	const uint32_t at = c.esp - 8;
	rc::wr32(c.mem, at + 4, static_cast<uint32_t>(field.area_left()));
	rc::wr32(c.mem, at, static_cast<uint32_t>(field.area_bottom()));
	if (p.flags() & Picker::with_popup) {
		civ3::method_at(c, 8, civ3_window_to_screen, p.window(), {at + 4, at});
		const uint32_t left = rc::rd32(c.mem, at + 4), bottom = rc::rd32(c.mem, at);
		if (p.flags() & Picker::with_popup) {
			const uint32_t right = left + jgl_size(c, field_surface(p), width_slot);
			const uint32_t part = vbase(c, p.addr + Picker::popup_choices_vbptr, 8);
			const uint32_t own = rc::rd32(c.mem, part + 0x60);
			const uint32_t w = own ? own : rc::rd32(c.mem, part + 0x30);
			civ3::call_method(c, civ3_popup_set_position, p.addr + Picker::popup_at, {right - w, bottom});
			civ3::call_method(c, civ3_picker_draw, p.addr);
			return 0;
		}
	}
	const uint32_t left = rc::rd32(c.mem, at + 4), bottom = rc::rd32(c.mem, at);
	const uint32_t form = drop_form(c, p);
	const uint32_t below = static_cast<uint32_t>(p.unknown_18());
	civ3::call_method(c, civ3_window_move, form, {left, bottom + below});
	civ3::call_virtual(c, form, 0xc, {width, height - below, 0, 0});
	const uint32_t part = drop_part(c, p);
	rc::wr32(c.mem, part + 0x30, civ3::call_method(c, civ3_picker_field_width, p.addr));
	const Form f(c, form);
	rc::wr32(c.mem, part + 0x34, static_cast<uint32_t>(f.window().area_bottom() - f.window().area_top()));
	rc::wr32(c.mem, part + 0x24, rc::rd32(c.mem, part + 0x24) | 3);
	rc::wr32(c.mem, part + 0x48, 0);
	const uint32_t drop = p.addr + Picker::drop_list_at;
	rc::wr32(c.mem, drop + 0x40, 0);
	rc::wr32(c.mem, drop + 0x3c, 0x80006e31);
	rc::wr32(c.mem, drop + 0x38, 0x80006e31);
	rc::wr32(c.mem, drop + 0x18, 0x8000011f);
	civ3::call_method(c, civ3_window_set_border, form, {0});
	rc::wr32(c.mem, form + 0x168, 0);
	rc::wr32(c.mem, form + 0x16c, 0x80000200);
	rc::wr32(c.mem, drop + 0x1c, 0x80007fd1);
	rc::wr32(c.mem, form + 0x190, 0x80000200);
	rc::wr32(c.mem, form + 0x18c, 0x80000200);
	civ3::call_virtual(c, part, 4,
	                 {p.window(), static_cast<uint32_t>(p.unknown_08()[0]),
	                  static_cast<uint32_t>(field.area_bottom()), 0});
	if (const uint32_t font = static_cast<uint32_t>(p.unknown_34b4()[0])) civ3::call_method(c, civ3_window_set_font, part, {font, 0, 0});
	civ3::direct<civ3::ui::list_box_refresh>(c, civ3::ListBox(c, drop));
	civ3::call_method(c, civ3_picker_draw, p.addr);
	return 0;
}

// Its open (slot 0 of its vtable, 0x00621550): with its popup, its choice
// selected, its choices placed and the popup shown with the button its
// focus; else its drop list's form given its parent's focus (slot 0x130)
// and opened. Its flags get `open`; the drop list's path leaves them in al.
CIV3_THISCALL(picker_open, 0) {
	const Picker p(c, c.ecx);
	if (p.flags() & Picker::with_popup) {
		civ3::call_method(c, civ3_picker_select, p.addr, {static_cast<uint32_t>(p.chosen())});
		civ3::call_method(c, civ3_picker_place, p.addr,
		                  {static_cast<uint32_t>(p.unknown_08()[2]), static_cast<uint32_t>(p.unknown_14())});
		rc::wr32(c.mem, p.addr + popup_flags, rc::rd32(c.mem, p.addr + popup_flags) | 0x2210000);
		rc::wr32(c.mem, civ3::globals::ui_defaults + civ3::ui::window_state::modal_other, p.button().addr);
		p.flags() |= Picker::open;
		return static_cast<uint32_t>(civ3::direct<civ3::ui::popup_show>(c, civ3::Popup(c, p.addr + Picker::popup_at), 0, 0));
	}
	const uint32_t form = drop_form(c, p);
	civ3::call_virtual(c, rc::rd32(c.mem, form + 0x130), 0x130, {form});
	const uint32_t result = civ3::call_virtual(c, form, Window::open_slot, {0});
	const uint8_t flags = p.flags() | Picker::open;
	p.flags() = flags;
	return (result & ~0xffu) | flags;
}

// The open of the pickers that put it first in their vtables (0x0047d760):
// the replay screen's (replay_picker_vtable), picker_vtable's of the city's
// production done and the research's choice, and that at 0x00666e50: the
// click's sound, then the picker's own open.
CIV3_THISCALL(picker_open_with_sound, 0) {
	const uint32_t self = c.ecx;
	civ3::call(c, civ3_play_sound_effect, {0x27});
	return civ3::call_method(c, civ3_picker_open, self);
}

// The choice of `id` (0x00621610), -1 none: the cursor of its list put on
// it where its field is shown, and the picker drawn.
CIV3_THISCALL(picker_select, 1) {
	const Picker p(c, c.ecx);
	const int32_t id = static_cast<int32_t>(A(0));
	if (id == -1) return c.eax;
	p.chosen() = id;
	const uint32_t shown = civ3::call_method(c, civ3_window_shown, p.field().addr);
	if (!shown) return shown;
	seek(c, rows(c, p), id);
	return civ3::call_method(c, civ3_picker_draw, p.addr);
}

// A choice added (0x00621c50): to its popup's choices, which are first
// emptied where its popup has no choices yet (flag 2); or to its drop list,
// emptied first and given no allocation where it has no rows.
CIV3_THISCALL(picker_add, 2) {
	const Picker p(c, c.ecx);
	if (p.flags() & Picker::with_popup) {
		if (!(rc::rd32(c.mem, p.addr + popup_flags) & 2))
			civ3::direct<civ3::ui::popup_clear_choices>(c, civ3::Popup(c, p.addr + Picker::popup_at), 2, 0);
		return static_cast<uint32_t>(civ3::direct<civ3::ui::popup_add_choice>(
			c, civ3::gaddr<void>(p.addr + Picker::popup_at + civ3::Popup::choices_at), A(0),
			static_cast<int32_t>(A(1))));
	}
	const civ3::ListBox drop(c, p.addr + Picker::drop_list_at);
	if (!rc::rd32(c.mem, drop_part(c, p) + 0xd0)) {
		civ3::direct<civ3::ui::list_box_clear>(c, drop);
		civ3::direct<civ3::ui::list_part_set_allocation>(c, civ3::ListBoxBase(c, drop_part(c, p)), 0);
	}
	return static_cast<uint32_t>(civ3::direct<civ3::ui::list_box_add>(c, drop, A(0), static_cast<int32_t>(A(1)), 0));
}

// Its creation (0x00620c80): at (x, y), `width` wide and as high as its
// field's left sprite, in `parent`, with its flags (1 draws_background, 2
// with_popup, 4 centred): its field's window, style and sprites, its
// button's sprites (the defaults', or a 25 by 25 button without), its
// button made at the field's right end and closed, its choices placed, and
// its drop list's colours and border. 7 where it has no field sprite at
// all, the field's window's error, or the place's result.
CIV3_THISCALL(picker_create, 6) {
	const Picker p(c, c.ecx);
	const int32_t x = static_cast<int32_t>(A(0)), y = static_cast<int32_t>(A(1)), width = static_cast<int32_t>(A(2));
	const uint32_t height = A(3), parent = A(4);
	const uint8_t how = static_cast<uint8_t>(A(5));
	uint8_t flags = p.flags();
	flags = (how & 1) ? flags | Picker::draws_background : flags & ~Picker::draws_background;
	flags = (how & 2) ? flags | Picker::with_popup : flags & ~Picker::with_popup;
	if (how & 4) flags |= Picker::centred;
	p.flags() = flags;
	const uint32_t defaults = rc::rd32(c.mem, civ3::globals::picker_field_defaults);
	const uint32_t first = defaults ? defaults : p.field_sprites()[0];
	if (!first) return 7;
	// The field's rectangle, which the original passes on by address, 0x20
	// below its entry esp.
	const uint32_t rect = c.esp - 0x20;
	const int32_t right = x + width, bottom = y + sprite_height(c, first);
	rc::wr32(c.mem, rect, static_cast<uint32_t>(x));
	rc::wr32(c.mem, rect + 4, static_cast<uint32_t>(y));
	rc::wr32(c.mem, rect + 8, static_cast<uint32_t>(right));
	rc::wr32(c.mem, rect + 12, static_cast<uint32_t>(bottom));
	if (const uint32_t error = civ3::method_at(c, 0x20, civ3_window_set_rect, p.field().addr, {rect, 0, 0xa0, parent, 0, 0}))
		return error;
	// The calls below keep the rectangle, which it reads again.
	if (p.flags() & Picker::draws_background) style_field(c, p, 0x20);
	if (rc::rd32(c.mem, civ3::globals::picker_field_defaults))
		civ3::method_at(c, 0x20, civ3_picker_set_field_sprites, p.addr, {civ3::globals::picker_field_defaults});
	const Button button = p.button();
	// The button's size: its first sprite's, the picker's own or the
	// defaults'.
	int32_t bw = 0x19, bh = 0x19;
	uint32_t from = 0;
	if (p.button_sprites()[0]) from = p.addr + button_sprites_at;
	else if (rc::rd32(c.mem, civ3::globals::picker_button_defaults)) from = civ3::globals::picker_button_defaults;
	if (from) {
		const uint32_t sprite = rc::rd32(c.mem, from);
		bh = sprite_height(c, sprite);
		bw = static_cast<int32_t>(rc::rd32(c.mem, sprite + 0x10));
		copy_sprites(c, button.addr + button_images_at, from);
	}
	if (p.flags() & Picker::draws_background) {
		// The field's own area, from 0, less the button: the rectangle as
		// the window's setter left it, moved to 0.
		const auto at = [&](uint32_t k) { return static_cast<int32_t>(rc::rd32(c.mem, rect + 4 * k)); };
		const int32_t area[4] = {0, 0, at(2) - bw - at(0), at(3) - at(1)};
		for (uint32_t k = 0; k < 4; ++k) {
			rc::wr32(c.mem, rect + 4 * k, static_cast<uint32_t>(area[k]));
			p.field().unknown_578()[k] = area[k];
		}
	}
	const int32_t bx = static_cast<int32_t>(jgl_size(c, field_surface(p), width_slot)) - bw + 5;
	const int32_t by = (static_cast<int32_t>(jgl_size(c, field_surface(p), height_slot)) - bh) / 2;
	civ3::direct<civ3::ui::button_create>(c, button, civ3::gaddr<const char>(0), 1, bx, by, bw + 5, bh,
	                                      civ3::gaddr<void>(p.field().addr), 0);
	if (p.button_sprites()[0]) {
		civ3::call_method(c, civ3_picker_set_button_sprites, p.addr, {p.addr + button_sprites_at});
	} else if (rc::rd32(c.mem, civ3::globals::picker_button_defaults)) {
		copy_sprites(c, button.addr + button_images_at, civ3::globals::picker_button_defaults);
		civ3::call_method(c, civ3_picker_set_button_sprites, p.addr, {civ3::globals::picker_button_defaults});
	}
	civ3::call_virtual(c, button.addr, Window::close_slot);
	p.unknown_08()[0] = x;
	p.unknown_08()[1] = y;
	p.unknown_18() = bh;
	p.unknown_08()[2] = bw;
	p.unknown_14() = static_cast<int32_t>(height);
	p.window() = parent;
	const uint32_t result = civ3::call_method(c, civ3_picker_place, p.addr, {static_cast<uint32_t>(bw), height});
	if (p.flags() & Picker::with_popup) {
		const uint32_t at = p.addr + Picker::popup_at + civ3::Popup::choices_at + 8;
		rc::wr8(c.mem, at, rc::rd8(c.mem, at) | 1);
	}
	const uint32_t drop = p.addr + Picker::drop_list_at;
	rc::wr32(c.mem, drop + 0x40, 1);
	rc::wr32(c.mem, drop + 0x3c, 0x800056b2);
	rc::wr32(c.mem, drop + 0x38, 0x800056b2);
	rc::wr32(c.mem, drop + 0x18, 0x800000c5);
	const uint32_t form = drop_form(c, p);
	civ3::call_method(c, civ3_window_set_border, form, {1});
	rc::wr32(c.mem, form + 0x168, 0);
	rc::wr32(c.mem, drop + 0x1c, 0x80007eed);
	rc::wr8(c.mem, drop + 8, rc::rd8(c.mem, drop + 8) | 1);
	return result;
}

// Its field's slot 0xd4 (0x00621db0), its button's press: the button's
// state at 0x614 cleared and drawn (slot 0x124), then its choices closed
// where they are open, else opened (the picker's slot 0). 0 without a
// picker.
CIV3_THISCALL(picker_field_toggle, 1) {
	const PickerField f(c, c.ecx);
	const uint32_t owner = f.picker();
	if (!owner) return 0;
	const Picker p(c, owner);
	rc::wr32(c.mem, p.button().addr + 0x614, 0);
	civ3::call_virtual(c, p.button().addr, 0x124);
	if (p.flags() & Picker::open) return civ3::call_method(c, civ3_picker_close, p.addr);
	return civ3::call_virtual(c, p.addr, 0);
}

// Its field's press (slot 0x74, 0x00621e00) at (x, y): where the picker
// draws its background, its slot 4 with its choice where the point is in
// the field's own area (0 otherwise); else the field's slot 0xd4 with 1.
// 0 without a picker.
CIV3_THISCALL(picker_field_press, 2) {
	const PickerField f(c, c.ecx);
	const uint32_t owner = f.picker();
	if (!owner) return 0;
	const Picker p(c, owner);
	if (!(p.flags() & Picker::draws_background)) return civ3::call_virtual(c, f.addr, 0xd4, {1});
	const uint32_t area = f.addr + field_area_at;
	if (!platform::rect::contains(c, area, A(0), A(1))) return 0;
	return civ3::call_virtual(c, p.addr, 4, {static_cast<uint32_t>(p.chosen())});
}

// Its field's pointer's move (slot 0x68, 0x00621e60): where the picker
// draws its background, the arrow cursor (0x7f89) set unless it already
// has it with nothing else held (+0x208, +0x214). The original leaves the
// picker in eax where it does not, and 0 where the cursor is kept.
CIV3_THISCALL(picker_field_mouse_move, 3) {
	const PickerField f(c, c.ecx);
	const uint32_t owner = f.picker();
	if (!(Picker(c, owner).flags() & Picker::draws_background)) return owner;
	if (!rc::rd32(c.mem, f.addr + 0x214) && !rc::rd32(c.mem, f.addr + 0x208) && rc::rd32(c.mem, f.addr + 0x218) == 0x7f89)
		return 0;
	return civ3::call_method(c, civ3_window_set_cursor, f.addr, {0x7f89});
}

namespace {

// The popup's and the drop list's slot 0x74, a choice made: the picker
// drawn and its slot 8, then its choices closed (the original reads the
// picker unchecked for the close).
uint32_t chosen(rc::Cpu& c, uint32_t owner) {
	if (owner) {
		civ3::call_method(c, civ3_picker_draw, owner);
		civ3::call_virtual(c, owner, 8);
	}
	return civ3::call_method(c, civ3_picker_close, owner);
}

} // namespace

// The popup's (0x00621f40, `this` the popup) and the drop list's form's
// (0x00621f10, `this` the form, its picker 8 below; its vtable's thunk
// 0x006222b0 takes the vtordisp before the form off first).
CIV3_THISCALL(picker_popup_chosen, 2) { return chosen(c, rc::rd32(c.mem, c.ecx + 0x2134)); }
CIV3_THISCALL(drop_list_form_chosen, 2) { return chosen(c, rc::rd32(c.mem, c.ecx - 8)); }
CIV3_THISCALL(drop_list_slot_74, 2) {
	return chosen(c, rc::rd32(c.mem, c.ecx - rc::rd32(c.mem, c.ecx - 4) - 8));
}

// Its popup's destructor (0x00622010), and its deleting destructors
// through the form's vtable (0x006221d0) and the surface's (0x006221f0,
// `this` the surface part).
CIV3_THISCALL(picker_popup_destruct, 0) { return destruct_popup<true>(c, c.ecx); }
CIV3_THISCALL(picker_popup_delete, 1) {
	const uint32_t popup = c.ecx;
	civ3::call_method(c, civ3_picker_popup_destruct, popup);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(popup));
	return popup;
}
CIV3_THISCALL(picker_popup_surface_delete, 1) {
	const uint32_t popup = c.ecx - Form::surface_at;
	civ3::call_method(c, civ3_picker_popup_destruct, popup);
	if (A(0) & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(popup));
	return popup;
}

// Its destructor (0x00620a30): its field's cursor refreshed and its drop
// list emptied, then its members' destructors in the reverse of their
// construction, the drop list's, the button's and the popup's inlined.
CIV3_THISCALL(picker_destruct, 0) {
	const Picker p(c, c.ecx);
	p.vtable() = civ3::globals::engine_picker_vtable;
	civ3::call_method(c, civ3_form_reset, p.field().addr);
	const uint32_t drop = p.addr + Picker::drop_list_at, form = drop + 0x68;
	civ3::direct<civ3::ui::list_box_clear>(c, civ3::ListBox(c, drop));
	drop_list_vtables(c, drop);
	rc::wr32(c.mem, drop + drop_list_picker, 0);
	civ3::call_method(c, civ3_list_box_destruct, form - 4);
	civ3::call_method(c, civ3_list_part_destruct, drop + 0x5e0);
	civ3::call_method(c, civ3_form_destruct, form);
	civ3::ui::destruct_popup_button<civ3::ui::Inline::once>(c, 0, p.button());
	civ3::call_method(c, civ3_picker_field_destruct, p.field().addr);
	return destruct_popup<false>(c, p.addr + Picker::popup_at);
}

// The picker base's default slots after its destructor: a choice opens its
// entry's page of the Civilopedia, and a hover plays the click.
CIV3_HAND_WRITTEN(civilopedia_show_entry);
CIV3_HAND_WRITTEN(play_sound_effect);
CIV3_THISCALL(picker_show_civilopedia, 1) {
	return civ3::call_method(c, civ3_civilopedia_show_entry, civ3::globals::civilopedia, {A(0), 1});
}
CIV3_THISCALL(picker_click_sound, 0) {
	civ3::call(c, civ3_play_sound_effect, {0xf});
	return c.eax;
}
