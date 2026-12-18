//! The process's network session: the game's one session at a time, with its
//! listener passed to the calls that can deliver events at once.
//!
//! What a call does follows DirectPlay 8's peer, as far as the game can tell
//! them apart:
//!
//! - Hosting creates the local player, and its PlayerCreated reaches the
//!   listener before host() returns.
//! - Every message is delivered once, whole, and in the order its sender
//!   sent it, whatever its size. A message to everyone reaches the local
//!   player too, unless the sender asks for no loopback.
//! - A machine that joins hears of every player before its JoinResult, its
//!   own player last; the others hear of it before any message it sends.
//! - Leaving destroys every player, each with its PlayerDestroyed before
//!   leave() returns, and so does the end of the session on the machines left
//!   in it.
//! - Where the host's description has migrate_host, the host's departure
//!   makes the player that joined first of those left the host
//!   (HostMigrated); otherwise it ends the session.
//! - Every other event waits in a queue until dispatch(), which the
//!   platform's message pump calls on the game's thread. In deterministic
//!   mode, what other machines send reaches the queue only between the steps
//!   of the session's script (take() and flush()), so that a scripted session
//!   replays the same.

use std::cell::Cell;
use std::sync::LazyLock;

use civ3_core::rounds;
use parking_lot::ReentrantMutex;

use crate::identity::{options_from_environment, warn_refused};
use crate::session::{Callbacks, Session, new_session};
use crate::{
	Address, Answer, BuildIdentity, Description, Event, Listener, Options, Player, PlayerInfo,
	Reason, Status,
};

struct Node {
	options: Options,
	session: Box<Session>,
	started: Cell<bool>,
}

// Every entry to the session is serialized, including those of the process's
// exit; the listener's calls enter it again on the same thread.
static NODE: LazyLock<ReentrantMutex<Node>> = LazyLock::new(|| {
	let options = options_from_environment(civ3_io::config::current().allow_uncompared_builds);
	// A process that exits in a session leaves it as a player who quits does,
	// without events: the others hear of a departure, not of a link lost at
	// its timeout.
	civ3_core::process::at_exit(leave_silently);
	ReentrantMutex::new(Node {
		session: new_session(options.clone()),
		options,
		started: Cell::new(false),
	})
});

// The listener's events and queries, which are game code to the repeat
// check, and a refusal for another build told to the player.
struct Delivery<'a> {
	listener: &'a mut dyn Listener,
	options: &'a Options,
}

impl Delivery<'_> {
	fn event(&mut self, event: Event) {
		rounds::game_code_ran();
		self.listener.event(event);
	}
}

impl Callbacks for Delivery<'_> {
	fn created(&mut self, player: u32) {
		self.event(Event::PlayerCreated(player));
	}
	fn destroyed(&mut self, player: u32, reason: Reason) {
		self.event(Event::PlayerDestroyed(player, reason));
	}
	fn received(&mut self, player: u32, data: &[u8]) {
		self.event(Event::Received(player, data.to_vec()));
	}
	fn found(&mut self, description: Description, host: Address, rtt: u32, reply: Vec<u8>) {
		self.event(Event::HostFound {
			description,
			host,
			round_trip_ms: rtt,
			reply,
		});
	}
	fn joined(&mut self, result: Status, player: u32, reply: &[u8]) {
		self.event(Event::JoinResult {
			result,
			player,
			reply: reply.to_vec(),
		});
	}
	fn ended(&mut self, reason: Reason) {
		self.event(Event::SessionEnded(reason));
	}
	fn migrated(&mut self, player: u32) {
		self.event(Event::HostMigrated(player));
	}
	fn query(&mut self, joining: bool, data: &[u8]) -> Answer {
		rounds::game_code_ran();
		if joining {
			self.listener.join_query(data)
		} else {
			self.listener.find_query(data)
		}
	}
	fn warn_build(&mut self, other: BuildIdentity, result: Status, other_is_host: bool) {
		warn_refused(self.options, &other, result, other_is_host);
	}
}

fn with_started(call: impl FnOnce(&Node) -> Status) -> Status {
	let node = NODE.lock();
	if node.started.get() {
		call(&node)
	} else {
		Status::NotStarted
	}
}

// Starts the network for the game's session.
pub fn start() -> Status {
	let node = NODE.lock();
	if node.started.replace(true) {
		return Status::AlreadyStarted;
	}
	node.session.start();
	Status::Ok
}

