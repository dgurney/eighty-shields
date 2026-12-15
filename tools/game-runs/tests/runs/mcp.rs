//! The MCP server (CIV3R_MCP) as an agent uses it: the benchmark game
//! loaded by its input tool, read by its other tools, a popup opened and
//! the game ended by input; and the session's recording (CIV3R_CONTROL_LOG)
//! keeps the input but not the reads. Through it, too, a new game's person
//! starts with eightyshields.ini's starting rates, and a loaded game keeps
//! its own. The settings' port serves only outside deterministic runs.

use std::io::{Read, Write};
use std::net::{Ipv4Addr, SocketAddr, TcpListener, TcpStream};
use std::time::Duration;

use civ3_game_runs::{Case, Running};
use regex_lite::Regex;

use crate::{expect_in, expect_not_in};

const LIMIT: Duration = Duration::from_secs(180);

struct Client {
	address: SocketAddr,
}

impl Client {
	/// A tools/call request of `tool` with `arguments` (a JSON object), sent.
	fn send(&self, tool: &str, arguments: &str) -> TcpStream {
		let body = format!(
			r#"{{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{{"name":"{tool}","arguments":{arguments},"_meta":{{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{{}}}}}}}}"#
		);
		let mut stream = TcpStream::connect(self.address).unwrap();
		stream.set_read_timeout(Some(LIMIT)).unwrap();
		let request = format!(
			"POST /mcp HTTP/1.1\r\nHost: {}\r\nContent-Type: application/json\r\n\
			 Accept: application/json, text/event-stream\r\nMCP-Protocol-Version: 2026-07-28\r\n\
			 Mcp-Method: tools/call\r\nMcp-Name: {tool}\r\nContent-Length: {}\r\n\
			 Connection: close\r\n\r\n{body}",
			self.address,
			body.len()
		);
		stream.write_all(request.as_bytes()).unwrap();
		stream
	}

