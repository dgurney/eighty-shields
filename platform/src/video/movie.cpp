#include "video/movie_native.h"

#include "audio/playback_stream.h"
#include "civ3-movie/src/bridge.rs.h"
#include "platform/host/config.h"
#include "platform/host/display.h"
#include "platform/host/rounds.h"
#include "platform/log.h"
#include "platform/movie.h"
#include "platform/vfs.h"
#include "platform/window.h"

extern "C" {
#include <libavutil/log.h>
}

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string_view>
#include <utility>

namespace platform::movie {

Playback* open(const char* path, int32_t x, int32_t y) {
	host::rounds::effect("movie::open");
	return bridge::open({reinterpret_cast<const uint8_t*>(path), std::strlen(path)}, x, y, host::config().skip_intro).release();
}

void close(Playback* playback) {
	if (playback) host::rounds::effect("movie::close");
	delete playback;
}

bool waiting(const Playback& playback) { return bridge::waiting(*playback.movie); }

bool frame(Playback& playback) {
	host::rounds::effect("movie::decode");
	return bridge::frame(*playback.movie);
}

namespace bridge {

ResolvedPath resolve_path(rust::Slice<const uint8_t> name, bool host_path) {
	const auto path = host_path
		? std::optional{std::filesystem::path(std::u8string(name.begin(), name.end()))}
		: vfs::to_host({reinterpret_cast<const char*>(name.data()), name.size()});
	if (!path) return {{}, "bad path"};
	std::error_code error;
	if (!std::filesystem::is_regular_file(*path, error)) return {{}, "file not found"};
	const auto utf8 = path->u8string();
	ResolvedPath result;
	result.bytes.reserve(utf8.size());
	for (char8_t byte : utf8) result.bytes.push_back(static_cast<uint8_t>(byte));
	return result;
}

void init_ffmpeg_log() {
	// FFmpeg passes the platform's va_list ABI to this callback.
	static std::once_flag once;
	std::call_once(once, [] {
		av_log_set_callback([](void* context, int level, const char* format, va_list args) {
			if (level > AV_LOG_WARNING) return;
			thread_local int prefix = 1;
			char line[512];
			av_log_format_line2(context, level, format, args, line, sizeof line, &prefix);
			size_t length = std::strlen(line);
			while (length && (line[length - 1] == '\n' || line[length - 1] == ' ')) line[--length] = 0;
			if (length) PLATFORM_WARN("ffmpeg: %s", line);
		});
	});
}

Origin window_origin() {
	const auto bounds = window::bounds().value_or(Rect{});
	return {bounds.left, bounds.top};
}

std::unique_ptr<Playback> make_playback(rust::Box<Movie> movie) {
	return std::make_unique<Playback>(Playback{std::move(movie)});
}

void present_frame(const Movie& movie) {
	namespace display = host::display;
	const auto mode = display::current_mode();
	const Damage damage = blit(movie, {display::screen(), size_t{mode.width} * mode.height}, mode.width, mode.height);
	if (damage.width) display::damage(damage.x, damage.y, damage.width, damage.height);
	display::present();
}

AudioOutput::AudioOutput(rust::Box<PullClock> clock) : clock_(std::move(clock)) {}

AudioOutput::~AudioOutput() {
	if (stream_) host::close_playback_stream(stream_);
}

void AudioOutput::queue(rust::Slice<const float> samples) const {
	const int bytes = static_cast<int>(samples.size() * sizeof(float));
	SDL_LockAudioStream(stream_);
	if (SDL_PutAudioStreamData(stream_, samples.data(), bytes)) pushed_bytes_ += static_cast<uint64_t>(bytes);
	else PLATFORM_WARN("bink: SDL_PutAudioStreamData: %s", SDL_GetError());
	SDL_UnlockAudioStream(stream_);
}

void AudioOutput::resume() const { SDL_ResumeAudioStreamDevice(stream_); }

double AudioOutput::latency() const {
	SDL_AudioSpec device{};
	int frames = 0;
	if (!SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream_), &device, &frames) || device.freq <= 0) return 0;
	return static_cast<double>(frames) / device.freq;
}

const PullClock& AudioOutput::pull_clock() const { return *clock_; }

std::unique_ptr<AudioOutput> open_audio(uint16_t channels, uint32_t rate, rust::Box<PullClock> clock) {
	const SDL_AudioSpec spec{SDL_AUDIO_F32, channels, static_cast<int>(rate)};
	std::string error;
	auto output = std::make_unique<AudioOutput>(std::move(clock));
	output->stream_ = host::open_playback_stream(spec, nullptr, nullptr, &error);
	if (!output->stream_) {
		PLATFORM_WARN("bink: no audio device (%s); the movie plays silently", error.c_str());
		return nullptr;
	}
	// The stream is still paused. A timed-out open can outlive this call, so
	// attach its callback and userdata only after the open succeeds.
	SDL_SetAudioStreamGetCallback(output->stream_, [](void* data, SDL_AudioStream* stream, int, int) {
		const auto& audio = *static_cast<const AudioOutput*>(data);
		const auto queued = static_cast<uint64_t>(std::max(SDL_GetAudioStreamQueued(stream), 0));
		audio_pulled(*audio.clock_, audio.pushed_bytes_ - queued);
	}, output.get());
	PLATFORM_INFO("bink: audio driver %s", SDL_GetCurrentAudioDriver());
	return output;
}

} // namespace bridge
} // namespace platform::movie
