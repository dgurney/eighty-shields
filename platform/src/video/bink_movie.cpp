// Bink movie decoding and audio output (platform/host/bink.h).

#include "platform/log.h"
#include "platform/host/bink.h"

#include "platform/host/config.h"
#include "audio/playback_stream.h"

#include <SDL3/SDL.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/log.h>
}

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <mutex>

namespace platform::host::bink {

namespace {

namespace fs = std::filesystem;

// How long the clock waits for the audio device to start taking data before
// it runs on without it.
constexpr double kAudioStartTimeout = 0.25;

std::string av_error(int err) {
	char buf[AV_ERROR_MAX_STRING_SIZE] = {};
	av_strerror(err, buf, sizeof buf);
	return buf;
}

void ffmpeg_log(void* avcl, int level, const char* fmt, va_list ap) {
	if (level > AV_LOG_WARNING) return;
	static int print_prefix = 1;
	char line[512];
	av_log_format_line2(avcl, level, fmt, ap, line, sizeof line, &print_prefix);
	size_t n = std::strlen(line);
	while (n && (line[n - 1] == '\n' || line[n - 1] == ' ')) line[--n] = 0;
	if (n) PLATFORM_WARN("ffmpeg: %s", line);
}

// SDL's audio subsystem, initialised on first use. False if there is none.
bool audio_subsystem() {
	static int state = -1;
	if (state < 0) {
		state = SDL_InitSubSystem(SDL_INIT_AUDIO) ? 1 : 0;
		if (state) PLATFORM_INFO("bink: audio driver %s", SDL_GetCurrentAudioDriver());
		else PLATFORM_WARN("bink: no audio (%s); movies play silently", SDL_GetError());
	}
	return state == 1;
}

AVCodecContext* open_decoder(const AVCodecParameters* par, std::string* error) {
	const AVCodec* codec = avcodec_find_decoder(par->codec_id);
	if (!codec) {
		*error = std::string("no decoder for ") + avcodec_get_name(par->codec_id);
		return nullptr;
	}
	AVCodecContext* ctx = avcodec_alloc_context3(codec);
	int r = ctx ? avcodec_parameters_to_context(ctx, par) : AVERROR(ENOMEM);
	if (r >= 0) r = avcodec_open2(ctx, codec, nullptr);
	if (r < 0) {
		*error = std::string(codec->name) + ": " + av_error(r);
		avcodec_free_context(&ctx);
		return nullptr;
	}
	return ctx;
}

uint8_t clamp8(int v) { return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v)); }

void put_le32(std::FILE* f, uint32_t v) {
	const uint8_t b[4] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8), static_cast<uint8_t>(v >> 16),
	                      static_cast<uint8_t>(v >> 24)};
	std::fwrite(b, 1, 4, f);
}
void put_le16(std::FILE* f, uint16_t v) {
	const uint8_t b[2] = {static_cast<uint8_t>(v), static_cast<uint8_t>(v >> 8)};
	std::fwrite(b, 1, 2, f);
}

} // namespace

