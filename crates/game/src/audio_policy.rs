//! Music selection, interface sounds, and static sound lifetimes. The
//! window system's sound hooks (`sound_set_up`) are the interface's.
//!
//! The file's globals are the game state's (`map_music_previous` to
//! `ok_click_pitch`); its tables of tracks and file names, writable globals
//! of the original's that nothing writes, are constants here.

use civ3_base::FixedString;
use civ3_base::crt::streams::{at_eof, fgets, fopen};
use civ3_base::string;
use civ3_base::x86::ftol;
use civ3_engine::audio::{
	Sound, SoundDevice, SoundDevicePlace, SoundPlaylist, SoundPlaylistProxy, SoundProxy, SoundRef,
	SoundWave, sound_object_create,
};
use civ3_engine::files::{string_strip_newline, string_trim};
use civ3_engine::state::EngineState;

use crate::audio::AudioEvent;
use crate::game_statics::{Destroyer, at_exit};
use crate::install;
use crate::prefs;
use crate::scenario::Scenario;
use crate::state::{Cx, GameState};

string!(str_music_list = b"text\\music.txt");
string!(str_read = b"r");
string!(str_main_volume = b"Main Volume");
string!(str_music_volume = b"Music Volume");
string!(str_sfx_volume = b"SFX Volume");

const wave: SoundDevicePlace = SoundDevicePlace::Wave;

/// map_music_culture_order (0x0072aea0), by era: the culture groups' order
/// of the full tracks.
const map_music_culture_order: [[i32; 5]; 4] = [
	[3, 2, 4, 0, 1],
	[3, 1, 4, 2, 0],
	[3, 2, 4, 0, 1],
	[3, 2, 0, 1, 4],
];

/// map_music_names (0x0072aef0), by era and culture group: a track's name
/// and its introductions (MusicTrack's fields).
const map_music_names: [[(&[u8], i32); 5]; 4] = [
	[
		(b"Ancient\\AncNA", 7),
		(b"Ancient\\AncEC", 9),
		(b"Ancient\\AncGR", 9),
		(b"Ancient\\AncME", 10),
		(b"Ancient\\AncOR", 5),
	],
	[
		(b"Middle Ages\\MidNA", 0),
		(b"Middle Ages\\MidEC", 0),
		(b"Middle Ages\\MidGR", 0),
		(b"Middle Ages\\MidME", 0),
		(b"Middle Ages\\MidOR", 0),
	],
	[
		(b"IndModern\\IndME", 0),
		(b"IndModern\\IndEC", 0),
		(b"IndModern\\IndGR", 0),
		(b"IndModern\\IndME", 0),
		(b"IndModern\\IndOR", 0),
	],
	[
		(b"IndModern\\Techno Mix", 0),
		(b"Misc\\Nightengale", 0),
		(b"IndModern\\Stars", 0),
		(b"Misc\\Modern", 0),
		(b"IndModern\\Smash", 0),
	],
];

/// map_music_fantasy_names (0x0072b120), by culture group.
const map_music_fantasy_names: [(&[u8], i32); 5] = [
	(b"Fantasy\\Fantasy Mix", 0),
	(b"Middle Ages\\MidEC", 0),
	(b"Middle Ages\\MidGR", 0),
	(b"Fantasy\\Fantasy 2 Mix", 0),
	(b"Middle Ages\\MidOR", 0),
];

