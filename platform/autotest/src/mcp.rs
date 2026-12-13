//! The MCP server's calls (civ3-mcp) as the scripted session's tasks. A
//! call's input becomes the control socket's lines, so that a recording of
//! the session (CIV3R_CONTROL_LOG) replays it; its reads become steps of
//! their own, which a recording leaves out.

use civ3_mcp::{Action, Button, Request, Wait};
use civ3_window::{Area, Query};

/// What a call has the session do, in order.
#[derive(Debug, PartialEq, Eq)]
pub(crate) enum Task {
	Line(String),
	Capture,
	Query(Query),
}

fn button(button: Button) -> &'static str {
	match button {
		Button::Left => "left",
		Button::Right => "right",
		Button::Middle => "middle",
	}
}

/// The lines of `text` typed: runs of letters and digits, with Space
/// pressed between them.
fn typed(text: &str, out: &mut Vec<String>) -> Result<(), String> {
	let mut run = String::new();
	for ch in text.chars() {
		if ch.is_ascii_alphanumeric() {
			run.push(ch);
			continue;
		}
		if ch != ' ' {
			return Err(format!(
				"type: only letters, digits and spaces can be typed, not {ch:?}; press other keys with key actions"
			));
		}
		if !run.is_empty() {
			out.push(format!("type {}", std::mem::take(&mut run)));
		}
		out.push(String::from("key Space"));
	}
	if !run.is_empty() {
		out.push(format!("type {run}"));
	}
	Ok(())
}

fn lines(action: &Action, out: &mut Vec<String>) -> Result<(), String> {
	match action {
		Action::Click { x, y, button: b } => out.push(format!("click {x} {y} {}", button(*b))),
		Action::DoubleClick { x, y } => {
			out.push(format!("click {x} {y}"));
			out.push(format!("click {x} {y}"));
		}
		Action::MouseDown { x, y, button: b } => {
			out.push(format!("mouse down {x} {y} {}", button(*b)))
		}
		Action::MouseUp { x, y, button: b } => out.push(format!("mouse up {x} {y} {}", button(*b))),
		Action::Move { x, y } => out.push(format!("move {x} {y}")),
		Action::Key { key } => {
			let name = key.split_whitespace().collect::<Vec<_>>().join(" ");
			if name.is_empty() {
				return Err(String::from("key: give a key's name"));
			}
			out.push(format!("key {name}"));
		}
		Action::Type { text } => typed(text, out)?,
		Action::Scroll { notches } => out.push(format!("wheel {notches}")),
		Action::Pause { ms } => out.push(format!("wait {ms}")),
		Action::Close => out.push(String::from("close")),
	}
	Ok(())
}

fn map_area(area: civ3_mcp::Area) -> Area {
	Area {
		x: area.x,
		y: area.y,
		width: area.width,
		height: area.height,
	}
}

