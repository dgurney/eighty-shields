// The network game's poll and its per-step work (civ3/include/civ3/net/poll.h).
//
// The messages these functions make are made in their frames, where the
// original's `sub esp` puts them (net::make_in_frame), and their calls go
// below them.

#include "civ3/net/poll.h"

#include "civ3/crt/runtime.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/senders.h"
#include "civ3/net/session.h"
#include "civ3/net/session_messages.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/popup.h"
#include "platform/process.h"
#include "platform/timer.h"

CIV3_HAND_WRITTEN(is_multiplayer);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(units_set_animations);
CIV3_HAND_WRITTEN(pump_messages_step);
CIV3_HAND_WRITTEN(window_shown);
CIV3_RECOMPILED(mp_layer_receive);
CIV3_RECOMPILED(mp_message_receive);
CIV3_RECOMPILED(mp_message_free);
CIV3_RECOMPILED(mp_play_animations);
CIV3_RECOMPILED(mp_city_events);
CIV3_RECOMPILED(mp_hold_meetings);
CIV3_RECOMPILED(mp_open_pending_diplomacy);
CIV3_RECOMPILED(mp_wait_dialog_build);
CIV3_HAND_WRITTEN(window_open);
CIV3_RECOMPILED(mp_check_draws);
CIV3_RECOMPILED(mp_audience_received);
CIV3_RECOMPILED(mp_audience_reply_received);
CIV3_RECOMPILED(mp_pause_received);
CIV3_RECOMPILED(message_log_add_chat);
CIV3_RECOMPILED(mp_fight);
CIV3_RECOMPILED(mp_handle_message);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

int32_t game_type(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::mp_game_type)); }
int32_t machine_count(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::mp_machine_count)); }
int32_t turn_timer(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::mp_turn_timer)); }
int32_t screen_player(const rc::Cpu& c) { return static_cast<int32_t>(rc::rd32(c.mem, globals::screen_player)); }

bool multiplayer(rc::Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer)) != 0; }
bool host(rc::Cpu& c) { return static_cast<uint8_t>(civ3::call(c, civ3_is_multiplayer_host)) != 0; }

// Whether the player of the index (0 to 31) is played by a person: its id's
// bit of the game's human players.
bool human(const rc::Cpu& c, int32_t player_index) {
	const int32_t id = civ3::player(c, u32(player_index)).id();
	return (the_game(c).human_players() >> (u32(id) & 31) & 1) != 0;
}

// The slot (1 to 8) of the machine that plays the player (mp_slot_of_player,
// on the network object), `depth` below the entry esp.
int32_t slot_of(rc::Cpu& c, uint32_t depth, int32_t player) {
	return static_cast<int32_t>(method_at(c, depth, civ3_mp_slot_of_player, globals::mp_object, {u32(player)}));
}

// Whether a machine plays the record (1 to 8): its DirectPlay id, before it.
bool machine_at(const rc::Cpu& c, int32_t slot) {
	return rc::rd32(c.mem, globals::mp_player_records + u32(slot) * 0x63c - 4) != 0;
}

// The host's poll's messages sit 0x34 below its entry esp (0x00467e18).
constexpr uint32_t host_frame = 0x34;

// The step's message (kind 0x0c, a head alone) to every player, made where
// the host's poll makes it.
void send_step_to_all(rc::Cpu& c) {
	const MessageHead m(c, c.esp - host_frame);
	direct_at<message_make>(c, host_frame, m, MessageKind::step, head_size, 0u, int32_t{to_all});
	call_at(c, host_frame, civ3_mp_message_send, {u32(to_all), m.addr, guaranteed});
}

// The steps' interval of the rules' times (biq::GameSetup's mp_base_time,
// mp_unit_time and mp_city_time) for the most idle units and cities of a
// player: doubled where the setup's timer is 0 and three quarters where it
// is 2, then doubled again, and halved in a PBEM game (kind 2).
int32_t interval_of(const rc::Cpu& c, MpObject mp) {
	const biq::GameSetup rules = the_scenario(c).game_setup();
	int32_t v = rules.mp_base_time() + rules.mp_unit_time() * mp.most_idle_units() +
	            rules.mp_city_time() * mp.most_cities();
	if (turn_timer(c) == 0) v *= 2;
	else if (turn_timer(c) == 2) v = v / 4 * 3;
	v *= 2;
	if (game_type(c) == 2) v /= 2;
	return v;
}

