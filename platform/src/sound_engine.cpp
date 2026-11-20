// sound.dll replacement, part 1: sample loading, the type-1 wave sound
// engine, the mixer and the output device.
//
// The original DLL software-mixed WAV samples into one 22 kHz stream and gave
// MP3 music and some WAVs their own DirectSound buffers, all driven by a
// 30 ms multimedia timer that drained a command queue. Here one SDL audio
// callback does all of it: it drains the same commands, steps fades,
// runs the AMB sequencer and mixes every voice at the output rate. The
// observable state machine (when IsPlaying turns on and off, which calls
// fail with which code, what is destroyed when) follows the original; see
// docs/audio.md for what was simplified.

#include "platform/host/sound.h"
#include "profile.h"

#include "platform/clock.h"
#include "platform/host/config.h"
#include "platform/host/guest.h"
#include "platform/vfs.h"

#include <SDL3/SDL.h>
#include <miniaudio.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unordered_map>

namespace platform::host::snd {

namespace {

// ------------------------------------------------------------ file cache

std::mutex g_cache_mx;
std::unordered_map<std::string, std::weak_ptr<const Pcm>> g_wav_cache;
std::unordered_map<std::string, uint32_t> g_wav_fail; // host path -> error
std::unordered_map<std::string, std::weak_ptr<const Mp3Data>> g_mp3_cache;

bool read_file(const std::filesystem::path& p, std::vector<uint8_t>& out) {
	// ArcherRun.amb reaches its unit directory here; libstdc++ 13 reports
	// INT64_MAX for that stream's length (#359).
	std::error_code error;
	if (!std::filesystem::is_regular_file(p, error)) return false;
	std::ifstream in(p, std::ios::binary);
	if (!in) return false;
	in.seekg(0, std::ios::end);
	const auto size = in.tellg();
	if (size < 0) return false;
	out.resize(static_cast<size_t>(size));
	in.seekg(0);
	return static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), size));
}

uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }

// Finds a chunk inside the RIFF WAVE form, like mmioDescend(MMIO_FINDCHUNK).
const uint8_t* find_chunk(const std::vector<uint8_t>& f, const char* id, uint32_t* size) {
	size_t o = 12;
	const size_t end = std::min<size_t>(f.size(), 8 + static_cast<size_t>(le32(&f[4])));
	while (o + 8 <= end) {
		const uint32_t sz = le32(&f[o + 4]);
		if (std::memcmp(&f[o], id, 4) == 0) {
			*size = static_cast<uint32_t>(std::min<size_t>(sz, f.size() - (o + 8)));
			return &f[o + 8];
		}
		o += 8 + static_cast<size_t>(sz) + (sz & 1);
	}
	return nullptr;
}

// WAV parsing as the original's loader (FUN_10033aa0): RIFF/WAVE with a
// 'fmt ' and a 'data' chunk, optional 'smpl' (unity note and first loop).
// Non-PCM formats, which the original would have misread, go through
// miniaudio's decoder.
uint32_t parse_wav(const std::vector<uint8_t>& f, Pcm& out) {
	if (f.size() < 12 || std::memcmp(&f[0], "RIFF", 4) || std::memcmp(&f[8], "WAVE", 4)) return SND_BAD_WAVE;
	uint32_t fmt_size = 0, data_size = 0, smpl_size = 0;
	const uint8_t* fmt = find_chunk(f, "fmt ", &fmt_size);
	if (!fmt || fmt_size < 16) return SND_BAD_WAVE;
	const uint8_t* data = find_chunk(f, "data", &data_size);
	if (!data) return SND_BAD_WAVE;
	const uint16_t tag = le16(fmt), channels = le16(fmt + 2), align = le16(fmt + 12), bits = le16(fmt + 14);
	const uint32_t rate = le32(fmt + 4);
	if (!channels || !rate || !align) return SND_BAD_WAVE;
	out.rate = rate;
	out.data_bytes = data_size;
	if (const uint8_t* smpl = find_chunk(f, "smpl", &smpl_size); smpl && smpl_size >= 36) {
		out.unity_note = static_cast<int>(std::min(le32(smpl + 12), 127u));
		const uint32_t loops = le32(smpl + 28);
		if (loops && smpl_size >= 36 + 24) {
			out.has_loop = true;
			out.loop_start = le32(smpl + 36 + 8);
			out.loop_end = le32(smpl + 36 + 12) + 1;
		}
	}
	if (tag == 1 && (bits == 16 || bits == 8) && channels <= 2) {
		const uint32_t bytes = bits / 8;
		if (align < channels * bytes) return SND_BAD_WAVE;
		out.channels = channels;
		out.frames = data_size / align;
		out.data.resize(static_cast<size_t>(out.frames) * channels);
		for (uint32_t i = 0; i < out.frames; ++i) {
			for (uint32_t ch = 0; ch < channels; ++ch) {
				const uint8_t* q = data + static_cast<size_t>(i) * align + ch * bytes;
				out.data[static_cast<size_t>(i) * channels + ch] = static_cast<int16_t>(bits == 16 ? le16(q) : (q[0] - 128) << 8);
			}
		}
	} else {
		ma_decoder_config cfg = ma_decoder_config_init(ma_format_s16, 0, 0);
		cfg.encodingFormat = ma_encoding_format_wav;
		ma_decoder dec;
		if (ma_decoder_init_memory(f.data(), f.size(), &cfg, &dec) != MA_SUCCESS) return SND_BAD_WAVE;
		out.channels = std::min<uint32_t>(dec.outputChannels, 2);
		out.rate = dec.outputSampleRate;
		std::vector<int16_t> tmp(4096 * dec.outputChannels);
		ma_uint64 n = 0;
		while (ma_decoder_read_pcm_frames(&dec, tmp.data(), 4096, &n) == MA_SUCCESS && n) {
			for (ma_uint64 i = 0; i < n; ++i)
				for (uint32_t ch = 0; ch < out.channels; ++ch) out.data.push_back(tmp[i * dec.outputChannels + ch]);
		}
		ma_decoder_uninit(&dec);
		out.frames = static_cast<uint32_t>(out.data.size() / out.channels);
	}
	if (out.has_loop && (out.loop_start >= out.frames || out.loop_end <= out.loop_start)) out.has_loop = false;
	if (out.has_loop) out.loop_end = std::min(out.loop_end, out.frames);
	out.length_ms = static_cast<uint32_t>(static_cast<uint64_t>(out.frames) * 1000 / out.rate);
	return SND_OK;
}

