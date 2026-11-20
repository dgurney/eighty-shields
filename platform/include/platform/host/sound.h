// Native replacement of the game's sound.dll (see docs/audio.md): a
// software mixer that reproduces the original DLL's objects, command queue
// and state machines. miniaudio decodes, SDL3 plays.
//
// Threading: every guest call runs on the game's main thread and takes
// Engine::mx; file reading and decoding happen before taking it. The mixer
// runs on SDL's audio thread under the same lock (on the main thread's message
// pump in deterministic mode): it plays the role of the original 30 ms
// multimedia timer (command queues, sequencer, fades) and of its mixing. It
// never calls guest code.
#pragma once

#include "platform/host/guest.h"

#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct ma_decoder;

namespace platform::host::snd {

// SNDERR values.
enum : uint32_t {
	SND_OK = 0,
	SND_DISABLED = 1,
	SND_NO_DEVICE = 3,
	SND_FILE = 8,
	SND_PARAM = 0xa,
	SND_UNSUPPORTED = 0xb,
	SND_EXISTS = 0xc,
	SND_ALREADY_PLAYING = 0xe,
	SND_PENDING = 0xf,
	SND_BAD_WAVE = 0x12,
	SND_NOT_LOADED = 0x13,
	SND_NOT_PLAYING = 0x14,
	SND_FADE_IDLE = 0x15,
	SND_EMPTY_SLOT = 0x24,
	SND_DELETE_PENDING = 0x28,
};

constexpr double kTickMs = 30.0; // the original timer period; fades are specified per tick

// ------------------------------------------------------------- sample data

// A decoded WAV file. Immutable once loaded, shared through the cache.
struct Pcm {
	std::vector<int16_t> data; // interleaved
	uint32_t rate = 22050, channels = 1, frames = 0;
	uint32_t data_bytes = 0; // size of the original data chunk (the 128 KB "static" rule)
	int unity_note = 60;     // smpl dwMIDIUnityNote
	bool has_loop = false;   // smpl loop region
	uint32_t loop_start = 0, loop_end = 0; // frames, end exclusive
	uint32_t length_ms = 0;
};

// A whole MP3 file in memory (the original read it with AIL_file_read).
struct Mp3Data {
	std::vector<uint8_t> bytes;
};

struct DecoderDeleter {
	void operator()(ma_decoder* d) const;
};
using Decoder = std::unique_ptr<ma_decoder, DecoderDeleter>;

// A sound file read and ready to install in a WaveSound: a WAV, or an MP3
// with its decoder. `err` is SND_FILE (cannot open) or SND_BAD_WAVE.
struct WaveData {
	std::shared_ptr<const Pcm> pcm;
	std::shared_ptr<const Mp3Data> mp3;
	Decoder dec;
	uint32_t err = SND_OK;
};

// Reads a sound file (cached by host path). Touches no engine state, so
// callers do it before taking Engine::mx.
WaveData read_wave(const std::string& guest_path);

// --------------------------------------------------------------- waves

// One overlapping instance of a static (in-memory) sample.
struct Instance {
	bool on = false;
	bool loop = false;
	int velocity = 0;        // note velocity (CC7 re-applies volume from it)
	double pos = 0;          // source frame position
	double ratio = 1;        // pitch ratio captured at start
	int32_t vol16 = 0;       // 0..65536 (may exceed it for AMB notes; clamped per side)
	int pan = 0;
	double delay_ms = 0;
};

// The type-1 wave sound engine. Used for the guest's type-1 objects,
// playlist tracks and AMB instruments. Flag names follow the original's
// voice engine (+0x58 "ef", +0x5c "e2" and the base +0x58 "bf").
class WaveSound {
public:
	enum : uint32_t { EF_STATIC = 0x1, EF_LOADED = 0x2, EF_LOOP = 0x4, EF_FADING = 0x8, EF_DONE = 0x10, EF_ACTIVE = 0x40 };
	enum : uint32_t {
		E2_MP3 = 0x4, E2_FADE_UP = 0x8, E2_RAMP = 0x10, E2_3D = 0x20, E2_DS = 0x40,
		E2_SUCCESSOR = 0x80, E2_FULL_DECODE = 0x200, E2_CLEAR_SLOT = 0x400,
	};
	enum : uint32_t { BF_STATIC = 0x1, BF_DEFERRED = 0x2, BF_HW = 0x4, BF_3D = 0x8, BF_ONESHOT = 0x10, BF_DS = 0x20, BF_FULL = 0x40 };

	WaveSound();