// The animator's moves played (0x00468051..0x0046806f): the units' animations
// set, then the animator's end of its moves, its units collected and run.
void play_moves(rc::Cpu& c) {
	call(c, civ3_units_set_animations);
	const Animator animator = the_animator(c);
	direct<ui::animator_end_moves>(c, animator);
	direct<ui::animator_collect_units>(c, animator);
	direct<ui::animator_run>(c, animator);
}

// The step's end: its clock begins again, the step and the steps since the
// reset move on, and its battles are to be fought.
void end_step(rc::Cpu& c, MpObject self) {
	self.step_began() = platform::timer::milliseconds(c);
	self.step() += 1;
	self.steps_since_reset() += 1;
	self.fought() = 0;
}

// The setup's flag of a joined slot, by slot, after its words
// (globals::mp_slot_words' second half, 0x00468fe6).
constexpr uint32_t slot_joined = 0x20;

// The player that the wait dialog waits for, -1 for every one (0x0047db00).
constexpr uint32_t wait_dialog_player = 0xccc;

// The game poll's messages sit 0x3c below its entry esp (0x00468d96).
constexpr uint32_t poll_frame = sizeof(GoReplyMessage::Layout);

bool paused(const rc::Cpu& c) { return Field<uint8_t>(c.mem, globals::mp_paused) != 0; }
bool waiting(const rc::Cpu& c) { return Field<uint8_t>(c.mem, globals::mp_waiting) != 0; }
bool game_ending(const rc::Cpu& c) { return Field<uint8_t>(c.mem, globals::game_end_running) != 0; }

// The dialog that waits for a machine that has not replied (0x0047db00),
// shown, and closed.
bool wait_dialog_shown(rc::Cpu& c) { return call_method(c, civ3_window_shown, globals::mp_wait_dialog) != 0; }
void close_wait_dialog(rc::Cpu& c) { direct<wait_dialog_close>(c, globals::mp_wait_dialog); }

// This machine's go reply of the step, `step`, made where the poll makes its
// messages and sent to every player as mp_send_to_all sends it (inlined).
void send_go_reply(rc::Cpu& c, MpObject self) {
	const int32_t player = screen_player(c), step = self.step();
	const GoReplyMessage m(c, c.esp - poll_frame);
	direct_at<message_make>(c, poll_frame, m.head(), m.kind, poll_frame, 0u, int32_t{to_all});
	m.player() = player;
	m.step() = step;
	m.draw() = direct_at<random::draw>(c, poll_frame, the_game(c).random(), 0x400u) & 0xffff;
	send_to_all(c, poll_frame, self, m.head());
}

// The turn's end of the screen player, to the host (0x00469328).
void send_turn_end(rc::Cpu& c, MpObject self) {
	self.turn_begun() = 0;
	const int32_t player = screen_player(c);
	const EndTurnMessage m(c, c.esp - poll_frame);
	direct_at<message_make>(c, poll_frame, m.head(), m.kind, u32(sizeof(EndTurnMessage::Layout)), 0u, int32_t{to_all});
	m.player() = player;
	call_at(c, poll_frame, civ3_mp_message_send, {u32(to_host), m.addr, guaranteed});
	self.end_turn_step() = self.step();
}

