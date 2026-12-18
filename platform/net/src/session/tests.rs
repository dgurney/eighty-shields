//! Several machines' sessions in one process over 127.0.0.1: what each call
//! returns, and which events reach each machine's game, and when. The test
//! runs in deterministic mode, in a child process of the test binary, so
//! that the clock moves only when the test moves it and what a machine
//! sends reaches another only through flush() and take(), as between the
//! steps of a scripted session.

use super::*;
use crate::identity::warn_refused;
use crate::wire::PROTOCOL;
use crate::{EVERYONE, Event, Listener, Player, comparable, identity_differences, process};
use civ3_core::clock;
use std::net::{Ipv4Addr, TcpListener};
use std::sync::atomic::{AtomicBool, Ordering};

/// The child's mark.
const CHILD: &str = "CIV3_NET_SESSION_TEST";

/// This build's inputs key in the test, and another build's.
const MINE: &str = "a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5a5";
const OTHER: &str = "0123456789abcdef0123456789abcdef01234567";

fn mine() -> BuildIdentity {
	BuildIdentity {
		protocol: PROTOCOL,
		key: MINE.to_owned(),
	}
}

#[derive(Clone, Copy, Debug, PartialEq)]
enum Kind {
	Created,
	Destroyed,
	Received,
	Found,
	Joined,
	Ended,
	Migrated,
}

fn kind(event: &Event) -> Kind {
	match event {
		Event::PlayerCreated(_) => Kind::Created,
		Event::PlayerDestroyed(..) => Kind::Destroyed,
		Event::Received(..) => Kind::Received,
		Event::HostFound { .. } => Kind::Found,
		Event::JoinResult { .. } => Kind::Joined,
		Event::SessionEnded(_) => Kind::Ended,
		Event::HostMigrated(_) => Kind::Migrated,
	}
}

fn player_of(event: &Event) -> Player {
	match event {
		Event::PlayerCreated(p)
		| Event::PlayerDestroyed(p, _)
		| Event::Received(p, _)
		| Event::HostMigrated(p) => *p,
		Event::JoinResult { player, .. } => *player,
		Event::HostFound { .. } | Event::SessionEnded(_) => 0,
	}
}

fn result_of(event: Option<&Event>) -> Option<Status> {
	match event {
		Some(Event::JoinResult { result, .. }) => Some(*result),
		_ => None,
	}
}

/// What a machine's game hears, and what its session told it of each
/// event's player at the time.
#[derive(Default)]
struct Recorder {
	events: Vec<Event>,
	/// Whether the event's player's information was there to ask for.
	info_then: Vec<bool>,
	/// Sent back to everyone on each message, where not empty.
	reply: Vec<u8>,
	refuse: bool,
	join_reply: Vec<u8>,
	find_reply: Vec<u8>,
	join_data: Vec<Vec<u8>>,
	found_queries: usize,
	/// What the player was told of another build.
	told: Vec<String>,
}

impl Recorder {
	fn count(&self, k: Kind) -> usize {
		self.events.iter().filter(|e| kind(e) == k).count()
	}

	fn last(&self, k: Kind) -> Option<&Event> {
		self.events.iter().rev().find(|e| kind(e) == k)
	}

	fn clear(&mut self) {
		self.events.clear();
		self.info_then.clear();
	}
}

/// A machine's game, which calls back into its session as a game does.
struct Delivery<'a> {
	session: &'a Session,
	r: &'a mut Recorder,
}

impl Delivery<'_> {
	fn event(&mut self, event: Event) {
		let player = player_of(&event);
		let mut info = PlayerInfo::default();
		self.r
			.info_then
			.push(player != 0 && self.session.player_info(player, &mut info));
		let received = kind(&event) == Kind::Received;
		self.r.events.push(event);
		if received && !self.r.reply.is_empty() {
			self.session.send(EVERYONE, &self.r.reply.clone(), true);
		}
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
		if joining {
			self.r.join_data.push(data.to_vec());
			Answer {
				accept: !self.r.refuse,
				reply: self.r.join_reply.clone(),
			}
		} else {
			self.r.found_queries += 1;
			Answer {
				accept: true,
				reply: self.r.find_reply.clone(),
			}
		}
	}
	fn warn_build(&mut self, other: BuildIdentity, result: Status, other_is_host: bool) {
		let told = warn_refused(self.session.options(), &other, result, other_is_host);
		self.r.told.push(told);
	}
}

/// A machine: its session and the game it would run.
struct Machine {
	session: Box<Session>,
	r: Recorder,
}

impl Machine {
	fn call<T>(&mut self, f: impl FnOnce(&Session, &mut Delivery) -> T) -> T {
		let session: &Session = &self.session;
		f(
			session,
			&mut Delivery {
				session,
				r: &mut self.r,
			},
		)
	}

	fn host(&mut self, description: Description, local: PlayerInfo) -> Status {
		self.call(|s, d| s.host(d, description, local))
	}

	fn join(&mut self, at: Address, local: PlayerInfo, data: &[u8], wait: bool) -> Status {
		self.call(|s, d| s.join(d, at, local, data, wait))
	}

