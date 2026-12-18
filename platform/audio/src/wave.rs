use crate::assets::{Pcm, WaveData};
use crate::engine::SoundId;
use crate::mixer::WaveId;
use crate::{RATE, TICK_MS, result};

pub(crate) const STATIC: u32 = 0x1;
const LOADED: u32 = 0x2;
pub(crate) const LOOP: u32 = 0x4;
pub(crate) const FADING: u32 = 0x8;
pub(crate) const DONE: u32 = 0x10;
pub(crate) const ACTIVE: u32 = 0x40;

const MP3: u32 = 0x4;
const FADE_UP: u32 = 0x8;
const RAMP: u32 = 0x10;
const THREE_D: u32 = 0x20;
const DIRECT_SOUND: u32 = 0x40;
pub(crate) const SUCCESSOR: u32 = 0x80;
const FULL_DECODE: u32 = 0x200;
pub(crate) const CLEAR_SLOT: u32 = 0x400;

const BASE_STATIC: u32 = 0x1;
pub(crate) const DEFERRED: u32 = 0x2;
const HARDWARE: u32 = 0x4;
const BASE_THREE_D: u32 = 0x8;
pub(crate) const ONE_SHOT: u32 = 0x10;
const BASE_DIRECT_SOUND: u32 = 0x20;
const BASE_FULL_DECODE: u32 = 0x40;

const VOICES: usize = 16;

// Pitch table of the original (0x1005b6e8), with linear interpolation
// within a semitone. Keep its values rather than recomputing with pow.
#[allow(clippy::excessive_precision, clippy::approx_constant)]
const SEMITONE: [f64; 25] = [
	0.5,
	0.52973154717964765,
	0.56123102415468651,
	0.59460355750136051,
	0.62996052494743660,
	0.66741992708501718,
	0.70710678118654757,
	0.74915353843834076,
	0.79370052598409979,
	0.84089641525371450,
	0.89089871814033927,
	0.94387431268169353,
	1.0,
	1.0594630943592953,
	1.1224620483093730,
	1.1892071150027210,
	1.2599210498948732,
	1.3348398541700344,
	1.4142135623730951,
	1.4983070768766815,
	1.5874010519681994,
	1.6817928305074290,
	1.7817974362806785,
	1.8877486253633868,
	2.0,
];

// FUN_10036a90 balances the two sides in the original's 16.16 domain.
fn balance(volume: i32, pan: i32) -> [f32; 2] {
	let delta = (i64::from(volume) * i64::from(pan) / if pan < 0 { 64 } else { 63 }) as i32;
	[volume.wrapping_sub(delta), volume.wrapping_add(delta)]
		.map(|v| v.clamp(0, 65536) as f32 / 65536.0)
}

#[derive(Clone, Copy, Default)]
pub(crate) struct Instance {
	pub velocity: i32,
	pub looping: bool,
	pub pos: f64,
	pub ratio: f64,
	pub vol16: i32,
	pub pan: i32,
	pub delay_ms: f64,
}

#[derive(Default)]
pub(crate) struct Interpolation {
	pub frames: Option<[[f32; 2]; 2]>,
	pub fraction: f64,
}

pub(crate) struct Wave {
	pub name: Vec<u8>,
	pub registration: Option<SoundId>,
	pub owner: Option<SoundId>,
	pub successor: Option<WaveId>,
	pub clear_slot: bool,
	pub copies: Vec<WaveId>,
	pub instrument: bool,
	pub delete_pending: bool,

	// The engine's +0x58, +0x5c and the base object's +0x58.
	pub flags: u32,
	pub ext_flags: u32,
	pub base_flags: u32,
	loop_field: bool,
	pub volume: i32,
	pub pan: i32,
	pub start_delay: i32,
	pub pitch_cents: i32,
	pub ratio: f64,

	nominal16: i32,
	cur16: i32,
	level: f64,
	target: f64,
	step: f64,
	pub fade_ms: u32,

	source: Option<WaveData>,
	pub length_ms: u32,
	pub instances: [Option<Instance>; VOICES],
	pub source_rate: u32,
	stream_pos: usize,
	pub interpolation: Interpolation,
}

