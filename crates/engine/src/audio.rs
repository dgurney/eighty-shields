//! The sound proxies, the sound library's objects and the mixer's devices.
//!
//! The sound classes are a closed set: the base, the proxy, its wave,
//! stream and AMB set (all of the proxy's layout, told apart by their
//! vtables), the sound library's objects and the playlist proxy (each with
//! fields of their own). A sound is a `Sound` of the engine state's arena,
//! the enum of those layouts; the classes' own functions are those of the
//! marker types `SoundWave`, `SoundStream`, `SoundAmb` and
//! `SoundPlaylistProxy`, and a slot's call (`Sound::load`,...) matches the
//! sound's class (`SoundClass`). The mixer's devices are the engine state's
//! three, named by their place.
//!
//! The sound library's objects are the platform's sounds (`civ3_audio`):
//! each holds the fields that the game and the library share, which every
//! call of the platform's sound takes as its `ControlValues` and gives back
//! changed, as the original's sound.dll wrote into its object.

use civ3_audio::{ControlValues, Device};
use civ3_base::diagnostics::vtable_dropped_trap;
use civ3_base::hash::{Hasher, Visit};
use civ3_base::layout::{Layout, OriginalLayout};
use civ3_base::text::cstr;
use civ3_base::x86::ftol;
use civ3_base::{Fields, Handle, Vtable};

use crate::audio_boot::sound_wave_manager_ended;
use crate::state::EngineState;

/// A sound of the engine state's arena, by its class's layout.
#[derive(Clone, Debug)]
pub enum Sound {
	/// The base, the proxy, the wave, the stream and the AMB set.
	Proxy(SoundProxy),
	/// The sound library's objects (the original's `LibrarySound`, a
	/// playlist's layout whatever the platform's sound): map music, and a
	/// proxy's inner wave or AMB set.
	Playlist(SoundPlaylist),
	PlaylistProxy(SoundPlaylistProxy),
}
pub type SoundRef = Handle<Sound>;

impl Sound {
	/// Its SoundBase and proxy part, which every class has first.
	pub fn proxy(&self) -> &SoundProxy {
		match self {
			Sound::Proxy(proxy) => proxy,
			Sound::Playlist(playlist) => &playlist.proxy,
			Sound::PlaylistProxy(playlist) => &playlist.wave,
		}
	}

	pub fn proxy_mut(&mut self) -> &mut SoundProxy {
		match self {
			Sound::Proxy(proxy) => proxy,
			Sound::Playlist(playlist) => &mut playlist.proxy,
			Sound::PlaylistProxy(playlist) => &mut playlist.wave,
		}
	}
}

/// The sound base and the proxy, which add no field to it: its class is
/// its vtable's.
#[derive(Fields, Clone, Debug, Default)]
pub struct SoundProxy {
	pub vtable: Vtable,
	pub volume: i32,
	pub pan: i32,
	pub properties: [u32; 9],
	pub r#loop: u32,
	pub delay: u32,
	pub fade_time: u32,
	pub channel: u32,
	#[hash(skip)]
	pub inner: Option<SoundRef>,
	pub flags: u32,
	#[hash(skip)]
	pub previous: Option<SoundRef>,
	#[hash(skip)]
	pub next: Option<SoundRef>,
	/// Its name, from the heap, which its destructor frees.
	#[hash(skip)]
	pub filename: Option<Vec<u8>>,
	pub r#type: u32,
	pub wave_flags: u32,
	pub pitch: i32,
	pub frequency: u32,
	pub length: u32,
	pub played_at: u32,
}
/// The sound base, whose fields the proxy has.
pub type SoundBase = SoundProxy;

impl SoundProxy {
	/// The sound library's objects' constructor: of the library's class
	/// `vtable`, its fields 0.
	pub fn library(vtable: Vtable) -> Self {
		Self {
			vtable,
			..Self::default()
		}
	}

	/// The low byte of its wave flags, which the original reaches by
	/// reference.
	pub fn wave_flags_byte(&self) -> u8 {
		self.wave_flags as u8
	}

	pub fn set_wave_flags_byte(&mut self, byte: u8) {
		self.wave_flags = (self.wave_flags & !0xff) | u32::from(byte);
	}
}

/// The proxy's wave.
pub struct SoundWave;
/// The proxy's stream.
pub struct SoundStream;
/// The stream's AMB set.
pub struct SoundAmb;

#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct SoundMember {
	#[hash(skip)]
	pub previous: Option<SoundMemberRef>,
	#[hash(skip)]
	pub next: Option<SoundMemberRef>,
	#[hash(skip)]
	pub sound: Option<SoundRef>,
}
pub type SoundMemberRef = Handle<SoundMember>;

/// A mixer channel: its state, then its list of members, an object of its
/// own at 0x08 (sound_member_vtable, whose one slot nothing reaches).
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct SoundChannel {
	pub enabled: u8,
	pub paused: u8,
	#[hash(skip)]
	pub reserved: u16,
	pub volume: u32,
	pub vtable: Vtable,
	#[hash(skip)]
	pub first: Option<SoundMemberRef>,
	#[hash(skip)]
	pub last: Option<SoundMemberRef>,
	#[hash(skip)]
	pub cursor: Option<SoundMemberRef>,
	pub count: i32,
}

/// A mixer device's platform device (`civ3_audio::Device`), which
/// hashes as the enum's value.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct AudioDevice(pub Device);

impl Default for AudioDevice {
	fn default() -> Self {
		AudioDevice(Device::None)
	}
}

impl Visit for AudioDevice {
	fn visit(&self, h: &mut Hasher<'_>) {
		h.signed_leaf(i64::from(self.0 as i32), 4);
	}
}

impl OriginalLayout for AudioDevice {
	const LAYOUT: Layout = <i32 as OriginalLayout>::LAYOUT;
}

/// The mixer's devices: the sound device, and its wave, MIDI and input
/// managers, which add no field to it.
#[derive(Fields, Clone, Debug, Default)]
#[save(none)]
pub struct SoundDevice {
	pub vtable: Vtable,
	pub device_id: u32,
	pub volume: u32,
	pub reserved_c: u32,
	pub reserved_10: u32,
	/// The platform's audio device.
	pub device: AudioDevice,
	pub reserved_18: u32,
	pub reserved_1c: u32,
	pub reserved_20: u32,
	pub channels: [SoundChannel; 16],
}

/// The wave manager's own functions.
pub struct SoundWaveManager;
/// The MIDI manager's.
pub struct SoundMidiManager;
/// The input manager's.
pub struct SoundInputManager;

/// The engine state's devices.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SoundDevicePlace {
	/// `EngineState::sound_wave_manager`
	Wave,
	/// `EngineState::sound_midi_manager`
	Midi,
	/// `EngineState::sound_input_manager`
	Input,
}

/// The platform's sound of a sound library's object.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct LibraryHandle(pub civ3_audio::Sound);
civ3_base::pointer_layout!(LibraryHandle);

/// The sound library's playlist, map music: a proxy's slots and its own
/// after them (queue_track, is_busy and set_music_volume), which the
/// library's object implements. Every object of the library's has this
/// layout (the original's `LibrarySound`): a playlist, or, called through
/// its platform sound only, a wave or AMB set behind a proxy; `library` is
/// its platform sound.
#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct SoundPlaylist {
	#[hash(skip)]
	pub proxy: SoundProxy,
	#[hash(skip)]
	pub tracks: [Option<Vec<u8>>; 40],
	#[hash(skip)]
	pub library: Option<LibraryHandle>,
}

impl Default for SoundPlaylist {
	fn default() -> Self {
		Self {
			proxy: SoundProxy::default(),
			tracks: std::array::from_fn(|_| None),
			library: None,
		}
	}
}

#[derive(Fields, Clone, Debug)]
#[save(none)]
pub struct SoundPlaylistProxy {
	/// The wave base.
	#[hash(skip)]
	pub wave: SoundProxy,
	#[hash(skip)]
	pub tracks: [Option<Vec<u8>>; 40],
	pub count: u32,
}

impl Default for SoundPlaylistProxy {
	fn default() -> Self {
		Self {
			wave: SoundProxy::default(),
			tracks: std::array::from_fn(|_| None),
			count: 0,
		}
	}
}

// ------------------------------------------- the classes and their methods

/// The classes of the game's sounds and the library's objects, by which a
/// slot's call dispatches: the sound's layout, and for the proxy's its
/// vtable.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SoundClass {
	Base,
	Proxy,
	Wave,
	Stream,
	Amb,
	PlaylistProxy,
	/// The sound library's object (`LibrarySound`): a playlist where its
	/// platform sound is one, else a wave or AMB set behind a proxy.
	Library,
}

/// sound_base_vtable, 0x00670fd0
pub const sound_base_class: Vtable = civ3_base::vtable!(sound_base_vtable);
/// sound_proxy_vtable, 0x00670c20
pub const sound_proxy_class: Vtable = civ3_base::vtable!(sound_proxy_vtable);
/// sound_wave_vtable, 0x00670ca8
pub const sound_wave_class: Vtable = civ3_base::vtable!(sound_wave_vtable);
/// sound_stream_vtable, 0x00670e98
pub const sound_stream_class: Vtable = civ3_base::vtable!(sound_stream_vtable);
/// sound_amb_vtable, 0x00670fe0
pub const sound_amb_class: Vtable = civ3_base::vtable!(sound_amb_vtable);
/// sound_playlist_proxy_vtable, 0x00670da0
pub const sound_playlist_proxy_class: Vtable = civ3_base::vtable!(sound_playlist_proxy_vtable);
/// sound_member_vtable, 0x00670aac
pub const sound_member_class: Vtable = civ3_base::vtable!(sound_member_vtable);
/// sound_device_vtable, 0x006709a8
pub const sound_device_class: Vtable = civ3_base::vtable!(sound_device_vtable);
/// sound_wave_manager_vtable, 0x00670a00
pub const sound_wave_manager_class: Vtable = civ3_base::vtable!(sound_wave_manager_vtable);
/// sound_midi_manager_vtable, 0x00670ab0
pub const sound_midi_manager_class: Vtable = civ3_base::vtable!(sound_midi_manager_vtable);
/// sound_input_manager_vtable, 0x00670b18
pub const sound_input_manager_class: Vtable = civ3_base::vtable!(sound_input_manager_vtable);

impl Sound {
	/// The sound's class, which its calls dispatch on.
	pub fn class(&self) -> SoundClass {
		match self {
			Sound::Playlist(_) => SoundClass::Library,
			Sound::PlaylistProxy(_) => SoundClass::PlaylistProxy,
			Sound::Proxy(proxy) => match proxy.vtable {
				v if v == sound_proxy_class => SoundClass::Proxy,
				v if v == sound_wave_class => SoundClass::Wave,
				v if v == sound_stream_class => SoundClass::Stream,
				v if v == sound_amb_class => SoundClass::Amb,
				_ => SoundClass::Base,
			},
		}
	}
}

fn class(es: &EngineState, sound: SoundRef) -> SoundClass {
	es.sounds[sound].class()
}