	fn leave(&mut self) -> Status {
		self.call(|s, d| s.leave(d))
	}

	fn dispatch(&mut self) {
		self.call(|s, d| s.dispatch(d));
	}

	fn find(&mut self, application: &[u8; 16], at: Option<Address>, query: &[u8]) -> Status {
		let direct = at.is_some();
		self.session
			.find(application, direct, at.unwrap_or_default(), query)
	}

	fn send(&mut self, to: Player, data: &[u8], loopback: bool) -> Status {
		self.session.send(to, data, loopback)
	}

	fn set_info(&mut self, info: PlayerInfo) -> Status {
		self.session.set_info(info)
	}

	fn players(&self) -> Vec<Player> {
		self.session.players()
	}

	fn info(&self, player: Player) -> Option<PlayerInfo> {
		let mut info = PlayerInfo::default();
		self.session.player_info(player, &mut info).then_some(info)
	}

	fn description(&self) -> Option<Description> {
		let mut description = Description::default();
		self.session
			.description(&mut description)
			.then_some(description)
	}

	/// A step's end and the next one's start, as the harness steps
	/// machines.
	fn flush(&self) -> bool {
		let ok = self.session.flush(5000);
		if !ok {
			println!("flush: what this machine sent did not reach the others within 5000 ms");
		}
		ok
	}

	fn step(&mut self) {
		self.session.take();
		self.dispatch();
	}

	fn wait_players(&self, count: u32, timeout_ms: u64) -> bool {
		let failure = self.session.wait_players(count, timeout_ms);
		if !failure.is_empty() {
			println!("wait_players: {failure}");
		}
		failure.is_empty()
	}

	fn at(&self) -> Address {
		Address {
			host: String::from("127.0.0.1"),
			port: self.session.port(),
		}
	}
}

/// A machine that goes leaves its session, as the game's process does at
/// its exit: its host's entry in the LAN directory goes with it.
impl Drop for Machine {
	fn drop(&mut self) {
		self.session.stop();
	}
}

/// The tests' ports and their LAN directory. The ports lie in a window of
/// 1000 from 10000, below the multiplayer sessions' ports (20000..32767)
/// and the systems' ephemeral ports (32768..65535). Runs of the test in
/// several build trees at once each hold a window of their own, by a
/// listener on the window's last port, which the system lets go of however
/// the run ends.
struct Net {
	window: u16,
	lan: PathBuf,
	_claim: TcpListener,
}

impl Net {
	fn new() -> Self {
		const WINDOWS: u16 = 10;
		let (window, claim) = loop {
			let free = (0..WINDOWS).find_map(|k| {
				let window = k * 1000;
				TcpListener::bind((Ipv4Addr::LOCALHOST, 10000 + window + 999))
					.ok()
					.map(|claim| (window, claim))
			});
			match free {
				Some(free) => break free,
				None => std::thread::sleep(Duration::from_millis(100)),
			}
		};
		let stamp = std::time::SystemTime::now()
			.duration_since(std::time::UNIX_EPOCH)
			.unwrap()
			.as_nanos();
		let lan =
			std::env::temp_dir().join(format!("civ3-net-test-{}-{stamp}", std::process::id()));
		Net {
			window,
			lan,
			_claim: claim,
		}
	}

	/// Maps a logical test port `p` (based at 47100) into this run's port window.
	fn port(&self, p: u16) -> u16 {
		10000 + (p - 47100) + self.window
	}

	fn machine(&self, name: &str, port: u16) -> Machine {
		self.machine_with(name, port, mine(), true, false)
	}

	fn machine_with(
		&self,
		name: &str,
		port: u16,
		build: BuildIdentity,
		gated: bool,
		allow: bool,
	) -> Machine {
		let session = new_session(Options {
			base: self.port(port),
			name: name.to_owned(),
			lan_dir: Some(self.lan.clone()),
			timeout_ms: 500,
			gated,
			allow,
			build,
		});
		session.start();
		Machine {
			session,
			r: Recorder::default(),
		}
	}
}

impl Drop for Net {
	fn drop(&mut self) {
		let _ = std::fs::remove_dir_all(&self.lan);
	}
}

fn game(name: &str, max: u32, migrate_host: bool) -> Description {
	let mut application = [0; 16];
	application[0] = 0x3c;
	Description {
		migrate_host,
		max_players: max,
		name: name.as_bytes().to_vec(),
		application,
		..Description::default()
	}
}

fn named(name: &str) -> PlayerInfo {
	PlayerInfo {
		name: name.as_bytes().to_vec(),
		..PlayerInfo::default()
	}
}

/// The host accepts `j`: j's join reaches it, its answer reaches j.
fn admit(host: &mut Machine, j: &mut Machine, name: &str, others: &mut [&mut Machine]) {
	assert_eq!(
		j.join(host.at(), named(name), b"Firaxis", false),
		Status::Pending
	);
	assert!(j.flush());
	host.step();
	assert!(host.flush());
	j.step();
	for other in others {
		other.step();
	}
}

