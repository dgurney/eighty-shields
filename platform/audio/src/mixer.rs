use std::collections::VecDeque;
use std::mem;

use slotmap::{SecondaryMap, SlotMap, new_key_type};

use crate::assets::WaveData;
use crate::engine::SoundId;
use crate::wave::{ACTIVE, CLEAR_SLOT, DEFERRED, DONE, FADING, LOOP, ONE_SHOT, SUCCESSOR, Wave};
use crate::{RATE, result};

new_key_type! {
	pub(crate) struct WaveId;
}

pub(crate) struct Playlist {
	pub current: Option<WaveId>,
	pub pending: Option<WaveId>,
	pub music_volume: i32,
}

impl Default for Playlist {
	fn default() -> Self {
		Self {
			current: None,
			pending: None,
			music_volume: 127,
		}
	}
}

pub(crate) enum WaveCommand {
	Start(WaveId),
	Stop(WaveId),
	Unload(WaveId),
	Delete(WaveId),
	Fade(SoundId, i32, u32),
	Volume(SoundId, i32),
	FadeOut(SoundId),
	DeletePlaylist(SoundId),
}

#[derive(Default)]
pub(crate) struct Mixer {
	pub waves: SlotMap<WaveId, Wave>,
	pub playlists: SecondaryMap<SoundId, Playlist>,
	pub device: bool,
	active: Vec<WaveId>,
	commands: VecDeque<WaveCommand>,
	pub released: Vec<SoundId>,
}

impl Mixer {
	pub fn post(&mut self, command: WaveCommand) {
		self.commands.push_back(command);
	}

	pub fn is_active(&self, id: WaveId) -> bool {
		self.active.contains(&id)
	}

	pub fn activate(&mut self, id: WaveId) {
		if !self.is_active(id) {
			self.active.push(id);
		}
		self.waves[id].flags |= ACTIVE;
	}

	pub fn play(&mut self, id: WaveId, reload: Option<Result<WaveData, u32>>) -> u32 {
		let (result, start) = self.waves[id].play(self.device, reload);
		if start {
			self.post(WaveCommand::Start(id));
		}
		result
	}

	pub fn queue_track(&mut self, id: SoundId, name: Vec<u8>, data: Result<WaveData, u32>) -> u32 {
		let list = &mut self.playlists[id];
		let mut track = Wave::default();
		track.name = name;
		track.owner = Some(id);
		track.set_flags(if list.current.is_some() { 0x302 } else { 0x102 });
		let status = track.install(data);
		if status != result::OK {
			return status;
		}
		track.prime_stream();
		let track = self.waves.insert(track);
		if let Some(current) = list.current {
			self.waves[current].successor = Some(track);
			self.waves[current].flags &= !LOOP;
		}
		list.pending = Some(track);
		result::OK
	}

	pub fn play_playlist(&mut self, id: SoundId) -> u32 {
		let list = &mut self.playlists[id];
		let current = list.current.or_else(|| list.pending.take());
		let Some(current) = current else {
			return result::NOT_PLAYING;
		};
		list.current = Some(current);
		let wave = &mut self.waves[current];
		if wave.playing() {
			return result::OK;
		}
		wave.set_loop(true);
		wave.set_volume(list.music_volume);
		self.play(current, None)
	}

	pub fn remove_wave(&mut self, id: WaveId) {
		let Some(wave) = self.waves.remove(id) else {
			return;
		};
		self.active.retain(|&active| active != id);
		if let Some(owner) = wave.owner.and_then(|owner| self.playlists.get_mut(owner)) {
			if let Some(current) = owner.current {
				if current == id {
					owner.current = None;
				} else if self.waves[current].successor == Some(id) {
					self.waves[current].successor = None;
				}
			}
			if owner.pending == Some(id) {
				owner.pending = None;
			}
		}
		if let Some(registration) = wave.registration {
			self.released.push(registration);
		}
	}

	pub fn remove_playlist(&mut self, id: SoundId) {
		let Some(list) = self.playlists.remove(id) else {
			return;
		};
		for track in [list.current, list.pending].into_iter().flatten() {
			self.remove_wave(track);
		}
		self.released.push(id);
	}

	fn current(&mut self, id: SoundId) -> Option<&mut Wave> {
		let current = self.playlists.get(id)?.current?;
		self.waves.get_mut(current)
	}

	// Stop notification (0x7ee type 5, FUN_1003be10).
	fn restore(&mut self, id: WaveId) {
		let wave = &mut self.waves[id];
		wave.restore();
		wave.delete_pending = false;
	}

	// Unload notification (0x7ee type 3) destroys non-deferred waves.
	fn unload(&mut self, id: WaveId) {
		let wave = &mut self.waves[id];
		if wave.loaded() {
			wave.unload();
		}
		wave.delete_pending = false;
		if wave.base_flags & DEFERRED == 0 {
			self.remove_wave(id);
		}
	}

	fn stop(&mut self, id: WaveId) {
		self.active.retain(|&active| active != id);
		self.waves[id].stop_now();
	}

	// FUN_1001b010 stops each wave of an instrument and its copies.
	pub fn stop_instrument_wave(&mut self, id: WaveId) {
		if !self.is_active(id) {
			return;
		}
		self.active.retain(|&active| active != id);
		let wave = &mut self.waves[id];
		wave.flags &= !ACTIVE;
		if wave.is_static() {
			wave.restore();
		} else {
			self.restore(id);
		}
	}

