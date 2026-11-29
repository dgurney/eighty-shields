// The handler of the setup's messages (civ3/include/civ3/net/session.h,
// net/setup_messages.h): the records and the setup from the host, the log's
// lines, the files, and the countdown.

#include "civ3/engine/drawing.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/net/source_literals.h"
#include "civ3/engine/text.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/picker.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/multiplayer.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_close_window_received, "Close Window Received\n");
CIV3_STRING(str_load_tournament_error, "LOAD_TOURNAMENT_ERROR");

} // namespace source_literals
} // namespace

#include "civ3/game/biq/leader.h"
#include "civ3/net/layer.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/new_game.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario_load.h"
#include "civ3/net/mp_object_life.h"
#include "civ3/net/session.h"
#include "civ3/ui/popup.h"
#include "platform/process.h"
#include "platform/timer.h"
#include "civ3/game/state.h"
#include "civ3/ui/state.h"

namespace civ3::net {

namespace {

// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
void reset_mp() { reset(the_mp_object()); }

// The game's popup closed where it is shown.
void close_popup() {
	if (ui::get_popup_form() && civ3::engine::is_window_shown(ui::get_popup_form()))
		::civ3::Window(ui::get_popup_form().as<::civ3::Window>()).close();
}

// The machines of the records that have one not ready again.
void unready(MpSession self) {
	for (uint32_t k = 0; k < mp_player::records; ++k)
		if (mp_player::record(k).id()) self.ready()[k] = 0;
}

// Send this machine's repeat-production preference if its own record
// has not arrived since it joined.
void own_record_due(MpSession self) {
	const bool repeat = (the_game().preferences() & Game::repeat_unit_production) != 0;
	mp_player::record(static_cast<uint32_t>(mp_player::local_slot())).repeat_unit_production() = repeat;
	self.owes_record()[mp_player::local_slot()] = 1;
}

// That this machine has the game's files, to every machine (kind 0x69).
void send_ready() {
	SetupReadyMessage::Layout message_storage{};
	const SetupReadyMessage message = make_message<SetupReadyMessage>(message_storage);
	message.slot() = mp_player::local_slot();
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void take_player(MpSession self, SetupPlayerMessage m) {
	const int32_t slot = m.record().slot();
	std::memmove(civ3::raw_bytes(mp_player::record(static_cast<uint32_t>(slot)).ptr()), civ3::raw_bytes(m.record().ptr()), mp_player::size);
	self.redraw() = 1;
	if (m.head().from() == slot) {
		// The machine's own record.
		if (!self.joined()[slot]) own_record_due(self);
		self.joined()[m.record().slot()] = 1;
		self.joined_at()[m.record().slot()] = platform::timer::milliseconds();
		self.redraw() = 1;
	} else if (slot == mp_player::local_slot() && !self.joined()[m.record().slot()]) {
		own_record_due(self);
	}
}

// The host's setup, on a machine that does not host.
void take_game(MpSession self, SetupGameMessage m) {
	if (civ3::net::is_multiplayer_host()) return;
	const mp_setup::MpSetup s = mp_setup::the_mp_setup();
	const mp_setup::MpSetup in = m.setup();
	// A hotseat or e-mail game that is so no more: this machine's record a
	// machine's, the host's machine ready, and the people at the host's
	// machine its machines' or the AI.
	if (s.game_type() != in.game_type() && (s.game_type() == mp_setup::hotseat || s.game_type() == mp_setup::email) &&
	    in.game_type() != mp_setup::hotseat && in.game_type() != mp_setup::email) {
		mp_player::record(static_cast<uint32_t>(mp_player::local_slot())).kind() = mp_player::remote;
		send_player(self, mp_player::local_slot(), 0);
		self.ready()[1] = 1;
		for (uint32_t k = 1; k <= mp_player::machines; ++k) {
			const mp_player::Record r = mp_player::record(k);
			if (r.kind() == mp_player::person) r.kind() = r.id() ? mp_player::remote : mp_player::ai;
		}
	}
	if (s.game_kind() != in.game_kind()) {
		switch (in.game_kind()) {
		case mp_setup::saved_game:
			close_setup_pickers(self);
			self.sends_scenario() = 0;
			self.setup_changed() = 0;
			unready(self);
			break;
		case mp_setup::new_map:
			self.from_save() = 0;
			self.sends_scenario() = 0;
			self.setup_changed() = 0;
			scenario::load_default(the_scenario(), false);
			game::reset();
			reset_mp();
			civ3::the_map().civ_count() = civ3::clamp_int(8, 1, 0x1f);
			unready(self);
			send_ready();
			break;
		case mp_setup::tournament:
			reset_mp();
			if (!scenario_file_is_tournament()) {
				const Popup popup(ui::get_popup_form());
				popup.set_script_text(civ3::script_path().ptr(), ::source_literals::str_load_tournament_error.ptr(), -1, 0, 0, 0);
				ui::popup_show(popup, 0, 0);
			}
			break;
		default:
			reset_mp();
			self.from_save() = 0;
			self.sends_scenario() = 1;
			self.setup_changed() = 1;
			unready(self);
			break;
		}
	}
	// A scenario's (or, before the change, a tournament's) saved game that
	// changed.
	const auto scenario_kind = [&] { return in.game_kind() == mp_setup::scenario || s.game_kind() == mp_setup::tournament; };
	if (scenario_kind() && std::strcmp(self.setup_load_path().data(), in.load_path().data()) != 0) {
		self.setup_changed() = 1;
		self.setup_load_path().assign(in.load_path().view());
	}
	if (scenario_kind() && self.setup_changed()) {
		self.setup_changed() = 0;
		self.unknown_ccd() = 0;
		self.from_save() = 0;
		self.sends_scenario() = 1;
		unready(self);
	}
	std::memmove(civ3::raw_bytes(s.ptr()), civ3::raw_bytes(in.ptr()), sizeof(mp_setup::MpSetupLayout));
	session_make_speed_picker(self);
	self.redraw() = 1;
	if (in.version_major() == ::civ3::source_literals::version_major.get() &&
	    in.version_minor() == ::civ3::source_literals::version_minor.get())
		return;
	// Another version: this machine leaves.
	const uint32_t id = mp_player::record(civ3::net::local_player_slot()).id();
	const gaddr<char> name = mp_player::record(civ3::net::local_player_slot()).name().ptr();
	session_player_left(self, gaddr<const char>(name), id);
	self.result() = bad_version;
	self.as<::civ3::Window>().close();
	self.as<::civ3::Window>().end_modal();
}

// The countdown started by the host, on a machine that is shown and does not
// host.
void countdown(MpSession self) {
	platform::process::debug_output(civ3::host_text(::source_literals::str_close_window_received.ptr()));
	close_popup();
	if (!civ3::engine::is_window_shown(self) || mp_player::local_slot() == 1) return;
	for (const uint32_t l : {labels::begins_in_10, labels::cancel_countdown}) {
		civ3::temp_str()[0] = 0;
		const gaddr<const char> line = civ3::text_labels()[l / sizeof(uint32_t)].get();
		civ3::temp_str().append(civ3::chars(civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), line)));
		const uint32_t black = engine::color_from_rgb(0, 0, 0);
		session_add_line(self, civ3::temp_str().ptr().as<const char>(), black);
		self.redraw() = 1;
	}
	self.counting_down() = 1;
	self.countdown_began() = platform::timer::milliseconds();
	self.redraw() = 1;
}

// The setup's saved game, its query and its answer.
void take_save(MpSession self, SetupSaveMessage m) {
	if (!civ3::net::is_multiplayer_host()) {
		receive_save_file(self, m.data().ptr().as<const uint8_t>(), m.head().size() - head_size);
		self.from_save() = 1;
		records_take_save_players(self);
	}
	send_ready();
}

void query_save(MpSession self, SaveQueryMessage m) {
	uint8_t guid_storage[16]{};
	if (civ3::net::is_multiplayer_host()) return;
	// The GUID to look for, in the frame (save_present_with_guid reads it
	// there).
	const gaddr<uint8_t> guid = civ3::local_view<uint8_t[16]>(guid_storage).ptr();
	std::memmove(civ3::raw_bytes(guid), civ3::raw_bytes(m.guid().ptr()), 16);
	const bool present = save::save_present_with_guid(m.path().ptr().as<const char>(), gaddr<const uint8_t>(guid));
	if (present) {
		save::load_game_dialog(m.path().ptr().as<char>());
		self.from_save() = 1;
		records_take_save_players(self);
	}
	civ3::storage_t<SaveReplyMessage> reply_storage{};
	const SaveReplyMessage reply = civ3::local_view<SaveReplyMessage>(reply_storage);
	message_make(reply.head(), MessageKind::save_reply, uint32_t{sizeof(SaveReplyMessageLayout)}, 0u, int32_t{to_all});
	reply.slot() = mp_player::local_slot();
	reply.missing() = present ? 0 : 1;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_host)), reply.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	if (present) send_ready();
}

