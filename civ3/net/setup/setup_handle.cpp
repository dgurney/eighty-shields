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
#include "civ3/globals.h"
#include "civ3/game/map.h"
#include "civ3/game/scenario.h"
#include "civ3/exe_names.h"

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

void reset_mp() { the_mp_object().MpObject::reset(); }

// The game's popup closed where it is shown.
void close_popup() {
	if (ui::get_popup_form() && civ3::engine::is_window_shown(ui::get_popup_form()))
		static_cast<::civ3::Window*>(ui::get_popup_form())->close();
}

// The machines of the records that have one not ready again.
void unready(MpSession* self) {
	for (uint32_t k = 0; k < mp_player::records; ++k)
		if (mp_player::record(k)->id) self->ready[k] = 0;
}

// Send this machine's repeat-production preference if its own record
// has not arrived since it joined.
void own_record_due(MpSession* self) {
	const bool repeat = (the_game().preferences & Game::repeat_unit_production) != 0;
	mp_player::record(static_cast<uint32_t>(mp_player::local_slot()))->repeat_unit_production = repeat;
	self->owes_record[mp_player::local_slot()] = 1;
}

// That this machine has the game's files, to every machine (kind 0x69).
void send_ready() {
	SetupReadyMessage message_storage{};
	SetupReadyMessage* message = make_message<SetupReadyMessage>(message_storage);
	message->slot = mp_player::local_slot();
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_all)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(guaranteed));
}

void take_player(MpSession* self, SetupPlayerMessage* m) {
	const int32_t slot = m->record.slot;
	std::memmove(civ3::raw_bytes(mp_player::record(static_cast<uint32_t>(slot))), civ3::raw_bytes(&m->record), mp_player::size);
	self->redraw = 1;
	if (m->head.from == slot) {
		// The machine's own record.
		if (!self->joined[slot]) own_record_due(self);
		self->joined[m->record.slot] = 1;
		self->joined_at[m->record.slot] = platform::timer::milliseconds();
		self->redraw = 1;
	} else if (slot == mp_player::local_slot() && !self->joined[m->record.slot]) {
		own_record_due(self);
	}
}

// The host's setup, on a machine that does not host.
void take_game(MpSession* self, SetupGameMessage* m) {
	if (civ3::net::is_multiplayer_host()) return;
	mp_setup::MpSetup* s = &mp_setup::the_mp_setup();
	mp_setup::MpSetup* in = &m->setup;
	// A hotseat or e-mail game that is so no more: this machine's record a
	// machine's, the host's machine ready, and the people at the host's
	// machine its machines' or the AI.
	if (s->game_type != in->game_type && (s->game_type == mp_setup::hotseat || s->game_type == mp_setup::email) &&
	    in->game_type != mp_setup::hotseat && in->game_type != mp_setup::email) {
		mp_player::record(static_cast<uint32_t>(mp_player::local_slot()))->kind = mp_player::remote;
		self->send_player(mp_player::local_slot(), 0);
		self->ready[1] = 1;
		for (uint32_t k = 1; k <= mp_player::machines; ++k) {
			mp_player::Record* r = mp_player::record(k);
			if (r->kind == mp_player::person) r->kind = r->id ? mp_player::remote : mp_player::ai;
		}
	}
	if (s->game_kind != in->game_kind) {
		switch (in->game_kind) {
		case mp_setup::saved_game:
			self->close_setup_pickers();
			self->sends_scenario = 0;
			self->setup_changed = 0;
			unready(self);
			break;
		case mp_setup::new_map:
			self->from_save = 0;
			self->sends_scenario = 0;
			self->setup_changed = 0;
			the_scenario().load_default(civ3::game_state, false);
			game::reset(civ3::game_state);
			reset_mp();
			civ3::the_map().civ_count = civ3::clamp_int(8, 1, 0x1f);
			unready(self);
			send_ready();
			break;
		case mp_setup::tournament:
			reset_mp();
			if (!scenario_file_is_tournament()) {
				Popup* popup(ui::get_popup_form());
				popup->set_script_text(civ3::script_path().ptr(), ::source_literals::str_load_tournament_error.ptr(), -1, 0, 0, 0);
				popup->show(0, 0);
			}
			break;
		default:
			reset_mp();
			self->from_save = 0;
			self->sends_scenario = 1;
			self->setup_changed = 1;
			unready(self);
			break;
		}
	}
	// A scenario's (or, before the change, a tournament's) saved game that
	// changed.
	const auto scenario_kind = [&] { return in->game_kind == mp_setup::scenario || s->game_kind == mp_setup::tournament; };
	if (scenario_kind() && std::strcmp(self->setup_load_path.data(), in->load_path.data()) != 0) {
		self->setup_changed = 1;
		self->setup_load_path.assign(in->load_path.view());
	}
	if (scenario_kind() && self->setup_changed) {
		self->setup_changed = 0;
		self->unknown_ccd = 0;
		self->from_save = 0;
		self->sends_scenario = 1;
		unready(self);
	}
	std::memmove(civ3::raw_bytes(s), civ3::raw_bytes(in), sizeof(mp_setup::MpSetup));
	self->make_speed_picker();
	self->redraw = 1;
	if (in->version_major == ::civ3::source_literals::version_major.get() &&
	    in->version_minor == ::civ3::source_literals::version_minor.get())
		return;
	// Another version: this machine leaves.
	const uint32_t id = mp_player::record(civ3::net::local_player_slot())->id;
	char* const name = mp_player::record(civ3::net::local_player_slot())->name.ptr();
	self->player_left(static_cast<const char*>(name), id);
	self->result = bad_version;
	static_cast<::civ3::Window*>(self)->close();
	static_cast<::civ3::Window*>(self)->end_modal();
}

