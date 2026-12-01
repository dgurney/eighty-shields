// The files a network game transfers (civ3/include/civ3/net/session.h): the
// host's saved game, rules and scenario, each compressed into a temporary
// file of the game's folder and sent whole as one message
// (net/setup_messages.h), and each machine's writing of what it receives to
// a file of its own and its load of it; and the scenario's writes and loads
// of a temporary copy around them.
//
// The files go through the C runtime's streams and the compressor of the
// saved games (civ3/game/save.cpp), which open them on the platform's file
// system by the guest's paths. compress and decompress are called from the
// depths the originals call them from: explode's and implode's work buffers,
// whose bytes the heap keeps after they are freed, hold the address of
// their streams in their frames, as the originals' do (civ3/game/save.cpp).

#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/engine/text.h"
#include "civ3/ui/picker.h"
#include "civ3/net/multiplayer.h"
#include "civ3/engine/files.h"
#include "civ3/globals.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/net/image_strings.h"
#include "civ3/exe_names.h"

namespace {
namespace source_literals {

CIV3_STRING(str_mp_save_tmp, "MPSave.tmp");

} // namespace source_literals
} // namespace

#include "civ3/crt/runtime.h"
#include "civ3/net/layer.h"
#include "civ3/game/game.h"
#include "civ3/game/labels.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/game/save.h"
#include "civ3/game/scenario_load.h"
#include "civ3/net/session.h"
#include "civ3/game/state.h"

#include <cstdlib>
#include <cstring>

namespace civ3::image_strings {
namespace {

// The temporary files' names: the pointers to them that the originals read
// at each use, and the saved game's own.
CIV3_GLOBAL_INIT(mp_rules_temp_name, mp_rules_temp_name, const char*, str_mp_rules_temp_name_text.ptr());
CIV3_GLOBAL_INIT(mp_save_temp_name, mp_save_temp_name, const char*, str_mp_save_temp_name_text.ptr());
CIV3_GLOBAL_INIT(mp_scenario_temp_name, mp_scenario_temp_name, const char*, str_mp_scenario_tmp.ptr());

} // namespace
} // namespace civ3::image_strings

namespace civ3::net {

namespace {

const char* save_temp() { return image_strings::mp_save_temp_name(); }
const char* rules_temp() { return image_strings::mp_rules_temp_name(); }
const char* scenario_temp() { return image_strings::mp_scenario_temp_name(); }

// The senders' temporary file of the compressor, where each original's frame
// has it, and the depths each calls decompress and compress from.

// The file at `name` compressed from `path` (decompressed first, as a saved
// game is) through a temporary file, and opened for reading.
CrtFile* compress_to(TempFile* temp, const char* path, const char* name) {
	crt::remove(name);
	const char* const file = temp->TempFile::decompress_file(path, name);
	temp->TempFile::compress_file(file, name);
	return crt::fopen(name, ::civ3::source_literals::str_rb.ptr());
}

// `size` bytes of `data` written to the file `name`, which is opened anew;
// the stream, or null where it cannot be.
CrtFile* write_file(const char* name, const uint8_t* data, uint32_t size) {
	CrtFile* const stream = crt::fopen(name, ::civ3::source_literals::str_wb.ptr());
	if (stream) {
		crt::fwrite(static_cast<const void*>(data), 1u, size, stream);
		crt::fclose(stream);
	}
	return stream;
}

// A label's text, as StringPool::check_ptr gives it.
char* label(uint32_t offset) {
	const char* const line = civ3::text_labels()[offset / sizeof(uint32_t)];
	return civ3::the_text_buffer().check_ptr(line);
}

// The log's line of a label in the session's black (the originals' ask of
// jgl's IsRGB565 before it answers 0: every surface is RGB555).
void log_label(MpSession* self, uint32_t offset) {
	self->text[0] = 0;
	self->text.append((label(offset)));
	self->add_line(static_cast<const char*>(self->text.ptr()), MpSession::log_black);
}

// The scenario loaded from `path` with the mask the originals give a
// network game's loads (all but its first word clear), which stays in the
// caller's frame at `mask_at`.
int32_t load_scenario(const char* path, const char* folder, std::initializer_list<uint32_t> mask) {
	uint32_t words_storage[5]{};
	auto&& words = words_storage;
	uint32_t k = 0;
	for (const uint32_t word : mask) words[static_cast<int32_t>(k++)] = word;
	return the_scenario().load(civ3::game_state, path, folder, static_cast<const uint32_t*>(words), 0u);
}

} // namespace

} // namespace civ3::net

