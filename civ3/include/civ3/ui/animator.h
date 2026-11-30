// Map animation controller (MainScreen offset 0x2e1b8).
#pragma once

#include "civ3/engine/animation.h"
#include "civ3/game/tile_effect.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/guest/override.h"
#include "civ3/guest/native.h"
#include "civ3/ui/main_screen.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

namespace civ3 {

namespace ui {

// 0x004ee7c0
Animator* animator_construct(Animator* self);
// 0x004f0d20: whether player sees unit at (x, y), or at its own tile when -1.
uint8_t unit_seen_by(Unit* u, int32_t player, int32_t x, int32_t y);
// 0x004f0cd0: erase [first, last) from the map redraw list; returns first.
Point16* map_list_erase(MapRedrawList* list, Point16* first, Point16* last);

} // namespace ui
} // namespace civ3

