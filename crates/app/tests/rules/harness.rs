//! The rule tests' front for the application's groups: the shared harness
//! (`civ3_game::testing::rules`) with the real interface, started as the
//! game starts it: the game's process and its static objects as
//! `civ3_app::game_start` makes them, then WinMain's start-up up to the
//! game's loop (`init_engine_and_scenario`).

use std::path::Path;

use civ3_engine::game::win_main::unit_art;
use civ3_engine::regions::UiRect;
use civ3_engine::state::EngineState;
use civ3_game::game_start::save_version_reset;
use civ3_game::interface::Interface;
use civ3_game::scenario::Scenario;
use civ3_game::state::GameState;
use civ3_game::testing::rules::{self, Front};
use civ3_game::turn_loop::game_prepare_start;
use civ3_game::win_main::flavors;
use civ3_jgl::graphsy::Graphsy;
use civ3_ui::engine::engine_start::engine_start;
use civ3_ui::engine::window::message_pump::game_prepare_screens;
use civ3_ui::map_view::MapView;
use civ3_ui::screens::front_end::main_menu_new_game;
use civ3_ui::state::{InterfaceState, UiCx};

use civ3_app::game_start::{
	ExitOrder, GameProcess, initialize_game_objects, initialize_game_process,
};

pub use civ3_game::testing::rules::Record;

/// The real interface's front.
pub enum Interfaced {}

pub type Harness = rules::Harness<Interfaced>;
pub type TestEntry = rules::TestEntry<Interfaced>;

/// `rule_test!(group, fn_name, orig_addr, func)`: a registry entry, listed
/// in each file's `TESTS` in the order its tests run.
macro_rules! rule_test {
	($group:literal, $fn_name:literal, $addr:literal, $run:path) => {
		$crate::harness::TestEntry {
			group: $group,
			fn_name: $fn_name,
			orig_addr: $addr,
			run: $run,
		}
	};
}
pub(crate) use rule_test;

/// The interface's context of a harness's states, which the screens'
/// functions take.
pub trait UiHarness {
	fn ui_cx(&mut self) -> UiCx<'_>;
}

impl UiHarness for Harness {
	fn ui_cx(&mut self) -> UiCx<'_> {
		UiCx::new(&mut self.gs, &mut self.es, &mut self.ui)
	}
}

/// WinMain's start-up through Scenario::start_up and
/// game_prepare_{start,screens}, stopping before the game's loop, as the
/// expected outputs were recorded: the random states seeded with 1, the screen
/// of 1024 by 768 by 16 bits, no sound and no force feedback.
fn init_engine_and_scenario(cx: &mut UiCx<'_>) {
	cx.gs.game.random.state = 1;
	cx.es.rand.srand(1);
	cx.ui.add_list_defaults_flags(4);
	flavors::read_prefs(&mut cx.rules());
	civ3_engine::debug_trace::debug_trace();
	let title = b"Sid Meier's Civilization III: Complete";
	assert_eq!(
		engine_start(cx, Some(b"jgl.dll"), title, 0x9a87, 0x8b),
		0,
		"engine_start failed"
	);
	let graphics = cx
		.es
		.window_graphics()
		.expect("the engine's start made the graphics object");
	assert_eq!(
		Graphsy::set_mode(cx, graphics, 1024, 768, 16),
		0,
		"window_graphics::set_mode failed"
	);
	cx.es.text_palette = Some(cx.es.static_palette);
	cx.es.color_key = 0x8000_7c1f;
	Graphsy::start(cx);
	let rect = UiRect {
		left: 0,
		top: 0,
		right: 1024,
		bottom: 768,
	};
	unit_art::set_up(cx.es, &rect);
	save_version_reset(cx.gs);
	cx.gs.scenario.screen_width = 1024;
	cx.gs.scenario.screen_height = 768;
	assert!(
		!Scenario::start_up(&mut cx.rules()),
		"scenario_start_up failed"
	);
	game_prepare_start(&mut cx.rules());
	game_prepare_screens(cx);
}

impl Front for Interfaced {
	type Ui = InterfaceState;
	const app: bool = true;

