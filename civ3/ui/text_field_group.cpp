// The text field group (docs/re/engine-controls.md, "The text field
// group"): the popup's script's choice of kind 4, up to ten labelled edit
// fields. It derives virtually from the form and the list part: its vbptr
// at 0 (vbtable 0x00671f80), the form at its +0x8c and the list's part at
// +0x604 where it is the most derived class. The list part's rows are the
// fields' names; its cells' measures place the fields, a column of rows by
// a row of columns. Here are its constructor, its reset and destructor, its
// rows' add, its layout, its fields' making and its paint.
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/list_part.h"
#include "civ3/ui/name_list.h"
#include "civ3/ui/text_field.h"

#include <climits>
#include <cstring>

CIV3_HAND_WRITTEN(popup_part_construct);
CIV3_HAND_WRITTEN(window_create);
CIV3_HAND_WRITTEN(surface_set_style0);
CIV3_HAND_WRITTEN(surface_set_style_braces);
CIV3_HAND_WRITTEN(surface_set_style_brackets);
CIV3_HAND_WRITTEN(surface_set_font);
CIV3_HAND_WRITTEN(surface_text_width);
CIV3_HAND_WRITTEN(surface_line_height);
CIV3_HAND_WRITTEN(surface_copy_area);
CIV3_HAND_WRITTEN(surface_draw_text_left_in_rect);
CIV3_HAND_WRITTEN(text_field_set_limit);
CIV3_HAND_WRITTEN(text_field_reset);
CIV3_HAND_WRITTEN(text_field_layout);
CIV3_HAND_WRITTEN(text_field_construct);
CIV3_HAND_WRITTEN(text_field_create);
CIV3_RECOMPILED(name_list_add);

namespace {

// Its fields (edit fields of the heap), their labels (blocks of the heap)
// and their limits, ten each; the widest name and label, from its layout.
constexpr uint32_t fields_at = 0x4, labels_at = 0x2c, limits_at = 0x54, count = 10;
constexpr uint32_t widest_name = 0x7c, widest_label = 0x80, default_limit = 10;
// The edit field's size.
constexpr uint32_t field_size = 0x19a4;

// Its virtual bases, by its vbtable: the form and the list part.
uint32_t form_of(rc::Cpu& c, uint32_t self) { return self + rc::rd32(c.mem, rc::rd32(c.mem, self) + 4); }
uint32_t part_of(rc::Cpu& c, uint32_t self) { return self + rc::rd32(c.mem, rc::rd32(c.mem, self) + 8); }
uint32_t surface_of(rc::Cpu& c, uint32_t self) { return form_of(c, self) + civ3::Form::surface_at; }

uint32_t field(rc::Cpu& c, uint32_t self, uint32_t k) { return rc::rd32(c.mem, self + fields_at + 4 * k); }
int32_t part_word(rc::Cpu& c, uint32_t part, uint32_t at) { return static_cast<int32_t>(rc::rd32(c.mem, part + at)); }
uint32_t u(int32_t v) { return static_cast<uint32_t>(v); }

// Its vtables and the vtordisps before its virtual bases.
void set_vtables(rc::Cpu& c, uint32_t self) {
	const uint32_t vbtable = rc::rd32(c.mem, self);
	const uint32_t form = rc::rd32(c.mem, vbtable + 4), part = rc::rd32(c.mem, vbtable + 8);
	rc::wr32(c.mem, self + form, civ3::globals::text_field_group_form_vtable);
	rc::wr32(c.mem, self + form + civ3::Form::surface_at, civ3::globals::text_field_group_surface_vtable);
	rc::wr32(c.mem, self + part, civ3::globals::text_field_group_part_vtable);
	rc::wr32(c.mem, self + form - 4, form - 0x8c);
	rc::wr32(c.mem, self + part - 4, part - 0x604);
}

// The surface's text styles and fonts from the list part's: its normal,
// braced and bracketed styles (each four words, a word apart) and its three
// fonts.
void style(rc::Cpu& c, uint32_t surface, uint32_t part) {
	const auto w = [&](uint32_t at) { return rc::rd32(c.mem, part + at); };
	civ3::call_method(c, civ3_surface_set_style0, surface, {w(0x80), w(0x8c), w(0x98), w(0xa4)});
	civ3::call_method(c, civ3_surface_set_style_braces, surface, {w(0x84), w(0x90), w(0x9c), w(0xa8)});
	civ3::call_method(c, civ3_surface_set_style_brackets, surface, {w(0x88), w(0x94), w(0xa0), w(0xac)});
	civ3::call_method(c, civ3_surface_set_font, surface, {w(0x74), w(0x78), w(0x7c), 0});
}

// The rows' list's cursor put on the last row (the list's inlined seek of
// index count - 1, a step back from the first): on the first where it has
// none.
void seek_last(rc::Cpu& c, civ3::NameList list) {
	const int32_t n = list.count();
	if (n < 0) return;
	list.cursor() = list.first().get();
	if (n < 1) return;
	list.cursor() = rc::rd32(c.mem, list.cursor() + 0x10);
	list.index() = n - 1;
}

// The next row's name: the cursor moved on (back to the first after the
// last), and its item's name, read as the original does where the list has
// no first row (address 4); 0 without a cursor.
uint32_t next_name(rc::Cpu& c, civ3::NameList list) {
	const uint32_t first = list.first().get();
	if (first) {
		list.cursor() = rc::rd32(c.mem, list.cursor() + 0xc);
		list.index() += 1;
		if (list.index() == list.count()) list.index() = 0;
	}
	if (!list.cursor()) return 0;
	const uint32_t item = first ? rc::rd32(c.mem, list.cursor() + 8) : 0;
	return rc::rd32(c.mem, item + 4);
}

int32_t divide(rc::Cpu& c, int32_t a, int32_t b) {
	if (b == 0 || (a == INT_MIN && b == -1)) civ3::divide_error(c, "text_field_layout");
	return a / b;
}

} // namespace