/// The tasks of a call, or why it cannot run.
pub(crate) fn tasks(request: &Request) -> Result<Vec<Task>, String> {
	let (actions, wait, screenshot) = match request {
		Request::Screenshot => return Ok(vec![Task::Capture]),
		Request::GameState => return Ok(vec![Task::Query(Query::Overview)]),
		Request::Units { player, area } => {
			return Ok(vec![Task::Query(Query::Units {
				player: *player,
				area: area.map(map_area),
			})]);
		}
		Request::Cities { player } => {
			return Ok(vec![Task::Query(Query::Cities { player: *player })]);
		}
		Request::Tiles(bounds) => return Ok(vec![Task::Query(Query::Tiles(map_area(*bounds)))]),
		Request::Input {
			actions,
			wait,
			screenshot,
		} => (actions, wait, *screenshot),
	};
	let mut text = Vec::new();
	for action in actions {
		lines(action, &mut text)?;
	}
	match wait {
		Wait::None => {}
		Wait::Idle(ms) => text.push(format!("wait idle {ms}")),
		Wait::Change(ms) => text.push(format!("wait change {ms}")),
		Wait::Stable(ms) => text.push(format!("wait stable 500 {ms}")),
	}
	let mut tasks: Vec<_> = text.into_iter().map(Task::Line).collect();
	if screenshot {
		tasks.push(Task::Capture);
	}
	Ok(tasks)
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::script::{Command, Key, Origin, control_step};

	fn resolve(name: &str) -> Option<Key> {
		let code = match name {
			"shift" => 1,
			"ctrl" => 2,
			"alt" => 3,
			"Return" | "Space" | "Keypad 8" => 4,
			_ => return None,
		};
		Some(Key { code, modifier: 0 })
	}

	fn input(actions: Vec<Action>, wait: Wait, screenshot: bool) -> Request {
		Request::Input {
			actions,
			wait,
			screenshot,
		}
	}

	fn text(tasks: &[Task]) -> Vec<String> {
		tasks
			.iter()
			.map(|task| match task {
				Task::Line(line) => line.clone(),
				Task::Capture => String::from("<capture>"),
				Task::Query(query) => format!("<{query:?}>"),
			})
			.collect()
	}

	/// Every action becomes lines that the control socket's grammar takes,
	/// its wait and screenshot last.
	#[test]
	fn actions_become_control_lines() {
		let request = input(
			vec![
				Action::Click {
					x: 287,
					y: 425,
					button: Button::Right,
				},
				Action::DoubleClick { x: 10, y: 20 },
				Action::MouseDown {
					x: 1,
					y: 2,
					button: Button::Left,
				},
				Action::Move { x: 3, y: 4 },
				Action::MouseUp {
					x: 3,
					y: 4,
					button: Button::Middle,
				},
				Action::Key {
					key: String::from(" ctrl+Keypad  8 "),
				},
				Action::Type {
					text: String::from("New  York2"),
				},
				Action::Scroll { notches: -3 },
				Action::Pause { ms: 250 },
				Action::Close,
			],
			Wait::Stable(9000),
			true,
		);
		let tasks = tasks(&request).unwrap();
		assert_eq!(
			text(&tasks),
			[
				"click 287 425 right",
				"click 10 20",
				"click 10 20",
				"mouse down 1 2 left",
				"move 3 4",
				"mouse up 3 4 middle",
				"key ctrl+Keypad 8",
				"type New",
				"key Space",
				"key Space",
				"type York2",
				"wheel -3",
				"wait 250",
				"close",
				"wait stable 500 9000",
				"<capture>",
			]
		);
		for task in &tasks {
			if let Task::Line(line) = task {
				let step = control_step(line, Origin::Mcp(7), resolve)
					.unwrap()
					.unwrap_or_else(|e| panic!("{e}"));
				assert_eq!(step.origin, Origin::Mcp(7));
				assert!(step.command.recorded());
				assert!(!matches!(step.command, Command::Capture));
			}
		}
	}

	#[test]
	fn waits_reads_and_refusals() {
		assert_eq!(
			text(&tasks(&input(Vec::new(), Wait::Idle(30000), false)).unwrap()),
			["wait idle 30000"]
		);
		assert_eq!(
			text(&tasks(&input(Vec::new(), Wait::Change(5), false)).unwrap()),
			["wait change 5"]
		);
		assert!(
			tasks(&input(Vec::new(), Wait::None, false))
				.unwrap()
				.is_empty()
		);
		assert_eq!(tasks(&Request::Screenshot).unwrap(), [Task::Capture]);
		assert_eq!(
			tasks(&Request::GameState).unwrap(),
			[Task::Query(Query::Overview)]
		);
		let refused = |action| tasks(&input(vec![action], Wait::None, false)).unwrap_err();
		assert!(
			refused(Action::Type {
				text: String::from("a.b")
			})
			.starts_with("type: only letters, digits and spaces")
		);
		assert_eq!(
			refused(Action::Key {
				key: String::from("  ")
			}),
			"key: give a key's name"
		);
	}
}