fn proxy(es: &EngineState, sound: SoundRef) -> &SoundProxy {
	es.sounds[sound].proxy()
}

fn proxy_mut(es: &mut EngineState, sound: SoundRef) -> &mut SoundProxy {
	es.sounds[sound].proxy_mut()
}

/// A copy of a name, from the heap.
fn duplicate(text: &[u8]) -> Vec<u8> {
	cstr::view(text).to_vec()
}

fn device_mut(es: &mut EngineState, place: SoundDevicePlace) -> &mut SoundDevice {
	match place {
		SoundDevicePlace::Wave => &mut es.sound_wave_manager,
		SoundDevicePlace::Midi => &mut es.sound_midi_manager,
		SoundDevicePlace::Input => &mut es.sound_input_manager,
	}
}

// The library's object's fields that the platform's sound shares.
fn controls(object: &SoundProxy) -> ControlValues {
	ControlValues {
		volume: object.volume,
		pan: object.pan,
		pitch: object.pitch,
		loop_count: object.r#loop,
		delay: object.delay,
		fade_time: object.fade_time,
		channel: object.channel,
		flags: object.flags,
		sound_type: object.r#type,
		wave_flags: object.wave_flags,
	}
}

fn set_controls(object: &mut SoundProxy, values: &ControlValues) {
	object.volume = values.volume;
	object.pan = values.pan;
	object.pitch = values.pitch;
	object.r#loop = values.loop_count;
	object.delay = values.delay;
	object.fade_time = values.fade_time;
	object.channel = values.channel;
	object.flags = values.flags;
	object.r#type = values.sound_type;
	object.wave_flags = values.wave_flags;
}

/// The sound library's object `object` (a proxy's inner sound, or map
/// music) called through its platform sound, with its fields, which the
/// call gives back changed.
fn library_call(
	es: &mut EngineState,
	object: SoundRef,
	call: impl FnOnce(civ3_audio::Sound, &mut ControlValues) -> u32,
) -> u32 {
	let Sound::Playlist(library) = &mut es.sounds[object] else {
		panic!("{object:?} is not an object of the sound library's");
	};
	let handle = library
		.library
		.expect("a library object has its platform sound")
		.0;
	let mut values = controls(&library.proxy);
	let result = call(handle, &mut values);
	set_controls(&mut library.proxy, &values);
	result
}

/// A proxy's call forwarded to its inner sound: the platform sound's answer,
/// or `absent` where it has none.
fn forward(
	es: &mut EngineState,
	sound: SoundRef,
	absent: u32,
	call: impl FnOnce(civ3_audio::Sound, &mut ControlValues) -> u32,
) -> u32 {
	match proxy(es, sound).inner {
		Some(inner) => library_call(es, inner, call),
		None => absent,
	}
}

/// The proxy's inner sound forgotten: its pointer cleared, the library's
/// object taken out of the sounds. The proxy's pointer is the game's only
/// one to it (`create_sound` writes it there, and the game reads it only
/// through the proxy), so no later play or query can reach the object.
/// The platform keeps its own sound where it was not destroyed (a deferred
/// play's, or a stream's unloaded while it plays), but its calls take the
/// object's fields by value and keep none of them, so no call reads the
/// object after this.
fn clear_inner(es: &mut EngineState, sound: SoundRef) {
	if let Some(inner) = proxy_mut(es, sound).inner.take() {
		es.sounds.remove(inner);
	}
}

fn unlink(es: &mut EngineState, sound: SoundRef, clear_owned: bool) {
	let (flags, before, after) = {
		let p = proxy(es, sound);
		(p.flags, p.previous, p.next)
	};
	if flags & 2 == 0 {
		return;
	}
	match before {
		Some(before) => proxy_mut(es, before).next = after,
		None => es.sound_first = after,
	}
	match after {
		Some(after) => proxy_mut(es, after).previous = before,
		None => es.sound_last = before,
	}
	let p = proxy_mut(es, sound);
	p.previous = None;
	p.next = None;
	p.flags &= if clear_owned { !0x202 } else { !2 };
}

fn scaled_volume(es: &EngineState, volume: u32, channel: u32) -> u32 {
	let fraction = f64::from(volume as i32) * (1.0 / 127.0);
	let channel_volume = es.sound_wave_manager.channels[channel as i32 as usize].volume;
	ftol(fraction * f64::from(channel_volume)) as u32
}

fn apply_volume(es: &mut EngineState, sound: SoundRef) {
	let (channel, volume) = {
		let p = proxy(es, sound);
		(p.channel, p.volume as u32)
	};
	if Sound::sound_type(es, sound) == 8 {
		let volume = if channel < 16 {
			scaled_volume(es, volume, channel)
		} else {
			volume
		};
		Sound::set_music_volume(es, sound, volume);
	} else {
		Sound::set_volume(es, sound, volume);
	}
}

/// Each sound of the channel's members visited, from the first, with the
/// channel's cursor on its member; up to a member without a sound, or a
/// cursor that the visit took away.
fn members(
	es: &mut EngineState,
	place: SoundDevicePlace,
	index: u32,
	mut visit: impl FnMut(&mut EngineState, SoundRef),
) {
	let channel = &mut device_mut(es, place).channels[index as usize];
	channel.cursor = channel.first;
	while let Some(at) = device_mut(es, place).channels[index as usize].cursor {
		let Some(sound) = es.sound_members[at].sound else {
			break;
		};
		visit(es, sound);
		let Some(current) = device_mut(es, place).channels[index as usize].cursor else {
			break;
		};
		let next = es.sound_members[current].next;
		device_mut(es, place).channels[index as usize].cursor = next;
	}
}

/// The calls through a sound's vtable, by its class: each the function its
/// class's slot holds. The library's object answers those that the game
/// makes on map music where it is a playlist, and traps on any other.
impl Sound {
	fn unreached_library(es: &EngineState, sound: SoundRef, slot: u32) -> ! {
		let playlist = matches!(&es.sounds[sound], Sound::Playlist(object)
			if object.library.is_some_and(|h| h.0.kind() == civ3_audio::Kind::Playlist));
		vtable_dropped_trap(
			if playlist {
				"sound library playlist"
			} else {
				"sound library wave or AMB set"
			},
			slot,
			"sound library playlist",
		)
	}

	/// The library's slot `slot`, which a playlist forwards.
	fn library_slot(
		es: &mut EngineState,
		sound: SoundRef,
		slot: u32,
		call: impl FnOnce(civ3_audio::Sound, &mut ControlValues) -> u32,
	) -> u32 {
		let playlist = matches!(&es.sounds[sound], Sound::Playlist(object)
			if object.library.is_some_and(|h| h.0.kind() == civ3_audio::Kind::Playlist));
		if !playlist {
			Sound::unreached_library(es, sound, slot);
		}
		library_call(es, sound, call)
	}

	/// Slot 0: the scalar deleting destructor.
	pub fn delete_sound(es: &mut EngineState, sound: SoundRef, flags: u32) {
		match class(es, sound) {
			SoundClass::PlaylistProxy => SoundPlaylistProxy::delete_sound(es, sound, flags),
			SoundClass::Library => Sound::unreached_library(es, sound, 0x0),
			_ => SoundProxy::delete_sound(es, sound, flags),
		}
	}

	/// The virtual destructor's chain, from the sound's own class.
	pub fn destruct(es: &mut EngineState, sound: SoundRef) {
		match class(es, sound) {
			SoundClass::Base | SoundClass::Library => {}
			SoundClass::Proxy => SoundProxy::destruct(es, sound),
			SoundClass::Wave => SoundWave::destruct(es, sound),
			SoundClass::Stream | SoundClass::Amb => SoundStream::destruct(es, sound),
			SoundClass::PlaylistProxy => SoundPlaylistProxy::destruct(es, sound),
		}
	}

	/// Slot 0x04.
	pub fn set_fade_duration(es: &mut EngineState, sound: SoundRef, duration: u32) -> u32 {
		match class(es, sound) {
			SoundClass::Base => SoundProxy::set_fade_duration_base(es, sound, duration),
			SoundClass::Library => Sound::unreached_library(es, sound, 0x4),
			_ => SoundProxy::set_fade_duration(es, sound, duration),
		}
	}

	/// Slot 0x10.
	pub fn load(es: &mut EngineState, sound: SoundRef, filename: &[u8]) -> u32 {
		match class(es, sound) {
			SoundClass::Library => {
				Sound::library_slot(es, sound, 0x10, |s, v| s.load(v, cstr::view(filename)))
			}
			SoundClass::Wave | SoundClass::PlaylistProxy => SoundWave::load(es, sound, filename),
			SoundClass::Stream => SoundStream::load(es, sound, filename),
			SoundClass::Amb => SoundAmb::load(es, sound, filename),
			SoundClass::Base => unreachable!("a sound base has no load"),
			SoundClass::Proxy => SoundProxy::load(es, sound, filename),
		}
	}