// A client's go (kind 9): the game runs, its step's clock starts, its go
// reply goes out, and the step begins as the host's (host_go) does.
void client_go(rc::Cpu& c, MpObject self) {
	self.running() = 1;
	self.go_at() = platform::timer::milliseconds(c);
	self.step_began() = platform::timer::milliseconds(c);
	if (!waiting(c)) send_go_reply(c, self);
	self.clock_started() = platform::timer::milliseconds(c);
	if (self.step() < 2) method_at(c, poll_frame, civ3_mp_send_step, self.addr, {0});
	if (game_type(c) == 2) {
		direct_at<queue_clear>(c, poll_frame, self.queue());
		direct_at<send_world>(c, poll_frame, self);
	} else if (self.queue().head().get()) {
		direct_at<queue_clear>(c, poll_frame, self.queue());
	}
	direct_at<weigh_players>(c, poll_frame, self);
	int32_t interval = interval_of(c, self);
	self.interval() = interval;
	if (turn_timer(c) == -1) interval = -1;
	self.progress_to() = self.step() + interval * 2;
	play_moves(c);
	self.step() += 1;
}

// A go's reply (kind 10): the player's reply of its step marked with the
// time it came, its draw checked against the step's, and on the host its
// latency answered.
void go_reply_received(rc::Cpu& c, MpObject self, GoReplyMessage m) {
	const uint32_t at = u32((m.step() % 100) * 9 + m.player());
	Field<uint8_t>(c.mem, self.go_replied().addr + at) = 1;
	const uint32_t at_time = u32(m.player() + (m.step() % 100) * 9);
	Field<uint32_t>(c.mem, self.go_replied_at().addr + 4 * at_time) = platform::timer::milliseconds(c);
	if (!self.resynching())
		method_at(c, poll_frame, civ3_mp_check_draws, self.addr, {u32(m.step()), u32(m.draw()), u32(m.player())});
	if (host(c)) direct_at<send_latency>(c, poll_frame, self, m);
}

// The latency (kind 0x1d): its ms added to the steps' delay, kept within 50
// to 500 ms.
void latency_received(MpObject self, LatencyMessage m) {
	int32_t latency = self.latency() + m.ms();
	self.latency() = latency;
	if (latency >= 500) latency = 500;
	self.latency() = latency;
	if (latency <= 50) latency = 50;
	self.latency() = latency;
	self.latency_step() = self.step();
}

// The turn's begin (kind 0x13): MP_TURN_BEGIN shown.
void turn_begin_received(rc::Cpu& c, MpObject self) {
	self.turn_begun() = 1;
	const Popup form(c, direct_at<ui::get_popup_form>(c, poll_frame).addr);
	const uint32_t flags = the_game(c).preferences() >> 15 & 0x4000;
	direct_at<ui::popup_form_set_text>(c, poll_frame, form, gaddr<const char>(globals::script_path),
	                                   gaddr<const char>(globals::str_mp_turn_begin), -1, 0, flags, 0);
	direct_at<ui::popup_show>(c, poll_frame, form, 0, 0);
}

// A slot joined (kind 0x68): the name of the record's player copied into the
// setup's first free slot, with its id, and the layer's receive run; then a
// shown wait dialog closed.
void slot_joined_received(rc::Cpu& c, SlotJoinedMessage m) {
	const uint32_t record = globals::mp_player_records + u32(m.slot()) * 0x63c;
	const uint32_t id = rc::rd32(c.mem, record - 4);
	if (id) {
		for (uint32_t k = 0; k < 8; ++k) {
			if (rc::rd32(c.mem, globals::mp_slot_words + 4 * k)) continue;
			copy_str(c, globals::mp_slot_names + k * 0x104, record);
			rc::wr32(c.mem, globals::mp_slot_words + 4 * k, id);
			rc::wr32(c.mem, globals::mp_slot_words + slot_joined + 4 * k, 1);
			break;
		}
		call_at(c, poll_frame, civ3_mp_layer_receive);
	}
	if (wait_dialog_shown(c)) close_wait_dialog(c);
}

// The latency messages sit 0x38 below the latency's entry esp (0x0046ece1).
constexpr uint32_t latency_frame = sizeof(LatencyMessage::Layout);

// A latency of `ms` to `to`, or to every player as mp_send_to_all sends it
// (inlined) where `to` is none.
void send_latency_of(rc::Cpu& c, MpObject self, int32_t ms, const int32_t* to) {
	const LatencyMessage m(c, c.esp - latency_frame);
	direct_at<message_make>(c, latency_frame, m.head(), m.kind, latency_frame, 0u, int32_t{to_all});
	m.ms() = ms;
	m.unknown_34() = -1;
	if (to) call_at(c, latency_frame, civ3_mp_message_send, {u32(*to), m.addr, guaranteed});
	else send_to_all(c, latency_frame, self, m.head());
}

