// Whole-buffer ownership for the interface's short-lived allocation arenas.
#include "civ3/engine/arena.h"
#include "civ3/crt/runtime.h"

namespace civ3::engine {

void arena_initialize(rc::Cpu&, Arena self) {
	self.flags() = 0;
	self.next() = nullptr;
	self.buffer() = nullptr;
	self.free() = 0;
	self.size() = 0;
}

Arena arena_construct(rc::Cpu& c, Arena self) {
	self.vtable() = globals::arena_vtable;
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
	self.vtable() = globals::arena_vtable;
	arena_reset(c, self);
}

uint32_t arena_resize(rc::Cpu& c, Arena self, uint32_t size) {
	if (self.buffer()) arena_reset(c, self);
	const uint32_t buffer = direct<crt::malloc>(c, size).addr;
	self.buffer().set(buffer);
	if (!buffer) return 1;
	self.free() = static_cast<int32_t>(size);
	self.size() = static_cast<int32_t>(size);
	self.next().set(buffer);
	return 0;
}

} // namespace civ3::engine

CIV3_NATIVE(thiscall, civ3::engine::arena_initialize, arena_initialize);
CIV3_NATIVE(thiscall, civ3::engine::arena_construct, arena_construct);
CIV3_NATIVE(thiscall, civ3::engine::arena_reset, arena_reset);
CIV3_NATIVE(thiscall, civ3::engine::arena_destruct, arena_destruct);
CIV3_NATIVE(thiscall, civ3::engine::arena_resize, arena_resize);
CIV3_ADAPTER(arena_initialize, civ3::engine::arena_initialize);
CIV3_ADAPTER(arena_construct, civ3::engine::arena_construct);
CIV3_ADAPTER(arena_reset, civ3::engine::arena_reset);
CIV3_ADAPTER(arena_destruct, civ3::engine::arena_destruct);
CIV3_ADAPTER(arena_resize, civ3::engine::arena_resize);

// The deleting destructor: destroyed, and freed for flag 1.
CIV3_THISCALL(arena_delete, 1) {
	const civ3::Arena self(c, c.ecx);
	const uint32_t flags = A(0);
	civ3::direct<civ3::engine::arena_destruct>(c, self);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, civ3::gaddr<void>(self.addr));
	return self.addr;
}
