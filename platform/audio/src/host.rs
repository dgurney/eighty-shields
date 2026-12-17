//! The engine as the game's thread reaches it, and the mixer's output on
//! the host.

use std::cell::RefCell;
use std::collections::HashSet;
use std::sync::{LazyLock, Mutex};

use civ3_core::{clock, profile, rounds};
use slotmap::{Key, KeyData};

use crate::amb_file::AmbCache;
use crate::assets::WaveCache;
use crate::engine::{Call, Engine, Op, Prepared, Reply, SoundId, kind_name};
use crate::output::{self, Dump, VirtualClock};
use crate::sound::{ControlValues, Device, Kind};
use crate::{BLOCK_FRAMES, Level, log, result};

static SOUND: LazyLock<Mutex<Engine>> = LazyLock::new(|| Mutex::new(Engine::default()));
static DUMP: Mutex<Option<Dump>> = Mutex::new(None);
static VIRTUAL: Mutex<Option<VirtualClock>> = Mutex::new(None);

thread_local! {
	static ASSETS: RefCell<(WaveCache, AmbCache)> = RefCell::default();
	static REPORTED: RefCell<HashSet<(Kind, Op)>> = RefCell::default();
}

// Collect finished sequences and free released sounds around each of the
// game thread's calls.
fn on_game_thread<T>(call: impl FnOnce(&mut Engine) -> T) -> T {
	let mut engine = SOUND.lock().unwrap();
	engine.collect();
	let reply = call(&mut engine);
	engine.finish_releases();
	reply
}

pub(crate) fn create_sound(
	filename: Option<&[u8]>,
	kind: u32,
	values: &mut ControlValues,
) -> Result<(u64, Kind), u32> {
	rounds::effect("sound");
	on_game_thread(|engine| {
		let (id, kind) = engine.create(filename, kind, values)?;
		Ok((id.data().as_ffi(), kind))
	})
}

pub(crate) fn sound_call(
	id: u64,
	kind: Kind,
	call: Call,
	filename: &[u8],
	track: &mut dyn FnMut(u32) -> Option<Vec<u8>>,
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
					| Op::Unload
					| Op::Play
					| Op::Stop
					| Op::SetVolume
					| Op::SetPan
					| Op::SetPitch
					| Op::SetLoop
					| Op::SetStartDelay
					| Op::SetFlags
					| Op::SetFadeTime
					| Op::SetFadeUpTime
					| Op::StartFade
					| Op::Fade
					| Op::QueueTrack
					| Op::SetMusicVolume
			) {
		rounds::effect("sound");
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
			let check = on_game_thread(|engine| engine.check_track(id, a));
			if check != result::OK {
				return check;
			}
			let Some(path) = track(a) else {
				return result::EMPTY_SLOT;
			};
			let data = ASSETS.with_borrow_mut(|(waves, _)| waves.load(&path));
			Prepared::Track(path, data)
		}
		_ => Prepared::None,
	};

	let reply = on_game_thread(|engine| engine.call(id, kind, &call, prepared, values));
	let reply = if let Reply::Reload(path) = reply {
		let wave = ASSETS.with_borrow_mut(|(waves, _)| waves.load(&path));
		on_game_thread(|engine| engine.call(id, kind, &call, Prepared::Wave(wave), values))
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

pub(crate) fn start_timer(flags: u32) {
	rounds::effect("sound");
	on_game_thread(|engine| engine.start_timer(flags));
}

pub(crate) fn stop_timer() {
	rounds::effect("sound");
	on_game_thread(|engine| engine.stop_timer());
}

pub(crate) fn create_device(device: Device) -> u32 {
	rounds::effect("sound");
	on_game_thread(|engine| engine.create_device(device))
}

pub(crate) fn initialize_device(device: Device) -> u32 {
	rounds::effect("sound");
	if device == Device::Wave && !open_output() {
		return crate::sound::NO_DEVICE;
	}
	on_game_thread(|engine| engine.initialize_device(device))
}

pub(crate) fn shutdown_device(device: Device) {
	rounds::effect("sound");
	on_game_thread(|engine| engine.shutdown_device(device));
	if device == Device::Wave {
		output::close();
	}
}

pub(crate) fn delete_device(device: Device) {
	if !on_game_thread(|engine| engine.delete_device(device)) {
		return;
	}
	rounds::effect("sound");
	if device == Device::Wave {
		output::close();
	}
}

// The wave device's output: the host's audio device, pulled by SDL, or in
// deterministic mode the virtual clock, which plays what it renders only
// while a session is watched.
fn open_output() -> bool {
	if output::is_open() || VIRTUAL.lock().unwrap().is_some() {
		return true;
	}
	let deterministic = prepare_output();
	if deterministic && !clock::watching() {
		return true;
	}
	match output::open(!deterministic) {
		Ok(()) => true,
		Err(error) => {
			log(
				Level::Error,
				format_args!(
					"sound: cannot open the audio device ({error}); the game runs without sound"
				),
			);
			deterministic
		}
	}
}

fn prepare_output() -> bool {
	let deterministic = clock::deterministic();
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
		*VIRTUAL.lock().unwrap() = Some(VirtualClock::new(clock::now_us()));
		log(
			Level::Info,
			format_args!("sound: driven by the virtual clock"),
		);
	}
	deterministic
}

pub(crate) fn advance_virtual_time() {
	if !clock::deterministic() {
		return;
	}
	let _measured = profile::Span::new(profile::Phase::Audio);
	let now_us = clock::now_us();
	let watch = clock::watching();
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
			output::queue_virtual(output);
		}
	}
}

pub(crate) fn render(output: &mut [f32]) {
	{
		let mut engine = SOUND.lock().unwrap();
		engine.render(output);
		engine.finish_releases();
	}
	if crate::focus_muted() {
		output.fill(0.0);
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
