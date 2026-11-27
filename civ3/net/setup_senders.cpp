// The setup's senders and the players' joining, leaving and chat
// (civ3/include/civ3/net/session.h): each message made in the frame
// (net/setup_messages.h) and sent to the machines of the records.

#include "civ3/ui/native/ui_styles.h"
#include "civ3/engine/native/drawing.h"
#include "civ3/engine/biq_record_destruct.h"
#include "civ3/ui/mp_setup_screen.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/net/source_literals.h"
#include "civ3/ui/native/picker.h"
#include "civ3/guest/bytes.h"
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
#include "platform/sync.h"
#include "platform/timer.h"

#include <cstring>
#include <string>

namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

bool hosting(rc::Cpu& c, uint32_t depth = 0) {
	return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c, depth)) != 0;
}

gaddr<char> label(rc::Cpu& c, uint32_t offset) {
	const gaddr<const char> line = civ3::text_labels(c)[offset / sizeof(uint32_t)].get();
	return civ3::direct<civ3::engine::text_buffer_check_ptr>(c, civ3::the_text_buffer(c),
		line);
}

// A message of the setup, which begins with its head.
template <class M> void send(rc::Cpu& c, uint32_t depth, int32_t to, M message) {
	direct_at<civ3::net::message_send>(c, depth, static_cast<int32_t>(u32(to)), message.template as<MessageHead>(),
	                                   static_cast<uint32_t>(guaranteed));
}

// A log's line to every machine but this one that has its record (kind 4),
// each made anew in the frame, the text copied to its NUL.
void line_to_machines(rc::Cpu& c, MpSession self, const std::string& text, uint32_t colour) {
	for (uint32_t k = 1; k <= mp_player::machines; ++k) {
		if (!mp_player::record(c, k).id() || !self.joined()[k]) continue;
		SetupChatMessage::Layout message_storage{};
		const SetupChatMessage message = make_message<SetupChatMessage>(c, message_storage);
		civ3::bytes_of(message.text()).copy(text.c_str(), text.size() + 1);
		message.colour() = colour;
		send(c, sizeof(SetupChatMessageLayout), static_cast<int32_t>(k), message);
	}
}

// "<name> <label>", as the screen's text holds it.
std::string name_line(rc::Cpu& c, MpSession self, mp_player::Record r, uint32_t offset) {
	const gaddr<char> text = self.text().ptr();
	Bytes(c, text).at<uint8_t>(0) = 0;
	Bytes(c, text).strcat(civ3::bytes_of(r.name()));
	Bytes(c, text).strcat(Bytes(c, ::civ3::source_literals::str_space.ptr()));
	Bytes(c, text).strcat(Bytes(c, label(c, offset)));
	return Bytes(c, text).str().data();
}

} // namespace

void send_game_setup(rc::Cpu& c, MpSession, int32_t) {
	if (!hosting(c)) return;
	SetupGameMessage::Layout message_storage{};
	const SetupGameMessage message = make_message<SetupGameMessage>(c, message_storage);
	const mp_setup::MpSetup s = mp_setup::the_mp_setup(c);
	s.version_major() = ::civ3::source_literals::version_major.get();
	s.version_minor() = ::civ3::source_literals::version_minor.get();
	s.version_letter() = ::civ3::source_literals::version_letter.get();
	civ3::direct_at<civ3::ui::mp_session_describe>(c, sizeof(SetupGameMessageLayout));
	civ3::bytes_of(message.setup()).copy(civ3::bytes_of(s), sizeof(mp_setup::MpSetupLayout));
	// To every machine, once for each record that has a machine.
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(c, k).id()) send(c, sizeof(SetupGameMessageLayout), to_all, message);
}

void send_player(rc::Cpu& c, MpSession self, int32_t slot, int32_t) {
	SetupPlayerMessage::Layout message_storage{};
	const SetupPlayerMessage message = make_message<SetupPlayerMessage>(c, message_storage);
	constexpr uint32_t depth = sizeof(SetupPlayerMessageLayout);
	if (mp_player::local_slot(c) != slot && !hosting(c, depth)) return;
	platform::sync::enter(civ3::Bytes(c, self.lock().ptr()).host());
	const mp_player::Record r = mp_player::record(c, u32(slot));
	// A machine's record yet to come leaves the lock held, as the original's
	// return past its leave does (0x0048fc01).
	if (!r.id() && r.kind() == mp_player::remote) return;
	civ3::bytes_of(message.record()).copy(civ3::bytes_of(r), mp_player::size);
	message.record().slot() = slot;
	for (uint32_t k = 1; k <= mp_player::machines; ++k)
		if (mp_player::record(c, k).id()) send(c, depth, static_cast<int32_t>(k), message);
	platform::sync::leave(civ3::Bytes(c, self.lock().ptr()).host());
}

