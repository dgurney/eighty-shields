//! Checks sound initialization against `sound_set_up_expected.txt` across
//! three preference bitmasks (effects + music `0xc`, both off, effects only):
//! popup choice hooks, window system hooks, wave-manager channels, menu and
//! credits music, interface sounds (FNV-1a 64 digest), and window hook sounds.
//!
//! Each case runs in a child process in deterministic mode. Requires
//! `CIV3_DIR` and is skipped without it.

use std::fmt::Write as _;
use std::path::PathBuf;

use civ3_engine::audio::{Sound, SoundProxy};
use civ3_engine::engine_statics;
use civ3_engine::state::EngineState;
use civ3_game::state::{GameState, PopupChoicesHook};
use civ3_jgl::graphsy::Graphsy;

use crate::engine::window_state::SystemHook;
use crate::state::{InterfaceState, UiCx};

/// The prefix of a child's lines of results on its output.
const result_prefix: &str = "sound-set-up: ";

/// The variable that tells a child the preferences it sets.
const child_variable: &str = "CIV3R_SOUND_SET_UP_PREFERENCES";

const expected: &str = include_str!("sound_set_up_expected.txt");

fn sound_fields(s: &SoundProxy) -> String {
	let file = s.filename.as_deref().map_or_else(
		|| "(none)".into(),
		|f| String::from_utf8_lossy(f).into_owned(),
	);
	format!(
		"volume {} pan {} loop {} delay {} fade {} channel {} inner {} flags {} file {file} type {} wave_flags {} pitch {} frequency {} length {} played {}",
		s.volume,
		s.pan,
		s.r#loop,
		s.delay,
		s.fade_time,
		s.channel,
		u8::from(s.inner.is_some()),
		hex(s.flags),
		s.r#type,
		hex(s.wave_flags),
		s.pitch,
		s.frequency,
		s.length,
		s.played_at,
	)
}

/// C's `%#x` of 0 is "0".
fn hex(v: u32) -> String {
	if v == 0 {
		"0".into()
	} else {
		format!("{v:#x}")
	}
}

fn hook_name(hook: Option<SystemHook>) -> &'static str {
	match hook {
		None => "none",
		Some(SystemHook::debug_trace) => "debug_trace",
		Some(SystemHook::ok_click_sound_play) => "ok_click_sound_play",
		Some(SystemHook::button_hover_sound_play) => "button_hover_sound_play",
	}
}