std::unique_ptr<Movie> Movie::open(const fs::path& path, std::string* error) {
	static std::once_flag log_once;
	std::call_once(log_once, [] { av_log_set_callback(ffmpeg_log); });

	std::error_code ec;
	const auto size = fs::file_size(path, ec);
	if (ec) {
		*error = "file not found";
		return nullptr;
	}
	std::unique_ptr<Movie> m(new Movie);
	m->file_size_ = size;
	// "file:" keeps a ':' in the path from being read as a protocol name.
	const std::string url = "file:" + path.string();
	int r = avformat_open_input(&m->fmt_, url.c_str(), av_find_input_format("bink"), nullptr);
	if (r < 0) {
		*error = av_error(r);
		return nullptr;
	}
	// The Bink header describes every stream; avformat_find_stream_info would
	// only decode frames to learn the same.
	for (unsigned i = 0; i < m->fmt_->nb_streams; ++i) {
		const AVCodecParameters* par = m->fmt_->streams[i]->codecpar;
		if (par->codec_type == AVMEDIA_TYPE_VIDEO && m->vindex_ < 0) {
			m->vindex_ = static_cast<int>(i);
		} else if (par->codec_type == AVMEDIA_TYPE_AUDIO) {
			if (m->aindex_ < 0) m->aindex_ = static_cast<int>(i); // Bink plays track 0 by default
			++m->audio_tracks_;
		}
	}
	if (m->vindex_ < 0) {
		*error = "no video stream";
		return nullptr;
	}
	const AVStream* vs = m->fmt_->streams[m->vindex_];
	m->width_ = static_cast<uint32_t>(vs->codecpar->width);
	m->height_ = static_cast<uint32_t>(vs->codecpar->height);
	m->frames_ = vs->duration > 0 ? static_cast<uint32_t>(vs->duration) : 0;
	const AVRational rate = av_inv_q(vs->time_base); // the demuxer's time base is one frame
	m->fps_num_ = static_cast<uint32_t>(rate.num);
	m->fps_den_ = static_cast<uint32_t>(std::max(rate.den, 1));
	if (!m->width_ || !m->height_ || !m->frames_ || !m->fps_num_) {
		*error = "bad header";
		return nullptr;
	}
	m->vdec_ = open_decoder(vs->codecpar, error);
	if (!m->vdec_) return nullptr;
	if (m->aindex_ >= 0) {
		std::string aerr;
		m->adec_ = open_decoder(m->fmt_->streams[m->aindex_]->codecpar, &aerr);
		if (!m->adec_) {
			PLATFORM_WARN("bink: %s: audio not playable (%s)", path.filename().string().c_str(), aerr.c_str());
			m->aindex_ = -1;
		}
	}
	m->pkt_ = av_packet_alloc();
	m->picture_ = av_frame_alloc();
	m->scratch_ = av_frame_alloc();
	if (!m->pkt_ || !m->picture_ || !m->scratch_) {
		*error = "out of memory";
		return nullptr;
	}
	if (m->adec_) m->open_audio_output();
	return m;
}

Movie::~Movie() {
	if (stream_) SDL_DestroyAudioStream(stream_); // also closes its device: the sound stops now
	if (dump_) std::fclose(dump_);
	av_frame_free(&picture_);
	av_frame_free(&scratch_);
	av_packet_free(&pkt_);
	avcodec_free_context(&vdec_);
	avcodec_free_context(&adec_);
	avformat_close_input(&fmt_);
}

void Movie::open_audio_output() {
	channels_ = adec_->ch_layout.nb_channels;
	rate_ = adec_->sample_rate;
	gain_ = config().master_volume;
	if (channels_ <= 0 || rate_ <= 0) return;

	if (const char* path = std::getenv("CIV3R_BINK_AUDIO_DUMP"); path && *path) {
		dump_ = std::fopen(path, "wb");
		if (dump_) {
			// 16-bit PCM WAV; the sizes are patched after every write.
			std::fwrite("RIFF", 1, 4, dump_);
			put_le32(dump_, 36);
			std::fwrite("WAVEfmt ", 1, 8, dump_);
			put_le32(dump_, 16);
			put_le16(dump_, 1);
			put_le16(dump_, static_cast<uint16_t>(channels_));
			put_le32(dump_, static_cast<uint32_t>(rate_));
			put_le32(dump_, static_cast<uint32_t>(rate_ * channels_ * 2));
			put_le16(dump_, static_cast<uint16_t>(channels_ * 2));
			put_le16(dump_, 16);
			std::fwrite("data", 1, 4, dump_);
			put_le32(dump_, 0);
			PLATFORM_INFO("bink: writing movie audio to %s", path);
		} else {
			PLATFORM_WARN("bink: cannot write %s", path);
		}
	}

	if (!audio_subsystem()) return;
	const SDL_AudioSpec spec{SDL_AUDIO_F32, channels_, rate_};
	// The device starts paused; start() resumes it. Audio is queued as it is
	// decoded; the callback only notes when the device takes it.
	std::string audio_error;
	stream_ = open_playback_stream(spec, on_pull, this, &audio_error);
	if (!stream_) {
		PLATFORM_WARN("bink: no audio device (%s); the movie plays silently", audio_error.c_str());
		return;
	}
	SDL_AudioSpec dev{};
	int dev_frames = 0;
	if (SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream_), &dev, &dev_frames) && dev.freq > 0)
		device_latency_ = static_cast<double>(dev_frames) / dev.freq;
}