// Pitch tables of the original (0x1005b6e8): 2^(n/12) for n = -12..12. The
// software path interpolates linearly within a semitone.
constexpr double kSemitone[25] = {
	0.5, 0.52973154717964765, 0.56123102415468651, 0.59460355750136051, 0.62996052494743660,
	0.66741992708501718, 0.70710678118654757, 0.74915353843834076, 0.79370052598409979,
	0.84089641525371450, 0.89089871814033927, 0.94387431268169353, 1.0, 1.0594630943592953,
	1.1224620483093730, 1.1892071150027210, 1.2599210498948732, 1.3348398541700344,
	1.4142135623730951, 1.4983070768766815, 1.5874010519681994, 1.6817928305074290,
	1.7817974362806785, 1.8877486253633868, 2.0,
};

// DirectSound buffers got 1000*ln(x/127) hundredths of a dB.
double ds_gain(double level) {
	const int x = static_cast<int>(std::min(level, 1.0) * 127.0);
	return x <= 0 ? 0.0 : std::pow(x / 127.0, std::log(10.0) / 2.0);
}

// Balance law of the original (FUN_10036a90) on a 16.16 volume.
void balance(int32_t v16, int pan, float* gl, float* gr) {
	int32_t l = v16, r = v16;
	if (pan) {
		const int32_t d = static_cast<int32_t>(static_cast<int64_t>(v16) * pan / (pan < 0 ? 64 : 63));
		l = v16 - d;
		r = v16 + d;
	}
	*gl = static_cast<float>(std::clamp(l, 0, 65536)) / 65536.0f;
	*gr = static_cast<float>(std::clamp(r, 0, 65536)) / 65536.0f;
}

std::shared_ptr<const Pcm> load_wav(const std::string& guest_path, uint32_t* err) {
	const auto host = platform::vfs::to_host(guest_path);
	if (!host) {
		*err = SND_FILE;
		return nullptr;
	}
	const std::string key = host->string();
	{
		std::lock_guard lk(g_cache_mx);
		if (auto it = g_wav_cache.find(key); it != g_wav_cache.end())
			if (auto p = it->second.lock()) return p;
		if (auto it = g_wav_fail.find(key); it != g_wav_fail.end()) {
			*err = it->second;
			return nullptr;
		}
	}
	std::vector<uint8_t> bytes;
	auto pcm = std::make_shared<Pcm>();
	uint32_t e = read_file(*host, bytes) ? parse_wav(bytes, *pcm) : SND_FILE;
	std::lock_guard lk(g_cache_mx);
	if (e != SND_OK) {
		RC_DEBUG("sound: cannot load %s (error %#x)", guest_path.c_str(), e);
		g_wav_fail[key] = e;
		*err = e;
		return nullptr;
	}
	g_wav_cache[key] = pcm;
	return pcm;
}

std::shared_ptr<const Mp3Data> load_mp3(const std::string& guest_path) {
	const auto host = platform::vfs::to_host(guest_path);
	if (!host) return nullptr;
	const std::string key = host->string();
	{
		std::lock_guard lk(g_cache_mx);
		if (auto it = g_mp3_cache.find(key); it != g_mp3_cache.end())
			if (auto p = it->second.lock()) return p;
	}
	auto d = std::make_shared<Mp3Data>();
	if (!read_file(*host, d->bytes)) {
		RC_DEBUG("sound: cannot read %s", guest_path.c_str());
		return nullptr;
	}
	std::lock_guard lk(g_cache_mx);
	g_mp3_cache[key] = d;
	return d;
}

// Decodes to stereo float at the file's own rate.
Decoder open_decoder(const Mp3Data& mp3) {
	Decoder d(new ma_decoder);
	ma_decoder_config cfg = ma_decoder_config_init(ma_format_f32, 2, 0);
	cfg.encodingFormat = ma_encoding_format_mp3;
	if (ma_decoder_init_memory(mp3.bytes.data(), mp3.bytes.size(), &cfg, d.get()) != MA_SUCCESS) {
		delete d.release(); // never initialised: nothing to uninit
		return nullptr;
	}
	return d;
}

} // namespace

void DecoderDeleter::operator()(ma_decoder* d) const {
	ma_decoder_uninit(d);
	delete d;
}

