//! The layer's state and sends.

use civ3_engine::state::EngineState;
use civ3_game::net::message::{MessageHead, MessageKind, TO_ALL, TO_HOST, TO_SELF};
use civ3_game::state::GameState;

use crate::main_screen::Console;
use crate::net::layer_state::{
	layer_initialize, message_next, message_send, push_received, remark_group_add, slot_add,
};
use crate::net::messages::Message;
use crate::net::session_messages::TurnDoneMessage;
use crate::state::{InterfaceState, UiCx};

fn with_cx(f: impl FnOnce(&mut UiCx<'_>)) {
	let mut es = Box::new(EngineState::new());
	let mut gs = GameState::new(&mut es);
	let mut ui = Box::new(InterfaceState::new(&mut es));
	let mut cx = UiCx::new(&mut gs, &mut es, &mut ui);
	f(&mut cx);
}

/// The fields that the clock and the receiver give a message's head: the
/// ms since the layer started, the addressee's id, the received buffer's
/// handle, the sender's context and the ms into its step.
fn masked(bytes: &[u8]) -> Vec<u8> {
	let mut m = bytes.to_vec();
	for at in [0x18, 0x1c, 0x20, 0x24, 0x2c] {
		m[at..at + 4].fill(0);
	}
	m
}

fn hex(bytes: &[u8]) -> String {
	bytes.iter().map(|b| format!("{b:02x}")).collect()
}

/// Checks loopback wire bytes produced by multiplayer senders against
/// `wire_expected.txt` (hosted on `rome_multiplayer.SAV` with screen player 1,
/// step 10, `turn_slices_since_reset` 5, latency 100, and local go reply step 15).
#[test]
fn senders_emit_expected_bytes() {
	with_cx(|cx| {
		let screen = cx.ui.console.id;
		cx.ui.windows.part_mut::<Console>(screen).screen_player = 1;
		layer_initialize(cx);
		let mp = &mut cx.gs.mp_peer;
		mp.use_network_player_id = 0;
		mp.turn_slices_since_reset = 5;
		mp.turn_slice = 10;
		mp.turn_slice_ms = 100;
		mp.last_metering_slice = 0;
		mp.checked_in[15 * 9 + 1] = 1;
		crate::net::diplomacy_senders::mp_send_trade_update(cx, 2, 3, 4, 5, 1, 6);
		crate::net::diplomacy_senders::mp_send_accept_trade(cx, 3);
		crate::net::diplomacy_senders::mp_send_return_units(cx, 1, 2);
		let mut reply = TurnDoneMessage {
			player: 2,
			step: 20,
			..TurnDoneMessage::default()
		};
		crate::net::poll::send_metering(cx, &reply);
		reply.step = 3;
		crate::net::poll::send_metering(cx, &reply);
		cx.gs.mp_peer.last_metering_slice = 0;
		reply.player = 1;
		crate::net::poll::send_metering(cx, &reply);
		for to in [TO_HOST, TO_SELF, 3] {
			let mut head = MessageHead::default();
			crate::net::message::make(cx, &mut head, MessageKind::FactionUpkeep, 0, 0, TO_ALL);
			message_send(cx, to, &mut head, &[], 8);
		}
		let mut g = TurnDoneMessage::default();
		crate::net::message::make(
			cx,
			g.head(),
			MessageKind::TurnDone,
			TurnDoneMessage::size(),
			0,
			TO_ALL,
		);
		g.player = 7;
		g.step = 11;
		g.draw = 0x1234;
		crate::net::poll::send_message_to_all(cx, &mut g);
		let actual: Vec<String> = cx
			.ui
			.net
			.session
			.sent
			.iter()
			.map(|m| hex(&masked(m)))
			.collect();
		let expected: Vec<&str> = include_str!("wire_expected.txt").lines().collect();
		assert_eq!(actual, expected);
		assert_eq!(cx.ui.net.mp_messages_sent, 14);
	});
}

/// The received messages' queue: first in, first out, a peek leaving it,
/// and each take counted with its size.
#[test]
fn received_messages_come_in_order() {
	with_cx(|cx| {
		assert_eq!(message_next(cx, 0), None);
		for k in 0..3u32 {
			let mut m = vec![0u8; 0x34];
			m[0..4].copy_from_slice(&0x34u32.to_le_bytes());
			m[0x30..0x34].copy_from_slice(&k.to_le_bytes());
			push_received(cx, m);
		}
		assert_eq!(cx.ui.net.mp_received.size, 3);
		let first = message_next(cx, 1).unwrap();
		assert_eq!(first[0x30], 0);
		assert_eq!(cx.ui.net.mp_received.size, 3);
		for k in 0..3u8 {
			assert_eq!(message_next(cx, 0).unwrap()[0x30], k);
		}
		assert_eq!(message_next(cx, 0), None);
		assert_eq!(cx.ui.net.mp_received.size, 0);
		// The peek counts as a message received, as the original's does.
		assert_eq!(cx.ui.net.mp_messages_received, 4);
		assert_eq!(cx.ui.net.mp_bytes_received, 4 * 0x34);
		assert_eq!(cx.ui.net.mp_received_most, 3);
	});
}

/// A received message's head given its sender, its buffer's handle and its
/// sender's context. A short packet never gets a buffer.
#[test]
fn received_heads_take_the_sender() {
	with_cx(|cx| {
		cx.ui.net.mp_host_id = 7;
		cx.ui
			.net
			.session
			.contexts
			.insert(7, u32::from_le_bytes(*b"Bob\0"));
		<UiCx<'_> as civ3_net::Listener>::event(
			cx,
			civ3_net::Event::Received(7, vec![0x34, 0, 0, 0, 0x1c]),
		);
		assert!(message_next(cx, 0).is_none());
		let mut bytes = vec![0; 0x34];
		bytes[..5].copy_from_slice(&[0x34, 0, 0, 0, 0x1c]);
		super::on_receive(cx, 7, bytes[..0x30].to_vec());
		assert!(message_next(cx, 0).is_none());
		super::on_receive(cx, 7, bytes);
		let m = message_next(cx, 0).unwrap();
		assert_eq!(m.len(), 0x34);
		assert_eq!(&m[0..5], &[0x34, 0, 0, 0, 0x1c]);
		assert_eq!(u32::from_le_bytes(m[0x1c..0x20].try_into().unwrap()), 7);
		assert_eq!(u32::from_le_bytes(m[0x20..0x24].try_into().unwrap()), 1);
		assert_eq!(&m[0x24..0x28], b"Bob\0");
		assert_eq!(cx.ui.net.session.next_buffer, 2);
		// Not started, the layer gives nothing back.
		assert_eq!(
			crate::net::layer::free_message(cx, &m),
			crate::net::layer::hr::UNINITIALIZED
		);
		cx.ui.net.session.started = true;
		assert_eq!(crate::net::layer::free_message(cx, &m), 0);
		assert_eq!(
			crate::net::layer::free_message(cx, &m),
			crate::net::layer::hr::INVALID_HANDLE
		);
	});
}

