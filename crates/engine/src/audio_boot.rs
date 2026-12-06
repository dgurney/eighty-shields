//! The static sound managers, each constructed in its global's storage, a
//! device's, which a manager's fields fill without adding to, and
//! destroyed at exit.

use crate::audio::{
	SoundDevice, SoundDevicePlace, SoundInputManager, SoundMidiManager, SoundWaveManager,
};
use crate::state::EngineState;

pub fn sound_wave_static_destroy(es: &mut EngineState) {
	es.sound_wave_manager_live = false;
	SoundWaveManager::destruct(es);
}

pub fn sound_wave_static_initialize(es: &mut EngineState) -> u32 {
	es.sound_wave_manager = SoundWaveManager::new();
	es.sound_wave_manager_live = true;
	es.on_exit(sound_wave_static_destroy)
}

/// Whether the wave manager is not (or no longer) constructed. The exit
/// ends it before sounds, animations and unit art that still name it; what
/// the original's mixer changes on the ended manager then (its channels'
/// members) nothing reads again, so those ends leave it out.
pub fn sound_wave_manager_ended(es: &EngineState) -> bool {
	!es.sound_wave_manager_live
}

pub fn sound_midi_static_destroy(es: &mut EngineState) {
	SoundDevice::destruct(es, SoundDevicePlace::Midi);
}

pub fn sound_midi_static_initialize(es: &mut EngineState) -> u32 {
	es.sound_midi_manager = SoundMidiManager::new();
	es.on_exit(sound_midi_static_destroy)
}

pub fn sound_input_static_destroy(es: &mut EngineState) {
	SoundDevice::destruct(es, SoundDevicePlace::Input);
}

pub fn sound_input_static_initialize(es: &mut EngineState) -> u32 {
	es.sound_input_manager = SoundInputManager::new();
	es.on_exit(sound_input_static_destroy)
}