/// interface_sound_filenames (0x0072b61c): the interface sounds' files, at
/// the offsets interface_sound_load reads them from.
const interface_sound_filenames: &[u8] = b"\
	Sounds\\Era Change.wav\0\0\0\
	Sounds\\Enslave Ship.wav\0\
	Sounds\\Enslave Unit.wav\0\
	Sounds\\Boo.wav\0\0\
	Sounds\\Sacrifice_Gulp.wav\0\0\0\
	Sounds\\Sacrifice.wav\0\0\0\0\
	Sounds\\Tick2.wav\0\0\0\0\
	Sounds\\Ambience Sfx\\Woodlark.wav\0\0\0\0\
	Sounds\\Ambience Sfx\\wolf1.wav\0\0\0\
	Sounds\\Ambience Sfx\\Skylark.wav\0\
	Sounds\\Ambience Sfx\\Oriole.wav\0\0\
	Sounds\\Ambience Sfx\\Meadowlark.wav\0\0\
	Sounds\\Ambience Sfx\\Hawk.wav\0\0\0\0\
	Sounds\\Ambience Sfx\\Eagle.wav\0\0\0\
	Sounds\\military.wav\0\
	Sounds\\Ambience Sfx\\Cricket.wav\0\
	Sounds\\QualeWarriorDeath.wav\0\0\0\0\
	Sounds\\QualeWarriorVictory.wav\0\0\
	Sounds\\QualeWarriorSmash.wav\0\0\0\0\
	Sounds\\QualeWarriorScratch.wav\0\0\
	Sounds\\QualeLight2.wav\0\0\
	Sounds\\QualeLight.wav\0\0\0\
	Sounds\\Wonder.wav\0\0\0\
	Sounds\\Cool.wav\0\
	Sounds\\Barbarian Raid.wav\0\0\0\
	Sounds\\Buzzer.wav\0\0\0\
	Sounds\\SpaceSelect.wav\0\0\
	Sounds\\SpaceLaunch.wav\0\0\
	Sounds\\SpaceFadeOut.wav\0\
	Sounds\\SpaceFadeIn.wav\0\0\
	Sounds\\SliderUp.wav\0\
	Sounds\\SliderDown.wav\0\0\0\
	Sounds\\SelectText.wav\0\0\0\
	Sounds\\SelectImprovement.wav\0\0\0\0\
	Sounds\\SelectCulture.wav\0\0\0\0\
	Sounds\\Select2.wav\0\0\
	Sounds\\Select.wav\0\0\0\
	Sounds\\Ring2.wav\0\0\0\0\
	Sounds\\PopupInfo.wav\0\0\0\0\
	Sounds\\PopupConsole.wav\0\
	Sounds\\PopupAdvisor.wav\0\
	Sounds\\PaperTurn.wav\0\0\0\0\
	Sounds\\Mouseover1.wav\0\0\0\
	Sounds\\MorphText.wav\0\0\0\0\
	Sounds\\MorphBuilding.wav\0\0\0\0\
	Sounds\\City Fortress.wav\0\0\0\0\
	Sounds\\LoveTheKing.wav\0\0\
	Sounds\\Grid.wav\0\
	Sounds\\EnterTurn.wav\0\0\0\0\
	Sounds\\Check.wav\0\0\0\0\
	Sounds\\Button1.wav\0\0\
	Sounds\\Arrows.wav\0\0\0\
	Sounds\\resources.wav\0\0\0\0\
	Sounds\\Window Up.wav\0\0\0\0\
	Sounds\\Window Dwn.wav\0\0\0\
	Sounds\\City View.wav\0\0\0\0\
	Sounds\\BagOMoney.wav\0\0\0\0\
	Sounds\\WhatToBuild.wav\0\0\
	Sounds\\Green Button.wav\0\
	Sounds\\Hut.wav\0\0\
	Sounds\\MiniMap.wav\0\0\
	Sounds\\ButtonCancelX .wav\0\0\0\
	Sounds\\Button OK.wav\0\0\0";