// The path decides between MP3 and WAV exactly like the original: a
// case-sensitive "mp3"/"MP3" anywhere (FUN_10033aa0).
WaveData read_wave(const std::string& guest_path) {
	WaveData d;
	if (guest_path.find("mp3") != std::string::npos || guest_path.find("MP3") != std::string::npos) {
		d.mp3 = load_mp3(guest_path);
		if (d.mp3) d.dec = open_decoder(*d.mp3);
		if (!d.dec) {
			d.mp3.reset();
			d.err = SND_FILE;
		}
		return d;
	}
	d.pcm = load_wav(guest_path, &d.err);
	return d;
}

// ================================================================ WaveSound

WaveSound::WaveSound() { set_fade_down(1000); }

// Slot 4 Load (FUN_1003bba0 / FUN_10033aa0): a loaded sound is unloaded
// first, even if the new file fails.
uint32_t WaveSound::install(WaveData d) {
	if (loaded()) unload();
	if (d.err != SND_OK) return d.err;
	if (d.dec) {
		mp3 = std::move(d.mp3);
		dec = std::move(d.dec);
		src_rate = dec->outputSampleRate;
		blk_len = blk_pos = 0;
		e2 |= E2_MP3 | E2_DS;
		ef |= EF_LOADED;
		length_ms = 0; // the original never computes it for MP3s
		return SND_OK;
	}
	pcm = std::move(d.pcm);
	src_rate = pcm->rate;
	length_ms = pcm->length_ms;
	if ((ef & EF_STATIC) || pcm->data_bytes < 0x20000) ef |= EF_STATIC;
	if (bf & (BF_DS | BF_HW | BF_3D)) e2 |= E2_DS;
	if (is_ds()) ef &= ~EF_STATIC; // one DirectSound buffer: a single voice
	ef |= EF_LOADED;
	stream_pos = 0;
	return SND_OK;
}

// FUN_1003bd30 + FUN_10035810: free the data.
void WaveSound::unload() {
	copies.clear();
	dec.reset();
	pcm.reset();
	mp3.reset();
	ef &= ~EF_LOADED;
	e2 &= ~E2_MP3;
	mask = 0;
	for (auto& i : inst) i.on = false;
	vprimed = false;
}

// FUN_10034d40: back to the start, fades cleared, volume restored.
void WaveSound::rewind() {
	stream_pos = 0;
	blk_len = blk_pos = 0;
	vprimed = false;
	if (dec) ma_decoder_seek_to_pcm_frame(dec.get(), 0);
	e2 &= ~(E2_FADE_UP | E2_RAMP);
	ef &= ~(EF_FADING | EF_DONE | 0x80u);
	cur16 = nominal16;
	level = nominal16 / 65536.0;
	set_fade_down(fade_ms);
	reset_instances();
}

void WaveSound::reset_instances() {
	mask = 0;
	for (auto& i : inst) i = Instance{};
}

// Slot 16 (FUN_1003c280 / FUN_10036910).
void WaveSound::set_volume(int v) {
	v = std::clamp(v, 0, 127);
	volume = v;
	nominal16 = v ? (v + 1) << 9 : 0;
	if (!(ef & EF_FADING)) {
		cur16 = nominal16;
		level = nominal16 / 65536.0;
	}
	if (is_static()) {
		for (auto& i : inst) {
			i.vol16 = static_cast<int32_t>(level * 65536.0);
			i.pan = pan;
		}
	}
}

void WaveSound::set_pan(int p) { pan = std::clamp(p, -64, 63); }

// Slot 18 (FUN_100399e0): the engine loop bit and every instance's.
void WaveSound::set_loop(bool on) {
	ef = on ? ef | EF_LOOP : ef & ~EF_LOOP;
	for (auto& i : inst) i.loop = on;
}

// Slot 39 (FUN_1003c3c0).
void WaveSound::set_pitch(int c) {
	if (c < -1200 || c > 1200) c %= 1200;
	pitch_cents = c;
	const int s = c / 100, frac = std::abs(c % 100);
	const int i = s + 12, j = std::clamp(c >= 0 ? s + 13 : s + 11, 0, 24);
	ratio = kSemitone[i] + (kSemitone[j] - kSemitone[i]) * frac * 0.01;
}

// Slot 27 (FUN_1003c520 + base FUN_1002d0c0).
void WaveSound::set_flags(uint32_t f) {
	if (f & 2) loop_field = 1;
	if (f & 1) bf |= BF_STATIC;
	if (f & 4) bf |= BF_DEFERRED;
	if (f & 0x40) bf |= BF_3D;
	if (f & 0x80) bf |= BF_ONESHOT;
	if (!(f & 4) && (f & 0x10)) bf |= BF_HW;
	if (!(f & 4) && (f & 0x100)) bf |= BF_DS;
	if (f & 0x400) bf |= BF_FULL;
	if (f & 1) ef |= EF_STATIC; // FUN_10039a50; a loaded sound is "reloaded" as static
	if (f & 0x40) e2 |= E2_3D;
	if (f & 0x100) e2 |= E2_DS;
	if (f & 0x200) e2 |= E2_SUCCESSOR;
	if (f & 2) set_loop(true);
	if (f & 0x400) e2 |= E2_FULL_DECODE;
}

// Slot 28 (FUN_1003c710 + FUN_1002d150).
uint32_t WaveSound::get_flags() const {
	uint32_t r = 0;
	if (loop_field) r |= 2;
	if (bf & BF_STATIC) r |= 1;
	if (bf & BF_3D) r |= 0x40;
	if (bf & BF_DEFERRED) r |= 4;
	if (bf & BF_HW) r |= 0x10;
	if (bf & BF_ONESHOT) r |= 0x80;
	if (bf & BF_DS) r |= 0x100;
	if (pcm && pcm->has_loop) r |= 8;
	return r;
}

