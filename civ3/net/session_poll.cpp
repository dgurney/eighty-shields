// The staging screen's poll (civ3/include/civ3/net/session.h): what it sends
// every five seconds, the setup's messages it hands to their handler, and
// the countdown to the game's start.

#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/native/surface_drawing.h"
#include "civ3/game/audio.h"
#include "civ3/ui/controls.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/save.h"
#include "civ3/engine/files.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_receiving_setup_message, "Receiving setup message.\n");

} // namespace source_literals
} // namespace

#include "civ3/game/game.h"
#include "civ3/net/layer.h"
#include "civ3/game/labels.h"
#include "civ3/net/session.h"
#include "civ3/ui/popup.h"
#include "platform/process.h"
#include "platform/timer.h"


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

uint32_t now(rc::Cpu& c) { return platform::timer::milliseconds(c); }
bool hosting(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer_host>(c)) != 0; }
// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
template <class V> bool shown(rc::Cpu& c, V screen) {
	return civ3::direct<civ3::engine::window_shown>(c, screen.template as<Window>()) != 0;
}
template <class V> bool shown(rc::Cpu& c, gaddr<V> screen) { return shown(c, Window(c, screen.template as<Window>())); }

// The sounds of the countdown: its first and its fifth second, and each.
constexpr uint32_t sound_countdown_mark = 0x19, sound_countdown_tick = 0x30;
// The countdown's length, and its line at half of it.
constexpr uint32_t countdown_ms = 10000, countdown_half_ms = 5000;
// How often the poll sends what is due, and how often it draws the screen.
constexpr uint32_t send_ms = 5000, redraw_period_ms = 6000, redraw_half_ms = 3000;

bool setup_kind(MessageKind k) {
	switch (k) {
	case MessageKind::setup_player:
	case MessageKind::setup_game:
	case MessageKind::setup_countdown:
	case MessageKind::setup_chat:
	case MessageKind::setup_leave:
	case MessageKind::setup_save:
	case MessageKind::setup_ignored:
	case MessageKind::setup_full:
	case MessageKind::rules_file:
	case MessageKind::scenario_file:
	case MessageKind::setup_ready:
	case MessageKind::setup_records:
	case MessageKind::save_query:
	case MessageKind::save_reply: return true;
	default: return false;
	}
}

void log_label(rc::Cpu& c, MpSession self, uint32_t offset) {
	const gaddr<char> text = self.text().ptr();
	Bytes(c, text).at<uint8_t>(0) = 0;
	const gaddr<const char> line = civ3::text_labels(c)[offset / sizeof(uint32_t)].get();
	Bytes(c, text).strcat(Bytes(c, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
		civ3::the_text_buffer(c), line)));
	direct<session_add_line>(c, self, gaddr<const char>(text), MpSession::log_black);
	self.redraw() = 1;
}

