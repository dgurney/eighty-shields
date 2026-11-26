// The animator (C3X's Animator): the main screen's object at its 0x2e1b8
// that moves the map's animations on each frame and redraws what changed.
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

struct AnimatorLayout {
	static constexpr bool partial = true;

	int64_t frequency;                 // 0x0000, QueryPerformanceCounter's
	gaddr<Unit> timers[0x400];         // 0x0008, units, `timer_count` of them, which animator_forget_unit takes out [guess: whose 0x20 below 0 is spent]
	int32_t timer_count;               // 0x1008
	gaddr<Unit> moving[0x200];         // 0x100c, the units whose moves are being animated, `moving_count` of them (0x004f0290 adds one, animator_drop_unit takes it out)
	int32_t moving_count;              // 0x180c, above 0 keeps it running
	gaddr<MapMessage> messages[0x32];  // 0x1810, the map's messages being shown, `message_count` of them
	int32_t message_count;             // 0x18d8
	embed<biq::IntVector> animations;  // 0x18dc, a std::vector of the animations
	embed<biq::IntVector> battle_effects; // 0x18ec, a std::vector of a strike's effects, on its stack while it shows them
	embed<biq::IntVector> battle_units; // 0x18fc, a std::vector of a strike's units, whose unknown_24e a load clears
	uint8_t map_redraw;                // 0x190c, the map to be drawn anew (also set as a unit is selected in a mode)
	uint8_t sight_redraw;              // 0x190d, the changed tiles to be drawn, which what changes what the person sees sets
	uint8_t keep_cursor;               // 0x190e, the cursor kept at the next frame, which a unit's selection sets
	uint8_t present_all;               // 0x190f, the whole screen to be shown
	uint8_t unknown_1910;              // 0x1910, 0 from the reset at a load
	uint8_t pad2[0x1914 - 0x1911];
	int32_t battle_shown;              // 0x1914, its bit 1 while a battle's set-up has the screen show it; 0 from the reset at a load
	uint8_t animating;                 // 0x1918, a unit's move or a battle is being animated
	uint8_t shaking;                   // 0x1919, the screen shakes
	uint8_t pad3[0x191c - 0x191a];
	int32_t views[8];                  // 0x191c, the middle tile's places, and those a map's width or height back where the view wraps
	embed<Animation> marker;           // 0x193c, the animated marker of a tile in the screen's player's colours: a dragged go-to's end's, and animator_draw_marker's
	int32_t dirty[4];                  // 0x1ac4, the rectangle drawn since the last frame
	int32_t scroll_x;                  // 0x1ad4, the main screen's scroll_x it last drew the map at
	int32_t scroll_y;                  // 0x1ad8
	uint8_t pad5[0x1ae0 - 0x1adc];
	int64_t last;                      // 0x1ae0, the counter at the last frame
	int64_t now;                       // 0x1ae8
};
static_assert(offsetof(AnimatorLayout, timers) == 0x8);
static_assert(offsetof(AnimatorLayout, timer_count) == 0x1008);
static_assert(offsetof(AnimatorLayout, moving) == 0x100c);
static_assert(offsetof(AnimatorLayout, moving_count) == 0x180c);
static_assert(offsetof(AnimatorLayout, messages) == 0x1810);
static_assert(offsetof(AnimatorLayout, message_count) == 0x18d8);
static_assert(offsetof(AnimatorLayout, animations) == 0x18dc);
static_assert(offsetof(AnimatorLayout, battle_effects) == 0x18ec);
static_assert(offsetof(AnimatorLayout, battle_units) == 0x18fc);
static_assert(offsetof(AnimatorLayout, map_redraw) == 0x190c);
static_assert(offsetof(AnimatorLayout, unknown_1910) == 0x1910);
static_assert(offsetof(AnimatorLayout, battle_shown) == 0x1914);
static_assert(offsetof(AnimatorLayout, animating) == 0x1918);
static_assert(offsetof(AnimatorLayout, views) == 0x191c);
static_assert(offsetof(AnimatorLayout, marker) == 0x193c);
static_assert(offsetof(AnimatorLayout, dirty) == 0x1ac4);
static_assert(offsetof(AnimatorLayout, scroll_x) == 0x1ad4);
static_assert(offsetof(AnimatorLayout, last) == 0x1ae0);
static_assert(offsetof(AnimatorLayout, now) == 0x1ae8);

struct Animator : View<Animator, AnimatorLayout> {
	using View::View;
	CIV3_FIELDS(frequency, timers, timer_count, moving, moving_count, messages, message_count, animations, battle_effects, battle_units, map_redraw,
	            sight_redraw, keep_cursor, present_all, unknown_1910, battle_shown, animating, shaking, views, marker, dirty,
	            scroll_x, scroll_y, last, now)
};

CIV3_GLOBAL(the_animator, animator, Animator);

