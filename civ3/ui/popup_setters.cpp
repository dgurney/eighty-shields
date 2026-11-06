// The popup's setters (docs/re/engine-controls.md, "The popup's setters"):
// its buttons' texts and tooltips, the default OK and Cancel labels, its
// title, a line of its list, the choices' row size and selection, and its
// place.
#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/popup.h"

#include <cstring>

CIV3_RECOMPILED(name_list_add);
CIV3_RECOMPILED(check_box_set_checked);
CIV3_HAND_WRITTEN(popup_set_ok_text);
CIV3_HAND_WRITTEN(popup_set_cancel_text);

namespace {

namespace crt = civ3::crt;
using civ3::Popup;

uint32_t length(const rc::Cpu& c, uint32_t s) { return static_cast<uint32_t>(std::strlen(civ3::ptr(c, s))) + 1; }

// The string at `cell` replaced by a copy of `text` from malloc: 0, 3 for no
// text, or `full` without room.
uint32_t set_copy(rc::Cpu& c, uint32_t cell, uint32_t text, uint32_t full) {
	if (!text) return 3;
	if (const uint32_t old = rc::rd32(c.mem, cell)) {
		civ3::direct<crt::free>(c, civ3::gaddr<void>(old));
		rc::wr32(c.mem, cell, 0);
	}
	const uint32_t size = length(c, text);
	const uint32_t copy = civ3::direct<crt::malloc>(c, size).addr;
	rc::wr32(c.mem, cell, copy);
	if (!copy) return full;
	std::memmove(civ3::ptr(c, copy), civ3::ptr(c, text), size);
	return 0;
}

// The same with operator new, where no text only frees the old: 0, or 4.
uint32_t set_new_copy(rc::Cpu& c, uint32_t cell, uint32_t text) {
	if (const uint32_t old = rc::rd32(c.mem, cell)) {
		civ3::direct<crt::operator_delete>(c, civ3::gaddr<void>(old));
		rc::wr32(c.mem, cell, 0);
	}
	if (!text) return 0;
	const uint32_t size = length(c, text);
	const uint32_t copy = civ3::direct<crt::operator_new>(c, size).addr;
	rc::wr32(c.mem, cell, copy);
	if (!copy) return 4;
	std::memmove(civ3::ptr(c, copy), civ3::ptr(c, text), size);
	return 0;
}

constexpr uint32_t at(uint32_t popup, uint32_t offset) { return popup + offset; }

// The choices' list part, the virtual base of the choices (+0x1468) whose
// vbtable is at +0x146c, or of their check box's (+0x14ec).
uint32_t choices_part(const rc::Cpu& c, uint32_t popup, uint32_t vbptr) {
	return popup + vbptr + rc::rd32(c.mem, rc::rd32(c.mem, popup + vbptr) + 8);
}

// A row size, half as much again on a screen 1024 or more wide for a popup
// of its own (no owner) without flag 0x400.
int32_t scaled(rc::Cpu& c, uint32_t popup, int32_t value) {
	const Popup p(c, popup);
	if (p.owner() || p.flags() & 0x400) return value;
	const uint32_t jgl = rc::rd32(c.mem, civ3::globals::jgl);
	if (!jgl || static_cast<int32_t>(civ3::call_virtual(c, jgl, 0xa8)) < 0x400) return value;
	return 3 * value / 2;
}

} // namespace

CIV3_THISCALL(popup_set_ok_button_text, 1) { return set_copy(c, at(c.ecx, 0x2120), A(0), 5); }
CIV3_THISCALL(popup_set_cancel_button_text, 1) { return set_copy(c, at(c.ecx, 0x2124), A(0), 5); }
CIV3_THISCALL(popup_set_ok_tooltip, 1) { return set_new_copy(c, at(c.ecx, 0x212c), A(0)); }
CIV3_THISCALL(popup_set_cancel_tooltip, 1) { return set_new_copy(c, at(c.ecx, 0x2128), A(0)); }
CIV3_CDECL(popup_set_ok_text) { return set_copy(c, civ3::globals::popup_ok_label, A(0), 5); }
CIV3_CDECL(popup_set_cancel_text) { return set_copy(c, civ3::globals::popup_cancel_label, A(0), 4); }
CIV3_THISCALL(popup_set_title, 1) { return set_copy(c, at(c.ecx, 0x5c8), A(0), 4); }

