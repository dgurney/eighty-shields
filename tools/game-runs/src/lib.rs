#![forbid(unsafe_code)]
//! Runs of the game executable that the build links (EightyShields), each a
//! process of its own, for the tests that check it as a player starts it
//! (tests/runs). The gate names the executable in CIV3_GAME beside the
//! install in CIV3_DIR; without either, the tests skip.

use std::fs;
use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::{Child, Command, ExitStatus};
use std::sync::{Arc, Condvar, Mutex};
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

#[derive(Default)]
struct OutputBuffer {
	bytes: Vec<u8>,
	closed: bool,
}

/// A run going on, while its test talks to the game; `finish` waits for its
/// end.
pub struct Running {
	child: Child,
	output: Arc<(Mutex<OutputBuffer>, Condvar)>,
	deadline: Instant,
	limit: Duration,
}

impl Running {
	/// Waits until `parse` matches the output read so far; fails if the child
	/// exits first or the case's time runs out.
	#[track_caller]
	pub fn wait_output<T>(&mut self, mut parse: impl FnMut(&str) -> Option<T>) -> T {
		let (lock, ready) = &*self.output;
		let mut buffer = lock.lock().unwrap();
		loop {
			let text = String::from_utf8_lossy(&buffer.bytes);
			if let Some(found) = parse(&text) {
				return found;
			}
			if buffer.closed {
				let output = text.into_owned();
				drop(buffer);
				let status = self.child.wait().unwrap();
				panic!("exited ({status}) before expected output;\n{output}");
			}
			let left = self.deadline.saturating_duration_since(Instant::now());
			if left.is_zero() {
				let _ = self.child.kill();
				let output = text.into_owned();
				drop(buffer);
				let _ = self.child.wait();
				panic!(
					"still running after {:?} without expected output;\n{output}",
					self.limit
				);
			}
			let (next, _) = ready.wait_timeout(buffer, left).unwrap();
			buffer = next;
		}
	}

	/// The run's end; the test fails if the case's time runs out first.
	pub fn finish(mut self) -> Run {
		let (lock, ready) = &*self.output;
		let mut buffer = lock.lock().unwrap();
		let mut ended = true;
		while !buffer.closed {
			let left = self.deadline.saturating_duration_since(Instant::now());
			if left.is_zero() {
				ended = false;
				let _ = self.child.kill();
				buffer = ready.wait(buffer).unwrap();
				break;
			}
			let (next, _) = ready.wait_timeout(buffer, left).unwrap();
			buffer = next;
		}
		let output = String::from_utf8_lossy(&buffer.bytes).into_owned();
		drop(buffer);
		let status = self.child.wait().unwrap();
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
	/// no sound. Only the test's own preferences should affect its script.
	pub fn command(&self) -> Command {
		self.command_hiding(&[])
	}

	/// Hide additional install paths while keeping the overlay's files visible.
	pub fn command_hiding(&self, paths: &[&str]) -> Command {
		// Quick Start inherits the last faction and turn preferences from the
		// install unless the overlay supplies or hides conquests.ini.
		let mut hidden = vec!["Conquests/conquests.ini"];
		hidden.extend_from_slice(paths);
		let mut command = Command::new(&self.game);
		command
			.env("CIV3R_OVERLAY_HIDE", hidden.join(","))
			.env("CIV3R_SETTINGS", self.scratch().join("eightyshields.ini"))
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
		let output = Arc::new((Mutex::new(OutputBuffer::default()), Condvar::new()));
		let writer_output = Arc::clone(&output);
		std::thread::spawn(move || {
			let mut chunk = [0u8; 4096];
			loop {
				match reader.read(&mut chunk) {
					Ok(0) | Err(_) => break,
					Ok(n) => {
						let (lock, ready) = &*writer_output;
						lock.lock().unwrap().bytes.extend_from_slice(&chunk[..n]);
						ready.notify_all();
					}
				}
			}
			let (lock, ready) = &*writer_output;
			lock.lock().unwrap().closed = true;
			ready.notify_all();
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