impl Default for Wave {
	fn default() -> Self {
		Self {
			name: Vec::new(),
			registration: None,
			owner: None,
			successor: None,
			clear_slot: false,
			copies: Vec::new(),
			instrument: false,
			delete_pending: false,
			flags: 0,
			ext_flags: 0,
			base_flags: 0,
			loop_field: false,
			volume: 127,
			pan: 0,
			start_delay: 0,
			pitch_cents: 0,
			ratio: 1.0,
			nominal16: 65536,
			cur16: 65536,
			level: 1.0,
			target: 1.0,
			step: 1.0 / (1000.0 / TICK_MS).floor(),
			fade_ms: 1000,
			source: None,
			length_ms: 0,
			instances: [None; VOICES],
			source_rate: RATE,
			stream_pos: 0,
			interpolation: Interpolation::default(),
		}
	}
}

impl Wave {
	pub fn is_static(&self) -> bool {
		self.flags & STATIC != 0
	}

	pub fn is_direct_sound(&self) -> bool {
		self.ext_flags & (MP3 | DIRECT_SOUND) != 0
	}

	pub fn loaded(&self) -> bool {
		self.flags & LOADED != 0
	}

	pub fn playing(&self) -> bool {
		self.flags & (ACTIVE | DONE) == ACTIVE
	}

	pub fn pcm(&self) -> Option<&Pcm> {
		match &self.source {
			Some(WaveData::Pcm(pcm)) => Some(pcm),
			_ => None,
		}
	}

	// Slot 4 (FUN_1003bba0 / FUN_10033aa0) unloads even if the new file fails.
	pub fn install(&mut self, data: Result<WaveData, u32>) -> u32 {
		if self.loaded() {
			self.unload();
		}
		self.source = match data {
			Ok(data) => Some(data),
			Err(error) => return error,
		};
		match self.source.as_ref().unwrap() {
			WaveData::Mp3(decoder) => {
				self.source_rate = decoder.rate;
				self.ext_flags |= MP3 | DIRECT_SOUND;
				self.length_ms = 0;
			}
			WaveData::Pcm(pcm) => {
				self.source_rate = pcm.rate;
				self.length_ms = pcm.length_ms();
				if pcm.data_bytes < 0x20000 {
					self.flags |= STATIC;
				}
				if self.base_flags & (BASE_DIRECT_SOUND | HARDWARE | BASE_THREE_D) != 0 {
					self.ext_flags |= DIRECT_SOUND;
				}
				if self.is_direct_sound() {
					self.flags &= !STATIC;
				}
				self.stream_pos = 0;
			}
		}
		self.flags |= LOADED;
		result::OK
	}

	// FUN_1003bd30 + FUN_10035810.
	pub fn unload(&mut self) {
		self.source = None;
		self.flags &= !LOADED;
		self.ext_flags &= !MP3;
		self.instances.fill(None);
		self.interpolation.frames = None;
	}

	// FUN_10034d40 rewinds, clears fades, and restores volume.
	pub fn rewind(&mut self) {
		self.stream_pos = 0;
		self.interpolation.frames = None;
		if let Some(WaveData::Mp3(decoder)) = &mut self.source {
			decoder.rewind();
		}
		self.ext_flags &= !(FADE_UP | RAMP);
		self.flags &= !(FADING | DONE | 0x80);
		self.cur16 = self.nominal16;
		self.level = f64::from(self.nominal16) / 65536.0;
		self.set_fade_down(self.fade_ms);
		self.instances.fill(None);
	}

	// Slot 16 (FUN_1003c280 / FUN_10036910).
	pub fn set_volume(&mut self, volume: i32) {
		self.volume = volume.clamp(0, 127);
		self.nominal16 = volume16(self.volume);
		if self.flags & FADING == 0 {
			self.cur16 = self.nominal16;
			self.level = f64::from(self.nominal16) / 65536.0;
		}
		if self.is_static() {
			for instance in self.instances.iter_mut().flatten() {
				instance.vol16 = (self.level * 65536.0) as i32;
				instance.pan = self.pan;
			}
		}
	}

	pub fn set_pan(&mut self, pan: i32) {
		self.pan = pan.clamp(-64, 63);
	}

