// The engine's memory arena (docs/re/engine.md, "The arena"): one buffer that
// objects are carved from in turn, grown by 0x400 bytes at a time with
// realloc, and freed as a whole. Objects of the classes that take an arena are
// made in one with `operator new(size, arena)` (arena_new).
#pragma once

#include "civ3/view.h"

namespace civ3 {

struct ArenaLayout {
	uint32_t vtable;                   // 0x00
	uint8_t flags;                     // 0x04, Arena::fixed
	uint8_t pad0[0x08 - 0x05];
	gaddr<uint8_t> buffer;             // 0x08, from heap_alloc
	gaddr<uint8_t> next;               // 0x0c, where the next allocation starts
	int32_t size;                      // 0x10, the buffer's bytes
	int32_t free;                      // 0x14, the bytes from next to the buffer's end
};
static_assert(offsetof(ArenaLayout, flags) == 0x04);
static_assert(offsetof(ArenaLayout, buffer) == 0x08);
static_assert(offsetof(ArenaLayout, next) == 0x0c);
static_assert(offsetof(ArenaLayout, size) == 0x10);
static_assert(offsetof(ArenaLayout, free) == 0x14);
static_assert(sizeof(ArenaLayout) == 0x18);

struct Arena : View<Arena, ArenaLayout> {
	using View::View;
	CIV3_FIELD(vtable) CIV3_FIELD(flags) CIV3_FIELD(buffer) CIV3_FIELD(next) CIV3_FIELD(size) CIV3_FIELD(free)

	// The arena does not grow: an allocation that does not fit fails.
	static constexpr uint8_t fixed = 0x01;
	// What each growth adds to the buffer.
	static constexpr int32_t growth = 0x400;
};

} // namespace civ3
