// The setup's senders and the players' joining, leaving and chat
// (civ3/include/civ3/net/session.h): each message made in the frame
// (net/setup_messages.h) and sent to the machines of the records.

#include "civ3/ui/ui_styles.h"
#include "civ3/engine/state.h"
#include "civ3/net/state.h"
#include "civ3/engine/drawing.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/engine/text.h"
#include "civ3/net/source_literals.h"
#include "civ3/ui/picker.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/net/multiplayer.h"
#include "civ3/net/mp_setup.h"
#include "civ3/net/layer_globals.h"
#include "civ3/engine/files.h"
#include "civ3/guest/global.h"
#include "civ3/game/scenario.h"
#include "civ3/ui/mp_lobby.h"
#include "civ3/ui/name_list.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"

namespace {
namespace source_literals {

CIV3_STRING(str_chat_prompt, ":>  ");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/net/layer.h"
#include "civ3/game/labels.h"
#include "civ3/net/session.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"
#include "platform/timer.h"
#include "civ3/game/state.h"

#include <cstring>
#include <string>

namespace civ3::net {

namespace {

CIV3_GLOBAL(mp_records_pending, mp_records_pending, uint8_t);

char* label(uint32_t offset) {
	const char* const line = civ3::text_labels()[offset / sizeof(uint32_t)];
	return civ3::engine::text_buffer_check_ptr(&civ3::the_text_buffer(), line);
}

// A message of the setup, which begins with its head.
template <class M> void send_to(int32_t to, M* message) {
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), reinterpret_cast<MessageHead*>(message), static_cast<uint32_t>(guaranteed));
}

// A log's line to every machine but this one that has its record (kind 4),
// each made anew in the frame, the text copied to its NUL.
void line_to_machines(MpSession* self, const std::string& text, uint32_t colour) {
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (!mp_player::record(k)->id || !self->joined[k]) continue;
		SetupChatMessage message_storage{};
		SetupChatMessage* message = make_message<SetupChatMessage>(message_storage);
		// The text and its NUL: what runs past the field's 0x104 bytes lands
		// on colour, set next, and then past the message on the frame.
		if (text.size() < message->text.capacity)
			message->text.assign(text);
		else
			message->text.assign_n(text, message->text.capacity);
		message->colour = colour;
		send_to(static_cast<int32_t>(k), message);
	}
}

// "<name> <label>", as the screen's text holds it.
std::string name_line(MpSession* self, mp_player::Record* r, uint32_t offset) {
	civ3::FixedString<0x1000>& text = self->text;
	text[0] = 0;
	text.append(r->name.view());
	text.append((::civ3::source_literals::str_space.ptr()));
	text.append((label(offset)));
	return std::string(text.view());
}

} // namespace

} // namespace civ3::net

void civ3::MpSession::send_game_setup(int32_t) {
	if (!civ3::net::is_multiplayer_host()) return;
	net::SetupGameMessage message_storage{};
	net::SetupGameMessage* message = make_message<net::SetupGameMessage>(message_storage);
	mp_setup::MpSetup* s = &mp_setup::the_mp_setup();
	s->version_major = ::civ3::source_literals::version_major.get();
	s->version_minor = ::civ3::source_literals::version_minor.get();
	s->version_letter = ::civ3::source_literals::version_letter.get();
	civ3::ui::mp_session_describe();
	std::memmove(civ3::raw_bytes(&message->setup), civ3::raw_bytes(s), sizeof(mp_setup::MpSetup));
	// To every machine, once for each record that has a machine.
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(k)->id) net::send_to(net::to_all, message);
}

void civ3::MpSession::send_player(int32_t slot, int32_t) {
	net::SetupPlayerMessage message_storage{};
	net::SetupPlayerMessage* message = make_message<net::SetupPlayerMessage>(message_storage);
	if (mp_player::local_slot() != slot && !civ3::net::is_multiplayer_host()) return;
	civ3::session_lock().lock();
	mp_player::Record* r = mp_player::record(static_cast<uint32_t>(slot));
	// A machine's record yet to come leaves the lock held, as the original's
	// return past its leave does (0x0048fc01).
	if (!r->id && r->kind == mp_player::remote) return;
	std::memmove(civ3::raw_bytes(&message->record), civ3::raw_bytes(r), mp_player::size);
	message->record.slot = slot;
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(k)->id) net::send_to(static_cast<int32_t>(k), message);
	civ3::session_lock().unlock();
}