	uint32_t guest = 0;   // guest object, 0 for internal sounds
	std::string name;     // +0x50, the path create_sound stored
	uint32_t type = 1;    // +0x54
	uint32_t ef = 0, e2 = 0, bf = 0;
	int loop_field = 0;   // base +0x30
	bool instrument = false; // +0x1424 bit0 (AMB voice)
	bool del_pending = false; // +0x1428 bit0
	int volume = 127;     // +4
	int pan = 0;          // +8
	int start_delay = 0;  // +0x34 / engine start delay
	int fade_field = 1000; // +0x38
	int pitch_cents = 0;
	double ratio = 1.0;   // pitch ratio
	int last_key = 0;     // +0x143c

	// Volume state in the original's 16.16 domain (65536 = full scale).
	int32_t nominal16 = 65536; // +0x208, last SetVolume
	int32_t cur16 = 65536;     // +0x1d8, what Ramp's -1 means
	double level = 1.0;        // +0x1e0, current gain (fades and ramps move it)
	double target = 1.0;       // +0x1d0, ramp target
	double step = 0;           // +0x1c8, fade/ramp step per 30 ms tick (positive = down)
	uint32_t fade_ms = 1000;   // +0x1c0

	// Data.
	std::shared_ptr<const Pcm> pcm;
	std::shared_ptr<const Mp3Data> mp3;
	uint32_t length_ms = 0;
	Instance inst[16];
	uint16_t mask = 0; // active instances

	// Non-static playback ("stream"): one voice reading pcm or the decoder.
	Decoder dec;
	uint32_t src_rate = 44100;
	uint64_t stream_pos = 0; // next source frame (pcm streams)
	float blk[2048];         // decoded block (stereo float)
	uint32_t blk_len = 0, blk_pos = 0;
	float va[2] = {0, 0}, vb[2] = {0, 0}; // interpolation frames
	double vfrac = 0;
	bool vprimed = false;

	// Playlist linkage (the original's engine +0x13a4/+0x13a8).
	WaveSound* successor = nullptr;
	class Playlist* owner = nullptr; // playlist holding this track
	bool clear_slot = false;         // FadeOutAndStop: clear the playlist slot when done

	// Copies for multi-voice instruments (+0x1438/+0x1440).
	std::vector<std::unique_ptr<WaveSound>> copies;

	bool is_static() const { return ef & EF_STATIC; }
	bool is_ds() const { return (e2 & (E2_MP3 | E2_DS)) != 0; }
	bool loaded() const { return ef & EF_LOADED; }
	bool playing() const { return (ef & EF_ACTIVE) && !(ef & EF_DONE); }

	// Engine operations (called with the engine lock held).
	uint32_t install(WaveData d);  // slot 4 Load, with the file already read
	void unload();
	void rewind();
	void set_volume(int v);
	void set_pan(int p);
	void set_loop(bool on);
	void set_pitch(int cents);
	void set_flags(uint32_t f);
	uint32_t get_flags() const;
	void set_fade_down(uint32_t ms);
	void set_fade_up(uint32_t ms);
	uint32_t start_fade();
	uint32_t fade_in();
	void ramp(int end, int start, uint32_t ms);
	int start_instance();          // the static path of Play; returns the index or -1
	uint32_t play(WaveData* reload); // slot 7; `reload`: `name` read for a deferred-load sound
	void prime_stream();           // restart a stream from its beginning
	void stop_now();               // the stop half of commands 2/3/4
	void reset_instances();

	// Mixing (audio thread).
	void step_level(double dt_ms);
	void mix(float* out, uint32_t frames, uint32_t out_rate);

private:
	bool stream_frame(float* f);   // next source frame of a stream, handles loop/handover
	void mix_stream(float* out, uint32_t frames, uint32_t out_rate);
	void mix_instances(float* out, uint32_t frames, uint32_t out_rate);
};

// ------------------------------------------------------------ playlist

class Playlist {
public:
	uint32_t guest = 0;
	WaveSound* current = nullptr; // +0xf8
	WaveSound* pending = nullptr; // +0xfc
	int music_volume = 127;       // +0x108
};

// ----------------------------------------------------------------- AMB

class AmbSound;

// ------------------------------------------------------------- engine

struct WaveCmd {
	int type;
	WaveSound* wave = nullptr;
	Playlist* list = nullptr;
	int a = 0, b = 0;
};
struct MidiCmd {
	int type;
	AmbSound* amb = nullptr;
};

class Engine {
public:
	std::recursive_mutex mx;

	// Devices and the timer (DLL globals).
	bool timer = false;       // init_sound_timer created it
	bool wave_dev = false;    // Wave_Device registered and initialised
	bool midi_dev = false;    // Midi_Device registered and initialised
	bool running() const { return timer && (wave_dev || midi_dev); }