// The step of this machine's latest go reply that has come, searching back
// from five steps on through the hundred kept, or -1: the original adds the
// step's hundreds to its index modulo 100 (0x0046ed1e), not their steps.
int32_t latest_reply(const rc::Cpu& c, MpObject self) {
	const int32_t step = self.step(), player = screen_player(c);
	const int32_t from = (step + 5) % 100, to = (step + 6) % 100;
	for (int32_t i = from; i != to;) {
		if (Field<uint8_t>(c.mem, self.go_replied().addr + u32(i * 9 + player))) return step / 100 + i;
		if (i == 0) i = 100;
		i = (i - 1) % 100;
	}
	return -1;
}

} // namespace

void send_latency(rc::Cpu& c, MpObject self, GoReplyMessage reply) {
	if (reply.player() != screen_player(c) && latest_reply(c, self) != -1) {
		const int32_t to = reply.player();
		if (reply.step() > latest_reply(c, self)) {
			// The other machine is ahead: it waits 10 ms more where the steps'
			// delay is at its least, else every machine 10 ms less and it 20.
			if (self.latency() <= 50) {
				send_latency_of(c, self, 10, &to);
			} else {
				send_latency_of(c, self, -10, nullptr);
				self.latency_step() = self.step();
				send_latency_of(c, self, 20, &to);
			}
			self.latency_step() = self.step();
		} else if (reply.step() < latest_reply(c, self)) {
			// It is behind: every machine 10 ms less, this one 10 more.
			const int32_t self_to = to_self;
			send_latency_of(c, self, -10, nullptr);
			send_latency_of(c, self, 10, &self_to);
			self.latency_step() = self.step();
		}
	}
	if (self.latency() > 50 && self.step() - self.latency_step() > 8) {
		send_latency_of(c, self, -10, nullptr);
		self.latency_step() = self.step();
	}
}

bool check_replies(rc::Cpu& c, MpObject self) {
	const auto record = [&](int32_t k) { return globals::mp_player_records + u32(k) * 0x63c; };
	const auto id_of = [&](int32_t k) { return rc::rd32(c.mem, record(k) - 4); };
	const auto replied = [&](int32_t at) { return Field<uint8_t>(c.mem, self.go_replied().addr + u32(at)) != 0; };
	const int32_t before = (self.step() + 98) % 100;
	int32_t missing = 0, came = 0;
	for (int32_t k = 1; k <= 8; ++k)
		if (!replied(before * 9 + k) && id_of(k)) ++missing;
	for (int32_t slot = 1; slot <= 8; ++slot) {
		int32_t k = 1;
		// The record of the slot [what: its dword at 0x61c, which the
		// setup's records hold].
		while (k <= 8 && !(static_cast<int32_t>(rc::rd32(c.mem, record(k) + 0x61c)) == slot && id_of(k))) ++k;
		if (k > 8) continue;
		const int32_t player = static_cast<int32_t>(rc::rd32(c.mem, record(k) + 0x62c));
		if (player == -1) continue;
		if (replied(((self.step() + 98) % 100) * 9 + player)) {
			Field<uint8_t>(c.mem, self.dropped().addr + u32(slot)) = 0;
			++came;
			continue;
		}
		if (!id_of(player) || waiting(c) || self.steps_since_reset() <= 4) continue;
		const auto silent = [&] {
			const uint32_t at = u32(player + ((self.step() + 97) % 100) * 9);
			return platform::timer::milliseconds(c) - rc::rd32(c.mem, self.go_replied_at().addr + 4 * at);
		};
		if (silent() <= 5000) continue;
		Field<uint8_t>(c.mem, self.dropped().addr + u32(player)) = 1;
		if (slot == screen_player(c)) continue;
		if (self.step() - self.progress_from() <= 2 && silent() <= 60000) continue;
		const uint32_t dialog = globals::mp_wait_dialog;
		const auto due = [&] { return self.step() - self.elimination_step() > 4; };
		if (missing > 1) {
			if (wait_dialog_shown(c) && static_cast<int32_t>(rc::rd32(c.mem, dialog + wait_dialog_player)) != -1 && due()) {
				close_wait_dialog(c);
				direct<wait_dialog_open>(c, dialog, -1);
			} else if (!wait_dialog_shown(c) && due()) {
				direct<wait_dialog_open>(c, dialog, -1);
			}
		} else if (!wait_dialog_shown(c) && due()) {
			direct<wait_dialog_open>(c, dialog, player);
		}
	}
	return came >= machine_count(c);
}

