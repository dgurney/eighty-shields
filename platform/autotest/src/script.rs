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
	Type(Vec<u8>),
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
	Shot(Vec<u8>),
	PresentedShot(Vec<u8>, i32, i32),
	Wait(Wait),
	Hash,
	State,
	NetWait(u32, u64),
	Dialog(Vec<u8>),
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
	pub line: Vec<u8>,
	pub command: Command,
	pub origin: Origin,
}

// Words split on the six ASCII whitespace characters. Paths and command
// arguments keep their bytes as given, which on Unix need not be UTF-8.
fn words(line: &[u8]) -> impl Iterator<Item = &[u8]> {
	line.split(|&b| matches!(b, b' ' | b'\t'..=b'\r'))
		.filter(|word| !word.is_empty())
}

fn number<T: std::str::FromStr>(word: &[u8]) -> Option<T> {
	if word.starts_with(b"+") {
		return None;
	}
	std::str::from_utf8(word).ok()?.parse().ok()
}

fn position(x: &[u8], y: &[u8]) -> Option<(i32, i32)> {
	Some((number(x)?, number(y)?))
}

fn dimensions(w: &[u8], h: &[u8]) -> Option<(i32, i32)> {
	let (w, h) = position(w, h)?;
	(w > 0 && h > 0).then_some((w, h))
}

fn button(word: &[u8]) -> Option<Button> {
	match word {
		b"left" => Some(Button::Left),
		b"middle" => Some(Button::Middle),
		b"right" => Some(Button::Right),
		_ => None,
	}
}

fn keys(
	mut name: &[u8],
	resolve: impl Fn(&[u8]) -> Option<Key>,
) -> Result<(Key, Vec<Key>), Vec<u8>> {
	let mut modifiers = Vec::new();
	while let Some(plus) = name
		.iter()
		.position(|&b| b == b'+')
		.filter(|&p| p + 1 < name.len())
	{
		let modifier = &name[..plus];
		if !matches!(modifier, b"shift" | b"ctrl" | b"alt") {
			return Err([b"key: unknown modifier ".as_slice(), modifier].concat());
		}
		modifiers.push(resolve(modifier).expect("SDL's left modifier keys"));
		name = &name[plus + 1..];
	}
	let key = resolve(name).ok_or_else(|| [b"key: unknown key name ".as_slice(), name].concat())?;
	Ok((key, modifiers))
}

fn wait(args: &[&[u8]]) -> Option<Wait> {
	match args {
		[b"idle"] => Some(Wait::Idle(IDLE_TIMEOUT)),
		[b"idle", timeout] => Some(Wait::Idle(number(timeout)?)),
		[b"change"] => Some(Wait::Change(SCREEN_TIMEOUT)),
		[b"change", timeout] => Some(Wait::Change(number(timeout)?)),
		[b"stable"] => Some(Wait::Stable {
			ms: STABLE_MS,
			timeout: SCREEN_TIMEOUT,
		}),
		[b"stable", ms] => Some(Wait::Stable {
			ms: number(ms)?,
			timeout: SCREEN_TIMEOUT,
		}),
		[b"stable", ms, timeout] => Some(Wait::Stable {
			ms: number(ms)?,
			timeout: number(timeout)?,
		}),
		[ms] => Some(Wait::Time(number(ms)?)),
		_ => None,
	}
}

