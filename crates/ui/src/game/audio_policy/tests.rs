//! Tests for audio set-up (`sound_set_up`) and menu music selection /
//! reloading (`available_menu_music`, `reload_menu_music`).
//!
//! Each case runs in a child process in deterministic mode because the VFS and
//! settings are process-global. Requires `CIV3_DIR` and is skipped without it.

use crate::engine::auto_sound::event;
use std::path::PathBuf;

use civ3_engine::audio::Sound;
use civ3_engine::engine_statics;
use civ3_engine::state::EngineState;
use civ3_game::state::{DialogsHook, GameState};
use civ3_io::config::{self, EdgeScroll, MenuMusic, RemasterSettings};
use civ3_jgl::graphsy::JglSystem;

use crate::engine::window_state::SystemHook;
use crate::state::{InterfaceState, UiCx};

const SOUND_SET_UP_CHILD: &str = "CIV3R_SOUND_SET_UP_PREFERENCES";
const MENU_MUSIC_CHILD: &str = "CIV3R_MENU_MUSIC_CHILD";

fn run_in_child(test_name: &str, env_key: &str, env_value: &str) {
	let output = std::process::Command::new(std::env::current_exe().unwrap())
		.args(["--exact", test_name, "--nocapture", "--test-threads=1"])
		.env(env_key, env_value)
		.env("CIV3R_DETERMINISTIC", "1")
		.env("SDL_VIDEO_DRIVER", "offscreen")
		.env("SDL_AUDIO_DRIVER", "dummy")
		.env_remove("DISPLAY")
		.env_remove("WAYLAND_DISPLAY")
		.output()
		.unwrap();
	assert!(
		output.status.success(),
		"{test_name} ({env_key}={env_value}): {}",
		String::from_utf8_lossy(&output.stderr).trim_end()
	);
}