/// The interface sounds by the offset of their file's name. The last voices
/// were added between the original effect indices.
const interface_sound_files: [(u32, u32); 63] = [
	(0, 0x608),
	(1, 0x5ec),
	(2, 0x5d8),
	(3, 0x5c8),
	(4, 0x5b0),
	(5, 0x598),
	(6, 0x580),
	(7, 0x568),
	(8, 0x550),
	(9, 0x538),
	(10, 0x520),
	(11, 0x50c),
	(12, 0x4f8),
	(13, 0x4e4),
	(14, 0x4cc),
	(15, 0x4bc),
	(16, 0x4a4),
	(17, 0x488),
	(18, 0x46c),
	(19, 0x454),
	(20, 0x43c),
	(21, 0x424),
	(22, 0x40c),
	(23, 0x3f4),
	(24, 0x3dc),
	(25, 0x3c8),
	(26, 0x3b4),
	(27, 0x3a0),
	(28, 0x384),
	(29, 0x364),
	(30, 0x34c),
	(31, 0x334),
	(32, 0x320),
	(33, 0x308),
	(34, 0x2f0),
	(35, 0x2d8),
	(36, 0x2c0),
	(37, 0x2ac),
	(38, 0x290),
	(39, 0x280),
	(40, 0x26c),
	(41, 0x254),
	(42, 0x23c),
	(43, 0x21c),
	(44, 0x1fc),
	(45, 0x1dc),
	(46, 0x1bc),
	(55, 0x19c),
	(47, 0x188),
	(61, 0x168),
	(57, 0x148),
	(58, 0x124),
	(59, 0x104),
	(60, 0xe4),
	(56, 0xc4),
	(62, 0xa0),
	(48, 0x8c),
	(49, 0x74),
	(51, 0x58),
	(50, 0x48),
	(52, 0x30),
	(53, 0x18),
	(54, 0),
];

fn resolve_sound(cx: &mut Cx<'_>, name: &[u8], fatal: bool) -> Vec<u8> {
	Scenario::resolve(cx, name, fatal).to_vec()
}

fn stop_map_music(cx: &mut Cx<'_>) {
	if let Some(music) = cx.gs.map_music {
		SoundDevice::mixer_remove(cx.es, wave, Some(music));
		SoundPlaylist::clear(cx.es, music);
		SoundProxy::delete_object(cx.es, music);
	}
	cx.gs.map_music = None;
}

fn playlist(gs: &GameState) -> SoundRef {
	gs.map_music.expect("the map music made before its tracks")
}

pub fn map_music_custom(cx: &mut Cx<'_>, cd: bool, prefix: &[u8]) -> u32 {
	let mut line = FixedString::<0x104>::new();
	// The original's path is MAX_PATH bytes, which "sounds\\build\\" and a
	// line of music.txt past 0xf6 bytes overrun; this one holds both.
	let mut path = FixedString::<{ b"sounds\\build\\".len() + 0x104 }>::new();
	line.data_mut()[0] = 0;
	path.data_mut()[0] = 0;
	let file = resolve_sound(cx, str_music_list.get(), false);
	if civ3_io::file::attributes(civ3_base::text::until_nul(&file)).is_err() {
		return 0;
	}
	if let Some(mut stream) = fopen(&file, str_read.get()) {
		while !at_eof(&stream) {
			if !fgets(line.data_mut(), 0x104, &mut stream) {
				continue;
			}
			string_strip_newline(line.data_mut());
			string_trim(line.data_mut());
			if line.data()[0] == 0 {
				continue;
			}
			cx.gs.map_music_custom_tracks += 1;
			let mut track_name = civ3_base::text::cstr::view(prefix).to_vec();
			track_name.extend_from_slice(b"sounds\\build\\");
			track_name.extend_from_slice(line.view());
			path.assign(&track_name);
			let track = if cd {
				path.view().to_vec()
			} else {
				resolve_sound(cx, path.view(), true)
			};
			let music = playlist(cx.gs);
			SoundPlaylist::add(cx.es, music, &track);
		}
		// The original leaves this stream open, including its successful
		// path.
		std::mem::forget(stream);
	}
	1
}

