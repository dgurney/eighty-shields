// The engine's memory arena: one buffer that
// objects are carved from in turn, grown by 0x400 bytes at a time with
// realloc, and freed as a whole. Objects of the classes that take an arena are
// made in one with `operator new(size, arena)` (arena_new).
#pragma once

#include "civ3/guest/view.h"

namespace civ3 {

struct ArenaLayout {
	uint32_t vtable;                   // 0x00
	uint8_t flags;                     // 0x04, Arena::fixed
	uint8_t pad0[0x08 - 0x05];
	gaddr<uint8_t> buffer;             // 0x08, from malloc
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
	CIV3_FIELDS(vtable, flags, buffer, next, size, free)

	// The arena does not grow: an allocation that does not fit fails.
	static constexpr uint8_t fixed = 0x01;
	// What each growth adds to the buffer.
	static constexpr int32_t growth = 0x400;
};

// operator new(size, arena) (arena_new), which many callers inline: the
// block of an object in `arena`, or malloc's for none (0 if it fails); an
// arena that cannot take it ends the process ("out of heap space in new
// function"). It leaves the arena in object_arena, for the constructor to
// keep in the object, or 0 for malloc's block.
uint32_t new_in_arena(rc::Cpu& c, uint32_t size, uint32_t arena);

} // namespace civ3