	// Slot 18 (FUN_100399e0).
	pub fn set_loop(&mut self, on: bool) {
		if on {
			self.flags |= LOOP;
		} else {
			self.flags &= !LOOP;
		}
		for instance in self.instances.iter_mut().flatten() {
			instance.looping = on;
		}
	}

	// Slot 39 (FUN_1003c3c0).
	pub fn set_pitch(&mut self, mut cents: i32) {
		if !(-1200..=1200).contains(&cents) {
			cents %= 1200;
		}
		self.pitch_cents = cents;
		let semitone = cents / 100;
		let frac = (cents % 100).abs();
		let i = (semitone + 12) as usize;
		let j = (semitone + if cents >= 0 { 13 } else { 11 }).clamp(0, 24) as usize;
		self.ratio = SEMITONE[i] + (SEMITONE[j] - SEMITONE[i]) * f64::from(frac) * 0.01;
	}

	// Slot 27 (FUN_1003c520 + base FUN_1002d0c0). These bits are sticky.
	pub fn set_flags(&mut self, flags: u32) {
		if flags & 2 != 0 {
			self.loop_field = true;
			self.set_loop(true);
		}
		for (external, base) in [
			(1, BASE_STATIC),
			(4, DEFERRED),
			(0x40, BASE_THREE_D),
			(0x80, ONE_SHOT),
			(0x400, BASE_FULL_DECODE),
		] {
			if flags & external != 0 {
				self.base_flags |= base;
			}
		}
		if flags & 4 == 0 {
			if flags & 0x10 != 0 {
				self.base_flags |= HARDWARE;
			}
			if flags & 0x100 != 0 {
				self.base_flags |= BASE_DIRECT_SOUND;
			}
		}
		if flags & 1 != 0 {
			// FUN_10039a50 treats a loaded sound as reloaded in static mode.
			self.flags |= STATIC;
		}
		for (external, engine) in [
			(0x40, THREE_D),
			(0x100, DIRECT_SOUND),
			(0x200, SUCCESSOR),
			(0x400, FULL_DECODE),
		] {
			if flags & external != 0 {
				self.ext_flags |= engine;
			}
		}
	}

	// Slot 28 (FUN_1003c710 + FUN_1002d150).
	pub fn flags(&self) -> u32 {
		let mut flags = if self.loop_field { 2 } else { 0 };
		for (base, external) in [
			(BASE_STATIC, 1),
			(BASE_THREE_D, 0x40),
			(DEFERRED, 4),
			(HARDWARE, 0x10),
			(ONE_SHOT, 0x80),
			(BASE_DIRECT_SOUND, 0x100),
		] {
			if self.base_flags & base != 0 {
				flags |= external;
			}
		}
		if self.pcm().is_some_and(|pcm| pcm.loop_region.is_some()) {
			flags |= 8;
		}
		flags
	}

	// Slots 1 and 21 (FUN_10036bb0, FUN_10036d20).
	pub fn set_fade_down(&mut self, ms: u32) {
		self.fade_ms = ms;
		self.step = self.level / ticks(ms);
	}

	pub fn set_fade_up(&mut self, ms: u32) {
		self.set_fade_down(ms);
		self.step = -self.step;
	}

	// Slot 10 (FUN_10036220).
	pub fn start_fade(&mut self) -> u32 {
		if !self.playing() {
			return result::FADE_IDLE;
		}
		self.flags |= FADING;
		result::OK
	}

	// Slot 13 (FUN_1003c2f0 / FUN_100363d0): -1 restores the current volume.
	pub fn ramp(&mut self, end: i32, start: i32, ms: u32) {
		let convert = |v: i32| {
			if v == -1 {
				self.cur16
			} else {
				volume16(v.clamp(0, 127))
			}
		};
		let (end, start) = (convert(end), convert(start));
		self.target = f64::from(end) / 65536.0;
		self.level = f64::from(start) / 65536.0;
		self.step = if f64::from(ms) > TICK_MS {
			(self.level - self.target) / ticks(ms)
		} else {
			f64::from(start - end)
		};
		self.ext_flags |= RAMP;
	}

