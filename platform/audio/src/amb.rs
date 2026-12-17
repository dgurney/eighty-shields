// AMB sequences (FUN_1001fcc0) trigger sample voices in the same mixer
// that plays the game's WAVs. Animation frames can supply the clock.
use std::collections::{HashMap, VecDeque};
use std::sync::Arc;

use slotmap::{SecondaryMap, SlotMap, new_key_type};

use crate::amb_file::{AmbFile, AmbLoad, InstrumentKey, InstrumentLoad, ProgramDef};
use crate::engine::SoundId;
use crate::mixer::{Mixer, WaveId};
use crate::wave::{ACTIVE, FADING, Wave, volume16};
use crate::{Level, log, result};

new_key_type! {
	struct InstrumentId;
}

struct Instrument {
	// Thousands of sequences can share samples. Counting program slots avoids
	// scanning every remaining sequence on each deletion at shutdown.
	program_count: usize,
	flags: u32,
	round_robin: Option<(u32, u32, u32)>,
	trailer: u32,
	keys: [Option<WaveId>; 128],
	waves: Vec<WaveId>,
}

impl Instrument {
	// FUN_10022720 / FUN_1001b2c0: map each key range to one sample,
	// with extra voices for non-static sounds. Missing samples stay silent.
	fn load(load: InstrumentLoad, mixer: &mut Mixer) -> Self {
		let k = load.key;
		let low = k.pa.min(k.pb);
		let high = k.pa.max(k.pb);
		let mut instrument = Self {
			program_count: 0,
			flags: k.flags,
			round_robin: (k.flags & 1 != 0).then_some((low, high, low)),
			trailer: k.trailer,
			keys: [None; 128],
			waves: Vec::new(),
		};
		for (item, samples) in k.items.iter().zip(load.samples) {
			let mut voices = samples.into_iter().map(|sample| {
				let mut wave = Wave::default();
				wave.instrument = true;
				wave.install(Ok(sample));
				wave.set_fade_down(k.trailer);
				mixer.waves.insert(wave)
			});
			let Some(first) = voices.next() else { continue };
			let copies: Vec<_> = voices.collect();
			instrument.waves.extend(&copies);
			instrument.waves.push(first);
			mixer.waves[first].copies = copies;
			for key in item.low..=item.high.min(127) {
				instrument.keys[key as usize] = Some(first);
			}
		}
		instrument
	}

	fn voice(&mut self, key: u8, mixer: &Mixer) -> Option<WaveId> {
		let key = if let Some((low, high, index)) = &mut self.round_robin {
			*index = index.wrapping_add(1);
			if *index > *high {
				*index = *low;
			}
			*index as u8
		} else {
			key
		};
		let id = self.keys[usize::from(key & 0x7f)]?;
		let wave = &mixer.waves[id];
		if !wave.loaded() {
			return None;
		}
		if wave.playing()
			&& !wave.is_static()
			&& let Some(&copy) = wave
				.copies
				.iter()
				.find(|&&copy| !mixer.waves[copy].playing())
		{
			return Some(copy);
		}
		Some(id)
	}
}

#[derive(Default)]
struct Instruments {
	values: SlotMap<InstrumentId, Instrument>,
	by_content: HashMap<Arc<InstrumentKey>, InstrumentId>,
	by_name: HashMap<Vec<u8>, InstrumentId>,
}

impl Instruments {
	fn install(&mut self, load: InstrumentLoad, mixer: &mut Mixer) -> InstrumentId {
		let key = Arc::clone(&load.key);
		// Resolved WAV paths distinguish colliding kmap names across units.
		let id = *self
			.by_content
			.entry(Arc::clone(&key))
			.or_insert_with(|| self.values.insert(Instrument::load(load, mixer)));
		// GalleyAttack.amb looks up Bow and Arrow without defining them.
		self.by_name.entry(key.name.clone()).or_insert(id);
		id
	}

