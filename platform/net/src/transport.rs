//! The worker is the sole owner of the ENet host and all its peer handles.
#[cfg(test)]
mod tests;

use crate::discovery::{Discovery, GameSocket, PORTS};
use crate::wire::{Incoming, MAX_MEMBERS, MAX_PACKET, Packet};
use crate::{Address, Arrival, Description, Member, Options, PlayerInfo, Reason, Status};
use crate::{MAX_QUEUED_BYTES, MAX_QUEUED_MESSAGES};
use mio::{Events, Poll, Registry, Token, Waker};
use rusty_enet::{EventNoRef, Host, HostSettings, PeerID};
use sha2::{Digest, Sha256};
use std::collections::{BTreeMap, BTreeSet, VecDeque};
use std::io;
use std::net::SocketAddr;
use std::sync::{Arc, Condvar, Mutex, mpsc};
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant};

#[derive(Default, Copy, Clone, PartialEq, Eq)]
pub enum Role {
	#[default]
	Idle,
	Hosting,
	Joining,
	Member,
}

#[derive(Default)]
struct Observed {
	inbox: VecDeque<Arrival>,
	inbox_bytes: usize,
	members: u32,
	closing: bool,
	port: u16,
}
#[derive(Default)]
struct Shared {
	state: Mutex<Observed>,
	changed: Condvar,
}
impl Shared {
	fn hand(&self, a: Arrival) {
		let mut state = self.state.lock().unwrap();
		if !a.reserve(state.inbox.len(), &mut state.inbox_bytes) {
			return;
		}
		state.inbox.push_back(a);
		self.changed.notify_all();
	}
}

type Job = Box<dyn FnOnce(&mut Worker) + Send>;
pub struct Transport {
	sender: mpsc::SyncSender<Option<Job>>,
	wake: Waker,
	thread: Option<JoinHandle<()>>,
	shared: Arc<Shared>,
}
impl Transport {
	pub fn new(opt: Options) -> io::Result<Self> {
		let poll = Poll::new()?;
		let wake = Waker::new(poll.registry(), Token(0))?;
		let registry = poll.registry().try_clone()?;
		let (sender, rx) = mpsc::sync_channel(64);
		let shared = Arc::new(Shared::default());
		let observer = shared.clone();
		let thread = thread::Builder::new()
			.name("civ3-network".into())
			.spawn(move || {
				Worker::new(opt, registry, observer).run(poll, rx);
			})?;
		Ok(Self {
			sender,
			wake,
			thread: Some(thread),
			shared,
		})
	}
	pub fn post(&self, f: impl FnOnce(&mut Worker) + Send + 'static) {
		if self.sender.send(Some(Box::new(f))).is_ok() {
			let _ = self.wake.wake();
		}
	}
	pub fn call<T: Send + 'static>(
		&self,
		f: impl FnOnce(&mut Worker) -> T + Send + 'static,
	) -> Option<T> {
		let (tx, rx) = mpsc::channel();
		self.post(move |w| {
			let _ = tx.send(f(w));
		});
		rx.recv().ok()
	}
	pub fn port(&self) -> u16 {
		self.shared.state.lock().unwrap().port
	}
	pub fn take(&self) -> VecDeque<Arrival> {
		self.call(|_| ());
		let mut state = self.shared.state.lock().unwrap();
		state.inbox_bytes = 0;
		std::mem::take(&mut state.inbox)
	}
	pub fn clear(&self) {
		let mut state = self.shared.state.lock().unwrap();
		state.inbox.clear();
		state.inbox_bytes = 0;
	}
	pub fn has_arrivals(&self) -> bool {
		!self.shared.state.lock().unwrap().inbox.is_empty()
	}
	pub fn await_join(&self) {
		let _wait = self
			.shared
			.changed
			.wait_timeout_while(
				self.shared.state.lock().unwrap(),
				Duration::from_secs(5),
				|s| {
					!s.inbox.iter().any(|a| {
						matches!(
							a,
							Arrival::Welcome { .. } | Arrival::Failed | Arrival::Refused(..)
						)
					})
				},
			)
			.unwrap();
	}
	pub fn wait_players(&self, players: u32, timeout: Duration) -> u32 {
		// Include any accepts or leaves queued by the game before this call.
		// The previous roster can have the requested size as well.
		self.call(|w| w.publish());
		self.shared
			.changed
			.wait_timeout_while(self.shared.state.lock().unwrap(), timeout, |s| {
				s.members != players
			})
			.unwrap()
			.0
			.members
	}
	pub fn leave(&self) {
		self.call(|w| w.leave());
		let _wait = self
			.shared
			.changed
			.wait_timeout_while(
				self.shared.state.lock().unwrap(),
				Duration::from_secs(3),
				|s| s.closing,
			)
			.unwrap();
	}
	pub fn flush(&self, timeout: Duration) -> bool {
		let (tx, rx) = mpsc::channel();
		let Some(token) = self.call(move |w| w.barrier(None, Completion::Local(tx))) else {
			return false;
		};
		if rx.recv_timeout(timeout).is_ok() {
			true
		} else {
			self.post(move |w| {
				w.waits.remove(&token);
			});
			false
		}
	}
}
impl Drop for Transport {
	fn drop(&mut self) {
		let _ = self.sender.send(None);
		let _ = self.wake.wake();
		if let Some(thread) = self.thread.take() {
			let _ = thread.join();
		}
	}
}

