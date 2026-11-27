#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace platform::host::snd {

// Direct references to the controls that both the game and the mixer change.
// A queued command holds the object's owner until the mixer releases it.
struct Sound {
	int32_t &volume, &pan, &pitch;
	uint32_t &loop, &delay, &fade_time, &channel, &flags, &type, &wave_flags;
	std::function<const char*(uint32_t)> track;
};

struct MethodArgs {
	uint32_t value{}, start{}, duration{};
	const char* filename{};
};
using Method = uint32_t (*)(Sound&, const MethodArgs&);

std::span<const Method> wave_methods();
std::span<const Method> playlist_methods();
std::span<const Method> amb_methods();
uint32_t create_sound(std::shared_ptr<Sound> sound, const char* filename, uint32_t type);
uint32_t delete_sound(Sound& sound);
void start_timer(uint32_t flags);
void stop_timer();

enum class Device { none, wave, midi, input };
uint32_t create_device(Device device);
uint32_t initialize_device(Device device);
void shutdown_device(Device device);
void delete_device(Device device);
inline constexpr uint32_t version = 0x05000d01;

} // namespace platform::host::snd