/// The setup's slots: the first free one filled; a name of 0x104 bytes puts
/// its NUL on the next slot's name, past the last on the low byte of the
/// first word.
#[test]
fn slots_fill_the_first_free() {
	with_cx(|cx| {
		slot_add(cx, b"Ann", 5, 1);
		slot_add(cx, b"Bea\0junk", 6, 2);
		let net = &cx.ui.net;
		assert_eq!(net.mp_slot_names[0].view(), b"Ann");
		assert_eq!(net.mp_slot_names[1].view(), b"Bea");
		assert_eq!((net.mp_slot_words[0][1], net.mp_slot_words[1][1]), (6, 2));
		for k in 2..8 {
			slot_add(cx, &[b'x'; 0x104], 0x100 + k, 0);
		}
		// The last slot's name's NUL on the first word's low byte, which
		// frees the first slot, whose id was 5.
		assert_eq!(cx.ui.net.mp_slot_words[0][0], 0);
		slot_add(cx, b"Cy", 9, 3);
		let net = &cx.ui.net;
		assert_eq!(net.mp_slot_names[0].view(), b"Cy");
		assert_eq!((net.mp_slot_words[0][0], net.mp_slot_words[1][0]), (9, 3));
		// All eight hold an id: none added.
		slot_add(cx, b"Di", 10, 4);
		assert!(!cx.ui.net.mp_slot_names.iter().any(|n| n.view() == b"Di"));
	});
}

/// A remark group already known is not added again; a new one is, its
/// enabled groups read again from the command line.
#[test]
fn remark_groups_are_added_once() {
	with_cx(|cx| {
		let count = cx.gs.remark_group_count;
		let group = cx.ui.net.mp_remark_group;
		remark_group_add(cx.gs, group);
		assert_eq!(cx.gs.remark_group_count, count + 1);
		remark_group_add(cx.gs, group);
		assert_eq!(cx.gs.remark_group_count, count + 1);
		assert_eq!(
			cx.gs.remark_group_names[count as usize].map(|n| n.address),
			Some(group.address)
		);
	});
}

