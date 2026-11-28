// The game's waves and playlists (platform/audio.h), create() and destroy(),
// the timer, and the devices. Each method keeps the result, the controls it
// writes, the commands it posts, and the lock and file-reading order of the
// original class's method in the same position of its table; the slot is
// named next to each.
#include "platform/host/sound.h"

#include <algorithm>
#include <set>
#include <string>
#include <utility>

namespace platform::host::snd {
namespace {
constexpr char kWave[] = "wave", kPlaylist[] = "playlist";
bool wave_device, midi_device;

// +0x44 type bits of the base class (FUN_1002bd80).
uint32_t type_flags(uint32_t t) {
	switch (t) {
	case 1: return 0x4;
	case 2: return 0x8;
	case 4: return 0x10;
	case 5: return 0x28;
	case 6: return 0x100;
	case 7: return 0x80;
	default: return 0;
	}
}

// Logs once per key.
bool first_time(std::string key) {
	static std::mutex mx;
	static std::set<std::string> seen;
	std::lock_guard lock(mx);
	return seen.insert(std::move(key)).second;
}

#define WAVE_SELF SND_SELF(w, engine().waves, kWave, audio::not_playing)

// A type-1 object. Every method that changes the sound counts as a round's
// effect, as the original's mutating slots did.
class WaveHandle final : public Handle {
public:
	using Handle::Handle;

	uint32_t set_fade_time(uint32_t ms) override { // slot 1
		rounds::effect("sound");
		WAVE_SELF;
		w->set_fade_down(ms);
		return audio::ok;
	}
	uint32_t load(const char* filename) override { // slot 4
		rounds::effect("sound");
		const std::string path = filename ? filename : "";
		WaveData d = read_wave(path);
		WAVE_SELF;
		const uint32_t r = w->install(std::move(d));
		PLATFORM_DEBUG("sound: wave load %s -> %#x", path.c_str(), r);
		return r;
	}
	uint32_t load_from_stream() override { return unreached(kWave, 33, 0); }
	uint32_t unload() override { // slot 5: the timer stops, frees and destroys it
		rounds::effect("sound");
		WAVE_SELF;
		PLATFORM_DEBUG("sound: wave unload");
		if (!w->loaded()) return audio::ok; // as the original (0x1003bdda): IsLoaded's 0
		if (!engine().wave_dev) return audio::not_loaded;
		engine().post(WaveCmd{3, w});
		return audio::ok;
	}
	uint32_t is_loaded() override { // slot 24
		WAVE_SELF;
		return w->loaded() ? 0xFFFFFFFF : 0;
	}
	uint32_t play() override { // slot 7
		rounds::effect("sound");
		// A deferred-load sound that was unloaded reads its file again; do that
		// without the lock.
		std::string reload;
		{
			WAVE_SELF;
			if (!w->loaded() && (w->bf & WaveSound::BF_DEFERRED)) reload = w->name;
		}
		WaveData d;
		if (!reload.empty()) d = read_wave(reload);
		WAVE_SELF;
		const uint32_t r = w->play(reload.empty() ? nullptr : &d);
		PLATFORM_DEBUG("sound: wave play %s vol %d pan %d pitch %d -> %#x", w->name.c_str(), w->volume, w->pan,
		         w->pitch_cents, r);
		return r;
	}
	uint32_t stop() override { // slot 8
		rounds::effect("sound");
		WAVE_SELF;
		PLATFORM_DEBUG("sound: wave stop");
		if (!w->loaded()) return audio::not_playing;
		if (engine().wave_dev) engine().post(WaveCmd{2, w});
		return audio::ok;
	}
	uint32_t is_playing() override { // slot 23
		WAVE_SELF;
		return w->playing() ? 1 : 0;
	}
	uint32_t is_looping() override { // slot 22
		WAVE_SELF;
		return (w->ef & WaveSound::EF_LOOP) ? 0xFFFFFFFF : 0;
	}
	uint32_t length_ms() override { // slot 50
		WAVE_SELF;
		return w->length_ms;
	}
	uint32_t set_volume(uint32_t volume) override { // slot 16
		rounds::effect("sound");
		WAVE_SELF;
		w->set_volume(static_cast<int>(volume));
		controls.volume = w->volume;
		return 0;
	}
	uint32_t set_pan(uint32_t pan) override { // slot 17
		rounds::effect("sound");
		WAVE_SELF;
		w->set_pan(static_cast<int>(pan));
		controls.pan = w->pan;
		return 0;
	}
	uint32_t set_pitch(uint32_t cents) override { // slot 39
		rounds::effect("sound");
		WAVE_SELF;
		w->set_pitch(static_cast<int>(cents));
		return audio::ok;
	}
	uint32_t set_frequency(uint32_t) override { return 0; } // slot 59
	uint32_t set_loop(uint32_t loop) override { // slot 18
		rounds::effect("sound");
		WAVE_SELF;
		w->set_loop(loop & 1);
		return 0;
	}
	uint32_t set_start_delay(uint32_t ms) override { // slot 19
		rounds::effect("sound");
		WAVE_SELF;
		w->start_delay = static_cast<int>(ms);
		return 0;
	}
	uint32_t set_flags(uint32_t flags) override { // slot 27
		rounds::effect("sound");
		WAVE_SELF;
		PLATFORM_DEBUG("sound: wave flags %x", flags);
		w->set_flags(flags);
		controls.wave_flags = w->bf;
		return audio::ok;
	}
	uint32_t flags() override { // slot 28
		WAVE_SELF;
		return w->get_flags();
	}
	uint32_t type() override { // slot 30
		WAVE_SELF;
		return w->type;
	}
	uint32_t set_fade_up_time(uint32_t ms) override { // slot 21
		rounds::effect("sound");
		WAVE_SELF;
		w->set_fade_up(ms);
		return audio::ok;
	}
	uint32_t start_fade() override { // slot 10
		rounds::effect("sound");
		WAVE_SELF;
		PLATFORM_DEBUG("sound: wave start fade (%u ms)", w->fade_ms);
		return w->start_fade();
	}
	uint32_t fade(uint32_t target, uint32_t start, uint32_t ms) override { // slot 13
		rounds::effect("sound");
		WAVE_SELF;
		PLATFORM_DEBUG("sound: wave ramp %d <- %d over %u ms", static_cast<int>(target), static_cast<int>(start), ms);
		w->ramp(static_cast<int>(target), static_cast<int>(start), ms);
		return 0;
	}
	uint32_t queue_track(uint32_t) override { return unsupported(kWave, "queue_track"); }
	uint32_t is_busy() override { return unsupported(kWave, "is_busy"); }
	uint32_t set_music_volume(uint32_t) override { return unsupported(kWave, "set_music_volume"); }
	uint32_t set_frame(uint32_t) override { return unsupported(kWave, "set_frame"); }

