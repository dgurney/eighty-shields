#pragma once

#include "rust/cxx.h"

#include <cstddef>
#include <cstdint>

namespace platform::window_bridge {

struct NativeEvent;
struct NativeConfig;
struct NativeSize;
struct Rect;
class StillCall;

NativeConfig native_config();
rust::Vec<uint8_t> native_gpu_driver();
int32_t native_update_rate();
bool game_chooses_display();
uint32_t native_tick_count();
void register_window_save();
void save_window_size(int32_t width, int32_t height);
void exit_from_window();
void deliver(std::size_t handler, const NativeEvent& event);
bool run_close_handler(std::size_t handler);
void timer_tick(std::size_t tick, uint32_t id, std::size_t user);

void run_due_timers();
void dispatch_network();
void advance_audio();
void autotest_tick();
uint64_t next_threaded_due();
uint64_t next_net_due();
uint64_t next_autotest_due();
void wait_begin();
void wait_end();
void polled();
bool save_screenshot(rust::Slice<const uint8_t> path);
uint64_t screen_digest();
uint64_t native_memory_hash(uint64_t& bytes);
void forget_waiting_rows();
void convert_waiting_rows(rust::Slice<uint32_t> pixels, uint32_t width, uint32_t height);
uint64_t profile_begin(uint64_t& children);
void profile_end(uint64_t start, uint64_t children);

bool still_at(const StillCall& still, uint32_t first, uint32_t& until);
void haptic_long_press();

} // namespace platform::window_bridge
