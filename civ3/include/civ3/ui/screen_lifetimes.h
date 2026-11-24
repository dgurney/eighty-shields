// What the screens' constructors and destructors share: the members whose
// constructors they call and whose destructors they inline, as the
// originals do, each member's own way.
#pragma once

#include "civ3/engine/flc.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/crt/runtime.h"
#include "civ3/engine/native/fonts.h"
#include "civ3/engine/native/form.h"
#include "civ3/engine/native/sprites.h"
#include "civ3/engine/native/surface.h"
#include "civ3/ui/native/radio_list.h"
#include "civ3/ui/native/scroll_bar_input.h"
#include "civ3/guest/override.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/regions.h"
#include "civ3/ui/scroll_bar.h"


namespace civ3::ui {

// A member's constructor, at its offset in `self`.
inline void construct_sprite(rc::Cpu& c, uint32_t at) { direct<engine::sprite_construct>(c, Sprite(c, at)); }
inline void construct_button(rc::Cpu& c, uint32_t at) { direct<button_construct>(c, Button(c, at)); }
inline void construct_scroll_bar(rc::Cpu& c, uint32_t at) { direct<scroll_bar_construct>(c, ScrollBar(c, at)); }
inline void construct_table(rc::Cpu& c, uint32_t at) { direct<table_construct>(c, RegionMap(c, at)); }
inline void construct_radio_list(rc::Cpu& c, uint32_t at) { direct<radio_list_construct>(c, RadioList(c, at), 1); }

// A form's two vtables: its window's and its surface part's.
inline void set_form_vtables(Form form, Vtable window, Vtable surface) {
	form.window().vfptr() = window;
	form.surface().vfptr() = surface;
}

// The advisors' base (Advisor): its form, its word box's sprite (0x580)
// and the base's vtables.
inline void construct_advisor_base(rc::Cpu& c, uint32_t self) {
	const Advisor advisor(c, self);
	direct<engine::form_construct>(c, advisor.form());
	direct<engine::sprite_construct>(c, advisor.sprite());
	set_form_vtables(advisor.form(), CIV3_VTABLE(advisor_vtable), CIV3_VTABLE(advisor_part_vtable));
}

// A sprite's destructor, inlined: its vtable put back, then its release.
inline void destruct_sprite(rc::Cpu& c, uint32_t at) {
	civ3::Sprite(c, at).vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, civ3::Sprite(c, at));
}
inline void destruct_table(rc::Cpu& c, uint32_t at) { direct<table_destruct>(c, RegionMap(c, at)); }
// A font's destructor, inlined the same way.
inline void destruct_font(rc::Cpu& c, uint32_t at) {
	civ3::DrawingFont(c, at).vtable() = CIV3_VTABLE(font_vtable);
	direct<engine::font_release>(c, civ3::DrawingFont(c, at));
}
// The base's destructor (advisor_destruct, 0x004fc730), inlined: the
// sprite's and the form's.
inline void destruct_advisor_base(rc::Cpu& c, uint32_t self) {
	const Advisor advisor(c, self);
	destruct_sprite(c, advisor.sprite().addr);
	direct<engine::form_destruct>(c, advisor.form());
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
	set_form_vtables(civ3::Form(c, at), CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	direct<scroll_bar_reset>(c, civ3::ScrollBar(c, at));
	destruct_button_inline(c, bar.last().addr);
	if constexpr (first_inline) destruct_button_inline(c, bar.first().addr);
	else destruct_button(c, bar.first().addr);
	direct<engine::form_destruct>(c, civ3::Form(c, at));
}

} // namespace civ3::ui
