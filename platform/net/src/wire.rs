//! Protocol 4. All game text, including embedded NULs, is counted bytes.
use crate::bridge::ffi::Options;
use crate::{Address, BuildIdentity, Description, Member, PlayerInfo, Reason, Status};

pub const PROTOCOL: u32 = 4;
pub fn protocol_version() -> u32 {
	PROTOCOL
}
// A save is sent in one reliable message by 0x00493300. Protocol 4 reserves
// additional packet space for the envelope and bounds smaller fields separately.
pub const MAX_MESSAGE: usize = 64 << 20;
const MAX_BLOB: usize = 64 << 10;
const MAX_TEXT: usize = 1024;
const MAX_SHORT: usize = 256;
pub const MAX_MEMBERS: usize = 32;
pub const MAX_PACKET: usize = MAX_MESSAGE + MAX_BLOB;
pub const MAGIC: &[u8; 4] = b"C3Rn";

impl PlayerInfo {
	pub fn fits(&self) -> bool {
		self.name.len() <= MAX_TEXT && self.data.len() <= MAX_BLOB
	}
}
impl Description {
	pub fn fits(&self) -> bool {
		self.name.len() <= MAX_TEXT
			&& self.password.len() <= MAX_TEXT
			&& self.reserved.len() <= MAX_BLOB
			&& self.application_reserved.len() <= MAX_BLOB
	}
}
pub fn comparable_key(key: &[u8]) -> bool {
	!key.is_empty() && key.iter().all(|c| matches!(c, b'0'..=b'9' | b'a'..=b'f'))
}

#[derive(Default)]
struct Writer(Vec<u8>);
impl Writer {
	fn byte(&mut self, n: u8) {
		self.0.push(n);
	}
	fn word(&mut self, n: u32) {
		self.0.extend(n.to_le_bytes());
	}
	fn bytes(&mut self, bytes: &[u8]) {
		self.word(bytes.len() as u32);
		self.0.extend_from_slice(bytes);
	}
	fn info(&mut self, i: &PlayerInfo) {
		self.bytes(&i.name);
		self.bytes(&i.data);
	}
	fn addr(&mut self, a: &Address) {
		self.bytes(&a.host);
		self.0.extend(a.port.to_le_bytes());
	}
	fn member(&mut self, m: &Member) {
		self.word(m.id);
		self.info(&m.info);
		self.addr(&m.addr);
	}
	fn build(&mut self, b: &BuildIdentity) {
		self.word(b.protocol);
		self.bytes(&b.key);
	}
	fn desc(&mut self, d: &Description) {
		self.byte(d.migrate_host.into());
		self.0.extend(d.instance);
		self.0.extend(d.application);
		self.word(d.max_players);
		self.word(d.players);
		self.bytes(&d.name);
		self.bytes(&d.password);
		self.bytes(&d.reserved);
		self.bytes(&d.application_reserved);
	}
}

struct Reader<'a>(&'a [u8]);
impl Reader<'_> {
	fn array<const N: usize>(&mut self) -> Option<[u8; N]> {
		self.0.split_off(..N)?.try_into().ok()
	}
	fn byte(&mut self) -> Option<u8> {
		Some(self.array::<1>()?[0])
	}
	fn word(&mut self) -> Option<u32> {
		Some(u32::from_le_bytes(self.array()?))
	}
	fn bytes(&mut self, limit: usize) -> Option<Vec<u8>> {
		let n = self.word()? as usize;
		if n > limit {
			return None;
		}
		Some(self.0.split_off(..n)?.to_vec())
	}
	fn flag(&mut self) -> Option<bool> {
		match self.byte()? {
			0 => Some(false),
			1 => Some(true),
			_ => None,
		}
	}
	fn reason(&mut self) -> Option<Reason> {
		match self.byte()? {
			0 => Some(Reason::left),
			1 => Some(Reason::connection_lost),
			2 => Some(Reason::session_ended),
			_ => None,
		}
	}
	fn info(&mut self) -> Option<PlayerInfo> {
		Some(PlayerInfo {
			name: self.bytes(MAX_TEXT)?,
			data: self.bytes(MAX_BLOB)?,
			..PlayerInfo::default()
		})
	}
	fn addr(&mut self) -> Option<Address> {
		Some(Address {
			host: self.bytes(MAX_SHORT)?,
			port: u16::from_le_bytes(self.array()?),
		})
	}
	fn member(&mut self) -> Option<Member> {
		Some(Member {
			id: self.word()?,
			info: self.info()?,
			addr: self.addr()?,
		})
	}
	fn desc(&mut self) -> Option<Description> {
		Some(Description {
			migrate_host: self.flag()?,
			instance: self.array()?,
			application: self.array()?,
			max_players: self.word()?,
			players: self.word()?,
			name: self.bytes(MAX_TEXT)?,
			password: self.bytes(MAX_TEXT)?,
			reserved: self.bytes(MAX_BLOB)?,
			application_reserved: self.bytes(MAX_BLOB)?,
		})
	}
	fn build(&mut self) -> Option<BuildIdentity> {
		let b = BuildIdentity {
			protocol: self.word()?,
			key: self.bytes(MAX_SHORT)?,
		};
		if b.protocol == 2 {
			self.bytes(MAX_SHORT)?;
			self.bytes(MAX_SHORT)?;
		}
		Some(b)
	}
}

