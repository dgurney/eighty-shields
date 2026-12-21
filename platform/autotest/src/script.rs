use std::collections::VecDeque;

const IDLE_TIMEOUT: u64 = 600_000;
const SCREEN_TIMEOUT: u64 = 60_000;
const STABLE_MS: u64 = 500;
pub(crate) const NET_TIMEOUT: u64 = 60_000;

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub(crate) enum Button {
	Left,
	Middle,
	Right,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub(crate) enum Touch {
	Down,
	Move,
	Up,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub(crate) struct Key {
	pub code: u32,
	pub modifier: u16,
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub(crate) enum Wait {
	Time(u64),
	Idle(u64),
	Change(u64),
	Stable { ms: u64, timeout: u64 },
}

impl Wait {
	pub fn deadline_ms(self) -> u64 {
		match self {
			Self::Time(ms)
			| Self::Idle(ms)
			| Self::Change(ms)
			| Self::Stable { timeout: ms, .. } => ms,
		}
	}
}

#[derive(Debug, Eq, PartialEq)]
pub(crate) enum Input {
	Move(i32, i32),
	Click(i32, i32, Button),
	Mouse(i32, i32, Button, bool),
	Wheel(i32),
	Touch(Touch, u64, i32, i32),
	Focus(bool),
	Close,
	Resize(u32, u32),
	Key(Key, Vec<Key>),
	KeyHold(Key, bool),
	Type(String),
}

#[derive(Debug, Eq, PartialEq)]
pub(crate) enum Command {
	Input(Input),
	// The screen as a PNG image, for an MCP call. Only the engine makes
	// these two, and test builds leave it out.
	#[cfg(feature = "mcp")]
	#[cfg_attr(test, allow(dead_code))]
	Capture,
	// The game's answer to an MCP call's query.
	#[cfg(feature = "mcp")]
	#[cfg_attr(test, allow(dead_code))]
	Query(civ3_window::Query),
	Shot(String),
	StartFrames(String),
	StopFrames,
	PresentedShot(String, i32, i32),
	Wait(Wait),
	Hash,
	State,
	NetWait(u32, u64),
	Dialog(String),
	Quit,
	Cancel,
}

impl Command {
	// Whether a recording of the session (CIV3R_CONTROL_LOG) keeps the step:
	// the MCP server's reads have no script form, and a replay needs none.
	pub fn recorded(&self) -> bool {
		match self {
			#[cfg(feature = "mcp")]
			Self::Capture | Self::Query(_) => false,
			_ => true,
		}
	}
}

// Who gave a step, and so who hears how it went.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub(crate) enum Origin {
	// CIV3R_SCRIPT, or a rule case: an error ends the session.
	Script,
	// The control socket, which takes each step's answer.
	#[cfg(any(unix, test))]
	Control,
	// The MCP server's call by its number, which takes its steps' answers
	// together.
	#[cfg(feature = "mcp")]
	Mcp(u64),
}

#[derive(Debug, Eq, PartialEq)]
pub(crate) struct Step {
	pub at: Option<u64>,
	pub line: String,
	pub command: Command,
	pub origin: Origin,
}

// Words split on the six ASCII whitespace characters.
fn words(line: &str) -> impl Iterator<Item = &str> {
	line.split(|c: char| matches!(c, ' ' | '\t'..='\r'))
		.filter(|word| !word.is_empty())
}

fn number<T: std::str::FromStr>(word: &str) -> Option<T> {
	if word.starts_with('+') {
		return None;
	}
	word.parse().ok()
}

fn position(x: &str, y: &str) -> Option<(i32, i32)> {
	Some((number(x)?, number(y)?))
}

fn dimensions(w: &str, h: &str) -> Option<(i32, i32)> {
	let (w, h) = position(w, h)?;
	(w > 0 && h > 0).then_some((w, h))
}

fn button(word: &str) -> Option<Button> {
	match word {
		"left" => Some(Button::Left),
		"middle" => Some(Button::Middle),
		"right" => Some(Button::Right),
		_ => None,
	}
}

fn keys(mut name: &str, resolve: impl Fn(&str) -> Option<Key>) -> Result<(Key, Vec<Key>), String> {
	let mut modifiers = Vec::new();
	while let Some((modifier, rest)) = name.split_once('+').filter(|(_, rest)| !rest.is_empty()) {
		if !matches!(modifier, "shift" | "ctrl" | "alt") {
			return Err(format!("key: unknown modifier {modifier}"));
		}
		modifiers.push(resolve(modifier).expect("SDL's left modifier keys"));
		name = rest;
	}
	let key = resolve(name).ok_or_else(|| format!("key: unknown key name {name}"))?;
	Ok((key, modifiers))
}

fn wait(args: &[&str]) -> Option<Wait> {
	match args {
		["idle"] => Some(Wait::Idle(IDLE_TIMEOUT)),
		["idle", timeout] => Some(Wait::Idle(number(timeout)?)),
		["change"] => Some(Wait::Change(SCREEN_TIMEOUT)),
		["change", timeout] => Some(Wait::Change(number(timeout)?)),
		["stable"] => Some(Wait::Stable {
			ms: STABLE_MS,
			timeout: SCREEN_TIMEOUT,
		}),
		["stable", ms] => Some(Wait::Stable {
			ms: number(ms)?,
			timeout: SCREEN_TIMEOUT,
		}),
		["stable", ms, timeout] => Some(Wait::Stable {
			ms: number(ms)?,
			timeout: number(timeout)?,
		}),
		[ms] => Some(Wait::Time(number(ms)?)),
		_ => None,
	}
}

fn command(
	cmd: &str,
	args: &[&str],
	resolve: impl Fn(&str) -> Option<Key>,
) -> Result<Command, String> {
	use Command::{Cancel, Dialog, Hash, NetWait, PresentedShot, Quit, Shot, State};
	let input = match cmd {
		"shot" => {
			return match args {
				[path] => Ok(Shot((*path).to_owned())),
				_ => Err(String::from("usage: shot <file.png>")),
			};
		}
		"frames" => {
			return match args {
				["start", prefix] => Ok(Command::StartFrames((*prefix).to_owned())),
				["stop"] => Ok(Command::StopFrames),
				_ => Err(String::from("usage: frames start <prefix> | frames stop")),
			};
		}
		"pshot" => {
			return match args {
				[path] => Ok(PresentedShot((*path).to_owned(), 0, 0)),
				[path, w, h] => dimensions(w, h)
					.map(|(w, h)| PresentedShot((*path).to_owned(), w, h))
					.ok_or_else(|| {
						String::from("pshot: width and height must be positive integers")
					}),
				_ => Err(String::from("usage: pshot <file.png> [width height]")),
			};
		}
		"resize" => match args {
			[w, h] => dimensions(w, h).map(|(w, h)| Input::Resize(w as u32, h as u32)),
			_ => None,
		}
		.ok_or("usage: resize <width> <height> (positive integers)")?,
		"mouse" => match args {
			[phase @ ("down" | "up"), x, y, rest @ ..] => position(x, y).and_then(|(x, y)| {
				let button = match rest {
					[] => Button::Left,
					[b] => button(b)?,
					_ => return None,
				};
				Some(Input::Mouse(x, y, button, *phase == "down"))
			}),
			_ => None,
		}
		.ok_or("usage: mouse down|up <x> <y> [left|right|middle]")?,
		"wheel" => match args {
			[n] => number(n)
				.filter(|n| (-273..=273).contains(n))
				.map(Input::Wheel),
			_ => None,
		}
		.ok_or("usage: wheel <notches in -273..273>")?,
		"focus" => match args {
			["lost"] => Input::Focus(false),
			["gained"] => Input::Focus(true),
			_ => return Err(String::from("usage: focus lost|gained")),
		},
		"move" => match args {
			[x, y] => position(x, y).map(|(x, y)| Input::Move(x, y)),
			_ => None,
		}
		.ok_or("usage: move <x> <y>")?,
		"click" => {
			let (x, y) = match args {
				[x, y] | [x, y, _] => position(x, y),
				_ => None,
			}
			.ok_or("usage: click <x> <y> [left|right|middle]")?;
			let button = if let [_, _, b] = args {
				button(b).ok_or("click: the button must be left, right or middle")?
			} else {
				Button::Left
			};
			Input::Click(x, y, button)
		}
		"touch" => match args {
			[phase, id, x, y] => position(x, y).zip(number(id)).and_then(|((x, y), id)| {
				let phase = match *phase {
					"down" => Touch::Down,
					"move" => Touch::Move,
					"up" => Touch::Up,
					_ => return None,
				};
				Some(Input::Touch(phase, id, x, y))
			}),
			_ => None,
		}
		.ok_or("usage: touch down|move|up <finger> <x> <y>")?,
		"key" | "keydown" | "keyup" => {
			if args.is_empty() {
				return Err(String::from("usage: key [shift+|ctrl+|alt+]<SDL key name>"));
			}
			// Some of SDL's names have a space ("Keypad 8").
			let (key, mods) = keys(&args.join(" "), resolve)?;
			if cmd == "key" {
				Input::Key(key, mods)
			} else if mods.is_empty() {
				Input::KeyHold(key, cmd == "keydown")
			} else {
				return Err(String::from(
					"keydown/keyup: give one key without modifiers",
				));
			}
		}
		"type" => match args {
			[text] if text.bytes().all(|b| b.is_ascii_alphanumeric()) => {
				Input::Type((*text).to_owned())
			}
			[_] => return Err(String::from("type: only letters and digits can be typed")),
			_ => return Err(String::from("usage: type <text>")),
		},
		"wait" => {
			return wait(args).map(Command::Wait).ok_or_else(|| {
				String::from(
					"usage: wait <ms> | idle [timeout] | change [timeout] | stable [ms [timeout]]",
				)
			});
		}
		"net" => {
			return match args {
				["wait", players] => number::<u64>(players).map(|n| NetWait(n as u32, NET_TIMEOUT)),
				["wait", players, ms] => number::<u64>(players)
					.zip(number(ms))
					.map(|(n, ms)| NetWait(n as u32, ms)),
				_ => None,
			}
			.ok_or_else(|| String::from("usage: net wait <players> [timeout]"));
		}
		"dialog" => {
			return if args.is_empty() {
				Err(String::from("usage: dialog <host path> | cancel"))
			} else {
				Ok(Dialog(args.join(" ")))
			};
		}
		"hash" | "state" | "close" | "quit" | "cancel" => {
			if !args.is_empty() {
				return Err(format!("{cmd} takes no arguments"));
			}
			return Ok(match cmd {
				"hash" => Hash,
				"state" => State,
				"quit" => Quit,
				"cancel" => Cancel,
				_ => Command::Input(Input::Close),
			});
		}
		_ => return Err(format!("unknown command {cmd}")),
	};
	Ok(Command::Input(input))
}

fn step(
	words: &[&str],
	origin: Origin,
	resolve: impl Fn(&str) -> Option<Key>,
) -> Result<Step, String> {
	let syntax = "expected \"[<ms>] <command> [args]\"";
	let (at, words) = if words[0].as_bytes()[0].is_ascii_digit() {
		(Some(number(words[0]).ok_or(syntax)?), &words[1..])
	} else {
		(None, words)
	};
	let (cmd, args) = words.split_first().ok_or(syntax)?;
	let command = command(cmd, args, resolve)?;
	Ok(Step {
		at,
		line: words.join(" "),
		command,
		origin,
	})
}

pub(crate) fn file_steps(contents: &str) -> String {
	contents
		.split('\n')
		.filter(|line| !line.starts_with('#'))
		.collect::<Vec<_>>()
		.join(";")
}

pub(crate) fn parse(
	text: &str,
	where_: &str,
	resolve: impl Fn(&str) -> Option<Key>,
) -> Result<VecDeque<Step>, Vec<String>> {
	let mut last_at = 0;
	let mut steps = VecDeque::new();
	let mut errors = Vec::new();
	for (i, item) in text.split(';').enumerate() {
		let words: Vec<_> = words(item).collect();
		if words.is_empty() {
			continue;
		}
		let parsed = step(&words, Origin::Script, &resolve).and_then(|step| {
			if step.at.is_some_and(|at| at < last_at) {
				Err(String::from("steps must be in time order"))
			} else {
				Ok(step)
			}
		});
		match parsed {
			Ok(step) if step.command == Command::Cancel => errors.push(format!(
				"{where_} step {}: cancel is for CIV3R_CONTROL only",
				i + 1
			)),
			Ok(step) => {
				last_at = step.at.unwrap_or(last_at);
				steps.push_back(step);
			}
			Err(err) => errors.push(format!("{where_} step {} (\"{item}\"): {err}", i + 1)),
		}
	}
	if errors.is_empty() {
		Ok(steps)
	} else {
		Err(errors)
	}
}

// A step of a controller's (the control socket's, or an MCP call's when
// `origin` says so), none for a comment or an empty line.
#[cfg(any(unix, feature = "mcp", test))]
pub(crate) fn control_step(
	line: &str,
	origin: Origin,
	resolve: impl Fn(&str) -> Option<Key>,
) -> Option<Result<Step, String>> {
	let words: Vec<_> = words(line).collect();
	if words.first()?.starts_with('#') {
		return None;
	}
	Some(step(&words, origin, resolve))
}

#[cfg(test)]
mod tests {
	use super::*;

	fn resolve(name: &str) -> Option<Key> {
		let (code, modifier) = match name {
			"shift" => (1, 1),
			"ctrl" => (2, 2),
			"alt" => (3, 4),
			"RETURN" => (13, 0),
			"+" => (43, 0),
			"Keypad 8" => (56, 0),
			_ => return None,
		};
		Some(Key { code, modifier })
	}

	#[test]
	fn complete_grammar() {
		use Command::*;
		let key = |name| resolve(name).unwrap();
		let cases: &[(&str, Command)] = &[
			("shot /tmp/a.png", Shot(String::from("/tmp/a.png"))),
			("frames start era", StartFrames(String::from("era"))),
			("frames stop", StopFrames),
			("pshot a.png", PresentedShot(String::from("a.png"), 0, 0)),
			(
				"pshot a.png 1024 768",
				PresentedShot(String::from("a.png"), 1024, 768),
			),
			("move -2 400", Input(super::Input::Move(-2, 400))),
			(
				"click 300 400",
				Input(super::Input::Click(300, 400, Button::Left)),
			),
			(
				"click 300 400 right",
				Input(super::Input::Click(300, 400, Button::Right)),
			),
			(
				"mouse down 30 40 middle",
				Input(super::Input::Mouse(30, 40, Button::Middle, true)),
			),
			(
				"mouse up 30 40 left",
				Input(super::Input::Mouse(30, 40, Button::Left, false)),
			),
			("wheel -273", Input(super::Input::Wheel(-273))),
			(
				"touch down 18446744073709551615 30 40",
				Input(super::Input::Touch(Touch::Down, u64::MAX, 30, 40)),
			),
			(
				"touch move 1 31 41",
				Input(super::Input::Touch(Touch::Move, 1, 31, 41)),
			),
			(
				"touch up 1 31 41",
				Input(super::Input::Touch(Touch::Up, 1, 31, 41)),
			),
			("focus lost", Input(super::Input::Focus(false))),
			("focus gained", Input(super::Input::Focus(true))),
			("close", Input(super::Input::Close)),
			("resize 1024 800", Input(super::Input::Resize(1024, 800))),
			(
				"key shift+ctrl+alt+RETURN",
				Input(super::Input::Key(
					key("RETURN"),
					vec![key("shift"), key("ctrl"), key("alt")],
				)),
			),
			(
				"key shift++",
				Input(super::Input::Key(key("+"), vec![key("shift")])),
			),
			(
				"key ctrl+Keypad 8",
				Input(super::Input::Key(key("Keypad 8"), vec![key("ctrl")])),
			),
			(
				"keydown shift",
				Input(super::Input::KeyHold(key("shift"), true)),
			),
			(
				"keyup shift",
				Input(super::Input::KeyHold(key("shift"), false)),
			),
			("type aB1", Input(super::Input::Type(String::from("aB1")))),
			("hash", Hash),
			("wait 500", Wait(super::Wait::Time(500))),
			("wait idle", Wait(super::Wait::Idle(600_000))),
			("wait idle 42", Wait(super::Wait::Idle(42))),
			("wait change", Wait(super::Wait::Change(60_000))),
			("wait change 42", Wait(super::Wait::Change(42))),
			(
				"wait stable",
				Wait(super::Wait::Stable {
					ms: 500,
					timeout: 60_000,
				}),
			),
			(
				"wait stable 42",
				Wait(super::Wait::Stable {
					ms: 42,
					timeout: 60_000,
				}),
			),
			(
				"wait stable 42 100",
				Wait(super::Wait::Stable {
					ms: 42,
					timeout: 100,
				}),
			),
			("state", State),
			("net wait 3", NetWait(3, 60_000)),
			("net wait 3 999", NetWait(3, 999)),
			(
				"dialog /tmp/PBEM\t Save.SAV",
				Dialog(String::from("/tmp/PBEM Save.SAV")),
			),
			("dialog cancel", Dialog(String::from("cancel"))),
			("quit", Quit),
			("cancel", Cancel),
		];
		for (text, expected) in cases {
			assert_eq!(
				&control_step(text, Origin::Control, resolve)
					.unwrap()
					.unwrap()
					.command,
				expected,
				"{text:?}",
			);
		}
	}

	#[test]
	fn malformed_steps_report_their_usage() {
		let cases: &[(&str, &str)] = &[
			("0x10 state", "expected \"[<ms>] <command> [args]\""),
			("99", "expected \"[<ms>] <command> [args]\""),
			("shot", "usage: shot <file.png>"),
			("frames start", "usage: frames start <prefix> | frames stop"),
			("pshot a.png 3", "usage: pshot <file.png> [width height]"),
			(
				"pshot a.png 3 0",
				"pshot: width and height must be positive integers",
			),
			(
				"resize -1 4",
				"usage: resize <width> <height> (positive integers)",
			),
			(
				"mouse drag 4 5",
				"usage: mouse down|up <x> <y> [left|right|middle]",
			),
			("wheel -274", "usage: wheel <notches in -273..273>"),
			("focus away", "usage: focus lost|gained"),
			("move +1 2", "usage: move <x> <y>"),
			("click 4 5 6 7", "usage: click <x> <y> [left|right|middle]"),
			(
				"click 4 5 rear",
				"click: the button must be left, right or middle",
			),
			(
				"touch up -1 4 5",
				"usage: touch down|move|up <finger> <x> <y>",
			),
			(
				"keydown shift+RETURN",
				"keydown/keyup: give one key without modifiers",
			),
			("key", "usage: key [shift+|ctrl+|alt+]<SDL key name>"),
			("key super+RETURN", "key: unknown modifier super"),
			("key missing", "key: unknown key name missing"),
			("key Keypad  9", "key: unknown key name Keypad 9"),
			("type a b", "usage: type <text>"),
			("type abc!", "type: only letters and digits can be typed"),
			(
				"wait 5 -1",
				"usage: wait <ms> | idle [timeout] | change [timeout] | stable [ms [timeout]]",
			),
			("net wait two", "usage: net wait <players> [timeout]"),
			("dialog", "usage: dialog <host path> | cancel"),
			("hash this", "hash takes no arguments"),
			("unknown", "unknown command unknown"),
		];
		for (text, expected) in cases {
			assert_eq!(
				control_step(text, Origin::Control, resolve)
					.unwrap()
					.unwrap_err(),
				*expected
			);
		}
		assert!(control_step("  # ignored", Origin::Control, resolve).is_none());
		assert!(control_step(" \t\r", Origin::Control, resolve).is_none());
	}

	#[test]
	fn timed_file_and_inline_steps() {
		let text = file_steps("# session\n12 state;\n\n  \tshot   /tmp/café.png\n12 quit\n");
		let steps = parse(&text, "fixture", resolve).unwrap();
		assert_eq!(steps.len(), 3);
		assert_eq!(steps[0].at, Some(12));
		assert_eq!(steps[1].at, None);
		assert_eq!(steps[1].line, "shot /tmp/café.png");
		assert_eq!(steps[2].at, Some(12));
		let errors = parse("12 state; ; 11 quit;cancel;5wheel -3", "fixture", resolve).unwrap_err();
		assert_eq!(
			errors,
			[
				"fixture step 3 (\" 11 quit\"): steps must be in time order",
				"fixture step 4: cancel is for CIV3R_CONTROL only",
				"fixture step 5 (\"5wheel -3\"): expected \"[<ms>] <command> [args]\"",
			]
		);
	}
}