/// The process's session refuses what needs it started, and starts once.
fn not_started() {
	struct Nobody;
	impl Listener for Nobody {
		fn event(&mut self, _: Event) {}
		fn join_query(&mut self, _: &[u8]) -> Answer {
			Answer::default()
		}
		fn find_query(&mut self, _: &[u8]) -> Answer {
			Answer::default()
		}
	}
	assert_eq!(
		process::host(&mut Nobody, Description::default(), PlayerInfo::default()),
		Status::NotStarted
	);
	assert_eq!(process::send(EVERYONE, b"x", true), Status::NotStarted);
	assert_eq!(process::player_info(1), None);
	assert_eq!(process::description(), None);
	assert_eq!(process::start(), Status::Ok);
	assert_eq!(process::start(), Status::AlreadyStarted);
	process::stop();
}

fn hosting_alone(net: &Net) {
	let mut host = net.machine("alone", 47100);
	assert_eq!(host.send(EVERYONE, b"x", true), Status::NoSession);

	let mut me = named("Player");
	assert_eq!(host.set_info(me.clone()), Status::Ok);
	let mut d = game("Player's_Game", 8, true);
	d.players = 99; // ignored
	assert_eq!(host.host(d.clone(), me.clone()), Status::Ok);
	assert!((net.port(47100)..net.port(47116)).contains(&host.session.port()));
	// The local player's creation reached the game before host() returned,
	// with its information already there to ask for.
	assert_eq!(host.r.events, [Event::PlayerCreated(1)]);
	assert_eq!(host.r.info_then, [true]);
	let local = 1;
	assert_eq!(host.players(), [local]);
	let info = host.info(local).unwrap();
	assert!(info.name == b"Player" && info.local && info.host);
	assert_eq!(host.info(local + 1), None);
	assert_eq!(host.host(d, me.clone()), Status::InSession);

	let got = host.description().unwrap();
	assert!(got.name == b"Player's_Game" && got.max_players == 8 && got.players == 1);
	assert_ne!(got.instance, [0; 16]);

	me.name = b"Renamed".to_vec();
	assert_eq!(host.set_info(me.clone()), Status::Ok);
	let info = host.info(local).unwrap();
	assert!(info.name == b"Renamed" && info.host);

	assert_eq!(host.find(&[0; 16], None, b""), Status::Pending);
	host.session.stop_finding();
	let nowhere = Address {
		host: String::from("127.0.0.1"),
		port: 1,
	};
	assert_eq!(
		host.join(nowhere, me.clone(), b"", false),
		Status::InSession
	);

	// Messages wait for dispatch(), in order. One to everyone reaches the
	// local player unless it asks for no loopback; one to the local player
	// reaches it; one to a player not in the session is refused.
	host.r.clear();
	assert_eq!(host.send(EVERYONE, b"all", true), Status::Ok);
	assert_eq!(host.send(EVERYONE, b"quiet", false), Status::Ok);
	assert_eq!(host.send(local, b"self", true), Status::Ok);
	assert_eq!(host.send(local + 7, b"nobody", true), Status::NoPlayer);
	assert!(host.r.events.is_empty());
	host.dispatch();
	assert_eq!(
		host.r.events,
		[
			Event::Received(local, b"all".to_vec()),
			Event::Received(local, b"self".to_vec())
		]
	);

	// What the game sends during dispatch() waits for the next one, so a
	// reply to every message ends.
	host.r.clear();
	host.r.reply = b"again".to_vec();
	assert_eq!(host.send(EVERYONE, b"ping", true), Status::Ok);
	host.dispatch();
	assert_eq!(host.r.events.len(), 1);
	host.dispatch();
	assert_eq!(host.r.events.len(), 2);
	assert_eq!(
		host.r.events.last(),
		Some(&Event::Received(local, b"again".to_vec()))
	);
	host.r.reply.clear();
	host.dispatch();
	host.r.clear();

	// Leaving destroys the local player before leave() returns, with its
	// information still there during the event, and drops what was queued.
	assert_eq!(host.send(EVERYONE, b"late", true), Status::Ok);
	assert_eq!(host.leave(), Status::Ok);
	assert_eq!(host.r.events, [Event::PlayerDestroyed(local, Reason::Left)]);
	assert_eq!(host.r.info_then, [true]);
	host.dispatch();
	assert_eq!(host.r.events.len(), 1);
	assert!(host.players().is_empty() && host.description().is_none());
	assert_eq!(host.leave(), Status::NoSession);

	// Ids count from 1 again for each start, and stopping leaves without
	// events.
	host.session.stop();
	host.session.start();
	host.r.clear();
	assert_eq!(host.host(Description::default(), me), Status::Ok);
	assert_eq!(host.r.events, [Event::PlayerCreated(1)]);
	host.session.stop();
	assert_eq!(host.r.events.len(), 1);
	assert!(host.players().is_empty());
}

