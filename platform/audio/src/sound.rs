//! The game's sounds, as the game uses them: a sound loaded, played, faded
//! and stopped; a playlist of music tracks; an AMB sound set clocked by an
//! animation. The engine behind it replaces the original sound.dll and keeps
//! its observable state machine: when a sound starts and stops playing, which
//! calls fail with which result, and what is destroyed when.
//!
//! Results are the original library's own values. The game relays and
//! compares them, so they stay numbers: 0 is success unless a method says
//! otherwise. Every call is made on the game's thread.

use crate::engine::{Call, Op};
use crate::host;

// The results made on this side of the engine; the rest come from it.
pub const OK: u32 = 0;
pub const NO_DEVICE: u32 = 3;
// sound.dll's version.
pub const VERSION: u32 = 0x0500_0d01;

// The fields of the game's sound object that the engine reads and writes.
// Each call takes them from the game and gives them back changed, as the
// original's sound.dll wrote into its object; the pitch it reads but never
// writes back.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct ControlValues {
	pub volume: i32,
	pub pan: i32,
	pub pitch: i32,
	pub loop_count: u32,
	pub delay: u32,
	pub fade_time: u32,
	pub channel: u32,
	pub flags: u32,
	pub sound_type: u32,
	pub wave_flags: u32,
}

impl ControlValues {
	fn apply(&mut self, after: Self) {
		*self = Self {
			pitch: self.pitch,
			..after
		};
	}
}

// What a sound is: the original's types 1, 5 and 8.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
#[repr(u8)]
pub enum Kind {
	Wave = 1,
	Amb = 5,
	Playlist = 8,
}

// The original's devices.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
#[repr(i32)]
pub enum Device {
	None,
	Wave,
	Midi,
	Input,
}

// One sound of any kind, a handle. Every kind answers every method: where
// the original class had no behaviour of its own for a call, it returns what
// that class returned. A handle stays callable after destroy() or after the
// engine destroyed the sound on its own; it then answers as a released
// object does.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Sound {
	id: u64,
	kind: Kind,
}

// A sound of the original's type: 1 a wave, 5 an AMB set, 8 a playlist, 0 by
// the file's name (`filename`, none for no file). The type made is written to
// `values.sound_type`. The error where none is made.
pub fn create(
	values: &mut ControlValues,
	filename: Option<&[u8]>,
	kind: u32,
) -> Result<Sound, u32> {
	let mut after = *values;
	let made = host::create_sound(filename, kind, &mut after);
	values.apply(after);
	made.map(|(id, kind)| Sound { id, kind })
}

// Starts the engine's tick (flags bit 0 clear) or not; stop_timer stops it.
pub fn start_timer(flags: u32) {
	host::start_timer(flags);
}

pub fn stop_timer() {
	host::stop_timer();
}

pub fn create_device(device: Device) -> u32 {
	host::create_device(device)
}

// The wave device opens the host's audio output (or, in deterministic mode,
// the virtual clock's): NO_DEVICE where it cannot.
pub fn initialize_device(device: Device) -> u32 {
	host::initialize_device(device)
}

pub fn shutdown_device(device: Device) {
	host::shutdown_device(device);
}

pub fn delete_device(device: Device) {
	host::delete_device(device);
}

// In deterministic mode the message pump drives the audio clock.
pub fn advance_virtual_time() {
	host::advance_virtual_time();
}

impl Sound {
	pub fn kind(self) -> Kind {
		self.kind
	}

	fn call(self, values: &mut ControlValues, op: Op, a: u32, b: u32, c: u32) -> u32 {
		self.call_with(values, Call { op, a, b, c }, b"", &mut |_| None)
	}

	fn call_with(
		self,
		values: &mut ControlValues,
		call: Call,
		filename: &[u8],
		track: &mut dyn FnMut(u32) -> Option<Vec<u8>>,
	) -> u32 {
		let mut after = *values;
		let status = host::sound_call(self.id, self.kind, call, filename, track, &mut after);
		values.apply(after);
		status
	}

