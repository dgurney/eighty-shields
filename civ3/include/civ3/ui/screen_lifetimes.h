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
inline void construct_sprite(Sprite at) { engine::sprite_construct(at); }
inline void construct_button(Button at) { button_construct(at); }
inline void construct_scroll_bar(ScrollBar at) { scroll_bar_construct(at); }
inline void construct_table(RegionMap at) { table_construct(at); }
inline void construct_radio_list(RadioList at) { radio_list_construct(at, 1); }

// A form's two vtables: its window's and its surface part's.
inline void set_form_vtables(Form form, Vtable window, Vtable surface) {
	form.window().vfptr() = window;
	form.surface().vfptr() = surface;
}

// The advisors' base (Advisor): its form, its word box's sprite (0x580)
// and the base's vtables.
inline void construct_advisor_base(Advisor self) {
	const Advisor advisor = self;
	engine::form_construct(advisor.form());
	engine::sprite_construct(advisor.sprite());
	set_form_vtables(advisor.form(), CIV3_VTABLE(advisor_vtable), CIV3_VTABLE(advisor_part_vtable));
}

// A sprite's destructor, inlined: its vtable put back, then its release.
inline void destruct_sprite(Sprite at) {
	at.vtable() = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(at);
}
inline void destruct_table(RegionMap at) { table_destruct(at); }
// A font's destructor, inlined the same way.
inline void destruct_font(DrawingFont at) {
	at.vtable() = CIV3_VTABLE(font_vtable);
	engine::font_release(at);
}
// The base's destructor (advisor_destruct, 0x004fc730), inlined: the
// sprite's and the form's.
inline void destruct_advisor_base(Advisor self) {
	const Advisor advisor = self;
	destruct_sprite(advisor.sprite());
	engine::form_destruct(advisor.form());
}

// A button's destructor: called, or inlined (its vtables, its members' and
// its base's destructors).
inline void destruct_button(Button at) { destruct_popup_button<Inline::none>(at); }
inline void destruct_button_inline(Button at) { destruct_popup_button<Inline::once>(at); }

// A scroll bar's destructor, inlined: its vtables, its reset, its second
// button's destructor inlined and its first's called or inlined, and its
// form's.
template <bool first_inline = false>
inline void destruct_scroll_bar(Form at) {
	const ScrollBar bar = at.as<ScrollBar>();
	set_form_vtables(at, CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	scroll_bar_reset(at.as<civ3::ScrollBar>());
	destruct_button_inline(bar.last());
	if constexpr (first_inline) destruct_button_inline(bar.first());
	else destruct_button(bar.first());
	engine::form_destruct(at);
}
template <bool first_inline = false>
inline void destruct_scroll_bar(ScrollBar bar) {
	destruct_scroll_bar<first_inline>(bar.form());
}

} // namespace civ3::ui
