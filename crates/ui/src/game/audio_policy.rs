//! The interface's part of the audio policy: the sound's set-up at the
//! game's start-up, which `Scenario::start_up` reaches through
//! `Interface::sound_set_up` unless Shift is held or the preferences'
//! NoSound is set: the popups' choices' sounds, the window system's sound
//! hooks, the volumes, the interface's sounds, the menu's and the credits'
//! music, the channels the preferences turn off, and the window hooks'
//! sounds cleared.

use crate::engine::auto_sound::event;
use civ3_base::literals::Text;
use civ3_engine::audio::{Sound, SoundDevice, SoundDevicePlace, SoundProxy, Wave};
use civ3_game::audio_policy::{apply_mixer_volumes, interface_sound_load};
use civ3_game::game::Game;
use civ3_game::scenario::Scenario;
use civ3_game::state::DialogsHook;
use civ3_io::config::MenuMusic;

use crate::engine::window_state::SystemHook;
use crate::state::UiCx;

const CREDITS_MUSIC_FILENAME: &[u8] = b"sounds\\Credit Music mix.mp3";
civ3_base::string!(STR_MENU_MUSIC_FILENAME_TEXT = b"Sounds\\menu\\menu1.mp3");

/// The menu music tracks Civ3 Complete may ship with: each setting, its
/// game path under the install root, and its label in Remaster Settings.
const MENU_MUSIC_TRACKS: [(MenuMusic, &[u8], &[u8]); 3] = [
	(
		MenuMusic::Conquests,
		b"C:\\Civ3\\Conquests\\Sounds\\Menu\\Menu1.mp3",
		b"Conquests",
	),
	(
		MenuMusic::Ptw,
		b"C:\\Civ3\\civ3PTW\\Sounds\\Menu\\Menu1.mp3",
		b"Play the World",
	),
	(
		MenuMusic::Civ3,
		b"C:\\Civ3\\Sounds\\Menu\\Menu1.mp3",
		b"Civilization III",
	),
];

fn menu_music_exists(path: &[u8]) -> bool {
	civ3_io::file::attributes(path).is_ok_and(|attr| !attr.directory)
}

fn menu_music_path(choice: MenuMusic) -> Option<&'static [u8]> {
	MENU_MUSIC_TRACKS
		.into_iter()
		.find(|&(music, _, _)| music == choice)
		.map(|(_, path, _)| path)
		.filter(|path| menu_music_exists(path))
}

/// The menu music tracks whose MP3 files exist in the current install,
/// paired with their Remaster Settings labels.
pub fn available_menu_music() -> Vec<(MenuMusic, &'static [u8])> {
	MENU_MUSIC_TRACKS
		.into_iter()
		.filter(|&(_, path, _)| menu_music_exists(path))
		.map(|(music, _, label)| (music, label))
		.collect()
}

/// Reopens `menu_music` with the track selected in eightyshields.ini,
/// restarting playback immediately when on the main menu with music on.
pub fn reload_menu_music(cx: &mut UiCx<'_>) {
	if cx.es.sound_initialized == 0 {
		return;
	}
	let menu_music = cx.gs.menu_music;
	if Sound::proxy(&cx.es.sounds[menu_music]).channel >= 16 {
		return;
	}
	let choice = civ3_io::config::current().menu_music;
	let Some(path) = menu_music_path(choice).or_else(|| {
		MENU_MUSIC_TRACKS
			.into_iter()
			.map(|(_, path, _)| path)
			.find(|path| menu_music_exists(path))
	}) else {
		return;
	};
	let loaded = Sound::proxy(&cx.es.sounds[menu_music])
		.filename
		.as_deref()
		.and_then(civ3_io::vfs::resolve);
	if loaded.is_some() && loaded == civ3_io::vfs::resolve(path) {
		return;
	}
	let should_play = SoundProxy::wave_is_playing(cx.es, menu_music) != 0
		|| (cx.ui.main_menu_shown != 0 && cx.gs.game.preferences & Game::MUSIC_ON != 0);
	SoundProxy::stop(cx.es, menu_music);
	Sound::destruct(cx.es, menu_music);
	cx.es.sounds[menu_music] = Sound::Proxy(Wave::new_proxy());
	SoundProxy::wave_open(cx.es, menu_music, Some(path), 0x506);
	SoundDevice::mixer_add(cx.es, SoundDevicePlace::Wave, 0, Some(menu_music));
	if should_play {
		SoundProxy::wave_play(cx.es, menu_music);
	}
}