bool Movie::read_video_frame() {
	for (;;) {
		const int r = av_read_frame(fmt_, pkt_);
		if (r < 0) {
			if (r != AVERROR_EOF) PLATFORM_WARN("bink: read error before frame %u: %s", current_ + 1, av_error(r).c_str());
			return false;
		}
		if (pkt_->stream_index == aindex_) decode_audio(pkt_);
		if (pkt_->stream_index != vindex_) {
			av_packet_unref(pkt_);
			continue;
		}
		// One packet is one frame; a frame that fails to decode keeps the
		// previous picture.
		int d = avcodec_send_packet(vdec_, pkt_);
		av_packet_unref(pkt_);
		if (d >= 0) d = avcodec_receive_frame(vdec_, scratch_);
		if (d >= 0) {
			std::swap(picture_, scratch_);
			av_frame_unref(scratch_);
			have_picture_ = true;
		} else {
			PLATFORM_WARN("bink: frame %u: %s", current_ + 1, av_error(d).c_str());
		}
		++current_;
		return true;
	}
}

bool Movie::decode_to(uint32_t n) {
	if (n == 0 || n > frames_) return false;
	if (n < current_) {
		// The bink demuxer always seeks back to the first frame.
		if (av_seek_frame(fmt_, vindex_, 0, AVSEEK_FLAG_BACKWARD) < 0) return false;
		avcodec_flush_buffers(vdec_);
		if (adec_) avcodec_flush_buffers(adec_);
		current_ = 0;
	}
	while (current_ < n)
		if (!read_video_frame()) return false;
	return true;
}

void Movie::decode_audio(const AVPacket* pkt) {
	// A Bink audio packet decodes to several blocks.
	int r = avcodec_send_packet(adec_, pkt);
	while (r >= 0) {
		r = avcodec_receive_frame(adec_, scratch_);
		if (r < 0) break;
		queue_audio(scratch_);
		av_frame_unref(scratch_);
	}
	if (r != AVERROR(EAGAIN)) PLATFORM_WARN("bink: audio before frame %u: %s", current_ + 1, av_error(r).c_str());
}

void Movie::queue_audio(const AVFrame* f) {
	// Float samples: planar from binkaudio_dct, interleaved from binkaudio_rdft.
	const int n = f->nb_samples, ch = channels_;
	mix_.resize(static_cast<size_t>(n) * ch);
	if (av_sample_fmt_is_planar(static_cast<AVSampleFormat>(f->format))) {
		for (int c = 0; c < ch; ++c) {
			const float* src = reinterpret_cast<const float*>(f->extended_data[c]);
			for (int i = 0; i < n; ++i) mix_[static_cast<size_t>(i) * ch + c] = src[i] * gain_;
		}
	} else {
		const float* src = reinterpret_cast<const float*>(f->extended_data[0]);
		for (size_t i = 0; i < mix_.size(); ++i) mix_[i] = src[i] * gain_;
	}
	if (stream_) {
		const int bytes = static_cast<int>(mix_.size() * sizeof(float));
		SDL_LockAudioStream(stream_);
		if (SDL_PutAudioStreamData(stream_, mix_.data(), bytes)) pushed_bytes_ += static_cast<uint64_t>(bytes);
		else PLATFORM_WARN("bink: SDL_PutAudioStreamData: %s", SDL_GetError());
		SDL_UnlockAudioStream(stream_);
	}
	if (dump_) dump_write(mix_.data(), mix_.size());
}

// SDL's audio thread, with the stream locked: the device wants more data.
void Movie::on_pull(void* self, SDL_AudioStream* stream, int, int) {
	Movie* m = static_cast<Movie*>(self);
	const uint64_t pos = m->pushed_bytes_ - static_cast<uint64_t>(std::max(SDL_GetAudioStreamQueued(stream), 0));
	// Requests that find nothing new (the sound has ended or starved) leave
	// the clock to run on from the last real one.
	if (m->pulled_ && pos == m->pull_pos_) return;
	m->pull_pos_ = pos;
	m->pull_at_ = std::chrono::steady_clock::now();
	m->pulled_ = true;
}

