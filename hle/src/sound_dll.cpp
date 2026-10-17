// sound.dll replacement, part 3: the DLL interface. The exe loads
// ".\sound.dll" and binds exports 1..11 by ordinal (all __cdecl); the objects
// they return are guest-memory headers whose vtables point at the host
// methods below (__thiscall, callee pops). Slot indices and argument counts
// come from the original vtables (docs/re/sound.md section 2). Slots the exe
// reaches are implemented, slots whose original just returns a constant
// return it, and the rest log a warning (`stub`).
//
// Guest-visible fields kept at the original offsets: +0x04 volume, +0x08
// pan, +0x38 fade time, +0x3c channel index (written by the exe), +0x40 inner
// object (always NULL), +0x44 type flags, +0x50 name (NULL), +0x54 type, and
// for the playlist the exe-owned `char* tracks[40]` at +0x58.

#include "hle/sound.h"

#include <algorithm>
#include <unordered_map>

namespace hle::snd {

namespace {

constexpr char kWave[] = "wave", kPlaylist[] = "playlist", kWaveDevice[] = "Wave_Device", kMidiDevice[] = "Midi_Device";

// Waves are owned here until destroyed, then by Engine::wave_graveyard.
std::unordered_map<uint32_t, WaveSound*> g_waves;
std::unordered_map<uint32_t, std::unique_ptr<Playlist>> g_playlists;
uint32_t g_wave_dev = 0, g_midi_dev = 0; // device singletons (guest)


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

// ================================================================== waves

#define WAVE_SELF SND_SELF(w, g_waves, kWave, SND_NOT_PLAYING)

uint32_t w_dtor(Cpu& c) {
	const uint32_t self = c.ecx;
	SND_SELF(w, g_waves, kWave, self);
	engine().destroy_wave(w);
	engine().collect();
	return self;
}
uint32_t w_set_fade_time(Cpu& c) { // slot 1
	WAVE_SELF;
	w->set_fade_down(A(0));
	return SND_OK;
}
uint32_t w_set38(Cpu& c) { // slot 2
	WAVE_SELF;
	if (!A(0)) return SND_PARAM;
	w->fade_field = static_cast<int>(A(0));
	wr32(w->guest + 0x38, A(0));
	return SND_OK;
}
uint32_t w_load(Cpu& c) { // slot 4
	const std::string path = cstr(A(0));
	WaveData d = read_wave(path);
	WAVE_SELF;
	const uint32_t r = w->install(std::move(d));
	RC_DEBUG("sound: wave %08x load %s -> %#x", w->guest, path.c_str(), r);
	return r;
}
uint32_t w_unload(Cpu& c) { // slot 5: the timer stops, frees and destroys it
	WAVE_SELF;
	RC_DEBUG("sound: wave %08x unload", w->guest);
	if (!w->loaded()) return SND_OK; // as the original (0x1003bdda): IsLoaded's 0
	if (!engine().wave_dev) return SND_NOT_LOADED;
	engine().post(WaveCmd{3, w});
	return SND_OK;
}
uint32_t w_play(Cpu& c) { // slot 7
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
	RC_DEBUG("sound: wave %08x play %s vol %d pan %d pitch %d -> %#x", w->guest, w->name.c_str(), w->volume, w->pan,
	         w->pitch_cents, r);
	return r;
}
uint32_t w_stop(Cpu& c) {
	WAVE_SELF;
	RC_DEBUG("sound: wave %08x stop", w->guest);
	if (!w->loaded()) return SND_NOT_PLAYING;
	if (engine().wave_dev) engine().post(WaveCmd{2, w});
	return SND_OK;
}
uint32_t w_start_fade(Cpu& c) { // slot 10
	WAVE_SELF;
	RC_DEBUG("sound: wave %08x start fade (%u ms)", w->guest, w->fade_ms);
	return w->start_fade();
}
uint32_t w_fade_out(Cpu& c) { // slot 9: slot 1 then slot 10
	WAVE_SELF;
	w->set_fade_down(A(0));
	return w->start_fade();
}
uint32_t w_fade_up(Cpu& c) { // slot 11: slot 21 then slot 10
	WAVE_SELF;
	w->set_fade_up(A(0));
	return w->start_fade();
}
uint32_t w_fade_in(Cpu& c) { // slot 12
	WAVE_SELF;
	return w->fade_in();
}
uint32_t w_ramp(Cpu& c) { // slot 13 (end, start, ms)
	WAVE_SELF;
	RC_DEBUG("sound: wave %08x ramp %d <- %d over %u ms", w->guest, static_cast<int>(A(0)), static_cast<int>(A(1)), A(2));
	w->ramp(static_cast<int>(A(0)), static_cast<int>(A(1)), A(2));
	return 0;
}
uint32_t w_set_volume(Cpu& c) {
	WAVE_SELF;
	w->set_volume(static_cast<int>(A(0)));
	wr32(w->guest + 4, static_cast<uint32_t>(w->volume));
	return 0;
}
uint32_t w_set_pan(Cpu& c) {
	WAVE_SELF;
	w->set_pan(static_cast<int>(A(0)));
	wr32(w->guest + 8, static_cast<uint32_t>(w->pan));
	return 0;
}
uint32_t w_set_loop(Cpu& c) {
	WAVE_SELF;
	w->set_loop(A(0) & 1);
	return 0;
}
uint32_t w_set_delay(Cpu& c) { // slot 19
	WAVE_SELF;
	w->start_delay = static_cast<int>(A(0));
	return 0;
}
uint32_t w_set_type(Cpu& c) { // slot 20
	WAVE_SELF;
	w->type = A(0);
	wr32(w->guest + 0x54, A(0));
	wr32(w->guest + 0x44, (rd32(w->guest + 0x44) & 1) | type_flags(A(0)));
	return 0;
}
uint32_t w_set_fade_rate_up(Cpu& c) { // slot 21
	WAVE_SELF;
	w->set_fade_up(A(0));
	return SND_OK;
}
uint32_t w_is_looping(Cpu& c) {
	WAVE_SELF;
	return (w->ef & WaveSound::EF_LOOP) ? 0xFFFFFFFF : 0;
}
uint32_t w_is_playing(Cpu& c) {
	WAVE_SELF;
	return w->playing() ? 1 : 0;
}
uint32_t w_is_loaded(Cpu& c) {
	WAVE_SELF;
	return w->loaded() ? 0xFFFFFFFF : 0;
}
uint32_t w_set_flags(Cpu& c) {
	WAVE_SELF;
	RC_DEBUG("sound: wave %08x flags %x", w->guest, A(0));
	w->set_flags(A(0));
	wr32(w->guest + 0x58, w->bf);
	return SND_OK;
}
uint32_t w_get_flags(Cpu& c) {
	WAVE_SELF;
	return w->get_flags();
}
uint32_t w_get_type(Cpu& c) {
	WAVE_SELF;
	return w->type;
}
uint32_t w_set_pitch(Cpu& c) {
	WAVE_SELF;
	w->set_pitch(static_cast<int>(A(0)));
	return SND_OK;
}
uint32_t w_length(Cpu& c) { // slot 50
	WAVE_SELF;
	return w->length_ms;
}
uint32_t w_has_ds(Cpu& c) { // slot 51
	WAVE_SELF;
	return w->is_ds() ? 0xFFFFFFFF : 0;
}

template <int Index, int N, uint32_t Ret = SND_UNSUPPORTED> constexpr rc::HostFn wstub = stub<kWave, Index, N, Ret>;

uint32_t wave_vtable() {
	// Vtable 0x1005b800. 0xb and 0x14 are the original's "unsupported" and
	// "no inner object"; 3D slots answer as for a non-3D sound.
	static const uint32_t vt = vtable<61>(
	    "sound.wave",
	    slot<w_dtor, 1>, slot<w_set_fade_time, 1>, slot<w_set38, 1>, slot<constant<SND_UNSUPPORTED>, 1>,
	    slot<w_load, 1>, slot<w_unload, 0>, slot<constant<SND_NOT_PLAYING>, 1>, slot<w_play, 0>,
	    slot<w_stop, 0>, slot<w_fade_out, 1>, slot<w_start_fade, 0>, slot<w_fade_up, 1>,
	    slot<w_fade_in, 0>, slot<w_ramp, 3>, wstub<14, 0>, slot<constant<0>, 0>,
	    slot<w_set_volume, 1>, slot<w_set_pan, 1>, slot<w_set_loop, 1>, slot<w_set_delay, 1>,
	    slot<w_set_type, 1>, slot<w_set_fade_rate_up, 1>, slot<w_is_looping, 0>, slot<w_is_playing, 0>,
	    slot<w_is_loaded, 0>, slot<constant<0>, 0>, slot<constant<0>, 0>, slot<w_set_flags, 1>,
	    slot<w_get_flags, 0>, wstub<29, 0, 0>, slot<w_get_type, 0>, slot<constant<0>, 0>,
	    slot<constant<0>, 0>, wstub<33, 0, 0>, wstub<34, 2, 0>, wstub<35, 0>,
	    wstub<36, 2>, wstub<37, 1>, wstub<38, 1>, slot<w_set_pitch, 1>,
	    slot<constant<SND_UNSUPPORTED>, 1>, slot<constant<SND_UNSUPPORTED>, 0>, slot<constant<SND_UNSUPPORTED>, 3>,
	    slot<constant<SND_UNSUPPORTED>, 3>, slot<constant<SND_UNSUPPORTED>, 3>, slot<constant<SND_UNSUPPORTED>, 3>,
	    wstub<46, 1, 0>, wstub<47, 0, 0xFFFFFFFF>, slot<constant<0>, 0>, wstub<49, 3, 1>,
	    slot<w_length, 0>, slot<w_has_ds, 0>, slot<constant<0>, 1>, slot<constant<0>, 1>,
	    slot<constant<SND_UNSUPPORTED>, 3>, slot<constant<SND_UNSUPPORTED>, 1>, slot<constant<SND_UNSUPPORTED>, 1>,
	    slot<constant<SND_UNSUPPORTED>, 1>, slot<constant<0>, 0>, slot<constant<0>, 1>, wstub<60, 2>);
	return vt;
}

uint32_t wave_create(uint32_t path) {
	const uint32_t g = galloc(0x60);
	wr32(g, wave_vtable());
	wr32(g + 4, 0x7f);
	wr32(g + 0x38, 1000);
	wr32(g + 0x3c, 0x10);
	wr32(g + 0x44, 0x4);
	wr32(g + 0x54, 1);
	auto* w = new WaveSound;
	w->guest = g;
	if (path) w->name = cstr(path);
	g_waves[g] = w;
	return g;
}

// =============================================================== playlist

#define LIST_SELF SND_SELF(p, g_playlists, kPlaylist, SND_NOT_PLAYING)

uint32_t p_dtor(Cpu& c) {
	const uint32_t self = c.ecx;
	SND_SELF(p, g_playlists, kPlaylist, self);
	if (p->current) engine().destroy_wave(p->current);
	if (p->pending) engine().destroy_wave(p->pending);
	destroy_playlist(p);
	engine().collect();
	return self;
}
uint32_t p_set38(Cpu& c) { // slots 1, 2, 21
	LIST_SELF;
	if (!A(0)) return SND_PARAM;
	wr32(p->guest + 0x38, A(0));
	return SND_OK;
}
uint32_t p_load(Cpu& c) { // slot 4: gated off in the original, called with NULL
	LIST_SELF;
	RC_DEBUG("sound: playlist %08x load (ignored)", p->guest);
	return SND_DISABLED;
}
uint32_t p_unload(Cpu& c) { // slot 5 (base): just clears the loaded bit
	LIST_SELF;
	wr32(p->guest + 0x44, rd32(p->guest + 0x44) & ~1u);
	return SND_OK;
}
uint32_t p_is_playing(Cpu& c) {
	LIST_SELF;
	return p->current && p->current->playing() ? 1 : 0;
}
uint32_t p_play(Cpu& c) { // slot 7 (FUN_10030b10)
	LIST_SELF;
	if (!p->pending && !p->current) return SND_NOT_PLAYING;
	if (p->current && p->current->playing()) return SND_OK;
	if (!p->current) {
		p->current = p->pending;
		p->pending = nullptr;
	}
	p->current->set_loop(true);
	p->current->set_volume(p->music_volume);
	RC_DEBUG("sound: playlist %08x play %s", p->guest, p->current->name.c_str());
	return p->current->play(nullptr); // tracks are never deferred-load sounds
}
uint32_t p_stop(Cpu& c) { // slot 8: stops the current track, always 0xb
	LIST_SELF;
	RC_DEBUG("sound: playlist %08x stop", p->guest);
	if (WaveSound* t = p->current; t && t->loaded() && engine().wave_dev) engine().post(WaveCmd{2, t});
	return SND_UNSUPPORTED;
}
uint32_t p_fade_out_stop(Cpu& c) { // slot 10: 2 s fade, then the track is gone
	LIST_SELF;
	if (!engine().wave_dev) return SND_DISABLED;
	RC_DEBUG("sound: playlist %08x fade out and stop", p->guest);
	engine().post(WaveCmd{0x10, nullptr, p});
	return SND_OK;
}
uint32_t p_set38_fade(Cpu& c) { // slots 9 and 11: slot 1/21, then slot 10
	p_set38(c);
	return p_fade_out_stop(c);
}
uint32_t p_fade(Cpu& c) { // slot 13 (target, start, ms): only target==0 matters
	LIST_SELF;
	RC_DEBUG("sound: playlist %08x fade %s over %u ms", p->guest, A(0) ? "in" : "out", A(2));
	if (engine().wave_dev) engine().post(WaveCmd{0xe, nullptr, p, static_cast<int>(A(0)), static_cast<int>(A(2))});
	return 0;
}
uint32_t p_set_volume(Cpu& c) { // slot 16
	LIST_SELF;
	wr32(p->guest + 4, A(0) & 0x7f);
	if (engine().wave_dev) engine().post(WaveCmd{0xf, nullptr, p, static_cast<int>(A(0))});
	return 0;
}
uint32_t p_set_pan(Cpu& c) {
	LIST_SELF;
	wr32(p->guest + 8, static_cast<uint32_t>(std::clamp(static_cast<int>(A(0)), -64, 63)));
	return 0;
}
uint32_t p_set30(Cpu& c) {
	LIST_SELF;
	wr32(p->guest + 0x30, A(0));
	return 0;
}
uint32_t p_set34(Cpu& c) {
	LIST_SELF;
	wr32(p->guest + 0x34, A(0));
	return 0;
}
uint32_t p_set_type(Cpu& c) {
	LIST_SELF;
	wr32(p->guest + 0x54, A(0));
	wr32(p->guest + 0x44, (rd32(p->guest + 0x44) & 1) | type_flags(A(0)));
	return 0;
}
uint32_t p_is_loaded(Cpu& c) {
	LIST_SELF;
	return (rd32(p->guest + 0x44) & 1) ? 0xFFFFFFFF : 0;
}
uint32_t p_get_type(Cpu& c) {
	LIST_SELF;
	return rd32(p->guest + 0x54);
}
// Slot 33 (FUN_10030980): load tracks[i] as the pending track; the current
// track stops looping and hands over to it at its end. The exe calls this
// on every main-loop poll while a track is pending, so the cheap checks
// come before the file is read (without the lock).
uint32_t p_queue(Cpu& c) {
	const uint32_t i = A(0);
	std::string path;
	{
		LIST_SELF;
		if (p->pending) return SND_PENDING;
		if (i > 39) return SND_PARAM;
		const uint32_t name = rd32(p->guest + 0x58 + 4 * i);
		if (!name) return SND_EMPTY_SLOT;
		path = cstr(name);
	}
	WaveData d = read_wave(path);
	LIST_SELF; // `pending` is still empty: only this method sets it
	auto t = std::make_unique<WaveSound>();
	t->set_flags(p->current ? 0x302 : 0x102);
	if (const uint32_t r = t->install(std::move(d)); r != SND_OK) {
		RC_DEBUG("sound: playlist track %s: error %#x", path.c_str(), r);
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
	RC_DEBUG("sound: playlist %08x queued %s", p->guest, path.c_str());
	return SND_OK;
}
uint32_t p_busy(Cpu& c) { // slot 34: never set in the original; the exe relies on 0
	LIST_SELF;
	return 0;
}
uint32_t p_set_music_volume(Cpu& c) { // slot 35
	LIST_SELF;
	RC_DEBUG("sound: playlist %08x music volume %d", p->guest, static_cast<int>(A(0)));
	p->music_volume = static_cast<int>(A(0));
	if (engine().wave_dev) engine().post(WaveCmd{0xf, nullptr, p, static_cast<int>(A(0))});
	return 0;
}

uint32_t list_vtable() {
	// Vtable 0x1005b3a4.
	static const uint32_t vt = vtable<36>(
	    "sound.playlist",
	    slot<p_dtor, 1>, slot<p_set38, 1>, slot<p_set38, 1>, slot<constant<SND_UNSUPPORTED>, 1>,
	    slot<p_load, 1>, slot<p_unload, 0>, slot<constant<SND_NOT_PLAYING>, 1>, slot<p_play, 0>,
	    slot<p_stop, 0>, slot<p_set38_fade, 1>, slot<p_fade_out_stop, 0>, slot<p_set38_fade, 1>,
	    slot<constant<SND_NOT_LOADED>, 0>, slot<p_fade, 3>, slot<constant<SND_NOT_PLAYING>, 0>, slot<constant<0>, 0>,
	    slot<p_set_volume, 1>, slot<p_set_pan, 1>, slot<p_set30, 1>, slot<p_set34, 1>,
	    slot<p_set_type, 1>, slot<p_set38, 1>, slot<constant<0>, 0>, slot<p_is_playing, 0>,
	    slot<p_is_loaded, 0>, slot<constant<0>, 0>, slot<constant<0>, 0>, slot<constant<SND_UNSUPPORTED>, 1>,
	    slot<constant<0>, 0>, slot<constant<0>, 0>, slot<p_get_type, 0>, slot<constant<0>, 0>,
	    slot<constant<0>, 0>, slot<p_queue, 1>, slot<p_busy, 0>, slot<p_set_music_volume, 1>);
	return vt;
}

uint32_t playlist_create() {
	const uint32_t g = galloc(0x110);
	wr32(g, list_vtable());
	wr32(g + 4, 0x7f);
	wr32(g + 0x38, 1000);
	wr32(g + 0x3c, 0x10); // the original leaves it uninitialised
	wr32(g + 0x54, 8);
	auto p = std::make_unique<Playlist>();
	p->guest = g;
	g_playlists[g] = std::move(p);
	return g;
}

// ================================================================ devices
//
// The exe calls Initialize, Shutdown and Wave_Device::GetDirectSound only
// (docs/re/sound.md 1.5).

uint32_t wd_dtor(Cpu& c) {
	{
		std::lock_guard lk(engine().mx);
		engine().wave_dev = false;
	}
	engine().close_output();
	return c.ecx;
}
// Slot 4 (hwnd, flags). Without an audio device the original returned 3 and
// the exe ran without sound; so does this.
uint32_t wd_initialize(Cpu& c) {
	if (!engine().open_output()) return SND_NO_DEVICE;
	std::lock_guard lk(engine().mx);
	engine().wave_dev = true;
	return SND_OK;
}
uint32_t wd_shutdown(Cpu& c) { // slot 5
	{
		std::lock_guard lk(engine().mx);
		engine().wave_dev = false;
	}
	engine().close_output();
	return SND_OK;
}

template <int Index, int N, uint32_t Ret = SND_UNSUPPORTED> constexpr rc::HostFn wdstub = stub<kWaveDevice, Index, N, Ret>;

uint32_t wave_device_vtable() {
	// Vtable 0x1005a304. GetDirectSound (29) returns NULL: Bink then keeps its
	// own output.
	return vtable<43>(
	    "sound.wave_device",
	    slot<wd_dtor, 1>, slot<constant<0>, 1>, slot<constant<0>, 0>, slot<constant<0>, 0>,
	    slot<wd_initialize, 2>, slot<wd_shutdown, 0>, wdstub<6, 0, 1>, wdstub<7, 1, 0>,
	    wdstub<8, 3>, wdstub<9, 1, 0>, slot<constant<0>, 0>, slot<constant<0>, 1>,
	    slot<constant<0>, 1>, slot<constant<0>, 0>, wdstub<14, 0, 0>, wdstub<15, 1, 0>,
	    wdstub<16, 0, 30>, wdstub<17, 1, 0>, wdstub<18, 0, 0>, wdstub<19, 0, 0>,
	    wdstub<20, 0, 0>, wdstub<21, 1>, wdstub<22, 0, 0>, wdstub<23, 0, 0>,
	    wdstub<24, 0, 0>, wdstub<25, 0, 0>, wdstub<26, 0, 0>, wdstub<27, 0, 0>,
	    wdstub<28, 1, SND_NOT_LOADED>, slot<constant<0>, 0>, slot<constant<0>, 0>, slot<constant<SND_UNSUPPORTED>, 1>,
	    slot<constant<0>, 1>, slot<constant<SND_UNSUPPORTED>, 1>, slot<constant<0>, 0>, wdstub<35, 3, SND_NO_DEVICE>,
	    slot<constant<SND_UNSUPPORTED>, 3>, slot<constant<SND_UNSUPPORTED>, 1>, slot<constant<SND_UNSUPPORTED>, 1>,
	    slot<constant<SND_UNSUPPORTED>, 1>, slot<constant<SND_UNSUPPORTED>, 1>, slot<constant<SND_UNSUPPORTED>, 1>,
	    slot<constant<SND_UNSUPPORTED>, 1>);
}

uint32_t md_dtor(Cpu& c) {
	std::lock_guard lk(engine().mx);
	engine().midi_dev = false;
	amb_shutdown_all();
	return c.ecx;
}
uint32_t md_initialize(Cpu& c) { // slot 4 (hwnd, flags): flags 0, midiOut stays closed
	std::lock_guard lk(engine().mx);
	engine().midi_dev = true;
	return SND_OK;
}
uint32_t md_shutdown(Cpu& c) { // slot 5
	std::lock_guard lk(engine().mx);
	engine().midi_dev = false;
	amb_shutdown_all();
	return SND_OK;
}

template <int Index, int N, uint32_t Ret = 0> constexpr rc::HostFn mdstub = stub<kMidiDevice, Index, N, Ret>;

uint32_t midi_device_vtable() {
	// Vtable 0x1005a28c.
	return vtable<25>(
	    "sound.midi_device",
	    slot<md_dtor, 1>, slot<constant<0>, 1>, slot<constant<0>, 0>, slot<constant<0>, 0>,
	    slot<md_initialize, 2>, slot<md_shutdown, 0>, mdstub<6, 0, 0x2f>, mdstub<7, 1, 0x2f>,
	    mdstub<8, 3, 0x2f>, mdstub<9, 1, 0x2f>, slot<constant<0>, 0>, slot<constant<0>, 1>,
	    slot<constant<0>, 1>, slot<constant<0>, 0>, mdstub<14, 0>, mdstub<15, 1>,
	    mdstub<16, 0, 15>, mdstub<17, 1>, mdstub<18, 0>, mdstub<19, 0>,
	    mdstub<20, 0>, mdstub<21, 0>, mdstub<22, 0>, mdstub<23, 0>,
	    mdstub<24, 0>);
}

uint32_t make_device(uint32_t vt) {
	const uint32_t g = galloc(0x40);
	wr32(g, vt);
	return g;
}

// ================================================================ exports

// 1: SNDERR create_sound(Sound** out, const char* path, int type)
uint32_t e_create_sound(Cpu& c) {
	const uint32_t out = A(0), path = A(1);
	uint32_t type = A(2);
	std::lock_guard lk(engine().mx);
	engine().collect();
	if (type == 0) {
		if (!path) type = 1;
		else {
			const std::string p = cstr(path);
			if (p.find("wav") != std::string::npos) type = 1;
			else if (p.find("mid") != std::string::npos) type = 2;
			else if (p.find("aif") != std::string::npos) type = 3;
			else if (p.find("rmi") != std::string::npos) type = 2;
		}
	}
	RC_DEBUG("sound: create_sound(%s, %u)", path ? cstr(path).c_str() : "NULL", type);
	switch (type) {
	case 1:
		wrnz32(out, wave_create(path));
		return SND_OK;
	case 5:
		if (!g_midi_dev) return SND_NO_DEVICE;
		wrnz32(out, amb_create());
		return SND_OK;
	case 8:
		wrnz32(out, playlist_create());
		return SND_OK;
	case 2:
		if (!g_midi_dev) return SND_NO_DEVICE;
		[[fallthrough]];
	case 4:
	case 6:
	case 7:
		// MIDI sequences, PCM streams and the voice-chat codec are never
		// created by the exe (docs/re/sound.md section 6).
		RC_WARN("sound: create_sound type %u (%s) is not supported", type, path ? cstr(path).c_str() : "");
		return SND_UNSUPPORTED;
	default:
		return SND_UNSUPPORTED;
	}
}

// 2: SNDERR delete_sound(Sound* s)
uint32_t e_delete_sound(Cpu& c) {
	const uint32_t g = A(0);
	if (!g) return SND_OK;
	Engine& en = engine();
	std::lock_guard lk(en.mx);
	en.collect();
	if (auto it = g_waves.find(g); it != g_waves.end()) {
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
	if (amb_delete(g)) return SND_OK;
	if (auto it = g_playlists.find(g); it != g_playlists.end()) {
		Playlist* p = it->second.get();
		if (en.wave_dev && en.running()) {
			en.post(WaveCmd{0x11, nullptr, p});
		} else {
			if (p->current) en.destroy_wave(p->current);
			if (p->pending) en.destroy_wave(p->pending);
			destroy_playlist(p);
			en.collect();
		}
		return SND_OK;
	}
	RC_ERROR("sound: delete_sound(%08x): unknown object", g);
	return SND_OK;
}

// 3: SNDERR init_sound_timer(int, unsigned flags)
uint32_t e_init_sound_timer(Cpu& c) {
	std::lock_guard lk(engine().mx);
	if (!(A(1) & 1)) engine().timer = true;
	return SND_OK;
}

// 4: SNDERR release_sound(void): the timer stops, later deletes are immediate.
uint32_t e_release_sound(Cpu& c) {
	std::lock_guard lk(engine().mx);
	engine().timer = false;
	return SND_OK;
}

// 5/6: Wave_Device
uint32_t e_wave_create_device(Cpu& c) {
	std::lock_guard lk(engine().mx);
	if (g_wave_dev) return SND_EXISTS;
	static const uint32_t vt = wave_device_vtable();
	g_wave_dev = make_device(vt);
	wrnz32(A(0), g_wave_dev);
	return SND_OK;
}
uint32_t e_wave_delete_device(Cpu& c) {
	{
		std::lock_guard lk(engine().mx);
		if (!g_wave_dev) return SND_OK;
		engine().wave_dev = false;
		gfree(g_wave_dev);
		g_wave_dev = 0;
	}
	engine().close_output();
	return SND_OK;
}

// 7/8: Midi_Device. Its existence gates AMB creation.
uint32_t e_midi_create_device(Cpu& c) {
	std::lock_guard lk(engine().mx);
	if (g_midi_dev) return SND_EXISTS;
	static const uint32_t vt = midi_device_vtable();
	g_midi_dev = make_device(vt);
	wrnz32(A(0), g_midi_dev);
	return SND_OK;
}
uint32_t e_midi_delete_device(Cpu& c) {
	std::lock_guard lk(engine().mx);
	if (!g_midi_dev) return SND_OK;
	engine().midi_dev = false;
	amb_shutdown_all();
	gfree(g_midi_dev);
	g_midi_dev = 0;
	return SND_OK;
}

// 9/10: Wave_In_Device (voice chat), which the exe never creates.
uint32_t e_wavein_create_device(Cpu& c) {
	RC_WARN("sound: Wave_In_Device is not supported");
	return SND_UNSUPPORTED;
}

// 11: the exe checks byte 1 == 0x0d.
uint32_t e_get_sound_version(Cpu&) { return 0x05000d01; }

const struct Registrar {
	Registrar() {
		// Ordinal 12 (WaveInDeviceMgr::call_back) is not imported by the exe.
		register_host_dll("sound.dll", {
		                                   {"#1", hle::cdecl_<e_create_sound>},
		                                   {"#2", hle::cdecl_<e_delete_sound>},
		                                   {"#3", hle::cdecl_<e_init_sound_timer>},
		                                   {"#4", hle::cdecl_<e_release_sound>},
		                                   {"#5", hle::cdecl_<e_wave_create_device>},
		                                   {"#6", hle::cdecl_<e_wave_delete_device>},
		                                   {"#7", hle::cdecl_<e_midi_create_device>},
		                                   {"#8", hle::cdecl_<e_midi_delete_device>},
		                                   {"#9", hle::cdecl_<e_wavein_create_device>},
		                                   {"#10", hle::cdecl_<constant<SND_OK>>},
		                                   {"#11", hle::cdecl_<e_get_sound_version>},
		                               });
	}
} g_registrar;

} // namespace

// The guest header of a destroyed wave goes back to the heap (on the main
// thread, by Engine::collect).
void release_guest_wave(WaveSound* w) {
	g_waves.erase(w->guest);
	engine().guest_graveyard.push_back(w->guest);
	w->guest = 0;
}

void destroy_playlist(Playlist* p) {
	Engine& en = engine();
	for (WaveSound* a : en.active)
		if (a->owner == p) a->owner = nullptr;
	for (auto& cmd : en.wave_cmds)
		if (cmd.list == p) cmd.list = nullptr;
	en.guest_graveyard.push_back(p->guest);
	g_playlists.erase(p->guest); // frees p
}

} // namespace hle::snd
