use slotmap::{SlotMap, new_key_type};

use crate::amb::{FrameClock, MidiCommand, Sequence, Sequencer};
use crate::amb_file::AmbLoad;
use crate::assets::WaveData;
use crate::mixer::{Mixer, Playlist, WaveCommand, WaveId};
use crate::sound::{ControlValues, Device, Kind};
use crate::wave::{ACTIVE, DEFERRED, LOOP, Wave};
use crate::{GuestPath, Level, RATE, log, result};

new_key_type! {
	pub(crate) struct SoundId;
}

// A method of sound.dll's objects.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Hash)]
pub(crate) enum Op {
	Load,
	LoadFromStream,
	Unload,
	IsLoaded,
	Play,
	Stop,
	IsPlaying,
	IsLooping,
	LengthMs,
	SetVolume,
	SetPan,
	SetPitch,
	SetFrequency,
	SetLoop,
	SetStartDelay,
	SetFlags,
	Flags,
	Type,
	SetFadeTime,
	SetFadeUpTime,
	StartFade,
	Fade,
	QueueTrack,
	IsBusy,
	SetMusicVolume,
	SetFrame,
	Destroy,
}

// A call of a method, with its arguments.
#[derive(Clone, Copy, Debug)]
pub(crate) struct Call {
	pub op: Op,
	pub a: u32,
	pub b: u32,
	pub c: u32,
}

#[derive(Clone, Copy)]
enum Sound {
	Wave(WaveId),
	Amb,
	Playlist,
}

pub(crate) enum Prepared {
	None,
	Wave(Result<WaveData, u32>),
	Amb(Result<AmbLoad, u32>),
	Track(Vec<u8>, Result<WaveData, u32>),
}

pub(crate) enum Reply {
	Done(u32),
	Reload(Vec<u8>),
}

#[derive(Default)]
pub(crate) struct Engine {
	sounds: SlotMap<SoundId, Sound>,
	pub mixer: Mixer,
	pub sequencer: Sequencer,
	timer: bool,
	wave_registered: bool,
	midi_registered: bool,
}

impl Engine {
	pub fn create(
		&mut self,
		filename: Option<&GuestPath>,
		mut kind: u32,
		controls: &mut ControlValues,
	) -> Result<(SoundId, Kind), u32> {
		if kind == 0 {
			kind = match filename {
				None => 1,
				Some(path) if path.windows(3).any(|s| s == b"wav") => 1,
				Some(path) if path.windows(3).any(|s| s == b"mid") => 2,
				Some(path) if path.windows(3).any(|s| s == b"aif") => 3,
				Some(path) if path.windows(3).any(|s| s == b"rmi") => 2,
				_ => 0,
			};
		}
		if matches!(kind, 2 | 5) && !self.midi_registered {
			return Err(result::NO_DEVICE);
		}
		controls.volume = 127;
		controls.fade_time = 1000;
		controls.channel = 16;
		// FUN_1002bd80 initializes the base type bits at +0x44.
		controls.flags = match kind {
			1 => 0x4,
			2 => 0x8,
			4 => 0x10,
			5 => 0x28,
			6 => 0x100,
			7 => 0x80,
			_ => 0,
		};
		controls.sound_type = kind;
		match kind {
			1 => {
				let mut wave = Wave::default();
				wave.name = filename.unwrap_or_default().to_vec();
				let wave = self.mixer.waves.insert(wave);
				let id = self.sounds.insert(Sound::Wave(wave));
				self.mixer.waves[wave].registration = Some(id);
				Ok((id, Kind::Wave))
			}
			5 => {
				controls.wave_flags = 1;
				let id = self.sounds.insert(Sound::Amb);
				self.sequencer.sequences.insert(id, Sequence::default());
				Ok((id, Kind::Amb))
			}
			8 => {
				let id = self.sounds.insert(Sound::Playlist);
				self.mixer.playlists.insert(id, Playlist::default());
				Ok((id, Kind::Playlist))
			}
			_ => Err(result::UNSUPPORTED),
		}
	}

	pub fn collect(&mut self) {
		self.sequencer.collect(&mut self.mixer);
	}

	pub fn finish_releases(&mut self) {
		for id in self
			.mixer
			.released
			.drain(..)
			.chain(self.sequencer.released.drain(..))
		{
			self.sounds.remove(id);
		}
	}

	fn running(&self) -> bool {
		self.timer && (self.mixer.device || self.sequencer.device)
	}