// A line of the list at +0x13e8, its id 0: 3 for no text, 1 if the list
// cannot add it, else 0 with the count of rows before the choices one more.
CIV3_THISCALL(popup_add_line, 1) {
	const uint32_t text = A(0);
	if (!text) return 3;
	const uint32_t list = at(c.ecx, 0x13e8);
	rc::wr32(c.mem, list + 0x1c, text);
	rc::wr32(c.mem, list + 0x20, 0);
	rc::wr32(c.mem, list + 0x24, 0);
	const uint32_t self = c.ecx;
	if (civ3::call_method(c, civ3_name_list_add, list, {0})) return 1;
	const Popup p(c, self);
	p.unknown_1384() = p.unknown_1384() + 1;
	return 0;
}

// The choices' row spacing (their list part's height) and row height (its
// width), scaled.
CIV3_THISCALL(popup_set_choice_spacing, 1) {
	const uint32_t self = c.ecx;
	const int32_t v = scaled(c, self, static_cast<int32_t>(A(0)));
	rc::wr32(c.mem, choices_part(c, self, 0x146c) + 0x34, static_cast<uint32_t>(v));
	return static_cast<uint32_t>(v);
}
CIV3_THISCALL(popup_set_choice_height, 1) {
	const uint32_t self = c.ecx;
	const int32_t v = scaled(c, self, static_cast<int32_t>(A(0)));
	rc::wr32(c.mem, choices_part(c, self, 0x146c) + 0x30, static_cast<uint32_t>(v));
	return static_cast<uint32_t>(v);
}

// Where it wants to be shown; 0x2000 keeps a coordinate.
CIV3_THISCALL(popup_set_position, 2) {
	const Popup p(c, c.ecx);
	if (A(0) != 0x2000) p.want_x() = static_cast<int32_t>(A(0));
	if (A(1) != 0x2000) rc::wr32(c.mem, at(c.ecx, 0x1fd4), A(1));
	return A(1);
}

// The check box choices' selection.
CIV3_THISCALL(popup_set_checked, 1) {
	return civ3::call_method(c, civ3_check_box_set_checked, at(c.ecx, 0x14ec), {A(0)});
}
CIV3_THISCALL(popup_checked, 0) { return rc::rd32(c.mem, choices_part(c, c.ecx, 0x14ec) + 0xf0); }

// ------------------------------------------------------------ the popups' defaults

// The popups' fonts: their text's four (the main one kept where its jgl
// font is missing) and their buttons' three. 3 without a main font.
CIV3_CDECL(popup_set_default_fonts) {
	if (!A(0)) return 3;
	if (rc::rd32(c.mem, A(0) + 4)) rc::wr32(c.mem, civ3::globals::popup_fonts, A(0));
	for (uint32_t k = 1; k < 4; ++k) rc::wr32(c.mem, civ3::globals::popup_fonts + 4 * k, A(k));
	return 0;
}
CIV3_CDECL(popup_set_heading_fonts) {
	if (!A(0)) return 3;
	if (rc::rd32(c.mem, A(0) + 4)) rc::wr32(c.mem, civ3::globals::popup_button_fonts, A(0));
	for (uint32_t k = 1; k < 3; ++k) rc::wr32(c.mem, civ3::globals::popup_button_fonts + 4 * k, A(k));
	return 0;
}

namespace {
// Text style `k` of a table of colours, shadows' colours and shadows'
// offsets of `n` styles each: (colour, shadow, dx, dy).
uint32_t set_style(rc::Cpu& c, uint32_t table, uint32_t n, uint32_t k) {
	for (uint32_t part = 0; part < 4; ++part) rc::wr32(c.mem, table + 4 * (n * part + k), A(part));
	return A(3);
}
} // namespace

