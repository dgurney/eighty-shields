// The network game's poll and its per-step work (civ3/include/civ3/net/poll.h).
//
// The messages these functions make are made in their frames, where the
// original's `sub esp` puts them (net::make_in_frame), and their calls go
// below them.

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/engine/sprites.h"
#include "civ3/engine/window.h"
#include "civ3/engine/unit_art.h"
#include "civ3/engine/text.h"
#include "civ3/engine/drawing.h"
#include "civ3/net/screens.h"
#include "civ3/net/popup_text.h"
#include "civ3/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_object.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/files.h"
#include "civ3/game/labels.h"
#include "civ3/globals.h"
#include "civ3/net/source_literals.h"
#include "civ3/net/received.h"
#include "civ3/ui/controls.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_go_received, "Go received by host.\n");
CIV3_STRING(str_mp_client_resynch, "MP_CLIENT_RESYNCH");
CIV3_STRING(str_mp_resynch, "MP_RESYNCH");
CIV3_STRING(str_mp_turn_begin, "MP_TURN_BEGIN");

} // namespace source_literals
} // namespace

#include "civ3/net/poll.h"
#include "civ3/net/layer.h"

#include <cstring>
#include <string>

#include "civ3/crt/runtime.h"
#include "civ3/game/ai_diplomacy.h"
#include "civ3/game/city.h"
#include "civ3/game/game.h"
#include "civ3/game/player.h"
#include "civ3/game/random.h"
#include "civ3/game/save.h"
#include "civ3/game/paths.h"
#include "civ3/game/scenario.h"
#include "civ3/game/unit.h"
#include "civ3/net/battles.h"
#include "civ3/net/meetings.h"
#include "civ3/net/mp_player.h"
#include "civ3/net/net_queue.h"
#include "civ3/net/senders.h"
#include "civ3/net/session.h"
#include "civ3/net/session_messages.h"
#include "civ3/ui/animator.h"
#include "civ3/ui/diplomacy_form.h"
#include "civ3/ui/front_end.h"
#include "civ3/ui/game_popup.h"
#include "civ3/ui/main_screen.h"
#include "civ3/ui/mp_waiting.h"
#include "civ3/ui/popup.h"
#include "civ3/net/mp_queries.h"
#include "civ3/net/mp_screens.h"
#include "platform/file.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

int32_t machine_count() { return static_cast<int32_t>(mp_setup::the_mp_setup().machine_count); }
int32_t turn_timer() { return static_cast<int32_t>(mp_setup::the_mp_setup().turn_timer); }

// Whether the player of the index (0 to 31) is played by a person: its id's
// bit of the game's human players.
bool human(int32_t player_index) {
	const int32_t id = civ3::player(civ3::game_state, player_index)->id;
	return (the_game().human_players >> (static_cast<uint32_t>(id) & 31) & 1) != 0;
}

// The slot (1 to 8) of the machine that plays the player (mp_slot_of_player,
// on the network object), `depth` below the entry esp.
int32_t slot_of(int32_t player) {
	return the_mp_object().MpObject::slot_of_player(player);
}

// Whether a machine plays the record (1 to 8): its DirectPlay id, before it.
bool machine_at(int32_t slot) {
	return mp_player::id_of(slot) != 0;
}

// The host's poll's messages sit 0x34 below its entry esp (0x00467e18).

// The step's message (kind 0x0c, a head alone) to every player, made where
// the host's poll makes it.
void send_step_to_all() {
	MessageHead m_storage{};
	MessageHead* m = &m_storage;
	m->MessageHead::make(MessageKind::step, head_size, 0u, int32_t{to_all});
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), m, static_cast<uint32_t>(guaranteed));
}

// The steps' interval of the rules' times (biq::GameSetup's mp_base_time,
// mp_unit_time and mp_city_time) for the most idle units and cities of a
// player: doubled where the setup's timer is 0 and three quarters where it
// is 2, then doubled again, and halved in a Turnless game (type 2).
int32_t interval_of(MpObject* mp) {
	biq::GameSetup* rules = &the_scenario().game_setup;
	int32_t v = rules->mp_base_time + rules->mp_unit_time * mp->most_idle_units +
	            rules->mp_city_time * mp->most_cities;
	if (turn_timer() == 0) v *= 2;
	else if (turn_timer() == 2) v = v / 4 * 3;
	v *= 2;
	if (game_type() == 2) v /= 2;
	return v;
}