	/// Slot 0x14.
	pub fn unload(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x14),
			SoundClass::Wave | SoundClass::PlaylistProxy => SoundWave::unload(es, sound),
			SoundClass::Stream => SoundStream::unload(es, sound),
			SoundClass::Amb => SoundAmb::unload(es, sound),
			SoundClass::Base => unreachable!("a sound base has no unload"),
			SoundClass::Proxy => SoundProxy::unload(es, sound),
		}
	}

	/// Slot 0x1c.
	pub fn play(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::library_slot(es, sound, 0x1c, |s, v| s.play(v)),
			SoundClass::Wave | SoundClass::PlaylistProxy => SoundWave::play(es, sound),
			SoundClass::Stream | SoundClass::Amb => SoundStream::play(es, sound),
			SoundClass::Base => unreachable!("a sound base has no play"),
			SoundClass::Proxy => SoundProxy::play(es, sound),
		}
	}

	/// Slot 0x20.
	pub fn stop(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::library_slot(es, sound, 0x20, |s, v| s.stop(v)),
			SoundClass::Base => unreachable!("a sound base has no stop"),
			_ => SoundProxy::stop(es, sound),
		}
	}

	/// Slot 0x28.
	pub fn start_fade(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::library_slot(es, sound, 0x28, |s, v| s.start_fade(v)),
			SoundClass::Base => unreachable!("a sound base has no start_fade"),
			_ => SoundProxy::start_fade(es, sound),
		}
	}

	/// Slot 0x34.
	pub fn fade(
		es: &mut EngineState,
		sound: SoundRef,
		target_volume: u32,
		start_volume: u32,
		duration: u32,
	) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::library_slot(es, sound, 0x34, |s, v| {
				s.fade(v, target_volume, start_volume, duration)
			}),
			SoundClass::Base => unreachable!("a sound base has no fade"),
			_ => SoundProxy::fade(es, sound, target_volume, start_volume, duration),
		}
	}

	/// Slot 0x40.
	pub fn set_volume(es: &mut EngineState, sound: SoundRef, volume: u32) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x40),
			SoundClass::Wave | SoundClass::PlaylistProxy => {
				SoundWave::set_volume(es, sound, volume)
			}
			SoundClass::Stream | SoundClass::Amb => SoundStream::set_volume(es, sound, volume),
			SoundClass::Base => unreachable!("a sound base has no set_volume"),
			SoundClass::Proxy => SoundProxy::set_volume(es, sound, volume),
		}
	}

	/// Slot 0x48.
	pub fn set_loop(es: &mut EngineState, sound: SoundRef, r#loop: u32) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x48),
			SoundClass::Base => unreachable!("a sound base has no set_loop"),
			_ => SoundProxy::set_loop(es, sound, r#loop),
		}
	}

	/// Slot 0x54.
	pub fn set_fade_up_duration(es: &mut EngineState, sound: SoundRef, duration: u32) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x54),
			SoundClass::Base => {
				unreachable!("a sound base has no set_fade_up_duration")
			}
			_ => SoundProxy::set_fade_up_duration(es, sound, duration),
		}
	}

	/// Slot 0x58.
	pub fn is_looping(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x58),
			SoundClass::Base => unreachable!("a sound base has no is_looping"),
			_ => SoundProxy::is_looping(es, sound),
		}
	}

	/// Slot 0x5c.
	pub fn is_playing(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::library_slot(es, sound, 0x5c, |s, v| s.is_playing(v)),
			SoundClass::Wave | SoundClass::PlaylistProxy => SoundWave::is_playing(es, sound),
			SoundClass::Base => unreachable!("a sound base has no is_playing"),
			_ => SoundProxy::is_playing(es, sound),
		}
	}

	/// Slot 0x70.
	pub fn playback_flags(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x70),
			SoundClass::Wave | SoundClass::PlaylistProxy => SoundWave::playback_flags(es, sound),
			SoundClass::Stream | SoundClass::Amb => SoundStream::playback_flags(es, sound),
			SoundClass::Base => unreachable!("a sound base has no playback_flags"),
			SoundClass::Proxy => SoundProxy::playback_flags(es, sound),
		}
	}

	/// Slot 0x78: its type.
	pub fn sound_type(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::library_slot(es, sound, 0x78, |s, v| s.sound_type(v)),
			SoundClass::Base => unreachable!("a sound base has no sound_type"),
			_ => SoundProxy::sound_type(es, sound),
		}
	}

	/// Slot 0x7c.
	pub fn link_loaded_sound(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x7c),
			SoundClass::Base => unreachable!("a sound base has no link_loaded_sound"),
			_ => SoundProxy::link_loaded_sound(es, sound),
		}
	}

	/// Slot 0x80.
	pub fn unlink_loaded_sound(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x80),
			SoundClass::Base => {
				unreachable!("a sound base has no unlink_loaded_sound")
			}
			_ => SoundProxy::unlink_loaded_sound(es, sound),
		}
	}

	/// The wave's open of a file.
	pub fn open_wave_file(
		es: &mut EngineState,
		sound: SoundRef,
		filename: Option<&[u8]>,
		flags: u32,
	) -> u32 {
		match class(es, sound) {
			SoundClass::Library => Sound::unreached_library(es, sound, 0x84),
			SoundClass::Wave | SoundClass::PlaylistProxy => {
				SoundWave::open_wave_file(es, sound, filename, flags)
			}
			_ => unreachable!("{:?} has no open_wave_file", class(es, sound)),
		}
	}

	/// The playlist's slot 0x84: track `index` queued, whose name the
	/// playlist's tracks give.
	pub fn queue_track(es: &mut EngineState, sound: SoundRef, index: u32) -> u32 {
		let tracks = match &es.sounds[sound] {
			Sound::Playlist(object) => object.tracks.clone(),
			_ => unreachable!("{:?} has no queue_track", class(es, sound)),
		};
		Sound::library_slot(es, sound, 0x84, |s, v| {
			s.queue_track(v, index, |index| {
				tracks.get(index as usize).cloned().flatten()
			})
		})
	}

	/// The playlist's slot 0x88: whether it is busy, the low byte of the
	/// slot's dword.
	pub fn is_busy(es: &mut EngineState, sound: SoundRef) -> u8 {
		Sound::library_slot(es, sound, 0x88, |s, v| s.is_busy(v)) as u8
	}

	/// The playlist's slot 0x8c: the music's volume.
	pub fn set_music_volume(es: &mut EngineState, sound: SoundRef, volume: u32) -> u32 {
		Sound::library_slot(es, sound, 0x8c, |s, v| s.set_music_volume(v, volume))
	}

	/// The wave's open of a file prepared.
	pub fn prepare_open(
		es: &mut EngineState,
		sound: SoundRef,
		filename: Option<&[u8]>,
		flags: u32,
	) -> u32 {
		match class(es, sound) {
			SoundClass::Wave | SoundClass::PlaylistProxy => {
				SoundWave::prepare_open(es, sound, filename, flags)
			}
			_ => unreachable!("{:?} has no prepare_open", class(es, sound)),
		}
	}

	/// The wave's open finished.
	pub fn finish_open(es: &mut EngineState, sound: SoundRef) -> u32 {
		match class(es, sound) {
			SoundClass::Wave | SoundClass::PlaylistProxy => SoundWave::finish_open(es, sound),
			_ => unreachable!("{:?} has no finish_open", class(es, sound)),
		}
	}

	/// The stream's slot 0xc4: an AMB file opened.
	pub fn open_amb_file(
		es: &mut EngineState,
		sound: SoundRef,
		filename: &[u8],
		flags: u32,
	) -> u32 {
		match class(es, sound) {
			SoundClass::Stream => SoundStream::open_amb_file(es, sound, filename, flags),
			SoundClass::Amb => SoundAmb::open_amb_file(es, sound, filename, flags),
			_ => unreachable!("{:?} has no open_amb_file", class(es, sound)),
		}
	}

	/// The stream's: the frame an AMB set's animation shows.
	pub fn set_external_position(es: &mut EngineState, sound: SoundRef, position: u32) -> u32 {
		match class(es, sound) {
			SoundClass::Stream | SoundClass::Amb => {
				SoundStream::set_external_position(es, sound, position)
			}
			_ => unreachable!("{:?} has no set_external_position", class(es, sound)),
		}
	}
}

impl SoundDevice {
	/// The device: no id, full volume, no device; its channels' member
	/// lists (sound_member_vtable).
	pub fn new() -> Self {
		let mut device = SoundDevice {
			vtable: sound_device_class,
			..SoundDevice::default()
		};
		for channel in &mut device.channels {
			channel.vtable = sound_member_class;
		}
		device.device_id = 0;
		device.volume = 127;
		device.reserved_c = 0;
		device.reserved_10 = 0;
		device.device = AudioDevice(Device::None);
		device.reserved_18 = 0;
		device.reserved_1c = 0;
		device
	}

	/// The destructor: its device shut down where it has one.
	pub fn destruct(es: &mut EngineState, device: SoundDevicePlace) {
		let kind = device_mut(es, device).device.0;
		if kind != Device::None {
			civ3_audio::shutdown_device(kind);
		}
	}

	pub fn mixer_set_volume(
		es: &mut EngineState,
		device: SoundDevicePlace,
		index: u32,
		volume: u32,
	) -> u32 {
		if index >= 16 || volume > 127 {
			return 10;
		}
		device_mut(es, device).channels[index as usize].volume = volume;
		members(es, device, index, apply_volume);
		0
	}

	pub fn mixer_enable(es: &mut EngineState, device: SoundDevicePlace, index: u32) -> u32 {
		if index >= 16 {
			return 10;
		}
		if device_mut(es, device).channels[index as usize].enabled == 0 {
			// Map music, the library's playlist, has no name, which its load
			// ignores; the game's sounds have theirs from their own load.
			members(es, device, index, |es, sound| {
				let filename = proxy(es, sound).filename.clone();
				Sound::load(es, sound, filename.as_deref().unwrap_or_default());
			});
			device_mut(es, device).channels[index as usize].enabled = 1;
		}
		0
	}

	pub fn mixer_pause(es: &mut EngineState, device: SoundDevicePlace, index: u32) -> u32 {
		if index >= 16 {
			return 10;
		}
		members(es, device, index, |es, sound| {
			Sound::stop(es, sound);
		});
		device_mut(es, device).channels[index as usize].paused = 1;
		0
	}

	pub fn mixer_unpause(es: &mut EngineState, device: SoundDevicePlace, index: u32) -> u32 {
		if index >= 16 {
			return 10;
		}
		device_mut(es, device).channels[index as usize].paused = 0;
		0
	}

	pub fn mixer_disable(es: &mut EngineState, device: SoundDevicePlace, index: u32) -> u32 {
		if index >= 16 {
			return 10;
		}
		if device_mut(es, device).channels[index as usize].enabled != 0 {
			members(es, device, index, |es, sound| {
				if Sound::sound_type(es, sound) == 8 {
					Sound::stop(es, sound);
				} else {
					Sound::unload(es, sound);
				}
			});
			device_mut(es, device).channels[index as usize].enabled = 0;
		}
		0
	}

	pub fn mixer_disabled(es: &mut EngineState, device: SoundDevicePlace, index: u32) -> u32 {
		u32::from(index >= 16 || device_mut(es, device).channels[index as usize].enabled == 0)
	}

	pub fn mixer_paused(es: &mut EngineState, device: SoundDevicePlace, index: u32) -> u32 {
		u32::from(index >= 16 || device_mut(es, device).channels[index as usize].paused != 0)
	}

	pub fn midi_device_create(es: &mut EngineState, device: SoundDevicePlace, flags: u32) -> u32 {
		device_create(es, device, Device::Midi)
	}

	pub fn midi_device_delete(es: &mut EngineState, device: SoundDevicePlace) -> u32 {
		device_delete(es, device)
	}

	/// The software mixer has no DirectSound interface: none, 0.
	pub fn wave_device_direct_sound(es: &mut EngineState, device: SoundDevicePlace) -> u32 {
		0
	}

	/// `sound` added to channel `index`'s members, its channel and volume
	/// set.
	pub fn mixer_add(
		es: &mut EngineState,
		device: SoundDevicePlace,
		index: u32,
		sound: Option<SoundRef>,
	) -> u32 {
		let Some(sound) = sound.filter(|_| index < 16) else {
			return 10;
		};
		let last = device_mut(es, device).channels[index as usize].last;
		let at = es.sound_members.insert(SoundMember {
			previous: last,
			next: None,
			sound: Some(sound),
		});
		let channel = &mut device_mut(es, device).channels[index as usize];
		match last {
			Some(last) => es.sound_members[last].next = Some(at),
			None => channel.first = Some(at),
		}
		let channel = &mut device_mut(es, device).channels[index as usize];
		channel.last = Some(at);
		channel.count += 1;
		proxy_mut(es, sound).channel = index;
		apply_volume(es, sound);
		0
	}

	/// `sound` taken off its channel's members, and of no channel.
	pub fn mixer_remove(
		es: &mut EngineState,
		device: SoundDevicePlace,
		sound: Option<SoundRef>,
	) -> u32 {
		let Some(sound) = sound else {
			return 10;
		};
		let index = proxy(es, sound).channel;
		if index >= 16 {
			return 10;
		}
		take_member(es, device, index, sound);
		proxy_mut(es, sound).channel = 16;
		0
	}
}