void send_records(rc::Cpu& c, MpSession self, int32_t mode) {
	const auto pending = [&] { return net_globals::records_pending(c); };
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
		SetupRecordsMessage::Layout message_storage{};
		const SetupRecordsMessage message = make_message<SetupRecordsMessage>(c, message_storage);
		// The records' array constructed and destroyed around the copy of
		// every record over it, as the original's.
		const gaddr<void> records(message.records().ptr());
		direct_at<crt::eh_vector_constructor_iterator>(c, depth, records, mp_player::size, int32_t{mp_player::records},
		                                               code_of<&ui::mp_player_record_construct>(),
		                                               code_of<&engine::biq_record_destruct>().as<void(gaddr<void>), Convention::thiscall>());
		Bytes(c, records).copy(civ3::bytes_of(mp_player::record(c, 0)), mp_player::size * mp_player::records);
		send(c, depth, static_cast<int32_t>(k), message);
		direct_at<crt::eh_vector_destructor_iterator>(c, depth, records, mp_player::size, int32_t{mp_player::records},
		                                              code_of<&engine::biq_record_destruct>().as<void(gaddr<void>), Convention::thiscall>());
		if (!self.owes_files()[k] || !hosting(c)) continue;
		if (mp_player::record(c, k).id() != net_globals::mp_local_id(c).get()) {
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
	const gaddr<uint8_t> lock = self.lock().ptr();
	platform::sync::enter(civ3::Bytes(c, lock).host());
	// The first slot from 2 that no machine holds and nobody plays, or 9.
	uint32_t slot = 2;
	for (; slot <= mp_player::machines; ++slot) {
		const mp_player::Record r = mp_player::record(c, slot);
		if (r.kind() == mp_player::open && r.id() == 0) break;
	}
	if (net_globals::mp_local_id(c).get() == id) slot = 1;
	if (slot > mp_player::machines || self.counting_down()) {
		// The session full: a head alone of kind 8, from slot 1, to the
		// machine itself through the layer, past mp_message_send.
		constexpr uint32_t depth = head_size;
		MessageHead::Layout head_storage{};
		const MessageHead head = local_view<MessageHead>(head_storage);
		direct_at<message_make>(c, depth, head, MessageKind{0}, 0u, 0u, int32_t{to_all});
		head.kind() = MessageKind::setup_full;
		head.from() = 1;
		head.to() = to_host;
		head.send_flags() = 0;
		head.to_id() = id;
		direct_at<civ3::net::layer_send>(c, depth, head);
		platform::sync::leave(civ3::Bytes(c, lock).host());
		return;
	}
	const mp_player::Record r = mp_player::record(c, slot);
	r.slot() = static_cast<int32_t>(slot);
	r.player() = static_cast<int32_t>(slot);
	r.civ() = civ3::the_scenario(c).civilization_count().get();
	r.unknown_628() = 2;
	civ3::bytes_of(r.unknown_51c()).strcpy(Bytes(c, ::civ3::source_literals::str_none.ptr()));
	r.ready() = 0;
	r.kind() = mp_player::remote;
	civ3::bytes_of(r.name()).strcpy(Bytes(c, name));
	r.id() = id;
	self.owes_files()[slot] = 1;
	const std::string line = name_line(c, self, r, labels::has_joined);
	if (slot == 1) {
		direct_at<session_add_line>(c, 0x104, self, pointer_from_host<const char>(c, line.c_str()), MpSession::log_black);
	} else {
		line_to_machines(c, self, line, MpSession::log_black);
	}
	self.joined_at()[slot] = platform::timer::milliseconds(c);
	if (static_cast<int32_t>(slot) == mp_player::local_slot(c)) {
		if (const int32_t own = mp_player::local_slot(c); own > 0) {
			const UiRect marker = self.own_row();
			marker.left() = 0x3c9;
			marker.top() = 0x23 * own + 0x56;
			marker.right() = 0x3e1;
			marker.bottom() = 0x23 * own + 0x56 + 0x17;
		}
	}
	if (self.from_save()) self.owes_save_query()[slot] = 1;
	if (self.sends_scenario()) self.owes_scenario()[slot] = 1;
	mp_setup::the_mp_setup(c).machine_count() += 1;
	for (uint32_t k = 0; k < mp_player::records; ++k) self.owes_record()[k] = 1;
	self.hosting() = 1;
	platform::sync::leave(civ3::Bytes(c, lock).host());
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
		direct_at<session_add_line>(c, 0x104, self, pointer_from_host<const char>(c, line.c_str()), MpSession::log_black);
	} else {
		line_to_machines(c, self, line, MpSession::log_black);
	}
	SetupLeaveMessage::Layout message_storage{};
	const SetupLeaveMessage message = make_message<SetupLeaveMessage>(c, message_storage);
	message.slot() = slot;
	send(c, sizeof(SetupLeaveMessageLayout), to_all, message);
}