	fn sweep(&mut self, mixer: &mut Mixer) -> bool {
		let mut retry = false;
		self.values.retain(|_, instrument| {
			if instrument.program_count != 0 {
				true
			} else if instrument.waves.iter().any(|&wave| mixer.is_active(wave)) {
				retry = true;
				true
			} else {
				for &wave in &instrument.waves {
					mixer.remove_wave(wave);
				}
				false
			}
		});
		self.by_content
			.retain(|_, id| self.values.contains_key(*id));
		self.by_name.retain(|_, id| self.values.contains_key(*id));
		retry
	}
}

struct Program {
	definition: ProgramDef,
	instrument: Option<InstrumentId>,
}

// FUN_10029400, DAT_100b4058. All sequences advance the same LCG.
#[derive(Default)]
struct Random(u32);

impl Random {
	fn range(&mut self, min: i32, max: i32) -> i32 {
		self.0 = self.0.wrapping_mul(0x19660d).wrapping_add(0x3c6ef35f);
		let n = max.wrapping_sub(min) as u32 & 0xffff;
		min.wrapping_add((((self.0 >> 16) * n) >> 16) as i32)
	}
}

#[derive(Clone, Copy, Default)]
pub(crate) struct FrameClock {
	pub sync: bool,        // SoundBase +0x58 bit 1
	pub ms_per_frame: u32, // SoundBase +0x5c
}

struct Track {
	data: Arc<[u8]>,
	offset: usize,
	ended: bool,
	running: u8,
	channel: usize,
	last_tick: u32,
	held: [Option<WaveId>; 128],
}

impl Track {
	fn new(data: Arc<[u8]>) -> Self {
		Self {
			data,
			offset: 0,
			ended: false,
			running: 0,
			channel: 16,
			last_tick: 0,
			held: [None; 128],
		}
	}

	// FUN_1001ecb0.
	fn rewind(&mut self) {
		self.offset = 0;
		self.ended = false;
		self.running = 0;
		self.channel = 16;
		self.last_tick = 0;
	}

	// FUN_1001edc0.
	fn skip(&mut self, bytes: usize) {
		let offset = self.offset.saturating_add(bytes);
		if offset <= self.data.len() {
			self.offset = offset;
			self.ended = offset == self.data.len();
		}
	}
}

// FUN_1001eb30 takes up to five bytes and zero-extends a truncated delta.
fn quantity(data: &[u8]) -> (u32, usize) {
	let mut value = 0;
	for i in 0..5 {
		let byte = data.get(i).copied().unwrap_or(0);
		value = (value << 7) | u32::from(byte & 0x7f);
		if byte & 0x80 == 0 {
			return (value, i + 1);
		}
	}
	(value, 5)
}

#[derive(Clone, Copy)]
struct Channel {
	volume: i32,
	program: u8,
	pan: i32,
}

impl Default for Channel {
	fn default() -> Self {
		Self {
			volume: 127,
			program: 0,
			pan: 64,
		}
	}
}

struct Voices<'a> {
	mixer: &'a mut Mixer,
	instruments: &'a mut Instruments,
	random: &'a mut Random,
}

struct Events {
	programs: [Option<Program>; 128],
	channels: [Channel; 17],
	volume: i32,
	bpm: u32,
	ms_per_tick: f64,
	position: f64,
	division: u32,
}

impl Default for Events {
	fn default() -> Self {
		let mut events = Self {
			programs: std::array::from_fn(|_| None),
			channels: [Channel::default(); 17],
			volume: 127,
			bpm: 120,
			ms_per_tick: 0.0,
			position: 0.0,
			division: 120,
		};
		// FUN_1001f8a0 sets the tempo before a file installs its division
		// (FUN_1001d7b0). A file without a tempo event keeps that timing.
		events.set_tempo(120);
		events
	}
}

impl Events {
	// FUN_100222e0.
	fn set_tempo(&mut self, bpm: u32) {
		let old = self.bpm;
		self.bpm = bpm;
		self.ms_per_tick =
			1000.0 / (f64::from(self.division) * f64::from(bpm) * f64::from(0.016666668_f32));
		self.position = f64::from((self.position * (f64::from(old) / f64::from(bpm))) as u32);
	}