// Its constructor (0x0061f460): where it is the most derived class (its
// argument), its vbptr and its virtual bases; then its vtables, no fields
// or labels, the limits 10 and its +0x84 from 0x00cc37b8.
CIV3_THISCALL(text_field_base_construct, 1) {
	const uint32_t self = c.ecx;
	if (A(0)) {
		rc::wr32(c.mem, self, civ3::globals::text_field_group_vbtable);
		civ3::call_method(c, civ3_popup_part_construct, self + 0x8c);
		civ3::direct<civ3::ui::list_part_construct>(c, civ3::ListBoxBase(c, self + 0x604));
	}
	set_vtables(c, self);
	for (uint32_t k = 0; k < count; ++k) {
		rc::wr32(c.mem, self + fields_at + 4 * k, 0);
		rc::wr32(c.mem, self + labels_at + 4 * k, 0);
		rc::wr32(c.mem, self + limits_at + 4 * k, default_limit);
	}
	rc::wr32(c.mem, self + 0x84, rc::rd32(c.mem, civ3::globals::text_field_group_default_84));
	return self;
}

// Its reset (0x0061f5b0): each field deleted (its slot 0 with 1) and its
// limit back to 10, each label freed, its +0x84 again, and the list part
// reset.
CIV3_THISCALL(text_field_reset, 0) {
	const uint32_t self = c.ecx;
	for (uint32_t k = 0; k < count; ++k) {
		if (const uint32_t f = field(c, self, k)) {
			civ3::call_virtual(c, f, 0, {1});
			rc::wr32(c.mem, self + fields_at + 4 * k, 0);
			rc::wr32(c.mem, self + limits_at + 4 * k, default_limit);
		}
		if (const uint32_t label = rc::rd32(c.mem, self + labels_at + 4 * k)) {
			civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(label));
			rc::wr32(c.mem, self + labels_at + 4 * k, 0);
		}
	}
	rc::wr32(c.mem, self + 0x84, rc::rd32(c.mem, civ3::globals::text_field_group_default_84));
	civ3::direct<civ3::ui::list_part_reset>(c, civ3::ListBoxBase(c, part_of(c, self)));
	return c.eax;
}