	pub fn start_timer(&mut self, flags: u32) {
		if flags & 1 == 0 {
			self.timer = true;
		}
	}

	pub fn stop_timer(&mut self) {
		self.timer = false;
	}

	pub fn create_device(&mut self, device: Device) -> u32 {
		let registered = match device {
			Device::Input => return result::UNSUPPORTED,
			Device::Wave => &mut self.wave_registered,
			_ => &mut self.midi_registered,
		};
		if std::mem::replace(registered, true) {
			result::EXISTS
		} else {
			result::OK
		}
	}

	pub fn initialize_device(&mut self, device: Device) -> u32 {
		match device {
			Device::Input => return result::UNSUPPORTED,
			Device::Wave => self.mixer.device = true,
			_ => self.sequencer.device = true,
		}
		result::OK
	}

	pub fn shutdown_device(&mut self, device: Device) {
		match device {
			Device::Wave => self.mixer.device = false,
			Device::Midi => self.sequencer.shutdown(),
			_ => {}
		}
	}

	pub fn delete_device(&mut self, device: Device) -> bool {
		let registered = match device {
			Device::Input => return false,
			Device::Wave => &mut self.wave_registered,
			_ => &mut self.midi_registered,
		};
		if !std::mem::take(registered) {
			return false;
		}
		self.shutdown_device(device);
		true
	}

	pub fn render(&mut self, output: &mut [f32]) {
		output.fill(0.0);
		if self.running() {
			let dt = (output.len() / 2) as f64 * 1000.0 / f64::from(RATE);
			// The executable initializes MIDI first. Its tick can start
			// instruments that enter the wave mix in the same block.
			if self.sequencer.device {
				self.sequencer.tick(dt, &mut self.mixer);
			}
			if self.mixer.device {
				self.mixer.mix(dt, output);
			}
		}
		for sample in output {
			*sample = sample.clamp(-1.0, 1.0);
		}
	}

	pub fn check_track(&self, id: SoundId, index: u32) -> u32 {
		let Some(list) = self.mixer.playlists.get(id) else {
			return released(Kind::Playlist);
		};
		if list.pending.is_some() {
			result::PENDING
		} else if index > 39 {
			result::BAD_PARAMETER
		} else {
			result::OK
		}
	}

	pub fn call(
		&mut self,
		id: SoundId,
		kind: Kind,
		call: &Call,
		prepared: Prepared,
		controls: &mut ControlValues,
	) -> Reply {
		let Some(sound) = self.sounds.get(id).copied() else {
			return Reply::Done(if call.op == Op::Destroy {
				log(
					Level::Error,
					format_args!("sound: delete_sound called on an unknown object"),
				);
				result::OK
			} else {
				released(kind)
			});
		};
		if let Sound::Amb = sound {
			self.sequencer.sequences[id].clock = FrameClock {
				sync: controls.wave_flags & 2 != 0,
				ms_per_frame: controls.pitch as u32,
			};
		}
		if call.op == Op::Destroy {
			return Reply::Done(self.destroy(id, sound));
		}
		Reply::Done(match sound {
			Sound::Wave(wave) => return self.call_wave(wave, call, prepared, controls),
			Sound::Amb => self.call_amb(id, call, prepared, controls),
			Sound::Playlist => self.call_playlist(id, call, prepared, controls),
		})
	}

	fn destroy(&mut self, id: SoundId, sound: Sound) -> u32 {
		let running = self.running();
		match sound {
			Sound::Wave(wave) => {
				if self.mixer.waves[wave].delete_pending {
					return result::DELETE_PENDING;
				}
				if running && self.mixer.device {
					self.mixer.waves[wave].delete_pending = true;
					self.mixer.post(WaveCommand::Delete(wave));
				} else {
					self.mixer.remove_wave(wave);
				}
			}
			Sound::Amb => {
				if running && self.sequencer.device {
					self.sequencer.post(MidiCommand::Delete(id));
				} else {
					self.sequencer.remove(id);
					self.collect();
				}
			}
			Sound::Playlist => {
				if running && self.mixer.device {
					self.mixer.post(WaveCommand::DeletePlaylist(id));
				} else {
					self.mixer.remove_playlist(id);
				}
			}
		}
		result::OK
	}