// Every five seconds: each record that is due, or on the host each machine's
// whose record has not come since it joined; the scenarios due; the setup;
// the saved game's queries; then the records to all, where they are due.
void send_due(rc::Cpu& c, MpSession self) {
	for (uint32_t k = 0; k < mp_player::records; ++k) {
		if (self.owes_record()[k] || (hosting(c) && mp_player::record(c, k).id() && !self.joined()[k])) {
			direct<send_player>(c, self, static_cast<int32_t>(k), 0);
			self.owes_record()[k] = 0;
		}
		if (self.owes_scenario()[k]) {
			direct<send_scenario_file>(c, self, static_cast<int32_t>(k));
			self.owes_scenario()[k] = 0;
		}
	}
	if (self.hosting()) {
		direct<send_game_setup>(c, self, 0);
		self.hosting() = 0;
	}
	for (uint32_t k = 0; k < mp_player::records; ++k) {
		if (!self.owes_save_query()[k]) continue;
		SaveQueryMessage::Layout message_storage{};
		const SaveQueryMessage message = make_message<SaveQueryMessage>(c, message_storage);
		civ3::bytes_of(message.path()).strcpy(civ3::bytes_of(mp_setup::the_mp_setup(c).load_path()));
		civ3::bytes_of(message.guid()).copy(civ3::bytes_of(save_guid(c)), 16);
		direct_at<civ3::net::message_send>(c, sizeof(SaveQueryMessageLayout), static_cast<int32_t>(k), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		self.owes_save_query()[k] = 0;
	}
	self.opened_at() = now(c);
	direct<send_records>(c, self, 1);
}

// The countdown's end: the game starts.
void start(rc::Cpu& c, MpSession self) {
	self.result() = started;
	if (direct<ui::get_popup_form>(c) && shown(c, direct<ui::get_popup_form>(c)))
		::civ3::Window(c, direct<ui::get_popup_form>(c).as<::civ3::Window>()).close(c);
	const mp_setup::MpSetup s = mp_setup::the_mp_setup(c);
	const Game game = the_game(c);
	game.ai_patrol() = static_cast<uint8_t>(s.ai_patrol());
	if (s.game_type() != mp_setup::hotseat && s.game_type() != mp_setup::email) {
		game.is_offline_mp() = 0;
		game.is_pbem() = 0;
	}
	if (s.game_kind() == mp_setup::tournament) s.ocean_coverage() = 4;
	self.as<::civ3::Window>().end_modal(c);
}

// The countdown: cancelled by a person at a machine who is not ready, else
// started after ten seconds, with a line at five and a sound each second.
void count_down(rc::Cpu& c, MpSession self) {
	const int32_t type = mp_setup::the_mp_setup(c).game_type();
	if (type != mp_setup::hotseat && type != mp_setup::email) {
		for (uint32_t k = 1; k <= mp_player::machines; ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			if (r.kind() == mp_player::remote && !r.ready()) {
				self.countdown_began() = ~0u;
				self.countdown_seconds() = -1;
				self.counting_down() = 0;
				log_label(c, self, labels::countdown_cancelled);
				return;
			}
		}
	}
	if (now(c) - self.countdown_began() > countdown_ms) {
		start(c, self);
	} else {
		const uint32_t began = self.countdown_began();
		if (now(c) - began > countdown_half_ms &&
		    static_cast<int32_t>(self.last_poll() - began) <= static_cast<int32_t>(countdown_half_ms))
			log_label(c, self, labels::begins_in_5);
	}
	if (static_cast<int32_t>(now(c) - self.countdown_began()) / 1000 > self.countdown_seconds()) {
		const uint32_t seconds = (now(c) - self.countdown_began()) / 1000;
		self.countdown_seconds() = static_cast<int32_t>(seconds);
		if (seconds == 0 || seconds == 5) civ3::direct<civ3::game::play_sound_effect>(c, sound_countdown_mark);
		civ3::direct<civ3::game::play_sound_effect>(c, sound_countdown_tick);
	}
}

} // namespace

int32_t session_poll(rc::Cpu& c, MpSession self) {
	// The time of the last poll's check of the three seconds, which the first
	// poll takes from the clock (a static local's guard).
	Field<uint32_t> last_check = net_globals::session_poll_ticks(c);
	Field<uint8_t> once = net_globals::session_poll_once(c);
	if (!(once & 1)) {
		once |= 1;
		last_check = now(c);
	}
	civ3::direct<civ3::engine::surface_reset_links>(c, self.as<Form>().surface());
	if (static_cast<uint8_t>(direct<civ3::net::departures_handle>(c))) return 1;
	// The widgets of the slots from 2 that a machine holds, shown again on
	// the host.
	for (uint32_t k = 2; k <= mp_player::machines; ++k) {
		const Window widget = self.slot_widget(k);
		if (!mp_player::record(c, k).id() || shown(c, widget) || !hosting(c)) continue;
		widget.open(c, 0);
		widget.refresh(c);
	}
	// The screen drawn as the clock passes each half of six seconds.
	if ((now(c) % redraw_period_ms < redraw_half_ms && last_check % redraw_period_ms >= redraw_half_ms) ||
	    (now(c) % redraw_period_ms > redraw_half_ms && last_check % redraw_period_ms <= redraw_half_ms))
		self.redraw() = 1;
	last_check = now(c);
	if (self.redraw() && shown(c, self)) {
		self.redraw() = 0;
		self.as<::civ3::Window>().refresh(c);
	}
	if (now(c) - self.opened_at() > send_ms) send_due(c, self);
	if (mp_player::local_slot(c) > 0) {
		const int32_t slot = static_cast<int32_t>(direct<civ3::net::local_player_slot>(c));
		direct<engine::rect_set>(c, self.own_row(), 0x3c9, u32(0x23 * slot + 0x56), 0x18, 0x17);
	}
	if (const MessageHead m = MessageHead(c, direct<civ3::net::message_next>(c, static_cast<uint8_t>(1))); m && setup_kind(m.kind())) {
		direct<civ3::net::message_next>(c, static_cast<uint8_t>(0));
		direct<session_handle>(c, self, m);
		direct<civ3::net::message_return>(c, m.ptr().as<civ3::net::MessageHead>());
		platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_receiving_setup_message.ptr()));
	}
	if (self.counting_down()) count_down(c, self);
	self.last_poll() = now(c);
	return 1;
}

} // namespace civ3::net

CIV3_ADAPTER(mp_session_poll, civ3::net::session_poll);
