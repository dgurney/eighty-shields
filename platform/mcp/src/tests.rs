//! The server over HTTP, as an agent's client reaches it, with the test's
//! thread in the game thread's place: the requests the tools make of it,
//! their answers, the protocol's errors, and a call its client leaves.

use std::io::{Read, Write};
use std::net::{SocketAddr, TcpStream};
use std::thread;
use std::time::{Duration, Instant};

use civ3_window::{Area, Query};

use crate::{Action, Button, Part, Request, Wait, start};

const VERSION: &str = "2026-07-28";
const LIMIT: Duration = Duration::from_secs(10);

/// A JSON-RPC request's body, its parameters with the request metadata
/// that 2026-07-28 requires.
fn body(method: &str, params: &str) -> String {
	let meta = format!(
		r#""_meta":{{"io.modelcontextprotocol/protocolVersion":"{VERSION}","io.modelcontextprotocol/clientCapabilities":{{}},"io.modelcontextprotocol/clientInfo":{{"name":"test","version":"1"}}}}"#
	);
	let params = if params.is_empty() {
		meta
	} else {
		format!("{params},{meta}")
	};
	format!(r#"{{"jsonrpc":"2.0","id":7,"method":"{method}","params":{{{params}}}}}"#)
}

/// The HTTP request for `method` (and the tool `name`), sent; the
/// connection, whose answer is still to read.
fn send(address: SocketAddr, method: &str, name: &str, body: &str, origin: &str) -> TcpStream {
	let mut stream = TcpStream::connect(address).unwrap();
	stream.set_read_timeout(Some(LIMIT)).unwrap();
	let mut request = format!(
		"POST /mcp HTTP/1.1\r\nHost: {address}\r\nContent-Type: application/json\r\n\
		 Accept: application/json, text/event-stream\r\nMCP-Protocol-Version: {VERSION}\r\n\
		 Mcp-Method: {method}\r\nContent-Length: {}\r\nConnection: close\r\n",
		body.len()
	);
	if !name.is_empty() {
		request.push_str(&format!("Mcp-Name: {name}\r\n"));
	}
	if !origin.is_empty() {
		request.push_str(&format!("Origin: {origin}\r\n"));
	}
	request.push_str("\r\n");
	request.push_str(body);
	stream.write_all(request.as_bytes()).unwrap();
	stream
}

/// The answer's status and body.
fn read(mut stream: TcpStream) -> (u16, String) {
	let mut response = String::new();
	stream.read_to_string(&mut response).unwrap();
	let (head, rest) = response.split_once("\r\n\r\n").unwrap();
	let status = head[9..12].parse().unwrap();
	if !head
		.to_ascii_lowercase()
		.contains("transfer-encoding: chunked")
	{
		return (status, rest.to_owned());
	}
	let mut body = String::new();
	let mut rest = rest;
	while let Some((size, after)) = rest.split_once("\r\n") {
		let size = usize::from_str_radix(size.trim(), 16).unwrap();
		if size == 0 {
			break;
		}
		body.push_str(&after[..size]);
		rest = &after[size + 2..];
	}
	(status, body)
}

fn post(address: SocketAddr, method: &str, name: &str, params: &str) -> (u16, String) {
	read(send(address, method, name, &body(method, params), ""))
}

#[track_caller]
fn expect_in(text: &str, needle: &str) {
	assert!(text.contains(needle), "expected {needle:?} in:\n{text}");
}

#[test]
fn discovery_lists_the_tools() {
	let server = start(0).unwrap();
	let address = server.address();
	let (status, discovered) = post(address, "server/discover", "", "");
	assert_eq!(status, 200, "{discovered}");
	for needle in [
		r#""supportedVersions":["#,
		VERSION,
		r#""tools":{"#,
		"unofficial remaster of Civilization III",
		r#""name":"eighty-shields""#,
	] {
		expect_in(&discovered, needle);
	}
	let (status, listed) = post(address, "tools/list", "", "");
	assert_eq!(status, 200, "{listed}");
	for tool in [
		"screenshot",
		"input",
		"wait",
		"game_state",
		"units",
		"cities",
		"tiles",
	] {
		expect_in(&listed, &format!(r#""name":"{tool}""#));
	}
	expect_in(&listed, r#""readOnlyHint":true"#);
}

/// A tool's call reaches the game's thread as its request, and the answer's
/// text and image reach the client.
#[test]
fn calls_reach_the_game_and_its_answers_the_client() {
	let server = start(0).unwrap();
	let address = server.address();
	let arguments = r#""name":"input","arguments":{"actions":[{"type":"click","x":287,"y":425,"button":"right"},{"type":"key","key":"ctrl+s"},{"type":"close"}],"wait":"stable","timeout_ms":9000,"screenshot":true}"#;
	let client = thread::spawn(move || post(address, "tools/call", "input", arguments));
	let call = server.wait(LIMIT).expect("the call");
	assert_eq!(
		call.request,
		Request::Input {
			actions: vec![
				Action::Click {
					x: 287,
					y: 425,
					button: Button::Right
				},
				Action::Key {
					key: String::from("ctrl+s")
				},
				Action::Close,
			],
			wait: Wait::Stable(9000),
			screenshot: true,
		}
	);
	call.answer(Ok(vec![
		Part::Text(String::from("t=5 idle 500ms")),
		Part::Png(vec![1, 2, 3]),
	]));
	let (status, answered) = client.join().unwrap();
	assert_eq!(status, 200, "{answered}");
	for needle in [
		r#""text":"t=5 idle 500ms""#,
		r#""type":"image","data":"AQID","mimeType":"image/png""#,
		r#""isError":false"#,
	] {
		expect_in(&answered, needle);
	}

	let arguments = r#""name":"tiles","arguments":{"x":4,"y":6,"width":3,"height":2}"#;
	let client = thread::spawn(move || post(address, "tools/call", "tiles", arguments));
	let call = server.wait(LIMIT).expect("the call");
	assert_eq!(
		call.request,
		Request::Query(Query::Tiles(Area {
			x: 4,
			y: 6,
			width: 3,
			height: 2
		}))
	);
	call.answer(Err(String::from("no game is running")));
	let (status, answered) = client.join().unwrap();
	assert_eq!(status, 200, "{answered}");
	expect_in(&answered, r#""text":"no game is running""#);
	expect_in(&answered, r#""isError":true"#);
}

/// Arguments out of range fail as the tool's errors, and the game's thread
/// never sees them; a tool that does not exist, a page of another site and
/// a header that the body contradicts are the protocol's errors.
#[test]
fn refusals() {
	let server = start(0).unwrap();
	let address = server.address();
	for (name, arguments, error) in [
		(
			"wait",
			r#"{"timeout_ms":0}"#,
			"timeout_ms must be from 1 to 600000",
		),
		(
			"tiles",
			r#"{"x":0,"y":0,"width":30,"height":30}"#,
			"at most 400 tiles",
		),
		("cities", r#"{"player":40}"#, "player must be from 0 to 31"),
		(
			"input",
			r#"{"actions":[{"type":"scroll","notches":300}]}"#,
			"scroll: notches must be from -273 to 273",
		),
	] {
		let params = format!(r#""name":"{name}","arguments":{arguments}"#);
		let (status, answered) = post(address, "tools/call", name, &params);
		assert_eq!(status, 200, "{answered}");
		expect_in(&answered, error);
		expect_in(&answered, r#""isError":true"#);
	}
	assert!(server.take().is_none());

	let params = r#""name":"build_wonder","arguments":{}"#;
	let (_, answered) = post(address, "tools/call", "build_wonder", params);
	expect_in(&answered, r#""error":{"code":-32602"#);

	let discover = body("server/discover", "");
	let (status, _) = read(send(
		address,
		"server/discover",
		"",
		&discover,
		"https://example.com",
	));
	assert_eq!(status, 403);
	let (status, _) = read(send(
		address,
		"server/discover",
		"",
		&discover,
		"http://localhost:6274",
	));
	assert_eq!(status, 200);

	let (status, answered) = read(send(address, "tools/list", "", &discover, ""));
	assert_eq!(status, 400, "{answered}");
	expect_in(&answered, "-32020");
}

/// A client that closes its connection before the answer leaves its call
/// abandoned, so that the game can drop it.
#[test]
fn a_call_left_is_abandoned() {
	let server = start(0).unwrap();
	let params = r#""name":"wait","arguments":{"until":"idle"}"#;
	let stream = send(
		server.address(),
		"tools/call",
		"wait",
		&body("tools/call", params),
		"",
	);
	let call = server.wait(LIMIT).expect("the call");
	assert_eq!(
		call.request,
		Request::Input {
			actions: Vec::new(),
			wait: Wait::Idle(30_000),
			screenshot: false
		}
	);
	assert!(!call.abandoned());
	drop(stream);
	let deadline = Instant::now() + LIMIT;
	while !call.abandoned() {
		assert!(Instant::now() < deadline, "the call was not abandoned");
		thread::sleep(Duration::from_millis(10));
	}
}

#[test]
fn a_taken_port_is_refused() {
	let server = start(0).unwrap();
	let error = start(server.address().port()).err().unwrap();
	assert!(error.starts_with("cannot listen on 127.0.0.1:"), "{error}");
}