CIV3_CDECL(popup_set_text_style0) { return set_style(c, civ3::globals::popup_text_styles, 4, 0); }
CIV3_CDECL(popup_set_text_style1) { return set_style(c, civ3::globals::popup_text_styles, 4, 1); }
CIV3_CDECL(popup_set_text_style2) { return set_style(c, civ3::globals::popup_text_styles, 4, 2); }
CIV3_CDECL(popup_set_text_style3) { return set_style(c, civ3::globals::popup_text_styles, 4, 3); }
CIV3_CDECL(popup_set_button_style0) { return set_style(c, civ3::globals::popup_button_styles, 3, 0); }
CIV3_CDECL(popup_set_button_style1) { return set_style(c, civ3::globals::popup_button_styles, 3, 1); }
CIV3_CDECL(popup_set_button_style2) { return set_style(c, civ3::globals::popup_button_styles, 3, 2); }

// Whether no popup is being shown (the depth's reset word is 0).
CIV3_CDECL(popup_none_shown) { return rc::rd32(c.mem, civ3::globals::popup_depth_reset) == 0; }

// The popups' defaults as the startup gives them: the engine's font, then
// "Cancel" and "OK"; and their release.
CIV3_CDECL(popup_defaults_init) {
	const uint32_t font = rc::rd32(c.mem, civ3::globals::default_font);
	rc::wr32(c.mem, civ3::globals::popup_fonts, font);
	rc::wr32(c.mem, civ3::globals::popup_button_fonts, font);
	civ3::call(c, civ3_popup_set_cancel_text, {civ3::globals::str_cancel});
	civ3::call(c, civ3_popup_set_ok_text, {civ3::globals::str_ok});
	return 0;
}
CIV3_CDECL(popup_defaults_release) {
	rc::wr32(c.mem, civ3::globals::popup_fonts, 0);
	rc::wr32(c.mem, civ3::globals::popup_button_fonts, 0);
	for (const uint32_t label : {civ3::globals::popup_ok_label, civ3::globals::popup_cancel_label}) {
		if (const uint32_t old = rc::rd32(c.mem, label)) {
			civ3::direct<crt::free>(c, civ3::gaddr<void>(old));
			rc::wr32(c.mem, label, 0);
		}
	}
	return c.eax;
}

// The popup scripts' folder, of up to 0x4f bytes: 0, or 3 for none or a
// longer one.
CIV3_CDECL(script_set_path) {
	const uint32_t path = A(0);
	if (!path) return 3;
	const uint32_t size = length(c, path);
	if (size - 1 > 0x4f) return 3;
	std::memmove(civ3::ptr(c, civ3::globals::script_path), civ3::ptr(c, path), size);
	return 0;
}

// ------------------------------------------------------------ small methods

namespace {
constexpr uint32_t movable_flag = 0x4000, fixed_flag = 0x2000000;
}
CIV3_RECOMPILED(window_hit_frame);

// Whether the popup can be dragged (no flag 0x4000), as its vtable's two
// queries give it, of two arguments and of one.
CIV3_THISCALL(popup_movable2, 2) { return Popup(c, c.ecx).flags() & movable_flag ? 0 : 1; }
CIV3_THISCALL(popup_movable1, 1) { return Popup(c, c.ecx).flags() & movable_flag ? 0 : 1; }

// The hit test of a point: nothing for a fixed popup, else the window's.
CIV3_THISCALL(popup_hit_test, 2) {
	if (Popup(c, c.ecx).flags() & fixed_flag) return 0;
	return civ3::call_method(c, civ3_window_hit_frame, c.ecx, {A(0), A(1)});
}

// Three words of its choices' (+0x14cc), and two more (+0x14e0, +0x14e4),
// which the game popup's form passes on.
CIV3_THISCALL(popup_set_choices_words, 3) {
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, c.ecx + 0x14cc + 4 * k, A(k));
	return A(2);
}
CIV3_THISCALL(popup_set_choices_word_14e0, 1) {
	rc::wr32(c.mem, c.ecx + 0x14e0, A(0));
	return A(0);
}
CIV3_THISCALL(popup_set_choices_word_14e4, 1) {
	rc::wr32(c.mem, c.ecx + 0x14e4, A(0));
	return A(0);
}