fn join_fails(net: &Net) {
	let mut joiner = net.machine("nobody's", 47140);
	let me = named("Joiner");
	let nowhere = Address {
		host: String::from("127.0.0.1"),
		port: net.port(47139),
	};
	// Nothing listens there: the link is lost at its timeout, and the
	// failure is due no sooner than DirectPlay would give up.
	assert_eq!(
		joiner.join(nowhere.clone(), me.clone(), b"Firaxis", false),
		Status::Pending
	);
	assert!(joiner.flush());
	joiner.step();
	assert!(joiner.r.events.is_empty());
	let due = joiner.session.next_due_us();
	assert!(due != u64::MAX && due > clock::now_us());
	clock::advance_us(due - clock::now_us());
	joiner.dispatch();
	assert_eq!(
		joiner.r.events,
		[Event::JoinResult {
			result: Status::NoResponse,
			player: 0,
			reply: vec![]
		}]
	);
	assert_eq!(joiner.session.next_due_us(), u64::MAX);
	joiner.r.clear();

	// Stopping the join: its result is due at once, cancelled.
	assert_eq!(joiner.join(nowhere, me, b"", false), Status::Pending);
	joiner.session.stop_joining();
	joiner.dispatch();
	assert_eq!(joiner.r.events.len(), 1);
	assert_eq!(result_of(joiner.r.events.first()), Some(Status::Cancelled));
	assert!(joiner.flush());
}

/// A host can have accepted a join while the game is still showing Cancel.
/// Retrying before dispatch must never install the first host's welcome.
fn cancel_accepted_join(net: &Net) {
	let mut first = net.machine("first", 47140);
	let mut other = net.machine("other", 47160);
	let mut guest = net.machine("guest", 47180);
	assert_eq!(
		first.host(game("First", 8, true), named("Alice")),
		Status::Ok
	);
	assert_eq!(
		other.host(game("Second", 8, true), named("Carol")),
		Status::Ok
	);
	assert_eq!(
		guest.join(first.at(), named("Bob"), b"", false),
		Status::Pending
	);
	assert!(guest.flush());
	first.step();
	// The host has accepted the guest. Even an immediate count must observe
	// that decision before a later disconnect can return it to one player.
	assert!(first.wait_players(2, 0));
	assert!(first.flush());
	guest.session.take();
	guest.session.stop_joining();
	assert_eq!(
		guest.join(other.at(), named("Bob"), b"", false),
		Status::Pending
	);
	assert!(guest.flush());
	other.step();
	assert!(other.flush());
	guest.step();
	assert_eq!(guest.description().unwrap().name, b"Second");
	assert_eq!(guest.r.count(Kind::Joined), 2);
	assert_eq!(result_of(guest.r.events.first()), Some(Status::Cancelled));
	assert!(first.wait_players(1, 2000));
}

/// A join that waits pumps the host on its own game thread. The joiner's
/// game must have seen the whole roster and the result when join returns.
fn blocking_join(net: &Net) {
	let mut host = net.machine("host", 47140);
	let mut guest = net.machine("guest", 47160);
	assert_eq!(host.host(game("Sync", 8, true), named("Alice")), Status::Ok);
	let at = host.at();
	let stop = AtomicBool::new(false);
	let joined = std::thread::scope(|scope| {
		scope.spawn(|| {
			while !stop.load(Ordering::Relaxed) {
				host.step();
				std::thread::sleep(Duration::from_millis(1));
			}
		});
		let joined = guest.join(at, named("Bob"), b"", true);
		stop.store(true, Ordering::Relaxed);
		joined
	});
	assert_eq!(joined, Status::Ok);
	assert_eq!(guest.r.events.len(), 3);
	assert_eq!(guest.r.count(Kind::Created), 2);
	assert_eq!(
		guest.r.events.last().map(kind),
		Some(Kind::Joined),
		"the join's result comes last"
	);
}

