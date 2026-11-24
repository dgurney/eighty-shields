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
bool shown(rc::Cpu& c, uint32_t window) { return civ3::direct<civ3::engine::window_shown>(c,
	civ3::Window(c, window)) != 0; }
void reset_mp(rc::Cpu& c) { direct<reset>(c, the_mp_object(c)); }

// The game's popup closed where it is shown.
void close_popup(rc::Cpu& c) {
	if (direct<ui::get_popup_form>(c).addr && shown(c, direct<ui::get_popup_form>(c).addr))
		::civ3::Window(c, direct<ui::get_popup_form>(c).addr).close(c);
}

// The machines of the records that have one not ready again.
void unready(rc::Cpu& c, MpSession self) {
	for (uint32_t k = 0; k < mp_player::records; ++k)
		if (mp_player::record(c, k).id()) self.ready()[k] = 0;
}

// This machine's record takes its preference bit 17 and is due, where its
// own record has not come since it joined.
void own_record_due(rc::Cpu& c, MpSession self) {
	const uint32_t preferences = the_game(c).preferences();
	mp_player::record(c, u32(mp_player::local_slot(c))).unknown_638() = static_cast<uint8_t>(preferences >> 17 & 1);
	self.owes_record()[u32(mp_player::local_slot(c))] = 1;
}

// That this machine has the game's files, to every machine (kind 0x69).
void send_ready(rc::Cpu& c) {
	const SetupReadyMessage message = make_in_frame<SetupReadyMessage>(c);
	message.slot() = mp_player::local_slot(c);
	direct_at<civ3::net::message_send>(c, sizeof(SetupReadyMessageLayout), static_cast<int32_t>(u32(to_all)), civ3::net::MessageHead(c, message.addr), static_cast<uint32_t>(guaranteed));
}

void take_player(rc::Cpu& c, MpSession self, SetupPlayerMessage m) {
	const int32_t slot = m.record().slot();
	Bytes(c, mp_player::record(c, u32(slot)).addr).copy(Bytes(c, m.record().addr), mp_player::size);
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
				const uint32_t popup = direct<ui::get_popup_form>(c).addr;
				Popup(c, popup).set_script_text(c, civ3::script_path(c).addr, ::source_literals::str_load_tournament_error.ptr(), -1, 0, 0, 0);
				direct<ui::popup_show>(c, Popup(c, popup), 0, 0);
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
	if (scenario_kind() && std::strcmp(Bytes(c, self.setup_load_path().addr).str().data(), Bytes(c, in.load_path().addr).str().data()) != 0) {
		self.setup_changed() = 1;
		Bytes(c, self.setup_load_path().addr).strcpy(Bytes(c, in.load_path().addr));
	}
	if (scenario_kind() && self.setup_changed()) {
		self.setup_changed() = 0;
		self.unknown_ccd() = 0;
		self.from_save() = 0;
		self.sends_scenario() = 1;
		unready(c, self);
	}
	Bytes(c, s.addr).copy(Bytes(c, in.addr), sizeof(mp_setup::MpSetupLayout));
	direct<session_make_speed_picker>(c, self);
	self.redraw() = 1;
	if (in.version_major() == ::civ3::source_literals::version_major.get() &&
	    in.version_minor() == ::civ3::source_literals::version_minor.get())
		return;
	// Another version: this machine leaves.
	const uint32_t id = mp_player::record(c, direct<civ3::net::local_player_slot>(c)).id();
	const uint32_t name = mp_player::record(c, direct<civ3::net::local_player_slot>(c)).name().addr;
	direct<session_player_left>(c, self, gaddr<const char>(name), id);
	self.result() = bad_version;
	::civ3::Window(c, self.addr).close(c);
	::civ3::Window(c, self.addr).end_modal(c);
}

// The countdown started by the host, on a machine that is shown and does not
// host.
void countdown(rc::Cpu& c, MpSession self) {
	platform::process::debug_output(c, ::source_literals::str_close_window_received.ptr().addr);
	close_popup(c);
	if (!shown(c, self.addr) || mp_player::local_slot(c) == 1) return;
	for (const uint32_t l : {labels::begins_in_10, labels::cancel_countdown}) {
		civ3::temp_str(c).bytes()[0] = 0;
		const uint32_t line = Bytes(civ3::text_labels(c)).at<gaddr<const char>>(l).get();
		Bytes(c, civ3::temp_str(c).addr).strcat(Bytes(c, civ3::direct<civ3::engine::text_buffer_check_ptr>(c,
			civ3::StringPool(c, civ3::the_text_buffer(c).addr), line).addr));
		const uint32_t black = direct<engine::color_from_rgb>(c, 0, 0, 0);
		direct<session_add_line>(c, self, gaddr<const char>(civ3::temp_str(c).addr), black);
		self.redraw() = 1;
	}
	self.counting_down() = 1;
	self.countdown_began() = platform::timer::milliseconds(c);
	self.redraw() = 1;
}

// The setup's saved game, its query and its answer.
void take_save(rc::Cpu& c, MpSession self, SetupSaveMessage m) {
	if (!hosting(c)) {
		direct<receive_save_file>(c, self, gaddr<const uint8_t>(m.data().addr), m.head().size() - head_size);
		self.from_save() = 1;
		direct<records_take_save_players>(c, self);
	}
	send_ready(c);
}

