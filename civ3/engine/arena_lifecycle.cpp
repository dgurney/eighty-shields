// Whole-buffer ownership for the interface's short-lived allocation arenas.
#include "civ3/engine/arena.h"
#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"

namespace civ3::engine {

void arena_initialize(Arena* self) {
	self->flags = 0;
	self->next = nullptr;
	self->buffer = nullptr;
	self->free = 0;
	self->size = 0;
}

Arena* arena_construct(Arena* self) {
	new (self) civ3::Arena;
	arena_initialize(self);
	return self;
}

} // namespace civ3::engine

void civ3::Arena::reset() {
	Arena* self = this;
	if (self->buffer) {
		crt::free(static_cast<void*>(self->buffer));
		self->buffer = nullptr;
	}
	engine::arena_initialize(self);
}

void civ3::Arena::destruct() {
	Arena* self = this;
	self->reset();
}

uint32_t civ3::Arena::resize(uint32_t size) {
	Arena* self = this;
	if (self->buffer) self->reset();
	void* const buffer = crt::malloc(size);
	self->buffer = static_cast<uint8_t*>(buffer);
	if (!buffer) return 1;
	self->free = static_cast<int32_t>(size);
	self->size = static_cast<int32_t>(size);
	self->next = static_cast<uint8_t*>(buffer);
	return 0;
}

namespace civ3::engine {

// 0x005f7880 destroys the arena and frees it when the low flag bit is set.
Arena* arena_delete(Arena* self, uint32_t flags) {
	self->Arena::destruct();
	if (flags & 1) crt::operator_delete(self);
	return self;
}

} // namespace civ3::engine

