#pragma once

#include "civ3/engine/animation.h"
#include "civ3/game/biq/unit_type.h"
#include "civ3/game/tile_effect.h"

namespace civ3 {
struct PointerVector {
	void **first, **last, **end;
	CIV3_FIELDS(first, last, end)
	PointerVector();
	~PointerVector();
	uint32_t size() const { return first ? static_cast<uint32_t>(last - first) : 0; }
	void append(void* item);
};

struct MapMessage;
struct Animator {
	static constexpr bool partial = true;

	int64_t frequency;                 // 0x0000, QueryPerformanceCounter frequency
	Unit* timers[0x400];         // 0x0008, animated units (count in timer_count)
	int32_t timer_count;               // 0x1008
	Unit* moving[0x200];         // 0x100c, moving units (count in moving_count; 0x004f0290 appends)
	int32_t moving_count;              // 0x180c
	MapMessage* messages[0x32];  // 0x1810, active map messages (count in message_count)
	int32_t message_count;             // 0x18d8
	PointerVector animations;     // 0x18dc
	PointerVector battle_effects; // 0x18ec
	PointerVector battle_units;   // 0x18fc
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
	// Constructed where the original constructs it, not with its owner:
	// its class's constructor draws from the game's random numbers.
	Animation marker;                  // 0x193c, animated tile marker (goto target / cursor)
	int32_t dirty[4];                  // 0x1ac4
	int32_t scroll_x;                  // 0x1ad4
	int32_t scroll_y;                  // 0x1ad8
	uint8_t pad5[0x1ae0 - 0x1adc];
	int64_t last;                      // 0x1ae0, counter at previous frame
	int64_t now;                       // 0x1ae8
	CIV3_FIELDS(frequency, timers, timer_count, moving, moving_count, messages, message_count, animations, battle_effects, battle_units, map_redraw,
	            sight_redraw, keep_cursor, present_all, unknown_1910, battle_shown, animating, shaking, views, marker, dirty,
	            scroll_x, scroll_y, last, now)

	int32_t add_moving(Unit* unit);
	// 0x004eec40: advance one animation frame and present the dirty rect.
	void update();
	// 0x004eea00: clear animations, units, and messages on load.
	void reset();
	void end_messages();
	// 0x004f0640: load Art\Animations\Cursor\Cursor.ini into Animator::marker.
	void load_cursor();
	// 0x004f04c0
	void add_message(MapMessage* m);
	// 0x004f04f0
	void end_message(MapMessage* m);
	// 0x004f05d0: first visible map message intersecting rect, or none.
	MapMessage* message_over(const int32_t* rect);
	// 0x004f02c0: remove a finished unit from the moving list.
	Word drop_unit(Unit* unit);
	// 0x004eeb60
	void end_moves();
	// 0x004eeb20
	void run();
	// 0x004f0010: pump animation frames for ms milliseconds.
	void wait(int32_t ms, uint8_t pump);
	// 0x004f00f0: play a unit animation to completion (at most 400 frames).
	void play_unit(Unit* u, int32_t kind, uint8_t pump);
	// 0x004f0320
	uint32_t draw_animation(Animation* a, int32_t* rect, int32_t x, int32_t y);
	// 0x004f0b90: convert map pixel (x, y) to screen coordinates, handling map wrap.
	void place(int32_t* out_x, int32_t* out_y, int32_t x, int32_t y, uint8_t x_wrap, uint8_t y_wrap);
	// 0x004f03e0
	void draw_marker(int32_t x, int32_t y);
	// 0x004f0780: draw death (or non-death) animations into changed rect.
	void draw_deaths(int32_t* changed, uint8_t x_wrap, uint8_t y_wrap, uint8_t deaths);
	// 0x004ef9f0: unlink and destroy a tile effect; returns the next effect or null.
	TileEffect* remove_animation(TileEffect* effect, uint8_t from_animations);
	// The animator's start-up (0x004ee9f0): QueryPerformanceFrequency's into
	// its frequency.
	void init();
	// 0x004ef740: remove a unit from timers and battle_units.
	void forget_unit(UnitBase* u);
	// 0x004f08f0
	void draw_units(int32_t* changed, uint8_t x_wrap, uint8_t y_wrap);
	// 0x004ef410: rebuild the list of visible animated units.
	void collect_units();
	// 0x004efb70: populate v with city, tile-effect, and battle animations to step.
	void queue_animations(PointerVector* v);

	Animator();
	~Animator();
};

} // namespace civ3
