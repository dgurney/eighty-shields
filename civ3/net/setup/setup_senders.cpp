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
#include "civ3/guest/frame.h"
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

gaddr<char> label(uint32_t offset) {
	const gaddr<const char> line = civ3::text_labels()[offset / sizeof(uint32_t)].get();
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), line);
}

// A message of the setup, which begins with its head.
template <class M> void send(int32_t to, M message) {
	civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), message.template as<MessageHead>(), static_cast<uint32_t>(guaranteed));
}

// A log's line to every machine but this one that has its record (kind 4),
// each made anew in the frame, the text copied to its NUL.
void line_to_machines(MpSession self, const std::string& text, uint32_t colour) {
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (!mp_player::record(k).id() || !self.joined()[k]) continue;
		SetupChatMessage::Layout message_storage{};
		const SetupChatMessage message = make_message<SetupChatMessage>(message_storage);
		// The text and its NUL: what runs past the field's 0x104 bytes lands
		// on colour, set next, and then past the message on the frame.
		if (text.size() < message.text().capacity)
			message.text().assign(text);
		else
			message.text().assign_n(text, message.text().capacity);
		message.colour() = colour;
		send(static_cast<int32_t>(k), message);
	}
}

// "<name> <label>", as the screen's text holds it.
std::string name_line(MpSession self, mp_player::Record r, uint32_t offset) {
	civ3::FixedString<0x1000>& text = self.text();
	text[0] = 0;
	text.append(r.name().view());
	text.append(civ3::chars(::civ3::source_literals::str_space.ptr()));
	text.append(civ3::chars(label(offset)));
	return std::string(text.view());
}

} // namespace

void send_game_setup(MpSession, int32_t) {
	if (!civ3::net::is_multiplayer_host()) return;
	SetupGameMessage::Layout message_storage{};
	const SetupGameMessage message = make_message<SetupGameMessage>(message_storage);
	const mp_setup::MpSetup s = mp_setup::the_mp_setup();
	s.version_major() = ::civ3::source_literals::version_major.get();
	s.version_minor() = ::civ3::source_literals::version_minor.get();
	s.version_letter() = ::civ3::source_literals::version_letter.get();
	civ3::ui::mp_session_describe();
	std::memmove(civ3::raw_bytes(message.setup().ptr()), civ3::raw_bytes(s.ptr()), sizeof(mp_setup::MpSetupLayout));
	// To every machine, once for each record that has a machine.
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(k).id()) send(to_all, message);
}

void send_player(MpSession, int32_t slot, int32_t) {
	SetupPlayerMessage::Layout message_storage{};
	const SetupPlayerMessage message = make_message<SetupPlayerMessage>(message_storage);
	if (mp_player::local_slot() != slot && !civ3::net::is_multiplayer_host()) return;
	civ3::session_lock().lock();
	const mp_player::Record r = mp_player::record(static_cast<uint32_t>(slot));
	// A machine's record yet to come leaves the lock held, as the original's
	// return past its leave does (0x0048fc01).
	if (!r.id() && r.kind() == mp_player::remote) return;
	std::memmove(civ3::raw_bytes(message.record().ptr()), civ3::raw_bytes(r.ptr()), mp_player::size);
	message.record().slot() = slot;
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(k).id()) send(static_cast<int32_t>(k), message);
	civ3::session_lock().unlock();
}

void send_records(MpSession self, int32_t mode) {
	const auto pending = [&] { return mp_records_pending(); };
	if (mode == 2) {
		pending() = 1;
		return;
	}
	if (mode == 1) {
		if (!pending()) return;
		pending() = 0;
	}
	send_game_setup(self, 1);
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (!mp_player::record(k).id()) continue;
		SetupRecordsMessage::Layout message_storage{};
		const SetupRecordsMessage message = make_message<SetupRecordsMessage>(message_storage);
		// The records' array constructed and destroyed around the copy of
		// every record over it, as the original's.
		const gaddr<void> records(message.records().ptr());
		crt::eh_vector_constructor_iterator(records, mp_player::size, int32_t{mp_player::records}, code_of<&ui::mp_player_record_construct>(), code_of<&engine::biq_record_destruct>().as<void(gaddr<void>)>());
		std::memmove(civ3::raw_bytes(records), civ3::raw_bytes(mp_player::record(0).ptr()), mp_player::size * mp_player::records);
		send(static_cast<int32_t>(k), message);
		crt::eh_vector_destructor_iterator(records, mp_player::size, int32_t{mp_player::records}, code_of<&engine::biq_record_destruct>().as<void(gaddr<void>)>());
		if (!self.owes_files()[k] || !civ3::net::is_multiplayer_host()) continue;
		if (mp_player::record(k).id() != mp_local_id().get()) {
			const int32_t kind = mp_setup::the_mp_setup().game_kind();
			if (kind == mp_setup::new_map) {
				send_rules_file(static_cast<int32_t>(k));
			} else if (kind == mp_setup::scenario || kind == mp_setup::tournament) {
				if (!self.joined()[k]) self.owes_scenario()[k] = 1;
				else send_scenario_file(self, static_cast<int32_t>(k));
			}
		}
		self.owes_files()[k] = 0;
	}
}

