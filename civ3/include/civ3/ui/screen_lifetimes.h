// What the screens' constructors and destructors share: the members whose
// constructors they call and whose destructors they inline, as the
// originals do, each member's own way.
#pragma once

#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"

CIV3_HAND_WRITTEN(form_construct);
CIV3_HAND_WRITTEN(form_destruct);
CIV3_HAND_WRITTEN(sprite_construct);
CIV3_HAND_WRITTEN(sprite_release);
CIV3_HAND_WRITTEN(scroll_bar_construct);
CIV3_HAND_WRITTEN(scroll_bar_reset);
CIV3_HAND_WRITTEN(radio_list_construct);
CIV3_HAND_WRITTEN(font_release);
CIV3_HAND_WRITTEN(font_construct);
CIV3_HAND_WRITTEN(operator_delete);
CIV3_HAND_WRITTEN(surface_construct);
CIV3_HAND_WRITTEN(surface_destruct);

namespace civ3::ui {

// A member's constructor, at its offset in `self`.
inline void construct_sprite(rc::Cpu& c, uint32_t at) { call_method(c, civ3_sprite_construct, at); }
inline void construct_button(rc::Cpu& c, uint32_t at) { direct<button_construct>(c, Button(c, at)); }
inline void construct_scroll_bar(rc::Cpu& c, uint32_t at) { call_method(c, civ3_scroll_bar_construct, at); }
inline void construct_table(rc::Cpu& c, uint32_t at) { direct<table_construct>(c, RegionMap(c, at)); }
inline void construct_radio_list(rc::Cpu& c, uint32_t at) { call_method(c, civ3_radio_list_construct, at, {1}); }

// A form's two vtables: its window's and its surface part's.
inline void set_form_vtables(rc::Cpu& c, uint32_t form, uint32_t window, uint32_t part) {
	const Form f(c, form);
	f.window().vtable() = window;
	f.surface().vtable() = part;
}

// The advisors' base (Advisor): its form, its word box's sprite (0x580)
// and the base's vtables.
inline void construct_advisor_base(rc::Cpu& c, uint32_t self) {
	call_method(c, civ3_form_construct, self);
	construct_sprite(c, self + 0x580);
	set_form_vtables(c, self, globals::advisor_vtable, globals::advisor_part_vtable);
}

// A sprite's destructor, inlined: its vtable put back, then its release.
inline void destruct_sprite(rc::Cpu& c, uint32_t at) {
	rc::wr32(c.mem, at, globals::sprite_vtable);
	call_method(c, civ3_sprite_release, at);
}
inline void destruct_table(rc::Cpu& c, uint32_t at) { direct<table_destruct>(c, RegionMap(c, at)); }
// A font's destructor, inlined the same way.
inline void destruct_font(rc::Cpu& c, uint32_t at) {
	rc::wr32(c.mem, at, globals::font_vtable);
	call_method(c, civ3_font_release, at);
}
// The base's destructor (advisor_destruct, 0x004fc730), inlined: the
// sprite's and the form's.
inline void destruct_advisor_base(rc::Cpu& c, uint32_t self) {
	destruct_sprite(c, self + 0x580);
	call_method(c, civ3_form_destruct, self);
}

// A button's destructor: called, or inlined (its vtables, its members' and
// its base's destructors).
inline void destruct_button(rc::Cpu& c, uint32_t at) { destruct_popup_button<Inline::none>(c, 0, Button(c, at)); }
inline void destruct_button_inline(rc::Cpu& c, uint32_t at) { destruct_popup_button<Inline::once>(c, 0, Button(c, at)); }

// A scroll bar's destructor, inlined: its vtables, its reset, its second
// button's destructor inlined and its first's called or inlined, and its
// form's.
template <bool first_inline = false>
inline void destruct_scroll_bar(rc::Cpu& c, uint32_t at) {
	const ScrollBar bar(c, at);
	set_form_vtables(c, at, globals::scroll_bar_vtable, globals::scroll_bar_part_vtable);
	call_method(c, civ3_scroll_bar_reset, at);
	destruct_button_inline(c, bar.last().addr);
	if constexpr (first_inline) destruct_button_inline(c, bar.first().addr);
	else destruct_button(c, bar.first().addr);
	call_method(c, civ3_form_destruct, at);
}

// The scalar deleting destructor (slot 0): the destructor, then the heap's
// block given back where the flags' bit 0 says.
inline uint32_t delete_with(rc::Cpu& c, rc::HostFn destruct, uint32_t self, uint32_t flags) {
	call_method(c, destruct, self);
	if (flags & 1) call(c, civ3_operator_delete, {self});
	return self;
}

} // namespace civ3::ui