// The countdown started by the host, on a machine that is shown and does not
// host.
void countdown(MpSession* self) {
	platform::process::debug_output(civ3::host_text(::source_literals::str_close_window_received.ptr()));
	close_popup();
	if (!civ3::engine::is_window_shown(self) || mp_player::local_slot() == 1) return;
	for (const uint32_t l : {labels::begins_in_10, labels::cancel_countdown}) {
		civ3::temp_str()[0] = 0;
		const char* const line = civ3::text_labels()[l / sizeof(uint32_t)];
		civ3::temp_str().append((civ3::the_text_buffer().check_ptr(line)));
		const uint32_t black = engine::color_from_rgb(0, 0, 0);
		self->add_line(static_cast<const char*>(civ3::temp_str().ptr()), black);
		self->redraw = 1;
	}
	self->counting_down = 1;
	self->countdown_began = platform::timer::milliseconds();
	self->redraw = 1;
}

// The setup's saved game, its query and its answer.
void take_save(MpSession* self, SetupSaveMessage* m) {
	if (!civ3::net::is_multiplayer_host()) {
		self->receive_save_file(reinterpret_cast<const uint8_t*>(&m->data), m->head.size - head_size);
		self->from_save = 1;
		self->take_save_players();
	}
	send_ready();
}

void query_save(MpSession* self, SaveQueryMessage* m) {
	uint8_t guid_storage[16]{};
	if (civ3::net::is_multiplayer_host()) return;
	// The GUID to look for, in the frame (save_present_with_guid reads it
	// there).
	uint8_t* const guid = guid_storage;
	std::memmove(civ3::raw_bytes(guid), civ3::raw_bytes(&m->guid), 16);
	const bool present = save::save_present_with_guid(static_cast<const char*>(m->path.ptr()), static_cast<const uint8_t*>(guid));
	if (present) {
		save::load_game_dialog(civ3::game_state, m->path.ptr());
		self->from_save = 1;
		self->take_save_players();
	}
	SaveReplyMessage reply_storage{};
	SaveReplyMessage* reply = &reply_storage;
	reply->head.MessageHead::make(MessageKind::save_reply, uint32_t{sizeof(SaveReplyMessage)}, 0u, int32_t{to_all});
	reply->slot = mp_player::local_slot();
	reply->missing = present ? 0 : 1;
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to_host)), reinterpret_cast<civ3::net::MessageHead*>(reply), static_cast<uint32_t>(guaranteed));
	if (present) send_ready();
}

void answer_save(MpSession* self, SaveReplyMessage* m) {
	if (!civ3::net::is_multiplayer_host()) return;
	if (m->missing) self->send_save_file(m->slot, static_cast<const char*>(mp_setup::the_mp_setup().load_path.ptr()));
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (static_cast<int32_t>(k) == mp_player::local_slot() || mp_player::record(k)->kind != mp_player::remote)
			self->send_player(static_cast<int32_t>(k), 0);
}