	uint32_t destroy() override {
		Engine& en = engine();
		const auto it = en.waves.find(&controls);
		if (it == en.waves.end()) {
			PLATFORM_ERROR("sound: delete_sound called on an unknown object");
			return audio::ok;
		}
		WaveSound* w = it->second;
		if (w->del_pending) return audio::delete_pending;
		if (en.wave_dev && en.running()) {
			w->del_pending = true;
			en.post(WaveCmd{4, w});
		} else {
			en.destroy_wave(w);
			en.collect();
		}
		return audio::ok;
	}
};

#define LIST_SELF SND_SELF(p, engine().playlists, kPlaylist, audio::not_playing)

// A type-8 object: the music, one track playing and the next one queued.
class PlaylistHandle final : public Handle {
public:
	using Handle::Handle;

	uint32_t set_fade_time(uint32_t ms) override { return set_fade(ms); } // slot 1
	uint32_t load(const char*) override { // slot 4: gated off in the original, called with NULL
		rounds::effect("sound");
		LIST_SELF;
		PLATFORM_DEBUG("sound: playlist load (ignored)");
		return audio::disabled;
	}
	uint32_t load_from_stream() override { return unsupported(kPlaylist, "load_from_stream"); }
	uint32_t unload() override { // slot 5 (base): just clears the loaded bit
		rounds::effect("sound");
		LIST_SELF;
		controls.flags = controls.flags & ~1u;
		return audio::ok;
	}
	uint32_t is_loaded() override { // slot 24
		LIST_SELF;
		return (controls.flags & 1) ? 0xFFFFFFFF : 0;
	}
	uint32_t play() override { // slot 7 (FUN_10030b10)
		rounds::effect("sound");
		LIST_SELF;
		if (!p->pending && !p->current) return audio::not_playing;
		if (p->current && p->current->playing()) return audio::ok;
		if (!p->current) {
			p->current = p->pending;
			p->pending = nullptr;
		}
		p->current->set_loop(true);
		p->current->set_volume(p->music_volume);
		PLATFORM_DEBUG("sound: playlist play %s", p->current->name.c_str());
		return p->current->play(nullptr); // tracks are never deferred-load sounds
	}
	uint32_t stop() override { // slot 8: stops the current track, always 0xb
		rounds::effect("sound");
		LIST_SELF;
		PLATFORM_DEBUG("sound: playlist stop");
		if (WaveSound* t = p->current; t && t->loaded() && engine().wave_dev) engine().post(WaveCmd{2, t});
		return audio::unsupported;
	}
	uint32_t is_playing() override { // slot 23
		LIST_SELF;
		return p->current && p->current->playing() ? 1 : 0;
	}
	uint32_t is_looping() override { return 0; } // slot 22
	uint32_t length_ms() override { return unsupported(kPlaylist, "length_ms"); }
	uint32_t set_volume(uint32_t volume) override { // slot 16
		rounds::effect("sound");
		LIST_SELF;
		controls.volume = static_cast<int32_t>(volume & 0x7f);
		if (engine().wave_dev) engine().post(WaveCmd{0xf, nullptr, p, static_cast<int>(volume)});
		return 0;
	}
	uint32_t set_pan(uint32_t pan) override { // slot 17
		rounds::effect("sound");
		LIST_SELF;
		controls.pan = std::clamp(static_cast<int>(pan), -64, 63);
		return 0;
	}
	uint32_t set_pitch(uint32_t) override { return unsupported(kPlaylist, "set_pitch"); }
	uint32_t set_frequency(uint32_t) override { return unsupported(kPlaylist, "set_frequency"); }
	uint32_t set_loop(uint32_t loop) override { // slot 18
		rounds::effect("sound");
		LIST_SELF;
		controls.loop = loop;
		return 0;
	}
	uint32_t set_start_delay(uint32_t ms) override { // slot 19
		rounds::effect("sound");
		LIST_SELF;
		controls.delay = ms;
		return 0;
	}
	uint32_t set_flags(uint32_t) override { return audio::unsupported; } // slot 27
	uint32_t flags() override { return 0; }                               // slot 28
	uint32_t type() override { // slot 30
		LIST_SELF;
		return controls.type;
	}
	uint32_t set_fade_up_time(uint32_t ms) override { return set_fade(ms); } // slot 21
	uint32_t start_fade() override { // slot 10: 2 s fade, then the track is gone
		rounds::effect("sound");
		LIST_SELF;
		if (!engine().wave_dev) return audio::disabled;
		PLATFORM_DEBUG("sound: playlist fade out and stop");
		engine().post(WaveCmd{0x10, nullptr, p});
		return audio::ok;
	}
	uint32_t fade(uint32_t target, uint32_t, uint32_t ms) override { // slot 13: only target == 0 matters
		rounds::effect("sound");
		LIST_SELF;
		PLATFORM_DEBUG("sound: playlist fade %s over %u ms", target ? "in" : "out", ms);
		if (engine().wave_dev) engine().post(WaveCmd{0xe, nullptr, p, static_cast<int>(target), static_cast<int>(ms)});
		return 0;
	}
	// Slot 33 (FUN_10030980): load tracks[i] as the pending track; the current
	// track stops looping and hands over to it at its end. The exe calls this
	// on every main-loop poll while a track is pending, so the cheap checks
	// come before the file is read (without the lock).
	uint32_t queue_track(uint32_t index) override {
		rounds::effect("sound");
		std::string path;
		{
			LIST_SELF;
			if (p->pending) return audio::pending;
			if (index > 39) return audio::bad_parameter;
			const char* name = controls.track(index);
			if (!name) return audio::empty_slot;
			path = name;
		}
		WaveData d = read_wave(path);
		LIST_SELF; // `pending` is still empty: only this method sets it
		auto t = std::make_unique<WaveSound>();
		t->set_flags(p->current ? 0x302 : 0x102);
		if (const uint32_t r = t->install(std::move(d)); r != audio::ok) {
			PLATFORM_DEBUG("sound: playlist track %s: error %#x", path.c_str(), r);
			return r;
		}
		t->name = path;
		t->prime_stream();
		t->owner = p;
		if (p->current) {
			p->current->successor = t.get();
			p->current->ef &= ~WaveSound::EF_LOOP;
		}
		p->pending = t.release();
		PLATFORM_DEBUG("sound: playlist queued %s", path.c_str());
		return audio::ok;
	}
	uint32_t is_busy() override { // slot 34: never set in the original; the exe relies on 0
		LIST_SELF;
		return 0;
	}
	uint32_t set_music_volume(uint32_t volume) override { // slot 35
		rounds::effect("sound");
		LIST_SELF;
		PLATFORM_DEBUG("sound: playlist music volume %d", static_cast<int>(volume));
		p->music_volume = static_cast<int>(volume);
		if (engine().wave_dev) engine().post(WaveCmd{0xf, nullptr, p, static_cast<int>(volume)});
		return 0;
	}
	uint32_t set_frame(uint32_t) override { return unsupported(kPlaylist, "set_frame"); }