void session_send_chat(rc::Cpu& c, MpSession self) {
	const TextField field = self.chat_field();
	const gaddr<int8_t> chat = field.text().get();
	if (!*Bytes(c, chat).str().data()) return;
	// "<name>:>  <text>", the text cut to make 0x103 characters at most.
	std::string line = civ3::bytes_of(mp_player::record(c, u32(mp_player::local_slot(c))).name()).str().data();
	line += Bytes(c, ::source_literals::str_chat_prompt.ptr()).str().data();
	const size_t room = 0x103u - static_cast<uint32_t>(line.size());
	const size_t length = std::strlen(Bytes(c, chat).str().data());
	line.append(Bytes(c, chat).str().data(), room < length ? room : length);
	direct<ui::text_field_set_text>(c, field, ::civ3::source_literals::str_none.ptr().as<int8_t>());
	// The chat's colour, RGB555's (the original asks jgl's IsRGB565 for each,
	// which answers 0).
	line_to_machines(c, self, line, 0x80007fd9);
}

void session_make_speed_picker(rc::Cpu& c, MpSession self) {
	if (!hosting(c)) return;
	const Picker p = self.speed_picker();
	// The drop list's choices emptied.
	const ListBox list = p.drop().box();
	const ListBoxBase base = list.base();
	civ3::direct<civ3::ui::name_list_clear>(c, base.rows());
	base.selected() = 0;
	list.top() = 0;
	list.lines() = 0;
	const gaddr<char> text = self.text().ptr();
	int32_t id = 0;
	for (uint32_t l = labels::speed_slow; l < labels::speed_end; l += 4, ++id) {
		Bytes(c, text).at<uint8_t>(0) = 0;
		Bytes(c, text).strcat(Bytes(c, label(c, l)));
		direct<ui::picker_add>(c, p, text, id);
	}
	if (mp_setup::the_mp_setup(c).game_type() != 2) {
		Bytes(c, text).at<uint8_t>(0) = 0;
		Bytes(c, text).strcat(Bytes(c, label(c, labels::none)));
		direct<ui::picker_add>(c, p, text, id);
	}
	direct<ui::picker_create>(c, p, 0x2c, 0x104, 0x111, 0x96u, self.as<Window>(), 0u);
	const DrawingFont font = ui::font_get_at(c, 0, 0xe, 0, 0);
	const DrawingFont none = DrawingFont::none(c);
	direct<engine::surface_set_font>(c, p.field().form().surface(), font, none, none, none);
	// The dword after the picker, of the screen's slot of it.
	p.as<MpSetupSlot>().id() = 2;
	civ3::direct<civ3::ui::picker_select>(c, p, mp_setup::the_mp_setup(c).turn_timer());
	civ3::direct<civ3::ui::picker_reset>(c, p);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_send_game_setup, civ3::net::send_game_setup);
CIV3_ADAPTER(mp_send_player, civ3::net::send_player);
CIV3_ADAPTER(mp_send_records, civ3::net::send_records);
CIV3_ADAPTER(mp_session_add_player, civ3::net::session_add_player);
CIV3_ADAPTER(mp_session_player_left, civ3::net::session_player_left);
CIV3_ADAPTER(mp_session_send_chat, civ3::net::session_send_chat);
CIV3_ADAPTER(mp_session_make_speed_picker, civ3::net::session_make_speed_picker);