fn session(net: &Net) {
	let mut host = net.machine("host", 47160);
	let mut guest_b = net.machine("b", 47180);
	let mut guest_c = net.machine("c", 47200);
	host.r.join_reply = b"come in".to_vec();
	assert_eq!(host.host(game("Game", 8, true), named("Alice")), Status::Ok);
	host.r.clear();

	// B joins: the host's game is asked, then B hears of every player,
	// itself last, before its JoinResult, and the host of B.
	admit(&mut host, &mut guest_b, "Bob", &mut []);
	assert_eq!(host.r.join_data, [b"Firaxis".to_vec()]);
	assert_eq!(host.r.events, [Event::PlayerCreated(2)]);
	assert!(host.r.info_then[0]);
	assert_eq!(
		guest_b.r.events,
		[
			Event::PlayerCreated(1),
			Event::PlayerCreated(2),
			Event::JoinResult {
				result: Status::Ok,
				player: 2,
				reply: b"come in".to_vec()
			}
		]
	);
	assert_eq!(guest_b.players(), [1, 2]);
	let alice = guest_b.info(1).unwrap();
	assert!(alice.host && !alice.local && alice.name == b"Alice");
	let bob = guest_b.info(2).unwrap();
	assert!(bob.local && !bob.host && bob.name == b"Bob");
	let bob = host.info(2).unwrap();
	assert!(bob.name == b"Bob" && !bob.local);
	let d = guest_b.description().unwrap();
	assert!(d.name == b"Game" && d.players == 2);

	// C joins: B hears of it from the host.
	admit(&mut host, &mut guest_c, "Carol", &mut [&mut guest_b]);
	assert_eq!(guest_c.r.count(Kind::Created), 3);
	assert_eq!(result_of(guest_c.r.last(Kind::Joined)), Some(Status::Ok));
	assert_eq!(
		guest_b.r.last(Kind::Created),
		Some(&Event::PlayerCreated(3))
	);
	assert_eq!(host.players(), [1, 2, 3]);
	host.r.clear();
	guest_b.r.clear();
	guest_c.r.clear();

	// Messages, in order, a large one among them, and to one player: B's to
	// C passes the host's transport while the host's game does not run.
	let big: Vec<u8> = (0..3usize << 20).map(|i| (i * 7) as u8).collect();
	assert_eq!(guest_b.send(EVERYONE, b"one", true), Status::Ok);
	assert_eq!(guest_b.send(EVERYONE, &big, false), Status::Ok);
	assert_eq!(guest_b.send(3, b"to c", true), Status::Ok);
	assert_eq!(guest_b.send(9, b"nobody", true), Status::NoPlayer);
	assert!(guest_b.flush());
	guest_c.step();
	assert!(
		guest_c.r.events
			== [
				Event::Received(2, b"one".to_vec()),
				Event::Received(2, big.clone()),
				Event::Received(2, b"to c".to_vec()),
			],
		"C's messages from B"
	);
	guest_b.step();
	assert_eq!(guest_b.r.events, [Event::Received(2, b"one".to_vec())]);
	host.step();
	assert_eq!(host.r.events.len(), 2);
	assert!(
		host.r.events[1] == Event::Received(2, big),
		"the host's large message"
	);
	host.r.clear();
	guest_b.r.clear();
	guest_c.r.clear();

	// What arrived after a step began waits for the next.
	assert_eq!(host.send(2, b"later", true), Status::Ok);
	assert!(host.flush());
	guest_b.dispatch();
	assert!(guest_b.r.events.is_empty());
	guest_b.step();
	assert_eq!(guest_b.r.events.len(), 1);
	assert_eq!(player_of(&guest_b.r.events[0]), 1);
	guest_b.r.clear();

	// A renamed player is renamed on the others.
	assert_eq!(guest_c.set_info(named("Caroline")), Status::Ok);
	assert!(guest_c.flush());
	host.step();
	guest_b.step();
	assert_eq!(host.info(3).unwrap().name, b"Caroline");
	assert_eq!(guest_b.info(3).unwrap().name, b"Caroline");

	// C leaves: its players go before leave() returns; the others hear of
	// it.
	guest_c.r.clear();
	assert_eq!(guest_c.leave(), Status::Ok);
	assert_eq!(guest_c.r.count(Kind::Destroyed), 3);
	assert!(guest_c.players().is_empty());
	assert!(guest_c.flush());
	host.step();
	assert_eq!(
		host.r.last(Kind::Destroyed),
		Some(&Event::PlayerDestroyed(3, Reason::Left))
	);
	assert_eq!(host.r.info_then.last(), Some(&true));
	assert!(host.flush());
	guest_b.step();
	assert_eq!(guest_b.r.last(Kind::Destroyed).map(player_of), Some(3));
	assert_eq!(guest_b.players(), [1, 2]);

	// A machine that joins later takes the next id.
	let mut guest_d = net.machine("d", 47220);
	admit(&mut host, &mut guest_d, "Dave", &mut [&mut guest_b]);
	assert_eq!(guest_d.players(), [1, 2, 4]);

	// D's network goes: the host notices at the link's timeout, and so do
	// the others, through it.
	guest_d.session.sever();
	assert!(host.wait_players(2, 5000));
	host.step();
	assert_eq!(
		host.r.last(Kind::Destroyed),
		Some(&Event::PlayerDestroyed(4, Reason::ConnectionLost)),
		"the host's report of player 4's lost connection"
	);
	assert!(host.flush());
	guest_b.step();
	assert_eq!(guest_b.r.last(Kind::Destroyed).map(player_of), Some(4));
	assert_eq!(guest_b.players(), [1, 2]);
}

