//! Shared harness for city and UI tests on committed saves: loads a save
//! headlessly in a child process with engine and interface state initialized,
//! and hashes rendered surface pixels and output values.

use std::path::{Path, PathBuf};
use std::sync::MutexGuard;

use civ3_core::hash::{FNV_BASIS, fnv1a64};
use civ3_engine::pcx::SurfaceOwner;
use civ3_game::interface::Interface;
use civ3_game::testing::load::{Scratch, Session};
use civ3_jgl::graphsy::Graphsy;

use crate::engine::engine_start::engine_start;
use crate::engine::form::SurfaceAt;
use crate::main_screen::MainScreen;
use crate::state::{InterfaceState, UiCx};

/// A save loaded, with its scratch folder and the platform's files held.
pub struct Loaded {
	pub session: Session,
	pub ui: Box<InterfaceState>,
	_files: MutexGuard<'static, ()>,
	_scratch: Scratch,
}

impl Loaded {
	pub fn cx(&mut self) -> UiCx<'_> {
		UiCx::new(&mut self.session.gs, &mut self.session.es, &mut self.ui)
	}
}

fn repo_saves() -> PathBuf {
	Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves")
}

/// The committed save `save` loaded headlessly: the rules harness's
/// start-up, the interface's state made, `before` run on it (the
/// interface's static objects' constructors), the engine started as the
/// game starts it, at the harness's mode of 1024 by 768 by 16 bits, `after`
/// run (the screens' start-up), and the save loaded, its screen player the
/// main screen's.
pub fn load(
	install: &Path,
	save: &str,
	before: impl FnOnce(&mut UiCx<'_>),
	after: impl FnOnce(&mut UiCx<'_>),
) -> Loaded {
	let install = std::fs::canonicalize(install).unwrap();
	let scratch = Scratch::new("city-saves");
	let conquests = scratch.path().join("Conquests");
	let folder = conquests.join("Saves").join("RuleTest");
	std::fs::create_dir_all(&folder).unwrap();
	// The rules harness's preferences: no sound, no force feedback and
	// no AI patrol.
	std::fs::write(
		conquests.join("conquests.ini"),
		b"[Conquests]\r\nNoSound=1\r\nNoForceFeedback=1\r\nNoAIPatrol=1\r\n",
	)
	.unwrap();
	std::fs::copy(repo_saves().join(save), folder.join("test.SAV")).unwrap();
	let guard = crate::testing::files(
		install.clone(),
		civ3_io::vfs::GAME_FOLDER,
		Some(scratch.path().to_path_buf()),
	);
	let mut session = Session::start();
	let ui = Box::new(InterfaceState::new(&mut session.es));
	let mut loaded = Loaded {
		session,
		ui,
		_files: guard,
		_scratch: scratch,
	};
	{
		let mut cx = loaded.cx();
		before(&mut cx);
		let title = b"Sid Meier's Civilization III: Complete";
		assert_eq!(
			engine_start(&mut cx, Some(b"jgl.dll"), title, 0x9a87, 0x8b),
			0
		);
		let graphics = cx.es.window_graphics().expect("the engine's graphics");
		assert_eq!(Graphsy::set_mode(&mut cx, graphics, 1024, 768, 16), 0);
		Graphsy::start(&mut cx);
		after(&mut cx);
	}
	assert_eq!(
		loaded.session.load(b"Saves\\RuleTest\\test.SAV"),
		0,
		"{save} loads"
	);
	// The player whose screen it is, which the save's CNSL record gave the
	// headless interface and gives the main screen in the game's load.
	let main = loaded.ui.main_screen.id;
	let player = Interface::screen_player(&loaded.session.ui);
	loaded.ui.windows.part_mut::<MainScreen>(main).screen_player = player;
	loaded
}

/// The prefix of a child's lines of results on its output.
const RESULT_PREFIX: &str = "city-test: ";

/// A child's line of results.
pub fn report(line: &str) {
	println!("{RESULT_PREFIX}{line}");
}

/// Each of `saves` run in a child of its own of the test `test` (a game's
/// load takes the start-up's state), side by side, the child told its save
/// by `variable`: their lines of results, in the saves' order.
pub fn children(test: &str, variable: &str, saves: &[&str]) -> Vec<String> {
	let child = |save: &str| {
		let output = std::process::Command::new(std::env::current_exe().unwrap())
			.args(["--exact", test, "--nocapture", "--test-threads=1"])
			.env(variable, save)
			.env("CIV3R_DETERMINISTIC", "1")
			.env_remove("DISPLAY")
			.env_remove("WAYLAND_DISPLAY")
			.output()
			.unwrap();
		assert!(
			output.status.success(),
			"{save}: {}",
			String::from_utf8_lossy(&output.stderr).trim_end()
		);
		String::from_utf8_lossy(&output.stdout)
			.lines()
			// libtest's line of the test's name runs on into the child's
			// first line.
			.filter_map(|line| {
				line.find(RESULT_PREFIX)
					.map(|at| line[at + RESULT_PREFIX.len()..].to_string())
			})
			.collect::<Vec<_>>()
	};
	std::thread::scope(|scope| {
		let running: Vec<_> = saves
			.iter()
			.map(|&save| scope.spawn(move || child(save)))
			.collect();
		running
			.into_iter()
			.flat_map(|c| c.join().unwrap())
			.collect()
	})
}

/// The digest of a surface's pixels, each as get_pixel reads it, four
/// bytes little-endian, row by row.
pub fn pixels_digest(cx: &mut UiCx<'_>, at: SurfaceAt) -> u64 {
	let mut hash = FNV_BASIS;
	cx.with_surface(at, |calls, s| {
		let es = calls.es();
		let Some(jgl) = s.jgl_surface else {
			return;
		};
		let (w, h) = {
			let j = &es.jgl_state.surfaces[jgl];
			(j.get_width(), j.get_height())
		};
		let mut row = Vec::with_capacity(w as usize * 4);
		for y in 0..h {
			row.clear();
			for x in 0..w {
				row.extend_from_slice(&s.get_pixel(es, x, y).to_le_bytes());
			}
			hash = fnv1a64(&row, hash);
		}
	});
	hash
}

pub fn words_digest(words: &[i32]) -> u64 {
	let bytes: Vec<u8> = words.iter().flat_map(|w| w.to_le_bytes()).collect();
	fnv1a64(&bytes, FNV_BASIS)
}
