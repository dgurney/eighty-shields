#include "platform/host/sound.h"

#include <algorithm>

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

#define WAVE_SELF SND_SELF(w, engine().waves, kWave, SND_NOT_PLAYING)

uint32_t w_dtor(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	SND_SELF(w, engine().waves, kWave, 0);
	engine().destroy_wave(w);
	engine().collect();
	return 0;
}
uint32_t w_set_fade_time(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 1
	WAVE_SELF;
	w->set_fade_down(args.value);
	return SND_OK;
}
uint32_t w_set38(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 2
	WAVE_SELF;
	if (!args.value) return SND_PARAM;
	w->fade_field = static_cast<int>(args.value);
	self.fade_time = args.value;
	return SND_OK;
}
uint32_t w_load(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 4
	const std::string path = args.filename ? args.filename : "";
	WaveData d = read_wave(path);
	WAVE_SELF;
	const uint32_t r = w->install(std::move(d));
	PLATFORM_DEBUG("sound: wave load %s -> %#x", path.c_str(), r);
	return r;
}
uint32_t w_unload(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 5: the timer stops, frees and destroys it
	WAVE_SELF;
	PLATFORM_DEBUG("sound: wave unload");
	if (!w->loaded()) return SND_OK; // as the original (0x1003bdda): IsLoaded's 0
	if (!engine().wave_dev) return SND_NOT_LOADED;
	engine().post(WaveCmd{3, w});
	return SND_OK;
}
uint32_t w_play(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 7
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
uint32_t w_stop(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	PLATFORM_DEBUG("sound: wave stop");
	if (!w->loaded()) return SND_NOT_PLAYING;
	if (engine().wave_dev) engine().post(WaveCmd{2, w});
	return SND_OK;
}
uint32_t w_start_fade(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 10
	WAVE_SELF;
	PLATFORM_DEBUG("sound: wave start fade (%u ms)", w->fade_ms);
	return w->start_fade();
}
uint32_t w_fade_out(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 9: slot 1 then slot 10
	WAVE_SELF;
	w->set_fade_down(args.value);
	return w->start_fade();
}
uint32_t w_fade_up(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 11: slot 21 then slot 10
	WAVE_SELF;
	w->set_fade_up(args.value);
	return w->start_fade();
}
uint32_t w_fade_in(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 12
	WAVE_SELF;
	return w->fade_in();
}
uint32_t w_ramp(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 13 (end, start, ms)
	WAVE_SELF;
	PLATFORM_DEBUG("sound: wave ramp %d <- %d over %u ms", static_cast<int>(args.value), static_cast<int>(args.start), args.duration);
	w->ramp(static_cast<int>(args.value), static_cast<int>(args.start), args.duration);
	return 0;
}
uint32_t w_set_volume(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	w->set_volume(static_cast<int>(args.value));
	self.volume = static_cast<uint32_t>(w->volume);
	return 0;
}
uint32_t w_set_pan(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	w->set_pan(static_cast<int>(args.value));
	self.pan = static_cast<uint32_t>(w->pan);
	return 0;
}
uint32_t w_set_loop(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	w->set_loop(args.value & 1);
	return 0;
}
uint32_t w_set_delay(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 19
	WAVE_SELF;
	w->start_delay = static_cast<int>(args.value);
	return 0;
}
uint32_t w_set_type(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 20
	WAVE_SELF;
	w->type = args.value;
	self.type = args.value;
	self.flags = (self.flags & 1) | type_flags(args.value);
	return 0;
}
uint32_t w_set_fade_rate_up(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 21
	WAVE_SELF;
	w->set_fade_up(args.value);
	return SND_OK;
}
uint32_t w_is_looping(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	return (w->ef & WaveSound::EF_LOOP) ? 0xFFFFFFFF : 0;
}
uint32_t w_is_playing(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	return w->playing() ? 1 : 0;
}
uint32_t w_is_loaded(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	return w->loaded() ? 0xFFFFFFFF : 0;
}
uint32_t w_set_flags(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	PLATFORM_DEBUG("sound: wave flags %x", args.value);
	w->set_flags(args.value);
	self.wave_flags = w->bf;
	return SND_OK;
}
uint32_t w_get_flags(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	return w->get_flags();
}
uint32_t w_get_type(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	return w->type;
}
uint32_t w_set_pitch(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	WAVE_SELF;
	w->set_pitch(static_cast<int>(args.value));
	return SND_OK;
}
uint32_t w_length(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 50
	WAVE_SELF;
	return w->length_ms;
}
uint32_t w_has_ds(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 51
	WAVE_SELF;
	return w->is_ds() ? 0xFFFFFFFF : 0;
}

#define LIST_SELF SND_SELF(p, engine().playlists, kPlaylist, SND_NOT_PLAYING)

uint32_t p_dtor(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	SND_SELF(p, engine().playlists, kPlaylist, 0);
	if (p->current) engine().destroy_wave(p->current);
	if (p->pending) engine().destroy_wave(p->pending);
	engine().destroy_playlist(p);
	engine().collect();
	return 0;
}
uint32_t p_set38(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slots 1, 2, 21
	LIST_SELF;
	if (!args.value) return SND_PARAM;
	self.fade_time = args.value;
	return SND_OK;
}
uint32_t p_load(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 4: gated off in the original, called with NULL
	LIST_SELF;
	PLATFORM_DEBUG("sound: playlist load (ignored)");
	return SND_DISABLED;
}
uint32_t p_unload(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 5 (base): just clears the loaded bit
	LIST_SELF;
	self.flags = self.flags & ~1u;
	return SND_OK;
}
uint32_t p_is_playing(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	LIST_SELF;
	return p->current && p->current->playing() ? 1 : 0;
}
uint32_t p_play(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 7 (FUN_10030b10)
	LIST_SELF;
	if (!p->pending && !p->current) return SND_NOT_PLAYING;
	if (p->current && p->current->playing()) return SND_OK;
	if (!p->current) {
		p->current = p->pending;
		p->pending = nullptr;
	}
	p->current->set_loop(true);
	p->current->set_volume(p->music_volume);
	PLATFORM_DEBUG("sound: playlist play %s", p->current->name.c_str());
	return p->current->play(nullptr); // tracks are never deferred-load sounds
}
uint32_t p_stop(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 8: stops the current track, always 0xb
	LIST_SELF;
	PLATFORM_DEBUG("sound: playlist stop");
	if (WaveSound* t = p->current; t && t->loaded() && engine().wave_dev) engine().post(WaveCmd{2, t});
	return SND_UNSUPPORTED;
}
uint32_t p_fade_out_stop(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 10: 2 s fade, then the track is gone
	LIST_SELF;
	if (!engine().wave_dev) return SND_DISABLED;
	PLATFORM_DEBUG("sound: playlist fade out and stop");
	engine().post(WaveCmd{0x10, nullptr, p});
	return SND_OK;
}
uint32_t p_set38_fade(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slots 9 and 11: slot 1/21, then slot 10
	p_set38(self, args);
	return p_fade_out_stop(self, args);
}
uint32_t p_fade(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 13 (target, start, ms): only target==0 matters
	LIST_SELF;
	PLATFORM_DEBUG("sound: playlist fade %s over %u ms", args.value ? "in" : "out", args.duration);
	if (engine().wave_dev) engine().post(WaveCmd{0xe, nullptr, p, static_cast<int>(args.value), static_cast<int>(args.duration)});
	return 0;
}
uint32_t p_set_volume(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 16
	LIST_SELF;
	self.volume = args.value & 0x7f;
	if (engine().wave_dev) engine().post(WaveCmd{0xf, nullptr, p, static_cast<int>(args.value)});
	return 0;
}
uint32_t p_set_pan(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	LIST_SELF;
	self.pan = static_cast<uint32_t>(std::clamp(static_cast<int>(args.value), -64, 63));
	return 0;
}
uint32_t p_set30(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	LIST_SELF;
	self.loop = args.value;
	return 0;
}
uint32_t p_set34(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	LIST_SELF;
	self.delay = args.value;
	return 0;
}
uint32_t p_set_type(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	LIST_SELF;
	self.type = args.value;
	self.flags = (self.flags & 1) | type_flags(args.value);
	return 0;
}
uint32_t p_is_loaded(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	LIST_SELF;
	return (self.flags & 1) ? 0xFFFFFFFF : 0;
}
uint32_t p_get_type(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	LIST_SELF;
	return self.type;
}
// Slot 33 (FUN_10030980): load tracks[i] as the pending track; the current
// track stops looping and hands over to it at its end. The exe calls this
// on every main-loop poll while a track is pending, so the cheap checks
// come before the file is read (without the lock).
uint32_t p_queue(Sound& self, [[maybe_unused]] const MethodArgs& args) {
	const uint32_t i = args.value;
	std::string path;
	{
		LIST_SELF;
		if (p->pending) return SND_PENDING;
		if (i > 39) return SND_PARAM;
		const char* name = self.track(i);
		if (!name) return SND_EMPTY_SLOT;
		path = name;
	}
	WaveData d = read_wave(path);
	LIST_SELF; // `pending` is still empty: only this method sets it
	auto t = std::make_unique<WaveSound>();
	t->set_flags(p->current ? 0x302 : 0x102);
	if (const uint32_t r = t->install(std::move(d)); r != SND_OK) {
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
	return SND_OK;
}
uint32_t p_busy(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 34: never set in the original; the exe relies on 0
	LIST_SELF;
	return 0;
}
uint32_t p_set_music_volume(Sound& self, [[maybe_unused]] const MethodArgs& args) { // slot 35
	LIST_SELF;
	PLATFORM_DEBUG("sound: playlist music volume %d", static_cast<int>(args.value));
	p->music_volume = static_cast<int>(args.value);
	if (engine().wave_dev) engine().post(WaveCmd{0xf, nullptr, p, static_cast<int>(args.value)});
	return 0;
}

} // namespace

std::span<const Method> wave_methods() {
	static constexpr Method methods[] = {
	    changing<w_dtor>, changing<w_set_fade_time>, changing<w_set38>, constant<SND_UNSUPPORTED>,
	    changing<w_load>, changing<w_unload>, constant<SND_NOT_PLAYING>, changing<w_play>,
	    changing<w_stop>, changing<w_fade_out>, changing<w_start_fade>, changing<w_fade_up>,
	    changing<w_fade_in>, changing<w_ramp>, unreached<kWave, 14, SND_UNSUPPORTED>, constant<0>,
	    changing<w_set_volume>, changing<w_set_pan>, changing<w_set_loop>, changing<w_set_delay>,
	    changing<w_set_type>, changing<w_set_fade_rate_up>, w_is_looping, w_is_playing,
	    w_is_loaded, constant<0>, constant<0>, changing<w_set_flags>,
	    w_get_flags, unreached<kWave, 29, 0>, w_get_type, constant<0>,
	    constant<0>, unreached<kWave, 33, 0>, unreached<kWave, 34, 0>, unreached<kWave, 35, SND_UNSUPPORTED>,
	    unreached<kWave, 36, SND_UNSUPPORTED>, unreached<kWave, 37, SND_UNSUPPORTED>, unreached<kWave, 38, SND_UNSUPPORTED>, changing<w_set_pitch>,
	    constant<SND_UNSUPPORTED>, constant<SND_UNSUPPORTED>, constant<SND_UNSUPPORTED>,
	    constant<SND_UNSUPPORTED>, constant<SND_UNSUPPORTED>, constant<SND_UNSUPPORTED>,
	    unreached<kWave, 46, 0>, unreached<kWave, 47, 0xFFFFFFFF>, constant<0>, unreached<kWave, 49, 1>,
	    w_length, w_has_ds, constant<0>, constant<0>,
	    constant<SND_UNSUPPORTED>, constant<SND_UNSUPPORTED>, constant<SND_UNSUPPORTED>,
	    constant<SND_UNSUPPORTED>, constant<0>, constant<0>, unreached<kWave, 60, SND_UNSUPPORTED>};
	static_assert(std::size(methods) == 61);
	return methods;
}

std::span<const Method> playlist_methods() {
	static constexpr Method methods[] = {
	    changing<p_dtor>, changing<p_set38>, changing<p_set38>, constant<SND_UNSUPPORTED>,
	    changing<p_load>, changing<p_unload>, constant<SND_NOT_PLAYING>, changing<p_play>,
	    changing<p_stop>, changing<p_set38_fade>, changing<p_fade_out_stop>, changing<p_set38_fade>,
	    constant<SND_NOT_LOADED>, changing<p_fade>, constant<SND_NOT_PLAYING>, constant<0>,
	    changing<p_set_volume>, changing<p_set_pan>, changing<p_set30>, changing<p_set34>,
	    changing<p_set_type>, changing<p_set38>, constant<0>, p_is_playing,
	    p_is_loaded, constant<0>, constant<0>, constant<SND_UNSUPPORTED>,
	    constant<0>, constant<0>, p_get_type, constant<0>,
	    constant<0>, changing<p_queue>, p_busy, changing<p_set_music_volume>};
	static_assert(std::size(methods) == 36);
	return methods;
}

uint32_t create_sound(std::shared_ptr<Sound> sound, const char* filename, uint32_t type) {
	rounds::effect("sound");
	std::lock_guard lock(engine().mx);
	engine().collect();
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
	if ((type == 2 || type == 5) && !midi_device) return SND_NO_DEVICE;
	sound->volume = 127;
	sound->fade_time = 1000;
	sound->channel = 16;
	sound->flags = type_flags(type);
	sound->type = type;
	switch (type) {
	case 1: {
		auto wave = std::make_unique<WaveSound>();
		wave->sound = sound;
		if (filename) wave->name = filename;
		engine().waves.emplace(sound.get(), wave.get());
		wave.release();
		break;
	}
	case 5:
		sound->wave_flags = 1;
		amb_create(std::move(sound));
		break;
	case 8: {
		auto playlist = std::make_unique<Playlist>();
		playlist->sound = sound;
		engine().playlists.emplace(sound.get(), std::move(playlist));
		break;
	}
	default:
		return SND_UNSUPPORTED;
	}
	return SND_OK;
}

uint32_t delete_sound(Sound& sound) {
	rounds::effect("sound");
	Engine& en = engine();
	std::lock_guard lk(en.mx);
	en.collect();
	if (auto it = en.waves.find(&sound); it != en.waves.end()) {
		WaveSound* w = it->second;
		if (w->del_pending) return SND_DELETE_PENDING;
		if (en.wave_dev && en.running()) {
			w->del_pending = true;
			en.post(WaveCmd{4, w});
		} else {
			en.destroy_wave(w);
			en.collect();
		}
		return SND_OK;
	}
	if (amb_delete(sound)) return SND_OK;
	if (auto it = en.playlists.find(&sound); it != en.playlists.end()) {
		Playlist* p = it->second.get();
		if (en.wave_dev && en.running()) {
			en.post(WaveCmd{0x11, nullptr, p});
		} else {
			if (p->current) en.destroy_wave(p->current);
			if (p->pending) en.destroy_wave(p->pending);
			en.destroy_playlist(p);
			en.collect();
		}
		return SND_OK;
	}
	PLATFORM_ERROR("sound: delete_sound called on an unknown object");
	return SND_OK;
}


void start_timer(uint32_t flags) {
	rounds::effect("sound");
	std::lock_guard lock(engine().mx);
	if (!(flags & 1)) engine().timer = true;
}
void stop_timer() {
	rounds::effect("sound");
	std::lock_guard lock(engine().mx);
	engine().timer = false;
}

uint32_t create_device(Device device) {
	rounds::effect("sound");
	if (device == Device::input) return SND_UNSUPPORTED;
	std::lock_guard lock(engine().mx);
	bool& exists = device == Device::wave ? wave_device : midi_device;
	if (exists) return SND_EXISTS;
	exists = true;
	return SND_OK;
}
uint32_t initialize_device(Device device) {
	rounds::effect("sound");
	if (device == Device::input) return SND_UNSUPPORTED;
	if (device == Device::wave && !engine().open_output()) return SND_NO_DEVICE;
	std::lock_guard lock(engine().mx);
	(device == Device::wave ? engine().wave_dev : engine().midi_dev) = true;
	return SND_OK;
}
void shutdown_device(Device device) {
	rounds::effect("sound");
	{
		std::lock_guard lock(engine().mx);
		if (device == Device::midi) {
			engine().midi_dev = false;
			amb_shutdown_all();
		} else if (device == Device::wave) engine().wave_dev = false;
	}
	if (device == Device::wave) engine().close_output();
}
void delete_device(Device device) {
	if (device == Device::input) return;
	{
		std::lock_guard lock(engine().mx);
		bool& exists = device == Device::wave ? wave_device : midi_device;
		if (!exists) return;
		exists = false;
	}
	shutdown_device(device);
}

} // namespace platform::host::snd