void civ3::MpSession::send_records(int32_t mode) {
	MpSession* self = this;
	const auto pending = [&]() -> auto& { return net::mp_records_pending(); };
	if (mode == 2) {
		pending() = 1;
		return;
	}
	if (mode == 1) {
		if (!pending()) return;
		pending() = 0;
	}
	self->send_game_setup(1);
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (!mp_player::record(k)->id) continue;
		net::SetupRecordsMessage message_storage{};
		net::SetupRecordsMessage* message = make_message<net::SetupRecordsMessage>(message_storage);
		// The records' array constructed and destroyed around the copy of
		// every record over it, as the original's.
		void* const records(&message->records);
		crt::eh_vector_constructor_iterator(records, mp_player::size, int32_t{mp_player::records}, &ui::mp_player_record_construct, &engine::biq_record_destruct_element);
		std::memmove(civ3::raw_bytes(records), civ3::raw_bytes(mp_player::record(0)), mp_player::size * mp_player::records);
		net::send_to(static_cast<int32_t>(k), message);
		crt::eh_vector_destructor_iterator(records, mp_player::size, int32_t{mp_player::records}, &engine::biq_record_destruct_element);
		if (!self->owes_files[k] || !civ3::net::is_multiplayer_host()) continue;
		if (mp_player::record(k)->id != net::mp_local_id()) {
			const int32_t kind = mp_setup::the_mp_setup().game_kind;
			if (kind == mp_setup::new_map) {
				net::send_rules_file(static_cast<int32_t>(k));
			} else if (kind == mp_setup::scenario || kind == mp_setup::tournament) {
				if (!self->joined[k]) self->owes_scenario[k] = 1;
				else self->send_scenario_file(static_cast<int32_t>(k));
			}
		}
		self->owes_files[k] = 0;
	}
}

void civ3::MpSession::add_player(const char* name, uint32_t id) {
	MpSession* self = this;
	if (!civ3::net::is_multiplayer_host()) return;
	civ3::session_lock().lock();
	// The first slot from 2 that no machine holds and nobody plays, or 9.
	uint32_t slot = 2;
	for (; slot <= mp_player::machines; ++slot) {
		mp_player::Record* r = mp_player::record(slot);
		if (r->kind == mp_player::open && r->id == 0) break;
	}
	if (net::mp_local_id() == id) slot = 1;
	if (slot > mp_player::machines || self->counting_down) {
		// The session full: a head alone of kind 8, from slot 1, to the
		// machine itself through the layer, past mp_message_send.
		net::MessageHead head_storage{};
		net::MessageHead* head = &head_storage;
		message_make(head, net::MessageKind{0}, 0u, 0u, int32_t{net::to_all});
		head->kind = net::MessageKind::setup_full;
		head->from = 1;
		head->to = net::to_host;
		head->send_flags = 0;
		head->to_id = id;
		civ3::net::layer_send(head);
		civ3::session_lock().unlock();
		return;
	}
	mp_player::Record* r = mp_player::record(slot);
	r->slot = static_cast<int32_t>(slot);
	r->player = static_cast<int32_t>(slot);
	r->civ = civ3::the_scenario().civilization_count;
	r->unknown_628 = 2;
	r->unknown_51c.assign((::civ3::source_literals::str_none.ptr()));
	r->ready = 0;
	r->kind = mp_player::remote;
	// strcpy: a name of 0x104 bytes, the most the layer carries
	// (layer.cpp's text), puts its NUL on formal_name's first byte.
	const std::string_view joined = name;
	if (joined.size() < r->name.capacity) {
		r->name.assign(joined);
	} else {
		r->name.assign_n(joined, r->name.capacity);
		r->formal_name[0] = 0;
	}
	r->id = id;
	self->owes_files[static_cast<int32_t>(slot)] = 1;
	const std::string line = net::name_line(self, r, labels::has_joined);
	if (slot == 1) {
		self->add_line(pointer_from_host<const char>(line.c_str()), MpSession::log_black);
	} else {
		net::line_to_machines(self, line, MpSession::log_black);
	}
	self->joined_at[static_cast<int32_t>(slot)] = platform::timer::milliseconds();
	if (static_cast<int32_t>(slot) == mp_player::local_slot()) {
		if (const int32_t own = mp_player::local_slot(); own > 0) {
			UiRect* marker = &self->own_row;
			marker->left = 0x3c9;
			marker->top = 0x23 * own + 0x56;
			marker->right = 0x3e1;
			marker->bottom = 0x23 * own + 0x56 + 0x17;
		}
	}
	if (self->from_save) self->owes_save_query[static_cast<int32_t>(slot)] = 1;
	if (self->sends_scenario) self->owes_scenario[static_cast<int32_t>(slot)] = 1;
	mp_setup::the_mp_setup().machine_count += 1;
	for (uint32_t k = 0; k < mp_player::records; ++k) self->owes_record[k] = 1;
	self->hosting = 1;
	civ3::session_lock().unlock();
}