void civ3::MpSession::send_save_file(int32_t to, const char* path) {
	MpSession* self = this;
	ZeroFilled<TempFile> temp_storage;
	TempFile* temp = temp_storage.get();
	CrtFile* const stream = net::compress_to(temp, path, net::save_temp());
	if (stream) {
		const uint32_t size = crt::file_length(stream);
		// The head made in a block of its own, which then grows to the
		// message's size: a failed allocation of the head faults the original
		// (0x004933c1), as no game's heap does.
		net::MessageHead* head = static_cast<net::MessageHead*>(crt::operator_new(net::head_size));
		head->MessageHead::make(net::MessageKind::setup_save, size + net::head_size, 0u, int32_t{net::to_all});
		net::SetupSaveMessage* message = static_cast<net::SetupSaveMessage*>(crt::realloc(head, head->size));
		crt::fread(&message->data, 1u, size, stream);
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
		crt::operator_delete(message);
		crt::fclose(stream);
	}
	crt::remove(net::save_temp());
	self->ready[mp_player::local_slot()] = 1;
}

namespace civ3::net {

void send_rules_file(int32_t to) {
	ZeroFilled<TempFile> temp_storage;
	TempFile* temp = temp_storage.get();
	// civ3F.bix for a scenario of the Fantasy rules, else conquests.biq.
	const char* const rules = civ3::the_scenario().rules_kind == 2 ? ::civ3::source_literals::str_civ3f_bix.ptr()
	                                                                           : ::civ3::source_literals::str_conquests_biq.ptr();
	CrtFile* const stream =
		compress_to(temp, static_cast<const char*>(rules), rules_temp());
	if (stream) {
		const uint32_t size = crt::file_length(stream);
		RulesFileMessage* message = static_cast<RulesFileMessage*>(crt::operator_new(size + RulesFileMessage::extra));
		// operator new fails only for a file within 0x139 bytes of 4 GiB, and
		// the original writes the message unchecked, faulting at address 0.
		if (!message) std::abort();
		// Clear header padding and the trailing extra byte (extra = offsetof(data) + 1)
		// so message_send never transmits uninitialised heap bytes over UDP.
		std::memset(civ3::raw_bytes(message), 0, RulesFileMessage::extra);
		civ3::raw_bytes(&message->data)[size] = 0;
		message->defaults = the_game().has_setup_kind(civ3::game_state, uint8_t{2}) ? 0 : 1;
		message->head.size = size + RulesFileMessage::extra;
		message->head.kind = MessageKind::rules_file;
		message->size = size;
		crt::fread(&message->data, 1u, size, stream);
		crt::fclose(stream);
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(guaranteed));
		crt::operator_delete(message);
	}
}

} // namespace civ3::net

void civ3::MpSession::send_scenario_file(int32_t to) {
	MpSession* self = this;
	ZeroFilled<TempFile> temp_storage;
	TempFile* temp = temp_storage.get();
	CrtFile* const stream =
		net::compress_to(temp, static_cast<const char*>(the_scenario().file.ptr()), net::scenario_temp());
	if (stream) {
		const uint32_t size = crt::file_length(stream);
		net::ScenarioFileMessage* message = static_cast<net::ScenarioFileMessage*>(crt::operator_new(size + net::ScenarioFileMessage::extra));
		// operator new fails only for a file within 0x139 bytes of 4 GiB, and
		// the original writes the message unchecked, faulting at address 0.
		if (!message) std::abort();
		// Clear header padding and the trailing extra byte (extra = offsetof(data) + 1)
		// so message_send never transmits uninitialised heap bytes over UDP.
		std::memset(civ3::raw_bytes(message), 0, net::ScenarioFileMessage::extra);
		civ3::raw_bytes(&message->data)[size] = 0;
		message->head.kind = net::MessageKind::scenario_file;
		// lstrcpynA's copy (0x104).
		message->path.assign_capped(the_scenario().file.data(), 0x104);
		message->size = size;
		message->head.size = size + net::ScenarioFileMessage::extra;
		crt::fread(&message->data, 1u, size, stream);
		crt::fclose(stream);
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), reinterpret_cast<civ3::net::MessageHead*>(message), static_cast<uint32_t>(net::guaranteed));
		crt::operator_delete(message);
	}
	self->ready[mp_player::local_slot()] = 1;
	crt::remove(net::scenario_temp());
}

void civ3::MpSession::receive_rules_file(const uint8_t* data, uint32_t size, int32_t defaults) {
	MpSession* self = this;
	// The scenario's load's mask, where the original's frame has it.
	if (!net::write_file(net::rules_temp(), data, size)) return;
	if (defaults == 0) {
		net::log_label(self, labels::receiving_custom_rules);
		net::load_scenario(net::rules_temp(), static_cast<const char*>(nullptr), {~0u, 0, 0, 0, 0});
		self->custom_rules = 1;
		return;
	}
	if (!the_game().has_setup_kind(civ3::game_state, uint8_t{2})) return;
	net::log_label(self, labels::receiving_default_rules);
	the_scenario().load_default(civ3::game_state, false);
	self->custom_rules = 0;
}