/// The member of `sound` taken off channel `index`'s members, the cursor on
/// to the member after it.
fn take_member(es: &mut EngineState, device: SoundDevicePlace, index: u32, sound: SoundRef) {
	let mut at = device_mut(es, device).channels[index as usize].first;
	while let Some(member) = at {
		if es.sound_members[member].sound == Some(sound) {
			break;
		}
		at = es.sound_members[member].next;
	}
	let Some(member) = at else {
		return;
	};
	let (before, after) = {
		let m = &es.sound_members[member];
		(m.previous, m.next)
	};
	match before {
		Some(before) => es.sound_members[before].next = after,
		None => device_mut(es, device).channels[index as usize].first = after,
	}
	match after {
		Some(after) => es.sound_members[after].previous = before,
		None => device_mut(es, device).channels[index as usize].last = before,
	}
	device_mut(es, device).channels[index as usize].cursor = after;
	es.sound_members.remove(member);
	device_mut(es, device).channels[index as usize].count -= 1;
}

fn device_create(es: &mut EngineState, place: SoundDevicePlace, kind: Device) -> u32 {
	if device_mut(es, place).device.0 != Device::None {
		return 12;
	}
	if es.sound_module == 0 {
		return 0x14;
	}
	let error = civ3_audio::create_device(kind);
	if error == 0 {
		device_mut(es, place).device = AudioDevice(kind);
	}
	error
}

fn device_delete(es: &mut EngineState, place: SoundDevicePlace) -> u32 {
	let kind = device_mut(es, place).device.0;
	if kind == Device::None || es.sound_module == 0 {
		return 0x14;
	}
	civ3_audio::delete_device(kind);
	device_mut(es, place).device = AudioDevice(Device::None);
	0
}

fn initialize_device(es: &mut EngineState, place: SoundDevicePlace, kind: Device) -> u32 {
	let error = device_create(es, place, kind);
	if error != 0 {
		return error;
	}
	let result = civ3_audio::initialize_device(kind);
	if result != 0 {
		device_delete(es, place);
	}
	result
}

fn shutdown_device(es: &mut EngineState, place: SoundDevicePlace) -> u32 {
	let kind = device_mut(es, place).device.0;
	if kind != Device::None {
		civ3_audio::shutdown_device(kind);
		device_delete(es, place);
	}
	0
}

impl SoundWaveManager {
	/// Its device, then its 16 channels. The channels are the device's
	/// members in this layout, as all three managers' storage is a
	/// device's; only the wave manager's are made and ended as channels.
	pub fn new() -> SoundDevice {
		let mut device = SoundDevice::new();
		device.vtable = sound_wave_manager_class;
		for channel in &mut device.channels {
			channel.start();
		}
		device.reserved_20 = 0;
		device
	}

	/// Its channels ended, from the last, then the device's destructor.
	pub fn destruct(es: &mut EngineState) {
		for k in (0..16).rev() {
			let mut channel = std::mem::take(&mut es.sound_wave_manager.channels[k]);
			channel.release_members(es);
			es.sound_wave_manager.channels[k] = channel;
		}
		SoundDevice::destruct(es, SoundDevicePlace::Wave);
	}

	pub fn create_device(es: &mut EngineState, flags: u32) -> u32 {
		device_create(es, SoundDevicePlace::Wave, Device::Wave)
	}

	pub fn delete_device(es: &mut EngineState) -> u32 {
		device_delete(es, SoundDevicePlace::Wave)
	}

	pub fn initialize_device(es: &mut EngineState, unused: u32, flags: u32) -> u32 {
		let error = SoundWaveManager::create_device(es, flags);
		if error != 0 {
			return error;
		}
		let result = civ3_audio::initialize_device(es.sound_wave_manager.device.0);
		if result != 0 {
			SoundWaveManager::delete_device(es);
		}
		result
	}

	pub fn shutdown_device(es: &mut EngineState) -> u32 {
		shutdown_device(es, SoundDevicePlace::Wave)
	}
}

impl SoundMidiManager {
	pub fn new() -> SoundDevice {
		SoundDevice {
			vtable: sound_midi_manager_class,
			..SoundDevice::new()
		}
	}

	pub fn initialize_device(es: &mut EngineState, unused_0: u32, unused_1: u32) -> u32 {
		initialize_device(es, SoundDevicePlace::Midi, Device::Midi)
	}

	pub fn shutdown_device(es: &mut EngineState) -> u32 {
		shutdown_device(es, SoundDevicePlace::Midi)
	}
}

impl SoundInputManager {
	pub fn new() -> SoundDevice {
		SoundDevice {
			vtable: sound_input_manager_class,
			..SoundDevice::new()
		}
	}
}

impl SoundChannel {
	/// The fields its constructor (0x005f9560) sets, which only the wave
	/// manager's channels get: no members, full volume, enabled.
	pub fn start(&mut self) {
		self.first = None;
		self.last = None;
		self.cursor = None;
		self.count = 0;
		self.volume = 127;
		self.enabled = 1;
	}

	/// Its members' nodes freed from the first, up to one without a sound
	/// (its destructor's work, 0x005f8e30, which only the wave manager's
	/// get).
	pub fn release_members(&mut self, es: &mut EngineState) {
		while let Some(first) = self.first {
			let (next, sound) = {
				let member = &es.sound_members[first];
				(member.next, member.sound)
			};
			self.first = next;
			match next {
				Some(next) => es.sound_members[next].previous = None,
				None => self.last = None,
			}
			es.sound_members.remove(first);
			self.count -= 1;
			if sound.is_none() {
				break;
			}
		}
	}
}

impl SoundProxy {
	/// The sound's base: full volume, centred, no properties, no loop.
	pub fn new_base() -> Self {
		SoundProxy {
			vtable: sound_base_class,
			volume: 127,
			pan: 0,
			properties: [0; 9],
			r#loop: 0,
			..SoundProxy::default()
		}
	}

	/// The proxy: unlinked, no inner sound or file, a second's fade.
	pub fn new() -> Self {
		SoundProxy {
			vtable: sound_proxy_class,
			previous: None,
			next: None,
			inner: None,
			filename: None,
			flags: 0,
			fade_time: 1000,
			r#type: 0,
			..SoundProxy::new_base()
		}
	}

	/// Its name freed, its inner sound deleted and it taken off the loaded
	/// sounds. The sound library's objects, which have none of those and are
	/// never linked, pass through it unchanged.
	pub fn destruct(es: &mut EngineState, sound: SoundRef) {
		if proxy(es, sound).filename.is_some() {
			proxy_mut(es, sound).filename = None;
		}
		if let Some(held) = proxy(es, sound).inner {
			delete_library_sound(es, Some(held));
			clear_inner(es, sound);
		}
		unlink(es, sound, false);
	}

	/// Slot 0, the scalar deleting destructor: the sound's own destructor,
	/// and for `flags` bit 0 its free. Every class of the game's shares it.
	pub fn delete_sound(es: &mut EngineState, sound: SoundRef, flags: u32) {
		Sound::destruct(es, sound);
		if flags & 1 != 0 {
			es.sounds.remove(sound);
		}
	}

	/// The sound library's object behind a guest pointer from
	/// `sound_object_create` (a proxy's inner sound, or map music): its
	/// platform sound, which `library_call` calls with the object's fields.
	pub fn library_sound(es: &mut EngineState, sound: SoundRef) -> civ3_audio::Sound {
		match &es.sounds[sound] {
			Sound::Playlist(object) => {
				object
					.library
					.expect("a library object has its platform sound")
					.0
			}
			_ => panic!("{sound:?} is not an object of the sound library's"),
		}
	}

	/// The sound library's object `sound` called through its platform
	/// sound, with its fields, which the call gives back changed.
	pub fn library_call(
		es: &mut EngineState,
		sound: SoundRef,
		call: impl FnOnce(civ3_audio::Sound, &mut ControlValues) -> u32,
	) -> u32 {
		library_call(es, sound, call)
	}

	pub fn unlink_loaded_sound(es: &mut EngineState, sound: SoundRef) -> u32 {
		unlink(es, sound, false);
		0
	}

	pub fn link_loaded_sound(es: &mut EngineState, sound: SoundRef) -> u32 {
		let p = proxy(es, sound);
		if p.next.is_none() && p.previous.is_none() {
			let last = es.sound_last;
			proxy_mut(es, sound).previous = last;
			match last {
				Some(last) => proxy_mut(es, last).next = Some(sound),
				None => es.sound_first = Some(sound),
			}
			es.sound_last = Some(sound);
			let p = proxy_mut(es, sound);
			p.next = None;
			p.flags |= 2;
		}
		0
	}

