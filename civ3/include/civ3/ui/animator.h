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

CIV3_GLOBAL(the_animator, animator, Animator);
CIV3_GLOBAL_ALIAS(animating, animator, the_animator().native().animating);
CIV3_GLOBAL_ALIAS(keep_cursor, animator, the_animator().native().keep_cursor);
CIV3_GLOBAL_ALIAS(map_redraw, animator, the_animator().native().map_redraw);

namespace ui {

int32_t animator_add_moving(Animator self, Unit unit);

// 0x004eec40: advance one animation frame and present the dirty rect.
void animator_update(Animator self);
// 0x004eea00: clear animations, units, and messages on load.
void animator_reset(Animator self);
void animator_end_messages(Animator self);
// 0x004f04c0
void animator_add_message(Animator self, MapMessage m);
// 0x004f04f0
void animator_end_message(Animator self, MapMessage m);
// 0x004f05d0: first visible map message intersecting rect, or none.
MapMessage animator_message_over(Animator self, gaddr<const int32_t> rect);
// 0x004f02c0: remove a finished unit from the moving list.
Word animator_drop_unit(Animator self, Unit unit);
// 0x004eeb60
void animator_end_moves(Animator self);
// 0x004eeb20
void animator_run(Animator self);
// 0x004f0010: pump animation frames for ms milliseconds.
void animator_wait(Animator self, int32_t ms, uint8_t pump);
// 0x004f00f0: play a unit animation to completion (at most 400 frames).
void animator_play_unit(Animator self, Unit u, int32_t kind, uint8_t pump);
// 0x004f0320
uint32_t animator_draw_animation(Animator self, Animation a, gaddr<int32_t> rect, int32_t x, int32_t y);
// 0x004f0b90: convert map pixel (x, y) to screen coordinates, handling map wrap.
void animator_place(Animator self, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t x, int32_t y, uint8_t x_wrap, uint8_t y_wrap);
// 0x004f03e0
void animator_draw_marker(Animator self, int32_t x, int32_t y);
// 0x004f0780: draw death (or non-death) animations into changed rect.
void animator_draw_deaths(Animator self, gaddr<int32_t> changed, uint8_t x_wrap, uint8_t y_wrap, uint8_t deaths);
// 0x004ef9f0: unlink and destroy a tile effect; returns the next effect or null.
TileEffect animator_remove_animation(Animator self, TileEffect effect, uint8_t from_animations);
// 0x004ef740: remove a unit from timers and battle_units.
void animator_forget_unit(Animator self, Unit u);
// 0x004f08f0
void animator_draw_units(Animator self, gaddr<int32_t> changed, uint8_t x_wrap, uint8_t y_wrap);
// 0x004ef410: rebuild the list of visible animated units.
void animator_collect_units(Animator self);
// 0x004efb70: populate v with city, tile-effect, and battle animations to step.
void animator_queue_animations(Animator self, PointerVector v);
// 0x004ee7c0
Animator animator_construct(Animator self);
// 0x004f0d20: whether player sees unit at (x, y), or at its own tile when -1.
uint8_t unit_seen_by(Unit u, int32_t player, int32_t x, int32_t y);
// 0x004f0cd0: erase [first, last) from the map redraw list; returns first.
gaddr<Point16> map_list_erase(MapRedrawList list, gaddr<Point16> first, gaddr<Point16> last);

} // namespace ui
} // namespace civ3