pub fn initialize_map_music(cx: &mut Cx<'_>, player: u32, era: u32, introduction: u8) -> u32 {
	let mut path_storage = FixedString::<0x104>::new();
	cx.gs.map_music_changed = 0;
	cx.gs.map_music_custom_tracks = 0;
	cx.gs.map_music_custom_previous = 0;
	cx.gs.map_music_poll_count = 0;
	install::min_install();
	let mut result = 0;
	if let Some(old) = cx.gs.map_music {
		SoundDevice::mixer_remove(cx.es, wave, Some(old));
		cx.gs.map_music_previous = Some(old);
		result = Sound::start_fade(cx.es, old);
		cx.gs.map_music_previous_track = -1;
		cx.gs.map_music = None;
	}
	if cx.gs.game.preferences & 8 == 0 {
		return result;
	}
	result = sound_object_create(cx.es, &mut cx.gs.map_music, None, 8);
	if result != 0 {
		return result;
	}
	if cx.gs.map_music_era == 0xffff_ffff {
		cx.gs.map_music_scenario.data_mut()[0] = 0;
	}
	cx.gs.map_music_era = era;
	let custom = cx.gs.scenario.game_setup.unknown_1a72 != 0
		&& cx.gs.map_music_scenario.view() != cx.gs.scenario.version.title.view()
		&& map_music_custom(cx, false, b"") as u8 != 0;
	if custom {
		cx.gs.map_music_track_count = 0;
	} else {
		let race = cx.gs.players[player as usize].race;
		let culture = crate::state::scenario::civilization(cx.gs, race).culture_group;
		let fantasy = cx.gs.scenario.game_setup.fantasy_mode == 1;
		// An era past the tables' four, or a culture group outside their
		// five, which only an edited scenario gives, has no track of its
		// own, where the original reads past the tables.
		let track_at = |i: i32| -> Option<(&'static [u8], i32)> {
			let i = usize::try_from(i).ok()?;
			if fantasy {
				map_music_fantasy_names.get(i).copied()
			} else {
				map_music_names.get(era as usize)?.get(i).copied()
			}
		};
		let order_row = map_music_culture_order.get(era as usize);
		match (track_at(culture), order_row) {
			(Some((own_name, own_introductions)), Some(order_row))
				if order_row.contains(&culture) =>
			{
				let introductions = if introduction != 0 && !fantasy {
					own_introductions
				} else {
					0
				};
				cx.gs.map_music_track_count = introductions;
				let mut own = b"sounds\\build\\".to_vec();
				own.extend_from_slice(own_name);
				let mut add_track = |cx: &mut Cx<'_>, name: &[u8]| {
					path_storage.assign(name);
					let file = resolve_sound(cx, path_storage.view(), true);
					let music = playlist(cx.gs);
					SoundPlaylist::add(cx.es, music, &file);
				};
				for i in 0..introductions {
					let mut name = own.clone();
					name.push(b'a' + i as u8);
					name.extend_from_slice(b".wav");
					add_track(cx, &name);
				}
				let mut order = 0usize;
				while order < 5 && order_row[order] != culture {
					order += 1;
				}
				for _ in 0..5 {
					let (track, _) = track_at(order_row[order])
						.expect("the culture order's groups, each of the tables' five");
					let mut name = b"sounds\\build\\".to_vec();
					name.extend_from_slice(track);
					name.extend_from_slice(b"Full.mp3");
					add_track(cx, &name);
					order = (order + 1) % 5;
				}
			}
			_ => cx.gs.map_music_track_count = 0,
		}
	}
	if let Some(music) = cx.gs.map_music {
		SoundPlaylist::queue_track(cx.es, music, 0);
		result = SoundDevice::mixer_add(cx.es, wave, 0, Some(music));
	}
	cx.gs.map_music_previous_track = -1;
	result
}

pub fn play_sound_effect(cx: &mut Cx<'_>, effect: u32) -> u32 {
	let sound = cx.gs.interface_sounds[effect as i32 as usize];
	SoundProxy::wave_play(cx.es, sound)
}

