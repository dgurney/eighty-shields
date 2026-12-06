//! Another machine's messages that no game of the original sends, each
//! handled on a committed save in a network game in a child process of the
//! test binary with a time limit: the handler must return, neither ending
//! the game nor waiting on the screen. Without CIV3_DIR the test does
//! nothing.

use std::path::Path;
use std::time::{Duration, Instant};

use civ3_game::biq::government::Government;
use civ3_game::net::multiplayer::LayerState;
use civ3_game::state::{find_city, find_unit};

use crate::city::saved_games::load;
use crate::net::messages::*;
use crate::net::received::received::handle_message;
use crate::state::UiCx;

const save: &str = "iroquois_culture.SAV";
const child_case: &str = "CIV3R_CRAFTED_MESSAGE";
const time_limit: Duration = Duration::from_secs(120);

/// The cases, by name.
const cases: [&str; 3] = [
	"hurry_forced_labor",
	"hurry_paid",
	"defensive_bombard_of_none",
];

fn message<M: Message>(mut m: M) -> Vec<u8> {
	m.head().kind = M::kind as u32;
	m.head().size = M::size();
	m.to_bytes()
}

/// A rush of the screen player's own city of one citizen under a
/// government that hurries as `hurrying`, no shields toward its order: by
/// forced labour too few people for it, which the screen tells of.
fn hurry(cx: &mut UiCx<'_>, hurrying: i32) {
	let screen = cx.ui.screen_player();
	let gs = &mut *cx.gs;
	let city = (0..=gs.city_list.last)
		.filter_map(|k| find_city(gs, k))
		.find(|&c| i32::from(gs.cities[c].owner) == screen)
		.expect("a city of the screen player's");
	let governments = gs.scenario.governments.as_deref().unwrap_or_default();
	let government = governments
		.iter()
		.position(|g| g.hurrying == hurrying)
		.expect("a government that hurries so") as i32;
	gs.players[screen as usize].government = government;
	let c = &mut gs.cities[city];
	c.shields = 0;
	c.population.size = 1;
	let id = c.id;
	handle_message(
		cx,
		&message(HurryMessage {
			city: id,
			player: screen,
			reason: 0,
			..Default::default()
		}),
	);
	if hurrying == Government::forced_labor {
		assert_eq!(
			cx.gs.cities[city].population.size, 1,
			"the city keeps its citizen"
		);
	}
}

/// A defensive bombard by a unit of no bombard strength against a unit of
/// no defence.
fn defensive_bombard_of_none(cx: &mut UiCx<'_>) {
	let gs = &*cx.gs;
	let types = gs.scenario.unit_types.as_deref().unwrap_or_default();
	let of_none = |k: usize, bombard: bool| {
		let t = &types[k];
		if bombard {
			t.bombard_strength == 0
		} else {
			t.defence == 0
		}
	};
	let units: Vec<_> = (0..=gs.unit_list.last)
		.filter_map(|k| find_unit(gs, k))
		.collect();
	let bombarder = units
		.iter()
		.copied()
		.find(|&u| of_none(gs.units[u].r#type as usize, true))
		.expect("a unit of no bombard strength");
	let attacker = units
		.iter()
		.copied()
		.find(|&u| of_none(gs.units[u].r#type as usize, false))
		.expect("a unit of no defence");
	let (damage, status) = (gs.units[attacker].damage, gs.units[bombarder].status);
	let ids = (gs.units[bombarder].id, gs.units[attacker].id);
	handle_message(
		cx,
		&message(DefensiveBombardMessage {
			bombarder: ids.0,
			attacker: ids.1,
			..Default::default()
		}),
	);
	assert_eq!(cx.gs.units[attacker].damage, damage, "no damage");
	assert_eq!(cx.gs.units[bombarder].status, status, "no bombard");
}

fn run_case(install: &Path, case: &str) {
	// The main screen made and started, with the fonts and the controls'
	// art that a popup is drawn with.
	let statics = |cx: &mut UiCx<'_>| {
		crate::screens::screen_statics::main_screen_initialize(cx);
	};
	let start_up = |cx: &mut UiCx<'_>| {
		let main = cx.ui.main_screen.id;
		crate::main_screen::MainScreen::init(cx, main);
		crate::controls::interface_start_up::fonts_init(cx);
		crate::controls::control_art::controls_load_art(cx);
	};
	let mut loaded = load(install, save, statics, start_up);
	let mut cx = loaded.cx();
	cx.gs.multiplayer_state = LayerState::layer_host;
	match case {
		"hurry_forced_labor" => hurry(&mut cx, Government::forced_labor),
		"hurry_paid" => hurry(&mut cx, Government::paid),
		"defensive_bombard_of_none" => defensive_bombard_of_none(&mut cx),
		_ => unreachable!("no case {case}"),
	}
}

#[test]
fn crafted_messages_return() {
	let Some(install) = std::env::var_os("CIV3_DIR") else {
		return;
	};
	if let Ok(case) = std::env::var(child_case) {
		run_case(Path::new(&install), &case);
		return;
	}
	let scratch = civ3_game::testing::load::Scratch::new("crafted-messages");
	let mut failures = Vec::new();
	for case in cases {
		let log = scratch.path().join(format!("{case}.log"));
		let mut child = std::process::Command::new(std::env::current_exe().unwrap())
			.args([
				"--exact",
				"net::received::crafted_tests::crafted_messages_return",
				"--nocapture",
				"--test-threads=1",
			])
			.env(child_case, case)
			.env("CIV3R_DETERMINISTIC", "1")
			.env_remove("DISPLAY")
			.env_remove("WAYLAND_DISPLAY")
			.stdout(std::process::Stdio::null())
			.stderr(std::fs::File::create(&log).unwrap())
			.spawn()
			.unwrap();
		let deadline = Instant::now() + time_limit;
		let status = loop {
			if let Some(status) = child.try_wait().unwrap() {
				break Some(status);
			}
			if Instant::now() > deadline {
				let _ = child.kill();
				let _ = child.wait();
				break None;
			}
			std::thread::sleep(Duration::from_millis(50));
		};
		match status {
			None => failures.push(format!("{case}: no end within {time_limit:?}")),
			Some(s) if !s.success() => {
				let stderr = std::fs::read_to_string(&log).unwrap_or_default();
				let tail: Vec<&str> = stderr.lines().rev().take(3).collect();
				failures.push(format!(
					"{case}: {s}: {}",
					tail.into_iter().rev().collect::<Vec<_>>().join("\n")
				));
			}
			Some(_) => {}
		}
	}
	assert!(failures.is_empty(), "{}", failures.join("\n"));
}
