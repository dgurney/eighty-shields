// The handler of the setup's messages (civ3/include/civ3/net/session.h,
// net/setup_messages.h): the records and the setup from the host, the log's
// lines, the files, and the countdown.

#include "civ3/engine/native/drawing_helpers.h"
#include "civ3/net/source_literals.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/game/clamp.h"
#include "civ3/ui/controls.h"
#include "civ3/ui/native/picker.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/multiplayer.h"
#include "civ3/guest/bytes.h"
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


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool hosting(rc::Cpu& c) { return static_cast<uint8_t>(civ3::direct<civ3::net::is_multiplayer_host>(c)) != 0; }
// Whether the screen's window is shown: a view of a class that begins with
// its window, or a pointer to one.
template <class V> bool shown(rc::Cpu& c, V screen) {
	return civ3::direct<civ3::engine::window_shown>(c, screen.template as<Window>()) != 0;
}
template <class V> bool shown(rc::Cpu& c, gaddr<V> screen) { return shown(c, Window(c, screen.template as<Window>())); }
void reset_mp(rc::Cpu& c) { direct<reset>(c, the_mp_object(c)); }

// The game's popup closed where it is shown.
void close_popup(rc::Cpu& c) {
	if (direct<ui::get_popup_form>(c) && shown(c, direct<ui::get_popup_form>(c)))
		::civ3::Window(c, direct<ui::get_popup_form>(c).as<::civ3::Window>()).close(c);
}

// The machines of the records that have one not ready again.
void unready(rc::Cpu& c, MpSession self) {
	for (uint32_t k = 0; k < mp_player::records; ++k)
		if (mp_player::record(c, k).id()) self.ready()[k] = 0;
}

// Send this machine's repeat-production preference if its own record
// has not arrived since it joined.
void own_record_due(rc::Cpu& c, MpSession self) {
	const bool repeat = (the_game(c).preferences() & Game::repeat_unit_production) != 0;
	mp_player::record(c, u32(mp_player::local_slot(c))).repeat_unit_production() = repeat;
	self.owes_record()[u32(mp_player::local_slot(c))] = 1;
}