pub fn main_menu_music(cx: &mut Cx<'_>) -> u32 {
	let main = prefs::read_int(cx, str_main_volume.get(), 127, 0);
	let fraction = f64::from(main) * (1.0 / 127.0);
	let music = prefs::read_int(cx, str_music_volume.get(), 127, 0);
	let music_volume = ftol(f64::from(music) * fraction) as u32;
	SoundDevice::mixer_set_volume(cx.es, wave, 0, music_volume);
	let effects = prefs::read_int(cx, str_sfx_volume.get(), 127, 0);
	let sound_volume = ftol(f64::from(effects) * fraction) as u32;
	SoundDevice::mixer_set_volume(cx.es, wave, 1, sound_volume)
}

pub fn map_music_stop(cx: &mut Cx<'_>) -> u32 {
	stop_map_music(cx);
	0
}

pub fn game_cleanup(cx: &mut Cx<'_>) -> u32 {
	SoundProxy::stop(cx.es, cx.gs.menu_music);
	stop_map_music(cx);
	SoundProxy::wave_unload(cx.es, cx.gs.diplomacy_music);
	SoundProxy::stop(cx.es, cx.gs.credits_music)
}

/// 0x00535d80: starts map music, or queues its next track. Game events such
/// as a discovery call it, and so does map_music_poll.
pub fn map_music_next_track(cx: &mut Cx<'_>) -> u32 {
	let Some(music) = cx.gs.map_music else {
		return 0;
	};
	if let Some(previous) = cx.gs.map_music_previous
		&& Sound::is_playing(cx.es, previous) == 0
	{
		SoundDevice::mixer_remove(cx.es, wave, Some(previous));
		SoundPlaylist::clear(cx.es, previous);
		SoundProxy::delete_object(cx.es, previous);
		cx.gs.map_music_previous = None;
	}
	let mut track = cx.gs.map_music_previous_track;
	if track == -1 && cx.gs.map_music_changed == 0 {
		cx.gs.map_music_previous_track = 0;
		return Sound::play(cx.es, music);
	}
	let custom = cx.gs.map_music_custom_tracks;
	let intro = cx.gs.map_music_track_count;
	if custom < 1 {
		let next = if track + 1 == intro + 5 {
			intro
		} else {
			track + 1
		};
		if SoundPlaylist::queue_track(cx.es, music, next as u32) != 0 {
			return 0;
		}
	} else {
		let next = cx.gs.map_music_custom_previous;
		if SoundPlaylist::queue_track(cx.es, music, next) != 0 {
			return 0;
		}
		cx.gs.map_music_custom_previous = if next.wrapping_add(1) == custom as u32 {
			0
		} else {
			next.wrapping_add(1)
		};
	}
	if custom < 1 {
		if track + 1 < intro + 5 {
			cx.gs.map_music_previous_track = track + 1;
		} else {
			track = intro - 1;
			cx.gs.map_music_previous_track = track;
			cx.gs.map_music_changed = u8::from(track == -1);
		}
	}
	0
}

/// 0x00535ea0: called by the turn loop and the main screen. It moves map
/// music on once the introductions have played, or on every tenth call
/// with a custom track list.
pub fn map_music_poll(cx: &mut Cx<'_>) -> u32 {
	let Some(music) = cx.gs.map_music else {
		return 0;
	};
	if SoundPlaylist::is_busy(cx.es, music) != 0 {
		return 0;
	}
	if cx.gs.map_music_custom_tracks < 1 {
		let count = cx.gs.map_music_track_count;
		if count <= cx.gs.map_music_previous_track && count > 0 {
			return map_music_next_track(cx);
		}
	} else {
		let polls = (cx.gs.map_music_poll_count as u32).wrapping_add(1);
		cx.gs.map_music_poll_count = polls as i32;
		if polls as i32 > 9 {
			cx.gs.map_music_poll_count = 0;
			return map_music_next_track(cx);
		}
	}
	0
}

