//! The network layer's own state that the game reads (`net::layer`): the
//! queue of received messages that the poll takes from, the hosts that a
//! search found, which the lobby lists, the setup's slots of players
//! gone, the sends' addressing, the static initialisers and their exit
//! destructors, the layer's debug remarks and voice, which is never
//! ready.

use civ3_base::crt::format::Arg;
use civ3_base::literals::{Text, source as literals};
use civ3_base::string;
use civ3_game::game_statics::{command_line, print_group, remark_parse_command_line};
use civ3_game::net::message::{MessageHead, to_all, to_host, to_self};
use civ3_game::net::multiplayer::{LayerState, is_multiplayer, is_multiplayer_host};
use civ3_game::object_lifetimes::save_load;
use civ3_game::remarks::print_remark;
use civ3_game::state::GameState;
use civ3_game::state::game::print_main_remark;

use crate::engine::window::window_statics::{ExitDestroyer, at_exit};
use crate::net::layer::{self, HostEntry, PlayerId, forget, host_kept_intervals, hr};
use crate::net::mp_setup;
use crate::state::UiCx;

string!(str_mp_enum_host = b"NetGetEnumHost[%d] @ %p");
string!(str_mp_queue_size = b"MessageQ.size() = %d");
string!(str_mp_received = b"NetMsg[%d] from %d(%.4s), size %d");
string!(str_remark_too_many_groups = b"Remark Group List *** FULL ***");

/// The setup's slots: a name of 0x104 bytes each, and two words each, the
/// id and the word after it (`mp_slot_words`).
const slots: u32 = mp_setup::slots;

// ---------------------------------------------------------------- the remarks

/// The layer's remark (0x00499900) passes the remarks' printer (0x0058ab60)
/// its group, NetWork, before the level: none where the remarks are off
/// (`remarks_on`), nor one of a level above 0 while no group is on
/// (`remark_groups_enabled`), which the printer would refuse too. The
/// original keeps its return address in a static of its own while the
/// printer runs, which nothing else reads. Whether the remarks print one
/// of `level`.
pub fn remark_on(cx: &mut UiCx<'_>, level: u32) -> bool {
	let gs = &mut *cx.gs;
	if gs.remarks_on == 0 {
		return false;
	}
	if level != 0 && gs.remark_groups_enabled == 0 {
		return false;
	}
	print_remark(gs, cx.ui.net.mp_remark_group, level as i32, None, &[]) != 0
}

/// The remark printed with its arguments.
pub fn remark(cx: &mut UiCx<'_>, level: u32, format: &[u8], args: &[Arg<'_>]) {
	let gs = &mut *cx.gs;
	if gs.remarks_on == 0 {
		return;
	}
	if level != 0 && gs.remark_groups_enabled == 0 {
		return;
	}
	let group = cx.ui.net.mp_remark_group;
	print_group(gs, group, level as i32, Some(format), args);
}

/// (0x0058aad0, remark_group_add) The debug remarks' group `name` added
/// where it is not one already, by its address, then the command line's /R
/// switches read again; 0.
pub fn remark_group_add(gs: &mut GameState, name: Text) -> u32 {
	let count = gs.remark_group_count;
	let mut k = 0u32;
	while k < count
		&& !gs.remark_group_names[k as usize].is_some_and(|known| known.address == name.address)
	{
		k += 1;
	}
	if k < count {
		if k > 0 {
			return 0;
		}
	} else if count >= 0x20 {
		print_main_remark(gs, 0, Some(str_remark_too_many_groups.get()), &[]);
	} else {
		gs.remark_group_names[count as usize] = Some(name);
		gs.remark_group_count = count + 1;
	}
	gs.remark_groups_enabled = 0;
	remark_parse_command_line(gs, &command_line());
	print_main_remark(
		gs,
		1,
		Some(literals::str_adding_remark_group.get()),
		&[Arg::Int(k), Arg::Text(Some(name.get()))],
	);
	0
}

