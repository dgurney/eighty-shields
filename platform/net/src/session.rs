//! Game-thread state. A listener may synchronously enter any session method.
//! Finish each state borrow before calling it, and check the session generation
//! before continuing a multi-event operation after a callback.
use civ3_core::{clock::now_us, guid::instance_guid};
use sha2::{Digest, Sha256};

use crate::discovery::game_port;
use crate::transport::{Role, Transport};
use crate::wire::{MAX_MEMBERS, MAX_MESSAGE, MAX_PACKET, Packet};
use crate::{
	Address, Answer, Arrival, BuildIdentity, Description, Member, Options, PlayerInfo, Reason,
	Status,
};
use std::cell::RefCell;
use std::collections::{BTreeMap, VecDeque};
use std::path::PathBuf;
use std::time::Duration;

const ENUM_US: u64 = 1_500_000; // DirectPlay EnumHosts at 0x0049a6e0.
const JOIN_US: u64 = 3_000_000; // 15 attempts at 200 ms, join at 0x0047afa0.
struct Search {
	app: [u8; 16],
	at: Option<Address>,
	data: Vec<u8>,
	next: u64,
	sent: BTreeMap<u32, u64>,
}
#[allow(
	clippy::large_enum_variant,
	reason = "Keep arrivals inline to avoid a heap allocation per message. Join results are rare."
)]
enum Item {
	Arrival(Arrival),
	JoinResult(Status),
}
#[derive(Default)]
struct State {
	role: Role,
	generation: u64,
	ending: bool,
	local: u32,
	host: u32,
	next: u32,
	desc: Description,
	info: PlayerInfo,
	members: Vec<Member>,
	queue: VecDeque<(u64, Item)>,
	queued_bytes: usize,
	join_started: Option<u64>,
	pending_failure: bool,
	search: Option<Search>,
	nonce: u32,
	registered: Option<PathBuf>,
	told: Vec<BuildIdentity>,
	worker: Option<Transport>,
}
impl State {
	fn enqueue(&mut self, a: Arrival) -> bool {
		if !a.reserve(self.queue.len(), &mut self.queued_bytes) {
			return false;
		}
		self.queue.push_back((0, Item::Arrival(a)));
		true
	}
	fn active(&self) -> bool {
		matches!(self.role, Role::Hosting | Role::Member)
	}
	fn description(&self) -> Description {
		Description {
			players: self.members.len() as u32,
			..self.desc.clone()
		}
	}
	fn issue_id(&mut self) -> u32 {
		// Zero is the broadcast address. A migrated session may have received
		// any nonzero IDs, including the last one before wraparound.
		while self.next == 0 || self.members.iter().any(|m| m.id == self.next) {
			self.next = self.next.wrapping_add(1);
		}
		let id = self.next;
		self.next = id.wrapping_add(1);
		id
	}
	fn register(&mut self, options: &Options, on: bool) {
		if let Some(p) = self.registered.take() {
			let _ = std::fs::remove_file(p);
		}
		if on
			&& let Some(dir) = options.lan_dir.as_deref()
			&& let Some(port) = self
				.worker
				.as_ref()
				.map(Transport::port)
				.filter(|p| *p != 0)
		{
			let path = dir.join(port.to_string());
			if std::fs::create_dir_all(dir)
				.and_then(|_| std::fs::write(&path, b"\n"))
				.is_ok()
			{
				self.registered = Some(path);
			}
		}
	}
	fn reset(&mut self, options: &Options) {
		self.register(options, false);
		self.generation = self.generation.wrapping_add(1);
		self.ending = false;
		self.role = Role::Idle;
		self.members.clear();
		self.local = 0;
		self.host = 0;
		self.desc = Description::default();
		self.join_started = None;
		self.pending_failure = false;
	}
	fn transport(&mut self, opt: &Options) -> Option<&Transport> {
		if self.worker.is_none() {
			match Transport::new(opt.clone()) {
				Ok(w) => self.worker = Some(w),
				Err(e) => opt.log(&format!("cannot start network worker: {e}"), true),
			}
		}
		self.worker.as_ref()
	}
	fn query(&mut self, now: u64) {
		let Some(f) = &mut self.search else { return };
		let nonce = self.nonce;
		self.nonce = nonce.wrapping_add(1);
		f.sent
			.retain(|_, sent| now.saturating_sub(*sent) <= 3 * ENUM_US);
		f.sent.insert(nonce, now);
		f.next = now.saturating_add(ENUM_US);
		let (at, app, data) = (f.at.clone(), f.app, f.data.clone());
		if let Some(w) = &self.worker {
			w.post(move |w| w.query(at, nonce, app, data));
		}
	}
}