void civ3::MpSession::player_left(const char*, uint32_t id) {
	MpSession* self = this;
	int32_t slot = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (mp_player::record(k)->id == id) {
			slot = static_cast<int32_t>(k);
			break;
		}
	}
	if (slot <= 0) return;
	const std::string line = net::name_line(self, mp_player::record(static_cast<uint32_t>(slot)), labels::has_left);
	if (slot == 1) {
		self->add_line(pointer_from_host<const char>(line.c_str()), MpSession::log_black);
	} else {
		net::line_to_machines(self, line, MpSession::log_black);
	}
	net::SetupLeaveMessage message_storage{};
	net::SetupLeaveMessage* message = make_message<net::SetupLeaveMessage>(message_storage);
	message->slot = slot;
	net::send_to(net::to_all, message);
}

void civ3::MpSession::send_chat() {
	MpSession* self = this;
	TextField* field = &self->chat_field;
	const char* const chat = (reinterpret_cast<const char*>(field->text));
	if (!*chat) return;
	// "<name>:>  <text>", the text cut to make 0x103 characters at most.
	std::string line(mp_player::record(static_cast<uint32_t>(mp_player::local_slot()))->name.view());
	line += (::source_literals::str_chat_prompt.ptr());
	const size_t room = 0x103u - static_cast<uint32_t>(line.size());
	const size_t length = std::strlen(chat);
	line.append(chat, room < length ? room : length);
	field->set_text(reinterpret_cast<int8_t*>(const_cast<char*>(::civ3::source_literals::str_none.ptr())));
	// The chat's colour, RGB555's (the original asks jgl's IsRGB565 for each,
	// which answers 0).
	net::line_to_machines(self, line, 0x80007fd9);
}

void civ3::MpSession::make_speed_picker() {
	MpSession* self = this;
	if (!civ3::net::is_multiplayer_host()) return;
	Picker* p = self->speed_picker();
	// The drop list's choices emptied.
	ListBox* list = p->drop()->box();
	ListBoxBase* base = list->base();
	base->rows.clear_names();
	base->selected = 0;
	list->top = 0;
	list->lines = 0;
	char* const text = self->text.ptr();
	int32_t id = 0;
	for (uint32_t l = labels::speed_slow; l < labels::speed_end; l += 4, ++id) {
		self->text.assign((net::label(l)));
		p->add(text, id);
	}
	if (mp_setup::the_mp_setup().game_type != 2) {
		self->text.assign((net::label(labels::none)));
		p->add(text, id);
	}
	p->create(0x2c, 0x104, 0x111, 0x96u, static_cast<Window*>(self), 0u);
	DrawingFont* font = ui::font_get(0xe, 0);
	DrawingFont* none = nullptr;
	engine::surface_set_font(&p->field, font, none, none, none);
	// The dword after the picker, of the screen's slot of it.
	static_cast<MpSetupSlot*>(p)->id = 2;
	p->select(mp_setup::the_mp_setup().turn_timer);
	p->reset();
}