// Its form part's destructor (0x0061f540, `this` the form): its vtables
// again, then the reset.
CIV3_THISCALL(popup_1670_destruct, 0) {
	const uint32_t self = c.ecx - 0x8c;
	set_vtables(c, self);
	return civ3::call_method(c, civ3_text_field_reset, self);
}

// A field added (0x0061faa0): `name` its row's name, `label` its label (a
// copy of the heap's, or the old one kept without), `limit` its limit; 1
// where it has ten, 4 where the label's block or the row is not had, else
// 0.
CIV3_THISCALL(text_field_init, 3) {
	const uint32_t self = c.ecx, name = A(0), label = A(1), limit = A(2);
	const uint32_t part = part_of(c, self);
	const civ3::NameList list(c, part + 0xc0);
	const int32_t n = list.count();
	if (n == static_cast<int32_t>(count)) return 1;
	const uint32_t slot = self + labels_at + 4 * u(n);
	if (label) {
		if (const uint32_t old = rc::rd32(c.mem, slot)) civ3::direct<civ3::crt::free>(c, civ3::gaddr<void>(old));
		const uint32_t size = static_cast<uint32_t>(std::strlen(civ3::ptr(c, label))) + 1;
		const uint32_t copy = civ3::direct<civ3::crt::malloc>(c, size).addr;
		rc::wr32(c.mem, slot, copy);
		if (!copy) return 4;
		// An strcat onto the emptied block: the label measured again after.
		rc::wr8(c.mem, copy, 0);
		civ3::copy_forward(c, copy, label, static_cast<uint32_t>(std::strlen(civ3::ptr(c, label))) + 1);
	}
	list.name().set(name);
	list.unknown_20() = 0;
	list.tag() = 0;
	if (civ3::call_method(c, civ3_name_list_add, list.addr, {u(n)})) return 4;
	rc::wr32(c.mem, self + limits_at + 4 * u(n), limit);
	return 0;
}

// Its layout (0x0061fc60): 7 without rows. Its surface gets the list
// part's styles and fonts; its columns are its rows, at most its +0x54;
// the widest name and label (the label's with the part's gap on each side,
// 10 at least) give its cells' width, a line and the gap their height; its
// size then gives the cells' count across and down, or the cells its size.
CIV3_THISCALL(text_field_layout, 0) {
	const uint32_t self = c.ecx, part = part_of(c, self);
	const civ3::NameList list(c, part + 0xc0);
	if (!list.count()) return 7;
	const uint32_t surface = surface_of(c, self);
	style(c, surface, part);
	const auto w = [&](uint32_t at) { return part_word(c, part, at); };
	const auto set = [&](uint32_t at, int32_t v) { rc::wr32(c.mem, part + at, u(v)); };
	set(0x5c, w(0xd0) < w(0x54) ? w(0xd0) : w(0x54));
	seek_last(c, list);
	rc::wr32(c.mem, self + widest_name, 0);
	rc::wr32(c.mem, self + widest_label, 0);
	const int32_t n = list.count();
	for (int32_t k = 0; k < n; ++k) {
		const uint32_t name = next_name(c, list);
		const int32_t width = static_cast<int32_t>(civ3::call_method(c, civ3_surface_text_width, surface, {name}));
		if (width > static_cast<int32_t>(rc::rd32(c.mem, self + widest_name))) rc::wr32(c.mem, self + widest_name, u(width));
		const uint32_t label = rc::rd32(c.mem, self + labels_at + 4 * u(k));
		const int32_t lw = static_cast<int32_t>(civ3::call_method(c, civ3_surface_text_width, surface, {label}));
		if (lw > static_cast<int32_t>(rc::rd32(c.mem, self + widest_label)))
			rc::wr32(c.mem, self + widest_label, u(lw + 2 * w(0x44)));
	}
	const int32_t widest = static_cast<int32_t>(rc::rd32(c.mem, self + widest_label));
	rc::wr32(c.mem, self + widest_label, u(widest > 10 ? widest : 10));
	set(0x68, w(0x38) + 2 * (w(0x48) + w(0x44)) + static_cast<int32_t>(rc::rd32(c.mem, self + widest_label)) +
	              static_cast<int32_t>(rc::rd32(c.mem, self + widest_name)));
	set(0x6c, static_cast<int32_t>(civ3::call_method(c, civ3_surface_line_height, surface)) + w(0x48));
	if ((rc::rd8(c.mem, part + 0x24) & 2) && w(0x30)) {
		set(0x60, w(0x30));
		set(0x58, divide(c, w(0x30), w(0x68)));
	} else {
		const int32_t cells = w(0x68) * w(0x50);
		set(0x60, w(0x30) > cells ? w(0x30) : cells);
		set(0x68, divide(c, w(0x60), w(0x50)));
		set(0x58, w(0x50));
	}
	if ((rc::rd8(c.mem, part + 0x24) & 1) && w(0x34)) {
		set(0x64, w(0x34));
		set(0x5c, divide(c, w(0x34), w(0x6c)));
		return 0;
	}
	set(0x64, w(0x6c) * w(0x5c) + w(0x48));
	return 0;
}