void wait_dialog_open(rc::Cpu& c, uint32_t self, int32_t player) {
	rc::wr32(c.mem, self + wait_dialog_player, u32(player));
	call_method(c, civ3_mp_wait_dialog_build, self);
	call_method(c, civ3_window_open, self, {0});
	call_virtual(c, self, 0x110, {0, 0, 0});
}

void wait_dialog_close(rc::Cpu& c, uint32_t self) {
	call_virtual(c, self, 0x08);
	// The original's tail jump.
	call_virtual(c, self, 0x114);
}

void game_poll(rc::Cpu& c, MpObject self) {
	if (rc::rd32(c.mem, globals::quit_game) || self.resynching()) return;
	for (MessageHead m(c, call(c, civ3_mp_message_receive, {0})); m; m = MessageHead(c, call(c, civ3_mp_message_receive, {0}))) {
		// A go reply not to this machine closes the wait dialog (mp_local_id,
		// 0x0049a340's, inlined).
		if (wait_dialog_shown(c) && m.kind() == MessageKind::go_reply &&
		    m.to_id() != rc::rd32(c.mem, globals::mp_local_id))
			close_wait_dialog(c);
		const MessageKind kind = m.kind();
		switch (kind) {
		case MessageKind::go:
			if (game_type(c) == 1) rc::wr32(c.mem, globals::mp_turn_player, 1);
			if (host(c)) direct_at<host_go>(c, poll_frame, the_mp_players(c));
			else client_go(c, self);
			break;
		case MessageKind::go_reply: go_reply_received(c, self, GoReplyMessage(c, m.addr)); break;
		case MessageKind::end_turn: direct_at<turn_end_received>(c, poll_frame, the_mp_players(c), m); break;
		case MessageKind::turn_begin: turn_begin_received(c, self); break;
		case MessageKind::latency: latency_received(self, LatencyMessage(c, m.addr)); break;
		case MessageKind::chat:
			method_at(c, poll_frame, civ3_message_log_add_chat, globals::main_gui,
			          {ChatMessage(c, m.addr).text().addr, u32(ChatMessage(c, m.addr).player())});
			break;
		case MessageKind::audience: method_at(c, poll_frame, civ3_mp_audience_received, self.addr, {m.addr}); break;
		case MessageKind::audience_reply:
			method_at(c, poll_frame, civ3_mp_audience_reply_received, self.addr, {m.addr});
			break;
		case MessageKind::kind_51: break;
		case MessageKind::pause: method_at(c, poll_frame, civ3_mp_pause_received, self.addr, {m.addr}); break;
		case MessageKind::resynch:
			direct_at<apply_resynch>(c, poll_frame, self, ResynchMessage(c, m.addr));
			Field<uint8_t>(c.mem, globals::turn_waiting) = 1;
			break;
		case MessageKind::slot_joined: slot_joined_received(c, SlotJoinedMessage(c, m.addr)); break;
		default: {
			// Held until its step: of a kind past the setup's while not
			// paused, and the step's and a player's elimination's whatever.
			const uint32_t k = static_cast<uint32_t>(kind);
			if ((k >= 9 && !paused(c)) || kind == MessageKind::step || kind == MessageKind::check_elimination) {
				direct_at<queue_add>(c, poll_frame, self.queue(), m);
				continue;
			}
		}
		}
		if (multiplayer(c)) call_at(c, poll_frame, civ3_mp_message_free, {m.addr});
	}
	if (game_ending(c) || self.fighting()) return;
	call_method(c, civ3_mp_play_animations, self.addr);
	if (game_ending(c) || self.animating()) return;
	call_method(c, civ3_mp_city_events, self.addr);
	self.unknown_2128() = 0;
	if (self.resynching()) return;
	if (game_type(c) != 2) {
		call_method(c, civ3_mp_hold_meetings, self.addr);
		call_method(c, civ3_mp_open_pending_diplomacy, self.addr);
	}
	if (Field<uint8_t>(c.mem, globals::main_gui_open))
		direct<ui::main_gui_draw_players_panel>(c, MainGui(c, globals::main_gui));
	if (paused(c)) return;
	if (direct<check_replies>(c, self) && !waiting(c)) {
		for (MessageHead m(c, direct<queue_take>(c, self.queue(), u32(self.step()))); m;
		     m = MessageHead(c, direct<queue_take>(c, self.queue(), u32(self.step())))) {
			if (!multiplayer(c)) continue;
			method_at(c, 0, civ3_mp_handle_message, self.addr, {m.addr});
			if (game_ending(c)) return;
			if (!multiplayer(c)) continue;
			// A block of the queue's own read from a save holds no buffer of
			// the layer's (0x00468d1a).
			if (m.buffer()) call(c, civ3_mp_message_free, {m.addr});
			else direct<crt::operator_delete>(c, gaddr<void>(m.addr));
		}
		if (multiplayer(c) && !self.fought()) method_at(c, 0, civ3_mp_fight, self.addr, {0});
	}
	if (!self.running() || !multiplayer(c) || !self.running() || waiting(c)) return;
	if (!direct<check_replies>(c, self) && self.steps_since_reset() >= 2) return;
	if (static_cast<int32_t>(platform::timer::milliseconds(c) - self.step_began()) < self.latency()) return;
	// The step 90 on, which comes round again: its draws and replies cleared.
	// Its index is the original's idiv's, below 0 for a step below -90.
	Field<uint8_t>(c.mem, self.draw_kept().addr + u32((self.step() + 90) % 100)) = 0;
	for (int32_t k = 0; k <= 8; ++k) {
		const int32_t at = k + ((self.step() + 90) % 100) * 9;
		Field<int32_t>(c.mem, self.draws().addr + 4 * u32(at)) = -1;
		Field<uint8_t>(c.mem, self.go_replied().addr + u32(at)) = 0;
	}
	if (!waiting(c) && multiplayer(c)) send_go_reply(c, self);
	const int32_t type = game_type(c);
	// The turn's end goes to the host once the step reaches the turn's last:
	// in a game of kind 1 once this player's turn has begun, in one of kind 0
	// where it has not ended yet; in either after the game's first turn and
	// three steps after the last end.
	const auto may_end = [&] {
		if (the_game(c).turn() == 0 || !multiplayer(c)) return false;
		if (!(game_type(c) != 2 && self.turn_begun()) && game_type(c) != 0) return false;
		return !waiting(c) && self.step() - self.end_turn_step() > 2;
	};
	if (type == 1) {
		if (!self.turn_begun() || static_cast<int32_t>(rc::rd32(c.mem, globals::mp_turn_player)) != screen_player(c) ||
		    self.step() != self.progress_to() || !may_end()) {
			end_step(c, self);
			return;
		}
		send_turn_end(c, self);
	} else {
		if (type != 0 || self.step() != self.progress_to() ||
		    Field<uint8_t>(c.mem, globals::mp_turn_done + u32(screen_player(c))) || !may_end()) {
			end_step(c, self);
			return;
		}
		send_turn_end(c, self);
	}
	if (game_type(c) == 1)
		direct_at<ui::main_screen_select_unit>(c, 0, the_main_screen(c), 0u, 0u);
	end_step(c, self);
}