	// FUN_100209f0 runs leading zero-delta events ahead of the first note
	// or program change. Event lengths are interpreted by FUN_10020c70.
	fn reset_track(&mut self, track: &mut Track, voices: &mut Voices<'_>) {
		if track.ended {
			return;
		}
		track.held.fill(None);
		while let Some(data) = track
			.data
			.get(track.offset..)
			.filter(|data| !data.is_empty())
		{
			let (delta, length) = quantity(data);
			let status = data.get(1).copied().unwrap_or(0);
			if delta != 0 || matches!(status & 0xf0, 0x90 | 0xc0) {
				return;
			}
			let before = track.offset;
			track.skip(length);
			let Some(length) = self.event(track, voices) else {
				return;
			};
			track.skip(length);
			if track.offset == before {
				return;
			}
		}
	}

	// FUN_10020c70. None is the original 0x29 end-of-track result.
	fn event(&mut self, track: &mut Track, voices: &mut Voices<'_>) -> Option<usize> {
		let data = Arc::clone(&track.data);
		let Some((&first, rest)) = data[track.offset..].split_first() else {
			return Some(0);
		};
		let (status, channel, header, bytes) = if first & 0x80 == 0 {
			(
				track.running & 0xf0,
				track.channel,
				0,
				&data[track.offset..],
			)
		} else if first >= 0xf0 {
			(first, 0, 1, rest)
		} else {
			track.running = first;
			track.channel = usize::from(first & 0xf);
			(first & 0xf0, track.channel, 1, rest)
		};
		let size = if matches!(status, 0xc0 | 0xe0) { 1 } else { 2 };
		if bytes.len() < size {
			return Some(header);
		}
		let first = bytes[0];
		let length = match status {
			0x90 if bytes[1] != 0 => {
				self.note_on(first, bytes[1], self.channels[channel], track, voices);
				2
			}
			0x80 | 0x90 => {
				self.note_off(first, self.channels[channel], track, voices);
				2
			}
			0xb0 => {
				// FUN_100217d0 applies CC7 again to all held notes.
				let value = i32::from(bytes[1]);
				if first == 7 {
					self.channels[channel].volume = value;
					for &id in track.held.iter().flatten() {
						let wave = &mut voices.mixer.waves[id];
						if wave.is_static() {
							for instance in wave.instances.iter_mut().flatten() {
								let volume =
									(((instance.velocity * value) >> 7) * self.volume) >> 7;
								instance.vol16 = volume16(volume);
							}
						} else {
							wave.set_volume(value);
						}
					}
				} else if first == 10 {
					self.channels[channel].pan = value;
				}
				2
			}
			0xc0 => {
				self.channels[channel].program = first;
				1
			}
			0xe0 => 1, // The original consumes just one pitch-bend byte.
			0xff => {
				let (n, used) = quantity(&bytes[1..]);
				match first {
					0x2f => {
						track.ended = true;
						return None;
					}
					0x51 => {
						// FUN_10021ff0 reads the next three actual bytes.
						if let Some(tempo) = bytes.get(1 + used..4 + used) {
							let us = u32::from_be_bytes([0, tempo[0], tempo[1], tempo[2]]);
							if us != 0 {
								self.set_tempo((60_000_000.0 / f64::from(us)) as u32);
							}
						}
					}
					_ => {}
				}
				n as usize + used + 1
			}
			_ => 0,
		};
		Some(header + length)
	}

