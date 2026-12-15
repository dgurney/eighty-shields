use super::*;
use crate::test_options;
use std::net::{Ipv4Addr, UdpSocket};

fn member(id: u32) -> Member {
	Member {
		id,
		rejoin_hash: Sha256::digest([id as u8; 16]).into(),
		addr: Address::default(),
		info: PlayerInfo::default(),
	}
}

fn worker(poll: &Poll) -> Worker {
	Worker::new(
		test_options(),
		poll.registry().try_clone().unwrap(),
		Arc::default(),
	)
}

fn peer() -> Host<UdpSocket> {
	let socket = UdpSocket::bind((Ipv4Addr::LOCALHOST, 0)).unwrap();
	Host::new(socket, HostSettings::default()).unwrap()
}

fn visit(w: &mut Worker) -> (Host<UdpSocket>, LinkId) {
	let mut client = peer();
	let port = w.host.as_ref().unwrap().socket().port();
	client
		.connect((Ipv4Addr::LOCALHOST, port).into(), 2, 0)
		.unwrap();
	let link = finish_handshake(w, &mut client);
	(client, link)
}

// Service both ends of a real ENet connection before feeding game packets
// to receive() on the established link.
fn finish_handshake(w: &mut Worker, other: &mut Host<UdpSocket>) -> LinkId {
	let until = Instant::now() + Duration::from_secs(3);
	loop {
		assert!(Instant::now() < until, "loopback connection timed out");
		other.service().unwrap();
		if let Some(event) = w
			.host
			.as_mut()
			.unwrap()
			.service()
			.unwrap()
			.map(|e| e.no_ref())
		{
			if let EventNoRef::Connect { peer, .. } = event {
				w.event(event);
				return *w
					.links
					.iter()
					.find(|(_, link)| link.peer == peer)
					.unwrap()
					.0;
			}
			w.event(event);
		}
		thread::sleep(Duration::from_millis(1));
	}
}

fn arrivals(w: &Worker) -> VecDeque<Arrival> {
	std::mem::take(&mut w.shared.state.lock().unwrap().inbox)
}

#[test]
fn host_admits_a_link_once_and_delivers_only_member_messages() {
	let poll = Poll::new().unwrap();
	let mut w = worker(&poll);
	assert!(w.host(member(1), true));
	// A full table of idle visitors must still leave room for a real join.
	let _visitors: Vec<_> = (0..MAX_MEMBERS).map(|_| visit(&mut w).0).collect();
	let (_client, link) = visit(&mut w);
	let message = Packet::Send(0, b"hello".to_vec()).encode();
	for bytes in [
		message.clone(),
		Packet::Joined(member(3)).encode(),
		Packet::PlayerInfo(None, PlayerInfo::default()).encode(),
		Packet::Rejoin(1, [0; 16]).encode(),
		Packet::Rejoin(77, [0; 16]).encode(),
	] {
		w.receive(link, &bytes);
	}
	assert!(arrivals(&w).is_empty() && w.roster.len() == 1);
	let join = Packet::Join(w.opt.build.clone(), false, PlayerInfo::default(), vec![]).encode();
	w.receive(link, &join);
	w.receive(link, &join);
	let requests = arrivals(&w);
	assert!(matches!(&requests[0], Arrival::Request { link: id, .. } if *id == link));
	assert_eq!(requests.len(), 1);
	let welcome = Packet::Welcome(
		2,
		1,
		Description::default(),
		vec![member(1), member(2)],
		vec![],
		[2; 16],
	);
	assert!(w.accept(link, member(2), welcome.encode()));
	for l in w.links.values_mut() {
		l.admit_by = Instant::now();
	}
	w.tick();
	assert_eq!(w.links.len(), 1);
	for bytes in [
		Packet::Send(77, vec![]).encode(),
		Packet::Left(1, Reason::Left).encode(),
		Packet::Joined(member(3)).encode(),
		Packet::End(Reason::SessionEnded).encode(),
		Packet::Rejoin(2, [0; 16]).encode(),
	] {
		w.receive(link, &bytes);
	}
	assert!(arrivals(&w).is_empty() && w.roster.len() == 2);
	w.receive(link, &message);
	let received = arrivals(&w);
	assert!(matches!(&received[0], Arrival::Received(2, data) if data == b"hello"));
	assert_eq!(received.len(), 1);
}

#[test]
fn a_member_takes_session_updates_only_from_its_host() {
	let poll = Poll::new().unwrap();
	let mut w = worker(&poll);
	let mut server = peer();
	let addr = server.socket().local_addr().unwrap().into();
	let join = Packet::Join(w.opt.build.clone(), false, PlayerInfo::default(), vec![]).encode();
	assert!(w.join(addr, join));
	let host = finish_handshake(&mut w, &mut server);
	let welcome = Packet::Welcome(
		2,
		1,
		Description::default(),
		vec![member(1), member(2)],
		vec![],
		[2; 16],
	);
	w.receive(host, &welcome.encode());
	assert!(matches!(
		arrivals(&w).pop_front(),
		Some(Arrival::Welcome { you: 2, .. })
	));
	let (_client, visitor) = visit(&mut w);
	let message = Packet::Deliver(1, b"hello".to_vec()).encode();
	for bytes in [
		message.clone(),
		Packet::Joined(member(3)).encode(),
		Packet::Left(1, Reason::Left).encode(),
		Packet::PlayerInfo(Some(1), PlayerInfo::default()).encode(),
		Packet::End(Reason::SessionEnded).encode(),
	] {
		w.receive(visitor, &bytes);
	}
	for id in [1, 2, 77] {
		w.receive(host, &Packet::Left(id, Reason::Left).encode());
	}
	assert!(arrivals(&w).is_empty() && w.roster.len() == 2);
	w.receive(host, &message);
	assert!(
		matches!(arrivals(&w).pop_front(), Some(Arrival::Received(1, data)) if data == b"hello")
	);
}

#[test]
fn a_player_id_alone_cannot_claim_a_migrating_seat() {
	let poll = Poll::new().unwrap();
	let mut w = worker(&poll);
	assert!(w.host(member(2), true));
	w.roster.push(member(3));
	w.lost_host(1, Reason::Left);
	let (_client, link) = visit(&mut w);
	w.receive(link, &Packet::Rejoin(3, [0; 16]).encode());
	assert!(w.awaiting.contains_key(&3));
	let (_returning, valid) = visit(&mut w);
	w.receive(valid, &Packet::Rejoin(3, [3; 16]).encode());
	assert!(w.links[&valid].side == Side::Downstream(3));
}

#[test]
fn incoming_messages_are_bounded_between_dispatches() {
	let shared = Shared::default();
	shared.state.lock().unwrap().inbox_bytes = MAX_QUEUED_BYTES - 1;
	shared.hand(Arrival::Received(2, vec![1, 2]));
	assert!(shared.state.lock().unwrap().inbox.is_empty());
	shared.state.lock().unwrap().inbox_bytes = 0;
	for _ in 0..=MAX_QUEUED_MESSAGES {
		shared.hand(Arrival::Received(2, vec![1]));
	}
	assert_eq!(
		shared.state.lock().unwrap().inbox.len(),
		MAX_QUEUED_MESSAGES
	);
}
