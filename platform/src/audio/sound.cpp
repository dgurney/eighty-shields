#include "platform/audio.h"

#include "audio/native.h"
#include "audio/playback_stream.h"
#include "civ3-audio/src/bridge.rs.h"
#include "core/profile.h"
#include "platform/clock.h"
#include "platform/host/rounds.h"
#include "platform/host/sound.h"
#include "platform/log.h"
#include "platform/vfs.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

namespace platform::host::snd {
namespace {

constexpr uint32_t rate = 44100;
constexpr uint32_t block = 662;
SDL_AudioStream* playback;

std::string_view as_string(rust::Slice<const uint8_t> bytes) {
	return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

rust::Slice<const uint8_t> as_bytes(std::string_view value) {
	return {reinterpret_cast<const uint8_t*>(value.data()), value.size()};
}

template<class Char>
rust::Vec<uint8_t> copy_bytes(std::basic_string_view<Char> value) {
	rust::Vec<uint8_t> bytes;
	bytes.reserve(value.size());
	for (const Char c : value) bytes.push_back(static_cast<uint8_t>(c));
	return bytes;
}

::platform::LogLevel host_level(bridge::LogLevel level) {
	return static_cast<::platform::LogLevel>(level);
}

void render(float* samples, size_t count) {
	profile::Span measured(profile::Phase::Audio);
	bridge::render({samples, count});
}

void enqueue(SDL_AudioStream* stream, const float* samples, size_t count) {
	if (!SDL_PutAudioStreamData(stream, samples, static_cast<int>(count * sizeof(float))))
		PLATFORM_ERROR("sound: %s", SDL_GetError());
}

// SDL pulls the requested frames in blocks of at most 15 ms.
void SDLCALL on_pull(void*, SDL_AudioStream* stream, int bytes, int) {
	float samples[2 * block];
	for (int frames = (bytes + 7) / 8; frames > 0; frames -= static_cast<int>(block)) {
		const size_t count = 2 * static_cast<size_t>(std::min(frames, static_cast<int>(block)));
		render(samples, count);
		enqueue(stream, samples, count);
	}
}

bool open_output() {
	if (playback || bridge::output_is_virtual()) return true;
	const bool deterministic = clock::deterministic();
	bridge::prepare_output(deterministic, clock::now_us());
	if (deterministic && !clock::watching()) return true;

	if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
		PLATFORM_ERROR("sound: no audio (%s); the game runs without sound", SDL_GetError());
		return deterministic;
	}
	const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, static_cast<int>(rate)};
	std::string error;
	playback = open_playback_stream(spec, deterministic ? nullptr : on_pull, nullptr, &error);
	if (!playback) {
		PLATFORM_ERROR("sound: cannot open the audio device (%s); the game runs without sound", error.c_str());
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		return deterministic;
	}
	SDL_ResumeAudioStreamDevice(playback);
	const char* device = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(playback));
	PLATFORM_INFO("sound: output on %s (%s)", device ? device : "?", SDL_GetCurrentAudioDriver());
	return true;
}

void close_output() {
	if (!playback) return;
	SDL_DestroyAudioStream(std::exchange(playback, nullptr));
	SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

bridge::ControlValues snapshot(const audio::Controls& c) {
	return {c.volume, c.pan, c.pitch, c.loop, c.delay, c.fade_time, c.channel, c.flags, c.type, c.wave_flags};
}

void apply(audio::Controls& c, const bridge::ControlValues& before, const bridge::ControlValues& after) {
	if (before.volume != after.volume) c.volume = after.volume;
	if (before.pan != after.pan) c.pan = after.pan;
	if (before.loop_count != after.loop_count) c.loop = after.loop_count;
	if (before.delay != after.delay) c.delay = after.delay;
	if (before.fade_time != after.fade_time) c.fade_time = after.fade_time;
	if (before.channel != after.channel) c.channel = after.channel;
	if (before.flags != after.flags) c.flags = after.flags;
	if (before.sound_type != after.sound_type) c.type = after.sound_type;
	if (before.wave_flags != after.wave_flags) c.wave_flags = after.wave_flags;
}

class SoundHandle final : public audio::Sound {
public:
	SoundHandle(const std::shared_ptr<audio::Controls>& controls, uint64_t id, bridge::Kind kind)
		: controls_(controls), id_(id), kind_(kind) {}

	uint32_t load(const char* filename) override { return call(bridge::Op::Load, 0, 0, 0, filename); }
	uint32_t load_from_stream() override { return call(bridge::Op::LoadFromStream); }
	uint32_t unload() override { return call(bridge::Op::Unload); }
	uint32_t is_loaded() override { return call(bridge::Op::IsLoaded); }
	uint32_t play() override { return call(bridge::Op::Play); }
	uint32_t stop() override { return call(bridge::Op::Stop); }
	uint32_t is_playing() override { return call(bridge::Op::IsPlaying); }
	uint32_t is_looping() override { return call(bridge::Op::IsLooping); }
	uint32_t length_ms() override { return call(bridge::Op::LengthMs); }
	uint32_t set_volume(uint32_t v) override { return call(bridge::Op::SetVolume, v); }
	uint32_t set_pan(uint32_t v) override { return call(bridge::Op::SetPan, v); }
	uint32_t set_pitch(uint32_t v) override { return call(bridge::Op::SetPitch, v); }
	uint32_t set_frequency(uint32_t v) override { return call(bridge::Op::SetFrequency, v); }
	uint32_t set_loop(uint32_t v) override { return call(bridge::Op::SetLoop, v); }
	uint32_t set_start_delay(uint32_t v) override { return call(bridge::Op::SetStartDelay, v); }
	uint32_t set_flags(uint32_t v) override { return call(bridge::Op::SetFlags, v); }
	uint32_t flags() override { return call(bridge::Op::Flags); }
	uint32_t type() override { return call(bridge::Op::Type); }
	uint32_t set_fade_time(uint32_t v) override { return call(bridge::Op::SetFadeTime, v); }
	uint32_t set_fade_up_time(uint32_t v) override { return call(bridge::Op::SetFadeUpTime, v); }
	uint32_t start_fade() override { return call(bridge::Op::StartFade); }
	uint32_t fade(uint32_t target, uint32_t start, uint32_t ms) override { return call(bridge::Op::Fade, target, start, ms); }
	uint32_t queue_track(uint32_t v) override { return call(bridge::Op::QueueTrack, v); }
	uint32_t is_busy() override { return call(bridge::Op::IsBusy); }
	uint32_t set_music_volume(uint32_t v) override { return call(bridge::Op::SetMusicVolume, v); }
	uint32_t set_frame(uint32_t v) override { return call(bridge::Op::SetFrame, v); }
	uint32_t destroy() { return call(bridge::Op::Destroy); }

private:
	uint32_t call(bridge::Op op, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0, const char* filename = nullptr) {
		const bridge::ControlsOwner owner{controls_.lock()};
		const auto before = owner.controls ? snapshot(*owner.controls) : bridge::ControlValues{};
		auto after = before;
		const uint32_t status = bridge::sound_call(id_, kind_, {op, a, b, c}, as_bytes(filename ? filename : ""), owner, after);
		if (owner.controls) apply(*owner.controls, before, after);
		return status;
	}

	std::weak_ptr<audio::Controls> controls_;
	uint64_t id_;
	bridge::Kind kind_;
};

} // namespace

