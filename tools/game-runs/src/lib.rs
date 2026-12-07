#![forbid(unsafe_code)]
//! Runs of the game executable that the build links (Civ3Remaster), each a
//! process of its own, for the tests that check it as a player starts it
//! (tests/runs). The gate names the executable in CIV3_GAME beside the
//! install in CIV3_DIR; without either, the tests skip.

use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, ExitStatus};
use std::sync::mpsc;
use std::time::{Duration, Instant};

/// A test's runs of the game, which share its time limit and its scratch
/// folder (removed when the case ends).
pub struct Case {
	game: PathBuf,
	install: PathBuf,
	scratch: tempfile::TempDir,
	limit: Duration,
	deadline: Instant,
}

/// A run's exit status and its output, stdout and stderr merged in the
/// order the game wrote them.
pub struct Run {
	pub status: ExitStatus,
	pub output: String,
}

/// A run going on, while its test talks to the game; `finish` waits for its
/// end.
pub struct Running {
	child: Child,
	output: mpsc::Receiver<Vec<u8>>,
	deadline: Instant,
	limit: Duration,
}

impl Running {
	/// The run's end; the test fails if the case's time runs out first.
	pub fn finish(mut self) -> Run {
		let left = self.deadline.saturating_duration_since(Instant::now());
		let (ended, output) = match self.output.recv_timeout(left) {
			Ok(output) => (true, output),
			Err(_) => {
				let _ = self.child.kill();
				(false, self.output.recv().unwrap())
			}
		};
		let status = self.child.wait().unwrap();
		let output = String::from_utf8_lossy(&output).into_owned();
		assert!(
			ended,
			"still running after {:?}, so killed; output:\n{output}",
			self.limit
		);
		Run { status, output }
	}
}

impl Case {
	/// None without CIV3_GAME or CIV3_DIR, so that the test skips.
	pub fn start(limit: Duration) -> Option<Case> {
		let game = PathBuf::from(std::env::var_os("CIV3_GAME")?);
		let install = PathBuf::from(std::env::var_os("CIV3_DIR")?);
		Some(Case {
			game,
			install,
			scratch: tempfile::Builder::new()
				.prefix("civ3-game-run-")
				.tempdir()
				.unwrap(),
			limit,
			deadline: Instant::now() + limit,
		})
	}

	pub fn install(&self) -> &Path {
		&self.install
	}

	pub fn scratch(&self) -> &Path {
		self.scratch.path()
	}

	/// The game, headless and deterministic, with its window offscreen and
	/// no sound. It finds the install through the CIV3_DIR it inherits.
	pub fn command(&self) -> Command {
		let mut command = Command::new(&self.game);
		command
			.env("SDL_VIDEO_DRIVER", "offscreen")
			.env("SDL_AUDIO_DRIVER", "dummy")
			.env("CIV3R_HEADLESS", "1")
			.env("CIV3R_DETERMINISTIC", "1");
		command
	}

	/// Runs `command` to its end; the test fails if the case's time runs
	/// out first.
	pub fn run(&self, command: Command) -> Run {
		self.spawn(command).finish()
	}

	/// Starts `command`, whose output is kept for its end.
	pub fn spawn(&self, mut command: Command) -> Running {
		let (mut reader, writer) = std::io::pipe().unwrap();
		command.stdout(writer.try_clone().unwrap()).stderr(writer);
		let child = command
			.spawn()
			.unwrap_or_else(|e| panic!("{}: {e}", self.game.display()));
		// The command holds copies of the pipe's writing end, and while any
		// stays open the reader never sees the output end.
		drop(command);
		let (send, output) = mpsc::channel();
		std::thread::spawn(move || {
			let mut output = Vec::new();
			let _ = reader.read_to_end(&mut output);
			let _ = send.send(output);
		});
		Running {
			child,
			output,
			deadline: self.deadline,
			limit: self.limit,
		}
	}

	/// The output of `command`, which must exit with status 0. `name` names
	/// the run in a failure.
	pub fn run_ok(&self, name: &str, command: Command) -> String {
		let run = self.run(command);
		assert!(
			run.status.success(),
			"{name}: exited with {}\n{}",
			run.status,
			run.output
		);
		run.output
	}

	/// An overlay folder `name` in the scratch folder whose latest save is
	/// the benchmark game, which the main menu's Load then offers first.
	pub fn bench_overlay(&self, name: &str) -> PathBuf {
		let overlay = self.scratch().join(name);
		let saves = overlay.join("Conquests/Saves/Bench");
		fs::create_dir_all(&saves).unwrap();
		let bench =
			Path::new(env!("CARGO_MANIFEST_DIR")).join("../../saves/benchmark_civ3complete.SAV");
		fs::copy(&bench, saves.join("bench.SAV"))
			.unwrap_or_else(|e| panic!("{}: {e}", bench.display()));
		fs::write(
			overlay.join("Conquests/conquests.ini"),
			"[Conquests]\r\nLatest Save=C:\\Civ3\\Conquests\\Saves\\Bench\\bench\r\n",
		)
		.unwrap();
		overlay
	}
}