fn refusals(net: &Net) {
	let mut host = net.machine("host", 47240);
	let mut guest_b = net.machine("b", 47260);
	assert_eq!(
		host.host(game("Small", 2, true), named("Alice")),
		Status::Ok
	);
	// The game's handler refuses, with its reply.
	host.r.refuse = true;
	host.r.join_reply = b"go away".to_vec();
	admit(&mut host, &mut guest_b, "Bob", &mut []);
	assert_eq!(
		guest_b.r.events,
		[Event::JoinResult {
			result: Status::NotAllowed,
			player: 0,
			reply: b"go away".to_vec()
		}]
	);
	assert_eq!(host.players().len(), 1);
	// A full session: the handler isn't asked.
	host.r.refuse = false;
	guest_b.r.clear();
	admit(&mut host, &mut guest_b, "Bob", &mut []);
	assert_eq!(result_of(guest_b.r.last(Kind::Joined)), Some(Status::Ok));
	let mut guest_c = net.machine("c", 47280);
	let asked = host.r.join_data.len();
	admit(&mut host, &mut guest_c, "Carol", &mut [&mut guest_b]);
	assert_eq!(
		result_of(guest_c.r.last(Kind::Joined)),
		Some(Status::SessionFull)
	);
	assert_eq!(host.r.join_data.len(), asked);

	// Another build: refused by the host's transport, and both are told
	// why.
	let other = BuildIdentity {
		protocol: PROTOCOL,
		key: OTHER.to_owned(),
	};
	let mut other_build = net.machine_with("other build", 47300, other.clone(), true, false);
	let mut second_host = net.machine("host 2", 47320);
	assert_eq!(
		second_host.host(game("Game", 8, true), named("Fran")),
		Status::Ok
	);
	admit(&mut second_host, &mut other_build, "Eve", &mut []);
	assert_eq!(
		result_of(other_build.r.last(Kind::Joined)),
		Some(Status::OtherBuild)
	);
	assert!(second_host.players().len() == 1 && second_host.r.join_data.is_empty());
	assert_eq!(other_build.r.told.len(), 1);
	let told = &other_build.r.told[0];
	assert!(
		told.contains("host runs another build")
			&& told.contains(MINE)
			&& told.contains("other source code"),
		"{told}"
	);
	assert_eq!(second_host.r.told.len(), 1);
	let told = &second_host.r.told[0];
	assert!(
		told.contains("another build") && told.contains(OTHER),
		"{told}"
	);
	// Told once: the game's join tries again and again.
	other_build.r.clear();
	admit(&mut second_host, &mut other_build, "Eve", &mut []);
	assert_eq!(
		result_of(other_build.r.last(Kind::Joined)),
		Some(Status::OtherBuild)
	);
	assert_eq!(other_build.r.told.len(), 1);
	assert_eq!(second_host.r.told.len(), 1);
	assert!(identity_differences(&other, &other, true).is_empty());
}

/// Builds whose inputs key could not be taken (no bash or git where they
/// were made) can't be told apart: a host refuses one unless both players
/// allow it, and both are told why.
fn uncompared(net: &Net) {
	let unknown = BuildIdentity {
		protocol: PROTOCOL,
		key: String::from("unknown"),
	};
	assert!(!comparable(&unknown.key) && comparable(&mine().key));
	{
		let mut host = net.machine_with("uncompared host", 47740, unknown.clone(), true, false);
		let mut joiner = net.machine_with("uncompared joiner", 47760, unknown.clone(), true, false);
		assert_eq!(host.host(game("Game", 8, true), named("Hana")), Status::Ok);
		admit(&mut host, &mut joiner, "Jo", &mut []);
		assert_eq!(
			result_of(joiner.r.last(Kind::Joined)),
			Some(Status::UncomparedBuild)
		);
		assert!(host.players().len() == 1 && host.r.join_data.is_empty());
		assert_eq!(joiner.r.told.len(), 1);
		let told = &joiner.r.told[0];
		assert!(
			told.contains("can't be compared") && told.contains("AllowUncomparedBuilds=1"),
			"{told}"
		);
		assert_eq!(host.r.told.len(), 1);
		let told = &host.r.told[0];
		assert!(
			told.contains("turned away") && told.contains("AllowUncomparedBuilds=1"),
			"{told}"
		);
	}
	{
		// The host allows it, the joiner doesn't: refused all the same.
		let mut host = net.machine_with("allowing host", 47780, unknown.clone(), true, true);
		let mut joiner = net.machine_with("unwilling joiner", 47800, unknown.clone(), true, false);
		assert_eq!(host.host(game("Game", 8, true), named("Hana")), Status::Ok);
		admit(&mut host, &mut joiner, "Jo", &mut []);
		assert_eq!(
			result_of(joiner.r.last(Kind::Joined)),
			Some(Status::UncomparedBuild)
		);
		assert_eq!(host.players().len(), 1);
	}
	{
		// Both allow it.
		let mut host = net.machine_with("allowing host", 47820, unknown.clone(), true, true);
		let mut joiner = net.machine_with("allowing joiner", 47840, unknown.clone(), true, true);
		assert_eq!(host.host(game("Game", 8, true), named("Hana")), Status::Ok);
		admit(&mut host, &mut joiner, "Jo", &mut []);
		assert_eq!(result_of(joiner.r.last(Kind::Joined)), Some(Status::Ok));
		assert!(host.players().len() == 2 && host.r.join_data.len() == 1);
	}
	{
		// A build with the key and one without are other builds, allowed or
		// not.
		let mut host = net.machine_with("keyed host", 47860, mine(), true, true);
		let mut joiner = net.machine_with("unkeyed joiner", 47880, unknown, true, true);
		assert_eq!(host.host(game("Game", 8, true), named("Hana")), Status::Ok);
		admit(&mut host, &mut joiner, "Jo", &mut []);
		assert_eq!(
			result_of(joiner.r.last(Kind::Joined)),
			Some(Status::OtherBuild)
		);
		assert_eq!(joiner.r.told.len(), 1);
		let told = &joiner.r.told[0];
		assert!(
			told.contains("knows the source code it was made from, and this one doesn't"),
			"{told}"
		);
	}
}