fn command(
	cmd: &[u8],
	args: &[&[u8]],
	resolve: impl Fn(&[u8]) -> Option<Key>,
) -> Result<Command, Vec<u8>> {
	use Command::{Cancel, Dialog, Hash, NetWait, PresentedShot, Quit, Shot, State};
	let input = match cmd {
		b"shot" => {
			return match args {
				[path] => Ok(Shot(path.to_vec())),
				_ => Err(b"usage: shot <file.png>".to_vec()),
			};
		}
		b"pshot" => {
			return match args {
				[path] => Ok(PresentedShot(path.to_vec(), 0, 0)),
				[path, w, h] => dimensions(w, h)
					.map(|(w, h)| PresentedShot(path.to_vec(), w, h))
					.ok_or_else(|| b"pshot: width and height must be positive integers".to_vec()),
				_ => Err(b"usage: pshot <file.png> [width height]".to_vec()),
			};
		}
		b"resize" => match args {
			[w, h] => dimensions(w, h).map(|(w, h)| Input::Resize(w as u32, h as u32)),
			_ => None,
		}
		.ok_or(b"usage: resize <width> <height> (positive integers)".as_slice())?,
		b"mouse" => match args {
			[phase @ (b"down" | b"up"), x, y, rest @ ..] => position(x, y).and_then(|(x, y)| {
				let button = match rest {
					[] => Button::Left,
					[b] => button(b)?,
					_ => return None,
				};
				Some(Input::Mouse(x, y, button, *phase == b"down"))
			}),
			_ => None,
		}
		.ok_or(b"usage: mouse down|up <x> <y> [left|right|middle]".as_slice())?,
		b"wheel" => match args {
			[n] => number(n)
				.filter(|n| (-273..=273).contains(n))
				.map(Input::Wheel),
			_ => None,
		}
		.ok_or(b"usage: wheel <notches in -273..273>".as_slice())?,
		b"focus" => match args {
			[b"lost"] => Input::Focus(false),
			[b"gained"] => Input::Focus(true),
			_ => return Err(b"usage: focus lost|gained".to_vec()),
		},
		b"move" => match args {
			[x, y] => position(x, y).map(|(x, y)| Input::Move(x, y)),
			_ => None,
		}
		.ok_or(b"usage: move <x> <y>".as_slice())?,
		b"click" => {
			let (x, y) = match args {
				[x, y] | [x, y, _] => position(x, y),
				_ => None,
			}
			.ok_or(b"usage: click <x> <y> [left|right|middle]".as_slice())?;
			let button = if let [_, _, b] = args {
				button(b).ok_or(b"click: the button must be left, right or middle".as_slice())?
			} else {
				Button::Left
			};
			Input::Click(x, y, button)
		}
		b"touch" => match args {
			[phase, id, x, y] => position(x, y).zip(number(id)).and_then(|((x, y), id)| {
				let phase = match *phase {
					b"down" => Touch::Down,
					b"move" => Touch::Move,
					b"up" => Touch::Up,
					_ => return None,
				};
				Some(Input::Touch(phase, id, x, y))
			}),
			_ => None,
		}
		.ok_or(b"usage: touch down|move|up <finger> <x> <y>".as_slice())?,
		b"key" | b"keydown" | b"keyup" => {
			if args.is_empty() {
				return Err(b"usage: key [shift+|ctrl+|alt+]<SDL key name>".to_vec());
			}
			// Some of SDL's names have a space ("Keypad 8").
			let (key, mods) = keys(&args.join(&b' '), resolve)?;
			if cmd == b"key" {
				Input::Key(key, mods)
			} else if mods.is_empty() {
				Input::KeyHold(key, cmd == b"keydown")
			} else {
				return Err(b"keydown/keyup: give one key without modifiers".to_vec());
			}
		}
		b"type" => match args {
			[text] if text.iter().all(u8::is_ascii_alphanumeric) => Input::Type(text.to_vec()),
			[_] => return Err(b"type: only letters and digits can be typed".to_vec()),
			_ => return Err(b"usage: type <text>".to_vec()),
		},
		b"wait" => {
			return wait(args).map(Command::Wait).ok_or_else(|| {
				b"usage: wait <ms> | idle [timeout] | change [timeout] | stable [ms [timeout]]"
					.to_vec()
			});
		}
		b"net" => {
			return match args {
				[b"wait", players] => {
					number::<u64>(players).map(|n| NetWait(n as u32, NET_TIMEOUT))
				}
				[b"wait", players, ms] => number::<u64>(players)
					.zip(number(ms))
					.map(|(n, ms)| NetWait(n as u32, ms)),
				_ => None,
			}
			.ok_or_else(|| b"usage: net wait <players> [timeout]".to_vec());
		}
		b"dialog" => {
			return if args.is_empty() {
				Err(b"usage: dialog <host path> | cancel".to_vec())
			} else {
				Ok(Dialog(args.join(&b' ')))
			};
		}
		b"hash" | b"state" | b"close" | b"quit" | b"cancel" => {
			if !args.is_empty() {
				return Err([cmd, b" takes no arguments"].concat());
			}
			return Ok(match cmd {
				b"hash" => Hash,
				b"state" => State,
				b"quit" => Quit,
				b"cancel" => Cancel,
				_ => Command::Input(Input::Close),
			});
		}
		_ => return Err([b"unknown command ".as_slice(), cmd].concat()),
	};
	Ok(Command::Input(input))
}