namespace ui {

int32_t animator_add_moving(rc::Cpu& c, Animator self, Unit unit);

// A frame of the animator (0x004eec40, C3X's Animator_update):
// nothing while nothing runs; else the time since the last frame, the map
// drawn anew where it moved or was asked to be, the cursor's state, the
// spent timers dropped, each animation stepped and drawn where its tile
// is, the map's messages drawn and ended in their time, the changed
// rectangle shown (the screen shaking where it shakes), and the frame's
// count, time and rectangle kept.
void animator_update(rc::Cpu& c, Animator self);
// The animator emptied at a load (0x004eea00): its units let go of
// (animator_forget_unit) and the vectors of its animations and battle units
// emptied, the battle units' unknown_24e cleared first; nothing to draw, no
// messages, no moves, and an empty rectangle.
void animator_reset(rc::Cpu& c, Animator self);
// Every map message ended, from the last slot to the first, as
// animator_end_message ends one (inlined): its unknown_68 and shown
// cleared, the slots after it moved down over it, the count one less. The
// hotseat's turn ends them before a player's (civ3/game/turn_loop.cpp).
void animator_end_messages(rc::Cpu& c, Animator self);
// The map's messages the animator draws: `m` added in the next slot, of 50
// (0x004f04c0); `m` ended, its text cleared and the later ones moved down a
// slot (0x004f04f0); the first shown one, its place worked out again, that
// meets `rect` (0x004f05d0), or none.
void animator_add_message(rc::Cpu& c, Animator self, MapMessage m);
void animator_end_message(rc::Cpu& c, Animator self, MapMessage m);
MapMessage animator_message_over(rc::Cpu& c, Animator self, gaddr<const int32_t> rect);
// A unit whose move has been animated taken out of `moving`, the later ones
// moved up (0x004f02c0); its eax as the original leaves it.
Word animator_drop_unit(rc::Cpu& c, Animator self, Unit unit);
// The moving units' ends at a frame: those whose animations are complete
// stop moving, the others are put at their targets (0x004eeb60,
// civ3/game/move_animations.cpp).
void animator_end_moves(rc::Cpu& c, Animator self);
// The animator's plays (civ3/game/move_animations.cpp): a frame where it
// runs, the moves' ends first (0x004eeb20); frames for `ms` milliseconds
// of the performance counter, the person's input taken every tenth
// (0x004f0010); and a unit's animation of `kind` played to its end, at most
// 400 frames, the input taken every tenth (0x004f00f0).
void animator_run(rc::Cpu& c, Animator self);
void animator_wait(rc::Cpu& c, Animator self, int32_t ms, uint8_t pump);
void animator_play_unit(rc::Cpu& c, Animator self, Unit u, int32_t kind, uint8_t pump);
// Where an animation's frame goes on the screen, the view's corner at
// (x, y): its rectangle into `rect` (0x004f0320); its eax, the frame's
// trimmed height, as the original leaves it.
uint32_t animator_draw_animation(rc::Cpu& c, Animator self, Animation a, gaddr<int32_t> rect, int32_t x, int32_t y);
// Where the map's pixel (x, y) is drawn on the screen (0x004f0b90): its
// view's corner into `out_x` and `out_y`, of the view by its quarter of the
// map where the view wraps east to west (`x_wrap`) or north to south
// (`y_wrap`), the middle's view in the half it is in.
void animator_place(rc::Cpu& c, Animator self, gaddr<int32_t> out_x, gaddr<int32_t> out_y, int32_t x, int32_t y, uint8_t x_wrap,
                    uint8_t y_wrap);
// The animated marker drawn at the screen's (x, y), half its size zoomed out,
// but while a battle is shown (0x004f03e0).
void animator_draw_marker(rc::Cpu& c, Animator self, int32_t x, int32_t y);
// The animations playing a death (Animation::kind), which animator_update
// leaves to draw last over the others, or with `deaths` 0 the others
// (0x004f0780): each stepped and placed as animator_update places them,
// drawn, and its rectangle added to `changed`. The only caller passes 1.
void animator_draw_deaths(rc::Cpu& c, Animator self, gaddr<int32_t> changed, uint8_t x_wrap, uint8_t y_wrap, uint8_t deaths);
// A tile's effect removed (0x004ef9f0): its animation taken out of
// `animations` with `from_animations` (the later ones moved down, the vector
// one shorter); then, where the effects' list holds it, unlinked, its
// animation released and destroyed and the effect deleted. Gives the next
// effect of the list, or 0.
TileEffect animator_remove_animation(rc::Cpu& c, Animator self, TileEffect effect, uint8_t from_animations);
// A unit let go of (0x004ef740): where `timers` holds it, its 24d and its
// animation's 12c cleared, taken out of `timers` (the later ones moved up)
// and, where it is one, out of `battle_units` (the later ones moved down,
// the vector one shorter).
void animator_forget_unit(rc::Cpu& c, Animator self, Unit u);
// The animated units (`timers`) on the map drawn (0x004f08f0): in a network
// game an army attacking (its animation's kind 3 to 5, network_ready)
// has its units' animations and its own queue their idle one; each one's
// animation stepped, an army's top defender's too (its id cleared where the
// list has none); placed by its view, its frame's rectangle (0x005cbc30)
// added to `changed`, and drawn where its 400 is set (0x005cbf50).
void animator_draw_units(rc::Cpu& c, Animator self, gaddr<int32_t> changed, uint8_t x_wrap, uint8_t y_wrap);
// The units to animate gathered anew (0x004ef410, which a battle's start
// and the frame ask for): the old ones' and, in a network game, every
// unit's 24d cleared; then from the screen's tiles, right to left and top
// to bottom, the unit shown on each that moves, fights or is seen
// (0x004f0d20), the one shown under a moving or fighting one where its
// player sees it, but in a network game one whose 250 is set; up to 0x3ff;
// and the battle's units of an id.
void animator_collect_units(rc::Cpu& c, Animator self);
// The animations to step this frame put into `v` anew (0x004efb70): the
// animations of the cities on the screen's tiles (right to left, top to
// bottom) whose tiles the screen's player sees and whose animation is set
// up; the tiles' effects' in the screen's tiles that it sees, the spent ones
// removed (from the list only) and a finished one's time set 500 ms on; and
// the battle's effects'.
void animator_queue_animations(rc::Cpu& c, Animator self, biq::IntVector v);
// The animator made (0x004ee7c0): its three vectors empty, their
// allocators 0, its marker's animation constructed, no units, messages or
// timers, its flags clear and its rectangle empty.
Animator animator_construct(rc::Cpu& c, Animator self);
// Whether `player` sees the unit at (x, y), its own place for -1
// (0x004f0d20).
uint8_t unit_seen_by(rc::Cpu& c, Unit u, int32_t player, int32_t x, int32_t y);
// The map's list of tiles to redraw (main_screen.h's map_list, an MSVC
// vector of their x and y words) with [first, last) erased: the rest moved
// down, the freed places set to -1 (0x004f0cd0); gives `first`.
gaddr<Point16> map_list_erase(rc::Cpu& c, MapRedrawList list, gaddr<Point16> first, gaddr<Point16> last);

} // namespace ui
} // namespace civ3