// The animator's moves played (0x00468051..0x0046806f): the units' animations
// set, then the animator's end of its moves, its units collected and run.
void play_moves() {
	engine::units_set_animations();
	Animator* animator = &the_animator();
	animator->end_moves();
	animator->collect_units();
	animator->run();
}

// The step's end: its clock begins again, the step and the steps since the
// reset move on, and its battles are to be fought.
void end_step(MpObject* self) {
	self->step_began = platform::timer::milliseconds();
	self->step += 1;
	self->steps_since_reset += 1;
	self->fought = 0;
}

// The setup's flag of a joined slot, by slot, after its words
// (globals::mp_slot_words' second half, 0x00468fe6).

// How the check of a step's draws inlines a client's popup's destructor
// (0x0046f2b0..0x0046f454): every member a level.

// The label of the wait dialog's button, "Drop Player".
constexpr uint32_t label_drop_player = 0x28;

// The game poll's messages sit 0x3c below its entry esp (0x00468d96).
constexpr uint32_t poll_frame = sizeof(GoReplyMessage);

bool paused() { return the_mp_object().paused != 0; }
bool waiting() { return the_mp_object().waiting != 0; }
bool game_ending() { return the_mp_object().game_end_running != 0; }

// The dialog that waits for a machine that has not replied (0x0047db00),
// shown, and closed.
bool wait_dialog_shown() { return static_cast<civ3::Window*>(&the_mp_waiting())->Window::shown() != 0; }
void close_wait_dialog() { wait_dialog_close(&the_mp_waiting()); }

// This machine's go reply of the step, `step`, made where the poll makes its
// messages and sent to every player as mp_send_to_all sends it (inlined).
void send_go_reply(MpObject* self) {
	const int32_t player = civ3::screen_player(), step = self->step;
	GoReplyMessage m_storage{};
	GoReplyMessage* m = &m_storage;
	m->head.MessageHead::make(m->kind, poll_frame, 0u, int32_t{to_all});
	m->player = player;
	m->step = step;
	m->draw = the_game().random.draw(0x400u) & 0xffff;
	send_to_all(self, &m->head);
}

// The turn's end of the screen player, to the host (0x00469328).
void send_turn_end(MpObject* self) {
	self->turn_begun = 0;
	const int32_t player = civ3::screen_player();
	EndTurnMessage m_storage{};
	EndTurnMessage* m = &m_storage;
	m->head.MessageHead::make(m->kind, static_cast<uint32_t>(sizeof(EndTurnMessage)), 0u, int32_t{to_all});
	m->player = player;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_host)), reinterpret_cast<civ3::net::MessageHead*>(m), static_cast<uint32_t>(guaranteed));
	self->end_turn_step = self->step;
}

// A client's go (kind 9): the game runs, its step's clock starts, its go
// reply goes out, and the step begins as the host's (host_go) does.
void client_go(MpObject* self) {
	self->running = 1;
	self->go_at = platform::timer::milliseconds();
	self->step_began = platform::timer::milliseconds();
	if (!waiting()) send_go_reply(self);
	self->clock_started = platform::timer::milliseconds();
	if (self->step < 2) self->MpObject::send_step(0);
	if (game_type() == 2) {
		self->queue.NetQueue::clear();
		self->MpObject::send_world();
	} else if (self->queue.head) {
		self->queue.NetQueue::clear();
	}
	self->MpObject::weigh_players();
	int32_t interval = interval_of(self);
	self->interval = interval;
	if (turn_timer() == -1) interval = -1;
	self->progress_to = self->step + interval * 2;
	play_moves();
	self->step += 1;
}

// A go's reply (kind 10): the player's reply of its step marked with the
// time it came, its draw checked against the step's, and on the host its
// latency answered.
void go_reply_received(MpObject* self, GoReplyMessage* m) {
	const uint32_t at = static_cast<uint32_t>((m->step % 100) * 9 + m->player);
	self->go_replied[static_cast<int32_t>(at)] = 1;
	const uint32_t at_time = static_cast<uint32_t>(m->player + (m->step % 100) * 9);
	self->go_replied_at[static_cast<int32_t>(at_time)] = platform::timer::milliseconds();
	if (!self->resynching) self->MpObject::check_draws(m->step, m->draw, m->player);
	if (civ3::net::is_multiplayer_host()) self->MpObject::send_latency(m);
}