/// What this machine would send that others would refuse, it refuses.
fn outbound_limits(net: &Net) {
	let mut host = net.machine("ceilings", 47600);
	let long_name = PlayerInfo {
		name: vec![b'x'; 1025],
		..PlayerInfo::default()
	};
	assert_eq!(host.set_info(long_name.clone()), Status::NotAllowed);
	assert_eq!(
		host.host(game("Game", 8, true), long_name),
		Status::NotAllowed
	);
	assert_eq!(host.host(game("Game", 8, true), named("Alice")), Status::Ok);
	let huge = vec![0; (64 << 20) + 1];
	assert_eq!(host.send(EVERYONE, &huge, true), Status::NotAllowed);
}

/// A protocol mismatch is reported to both players before the host's game
/// handles a join, from the identity alone: another protocol's records
/// after it may differ.
fn other_protocol(net: &Net) {
	let old = BuildIdentity {
		protocol: PROTOCOL - 1,
		key: MINE.to_owned(),
	};
	let mut host = net.machine("host", 47960);
	let mut guest = net.machine_with("guest", 47980, old.clone(), true, false);
	assert_eq!(host.host(game("Game", 8, true), named("Alice")), Status::Ok);
	admit(&mut host, &mut guest, "Jo", &mut []);
	assert_eq!(
		result_of(guest.r.last(Kind::Joined)),
		Some(Status::OtherBuild)
	);
	assert!(host.r.join_data.is_empty() && host.players().len() == 1);
	assert!(guest.players().is_empty());
	let version = format!("version {}", old.protocol);
	for told in [&host.r.told, &guest.r.told] {
		assert!(told.len() == 1 && told[0].contains(&version), "{told:?}");
	}
}

fn migration(net: &Net) {
	let mut host = net.machine("host", 47340);
	let mut guest_b = net.machine("b", 47360);
	let mut guest_c = net.machine("c", 47380);
	assert_eq!(host.host(game("Game", 8, true), named("Alice")), Status::Ok);
	admit(&mut host, &mut guest_b, "Bob", &mut []);
	admit(&mut host, &mut guest_c, "Carol", &mut [&mut guest_b]);
	guest_b.r.clear();
	guest_c.r.clear();
	// The host leaves: B joined first, so B hosts, and C goes to it.
	assert_eq!(host.leave(), Status::Ok);
	guest_b.step();
	assert_eq!(
		guest_b.r.events,
		[
			Event::PlayerDestroyed(1, Reason::Left),
			Event::HostMigrated(2)
		]
	);
	assert!(guest_b.info(2).unwrap().host);
	assert_eq!(guest_b.players(), [2, 3]);
	guest_c.step();
	assert_eq!(
		guest_c.r.last(Kind::Migrated),
		Some(&Event::HostMigrated(2))
	);
	assert!(guest_c.info(2).unwrap().host && !guest_c.info(3).unwrap().host);
	guest_b.r.clear();
	guest_c.r.clear();
	// The session goes on around its new host.
	assert_eq!(guest_c.send(EVERYONE, b"still here", false), Status::Ok);
	assert!(guest_c.flush());
	guest_b.step();
	assert_eq!(
		guest_b.r.events,
		[Event::Received(3, b"still here".to_vec())]
	);
	assert_eq!(guest_b.send(3, b"hello", false), Status::Ok);
	assert!(guest_b.flush());
	guest_c.step();
	assert_eq!(guest_c.r.events.len(), 1);
	assert_eq!(player_of(&guest_c.r.events[0]), 2);
	// A new machine joins the new host.
	let mut guest_d = net.machine("d", 47400);
	admit(&mut guest_b, &mut guest_d, "Dave", &mut [&mut guest_c]);
	assert_eq!(guest_d.players(), [2, 3, 4]);
	assert_eq!(guest_c.players().len(), 3);

	// Without migrate_host the host's departure ends the session.
	let mut second_host = net.machine("host 2", 47420);
	let mut f = net.machine("f", 47440);
	assert_eq!(
		second_host.host(game("Game", 8, false), named("Eve")),
		Status::Ok
	);
	admit(&mut second_host, &mut f, "Fran", &mut []);
	f.r.clear();
	assert_eq!(second_host.leave(), Status::Ok);
	f.step();
	assert_eq!(f.r.count(Kind::Destroyed), 2);
	assert_eq!(
		f.r.events.last(),
		Some(&Event::SessionEnded(Reason::SessionEnded))
	);
	assert!(f.players().is_empty() && f.description().is_none());
}

