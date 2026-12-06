#![deny(unsafe_code)]
//! A network session: the players of one game on one or more machines, the
//! messages between them, and the description that its host gives it. Each
//! process takes part in at most one session at a time (`process`'s
//! functions, re-exported here); `Session` is one machine's side, several
//! per process in tests.
//!
//! The backend serves a session on this machine alone, for hot seat and play
//! by e-mail, and one with other machines that run the same build of the
//! remaster, over UDP with ENet: on the local network, found by broadcast,
//! or at an address (Direct IP). It speaks its own protocol, not DirectPlay's.

mod discovery;
mod identity;
mod process;
mod session;
mod transport;
mod types;
mod wire;

use civ3_core::log::{Level, log};

pub use identity::{comparable, identity, identity_differences, options_from_environment};
pub use process::{
	description, dispatch, find_hosts, flush, host, join, leave, leave_silently, next_due_us,
	player_info, send, set_local_info, start, stop, stop_finding, stop_joining, take, wait_players,
};
pub use session::{Callbacks, Session, new_session};
pub use types::{
	Address, Answer, BuildIdentity, Description, EVERYONE, Event, Listener, Options, Player,
	PlayerInfo, Reason, Status,
};

#[cfg(test)]
fn test_options() -> Options {
	Options {
		base: 0,
		name: vec![],
		lan_dir: vec![],
		timeout_ms: 0,
		gated: true,
		allow: false,
		build: BuildIdentity {
			protocol: wire::PROTOCOL,
			key: b"abcd".to_vec(),
		},
	}
}

#[derive(Clone)]
struct Member {
	id: u32,
	info: PlayerInfo,
	addr: Address,
}

enum Arrival {
	Welcome {
		you: u32,
		host: u32,
		desc: Description,
		members: Vec<Member>,
		reply: Vec<u8>,
	},
	Refused(Status, BuildIdentity, Vec<u8>),
	Failed,
	Joined(Member),
	Left(u32, Reason),
	Migrated(u32),
	Ended(Reason),
	Received(u32, Vec<u8>),
	PlayerInfo(u32, PlayerInfo),
	Request {
		link: u64,
		addr: Address,
		info: PlayerInfo,
		data: Vec<u8>,
	},
	RefusedPeer(Status, BuildIdentity),
	Query(std::net::SocketAddr, u32, [u8; 16], Vec<u8>),
	Found(Address, u32, Description, Vec<u8>),
}

impl Arrival {
	// Discovery and incoming requests have their own nonce or link identity.
	// A cancelled outgoing join can discard all other arrivals from that session.
	fn independent_of_join(&self) -> bool {
		matches!(
			self,
			Self::Query(..) | Self::Found(..) | Self::Request { .. } | Self::RefusedPeer(..)
		)
	}
}

impl Options {
	fn log(&self, message: &str, warning: bool) {
		let level = if warning { Level::Warn } else { Level::Info };
		if self.name.is_empty() {
			log(level, format_args!("net: {message}"));
		} else {
			log(
				level,
				format_args!("net: ({}) {message}", String::from_utf8_lossy(&self.name)),
			);
		}
	}
}