// The latency (kind 0x1d): its ms added to the steps' delay, kept within 50
// to 500 ms.
void latency_received(MpObject* self, LatencyMessage* m) {
	int32_t latency = self->latency + m->ms;
	self->latency = latency;
	if (latency >= 500) latency = 500;
	self->latency = latency;
	if (latency <= 50) latency = 50;
	self->latency = latency;
	self->latency_step = self->step;
}

// The turn's begin (kind 0x13): MP_TURN_BEGIN shown.
void turn_begin_received(MpObject* self) {
	self->turn_begun = 1;
	Popup* form = static_cast<Popup*>(ui::get_popup_form());
	const uint32_t flags = the_game().preferences >> 15 & 0x4000;
	form->form_set_text(static_cast<const char*>(civ3::script_path().ptr()), ::source_literals::str_mp_turn_begin.ptr(), -1, nullptr, flags, nullptr);
	form->show(0, 0);
}

// A slot joined (kind 0x68): the name of the record's player copied into the
// setup's first free slot, with its id, and the layer's receive run; then a
// shown wait dialog closed.
void slot_joined_received(SlotJoinedMessage* m) {
	char* const record = mp_player::record(static_cast<uint32_t>(m->slot))->name.ptr();
	const uint32_t id = mp_player::id_of(m->slot);
	if (id) {
		for (uint32_t k = 0; k < 8; ++k) {
			if (mp_setup::slot_words()[0][k]) continue;
			mp_setup::slot_name_set(k, record);
			mp_setup::slot_words()[0][k] = id;
			mp_setup::slot_words()[1][k] = 1;
			break;
		}
		civ3::net::departures_handle();
	}
	if (wait_dialog_shown()) close_wait_dialog();
}

// The latency messages sit 0x38 below the latency's entry esp (0x0046ece1).
constexpr uint32_t latency_frame = sizeof(LatencyMessage);

// A latency of `ms` to `to`, or to every player as mp_send_to_all sends it
// (inlined) where `to` is none.
void send_latency_of(MpObject* self, int32_t ms, const int32_t* to) {
	LatencyMessage m_storage{};
	LatencyMessage* m = &m_storage;
	m->head.MessageHead::make(m->kind, latency_frame, 0u, int32_t{to_all});
	m->ms = ms;
	m->unknown_34 = -1;
	if (to) civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(*to)), reinterpret_cast<civ3::net::MessageHead*>(m), static_cast<uint32_t>(guaranteed));
	else send_to_all(self, &m->head);
}

// The step of this machine's latest go reply that has come, searching back
// from five steps on through the hundred kept, or -1: the original adds the
// step's hundreds to its index modulo 100 (0x0046ed1e), not their steps.
int32_t latest_reply(MpObject* self) {
	const int32_t step = self->step, player = civ3::screen_player();
	const int32_t from = (step + 5) % 100, to = (step + 6) % 100;
	for (int32_t i = from; i != to;) {
		if (self->go_replied[i * 9 + player]) return step / 100 + i;
		if (i == 0) i = 100;
		i = (i - 1) % 100;
	}
	return -1;
}

} // namespace

} // namespace civ3::net

void civ3::MpObject::send_latency(net::GoReplyMessage* reply) {
	MpObject* self = this;
	if (reply->player != civ3::screen_player() && net::latest_reply(self) != -1) {
		const int32_t to = reply->player;
		if (reply->step > net::latest_reply(self)) {
			// The other machine is ahead: it waits 10 ms more where the steps'
			// delay is at its least, else every machine 10 ms less and it 20.
			if (self->latency <= 50) {
				net::send_latency_of(self, 10, &to);
			} else {
				net::send_latency_of(self, -10, nullptr);
				self->latency_step = self->step;
				net::send_latency_of(self, 20, &to);
			}
			self->latency_step = self->step;
		} else if (reply->step < net::latest_reply(self)) {
			// It is behind: every machine 10 ms less, this one 10 more.
			const int32_t self_to = net::to_self;
			net::send_latency_of(self, -10, nullptr);
			net::send_latency_of(self, 10, &self_to);
			self->latency_step = self->step;
		}
	}
	if (self->latency > 50 && self->step - self->latency_step > 8) {
		net::send_latency_of(self, -10, nullptr);
		self->latency_step = self->step;
	}
}

