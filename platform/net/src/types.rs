//! A session's values as the game and the wire see them. Names, passwords
//! and data are the game's own bytes, carried unchanged.

use std::path::PathBuf;

// A player's id in its session: never 0, which addresses everyone.
pub type Player = u32;
pub const EVERYONE: Player = 0;

// What a call or a join came to. The numbers are the wire's.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(u32)]
pub enum Status {
	#[default]
	Ok,
	// Under way: its event follows.
	Pending,
	NotStarted,
	AlreadyStarted,
	// Already hosting or joined.
	InSession,
	NoSession,
	NotHost,
	NoPlayer,
	// No host answered.
	NoResponse,
	// The host refused.
	NotAllowed,
	// The host has max_players already.
	SessionFull,
	// The host runs another build (identity()).
	OtherBuild,
	// Both builds lack the inputs key, and a player doesn't allow that.
	UncomparedBuild,
	// Stopped before it ended.
	Cancelled,
}

// Why a player went or the session ended: it left, its connection was lost,
// or the session it was in ended.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
#[repr(u8)]
pub enum Reason {
	#[default]
	Left,
	ConnectionLost,
	SessionEnded,
}

// A session's description, as its host sets it.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Description {
	// The host's departure moves hosting to another player rather than
	// ending the session.
	pub migrate_host: bool,
	// Made by host() when all zero.
	pub instance: [u8; 16],
	pub application: [u8; 16],
	// 0: no limit.
	pub max_players: u32,
	// Ignored when set; the session's count when read.
	pub players: u32,
	pub name: Vec<u8>,
	pub password: Vec<u8>,
	pub reserved: Vec<u8>,
	pub application_reserved: Vec<u8>,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct PlayerInfo {
	pub name: Vec<u8>,
	pub data: Vec<u8>,
	// Ignored when set.
	pub local: bool,
	pub host: bool,
}

// Where a session is: a host name or address and a port, 0 for the default.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Address {
	pub host: String,
	pub port: u16,
}

// The build's identity: the protocol's version and the inputs key of the
// source tree it was built from. A host refuses a machine with another.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct BuildIdentity {
	pub protocol: u32,
	pub key: String,
}

// How a session runs on this machine.
#[derive(Clone, Debug, Default)]
pub struct Options {
	// The first of the ports searched (DirectPlay's 2302). CIV3R_NET_PORT.
	pub base: u16,
	// An optional tag for the log.
	pub name: String,
	// Deterministic LAN discovery's directory (files named by the hosts'
	// ports at 127.0.0.1). CIV3R_NET_LAN.
	pub lan_dir: Option<PathBuf>,
	// The links' timeout in ms (0: ENet's default). CIV3R_NET_TIMEOUT_MS.
	pub timeout_ms: u32,
	// What arrives waits until take() (deterministic mode).
	pub gated: bool,
	// [Network] AllowUncomparedBuilds.
	pub allow: bool,
	pub build: BuildIdentity,
}

// A host's answer to a machine's join or search: whether it may, and what
// it is told.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct Answer {
	pub accept: bool,
	pub reply: Vec<u8>,
}

// What the session tells its listener.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Event {
	PlayerCreated(Player),
	PlayerDestroyed(Player, Reason),
	// The sender and the message.
	Received(Player, Vec<u8>),
	// A host's answer to a search, and its reply to the query.
	HostFound {
		description: Description,
		host: Address,
		round_trip_ms: u32,
		reply: Vec<u8>,
	},
	// A join's result, the local player where it joined, and the host's reply.
	JoinResult {
		result: Status,
		player: Player,
		reply: Vec<u8>,
	},
	SessionEnded(Reason),
	// The new host.
	HostMigrated(Player),
}

// Who hears the session's events: the game, on its own thread. It may call
// back into the session. A host is asked for its answers to other machines'
// joins and searches.
pub trait Listener {
	fn event(&mut self, event: Event);
	fn join_query(&mut self, data: &[u8]) -> Answer;
	fn find_query(&mut self, data: &[u8]) -> Answer;
}
