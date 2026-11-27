#pragma once

#include "civ3/engine/animation.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/tile_effect.h"

namespace civ3 {
struct PointerVectorLayout {
	gaddr<gaddr<void>> first, last, end;
};
struct PointerVector : View<PointerVector, PointerVectorLayout> {
	using View::View;
	CIV3_FIELDS(first, last, end)
	uint32_t size() const { return first() ? last().get().elements_since(first().get()) : 0; }
	void append(rc::Cpu& c, gaddr<void> item) const;
};

struct MapMessage;
struct AnimatorLayout {
	static constexpr bool partial = true;

	int64_t frequency;                 // 0x0000, QueryPerformanceCounter's
	gaddr<Unit> timers[0x400];         // 0x0008, units, `timer_count` of them, which animator_forget_unit takes out [guess: whose 0x20 below 0 is spent]
	int32_t timer_count;               // 0x1008
	gaddr<Unit> moving[0x200];         // 0x100c, the units whose moves are being animated, `moving_count` of them (0x004f0290 adds one, animator_drop_unit takes it out)
	int32_t moving_count;              // 0x180c, above 0 keeps it running
	gaddr<MapMessage> messages[0x32];  // 0x1810, the map's messages being shown, `message_count` of them
	int32_t message_count;             // 0x18d8
	embed<PointerVector> animations;  // 0x18dc, a std::vector of the animations
	embed<PointerVector> battle_effects; // 0x18ec, a std::vector of a strike's effects, on its stack while it shows them
	embed<PointerVector> battle_units; // 0x18fc, a std::vector of a strike's units, whose unknown_24e a load clears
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
// Original AnimatorLayout.timers = 0x8.
// Original AnimatorLayout.timer_count = 0x1008.
// Original AnimatorLayout.moving = 0x100c.
// Original AnimatorLayout.moving_count = 0x180c.
// Original AnimatorLayout.messages = 0x1810.
// Original AnimatorLayout.message_count = 0x18d8.
// Original AnimatorLayout.animations = 0x18dc.
// Original AnimatorLayout.battle_effects = 0x18ec.
// Original AnimatorLayout.battle_units = 0x18fc.
// Original AnimatorLayout.map_redraw = 0x190c.
// Original AnimatorLayout.unknown_1910 = 0x1910.
// Original AnimatorLayout.battle_shown = 0x1914.
// Original AnimatorLayout.animating = 0x1918.
// Original AnimatorLayout.views = 0x191c.
// Original AnimatorLayout.marker = 0x193c.
// Original AnimatorLayout.dirty = 0x1ac4.
// Original AnimatorLayout.scroll_x = 0x1ad4.
// Original AnimatorLayout.last = 0x1ae0.
// Original AnimatorLayout.now = 0x1ae8.
struct Animator : View<Animator, AnimatorLayout> {
	using View::View;
	CIV3_FIELDS(frequency, timers, timer_count, moving, moving_count, messages, message_count, animations, battle_effects, battle_units, map_redraw,
	            sight_redraw, keep_cursor, present_all, unknown_1910, battle_shown, animating, shaking, views, marker, dirty,
	            scroll_x, scroll_y, last, now)
};

} // namespace civ3