	fn call_wave(
		&mut self,
		id: WaveId,
		call: &Call,
		prepared: Prepared,
		controls: &mut ControlValues,
	) -> Reply {
		let Call { op, a, b, c } = *call;
		let wave = &mut self.mixer.waves[id];
		match op {
			Op::Load => {
				let Prepared::Wave(data) = prepared else {
					unreachable!()
				};
				return Reply::Done(wave.install(data));
			}
			Op::Unload if wave.loaded() => {
				if !self.mixer.device {
					return Reply::Done(result::NOT_LOADED);
				}
				self.mixer.post(WaveCommand::Unload(id));
			}
			Op::Unload => {} // 0x1003bdda returns IsLoaded's zero for an unloaded wave.
			Op::Play => {
				let reload = match prepared {
					Prepared::Wave(data) => Some(data),
					_ if self.mixer.device
						&& !wave.delete_pending
						&& !wave.loaded()
						&& wave.base_flags & DEFERRED != 0
						&& (wave.flags & ACTIVE == 0 || wave.is_static()) =>
					{
						return Reply::Reload(wave.name.clone());
					}
					_ => None,
				};
				return Reply::Done(self.mixer.play(id, reload));
			}
			Op::Stop => {
				if !wave.loaded() {
					return Reply::Done(result::NOT_PLAYING);
				}
				if self.mixer.device {
					self.mixer.post(WaveCommand::Stop(id));
				}
			}
			Op::IsLoaded => return Reply::Done(truth(wave.loaded())),
			Op::IsPlaying => return Reply::Done(u32::from(wave.playing())),
			Op::IsLooping => return Reply::Done(truth(wave.flags & LOOP != 0)),
			Op::LengthMs => return Reply::Done(wave.length_ms),
			Op::SetVolume => {
				wave.set_volume(a as i32);
				controls.volume = wave.volume;
			}
			Op::SetPan => {
				wave.set_pan(a as i32);
				controls.pan = wave.pan;
			}
			Op::SetPitch => wave.set_pitch(a as i32),
			Op::SetLoop => wave.set_loop(a & 1 != 0),
			Op::SetStartDelay => wave.start_delay = a as i32,
			Op::SetFlags => {
				wave.set_flags(a);
				controls.wave_flags = wave.base_flags;
			}
			Op::Flags => return Reply::Done(wave.get_flags()),
			Op::Type => return Reply::Done(1),
			Op::SetFadeTime => wave.set_fade_down(a),
			Op::SetFadeUpTime => wave.set_fade_up(a),
			Op::StartFade => return Reply::Done(wave.start_fade()),
			Op::Fade => wave.ramp(a as i32, b as i32, c),
			_ => unreachable!(),
		}
		Reply::Done(result::OK)
	}

	fn call_playlist(
		&mut self,
		id: SoundId,
		call: &Call,
		prepared: Prepared,
		controls: &mut ControlValues,
	) -> u32 {
		let list = &mut self.mixer.playlists[id];
		let Call { op, a, c, .. } = *call;
		match op {
			Op::Load => return result::DISABLED,
			Op::Unload => controls.flags &= !1,
			Op::IsLoaded => return truth(controls.flags & 1 != 0),
			Op::Play => return self.mixer.play_playlist(id), // Slot 7, FUN_10030b10.
			Op::Stop => {
				if let Some(track) = list.current
					&& self.mixer.device
					&& self.mixer.waves[track].loaded()
				{
					self.mixer.post(WaveCommand::Stop(track));
				}
				return result::UNSUPPORTED;
			}
			Op::IsPlaying => {
				return u32::from(
					list.current
						.is_some_and(|track| self.mixer.waves[track].playing()),
				);
			}
			Op::SetVolume => {
				controls.volume = (a & 0x7f) as i32;
				if self.mixer.device {
					self.mixer.post(WaveCommand::Volume(id, a as i32));
				}
			}
			Op::SetPan => controls.pan = (a as i32).clamp(-64, 63),
			Op::SetLoop => controls.loop_count = a,
			Op::SetStartDelay => controls.delay = a,
			Op::Type => return controls.sound_type,
			Op::SetFadeTime | Op::SetFadeUpTime => return set_fade_time(controls, a),
			Op::StartFade => {
				if !self.mixer.device {
					return result::DISABLED;
				}
				self.mixer.post(WaveCommand::FadeOut(id));
			}
			Op::Fade => {
				if self.mixer.device {
					self.mixer.post(WaveCommand::Fade(id, a as i32, c));
				}
			}
			// Slot 33 (FUN_10030980) queues the next track for handover.
			Op::QueueTrack => {
				let Prepared::Track(name, data) = prepared else {
					unreachable!()
				};
				let status = self.check_track(id, a);
				if status != result::OK {
					return status;
				}
				return self.mixer.queue_track(id, name, data);
			}
			Op::IsBusy => return 0,
			Op::SetMusicVolume => {
				list.music_volume = a as i32;
				if self.mixer.device {
					self.mixer.post(WaveCommand::Volume(id, a as i32));
				}
			}
			_ => unreachable!(),
		}
		result::OK
	}

