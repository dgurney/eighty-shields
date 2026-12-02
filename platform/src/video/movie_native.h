#pragma once

#include "rust/cxx.h"

#include <cstdint>
#include <memory>

struct SDL_AudioStream;

namespace platform::movie {

namespace bridge {

struct Damage;
struct Origin;
struct ResolvedPath;
struct Movie;
struct PullClock;

class AudioOutput {
public:
	explicit AudioOutput(rust::Box<PullClock> clock);
	~AudioOutput();

	void queue(rust::Slice<const float> samples) const;
	void resume() const;
	double latency() const;
	const PullClock& pull_clock() const;

private:
	SDL_AudioStream* stream_ = nullptr;
	rust::Box<PullClock> clock_;
	// SDL holds the stream lock both when queueing and during the pull callback.
	mutable uint64_t pushed_bytes_ = 0;

	friend std::unique_ptr<AudioOutput> open_audio(uint16_t channels, uint32_t rate, rust::Box<PullClock> clock);
};

} // namespace bridge

struct Playback {
	rust::Box<bridge::Movie> movie;
};

namespace bridge {

ResolvedPath resolve_path(rust::Slice<const uint8_t> name, bool host_path);
void init_ffmpeg_log();
Origin window_origin();
std::unique_ptr<Playback> make_playback(rust::Box<Movie> movie);
void present_frame(const Movie& movie);
std::unique_ptr<AudioOutput> open_audio(uint16_t channels, uint32_t rate, rust::Box<PullClock> clock);

} // namespace bridge
} // namespace platform::movie
