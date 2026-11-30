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

inline void construct_advisor_base(Advisor* self) {
	engine::form_construct(self);
	engine::sprite_construct(&self->sprite);
	new (self) civ3::Advisor;
}

inline void destruct_sprite(Sprite* at) {
	engine::sprite_release(at);
}

inline void destruct_table(RegionMap* at) { table_destruct(at); }

inline void destruct_font(DrawingFont* at) {
	engine::font_release(at);
}

inline void destruct_advisor_base(Advisor* self) {
	destruct_sprite(&self->sprite);
	engine::form_destruct(self);
}

inline void destruct_button(Button* at) { button_destruct(at); }

inline void destruct_scroll_bar(Form* at) {
	ScrollBar* bar = static_cast<ScrollBar*>(at);
	new (at) civ3::ScrollBar;
	scroll_bar_reset(bar);
	button_destruct(&bar->last);
	button_destruct(&bar->first);
	engine::form_destruct(at);
}


} // namespace civ3::ui