// The rules or the scenario's records' leaders, rules and difficulty taken
// into the records and the setup: the difficulty by its function, or as the
// scenario's handler inlines it (0x00490f09).
void take_scenario_setup(MpSession* self, bool inline_difficulty) {
	self->unknown_73fc0 = 0;
	if (civ3::the_scenario().leader_count > 0 &&
	    civ3::the_scenario().first_human_player >= 0) {
		records_take_leaders();
		self->take_leader_civs();
		if (!inline_difficulty) {
			setup_take_difficulty();
		} else {
			const uint32_t human = static_cast<uint32_t>(civ3::the_scenario().first_human_player);
			const int32_t d = civ3::the_scenario().leaders[human].difficulty;
			if (d != biq::Leader::default_difficulty) mp_setup::the_mp_setup().difficulty = d;
		}
	}
	setup_take_game_rules();
	self->take_rules_flags();
}

} // namespace

} // namespace civ3::net

void civ3::MpSession::handle(net::MessageHead* message) {
	MpSession* self = this;
	switch (message->kind) {
	case net::MessageKind::setup_player: net::take_player(self, reinterpret_cast<net::SetupPlayerMessage*>(message)); return;
	case net::MessageKind::setup_game: net::take_game(self, reinterpret_cast<net::SetupGameMessage*>(message)); return;
	case net::MessageKind::setup_countdown: net::countdown(self); return;
	case net::MessageKind::setup_chat: {
		net::SetupChatMessage* m = reinterpret_cast<net::SetupChatMessage*>(message);
		self->add_line(static_cast<const char*>(m->text.ptr()), m->colour);
		self->redraw = 1;
		return;
	}
	case net::MessageKind::setup_leave:
		net::close_popup();
		self->remove_player(reinterpret_cast<net::SetupLeaveMessage*>(message)->slot);
		return;
	case net::MessageKind::setup_save: net::take_save(self, reinterpret_cast<net::SetupSaveMessage*>(message)); return;
	case net::MessageKind::setup_full:
		self->result = net::full;
		static_cast<::civ3::Window*>(self)->end_modal();
		return;
	case net::MessageKind::rules_file: {
		if (civ3::net::is_multiplayer_host()) return;
		net::RulesFileMessage* m = reinterpret_cast<net::RulesFileMessage*>(message);
		self->receive_rules_file(reinterpret_cast<const uint8_t*>(&m->data), m->size, m->defaults);
		if (m->defaults == 0) net::take_scenario_setup(self, false);
		net::send_ready();
		self->redraw = 1;
		return;
	}
	case net::MessageKind::scenario_file: {
		if (!civ3::net::is_multiplayer_host()) {
			net::ScenarioFileMessage* m = reinterpret_cast<net::ScenarioFileMessage*>(message);
			self->sends_scenario = 1;
			if (mp_player::local_slot() > 1) {
				mp_player::record(static_cast<uint32_t>(mp_player::local_slot()))->ready = 0;
				self->send_player(mp_player::local_slot(), 0);
			}
			self->receive_scenario_file(reinterpret_cast<const uint8_t*>(&m->data), m->size, static_cast<const char*>(m->path.ptr()));
			net::take_scenario_setup(self, true);
			self->redraw = 1;
		}
		net::send_ready();
		return;
	}
	case net::MessageKind::setup_ready: {
		const int32_t slot = reinterpret_cast<net::SetupReadyMessage*>(message)->slot;
		if (slot == 0)
			for (uint32_t k = 0; k < mp_player::records; ++k) self->ready[k] = 1;
		for (int32_t k = slot; k > 0; --k) self->ready[k] = 1;
		self->redraw = 1;
		return;
	}
	case net::MessageKind::setup_records: {
		if (!civ3::net::is_multiplayer_host()) {
			// Each record through a copy in the frame (SetupRecordsMessage::copy_record).
			ZeroFilled<mp_player::Record> record_storage;
			mp_player::Record* copy = record_storage.get();
			for (uint32_t k = 0; k < mp_player::records; ++k) {
				mp_player::Record* from = (reinterpret_cast<net::SetupRecordsMessage*>(message))->SetupRecordsMessage::copy_record(copy, static_cast<int32_t>(k))
				                          ;
				std::memmove(civ3::raw_bytes(mp_player::record(k)), civ3::raw_bytes(from), mp_player::size);
			}
			if (!self->joined[mp_player::local_slot()]) self->owes_record[mp_player::local_slot()] = 1;
		}
		self->redraw = 1;
		return;
	}
	case net::MessageKind::save_query: net::query_save(self, reinterpret_cast<net::SaveQueryMessage*>(message)); return;
	case net::MessageKind::save_reply: net::answer_save(self, reinterpret_cast<net::SaveReplyMessage*>(message)); return;
	default: return;
	}
}

