// Shared screen member constructors and destructors.
#pragma once

#include "civ3/crt/runtime.h"
#include "civ3/engine/flc.h"
#include "civ3/engine/text.h"
#include "civ3/engine/window.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/drawing.h"
#include "civ3/guest/override.h"
#include "civ3/ui/advisor_base.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/radio_list.h"
#include "civ3/ui/scroll_bar.h"
#include "civ3/ui/regions.h"

namespace civ3::ui {

inline void construct_sprite(Sprite* at) { engine::sprite_construct(at); }
inline void construct_button(Button* at) { button_construct(at); }
inline void construct_scroll_bar(ScrollBar* at) { scroll_bar_construct(at); }
inline void construct_table(RegionMap* at) { table_construct(at); }
inline void construct_radio_list(RadioList* at) { radio_list_construct(at, 1); }

inline void set_form_vtables(Form* form, Vtable window, Vtable surface) {
	form->window.vfptr() = window;
	form->surface.vfptr() = surface;
}

inline void construct_advisor_base(Advisor* self) {
	engine::form_construct(&self->form);
	engine::sprite_construct(&self->sprite);
	set_form_vtables(&self->form, CIV3_VTABLE(advisor_vtable), CIV3_VTABLE(advisor_part_vtable));
}

inline void destruct_sprite(Sprite* at) {
	at->vtable = CIV3_VTABLE(sprite_vtable);
	engine::sprite_release(at);
}

inline void destruct_table(RegionMap* at) { table_destruct(at); }

inline void destruct_font(DrawingFont* at) {
	at->vtable = CIV3_VTABLE(font_vtable);
	engine::font_release(at);
}

inline void destruct_advisor_base(Advisor* self) {
	destruct_sprite(&self->sprite);
	engine::form_destruct(&self->form);
}

inline void destruct_button(Button* at) { button_destruct(at); }

inline void destruct_scroll_bar(Form* at) {
	ScrollBar* bar = civ3::cast<ScrollBar*>(at);
	set_form_vtables(at, CIV3_VTABLE(scroll_bar_vtable), CIV3_VTABLE(scroll_bar_part_vtable));
	scroll_bar_reset(bar);
	button_destruct(&bar->last);
	button_destruct(&bar->first);
	engine::form_destruct(at);
}

inline void destruct_scroll_bar(ScrollBar* bar) {
	destruct_scroll_bar(&bar->form);
}

} // namespace civ3::ui