namespace bridge {

TrackName ControlsOwner::track(uint32_t index) const {
	const char* path = controls && controls->track ? controls->track(index) : nullptr;
	return {path != nullptr, copy_bytes(std::string_view(path ? path : ""))};
}

rust::Vec<uint8_t> host_path(rust::Slice<const uint8_t> path) {
	const auto host = vfs::to_host(as_string(path));
	if (!host) return {};
#ifdef _WIN32
	return copy_bytes(std::u8string_view(host->u8string()));
#else
	return copy_bytes(std::string_view(host->native()));
#endif
}

rust::Vec<uint8_t> guest_absolute(rust::Slice<const uint8_t> path) {
	return copy_bytes(std::string_view(vfs::absolute(as_string(path))));
}

void sound_effect() { rounds::effect("sound"); }

bool log_enabled(LogLevel level) { return ::platform::log_enabled(host_level(level)); }

void log_message(LogLevel level, rust::Str message) {
	::platform::log(host_level(level), "%.*s", static_cast<int>(message.size()), message.data());
}

// The virtual clock feeds the device in bursts. Pad a newly empty queue
// and discard a long backlog so a catch-up is heard at the current time.
void queue_virtual(rust::Slice<const float> samples) {
	if (!playback) return;
	int queued = SDL_GetAudioStreamQueued(playback);
	if (queued > static_cast<int>(rate / 2 * 8)) {
		SDL_ClearAudioStream(playback);
		queued = 0;
	}
	if (queued <= 0) {
		const std::array<float, rate / 20 * 2> lead{};
		enqueue(playback, lead.data(), lead.size());
	}
	enqueue(playback, samples.data(), samples.size());
}

} // namespace bridge

void advance_virtual_time() {
	if (!clock::deterministic()) return;
	profile::Span measured(profile::Phase::Audio);
	bridge::advance_virtual_time(clock::now_us(), clock::watching());
}

} // namespace platform::host::snd

namespace platform::audio {
namespace snd = host::snd;

Created create(std::shared_ptr<Controls> controls, const char* filename, uint32_t type) {
	const auto before = snd::snapshot(*controls);
	auto after = before;
	auto owner = std::make_unique<snd::bridge::ControlsOwner>(controls);
	const auto made = snd::bridge::create_sound(std::move(owner), snd::as_bytes(filename ? filename : ""), filename != nullptr, type, after);
	snd::apply(*controls, before, after);
	if (made.error) return {made.error, nullptr};
	return {ok, std::make_unique<snd::SoundHandle>(controls, made.id, made.kind)};
}

uint32_t destroy(Sound& sound) { return static_cast<snd::SoundHandle&>(sound).destroy(); }

void start_timer(uint32_t flags) {
	snd::bridge::sound_effect();
	snd::bridge::start_timer(flags);
}

void stop_timer() {
	snd::bridge::sound_effect();
	snd::bridge::stop_timer();
}

uint32_t create_device(Device device) {
	snd::bridge::sound_effect();
	return snd::bridge::create_device(device);
}

uint32_t initialize_device(Device device) {
	snd::bridge::sound_effect();
	if (device == Device::wave && !snd::open_output()) return no_device;
	return snd::bridge::initialize_device(device);
}

void shutdown_device(Device device) {
	snd::bridge::sound_effect();
	snd::bridge::shutdown_device(device);
	if (device == Device::wave) snd::close_output();
}

void delete_device(Device device) {
	if (!snd::bridge::delete_device(device)) return;
	snd::bridge::sound_effect();
	if (device == Device::wave) snd::close_output();
}

} // namespace platform::audio