	// FUN_100219c0 starts a sample voice (midiOut is never open).
	fn note_on(
		&self,
		key: u8,
		velocity: u8,
		channel: Channel,
		track: &mut Track,
		voices: &mut Voices<'_>,
	) {
		let key_index = usize::from(key & 0x7f);
		let Some(program) = &self.programs[usize::from(channel.program & 0x7f)] else {
			return;
		};
		let Some(instrument) = program
			.instrument
			.filter(|_| track.held[key_index].is_none())
		else {
			return;
		};
		let instrument = &mut voices.instruments.values[instrument];
		let Some(id) = instrument.voice(key, voices.mixer) else {
			return;
		};
		let wave = &mut voices.mixer.waves[id];
		let definition = &program.definition;
		if definition.flags & 8 != 0 {
			track.held[key_index] = Some(id);
		}
		let mut cents = if definition.flags & 1 != 0 {
			voices
				.random
				.range(definition.pitch_min, definition.pitch_max)
		} else {
			0
		};
		if definition.flags & 0x10 == 0 {
			let unity = wave.pcm().map_or(60, |pcm| pcm.unity_note);
			cents = cents.wrapping_add((i32::from(key) - unity) * 100);
		}
		wave.set_pitch(cents);
		if wave.is_static() && wave.instances.iter().all(Option::is_some) {
			return;
		}
		if wave.pcm().is_some_and(|pcm| pcm.loop_region.is_some()) {
			wave.set_loop(true);
		}
		wave.flags &= !FADING;
		let use_velocity = instrument.flags & 8 == 0;
		let velocity = i32::from(velocity as i8);
		let base = if use_velocity {
			((velocity as u32).wrapping_mul(channel.volume as u32) / 127)
				.wrapping_mul(self.volume as u32)
				/ 127
		} else {
			channel.volume as u32
		} as i32;
		let volume = if definition.flags & 2 != 0 {
			let offset = voices
				.random
				.range(definition.volume_min, definition.volume_max);
			base.wrapping_add(self.volume.wrapping_mul(offset) / 127)
		} else {
			base
		};
		log(
			Level::Trace,
			format_args!(
				"sound: AMB note {key} prog {} cents {cents} vol {volume}",
				definition.number
			),
		);
		let pan = channel.pan - 63;
		if wave.is_static() {
			// FUN_1003a060 / FUN_1003a4e0 / FUN_10036050.
			wave.start_instance(
				volume16(volume),
				pan.clamp(-64, 63),
				if use_velocity { velocity } else { 0 },
			);
		} else {
			wave.set_pan(pan);
			wave.set_volume(volume);
		}
		if wave.flags & ACTIVE == 0 {
			voices.mixer.activate(id);
		}
	}

	// FUN_10021e90 releases only notes whose current program has bit 3.
	fn note_off(&self, key: u8, channel: Channel, track: &mut Track, voices: &mut Voices<'_>) {
		let Some(program) = &self.programs[usize::from(channel.program & 0x7f)] else {
			return;
		};
		if program.definition.flags & 8 == 0 {
			return;
		}
		let Some(id) = track.held[usize::from(key & 0x7f)].take() else {
			return;
		};
		let wave = &mut voices.mixer.waves[id];
		if wave.is_static() {
			wave.instances.fill(None);
		} else if let Some(instrument) = program.instrument {
			wave.set_fade_down(voices.instruments.values[instrument].trailer);
			wave.flags |= FADING;
		} else {
			wave.start_fade();
		}
	}
}

#[derive(Default)]
enum EndMode {
	#[default]
	Loop,
	Hold,
	Once,
}

#[derive(Default)]
pub(crate) struct Sequence {
	file: Option<Arc<AmbFile>>,
	path: Vec<u8>,
	tracks: Vec<Track>,
	events: Events,
	// The track container's started, active and stop flags (+0xac).
	started: bool,
	pub active: bool,
	stop_requested: bool,
	stopped: bool,
	mode: EndMode,
	frame: u32,
	pub clock: FrameClock,
}

impl Sequence {
	pub fn playing(&self) -> bool {
		self.started && !self.stopped
	}

	pub fn loaded(&self) -> bool {
		self.file.is_some()
	}

	pub fn set_volume(&mut self, volume: i32) {
		self.events.volume = volume;
	}

	pub fn request_fade(&mut self) -> bool {
		if self.stop_requested || !self.playing() {
			return false;
		}
		self.stop_requested = true;
		self.stopped = true;
		true
	}

	pub fn set_frame(&mut self, frame: u32) {
		if self.clock.sync {
			self.frame = frame;
		}
	}