	// The file. A playlist ignores load(); an AMB set reads its samples too.
	pub fn load(self, values: &mut ControlValues, filename: &[u8]) -> u32 {
		self.call_with(
			values,
			Call {
				op: Op::Load,
				a: 0,
				b: 0,
				c: 0,
			},
			filename,
			&mut |_| None,
		)
	}
	pub fn load_from_stream(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::LoadFromStream, 0, 0, 0)
	}
	pub fn unload(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::Unload, 0, 0, 0)
	}
	pub fn is_loaded(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::IsLoaded, 0, 0, 0)
	}

	// Playing. Starting and stopping take effect at the engine's next tick.
	pub fn play(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::Play, 0, 0, 0)
	}
	pub fn stop(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::Stop, 0, 0, 0)
	}
	pub fn is_playing(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::IsPlaying, 0, 0, 0)
	}
	pub fn is_looping(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::IsLooping, 0, 0, 0)
	}
	pub fn length_ms(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::LengthMs, 0, 0, 0)
	}

	// Controls.
	pub fn set_volume(self, values: &mut ControlValues, volume: u32) -> u32 {
		self.call(values, Op::SetVolume, volume, 0, 0)
	}
	pub fn set_pan(self, values: &mut ControlValues, pan: u32) -> u32 {
		self.call(values, Op::SetPan, pan, 0, 0)
	}
	pub fn set_pitch(self, values: &mut ControlValues, cents: u32) -> u32 {
		self.call(values, Op::SetPitch, cents, 0, 0)
	}
	pub fn set_frequency(self, values: &mut ControlValues, frequency: u32) -> u32 {
		self.call(values, Op::SetFrequency, frequency, 0, 0)
	}
	pub fn set_loop(self, values: &mut ControlValues, count: u32) -> u32 {
		self.call(values, Op::SetLoop, count, 0, 0)
	}
	pub fn set_start_delay(self, values: &mut ControlValues, ms: u32) -> u32 {
		self.call(values, Op::SetStartDelay, ms, 0, 0)
	}
	pub fn set_flags(self, values: &mut ControlValues, flags: u32) -> u32 {
		self.call(values, Op::SetFlags, flags, 0, 0)
	}
	pub fn flags(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::Flags, 0, 0, 0)
	}
	pub fn sound_type(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::Type, 0, 0, 0)
	}

	// Fades. start_fade() runs the fade last set up; fade() goes from one
	// volume to another over a time and keeps playing (u32::MAX: the current
	// volume).
	pub fn set_fade_time(self, values: &mut ControlValues, ms: u32) -> u32 {
		self.call(values, Op::SetFadeTime, ms, 0, 0)
	}
	pub fn set_fade_up_time(self, values: &mut ControlValues, ms: u32) -> u32 {
		self.call(values, Op::SetFadeUpTime, ms, 0, 0)
	}
	pub fn start_fade(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::StartFade, 0, 0, 0)
	}
	pub fn fade(self, values: &mut ControlValues, target: u32, start: u32, ms: u32) -> u32 {
		self.call(values, Op::Fade, target, start, ms)
	}

	// A playlist: the track that follows the current one, whose name (a
	// guest path) `track` gives for its index, none for an empty slot; and
	// the music volume.
	pub fn queue_track(
		self,
		values: &mut ControlValues,
		index: u32,
		mut track: impl FnMut(u32) -> Option<Vec<u8>>,
	) -> u32 {
		self.call_with(
			values,
			Call {
				op: Op::QueueTrack,
				a: index,
				b: 0,
				c: 0,
			},
			b"",
			&mut track,
		)
	}
	pub fn is_busy(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::IsBusy, 0, 0, 0)
	}
	pub fn set_music_volume(self, values: &mut ControlValues, volume: u32) -> u32 {
		self.call(values, Op::SetMusicVolume, volume, 0, 0)
	}

	// An AMB set clocked by an animation: the frame the animation shows.
	pub fn set_frame(self, values: &mut ControlValues, frame: u32) -> u32 {
		self.call(values, Op::SetFrame, frame, 0, 0)
	}

	// Ends the sound: at the engine's next tick while its timer runs, at once
	// otherwise.
	pub fn destroy(self, values: &mut ControlValues) -> u32 {
		self.call(values, Op::Destroy, 0, 0, 0)
	}
}