// Slot 1 (FUN_10036bb0): the fade-down rate, from the current level.
void WaveSound::set_fade_down(uint32_t ms) {
	fade_ms = ms;
	const uint32_t ticks = static_cast<uint32_t>(ms / kTickMs);
	step = ms > kTickMs && ticks ? level / ticks : level;
}

// Slot 21 (FUN_10036d20): the fade-up rate.
void WaveSound::set_fade_up(uint32_t ms) {
	fade_ms = ms;
	const uint32_t ticks = static_cast<uint32_t>(ms / kTickMs);
	step = -(ms > kTickMs && ticks ? level / ticks : level);
}

// Slot 10 (FUN_10036220): fade in the direction of the last rate set.
uint32_t WaveSound::start_fade() {
	if (!(ef & EF_ACTIVE) || (ef & EF_DONE)) return SND_FADE_IDLE;
	ef |= EF_FADING;
	return SND_OK;
}

// Slot 12 (FUN_100362e0): fade up from silence to the current volume.
uint32_t WaveSound::fade_in() {
	if (!(ef & EF_ACTIVE) || (ef & EF_DONE)) return SND_FADE_IDLE;
	ef |= EF_FADING;
	target = level;
	level = 0;
	e2 |= E2_FADE_UP;
	if (step > 0) step = -step;
	return SND_OK;
}

// Slot 13 (FUN_1003c2f0 / FUN_100363d0): from `start` to `end`. 0 is
// silence and -1 the current volume; the sound keeps playing at the end.
void WaveSound::ramp(int end, int start, uint32_t ms) {
	auto conv = [&](int v) -> int32_t {
		if (v == -1) return cur16;
		if (v == 0) return 0;
		return (std::clamp(v, 0, 127) + 1) * 0x200;
	};
	const int32_t e = conv(end), s = conv(start);
	target = e / 65536.0;
	level = s / 65536.0;
	const uint32_t ticks = static_cast<uint32_t>(ms / kTickMs);
	step = ms > kTickMs && ticks ? (level - target) / ticks : static_cast<double>(s - e);
	e2 |= E2_RAMP;
}

// The static half of Play (FUN_10035b90): one more overlapping instance.
int WaveSound::start_instance() {
	int k = 0;
	while (k < 16 && (mask >> k & 1)) ++k;
	if (k == 16) return -1;
	Instance& i = inst[k];
	i = Instance{};
	i.on = true;
	i.ratio = ratio;
	i.vol16 = static_cast<int32_t>(level * 65536.0);
	i.pan = pan;
	i.loop = (ef & EF_LOOP) || (pcm && pcm->has_loop);
	i.delay_ms = start_delay;
	mask |= static_cast<uint16_t>(1u << k);
	ef &= ~EF_DONE;
	return k;
}

// FUN_10033540: an MP3 restarts from the beginning on every Play.
void WaveSound::prime_stream() {
	if (!(e2 & E2_MP3)) return;
	if (dec) ma_decoder_seek_to_pcm_frame(dec.get(), 0);
	blk_len = blk_pos = 0;
	vprimed = false;
}

// Slot 7 Play (FUN_1003bee0). Like the original, it succeeds even when all
// 16 instances are busy.
uint32_t WaveSound::play(WaveData* reload) {
	Engine& en = engine();
	if ((ef & EF_ACTIVE) && !(ef & EF_STATIC)) return SND_ALREADY_PLAYING;
	if (!en.wave_dev) return SND_DISABLED;
	if (del_pending) return SND_DELETE_PENDING;
	if (!loaded()) {
		rewind();
		if (!(bf & BF_DEFERRED)) return SND_NOT_PLAYING;
		// No `reload` only if the timer unloaded the sound after the caller looked.
		if (install(reload ? std::move(*reload) : read_wave(name)) != SND_OK) return SND_FILE;
	}
	if (is_static()) start_instance();
	if (ef & EF_ACTIVE) return SND_OK;
	if (is_ds()) {
		ef &= ~EF_DONE;
		prime_stream();
	}
	en.post(WaveCmd{1, this});
	return SND_OK;
}

// Commands 2/3/4: out of the mix, every instance reset.
void WaveSound::stop_now() {
	ef |= EF_DONE;
	reset_instances();
	ef &= ~EF_ACTIVE;
	for (auto& c : copies) {
		engine().remove_active(c.get());
		c->ef |= EF_DONE;
		c->reset_instances();
		c->ef &= ~EF_ACTIVE;
	}
}

// Fades and ramps, once per callback with the per-tick steps of the
// original scaled to the elapsed time.
void WaveSound::step_level(double dt_ms) {
	const double k = dt_ms / kTickMs;
	if (e2 & E2_RAMP) {
		const double d = std::abs(step) * k;
		if (level > target) level = std::max(target, level - d);
		else level = std::min(target, level + d);
		if (level == target) e2 &= ~E2_RAMP;
	} else if (ef & EF_FADING) {
		if ((e2 & E2_FADE_UP) || step < 0) {
			const double top = (e2 & E2_FADE_UP) ? target : nominal16 / 65536.0;
			level = std::min(top, level + std::abs(step) * k);
			if (level >= top) {
				ef &= ~EF_FADING;
				e2 &= ~E2_FADE_UP;
			}
		} else {
			level = std::max(0.0, level - step * k);
			if (level <= 0) {
				// A downward fade ends the sound (FUN_100376e0).
				ef |= EF_DONE;
				ef &= ~EF_FADING;
				if (clear_slot) e2 |= E2_SUCCESSOR | E2_CLEAR_SLOT;
			}
		}
	}
	// Only the software mixer stepped +0x1d8; DirectSound sounds keep the
	// SetVolume level there, which is what a later Ramp(-1, ...) restores.
	if (!is_ds()) cur16 = static_cast<int32_t>(level * 65536.0);
}

