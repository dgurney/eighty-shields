use crate::bridge::ffi::Options;
use crate::wire::{Datagram, MAGIC};
use crate::{Address, Arrival, Description};
use mio::{Interest, Registry, Token};
use rusty_enet::{MTU_MAX, PacketReceived, Socket};
use std::collections::{BTreeMap, BTreeSet, VecDeque};
use std::io;
use std::net::{Ipv4Addr, SocketAddr, ToSocketAddrs};
use std::path::Path;
use std::time::{Duration, Instant};

pub const PORTS: u16 = 16;
pub fn game_port(base: u16, port: u16) -> u16 {
	match port {
		0 => base,
		2302..2318 => base.saturating_add(port - 2302),
		_ => port,
	}
}
impl Address {
	pub fn resolve(&self) -> Option<SocketAddr> {
		let name = if self.host.is_empty() {
			"127.0.0.1"
		} else {
			std::str::from_utf8(&self.host).ok()?
		};
		(name, self.port)
			.to_socket_addrs()
			.ok()?
			.find(SocketAddr::is_ipv4)
	}
}
impl From<SocketAddr> for Address {
	fn from(a: SocketAddr) -> Self {
		Self {
			host: a.ip().to_string().into_bytes(),
			port: a.port(),
		}
	}
}

pub fn lan_path(bytes: &[u8]) -> Option<&Path> {
	if bytes.is_empty() {
		return None;
	}
	#[cfg(unix)]
	{
		use std::os::unix::ffi::OsStrExt;
		Some(Path::new(std::ffi::OsStr::from_bytes(bytes)))
	}
	#[cfg(windows)]
	{
		Some(Path::new(std::str::from_utf8(bytes).ok()?))
	}
}

fn interfaces() -> impl Iterator<Item = if_addrs::Ifv4Addr> {
	if_addrs::get_if_addrs()
		.unwrap_or_default()
		.into_iter()
		.filter(|i| i.is_oper_up() && !i.is_loopback())
		.filter_map(|i| match i.addr {
			if_addrs::IfAddr::V4(a) => Some(a),
			_ => None,
		})
}
pub fn addresses(port: u16) -> Vec<Address> {
	let mut ips: Vec<_> = interfaces().map(|a| a.ip).collect();
	if ips.is_empty() {
		ips.push(Ipv4Addr::LOCALHOST);
	}
	ips.into_iter()
		.map(|ip| SocketAddr::from((ip, port)).into())
		.collect()
}

// Discovery shares the ENet port. Read one extra byte so truncated ENet
// datagrams never appear complete to its parser.
pub struct GameSocket {
	udp: mio::net::UdpSocket,
	port: u16,
	buffer: [u8; MTU_MAX + 1],
	datagrams: Vec<(SocketAddr, Datagram)>,
}
impl GameSocket {
	pub fn bind(port: u16, registry: &Registry) -> io::Result<Self> {
		let mut udp = mio::net::UdpSocket::bind((Ipv4Addr::UNSPECIFIED, port).into())?;
		udp.set_broadcast(true)?;
		registry.register(&mut udp, Token(1), Interest::READABLE)?;
		Ok(Self {
			port: udp.local_addr()?.port(),
			udp,
			buffer: [0; MTU_MAX + 1],
			datagrams: Vec::new(),
		})
	}
	pub fn port(&self) -> u16 {
		self.port
	}
	pub fn take_datagrams(&mut self) -> Vec<(SocketAddr, Datagram)> {
		std::mem::take(&mut self.datagrams)
	}
	pub fn raw(&self, addr: SocketAddr, data: &[u8]) {
		let _ = self.udp.send_to(data, addr);
	}
}
impl Socket for GameSocket {
	type Address = SocketAddr;
	type Error = io::Error;
	fn send(&mut self, to: SocketAddr, buf: &[u8]) -> io::Result<usize> {
		match self.udp.send_to(buf, to) {
			Err(e) if e.kind() == io::ErrorKind::WouldBlock => Ok(0),
			result => result,
		}
	}
	fn receive(
		&mut self,
		buf: &mut [u8; MTU_MAX],
	) -> io::Result<Option<(SocketAddr, PacketReceived)>> {
		match self.udp.recv_from(&mut self.buffer) {
			Ok((n, from)) => {
				let packet = &self.buffer[..n];
				let kind = if n > MTU_MAX {
					PacketReceived::Partial
				} else if packet.starts_with(MAGIC) {
					if let Some(d) = Datagram::decode(packet) {
						self.datagrams.push((from, d));
					}
					PacketReceived::Partial
				} else {
					buf[..n].copy_from_slice(packet);
					PacketReceived::Complete(n)
				};
				Ok(Some((from, kind)))
			}
			Err(e) if e.kind() == io::ErrorKind::WouldBlock => Ok(None),
			Err(e) => Err(e),
		}
	}
}