bool civ3::MpObject::check_replies() {
	MpObject* self = this;
	const auto id_of = [&](int32_t k) { return mp_player::id_of(k); };
	const auto replied = [&](int32_t at) { return self->go_replied[at] != 0; };
	const int32_t before = (self->step + 98) % 100;
	int32_t missing = 0, came = 0;
	for (int32_t k = 1; k <= 8; ++k)
		if (!replied(before * 9 + k) && id_of(k)) ++missing;
	for (int32_t slot = 1; slot <= 8; ++slot) {
		int32_t k = 1;
		// The record of the slot.
		while (k <= 8 && !(mp_player::slot_of(k) == slot && id_of(k))) ++k;
		if (k > 8) continue;
		const int32_t player = mp_player::player_of(k);
		if (player == -1) continue;
		if (replied(((self->step + 98) % 100) * 9 + player)) {
			self->dropped[slot] = 0;
			++came;
			continue;
		}
		if (!id_of(player) || net::waiting() || self->steps_since_reset <= 4) continue;
		const auto silent = [&] {
			const uint32_t at = static_cast<uint32_t>(player + ((self->step + 97) % 100) * 9);
			return platform::timer::milliseconds() - self->go_replied_at[static_cast<int32_t>(at)];
		};
		if (silent() <= 5000) continue;
		self->dropped[player] = 1;
		if (slot == civ3::screen_player()) continue;
		if (self->step - self->progress_from <= 2 && silent() <= 60000) continue;
		MpWaiting* dialog = &the_mp_waiting();
		const auto due = [&] { return self->step - self->elimination_step > 4; };
		if (missing > 1) {
			if (net::wait_dialog_shown() && dialog->player != -1 && due()) {
				net::close_wait_dialog();
				net::wait_dialog_open(dialog, -1);
			} else if (!net::wait_dialog_shown() && due()) {
				net::wait_dialog_open(dialog, -1);
			}
		} else if (!net::wait_dialog_shown() && due()) {
			net::wait_dialog_open(dialog, player);
		}
	}
	return came >= net::machine_count();
}

namespace civ3::net {

void wait_dialog_open(MpWaiting* self, int32_t player) {
	// The calls follow the saved esi at 0x0047db04.
	self->player = player;
	wait_dialog_build(self);
	ui::window_open(self, 0);
	self->run(0, 0, 0);
}

void wait_dialog_close(MpWaiting* self) {
	self->close();
	// The original's tail jump.
	self->end_modal();
}

void wait_dialog_build(MpWaiting* self) {
	// The surface of the pictures sits 0x2c4 below the entry esp
	// (0x0047d955's frame), the calls under it.
	UiRect* rect = &self->rect;
	rect->left = 0x32;
	rect->top = 0x1f4;
	rect->right = 0x15e;
	rect->bottom = 0x244;
	self->Form::set_rect(rect, static_cast<const char*>(nullptr), 0x1000020, static_cast<Window*>(&the_main_screen()), nullptr, nullptr);
	ZeroFilled<Surface> surface_storage;
	Surface* surface = surface_storage.get();
	char* const path =
	    the_scenario().resolve(civ3::game_state, ::civ3::source_literals::str_civilopedia_description_box.ptr(), true)
	        ;
	surface->Surface::read_pcx(path, nullptr, 0, 0x100, 1);
	// The button's three pictures, each 0x66 by 0x11 from x 1, a column of
	// 0x67 apart.
	for (uint32_t k = 0, x = 1; x < 0x136; ++k, x += 0x67)
		self->drop_sprites[static_cast<int32_t>(k)].copy_surface(surface, static_cast<int32_t>(x), 1, 0x66, 0x11, 1, 1);
	surface->Surface::release_surface();
	if (self->player != -1) {
		char* const text = civ3::the_text_buffer().check_ptr(civ3::text_labels()[label_drop_player / sizeof(uint32_t)]);
		Sprite* normal = &self->drop_sprites[0];
		const int32_t w = normal->width, h = normal->height;
		Button* drop = &self->drop_button;
		drop->create_button(static_cast<const char*>(text), 0, (300 - w) / 2, 0x46 - h, w, h, self, 0u);
		drop->images[0] = &self->drop_sprites[0];
		drop->images[1] = &self->drop_sprites[1];
		drop->images[2] = &self->drop_sprites[2];
		DrawingFont* font = ui::font_get(0xe, 0);
		drop->Surface::set_font(font, nullptr, nullptr, nullptr);
		static_cast<::civ3::Window*>(drop)->refresh();
		drop->close();
	}
	self->seconds = 0;
	self->started = platform::timer::milliseconds();
}

} // namespace civ3::net

