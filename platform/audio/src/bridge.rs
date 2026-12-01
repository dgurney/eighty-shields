use std::cell::RefCell;
use std::collections::{HashMap, HashSet};
use std::fmt;
use std::mem;
#[cfg(not(test))]
use std::path::PathBuf;
use std::sync::{LazyLock, Mutex};
use std::time::Duration;

use cxx::UniquePtr;
use slotmap::{Key, KeyData};

use crate::amb_file::AmbCache;
use crate::assets::WaveCache;
use crate::engine::{Engine, Prepared, Reply, SoundId, kind_name};
use crate::output::{Dump, OpenError, PlaybackOpener, VirtualClock};
use crate::{BLOCK_FRAMES, Level, result};

use ffi::{
	Call, ControlValues, ControlsOwner, CreatedSound, Device, Kind, Op, PlaybackOpen,
	PlaybackRequest, PlaybackResult,
};

#[cxx::bridge(namespace = "platform::host::snd::bridge")]
pub(crate) mod ffi {
	#[derive(Clone, Copy, Default)]
	struct ControlValues {
		volume: i32,
		pan: i32,
		pitch: i32,
		loop_count: u32,
		delay: u32,
		fade_time: u32,
		channel: u32,
		flags: u32,
		sound_type: u32,
		wave_flags: u32,
	}

	struct TrackName {
		present: bool,
		path: Vec<u8>,
	}

	#[derive(Hash)]
	enum Kind {
		Wave = 1,
		Amb = 5,
		Playlist = 8,
	}

	#[derive(Debug, Hash)]
	enum Op {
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

	struct Call {
		op: Op,
		a: u32,
		b: u32,
		c: u32,
	}

	#[namespace = "platform::audio"]
	#[repr(i32)]
	enum Device {
		#[cxx_name = "none"]
		None,
		#[cxx_name = "wave"]
		Wave,
		#[cxx_name = "midi"]
		Midi,
		#[cxx_name = "input"]
		Input,
	}

	struct CreatedSound {
		error: u32,
		id: u64,
		kind: Kind,
	}

	struct PlaybackOpen {
		result: UniquePtr<PlaybackResult>,
		error: String,
		timed_out: bool,
	}

	enum LogLevel {
		Trace,
		Debug,
		Info,
		Warn,
		Error,
	}

	// SAFETY: slices borrow their data for the duration of a call. Path and
	// controls callbacks run on the game thread. SDL opens the device on a
	// worker and leaves it paused until its new owner resumes the stream.
	unsafe extern "C++" {
		include!("audio/native.h");
		#[namespace = "platform::audio"]
		type Device;
		type ControlsOwner;
		type PlaybackRequest;
		type PlaybackResult;

		fn track(self: &ControlsOwner, index: u32) -> TrackName;
		#[allow(dead_code)]
		fn host_path(path: &[u8]) -> Vec<u8>;
		#[allow(dead_code)]
		fn guest_absolute(path: &[u8]) -> Vec<u8>;
		fn sound_effect();
		fn log_enabled(level: LogLevel) -> bool;
		fn log_message(level: LogLevel, message: &str);
		fn open_sdl_playback(request: UniquePtr<PlaybackRequest>) -> UniquePtr<PlaybackResult>;
		fn queue_virtual(samples: &[f32]);
	}