/// The hosts found: an answer of another size marks the entry to expire
/// and adds another after it; an entry is found by its place.
#[test]
fn hosts_found_by_their_instance() {
	with_cx(|cx| {
		let description = civ3_net::Description {
			instance: [7; 16],
			name: b"Game".to_vec(),
			..civ3_net::Description::default()
		};
		let found = |reply: Vec<u8>| civ3_net::Event::HostFound {
			description: description.clone(),
			host: civ3_net::Address {
				host: String::from("10.0.0.2"),
				port: 2302,
			},
			round_trip_ms: 12,
			reply,
		};
		<UiCx<'_> as civ3_net::Listener>::event(cx, found(vec![1, 2]));
		<UiCx<'_> as civ3_net::Listener>::event(cx, found(vec![3, 4]));
		assert_eq!(cx.ui.net.mp_hosts.size, 1);
		assert_eq!(crate::net::layer_state::host_reply(cx, 0), Some(vec![3, 4]));
		<UiCx<'_> as civ3_net::Listener>::event(cx, found(vec![5]));
		assert_eq!(cx.ui.net.mp_hosts.size, 2);
		assert_eq!(cx.ui.net.mp_hosts.entries[0].found_at, 0);
		assert_eq!(crate::net::layer_state::host_reply(cx, 1), Some(vec![5]));
		assert_eq!(crate::net::layer_state::host_round_trip(cx, 1), 12);
		assert_eq!(crate::net::layer_state::host_reply(cx, 2), None);
		assert_eq!(cx.ui.net.mp_hosts.entries[1].name.view(), b"Game");
	});
}

#[test]
fn only_the_host_at_receipt_can_request_a_save() {
	use crate::net::messages::SaveGameMessage;
	with_cx(|cx| {
		cx.ui.net.mp_host_id = 11;
		let mut save = SaveGameMessage::default();
		save.head.size = SaveGameMessage::size();
		save.head.kind = MessageKind::SaveGame as u32;
		save.head.from = 1;
		save.head.peer_id = 11;
		save.name.assign(b"Campaign.SAV");
		super::on_receive(cx, 22, save.to_bytes());
		cx.ui.net.mp_host_id = 22;
		assert!(message_next(cx, 0).is_none());
		super::on_receive(cx, 22, save.to_bytes());
		assert!(message_next(cx, 0).is_some());
	});
}

#[test]
fn peers_can_only_speak_for_their_own_player() {
	with_cx(|cx| {
		cx.ui.net.mp_host_id = 11;
		cx.ui.net.mp_local_id = 11;
		cx.ui.net.record_mut(1).id = 11;
		cx.ui.net.record_mut(2).id = 22;
		let mut m = TurnDoneMessage::default();
		m.head.size = TurnDoneMessage::size();
		m.head.from = 2;
		m.player = 1;
		use MessageKind::*;
		for kind in [
			SetupRecords,
			Resynch,
			TurnBegin,
			SetupLeave,
			DropPlayer,
			EliminatePlayer,
			EndTurn,
			TurnDone,
		] {
			m.head.kind = kind as u32;
			assert!(!super::accepts_message(cx, 22, &m.to_bytes()), "{kind:?}");
		}
		m.player = 2;
		m.head.from = 1;
		super::on_receive(cx, 22, m.to_bytes());
		assert!(message_next(cx, 0).is_none());
		m.head.from = 2;
		super::on_receive(cx, 22, m.to_bytes());
		assert!(message_next(cx, 0).is_some());

		let mut setup = super::SetupPlayerMessage {
			head: m.head,
			..super::SetupPlayerMessage::default()
		};
		setup.head.kind = SetupPlayer as u32;
		setup.head.size = super::SetupPlayerMessage::size();
		setup.record.kind = civ3_game::net::mp_player::REMOTE;
		setup.record.id = 22;
		setup.record.slot = 1;
		assert!(!super::accepts_message(cx, 22, &setup.to_bytes()));
		setup.record.slot = 2;
		assert!(super::accepts_message(cx, 22, &setup.to_bytes()));
		setup.record.id = 11;
		assert!(!super::accepts_message(cx, 22, &setup.to_bytes()));
	});
}

#[test]
fn future_commands_cannot_accumulate_across_polls() {
	with_cx(|cx| {
		cx.ui.net.session.started = true;
		cx.ui.net.mp_host_id = 11;
		cx.ui.net.record_mut(2).id = 22;
		cx.gs.multiplayer_state = civ3_game::net::multiplayer::LayerState::LayerHost;
		cx.gs.mp_peer.fighting = 1;
		let mut m = crate::net::messages::TaxChangeMessage::default();
		m.head.size = crate::net::messages::TaxChangeMessage::size();
		m.head.kind = MessageKind::TaxChange as u32;
		m.head.from = 2;
		m.player = 2;
		for due in (1..=civ3_net::MAX_QUEUED_MESSAGES + 1).rev() {
			m.head.due_turn_slice = due as u32;
			super::on_receive(cx, 22, m.to_bytes());
			crate::net::poll::do_peer_tasks(cx);
		}
		assert_eq!(
			cx.gs.mp_peer.queue.nodes.len(),
			civ3_net::MAX_QUEUED_MESSAGES
		);
		assert!(cx.ui.net.session.buffers.is_empty());
	});
}