// The list part's flags 1 and 2, set or cleared.
CIV3_THISCALL(list_part_set_flag1, 1) {
	const uint32_t flags = rc::rd32(c.mem, c.ecx + 0x24);
	const uint32_t v = A(0) ? flags | 1 : flags & ~1u;
	rc::wr32(c.mem, c.ecx + 0x24, v);
	return v;
}
CIV3_THISCALL(list_part_set_flag2, 1) {
	const uint32_t flags = rc::rd32(c.mem, c.ecx + 0x24);
	const uint32_t v = A(0) ? flags | 2 : flags & ~2u;
	rc::wr32(c.mem, c.ecx + 0x24, v);
	return v;
}

// ------------------------------------------------------------ the popups' owner and factory

CIV3_HAND_WRITTEN(popup_construct);
CIV3_HAND_WRITTEN(region_map_at);

// The window the popups are shown over, its place and its size.
CIV3_CDECL(popup_set_owner) {
	for (uint32_t k = 0; k < 3; ++k) rc::wr32(c.mem, civ3::globals::popup_owner + 4 * k, A(k));
	rc::wr32(c.mem, civ3::globals::popup_owner_size, A(3));
	rc::wr32(c.mem, civ3::globals::popup_owner_size + 4, A(4));
	return A(3);
}

// A new popup of operator new, constructed, or null without room.
CIV3_CDECL(popup_new) {
	const uint32_t popup = civ3::direct<crt::operator_new>(c, Popup::size).addr;
	if (!popup) return 0;
	return civ3::call_method(c, civ3_popup_construct, popup);
}

// A click on the popup's region table (+0x1f1c): a link of detail 0 (not a
// dropdown's arrow) is chosen through the popup's slot 0xd4. The id and
// detail go to the argument slots, as the original's.
CIV3_THISCALL(popup_click_region, 2) {
	const uint32_t self = c.ecx;
	const uint32_t id = c.esp + 4, detail = c.esp + 8;
	const int32_t at = civ3::direct<civ3::ui::region_map_at>(c, civ3::RegionMap(c, self + 0x1f1c),
	                                                         static_cast<int32_t>(A(0)), static_cast<int32_t>(A(1)),
	                                                         civ3::gaddr<uint32_t>(id), civ3::gaddr<uint32_t>(detail));
	if (at == -1) return static_cast<uint32_t>(at);
	if (const uint32_t d = rc::rd32(c.mem, detail)) return d;
	return civ3::call_virtual(c, self, 0xd4, {rc::rd32(c.mem, id)});
}

// ------------------------------------------------------------ answers

CIV3_RECOMPILED(popup_choices_count);

namespace {

constexpr uint32_t choices_kind = 0x166c, answer = 0x1fd8, result = 0x5c0;
constexpr uint32_t hidden_flag = 0x100, closes_flag = 0x4000, cancel_flag = 0x40;
constexpr uint32_t kind_check_box = 1, kind_none = 0xffffffff;

// The selected choice: the check box's selection, or the list's id.
uint32_t chosen(rc::Cpu& c, uint32_t popup) {
	if (rc::rd32(c.mem, popup + choices_kind) == kind_check_box)
		return rc::rd32(c.mem, choices_part(c, popup, 0x14ec) + 0xf0);
	return static_cast<uint32_t>(civ3::direct<civ3::ui::list_box_selected_id>(
		c, civ3::ListBoxBase(c, choices_part(c, popup, 0x146c))));
}

// The popup's end: its owner's (or its own) slot 0x114, and its own 0x174
// without an owner; then its close where it closes on an answer.
void finish(rc::Cpu& c, uint32_t popup, bool redraw) {
	const uint32_t flags = Popup(c, popup).flags();
	if (!(flags & hidden_flag)) {
		if (const uint32_t owner = Popup(c, popup).owner()) {
			civ3::call_virtual(c, owner, 0x114);
		} else {
			civ3::call_virtual(c, popup, 0x114);
			if (redraw) civ3::call_virtual(c, popup, 0x174);
		}
	}
}

} // namespace