type LinkId = u64;
const ADMISSION_TIMEOUT: Duration = Duration::from_secs(15);
#[derive(Clone, Copy, PartialEq, Eq)]
enum Side {
	Visitor,
	Asked,
	Joining,
	Downstream(u32),
	Upstream(u32),
	RejoinAsked,
}
#[derive(Clone, Copy, PartialEq, Eq)]
enum Phase {
	Connecting,
	Open,
	Closing,
}
#[derive(Default)]
struct PendingPackets {
	packets: Vec<Vec<u8>>,
	bytes: usize,
}
impl PendingPackets {
	fn push(&mut self, packet: Vec<u8>) {
		if self.packets.len() < MAX_QUEUED_MESSAGES && self.bytes + packet.len() <= MAX_QUEUED_BYTES
		{
			self.bytes += packet.len();
			self.packets.push(packet);
		}
	}
}
struct Link {
	peer: PeerID,
	admit_by: Instant,
	side: Side,
	phase: Phase,
	bye: bool,
	queued: PendingPackets,
}
enum Completion {
	Local(mpsc::Sender<()>),
	Relay(LinkId, u32),
}
struct Barrier {
	links: BTreeSet<LinkId>,
	completion: Completion,
}
struct Reconnect {
	deadline: Instant,
	held: PendingPackets,
}