fn with_initialized_ui(tag: &str, settings_text: Option<&str>, run: impl FnOnce(&mut UiCx<'_>)) {
	let install = PathBuf::from(std::env::var_os("CIV3_DIR").unwrap());
	let scratch = civ3_game::testing::load::Scratch::new(tag);
	if let Some(text) = settings_text {
		let settings = scratch.path().join("eightyshields.ini");
		std::fs::write(&settings, text).unwrap();
		assert!(config::load_settings(settings));
	}
	let _files = crate::testing::files(
		install,
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	// Statics reached by engine start-up and sound_set_up.
	civ3_game::game_statics::unit_art_initialize(&mut cx.rules());
	civ3_game::save::scenario_life::static_init(&mut cx.rules());
	crate::screens::screen_statics::main_screen_initialize(cx);
	civ3_game::game_statics::game_initialize(cx.gs);
	civ3_game::audio_policy::menu_sound_initialize(cx.gs, cx.es);
	civ3_game::audio_policy::credits_sound_initialize(cx.gs, cx.es);
	civ3_game::audio_policy::interface_sounds_initialize(cx.gs, cx.es);
	engine_statics::sprite_temporary_initialize(cx.es);
	civ3_engine::audio_boot::sound_wave_static_initialize(cx.es);
	civ3_engine::graphics::palette_list::palette_primary_initialize(cx.es);
	civ3_engine::graphics::palette_list::palette_list_global_initialize(cx.es);
	civ3_game::game_statics::static_palette_initialize(&mut cx.rules());
	crate::engine::window::window_statics::engine_init_hook(cx);
	crate::engine::window::window_statics::engine_init_surface_a(cx);
	crate::engine::window::window_statics::engine_init_surface_b(cx);
	civ3_engine::text::text_fields::text_reader_global_init(cx.es);
	civ3_engine::text::text_fields::prefs_line_cursor_init(cx.es);
	civ3_engine::text::text_fields::prefs_field_start_init(cx.es);
	civ3_engine::text::text_fields::text_indexes_init(cx.es);
	civ3_engine::text::text_fields::text_buffer_init(cx.es);
	civ3_engine::text::fonts::font_global_initialize(cx.es);
	crate::art::interface_art::font_table_static_initialize(cx);
	let started = crate::engine::engine_start::engine_start(cx, Some(b"jgl.dll"), 0x9a87);
	assert_eq!(started, 0, "engine_start");
	let graphics = cx.es.window_graphics().unwrap();
	assert_eq!(
		JglSystem::init_display_quick(cx, graphics, 1024, 768, 16),
		0
	);
	cx.es.text_palette = Some(cx.es.static_palette);
	cx.es.color_key = 0x8000_7c1f;
	let _window = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
	civ3_engine::audio::sound_open_device(cx.es, 2);
	JglSystem::show_app(cx);
	cx.gs.scenario.screen_width = 1024;
	cx.gs.scenario.screen_height = 768;
	assert!(
		civ3_game::install::startup_init(&mut cx.rules()),
		"startup_init"
	);
	run(cx);
}

fn check_sound_set_up(preferences: u32) {
	with_initialized_ui("sound-set-up", None, |cx| {
		let menu = cx.gs.menu_music;
		let credits = cx.gs.credits_music;
		let hooks = &mut cx.ui.auto_sound_defaults;
		hooks.move_hook = 1;
		hooks.moving_hook = 2;
		hooks.show_hook = Some(menu);
		hooks.hide_hook = Some(credits);
		hooks.event_hooks.fill(Some(menu));

		cx.gs.game.preferences = preferences;
		super::sound_set_up(cx);

		assert_eq!(cx.gs.popup_choices_hook, Some(DialogsHook::UnitSoundEvent));
		assert_eq!(cx.gs.popup_choices_shown.0, super::SOUND_EVENT_DEFAULTS);

		let ui = &cx.ui.window_system;
		assert_eq!(ui.global_input_hook, Some(SystemHook::DebugTrace));
		assert_eq!(ui.global_ok_hook, Some(SystemHook::OkClickSoundPlay));
		assert_eq!(
			ui.global_passover_hook,
			Some(SystemHook::ButtonHoverSoundPlay)
		);

		let effects_on = preferences & 4 != 0;
		let music_on = preferences & 8 != 0;
		let channels = &cx.es.wave_device.channels;
		assert_eq!(channels[0].enabled, u8::from(music_on));
		assert_eq!(channels[0].count, 2);
		assert_eq!(channels[1].enabled, u8::from(effects_on));
		assert_eq!(channels[1].count, 63);

		let menu_proxy = Sound::proxy(&cx.es.sounds[menu]);
		assert_eq!(menu_proxy.channel, 0);
		assert!(menu_proxy.inner.is_some());
		assert_eq!(menu_proxy.r#loop, 1);
		assert_eq!(menu_proxy.wave_flags, 0x62);
		assert_eq!(
			menu_proxy.filename.as_deref(),
			Some(b"Sounds\\menu\\menu1.mp3".as_slice())
		);

		let credits_proxy = Sound::proxy(&cx.es.sounds[credits]);
		assert_eq!(credits_proxy.channel, 0);
		assert!(credits_proxy.inner.is_some());
		assert_eq!(credits_proxy.r#loop, 1);
		assert_eq!(credits_proxy.wave_flags, 0x62);
		assert_eq!(
			credits_proxy.filename.as_deref(),
			Some(b"C:\\Civ3\\civ3PTW\\sounds\\Credit Music mix.mp3".as_slice())
		);

		let loaded_effects = cx
			.gs
			.interface_sounds
			.iter()
			.filter(|&&s| Sound::proxy(&cx.es.sounds[s]).inner.is_some())
			.count();
		assert_eq!(loaded_effects, if effects_on { 63 } else { 0 });

		let hooks = &cx.ui.auto_sound_defaults;
		assert_eq!((hooks.move_hook, hooks.moving_hook), (0, 0));
		assert!(hooks.show_hook.is_none());
		assert!(hooks.hide_hook.is_none());
		for (k, &hook) in hooks.event_hooks.iter().enumerate() {
			if k == event::MOUSE_OVER {
				assert_eq!(hook, Some(menu), "event hook {k} should be kept");
			} else {
				assert!(hook.is_none(), "event hook {k} should be cleared");
			}
		}
	});
}

#[test]
fn sound_set_up_configures_channels_hooks_and_tracks() {
	if let Some(preferences) = std::env::var_os(SOUND_SET_UP_CHILD) {
		let preferences = preferences.to_string_lossy();
		let preferences = u32::from_str_radix(preferences.trim_start_matches("0x"), 16).unwrap();
		check_sound_set_up(preferences);
		return;
	}
	if std::env::var_os("CIV3_DIR").is_none() {
		return;
	}
	for preferences in ["0xc", "0x0", "0x4"] {
		run_in_child(
			"game::audio_policy::tests::sound_set_up_configures_channels_hooks_and_tracks",
			SOUND_SET_UP_CHILD,
			preferences,
		);
	}
}

fn check_menu_music() {
	with_initialized_ui("menu-music", Some("[General]\nMenuMusic=ptw\n"), |cx| {
		let available: Vec<MenuMusic> = super::available_menu_music()
			.into_iter()
			.map(|(music, _)| music)
			.collect();
		assert_eq!(
			available,
			vec![MenuMusic::Conquests, MenuMusic::Ptw, MenuMusic::Civ3]
		);

		cx.gs.game.preferences = 0xc;
		super::sound_set_up(cx);

		let menu_file = |cx: &UiCx<'_>| {
			Sound::proxy(&cx.es.sounds[cx.gs.menu_music])
				.filename
				.clone()
		};
		assert_eq!(
			menu_file(cx).as_deref(),
			Some(b"C:\\Civ3\\civ3PTW\\Sounds\\Menu\\Menu1.mp3".as_slice())
		);

		let save_music = |menu_music| {
			assert!(config::save_remaster(RemasterSettings {
				fullscreen: false,
				scale: 0.0,
				skip_intro: false,
				menu_music,
				edge_scroll: EdgeScroll::Always,
				start_science: 50,
				start_luxury: 0,
			}));
		};
		save_music(MenuMusic::Civ3);
		super::reload_menu_music(cx);
		assert_eq!(
			menu_file(cx).as_deref(),
			Some(b"C:\\Civ3\\Sounds\\Menu\\Menu1.mp3".as_slice())
		);
		assert_eq!(Sound::proxy(&cx.es.sounds[cx.gs.menu_music]).channel, 0);

		// Hide PTW's menu music: available_menu_music omits it, and selecting it
		// falls back to Conquests.
		civ3_io::vfs::hide(b"C:\\Civ3\\civ3PTW\\Sounds\\Menu");
		let available: Vec<MenuMusic> = super::available_menu_music()
			.into_iter()
			.map(|(music, _)| music)
			.collect();
		assert_eq!(available, vec![MenuMusic::Conquests, MenuMusic::Civ3]);
		save_music(MenuMusic::Ptw);
		super::reload_menu_music(cx);
		assert_eq!(
			menu_file(cx).as_deref(),
			Some(b"C:\\Civ3\\Conquests\\Sounds\\Menu\\Menu1.mp3".as_slice())
		);
	});
}

#[test]
fn menu_music_selection_and_reload() {
	if std::env::var_os(MENU_MUSIC_CHILD).is_some() {
		check_menu_music();
		return;
	}
	if std::env::var_os("CIV3_DIR").is_none() {
		return;
	}
	run_in_child(
		"game::audio_policy::tests::menu_music_selection_and_reload",
		MENU_MUSIC_CHILD,
		"1",
	);
}
