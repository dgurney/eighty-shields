//! The scripted session: its steps, from CIV3R_SCRIPT, the control socket or
//! the MCP server's calls, run as the window's pump takes in the host's
//! events, with the game whose state a step may read.

use civ3_window::{Game, automation};
use std::cell::{Cell, RefCell};
use std::collections::VecDeque;
use std::env;
use std::fs::{self, File};
use std::io::Write;
use std::path::{Path, PathBuf};
use std::sync::Mutex;
#[cfg(any(unix, feature = "mcp"))]
use std::time::Duration;
#[cfg(unix)]
use std::time::Instant;

use civ3_core::clock::{deterministic, now_us, trace};
use civ3_core::log::{Level, enabled, log};
use civ3_core::process::{self, exit};
use civ3_core::profile::{self, Phase};

use crate::screen::Frame;
use crate::screen::Screen;
use crate::script::Key;
use crate::script::{self, Button, Command, Input, NET_TIMEOUT, Origin, Step, Touch, Wait};
use crate::wait::{Idle, Outcome, RunningWait};

#[derive(Default)]
struct Engine {
	steps: VecDeque<Step>,
	completed: usize,
	active: Option<Active>,
	last_shot: Frame,
	recording: Option<Recording>,
	idle: Idle,
	dump_id: u32,
	// The MCP calls whose steps are queued or running, by number.
	#[cfg(feature = "mcp")]
	calls: std::collections::BTreeMap<u64, Pending>,
	#[cfg(feature = "mcp")]
	next_call: u64,
}

struct Recording {
	prefix: String,
	last: Frame,
	count: usize,
	error: Option<String>,
}

// An MCP call, its steps not all done: how many are left, and what those
// done answered.
#[cfg(feature = "mcp")]
struct Pending {
	call: civ3_mcp::Call,
	left: usize,
	parts: Vec<civ3_mcp::Part>,
}

struct Active {
	step: Step,
	wait: RunningWait,
	profile_start: u64,
}

thread_local! {
	static ENGINE: RefCell<Engine> = RefCell::default();
	static HELD_MODIFIERS: Cell<u16> = const { Cell::new(0) };
	#[cfg(unix)]
	static CONTROL_POLLED: Cell<Option<Instant>> = const { Cell::new(None) };
}

struct Controller {
	#[cfg(unix)]
	socket: Option<crate::control::Control>,
	#[cfg(feature = "mcp")]
	mcp: Option<civ3_mcp::Server>,
	log: Option<File>,
}

// Native exit callbacks can run after the game's thread locals are destroyed.
static CONTROL: Mutex<Controller> = Mutex::new(Controller {
	#[cfg(unix)]
	socket: None,
	#[cfg(feature = "mcp")]
	mcp: None,
	log: None,
});