// Its fields made (0x0061f610, `this` the list part; a parent, x, y,
// flags): 3 without a parent. It is laid out, its window made at (x, y) of
// the list part's size, in the parent (with the box flag 0x100000 unless the
// parent has 0x1000), and its surface styled; then, cell by cell, a column
// down a row of them across, each old field deleted and an edit field made
// in the cell right of its label's width (the edit field's text styled and
// its font the part's, its limit and its label's text, its colours from the
// part's, its caret at its text's end, drawn and opened). The window's
// error, 4 where a field is not had, a field's creation's error, or 0.
CIV3_THISCALL(text_field_make, 4) {
	const uint32_t self = c.ecx - 0x604, parent = A(0), x = A(1), y = A(2);
	uint32_t flags = A(3);
	if (!parent) return 3;
	civ3::call_method(c, civ3_text_field_layout, self);
	const uint32_t part = part_of(c, self), form = form_of(c, self);
	const auto w = [&](uint32_t at) { return part_word(c, part, at); };
	rc::wr32(c.mem, part + 0x28, x);
	rc::wr32(c.mem, part + 0x2c, y);
	if (!(rc::rd32(c.mem, parent + 0x9c) & 0x1000)) flags |= 0x100000;
	if (const uint32_t error = civ3::call_method(c, civ3_window_create, form,
	                                             {x, y, u(w(0x60)), u(w(0x64)), 0, flags, parent, 0, 0}))
		return error;
	style(c, form + civ3::Form::surface_at, part);
	const int32_t label = static_cast<int32_t>(rc::rd32(c.mem, self + 0x7c));
	const int32_t gap = w(0x48);
	const int32_t left0 = w(0x38) + 2 * gap + label, right0 = w(0x38) + w(0x68);
	const int32_t top0 = gap >> 1, bottom0 = w(0x6c) - gap + (gap >> 1);
	uint32_t k = 0;
	for (int32_t r = 0; r < w(0x58); ++r) {
		const int32_t across = w(0x68) * r;
		const int32_t left = left0 + across, right = right0 + across;
		int32_t top = top0, bottom = bottom0;
		for (int32_t col = 0; col < w(0x5c); ++col, ++k) {
			const uint32_t slot = self + fields_at + 4 * k;
			if (const uint32_t old = rc::rd32(c.mem, slot)) civ3::call_virtual(c, old, 0, {1});
			uint32_t f = civ3::direct<civ3::crt::operator_new>(c, field_size).addr;
			if (f) f = civ3::call_method(c, civ3_text_field_construct, f);
			rc::wr32(c.mem, slot, f);
			if (!f) return 4;
			if (const uint32_t error = civ3::call_method(c, civ3_text_field_create, f,
			                                             {u(left), u(top), u(right - left), u(bottom - top), form, 1}))
				return error;
			if (rc::rd32(c.mem, part + 0x24) & 0x1000) rc::wr32(c.mem, f + 0x1964, rc::rd32(c.mem, f + 0x1964) | 2);
			const uint32_t surface = f + civ3::Form::surface_at;
			civ3::call_method(c, civ3_surface_set_style0, surface,
			                  {u(w(0x80)), u(w(0x8c)), u(w(0x98)), u(w(0xa4))});
			civ3::call_method(c, civ3_surface_set_font, surface, {u(w(0x74)), u(w(0x78)), u(w(0x7c)), 0});
			civ3::call_method(c, civ3_text_field_set_limit, f, {rc::rd32(c.mem, slot + limits_at - fields_at)});
			civ3::direct<civ3::ui::text_field_set_text>(c, civ3::TextField(c, f),
			                                            civ3::gaddr<int8_t>(rc::rd32(c.mem, slot + labels_at - fields_at)));
			rc::wr32(c.mem, f + 0x1944, u(w(0x70)));
			rc::wr32(c.mem, f + 0x1950, u(w(0xb0)));
			rc::wr32(c.mem, f + 0x1954, u(w(0xb4)));
			rc::wr32(c.mem, f + 0x1958, u(w(0xb8)));
			rc::wr32(c.mem, f + 0x195c, u(w(0x44)));
			const civ3::TextField t(c, f);
			t.selection() = 0;
			t.caret() = static_cast<int32_t>(std::strlen(civ3::ptr(c, t.text().get())));
			civ3::call_virtual(c, f, civ3::TextField::redraw);
			civ3::call_virtual(c, f, civ3::Window::open, {0});
			top += w(0x6c);
			bottom += w(0x6c);
		}
	}
	return 0;
}

