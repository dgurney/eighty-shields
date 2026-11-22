// The setup's senders and the players' joining, leaving and chat
// (civ3/include/civ3/net/session.h): each message made in the frame
// (net/setup_messages.h) and sent to the machines of the records.

#include "civ3/crt/runtime.h"
#include "civ3/net/layer.h"
#include "civ3/game/labels.h"
#include "civ3/net/session.h"
#include "civ3/ui/list_box.h"
#include "civ3/ui/text_field.h"
#include "platform/sync.h"
#include "platform/timer.h"

#include <cstring>
#include <string>

CIV3_HAND_WRITTEN(mp_session_describe);
CIV3_HAND_WRITTEN(is_multiplayer_host);
CIV3_HAND_WRITTEN(text_buffer_check_ptr);
CIV3_HAND_WRITTEN(name_list_clear);
CIV3_HAND_WRITTEN(picker_add);
CIV3_HAND_WRITTEN(picker_create);
CIV3_HAND_WRITTEN(picker_select);
CIV3_HAND_WRITTEN(picker_reset);
CIV3_HAND_WRITTEN(font_get);
CIV3_HAND_WRITTEN(surface_set_font);

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool hosting(rc::Cpu& c, uint32_t depth = 0) {
	return static_cast<uint8_t>(call_at(c, depth, civ3_is_multiplayer_host)) != 0;
}

uint32_t label(rc::Cpu& c, uint32_t offset) {
	const uint32_t line = rc::rd32(c.mem, rc::rd32(c.mem, globals::text_labels) + offset);
	return call_method(c, civ3_text_buffer_check_ptr, globals::text_buffer, {line});
}

void send(rc::Cpu& c, uint32_t depth, int32_t to, uint32_t message) {
	direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(u32(to)), civ3::net::MessageHead(c, message), static_cast<uint32_t>(guaranteed));
}

// A log's line to every machine but this one that has its record (kind 4),
// each made anew in the frame, the text copied to its NUL.
void line_to_machines(rc::Cpu& c, MpSession self, const std::string& text, uint32_t colour) {
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (!mp_player::record(c, k).id() || !self.joined()[k]) continue;
		const SetupChatMessage message = make_in_frame<SetupChatMessage>(c);
		guest_copy(c, message.text().addr, text.c_str(), text.size() + 1);
		message.colour() = colour;
		send(c, sizeof(SetupChatMessageLayout), static_cast<int32_t>(k), message.addr);
	}
}

// "<name> <label>", as the screen's text holds it.
std::string name_line(rc::Cpu& c, MpSession self, mp_player::Record r, uint32_t offset) {
	const uint32_t text = self.text().addr;
	rc::wr8(c.mem, text, 0);
	guest_strcat(c, text, r.name().addr);
	guest_strcat(c, text, globals::str_space);
	guest_strcat(c, text, label(c, offset));
	return ptr(c, text);
}

} // namespace

void send_game_setup(rc::Cpu& c, MpSession, int32_t) {
	if (!hosting(c)) return;
	const SetupGameMessage message = make_in_frame<SetupGameMessage>(c);
	const mp_setup::MpSetup s = mp_setup::the_mp_setup(c);
	s.version_major() = Field<int32_t>(c.mem, globals::version_major).get();
	s.version_minor() = Field<int32_t>(c.mem, globals::version_minor).get();
	s.version_letter() = Field<uint8_t>(c.mem, globals::version_letter).get();
	call_at(c, sizeof(SetupGameMessageLayout), civ3_mp_session_describe);
	guest_copy(c, message.setup().addr, s.addr, sizeof(mp_setup::MpSetupLayout));
	// To every machine, once for each record that has a machine.
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(c, k).id()) send(c, sizeof(SetupGameMessageLayout), to_all, message.addr);
}

void send_player(rc::Cpu& c, MpSession self, int32_t slot, int32_t) {
	const SetupPlayerMessage message = make_in_frame<SetupPlayerMessage>(c);
	constexpr uint32_t depth = sizeof(SetupPlayerMessageLayout);
	if (mp_player::local_slot(c) != slot && !hosting(c, depth)) return;
	platform_at<platform::sync::enter>(c, depth, self.lock().addr);
	const mp_player::Record r = mp_player::record(c, u32(slot));
	// A machine's record yet to come leaves the lock held, as the original's
	// return past its leave does (0x0048fc01).
	if (!r.id() && r.kind() == mp_player::remote) return;
	guest_copy(c, message.record().addr, r.addr, mp_player::size);
	message.record().slot() = slot;
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(c, k).id()) send(c, depth, static_cast<int32_t>(k), message.addr);
	platform_at<platform::sync::leave>(c, depth, self.lock().addr);
}

