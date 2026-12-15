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

#[cfg(not(target_os = "emscripten"))]
mod discovery;
#[cfg(not(target_os = "emscripten"))]
mod identity;
#[cfg_attr(target_os = "emscripten", path = "offline.rs")]
mod process;
#[cfg(not(target_os = "emscripten"))]
mod session;
#[cfg(not(target_os = "emscripten"))]
mod transport;
mod types;
#[cfg(not(target_os = "emscripten"))]
mod wire;

#[cfg(not(target_os = "emscripten"))]
use civ3_core::log::{Level, log};

#[cfg(not(target_os = "emscripten"))]
pub use identity::{comparable, identity, identity_differences, options_from_environment};
pub use process::{
	description, dispatch, find_hosts, flush, host, join, leave, leave_silently, next_due_us,
	player_info, send, set_local_info, start, stop, stop_finding, stop_joining, take, wait_players,
};
#[cfg(not(target_os = "emscripten"))]
pub use session::{Callbacks, Session, new_session};
pub use types::{
	Address, Answer, BuildIdentity, Description, EVERYONE, Event, Listener, Options, Player,
	PlayerInfo, Reason, Status,
};

pub const AVAILABLE: bool = !cfg!(target_os = "emscripten");

// Leave room for a full-size save transfer alongside ordinary commands.
pub const MAX_QUEUED_MESSAGES: usize = 8192;
pub const MAX_QUEUED_BYTES: usize = 128 << 20;

#[cfg(all(test, not(target_os = "emscripten")))]
fn test_options() -> Options {
	Options {
		base: 0,
		name: String::new(),
		lan_dir: None,
		timeout_ms: 0,
		gated: true,
		allow: false,
		build: BuildIdentity {
			protocol: wire::PROTOCOL,
			key: String::from("abcd"),
		},
	}
}

#[cfg(not(target_os = "emscripten"))]
#[derive(Clone)]
struct Member {
	id: u32,
	rejoin_hash: [u8; 32],
	info: PlayerInfo,
	addr: Address,
}

#[cfg(not(target_os = "emscripten"))]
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

#[cfg(not(target_os = "emscripten"))]
impl Arrival {
	// Leave space for the roster to depart or migrate even with a full inbox.
	fn reserve(&self, count: usize, bytes: &mut usize) -> bool {
		let size = match self {
			Self::Received(_, data) | Self::Query(_, _, _, data) | Self::Found(_, _, _, data) => {
				data.len()
			}
			Self::Request { info, data, .. } => data.len() + info.data.len() + info.name.len(),
			Self::PlayerInfo(_, info) | Self::Joined(Member { info, .. }) => {
				info.data.len() + info.name.len()
			}
			Self::RefusedPeer(_, build) => build.key.len(),
			_ => return count < MAX_QUEUED_MESSAGES + 2 * wire::MAX_MEMBERS,
		};
		if count >= MAX_QUEUED_MESSAGES || *bytes + size > MAX_QUEUED_BYTES {
			return false;
		}
		*bytes += size;
		true
	}

	// Discovery and incoming requests have their own nonce or link identity.
	// A cancelled outgoing join can discard all other arrivals from that session.
	fn independent_of_join(&self) -> bool {
		matches!(
			self,
			Self::Query(..) | Self::Found(..) | Self::Request { .. } | Self::RefusedPeer(..)
		)
	}
}

#[cfg(not(target_os = "emscripten"))]
impl Options {
	fn log(&self, message: &str, warning: bool) {
		let level = if warning { Level::Warn } else { Level::Info };
		if self.name.is_empty() {
			log(level, format_args!("net: {message}"));
		} else {
			log(level, format_args!("net: ({}) {message}", self.name));
		}
	}
}
