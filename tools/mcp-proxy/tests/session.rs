//! One harness session, with the game's HTTP server coming and going.
//! The test stands in for the game's thread.

use std::io::{BufRead, BufReader, Write};
use std::net::{Ipv4Addr, TcpListener, TcpStream};
use std::process::{Child, Command, Stdio};
use std::sync::mpsc::{self, Receiver};
use std::thread;
use std::time::{Duration, Instant};

use civ3_mcp::{Action, Part, Request, Wait, start};

const LIMIT: Duration = Duration::from_secs(10);

struct Session {
	child: Child,
	lines: Receiver<String>,
}

impl Session {
	fn launch(port: u16) -> Self {
		let mut child = Command::new(env!("CARGO_BIN_EXE_civ3-mcp-proxy"))
			.arg(port.to_string())
			.stdin(Stdio::piped())
			.stdout(Stdio::piped())
			.spawn()
			.unwrap();
		let stdout = child.stdout.take().unwrap();
		let (sender, lines) = mpsc::channel();
		thread::spawn(move || {
			for line in BufReader::new(stdout).lines() {
				if sender.send(line.unwrap()).is_err() {
					break;
				}
			}
		});
		Self { child, lines }
	}

	fn send(&mut self, message: &str) {
		writeln!(self.child.stdin.as_mut().unwrap(), "{message}").unwrap();
	}

	#[track_caller]
	fn expect(&self, parts: &[&str]) {
		let line = self.lines.recv_timeout(LIMIT).unwrap();
		for part in parts {
			assert!(line.contains(part), "expected {part} in {line}");
		}
	}

	fn initialize(&mut self) {
		self.send(r#"{"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"test","version":"1"}}}"#);
		self.expect(&["eighty-shields", "2025-11-25"]);
		self.send(r#"{"jsonrpc":"2.0","method":"notifications/initialized"}"#);
	}

	fn call(&mut self, id: u32, name: &str, arguments: &str) {
		self.send(&format!(r#"{{"jsonrpc":"2.0","id":{id},"method":"tools/call","params":{{"name":"{name}","arguments":{arguments}}}}}"#));
	}
}

impl Drop for Session {
	fn drop(&mut self) {
		let _ = self.child.kill();
		let _ = self.child.wait();
	}
}

#[test]
fn discovery_offline_and_calls_across_restarts() {
	let port = TcpListener::bind((Ipv4Addr::LOCALHOST, 0))
		.unwrap()
		.local_addr()
		.unwrap()
		.port();
	let mut session = Session::launch(port);
	session.initialize();
	session.send(r#"{"jsonrpc":"2.0","id":1,"method":"tools/list"}"#);
	session.expect(&[
		r#""name":"screenshot""#,
		r#""name":"input""#,
		r#""name":"wait""#,
		r#""name":"game_state""#,
		r#""name":"cities""#,
		r#""name":"units""#,
		r#""name":"tiles""#,
		"inputSchema",
		"readOnlyHint",
	]);
	let before = Instant::now();
	session.call(2, "game_state", "{}");
	session.expect(&[r#""isError":true"#, &format!("CIV3R_MCP={port}")]);
	assert!(before.elapsed() < Duration::from_secs(2));

	let server = start(port).unwrap();
	session.call(
		3,
		"input",
		r#"{"actions":[{"type":"key","key":"Return"}],"screenshot":true}"#,
	);
	let call = server.wait(LIMIT).unwrap();
	assert_eq!(
		call.request,
		Request::Input {
			actions: vec![Action::Key {
				key: "Return".into()
			}],
			wait: Wait::Idle(30_000),
			screenshot: true,
		}
	);
	// An accepted call can outlast the connection deadline.
	thread::sleep(Duration::from_millis(350));
	call.answer(Ok(vec![
		Part::Text("idle".into()),
		Part::Png(vec![1, 2, 3]),
	]));
	session.expect(&[
		r#""id":3"#,
		r#""isError":false"#,
		"idle",
		"image/png",
		"AQID",
	]);
	session.call(4, "tiles", r#"{"x":0,"y":0,"width":21,"height":20}"#);
	session.expect(&[r#""isError":true"#, "at most 400 tiles"]);
	assert!(server.take().is_none());

	let address = server.address();
	drop(server);
	let deadline = Instant::now() + LIMIT;
	while TcpStream::connect(address).is_ok() {
		assert!(Instant::now() < deadline);
		thread::sleep(Duration::from_millis(10));
	}
	session.call(5, "wait", "{}");
	session.expect(&[r#""isError":true"#, "Game MCP unavailable"]);
	let server = start(port).unwrap();
	session.call(6, "game_state", "{}");
	let call = server.wait(LIMIT).unwrap();
	assert_eq!(call.request, Request::GameState);
	call.answer(Ok(vec![Part::Text("main menu".into())]));
	session.expect(&[r#""id":6"#, "main menu"]);
}

#[test]
fn cancellation_reaches_the_game() {
	let server = start(0).unwrap();
	let mut session = Session::launch(server.address().port());
	session.initialize();
	session.call(1, "wait", "{}");
	let call = server.wait(LIMIT).unwrap();
	assert!(!call.abandoned());
	session
		.send(r#"{"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1}}"#);
	let deadline = Instant::now() + LIMIT;
	while !call.abandoned() {
		assert!(Instant::now() < deadline, "the game still has a client");
		thread::sleep(Duration::from_millis(10));
	}
}

#[test]
fn an_unresponsive_listener_never_gets_input() {
	use std::io::Read;

	let listener = TcpListener::bind((Ipv4Addr::LOCALHOST, 0)).unwrap();
	let mut session = Session::launch(listener.local_addr().unwrap().port());
	session.initialize();
	let before = Instant::now();
	session.call(1, "input", r#"{"actions":[{"type":"key","key":"Return"}]}"#);
	session.expect(&[r#""isError":true"#, "Game MCP unavailable"]);
	assert!(before.elapsed() < Duration::from_secs(2));
	listener.set_nonblocking(true).unwrap();
	let (mut stream, _) = listener.accept().unwrap();
	stream.set_read_timeout(Some(LIMIT)).unwrap();
	let mut request = String::new();
	stream.read_to_string(&mut request).unwrap();
	assert!(request.contains("server/discover"));
	assert!(!request.contains("tools/call"));
}