pub mod kind {
	pub const JOIN: u8 = 1;
	pub const WELCOME: u8 = 2;
	pub const REFUSE: u8 = 3;
	pub const JOINED: u8 = 4;
	pub const LEFT: u8 = 5;
	pub const SEND: u8 = 6;
	pub const DELIVER: u8 = 7;
	pub const INFO: u8 = 8;
	pub const DESCRIPTION: u8 = 9;
	pub const END: u8 = 10;
	pub const BYE: u8 = 11;
	pub const REJOIN: u8 = 12;
	pub const FLUSH: u8 = 13;
	pub const FLUSHED: u8 = 14;
}

pub enum Packet {
	Join(BuildIdentity, bool, PlayerInfo, Vec<u8>),
	Welcome(u32, u32, Description, Vec<Member>, Vec<u8>),
	Refuse(Status, Vec<u8>, BuildIdentity, bool),
	Joined(Member),
	Left(u32, Reason),
	Send(u32, Vec<u8>),
	Deliver(u32, Vec<u8>),
	PlayerInfo(Option<u32>, PlayerInfo),
	Description(Description),
	End(Reason),
	Bye,
	Rejoin(u32),
	Flush(u32),
	Flushed(u32),
}

// Read the identity first: an older build needs an intelligible refusal even
// when the rest of its join uses another encoding.
pub enum Incoming {
	Packet(Packet),
	OtherBuild(BuildIdentity, Status),
}

impl Packet {
	pub fn decode(bytes: &[u8], hosting: bool, options: &Options) -> Option<Incoming> {
		let mut r = Reader(bytes);
		let packet = match r.byte()? {
			kind::JOIN => {
				let b = r.build()?;
				if b != options.build {
					return Some(Incoming::OtherBuild(b, Status::other_build));
				}
				let allowed = r.flag()?;
				if !comparable_key(&b.key) && !(options.allow && allowed) {
					return Some(Incoming::OtherBuild(b, Status::uncompared_build));
				}
				Self::Join(b, allowed, r.info()?, r.bytes(MAX_MESSAGE)?)
			}
			kind::WELCOME => {
				let you = r.word()?;
				let host = r.word()?;
				let desc = r.desc()?;
				let n = r.word()? as usize;
				if n > MAX_MEMBERS || you == host {
					return None;
				}
				let mut members = Vec::with_capacity(n);
				for _ in 0..n {
					let m = r.member()?;
					if m.id == 0 || members.iter().any(|old: &Member| old.id == m.id) {
						return None;
					}
					members.push(m);
				}
				if !members.iter().any(|m| m.id == you) || !members.iter().any(|m| m.id == host) {
					return None;
				}
				Self::Welcome(you, host, desc, members, r.bytes(MAX_MESSAGE)?)
			}
			kind::REFUSE => {
				let raw = r.word()?;
				let why = [
					Status::no_session,
					Status::session_full,
					Status::other_build,
					Status::uncompared_build,
				]
				.into_iter()
				.find(|s| s.repr as u32 == raw)
				.unwrap_or(Status::not_allowed);
				Self::Refuse(why, r.bytes(MAX_MESSAGE)?, r.build()?, false)
			}
			kind::JOINED => Self::Joined(r.member()?),
			kind::LEFT => Self::Left(r.word()?, r.reason()?),
			kind::SEND => Self::Send(r.word()?, r.bytes(MAX_MESSAGE)?),
			kind::DELIVER => Self::Deliver(r.word()?, r.bytes(MAX_MESSAGE)?),
			kind::INFO => Self::PlayerInfo(if hosting { None } else { Some(r.word()?) }, r.info()?),
			kind::DESCRIPTION => Self::Description(r.desc()?),
			kind::END => Self::End(r.reason()?),
			kind::BYE => Self::Bye,
			kind::REJOIN => Self::Rejoin(r.word()?),
			kind::FLUSH => Self::Flush(r.word()?),
			kind::FLUSHED => Self::Flushed(r.word()?),
			_ => return None,
		};
		r.0.is_empty().then_some(Incoming::Packet(packet))
	}
	pub fn encode(&self) -> Vec<u8> {
		let mut w = Writer::default();
		match self {
			Self::Join(b, allow, i, data) => {
				w.byte(kind::JOIN);
				w.build(b);
				w.byte((*allow).into());
				w.info(i);
				w.bytes(data);
			}
			Self::Welcome(you, host, d, roster, reply) => {
				w.byte(kind::WELCOME);
				w.word(*you);
				w.word(*host);
				w.desc(d);
				w.word(roster.len() as u32);
				for m in roster {
					w.member(m);
				}
				w.bytes(reply);
			}
			Self::Refuse(why, reply, build, legacy) => {
				w.byte(kind::REFUSE);
				w.word(why.repr as u32);
				w.bytes(reply);
				w.build(build);
				if *legacy {
					w.word(0);
					w.word(0);
				}
			}
			Self::Joined(m) => {
				w.byte(kind::JOINED);
				w.member(m);
			}
			Self::Left(id, why) => {
				w.byte(kind::LEFT);
				w.word(*id);
				w.byte(why.repr);
			}
			Self::Send(id, data) => {
				w.byte(kind::SEND);
				w.word(*id);
				w.bytes(data);
			}
			Self::Deliver(id, data) => {
				w.byte(kind::DELIVER);
				w.word(*id);
				w.bytes(data);
			}
			Self::PlayerInfo(id, i) => {
				w.byte(kind::INFO);
				if let Some(id) = id {
					w.word(*id);
				}
				w.info(i);
			}
			Self::Description(d) => {
				w.byte(kind::DESCRIPTION);
				w.desc(d);
			}
			Self::End(why) => {
				w.byte(kind::END);
				w.byte(why.repr);
			}
			Self::Bye => w.byte(kind::BYE),
			Self::Rejoin(id) => {
				w.byte(kind::REJOIN);
				w.word(*id);
			}
			Self::Flush(token) => {
				w.byte(kind::FLUSH);
				w.word(*token);
			}
			Self::Flushed(token) => {
				w.byte(kind::FLUSHED);
				w.word(*token);
			}
		}
		w.0
	}
}