	fn load(&mut self, load: AmbLoad, voices: &mut Voices<'_>) {
		if self.loaded() {
			log(
				Level::Warn,
				format_args!(
					"sound: AMB loaded twice ({})",
					String::from_utf8_lossy(&load.path)
				),
			);
		}
		let mut own = HashMap::new();
		for instrument in load.instruments {
			let name = instrument.key.name.clone();
			let id = voices.instruments.install(instrument, voices.mixer);
			own.entry(name).or_insert(id);
		}
		for definition in &load.file.programs {
			let instrument = own
				.get(&definition.kmap)
				.or_else(|| voices.instruments.by_name.get(&definition.kmap))
				.copied();
			let previous = self.events.programs[definition.number].replace(Program {
				definition: definition.clone(),
				instrument,
			});
			if let Some(id) = previous.and_then(|program| program.instrument) {
				voices.instruments.values[id].program_count -= 1;
			}
			if let Some(id) = instrument {
				voices.instruments.values[id].program_count += 1;
			}
		}
		if let Some(mode) = load.file.end_mode {
			if mode & 1 != 0 {
				self.mode = EndMode::Loop;
			} else if mode & 2 != 0 {
				self.mode = EndMode::Hold;
			} else if mode & 4 != 0 {
				self.mode = EndMode::Once;
			}
		}
		self.events.division = load.file.division;
		self.tracks = load
			.file
			.tracks
			.iter()
			.map(|track| Track::new(Arc::clone(track)))
			.collect();
		self.path = load.path;
		self.file = Some(load.file);
		self.reset(voices);
	}

	// FUN_10020fe0 allows another play until the start command runs, except
	// while a stop request or the started bit is still set.
	fn play(&mut self, voices: &mut Voices<'_>) -> u32 {
		if self.stop_requested || self.started {
			return result::ALREADY_PLAYING;
		}
		self.frame = 0;
		self.stopped = false;
		self.active = true;
		self.reset(voices);
		result::OK
	}

	fn reset(&mut self, voices: &mut Voices<'_>) {
		for track in &mut self.tracks {
			self.events.reset_track(track, voices);
		}
		self.events.position = 0.0;
	}

	// FUN_10022640 rewinds every track and clears the stop flags.
	fn finish(&mut self) {
		for track in &mut self.tracks {
			track.rewind();
		}
		self.frame = 0;
		self.stop_requested = false;
		self.stopped = false;
	}

	// FUN_10021180: on an externally clocked set the triggered voices finish
	// on their own. Its stop loop runs for programs 0..126 (0x100211e1).
	fn stop(&mut self, voices: &mut Voices<'_>) {
		if !self.clock.sync && voices.mixer.device {
			for program in self.events.programs[..127].iter().flatten() {
				if let Some(id) = program.instrument {
					for &wave in &voices.instruments.values[id].waves {
						voices.mixer.stop_instrument_wave(wave);
					}
				}
			}
		}
		self.frame = 0;
		self.active = false;
		self.started = false;
		self.finish();
	}

	// FUN_1001fcc0 compares strictly past each event's scheduled timestamp
	// and takes at most ten events from each track per call.
	fn advance(&mut self, elapsed_ms: f64, voices: &mut Voices<'_>) -> bool {
		let old = self.events.position;
		let position = if self.clock.sync {
			f64::from(self.clock.ms_per_frame) * f64::from(self.frame)
		} else {
			elapsed_ms + old
		};
		if self.events.ms_per_tick == 0.0 {
			return false;
		}
		self.events.position = position;
		let mut any = false;
		if position >= old {
			for track in &mut self.tracks {
				for _ in 0..10 {
					if track.ended || self.stopped {
						break;
					}
					any = true;
					let data = &track.data[track.offset..];
					if data.is_empty() {
						break;
					}
					let (delta, bytes) = quantity(data);
					let at = track.last_tick.wrapping_add(delta) as i32;
					if self.events.position <= f64::from(at) * self.events.ms_per_tick {
						break;
					}
					track.skip(bytes);
					let Some(bytes) = self.events.event(track, voices) else {
						break;
					};
					track.skip(bytes);
					track.last_tick = track.last_tick.wrapping_add(delta);
				}
			}
		}
		if self.stopped {
			self.finish();
			self.reset(voices);
		} else if !any && !self.stop_requested {
			match self.mode {
				EndMode::Loop => {
					self.finish();
					self.reset(voices);
				}
				EndMode::Once => {
					self.reset(voices);
					self.finish();
					return self.loaded();
				}
				EndMode::Hold => {}
			}
		}
		false
	}
}