	fn registry() -> Vec<&'static TestEntry> {
		[
			crate::ai_test::TESTS,
			crate::city_test::TESTS,
			crate::engine_test::TESTS,
			crate::files_test::TESTS,
			crate::jgl_test::TESTS,
			crate::network_test::TESTS,
			crate::remaining_test::TESTS,
			crate::scenario_test::TESTS,
			crate::ui_lists_test::TESTS,
			crate::ui_misc_test::TESTS,
			crate::ui_screens_test::TESTS,
		]
		.into_iter()
		.flatten()
		.collect()
	}

	/// The counts for the application's groups, as the expected outputs were
	/// recorded; the game's groups' few tests here run a shard each.
	fn shards(group: &str) -> usize {
		match group {
			"files" => 2,
			"jgl" => 3,
			"ui_misc" => 2,
			"ui_screens" => 6,
			"ai" | "ai_players" | "city" | "scenario" => {
				Self::registry().iter().filter(|t| t.group == group).count()
			}
			_ => 1,
		}
	}

	/// The runner's start: its settings, the scripted input's engine, SDL's
	/// video and events, then the game's process, its static objects and
	/// WinMain's start-up. The exit destructors' order is dropped with the
	/// process, which ends at the shard's end.
	fn start(overlay: &Path) -> (Box<EngineState>, Box<GameState>, Box<InterfaceState>) {
		civ3_io::config::load_settings(overlay.join("civ3remaster.ini"));
		civ3_autotest::init();
		civ3_window::start::init_video(
			"Civilization III Remaster",
			"0.1",
			"dev.gurney.civ3remaster",
		)
		.expect("SDL_Init failed");
		let mut process = initialize_game_process();
		let mut exits = ExitOrder::default();
		{
			let mut cx = process.cx();
			initialize_game_objects(&mut cx, &mut exits);
			init_engine_and_scenario(&mut cx);
		}
		let GameProcess { gs, es, ui } = process;
		(es, gs, ui)
	}

	/// The map view's tile records and surfaces laid out as
	/// load_game_dialog lays them out after a load, so that rules that
	/// refresh territory borders (city capture, culture expansion,
	/// founding, razing) have them.
	fn loaded(h: &mut Harness) {
		let gui = h.ui.main_gui();
		MapView::lay_out(&mut h.ui_cx(), gui, 160, 120, 0);
	}

	fn main_menu_new_game(h: &mut Harness) -> bool {
		main_menu_new_game(&mut h.ui_cx(), 2)
	}

	/// Every modal loop starts with game_prepare_screens (0x00626a20, from
	/// window_run_modal at 0x00605400), whose pump_discard_keys drops input
	/// already pending: the steps wait until the loop waits for input.
	fn queue_input(_h: &mut Harness, steps: &str) {
		queue_steps(steps);
	}

	fn discard_input(_h: &mut Harness) -> bool {
		civ3_autotest::discard_steps()
	}
}

/// The harness's queue_input where a case holds the interface's context:
/// the steps that the scripted input's engine runs once the next modal loop
/// waits for input.
pub fn queue_steps(steps: &str) {
	civ3_autotest::load_script(format!("wait idle; {steps}").as_bytes(), b"rule case input");
}

pub fn run_group(group: &str) {
	rules::run_group::<Interfaced>(group);
}

pub fn check_groups(others: &[&str]) {
	rules::check_groups::<Interfaced>(others);
}

/// The child's environment variable of the check of jgl's exit.
const jgl_exit_var: &str = "CIV3R_JGL_EXIT_CHILD";

/// After the start-up, jgl.dll's exit (0x1004df00), which a failed surface
/// allocation calls with 4 at 0x10001922, ends the process with its status
/// at once. The start-up and the exit run in a
/// child of the test binary (its test jgl_exit_status), whose status is
/// checked.
pub fn check_jgl_exit() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if std::env::var_os(jgl_exit_var).is_some() {
		let install = std::fs::canonicalize(install).unwrap();
		let overlay = rules::TempOverlay::new("jgl-exit");
		// jgl's exit ends the process before local destructors run.
		let dir = overlay.path().to_path_buf();
		civ3_core::process::at_exit(move || {
			let _ = std::fs::remove_dir_all(&dir);
		});
		let _files = civ3_game::testing::files(&install, Some(overlay.path()));
		civ3_core::log::set_level(civ3_core::log::Level::Warn);
		let _states = Interfaced::start(overlay.path());
		civ3_core::lifetime::terminate(4);
	}
	let output = rules::child_command("jgl_exit_status")
		.env(jgl_exit_var, "1")
		.output()
		.unwrap();
	assert_eq!(
		output.status.code(),
		Some(4),
		"Expected jgl's exit status 4\n{}",
		String::from_utf8_lossy(&output.stderr)
	);
}
