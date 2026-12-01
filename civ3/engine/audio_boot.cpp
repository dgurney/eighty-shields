// Static sound managers are constructed before main and destroyed by atexit.
#include "platform/lifetime.h"
#include "civ3/engine/state.h"
#include "civ3/engine/audio.h"
#include "civ3/exe_names.h"
#include "civ3/crt/host.h"

#include <memory>

// Each manager's class made in its global's storage, a device's, which a
// manager's fields fill without adding to.
static_assert(sizeof(civ3::SoundWaveManager) == sizeof(civ3::SoundDevice));
static_assert(sizeof(civ3::SoundMidiManager) == sizeof(civ3::SoundDevice));
static_assert(sizeof(civ3::SoundInputManager) == sizeof(civ3::SoundDevice));

namespace {
// Whether the wave manager is between its constructor and its destructor.
bool sound_wave_manager_live = false;
} // namespace

void civ3::engine::sound_wave_static_destroy() {
	sound_wave_manager_live = false;
	std::destroy_at(&civ3::the_sound_wave_manager());
}
uint32_t civ3::engine::sound_wave_static_initialize() {
	new (&civ3::the_sound_wave_manager()) SoundWaveManager;
	sound_wave_manager_live = true;
	return platform::lifetime::on_exit(&civ3::engine::sound_wave_static_destroy);
}
bool civ3::engine::sound_wave_manager_ended() { return !sound_wave_manager_live; }
void civ3::engine::sound_midi_static_destroy() { std::destroy_at(&civ3::the_sound_midi_manager()); }
uint32_t civ3::engine::sound_midi_static_initialize() {
	new (&civ3::the_sound_midi_manager()) SoundMidiManager;
	return platform::lifetime::on_exit(&civ3::engine::sound_midi_static_destroy);
}
void civ3::engine::sound_input_static_destroy() { std::destroy_at(&civ3::the_sound_input_manager()); }
uint32_t civ3::engine::sound_input_static_initialize() {
	new (&civ3::the_sound_input_manager()) SoundInputManager;
	return platform::lifetime::on_exit(&civ3::engine::sound_input_static_destroy);
}