void poll(rc::Cpu& c) {
	if (!multiplayer(c)) return;
	call(c, civ3_mp_layer_receive);
	if (host(c)) direct<host_poll>(c, the_mp_players(c));
	direct<game_poll>(c, the_mp_object(c));
	// The original's tail jump, with ecx still the network object.
	c.ecx = globals::mp_object;
	call(c, civ3_pump_messages_step);
}

void host_poll(rc::Cpu& c, MpPlayers self) {
	if (!host(c)) return;
	const MpObject mp = the_mp_object(c);
	if (game_type(c) == 1) {
		int32_t i = self.turn_player();
		if (self.turn_begun() == i || !mp.running()) return;
		if (i < 1) i = 0;
		for (; i <= 8; ++i) {
			if (!human(c, i) || !machine_at(c, slot_of(c, host_frame, i)) || mp.step() <= 0) continue;
			// The turn's begin, due a step later than a message's: the step
			// after the next two (0x00467e29).
			const TurnBeginMessage m(c, c.esp - host_frame);
			const int32_t step = mp.step();
			direct_at<message_make>(c, host_frame, m.head(), m.kind, u32(sizeof(TurnBeginMessage::Layout)), 0u,
			                        int32_t{to_all});
			m.player() = i;
			m.head().due_step() = u32(step + 3);
			call_at(c, host_frame, civ3_mp_message_send, {u32(slot_of(c, host_frame, i)), m.addr, guaranteed});
			method_at(c, host_frame, civ3_mp_send_step_delay, globals::mp_object, {u32(i)});
			self.turn_player() = i;
			self.turn_begun() = i;
			break;
		}
		if (i == 9 && mp.step() > 0) {
			send_step_to_all(c);
			self.turn_player() = 0;
		}
		return;
	}
	if (game_type(c) != 0 || !mp.running()) return;
	int32_t ended = 0;
	for (uint32_t k = 0; k < 9; ++k) {
		if (self.turn_ended()[k] ||
		    (Field<uint8_t>(c.mem, globals::mp_turn_done + k) && machine_count(c) != 1 && k != 1))
			++ended;
	}
	if (machine_count(c) != ended) return;
	send_step_to_all(c);
	for (uint32_t k = 0; k < 9; ++k) {
		self.turn_ended()[k] = 0;
		Field<uint8_t>(c.mem, globals::mp_turn_done + k) = 0;
	}
}