	pub fn set_type(es: &mut EngineState, sound: SoundRef, r#type: u32) -> u32 {
		let bits = match r#type {
			1 => 4,
			2 => 8,
			4 => 0x10,
			5 => 0x28,
			6 => 0x100,
			7 => 0x80,
			_ => 0,
		};
		let p = proxy_mut(es, sound);
		p.r#type = r#type;
		p.flags |= bits;
		0
	}

	pub fn is_playing(es: &mut EngineState, sound: SoundRef) -> u32 {
		forward(es, sound, 0, |s, v| s.is_playing(v))
	}

	pub fn stop(es: &mut EngineState, sound: SoundRef) -> u32 {
		forward(es, sound, 0x14, |s, v| s.stop(v))
	}

	pub fn set_fade_duration(es: &mut EngineState, sound: SoundRef, duration: u32) -> u32 {
		if duration == 0 {
			return 10;
		}
		proxy_mut(es, sound).fade_time = duration;
		forward(es, sound, 0, |s, v| s.set_fade_time(v, duration));
		0
	}

	pub fn fade_out(es: &mut EngineState, sound: SoundRef, duration: u32) -> u32 {
		if Sound::set_fade_duration(es, sound, duration) == 0 {
			return Sound::start_fade(es, sound);
		}
		0
	}

	pub fn fade_in(es: &mut EngineState, sound: SoundRef, duration: u32) -> u32 {
		if Sound::set_fade_up_duration(es, sound, duration) == 0 {
			return Sound::start_fade(es, sound);
		}
		0
	}

	pub fn set_pan(es: &mut EngineState, sound: SoundRef, requested_pan: u32) -> u32 {
		let pan = (requested_pan as i32).clamp(-64, 63);
		proxy_mut(es, sound).pan = pan;
		forward(es, sound, 0, |s, v| s.set_pan(v, pan as u32))
	}

	pub fn set_pitch(es: &mut EngineState, sound: SoundRef, requested_pitch: u32) -> u32 {
		let pitch = (requested_pitch as i32).clamp(-1200, 1200);
		proxy_mut(es, sound).pitch = pitch;
		forward(es, sound, 0, |s, v| s.set_pitch(v, pitch as u32));
		0
	}

	pub fn set_frequency(es: &mut EngineState, sound: SoundRef, frequency: u32) -> u32 {
		proxy_mut(es, sound).frequency = frequency;
		forward(es, sound, 0x14, |s, v| s.set_frequency(v, frequency))
	}

	/// Its name, a copy of `filename`; 10 for none.
	pub fn set_filename(es: &mut EngineState, sound: SoundRef, filename: Option<&[u8]>) -> u32 {
		let Some(filename) = filename else {
			return 10;
		};
		proxy_mut(es, sound).filename = Some(duplicate(filename));
		0
	}

	pub fn set_stream_position(es: &mut EngineState, sound: SoundRef, position: u32) -> u32 {
		if let Some(inner) = proxy(es, sound).inner {
			proxy_mut(es, inner).pitch = position as i32;
		}
		proxy_mut(es, sound).pitch = position as i32;
		0
	}

	pub fn set_stream_loop(es: &mut EngineState, sound: SoundRef, r#loop: u32) -> u32 {
		let mut at = Some(sound);
		while let Some(sound) = at {
			let p = proxy_mut(es, sound);
			p.set_wave_flags_byte(((u32::from(p.wave_flags_byte()) & !1) | (r#loop & 1)) as u8);
			at = p.inner;
		}
		0
	}

	pub fn playlist_set_volume(
		es: &mut EngineState,
		sound: SoundRef,
		requested_volume: u32,
	) -> u32 {
		let channel = proxy(es, sound).channel;
		let volume = if channel < 16 {
			scaled_volume(es, requested_volume, channel)
		} else {
			requested_volume
		};
		Sound::set_music_volume(es, sound, volume)
	}

	pub fn stream_set_volume(es: &mut EngineState, sound: SoundRef, requested_volume: u32) -> u32 {
		let volume = requested_volume & 127;
		proxy_mut(es, sound).volume = volume as i32;
		let channel = proxy(es, sound).channel;
		let scaled = if channel < 16 {
			scaled_volume(es, volume, channel)
		} else {
			volume
		};
		forward(es, sound, 0, |s, v| s.set_volume(v, scaled))
	}

	pub fn loaded(es: &mut EngineState, sound: SoundRef) -> u32 {
		if proxy(es, sound).flags & 1 != 0 {
			0xffff_ffff
		} else {
			0
		}
	}

	pub fn set_volume(es: &mut EngineState, sound: SoundRef, requested_volume: u32) -> u32 {
		let mut volume = requested_volume & 127;
		proxy_mut(es, sound).volume = volume as i32;
		let channel = proxy(es, sound).channel;
		if channel < 16 {
			volume = scaled_volume(es, volume, channel);
		}
		// This base proxy stores the scaled volume a second time. The
		// stream's override keeps the unscaled value instead.
		proxy_mut(es, sound).volume = (volume & 127) as i32;
		forward(es, sound, 0, |s, v| s.set_volume(v, volume))
	}

	pub fn set_loop(es: &mut EngineState, sound: SoundRef, r#loop: u32) -> u32 {
		proxy_mut(es, sound).r#loop = r#loop;
		forward(es, sound, 0, |s, v| s.set_loop(v, r#loop))
	}

	/// Original sound.dll slot 19 (0x1005b84c) reaches the wave delay store
	/// at 0x1003c374.
	pub fn set_start_delay(es: &mut EngineState, sound: SoundRef, delay: u32) -> u32 {
		proxy_mut(es, sound).delay = delay;
		forward(es, sound, 0, |s, v| s.set_start_delay(v, delay))
	}

	pub fn set_fade_up_duration(es: &mut EngineState, sound: SoundRef, duration: u32) -> u32 {
		if duration == 0 {
			return 10;
		}
		proxy_mut(es, sound).fade_time = duration;
		forward(es, sound, 0, |s, v| s.set_fade_up_time(v, duration));
		0
	}

	pub fn start_fade(es: &mut EngineState, sound: SoundRef) -> u32 {
		if proxy(es, sound).fade_time != 0 {
			forward(es, sound, 0x13, |s, v| s.start_fade(v))
		} else {
			0x13
		}
	}

	pub fn set_flags(es: &mut EngineState, sound: SoundRef, flags: u32) -> u32 {
		let p = proxy_mut(es, sound);
		if flags & 2 != 0 {
			p.r#loop = 1;
		}
		if flags & 1 != 0 {
			p.wave_flags |= 1;
		}
		if flags & 4 != 0 {
			p.wave_flags |= 2;
		}
		if flags & 0x40 != 0 {
			p.wave_flags |= 8;
		}
		if flags & 0x80 != 0 {
			p.wave_flags |= 0x10;
		}
		if flags & 4 == 0 && flags & 0x10 != 0 {
			p.wave_flags |= 4;
		}
		if flags & 4 == 0 && flags & 0x100 != 0 {
			p.wave_flags |= 0x20;
		}
		if flags & 0x400 != 0 {
			p.wave_flags |= 0x40;
		}
		forward(es, sound, 0, |s, v| s.set_flags(v, flags));
		0
	}

	/// The sound library's object itself (map music) deleted: its platform
	/// sound destroyed. The object stays named by the game, as the
	/// original's stays until the mixer releases it.
	pub fn delete_object(es: &mut EngineState, sound: SoundRef) -> u32 {
		delete_library_sound(es, Some(sound))
	}

	/// Slot 0x10: the file `filename` loaded into its inner sound.
	pub fn load(es: &mut EngineState, sound: SoundRef, filename: &[u8]) -> u32 {
		load_proxy(es, sound, filename)
	}

	pub fn unload(es: &mut EngineState, sound: SoundRef) -> u32 {
		wave_unload(es, sound, false)
	}

	pub fn wave_unload(es: &mut EngineState, sound: SoundRef) -> u32 {
		wave_unload(es, sound, true)
	}

	pub fn wave_deferred_load(es: &mut EngineState, sound: SoundRef) -> u32 {
		let filename = proxy(es, sound).filename.clone();
		wave_load(es, sound, filename.as_deref(), true)
	}

	pub fn wave_play(es: &mut EngineState, sound: SoundRef) -> u32 {
		let (channel, deferred) = {
			let p = proxy(es, sound);
			(p.channel, p.wave_flags & 0x10 != 0)
		};
		if channel < 16 {
			let ch = &es.sound_wave_manager.channels[channel as usize];
			if ch.enabled == 0 || ch.paused != 0 {
				return 0x14;
			}
			if deferred {
				let volume = proxy(es, sound).volume as u32;
				Sound::set_volume(es, sound, volume);
			}
		}
		let mut result = 0;
		if proxy(es, sound).inner.is_none() {
			if !deferred {
				result = 0x14;
			} else {
				let filename = proxy(es, sound).filename.clone();
				wave_load(es, sound, filename.as_deref(), true);
				if proxy(es, sound).inner.is_some() {
					result = forward(es, sound, 0, |s, v| s.play(v));
				}
			}
		} else {
			result = forward(es, sound, 0, |s, v| s.play(v));
		}
		if deferred {
			proxy_mut(es, sound).played_at = civ3_core::timer::milliseconds();
			Sound::unlink_loaded_sound(es, sound);
			clear_inner(es, sound);
		}
		result
	}

	pub fn wave_is_playing(es: &mut EngineState, sound: SoundRef) -> u32 {
		let p = proxy(es, sound);
		if p.inner.is_none() && p.wave_flags & 0x10 != 0 {
			let (start, length) = (p.played_at, p.length);
			return u32::from(
				start != 0 && civ3_core::timer::milliseconds().wrapping_sub(start) < length,
			);
		}
		forward(es, sound, 0, |s, v| s.is_playing(v))
	}

	pub fn wave_open(
		es: &mut EngineState,
		sound: SoundRef,
		filename: Option<&[u8]>,
		flags: u32,
	) -> u32 {
		Sound::prepare_open(es, sound, filename, flags);
		if flags & 4 != 0 {
			0
		} else {
			Sound::finish_open(es, sound)
		}
	}

	pub fn sound_type(es: &mut EngineState, sound: SoundRef) -> u32 {
		proxy(es, sound).r#type
	}

	/// Slot 0x1c.
	pub fn play(es: &mut EngineState, sound: SoundRef) -> u32 {
		forward(es, sound, 0x14, |s, v| s.play(v))
	}

	pub fn is_looping(es: &mut EngineState, sound: SoundRef) -> u32 {
		forward(es, sound, 0, |s, v| s.is_looping(v))
	}

	pub fn is_loaded(es: &mut EngineState, sound: SoundRef) -> u32 {
		forward(es, sound, 0, |s, v| s.is_loaded(v))
	}

	pub fn sound_length(es: &mut EngineState, sound: SoundRef) -> u32 {
		proxy(es, sound).length
	}

	pub fn wave_preload(es: &mut EngineState, sound: SoundRef) -> u32 {
		let Some(filename) = proxy(es, sound).filename.clone() else {
			return 8;
		};
		if proxy(es, sound).inner.is_none()
			&& let Err(error) = create_inner(es, sound, Some(&filename), 1)
		{
			return error;
		}
		let mut flags = u32::from(proxy(es, sound).wave_flags & 1 != 0);
		if Sound::is_looping(es, sound) != 0 {
			flags |= 2;
		}
		forward(es, sound, 0, |s, v| s.set_flags(v, flags));
		let result = forward(es, sound, 0, |s, v| s.load_from_stream(v));
		if result == 0 && proxy(es, sound).flags & 1 == 0 {
			proxy_mut(es, sound).flags |= 1;
			Sound::link_loaded_sound(es, sound);
			if proxy(es, sound).r#loop != 0 {
				forward(es, sound, 0, |s, v| s.set_loop(v, 1));
			}
		}
		result
	}

	pub fn wave_create(es: &mut EngineState, sound: SoundRef, filename: Option<&[u8]>) -> u32 {
		if proxy(es, sound).inner.is_some() {
			return 12;
		}
		let error = create_inner(es, sound, filename, 1).err().unwrap_or(0);
		if error == 0 {
			let flags = Sound::playback_flags(es, sound);
			forward(es, sound, 0, |s, v| s.set_flags(v, flags));
			Sound::link_loaded_sound(es, sound);
		}
		error
	}
}

impl SoundWave {
	/// Its constructor (0x005fa5c0): no flags of its own, a wave's type, no
	/// pitch, a frequency of 1, no channel, length or play.
	pub fn new() -> SoundProxy {
		let mut wave = SoundProxy::new();
		wave.vtable = sound_wave_class;
		wave.wave_flags = 0;
		wave.flags |= 4;
		wave.r#type = 1;
		wave.pitch = 0;
		wave.frequency = 0x3f80_0000;
		wave.channel = 16;
		wave.length = 0;
		wave.played_at = 0;
		wave
	}

	/// Its destructor (0x005fa640): its channel left, its name freed and it
	/// taken off the loaded sounds, then the proxy's destructor.
	pub fn destruct(es: &mut EngineState, sound: SoundRef) {
		remove_channel(es, sound);
		proxy_mut(es, sound).filename = None;
		unlink(es, sound, false);
		SoundProxy::destruct(es, sound);
	}

	pub fn load(es: &mut EngineState, sound: SoundRef, filename: &[u8]) -> u32 {
		wave_load(es, sound, Some(filename), false)
	}

	pub fn playback_flags(es: &mut EngineState, sound: SoundRef) -> u32 {
		let mut flags = forward(es, sound, 0, |s, v| s.flags(v));
		let p = proxy(es, sound);
		if p.r#loop != 0 {
			flags |= 2;
		}
		let wave_flags = p.wave_flags;
		if wave_flags & 1 != 0 {
			flags |= 1;
		}
		if wave_flags & 8 != 0 {
			flags |= 0x40;
		}
		if wave_flags & 2 != 0 {
			flags |= 4;
		}
		if wave_flags & 4 != 0 {
			flags |= 0x10;
		}
		if wave_flags & 0x10 != 0 {
			flags |= 0x80;
		}
		if wave_flags & 0x20 != 0 {
			flags |= 0x100;
		}
		flags
	}

	pub fn prepare_open(
		es: &mut EngineState,
		sound: SoundRef,
		filename: Option<&[u8]>,
		flags: u32,
	) -> u32 {
		if flags & 4 != 0 && flags & 0x90 != 0 {
			return 0;
		}
		if let Some(filename) = filename {
			proxy_mut(es, sound).filename = Some(duplicate(filename));
		}
		proxy_mut(es, sound).wave_flags = 0;
		if flags & 4 != 0 {
			proxy_mut(es, sound).wave_flags |= 2;
			if proxy(es, sound).inner.is_none() && create_inner(es, sound, filename, 1).is_ok() {
				let existing = Sound::playback_flags(es, sound);
				forward(es, sound, 0, |s, v| s.set_flags(v, existing));
				Sound::link_loaded_sound(es, sound);
			}
			forward(es, sound, 0, |s, v| s.set_flags(v, flags));
		}
		if flags & 1 != 0 {
			proxy_mut(es, sound).wave_flags |= 1;
		}
		if flags & 0x10 != 0 && flags & 4 == 0 {
			proxy_mut(es, sound).wave_flags |= 4;
		}
		if flags & 2 != 0 {
			Sound::set_loop(es, sound, 1);
		}
		let p = proxy_mut(es, sound);
		if flags & 0x40 != 0 {
			p.wave_flags |= 8;
		}
		if flags & 0x80 != 0 {
			p.wave_flags |= 0x10;
		}
		if flags & 0x100 != 0 {
			p.wave_flags |= 0x20;
		}
		if flags & 0x400 != 0 {
			p.wave_flags |= 0x40;
		}
		0
	}
}

impl SoundStream {
	/// The stream: streamed, no pitch.
	pub fn new() -> SoundProxy {
		let mut stream = SoundProxy::new();
		stream.vtable = sound_stream_class;
		stream.set_wave_flags_byte(1);
		stream.flags |= 8;
		stream.pitch = 0;
		stream
	}

	/// Its name freed, its inner sound deleted and its position none, then
	/// the proxy's destructor. An AMB set's is the same.
	pub fn destruct(es: &mut EngineState, sound: SoundRef) {
		proxy_mut(es, sound).filename = None;
		if let Some(held) = proxy(es, sound).inner {
			delete_library_sound(es, Some(held));
		}
		clear_inner(es, sound);
		proxy_mut(es, sound).pitch = 0;
		SoundProxy::destruct(es, sound);
	}

	pub fn play(es: &mut EngineState, sound: SoundRef) -> u32 {
		let channel = proxy(es, sound).channel;
		if channel < 16 && es.sound_wave_manager.channels[channel as usize].paused != 0 {
			return 0x14;
		}
		forward(es, sound, 0x14, |s, v| s.play(v))
	}

	pub fn unload(es: &mut EngineState, sound: SoundRef) -> u32 {
		let mut result = 0;
		if let Some(inner) = proxy(es, sound).inner {
			if Sound::is_playing(es, sound) == 0 {
				library_call(es, inner, |s, v| s.unload(v));
				delete_library_sound(es, Some(inner));
			} else {
				result = library_call(es, inner, |s, v| s.unload(v));
			}
			clear_inner(es, sound);
		}
		Sound::unlink_loaded_sound(es, sound);
		proxy_mut(es, sound).flags &= !1;
		result
	}
}

impl SoundAmb {
	/// The AMB set: streamed, no pitch, its flags and type.
	pub fn new() -> SoundProxy {
		let mut amb = SoundStream::new();
		amb.vtable = sound_amb_class;
		amb.set_wave_flags_byte(1);
		amb.pitch = 0;
		amb.flags = 0x28;
		amb.r#type = 5;
		amb
	}

	/// Unloading can free the same name that the caller passes back in:
	/// the original keeps a copy of 0x100 bytes of its frame across those
	/// calls, which a resolved path of up to 0x103 characters can run past;
	/// this one holds any.
	pub fn load(es: &mut EngineState, sound: SoundRef, filename: &[u8]) -> u32 {
		let name = duplicate(filename);
		let mut result = 0;
		if proxy(es, sound).inner.is_some() {
			Sound::unload(es, sound);
		}
		if proxy(es, sound).inner.is_none() {
			result = create_inner(es, sound, Some(&name), 5).err().unwrap_or(0);
		}
		if result == 0 {
			let inner = proxy(es, sound).inner.expect("the AMB set's inner sound");
			let sync = proxy(es, sound).wave_flags & 1;
			let p = proxy_mut(es, inner);
			p.set_wave_flags_byte(((u32::from(p.wave_flags_byte()) & !1) | sync) as u8);
			result = load_proxy(es, sound, &name);
			if result == 0 {
				let (wave_flags, position, volume, pan) = {
					let p = proxy(es, sound);
					(p.wave_flags, p.pitch, p.volume as u32, p.pan as u32)
				};
				if wave_flags & 2 != 0 {
					let p = proxy_mut(es, inner);
					p.set_wave_flags_byte(p.wave_flags_byte() | 2);
					if position != 0 {
						p.pitch = position;
					}
				}
				library_call(es, inner, |s, v| s.set_volume(v, volume));
				library_call(es, inner, |s, v| s.set_pan(v, pan));
			}
		}
		result
	}
}

/// The sound library's playlist's slots that the game reaches, as the
/// library's object answers them (`Sound`'s slots for a library object):
/// the playlist is the one library object the game calls through its
/// vtable: it is map music (map_music, map_music_previous) and a member of
/// mixer channel 0, where the mixer's handlers dispatch on proxies and the
/// playlist alike. The original's dispatches on it reach these slots and no
/// others: +0x10 load: SoundDevice::mixer_enable's member walk
/// (0x005f9380). +0x1c play: map_music_next_track (0x00535d80),
/// AudioPreferences::enable_music (0x00588ec0). +0x20 stop:
/// SoundDevice::mixer_pause (0x005f93f0), SoundDevice::mixer_disable
/// (0x005f9480), SoundPlaylist::clear (0x005fb100), the victory screens
/// (0x004dfe30, 0x004e0130) and main_screen_cycle_keys (0x004f0e60). +0x28
/// start_fade: initialize_map_music on the old playlist (0x00536080). +0x34
/// fade: DiplomacyForm::open_form (0x00505bb0), DiplomacyForm::leave
/// (0x00505da0), the victory movie (0x004e2820). +0x5c is_playing:
/// map_music_next_track on map_music_previous. +0x78 type: the type test of
/// SoundDevice::mixer_add (0x005f9200), SoundDevice::mixer_set_volume
/// (0x005f9300) and SoundDevice::mixer_disable. +0x84 queue_track:
/// initialize_map_music, map_music_next_track. +0x88 is_busy:
/// map_music_poll (0x00535ea0). +0x8c set_music_volume:
/// SoundProxy::playlist_set_volume (0x005fb030), which the mixer calls for
/// a type-8 member. Every other dispatch on a sound has a proxy receiver:
/// the loaded list that sound_shutdown walks is filled only by
/// SoundProxy::link_loaded_sound, a proxy method.
impl SoundPlaylist {
	/// The sound library's playlist's constructor: its fields 0. The
	/// library's objects have no vtable of the exe's.
	pub fn library(vtable: Vtable) -> Self {
		Self {
			proxy: SoundProxy::library(vtable),
			tracks: std::array::from_fn(|_| None),
			library: None,
		}
	}

	/// The library's: track `index` queued.
	pub fn queue_track(es: &mut EngineState, playlist: SoundRef, index: u32) -> u32 {
		Sound::queue_track(es, playlist, index)
	}

	/// The library's: whether it is busy.
	pub fn is_busy(es: &mut EngineState, playlist: SoundRef) -> u8 {
		Sound::is_busy(es, playlist)
	}

	/// The library's: the music's volume.
	pub fn set_music_volume(es: &mut EngineState, playlist: SoundRef, volume: u32) -> u32 {
		Sound::set_music_volume(es, playlist, volume)
	}

	/// Its tracks cleared, the music stopped first.
	pub fn clear(es: &mut EngineState, playlist: SoundRef) -> u32 {
		Sound::stop(es, playlist);
		if let Sound::Playlist(object) = &mut es.sounds[playlist] {
			object.tracks.fill(None);
		}
		0
	}

	/// A track of `filename` added in the first empty slot: 0, or 0x2b
	/// where all 40 are taken.
	pub fn add(es: &mut EngineState, playlist: SoundRef, filename: &[u8]) -> u32 {
		let Sound::Playlist(object) = &mut es.sounds[playlist] else {
			panic!("{playlist:?} is not the library's playlist");
		};
		match object.tracks.iter_mut().find(|track| track.is_none()) {
			Some(track) => {
				*track = Some(duplicate(filename));
				0
			}
			None => 0x2b,
		}
	}
}

fn close_library(es: &mut EngineState) {
	es.sound_initialized = 0;
	es.sound_module = 0;
}

fn open_library(es: &mut EngineState) -> u32 {
	es.sound_module = 1;
	0
}

/// A library object of the platform's sound of `type` for `filename`
/// (none for none): its handle, or the platform's error. Its fields start
/// at 0, but for what the platform's creation writes.
fn create_sound(
	es: &mut EngineState,
	filename: Option<&[u8]>,
	r#type: u32,
) -> Result<SoundRef, u32> {
	if es.sound_initialized == 0 {
		return Err(1);
	}
	let mut object = SoundPlaylist::library(Vtable::NONE);
	let mut values = controls(&object.proxy);
	let made = civ3_audio::create(&mut values, filename.map(cstr::view), r#type)?;
	set_controls(&mut object.proxy, &values);
	object.library = Some(LibraryHandle(made));
	Ok(es.sounds.insert(Sound::Playlist(object)))
}

/// `create_sound` into the proxy's inner sound: 0, or the error.
fn create_inner(
	es: &mut EngineState,
	sound: SoundRef,
	filename: Option<&[u8]>,
	r#type: u32,
) -> Result<(), u32> {
	let inner = create_sound(es, filename, r#type)?;
	proxy_mut(es, sound).inner = Some(inner);
	Ok(())
}

/// The library's object's platform sound destroyed: its result, 0 for
/// none, 1 while the library is not initialized.
fn delete_library_sound(es: &mut EngineState, sound: Option<SoundRef>) -> u32 {
	if es.sound_initialized == 0 {
		return 1;
	}
	match sound {
		Some(sound) => library_call(es, sound, |s, v| s.destroy(v)),
		None => 0,
	}
}

pub fn sound_library_load(es: &mut EngineState) -> u32 {
	open_library(es)
}

pub fn sound_library_unload(es: &mut EngineState) -> u32 {
	close_library(es);
	0
}

pub fn sound_exports_clear(es: &mut EngineState) -> u32 {
	es.sound_module = 0;
	0
}

pub fn sound_version(es: &mut EngineState) -> u32 {
	if es.sound_module != 0 {
		civ3_audio::VERSION
	} else {
		0
	}
}

pub fn sound_shutdown(es: &mut EngineState) -> u32 {
	if es.sound_initialized == 0 {
		return 1;
	}
	civ3_audio::stop_timer();
	while let Some(at) = es.sound_first {
		if let Some(inner) = proxy(es, at).inner {
			delete_library_sound(es, Some(inner));
			clear_inner(es, at);
		}
		if proxy(es, at).filename.is_some() {
			proxy_mut(es, at).filename = None;
		}
		if proxy(es, at).flags & 0x202 == 0x202 {
			unlink(es, at, true);
			delete_library_sound(es, Some(at));
		} else {
			Sound::unlink_loaded_sound(es, at);
		}
	}
	shutdown_device(es, SoundDevicePlace::Wave);
	shutdown_device(es, SoundDevicePlace::Midi);
	shutdown_device(es, SoundDevicePlace::Input);
	close_library(es);
	0
}

/// A member of `sound` added to channel `channel`'s members of `device`
/// (the original's method starts at the channel's list header, eight bytes
/// in): the members' count.
pub fn sound_member_add(
	es: &mut EngineState,
	device: SoundDevicePlace,
	channel: u32,
	sound: Option<SoundRef>,
) -> u32 {
	let at = es.sound_members.insert(SoundMember {
		previous: None,
		next: None,
		sound,
	});
	let last = device_mut(es, device).channels[channel as usize].last;
	match last {
		Some(last) => {
			es.sound_members[last].next = Some(at);
			es.sound_members[at].previous = Some(last);
		}
		None => device_mut(es, device).channels[channel as usize].first = Some(at),
	}
	let list = &mut device_mut(es, device).channels[channel as usize];
	list.last = Some(at);
	list.count += 1;
	list.count as u32
}

pub fn sound_timer_initialize(es: &mut EngineState, window: u32, flags: u32) -> u32 {
	if es.sound_module == 0 {
		return 4;
	}
	civ3_audio::start_timer(flags);
	0
}

/// A sound library's object of `type` for `filename` (none for none), into
/// `out` where it is made: 0, or the error.
pub fn sound_object_create(
	es: &mut EngineState,
	out: &mut Option<SoundRef>,
	filename: Option<&[u8]>,
	r#type: u32,
) -> u32 {
	match create_sound(es, filename, r#type) {
		Ok(sound) => {
			*out = Some(sound);
			0
		}
		Err(error) => error,
	}
}

pub fn sound_open_device(es: &mut EngineState, window: u32, flags: u32) -> u32 {
	let mut result = open_library(es);
	if result != 0 {
		return result;
	}
	civ3_audio::start_timer(0);
	if flags & 2 != 0 {
		initialize_device(es, SoundDevicePlace::Midi, Device::Midi);
	}
	result = SoundWaveManager::create_device(es, flags);
	if result == 0 {
		result = civ3_audio::initialize_device(es.sound_wave_manager.device.0);
		if result != 0 {
			SoundWaveManager::delete_device(es);
		}
	}
	if result != 0 {
		close_library(es);
		return result;
	}
	if flags & 8 != 0 {
		initialize_device(es, SoundDevicePlace::Input, Device::Input);
	}
	es.sound_initialized = 1;
	0
}

pub fn sound_unlink_owned(es: &mut EngineState, proxy: Option<SoundRef>) -> u32 {
	let Some(proxy) = proxy else {
		return 10;
	};
	unlink(es, proxy, true);
	0
}

fn load_proxy(es: &mut EngineState, sound: SoundRef, filename: &[u8]) -> u32 {
	if es.sound_initialized == 0 {
		return 1;
	}
	let inner = match proxy(es, sound).inner {
		None => {
			if let Err(error) = create_inner(es, sound, Some(filename), 1) {
				return error;
			}
			proxy(es, sound).inner.expect("the inner sound just made")
		}
		Some(inner) => {
			if library_call(es, inner, |s, v| s.is_loaded(v)) != 0 {
				return 15;
			}
			inner
		}
	};
	let result = library_call(es, inner, |s, v| s.load(v, cstr::view(filename)));
	if result == 0 {
		if proxy(es, sound).flags & 1 == 0 {
			proxy_mut(es, sound).flags |= 1;
			Sound::link_loaded_sound(es, sound);
			if proxy(es, sound).r#loop != 0 {
				library_call(es, inner, |s, v| s.set_loop(v, 1));
			}
		}
	} else {
		proxy_mut(es, sound).flags &= !1;
	}
	proxy_mut(es, sound).filename = Some(duplicate(filename));
	result
}

fn wave_flags(es: &mut EngineState, sound: SoundRef, deferred: bool) -> u32 {
	let flags = proxy(es, sound).wave_flags;
	let mut result = u32::from(flags & 1 != 0);
	if Sound::is_looping(es, sound) != 0 {
		result |= 2;
	}
	if deferred && flags & 4 != 0 {
		result |= 0x11;
	}
	if flags & 8 != 0 {
		result |= 0x40;
		if deferred && flags & 0x20 == 0 {
			result |= 1;
		}
	}
	if flags & 0x10 != 0 {
		result |= 0x80;
	}
	if deferred && flags & 0x20 != 0 {
		result |= 0x100;
	}
	if flags & 0x40 != 0 {
		result |= 0x400;
	}
	if !deferred && flags & 2 != 0 {
		result |= 4;
	}
	result
}

fn wave_load(
	es: &mut EngineState,
	sound: SoundRef,
	filename: Option<&[u8]>,
	deferred: bool,
) -> u32 {
	if deferred && filename.is_none() {
		return 8;
	}
	if proxy(es, sound).inner.is_none()
		&& let Err(error) = create_inner(es, sound, filename, 1)
	{
		return error;
	}
	let flags = wave_flags(es, sound, deferred);
	forward(es, sound, 0, |s, v| s.set_flags(v, flags));
	if deferred || proxy(es, sound).wave_flags & 2 == 0 {
		let result = load_proxy(es, sound, filename.expect("a wave's name to load"));
		if result != 0 {
			let inner = proxy(es, sound).inner;
			delete_library_sound(es, inner);
			clear_inner(es, sound);
			return result;
		}
		let length = forward(es, sound, 0, |s, v| s.length_ms(v));
		proxy_mut(es, sound).length = length;
		if !deferred {
			let (volume, pitch, pan) = {
				let p = proxy(es, sound);
				(p.volume as u32, p.pitch as u32, p.pan as u32)
			};
			forward(es, sound, 0, |s, v| s.set_volume(v, volume));
			forward(es, sound, 0, |s, v| s.set_pitch(v, pitch));
			forward(es, sound, 0, |s, v| s.set_pan(v, pan));
		}
	}
	0
}

fn wave_unload(es: &mut EngineState, sound: SoundRef, wave: bool) -> u32 {
	let result = forward(es, sound, 0, |s, v| s.unload(v));
	if wave {
		clear_inner(es, sound);
	}
	if !wave || proxy(es, sound).wave_flags & 2 == 0 {
		Sound::unlink_loaded_sound(es, sound);
	}
	if !wave {
		clear_inner(es, sound);
	}
	proxy_mut(es, sound).flags &= !1;
	result
}

/// A channel's member taken off the wave manager's channel of the sound,
/// and the sound of no channel. The exit ends the manager before the
/// sounds that are left; what the original's walk changes then is the
/// ended manager's channels, which nothing reads again, so the sound is
/// only marked as on no channel.
fn remove_channel(es: &mut EngineState, sound: SoundRef) {
	let index = proxy(es, sound).channel;
	if index >= 16 {
		return;
	}
	if sound_wave_manager_ended(es) {
		proxy_mut(es, sound).channel = 16;
		return;
	}
	take_member(es, SoundDevicePlace::Wave, index, sound);
	proxy_mut(es, sound).channel = 16;
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::audio_boot::{
		sound_input_static_initialize, sound_midi_static_initialize, sound_wave_static_initialize,
	};
	use crate::testing::{Tree, install};
	use civ3_base::layout::OriginalLayout;
	use std::fmt::Write as _;

	/// A WAV file of 100 ms: 8-bit mono PCM at 22050 Hz, a square wave.
	fn wave_file() -> Vec<u8> {
		let samples: Vec<u8> = (0..2205u32)
			.map(|i| if (i / 50) % 2 == 1 { 168 } else { 88 })
			.collect();
		let mut file = b"RIFF".to_vec();
		file.extend_from_slice(&(36 + samples.len() as u32).to_le_bytes());
		file.extend_from_slice(b"WAVEfmt ");
		for value in [16u32, 1 | (1 << 16), 22050, 22050, 1 | (8 << 16)] {
			file.extend_from_slice(&value.to_le_bytes());
		}
		file.extend_from_slice(b"data");
		file.extend_from_slice(&(samples.len() as u32).to_le_bytes());
		file.extend_from_slice(&samples);
		file
	}

	/// C's `%#x`, which writes 0 bare.
	fn hex(value: u32) -> String {
		if value == 0 {
			"0".into()
		} else {
			format!("{value:#x}")
		}
	}

	fn show(o: &mut String, when: &str, es: &EngineState, sound: SoundRef) {
		let s = es.sounds[sound].proxy();
		writeln!(
			o,
			"{when}: flags {} wave_flags {} type {} volume {} pan {} pitch {} channel {} length {} loop {} inner {} prev {} next {} fade {}",
			hex(s.flags),
			hex(s.wave_flags),
			s.r#type,
			s.volume,
			s.pan,
			s.pitch,
			s.channel,
			s.length,
			s.r#loop,
			u8::from(s.inner.is_some()),
			u8::from(s.previous.is_some()),
			u8::from(s.next.is_some()),
			s.fade_time
		)
		.unwrap();
	}

	fn show_channel(o: &mut String, when: &str, es: &EngineState, k: usize) {
		let c = &es.sound_wave_manager.channels[k];
		writeln!(
			o,
			"{when}: channel {k} enabled {} paused {} volume {} count {}",
			c.enabled, c.paused, c.volume, c.count
		)
		.unwrap();
	}

	/// Verifies the sound proxies, mixer, and map music playlist in
	/// deterministic mode (without the window pump's platform ticks).
	/// Deterministic mode is process-wide from startup, so the test re-execs
	/// itself with `CIV3R_DETERMINISTIC=1`.
	#[test]
	fn sounds_as_the_cpp_in_deterministic_mode() {
		if !civ3_core::clock::deterministic() {
			let name = "audio::tests::sounds_as_the_cpp_in_deterministic_mode";
			let status = std::process::Command::new(std::env::current_exe().unwrap())
				.args([name, "--exact", "--test-threads=1"])
				.env("CIV3R_DETERMINISTIC", "1")
				.env("SDL_AUDIO_DRIVER", "dummy")
				.status()
				.unwrap();
			assert!(status.success());
			return;
		}
		let tree = Tree::new(&[("s.wav", &wave_file())]);
		let _install = install(tree.root());
		let mut es = EngineState::new();
		let mut o = String::new();
		let wave_manager = SoundDevicePlace::Wave;
		sound_wave_static_initialize(&mut es);
		sound_midi_static_initialize(&mut es);
		sound_input_static_initialize(&mut es);
		writeln!(o, "version before: {}", hex(sound_version(&mut es))).unwrap();
		let opened = sound_open_device(&mut es, 0, 0);
		let version = sound_version(&mut es);
		writeln!(
			o,
			"open: {opened} version {version:#x} wave device {} midi {}",
			es.sound_wave_manager.device.0 as i32, es.sound_midi_manager.device.0 as i32
		)
		.unwrap();
		let wave = es.sounds.insert(Sound::Proxy(SoundWave::new()));
		show(&mut o, "wave new", &es, wave);
		writeln!(
			o,
			"open wave: {}",
			Sound::open_wave_file(&mut es, wave, Some(b"s.wav"), 0)
		)
		.unwrap();
		show(&mut o, "wave opened", &es, wave);
		writeln!(
			o,
			"mixer_add: {}",
			SoundDevice::mixer_add(&mut es, wave_manager, 1, Some(wave))
		)
		.unwrap();
		show(&mut o, "wave added", &es, wave);
		show_channel(&mut o, "added", &es, 1);
		writeln!(
			o,
			"set volume: {}",
			SoundDevice::mixer_set_volume(&mut es, wave_manager, 1, 64)
		)
		.unwrap();
		show(&mut o, "wave volume", &es, wave);
		let pan = SoundProxy::set_pan(&mut es, wave, 200);
		let pitch = SoundProxy::set_pitch(&mut es, wave, -5000i32 as u32);
		writeln!(o, "set pan: {pan} pitch {pitch}").unwrap();
		let play = Sound::play(&mut es, wave);
		let playing = Sound::is_playing(&mut es, wave);
		let looping = Sound::is_looping(&mut es, wave);
		let loaded = SoundProxy::is_loaded(&mut es, wave);
		writeln!(
			o,
			"play: {play} playing {playing} looping {looping} loaded {loaded}"
		)
		.unwrap();
		writeln!(o, "fade out: {}", SoundProxy::fade_out(&mut es, wave, 500)).unwrap();
		let pause = SoundDevice::mixer_pause(&mut es, wave_manager, 1);
		let paused = SoundDevice::mixer_paused(&mut es, wave_manager, 1);
		writeln!(o, "pause: {pause} paused {paused}").unwrap();
		writeln!(o, "play paused: {}", Sound::play(&mut es, wave)).unwrap();
		writeln!(
			o,
			"unpause: {}",
			SoundDevice::mixer_unpause(&mut es, wave_manager, 1)
		)
		.unwrap();
		let disable = SoundDevice::mixer_disable(&mut es, wave_manager, 1);
		let disabled = SoundDevice::mixer_disabled(&mut es, wave_manager, 1);
		writeln!(o, "disable: {disable} disabled {disabled}").unwrap();
		show(&mut o, "wave disabled", &es, wave);
		writeln!(
			o,
			"enable: {}",
			SoundDevice::mixer_enable(&mut es, wave_manager, 1)
		)
		.unwrap();
		show(&mut o, "wave enabled", &es, wave);
		let mut music = None;
		let made = sound_object_create(&mut es, &mut music, None, 8);
		writeln!(o, "music: {made} {}", u8::from(music.is_some())).unwrap();
		let music = music.unwrap();
		let first = SoundPlaylist::add(&mut es, music, b"s.wav");
		let second = SoundPlaylist::add(&mut es, music, b"s.wav");
		writeln!(o, "add: {first} {second}").unwrap();
		writeln!(o, "type: {}", Sound::sound_type(&mut es, music)).unwrap();
		writeln!(
			o,
			"music mixer_add: {}",
			SoundDevice::mixer_add(&mut es, wave_manager, 0, Some(music))
		)
		.unwrap();
		show(&mut o, "music", &es, music);
		let queued = SoundPlaylist::queue_track(&mut es, music, 0);
		let busy = SoundPlaylist::is_busy(&mut es, music);
		writeln!(o, "queue: {queued} busy {busy}").unwrap();
		writeln!(
			o,
			"music volume: {}",
			SoundDevice::mixer_set_volume(&mut es, wave_manager, 0, 100)
		)
		.unwrap();
		show(&mut o, "music volume", &es, music);
		writeln!(o, "clear: {}", SoundPlaylist::clear(&mut es, music)).unwrap();
		writeln!(
			o,
			"remove: {}",
			SoundDevice::mixer_remove(&mut es, wave_manager, Some(music))
		)
		.unwrap();
		writeln!(
			o,
			"delete music: {}",
			SoundProxy::delete_object(&mut es, music)
		)
		.unwrap();
		Sound::delete_sound(&mut es, wave, 1);
		show_channel(&mut o, "deleted", &es, 1);
		let stream = es.sounds.insert(Sound::Proxy(SoundStream::new()));
		show(&mut o, "stream new", &es, stream);
		writeln!(
			o,
			"stream load: {}",
			SoundProxy::load(&mut es, stream, b"s.wav")
		)
		.unwrap();
		show(&mut o, "stream loaded", &es, stream);
		let play = Sound::play(&mut es, stream);
		let volume = Sound::set_volume(&mut es, stream, 90);
		writeln!(o, "stream play: {play} volume {volume}").unwrap();
		show(&mut o, "stream volume", &es, stream);
		writeln!(o, "stream unload: {}", Sound::unload(&mut es, stream)).unwrap();
		show(&mut o, "stream unloaded", &es, stream);
		writeln!(
			o,
			"stream reload: {}",
			SoundProxy::load(&mut es, stream, b"s.wav")
		)
		.unwrap();
		writeln!(o, "shutdown: {}", sound_shutdown(&mut es)).unwrap();
		show(&mut o, "stream shut", &es, stream);
		writeln!(o, "shutdown again: {}", sound_shutdown(&mut es)).unwrap();
		assert_eq!(o, EXPECTED);
	}

	/// Expected output trace for the deterministic audio test.
	const EXPECTED: &str = "\
	version before: 0\n\
	open: 0 version 0x5000d01 wave device 1 midi 0\n\
	wave new: flags 0x4 wave_flags 0 type 1 volume 127 pan 0 pitch 0 channel 16 length 0 loop 0 inner 0 prev 0 next 0 fade 1000\n\
	open wave: 0\n\
	wave opened: flags 0x7 wave_flags 0 type 1 volume 127 pan 0 pitch 0 channel 16 length 100 loop 0 inner 1 prev 0 next 0 fade 1000\n\
	mixer_add: 0\n\
	wave added: flags 0x7 wave_flags 0 type 1 volume 127 pan 0 pitch 0 channel 1 length 100 loop 0 inner 1 prev 0 next 0 fade 1000\n\
	added: channel 1 enabled 1 paused 0 volume 127 count 1\n\
	set volume: 0\n\
	wave volume: flags 0x7 wave_flags 0 type 1 volume 127 pan 0 pitch 0 channel 1 length 100 loop 0 inner 1 prev 0 next 0 fade 1000\n\
	set pan: 0 pitch 0\n\
	play: 0 playing 0 looping 0 loaded 4294967295\n\
	fade out: 21\n\
	pause: 0 paused 1\n\
	play paused: 20\n\
	unpause: 0\n\
	disable: 0 disabled 1\n\
	wave disabled: flags 0x4 wave_flags 0 type 1 volume 127 pan 63 pitch -1200 channel 1 length 100 loop 0 inner 0 prev 0 next 0 fade 500\n\
	enable: 0\n\
	wave enabled: flags 0x7 wave_flags 0 type 1 volume 127 pan 63 pitch -1200 channel 1 length 100 loop 0 inner 1 prev 0 next 0 fade 500\n\
	music: 0 1\n\
	add: 0 0\n\
	type: 8\n\
	music mixer_add: 0\n\
	music: flags 0 wave_flags 0 type 8 volume 127 pan 0 pitch 0 channel 0 length 0 loop 0 inner 0 prev 0 next 0 fade 1000\n\
	queue: 0 busy 0\n\
	music volume: 0\n\
	music volume: flags 0 wave_flags 0 type 8 volume 127 pan 0 pitch 0 channel 0 length 0 loop 0 inner 0 prev 0 next 0 fade 1000\n\
	clear: 0\n\
	remove: 0\n\
	delete music: 0\n\
	deleted: channel 1 enabled 1 paused 0 volume 64 count 0\n\
	stream new: flags 0x8 wave_flags 0x1 type 0 volume 127 pan 0 pitch 0 channel 0 length 0 loop 0 inner 0 prev 0 next 0 fade 1000\n\
	stream load: 0\n\
	stream loaded: flags 0xb wave_flags 0x1 type 0 volume 127 pan 0 pitch 0 channel 0 length 0 loop 0 inner 1 prev 0 next 0 fade 1000\n\
	stream play: 0 volume 0\n\
	stream volume: flags 0xb wave_flags 0x1 type 0 volume 90 pan 0 pitch 0 channel 0 length 0 loop 0 inner 1 prev 0 next 0 fade 1000\n\
	stream unload: 0\n\
	stream unloaded: flags 0x8 wave_flags 0x1 type 0 volume 90 pan 0 pitch 0 channel 0 length 0 loop 0 inner 0 prev 0 next 0 fade 1000\n\
	stream reload: 0\n\
	shutdown: 0\n\
	stream shut: flags 0x9 wave_flags 0x1 type 0 volume 90 pan 0 pitch 0 channel 0 length 0 loop 0 inner 0 prev 0 next 0 fade 1000\n\
	shutdown again: 1\n";

	#[test]
	fn layouts() {
		assert_eq!(civ3_base::original_offset!(SoundProxy, "inner"), 0x40);
		// folded_methods' method_dword_at_0x48 and _0x4c.
		assert_eq!(civ3_base::original_offset!(SoundProxy, "previous"), 0x48);
		assert_eq!(civ3_base::original_offset!(SoundProxy, "next"), 0x4c);
		assert_eq!(SoundProxy::LAYOUT.size, 0x6c);
		assert_eq!(SoundMember::LAYOUT.size, 12);
		assert_eq!(civ3_base::original_offset!(SoundChannel, "vtable"), 0x08);
		assert_eq!(SoundChannel::LAYOUT.size, 0x1c);
		assert_eq!(civ3_base::original_offset!(SoundDevice, "device"), 0x14);
		assert_eq!(civ3_base::original_offset!(SoundDevice, "channels"), 0x24);
	}
}
