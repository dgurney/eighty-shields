// Movie operations retain the originals' import contracts in differential tests.
#include "platform/movie.h"
#include "civ3/guest/override.h"
namespace platform::movie {
uint32_t open(rc::Cpu& c, uint32_t path, uint32_t open_flags) {
	return civ3::platform_import(c,civ3::imports::BinkOpen,{path, open_flags});
}
uint32_t close(rc::Cpu& c, uint32_t handle) {
	return civ3::platform_import(c,civ3::imports::BinkClose,{handle});
}
uint32_t decode(rc::Cpu& c, uint32_t handle) {
	return civ3::platform_import(c,civ3::imports::BinkDoFrame,{handle});
}
uint32_t next(rc::Cpu& c, uint32_t handle) {
	return civ3::platform_import(c,civ3::imports::BinkNextFrame,{handle});
}
uint32_t wait(rc::Cpu& c, uint32_t handle) {
	return civ3::platform_import(c,civ3::imports::BinkWait,{handle});
}
uint32_t copy(rc::Cpu& c, uint32_t handle, uint32_t destination, uint32_t dest_pitch, uint32_t height, uint32_t x, uint32_t y, uint32_t format) {
	return civ3::platform_import(c,civ3::imports::BinkCopyToBuffer,{handle, destination, dest_pitch, height, x, y, format});
}
uint32_t rectangles(rc::Cpu& c, uint32_t handle, uint32_t format) {
	return civ3::platform_import(c,civ3::imports::BinkGetRects,{handle, format});
}
uint32_t io_size(rc::Cpu& c, uint32_t size) {
	return civ3::platform_import(c,civ3::imports::BinkSetIOSize,{size});
}
uint32_t sound_system(rc::Cpu& c, uint32_t factory, uint32_t device) {
	return civ3::platform_import(c,civ3::imports::BinkSetSoundSystem,{factory, device});
}
uint32_t use_direct_sound(rc::Cpu& c, uint32_t device) {
	return sound_system(c, rc::rd32(c.mem, civ3::imports::BinkOpenDirectSound), device);
}
uint32_t direct_sound(rc::Cpu& c, uint32_t device) {
	return civ3::platform_import(c,civ3::imports::BinkOpenDirectSound,{device});
}
uint32_t buffer_open(rc::Cpu& c, uint32_t window, uint32_t width, uint32_t height, uint32_t open_flags) {
	return civ3::platform_import(c,civ3::imports::BinkBufferOpen,{window, width, height, open_flags});
}
uint32_t buffer_close(rc::Cpu& c, uint32_t handle) {
	return civ3::platform_import(c,civ3::imports::BinkBufferClose,{handle});
}
uint32_t buffer_lock(rc::Cpu& c, uint32_t handle) {
	return civ3::platform_import(c,civ3::imports::BinkBufferLock,{handle});
}
uint32_t buffer_unlock(rc::Cpu& c, uint32_t handle) {
	return civ3::platform_import(c,civ3::imports::BinkBufferUnlock,{handle});
}
uint32_t buffer_blit(rc::Cpu& c, uint32_t handle, uint32_t rects, uint32_t count) {
	return civ3::platform_import(c,civ3::imports::BinkBufferBlit,{handle, rects, count});
}
uint32_t buffer_offset(rc::Cpu& c, uint32_t handle, uint32_t x, uint32_t y) {
	return civ3::platform_import(c,civ3::imports::BinkBufferSetOffset,{handle, x, y});
}
} // namespace platform::movie