void WaveSound::mix(float* out, uint32_t frames, uint32_t out_rate) {
	if (is_static() && !is_ds()) mix_instances(out, frames, out_rate);
	else mix_stream(out, frames, out_rate);
}

void WaveSound::mix_instances(float* out, uint32_t frames, uint32_t out_rate) {
	if (!pcm || !pcm->frames) {
		mask = 0;
		ef |= EF_DONE;
		return;
	}
	const Pcm& p = *pcm;
	const int16_t* d = p.data.data();
	const bool stereo = p.channels == 2;
	const double fade = (ef & EF_FADING) || (e2 & E2_RAMP) ? (nominal16 ? level * 65536.0 / nominal16 : 0.0) : 1.0;
	for (int k = 0; k < 16; ++k) {
		if (!(mask >> k & 1)) continue;
		Instance& in = inst[k];
		float gl, gr;
		balance(in.vol16, in.pan, &gl, &gr);
		gl *= static_cast<float>(fade);
		gr *= static_cast<float>(fade);
		const double inc = in.ratio * p.rate / out_rate;
		const uint32_t lend = in.loop && p.has_loop ? p.loop_end : p.frames;
		const uint32_t lstart = in.loop && p.has_loop ? p.loop_start : 0;
		uint32_t f = 0;
		if (in.delay_ms > 0) {
			const uint32_t skip = std::min<uint32_t>(frames, static_cast<uint32_t>(in.delay_ms * out_rate / 1000.0) + 1);
			in.delay_ms -= skip * 1000.0 / out_rate;
			f = skip;
		}
		bool ended = false;
		for (; f < frames; ++f) {
			const uint32_t a = static_cast<uint32_t>(in.pos);
			if (a >= lend) {
				if (!in.loop) {
					ended = true;
					break;
				}
				in.pos -= lend - lstart;
				--f;
				continue;
			}
			uint32_t b = a + 1;
			if (b >= lend) b = in.loop ? lstart : a;
			const float t = static_cast<float>(in.pos - a);
			float l, r;
			if (stereo) {
				l = d[2 * a] + (d[2 * b] - d[2 * a]) * t;
				r = d[2 * a + 1] + (d[2 * b + 1] - d[2 * a + 1]) * t;
			} else {
				l = r = d[a] + (d[b] - d[a]) * t;
			}
			out[2 * f] += l * (1.0f / 32768.0f) * gl;
			out[2 * f + 1] += r * (1.0f / 32768.0f) * gr;
			in.pos += inc;
		}
		if (ended) {
			in.on = false;
			mask &= static_cast<uint16_t>(~(1u << k));
		}
	}
	if (!mask) ef |= EF_DONE;
}

// The next source frame of a stream (stereo). At the end of the data a
// looping sound starts over, a playlist track with a successor hands over
// to it (gapless, in the same voice), anything else ends.
bool WaveSound::stream_frame(float* fr) {
	for (int guard = 0; guard < 2; ++guard) {
		if (dec) {
			if (blk_pos >= blk_len) {
				ma_uint64 n = 0;
				const ma_result r = ma_decoder_read_pcm_frames(dec.get(), blk, sizeof blk / sizeof blk[0] / 2, &n);
				if (r != MA_SUCCESS && r != MA_AT_END) RC_WARN("sound: %s: MP3 decoding failed (%d)", name.c_str(), r);
				blk_len = static_cast<uint32_t>(n);
				blk_pos = 0;
			}
			if (blk_pos < blk_len) {
				fr[0] = blk[2 * blk_pos];
				fr[1] = blk[2 * blk_pos + 1];
				++blk_pos;
				return true;
			}
		} else if (pcm) {
			const uint32_t end = (ef & EF_LOOP) && pcm->has_loop ? pcm->loop_end : pcm->frames;
			if (stream_pos < end) {
				const int16_t* s = &pcm->data[stream_pos * pcm->channels];
				fr[0] = s[0] * (1.0f / 32768.0f);
				fr[1] = (pcm->channels == 2 ? s[1] : s[0]) * (1.0f / 32768.0f);
				++stream_pos;
				return true;
			}
		}
		if (!(ef & EF_LOOP)) return false;
		if (dec) {
			ma_decoder_seek_to_pcm_frame(dec.get(), 0);
			blk_len = blk_pos = 0;
		} else if (pcm) {
			stream_pos = pcm->has_loop ? pcm->loop_start : 0;
		}
	}
	return false;
}

