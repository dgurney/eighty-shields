// Whole-buffer ownership for the interface's short-lived allocation arenas.
#include "civ3/engine/arena.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

namespace civ3::engine {
void arena_destruct(Arena self);
}

namespace civ3::engine {

void arena_initialize(Arena self) {
	self.flags() = 0;
	self.next() = nullptr;
	self.buffer() = nullptr;
	self.free() = 0;
	self.size() = 0;
}

Arena arena_construct(Arena self) {
	self.vtable() = CIV3_VTABLE(arena_vtable);
	arena_initialize(self);
	return self;
}

void arena_reset(Arena self) {
	if (self.buffer()) {
		crt::free(gaddr<void>(self.buffer().get()));
		self.buffer() = nullptr;
	}
	arena_initialize(self);
}

void arena_destruct(Arena self) {
	self.vtable() = CIV3_VTABLE(arena_vtable);
	arena_reset(self);
}

uint32_t arena_resize(Arena self, uint32_t size) {
	if (self.buffer()) arena_reset(self);
	const gaddr<void> buffer = crt::malloc(size);
	self.buffer().set(buffer.as<uint8_t>());
	if (!buffer) return 1;
	self.free() = static_cast<int32_t>(size);
	self.size() = static_cast<int32_t>(size);
	self.next().set(buffer.as<uint8_t>());
	return 0;
}

// 0x005f7880 destroys the arena and frees it when the low flag bit is set.
Arena arena_delete(Arena self, uint32_t flags) {
	arena_destruct(self);
	if (flags & 1) crt::operator_delete(self.ptr());
	return self;
}

} // namespace civ3::engine