fn finding(net: &Net) {
	let mut a = net.machine("host", 47460);
	let mut finder = net.machine("finder", 47480);
	let g = game("Lan game", 8, true);
	assert_eq!(a.host(g.clone(), named("Alice")), Status::Ok);
	a.r.find_reply = b"setup".to_vec();
	// On the local network: deterministic mode asks the hosts in the LAN
	// directory; the host's game answers in its step, the finder hears it
	// in its next, with the round trip in the game's time.
	assert_eq!(finder.find(&g.application, None, b"q"), Status::Pending);
	assert!(finder.flush());
	clock::advance_us(20000);
	a.step();
	assert_eq!(a.r.found_queries, 1);
	assert!(a.flush());
	finder.step();
	match finder.r.last(Kind::Found) {
		Some(Event::HostFound {
			description,
			host,
			round_trip_ms,
			reply,
		}) => {
			assert_eq!(description.name, b"Lan game");
			assert_eq!(description.players, 1);
			assert_eq!(host.port, a.session.port());
			assert_eq!(reply, b"setup");
			assert_eq!(*round_trip_ms, 20);
		}
		found => panic!("no host found: {found:?}"),
	}
	// Asked again at DirectPlay's interval while the search goes on.
	let next = finder.session.next_due_us();
	assert_ne!(next, u64::MAX);
	clock::advance_us(next - clock::now_us());
	finder.r.clear();
	finder.dispatch();
	assert!(finder.flush());
	a.step();
	assert_eq!(a.r.found_queries, 2);
	assert!(a.flush());
	finder.step();
	assert_eq!(finder.r.count(Kind::Found), 1);
	finder.session.stop_finding();
	assert_eq!(finder.session.next_due_us(), u64::MAX);
	// Another application's search is not answered.
	let mut other = [0; 16];
	other[0] = 0x99;
	finder.r.clear();
	assert_eq!(finder.find(&other, None, b""), Status::Pending);
	assert!(finder.flush());
	a.step();
	assert!(a.flush());
	finder.step();
	assert_eq!(finder.r.count(Kind::Found), 0);
	finder.session.stop_finding();
	// At an address, Direct IP's search.
	finder.r.clear();
	assert_eq!(
		finder.find(&g.application, Some(a.at()), b""),
		Status::Pending
	);
	assert!(finder.flush());
	a.step();
	assert!(a.flush());
	finder.step();
	assert_eq!(finder.r.count(Kind::Found), 1);
	finder.session.stop_finding();
	// The found host is joined at its address.
	admit(&mut a, &mut finder, "Dave", &mut []);
	assert_eq!(result_of(finder.r.last(Kind::Joined)), Some(Status::Ok));
}

/// Without deterministic mode's gate: what arrives is dispatched at once,
/// and a search on the local network reaches a host on this machine.
fn ungated(net: &Net) {
	let mut host = net.machine_with("host", 47500, mine(), false, false);
	let mut guest_b = net.machine_with("b", 47520, mine(), false, false);
	assert_eq!(host.host(game("Live", 8, true), named("Alice")), Status::Ok);
	let until = |done: &mut dyn FnMut() -> bool| {
		for _ in 0..300 {
			if done() {
				return true;
			}
			std::thread::sleep(Duration::from_millis(10));
		}
		done()
	};
	// The search asks at the ports from the base: give the finder the
	// host's base.
	let mut finder = net.machine_with("finder", 47500, mine(), false, false);
	assert_eq!(finder.find(&[0; 16], None, b""), Status::Pending);
	assert!(until(&mut || {
		host.dispatch();
		finder.dispatch();
		finder.r.count(Kind::Found) > 0
	}));
	finder.session.stop_finding();
	assert_eq!(
		guest_b.join(host.at(), named("Bob"), b"", false),
		Status::Pending
	);
	assert!(until(&mut || {
		host.dispatch();
		guest_b.dispatch();
		guest_b.r.last(Kind::Joined).is_some()
	}));
	assert_eq!(result_of(guest_b.r.last(Kind::Joined)), Some(Status::Ok));
	assert_eq!(guest_b.send(EVERYONE, b"live", false), Status::Ok);
	assert!(until(&mut || {
		host.dispatch();
		host.r.last(Kind::Received).is_some()
	}));
}

#[test]
fn machines_in_one_process() {
	if !clock::deterministic() {
		assert!(
			std::env::var_os(CHILD).is_none(),
			"the child runs in deterministic mode"
		);
		let status = std::process::Command::new(std::env::current_exe().unwrap())
			.args([
				"--exact",
				"session::tests::machines_in_one_process",
				"--nocapture",
				"--test-threads=1",
			])
			.env(CHILD, "1")
			.env("CIV3R_DETERMINISTIC", "1")
			.status()
			.unwrap();
		assert!(status.success(), "the machines' checks failed: {status}");
		return;
	}
	let net = Net::new();
	not_started();
	hosting_alone(&net);
	join_fails(&net);
	cancel_accepted_join(&net);
	blocking_join(&net);
	session(&net);
	refusals(&net);
	uncompared(&net);
	outbound_limits(&net);
	other_protocol(&net);
	migration(&net);
	finding(&net);
	ungated(&net);
}