void WaveSound::mix_stream(float* out, uint32_t frames, uint32_t out_rate) {
	WaveSound* src = this;
	float gl, gr;
	auto gains = [&] {
		if (src->is_ds()) {
			const float a = static_cast<float>(ds_gain(src->level));
			balance(static_cast<int32_t>(a * 65536.0f), src->pan, &gl, &gr);
		} else {
			balance(static_cast<int32_t>(src->level * 65536.0), src->pan, &gl, &gr);
		}
	};
	// Reads the next frame, following handovers to successors.
	auto next = [&](float* fr) {
		while (!src->stream_frame(fr)) {
			WaveSound* n = src->successor;
			if (!n || (src->ef & EF_LOOP)) return false;
			// FUN_100376e0: the successor inherits the voice and its volume
			// and fade state; the old track is finished and destroyed.
			n->level = src->level;
			n->target = src->target;
			n->step = src->step;
			n->cur16 = src->cur16;
			n->nominal16 = src->nominal16;
			n->ef |= src->ef & EF_FADING;
			n->e2 |= src->e2 & (E2_RAMP | E2_FADE_UP);
			n->ef = (n->ef & ~EF_DONE) | EF_ACTIVE;
			n->clear_slot = src->clear_slot;
			if (src->owner) {
				src->owner->current = n;
				if (src->owner->pending == n) src->owner->pending = nullptr;
			}
			n->owner = src->owner;
			src->successor = nullptr;
			src->ef |= EF_DONE;
			src->e2 |= E2_SUCCESSOR;
			src->owner = nullptr;
			engine().add_active(n);
			src = n;
			gains();
		}
		return true;
	};
	if (!vprimed) {
		if (!next(va) || !next(vb)) {
			ef |= EF_DONE;
			return;
		}
		vfrac = 0;
		vprimed = true;
	}
	gains();
	bool ended = false;
	for (uint32_t f = 0; f < frames; ++f) {
		const float t = static_cast<float>(vfrac);
		out[2 * f] += (va[0] + (vb[0] - va[0]) * t) * gl;
		out[2 * f + 1] += (va[1] + (vb[1] - va[1]) * t) * gr;
		vfrac += src->ratio * src->src_rate / out_rate;
		while (vfrac >= 1.0) {
			vfrac -= 1.0;
			va[0] = vb[0];
			va[1] = vb[1];
			if (!next(vb)) {
				ended = true;
				break;
			}
		}
		if (ended) break;
	}
	if (src != this) {
		std::copy(std::begin(va), std::end(va), src->va);
		std::copy(std::begin(vb), std::end(vb), src->vb);
		src->vfrac = vfrac;
		src->vprimed = !ended;
		vprimed = false;
		if (ended) src->ef |= EF_DONE;
	} else if (ended) {
		ef |= EF_DONE;
		vprimed = false;
	}
}

// ================================================================ Engine

namespace {

Engine g_engine;

// Debug dump of the mixed output (CIV3R_AUDIO_DUMP): 16-bit stereo WAV
// whose header is rewritten after every block, because the scripted
// "quit" ends the process without running destructors.
struct Dump {
	FILE* f = nullptr;
	uint32_t bytes = 0;
	void open(const char* path, uint32_t rate) {
		f = std::fopen(path, "wb");
		if (!f) {
			RC_WARN("sound: cannot write %s", path);
			return;
		}
		header(rate);
		RC_INFO("sound: writing the mixed output to %s", path);
	}
	void header(uint32_t rate) {
		uint8_t h[44];
		auto put32 = [&](int o, uint32_t v) { std::memcpy(h + o, &v, 4); };
		auto put16 = [&](int o, uint16_t v) { std::memcpy(h + o, &v, 2); };
		std::memcpy(h, "RIFF", 4);
		put32(4, 36 + bytes);
		std::memcpy(h + 8, "WAVEfmt ", 8);
		put32(16, 16);
		put16(20, 1);
		put16(22, 2);
		put32(24, rate);
		put32(28, rate * 4);
		put16(32, 4);
		put16(34, 16);
		std::memcpy(h + 36, "data", 4);
		put32(40, bytes);
		std::fseek(f, 0, SEEK_SET);
		std::fwrite(h, 1, 44, f);
		std::fseek(f, 0, SEEK_END);
	}
	void write(const float* s, uint32_t frames, uint32_t rate) {
		if (!f) return;
		std::vector<int16_t> buf(frames * 2);
		for (uint32_t i = 0; i < frames * 2; ++i) buf[i] = static_cast<int16_t>(std::lrint(std::clamp(s[i], -1.0f, 1.0f) * 32767.0f));
		std::fwrite(buf.data(), 2, buf.size(), f);
		bytes += frames * 4;
		header(rate);
		std::fflush(f);
	}
};

struct Output {
	SDL_AudioStream* stream = nullptr;
	Dump dump;
	bool virtual_time = false;      // deterministic mode: rendered from the pump
	uint64_t virtual_start_us = 0;  // virtual time when output opened
	uint64_t virtual_frames = 0;    // frames rendered since then
};
Output g_out;

constexpr uint32_t kBlock = 662; // 15 ms at 44.1 kHz: the engine ticks once per block

// SDL's audio thread: render what the device asks for, one tick at a time.
void SDLCALL on_pull(void*, SDL_AudioStream* stream, int bytes, int) {
	float buf[2 * kBlock];
	for (int frames = (bytes + 7) / 8; frames > 0; frames -= static_cast<int>(kBlock)) {
		const uint32_t n = std::min(static_cast<uint32_t>(frames), kBlock);
		g_engine.render(buf, n);
		if (!SDL_PutAudioStreamData(stream, buf, static_cast<int>(n * 8))) RC_ERROR("sound: %s", SDL_GetError());
	}
}

bool open_device(SDL_AudioStreamCallback pull) {
	if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
		RC_ERROR("sound: no audio (%s); the game runs without sound", SDL_GetError());
		return false;
	}
	const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, static_cast<int>(g_engine.out_rate)};
	g_out.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, pull, nullptr);
	if (!g_out.stream) {
		RC_ERROR("sound: cannot open the audio device (%s); the game runs without sound", SDL_GetError());
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		return false;
	}
	return true;
}