	extern "Rust" {
		fn create_sound(
			owner: UniquePtr<ControlsOwner>,
			filename: &[u8],
			has_name: bool,
			kind: u32,
			values: &mut ControlValues,
		) -> CreatedSound;
		fn sound_call(
			id: u64,
			kind: Kind,
			call: Call,
			filename: &[u8],
			owner: &ControlsOwner,
			values: &mut ControlValues,
		) -> u32;
		fn start_timer(flags: u32);
		fn stop_timer();
		fn create_device(device: Device) -> u32;
		fn initialize_device(device: Device) -> u32;
		fn shutdown_device(device: Device);
		fn delete_device(device: Device) -> bool;

		fn open_playback(request: UniquePtr<PlaybackRequest>) -> PlaybackOpen;
		fn output_is_virtual() -> bool;
		fn prepare_output(deterministic: bool, now_us: u64);
		fn advance_virtual_time(now_us: u64, watch: bool);
		fn render(output: &mut [f32]);
	}
}

// SAFETY: moving the opaque shared owner transfers its obligation to keep
// the game object alive. Render only moves it to the retirement queue.
// Game-thread calls drain that queue outside the mixer lock.
unsafe impl Send for ControlsOwner {}
// SAFETY: the request's callback and userdata are carried to SDL, which
// opens the stream paused. A result owns that still-paused stream outright.
// Either thread may destroy it through SDL without running the callback.
unsafe impl Send for PlaybackRequest {}
unsafe impl Send for PlaybackResult {}

#[derive(Default)]
struct Host {
	engine: Engine,
	owners: HashMap<SoundId, UniquePtr<ControlsOwner>>,
	retired: Vec<UniquePtr<ControlsOwner>>,
}

impl Host {
	fn retire(&mut self) {
		self.engine.finish_releases(|id| {
			if let Some(owner) = self.owners.remove(&id) {
				self.retired.push(owner);
			}
		});
	}
}

static SOUND: LazyLock<Mutex<Host>> = LazyLock::new(|| Mutex::new(Host::default()));
static DUMP: Mutex<Option<Dump>> = Mutex::new(None);
static VIRTUAL: Mutex<Option<VirtualClock>> = Mutex::new(None);

thread_local! {
	static ASSETS: RefCell<(WaveCache, AmbCache)> = RefCell::default();
	static REPORTED: RefCell<HashSet<(Kind, Op)>> = RefCell::default();
}

// Collect and release game owners only on the game thread. The active call
// also holds a C++ owner so collecting cannot free the object making it.
fn on_game_thread<T>(call: impl FnOnce(&mut Host) -> T) -> T {
	let mut host = SOUND.lock().unwrap();
	host.engine.collect();
	let reply = call(&mut host);
	host.retire();
	let retired = mem::take(&mut host.retired);
	drop(host);
	drop(retired);
	reply
}

fn create_sound(
	owner: UniquePtr<ControlsOwner>,
	filename: &[u8],
	has_name: bool,
	kind: u32,
	values: &mut ControlValues,
) -> CreatedSound {
	ffi::sound_effect();
	on_game_thread(|host| {
		match host
			.engine
			.create(has_name.then_some(filename), kind, values)
		{
			Ok((id, kind)) => {
				host.owners.insert(id, owner);
				CreatedSound {
					error: result::OK,
					id: id.data().as_ffi(),
					kind,
				}
			}
			Err(error) => CreatedSound {
				error,
				id: 0,
				kind: Kind::Wave,
			},
		}
	})
}

fn sound_call(
	id: u64,
	kind: Kind,
	call: Call,
	filename: &[u8],
	owner: &ControlsOwner,
	values: &mut ControlValues,
) -> u32 {
	let Call { op, a, .. } = call;
	if let Some(status) = immediate(kind, op) {
		return status;
	}
	if op == Op::Destroy
		|| kind != Kind::Amb
			&& matches!(
				op,
				Op::Load
					| Op::Unload | Op::Play
					| Op::Stop | Op::SetVolume
					| Op::SetPan | Op::SetPitch
					| Op::SetLoop | Op::SetStartDelay
					| Op::SetFlags | Op::SetFadeTime
					| Op::SetFadeUpTime
					| Op::StartFade | Op::Fade
					| Op::QueueTrack
					| Op::SetMusicVolume
			) {
		ffi::sound_effect();
	}

	let id = SoundId::from(KeyData::from_ffi(id));
	let prepared = match (kind, op) {
		(Kind::Wave, Op::Load) => {
			Prepared::Wave(ASSETS.with_borrow_mut(|(waves, _)| waves.load(filename)))
		}
		(Kind::Amb, Op::Load) => Prepared::Amb(ASSETS.with_borrow_mut(|(waves, amb)| {
			amb.prepare(waves, filename, values.wave_flags & 1 != 0)
		})),
		(Kind::Playlist, Op::QueueTrack) => {
			let check = on_game_thread(|host| host.engine.check_track(id, a));
			if check != result::OK {
				return check;
			}
			let track = owner.track(a);
			if !track.present {
				return result::EMPTY_SLOT;
			}
			let data = ASSETS.with_borrow_mut(|(waves, _)| waves.load(&track.path));
			Prepared::Track(track.path, data)
		}
		_ => Prepared::None,
	};

	let reply = on_game_thread(|host| host.engine.call(id, kind, &call, prepared, values));
	let reply = if let Reply::Reload(path) = reply {
		let wave = ASSETS.with_borrow_mut(|(waves, _)| waves.load(&path));
		on_game_thread(|host| {
			host.engine
				.call(id, kind, &call, Prepared::Wave(wave), values)
		})
	} else {
		reply
	};
	let Reply::Done(status) = reply else {
		unreachable!()
	};
	match (kind, op) {
		(Kind::Amb | Kind::Wave, Op::Load) => log(
			Level::Debug,
			format_args!(
				"sound: {} load {} -> {status:#x}",
				kind_name(kind),
				String::from_utf8_lossy(filename)
			),
		),
		(
			Kind::Wave | Kind::Playlist,
			Op::Play
			| Op::Stop
			| Op::Unload
			| Op::SetFlags
			| Op::StartFade
			| Op::Fade
			| Op::QueueTrack,
		) => log(
			Level::Debug,
			format_args!("sound: {} {op:?} -> {status:#x}", kind_name(kind)),
		),
		_ => {}
	}
	status
}

fn immediate(kind: Kind, op: Op) -> Option<u32> {
	let (status, stub) = match (kind, op) {
		(Kind::Wave, Op::SetFrequency)
		| (Kind::Playlist, Op::IsLooping | Op::Flags)
		| (Kind::Amb, Op::Flags | Op::Fade) => return Some(0),
		(Kind::Playlist | Kind::Amb, Op::SetFlags) => return Some(result::UNSUPPORTED),
		(Kind::Wave, Op::LoadFromStream) => (0, Some(33)),
		(Kind::Amb, Op::SetFadeTime) => (0, Some(1)),
		(Kind::Amb | Kind::Wave, Op::QueueTrack | Op::IsBusy | Op::SetMusicVolume)
		| (
			Kind::Amb | Kind::Playlist,
			Op::LoadFromStream | Op::LengthMs | Op::SetPitch | Op::SetFrequency,
		)
		| (Kind::Playlist | Kind::Wave, Op::SetFrame) => (result::UNSUPPORTED, None),
		_ => return None,
	};
	if REPORTED.with_borrow_mut(|seen| seen.insert((kind, op))) {
		if let Some(slot) = stub {
			log(
				Level::Warn,
				format_args!("sound: {} slot {slot} called", kind_name(kind)),
			);
		} else {
			log(
				Level::Error,
				format_args!(
					"sound: {op:?} called on a {}, which has no such method",
					kind_name(kind)
				),
			);
		}
	}
	Some(status)
}

fn start_timer(flags: u32) {
	on_game_thread(|host| host.engine.start_timer(flags));
}

fn stop_timer() {
	on_game_thread(|host| host.engine.stop_timer());
}

fn create_device(device: Device) -> u32 {
	on_game_thread(|host| host.engine.create_device(device))
}

fn initialize_device(device: Device) -> u32 {
	on_game_thread(|host| host.engine.initialize_device(device))
}

fn shutdown_device(device: Device) {
	on_game_thread(|host| host.engine.shutdown_device(device));
}

fn delete_device(device: Device) -> bool {
	on_game_thread(|host| host.engine.delete_device(device))
}

#[cfg(not(test))]
pub(crate) fn resolve_path(path: &[u8]) -> Option<PathBuf> {
	let host = ffi::host_path(path);
	if host.is_empty() {
		return None;
	}
	#[cfg(unix)]
	{
		use std::os::unix::ffi::OsStringExt;
		Some(std::ffi::OsString::from_vec(host).into())
	}
	#[cfg(not(unix))]
	{
		String::from_utf8(host).ok().map(PathBuf::from)
	}
}

#[cfg(not(test))]
pub(crate) fn absolute_path(path: &[u8]) -> Vec<u8> {
	ffi::guest_absolute(path)
}

pub(crate) fn log(level: Level, message: fmt::Arguments<'_>) {
	let level = match level {
		Level::Trace => ffi::LogLevel::Trace,
		Level::Debug => ffi::LogLevel::Debug,
		Level::Info => ffi::LogLevel::Info,
		Level::Warn => ffi::LogLevel::Warn,
		Level::Error => ffi::LogLevel::Error,
	};
	if ffi::log_enabled(level) {
		ffi::log_message(level, &message.to_string());
	}
}

fn open_playback(request: UniquePtr<PlaybackRequest>) -> PlaybackOpen {
	static OPENER: LazyLock<PlaybackOpener> = LazyLock::new(PlaybackOpener::default);
	// A PipeWire sink held by another program can wait indefinitely.
	let status = OPENER.open(
		Duration::from_secs(2),
		move || ffi::open_sdl_playback(request),
		|| {
			log(
				Level::Info,
				format_args!("audio: the playback device finished opening after the timeout"),
			);
		},
	);
	match status {
		Ok(result) => PlaybackOpen {
			result,
			error: String::new(),
			timed_out: false,
		},
		Err(error) => {
			let text = match error {
				OpenError::Busy => "the device is still not ready",
				OpenError::TimedOut => {
					"the device did not start within 2 s; another program may be using it exclusively"
				}
				OpenError::Worker => "the playback device worker could not open the device",
			};
			PlaybackOpen {
				result: UniquePtr::null(),
				error: text.into(),
				timed_out: error == OpenError::TimedOut,
			}
		}
	}
}

fn output_is_virtual() -> bool {
	VIRTUAL.lock().unwrap().is_some()
}

fn prepare_output(deterministic: bool, now_us: u64) {
	if let Some(path) = std::env::var_os("CIV3R_AUDIO_DUMP").filter(|p| !p.is_empty()) {
		match Dump::open(path.as_ref()) {
			Ok(dump) => {
				*DUMP.lock().unwrap() = Some(dump);
				log(
					Level::Info,
					format_args!(
						"sound: writing the mixed output to {}",
						path.to_string_lossy()
					),
				);
			}
			Err(error) => log(
				Level::Warn,
				format_args!("sound: cannot write {} ({error})", path.to_string_lossy()),
			),
		}
	}
	if deterministic {
		*VIRTUAL.lock().unwrap() = Some(VirtualClock::new(now_us));
		log(
			Level::Info,
			format_args!("sound: driven by the virtual clock"),
		);
	}
}

fn advance_virtual_time(now_us: u64, watch: bool) {
	let mut virtual_time = VIRTUAL.lock().unwrap();
	let Some(clock) = virtual_time.as_mut() else {
		return;
	};
	let mut buffer = [0.0; BLOCK_FRAMES * 2];
	loop {
		let frames = clock.next_block(now_us);
		if frames == 0 {
			break;
		}
		let output = &mut buffer[..frames * 2];
		render(output);
		if watch {
			ffi::queue_virtual(output);
		}
	}
}

fn render(output: &mut [f32]) {
	{
		let mut host = SOUND.lock().unwrap();
		host.engine.render(output);
		host.retire();
	}
	let mut dump = DUMP.lock().unwrap();
	if let Some(file) = dump.as_mut()
		&& let Err(error) = file.write(output)
	{
		log(
			Level::Warn,
			format_args!("sound: audio dump write failed ({error})"),
		);
		*dump = None;
	}
}