pub fn interface_sound_load(cx: &mut Cx<'_>, system: &mut u16) -> u32 {
	for i in 0..63 {
		let sound = cx.gs.interface_sounds[i];
		SoundDevice::mixer_remove(cx.es, wave, Some(sound));
		SoundProxy::wave_unload(cx.es, sound);
	}
	let volume = cx.gs.new_game.sound_volume as u32;
	for (index, filename) in interface_sound_files {
		let sound = cx.gs.interface_sounds[index as usize];
		let name = civ3_base::text::until_nul(&interface_sound_filenames[filename as usize..]);
		let path = resolve_sound(cx, name, true);
		SoundProxy::wave_open(cx.es, sound, Some(&path), 0);
		SoundProxy::stream_set_volume(cx.es, sound, volume);
		// The original cross-registers the two added voices. Keep the
		// channel membership order even though their loading order
		// differs.
		let registered = match index {
			55 => 47,
			47 => 55,
			other => other,
		};
		let member = cx.gs.interface_sounds[registered as usize];
		SoundDevice::mixer_add(cx.es, wave, 1, Some(member));
	}
	0
}

fn play_unit_sound(gs: &mut GameState, es: &mut EngineState, index: u32) -> u32 {
	if gs.game.preferences & 4 == 0 {
		return 0;
	}
	if SoundProxy::wave_is_playing(es, gs.unit_sounds[gs.current_unit_sound as usize]) != 0 {
		return 0;
	}
	gs.current_unit_sound = index;
	let sound = gs.unit_sounds[index as usize];
	SoundProxy::wave_deferred_load(es, sound);
	SoundProxy::set_frequency(es, sound, 0);
	SoundProxy::wave_play(es, sound)
}

pub fn play_city_sound(cx: &mut Cx<'_>, index: u32) {
	play_unit_sound(cx.gs, cx.es, index);
}

/// The popups' sound hook: the choices' sounds, which it reads as audio
/// events, and whether they are shown, which it ignores.
pub fn unit_sound_event(cx: &mut Cx<'_>, sounds: &[AudioEvent], shown: u32) -> u32 {
	let Some(item) = sounds.first() else {
		return 0;
	};
	let index = item.sound;
	if !(0..5).contains(&index) || item.enabled == 0 {
		return 0;
	}
	play_unit_sound(cx.gs, cx.es, index as u32)
}

pub fn ok_click_sound_play(cx: &mut Cx<'_>) -> u32 {
	let mut pitch = cx.gs.ok_click_pitch;
	SoundProxy::set_pitch(cx.es, cx.gs.ok_click_sound, pitch as u32);
	let result = SoundProxy::wave_play(cx.es, cx.gs.ok_click_sound);
	pitch += if pitch >= 0 { -300 } else { 200 };
	if pitch <= -1200 || pitch >= 1200 {
		pitch = 0;
	}
	cx.gs.ok_click_pitch = pitch;
	result
}

pub fn button_hover_sound_play(cx: &mut Cx<'_>) -> u32 {
	SoundProxy::wave_play(cx.es, cx.gs.button_hover_sound)
}

// The game's statics of waves whose storage is a proxy's (the shared
// globals'), which a wave fills without adding to: each made where its
// static constructor runs, its destructor given to the game's exit list,
// and an array's made in order and ended from the last, as the C runtime's
// iterators do.

fn make_wave(es: &mut EngineState, storage: SoundRef) {
	es.sounds[storage] = Sound::Proxy(SoundWave::new());
}

fn end_waves(es: &mut EngineState, sounds: &[SoundRef]) {
	for &sound in sounds.iter().rev() {
		Sound::destruct(es, sound);
	}
}

pub fn unused_playlist_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	es.sounds[gs.unused_playlist_proxy] = Sound::PlaylistProxy(SoundPlaylistProxy::new());
	at_exit(gs, Destroyer::unused_playlist_destroy)
}

pub fn unused_playlist_destroy(gs: &GameState, es: &mut EngineState) {
	Sound::destruct(es, gs.unused_playlist_proxy);
}