void answer_save(MpSession self, SaveReplyMessage m) {
	if (!civ3::net::is_multiplayer_host()) return;
	if (m.missing()) send_save_file(self, m.slot(), mp_setup::the_mp_setup().load_path().ptr().as<const char>());
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (static_cast<int32_t>(k) == mp_player::local_slot() || mp_player::record(k).kind() != mp_player::remote)
			send_player(self, static_cast<int32_t>(k), 0);
}

// The rules or the scenario's records' leaders, rules and difficulty taken
// into the records and the setup: the difficulty by its function, or as the
// scenario's handler inlines it (0x00490f09).
void take_scenario_setup(MpSession self, bool inline_difficulty) {
	self.unknown_73fc0() = 0;
	if (civ3::the_scenario().leader_count() > 0 &&
	    civ3::the_scenario().first_human_player() >= 0) {
		records_take_leaders();
		session_take_leader_civs(self);
		if (!inline_difficulty) {
			setup_take_difficulty();
		} else {
			const uint32_t human = static_cast<uint32_t>(civ3::the_scenario().first_human_player().get());
			const int32_t d = civ3::the_scenario().leaders()[human].difficulty();
			if (d != biq::Leader::default_difficulty) mp_setup::the_mp_setup().difficulty() = d;
		}
	}
	setup_take_game_rules();
	setup_take_rules_flags(self);
}

} // namespace