void Movie::dump_write(const float* samples, size_t count) {
	std::vector<int16_t> pcm(count);
	for (size_t i = 0; i < count; ++i)
		pcm[i] = static_cast<int16_t>(std::lrint(std::clamp(samples[i], -1.0f, 1.0f) * 32767.0f));
	std::fwrite(pcm.data(), sizeof(int16_t), count, dump_);
	dump_bytes_ += static_cast<uint32_t>(count * sizeof(int16_t));
	// Keep the header valid: the process may exit in the middle of a movie.
	std::fseek(dump_, 4, SEEK_SET);
	put_le32(dump_, 36 + dump_bytes_);
	std::fseek(dump_, 40, SEEK_SET);
	put_le32(dump_, dump_bytes_);
	std::fseek(dump_, 0, SEEK_END);
	std::fflush(dump_);
}

void Movie::copy_to(uint8_t* dst, ptrdiff_t pitch, uint32_t rows) const {
	// A first frame that failed to decode (already logged) leaves no picture.
	if (!have_picture_) return;
	// FFmpeg's bink decoder gives YUV 4:2:0, plus an alpha plane we ignore.
	const AVFrame* f = picture_;
	const uint32_t w = static_cast<uint32_t>(f->width);
	const uint32_t h = std::min(static_cast<uint32_t>(f->height), rows);
	// BT.601 in 16.16 fixed point. Bink 1 before revision 'k' uses video
	// (16-235) levels, 'k' full range; FFmpeg reports which.
	const bool full = f->color_range == AVCOL_RANGE_JPEG;
	const int y0 = full ? 0 : 16;
	const int ky = full ? 65536 : 76309;   // 1 or 255/219
	const int krv = full ? 91881 : 104597; // 1.402, scaled by 255/224 for video levels
	const int kgu = full ? 22554 : 25675;  // 0.344136
	const int kgv = full ? 46802 : 53279;  // 0.714136
	const int kbu = full ? 116130 : 132201; // 1.772
	for (uint32_t y = 0; y < h; ++y) {
		const uint8_t* py = f->data[0] + static_cast<ptrdiff_t>(y) * f->linesize[0];
		const uint8_t* pu = f->data[1] + static_cast<ptrdiff_t>(y / 2) * f->linesize[1];
		const uint8_t* pv = f->data[2] + static_cast<ptrdiff_t>(y / 2) * f->linesize[2];
		uint8_t* out = dst + static_cast<ptrdiff_t>(y) * pitch;
		for (uint32_t x = 0; x < w; ++x, out += 4) {
			const int l = (py[x] - y0) * ky + 32768;
			const int u = pu[x / 2] - 128, v = pv[x / 2] - 128;
			out[0] = clamp8((l + kbu * u) >> 16);
			out[1] = clamp8((l - kgu * u - kgv * v) >> 16);
			out[2] = clamp8((l + krv * v) >> 16);
			out[3] = 0;
		}
	}
}

void Movie::start() {
	if (started_) return;
	started_ = true;
	start_ = std::chrono::steady_clock::now();
	last_ = 0;
	if (stream_) SDL_ResumeAudioStreamDevice(stream_);
}

double Movie::clock() {
	if (!started_) return 0;
	const auto now = std::chrono::steady_clock::now();
	const double wall = std::chrono::duration<double>(now - start_).count();
	double t = wall;
	if (stream_) {
		uint64_t pos;
		std::chrono::steady_clock::time_point at;
		bool pulled;
		SDL_LockAudioStream(stream_);
		pos = pull_pos_;
		at = pull_at_;
		pulled = pulled_;
		SDL_UnlockAudioStream(stream_);
		if (pulled) {
			// The device takes a buffer at a time and plays it after the one
			// it is playing; the wall clock fills in between its requests, and
			// carries on alone once the sound has run out or stalls.
			const double frame_bytes = static_cast<double>(sizeof(float) * static_cast<size_t>(channels_));
			t = static_cast<double>(pos) / frame_bytes / rate_ - device_latency_ +
			    std::chrono::duration<double>(now - at).count();
		} else {
			// The first picture stays up until the sound starts, unless it never does.
			t = wall - kAudioStartTimeout;
		}
	}
	last_ = std::max(last_, t);
	return last_;
}

} // namespace platform::host::bink