void send_records(rc::Cpu& c, MpSession self, int32_t mode) {
	const auto pending = [&] { return Field<uint8_t>(c.mem, globals::mp_records_pending); };
	if (mode == 2) {
		pending() = 1;
		return;
	}
	if (mode == 1) {
		if (!pending()) return;
		pending() = 0;
	}
	direct<send_game_setup>(c, self, 1);
	constexpr uint32_t depth = sizeof(SetupRecordsMessageLayout);
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (!mp_player::record(c, k).id()) continue;
		const SetupRecordsMessage message = make_in_frame<SetupRecordsMessage>(c);
		// The records' array constructed and destroyed around the copy of
		// every record over it, as the original's.
		const gaddr<void> records(message.records().addr);
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, records, mp_player::size, int32_t{mp_player::records},
		                                               entries::mp_player_record_construct, entries::biq_record_destruct);
		guest_copy(c, records.addr, mp_player::record(c, 0).addr, mp_player::size * mp_player::records);
		send(c, depth, static_cast<int32_t>(k), message.addr);
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, records, mp_player::size, int32_t{mp_player::records},
		                                              entries::biq_record_destruct);
		if (!self.owes_files()[k] || !hosting(c)) continue;
		if (mp_player::record(c, k).id() != rc::rd32(c.mem, globals::mp_local_id)) {
			const int32_t kind = mp_setup::the_mp_setup(c).game_kind();
			if (kind == mp_setup::new_map) {
				direct<send_rules_file>(c, static_cast<int32_t>(k));
			} else if (kind == mp_setup::scenario || kind == mp_setup::tournament) {
				if (!self.joined()[k]) self.owes_scenario()[k] = 1;
				else direct<send_scenario_file>(c, self, static_cast<int32_t>(k));
			}
		}
		self.owes_files()[k] = 0;
	}
}

void session_add_player(rc::Cpu& c, MpSession self, gaddr<const char> name, uint32_t id) {
	if (!hosting(c)) return;
	const uint32_t lock = self.lock().addr;
	platform_at<platform::sync::enter>(c, 0, lock);
	// The first slot from 2 that no machine holds and nobody plays, or 9.
	uint32_t slot = 2;
	for (; slot <= mp_player::machines; ++slot) {
		const mp_player::Record r = mp_player::record(c, slot);
		if (r.kind() == mp_player::open && r.id() == 0) break;
	}
	if (rc::rd32(c.mem, globals::mp_local_id) == id) slot = 1;
	if (slot > mp_player::machines || self.counting_down()) {
		// The session full: a head alone of kind 8, from slot 1, to the
		// machine itself through the layer, past mp_message_send.
		constexpr uint32_t depth = head_size;
		const MessageHead head(c, c.esp - depth);
		direct_at<message_make>(c, depth, head, MessageKind{0}, 0u, 0u, int32_t{to_all});
		head.kind() = MessageKind::setup_full;
		head.from() = 1;
		head.to() = to_host;
		head.send_flags() = 0;
		head.to_id() = id;
		direct_at<civ3::net::layer_send>(c, depth, civ3::net::MessageHead(c, head.addr));
		platform_at<platform::sync::leave>(c, depth, lock);
		return;
	}
	const mp_player::Record r = mp_player::record(c, slot);
	r.slot() = static_cast<int32_t>(slot);
	r.player() = static_cast<int32_t>(slot);
	r.civ() = Field<int32_t>(c.mem, globals::scenario_civilization_count).get();
	r.unknown_628() = 2;
	copy_str(c, r.unknown_51c().addr, globals::str_none);
	r.ready() = 0;
	r.kind() = mp_player::remote;
	copy_str(c, r.name().addr, name.addr);
	r.id() = id;
	self.owes_files()[slot] = 1;
	const std::string line = name_line(c, self, r, labels::has_joined);
	if (slot == 1) {
		const uint32_t local = c.esp - 0x104;
		guest_copy(c, local, line.c_str(), line.size() + 1);
		direct_at<session_add_line>(c, 0x104, self, gaddr<const char>(local), MpSession::log_black);
	} else {
		line_to_machines(c, self, line, MpSession::log_black);
	}
	self.joined_at()[slot] = platform::timer::milliseconds(c);
	if (static_cast<int32_t>(slot) == mp_player::local_slot(c)) {
		if (const int32_t own = mp_player::local_slot(c); own > 0) {
			const auto marker = self.local_marker();
			marker[0] = 0x3c9;
			marker[1] = 0x23 * own + 0x56;
			marker[2] = 0x3e1;
			marker[3] = 0x23 * own + 0x56 + 0x17;
		}
	}
	if (self.from_save()) self.owes_save_query()[slot] = 1;
	if (self.sends_scenario()) self.owes_scenario()[slot] = 1;
	mp_setup::the_mp_setup(c).machine_count() += 1;
	for (uint32_t k = 0; k < mp_player::records; ++k) self.owes_record()[k] = 1;
	self.send_setup() = 1;
	platform_at<platform::sync::leave>(c, 0, lock);
}