pub fn menu_sound_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	make_wave(es, gs.menu_music);
	at_exit(gs, Destroyer::menu_sound_destroy)
}

pub fn menu_sound_destroy(gs: &GameState, es: &mut EngineState) {
	Sound::destruct(es, gs.menu_music);
}

pub fn credits_sound_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	make_wave(es, gs.credits_music);
	at_exit(gs, Destroyer::credits_sound_destroy)
}

pub fn credits_sound_destroy(gs: &GameState, es: &mut EngineState) {
	Sound::destruct(es, gs.credits_music);
}

pub fn unit_sounds_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	for sound in gs.unit_sounds {
		make_wave(es, sound);
	}
	at_exit(gs, Destroyer::unit_sounds_destroy)
}

pub fn unit_sounds_destroy(gs: &GameState, es: &mut EngineState) {
	end_waves(es, &gs.unit_sounds);
}

pub fn interface_sounds_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	for &sound in gs.interface_sounds.iter() {
		make_wave(es, sound);
	}
	at_exit(gs, Destroyer::interface_sounds_destroy)
}

pub fn interface_sounds_destroy(gs: &GameState, es: &mut EngineState) {
	end_waves(es, &gs.interface_sounds[..]);
}

pub fn diplomacy_sounds_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	for sound in gs.diplomacy_sounds {
		make_wave(es, sound);
	}
	at_exit(gs, Destroyer::diplomacy_sounds_destroy)
}

pub fn diplomacy_sounds_destroy(gs: &GameState, es: &mut EngineState) {
	end_waves(es, &gs.diplomacy_sounds);
}

pub fn button_hover_sound_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	make_wave(es, gs.button_hover_sound);
	at_exit(gs, Destroyer::button_hover_sound_destroy)
}

pub fn button_hover_sound_destroy(gs: &GameState, es: &mut EngineState) {
	Sound::destruct(es, gs.button_hover_sound);
}

pub fn ok_click_sound_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	es.sounds[gs.ok_click_sound] = Sound::Proxy(SoundWave::new());
	at_exit(gs, Destroyer::ok_click_sound_destroy)
}

pub fn ok_click_sound_destroy(gs: &GameState, es: &mut EngineState) {
	Sound::destruct(es, gs.ok_click_sound);
}

pub fn diplomacy_sound_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	make_wave(es, gs.diplomacy_music);
	at_exit(gs, Destroyer::diplomacy_sound_destroy)
}

pub fn diplomacy_sound_destroy(gs: &GameState, es: &mut EngineState) {
	Sound::destruct(es, gs.diplomacy_music);
}

pub fn title_sound_initialize(gs: &mut GameState, es: &mut EngineState) -> u32 {
	es.sounds[gs.title_music] = Sound::Proxy(SoundWave::new());
	at_exit(gs, Destroyer::title_sound_destroy)
}

pub fn title_sound_destroy(gs: &GameState, es: &mut EngineState) {
	Sound::destruct(es, gs.title_music);
}

#[cfg(test)]
mod tests {
	use super::*;

	/// The interface sounds' files at their offsets, as the original's
	/// table holds them: each offset the start of a name.
	#[test]
	fn interface_sounds_name_their_files() {
		assert!(interface_sound_filenames.len() <= 0x620);
		for (index, offset) in interface_sound_files {
			let offset = offset as usize;
			assert!(offset == 0 || interface_sound_filenames[offset - 1] == 0);
			let name = civ3_base::text::until_nul(&interface_sound_filenames[offset..]);
			assert!(
				name.starts_with(b"Sounds\\") && name.ends_with(b".wav"),
				"{index}"
			);
		}
		let name = |offset: usize| civ3_base::text::until_nul(&interface_sound_filenames[offset..]);
		assert_eq!(name(0x608), b"Sounds\\Button OK.wav");
		assert_eq!(name(0x19c), b"Sounds\\Ambience Sfx\\Cricket.wav");
		assert_eq!(name(0), b"Sounds\\Era Change.wav");
	}
}