CIV3_NATIVE(thiscall, civ3::ui::animator_update, animator_update);
CIV3_NATIVE(thiscall, civ3::ui::animator_reset, animator_reset);
CIV3_NATIVE(thiscall, civ3::ui::animator_end_messages, animator_end_messages);
CIV3_NATIVE(thiscall, civ3::ui::animator_add_message, animator_add_message);
CIV3_NATIVE(thiscall, civ3::ui::animator_end_message, animator_end_message);
CIV3_NATIVE(thiscall, civ3::ui::animator_message_over, animator_message_over);
CIV3_NATIVE(thiscall, civ3::ui::animator_drop_unit, animator_drop_unit);
CIV3_NATIVE(thiscall, civ3::ui::animator_end_moves, animator_end_moves);
CIV3_NATIVE(thiscall, civ3::ui::animator_run, animator_run);
CIV3_NATIVE(thiscall, civ3::ui::animator_wait, animator_wait);
CIV3_NATIVE(thiscall, civ3::ui::animator_play_unit, animator_play_unit);
CIV3_NATIVE(thiscall, civ3::ui::animator_draw_animation, animator_draw_animation);
CIV3_NATIVE(thiscall, civ3::ui::map_list_erase, map_list_erase);
CIV3_NATIVE(thiscall, civ3::ui::animator_place, animator_place);
CIV3_NATIVE(thiscall, civ3::ui::animator_draw_marker, animator_draw_marker);
CIV3_NATIVE(thiscall, civ3::ui::animator_draw_deaths, animator_draw_deaths);
CIV3_NATIVE(thiscall, civ3::ui::animator_remove_animation, animator_remove_animation);
CIV3_NATIVE(thiscall, civ3::ui::animator_forget_unit, animator_forget_unit);
CIV3_NATIVE(thiscall, civ3::ui::animator_draw_units, animator_draw_units);
CIV3_NATIVE(thiscall, civ3::ui::animator_collect_units, animator_collect_units);
CIV3_NATIVE(thiscall, civ3::ui::animator_queue_animations, animator_queue_animations);
CIV3_NATIVE(thiscall, civ3::ui::animator_construct, animator_construct);
CIV3_NATIVE(thiscall, civ3::ui::unit_seen_by, unit_seen_by);

CIV3_NATIVE(thiscall, civ3::ui::animator_add_moving, animator_add_moving);
