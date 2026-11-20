// Bink 1 movie playback for the binkw32 replacement (binkw32.cpp).
//
// FFmpeg demuxes the file and decodes its video and first audio track. The
// audio goes to an SDL audio stream, and the playback clock follows what the
// audio device has consumed, so video frames are paced by the sound. Without
// an audio device (or a silent movie) the clock is the wall clock.
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

struct AVCodecContext;
struct AVFormatContext;
struct AVFrame;
struct AVPacket;
struct SDL_AudioStream;

namespace platform::host::bink {

class Movie {
public:
	// nullptr (and *error) if the file is missing or not a playable Bink file.
	static std::unique_ptr<Movie> open(const std::filesystem::path& path, std::string* error);
	~Movie();
	Movie(const Movie&) = delete;
	Movie& operator=(const Movie&) = delete;

	uint32_t width() const { return width_; }
	uint32_t height() const { return height_; }
	uint32_t frames() const { return frames_; }
	// Frame rate as a fraction (frames per second = num / den).
	uint32_t fps_num() const { return fps_num_; }
	uint32_t fps_den() const { return fps_den_; }
	uint32_t audio_tracks() const { return audio_tracks_; }
	uint64_t file_size() const { return file_size_; }

	// Makes frame `n` (1-based) the current picture, decoding the frames in
	// between and queueing their audio. Going backwards restarts the file.
	// False if the file ended or failed first (the last picture stays).
	bool decode_to(uint32_t n);

	// Converts the current picture into 32-bit B,G,R,0 pixels (0x00RRGGBB),
	// at most `rows` rows.
	void copy_to(uint8_t* dst, ptrdiff_t pitch, uint32_t rows) const;

	// Starts the clock and the sound. Frame k (0-based, counted from the
	// start) is due when clock() >= k * fps_den / fps_num.
	void start();
	bool started() const { return started_; }
	double clock(); // seconds

private:
	Movie() = default;
	bool read_video_frame();
	void decode_audio(const AVPacket* pkt);
	void queue_audio(const AVFrame* frame);
	void open_audio_output();
	void dump_write(const float* samples, size_t count);

	AVFormatContext* fmt_ = nullptr;
	AVCodecContext* vdec_ = nullptr;
	AVCodecContext* adec_ = nullptr;
	AVPacket* pkt_ = nullptr;
	AVFrame* picture_ = nullptr; // current picture (YUV 4:2:0)
	AVFrame* scratch_ = nullptr; // decoder output, unreferenced after use
	int vindex_ = -1, aindex_ = -1;
	uint32_t width_ = 0, height_ = 0, frames_ = 0, fps_num_ = 0, fps_den_ = 1, audio_tracks_ = 0;
	uint64_t file_size_ = 0;
	uint32_t current_ = 0; // frame number of picture_, 0 = none yet
	bool have_picture_ = false;

	// Audio output
	SDL_AudioStream* stream_ = nullptr;
	int channels_ = 0, rate_ = 0;
	float gain_ = 1.0f;
	double device_latency_ = 0; // one device buffer, in seconds
	std::vector<float> mix_;
	std::FILE* dump_ = nullptr; // CIV3R_BINK_AUDIO_DUMP
	uint32_t dump_bytes_ = 0;
	// Shared with SDL's audio thread, under the stream's lock.
	static void on_pull(void* self, SDL_AudioStream* stream, int additional, int total);
	uint64_t pushed_bytes_ = 0; // given to the stream
	uint64_t pull_pos_ = 0;     // taken from it when the device last took more
	std::chrono::steady_clock::time_point pull_at_;
	bool pulled_ = false;

	// Clock
	bool started_ = false;
	std::chrono::steady_clock::time_point start_;
	double last_ = 0; // last value returned (the clock never runs backwards)
};

} // namespace platform::host::bink