	// FUN_10035b90 starts one more overlapping static voice.
	pub fn start_instance(&mut self, vol16: i32, pan: i32, velocity: i32) {
		let looping =
			self.flags & LOOP != 0 || self.pcm().is_some_and(|pcm| pcm.loop_region.is_some());
		if let Some(slot) = self
			.instances
			.iter_mut()
			.find(|instance| instance.is_none())
		{
			*slot = Some(Instance {
				velocity,
				looping,
				pos: 0.0,
				ratio: self.ratio,
				vol16,
				pan,
				delay_ms: f64::from(self.start_delay),
			});
			self.flags &= !DONE;
		}
	}

	// FUN_10033540 restarts MP3s on every Play.
	pub fn prime_stream(&mut self) {
		if let Some(WaveData::Mp3(decoder)) = &mut self.source {
			decoder.rewind();
			self.interpolation.frames = None;
		}
	}

	// Slot 7 (FUN_1003bee0). A full set of static voices still returns success.
	pub fn play(
		&mut self,
		wave_device: bool,
		reload: Option<Result<WaveData, u32>>,
	) -> (u32, bool) {
		if self.flags & ACTIVE != 0 && !self.is_static() {
			return (result::ALREADY_PLAYING, false);
		}
		if !wave_device {
			return (result::DISABLED, false);
		}
		if self.delete_pending {
			return (result::DELETE_PENDING, false);
		}
		if !self.loaded() {
			self.rewind();
			if self.base_flags & DEFERRED == 0 {
				return (result::NOT_PLAYING, false);
			}
			if self.install(reload.unwrap_or(Err(result::FILE_ERROR))) != result::OK {
				return (result::FILE_ERROR, false);
			}
		}
		if self.is_static() {
			self.start_instance((self.level * 65536.0) as i32, self.pan, 0);
		}
		if self.flags & ACTIVE != 0 {
			return (result::OK, false);
		}
		if self.is_direct_sound() {
			self.flags &= !DONE;
			self.prime_stream();
		}
		(result::OK, true)
	}

	pub fn stop_now(&mut self) {
		self.flags = (self.flags | DONE) & !ACTIVE;
		self.instances.fill(None);
	}

	pub fn restore(&mut self) {
		self.set_volume(self.volume);
		self.rewind();
	}

	pub fn step_level(&mut self, dt_ms: f64) {
		let elapsed_ticks = dt_ms / TICK_MS;
		if self.ext_flags & RAMP != 0 {
			let delta = self.step.abs() * elapsed_ticks;
			self.level = if self.level > self.target {
				self.target.max(self.level - delta)
			} else {
				self.target.min(self.level + delta)
			};
			if self.level == self.target {
				self.ext_flags &= !RAMP;
			}
		} else if self.flags & FADING != 0 {
			if self.ext_flags & FADE_UP != 0 || self.step < 0.0 {
				let top = if self.ext_flags & FADE_UP != 0 {
					self.target
				} else {
					f64::from(self.nominal16) / 65536.0
				};
				self.level = top.min(self.level + self.step.abs() * elapsed_ticks);
				if self.level >= top {
					self.flags &= !FADING;
					self.ext_flags &= !FADE_UP;
				}
			} else {
				self.level = 0.0_f64.max(self.level - self.step * elapsed_ticks);
				if self.level <= 0.0 {
					// FUN_100376e0 ends the wave after a downward fade.
					self.flags = (self.flags | DONE) & !FADING;
					if self.clear_slot {
						self.ext_flags |= SUCCESSOR | CLEAR_SLOT;
					}
				}
			}
		}
		// DirectSound keeps the SetVolume level in +0x1d8 for Ramp(-1,...).
		if !self.is_direct_sound() {
			self.cur16 = (self.level * 65536.0) as i32;
		}
	}

	pub fn mix_instances(&mut self, output: &mut [f32]) {
		let Some(WaveData::Pcm(pcm)) = &self.source else {
			self.instances.fill(None);
			self.flags |= DONE;
			return;
		};
		let fade = if self.flags & FADING != 0 || self.ext_flags & RAMP != 0 {
			if self.nominal16 == 0 {
				0.0
			} else {
				(self.level * 65536.0 / f64::from(self.nominal16)) as f32
			}
		} else {
			1.0
		};
		for slot in &mut self.instances {
			if let Some(instance) = slot
				&& !mix_instance(pcm, instance, fade, output)
			{
				*slot = None;
			}
		}
		if self.instances.iter().all(Option::is_none) {
			self.flags |= DONE;
		}
	}

