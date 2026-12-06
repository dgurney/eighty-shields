//! The interface's part of the audio policy: the sound's set-up at the
//! game's start-up, which `Scenario::start_up` reaches through
//! `Interface::sound_set_up` unless Shift is held or the preferences'
//! NoSound is set: the popups' choices' sounds, the window system's sound
//! hooks, the volumes, the interface's sounds, the menu's and the credits'
//! music, the channels the preferences turn off, and the window hooks'
//! sounds cleared.

use civ3_base::literals::Text;
use civ3_engine::audio::{SoundDevice, SoundDevicePlace, SoundProxy};
use civ3_game::audio_policy::{interface_sound_load, main_menu_music};
use civ3_game::scenario::Scenario;
use civ3_game::state::PopupChoicesHook;

use crate::engine::window_state::SystemHook;
use crate::state::UiCx;

civ3_base::string!(credits_music_filename = b"sounds\\Credit Music mix.mp3");
civ3_base::string!(str_menu_music_filename_text = b"Sounds\\menu\\menu1.mp3");

/// The menu's music (`menu_music_filename`, 0x0072b1ac): an original
/// writable global that only its initial value fills.
const menu_music_filename: Text = str_menu_music_filename_text;

/// The popups' choices' sounds as the set-up gives them
/// (`sound_event_defaults`, 0x0072b200, 0x118 bytes): none but the three
/// words at 0x104, -1, 0x7f and 0x32. An original writable global that only
/// its initial value fills.
const sound_event_defaults: [u8; 0x118] = {
	let mut table = [0u8; 0x118];
	table[0x104] = 0xff;
	table[0x105] = 0xff;
	table[0x106] = 0xff;
	table[0x107] = 0xff;
	table[0x108] = 0x7f;
	table[0x10c] = 0x32;
	table
};

/// The window hooks' event whose sound the set-up keeps.
const kept_event_hook: usize = 14;

/// The sound set up: the popups' hook of their choices' sounds and the
/// sounds' defaults, the window system's hooks (`SystemHook`: the debug
/// trace after a key, the OK click's and the button hover's sounds), the
/// volumes, the interface's sounds (`system` read and written there), the
/// menu's and the credits' music opened into the wave manager's channel 0,
/// channel 1 (the effects) turned off without the preferences' sound
/// effects and channel 0 (the music) without their music, and the window
/// hooks' sounds cleared but event 14's. 0.
pub fn sound_set_up(cx: &mut UiCx<'_>, system: &mut u16) -> u32 {
	cx.gs.popup_choices_hook = Some(PopupChoicesHook::unit_sound_event);
	cx.gs.popup_choices_shown.0 = sound_event_defaults;
	let ui = &mut cx.ui.ui_defaults;
	ui.after_key = Some(SystemHook::debug_trace);
	ui.ok_click = Some(SystemHook::ok_click_sound_play);
	ui.button_hover = Some(SystemHook::button_hover_sound_play);
	main_menu_music(&mut cx.rules());
	interface_sound_load(&mut cx.rules(), system);
	let wave = SoundDevicePlace::Wave;
	let menu = Scenario::resolve(&mut cx.rules(), menu_music_filename.get(), true).to_vec();
	let menu_music = cx.gs.menu_music;
	SoundProxy::wave_open(cx.es, menu_music, Some(&menu), 0x506);
	SoundDevice::mixer_add(cx.es, wave, 0, Some(menu_music));
	let credits = Scenario::resolve(&mut cx.rules(), credits_music_filename.get(), true).to_vec();
	let credits_music = cx.gs.credits_music;
	SoundProxy::wave_open(cx.es, credits_music, Some(&credits), 0x506);
	SoundDevice::mixer_add(cx.es, wave, 0, Some(credits_music));
	let preferences = cx.gs.game.preferences;
	if preferences & 4 == 0 {
		SoundDevice::mixer_disable(cx.es, wave, 1);
	}
	if preferences & 8 == 0 {
		cx.es.sound_wave_manager.channels[0].enabled = 0;
	}
	let hooks = &mut cx.ui.window_hook_defaults;
	hooks.hook8 = 0;
	hooks.closed_hook = None;
	hooks.opened_hook = None;
	hooks.hook4 = 0;
	for (k, hook) in hooks.event_hooks.iter_mut().enumerate() {
		if k != kept_event_hook {
			*hook = None;
		}
	}
	0
}

#[cfg(test)]
mod tests;
