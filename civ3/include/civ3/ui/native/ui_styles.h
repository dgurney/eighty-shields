#pragma once

#include "civ3/guest/native.h"
#include "civ3/engine/drawing.h"

namespace civ3::ui {

// At old three-argument call sites, keep the unread word above the two arguments by adding 4 to the call depth.
DrawingFont font_get(rc::Cpu& c, int32_t size, int32_t style);
void ui_styles_init(rc::Cpu& c);

} // namespace civ3::ui

CIV3_NATIVE(cdecl, civ3::ui::ui_styles_init, ui_styles_init);
CIV3_NATIVE(cdecl, civ3::ui::font_get, font_get);


// A caller that pushes the third word that font_get (0x0054cad0) leaves
// unread. The stub's three-word call log (gen-stubs/game_stubs_2.rs) sees it.
namespace civ3::ui {
inline DrawingFont font_get_at(rc::Cpu& c, uint32_t depth, int32_t size, int32_t style, uint32_t extra) {
	return direct_at_with_unused_arg<font_get>(c, depth, extra, size, style);
}
} // namespace civ3::ui
