//! The network game's messages of the diplomacy screen's clicks
//! (`crate::diplomacy_click`).

use civ3_game::net::message::{MessageHead, MessageKind, guaranteed, head_size, to_all, to_self};

use crate::state::UiCx;

/// A message of `kind` made in the original's frame, with its fields after
/// its head: its head and its body.
fn make(cx: &mut UiCx<'_>, head: &mut MessageHead, kind: MessageKind, fields: &[i32]) -> Vec<u8> {
	crate::net::message::make(
		cx,
		head,
		kind,
		head_size + 4 * fields.len() as u32,
		0,
		to_all,
	);
	fields
		.iter()
		.flat_map(|field| field.to_le_bytes())
		.collect()
}

/// The message made and sent to the machine of `other`, then made anew and
/// sent to this machine itself, whatever the game's steps.
fn send_both(cx: &mut UiCx<'_>, kind: MessageKind, fields: &[i32], other: i32) {
	let mut head = MessageHead::default();
	let body = make(cx, &mut head, kind, fields);
	let machine = cx.ui.net.machine_of(other);
	crate::net::layer_state::message_send(cx, machine, &mut head, &body, guaranteed);
	let body = make(cx, &mut head, kind, fields);
	crate::net::layer_state::message_send(cx, to_self, &mut head, &body, guaranteed);
}

/// (0x00472940, mp_send_accept_deal) The deal with `other` accepted
/// (message 0x23).
pub fn mp_send_accept_deal(cx: &mut UiCx<'_>, other: i32) {
	send_both(cx, MessageKind::accept_deal, &[other], other);
}

/// (0x004729c0, mp_send_offer) A change of the player's offers to `other`
/// (message 0x24): an offer put on the table (0, index -1), taken off (1,
/// its index there), or the table cleared (2).
pub fn mp_send_offer(
	cx: &mut UiCx<'_>,
	other: i32,
	kind: i32,
	id: i32,
	amount: i32,
	change: i32,
	index: i32,
) {
	send_both(
		cx,
		MessageKind::offer,
		&[other, index, kind, id, amount, change],
		other,
	);
}

/// (0x00473dd0, mp_send_bounce_trespassers) `whose` units sent out of
/// `from`'s territory (message 0x39), to every player as the senders send.
pub fn mp_send_bounce_trespassers(cx: &mut UiCx<'_>, whose: i32, from: i32) {
	let mut head = MessageHead::default();
	let body = make(
		cx,
		&mut head,
		MessageKind::bounce_trespassers,
		&[whose, from],
	);
	if cx.gs.mp_object.started()
		|| crate::net::poll::sent_kind_before_start(MessageKind::bounce_trespassers as u32)
	{
		crate::net::layer_state::message_send(cx, to_all, &mut head, &body, guaranteed);
	}
}