	/// The tool's answer, which must not be an error.
	#[track_caller]
	fn call(&self, tool: &str, arguments: &str) -> String {
		let mut response = String::new();
		self.send(tool, arguments)
			.read_to_string(&mut response)
			.unwrap();
		assert!(
			response.starts_with("HTTP/1.1 200"),
			"{tool} {arguments}:\n{response}"
		);
		expect_in(&response, r#""isError":false"#);
		response
	}

	fn input(&self, actions: &str) -> String {
		self.call(
			"input",
			&format!(r#"{{"actions":[{actions}],"timeout_ms":120000}}"#),
		)
	}
}

/// A port that was free a moment ago.
fn free_port() -> u16 {
	TcpListener::bind((Ipv4Addr::LOCALHOST, 0))
		.unwrap()
		.local_addr()
		.unwrap()
		.port()
}

fn click(x: i32, y: i32) -> String {
	format!(r#"{{"type":"click","x":{x},"y":{y}}}"#)
}

fn key(name: &str) -> String {
	format!(r#"{{"type":"key","key":"{name}"}}"#)
}

/// The game started on the bench overlay with the settings `settings`, its
/// MCP server bound to an OS-assigned port (`CIV3R_MCP=0`), and its input
/// recorded in the scratch folder's session.txt.
fn start(case: &Case, settings: &str) -> (Running, Client) {
	let overlay = case.bench_overlay("ov_mcp");
	let path = case.scratch().join("eightyshields.ini");
	std::fs::write(&path, settings).unwrap();
	let mut command = case.command();
	command
		.env("CIV3R_OVERLAY", &overlay)
		.env("CIV3R_SETTINGS", &path)
		.env("CIV3R_CONTROL_LOG", case.scratch().join("session.txt"))
		.env("CIV3R_MCP", "0");
	let mut running = case.spawn(command);
	let pattern = Regex::new(r"MCP: serving at http://(127\.0\.0\.1:\d+)/mcp\n").unwrap();
	let address = running.wait_output(|output| {
		pattern
			.captures(output)
			.and_then(|c| c[1].parse::<SocketAddr>().ok())
	});
	(running, Client { address })
}

/// The window closed and its REALLYQUIT answered Yes, which ends the game
/// during the wait, before it can answer: the connection stays open until
/// then, since a call whose client leaves is dropped and a deterministic
/// game runs only while a call waits.
fn quit(running: Running, client: &Client) -> civ3_game_runs::Run {
	client.input(r#"{"type":"close"}"#);
	let last = client.send(
		"input",
		&format!(r#"{{"actions":[{},{}]}}"#, key("Down"), key("Return")),
	);
	let run = running.finish();
	drop(last);
	run
}

/// The human player's line of the game's state, whose lines the answer's
/// JSON escapes.
#[track_caller]
fn human(state: &str) -> &str {
	state
		.split("\\n")
		.find(|line| line.starts_with("player ") && line.contains(", human;"))
		.unwrap_or_else(|| panic!("no human player in:\n{state}"))
}

/// A Quick Start with starting rates set: the person's first turn has them,
/// taxes the rest, and the AIs keep the game's own.
#[test]
fn new_game_takes_start_rates() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let (running, client) = start(&case, "[NewGame]\nScience=70\nLuxuries=20\n");
	expect_in(&client.call("wait", "{}"), " idle ");
	expect_in(
		&client.call("game_state", "{}"),
		"  2. Quick Start at 219,383",
	);
	client.input(&[click(219, 383), click(219, 383)].join(","));
	let dawn = client.call("game_state", "{}");
	expect_in(&dawn, r#"title \"Dawn of Civilization\""#);
	expect_in(&dawn, r#"    button with the tip \"OK\" at 787,257"#);
	expect_in(human(&dawn), "Despotism, taxes 50% science 50% luxury 0%");
	client.input(&click(787, 257));
	let turn = client.call("game_state", "{}");
	expect_in(human(&turn), "Despotism, taxes 10% science 70% luxury 20%");
	expect_in(
		&turn,
		"\\nplayer 2: Vikings (Ragnar Lodbrok), AI; gold 10, Despotism, taxes 50% science 50% luxury 0%",
	);
	let run = quit(running, &client);
	assert!(run.status.success(), "{}\n{}", run.status, run.output);
}

#[test]
fn play_through_mcp() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	let (running, client) = start(&case, "[NewGame]\nScience=0\nLuxuries=100\n");
	let recording = case.scratch().join("session.txt");

	expect_in(&client.call("wait", "{}"), " idle ");
	let menu = client.call("game_state", "{}");
	expect_in(&menu, "game: none running; the main menu shows");
	expect_in(&menu, "  3. Load Game at 219,425");
	// Load Game (a click highlights the item, a second picks it), the
	// latest save, then the saved game's popup's OK, each where the state
	// says it is.
	client.input(&[click(219, 425), click(219, 425)].join(","));
	let dialog = client.call("game_state", "{}");
	for needle in [
		"  AlphaSave 341,183 342x402, modal",
		r#"    button \"OK\" (a picture) at 623,558"#,
		"      2. bench.SAV (selected) at 507,261",
		r#"    text field at 508,525: \"bench.SAV\""#,
	] {
		expect_in(&dialog, needle);
	}
	client.input(&click(623, 558));
	let saved = client.call("game_state", "{}");
	expect_in(&saved, "    Difficulty Level: Chieftain");
	expect_in(&saved, r#"    button with the tip \"OK\" at 727,233"#);
	client.input(&click(727, 233));

	let state = client.call("game_state", "{}");
	for needle in [
		"game: turn 540, 2050 AD, difficulty Chieftain, map 160x160, wrapping east-west",
		"screen player: 1, selected unit 397 (Worker at 100,60)",
		// The settings' starting rates leave a loaded game's as saved.
		"player 1: Persians (Xerxes), human; gold 2976, Democracy, taxes 50% science 40% luxury 10%,",
		r#"    button with the tip \"(F)ortify\" at 468,734"#,
		"  Console 0,0 1024x768",
	] {
		expect_in(&state, needle);
	}
	expect_in(
		&client.call(
			"units",
			r#"{"player":1,"area":{"x":100,"y":60,"width":1,"height":1}}"#,
		),
		"unit 397: Worker, player 1, at 100,60; hp 3/3, moves 1/1, Regular, no orders",
	);
	expect_in(
		&client.call("cities", r#"{"player":1}"#),
		"city 0: Persepolis, player 1, at 129,29; size 11",
	);
	expect_in(
		&client.call("tiles", r#"{"x":100,"y":60,"width":1,"height":1}"#),
		"tile 100,60: Plains, road, irrigation; owner 1; units 397 Worker (player 1); in view; screen 512,384",
	);
	expect_in(
		&client.call("screenshot", "{}"),
		r#""type":"image","data":"iVBORw0KGgo"#,
	);

	client.input(&key("ctrl+q"));
	let popup = client.call("game_state", "{}");
	expect_in(
		&popup,
		"  GamePopup 250,135 524x155, modal, title \\\"Oh, Come on.\\\", popup REALLYRETIRE",
	);
	expect_in(
		&popup,
		"    Are you ready to retire?\\n    \
		 choices (Up and Down move the selection, Return picks it):\\n      \
		 1. No. Why? (selected)\\n      \
		 2. Yes, end this nightmare.\\n",
	);
	// Its first choice, No, is the one picked.
	client.input(&key("Return"));
	expect_not_in(&client.call("game_state", "{}"), "REALLYRETIRE");
	let run = quit(running, &client);
	assert!(run.status.success(), "{}\n{}", run.status, run.output);
	expect_in(&run.output, "MCP: serving at http://127.0.0.1:");

	let recorded = String::from_utf8(std::fs::read(&recording).unwrap()).unwrap();
	for line in [
		" wait idle 30000\n",
		" click 219 425 left\n",
		" click 727 233 left\n",
		" key ctrl+q\n",
		" close\n",
	] {
		expect_in(&recorded, line);
	}
	expect_not_in(&recorded, "mcp");
}

/// The settings' port serves a person's game, and a deterministic run (a
/// test's, or an agent's own) takes no port from them, which leaves the port
/// that agents connect to for the person's game.
#[test]
fn settings_port_outside_deterministic_runs() {
	let Some(case) = Case::start(LIMIT) else {
		return;
	};
	for deterministic in [true, false] {
		let name = if deterministic {
			"deterministic"
		} else {
			"real_time"
		};
		for attempt in 0..3 {
			let port = free_port();
			let path = case
				.scratch()
				.join(format!("eightyshields_{name}_{attempt}.ini"));
			std::fs::write(&path, format!("[MCP]\nPort={port}\n")).unwrap();
			let serving = format!("MCP: serving at http://127.0.0.1:{port}/mcp");
			let overlay = case.scratch().join(format!("ov_{name}_{attempt}"));
			std::fs::create_dir(&overlay).unwrap();
			let mut command = case.command();
			command
				.env("CIV3R_OVERLAY", &overlay)
				.env("CIV3R_SETTINGS", &path)
				.env("CIV3R_DETERMINISTIC", if deterministic { "1" } else { "0" })
				.env("CIV3R_SCRIPT", "quit");
			let log = case.run_ok(name, command);
			if deterministic {
				expect_not_in(&log, &serving);
				break;
			}
			if log.contains("(the settings' [MCP] Port); going on without it") && attempt < 2 {
				continue;
			}
			expect_in(&log, &serving);
			break;
		}
	}
}