/// The child's case: the set-up with `preferences`, its effects printed.
fn case(preferences: u32) -> String {
	let install = PathBuf::from(std::env::var_os("CIV3_DIR").unwrap());
	let scratch = civ3_game::testing::load::Scratch::new("sound-set-up");
	let _files = crate::testing::files(
		install,
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let cx = &mut UiCx::new(&mut gs, &mut es, &mut ui);
	// The statics that the set-up and the start-up's init reach.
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
	civ3_engine::text::text_fields::prefs_value_init(cx.es);
	civ3_engine::text::text_fields::prefs_value2_init(cx.es);
	civ3_engine::text::text_fields::text_indexes_init(cx.es);
	civ3_engine::text::text_fields::text_buffer_init(cx.es);
	civ3_engine::text::fonts::font_global_initialize(cx.es);
	crate::art::interface_art::font_table_static_initialize(cx);
	// WinMain's start of the engine and the sound.
	let started = crate::engine::engine_start::engine_start(
		cx,
		Some(b"jgl.dll"),
		b"Sid Meier's Civilization III: Complete",
		0x9a87,
		0x8b,
	);
	assert_eq!(started, 0, "the engine's start");
	let graphics = cx.es.window_graphics().unwrap();
	assert_eq!(Graphsy::set_mode(cx, graphics, 1024, 768, 16), 0);
	cx.es.text_palette = Some(cx.es.static_palette);
	cx.es.color_key = 0x8000_7c1f;
	let window = cx.es.jgl_state.graphsy_objects[graphics].window_handle();
	civ3_engine::audio::sound_open_device(cx.es, window, 2);
	Graphsy::start(cx);
	cx.gs.scenario.screen_width = 1024;
	cx.gs.scenario.screen_height = 768;
	assert!(
		!civ3_game::install::startup_init(&mut cx.rules()),
		"the start-up's init"
	);
	cx.gs.game.preferences = preferences;
	let mut system = cx.gs.sound_system;
	let result = super::sound_set_up(cx, &mut system);

	let mut out = String::new();
	let gs = &*cx.gs;
	writeln!(
		out,
		"result {result} system {system} preferences {}",
		hex(gs.game.preferences)
	)
	.unwrap();
	let mut h: u64 = 0xcbf2_9ce4_8422_2325;
	for &b in &gs.popup_choices_shown.0 {
		h ^= u64::from(b);
		h = h.wrapping_mul(0x0000_0100_0000_01b3);
	}
	let hook = match gs.popup_choices_hook {
		Some(PopupChoicesHook::unit_sound_event) => "unit_sound_event",
		None => "other",
	};
	writeln!(out, "popup hook {hook} shown {h:016x}").unwrap();
	let system_hooks = &cx.ui.ui_defaults;
	writeln!(
		out,
		"after_key {} ok_click {} button_hover {}",
		hook_name(system_hooks.after_key),
		hook_name(system_hooks.ok_click),
		hook_name(system_hooks.button_hover)
	)
	.unwrap();
	for (k, c) in cx.es.sound_wave_manager.channels.iter().enumerate() {
		writeln!(
			out,
			"channel {k} enabled {} paused {} volume {} count {}",
			c.enabled, c.paused, c.volume, c.count
		)
		.unwrap();
	}
	let proxy = |sound| Sound::proxy(&cx.es.sounds[sound]).clone();
	writeln!(out, "menu {}", sound_fields(&proxy(gs.menu_music))).unwrap();
	writeln!(out, "credits {}", sound_fields(&proxy(gs.credits_music))).unwrap();
	let mut d: u64 = 0xcbf2_9ce4_8422_2325;
	let mut loaded = 0;
	for &sound in gs.interface_sounds.iter() {
		let s = proxy(sound);
		for b in sound_fields(&s).bytes() {
			d ^= u64::from(b);
			d = d.wrapping_mul(0x0000_0100_0000_01b3);
		}
		loaded += i32::from(s.inner.is_some());
	}
	writeln!(
		out,
		"interface sounds {loaded} with an inner sound, digest {d:016x}"
	)
	.unwrap();
	let hooks = &cx.ui.window_hook_defaults;
	write!(
		out,
		"hooks {} {} {} {} events",
		hooks.hook4,
		u8::from(hooks.opened_hook.is_some()),
		u8::from(hooks.closed_hook.is_some()),
		hooks.hook8
	)
	.unwrap();
	for (k, hook) in hooks.event_hooks.iter().enumerate() {
		if hook.is_some() {
			write!(out, " {k}").unwrap();
		}
	}
	writeln!(out).unwrap();
	out
}

#[test]
fn sound_set_up_as_the_cpp() {
	if let Some(preferences) = std::env::var_os(child_variable) {
		let preferences = preferences.to_string_lossy();
		let preferences = u32::from_str_radix(preferences.trim_start_matches("0x"), 16).unwrap();
		for line in case(preferences).lines() {
			println!("{result_prefix}{line}");
		}
		return;
	}
	if std::env::var_os("CIV3_DIR").is_none() {
		return;
	}
	let mut got = String::new();
	for preferences in ["0xc", "0x0", "0x4"] {
		let output = std::process::Command::new(std::env::current_exe().unwrap())
			.args([
				"--exact",
				"game::audio_policy::tests::sound_set_up_as_the_cpp",
				"--nocapture",
				"--test-threads=1",
			])
			.env(child_variable, preferences)
			.env("CIV3R_DETERMINISTIC", "1")
			.env("SDL_VIDEO_DRIVER", "offscreen")
			.env("SDL_AUDIO_DRIVER", "dummy")
			.env_remove("DISPLAY")
			.env_remove("WAYLAND_DISPLAY")
			.output()
			.unwrap();
		assert!(
			output.status.success(),
			"{preferences}: {}",
			String::from_utf8_lossy(&output.stderr).trim_end()
		);
		writeln!(got, "case {preferences}").unwrap();
		for line in String::from_utf8_lossy(&output.stdout).lines() {
			// libtest's line of the test's name runs on into the child's
			// first line.
			if let Some(at) = line.find(result_prefix) {
				writeln!(got, "{}", &line[at + result_prefix.len()..]).unwrap();
			}
		}
	}
	for (k, (g, w)) in got.lines().zip(expected.lines()).enumerate() {
		assert_eq!(g, w, "line {}", k + 1);
	}
	assert_eq!(got.lines().count(), expected.lines().count());
}
