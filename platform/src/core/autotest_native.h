#pragma once

#include "rust/cxx.h"

#include <cstdint>
#include <memory>

#ifdef __linux__
struct civ3_slots;
#endif

namespace platform::autotest_bridge {
struct ScreenView;
struct KeyBinding;
struct ValueDigest;
enum class MouseButton : uint8_t;
enum class TouchPhase : uint8_t;
enum class Interval : uint8_t;

bool display_ready();
ScreenView screen_view();
uint64_t digest_row(rust::Slice<const uint32_t> row, uint64_t seed);
bool presented_shot(rust::Slice<const uint8_t> path, int32_t width, int32_t height);
uint32_t cursor();
KeyBinding key_from_name(rust::Slice<const uint8_t> name);
void move_pointer(int32_t x, int32_t y);
void mouse_button(int32_t x, int32_t y, MouseButton button, bool down);
void wheel(int32_t notches);
void touch(TouchPhase phase, uint64_t finger, int32_t x, int32_t y);
void focus(bool gained);
void close_window();
void resize(uint32_t width, uint32_t height);
void key_event(uint32_t code, bool down, uint16_t modifiers);
#ifndef _WIN32
bool window_quit_requested();
#endif
void answer_dialog(rust::Slice<const uint8_t> path, bool cancel);
void net_take();
bool net_flush(uint64_t timeout, rust::Vec<uint8_t>& error);
bool net_wait(uint32_t players, uint64_t timeout, rust::Vec<uint8_t>& error);
void net_leave();
uint64_t profile_stamp();
void profile_interval(Interval phase, uint64_t start);
uint64_t profile_begin_screen_hash(uint64_t& outer_children);
void profile_end_screen_hash(uint64_t start, uint64_t outer_children);
void register_exit(bool profile, bool control);
[[noreturn]] void process_exit(uint32_t code);
[[noreturn]] void immediate_exit(int32_t code);
ValueDigest value_digest(rust::Slice<const uint8_t> path, bool dump);

#ifdef __linux__
void flush_native_streams();
rust::Vec<int32_t> guest_descriptors();
rust::Vec<uint8_t> overlay_path();
void move_overlay(rust::Slice<const uint8_t> from, rust::Slice<const uint8_t> to);
int32_t instance_lock_descriptor();
void release_instance_lock();

struct Slot {
	explicit Slot(civ3_slots* slots) : slots_(slots) {}
	~Slot();
	Slot(const Slot&) = delete;
	Slot& operator=(const Slot&) = delete;
	rust::Slice<const int32_t> descriptors() const;
private:
	civ3_slots* slots_;
};
std::unique_ptr<Slot> acquire_slot();
#endif
} // namespace platform::autotest_bridge
