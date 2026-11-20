// Movie operations shared by the engine and Bink import adapters, backed by FFmpeg.
#pragma once
#include "rc/guest.h"
namespace platform::movie {
uint32_t open(rc::Cpu& c, uint32_t path, uint32_t open_flags);
uint32_t close(rc::Cpu& c, uint32_t handle);
uint32_t decode(rc::Cpu& c, uint32_t handle);
uint32_t next(rc::Cpu& c, uint32_t handle);
uint32_t wait(rc::Cpu& c, uint32_t handle);
uint32_t copy(rc::Cpu& c, uint32_t handle, uint32_t destination, uint32_t dest_pitch, uint32_t height, uint32_t x, uint32_t y, uint32_t format);
uint32_t rectangles(rc::Cpu& c, uint32_t handle, uint32_t format);
uint32_t io_size(rc::Cpu& c, uint32_t size);
uint32_t sound_system(rc::Cpu& c, uint32_t factory, uint32_t device);
uint32_t use_direct_sound(rc::Cpu& c, uint32_t device);
uint32_t direct_sound(rc::Cpu& c, uint32_t device);
uint32_t buffer_open(rc::Cpu& c, uint32_t window, uint32_t width, uint32_t height, uint32_t open_flags);
uint32_t buffer_close(rc::Cpu& c, uint32_t handle);
uint32_t buffer_lock(rc::Cpu& c, uint32_t handle);
uint32_t buffer_unlock(rc::Cpu& c, uint32_t handle);
uint32_t buffer_blit(rc::Cpu& c, uint32_t handle, uint32_t rects, uint32_t count);
uint32_t buffer_offset(rc::Cpu& c, uint32_t handle, uint32_t x, uint32_t y);
} // namespace platform::movie
