//! A network message's head made (`civ3_game::net::message`), and the
//! head's bytes as the message carries them.

use civ3_game::net::message::{HEAD_SIZE, MessageHead, MessageKind};
use civ3_game::object_lifetimes::save_load;

use crate::state::UiCx;

/// (0x0049aff0 and 0x0046f640, MessageHead::make) A message's head made:
/// its size (the head's alone for 0), kind, flags and destination, and the
/// step it is due at and the time into the step.
pub fn make(
	cx: &mut UiCx<'_>,
	head: &mut MessageHead,
	kind: MessageKind,
	size: u32,
	flags: u32,
	to: i32,
) {
	// The layer's part (0x0049aff0): the size, 0 taken for 0x28 there and
	// then for the head alone here (0x0047b443); the dwords that
	// mp_message_send and the layer's send fill are left.
	head.size = if size != 0 { size } else { HEAD_SIZE };
	head.kind = kind as u32;
	head.send_flags = flags;
	head.to = to;
	head.from = 0;
	head.to_id = 0;
	head.buffer = 0;
	head.label = 0;
	// The network object's (0x0046f640, 0x0046f650, on mp_object).
	let mp = &cx.gs.mp_object;
	head.due_step = (mp.step as u32).wrapping_add(2);
	head.time = civ3_core::timer::milliseconds().wrapping_sub(mp.step_began);
}

/// A message's head in the original's layout: its twelve dwords.
pub fn head_bytes(head: &MessageHead) -> [u8; HEAD_SIZE as usize] {
	let words = [
		head.size,
		head.kind,
		head.send_flags,
		head.to as u32,
		head.from as u32,
		head.sequence,
		head.sent_at,
		head.to_id,
		head.buffer,
		head.label,
		head.due_step,
		head.time,
	];
	let mut bytes = [0u8; HEAD_SIZE as usize];
	for (k, word) in words.iter().enumerate() {
		bytes[4 * k..4 * k + 4].copy_from_slice(&word.to_le_bytes());
	}
	bytes
}

/// The head of a message's bytes, zeros past them: another machine's
/// message may be shorter than its head.
pub fn read_head(m: &[u8]) -> MessageHead {
	MessageHead {
		size: save_load(m, 0x00),
		kind: save_load(m, 0x04),
		send_flags: save_load(m, 0x08),
		to: save_load(m, 0x0c),
		from: save_load(m, 0x10),
		sequence: save_load(m, 0x14),
		sent_at: save_load(m, 0x18),
		to_id: save_load(m, 0x1c),
		buffer: save_load(m, 0x20),
		label: save_load(m, 0x24),
		due_step: save_load(m, 0x28),
		time: save_load(m, 0x2c),
	}
}

#[cfg(test)]
mod tests {
	use super::*;

	#[test]
	fn head_round_trip() {
		let head = MessageHead {
			size: 0x3c,
			kind: 0x1c,
			send_flags: 8,
			to: -1,
			from: 2,
			sequence: 7,
			sent_at: 0x1234,
			to_id: 0xdead,
			buffer: 3,
			label: u32::from_le_bytes(*b"Bob\0"),
			due_step: 12,
			time: 99,
		};
		let bytes = head_bytes(&head);
		assert_eq!(&bytes[0x0c..0x10], &(-1i32).to_le_bytes());
		assert_eq!(&bytes[0x24..0x28], b"Bob\0");
		assert_eq!(read_head(&bytes), head);
		// A short message's head reads zeros past its bytes.
		let short = read_head(&bytes[..6]);
		assert_eq!(short.size, 0x3c);
		assert_eq!(short.kind, 0x1c);
		assert_eq!(short.send_flags, 0);
	}
}