	uint32_t destroy() override {
		Engine& en = engine();
		const auto it = en.playlists.find(&controls);
		if (it == en.playlists.end()) {
			PLATFORM_ERROR("sound: delete_sound called on an unknown object");
			return audio::ok;
		}
		Playlist* p = it->second.get();
		if (en.wave_dev && en.running()) {
			en.post(WaveCmd{0x11, nullptr, p});
		} else {
			if (p->current) en.destroy_wave(p->current);
			if (p->pending) en.destroy_wave(p->pending);
			en.destroy_playlist(p);
			en.collect();
		}
		return audio::ok;
	}

private:
	// Slots 1 and 21 share one method in the original's table.
	uint32_t set_fade(uint32_t ms) {
		rounds::effect("sound");
		LIST_SELF;
		if (!ms) return audio::bad_parameter;
		controls.fade_time = ms;
		return audio::ok;
	}
};

} // namespace

uint32_t unreached(const char* kind, int slot, uint32_t result) {
	if (first_time(std::string(kind) + " slot " + std::to_string(slot))) PLATFORM_WARN("sound: %s slot %d called", kind, slot);
	return result;
}

uint32_t unsupported(const char* kind, const char* method) {
	if (first_time(std::string(kind) + " " + method))
		PLATFORM_ERROR("sound: %s called on a %s, which has no such method", method, kind);
	return audio::unsupported;
}

} // namespace platform::host::snd