fn step(
	words: &[&[u8]],
	origin: Origin,
	resolve: impl Fn(&[u8]) -> Option<Key>,
) -> Result<Step, Vec<u8>> {
	let syntax = b"expected \"[<ms>] <command> [args]\"";
	let (at, words) = if words[0][0].is_ascii_digit() {
		(
			Some(number(words[0]).ok_or(syntax.as_slice())?),
			&words[1..],
		)
	} else {
		(None, words)
	};
	let (cmd, args) = words.split_first().ok_or(syntax.as_slice())?;
	let command = command(cmd, args, resolve)?;
	Ok(Step {
		at,
		line: words.join(&b' '),
		command,
		origin,
	})
}

pub(crate) fn file_steps(contents: &[u8]) -> Vec<u8> {
	contents
		.split(|&b| b == b'\n')
		.filter(|line| !line.starts_with(b"#"))
		.collect::<Vec<_>>()
		.join(&b';')
}

pub(crate) fn parse(
	text: &[u8],
	where_: &[u8],
	resolve: impl Fn(&[u8]) -> Option<Key>,
) -> Result<VecDeque<Step>, Vec<Vec<u8>>> {
	let mut last_at = 0;
	let mut steps = VecDeque::new();
	let mut errors = Vec::new();
	for (i, item) in text.split(|&b| b == b';').enumerate() {
		let words: Vec<_> = words(item).collect();
		if words.is_empty() {
			continue;
		}
		let parsed = step(&words, Origin::Script, &resolve).and_then(|step| {
			if step.at.is_some_and(|at| at < last_at) {
				Err(b"steps must be in time order".to_vec())
			} else {
				Ok(step)
			}
		});
		match parsed {
			Ok(step) if step.command == Command::Cancel => errors.push(
				[
					where_,
					format!(" step {}: cancel is for CIV3R_CONTROL only", i + 1).as_bytes(),
				]
				.concat(),
			),
			Ok(step) => {
				last_at = step.at.unwrap_or(last_at);
				steps.push_back(step);
			}
			Err(err) => errors.push(
				[
					where_,
					format!(" step {} (\"", i + 1).as_bytes(),
					item,
					b"\"): ",
					&err,
				]
				.concat(),
			),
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
	line: &[u8],
	origin: Origin,
	resolve: impl Fn(&[u8]) -> Option<Key>,
) -> Option<Result<Step, Vec<u8>>> {
	let words: Vec<_> = words(line).collect();
	if words.first()?.starts_with(b"#") {
		return None;
	}
	Some(step(&words, origin, resolve))
}

#[cfg(test)]
mod tests {
	use super::*;

	fn resolve(name: &[u8]) -> Option<Key> {
		let (code, modifier) = match name {
			b"shift" => (1, 1),
			b"ctrl" => (2, 2),
			b"alt" => (3, 4),
			b"RETURN" => (13, 0),
			b"+" => (43, 0),
			b"Keypad 8" => (56, 0),
			_ => return None,
		};
		Some(Key { code, modifier })
	}

	#[test]
	fn complete_grammar() {
		use Command::*;
		let key = |name| resolve(name).unwrap();
		let cases: &[(&[u8], Command)] = &[
			(b"shot /tmp/a.png", Shot(b"/tmp/a.png".to_vec())),
			(b"pshot a.png", PresentedShot(b"a.png".to_vec(), 0, 0)),
			(
				b"pshot a.png 1024 768",
				PresentedShot(b"a.png".to_vec(), 1024, 768),
			),
			(b"move -2 400", Input(super::Input::Move(-2, 400))),
			(
				b"click 300 400",
				Input(super::Input::Click(300, 400, Button::Left)),
			),
			(
				b"click 300 400 right",
				Input(super::Input::Click(300, 400, Button::Right)),
			),
			(
				b"mouse down 30 40 middle",
				Input(super::Input::Mouse(30, 40, Button::Middle, true)),
			),
			(
				b"mouse up 30 40 left",
				Input(super::Input::Mouse(30, 40, Button::Left, false)),
			),
			(b"wheel -273", Input(super::Input::Wheel(-273))),
			(
				b"touch down 18446744073709551615 30 40",
				Input(super::Input::Touch(Touch::Down, u64::MAX, 30, 40)),
			),
			(
				b"touch move 1 31 41",
				Input(super::Input::Touch(Touch::Move, 1, 31, 41)),
			),
			(
				b"touch up 1 31 41",
				Input(super::Input::Touch(Touch::Up, 1, 31, 41)),
			),
			(b"focus lost", Input(super::Input::Focus(false))),
			(b"focus gained", Input(super::Input::Focus(true))),
			(b"close", Input(super::Input::Close)),
			(b"resize 1024 800", Input(super::Input::Resize(1024, 800))),
			(
				b"key shift+ctrl+alt+RETURN",
				Input(super::Input::Key(
					key(b"RETURN"),
					vec![key(b"shift"), key(b"ctrl"), key(b"alt")],
				)),
			),
			(
				b"key shift++",
				Input(super::Input::Key(key(b"+"), vec![key(b"shift")])),
			),
			(
				b"key ctrl+Keypad 8",
				Input(super::Input::Key(key(b"Keypad 8"), vec![key(b"ctrl")])),
			),
			(
				b"keydown shift",
				Input(super::Input::KeyHold(key(b"shift"), true)),
			),
			(
				b"keyup shift",
				Input(super::Input::KeyHold(key(b"shift"), false)),
			),
			(b"type aB1", Input(super::Input::Type(b"aB1".to_vec()))),
			(b"hash", Hash),
			(b"wait 500", Wait(super::Wait::Time(500))),
			(b"wait idle", Wait(super::Wait::Idle(600_000))),
			(b"wait idle 42", Wait(super::Wait::Idle(42))),
			(b"wait change", Wait(super::Wait::Change(60_000))),
			(b"wait change 42", Wait(super::Wait::Change(42))),
			(
				b"wait stable",
				Wait(super::Wait::Stable {
					ms: 500,
					timeout: 60_000,
				}),
			),
			(
				b"wait stable 42",
				Wait(super::Wait::Stable {
					ms: 42,
					timeout: 60_000,
				}),
			),
			(
				b"wait stable 42 100",
				Wait(super::Wait::Stable {
					ms: 42,
					timeout: 100,
				}),
			),
			(b"state", State),
			(b"net wait 3", NetWait(3, 60_000)),
			(b"net wait 3 999", NetWait(3, 999)),
			(
				b"dialog /tmp/PBEM\t Save.SAV",
				Dialog(b"/tmp/PBEM Save.SAV".to_vec()),
			),
			(b"dialog cancel", Dialog(b"cancel".to_vec())),
			(b"quit", Quit),
			(b"cancel", Cancel),
		];
		for (text, expected) in cases {
			assert_eq!(
				&control_step(text, Origin::Control, resolve)
					.unwrap()
					.unwrap()
					.command,
				expected,
				"{:?}",
				String::from_utf8_lossy(text)
			);
		}
	}

	#[test]
	fn malformed_steps_report_their_usage() {
		let cases: &[(&[u8], &[u8])] = &[
			(b"0x10 state", b"expected \"[<ms>] <command> [args]\""),
			(b"99", b"expected \"[<ms>] <command> [args]\""),
			(b"shot", b"usage: shot <file.png>"),
			(b"pshot a.png 3", b"usage: pshot <file.png> [width height]"),
			(
				b"pshot a.png 3 0",
				b"pshot: width and height must be positive integers",
			),
			(
				b"resize -1 4",
				b"usage: resize <width> <height> (positive integers)",
			),
			(
				b"mouse drag 4 5",
				b"usage: mouse down|up <x> <y> [left|right|middle]",
			),
			(b"wheel -274", b"usage: wheel <notches in -273..273>"),
			(b"focus away", b"usage: focus lost|gained"),
			(b"move +1 2", b"usage: move <x> <y>"),
			(
				b"click 4 5 6 7",
				b"usage: click <x> <y> [left|right|middle]",
			),
			(
				b"click 4 5 rear",
				b"click: the button must be left, right or middle",
			),
			(
				b"touch up -1 4 5",
				b"usage: touch down|move|up <finger> <x> <y>",
			),
			(
				b"keydown shift+RETURN",
				b"keydown/keyup: give one key without modifiers",
			),
			(b"key", b"usage: key [shift+|ctrl+|alt+]<SDL key name>"),
			(b"key super+RETURN", b"key: unknown modifier super"),
			(b"key missing", b"key: unknown key name missing"),
			(b"key Keypad  9", b"key: unknown key name Keypad 9"),
			(b"type a b", b"usage: type <text>"),
			(b"type abc!", b"type: only letters and digits can be typed"),
			(
				b"wait 5 -1",
				b"usage: wait <ms> | idle [timeout] | change [timeout] | stable [ms [timeout]]",
			),
			(b"net wait two", b"usage: net wait <players> [timeout]"),
			(b"dialog", b"usage: dialog <host path> | cancel"),
			(b"hash this", b"hash takes no arguments"),
			(b"unknown", b"unknown command unknown"),
		];
		for (text, expected) in cases {
			assert_eq!(
				control_step(text, Origin::Control, resolve)
					.unwrap()
					.unwrap_err(),
				*expected
			);
		}
		assert!(control_step(b"  # ignored", Origin::Control, resolve).is_none());
		assert!(control_step(b" \t\r", Origin::Control, resolve).is_none());
	}

	#[test]
	fn timed_file_and_inline_steps() {
		let text = file_steps(b"# session\n12 state;\n\n  \tshot   /tmp/\xff.png\n12 quit\n");
		let steps = parse(&text, b"fixture", resolve).unwrap();
		assert_eq!(steps.len(), 3);
		assert_eq!(steps[0].at, Some(12));
		assert_eq!(steps[1].at, None);
		assert_eq!(steps[1].line, b"shot /tmp/\xff.png");
		assert_eq!(steps[2].at, Some(12));
		let errors =
			parse(b"12 state; ; 11 quit;cancel;5wheel -3", b"fixture", resolve).unwrap_err();
		assert_eq!(
			errors,
			[
				b"fixture step 3 (\" 11 quit\"): steps must be in time order".to_vec(),
				b"fixture step 4: cancel is for CIV3R_CONTROL only".to_vec(),
				b"fixture step 5 (\"5wheel -3\"): expected \"[<ms>] <command> [args]\"".to_vec(),
			]
		);
	}
}