void host_go(rc::Cpu& c, MpPlayers self) {
	platform::process::debug_output(c, globals::str_go_received);
	self.gos() += 1;
	if (self.gos() == machine_count(c)) {
		const MpObject mp = the_mp_object(c);
		const int32_t step = mp.step(), player = screen_player(c);
		constexpr uint32_t frame = sizeof(GoReplyMessage::Layout);
		const GoReplyMessage m(c, c.esp - frame);
		direct_at<message_make>(c, frame, m.head(), m.kind, frame, 0u, int32_t{to_all});
		m.player() = player;
		m.step() = step;
		m.draw() = direct_at<random::draw>(c, frame, the_game(c).random(), 0x400u) & 0xffff;
		direct_at<send_message_to_all>(c, frame, mp, m.head());
		mp.clock_started() = platform::timer::milliseconds(c);
		if (mp.step() < 2) method_at(c, frame, civ3_mp_send_step, globals::mp_object, {0});
		if (game_type(c) == 2) {
			direct_at<queue_clear>(c, frame, mp.queue());
			direct_at<send_world>(c, frame, mp);
		} else if (mp.queue().head().get()) {
			direct_at<queue_clear>(c, frame, mp.queue());
		}
		direct_at<weigh_players>(c, frame, mp);
		mp.interval() = interval_of(c, mp);
		const int32_t now = mp.step();
		mp.progress_to() = now + 2 * direct_at<step_interval>(c, frame, mp, 0);
		mp.step() += 1;
	}
	play_moves(c);
}

void turn_end_received(rc::Cpu& c, MpPlayers self, MessageHead message) {
	if (Field<uint8_t>(c.mem, globals::mp_paused)) return;
	if (game_type(c) == 1) {
		self.turn_player() += 1;
		return;
	}
	if (game_type(c) != 0) return;
	// The player's byte, past the nine where the original's index takes it.
	const int32_t player = EndTurnMessage(c, message.addr).player();
	Field<uint8_t> ended(c.mem, self.turn_ended().addr + u32(player));
	if (ended) return;
	ended = 1;
	// The original's tail jump to the delay's send, its argument the player.
	call_method(c, civ3_mp_send_step_delay, globals::mp_object, {u32(player)});
}