	pub fn stream_gain(&self) -> [f32; 2] {
		let volume = if self.is_direct_sound() {
			// DirectSound got 1000*ln(x/127) hundredths of a dB.
			let x = (self.level.min(1.0) * 127.0) as i32;
			let gain = if x <= 0 {
				0.0
			} else {
				(f64::from(x) / 127.0).powf(10.0_f64.ln() / 2.0) as f32
			};
			(gain * 65536.0) as i32
		} else {
			(self.level * 65536.0) as i32
		};
		balance(volume, self.pan)
	}

	pub fn stream_frame(&mut self) -> Option<[f32; 2]> {
		for _ in 0..2 {
			let looping = self.flags & LOOP != 0;
			match &mut self.source {
				Some(WaveData::Mp3(decoder)) => {
					if let Some(frame) = decoder.frame() {
						return Some(frame);
					}
					if looping {
						decoder.rewind();
					}
				}
				Some(WaveData::Pcm(pcm)) => {
					let region = if looping {
						pcm.loop_region.clone()
					} else {
						None
					}
					.unwrap_or(0..pcm.frames());
					if self.stream_pos < region.end {
						let samples = &pcm.data[self.stream_pos * pcm.channels..];
						self.stream_pos += 1;
						return Some(
							[samples[0], samples[pcm.channels - 1]]
								.map(|sample| f32::from(sample) / 32768.0),
						);
					}
					self.stream_pos = region.start;
				}
				None => return None,
			}
			if !looping {
				return None;
			}
		}
		None
	}

	// FUN_100376e0 hands the current volume and fade state to the next track.
	pub fn inherit_voice(&mut self, previous: &Self) {
		self.level = previous.level;
		self.target = previous.target;
		self.step = previous.step;
		self.cur16 = previous.cur16;
		self.nominal16 = previous.nominal16;
		self.flags = (self.flags & !DONE) | ACTIVE | (previous.flags & FADING);
		self.ext_flags |= previous.ext_flags & (RAMP | FADE_UP);
		self.clear_slot = previous.clear_slot;
		self.owner = previous.owner;
	}
}

pub(crate) fn volume16(volume: i32) -> i32 {
	if volume == 0 {
		0
	} else {
		volume.wrapping_add(1) << 9
	}
}

fn ticks(ms: u32) -> f64 {
	(f64::from(ms) / TICK_MS).floor().max(1.0)
}

fn mix_instance(pcm: &Pcm, instance: &mut Instance, fade: f32, output: &mut [f32]) -> bool {
	let region = if instance.looping {
		pcm.loop_region.clone()
	} else {
		None
	}
	.unwrap_or(0..pcm.frames());
	if region.is_empty() {
		return false;
	}
	let gains = balance(instance.vol16, instance.pan).map(|gain| gain * fade);
	let increment = instance.ratio * f64::from(pcm.rate) / f64::from(RATE);
	let skip = if instance.delay_ms > 0.0 {
		let skip =
			(output.len() / 2).min((instance.delay_ms * f64::from(RATE) / 1000.0) as usize + 1);
		instance.delay_ms -= skip as f64 * 1000.0 / f64::from(RATE);
		skip
	} else {
		0
	};
	for frame in output.as_chunks_mut::<2>().0.iter_mut().skip(skip) {
		let mut sample_index = instance.pos as usize;
		while sample_index >= region.end {
			if !instance.looping {
				return false;
			}
			instance.pos -= region.len() as f64;
			sample_index = instance.pos as usize;
		}
		let next_index = if sample_index + 1 < region.end {
			sample_index + 1
		} else if instance.looping {
			region.start
		} else {
			sample_index
		};
		let fraction = (instance.pos - sample_index as f64) as f32;
		for ch in 0..2 {
			let side = ch.min(pcm.channels - 1);
			let from = f32::from(pcm.data[sample_index * pcm.channels + side]);
			let to = f32::from(pcm.data[next_index * pcm.channels + side]);
			frame[ch] += (from + (to - from) * fraction) * (1.0 / 32768.0) * gains[ch];
		}
		instance.pos += increment;
	}
	true
}