	uint32_t out_rate = 44100;

	std::vector<WaveSound*> active;  // Wave_Device active list (+0x1c8)
	std::vector<AmbSound*> seqs;     // Midi_Device active list (+0x40)
	std::deque<WaveCmd> wave_cmds;
	std::deque<MidiCmd> midi_cmds;
	double midi_elapsed = 0;          // Midi_Device +0x34

	// The guest handles that identify a wave or playlist to sound.dll.
	std::unordered_map<uint32_t, WaveSound*> guest_waves;
	std::unordered_map<uint32_t, std::unique_ptr<Playlist>> guest_playlists;

	// Destruction requested on the audio thread; finished on the main thread.
	std::vector<std::unique_ptr<WaveSound>> wave_graveyard;
	std::vector<uint32_t> guest_graveyard;

	bool open_output(); // false: no audio device; the exe then runs without sound
	void close_output();
	void render(float* out, uint32_t frames); // the timer tick and the mix

	void post(const WaveCmd& c) { wave_cmds.push_back(c); }
	void post(const MidiCmd& c) { midi_cmds.push_back(c); }
	void add_active(WaveSound* w);
	void remove_active(WaveSound* w);
	bool is_active(WaveSound* w) const;
	void destroy_playlist(Playlist* p);
	void destroy_wave(WaveSound* w); // a type-1 object of the guest or an internal one
	void collect();                  // main thread: free what the audio thread released

	void wave_tick();
	void midi_tick(double dt);
	void cleanup();
	void notify_stopped(WaveSound* w);
	void notify_unloaded(WaveSound* w);
};

Engine& engine();

#ifdef CIV3_SHADOW
// What the shadow check (civ3/state/shadow.cpp) compares of the engine's
// state: the sounds playing and the commands queued.
std::string describe();
#endif

// In deterministic mode (platform/clock.h) no device runs the engine; the main
// thread's message pump calls this to render the elapsed virtual time.
void advance_virtual_time();

// AMB layer (sound_amb.cpp).
void amb_command(AmbSound* s, int type); // Midi_Device commands 1 start, 2 stop, 3 release, 4 delete
void amb_tick(AmbSound* s, double dt);   // a started sequence advances
void amb_collect_instruments();          // main thread: free unused instruments
uint32_t amb_create();                   // create_sound type 5
bool amb_delete(uint32_t guest);         // delete_sound on an AMB (false if not one)
void amb_shutdown_all();                 // Midi_Device Shutdown

// ------------------------------------------------- guest object plumbing

// A vtable slot: a __thiscall host method popping N stack arguments.
template <uint32_t (*F)(rc::Cpu&), int N> inline constexpr rc::HostFn slot = platform::host::thiscall<F, N>;

// A slot whose original just returns a constant.
template <uint32_t Ret> uint32_t constant(rc::Cpu&) { return Ret; }

// Slots the exe never reaches: logged once, then `Ret`.
template <const char* Class, int Index, uint32_t Ret> uint32_t unreached(rc::Cpu&) {
	static bool warned = false;
	if (!warned) {
		warned = true;
		RC_WARN("sound: %s slot %d (+0x%x) called, not implemented", Class, Index, Index * 4);
	}
	return Ret;
}
template <const char* Class, int Index, int N, uint32_t Ret = SND_UNSUPPORTED>
inline constexpr rc::HostFn stub = platform::host::thiscall<unreached<Class, Index, Ret>, N>;

// A guest vtable with the original's slot count, checked at compile time.
template <size_t Count, class... Slots> uint32_t vtable(const char* name, Slots... slots) {
	static_assert(sizeof...(Slots) == Count, "wrong number of vtable slots");
	return make_vtable({slots...}, name);
}

// The host object behind a method's `this` (c.ecx), or null after an error.
template <class Map> auto find_self(Map& objects, rc::Cpu& c, const char* what) -> decltype(&*objects.begin()->second) {
	const auto it = objects.find(c.ecx);
	if (it == objects.end()) {
		RC_ERROR("sound: %s method called on unknown object %08x", what, c.ecx);
		return nullptr;
	}
	return &*it->second;
}

// Opens a guest method: the engine lock, deferred frees, then `var` = this.
#define SND_SELF(var, objects, what, err)                \
	std::lock_guard snd_lock_(::platform::host::snd::engine().mx);  \
	::platform::host::snd::engine().collect();                      \
	auto* var = ::platform::host::snd::find_self(objects, c, what); \
	if (!var) return err

} // namespace platform::host::snd