void send_message_to_all(rc::Cpu& c, MpObject self, MessageHead message) {
	if (self.started() || sent_before_start(message.kind()))
		call(c, civ3_mp_message_send, {u32(to_all), message.addr, guaranteed});
}

void weigh_players(rc::Cpu& c, MpObject self) {
	if (self.weighed_step() == self.step()) return;
	self.weighed_step() = self.step();
	int32_t units[32] = {}, cities[32] = {};
	const IdList unit_list = the_unit_list(c);
	for (int32_t i = 0; i <= unit_list.last(); ++i) {
		const Unit u = find_unit(unit_list, i);
		if (u && u.state() == 0) ++units[u32(u.owner().get()) & 31];
	}
	const IdList city_list = the_city_list(c);
	for (int32_t i = 0; i <= city_list.last(); ++i)
		if (const City city = find_city(city_list, i)) ++cities[city.owner()];
	int32_t most_units = 0, most_cities = 0;
	for (uint32_t p = 0; p < 32; ++p) {
		if (!units[p] && !cities[p]) continue;
		if (most_units < units[p]) most_units = units[p];
		if (most_cities < cities[p]) most_cities = cities[p];
	}
	self.most_idle_units() = most_units;
	self.most_cities() = most_cities;
}

int32_t step_interval(rc::Cpu& c, MpObject self, int32_t) { return turn_timer(c) == -1 ? -1 : self.interval(); }

void send_world(rc::Cpu& c, MpObject self) {
	const NetQueue q = self.queue();
	q.cursor().set(q.head().get());
	bool has_step = false;
	if (direct<queue_current>(c, q)) {
		do {
			if (has_step) break;
			const MessageHead m(c, direct<queue_current>(c, q));
			if (m && m.kind() == MessageKind::step) has_step = true;
			direct<queue_next_of_kind>(c, q, MessageKind::step);
		} while (direct<queue_current>(c, q));
	}
	if (!has_step) call_method(c, civ3_mp_send_step, self.addr, {0});
	const IdList unit_list = the_unit_list(c);
	for (int32_t i = 0; i <= unit_list.last(); ++i) {
		const Unit u = find_unit(unit_list, i);
		// And not the unit of 0x0046f7d0, which holds none (it answers 0).
		if (!u || !human(c, u.owner())) continue;
		call_method(c, u.state() == 0 ? civ3_mp_send_unit_moved : civ3_mp_send_unit, self.addr, {u.addr, 0});
	}
	const IdList city_list = the_city_list(c);
	for (int32_t i = 0; i <= city_list.last(); ++i) {
		const City city = find_city(city_list, i);
		if (city && human(c, city.owner())) call_method(c, civ3_mp_send_city, self.addr, {u32(city.id()), 0});
	}
}

} // namespace civ3::net

CIV3_ADAPTER(mp_poll, civ3::net::poll);
CIV3_ADAPTER(mp_game_poll, civ3::net::game_poll);
CIV3_ADAPTER(mp_send_latency, civ3::net::send_latency);
CIV3_ADAPTER(mp_check_replies, civ3::net::check_replies);
CIV3_ADAPTER(mp_wait_dialog_open, civ3::net::wait_dialog_open);
CIV3_ADAPTER(mp_wait_dialog_close, civ3::net::wait_dialog_close);
CIV3_ADAPTER(mp_host_poll, civ3::net::host_poll);
CIV3_ADAPTER(mp_host_go, civ3::net::host_go);
CIV3_ADAPTER(mp_turn_end_received, civ3::net::turn_end_received);
CIV3_ADAPTER(mp_send_to_all, civ3::net::send_message_to_all);
CIV3_ADAPTER(mp_weigh_players, civ3::net::weigh_players);
CIV3_ADAPTER(mp_step_interval, civ3::net::step_interval);
CIV3_ADAPTER(mp_send_world, civ3::net::send_world);