// ---------------------------------------------------------------- the setup's slots and the records

/// (0x0047b300, mp_slot_add) The first free of the setup's eight slots
/// (`mp_slot_names` and the two words of `mp_slot_words`) given `name`, the
/// player's id `id` and `word`: a departed player's (the handler's destroy,
/// 0x0049bbd3, with DirectPlay's reason), or a joining one's. None where
/// all eight hold an id.
pub fn slot_add(cx: &mut UiCx<'_>, name: &[u8], id: PlayerId, word: u32) {
	for k in 0..slots {
		if cx.ui.net.mp_slot_words[0][k as usize] != 0 {
			continue;
		}
		crate::net::state::slot_name_set(&mut cx.ui.net, k, civ3_base::text::until_nul(name));
		cx.ui.net.mp_slot_words[0][k as usize] = id;
		cx.ui.net.mp_slot_words[1][k as usize] = word;
		return;
	}
}

/// (0x00495ab0, mp_local_player_slot) This machine's record
/// (`mp_player::local_slot`): the screen player's where the network object
/// finds no machine's (`MpObject::unknown_1c`), else the first of 1 to 8
/// whose id is this machine's, or 0. The original calls the layer's getter
/// of this machine's id for each record (0x00495ad1), which only reads it.
pub fn local_player_slot(cx: &mut UiCx<'_>) -> i32 {
	crate::net::state::local_slot(cx.gs, cx.ui)
}

/// (0x0049a340, mp_layer_local_id) `mp_local_id`.
pub fn layer_local_id(cx: &UiCx<'_>) -> PlayerId {
	cx.ui.net.mp_local_id
}

/// (0x0047b530, mp_layer_is_multiplayer) and (0x0047b550,
/// mp_layer_is_host): the network interface's jumps to is_multiplayer and
/// is_multiplayer_host.
pub fn layer_is_multiplayer(gs: &GameState) -> u8 {
	u8::from(is_multiplayer(gs))
}

pub fn layer_is_host(gs: &GameState) -> u8 {
	u8::from(is_multiplayer_host(gs))
}

// ---------------------------------------------------------------- the sends

/// (0x0047b490, mp_message_send) The message, its head and its body (the
/// bytes past the head that its size counts), sent to `to`
/// (`net::message::to_all`, `to_host`, `to_self` or a record 1 to 8) with
/// `flags`: its head's sender, destination and addressee set, then the
/// layer's send. The original's HRESULT, which no caller reads, is not
/// kept.
pub fn message_send(cx: &mut UiCx<'_>, to: i32, head: &mut MessageHead, body: &[u8], flags: u32) {
	head.from = local_player_slot(cx);
	head.to = to;
	head.send_flags = flags;
	let net = &cx.ui.net;
	head.to_id = match to {
		to_all => 0,
		to_host => net.mp_host_id,
		to_self => net.mp_local_id,
		// A record of the setup's (1 to 8), which every sender passes; one
		// past the records another machine's message cannot name.
		_ => net
			.mp_player_record_base
			.get(to as u32 as usize)
			.map_or(0, |record| record.id),
	};
	layer::send(cx, head, body);
}

// ---------------------------------------------------------------- the queue of received messages

/// MSVC 6's deque<T*>::push_back (0x0049c640) of the received message, its
/// bytes head first (`MessageHead::push_received`).
pub fn push_received(cx: &mut UiCx<'_>, message: Vec<u8>) {
	let q = &mut cx.ui.net.mp_received;
	q.messages.push_back(message);
	q.size += 1;
}

/// MSVC 6's deque<T*>::pop_front, as the take (0x0049b16b) and mp_close
/// (0x00499a93) inline it: the queue's first element dropped, its block
/// freed where it was its last and the map where it was the queue's.
pub fn received_drop_front(cx: &mut UiCx<'_>) -> Option<Vec<u8>> {
	let q = &mut cx.ui.net.mp_received;
	q.size = q.size.wrapping_sub(1);
	q.messages.pop_front()
}

