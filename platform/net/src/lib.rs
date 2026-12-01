#![deny(unsafe_code)]

#[allow(unsafe_code)]
mod bridge;
mod discovery;
mod session;
mod transport;
mod wire;

#[cfg(not(test))]
use bridge::ffi::log_message;
use bridge::ffi::{Address, BuildIdentity, Description, PlayerInfo, Reason, Result as Status};

#[cfg(test)]
fn log_message(message: &str, _: bool) {
	eprintln!("{message}");
}

#[cfg(test)]
fn test_options() -> bridge::ffi::Options {
	bridge::ffi::Options {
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
	Description(Description),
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

impl bridge::ffi::Options {
	fn log(&self, message: &str, warning: bool) {
		if self.name.is_empty() {
			log_message(message, warning);
		} else {
			log_message(
				&format!("({}) {message}", String::from_utf8_lossy(&self.name)),
				warning,
			);
		}
	}
}