pub struct Worker {
	opt: Options,
	registry: Registry,
	shared: Arc<Shared>,
	host: Option<Host<GameSocket>>,
	links: BTreeMap<LinkId, Link>,
	next_link: LinkId,
	role: Role,
	local: u32,
	host_id: u32,
	upstream: Option<LinkId>,
	rejoin_token: [u8; 16],
	migrate: bool,
	roster: Vec<Member>,
	awaiting: BTreeMap<u32, Reconnect>,
	early: Vec<(LinkId, u32)>,
	discovery: Discovery,
	waits: BTreeMap<u32, Barrier>,
	next_token: u32,
}
impl Worker {
	fn new(opt: Options, registry: Registry, shared: Arc<Shared>) -> Self {
		Self {
			opt,
			registry,
			shared,
			host: None,
			links: BTreeMap::new(),
			next_link: 1,
			role: Role::Idle,
			local: 0,
			host_id: 0,
			upstream: None,
			rejoin_token: [0; 16],
			migrate: false,
			roster: Vec::new(),
			awaiting: BTreeMap::new(),
			early: Vec::new(),
			discovery: Discovery::default(),
			waits: BTreeMap::new(),
			next_token: 1,
		}
	}
	fn publish(&self) {
		let mut state = self.shared.state.lock().unwrap();
		let members = self.roster.len() as u32;
		let closing = self.links.values().any(|l| l.phase == Phase::Closing);
		state.port = self.host.as_ref().map_or(0, |h| h.socket().port());
		if (state.members, state.closing) != (members, closing) {
			state.members = members;
			state.closing = closing;
			self.shared.changed.notify_all();
		}
	}
	fn run(&mut self, mut poll: Poll, rx: mpsc::Receiver<Option<Job>>) {
		let mut events = Events::with_capacity(2);
		loop {
			for job in rx.try_iter() {
				match job {
					Some(f) => f(self),
					None => return,
				}
			}
			for _ in 0..1024 {
				let Some(host) = &mut self.host else { break };
				let event = host.service().ok().flatten().map(|e| e.no_ref());
				for (from, d) in host.socket_mut().take_datagrams() {
					if let Some(a) =
						self.discovery
							.receive(host.socket(), self.role == Role::Hosting, from, d)
					{
						self.shared.hand(a);
					}
				}
				let Some(event) = event else { break };
				self.event(event);
			}
			if let Some(h) = &mut self.host {
				h.flush();
				self.discovery.tick(h.socket(), Instant::now());
			}
			self.tick();
			// The socket and command queue both wake the poll. ENet also needs
			// service for retransmissions when neither receives anything.
			let timeout = self.host.as_ref().map(|_| Duration::from_millis(10));
			if let Err(e) = poll.poll(&mut events, timeout)
				&& e.kind() != io::ErrorKind::Interrupted
			{
				self.opt.log(&format!("network poll failed: {e}"), true);
				return;
			}
		}
	}
	fn open(&mut self, hosting: bool) -> bool {
		if !hosting && self.host.is_some() {
			return true;
		}
		self.host = None;
		self.links.clear();
		for wait in self.waits.values_mut() {
			wait.links.clear();
		}
		self.discovery.reset_socket();
		let base = if hosting { self.opt.base } else { 0 };
		let last = if hosting {
			base.saturating_add(PORTS - 1)
		} else {
			0
		};
		for port in base..=last {
			let Ok(socket) = GameSocket::bind(port, &self.registry) else {
				continue;
			};
			let start = Instant::now();
			let settings = HostSettings {
				peer_limit: MAX_MEMBERS,
				channel_limit: 1,
				time: Box::new(move || start.elapsed()),
				..HostSettings::default()
			};
			if let Ok(mut h) = Host::new(socket, settings) {
				h.set_maximum_packet_size(MAX_PACKET)
					.expect("positive packet limit");
				h.set_maximum_waiting_data(MAX_PACKET)
					.expect("positive receive limit");
				self.host = Some(h);
				self.publish();
				return true;
			}
		}
		self.publish();
		false
	}
	pub fn host(&mut self, member: Member, migrate: bool) -> bool {
		self.reset_session();
		self.role = Role::Hosting;
		self.local = member.id;
		self.host_id = member.id;
		self.migrate = migrate;
		self.roster.push(member);
		self.open(true)
	}
	pub fn finding(&mut self, on: bool) {
		if !on || self.open(false) {
			self.discovery.finding = on;
		}
	}
	pub fn query(&mut self, at: Option<Address>, nonce: u32, app: [u8; 16], data: Vec<u8>) {
		if let Some(h) = &self.host {
			self.discovery
				.query(h.socket(), &self.opt, at, nonce, app, data);
		}
	}
	pub fn answer(&mut self, to: SocketAddr, n: u32, d: Description, reply: Vec<u8>) {
		if let Some(h) = &self.host {
			self.discovery
				.answer(h.socket(), to, n, d, reply, self.opt.gated);
		}
	}
	fn link(&mut self, peer: PeerID, side: Side, phase: Phase) -> LinkId {
		let id = self.next_link;
		self.next_link += 1;
		if self.opt.timeout_ms != 0
			&& let Some(h) = &mut self.host
		{
			h.peer_mut(peer)
				.set_timeout(0, self.opt.timeout_ms, self.opt.timeout_ms);
		}
		self.links.insert(
			id,
			Link {
				peer,
				admit_by: Instant::now() + ADMISSION_TIMEOUT,
				side,
				phase,
				bye: false,
				queued: PendingPackets::default(),
			},
		);
		id
	}
	fn connect(&mut self, to: &Address, side: Side) -> Option<LinkId> {
		let peer = self.host.as_mut()?.connect(to.resolve()?, 2, 0).ok()?.id();
		Some(self.link(peer, side, Phase::Connecting))
	}
	pub fn join(&mut self, to: Address, packet: Vec<u8>) -> bool {
		if !self.open(false) {
			return false;
		}
		let Some(id) = self.connect(&to, Side::Joining) else {
			return false;
		};
		self.role = Role::Joining;
		self.send(id, packet);
		true
	}
	pub fn cancel(&mut self) {
		// A welcome can already be on the game thread's queue while the
		// caller still sees a pending join. Release the accepted membership.
		if self.role == Role::Member || self.role == Role::Hosting {
			self.leave();
		} else if let Some((&id, _)) = self.links.iter().find(|(_, l)| l.side == Side::Joining) {
			self.drop_link(id, true);
			self.reset_session();
		}
		self.shared
			.state
			.lock()
			.unwrap()
			.inbox
			.retain(Arrival::independent_of_join);
	}
	fn send(&mut self, id: LinkId, bytes: Vec<u8>) {
		let (Some(l), Some(h)) = (self.links.get_mut(&id), &mut self.host) else {
			return;
		};
		match l.phase {
			Phase::Connecting => l.queued.push(bytes),
			Phase::Open => {
				if let Err(e) = h
					.peer_mut(l.peer)
					.send(0, &rusty_enet::Packet::reliable(bytes))
				{
					self.opt.log(&format!("ENet send failed: {e}"), true);
				}
			}
			Phase::Closing => {}
		}
	}
	fn drop_link(&mut self, id: LinkId, immediate: bool) {
		let (Some(l), Some(h)) = (self.links.get_mut(&id), &mut self.host) else {
			return;
		};
		if !immediate && l.phase == Phase::Open {
			l.phase = Phase::Closing;
			h.peer_mut(l.peer).disconnect_later(0);
		} else {
			h.peer_mut(l.peer).reset();
			self.forget(id);
		}
	}
	fn forget(&mut self, id: LinkId) -> Option<Link> {
		for w in self.waits.values_mut() {
			w.links.remove(&id);
		}
		self.early.retain(|(link, _)| *link != id);
		self.links.remove(&id)
	}
	fn reset_session(&mut self) {
		self.role = Role::Idle;
		self.roster.clear();
		self.upstream = None;
		self.awaiting.clear();
		self.early.clear();
	}
	fn leave(&mut self) {
		let ids: Vec<_> = self.links.keys().copied().collect();
		for id in ids {
			let link = &self.links[&id];
			if link.phase == Phase::Closing {
				continue;
			}
			let goodbye = match (self.role, link.side) {
				(Role::Hosting, Side::Downstream(_)) if !self.migrate => {
					Packet::End(Reason::SessionEnded)
				}
				(_, Side::Downstream(_) | Side::Upstream(_)) => Packet::Bye,
				_ => {
					self.drop_link(id, true);
					continue;
				}
			};
			self.send(id, goodbye.encode());
			self.drop_link(id, false);
		}
		self.reset_session();
		self.publish();
	}
	fn event(&mut self, event: EventNoRef) {
		let peer = match &event {
			EventNoRef::Connect { peer, .. }
			| EventNoRef::Receive { peer, .. }
			| EventNoRef::Disconnect { peer, .. } => *peer,
		};
		let id = self
			.links
			.iter()
			.find(|(_, l)| l.peer == peer)
			.map(|(&id, _)| id);
		match (event, id) {
			(EventNoRef::Connect { .. }, None) => {
				// Leave room for a real join even if visitors never send a request.
				if self.links.len() == MAX_MEMBERS - 1
					&& let Some((&oldest, _)) =
						self.links.iter().find(|(_, l)| l.side == Side::Visitor)
				{
					self.drop_link(oldest, true);
				}
				self.link(peer, Side::Visitor, Phase::Open);
			}
			(EventNoRef::Connect { .. }, Some(id)) => {
				let l = self.links.get_mut(&id).unwrap();
				l.phase = Phase::Open;
				for data in std::mem::take(&mut l.queued).packets {
					self.send(id, data);
				}
			}
			(
				EventNoRef::Receive {
					packet,
					channel_id: 0,
					..
				},
				Some(id),
			) => self.receive(id, packet.data()),
			(EventNoRef::Disconnect { .. }, Some(id)) => {
				let l = self.forget(id).unwrap();
				let reason = if l.bye || l.phase == Phase::Closing {
					Reason::Left
				} else {
					Reason::ConnectionLost
				};
				match (self.role, l.side) {
					(Role::Joining, Side::Joining) => {
						self.role = Role::Idle;
						self.shared.hand(Arrival::Failed);
					}
					(Role::Hosting, Side::Downstream(player)) => self.departed(player, reason),
					(Role::Member, Side::Upstream(player)) if Some(id) == self.upstream => {
						self.upstream = None;
						self.lost_host(player, reason);
					}
					_ => {}
				}
			}
			_ => {}
		}
	}
	fn downstream(&mut self, except: u32, to: u32, packet: Packet) {
		let bytes = packet.encode();
		let selected = |id: u32| id != except && (to == 0 || to == id);
		let links: Vec<_> = self
			.links
			.iter()
			.filter_map(|(&k, l)| match l.side {
				Side::Downstream(id) if selected(id) => Some(k),
				_ => None,
			})
			.collect();
		for id in links {
			self.send(id, bytes.clone());
		}
		for (&id, waiting) in &mut self.awaiting {
			if selected(id) {
				waiting.held.push(bytes.clone());
			}
		}
	}
	fn relay(&mut self, from: u32, to: u32, data: Vec<u8>) {
		if from != self.local && (to == 0 || to == self.local) {
			self.shared.hand(Arrival::Received(from, data.clone()));
		}
		if to != self.local {
			self.downstream(
				if to == 0 { from } else { 0 },
				to,
				Packet::Deliver(from, data),
			);
		}
	}
	pub fn message(&mut self, to: u32, data: Vec<u8>) {
		if self.role == Role::Hosting {
			self.relay(self.local, to, data);
		} else if let Some(id) = self.upstream {
			self.send(id, Packet::Send(to, data).encode());
		}
	}
	pub fn info(&mut self, info: PlayerInfo) {
		if self.role == Role::Hosting {
			self.downstream(self.local, 0, Packet::PlayerInfo(Some(self.local), info));
		} else if let Some(id) = self.upstream {
			self.send(id, Packet::PlayerInfo(None, info).encode());
		}
	}
	pub fn refuse(&mut self, id: LinkId, status: Status, reply: Vec<u8>) {
		self.send(
			id,
			Packet::Refuse(status, reply, self.opt.build.clone()).encode(),
		);
		self.drop_link(id, false);
	}
	pub fn accept(&mut self, id: LinkId, member: Member, welcome: Vec<u8>) -> bool {
		if !self.links.get(&id).is_some_and(|l| l.side == Side::Asked) {
			return false;
		}
		self.downstream(0, 0, Packet::Joined(member.clone()));
		self.links.get_mut(&id).unwrap().side = Side::Downstream(member.id);
		self.roster.push(member);
		self.send(id, welcome);
		true
	}
	fn departed(&mut self, player: u32, reason: Reason) {
		self.awaiting.remove(&player);
		self.roster.retain(|m| m.id != player);
		self.downstream(0, 0, Packet::Left(player, reason));
		self.shared.hand(Arrival::Left(player, reason));
	}
	fn lost_host(&mut self, mut old: u32, mut reason: Reason) {
		loop {
			self.roster.retain(|m| m.id != old);
			let Some(next) = self.roster.first().filter(|_| self.migrate) else {
				self.reset_session();
				self.shared.hand(Arrival::Ended(if reason == Reason::Left {
					Reason::SessionEnded
				} else {
					reason
				}));
				return;
			};
			self.shared.hand(Arrival::Left(old, reason));
			self.host_id = next.id;
			self.shared.hand(Arrival::Migrated(next.id));
			if next.id == self.local {
				self.role = Role::Hosting;
				for m in &self.roster {
					if m.id != self.local {
						self.awaiting.insert(
							m.id,
							Reconnect {
								deadline: Instant::now() + ADMISSION_TIMEOUT,
								held: PendingPackets::default(),
							},
						);
					}
				}
				for (id, player) in std::mem::take(&mut self.early) {
					self.rejoined(id, player);
				}
				break;
			}
			let (player, addr) = (next.id, next.addr.clone());
			if let Some(id) = self.connect(&addr, Side::Upstream(player)) {
				self.upstream = Some(id);
				self.send(id, Packet::Rejoin(self.local, self.rejoin_token).encode());
				break;
			}
			old = player;
			reason = Reason::ConnectionLost;
		}
	}
	fn rejoined(&mut self, link: LinkId, player: u32) {
		if let Some(l) = self.links.get_mut(&link)
			&& let Some(wait) = self.awaiting.remove(&player)
		{
			l.side = Side::Downstream(player);
			for bytes in wait.held.packets {
				self.send(link, bytes);
			}
		}
	}
	fn known(&self, player: u32) -> bool {
		self.roster.iter().any(|m| m.id == player)
	}
	fn receive(&mut self, id: LinkId, bytes: &[u8]) {
		let link = &self.links[&id];
		let side = link.side;
		if link.phase == Phase::Closing {
			return;
		}
		let hosting = self.role == Role::Hosting;
		let from_host = self.role == Role::Member && Some(id) == self.upstream;
		let joining = self.role == Role::Joining && side == Side::Joining;
		let packet = match Packet::decode(bytes, hosting, &self.opt) {
			Some(Incoming::Packet(p)) => p,
			Some(Incoming::OtherBuild(b, why)) if side == Side::Visitor => {
				self.refuse(id, why, vec![]);
				self.shared.hand(Arrival::RefusedPeer(why, b));
				return;
			}
			_ => return,
		};
		match packet {
			Packet::Join(_, _, info, data) if side == Side::Visitor => {
				if !hosting {
					self.refuse(id, Status::NoSession, vec![]);
					return;
				}
				let addr = self.host.as_ref().and_then(|h| h.peer(link.peer).address());
				if let Some(addr) = addr {
					self.links.get_mut(&id).unwrap().side = Side::Asked;
					self.shared.hand(Arrival::Request {
						link: id,
						addr: addr.into(),
						info,
						data,
					});
				}
			}
			Packet::Welcome(you, host, desc, members, reply, token) if joining => {
				self.rejoin_token = token;
				self.links.get_mut(&id).unwrap().side = Side::Upstream(host);
				self.upstream = Some(id);
				self.host_id = host;
				self.local = you;
				self.role = Role::Member;
				self.migrate = desc.migrate_host;
				self.roster = members.clone();
				self.shared.hand(Arrival::Welcome {
					you,
					host,
					desc,
					members,
					reply,
				});
			}
			Packet::Refuse(why, reply, build) if joining => {
				self.role = Role::Idle;
				self.drop_link(id, true);
				self.shared.hand(Arrival::Refused(why, build, reply));
			}
			Packet::Joined(m)
				if from_host
					&& m.id != 0
					&& !self.known(m.id)
					&& self.roster.len() < MAX_MEMBERS =>
			{
				self.roster.push(m.clone());
				self.shared.hand(Arrival::Joined(m));
			}
			Packet::Left(player, why)
				if from_host
					&& self.known(player)
					&& player != self.local
					&& player != self.host_id =>
			{
				self.roster.retain(|m| m.id != player);
				self.shared.hand(Arrival::Left(player, why));
			}
			Packet::Send(to, data) if hosting => {
				if let Side::Downstream(from) = side {
					self.relay(from, to, data);
				}
			}
			Packet::Deliver(player, data) if from_host && self.known(player) => {
				self.shared.hand(Arrival::Received(player, data))
			}
			Packet::PlayerInfo(player, info) => {
				let player = match (player, side) {
					(None, Side::Downstream(from)) if hosting => {
						self.downstream(from, 0, Packet::PlayerInfo(Some(from), info.clone()));
						from
					}
					(Some(from), _) if from_host && from != self.local && self.known(from) => from,
					_ => return,
				};
				if let Some(m) = self.roster.iter_mut().find(|m| m.id == player) {
					m.info = info.clone();
				}
				self.shared.hand(Arrival::PlayerInfo(player, info));
			}
			Packet::End(reason) if from_host => {
				self.reset_session();
				self.drop_link(id, true);
				self.shared.hand(Arrival::Ended(reason));
			}
			Packet::Bye => {
				self.links.get_mut(&id).unwrap().bye = true;
			}
			Packet::Rejoin(player, token) if side == Side::Visitor && player != self.local => {
				let hash: [u8; 32] = Sha256::digest(token).into();
				if !self
					.roster
					.iter()
					.any(|m| m.id == player && m.rejoin_hash == hash)
				{
					return;
				}
				self.links.get_mut(&id).unwrap().side = Side::RejoinAsked;
				if self.role == Role::Member {
					self.early.push((id, player));
				} else if hosting {
					self.rejoined(id, player);
				}
			}
			Packet::Flush(token) if self.waits.len() < MAX_QUEUED_MESSAGES => {
				if hosting && matches!(side, Side::Downstream(_)) {
					self.barrier(Some(id), Completion::Relay(id, token));
				} else {
					self.send(id, Packet::Flushed(token).encode());
				}
			}
			Packet::Flushed(token) => {
				if let Some(w) = self.waits.get_mut(&token) {
					w.links.remove(&id);
				}
			}
			_ => {}
		}
	}
	fn barrier(&mut self, origin: Option<LinkId>, completion: Completion) -> u32 {
		let token = self.next_token;
		self.next_token = self.next_token.wrapping_add(1);
		let links: BTreeSet<_> = self
			.links
			.iter()
			.filter(|(id, l)| {
				origin.is_none() || (Some(**id) != origin && matches!(l.side, Side::Downstream(_)))
			})
			.map(|(&id, _)| id)
			.collect();
		for &id in &links {
			self.send(id, Packet::Flush(token).encode());
		}
		self.waits.insert(token, Barrier { links, completion });
		token
	}
	fn tick(&mut self) {
		let now = Instant::now();
		while let Some((&id, _)) = self.links.iter().find(|(_, l)| {
			matches!(l.side, Side::Visitor | Side::Asked | Side::RejoinAsked) && now >= l.admit_by
		}) {
			self.drop_link(id, true);
		}
		let expired: Vec<_> = self
			.awaiting
			.iter()
			.filter(|(_, r)| now >= r.deadline)
			.map(|(&id, _)| id)
			.collect();
		for id in expired {
			self.departed(id, Reason::ConnectionLost);
		}
		// A completed flush exposes the roster and inbox from this pass together.
		self.publish();
		let pending = self.discovery.pending() || !self.awaiting.is_empty();
		let mut replies = Vec::new();
		self.waits.retain(|_, w| {
			if !w.links.is_empty() {
				return true;
			}
			match &w.completion {
				Completion::Local(_) if pending => return true,
				Completion::Local(tx) => {
					let _ = tx.send(());
				}
				Completion::Relay(id, token) => replies.push((*id, *token)),
			}
			false
		});
		for (id, token) in replies {
			self.send(id, Packet::Flushed(token).encode());
		}
	}
}