void session_add_player(MpSession self, gaddr<const char> name, uint32_t id) {
	if (!civ3::net::is_multiplayer_host()) return;
	civ3::session_lock().lock();
	// The first slot from 2 that no machine holds and nobody plays, or 9.
	uint32_t slot = 2;
	for (; slot <= mp_player::machines; ++slot) {
		const mp_player::Record r = mp_player::record(slot);
		if (r.kind() == mp_player::open && r.id() == 0) break;
	}
	if (mp_local_id().get() == id) slot = 1;
	if (slot > mp_player::machines || self.counting_down()) {
		// The session full: a head alone of kind 8, from slot 1, to the
		// machine itself through the layer, past mp_message_send.
		MessageHead::Layout head_storage{};
		const MessageHead head = local_view<MessageHead>(head_storage);
		message_make(head, MessageKind{0}, 0u, 0u, int32_t{to_all});
		head.kind() = MessageKind::setup_full;
		head.from() = 1;
		head.to() = to_host;
		head.send_flags() = 0;
		head.to_id() = id;
		civ3::net::layer_send(head);
		civ3::session_lock().unlock();
		return;
	}
	const mp_player::Record r = mp_player::record(slot);
	r.slot() = static_cast<int32_t>(slot);
	r.player() = static_cast<int32_t>(slot);
	r.civ() = civ3::the_scenario().civilization_count().get();
	r.unknown_628() = 2;
	r.unknown_51c().assign(civ3::chars(::civ3::source_literals::str_none.ptr()));
	r.ready() = 0;
	r.kind() = mp_player::remote;
	// strcpy: a name of 0x104 bytes, the most the layer carries
	// (layer.cpp's text), puts its NUL on formal_name's first byte.
	const std::string_view joined = civ3::chars(name);
	if (joined.size() < r.name().capacity) {
		r.name().assign(joined);
	} else {
		r.name().assign_n(joined, r.name().capacity);
		r.formal_name()[0] = 0;
	}
	r.id() = id;
	self.owes_files()[slot] = 1;
	const std::string line = name_line(self, r, labels::has_joined);
	if (slot == 1) {
		session_add_line(self, pointer_from_host<const char>(line.c_str()), MpSession::log_black);
	} else {
		line_to_machines(self, line, MpSession::log_black);
	}
	self.joined_at()[slot] = platform::timer::milliseconds();
	if (static_cast<int32_t>(slot) == mp_player::local_slot()) {
		if (const int32_t own = mp_player::local_slot(); own > 0) {
			const UiRect marker = self.own_row();
			marker.left() = 0x3c9;
			marker.top() = 0x23 * own + 0x56;
			marker.right() = 0x3e1;
			marker.bottom() = 0x23 * own + 0x56 + 0x17;
		}
	}
	if (self.from_save()) self.owes_save_query()[slot] = 1;
	if (self.sends_scenario()) self.owes_scenario()[slot] = 1;
	mp_setup::the_mp_setup().machine_count() += 1;
	for (uint32_t k = 0; k < mp_player::records; ++k) self.owes_record()[k] = 1;
	self.hosting() = 1;
	civ3::session_lock().unlock();
}

void session_player_left(MpSession self, gaddr<const char>, uint32_t id) {
	int32_t slot = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (mp_player::record(k).id() == id) {
			slot = static_cast<int32_t>(k);
			break;
		}
	}
	if (slot <= 0) return;
	const std::string line = name_line(self, mp_player::record(static_cast<uint32_t>(slot)), labels::has_left);
	if (slot == 1) {
		session_add_line(self, pointer_from_host<const char>(line.c_str()), MpSession::log_black);
	} else {
		line_to_machines(self, line, MpSession::log_black);
	}
	SetupLeaveMessage::Layout message_storage{};
	const SetupLeaveMessage message = make_message<SetupLeaveMessage>(message_storage);
	message.slot() = slot;
	send(to_all, message);
}

void session_send_chat(MpSession self) {
	const TextField field = self.chat_field();
	const char* const chat = civ3::chars(field.text().get().as<const char>());
	if (!*chat) return;
	// "<name>:>  <text>", the text cut to make 0x103 characters at most.
	std::string line(mp_player::record(static_cast<uint32_t>(mp_player::local_slot())).name().view());
	line += civ3::chars(::source_literals::str_chat_prompt.ptr());
	const size_t room = 0x103u - static_cast<uint32_t>(line.size());
	const size_t length = std::strlen(chat);
	line.append(chat, room < length ? room : length);
	ui::text_field_set_text(field, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	// The chat's colour, RGB555's (the original asks jgl's IsRGB565 for each,
	// which answers 0).
	line_to_machines(self, line, 0x80007fd9);
}

void session_make_speed_picker(MpSession self) {
	if (!civ3::net::is_multiplayer_host()) return;
	const Picker p = self.speed_picker();
	// The drop list's choices emptied.
	const ListBox list = p.drop().box();
	const ListBoxBase base = list.base();
	civ3::ui::name_list_clear(base.rows());
	base.selected() = 0;
	list.top() = 0;
	list.lines() = 0;
	const gaddr<char> text = self.text().ptr();
	int32_t id = 0;
	for (uint32_t l = labels::speed_slow; l < labels::speed_end; l += 4, ++id) {
		self.text().assign(civ3::chars(label(l)));
		ui::picker_add(p, text, id);
	}
	if (mp_setup::the_mp_setup().game_type() != 2) {
		self.text().assign(civ3::chars(label(labels::none)));
		ui::picker_add(p, text, id);
	}
	ui::picker_create(p, 0x2c, 0x104, 0x111, 0x96u, self.as<Window>(), 0u);
	const DrawingFont font = ui::font_get(0xe, 0);
	const DrawingFont none = DrawingFont::none();
	engine::surface_set_font(p.field().form().surface(), font, none, none, none);
	// The dword after the picker, of the screen's slot of it.
	p.as<MpSetupSlot>().id() = 2;
	civ3::ui::picker_select(p, mp_setup::the_mp_setup().turn_timer());
	civ3::ui::picker_reset(p);
}

} // namespace civ3::net