// A one-channel host predates protocol 3 and expects two extra strings.
pub fn legacy_join(b: &BuildIdentity) -> Vec<u8> {
	let mut w = Writer(vec![kind::JOIN]);
	w.build(b);
	w.word(0);
	w.word(0);
	w.byte(0);
	w.0
}

pub enum Datagram {
	Query(u32, bool, [u8; 16], Vec<u8>),
	Answer(u32, bool, Description, Vec<u8>),
	Ack(u32, u8),
}
impl Datagram {
	pub fn encode(&self) -> Vec<u8> {
		let mut w = Writer(MAGIC.to_vec());
		w.word(PROTOCOL);
		match self {
			Self::Query(n, ack, app, data) => {
				w.byte(1);
				w.word(*n);
				w.byte((*ack).into());
				w.0.extend(app);
				w.bytes(data);
			}
			Self::Answer(n, ack, d, data) => {
				w.byte(2);
				w.word(*n);
				w.byte((*ack).into());
				w.desc(d);
				w.bytes(data);
			}
			Self::Ack(n, which) => {
				w.byte(3);
				w.word(*n);
				w.byte(*which);
			}
		}
		w.0
	}
	pub fn decode(bytes: &[u8]) -> Option<Self> {
		let mut r = Reader(bytes.strip_prefix(MAGIC)?);
		if r.word()? != PROTOCOL {
			return None;
		}
		let d = match r.byte()? {
			1 => Self::Query(r.word()?, r.flag()?, r.array()?, r.bytes(MAX_MESSAGE)?),
			2 => Self::Answer(r.word()?, r.flag()?, r.desc()?, r.bytes(MAX_MESSAGE)?),
			3 => Self::Ack(r.word()?, r.byte()?),
			_ => return None,
		};
		r.0.is_empty().then_some(d)
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::test_options;

	#[test]
	fn protocol_four_delivery_matches_the_wire_bytes() {
		// Kind 7, sender 2, two counted bytes. A NUL is data on the wire.
		let bytes = b"\x07\x02\0\0\0\x02\0\0\0x\0";
		assert_eq!(Packet::Deliver(2, b"x\0".to_vec()).encode(), bytes);
		assert!(matches!(Packet::decode(bytes, false, &test_options()),
			Some(Incoming::Packet(Packet::Deliver(2, data))) if data == b"x\0"));
	}

	#[test]
	fn joins_and_messages_require_complete_bounded_fields() {
		let opt = test_options();
		for packet in [
			Packet::Join(opt.build.clone(), false, PlayerInfo::default(), vec![]),
			Packet::Send(0, vec![1]),
		] {
			let mut bytes = packet.encode();
			assert!(Packet::decode(&bytes, true, &opt).is_some());
			for end in 0..bytes.len() {
				assert!(Packet::decode(&bytes[..end], true, &opt).is_none());
			}
			bytes.push(0);
			assert!(Packet::decode(&bytes, true, &opt).is_none());
		}
		let info = PlayerInfo {
			name: vec![0; MAX_TEXT + 1],
			..Default::default()
		};
		let join = Packet::Join(opt.build.clone(), false, info, vec![]).encode();
		assert!(Packet::decode(&join, true, &opt).is_none());
	}

	#[test]
	fn welcome_requires_a_complete_roster_with_distinct_host_and_local_ids() {
		let opt = test_options();
		for (you, host, ids, count) in [
			(2, 1, &[1][..], 1),
			(2, 1, &[2], 1),
			(1, 1, &[1], 1),
			(2, 1, &[1, 2, 2], 3),
			(2, 1, &[0, 1, 2], 3),
			(2, 1, &[1, 2], u32::MAX),
			(2, 1, &[1, 2], 3),
		] {
			let mut w = Writer(vec![kind::WELCOME]);
			w.word(you);
			w.word(host);
			w.desc(&Description::default());
			w.word(count);
			for &id in ids {
				w.member(&Member {
					id,
					info: PlayerInfo::default(),
					addr: Address::default(),
				});
			}
			w.bytes(&[]);
			assert!(Packet::decode(&w.0, false, &opt).is_none());
		}
	}

	#[test]
	fn older_join_records_and_unknown_refusal_reasons() {
		let opt = test_options();
		// Protocol 3's UTF-16 player name follows the build identity and allow flag.
		let old = b"\x01\x03\0\0\0\x04\0\0\0abcd\0\x01\0\0\0J\0\0\0\0\0\0\0\0\0";
		assert!(matches!(Packet::decode(old, true, &opt),
			Some(Incoming::OtherBuild(b, Status::other_build)) if b.protocol == 3));
		let mut refusal = Writer(vec![kind::REFUSE]);
		refusal.word(u32::MAX);
		refusal.bytes(b"no");
		refusal.build(&opt.build);
		assert!(matches!(Packet::decode(&refusal.0, false, &opt),
			Some(Incoming::Packet(Packet::Refuse(Status::not_allowed, reply, _, _))) if reply == b"no"));
	}

	#[test]
	fn counted_fields_require_both_available_bytes_and_a_per_field_limit() {
		for bytes in [&[][..], &[5, 0, 0, 0, 1, 2], &[255; 4]] {
			assert!(Reader(bytes).bytes(MAX_MESSAGE).is_none());
		}
		let mut w = Writer::default();
		w.bytes(&vec![0; MAX_SHORT + 1]);
		assert!(Reader(&w.0).bytes(MAX_SHORT).is_none());
		assert_eq!(
			Reader(&w.0).bytes(MAX_MESSAGE).unwrap().len(),
			MAX_SHORT + 1
		);
		assert!(Reader(&[3]).reason().is_none());
	}

	#[test]
	fn peer_info_preserves_game_bytes_and_checks_both_fields() {
		let mut i = PlayerInfo {
			name: vec![b'N', 0xe9, 0x80, 0, 0xff],
			..PlayerInfo::default()
		};
		let mut w = Writer::default();
		w.info(&i);
		let mut r = Reader(&w.0);
		assert_eq!(r.info().unwrap().name, i.name);
		assert!(r.0.is_empty());
		i.data.resize(MAX_BLOB + 1, 0);
		let mut w = Writer::default();
		w.info(&i);
		assert!(!i.fits() && Reader(&w.0).info().is_none());
	}

	#[test]
	fn discovery_answers_require_a_complete_description_and_reply() {
		let valid = Datagram::Answer(5, true, Description::default(), vec![1, 2, 3]).encode();
		for n in 0..valid.len() {
			assert!(Datagram::decode(&valid[..n]).is_none());
		}
		assert!(matches!(
			Datagram::decode(&valid),
			Some(Datagram::Answer(5, true, _, _))
		));
		let mut extra = valid.clone();
		extra.push(0);
		assert!(Datagram::decode(&extra).is_none());
		let mut bad = valid;
		bad[14] = 2; // The description's migrate_host flag follows the ack flag.
		assert!(Datagram::decode(&bad).is_none());
	}
}