void query_save(rc::Cpu& c, MpSession self, SaveQueryMessage m) {
	if (hosting(c)) return;
	// The GUID to look for, in the frame (save_present_with_guid reads it
	// there).
	constexpr uint32_t guid_at = 0x788;
	const uint32_t guid = Frame(c).local<uint8_t>(guid_at).addr;
	Bytes(c, guid).copy(Bytes(c, m.guid().addr), 16);
	const bool present = direct_at<save::save_present_with_guid>(c, guid_at, gaddr<const char>(m.path().addr),
	                                                           gaddr<const uint8_t>(guid));
	if (present) {
		direct_at<save::load_game_dialog>(c, guid_at, gaddr<char>(m.path().addr));
		self.from_save() = 1;
		direct_at<records_take_save_players>(c, guid_at, self);
	}
	const SaveReplyMessage reply = Frame(c).local<SaveReplyMessage>(guid_at + sizeof(SaveReplyMessageLayout));
	direct_at<message_make>(c, guid_at + sizeof(SaveReplyMessageLayout), reply.head(), MessageKind::save_reply,
	                        uint32_t{sizeof(SaveReplyMessageLayout)}, 0u, int32_t{to_all});
	reply.slot() = mp_player::local_slot(c);
	reply.missing() = present ? 0 : 1;
	direct_at<civ3::net::message_send>(c, guid_at + sizeof(SaveReplyMessageLayout), static_cast<int32_t>(u32(to_host)), civ3::net::MessageHead(c, reply.addr), static_cast<uint32_t>(guaranteed));
	if (present) send_ready(c);
}

void answer_save(rc::Cpu& c, MpSession self, SaveReplyMessage m) {
	if (!hosting(c)) return;
	if (m.missing()) direct<send_save_file>(c, self, m.slot(), gaddr<const char>(mp_setup::the_mp_setup(c).load_path().addr));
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
	case MessageKind::setup_player: take_player(c, self, SetupPlayerMessage(c, message.addr)); return;
	case MessageKind::setup_game: take_game(c, self, SetupGameMessage(c, message.addr)); return;
	case MessageKind::setup_countdown: countdown(c, self); return;
	case MessageKind::setup_chat: {
		const SetupChatMessage m(c, message.addr);
		direct<session_add_line>(c, self, gaddr<const char>(m.text().addr), m.colour());
		self.redraw() = 1;
		return;
	}
	case MessageKind::setup_leave:
		close_popup(c);
		direct<session_remove_player>(c, self, SetupLeaveMessage(c, message.addr).slot());
		return;
	case MessageKind::setup_save: take_save(c, self, SetupSaveMessage(c, message.addr)); return;
	case MessageKind::setup_full:
		self.result() = full;
		::civ3::Window(c, self.addr).end_modal(c);
		return;
	case MessageKind::rules_file: {
		if (hosting(c)) return;
		const RulesFileMessage m(c, message.addr);
		direct<receive_rules_file>(c, self, gaddr<const uint8_t>(m.data().addr), m.size(), m.defaults());
		if (m.defaults() == 0) take_scenario_setup(c, self, false);
		send_ready(c);
		self.redraw() = 1;
		return;
	}
	case MessageKind::scenario_file: {
		if (!hosting(c)) {
			const ScenarioFileMessage m(c, message.addr);
			self.sends_scenario() = 1;
			if (mp_player::local_slot(c) > 1) {
				mp_player::record(c, u32(mp_player::local_slot(c))).ready() = 0;
				direct<send_player>(c, self, mp_player::local_slot(c), 0);
			}
			direct<receive_scenario_file>(c, self, gaddr<const uint8_t>(m.data().addr), m.size(),
			                              gaddr<const char>(m.path().addr));
			take_scenario_setup(c, self, true);
			self.redraw() = 1;
		}
		send_ready(c);
		return;
	}
	case MessageKind::setup_ready: {
		const int32_t slot = SetupReadyMessage(c, message.addr).slot();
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
			const gaddr<mp_player::RecordLayout> copy(Frame(c).local<uint8_t>(copy_at).addr);
			for (uint32_t k = 0; k < mp_player::records; ++k) {
				const uint32_t from = direct_at<setup_records_copy>(c, copy_at, SetupRecordsMessage(c, message.addr),
				                                                    copy, static_cast<int32_t>(k))
				                          .addr;
				Bytes(c, mp_player::record(c, k).addr).copy(Bytes(c, from), mp_player::size);
			}
			if (!self.joined()[u32(mp_player::local_slot(c))]) self.owes_record()[u32(mp_player::local_slot(c))] = 1;
		}
		self.redraw() = 1;
		return;
	}
	case MessageKind::save_query: query_save(c, self, SaveQueryMessage(c, message.addr)); return;
	case MessageKind::save_reply: answer_save(c, self, SaveReplyMessage(c, message.addr)); return;
	default: return;
	}
}

} // namespace civ3::net

CIV3_ADAPTER(mp_session_handle, civ3::net::session_handle);