/// The menu's music (`MENU_MUSIC_FILENAME`, 0x0072b1ac): an original
/// writable global that only its initial value fills.
const MENU_MUSIC_FILENAME: Text = STR_MENU_MUSIC_FILENAME_TEXT;

/// The popups' choices' sounds as the set-up gives them
/// (`SOUND_EVENT_DEFAULTS`, 0x0072b200, 0x118 bytes): none but the three
/// words at 0x104, -1, 0x7f and 0x32. An original writable global that only
/// its initial value fills.
const SOUND_EVENT_DEFAULTS: [u8; 0x118] = {
	let mut table = [0u8; 0x118];
	table[0x104] = 0xff;
	table[0x105] = 0xff;
	table[0x106] = 0xff;
	table[0x107] = 0xff;
	table[0x108] = 0x7f;
	table[0x10c] = 0x32;
	table
};

/// The sound set up: the popups' hook of their choices' sounds and the
/// sounds' defaults, the window system's hooks (`SystemHook`: the debug
/// trace after a key, the OK click's and the button hover's sounds), the
/// volumes, the interface's sounds (`system` read and written there), the
/// menu's and the credits' music opened into the wave manager's channel 0,
/// channel 1 (the effects) turned off without the preferences' sound
/// effects and channel 0 (the music) without their music, and the window
/// hooks' sounds cleared but event 14's. 0.
pub fn sound_set_up(cx: &mut UiCx<'_>) {
	cx.gs.popup_choices_hook = Some(DialogsHook::UnitSoundEvent);
	cx.gs.popup_choices_shown.0 = SOUND_EVENT_DEFAULTS;
	let ui = &mut cx.ui.window_system;
	ui.global_input_hook = Some(SystemHook::DebugTrace);
	ui.global_ok_hook = Some(SystemHook::OkClickSoundPlay);
	ui.global_passover_hook = Some(SystemHook::ButtonHoverSoundPlay);
	apply_mixer_volumes(&mut cx.rules());
	interface_sound_load(&mut cx.rules());
	let wave = SoundDevicePlace::Wave;
	let menu = match civ3_io::config::current().menu_music {
		MenuMusic::Conquests => {
			Scenario::resolve(&mut cx.rules(), MENU_MUSIC_FILENAME.get(), true).to_vec()
		}
		choice => match menu_music_path(choice) {
			Some(path) => path.to_vec(),
			None => Scenario::resolve(&mut cx.rules(), MENU_MUSIC_FILENAME.get(), true).to_vec(),
		},
	};
	let menu_music = cx.gs.menu_music;
	SoundProxy::wave_open(cx.es, menu_music, Some(&menu), 0x506);
	SoundDevice::mixer_add(cx.es, wave, 0, Some(menu_music));
	let credits = Scenario::resolve(&mut cx.rules(), CREDITS_MUSIC_FILENAME, true).to_vec();
	let credits_music = cx.gs.credits_music;
	SoundProxy::wave_open(cx.es, credits_music, Some(&credits), 0x506);
	SoundDevice::mixer_add(cx.es, wave, 0, Some(credits_music));
	let preferences = cx.gs.game.preferences;
	if preferences & Game::SOUND_FX_ON == 0 {
		SoundDevice::mixer_disable(cx.es, wave, 1);
	}
	if preferences & Game::MUSIC_ON == 0 {
		cx.es.wave_device.channels[0].enabled = 0;
	}
	let hooks = &mut cx.ui.auto_sound_defaults;
	hooks.moving_hook = 0;
	hooks.hide_hook = None;
	hooks.show_hook = None;
	hooks.move_hook = 0;
	for (k, hook) in hooks.event_hooks.iter_mut().enumerate() {
		if k != event::MOUSE_OVER {
			*hook = None;
		}
	}
}

#[cfg(test)]
mod tests;