void civ3::MpObject::game_poll() {
	MpObject* self = this;
	if (quit_game() || self->resynching) return;
	for (net::MessageHead* m = civ3::net::message_next(static_cast<uint8_t>(0)); m; m = civ3::net::message_next(static_cast<uint8_t>(0))) {
		// A go reply not to this machine closes the wait dialog (mp_local_id,
		// 0x0049a340's, inlined).
		if (net::wait_dialog_shown() && m->kind == net::MessageKind::go_reply &&
		    m->to_id != net::mp_local_id())
			net::close_wait_dialog();
		const net::MessageKind kind = m->kind;
		switch (kind) {
		case net::MessageKind::go:
			if (net::game_type() == 1) the_mp_object().turn_player = 1;
			if (civ3::net::is_multiplayer_host()) the_mp_players().MpPlayers::host_go();
			else net::client_go(self);
			break;
		case net::MessageKind::go_reply: net::go_reply_received(self, reinterpret_cast<net::GoReplyMessage*>(m)); break;
		case net::MessageKind::end_turn: the_mp_players().MpPlayers::turn_end_received(m); break;
		case net::MessageKind::turn_begin: net::turn_begin_received(self); break;
		case net::MessageKind::latency: net::latency_received(self, reinterpret_cast<net::LatencyMessage*>(m)); break;
		case net::MessageKind::chat:
			civ3::the_main_gui().log_add_chat(static_cast<const char*>(reinterpret_cast<net::ChatMessage*>(m)->text.ptr()), reinterpret_cast<net::ChatMessage*>(m)->player);
			break;
		case net::MessageKind::audience: self->MpObject::audience_received(reinterpret_cast<net::AudienceMessage*>(m)); break;
		case net::MessageKind::audience_reply:
			self->MpObject::audience_reply_received(reinterpret_cast<net::AudienceReplyMessage*>(m));
			break;
		case net::MessageKind::kind_51: break;
		case net::MessageKind::pause: self->MpObject::pause_received(reinterpret_cast<net::PauseMessage*>(m)); break;
		case net::MessageKind::resynch:
			self->MpObject::apply_resynch(reinterpret_cast<net::ResynchMessage*>(m));
			turn_waiting() = 1;
			break;
		case net::MessageKind::slot_joined: net::slot_joined_received(reinterpret_cast<net::SlotJoinedMessage*>(m)); break;
		default: {
			// Held until its step: of a kind past the setup's while not
			// paused, and the step's and a player's elimination's whatever.
			const uint32_t k = static_cast<uint32_t>(kind);
			if ((k >= 9 && !net::paused()) || kind == net::MessageKind::step || kind == net::MessageKind::check_elimination) {
				self->queue.NetQueue::add(m);
				continue;
			}
		}
		}
		if (civ3::net::is_multiplayer()) (static_cast<civ3::net::MessageHead*>(m))->MessageHead::give_back();
	}
	if (net::game_ending() || self->fighting) return;
	self->MpObject::play_animations();
	if (net::game_ending() || self->animating) return;
	self->MpObject::show_deferred_popup();
	self->unknown_2128 = 0;
	if (self->resynching) return;
	if (net::game_type() != 2) {
		self->MpObject::hold_meetings();
		self->MpObject::open_pending_diplomacy();
	}
	if (civ3::the_main_screen().main_gui_open())
		civ3::the_main_gui().draw_players_panel();
	if (net::paused()) return;
	if (self->MpObject::check_replies() && !net::waiting()) {
		for (net::MessageHead* m = self->queue.NetQueue::take(static_cast<uint32_t>(self->step)); m;
		     m = self->queue.NetQueue::take(static_cast<uint32_t>(self->step))) {
			if (!civ3::net::is_multiplayer()) continue;
			self->MpObject::handle_message(m);
			if (net::game_ending()) return;
			if (!civ3::net::is_multiplayer()) continue;
			// A block of the queue's own read from a save holds no buffer of
			// the layer's (0x00468d1a).
			if (m->buffer) (static_cast<civ3::net::MessageHead*>(m))->MessageHead::give_back();
			else crt::operator_delete(m);
		}
		if (civ3::net::is_multiplayer() && !self->fought) self->MpObject::fight_attacks(false);
	}
	if (!self->running || !civ3::net::is_multiplayer() || !self->running || net::waiting()) return;
	if (!self->MpObject::check_replies() && self->steps_since_reset >= 2) return;
	if (static_cast<int32_t>(platform::timer::milliseconds() - self->step_began) < self->latency) return;
	// The step 90 on, which comes round again: its draws and replies cleared.
	// Its index is the original's idiv's, below 0 for a step below -90.
	self->draw_kept[(self->step + 90) % 100] = 0;
	for (int32_t k = 0; k <= 8; ++k) {
		const int32_t at = k + ((self->step + 90) % 100) * 9;
		self->draws[at] = -1;
		self->go_replied[at] = 0;
	}
	if (!net::waiting() && civ3::net::is_multiplayer()) net::send_go_reply(self);
	const int32_t type = net::game_type();
	// The turn's end goes to the host once the step reaches the turn's last:
	// in a game of kind 1 once this player's turn has begun, in one of kind 0
	// where it has not ended yet; in either after the game's first turn and
	// three steps after the last end.
	const auto may_end = [&] {
		if (the_game().turn == 0 || !civ3::net::is_multiplayer()) return false;
		if (!(net::game_type() != 2 && self->turn_begun) && net::game_type() != 0) return false;
		return !net::waiting() && self->step - self->end_turn_step > 2;
	};
	if (type == 1) {
		if (!self->turn_begun || static_cast<int32_t>(the_mp_object().turn_player) != civ3::screen_player() ||
		    self->step != self->progress_to || !may_end()) {
			net::end_step(self);
			return;
		}
		net::send_turn_end(self);
	} else {
		if (type != 0 || self->step != self->progress_to ||
		    the_mp_object().turn_done[civ3::screen_player()] || !may_end()) {
			net::end_step(self);
			return;
		}
		net::send_turn_end(self);
	}
	if (net::game_type() == 1)
		the_main_screen().select_unit(nullptr, 0u);
	net::end_step(self);
}

