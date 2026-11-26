// Whole-buffer ownership for the interface's short-lived allocation arenas.
#include "civ3/engine/arena.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

namespace civ3::engine {
void arena_destruct(rc::Cpu& c, Arena self);
}

namespace civ3::engine {

void arena_initialize(rc::Cpu&, Arena self) {
	self.flags() = 0;
	self.next() = nullptr;
	self.buffer() = nullptr;
	self.free() = 0;
	self.size() = 0;
}

Arena arena_construct(rc::Cpu& c, Arena self) {
	self.vtable() = CIV3_VTABLE(arena_vtable);
	arena_initialize(c, self);
	return self;
}

void arena_reset(rc::Cpu& c, Arena self) {
	if (self.buffer()) {
		direct<crt::free>(c, gaddr<void>(self.buffer().get()));
		self.buffer() = nullptr;
	}
	arena_initialize(c, self);
}

void arena_destruct(rc::Cpu& c, Arena self) {
	self.vtable() = CIV3_VTABLE(arena_vtable);
	arena_reset(c, self);
}

uint32_t arena_resize(rc::Cpu& c, Arena self, uint32_t size) {
	if (self.buffer()) arena_reset(c, self);
	const gaddr<void> buffer = direct<crt::malloc>(c, size);
	self.buffer().set(buffer.as<uint8_t>());
	if (!buffer) return 1;
	self.free() = static_cast<int32_t>(size);
	self.size() = static_cast<int32_t>(size);
	self.next().set(buffer.as<uint8_t>());
	return 0;
}

// 0x005f7880 destroys the arena and frees it when the low flag bit is set.
Arena arena_delete(rc::Cpu& c, Arena self, uint32_t flags) {
	direct<arena_destruct>(c, self);
	if (flags & 1) direct<crt::operator_delete>(c, self.ptr());
	return self;
}

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::arena_initialize, arena_initialize);
CIV3_ADAPTER(arena_initialize, civ3::engine::arena_initialize);
CIV3_ADAPTER(arena_construct, civ3::engine::arena_construct);
CIV3_ADAPTER(arena_reset, civ3::engine::arena_reset);
CIV3_ADAPTER(arena_destruct, civ3::engine::arena_destruct);
CIV3_ADAPTER(arena_resize, civ3::engine::arena_resize);

CIV3_NATIVE(thiscall, civ3::engine::arena_delete, arena_delete);
CIV3_ADAPTER(arena_delete, civ3::engine::arena_delete);