	fn call_amb(
		&mut self,
		id: SoundId,
		call: &Call,
		prepared: Prepared,
		controls: &mut ControlValues,
	) -> u32 {
		let seq = &mut self.sequencer.sequences[id];
		let Call { op, a, .. } = *call;
		match op {
			Op::Load => {
				let Prepared::Amb(load) = prepared else {
					unreachable!()
				};
				match load {
					Ok(load) => self.sequencer.load(id, load, &mut self.mixer),
					Err(error) => return error,
				}
			}
			Op::Unload => {
				if !self.sequencer.device {
					return result::NOT_LOADED;
				}
				self.sequencer.post(MidiCommand::Release(id));
			}
			// The AMB loader never sets the loaded bit in SoundBase +0x44.
			Op::IsLoaded => return truth(controls.flags & 1 != 0),
			Op::Play => return self.sequencer.play(id, &mut self.mixer),
			Op::Stop => {
				if !seq.loaded() {
					return result::NOT_PLAYING;
				}
				if self.sequencer.device {
					self.sequencer.post(MidiCommand::Stop(id));
				}
			}
			Op::IsPlaying => return u32::from(seq.playing()),
			Op::IsLooping => return u32::from(seq.active),
			Op::SetVolume => {
				let volume = (a as i32).clamp(0, 127);
				seq.set_volume(volume);
				controls.volume = volume;
			}
			Op::SetPan => controls.pan = (a as i32).clamp(-64, 63),
			Op::SetLoop => seq.active = a & 1 != 0,
			Op::SetStartDelay => controls.delay = a,
			Op::Type => return controls.sound_type,
			Op::SetFadeUpTime => return set_fade_time(controls, a),
			Op::StartFade => {
				// FUN_100212e0 posts the fade as a stop at the next tick.
				if seq.request_fade() && self.sequencer.device {
					self.sequencer.post(MidiCommand::Stop(id));
				}
			}
			Op::SetFrame => seq.set_frame(a),
			_ => unreachable!(),
		}
		result::OK
	}
}

pub(crate) fn released(kind: Kind) -> u32 {
	log(
		Level::Error,
		format_args!(
			"sound: {} method called on a released object",
			kind_name(kind)
		),
	);
	if kind == Kind::Amb {
		result::UNSUPPORTED
	} else {
		result::NOT_PLAYING
	}
}

pub(crate) fn kind_name(kind: Kind) -> &'static str {
	match kind {
		Kind::Wave => "wave",
		Kind::Playlist => "playlist",
		_ => "AMB",
	}
}

fn truth(value: bool) -> u32 {
	if value { u32::MAX } else { 0 }
}

fn set_fade_time(controls: &mut ControlValues, ms: u32) -> u32 {
	if ms == 0 {
		return result::BAD_PARAMETER;
	}
	controls.fade_time = ms;
	result::OK
}

#[cfg(test)]
mod tests {
	use std::sync::Arc;

	use crate::assets::Pcm;

	use super::*;

	fn sample(instanced: bool) -> WaveData {
		WaveData::Pcm(Arc::new(Pcm {
			data: vec![16384; 8],
			rate: RATE,
			channels: 1,
			data_bytes: if instanced { 16 } else { 0x20000 },
			unity_note: 60,
			loop_region: None,
		}))
	}

	fn running() -> Engine {
		let mut engine = Engine::default();
		assert_eq!(engine.create_device(Device::Wave), result::OK);
		assert_eq!(engine.initialize_device(Device::Wave), result::OK);
		engine.start_timer(0);
		engine
	}

	fn call(engine: &mut Engine, id: SoundId, op: Op, a: u32) -> u32 {
		let reply = engine.call(
			id,
			Kind::Wave,
			&Call { op, a, b: 0, c: 0 },
			Prepared::None,
			&mut ControlValues::default(),
		);
		let Reply::Done(status) = reply else {
			panic!("unexpected reload")
		};
		status
	}

