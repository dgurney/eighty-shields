//! The static sound managers, each constructed in its global's storage, a
//! device's, which a manager's fields fill without adding to, and
//! destroyed at exit.

use crate::audio::{MidiDevice, SoundDevice, SoundDevicePlace, WaveDevice, WaveInDevice};
use crate::state::EngineState;

pub fn sound_wave_static_destroy(es: &mut EngineState) {
	es.wave_device_live = false;
	WaveDevice::destruct(es);
}

pub fn sound_wave_static_initialize(es: &mut EngineState) {
	es.wave_device = WaveDevice::new_device();
	es.wave_device_live = true;
	es.on_exit(sound_wave_static_destroy);
}

/// Whether the wave manager is not (or no longer) constructed. The exit
/// ends it before sounds, animations and unit art that still name it; what
/// the original's mixer changes on the ended manager then (its channels'
/// members) nothing reads again, so those ends leave it out.
pub fn wave_device_ended(es: &EngineState) -> bool {
	!es.wave_device_live
}

pub fn sound_midi_static_destroy(es: &mut EngineState) {
	SoundDevice::destruct(es, SoundDevicePlace::Midi);
}

pub fn sound_midi_static_initialize(es: &mut EngineState) {
	es.midi_device = MidiDevice::new_device();
	es.on_exit(sound_midi_static_destroy);
}

pub fn sound_input_static_destroy(es: &mut EngineState) {
	SoundDevice::destruct(es, SoundDevicePlace::Input);
}

pub fn sound_input_static_initialize(es: &mut EngineState) {
	es.wave_in_device = WaveInDevice::new_device();
	es.on_exit(sound_input_static_destroy);
}