// Watch mode: the pump renders in bursts, a frame's worth or more apart, so
// a little silence ahead of the first block keeps the device from running dry
// between them. A queue that grew anyway (the clock fell behind and caught up)
// is dropped rather than heard late.
void play_virtual(const float* buf, uint32_t frames) {
	int queued = SDL_GetAudioStreamQueued(g_out.stream);
	if (queued > static_cast<int>(g_engine.out_rate / 2 * 8)) {
		SDL_ClearAudioStream(g_out.stream);
		queued = 0;
	}
	if (queued <= 0) {
		const std::vector<float> lead(g_engine.out_rate / 20 * 2);
		SDL_PutAudioStreamData(g_out.stream, lead.data(), static_cast<int>(lead.size() * sizeof(float)));
	}
	if (!SDL_PutAudioStreamData(g_out.stream, buf, static_cast<int>(frames * 8))) RC_ERROR("sound: %s", SDL_GetError());
}

} // namespace

Engine& engine() { return g_engine; }

#ifdef CIV3_SHADOW
std::string describe() {
	std::lock_guard lk(g_engine.mx);
	std::string out = "sound " + std::to_string(g_engine.active.size()) + " waves " + std::to_string(g_engine.seqs.size()) +
	                  " sequences, commands";
	for (const WaveCmd& c : g_engine.wave_cmds) out += " " + std::to_string(c.type);
	out += ";";
	for (const MidiCmd& c : g_engine.midi_cmds) out += " " + std::to_string(c.type);
	return out + "\n";
}
#endif

void advance_virtual_time() {
	if (!g_out.virtual_time) return;
	const uint64_t due = (platform::clock::now_us() - g_out.virtual_start_us) * g_engine.out_rate / 1000000;
	float buf[2 * kBlock];
	while (g_out.virtual_frames < due) {
		const uint32_t n = static_cast<uint32_t>(std::min<uint64_t>(kBlock, due - g_out.virtual_frames));
		g_engine.render(buf, n);
		g_out.virtual_frames += n;
		// The shadow check's copy shares the game's device.
		if (g_out.stream && !rc::in_shadow_copy()) play_virtual(buf, n);
	}
}

// The output goes through SDL, like Bink's, so SDL_AUDIO_DRIVER applies
// (dummy for headless runs).
bool Engine::open_output() {
	if (g_out.stream || g_out.virtual_time) return true;
	if (const char* dump = std::getenv("CIV3R_AUDIO_DUMP"); dump && *dump) g_out.dump.open(dump, out_rate);
	if (platform::clock::deterministic()) {
		g_out.virtual_time = true;
		g_out.virtual_start_us = platform::clock::now_us();
		RC_INFO("sound: driven by the virtual clock");
		// What the device plays is fed from the pump, not pulled by it.
		if (!platform::clock::watching() || !open_device(nullptr)) return true;
	} else if (!open_device(on_pull)) {
		return false;
	}
	SDL_ResumeAudioStreamDevice(g_out.stream);
	const char* device = SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(g_out.stream));
	RC_INFO("sound: output on %s (%s)", device ? device : "?", SDL_GetCurrentAudioDriver());
	return true;
}

