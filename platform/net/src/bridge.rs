use crate::session::{Session, new_session};
use crate::wire::{comparable_key, protocol_version};

#[cxx::bridge(namespace = "platform::net::bridge")]
pub mod ffi {
	#[derive(Clone, Default)]
	struct PlayerInfo {
		name: Vec<u8>,
		data: Vec<u8>,
		local: bool,
		host: bool,
	}
	#[derive(Clone, Default)]
	struct Description {
		migrate_host: bool,
		instance: [u8; 16],
		application: [u8; 16],
		max_players: u32,
		players: u32,
		name: Vec<u8>,
		password: Vec<u8>,
		reserved: Vec<u8>,
		application_reserved: Vec<u8>,
	}
	#[derive(Clone, Default)]
	struct Address {
		host: Vec<u8>,
		port: u16,
	}
	#[derive(Clone, PartialEq, Eq)]
	struct BuildIdentity {
		protocol: u32,
		key: Vec<u8>,
	}
	#[derive(Clone)]
	struct Options {
		base: u16,
		name: Vec<u8>,
		lan_dir: Vec<u8>,
		timeout_ms: u32,
		gated: bool,
		allow: bool,
		build: BuildIdentity,
	}
	struct Answer {
		accept: bool,
		reply: Vec<u8>,
	}

	// CXX checks the discriminants against the public C++ enums at build time.
	#[namespace = "platform::net"]
	#[repr(i32)]
	enum Result {
		ok,
		pending,
		not_started,
		already_started,
		in_session,
		no_session,
		not_host,
		no_player,
		no_response,
		not_allowed,
		session_full,
		other_build,
		uncompared_build,
		cancelled,
	}
	#[namespace = "platform::net"]
	#[repr(u8)]
	enum Reason {
		left,
		connection_lost,
		session_ended,
	}

	// SAFETY: the C++ adapter borrows arguments for the call only. Callbacks run
	// synchronously on the caller's thread, with no Rust state borrowed.
	unsafe extern "C++" {
		include!("native.h");
		#[namespace = "platform::net"]
		type Result;
		#[namespace = "platform::net"]
		type Reason;
		type Callbacks;
		fn created(self: &Callbacks, player: u32);
		fn destroyed(self: &Callbacks, player: u32, reason: Reason);
		fn received(self: &Callbacks, player: u32, data: &[u8]);
		fn changed(self: &Callbacks);
		fn found(
			self: &Callbacks,
			description: Description,
			addr: Address,
			rtt: u32,
			data: Vec<u8>,
		);
		fn joined(self: &Callbacks, result: Result, player: u32, data: &[u8]);
		fn ended(self: &Callbacks, reason: Reason);
		fn migrated(self: &Callbacks, player: u32);
		fn query(self: &Callbacks, joining: bool, data: &[u8]) -> Answer;
		fn warn_build(self: &Callbacks, other: BuildIdentity, result: Result, other_is_host: bool);
		fn game_time_us() -> u64;
		fn instance_guid() -> [u8; 16];
		#[allow(dead_code)] // Standalone Rust tests log to stderr.
		fn log_message(message: &str, warning: bool);
	}
	extern "Rust" {
		type Session;
		fn new_session(options: Options) -> Box<Session>;
		fn protocol_version() -> u32;
		fn comparable_key(key: &[u8]) -> bool;
		fn start(self: &Session);
		fn stop(self: &Session);
		fn host(self: &Session, cb: &Callbacks, desc: Description, info: PlayerInfo) -> Result;
		fn find(self: &Session, app: &[u8; 16], direct: bool, addr: Address, data: &[u8])
		-> Result;
		fn stop_finding(self: &Session);
		fn join(
			self: &Session,
			cb: &Callbacks,
			addr: Address,
			info: PlayerInfo,
			data: &[u8],
			wait: bool,
		) -> Result;
		fn stop_joining(self: &Session);
		fn leave(self: &Session, cb: &Callbacks) -> Result;
		fn send(self: &Session, to: u32, data: &[u8], loopback: bool) -> Result;
		fn players(self: &Session) -> Vec<u32>;
		fn player_info(self: &Session, id: u32, out: &mut PlayerInfo) -> bool;
		fn set_info(self: &Session, info: PlayerInfo) -> Result;
		fn description(self: &Session, out: &mut Description) -> bool;
		fn set_description(self: &Session, desc: Description) -> Result;
		fn addresses(self: &Session) -> Vec<Address>;
		fn dispatch(self: &Session, cb: &Callbacks);
		fn next_due_us(self: &Session) -> u64;
		fn take(self: &Session);
		fn flush(self: &Session, timeout_ms: u64) -> bool;
		fn wait_players(self: &Session, count: u32, timeout_ms: u64) -> String;
		fn port(self: &Session) -> u16;
		fn sever(self: &Session);
	}
}