enum Output {
	None,
	// Only MCP and the Unix control socket report text back, so a Windows
	// build without MCP produces it but never reads it.
	Text(#[cfg_attr(not(any(unix, feature = "mcp")), allow(dead_code))] String),
	#[cfg(feature = "mcp")]
	Png(Vec<u8>),
}

pub(crate) fn resolve_key(name: &str) -> Option<Key> {
	automation::key_from_name(name).map(|(code, modifier)| Key { code, modifier })
}

pub(crate) fn with_screen<T>(read: impl FnOnce(Screen<'_>) -> T) -> T {
	automation::read_screen(|width, height, pixels| {
		read(Screen {
			width,
			height,
			pitch: width as usize,
			pixels,
		})
	})
}

fn startup_error(message: &str) -> ! {
	eprintln!("{message}");
	std::process::exit(1)
}

// Queues ';'-separated steps after those already queued, as CIV3R_SCRIPT's
// are; exits with an error naming `where_` if one is malformed. The rule
// runner's cases queue the input a modal loop they start waits for.
pub fn load_script(text: &str, where_: &str) {
	let steps = match script::parse(text, where_, resolve_key) {
		Ok(steps) => steps,
		Err(errors) => startup_error(&errors.join("\n")),
	};
	let count = ENGINE.with_borrow_mut(|engine| {
		engine.steps.extend(steps);
		engine.steps.len()
	});
	log(
		Level::Info,
		format_args!("autotest: {count} scripted steps"),
	);
}

// Drops the steps not yet done, and the one running; whether there were
// any.
pub fn discard_steps() -> bool {
	ENGINE.with_borrow_mut(|engine| {
		let any = !engine.steps.is_empty() || engine.active.is_some();
		engine.steps.clear();
		engine.active = None;
		any
	})
}

// Parses CIV3R_SCRIPT and opens CIV3R_CONTROL, and joins the window's pump;
// exits with an error if either fails.
pub fn init() {
	automation::set_hooks(automation::Hooks {
		tick,
		next_due_us,
		wait_begin,
		wait_end,
		polled,
		charged,
	});
	profile::interval(Phase::Startup, 1);
	if env::var_os("CIV3R_NATIVE_PROFILE").is_some() {
		process::at_exit(profile::write);
	}
	if let Some(script) = env::var_os("CIV3R_SCRIPT") {
		let text = script
			.to_str()
			.unwrap_or_else(|| startup_error("CIV3R_SCRIPT must be valid UTF-8"));
		if let Some(path) = text.strip_prefix('@') {
			let file = fs::read_to_string(path)
				.unwrap_or_else(|_| startup_error(&format!("CIV3R_SCRIPT: cannot read {path}")));
			load_script(
				&script::file_steps(&file),
				&format!("CIV3R_SCRIPT file {path}"),
			);
		} else {
			load_script(text, "CIV3R_SCRIPT");
		}
	}
	if let Some(path) = env::var_os("CIV3R_CONTROL") {
		#[cfg(unix)]
		{
			let control = crate::control::Control::bind(path.as_ref())
				.unwrap_or_else(|err| startup_error(&err));
			CONTROL.lock().unwrap().socket = Some(control);
		}
		#[cfg(not(unix))]
		{
			let _ = path;
			startup_error("CIV3R_CONTROL: not supported on Windows; use CIV3R_SCRIPT");
		}
	}
	#[cfg(feature = "mcp")]
	start_mcp();
	if let Some(path) = env::var_os("CIV3R_CONTROL_LOG") {
		let file = File::create(&path).unwrap_or_else(|_| {
			startup_error(&format!(
				"CIV3R_CONTROL_LOG: cannot write {}",
				Path::new(&path).display()
			))
		});
		CONTROL.lock().unwrap().log = Some(file);
	}
	if controlled() || CONTROL.lock().unwrap().log.is_some() {
		process::at_exit(close_control);
	}
}

// The MCP server, where CIV3R_MCP or the settings' [MCP] Port give it a
// port. CIV3R_MCP must have its port; a port the settings give may be taken
// by another copy of the game, which this one then goes on without.
// Deterministic runs (tests, and agents' runs of their own) take no port from
// the settings: a test's game must not take the port a developer's agent
// connects to, nor change how its session ends, as a controller does.
#[cfg(feature = "mcp")]
fn start_mcp() {
	let (port, asked) = match env::var_os("CIV3R_MCP") {
		Some(value) => {
			let port = value
				.to_str()
				.and_then(|text| text.parse::<u16>().ok())
				.unwrap_or_else(|| startup_error("CIV3R_MCP: give a port from 0 to 65535"));
			(port, true)
		}
		None if deterministic() => return,
		None => (civ3_io::config::current().mcp_port, false),
	};
	if !asked && port == 0 {
		return;
	}
	match civ3_mcp::start(port) {
		Ok(server) => CONTROL.lock().unwrap().mcp = Some(server),
		Err(error) if asked => startup_error(&format!("CIV3R_MCP: {error}")),
		Err(error) => log(
			Level::Warn,
			format_args!("MCP: {error} (the settings' [MCP] Port); going on without it"),
		),
	}
}

fn close_control() {
	let mut controller = CONTROL.lock().unwrap();
	controller.log = None;
	#[cfg(unix)]
	{
		controller.socket = None;
	}
	#[cfg(feature = "mcp")]
	{
		controller.mcp = None;
	}
}

fn control_open() -> bool {
	#[cfg(unix)]
	return CONTROL.lock().unwrap().socket.is_some();
	#[cfg(not(unix))]
	false
}

#[cfg(feature = "mcp")]
fn mcp_open() -> bool {
	CONTROL.lock().unwrap().mcp.is_some()
}

// Whether a controller (the control socket or the MCP server) may give
// steps at any time.
fn controlled() -> bool {
	#[cfg(feature = "mcp")]
	if mcp_open() {
		return true;
	}
	control_open()
}

#[cfg(unix)]
fn answer(text: &str) {
	if let Some(control) = &mut CONTROL.lock().unwrap().socket {
		control.answer(text);
	}
}

#[cfg(unix)]
fn read_control() {
	let steps = CONTROL
		.lock()
		.unwrap()
		.socket
		.as_mut()
		.unwrap()
		.read_steps(resolve_key, || {
			ENGINE.with_borrow_mut(|engine| {
				engine
					.active
					.as_mut()
					.is_some_and(|active| active.wait.cancel(now_us()))
			})
		});
	ENGINE.with_borrow_mut(|engine| engine.steps.extend(steps));
}

// In deterministic mode the game's clock runs only as the controllers'
// steps do: waits for the next step.
fn block_for_steps() {
	while ENGINE.with_borrow(|engine| engine.steps.is_empty()) {
		#[cfg(unix)]
		if control_open() {
			read_control();
		}
		#[cfg(feature = "mcp")]
		take_calls();
		if !ENGINE.with_borrow(|engine| engine.steps.is_empty()) {
			break;
		}
		wait_for_controllers();
		if automation::window_quit_requested() {
			log(Level::Info, format_args!("window closed; exiting"));
			exit(0);
		}
	}
}

// Waits a moment for the control socket's next line or else the MCP
// server's next call.
fn wait_for_controllers() {
	#[cfg(unix)]
	if let Some(socket) = &CONTROL.lock().unwrap().socket {
		socket.wait_readable();
		#[cfg(feature = "mcp")]
		return;
	}
	#[cfg(feature = "mcp")]
	{
		let call = CONTROL
			.lock()
			.unwrap()
			.mcp
			.as_ref()
			.and_then(|server| server.wait(Duration::from_millis(50)));
		if let Some(call) = call {
			queue_call(call);
		}
	}
}

// The MCP server's waiting calls queued as steps, and those whose clients
// have gone dropped.
#[cfg(feature = "mcp")]
fn take_calls() {
	loop {
		let call = CONTROL
			.lock()
			.unwrap()
			.mcp
			.as_ref()
			.and_then(civ3_mcp::Server::take);
		let Some(call) = call else {
			break;
		};
		queue_call(call);
	}
	ENGINE.with_borrow_mut(|engine| {
		let gone: Vec<u64> = engine
			.calls
			.iter()
			.filter(|(_, pending)| pending.call.abandoned())
			.map(|(&id, _)| id)
			.collect();
		for id in gone {
			log(
				Level::Info,
				format_args!("MCP: call {id} abandoned by its client"),
			);
			engine.calls.remove(&id);
			engine.steps.retain(|step| step.origin != Origin::Mcp(id));
			if engine
				.active
				.as_ref()
				.is_some_and(|active| active.step.origin == Origin::Mcp(id))
			{
				engine.active = None;
			}
		}
	});
}

// A call's steps queued after those already queued, or its answer where it
// has none or cannot run.
#[cfg(feature = "mcp")]
fn queue_call(call: civ3_mcp::Call) {
	use crate::mcp::Task;
	let tasks = match crate::mcp::tasks(&call.request) {
		Ok(tasks) => tasks,
		Err(error) => return call.answer(Err(error)),
	};
	let id = ENGINE.with_borrow_mut(|engine| {
		engine.next_call += 1;
		engine.next_call
	});
	let origin = Origin::Mcp(id);
	let mut steps = Vec::new();
	for task in tasks {
		let step = match task {
			Task::Line(line) => match script::control_step(&line, origin, resolve_key) {
				Some(Ok(step)) => step,
				Some(Err(error)) => return call.answer(Err(error)),
				None => continue,
			},
			Task::Capture => Step {
				at: None,
				line: String::from("mcp screenshot"),
				command: Command::Capture,
				origin,
			},
			Task::Query(query) => Step {
				at: None,
				line: format!("mcp {query:?}"),
				command: Command::Query(query),
				origin,
			},
		};
		steps.push(step);
	}
	if steps.is_empty() {
		return call.answer(Ok(Vec::new()));
	}
	ENGINE.with_borrow_mut(|engine| {
		engine.calls.insert(
			id,
			Pending {
				call,
				left: steps.len(),
				parts: Vec::new(),
			},
		);
		engine.steps.extend(steps);
	});
}

// A call's step done: the call answered once its last step is done, or at
// once where the step failed, its other steps dropped.
#[cfg(feature = "mcp")]
fn call_step_done(id: u64, outcome: Result<Output, String>) {
	let done = ENGINE.with_borrow_mut(|engine| {
		let pending = engine.calls.get_mut(&id)?;
		match outcome {
			Ok(result) => {
				match result {
					Output::None => {}
					Output::Text(text) if !text.is_empty() => {
						pending.parts.push(civ3_mcp::Part::Text(text));
					}
					Output::Text(_) => {}
					Output::Png(bytes) => pending.parts.push(civ3_mcp::Part::Png(bytes)),
				}
				pending.left -= 1;
				if pending.left != 0 {
					return None;
				}
				let pending = engine.calls.remove(&id)?;
				Some((pending.call, Ok(pending.parts)))
			}
			Err(error) => {
				engine.steps.retain(|step| step.origin != Origin::Mcp(id));
				let pending = engine.calls.remove(&id)?;
				Some((pending.call, Err(error)))
			}
		}
	});
	if let Some((call, reply)) = done {
		call.answer(reply);
	}
}

fn log_step(line: &str, start_us: u64) {
	if let Some(file) = &mut CONTROL.lock().unwrap().log {
		let newline = if cfg!(windows) { "\r\n" } else { "\n" };
		let _ = write!(file, "{} {line}{newline}", start_us / 1000);
	}
}

fn finish(step: &Step, start_us: u64, profile_start: u64, mut outcome: Result<Output, String>) {
	let interval = if matches!(step.command, Command::Wait(_)) {
		Phase::Wait
	} else {
		Phase::Input
	};
	profile::interval(interval, profile_start);
	if outcome.is_ok()
		&& deterministic()
		&& let Err(error) = civ3_net::flush(NET_TIMEOUT)
	{
		outcome = Err(format!("net: {error}"));
	}
	if outcome.is_ok() && step.command.recorded() {
		log_step(&step.line, start_us);
	}
	if let Err(error) = &outcome {
		// An MCP call's failure is its client's to handle.
		#[cfg(feature = "mcp")]
		let level = if matches!(step.origin, Origin::Mcp(_)) {
			Level::Warn
		} else {
			Level::Error
		};
		#[cfg(not(feature = "mcp"))]
		let level = Level::Error;
		log(level, format_args!("autotest: {}: {error}", step.line));
	}
	match step.origin {
		Origin::Script => {
			if outcome.is_err() {
				exit(1);
			}
		}
		#[cfg(unix)]
		Origin::Control => match outcome {
			Ok(Output::None) => answer("ok"),
			Ok(Output::Text(result)) if result.is_empty() => answer("ok"),
			Ok(Output::Text(result)) => answer(&format!("ok {result}")),
			#[cfg(feature = "mcp")]
			Ok(Output::Png(_)) => unreachable!(),
			Err(error) => answer(&format!("error: {error}")),
		},
		#[cfg(feature = "mcp")]
		Origin::Mcp(id) => call_step_done(id, outcome),
	}
}

fn mouse(button: Button) -> automation::MouseButton {
	match button {
		Button::Left => automation::MouseButton::Left,
		Button::Middle => automation::MouseButton::Middle,
		Button::Right => automation::MouseButton::Right,
	}
}

fn inject(game: &mut dyn Game, input: &Input) {
	match *input {
		Input::Move(x, y) => automation::move_pointer(x, y),
		Input::Click(x, y, button) => {
			automation::move_pointer(x, y);
			automation::mouse_button(x, y, mouse(button), true);
			automation::mouse_button(x, y, mouse(button), false);
		}
		Input::Mouse(x, y, button, down) => {
			automation::move_pointer(x, y);
			automation::mouse_button(x, y, mouse(button), down);
		}
		Input::Wheel(notches) => automation::wheel(notches),
		Input::Touch(phase, finger, x, y) => {
			let phase = match phase {
				Touch::Down => automation::TouchPhase::Down,
				Touch::Move => automation::TouchPhase::Move,
				Touch::Up => automation::TouchPhase::Up,
			};
			automation::touch(phase, finger, x, y);
		}
		Input::Focus(gained) => {
			automation::focus(gained);
			if !gained {
				HELD_MODIFIERS.set(0);
			}
		}
		Input::Close => automation::close_window(game),
		Input::Resize(w, h) => automation::resize(w, h),
		Input::Key(key, ref modifiers) => {
			let held = HELD_MODIFIERS.get();
			let wanted = modifiers.iter().fold(held, |mask, m| mask | m.modifier);
			for m in modifiers.iter().filter(|m| m.modifier & held == 0) {
				automation::key_event(m.code, true, wanted);
			}
			automation::key_event(key.code, true, wanted);
			automation::key_event(key.code, false, wanted);
			for m in modifiers.iter().filter(|m| m.modifier & held == 0) {
				automation::key_event(m.code, false, held);
			}
		}
		Input::KeyHold(key, down) => {
			let held = HELD_MODIFIERS.get();
			let held = if down {
				held | key.modifier
			} else {
				held & !key.modifier
			};
			HELD_MODIFIERS.set(held);
			automation::key_event(key.code, down, held);
		}
		Input::Type(ref text) => {
			let held = HELD_MODIFIERS.get();
			let shift = resolve_key("shift").unwrap().modifier;
			for ch in text.bytes() {
				let modifiers = if ch.is_ascii_uppercase() {
					held | shift
				} else {
					held
				};
				let key = u32::from(ch.to_ascii_lowercase());
				automation::key_event(key, true, modifiers);
				automation::key_event(key, false, modifiers);
			}
		}
	}
	let now = now_us();
	ENGINE.with_borrow_mut(|engine| engine.idle.input_queued(now));
}

fn save_frame(frame: &Frame, path: &Path) -> bool {
	match frame.save_png(path) {
		Ok(()) => {
			log(
				Level::Info,
				format_args!("screenshot saved to {}", path.display()),
			);
			true
		}
		Err(error) => {
			log(
				Level::Warn,
				format_args!("screenshot {}: {error}", path.display()),
			);
			false
		}
	}
}

fn record_frame() {
	ENGINE.with_borrow_mut(|engine| {
		let recording = engine.recording.as_mut().unwrap();
		let next =
			with_screen(|screen| (!screen.matches(&recording.last)).then(|| screen.snapshot()));
		let Some(frame) = next else { return };
		let path = format!("{}-{:04}.png", recording.prefix, recording.count);
		if save_frame(&frame, Path::new(&path)) {
			recording.last = frame;
			recording.count += 1;
		} else {
			recording.error = Some(format!("cannot save {path}"));
			automation::observe_frames(None);
		}
	});
}

fn hash(game: &mut dyn Game) -> String {
	let id = ENGINE.with_borrow_mut(|engine| {
		let id = engine.dump_id;
		engine.dump_id += 1;
		id
	});
	let path =
		env::var_os("CIV3R_VALUE_DUMP").map(|dir| Path::new(&dir).join(format!("{id}_values.txt")));
	let value = {
		let _measured = profile::Span::new(Phase::ValueHash);
		game.value_hash(path.as_deref())
	};
	let mut result = String::new();
	if let Some(value) = value {
		log(
			Level::Info,
			format_args!(
				"autotest: value hash {:016x} ({} pointers hashed as not null)",
				value.hash, value.elsewhere
			),
		);
		result = format!("{:016x} ", value.hash);
		trace(format_args!("value hash {:016x}", value.hash));
	}
	let screen = {
		let _measured = profile::Span::new(Phase::ScreenHash);
		with_screen(|screen| screen.hash())
	};
	log(
		Level::Info,
		format_args!("autotest: screen hash {screen:016x}"),
	);
	use std::fmt::Write as _;
	write!(result, "{screen:016x}").unwrap();
	result
}

fn run(game: &mut dyn Game, command: &Command) -> Result<Output, String> {
	match command {
		Command::Input(input) => inject(game, input),
		Command::Shot(path) => {
			let frame = with_screen(|screen| screen.snapshot());
			if !save_frame(&frame, Path::new(path)) {
				return Err(format!("cannot save {path}"));
			}
			ENGINE.with_borrow_mut(|engine| engine.last_shot = frame);
			return Ok(Output::Text(path.clone()));
		}
		Command::StartFrames(prefix) => {
			if ENGINE.with_borrow(|engine| engine.recording.is_some()) {
				return Err("already recording frames".to_owned());
			}
			ENGINE.with_borrow_mut(|engine| {
				engine.recording = Some(Recording {
					prefix: prefix.clone(),
					last: Frame::default(),
					count: 0,
					error: None,
				});
			});
			automation::observe_frames(Some(record_frame));
			record_frame();
		}
		Command::StopFrames => {
			automation::observe_frames(None);
			let recording = ENGINE
				.with_borrow_mut(|engine| engine.recording.take())
				.ok_or("not recording frames")?;
			if let Some(error) = recording.error {
				return Err(error);
			}
			return Ok(Output::Text(recording.count.to_string()));
		}
		Command::PresentedShot(path, w, h) => {
			if !automation::presented_shot(Path::new(path), *w, *h) {
				return Err(format!("cannot save {path}"));
			}
			return Ok(Output::Text(path.clone()));
		}
		Command::Hash => return Ok(Output::Text(hash(game))),
		Command::State => return Ok(Output::Text(state_report())),
		#[cfg(feature = "mcp")]
		Command::Capture => {
			return with_screen(|screen| screen.snapshot())
				.png()
				.map(Output::Png)
				.map_err(|error| format!("cannot take a screenshot: {error}"));
		}
		#[cfg(feature = "mcp")]
		Command::Query(query) => return game.query(query).map(Output::Text),
		Command::Dialog(path) => {
			automation::answer_dialog((path != "cancel").then(|| PathBuf::from(path)))
		}
		Command::NetWait(players, timeout) => {
			if let Err(error) = civ3_net::wait_players(*players, *timeout) {
				return Err(format!("net: {error}"));
			}
		}
		// The peers must hear the departure before the controller's reply.
		Command::Quit => civ3_net::leave_silently(),
		Command::Wait(_) | Command::Cancel => unreachable!(),
	}
	Ok(Output::None)
}

fn start(game: &mut dyn Game, step: Step) {
	let profile_start = profile::stamp();
	if deterministic() {
		civ3_net::take();
	}
	let now = now_us();
	trace(format_args!("step {}", step.line));
	if enabled(Level::Info) {
		log(
			Level::Info,
			format_args!("autotest: {} ({})", step.line, state_report()),
		);
	}
	if let Command::Wait(kind) = step.command {
		let frame = match kind {
			Wait::Change(_) => ENGINE
				.with_borrow(|engine| {
					(!engine.last_shot.is_empty()).then(|| engine.last_shot.clone())
				})
				.unwrap_or_else(|| with_screen(|screen| screen.snapshot())),
			Wait::Stable { .. } => with_screen(|screen| screen.snapshot()),
			_ => Frame::default(),
		};
		let wait = RunningWait::new(kind, now, frame);
		ENGINE.with_borrow_mut(|engine| {
			engine.active = Some(Active {
				step,
				wait,
				profile_start,
			})
		});
		return;
	}
	let result = run(game, &step.command);
	finish(&step, now, profile_start, result);
	if step.command == Command::Quit {
		exit(0);
	}
}

fn wait_over() -> bool {
	let Some(mut active) = ENGINE.with_borrow_mut(|engine| engine.active.take()) else {
		return true;
	};
	let now = now_us();
	let idle = if matches!(active.wait.kind, Wait::Idle(_)) {
		let cursor = automation::cursor();
		ENGINE.with_borrow(|engine| engine.idle.duration(now, cursor))
	} else {
		0
	};
	let outcome = active.wait.check(now, idle, |frame| {
		with_screen(|screen| {
			if screen.matches(frame) {
				return false;
			}
			if matches!(active.step.command, Command::Wait(Wait::Stable { .. })) {
				*frame = screen.snapshot();
			}
			true
		})
	});
	let result = match outcome {
		Outcome::Pending => {
			ENGINE.with_borrow_mut(|engine| engine.active = Some(active));
			return false;
		}
		Outcome::Done => Ok(if matches!(active.wait.kind, Wait::Time(_)) {
			Output::None
		} else {
			Output::Text(state_report())
		}),
		Outcome::Cancelled(ms) | Outcome::TimedOut(ms) => {
			let what = if matches!(outcome, Outcome::Cancelled(_)) {
				"cancelled"
			} else {
				"timed out"
			};
			log_step(&format!("wait {ms}"), active.wait.start_us);
			Err(format!("{what} after {ms} ms ({})", state_report()))
		}
	};
	finish(
		&active.step,
		active.wait.start_us,
		active.profile_start,
		result,
	);
	true
}

pub(crate) fn tick(game: &mut dyn Game) {
	if !automation::display_ready() {
		return;
	}
	#[cfg(unix)]
	if control_open() {
		let now = Instant::now();
		if CONTROL_POLLED
			.get()
			.is_none_or(|last| now - last >= Duration::from_millis(5))
		{
			CONTROL_POLLED.set(Some(now));
			read_control();
		}
	}
	#[cfg(feature = "mcp")]
	take_calls();
	loop {
		if !wait_over() {
			return;
		}
		if ENGINE.with_borrow(|engine| engine.steps.is_empty()) {
			if !(controlled() && deterministic()) {
				return;
			}
			block_for_steps();
		}
		#[cfg(target_os = "linux")]
		{
			let completed = ENGINE.with_borrow(|engine| engine.completed);
			if let Some(suffix) = crate::prefix::fork_prefix(completed) {
				ENGINE.with_borrow_mut(|engine| engine.steps.clear());
				load_script(&suffix, "prefix suffix");
			}
		}
		#[cfg(not(target_os = "linux"))]
		if env::var_os("CIV3R_PREFIX_PLAN").is_some() {
			process::exit_at_once(77);
		}
		let step = ENGINE.with_borrow_mut(|engine| {
			if engine
				.steps
				.front()?
				.at
				.is_some_and(|at| at > now_us() / 1000)
			{
				return None;
			}
			engine.completed += 1;
			engine.steps.pop_front()
		});
		let Some(step) = step else {
			return;
		};
		start(game, step);
	}
}

pub(crate) fn next_due_us() -> u64 {
	ENGINE.with_borrow(|engine| {
		if let Some(active) = &engine.active {
			return active.wait.next_due_us();
		}
		engine.steps.front().map_or(u64::MAX, |step| {
			step.at.map_or_else(now_us, |at| at.wrapping_mul(1000))
		})
	})
}

fn wait_begin() {
	let (now, cursor, sites) = (now_us(), automation::cursor(), crate::sites::current());
	ENGINE.with_borrow_mut(|engine| engine.idle.begin(now, cursor, sites));
}

fn wait_end() {
	let now = now_us();
	ENGINE.with_borrow_mut(|engine| engine.idle.end(now));
}

fn polled() {
	let (now, cursor, sites) = (now_us(), automation::cursor(), crate::sites::current());
	ENGINE.with_borrow_mut(|engine| engine.idle.looked(now, cursor, sites));
}

// The main thread spent `us` in a modelled cost (the window's blits), which
// is not work: it does not count towards the gaps between looks for input.
pub fn charged(us: u64) {
	ENGINE.with_borrow_mut(|engine| engine.idle.charged(us));
}

pub(crate) fn state_report() -> String {
	let (now, cursor) = (now_us(), automation::cursor());
	ENGINE.with_borrow(|engine| engine.idle.report(now, cursor))
}