// That this machine has the game's files, to every machine (kind 0x69).
void send_ready(rc::Cpu& c) {
	SetupReadyMessage::Layout message_storage{};
	const SetupReadyMessage message = make_message<SetupReadyMessage>(c, message_storage);
	message.slot() = mp_player::local_slot(c);
	direct_at<civ3::net::message_send>(c, sizeof(SetupReadyMessageLayout), static_cast<int32_t>(u32(to_all)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
}

void take_player(rc::Cpu& c, MpSession self, SetupPlayerMessage m) {
	const int32_t slot = m.record().slot();
	civ3::bytes_of(mp_player::record(c, u32(slot))).copy(civ3::bytes_of(m.record()), mp_player::size);
	self.redraw() = 1;
	if (m.head().from() == slot) {
		// The machine's own record.
		if (!self.joined()[u32(slot)]) own_record_due(c, self);
		self.joined()[u32(m.record().slot())] = 1;
		self.joined_at()[u32(m.record().slot())] = platform::timer::milliseconds(c);
		self.redraw() = 1;
	} else if (slot == mp_player::local_slot(c) && !self.joined()[u32(m.record().slot())]) {
		own_record_due(c, self);
	}
}

// The host's setup, on a machine that does not host.
void take_game(rc::Cpu& c, MpSession self, SetupGameMessage m) {
	if (hosting(c)) return;
	const mp_setup::MpSetup s = mp_setup::the_mp_setup(c);
	const mp_setup::MpSetup in = m.setup();
	// A hotseat or e-mail game that is so no more: this machine's record a
	// machine's, the host's machine ready, and the people at the host's
	// machine its machines' or the AI.
	if (s.game_type() != in.game_type() && (s.game_type() == mp_setup::hotseat || s.game_type() == mp_setup::email) &&
	    in.game_type() != mp_setup::hotseat && in.game_type() != mp_setup::email) {
		mp_player::record(c, u32(mp_player::local_slot(c))).kind() = mp_player::remote;
		direct<send_player>(c, self, mp_player::local_slot(c), 0);
		self.ready()[1] = 1;
		for (uint32_t k = 1; k <= mp_player::machines; ++k) {
			const mp_player::Record r = mp_player::record(c, k);
			if (r.kind() == mp_player::person) r.kind() = r.id() ? mp_player::remote : mp_player::ai;
		}
	}
	if (s.game_kind() != in.game_kind()) {
		switch (in.game_kind()) {
		case mp_setup::saved_game:
			close_setup_pickers(c, self);
			self.sends_scenario() = 0;
			self.setup_changed() = 0;
			unready(c, self);
			break;
		case mp_setup::new_map:
			self.from_save() = 0;
			self.sends_scenario() = 0;
			self.setup_changed() = 0;
			direct<scenario::load_default>(c, the_scenario(c), false);
			direct<game::reset>(c);
			reset_mp(c);
			civ3::the_map(c).civ_count() = civ3::direct<civ3::clamp_int>(c, 8, 1, 0x1f);
			unready(c, self);
			send_ready(c);
			break;
		case mp_setup::tournament:
			reset_mp(c);
			if (!direct<scenario_file_is_tournament>(c)) {
				const Popup popup(c, direct<ui::get_popup_form>(c));
				popup.set_script_text(c, civ3::script_path(c).ptr(), ::source_literals::str_load_tournament_error.ptr(), -1, 0, 0, 0);
				direct<ui::popup_show>(c, popup, 0, 0);
			}
			break;
		default:
			reset_mp(c);
			self.from_save() = 0;
			self.sends_scenario() = 1;
			self.setup_changed() = 1;
			unready(c, self);
			break;
		}
	}
	// A scenario's (or, before the change, a tournament's) saved game that
	// changed.
	const auto scenario_kind = [&] { return in.game_kind() == mp_setup::scenario || s.game_kind() == mp_setup::tournament; };
	if (scenario_kind() && std::strcmp(civ3::bytes_of(self.setup_load_path()).str().data(), civ3::bytes_of(in.load_path()).str().data()) != 0) {
		self.setup_changed() = 1;
		civ3::bytes_of(self.setup_load_path()).strcpy(civ3::bytes_of(in.load_path()));
	}
	if (scenario_kind() && self.setup_changed()) {
		self.setup_changed() = 0;
		self.unknown_ccd() = 0;
		self.from_save() = 0;
		self.sends_scenario() = 1;
		unready(c, self);
	}
	civ3::bytes_of(s).copy(civ3::bytes_of(in), sizeof(mp_setup::MpSetupLayout));
	direct<session_make_speed_picker>(c, self);
	self.redraw() = 1;
	if (in.version_major() == ::civ3::source_literals::version_major.get() &&
	    in.version_minor() == ::civ3::source_literals::version_minor.get())
		return;
	// Another version: this machine leaves.
	const uint32_t id = mp_player::record(c, direct<civ3::net::local_player_slot>(c)).id();
	const gaddr<char> name = mp_player::record(c, direct<civ3::net::local_player_slot>(c)).name().ptr();
	direct<session_player_left>(c, self, gaddr<const char>(name), id);
	self.result() = bad_version;
	self.as<::civ3::Window>().close(c);
	self.as<::civ3::Window>().end_modal(c);
}

// The countdown started by the host, on a machine that is shown and does not
// host.
void countdown(rc::Cpu& c, MpSession self) {
	platform::process::debug_output(c, civ3::host_text(c, ::source_literals::str_close_window_received.ptr()));
	close_popup(c);
	if (!shown(c, self) || mp_player::local_slot(c) == 1) return;
	for (const uint32_t l : {labels::begins_in_10, labels::cancel_countdown}) {
		civ3::temp_str(c).bytes()[0] = 0;
		const gaddr<const char> line = civ3::text_labels(c)[l / sizeof(uint32_t)].get();
		civ3::bytes_of(civ3::temp_str(c)).strcat(Bytes(c, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
			civ3::the_text_buffer(c), line)));
		const uint32_t black = direct<engine::color_from_rgb>(c, 0, 0, 0);
		direct<session_add_line>(c, self, civ3::temp_str(c).ptr().as<const char>(), black);
		self.redraw() = 1;
	}
	self.counting_down() = 1;
	self.countdown_began() = platform::timer::milliseconds(c);
	self.redraw() = 1;
}

// The setup's saved game, its query and its answer.
void take_save(rc::Cpu& c, MpSession self, SetupSaveMessage m) {
	if (!hosting(c)) {
		direct<receive_save_file>(c, self, m.data().ptr().as<const uint8_t>(), m.head().size() - head_size);
		self.from_save() = 1;
		direct<records_take_save_players>(c, self);
	}
	send_ready(c);
}

void query_save(rc::Cpu& c, MpSession self, SaveQueryMessage m) {
	uint8_t guid_storage[16]{};
	if (hosting(c)) return;
	// The GUID to look for, in the frame (save_present_with_guid reads it
	// there).
	constexpr uint32_t guid_at = 0x788;
	const gaddr<uint8_t> guid = civ3::local_view<uint8_t[16]>(guid_storage).ptr();
	Bytes(c, guid).copy(civ3::bytes_of(m.guid()), 16);
	const bool present = direct_at<save::save_present_with_guid>(c, guid_at, m.path().ptr().as<const char>(),
	                                                           gaddr<const uint8_t>(guid));
	if (present) {
		direct_at<save::load_game_dialog>(c, guid_at, m.path().ptr().as<char>());
		self.from_save() = 1;
		direct_at<records_take_save_players>(c, guid_at, self);
	}
	civ3::storage_t<SaveReplyMessage> reply_storage{};
	const SaveReplyMessage reply = civ3::local_view<SaveReplyMessage>(reply_storage);
	direct_at<message_make>(c, guid_at + sizeof(SaveReplyMessageLayout), reply.head(), MessageKind::save_reply,
	                        uint32_t{sizeof(SaveReplyMessageLayout)}, 0u, int32_t{to_all});
	reply.slot() = mp_player::local_slot(c);
	reply.missing() = present ? 0 : 1;
	direct_at<civ3::net::message_send>(c, guid_at + sizeof(SaveReplyMessageLayout), static_cast<int32_t>(u32(to_host)), reply.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
	if (present) send_ready(c);
}

void answer_save(rc::Cpu& c, MpSession self, SaveReplyMessage m) {
	if (!hosting(c)) return;
	if (m.missing()) direct<send_save_file>(c, self, m.slot(), mp_setup::the_mp_setup(c).load_path().ptr().as<const char>());
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (static_cast<int32_t>(k) == mp_player::local_slot(c) || mp_player::record(c, k).kind() != mp_player::remote)
			direct<send_player>(c, self, static_cast<int32_t>(k), 0);
}

// The rules or the scenario's records' leaders, rules and difficulty taken
// into the records and the setup: the difficulty by its function, or as the
// scenario's handler inlines it (0x00490f09).
void take_scenario_setup(rc::Cpu& c, MpSession self, bool inline_difficulty) {
	self.unknown_73fc0() = 0;
	if (civ3::the_scenario(c).leader_count() > 0 &&
	    civ3::the_scenario(c).first_human_player() >= 0) {
		direct<records_take_leaders>(c);
		direct<session_take_leader_civs>(c, self);
		if (!inline_difficulty) {
			direct<setup_take_difficulty>(c);
		} else {
			const uint32_t human = static_cast<uint32_t>(civ3::the_scenario(c).first_human_player().get());
			const int32_t d = civ3::the_scenario(c).leaders()[human].difficulty();
			if (d != biq::Leader::default_difficulty) mp_setup::the_mp_setup(c).difficulty() = d;
		}
	}
	direct<setup_take_game_rules>(c);
	direct<setup_take_rules_flags>(c, self);
}

} // namespace

void session_handle(rc::Cpu& c, MpSession self, MessageHead message) {
	switch (message.kind()) {
	case MessageKind::setup_player: take_player(c, self, message.as<SetupPlayerMessage>()); return;
	case MessageKind::setup_game: take_game(c, self, message.as<SetupGameMessage>()); return;
	case MessageKind::setup_countdown: countdown(c, self); return;
	case MessageKind::setup_chat: {
		const SetupChatMessage m = message.as<SetupChatMessage>();
		direct<session_add_line>(c, self, m.text().ptr().as<const char>(), m.colour());
		self.redraw() = 1;
		return;
	}
	case MessageKind::setup_leave:
		close_popup(c);
		direct<session_remove_player>(c, self, message.as<SetupLeaveMessage>().slot());
		return;
	case MessageKind::setup_save: take_save(c, self, message.as<SetupSaveMessage>()); return;
	case MessageKind::setup_full:
		self.result() = full;
		self.as<::civ3::Window>().end_modal(c);
		return;
	case MessageKind::rules_file: {
		if (hosting(c)) return;
		const RulesFileMessage m = message.as<RulesFileMessage>();
		direct<receive_rules_file>(c, self, m.data().ptr().as<const uint8_t>(), m.size(), m.defaults());
		if (m.defaults() == 0) take_scenario_setup(c, self, false);
		send_ready(c);
		self.redraw() = 1;
		return;
	}
	case MessageKind::scenario_file: {
		if (!hosting(c)) {
			const ScenarioFileMessage m = message.as<ScenarioFileMessage>();
			self.sends_scenario() = 1;
			if (mp_player::local_slot(c) > 1) {
				mp_player::record(c, u32(mp_player::local_slot(c))).ready() = 0;
				direct<send_player>(c, self, mp_player::local_slot(c), 0);
			}
			direct<receive_scenario_file>(c, self, m.data().ptr().as<const uint8_t>(), m.size(),
			                              m.path().ptr().as<const char>());
			take_scenario_setup(c, self, true);
			self.redraw() = 1;
		}
		send_ready(c);
		return;
	}
	case MessageKind::setup_ready: {
		const int32_t slot = message.as<SetupReadyMessage>().slot();
		if (slot == 0)
			for (uint32_t k = 0; k < mp_player::records; ++k) self.ready()[k] = 1;
		for (int32_t k = slot; k > 0; --k) self.ready()[u32(k)] = 1;
		self.redraw() = 1;
		return;
	}
	case MessageKind::setup_records: {
		if (!hosting(c)) {
			// Each record through a copy in the frame (setup_records_copy).
			constexpr uint32_t copy_at = 0x63c;
			mp_player::RecordLayout record_storage{};
			const gaddr<mp_player::RecordLayout> copy = pointer_from_host<mp_player::RecordLayout>(c, &record_storage);
			for (uint32_t k = 0; k < mp_player::records; ++k) {
				const gaddr<mp_player::RecordLayout> from = direct_at<setup_records_copy>(c, copy_at, message.as<SetupRecordsMessage>(),
				                                                    copy, static_cast<int32_t>(k))
				                          ;
				civ3::bytes_of(mp_player::record(c, k)).copy(Bytes(c, from), mp_player::size);
			}
			if (!self.joined()[u32(mp_player::local_slot(c))]) self.owes_record()[u32(mp_player::local_slot(c))] = 1;
		}
		self.redraw() = 1;
		return;
	}
	case MessageKind::save_query: query_save(c, self, message.as<SaveQueryMessage>()); return;
	case MessageKind::save_reply: answer_save(c, self, message.as<SaveReplyMessage>()); return;
	default: return;
	}
}

} // namespace civ3::net

CIV3_ADAPTER(mp_session_handle, civ3::net::session_handle);