void civ3::MpObject::hold_meetings() {
	MpObject* self = this;
	if (!self->MpObject::screens_free(1, 1)) return;
	net::MpMeetings* meetings = &self->meetings;
	const uint32_t humans = the_game().human_players;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (humans >> (static_cast<uint32_t>(player(civ3::game_state, k)->id) & 31) & 1 || !meetings->asked[k]) continue;
		meetings->asked[k] = 0;
		Player* ai = player(civ3::game_state, k);
		switch (static_cast<net::MeetingKind>(int32_t{meetings->kinds[k]})) {
		case net::MeetingKind::meeting: ai->hold_meeting(civ3::game_state, civ3::screen_player(), true); break;
		case net::MeetingKind::threat: ai->threaten_intruder(civ3::game_state, civ3::screen_player()); break;
		case net::MeetingKind::warning: ai->warn_intruder(civ3::game_state, civ3::screen_player()); break;
		}
		return;
	}
}

void civ3::MpObject::open_pending_diplomacy() {
	MpObject* self = this;
	net::MpPendingDeal* deal = &self->pending_deal;
	if (self->deferred_popup & MpObject::deferred_400) return;
	if (!deal->open || !self->MpObject::screens_free(1, 1)) return;
	TripleList* theirs = deal->their_offers.head ? &deal->their_offers : nullptr;
	TripleList* ours = deal->our_offers.head ? &deal->our_offers : nullptr;
	the_diplomacy_form().do_diplomacy(deal->message, deal->arg, deal->civ, deal->no_audience, deal->meeting, deal->their_proposal, ours, theirs);
	deal->open = 0;
	deal->message = -1;
	deal->arg = -1;
	deal->civ = -1;
	deal->no_audience = 0;
	deal->meeting = 0;
	deal->their_proposal = 0;
}