type Receipt = (SocketAddr, u32, u8);
struct Resend {
	bytes: Vec<u8>,
	next: Instant,
	until: Instant,
}
#[derive(Default)]
pub struct Discovery {
	pending: BTreeMap<Receipt, Resend>,
	seen: BTreeSet<Receipt>,
	order: VecDeque<Receipt>,
	pub finding: bool,
}
impl Discovery {
	pub fn reset_socket(&mut self) {
		self.pending.clear();
		self.seen.clear();
		self.order.clear();
	}
	pub fn pending(&self) -> bool {
		!self.pending.is_empty()
	}
	fn send(
		&mut self,
		sock: &GameSocket,
		to: SocketAddr,
		bytes: Vec<u8>,
		nonce: u32,
		kind: u8,
		ack: bool,
	) {
		sock.raw(to, &bytes);
		if ack {
			let now = Instant::now();
			self.pending.insert(
				(to, nonce, kind),
				Resend {
					bytes,
					next: now + Duration::from_millis(100),
					until: now + Duration::from_secs(5),
				},
			);
		}
	}
	pub fn query(
		&mut self,
		sock: &GameSocket,
		opt: &Options,
		at: Option<Address>,
		nonce: u32,
		app: [u8; 16],
		data: Vec<u8>,
	) {
		let bytes = Datagram::Query(nonce, opt.gated, app, data).encode();
		if let Some(mut at) = at {
			at.port = game_port(opt.base, at.port);
			if let Some(a) = at.resolve() {
				self.send(sock, a, bytes, nonce, 0, opt.gated);
			}
		} else if opt.gated {
			let Some(entries) = lan_path(&opt.lan_dir).and_then(|p| p.read_dir().ok()) else {
				return;
			};
			let ports: BTreeSet<u16> = entries
				.flatten()
				.filter_map(|e| e.file_name().to_str()?.parse().ok())
				.collect();
			for p in ports {
				if p != 0 && p != sock.port() {
					self.send(
						sock,
						(Ipv4Addr::LOCALHOST, p).into(),
						bytes.clone(),
						nonce,
						0,
						true,
					);
				}
			}
		} else {
			let mut hosts = BTreeSet::from([Ipv4Addr::LOCALHOST, Ipv4Addr::BROADCAST]);
			hosts.extend(interfaces().filter_map(|i| i.broadcast));
			for ip in hosts {
				for p in opt.base..=opt.base.saturating_add(PORTS - 1) {
					if ip != Ipv4Addr::LOCALHOST || p != sock.port() {
						sock.raw((ip, p).into(), &bytes);
					}
				}
			}
		}
	}
	pub fn answer(
		&mut self,
		sock: &GameSocket,
		to: SocketAddr,
		nonce: u32,
		desc: Description,
		reply: Vec<u8>,
		ack: bool,
	) {
		self.send(
			sock,
			to,
			Datagram::Answer(nonce, ack, desc, reply).encode(),
			nonce,
			1,
			ack,
		);
	}
	fn fresh(&mut self, sock: &GameSocket, key: Receipt, ack: bool, listening: bool) -> bool {
		if !ack {
			return listening;
		}
		sock.raw(key.0, &Datagram::Ack(key.1, key.2).encode());
		if !listening || !self.seen.insert(key) {
			return false;
		}
		self.order.push_back(key);
		if self.order.len() > 1024
			&& let Some(old) = self.order.pop_front()
		{
			self.seen.remove(&old);
		}
		true
	}
	pub fn receive(
		&mut self,
		sock: &GameSocket,
		hosting: bool,
		from: SocketAddr,
		d: Datagram,
	) -> Option<Arrival> {
		match d {
			Datagram::Query(n, ack, app, data) if self.fresh(sock, (from, n, 0), ack, hosting) => {
				Some(Arrival::Query(from, n, app, data))
			}
			Datagram::Answer(n, ack, desc, data)
				if self.fresh(sock, (from, n, 1), ack, self.finding) =>
			{
				Some(Arrival::Found(from.into(), n, desc, data))
			}
			Datagram::Ack(n, which) => {
				self.pending.remove(&(from, n, which));
				None
			}
			_ => None,
		}
	}
	pub fn tick(&mut self, sock: &GameSocket, now: Instant) {
		self.pending.retain(|(to, _, _), r| {
			if now >= r.until {
				return false;
			}
			if now >= r.next {
				sock.raw(*to, &r.bytes);
				r.next = now + Duration::from_millis(100);
			}
			true
		});
	}
}

#[cfg(test)]
mod tests {
	use super::*;
	use crate::Member;
	use crate::transport::Transport;
	use std::net::UdpSocket;

	#[test]
	fn retransmitted_discovery_query_is_acknowledged_twice_and_delivered_once() {
		let transport = Transport::new(crate::test_options()).unwrap();
		let host = Member {
			id: 1,
			info: Default::default(),
			addr: Default::default(),
		};
		assert_eq!(transport.call(move |w| w.host(host, true)), Some(true));
		let client = UdpSocket::bind((Ipv4Addr::LOCALHOST, 0)).unwrap();
		client
			.connect((Ipv4Addr::LOCALHOST, transport.port()))
			.unwrap();
		client
			.set_read_timeout(Some(Duration::from_secs(3)))
			.unwrap();

		// Protocol 4 query, nonce 5, ack requested, wildcard application, one byte.
		let mut query = b"C3Rn\x04\0\0\0\x01\x05\0\0\0\x01".to_vec();
		query.extend([0; 16]);
		query.extend_from_slice(b"\x01\0\0\0q");
		let ack = b"C3Rn\x04\0\0\0\x03\x05\0\0\0\x00";
		for end in 0..query.len() {
			assert!(Datagram::decode(&query[..end]).is_none());
		}
		let mut other_version = query.clone();
		other_version[4] = 3;
		assert!(Datagram::decode(&other_version).is_none());
		let mut trailing = query.clone();
		trailing.push(0);
		assert!(Datagram::decode(&trailing).is_none());
		for _ in 0..2 {
			client.send(&query).unwrap();
			let mut response = [0; 64];
			let len = client.recv(&mut response).unwrap();
			assert_eq!(&response[..len], ack);
		}
		let mut arrivals = transport.take();
		assert!(
			matches!(arrivals.pop_front(), Some(Arrival::Query(_, 5, _, data)) if data == b"q")
		);
		assert!(arrivals.is_empty());
	}
}