namespace platform::audio {
namespace snd = host::snd;

Created create(std::shared_ptr<Controls> controls, const char* filename, uint32_t type) {
	host::rounds::effect("sound");
	snd::Engine& en = snd::engine();
	std::lock_guard lock(en.mx);
	en.collect();
	if (!type) {
		if (!filename) type = 1;
		else {
			const std::string_view path(filename);
			if (path.find("wav") != path.npos) type = 1;
			else if (path.find("mid") != path.npos) type = 2;
			else if (path.find("aif") != path.npos) type = 3;
			else if (path.find("rmi") != path.npos) type = 2;
		}
	}
	if ((type == 2 || type == 5) && !snd::midi_device) return {no_device, nullptr};
	controls->volume = 127;
	controls->fade_time = 1000;
	controls->channel = 16;
	controls->flags = snd::type_flags(type);
	controls->type = type;
	switch (type) {
	case 1: {
		auto wave = std::make_unique<snd::WaveSound>();
		wave->controls = controls;
		if (filename) wave->name = filename;
		en.waves.emplace(controls.get(), wave.release());
		return {ok, std::make_unique<snd::WaveHandle>(*controls)};
	}
	case 5:
		controls->wave_flags = 1;
		return {ok, snd::amb_create(std::move(controls))};
	case 8: {
		auto playlist = std::make_unique<snd::Playlist>();
		playlist->controls = controls;
		en.playlists.emplace(controls.get(), std::move(playlist));
		return {ok, std::make_unique<snd::PlaylistHandle>(*controls)};
	}
	default:
		return {unsupported, nullptr};
	}
}

uint32_t destroy(Sound& sound) {
	host::rounds::effect("sound");
	snd::Engine& en = snd::engine();
	std::lock_guard lock(en.mx);
	en.collect();
	return static_cast<snd::Handle&>(sound).destroy();
}

void start_timer(uint32_t flags) {
	host::rounds::effect("sound");
	std::lock_guard lock(snd::engine().mx);
	if (!(flags & 1)) snd::engine().timer = true;
}
void stop_timer() {
	host::rounds::effect("sound");
	std::lock_guard lock(snd::engine().mx);
	snd::engine().timer = false;
}

uint32_t create_device(Device device) {
	host::rounds::effect("sound");
	if (device == Device::input) return unsupported;
	std::lock_guard lock(snd::engine().mx);
	bool& made = device == Device::wave ? snd::wave_device : snd::midi_device;
	if (made) return exists;
	made = true;
	return ok;
}
uint32_t initialize_device(Device device) {
	host::rounds::effect("sound");
	if (device == Device::input) return unsupported;
	if (device == Device::wave && !snd::engine().open_output()) return no_device;
	std::lock_guard lock(snd::engine().mx);
	(device == Device::wave ? snd::engine().wave_dev : snd::engine().midi_dev) = true;
	return ok;
}
void shutdown_device(Device device) {
	host::rounds::effect("sound");
	{
		std::lock_guard lock(snd::engine().mx);
		if (device == Device::midi) {
			snd::engine().midi_dev = false;
			snd::amb_shutdown_all();
		} else if (device == Device::wave) snd::engine().wave_dev = false;
	}
	if (device == Device::wave) snd::engine().close_output();
}
void delete_device(Device device) {
	if (device == Device::input) return;
	{
		std::lock_guard lock(snd::engine().mx);
		bool& made = device == Device::wave ? snd::wave_device : snd::midi_device;
		if (!made) return;
		made = false;
	}
	shutdown_device(device);
}

} // namespace platform::audio