/// (0x0047b470, mp_message_next) The next message that came, taken from
/// the queue, or with `peek` a copy of it left in it; none where the queue
/// is empty (0x0049b100, inlined).
pub fn message_next(cx: &mut UiCx<'_>, peek: u8) -> Option<Vec<u8>> {
	let size = cx.ui.net.mp_received.size;
	if size == 0 {
		return None;
	}
	if size as i32 > cx.ui.net.mp_received_most as i32 {
		cx.ui.net.mp_received_most = size;
		remark(cx, 1, str_mp_queue_size.get(), &[Arg::Int(size)]);
	}
	let m = if peek == 0 {
		received_drop_front(cx)?
	} else {
		cx.ui.net.mp_received.messages.front()?.clone()
	};
	let net = &mut cx.ui.net;
	net.mp_messages_received = net.mp_messages_received.wrapping_add(1);
	let bytes: u32 = save_load(&m, 0x00);
	net.mp_bytes_received = net.mp_bytes_received.wrapping_add(bytes);
	let label = civ3_game::object_lifetimes::save_block(&m, 0x24, 4);
	remark(
		cx,
		3,
		str_mp_received.get(),
		&[
			Arg::Int(save_load(&m, 0x04)),
			Arg::Int(save_load(&m, 0x10)),
			Arg::Text(Some(&label)),
			Arg::Int(bytes),
		],
	);
	Some(m)
}

/// The static initialiser (0x0049b030): the deque made empty with an
/// allocator from its `push ecx` (0x0049b031), an empty class's byte that
/// nothing reads, which the rewrite makes 0; its destructor registered.
pub fn received_initialize(cx: &mut UiCx<'_>) -> u32 {
	let q = &mut cx.ui.net.mp_received;
	q.allocator = 0;
	q.messages.clear();
	q.size = 0;
	at_exit(cx, ExitDestroyer::received_destroy)
}

/// The deque's destructor (0x0049b060): every element dropped as the take
/// drops one, the blocks and the map freed with the last.
pub fn received_destroy(cx: &mut UiCx<'_>) {
	while cx.ui.net.mp_received.size != 0 {
		received_drop_front(cx);
	}
}

// ---------------------------------------------------------------- the hosts found

/// The hosts' entry `index` from the list's first, or none past the last
/// (0x0049b580's walk, which 0x0049b5f0 and 0x0049ae60 share), with the
/// layer's remark of it: its place in the list, whose entry the remark's
/// %p names by its place (the rewrite has no address for it), 0 for none.
pub fn host_at(cx: &mut UiCx<'_>, index: i32) -> Option<usize> {
	let entries = cx.ui.net.mp_hosts.entries.len();
	let at = usize::try_from(index).ok().filter(|&at| at < entries);
	let shown = at.map_or(0, |at| at as u32 + 1);
	remark(
		cx,
		1,
		str_mp_enum_host.get(),
		&[Arg::Int(index as u32), Arg::Int(shown)],
	);
	at
}

/// The hosts' entries freed and the list emptied (0x0049a6e0, 0x00499a14),
/// their addresses with them.
pub fn hosts_clear(cx: &mut UiCx<'_>) {
	let hosts = &mut cx.ui.net.mp_hosts;
	let count = hosts.entries.len() as u32;
	hosts.entries.clear();
	hosts.size = hosts.size.wrapping_sub(count);
}

/// (0x0049b4e0, mp_hosts_expire) The hosts found that last answered more
/// than three enumeration intervals ago dropped.
pub fn hosts_expire(cx: &mut UiCx<'_>) {
	let kept = host_kept_intervals.wrapping_mul(cx.ui.net.mp_enum_interval) as i32;
	let hosts = &mut cx.ui.net.mp_hosts;
	let mut k = 0;
	while k < hosts.entries.len() {
		let e = &mut hosts.entries[k];
		if civ3_core::timer::milliseconds().wrapping_sub(e.found_at) as i32 > kept {
			forget(e);
			hosts.entries.remove(k);
			hosts.size = hosts.size.wrapping_sub(1);
		} else {
			k += 1;
		}
	}
}