// Not under Engine::mx: destroying the stream waits for on_pull, which may
// be waiting for the lock.
void Engine::close_output() {
	if (!g_out.stream) return;
	SDL_DestroyAudioStream(g_out.stream);
	g_out.stream = nullptr;
	SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void Engine::add_active(WaveSound* w) {
	if (std::find(active.begin(), active.end(), w) == active.end()) active.push_back(w);
}

void Engine::remove_active(WaveSound* w) {
	active.erase(std::remove(active.begin(), active.end(), w), active.end());
}

bool Engine::is_active(WaveSound* w) const { return std::find(active.begin(), active.end(), w) != active.end(); }

void Engine::destroy_wave(WaveSound* w) {
	remove_active(w);
	for (auto& c : wave_cmds)
		if (c.wave == w) c.wave = nullptr;
	if (w->owner) {
		if (w->owner->current && w->owner->current->successor == w) w->owner->current->successor = nullptr;
		if (w->owner->current == w) w->owner->current = nullptr;
		if (w->owner->pending == w) w->owner->pending = nullptr;
		w->owner = nullptr;
	}
	for (WaveSound* a : active)
		if (a->successor == w) a->successor = nullptr;
	if (w->guest) {
		guest_waves.erase(w->guest);
		guest_graveyard.push_back(w->guest);
		w->guest = 0;
	}
	wave_graveyard.emplace_back(w);
}

void Engine::destroy_playlist(Playlist* p) {
	for (WaveSound* a : active)
		if (a->owner == p) a->owner = nullptr;
	for (auto& cmd : wave_cmds)
		if (cmd.list == p) cmd.list = nullptr;
	guest_graveyard.push_back(p->guest);
	guest_playlists.erase(p->guest);
}

void Engine::collect() {
	wave_graveyard.clear();
	for (uint32_t g : guest_graveyard) gfree(g);
	guest_graveyard.clear();
	amb_collect_instruments();
}

// Stop notification (0x7ee type 5, FUN_1003be10): volume restored, rewound.
void Engine::notify_stopped(WaveSound* w) {
	w->set_volume(w->volume);
	w->rewind();
	w->del_pending = false;
}

// Unload notification (0x7ee type 3): data freed, the object destroyed
// unless it is a deferred-load sound.
void Engine::notify_unloaded(WaveSound* w) {
	if (w->loaded()) w->unload();
	w->del_pending = false;
	if (!(w->bf & WaveSound::BF_DEFERRED)) destroy_wave(w);
}

// The Wave_Device command queue (FUN_1000cf90). Notifications the original
// posted to its sound thread are handled right here.
void Engine::wave_tick() {
	while (!wave_cmds.empty()) {
		const WaveCmd c = wave_cmds.front();
		wave_cmds.pop_front();
		WaveSound* w = c.wave;
		switch (c.type) {
		case 1: // start
			if (w && !(w->ef & WaveSound::EF_ACTIVE) && !w->del_pending) {
				add_active(w);
				w->ef |= WaveSound::EF_ACTIVE;
			}
			break;
		case 2: // stop
			if (!w) break;
			remove_active(w);
			w->stop_now();
			if (!(w->bf & WaveSound::BF_DEFERRED)) notify_stopped(w);
			else notify_unloaded(w);
			break;
		case 3: // stop and unload
			if (!w) break;
			remove_active(w);
			w->stop_now();
			notify_unloaded(w);
			break;
		case 4: // delete
			if (!w) break;
			if (w->ef & WaveSound::EF_ACTIVE) {
				remove_active(w);
				w->stop_now();
			}
			destroy_wave(w);
			break;
		case 0xe: // playlist fade: current->Ramp
			if (c.list && c.list->current) {
				if (c.a == 0) c.list->current->ramp(0, -1, static_cast<uint32_t>(c.b));
				else c.list->current->ramp(-1, 0, static_cast<uint32_t>(c.b));
			}
			break;
		case 0xf: // playlist volume
			if (c.list && c.list->current) c.list->current->set_volume(c.a);
			break;
		case 0x10: // playlist fade out and stop (FUN_10036500, 2000 ms)
			if (c.list && c.list->current) {
				WaveSound* t = c.list->current;
				t->set_fade_down(2000);
				t->ef |= WaveSound::EF_FADING;
				t->clear_slot = true;
			}
			break;
		case 0x11: // playlist delete
			if (!c.list) break;
			if (WaveSound* t = c.list->current) {
				if (t->ef & WaveSound::EF_ACTIVE) {
					remove_active(t);
					t->stop_now();
				}
				destroy_wave(t);
			}
			if (WaveSound* t = c.list->pending) destroy_wave(t);
			destroy_playlist(c.list);
			break;
		default:
			break;
		}
	}
}

// After each mix (FUN_100084b0): sounds that finished leave the mix.
void Engine::cleanup() {
	const std::vector<WaveSound*> snap = active;
	for (WaveSound* w : snap) {
		if (w->playing()) continue;
		remove_active(w);
		w->ef &= ~WaveSound::EF_ACTIVE;
		if (w->e2 & WaveSound::E2_CLEAR_SLOT) {
			if (w->owner && w->owner->current == w) w->owner->current = nullptr;
		}
		const bool deferred = w->bf & WaveSound::BF_DEFERRED;
		const bool oneshot = (w->bf & WaveSound::BF_ONESHOT) && !w->instrument;
		if (!deferred && !oneshot) {
			if (!w->is_static() && !(w->e2 & WaveSound::E2_SUCCESSOR)) notify_stopped(w);
			else if (!w->is_static()) destroy_wave(w);
			else {
				w->set_volume(w->volume);
				w->rewind();
			}
		} else {
			w->del_pending = true;
			notify_unloaded(w);
		}
	}
}

// The Midi_Device tick (FUN_1000a150): its command queue, then every
// started sequence advances by the elapsed time.
void Engine::midi_tick(double dt) {
	midi_elapsed += dt;
	while (!midi_cmds.empty()) {
		const MidiCmd c = midi_cmds.front();
		midi_cmds.pop_front();
		if (c.amb) amb_command(c.amb, c.type);
	}
	// The original accumulates whole milliseconds.
	const double ms = std::floor(midi_elapsed);
	midi_elapsed -= ms;
	const std::vector<AmbSound*> snap = seqs;
	for (AmbSound* s : snap)
		if (std::find(seqs.begin(), seqs.end(), s) != seqs.end()) amb_tick(s, ms);
}

void Engine::render(float* out, uint32_t frames) {
	profile::Span measured(profile::Phase::Audio);
	std::memset(out, 0, sizeof(float) * 2 * frames);
	{
		std::lock_guard lk(mx);
		if (running()) {
			const double dt = frames * 1000.0 / out_rate;
			// The exe initialises the Midi_Device first, so the original timer
			// ticked it before the Wave_Device.
			if (midi_dev) midi_tick(dt);
			if (wave_dev) {
				wave_tick();
				const std::vector<WaveSound*> snap = active;
				for (WaveSound* w : snap) {
					if (!is_active(w) || !w->loaded() || !w->playing()) continue;
					w->step_level(dt);
					if (w->playing()) w->mix(out, frames, out_rate);
				}
				cleanup();
			}
		}
	}
	const float master = config().master_volume;
	for (uint32_t i = 0; i < 2 * frames; ++i) out[i] = std::clamp(out[i] * master, -1.0f, 1.0f);
	g_out.dump.write(out, frames, out_rate);
}

} // namespace platform::host::snd
