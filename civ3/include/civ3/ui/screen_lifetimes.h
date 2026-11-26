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
inline void construct_sprite(rc::Cpu& c, Sprite at) { direct<engine::sprite_construct>(c, at); }
inline void construct_button(rc::Cpu& c, Button at) { direct<button_construct>(c, at); }
inline void construct_scroll_bar(rc::Cpu& c, ScrollBar at) { direct<scroll_bar_construct>(c, at); }
inline void construct_table(rc::Cpu& c, RegionMap at) { direct<table_construct>(c, at); }
inline void construct_radio_list(rc::Cpu& c, RadioList at) { direct<radio_list_construct>(c, at, 1); }

// A form's two vtables: its window's and its surface part's.
inline void set_form_vtables(Form form, Vtable window, Vtable surface) {
	form.window().vfptr() = window;
	form.surface().vfptr() = surface;
}

// The advisors' base (Advisor): its form, its word box's sprite (0x580)
// and the base's vtables.
inline void construct_advisor_base(rc::Cpu& c, Advisor self) {
	const Advisor advisor = self;
	direct<engine::form_construct>(c, advisor.form());
	direct<engine::sprite_construct>(c, advisor.sprite());
	set_form_vtables(advisor.form(), CIV3_VTABLE(advisor_vtable), CIV3_VTABLE(advisor_part_vtable));
}

// A sprite's destructor, inlined: its vtable put back, then its release.
inline void destruct_sprite(rc::Cpu& c, Sprite at) {
	at.vtable() = CIV3_VTABLE(sprite_vtable);
	direct<engine::sprite_release>(c, at);
}
inline void destruct_table(rc::Cpu& c, RegionMap at) { direct<table_destruct>(c, at); }
// A font's destructor, inlined the same way.
inline void destruct_font(rc::Cpu& c, DrawingFont at) {
	at.vtable() = CIV3_VTABLE(font_vtable);
	direct<engine::font_release>(c, at);
}
// The base's destructor (advisor_destruct, 0x004fc730), inlined: the
// sprite's and the form's.
inline void destruct_advisor_base(rc::Cpu& c, Advisor self) {
	const Advisor advisor = self;
	destruct_sprite(c, advisor.sprite());
	direct<engine::form_destruct>(c, advisor.form());
}

// A button's destructor: called, or inlined (its vtables, its members' and
// its base's destructors).
inline void destruct_button(rc::Cpu& c, Button at) { destruct_popup_button<Inline::none>(c, 0, at); }
inline void destruct_button_inline(rc::Cpu& c, Button at) { destruct_popup_button<Inline::once>(c, 0, at); }

// A scroll bar's destructor, inlined: its vtables, its reset, its second
// button's destructor inlined and its first's called or inlined, and its
// form's.
template <bool first_inline = false>
inline void destruct_scroll_bar(rc::Cpu& c, Form at) {
	const ScrollBar bar = at.as<ScrollBar>();
	set_form_vtables(at, CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	direct<scroll_bar_reset>(c, at.as<civ3::ScrollBar>());
	destruct_button_inline(c, bar.last());
	if constexpr (first_inline) destruct_button_inline(c, bar.first());
	else destruct_button(c, bar.first());
	direct<engine::form_destruct>(c, at);
}
template <bool first_inline = false>
inline void destruct_scroll_bar(rc::Cpu& c, ScrollBar bar) {
	destruct_scroll_bar<first_inline>(c, bar.form());
}

} // namespace civ3::ui