void civ3::MpSession::receive_scenario_file(const uint8_t* data, uint32_t size, const char* path) {
	MpSession* self = this;
	// The log's line, where the original's frame has it.
	civ3::FixedString<0x104> line{};
	crt::remove(net::scenario_temp());
	if (!net::write_file(net::scenario_temp(), data, size)) return;
	if (self->custom_rules) {
		Scenario* s = &the_scenario();
		if (const char* const rules = net::rules_temp(); rules)
			s->rules_file.assign_capped(rules, 0x104);
		else
			s->rules_file[0] = 0;
	}
	net::load_scenario(net::scenario_temp(), path, {~0u, ~0u, ~0u, ~0u, ~0u});
	// "Scenario: <its file>", cut to the line: a file name of over about
	// 0xf8 characters runs the original's on over its frame.
	line.assign_truncated(net::label(labels::scenario));
	line.append_truncated(::civ3::source_literals::str_colon_space.ptr());
	line.append_truncated(the_scenario().file.view());
	self->add_line(line.ptr(), 0u);
	self->sends_scenario = 1;
	self->from_save = 0;
}

void civ3::MpSession::receive_save_file(const uint8_t* data, uint32_t size) {
	MpSession* self = this;
	const bool had_no_setup = !the_game().has_setup_kind(civ3::game_state, uint8_t{2});
	const uint32_t preferences = the_game().preferences;
	const char* const name(::source_literals::str_mp_save_tmp.ptr());
	crt::remove(name);
	// The original writes through the stream unchecked (0x00493a79), which a
	// file of the game's folder that cannot be made would fault.
	CrtFile* const stream = crt::fopen(name, ::civ3::source_literals::str_wb.ptr());
	crt::fwrite(static_cast<const void*>(data), 1u, size, stream);
	crt::fclose(stream);
	self->close_setup_pickers();
	save::load_game_dialog(civ3::game_state, const_cast<char*>(name));
	self->redraw = 1;
	const bool has_no_setup = !the_game().has_setup_kind(civ3::game_state, uint8_t{2});
	if (had_no_setup && has_no_setup && !civ3::net::is_multiplayer_host()) the_scenario().load_default(civ3::game_state, false);
	the_game().preferences = preferences;
	self->sends_scenario = 0;
	self->from_save = 1;
	crt::remove(name);
}

namespace civ3::net {

bool scenario_file_is_tournament() {
	constexpr uint32_t chunk = 0x1000;
	// The five scenarios' Adler-32s.
	constexpr uint32_t known[] = {0x2e908e3a, 0x3c950bb0, 0xc2faa1a3, 0x974bfb87, 0x28ff4386};
	uint32_t sum = 1;
	void* const buffer = crt::operator_new(chunk);
	if (CrtFile* const stream =
	        crt::fopen(::civ3::image_strings::str_mp_scenario_tmp.ptr(), ::civ3::source_literals::str_rb.ptr());
	    stream) {
		for (uint32_t n; (n = crt::fread(static_cast<void*>(buffer), 1u, chunk, stream)) != 0;) {
			// Without a buffer the original starts the sum anew at each
			// read; it reads into none either way (0x0059aaa6).
			if (!buffer) {
				sum = 1;
				continue;
			}
			uint32_t a = sum & 0xffff, b = sum >> 16;
			for (uint32_t k = 0; k < n; ++k) {
				a = (civ3::raw_bytes(buffer)[k] + a) % 0xfff1;
				b = (b + a) % 0xfff1;
			}
			sum = b << 16 | a;
		}
		crt::fclose(stream);
	}
	if (buffer) crt::operator_delete(static_cast<void*>(buffer));
	for (const uint32_t k : known)
		if (sum == k) return true;
	return false;
}

void scenario_write_temp(Scenario* self, const char* path) {
	// The writer's mask, where the original's frame has it: the LEAD records
	// left out (its first word clear) where the scenario loaded default rules
	// of its own kind.
	uint32_t mask_storage[5]{};
	auto&& mask = mask_storage;
	const bool own_rules = self->loaded && self->rules_kind && self->default_rules_kind == self->rules_kind;
	const uint32_t words[] = {own_rules ? 0u : ~0u, 0, ~0u, ~0u, ~0u};
	for (uint32_t k = 0; k < 5; ++k) mask[k] = words[k];
	const char* const to = path && path[0] ? path : image_strings::bic_out_tmp_name();
	self->write_file(civ3::game_state, to, static_cast<uint32_t*>(mask));
}

void scenario_load_temp(Scenario* self, const char* path) {
	uint32_t mask_storage[5]{};
	auto&& mask = mask_storage;
	const uint32_t words[] = {~0u, 0, ~0u, ~0u, ~0u};
	for (uint32_t k = 0; k < 5; ++k) mask[k] = words[k];
	const char* const from = path && path[0] ? path : image_strings::bic_in_tmp_name();
	self->load(civ3::game_state, from, static_cast<const char*>(nullptr), static_cast<const uint32_t*>(mask), 0u);
}

} // namespace civ3::net

