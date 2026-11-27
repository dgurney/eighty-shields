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
	void append(gaddr<void> item) const;
};

struct MapMessage;
struct AnimatorLayout {
	static constexpr bool partial = true;

	int64_t frequency;                 // 0x0000, QueryPerformanceCounter frequency
	gaddr<Unit> timers[0x400];         // 0x0008, animated units (count in timer_count)
	int32_t timer_count;               // 0x1008
	gaddr<Unit> moving[0x200];         // 0x100c, moving units (count in moving_count; 0x004f0290 appends)
	int32_t moving_count;              // 0x180c
	gaddr<MapMessage> messages[0x32];  // 0x1810, active map messages (count in message_count)
	int32_t message_count;             // 0x18d8
	embed<PointerVector> animations;     // 0x18dc
	embed<PointerVector> battle_effects; // 0x18ec
	embed<PointerVector> battle_units;   // 0x18fc
	uint8_t map_redraw;                // 0x190c
	uint8_t sight_redraw;              // 0x190d
	uint8_t keep_cursor;               // 0x190e
	uint8_t present_all;               // 0x190f
	uint8_t unknown_1910;              // 0x1910
	uint8_t pad2[0x1914 - 0x1911];
	int32_t battle_shown;              // 0x1914, bit 1 set while a battle is displayed
	uint8_t animating;                 // 0x1918
	uint8_t shaking;                   // 0x1919
	uint8_t pad3[0x191c - 0x191a];
	int32_t views[8];                  // 0x191c, center tile view origins (including wrapped copies)
	embed<Animation> marker;           // 0x193c, animated tile marker (goto target / cursor)
	int32_t dirty[4];                  // 0x1ac4
	int32_t scroll_x;                  // 0x1ad4
	int32_t scroll_y;                  // 0x1ad8
	uint8_t pad5[0x1ae0 - 0x1adc];
	int64_t last;                      // 0x1ae0, counter at previous frame
	int64_t now;                       // 0x1ae8
};
struct Animator : View<Animator, AnimatorLayout> {
	using View::View;
	CIV3_FIELDS(frequency, timers, timer_count, moving, moving_count, messages, message_count, animations, battle_effects, battle_units, map_redraw,
	            sight_redraw, keep_cursor, present_all, unknown_1910, battle_shown, animating, shaking, views, marker, dirty,
	            scroll_x, scroll_y, last, now)
};

} // namespace civ3