// Leaves any session without its events, drops the queue and stops.
pub fn stop() {
	let node = NODE.lock();
	node.session.stop();
	node.started.set(false);
}

pub fn host(listener: &mut dyn Listener, description: Description, local: PlayerInfo) -> Status {
	rounds::effect("net::host");
	with_started(|node| {
		node.session.host(
			&mut Delivery {
				listener,
				options: &node.options,
			},
			description,
			local,
		)
	})
}

// Searches for sessions of `application` at `at`, or on the local network
// without it, until stop_finding(): again at DirectPlay's enumeration
// interval. Each answer is a HostFound event.
pub fn find_hosts(application: &[u8; 16], at: Option<Address>, query: &[u8]) -> Status {
	with_started(|node| {
		let direct = at.is_some();
		node.session
			.find(application, direct, at.unwrap_or_default(), query)
	})
}

pub fn stop_finding() {
	NODE.lock().session.stop_finding();
}

// Joins the session at `at`. With `wait`, the JoinResult reaches the listener
// before join() returns, which returns its result; otherwise it returns
// Pending and the event is queued.
pub fn join(
	listener: &mut dyn Listener,
	at: Address,
	local: PlayerInfo,
	data: &[u8],
	wait: bool,
) -> Status {
	rounds::effect("net::join");
	with_started(|node| {
		node.session.join(
			&mut Delivery {
				listener,
				options: &node.options,
			},
			at,
			local,
			data,
			wait,
		)
	})
}

// Ends a join under way: its JoinResult, Cancelled, is due now.
pub fn stop_joining() {
	NODE.lock().session.stop_joining();
}

pub fn leave(listener: &mut dyn Listener) -> Status {
	rounds::effect("net::leave");
	with_started(|node| {
		node.session.leave(&mut Delivery {
			listener,
			options: &node.options,
		})
	})
}

// Sends `data` to `to` (a player, or EVERYONE).
pub fn send(to: Player, data: &[u8], loopback: bool) -> Status {
	rounds::effect("net::send");
	with_started(|node| node.session.send(to, data, loopback))
}

pub fn player_info(player: Player) -> Option<PlayerInfo> {
	let node = NODE.lock();
	let mut info = PlayerInfo::default();
	node.session.player_info(player, &mut info).then_some(info)
}

// The local player's information, before a session or in one.
pub fn set_local_info(info: PlayerInfo) -> Status {
	rounds::effect("net::set_local_info");
	with_started(|node| node.session.set_info(info))
}

pub fn description() -> Option<Description> {
	let node = NODE.lock();
	let mut description = Description::default();
	node.session
		.description(&mut description)
		.then_some(description)
}

// The platform's message pump: delivers the events queued before the call
// that are due. The game's thread only.
pub fn dispatch(listener: &mut dyn Listener) {
	let node = NODE.lock();
	if node.started.get() {
		node.session.dispatch(&mut Delivery {
			listener,
			options: &node.options,
		});
	}
}

// When the next queued event is due (civ3_core::clock::now_us()), or
// u64::MAX with none: deterministic mode's clock moves on to it.
pub fn next_due_us() -> u64 {
	NODE.lock().session.next_due_us()
}

// A step of a scripted session in deterministic mode sees what arrived
// before it began.
pub fn take() {
	NODE.lock().session.take();
}

// Waits, without the game's time passing, until what this machine sent has
// reached the transport of each machine it went to, or each has gone; an
// error after `timeout_ms` of the host's time.
pub fn flush(timeout_ms: u64) -> Result<(), String> {
	if NODE.lock().session.flush(timeout_ms) {
		Ok(())
	} else {
		Err(format!(
			"what this machine sent did not reach the others within {timeout_ms} ms"
		))
	}
}

// Leaves the session without the game's events, as a process that exits
// does: the others hear of a departure, not of a lost link. A script's quit
// does it before it answers.
pub fn leave_silently() {
	stop();
}

// Waits as flush does until the session has `players` players as this
// machine's transport knows them, or `timeout_ms` has passed.
pub fn wait_players(players: u32, timeout_ms: u64) -> Result<(), String> {
	let failure = NODE.lock().session.wait_players(players, timeout_ms);
	if failure.is_empty() {
		Ok(())
	} else {
		Err(failure)
	}
}