// What a session tells the machine's side of it, synchronously, on the
// calling thread, with no state of the session borrowed: the listener's
// events and queries, and a refusal for another build.
pub trait Callbacks {
	fn created(&mut self, player: u32);
	fn destroyed(&mut self, player: u32, reason: Reason);
	fn received(&mut self, player: u32, data: &[u8]);
	fn found(&mut self, description: Description, at: Address, rtt: u32, reply: Vec<u8>);
	fn joined(&mut self, result: Status, player: u32, reply: &[u8]);
	fn ended(&mut self, reason: Reason);
	fn migrated(&mut self, player: u32);
	fn query(&mut self, joining: bool, data: &[u8]) -> Answer;
	fn warn_build(&mut self, other: BuildIdentity, result: Status, other_is_host: bool);
}

pub struct Session {
	options: Options,
	state: RefCell<State>,
}
pub fn new_session(options: Options) -> Box<Session> {
	Box::new(Session {
		options,
		state: RefCell::new(State {
			next: 1,
			nonce: 1,
			..State::default()
		}),
	})
}
impl Session {
	pub fn options(&self) -> &Options {
		&self.options
	}
	pub fn start(&self) {
		self.state.borrow_mut().next = 1;
	}
	pub fn stop(&self) {
		let mut state = self.state.borrow_mut();
		if state.active()
			&& let Some(w) = &state.worker
		{
			w.leave();
		}
		state.reset(&self.options);
		state.search = None;
		state.queue.clear();
		state.queued_bytes = 0;
		state.info = PlayerInfo::default();
		state.worker.take();
	}
	// The machine's network gone: it stops without telling the others,
	// who notice at the link's timeout.
	#[cfg(test)]
	pub(crate) fn sever(&self) {
		self.state.borrow_mut().worker.take();
		self.stop();
	}
	pub fn host(
		&self,
		cb: &mut dyn Callbacks,
		mut desc: Description,
		mut info: PlayerInfo,
	) -> Status {
		let mut state = self.state.borrow_mut();
		if state.role != Role::Idle {
			return Status::InSession;
		}
		if !info.fits() || !desc.fits() {
			return Status::NotAllowed;
		}
		if desc.instance == [0; 16] {
			desc.instance = instance_guid();
		}
		info.host = true;
		info.local = true;
		let id = state.issue_id();
		let migrate = desc.migrate_host;
		state.role = Role::Hosting;
		state.local = id;
		state.host = id;
		state.desc = desc;
		state.info = info.clone();
		let member = Member {
			id,
			rejoin_hash: [0; 32],
			info,
			addr: Address::default(),
		};
		state.members = vec![member.clone()];
		let online = state
			.transport(&self.options)
			.and_then(|w| w.call(move |w| w.host(member, migrate)))
			.unwrap_or(false);
		state.register(&self.options, online);
		if online {
			self.options.log(
				&format!("hosting at port {}", state.worker.as_ref().unwrap().port()),
				false,
			);
		} else {
			self.options
				.log("hosting without a network: no other machine can join", true);
		}
		drop(state);
		cb.created(id);
		Status::Ok
	}
	pub fn find(&self, app: &[u8; 16], direct: bool, addr: Address, data: &[u8]) -> Status {
		if data.len() > MAX_MESSAGE {
			return Status::NotAllowed;
		}
		let mut state = self.state.borrow_mut();
		state.search = Some(Search {
			app: *app,
			at: direct.then_some(addr),
			data: data.into(),
			next: 0,
			sent: BTreeMap::new(),
		});
		if let Some(w) = state.transport(&self.options) {
			w.call(|w| w.finding(true));
		}
		state.query(now_us());
		Status::Pending
	}
	pub fn stop_finding(&self) {
		let mut state = self.state.borrow_mut();
		state.search = None;
		if let Some(w) = &state.worker {
			w.post(|w| w.finding(false));
		}
	}
	pub fn join(
		&self,
		cb: &mut dyn Callbacks,
		mut addr: Address,
		mut info: PlayerInfo,
		data: &[u8],
		wait: bool,
	) -> Status {
		let mut state = self.state.borrow_mut();
		if state.role != Role::Idle {
			return Status::InSession;
		}
		if !info.fits() || data.len() > MAX_MESSAGE {
			return Status::NotAllowed;
		}
		addr.port = game_port(self.options.base, addr.port);
		info.local = true;
		info.host = false;
		state.info = info.clone();
		let packet = Packet::Join(
			self.options.build.clone(),
			self.options.allow,
			info,
			data.to_vec(),
		)
		.encode();
		if packet.len() > MAX_PACKET {
			return Status::NotAllowed;
		}
		state.role = Role::Joining;
		state.join_started = Some(now_us());
		let sent = state
			.transport(&self.options)
			.and_then(|w| w.call(move |w| w.join(addr, packet)))
			.unwrap_or(false);
		if !sent {
			state.pending_failure = true;
		}
		if !wait {
			return Status::Pending;
		}
		if sent && let Some(w) = &state.worker {
			w.await_join();
		}
		state.join_started = None;
		let generation = state.generation;
		drop(state);
		self.take();
		if let Some(result) = self.deliver_due(cb, u64::MAX) {
			return result;
		}
		let mut state = self.state.borrow_mut();
		if state.role == Role::Joining && state.generation == generation {
			if let Some(w) = &state.worker {
				w.call(|w| w.cancel());
			}
			state.reset(&self.options);
			drop(state);
			cb.joined(Status::NoResponse, 0, &[]);
		}
		Status::NoResponse
	}
	pub fn stop_joining(&self) {
		let mut state = self.state.borrow_mut();
		if state.role == Role::Joining {
			state.reset(&self.options);
			if let Some(w) = &state.worker {
				w.call(|w| w.cancel());
			}
			state
				.queue
				.retain(|(_, item)| !matches!(item, Item::Arrival(a) if !a.independent_of_join()));
			state
				.queue
				.push_back((0, Item::JoinResult(Status::Cancelled)));
		} else {
			for (due, item) in &mut state.queue {
				if *due != 0 && matches!(item, Item::JoinResult(_)) {
					*due = 0;
					*item = Item::JoinResult(Status::Cancelled);
				}
			}
		}
	}
	pub fn leave(&self, cb: &mut dyn Callbacks) -> Status {
		let mut state = self.state.borrow_mut();
		if state.role == Role::Joining {
			drop(state);
			self.stop_joining();
			return Status::Ok;
		}
		if !state.active() {
			return Status::NoSession;
		}
		if state.ending {
			return Status::Ok;
		}
		state.queue.clear();
		state.queued_bytes = 0;
		if let Some(w) = &state.worker {
			w.clear();
			w.leave();
			w.clear();
		}
		drop(state);
		self.end(cb, Reason::Left);
		Status::Ok
	}
	fn end(&self, cb: &mut dyn Callbacks, reason: Reason) -> bool {
		let mut state = self.state.borrow_mut();
		state.ending = true;
		let generation = state.generation;
		while let Some(m) = state.members.last() {
			let id = m.id;
			drop(state);
			cb.destroyed(id, reason);
			state = self.state.borrow_mut();
			if state.generation != generation {
				return false;
			}
			state.members.retain(|m| m.id != id);
		}
		state.reset(&self.options);
		true
	}
	pub fn send(&self, to: u32, data: &[u8], loopback: bool) -> Status {
		let mut state = self.state.borrow_mut();
		if !state.active() {
			return Status::NoSession;
		}
		if to != 0 && !state.members.iter().any(|m| m.id == to) {
			return Status::NoPlayer;
		}
		if data.len() > MAX_MESSAGE {
			return Status::NotAllowed;
		}
		let from = state.local;
		if (to == from || (to == 0 && loopback))
			&& !state.enqueue(Arrival::Received(from, data.into()))
		{
			return Status::NotAllowed;
		}
		if to != from
			&& state.members.len() > 1
			&& let Some(w) = &state.worker
		{
			let bytes = data.to_vec();
			w.post(move |w| w.message(to, bytes));
		}
		Status::Ok
	}
	pub fn players(&self) -> Vec<u32> {
		self.state.borrow().members.iter().map(|m| m.id).collect()
	}
	pub fn player_info(&self, id: u32, out: &mut PlayerInfo) -> bool {
		if let Some(m) = self.state.borrow().members.iter().find(|m| m.id == id) {
			*out = m.info.clone();
			true
		} else {
			false
		}
	}
	pub fn set_info(&self, mut info: PlayerInfo) -> Status {
		if !info.fits() {
			return Status::NotAllowed;
		}
		let mut state = self.state.borrow_mut();
		let local = state.local;
		info.local = state.role != Role::Idle;
		info.host = state.role == Role::Hosting;
		state.info = info.clone();
		if let Some(m) = state.members.iter_mut().find(|m| m.id == local) {
			m.info = info.clone();
		}
		if state.active()
			&& state.members.len() > 1
			&& let Some(w) = &state.worker
		{
			w.post(move |w| w.info(info));
		}
		Status::Ok
	}
	pub fn description(&self, out: &mut Description) -> bool {
		let s = self.state.borrow();
		if s.active() {
			*out = s.description();
			true
		} else {
			false
		}
	}
	pub fn port(&self) -> u16 {
		self.state
			.borrow()
			.worker
			.as_ref()
			.map_or(0, Transport::port)
	}
	pub fn next_due_us(&self) -> u64 {
		let s = self.state.borrow();
		s.queue
			.iter()
			.map(|(due, _)| *due)
			.chain(s.search.iter().map(|f| f.next))
			.chain(
				(!self.options.gated
					&& (s.pending_failure
						|| s.worker.as_ref().is_some_and(Transport::has_arrivals)))
				.then(now_us),
			)
			.min()
			.unwrap_or(u64::MAX)
	}
	pub fn take(&self) {
		let mut state = self.state.borrow_mut();
		if std::mem::take(&mut state.pending_failure) {
			state.queue.push_back((0, Item::Arrival(Arrival::Failed)));
		}
		if let Some(w) = &state.worker {
			for a in w.take() {
				state.enqueue(a);
			}
		}
	}
	pub fn flush(&self, timeout_ms: u64) -> bool {
		self.state
			.borrow()
			.worker
			.as_ref()
			.is_none_or(|w| w.flush(Duration::from_millis(timeout_ms)))
	}
	pub fn wait_players(&self, count: u32, timeout_ms: u64) -> String {
		let s = self.state.borrow();
		let Some(w) = &s.worker else {
			return if count == 0 {
				String::new()
			} else {
				"no session".into()
			};
		};
		let actual = w.wait_players(count, Duration::from_millis(timeout_ms));
		if actual == count {
			String::new()
		} else {
			format!("the session has {actual} players, not {count}, after {timeout_ms} ms")
		}
	}
	pub fn dispatch(&self, cb: &mut dyn Callbacks) {
		if !self.options.gated {
			self.take();
		}
		let now = now_us();
		let mut state = self.state.borrow_mut();
		if state.search.as_ref().is_some_and(|f| f.next <= now) {
			state.query(now);
		}
		drop(state);
		self.deliver_due(cb, now);
	}
	fn deliver_due(&self, cb: &mut dyn Callbacks, now: u64) -> Option<Status> {
		let mut state = self.state.borrow_mut();
		let (due, later) = std::mem::take(&mut state.queue)
			.into_iter()
			.partition::<VecDeque<_>, _>(|(at, _)| *at <= now);
		state.queue = later;
		// Only delayed join results can remain here, with no payload.
		state.queued_bytes = 0;
		let generation = state.generation;
		drop(state);
		let mut answer = None;
		for (_, item) in due {
			if self.state.borrow().generation != generation {
				break;
			}
			match item {
				Item::Arrival(a) => {
					if let Some(result) = self.act(cb, a) {
						answer = Some(result);
					}
				}
				Item::JoinResult(result) => {
					answer = Some(result);
					cb.joined(result, 0, &[]);
				}
			}
		}
		answer
	}
	fn warn(&self, cb: &mut dyn Callbacks, build: BuildIdentity, why: Status, host: bool) {
		let mut state = self.state.borrow_mut();
		if !state.told.contains(&build) {
			state.told.push(build.clone());
			drop(state);
			cb.warn_build(build, why, host);
		}
	}
	fn act(&self, cb: &mut dyn Callbacks, arrival: Arrival) -> Option<Status> {
		let mut state = self.state.borrow_mut();
		let generation = state.generation;
		match arrival {
			Arrival::Welcome {
				you,
				host,
				desc,
				mut members,
				reply,
			} if state.role == Role::Joining => {
				state.role = Role::Member;
				state.local = you;
				state.host = host;
				state.desc = desc;
				let mut ids = Vec::with_capacity(members.len());
				for m in &mut members {
					if m.id == you {
						m.info = state.info.clone();
					}
					m.info.local = m.id == you;
					m.info.host = m.id == host;
					ids.push(m.id);
					state.next = state.next.max(m.id.wrapping_add(1));
				}
				self.options.log(
					&format!("joined as player {you}, of {} players", members.len()),
					false,
				);
				state.members = members;
				drop(state);
				for id in ids {
					cb.created(id);
					if self.state.borrow().generation != generation {
						return None;
					}
				}
				cb.joined(Status::Ok, you, &reply);
				return Some(Status::Ok);
			}
			Arrival::Refused(why, b, reply) if state.role == Role::Joining => {
				state.role = Role::Idle;
				drop(state);
				if matches!(why, Status::OtherBuild | Status::UncomparedBuild) {
					self.warn(cb, b, why, true);
				}
				cb.joined(why, 0, &reply);
				return Some(why);
			}
			Arrival::Failed if state.role == Role::Joining => {
				state.role = Role::Idle;
				let due = state
					.join_started
					.take()
					.map_or(0, |t| t.saturating_add(JOIN_US));
				if due > now_us() {
					state
						.queue
						.push_back((due, Item::JoinResult(Status::NoResponse)));
				} else {
					drop(state);
					cb.joined(Status::NoResponse, 0, &[]);
					return Some(Status::NoResponse);
				}
			}
			Arrival::Joined(m)
				if state.role == Role::Member
					&& !state.members.iter().any(|old| old.id == m.id) =>
			{
				let id = m.id;
				state.members.push(m);
				state.next = state.next.max(id.wrapping_add(1));
				drop(state);
				cb.created(id);
			}
			Arrival::Left(id, reason)
				if id != state.local && state.members.iter().any(|m| m.id == id) =>
			{
				drop(state);
				cb.destroyed(id, reason);
				let mut state = self.state.borrow_mut();
				if state.generation == generation {
					state.members.retain(|m| m.id != id);
				}
			}
			Arrival::Migrated(id) if state.active() => {
				self.options.log(&format!("player {id} hosts now"), false);
				state.host = id;
				state.info.host = id == state.local;
				for m in &mut state.members {
					m.info.host = m.id == id;
				}
				if state.info.host {
					state.role = Role::Hosting;
					state.register(&self.options, true);
				}
				drop(state);
				cb.migrated(id);
			}
			Arrival::Ended(reason) if state.role == Role::Member => {
				drop(state);
				if self.end(
					cb,
					if reason == Reason::ConnectionLost {
						reason
					} else {
						Reason::SessionEnded
					},
				) {
					cb.ended(reason);
				}
			}
			Arrival::Received(id, data)
				if state.active() && state.members.iter().any(|m| m.id == id) =>
			{
				drop(state);
				cb.received(id, &data);
			}
			Arrival::PlayerInfo(id, mut info) if id != state.local => {
				if let Some(m) = state.members.iter_mut().find(|m| m.id == id) {
					info.host = m.info.host;
					m.info = info;
				}
			}
			Arrival::Query(to, n, app, data)
				if state.role == Role::Hosting
					&& (app == [0; 16] || app == state.desc.application) =>
			{
				drop(state);
				let answer = cb.query(false, &data);
				let s = self.state.borrow();
				if answer.accept
					&& s.generation == generation
					&& let Some(w) = &s.worker
				{
					let d = s.description();
					w.post(move |w| w.answer(to, n, d, answer.reply));
				}
			}
			Arrival::Found(addr, n, d, data) => {
				let f = state.search.as_ref()?;
				let sent = *f.sent.get(&n)?;
				if f.app == [0; 16] || f.app == d.application {
					let rtt = (now_us().saturating_sub(sent) / 1000) as u32;
					drop(state);
					cb.found(d, addr, rtt, data);
				}
			}
			Arrival::RefusedPeer(why, b) => {
				drop(state);
				self.warn(cb, b, why, false);
			}
			Arrival::Request {
				link,
				addr,
				info,
				data,
			} => {
				drop(state);
				self.request(cb, link, addr, info, data);
			}
			_ => {}
		}
		None
	}
	fn request(
		&self,
		cb: &mut dyn Callbacks,
		link: u64,
		addr: Address,
		info: PlayerInfo,
		data: Vec<u8>,
	) {
		let s = self.state.borrow();
		let generation = s.generation;
		let full = |state: &State| {
			state.members.len() >= MAX_MEMBERS
				|| (state.desc.max_players != 0
					&& state.members.len() >= state.desc.max_players as usize)
		};
		let refuse = |state: &State, why, reply| {
			if let Some(w) = &state.worker {
				w.post(move |w| w.refuse(link, why, reply));
			}
		};
		if s.role != Role::Hosting {
			return refuse(&s, Status::NoSession, vec![]);
		}
		if full(&s) {
			return refuse(&s, Status::SessionFull, vec![]);
		}
		drop(s);
		let answer = cb.query(true, &data);
		let mut state = self.state.borrow_mut();
		if state.generation != generation {
			return;
		}
		if answer.reply.len() > MAX_MESSAGE {
			return refuse(&state, Status::NotAllowed, vec![]);
		}
		if !answer.accept {
			return refuse(&state, Status::NotAllowed, answer.reply);
		}
		if full(&state) {
			return refuse(&state, Status::SessionFull, vec![]);
		}
		let id = state.issue_id();
		// Only the joining machine gets the token. Any successor can check it
		// against the hash in the roster without sharing it with other players.
		let mut token = [0; 16];
		if getrandom::fill(&mut token).is_err() {
			return refuse(&state, Status::NotAllowed, vec![]);
		}
		let member = Member {
			id,
			rejoin_hash: Sha256::digest(token).into(),
			info,
			addr,
		};
		state.members.push(member.clone());
		let welcome = Packet::Welcome(
			id,
			state.local,
			state.description(),
			state.members.clone(),
			answer.reply,
			token,
		)
		.encode();
		if welcome.len() > MAX_PACKET {
			state.members.pop();
			return refuse(&state, Status::NotAllowed, vec![]);
		}
		// The link can expire while the game is deciding on the request.
		if state
			.worker
			.as_ref()
			.and_then(|w| w.call(move |w| w.accept(link, member, welcome)))
			!= Some(true)
		{
			state.members.pop();
			return;
		}
		self.options.log(&format!("player {id} joined"), false);
		drop(state);
		cb.created(id);
	}
}

#[cfg(test)]
mod tests;