void civ3::MpObject::check_draws(int32_t step, int32_t draw, int32_t player) {
	MpObject* self = this;
	// The path of the save sits 0x4e78 below the entry esp and the popups
	// 0x26c0 and 0x4d74 below it (0x0046f02e's frame), the calls under them.
	// Its 0x104 bytes and 0x12 more: the current folder (0x103 characters
	// at most), '\' and "Saves\resynch.sav" pass the 0x104 bytes where the
	// folder is over about 0xee characters, and the original writes the rest
	// over the popup above, before the popup is made.
	civ3::FixedString<0x104 + 0x12> path{};
	if (!mp_player::id_of(player)) return;
	const int32_t at = step % 100;
	const auto draw_of = [&](int32_t k) -> auto& { return self->draws[at * 9 + k]; };
	if (!self->draw_kept[at]) {
		draw_of(player) = draw;
		self->draw_kept[at] = 1;
		return;
	}
	const auto set_text = [&](Popup* popup, const char* key) {
		net::set_base_script_text(popup, key);
	};
	for (int32_t k = 1; k <= 8; ++k) {
		if (k == player) continue;
		const int32_t theirs = draw_of(k);
		if (theirs == -1 || theirs == draw) continue;
		// The draws of a step differ: the host saves the game for the
		// others to load (MP_RESYNCH), a client waits for it
		// (MP_CLIENT_RESYNCH); either ends its game's run.
		self->resynching = 1;
		if (net::is_multiplayer_host()) {
			const std::string folder = platform::file::current_directory();
			if (folder.size() < 0x104) path.assign(folder);
			path.append((::civ3::source_literals::str_backslash.ptr()));
			path.append((::civ3::source_literals::str_resynch_save.ptr()));
			self->MpObject::pump();
			save::save_game(civ3::game_state, path.ptr(), true, static_cast<const uint8_t*>(nullptr));
			self->resynching = 0;
			turn_waiting() = 1;
			the_mp_object().game_end_running = 1;
			ZeroFilled<GamePopup> popup_storage;
			GamePopup* popup = popup_storage.get();
			set_text(static_cast<Popup*>(popup), ::source_literals::str_mp_resynch.ptr());
			static_cast<Popup*>(popup)->show(0, 0);
			quit_game() = 1;
			net::net_globals::back_to_menu() = 1;
		} else {
			the_mp_object().game_end_running = 1;
			ZeroFilled<GamePopup> popup_storage;
			GamePopup* popup = popup_storage.get();
			set_text(static_cast<Popup*>(popup), ::source_literals::str_mp_client_resynch.ptr());
			static_cast<Popup*>(popup)->show(0, 0);
			quit_game() = 1;
			net::net_globals::back_to_menu() = 1;
		}
	}
	draw_of(player) = draw;
}

namespace civ3::net {

void poll() {
	if (!civ3::net::is_multiplayer()) return;
	civ3::net::departures_handle();
	if (civ3::net::is_multiplayer_host()) the_mp_players().MpPlayers::host_poll();
	the_mp_object().MpObject::game_poll();
	civ3::engine::pump_messages_step();
}

} // namespace civ3::net

void civ3::MpPlayers::host_poll() {
	MpPlayers* self = this;
	if (!civ3::net::is_multiplayer_host()) return;
	MpObject* mp = &the_mp_object();
	if (net::game_type() == 1) {
		int32_t i = self->turn_player;
		if (self->turn_begun == i || !mp->running) return;
		if (i < 1) i = 0;
		for (; i <= 8; ++i) {
			if (!net::human(i) || !net::machine_at(net::slot_of(i)) || mp->step <= 0) continue;
			// The turn's begin, due a step later than a message's: the step
			// after the next two (0x00467e29).
			net::TurnBeginMessage m_storage{};
			net::TurnBeginMessage* m = &m_storage;
			const int32_t step = mp->step;
			m->head.MessageHead::make(m->kind, static_cast<uint32_t>(sizeof(net::TurnBeginMessage)), 0u, int32_t{net::to_all});
			m->player = i;
			m->head.due_step = static_cast<uint32_t>(step + 3);
			civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::slot_of(i))), reinterpret_cast<civ3::net::MessageHead*>(m), static_cast<uint32_t>(net::guaranteed));
			the_mp_object().MpObject::send_step_delay(i);
			self->turn_player = i;
			self->turn_begun = i;
			break;
		}
		if (i == 9 && mp->step > 0) {
			net::send_step_to_all();
			self->turn_player = 0;
		}
		return;
	}
	if (net::game_type() != 0 || !mp->running) return;
	int32_t ended = 0;
	for (uint32_t k = 0; k < 9; ++k) {
		if (self->turn_ended[k] ||
		    (the_mp_object().turn_done[k] && net::machine_count() != 1 && k != 1))
			++ended;
	}
	if (net::machine_count() != ended) return;
	net::send_step_to_all();
	for (uint32_t k = 0; k < 9; ++k) {
		self->turn_ended[k] = 0;
		the_mp_object().turn_done[k] = 0;
	}
}