/// (0x0049b580, mp_host_reply) The `index`th host's answer, none past the
/// last.
pub fn host_reply(cx: &mut UiCx<'_>, index: i32) -> Option<Vec<u8>> {
	let at = host_at(cx, index)?;
	let entry: &HostEntry = &cx.ui.net.mp_hosts.entries[at];
	Some(entry.reply.clone())
}

/// (0x0049b5f0, mp_host_round_trip) Its round trip in ms, 0 past the last.
pub fn host_round_trip(cx: &mut UiCx<'_>, index: i32) -> u32 {
	host_at(cx, index).map_or(0, |at| cx.ui.net.mp_hosts.entries[at].round_trip)
}

/// (0x0049b660, mp_set_search_reply) What a host answers a search with: the
/// bytes of `reply` (mp_session_describe's).
pub fn set_search_reply(cx: &mut UiCx<'_>, reply: Option<Vec<u8>>) {
	let size = reply.as_ref().map_or(0, |reply| reply.len() as u32);
	cx.ui.net.mp_search_reply = reply;
	cx.ui.net.mp_search_reply_size = size;
}

/// The static initialiser (0x0049b440): the list's sentinel, a node of its
/// own before and after it, its allocator a byte of the initialiser's frame
/// that nothing set (0x0049b441), which the rewrite makes 0; its destructor
/// registered.
pub fn hosts_initialize(cx: &mut UiCx<'_>) -> u32 {
	let hosts = &mut cx.ui.net.mp_hosts;
	hosts.allocator = 0;
	hosts.entries.clear();
	hosts.size = 0;
	at_exit(cx, ExitDestroyer::hosts_destroy)
}

/// The list's destructor (0x0049b480): its nodes freed, not their entries,
/// then its sentinel.
pub fn hosts_destroy(cx: &mut UiCx<'_>) {
	let hosts = &mut cx.ui.net.mp_hosts;
	hosts.entries.clear();
	hosts.size = 0;
}

// ---------------------------------------------------------------- the static initialisers

/// The layer's statics (0x0047b510, which jumps to 0x00499830): the session
/// none, the ids none, the counts of messages none, the layer's start now,
/// and no answer to searches. The original also clears its statics of
/// DirectPlay's objects and buffers, which the rewrite has none of.
pub fn layer_initialize(cx: &mut UiCx<'_>) {
	cx.gs.multiplayer_state = LayerState::layer_none;
	let net = &mut cx.ui.net;
	net.mp_host_id = 0;
	net.mp_local_id = 0;
	net.mp_messages_received = 0;
	net.mp_bytes_received = 0;
	net.mp_messages_sent = 0;
	net.mp_bytes_sent = 0;
	let now = civ3_core::timer::milliseconds();
	net.mp_search_reply = None;
	net.mp_search_reply_size = 0;
	net.mp_layer_started = now;
}

/// The layer's group of debug remarks, NetWork (0x00499810), added; its
/// result lands where the layer's remark keeps its return address.
pub fn layer_log_initialize(cx: &mut UiCx<'_>) -> u32 {
	let group = cx.ui.net.mp_remark_group;
	let r = remark_group_add(cx.gs, group);
	cx.ui.net.mp_remark_return_address = r;
	r
}

// ---------------------------------------------------------------- voice

/// (0x0049bcf0, voice_transmit_stop) The voice chat's transmission ended:
/// voice is never ready.
pub fn voice_transmit_stop() -> u32 {
	hr::voice_not_initialized
}

/// (0x0049bda0, voice_transmit_start) The voice's transmission started:
/// voice is never ready.
pub fn voice_transmit_start() -> u32 {
	hr::voice_not_initialized
}