// The answer of a button (its id: -2 Cancel, -1 OK, else a choice's): the
// result the selected choice, then the answer noted and the popup ended.
CIV3_THISCALL(popup_answer, 1) {
	const uint32_t popup = c.ecx;
	rc::wr32(c.mem, popup + result, 0);
	if (civ3::call_method(c, civ3_popup_choices_count, popup + 0x1468)) rc::wr32(c.mem, popup + result, chosen(c, popup));
	const int32_t id = static_cast<int32_t>(A(0));
	if (id == -2) {
		if (Popup(c, popup).flags() & cancel_flag) {
			rc::wr32(c.mem, popup + result, 0xffffffff);
		} else {
			if (rc::rd32(c.mem, popup + choices_kind) != kind_none) return c.eax;
			rc::wr32(c.mem, popup + result, 0);
		}
		rc::wr32(c.mem, popup + answer, 0);
	} else if (id == -1) {
		rc::wr32(c.mem, popup + answer, 0);
	} else {
		rc::wr32(c.mem, popup + answer, static_cast<uint32_t>(id));
	}
	finish(c, popup, false);
	if (Popup(c, popup).flags() & closes_flag) return civ3::call_virtual(c, popup, 8);
	return c.eax;
}

// Its vtable's query of the answer: 0 for a popup that closes on one, else
// 1 with the result the selected choice (where it has choices).
CIV3_THISCALL(popup_take_answer, 1) {
	const uint32_t popup = c.ecx;
	if (Popup(c, popup).flags() & closes_flag) return 0;
	rc::wr32(c.mem, popup + result, 0);
	const uint32_t kind = rc::rd32(c.mem, popup + choices_kind);
	if (kind == kind_none || !rc::rd32(c.mem, choices_part(c, popup, 0x146c) + 0xd0)) return 1;
	rc::wr32(c.mem, popup + result, chosen(c, popup));
	return 1;
}

// The running popup's answer from outside it (a key's): its result, the
// answer 0, and its end; not for a check box's.
CIV3_CDECL(popup_answer_running) {
	const uint32_t popup = rc::rd32(c.mem, civ3::globals::popup_running);
	if (!popup) return c.eax;
	const uint32_t kind = rc::rd32(c.mem, popup + choices_kind);
	const uint32_t flags = Popup(c, popup).flags();
	if (kind == kind_check_box) return c.eax;
	if (kind != kind_none && rc::rd32(c.mem, choices_part(c, popup, 0x146c) + 0xd0))
		rc::wr32(c.mem, popup + result, chosen(c, popup));
	rc::wr32(c.mem, popup + answer, 0);
	finish(c, popup, true);
	if (flags & closes_flag) return civ3::call_virtual(c, popup, 8);
	return c.eax;
}

// ------------------------------------------------------------ the picture

CIV3_RECOMPILED(form_draw_frame_parts);
CIV3_HAND_WRITTEN(sprite_draw);

// The draw (the window's, `part`), then the popup's picture (+0x13d4)
// inside its border at its surface's top left, for the whole window (part
// 0 or -1).
CIV3_THISCALL(popup_draw_picture, 1) {
	const uint32_t popup = c.ecx;
	const int32_t part = static_cast<int32_t>(A(0));
	civ3::call_method(c, civ3_form_draw_frame_parts, popup, {A(0)});
	const uint32_t surface = rc::rd32(c.mem, popup + 0x11c);
	if (!surface || (part != -1 && part != 0)) return c.eax;
	const uint32_t picture = rc::rd32(c.mem, popup + 0x13d4);
	if (!picture) return c.eax;
	// The surface's rectangle, a local whose address its jgl surface fills.
	const civ3::UiRect rect(c, c.esp - 0x10);
	if (const uint32_t jsurface = rc::rd32(c.mem, surface + 4)) civ3::virtual_at(c, 0x18, jsurface, 0xd0, {rect.addr});
	const int32_t border = static_cast<int32_t>(rc::rd32(c.mem, popup + 0x194));
	rect.left() = rect.left() + border;
	rect.top() = rect.top() + border;
	rect.right() = rect.right() - border;
	rect.bottom() = rect.bottom() - border;
	return civ3::method_at(c, 0x18, civ3_sprite_draw, picture,
	                       {surface, static_cast<uint32_t>(rect.left().get()), static_cast<uint32_t>(rect.top().get()), 0});
}