void session_player_left(rc::Cpu& c, MpSession self, gaddr<const char>, uint32_t id) {
	int32_t slot = 0;
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (mp_player::record(c, k).id() == id) {
			slot = static_cast<int32_t>(k);
			break;
		}
	}
	if (slot <= 0) return;
	const std::string line = name_line(c, self, mp_player::record(c, u32(slot)), labels::has_left);
	if (slot == 1) {
		const uint32_t local = c.esp - 0x104;
		guest_copy(c, local, line.c_str(), line.size() + 1);
		direct_at<session_add_line>(c, 0x104, self, gaddr<const char>(local), MpSession::log_black);
	} else {
		line_to_machines(c, self, line, MpSession::log_black);
	}
	const SetupLeaveMessage message = make_in_frame<SetupLeaveMessage>(c);
	message.slot() = slot;
	send(c, sizeof(SetupLeaveMessageLayout), to_all, message.addr);
}

void session_send_chat(rc::Cpu& c, MpSession self) {
	const TextField field = self.chat_field();
	const uint32_t chat = field.text().get();
	if (!*ptr(c, chat)) return;
	// "<name>:>  <text>", the text cut to make 0x103 characters at most.
	std::string line = ptr(c, mp_player::record(c, u32(mp_player::local_slot(c))).name().addr);
	line += ptr(c, globals::str_chat_prompt);
	const size_t room = 0x103u - static_cast<uint32_t>(line.size());
	const size_t length = std::strlen(ptr(c, chat));
	line.append(ptr(c, chat), room < length ? room : length);
	direct<ui::text_field_set_text>(c, field, gaddr<int8_t>(globals::str_none));
	// The chat's colour, RGB555's (the original asks jgl's IsRGB565 for each,
	// which answers 0).
	line_to_machines(c, self, line, 0x80007fd9);
}

void session_make_speed_picker(rc::Cpu& c, MpSession self) {
	if (!hosting(c)) return;
	const Picker p(c, self.addr + MpSession::speed_picker_at);
	// The drop list's choices emptied.
	const ListBox list(c, p.addr + Picker::drop_list_at);
	const ListBoxBase base = list.base();
	call_method(c, civ3_name_list_clear, base.rows().addr);
	base.selected() = 0;
	list.top() = 0;
	list.lines() = 0;
	const uint32_t text = self.text().addr;
	uint32_t id = 0;
	for (uint32_t l = labels::speed_slow; l < labels::speed_end; l += 4, ++id) {
		rc::wr8(c.mem, text, 0);
		guest_strcat(c, text, label(c, l));
		call_method(c, civ3_picker_add, p.addr, {text, id});
	}
	if (mp_setup::the_mp_setup(c).game_type() != 2) {
		rc::wr8(c.mem, text, 0);
		guest_strcat(c, text, label(c, labels::none));
		call_method(c, civ3_picker_add, p.addr, {text, id});
	}
	call_method(c, civ3_picker_create, p.addr, {0x2c, 0x104, 0x111, 0x96, self.addr, 0});
	call_method(c, civ3_surface_set_font, p.field().form().surface().addr, {call(c, civ3_font_get, {0xe, 0, 0}), 0, 0, 0});
	// The dword after the picker, of the screen's slot of it.
	rc::wr32(c.mem, p.addr + sizeof(PickerLayout), 2);
	call_method(c, civ3_picker_select, p.addr, {u32(mp_setup::the_mp_setup(c).turn_timer())});
	call_method(c, civ3_picker_reset, p.addr);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_send_game_setup, civ3::net::send_game_setup);
CIV3_ADAPTER(mp_send_player, civ3::net::send_player);
CIV3_ADAPTER(mp_send_records, civ3::net::send_records);
CIV3_ADAPTER(mp_session_add_player, civ3::net::session_add_player);
CIV3_ADAPTER(mp_session_player_left, civ3::net::session_player_left);
CIV3_ADAPTER(mp_session_send_chat, civ3::net::session_send_chat);
CIV3_ADAPTER(mp_session_make_speed_picker, civ3::net::session_make_speed_picker);