void civ3::MpPlayers::host_go() {
	MpPlayers* self = this;
	platform::process::debug_output(civ3::host_text(::source_literals::str_go_received.ptr()));
	self->gos += 1;
	if (self->gos == net::machine_count()) {
		MpObject* mp = &the_mp_object();
		const int32_t step = mp->step, player = civ3::screen_player();
		constexpr uint32_t frame = sizeof(net::GoReplyMessage);
		net::GoReplyMessage m_storage{};
		net::GoReplyMessage* m = &m_storage;
		m->head.MessageHead::make(m->kind, frame, 0u, int32_t{net::to_all});
		m->player = player;
		m->step = step;
		m->draw = the_game().random.draw(0x400u) & 0xffff;
		mp->MpObject::send_message_to_all(&m->head);
		mp->clock_started = platform::timer::milliseconds();
		if (mp->step < 2) the_mp_object().MpObject::send_step(0);
		if (net::game_type() == 2) {
			mp->queue.NetQueue::clear();
			mp->MpObject::send_world();
		} else if (mp->queue.head) {
			mp->queue.NetQueue::clear();
		}
		mp->MpObject::weigh_players();
		mp->interval = net::interval_of(mp);
		const int32_t now = mp->step;
		mp->progress_to = now + 2 * mp->MpObject::step_interval(0);
		mp->step += 1;
	}
	net::play_moves();
}

void civ3::MpPlayers::turn_end_received(net::MessageHead* message) {
	MpPlayers* self = this;
	if (the_mp_object().paused) return;
	if (net::game_type() == 1) {
		self->turn_player += 1;
		return;
	}
	if (net::game_type() != 0) return;
	// The player's byte, past the nine where the original's index takes it.
	const int32_t player = reinterpret_cast<net::EndTurnMessage*>(message)->player;
	uint8_t& ended = self->turn_ended[player];
	if (ended) return;
	ended = 1;
	// The original's tail jump to the delay's send, its argument the player.
	the_mp_object().MpObject::send_step_delay(player);
}

void civ3::MpObject::send_message_to_all(net::MessageHead* message) {
	MpObject* self = this;
	if (self->started() || sent_before_start(message->kind))
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(net::to_all)), message, static_cast<uint32_t>(net::guaranteed));
}

void civ3::MpObject::weigh_players() {
	MpObject* self = this;
	if (self->weighed_step == self->step) return;
	self->weighed_step = self->step;
	int32_t units[32] = {}, cities[32] = {};
	IdList* unit_list = &the_unit_list();
	for (int32_t i = 0; i <= unit_list->last; ++i) {
		Unit* u = find_unit(unit_list, i);
		if (u && u->state == 0) ++units[static_cast<uint32_t>(u->owner) & 31];
	}
	IdList* city_list = &the_city_list();
	for (int32_t i = 0; i <= city_list->last; ++i)
		if (City* city = find_city(city_list, i)) ++cities[city->owner];
	int32_t most_units = 0, most_cities = 0;
	for (uint32_t p = 0; p < 32; ++p) {
		if (!units[p] && !cities[p]) continue;
		if (most_units < units[p]) most_units = units[p];
		if (most_cities < cities[p]) most_cities = cities[p];
	}
	self->most_idle_units = most_units;
	self->most_cities = most_cities;
}

int32_t civ3::MpObject::step_interval(int32_t) {
	MpObject* self = this;
	return net::turn_timer() == -1 ? -1 : self->interval;
}

void civ3::MpObject::send_world() {
	MpObject* self = this;
	net::NetQueue* q = &self->queue;
	q->cursor = q->head;
	bool has_step = false;
	if (q->NetQueue::current()) {
		do {
			if (has_step) break;
			net::MessageHead* m(q->NetQueue::current());
			if (m && m->kind == net::MessageKind::step) has_step = true;
			q->NetQueue::next_of_kind(net::MessageKind::step);
		} while (q->NetQueue::current());
	}
	if (!has_step) self->MpObject::send_step(0);
	IdList* unit_list = &the_unit_list();
	for (int32_t i = 0; i <= unit_list->last; ++i) {
		Unit* u = find_unit(unit_list, i);
		// And not the unit of 0x0046f7d0, which holds none (it answers 0).
		if (!u || !net::human(u->owner)) continue;
		if (u->state == 0)
			self->MpObject::send_unit_moved(u, 0);
		else
			self->MpObject::send_unit(u, 0);
	}
	IdList* city_list = &the_city_list();
	for (int32_t i = 0; i <= city_list->last; ++i) {
		City* city = find_city(city_list, i);
		if (city && net::human(city->owner)) self->MpObject::send_city(city->id, 0);
	}
}