void session_handle(MpSession self, MessageHead message) {
	switch (message.kind()) {
	case MessageKind::setup_player: take_player(self, message.as<SetupPlayerMessage>()); return;
	case MessageKind::setup_game: take_game(self, message.as<SetupGameMessage>()); return;
	case MessageKind::setup_countdown: countdown(self); return;
	case MessageKind::setup_chat: {
		const SetupChatMessage m = message.as<SetupChatMessage>();
		session_add_line(self, m.text().ptr().as<const char>(), m.colour());
		self.redraw() = 1;
		return;
	}
	case MessageKind::setup_leave:
		close_popup();
		session_remove_player(self, message.as<SetupLeaveMessage>().slot());
		return;
	case MessageKind::setup_save: take_save(self, message.as<SetupSaveMessage>()); return;
	case MessageKind::setup_full:
		self.result() = full;
		self.as<::civ3::Window>().end_modal();
		return;
	case MessageKind::rules_file: {
		if (civ3::net::is_multiplayer_host()) return;
		const RulesFileMessage m = message.as<RulesFileMessage>();
		receive_rules_file(self, m.data().ptr().as<const uint8_t>(), m.size(), m.defaults());
		if (m.defaults() == 0) take_scenario_setup(self, false);
		send_ready();
		self.redraw() = 1;
		return;
	}
	case MessageKind::scenario_file: {
		if (!civ3::net::is_multiplayer_host()) {
			const ScenarioFileMessage m = message.as<ScenarioFileMessage>();
			self.sends_scenario() = 1;
			if (mp_player::local_slot() > 1) {
				mp_player::record(static_cast<uint32_t>(mp_player::local_slot())).ready() = 0;
				send_player(self, mp_player::local_slot(), 0);
			}
			receive_scenario_file(self, m.data().ptr().as<const uint8_t>(), m.size(), m.path().ptr().as<const char>());
			take_scenario_setup(self, true);
			self.redraw() = 1;
		}
		send_ready();
		return;
	}
	case MessageKind::setup_ready: {
		const int32_t slot = message.as<SetupReadyMessage>().slot();
		if (slot == 0)
			for (uint32_t k = 0; k < mp_player::records; ++k) self.ready()[k] = 1;
		for (int32_t k = slot; k > 0; --k) self.ready()[k] = 1;
		self.redraw() = 1;
		return;
	}
	case MessageKind::setup_records: {
		if (!civ3::net::is_multiplayer_host()) {
			// Each record through a copy in the frame (setup_records_copy).
			mp_player::RecordLayout record_storage{};
			const gaddr<mp_player::RecordLayout> copy = pointer_from_host<mp_player::RecordLayout>(&record_storage);
			for (uint32_t k = 0; k < mp_player::records; ++k) {
				const gaddr<mp_player::RecordLayout> from = setup_records_copy(message.as<SetupRecordsMessage>(), copy, static_cast<int32_t>(k))
				                          ;
				std::memmove(civ3::raw_bytes(mp_player::record(k).ptr()), civ3::raw_bytes(from), mp_player::size);
			}
			if (!self.joined()[mp_player::local_slot()]) self.owes_record()[mp_player::local_slot()] = 1;
		}
		self.redraw() = 1;
		return;
	}
	case MessageKind::save_query: query_save(self, message.as<SaveQueryMessage>()); return;
	case MessageKind::save_reply: answer_save(self, message.as<SaveReplyMessage>()); return;
	default: return;
	}
}

} // namespace civ3::net