	#[test]
	fn queued_play_stop_and_delete_run_on_the_tick() {
		let mut engine = running();
		let (id, _) = engine
			.create(None, 1, &mut ControlValues::default())
			.unwrap();
		let Sound::Wave(wave) = engine.sounds[id] else {
			panic!()
		};
		engine.mixer.waves[wave].install(Ok(sample(true)));
		let mut output = [0.0; 4];

		assert_eq!(call(&mut engine, id, Op::Play, 0), result::OK);
		assert_eq!(call(&mut engine, id, Op::IsPlaying, 0), 0);
		assert_eq!(call(&mut engine, id, Op::StartFade, 0), result::FADE_IDLE);
		engine.render(&mut output);
		assert_eq!(output, [0.5; 4]);
		assert_eq!(call(&mut engine, id, Op::IsPlaying, 0), 1);

		assert_eq!(call(&mut engine, id, Op::Play, 0), result::OK);
		engine.render(&mut output);
		assert_eq!(output, [1.0; 4]);

		assert_eq!(call(&mut engine, id, Op::Stop, 0), result::OK);
		assert_eq!(call(&mut engine, id, Op::IsPlaying, 0), 1);
		engine.render(&mut output);
		assert_eq!(output, [0.0; 4]);
		assert_eq!(call(&mut engine, id, Op::IsPlaying, 0), 0);

		assert_eq!(call(&mut engine, id, Op::Destroy, 0), result::OK);
		assert_eq!(
			call(&mut engine, id, Op::Destroy, 0),
			result::DELETE_PENDING
		);
		engine.finish_releases();
		assert!(engine.sounds.contains_key(id));
		engine.render(&mut output);
		engine.finish_releases();
		assert!(!engine.sounds.contains_key(id));
		assert_eq!(call(&mut engine, id, Op::Play, 0), result::NOT_PLAYING);
	}

	#[test]
	fn fade_stops_but_ramp_keeps_the_stream_active() {
		let mut engine = running();
		let (id, _) = engine
			.create(None, 1, &mut ControlValues::default())
			.unwrap();
		let Sound::Wave(wave) = engine.sounds[id] else {
			panic!()
		};
		engine.mixer.waves[wave].install(Ok(sample(false)));
		assert_eq!(call(&mut engine, id, Op::SetLoop, 1), result::OK);
		assert_eq!(call(&mut engine, id, Op::Play, 0), result::OK);
		let mut output = [0.0; 2646]; // FUN_10036bb0's 30 ms tick.
		engine.render(&mut output);
		assert_eq!(output[0], 0.5);

		engine.mixer.waves[wave].ramp(0, -1, 60);
		engine.render(&mut output);
		assert_eq!(output[0], 0.25);
		engine.render(&mut output);
		assert_eq!(output[0], 0.0);
		assert_eq!(call(&mut engine, id, Op::IsPlaying, 0), 1);

		assert_eq!(call(&mut engine, id, Op::SetVolume, 127), result::OK);
		assert_eq!(call(&mut engine, id, Op::SetFadeTime, 60), result::OK);
		assert_eq!(call(&mut engine, id, Op::StartFade, 0), result::OK);
		engine.render(&mut output);
		assert_eq!(output[0], 0.25);
		engine.render(&mut output);
		assert_eq!(output[0], 0.0);
		assert_eq!(call(&mut engine, id, Op::IsPlaying, 0), 0);
	}

	#[test]
	fn playlist_hands_off_inside_the_same_block() {
		let mut engine = running();
		let (id, _) = engine
			.create(None, 8, &mut ControlValues::default())
			.unwrap();
		assert_eq!(
			engine
				.mixer
				.queue_track(id, b"first".to_vec(), Ok(sample(false))),
			result::OK
		);
		assert_eq!(engine.check_track(id, 1), result::PENDING);
		assert_eq!(engine.mixer.play_playlist(id), result::OK);
		let first = engine.mixer.playlists[id].current.unwrap();

		let data = WaveData::Pcm(Arc::new(Pcm {
			data: vec![-16384; 16],
			rate: RATE,
			channels: 1,
			data_bytes: 32,
			unity_note: 60,
			loop_region: None,
		}));
		assert_eq!(
			engine.mixer.queue_track(id, b"second".to_vec(), Ok(data)),
			result::OK
		);
		let second = engine.mixer.playlists[id].pending.unwrap();
		let mut output = [0.0; 20];
		engine.render(&mut output);
		assert_eq!(engine.mixer.playlists[id].current, Some(second));
		assert_eq!(engine.mixer.playlists[id].pending, None);
		assert!(!engine.mixer.waves.contains_key(first));
		assert_eq!(&output[..16], &[0.5; 16]);
		assert_eq!(&output[16..], &[-0.5; 4]);
	}
}