	// Wave_Device command queue (FUN_1000cf90). Stale IDs have no effect.
	fn tick(&mut self) {
		while let Some(command) = self.commands.pop_front() {
			match command {
				WaveCommand::Start(id) => {
					if self
						.waves
						.get(id)
						.is_some_and(|wave| wave.flags & ACTIVE == 0 && !wave.delete_pending)
					{
						self.activate(id);
					}
				}
				WaveCommand::Stop(id) => {
					if self.waves.contains_key(id) {
						self.stop(id);
						if self.waves[id].base_flags & DEFERRED != 0 {
							self.unload(id);
						} else {
							self.restore(id);
						}
					}
				}
				WaveCommand::Unload(id) => {
					if self.waves.contains_key(id) {
						self.stop(id);
						self.unload(id);
					}
				}
				WaveCommand::Delete(id) => self.remove_wave(id),
				WaveCommand::Fade(id, target, ms) => {
					if let Some(track) = self.current(id) {
						if target == 0 {
							track.ramp(0, -1, ms);
						} else {
							track.ramp(-1, 0, ms);
						}
					}
				}
				WaveCommand::Volume(id, volume) => {
					if let Some(track) = self.current(id) {
						track.set_volume(volume);
					}
				}
				WaveCommand::FadeOut(id) => {
					if let Some(track) = self.current(id) {
						// FUN_10036500 fades for two seconds before clearing the slot.
						track.set_fade_down(2000);
						track.flags |= FADING;
						track.clear_slot = true;
					}
				}
				WaveCommand::DeletePlaylist(id) => self.remove_playlist(id),
			}
		}
	}

	pub fn mix(&mut self, dt: f64, output: &mut [f32]) {
		self.tick();
		// Handovers can append to the active list. The successor already mixes
		// the rest of this block in the old voice's position in the list.
		for index in 0..self.active.len() {
			let id = self.active[index];
			let wave = &mut self.waves[id];
			if !wave.loaded() || !wave.playing() {
				continue;
			}
			wave.step_level(dt);
			if wave.playing() {
				if wave.is_static() && !wave.is_direct_sound() {
					wave.mix_instances(output);
				} else {
					self.mix_stream(id, output);
				}
			}
		}
		self.cleanup();
	}

	// FUN_100084b0 handles completion after each mix.
	fn cleanup(&mut self) {
		let mut index = 0;
		while let Some(&id) = self.active.get(index) {
			let wave = &mut self.waves[id];
			if wave.playing() {
				index += 1;
				continue;
			}
			self.active.remove(index);
			wave.flags &= !ACTIVE;
			if wave.ext_flags & CLEAR_SLOT != 0
				&& let Some(list) = wave.owner.and_then(|owner| self.playlists.get_mut(owner))
				&& list.current == Some(id)
			{
				list.current = None;
			}
			if wave.base_flags & DEFERRED != 0
				|| (wave.base_flags & ONE_SHOT != 0 && !wave.instrument)
			{
				self.unload(id);
			} else if wave.is_static() {
				wave.restore();
			} else if wave.ext_flags & SUCCESSOR != 0 {
				self.remove_wave(id);
			} else {
				self.restore(id);
			}
		}
	}

	fn stream_frame(&mut self, id: &mut WaveId) -> Option<[f32; 2]> {
		loop {
			let wave = &mut self.waves[*id];
			if let Some(frame) = wave.stream_frame() {
				return Some(frame);
			}
			let next = wave.successor.filter(|_| wave.flags & LOOP == 0)?;
			let [previous, successor] = self.waves.get_disjoint_mut([*id, next])?;
			successor.inherit_voice(previous);
			if let Some(list) = previous
				.owner
				.take()
				.and_then(|owner| self.playlists.get_mut(owner))
			{
				list.current = Some(next);
				if list.pending == Some(next) {
					list.pending = None;
				}
			}
			previous.successor = None;
			previous.flags |= DONE;
			previous.ext_flags |= SUCCESSOR;
			self.activate(next);
			*id = next;
		}
	}

	fn mix_stream(&mut self, initial: WaveId, output: &mut [f32]) {
		let mut id = initial;
		let mut interpolation = mem::take(&mut self.waves[id].interpolation);
		let [mut first, mut second] = if let Some(frames) = interpolation.frames {
			frames
		} else if let Some(first) = self.stream_frame(&mut id)
			&& let Some(second) = self.stream_frame(&mut id)
		{
			interpolation.fraction = 0.0;
			[first, second]
		} else {
			self.waves[id].flags |= DONE;
			return;
		};
		let mut gains = self.waves[id].stream_gain();
		let mut increment = self.stream_increment(id);
		for frame in output.as_chunks_mut::<2>().0 {
			let t = interpolation.fraction as f32;
			for ch in 0..2 {
				frame[ch] += (first[ch] + (second[ch] - first[ch]) * t) * gains[ch];
			}
			interpolation.fraction += increment;
			while interpolation.fraction >= 1.0 {
				interpolation.fraction -= 1.0;
				first = second;
				let before = id;
				let Some(next) = self.stream_frame(&mut id) else {
					self.waves[id].flags |= DONE;
					return;
				};
				second = next;
				if before != id {
					gains = self.waves[id].stream_gain();
					increment = self.stream_increment(id);
				}
			}
		}
		interpolation.frames = Some([first, second]);
		self.waves[id].interpolation = interpolation;
	}

	fn stream_increment(&self, id: WaveId) -> f64 {
		let wave = &self.waves[id];
		wave.ratio * f64::from(wave.source_rate) / f64::from(RATE)
	}
}