// Its paint (0x0061ff50, `this` the form): nothing without a parent.
// The parent becomes engine_dispatch_window, the parent's surface is copied
// under the group's window, and each cell's name is drawn left in the cell
// before its field.
CIV3_THISCALL(text_field_paint, 0) {
	const uint32_t self = c.ecx - 0x8c;
	const uint32_t form = form_of(c, self), part = part_of(c, self);
	const uint32_t parent = rc::rd32(c.mem, form + 0x130);
	if (!parent) return c.eax;
	rc::wr32(c.mem, civ3::globals::engine_dispatch_window, parent);
	const uint32_t surface = form + civ3::Form::surface_at;
	const uint32_t jgl = rc::rd32(c.mem, surface + 4);
	const uint32_t h = jgl ? civ3::call_virtual(c, jgl, 0xdc) : 0;
	const uint32_t wd = jgl ? civ3::call_virtual(c, jgl, 0xd8) : 0;
	civ3::call_method(c, civ3_surface_copy_area, parent + civ3::Form::surface_at,
	                  {surface, rc::rd32(c.mem, part + 0x28), rc::rd32(c.mem, part + 0x2c), 0, 0, wd, h});
	const auto w = [&](uint32_t at) { return part_word(c, part, at); };
	const int32_t left0 = w(0x38) + w(0x44), right0 = w(0x68) + left0;
	const int32_t top0 = w(0x48) >> 1, bottom0 = w(0x6c) - w(0x48) + top0;
	const civ3::NameList list(c, part + 0xc0);
	seek_last(c, list);
	// The cell's rectangle, which the original passes on by address, 0x20
	// below its entry esp.
	const civ3::UiRect rect(c, c.esp - 0x20);
	for (int32_t r = 0; r < w(0x58); ++r) {
		const int32_t across = w(0x68) * r;
		rect.left() = left0 + across;
		rect.top() = top0;
		rect.right() = right0 + across;
		rect.bottom() = bottom0;
		for (int32_t col = 0; col < w(0x5c); ++col) {
			if (const uint32_t name = next_name(c, list)) {
				const uint32_t length = static_cast<uint32_t>(std::strlen(civ3::ptr(c, name)));
				civ3::method_at(c, 0x20, civ3_surface_draw_text_left_in_rect, surface, {name, rect.addr, length});
			}
			rect.top() = rect.top() + w(0x6c);
			rect.bottom() = rect.bottom() + w(0x6c);
		}
	}
	return c.eax;
}