pub(crate) enum MidiCommand {
	Start(SoundId),
	Stop(SoundId),
	Release(SoundId),
	Delete(SoundId),
}

#[derive(Default)]
pub(crate) struct Sequencer {
	pub device: bool,
	pub sequences: SecondaryMap<SoundId, Sequence>,
	active: Vec<SoundId>,
	commands: VecDeque<MidiCommand>,
	instruments: Instruments,
	random: Random,
	elapsed: f64,
	sweep: bool,
	pub released: Vec<SoundId>,
}

impl Sequencer {
	pub fn load(&mut self, id: SoundId, load: AmbLoad, mixer: &mut Mixer) {
		self.sequences[id].load(
			load,
			&mut Voices {
				mixer,
				instruments: &mut self.instruments,
				random: &mut self.random,
			},
		);
	}

	pub fn play(&mut self, id: SoundId, mixer: &mut Mixer) -> u32 {
		let seq = &mut self.sequences[id];
		let status = seq.play(&mut Voices {
			mixer,
			instruments: &mut self.instruments,
			random: &mut self.random,
		});
		if status == result::OK {
			log(
				Level::Debug,
				format_args!(
					"sound: AMB play {} (sync {}, {} ms/frame)",
					String::from_utf8_lossy(&seq.path),
					seq.clock.sync,
					seq.clock.ms_per_frame
				),
			);
			self.post(MidiCommand::Start(id));
		}
		status
	}

	pub fn post(&mut self, command: MidiCommand) {
		self.commands.push_back(command);
	}

	pub fn remove(&mut self, id: SoundId) {
		self.active.retain(|&active| active != id);
		if let Some(sequence) = self.sequences.remove(id) {
			for program in sequence.events.programs.iter().flatten() {
				if let Some(id) = program.instrument {
					self.instruments.values[id].program_count -= 1;
				}
			}
			self.released.push(id);
			self.sweep = true;
		}
	}

	pub fn collect(&mut self, mixer: &mut Mixer) {
		if self.sweep {
			self.sweep = self.instruments.sweep(mixer);
		}
	}

	pub fn shutdown(&mut self) {
		self.device = false;
		self.active.clear();
		for sequence in self.sequences.values_mut() {
			sequence.started = false;
		}
	}

	// Midi_Device (FUN_1000a150 / FUN_1000a7c0) drains commands first,
	// then advances active sequences using whole milliseconds.
	pub fn tick(&mut self, dt: f64, mixer: &mut Mixer) {
		self.elapsed += dt;
		while let Some(command) = self.commands.pop_front() {
			match command {
				MidiCommand::Start(id) => {
					if let Some(seq) = self.sequences.get_mut(id)
						&& !seq.started
					{
						seq.started = true;
						self.active.push(id);
					}
				}
				MidiCommand::Stop(id) | MidiCommand::Release(id) | MidiCommand::Delete(id) => {
					if let Some(seq) = self.sequences.get_mut(id) {
						self.active.retain(|&active| active != id);
						seq.stop(&mut Voices {
							mixer,
							instruments: &mut self.instruments,
							random: &mut self.random,
						});
						if !matches!(command, MidiCommand::Stop(_)) {
							self.remove(id);
						}
					}
				}
			}
		}
		let ms = self.elapsed.floor();
		self.elapsed -= ms;
		let mut voices = Voices {
			mixer,
			instruments: &mut self.instruments,
			random: &mut self.random,
		};
		for &id in &self.active {
			if self.sequences[id].advance(ms, &mut voices) {
				self.commands.push_back(MidiCommand::Stop(id));
			}
		}
	}
}
