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

#include "civ3/guest/bytes.h"
#include "civ3/net/state.h"
#include "civ3/engine/state.h"
#include "civ3/engine/text.h"
#include "civ3/ui/picker.h"
#include "civ3/net/multiplayer.h"
#include "civ3/engine/files.h"
#include "civ3/guest/frame.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/net/image_strings.h"
#include "civ3/guest/override.h"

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
CIV3_GLOBAL_INIT(mp_rules_temp_name, mp_rules_temp_name, gaddr<const char>, str_mp_rules_temp_name_text.ptr());
CIV3_GLOBAL_INIT(mp_save_temp_name, mp_save_temp_name, gaddr<const char>, str_mp_save_temp_name_text.ptr());
CIV3_GLOBAL_INIT(mp_scenario_temp_name, mp_scenario_temp_name, gaddr<const char>, str_mp_scenario_tmp.ptr());

} // namespace
} // namespace civ3::image_strings

namespace civ3::net {

namespace {

gaddr<const char> save_temp() { return image_strings::mp_save_temp_name().get(); }
gaddr<const char> rules_temp() { return image_strings::mp_rules_temp_name().get(); }
gaddr<const char> scenario_temp() { return image_strings::mp_scenario_temp_name().get(); }

// The senders' temporary file of the compressor, where each original's frame
// has it, and the depths each calls decompress and compress from.

// The file at `name` compressed from `path` (decompressed first, as a saved
// game is) through a temporary file, and opened for reading.
gaddr<CrtFile> compress_to(TempFile temp, gaddr<const char> path, gaddr<const char> name) {
	crt::remove(name);
	const gaddr<const char> file = save::decompress_file(temp, path, name);
	save::compress_file(temp, file, name);
	return crt::fopen(name, ::civ3::source_literals::str_rb.ptr().as<const char>());
}

// lstrcpynA's copy: at most n - 1 bytes of `from`, and a NUL after them.
void copy_at_most(gaddr<char> to, gaddr<const char> from, uint32_t n) {
	const Bytes source(from), destination(to);
	uint32_t length = 0;
	while (length < n - 1 && source.at<uint8_t>(length)) ++length;
	destination.copy(source, length);
	destination.at<uint8_t>(length) = 0;
}

// `size` bytes of `data` written to the file `name`, which is opened anew;
// the stream, or null where it cannot be.
gaddr<CrtFile> write_file(gaddr<const char> name, gaddr<const uint8_t> data, uint32_t size) {
	const gaddr<CrtFile> stream = crt::fopen(name, ::civ3::source_literals::str_wb.ptr().as<const char>());
	if (stream) {
		crt::fwrite(data.as<const void>(), 1u, size, stream);
		crt::fclose(stream);
	}
	return stream;
}

// A label's text, as text_buffer_check_ptr gives it.
gaddr<char> label(uint32_t offset) {
	const gaddr<const char> line = civ3::text_labels()[offset / sizeof(uint32_t)].get();
	return civ3::engine::text_buffer_check_ptr(civ3::the_text_buffer(), line);
}

// The log's line of a label in the session's black (the originals' ask of
// jgl's IsRGB565 before it answers 0: every surface is RGB555).
void log_label(MpSession self, uint32_t offset) {
	self.text().bytes()[0] = 0;
	civ3::bytes_of(self.text()).strcat(Bytes(label(offset)));
	session_add_line(self, self.text().ptr().as<const char>(), MpSession::log_black);
}

// The scenario loaded from `path` with the mask the originals give a
// network game's loads (all but its first word clear), which stays in the
// caller's frame at `mask_at`.
int32_t load_scenario(gaddr<const char> path, gaddr<const char> folder, std::initializer_list<uint32_t> mask) {
	civ3::storage_t<uint32_t[5]> words_storage{};
	const Array<Field<uint32_t>, 5> words = civ3::local_view<uint32_t[5]>(words_storage);
	uint32_t k = 0;
	for (const uint32_t word : mask) words[k++] = word;
	return scenario::load(the_scenario(), path, folder, words.ptr().as<const uint32_t>(), 0u);
}

} // namespace

void send_save_file(MpSession self, int32_t to, gaddr<const char> path) {
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	save::temp_file_construct(temp);
	const gaddr<CrtFile> stream = compress_to(temp, path, save_temp());
	if (stream) {
		const uint32_t size = crt::file_length(stream);
		// The head made in a block of its own, which then grows to the
		// message's size: a failed allocation of the head faults the original
		// (0x004933c1), as no game's heap does.
		const MessageHead head = MessageHead(crt::operator_new(head_size).as<MessageHead>());
		message_make(head, MessageKind::setup_save, size + head_size, 0u, int32_t{to_all});
		const SetupSaveMessage message = SetupSaveMessage(crt::realloc(head.ptr(), head.size().get()).as<SetupSaveMessage>());
		crt::fread(message.data().ptr(), 1u, size, stream);
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		crt::operator_delete(message.ptr());
		crt::fclose(stream);
	}
	crt::remove(save_temp());
	self.ready()[mp_player::local_slot()] = 1;
	save::temp_file_destruct(temp);
}

void send_rules_file(int32_t to) {
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	save::temp_file_construct(temp);
	// civ3F.bix for a scenario of the Fantasy rules, else conquests.biq.
	const gaddr<const char> rules = civ3::the_scenario().rules_kind().get() == 2 ? ::civ3::source_literals::str_civ3f_bix.ptr()
	                                                                           : ::civ3::source_literals::str_conquests_biq.ptr();
	const gaddr<CrtFile> stream =
		compress_to(temp, gaddr<const char>(rules), rules_temp());
	if (stream) {
		const uint32_t size = crt::file_length(stream);
		const RulesFileMessage message = RulesFileMessage(crt::operator_new(size + RulesFileMessage::extra).as<RulesFileMessage>());
		// operator new fails only for a file within 0x139 bytes of 4 GiB, and
		// the original writes the message unchecked, faulting at address 0.
		if (!message) std::abort();
		// Clear header padding and the trailing extra byte (extra = offsetof(data) + 1)
		// so message_send never transmits uninitialised heap bytes over UDP.
		Bytes(message.ptr()).fill(0, RulesFileMessage::extra);
		Bytes(message.data().ptr()).at<uint8_t>(size) = 0;
		message.defaults() = game::has_setup_kind(the_game(), uint8_t{2}) ? 0 : 1;
		message.head().size() = size + RulesFileMessage::extra;
		message.head().kind() = MessageKind::rules_file;
		message.size() = size;
		crt::fread(message.data().ptr(), 1u, size, stream);
		crt::fclose(stream);
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		crt::operator_delete(message.ptr());
	}
	save::temp_file_destruct(temp);
}

void send_scenario_file(MpSession self, int32_t to) {
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	save::temp_file_construct(temp);
	const gaddr<CrtFile> stream =
		compress_to(temp, the_scenario().file().ptr().as<const char>(), scenario_temp());
	if (stream) {
		const uint32_t size = crt::file_length(stream);
		const ScenarioFileMessage message = ScenarioFileMessage(crt::operator_new(size + ScenarioFileMessage::extra).as<ScenarioFileMessage>());
		// operator new fails only for a file within 0x139 bytes of 4 GiB, and
		// the original writes the message unchecked, faulting at address 0.
		if (!message) std::abort();
		// Clear header padding and the trailing extra byte (extra = offsetof(data) + 1)
		// so message_send never transmits uninitialised heap bytes over UDP.
		Bytes(message.ptr()).fill(0, ScenarioFileMessage::extra);
		Bytes(message.data().ptr()).at<uint8_t>(size) = 0;
		message.head().kind() = MessageKind::scenario_file;
		copy_at_most(message.path().ptr(), the_scenario().file().ptr(), 0x104);
		message.size() = size;
		message.head().size() = size + ScenarioFileMessage::extra;
		crt::fread(message.data().ptr(), 1u, size, stream);
		crt::fclose(stream);
		civ3::net::message_send(static_cast<int32_t>(static_cast<uint32_t>(to)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		crt::operator_delete(message.ptr());
	}
	self.ready()[mp_player::local_slot()] = 1;
	crt::remove(scenario_temp());
	save::temp_file_destruct(temp);
}

void receive_rules_file(MpSession self, gaddr<const uint8_t> data, uint32_t size, int32_t defaults) {
	// The scenario's load's mask, where the original's frame has it.
	if (!write_file(rules_temp(), data, size)) return;
	if (defaults == 0) {
		log_label(self, labels::receiving_custom_rules);
		load_scenario(rules_temp(), gaddr<const char>(nullptr), {~0u, 0, 0, 0, 0});
		self.custom_rules() = 1;
		return;
	}
	if (!game::has_setup_kind(the_game(), uint8_t{2})) return;
	log_label(self, labels::receiving_default_rules);
	scenario::load_default(the_scenario(), false);
	self.custom_rules() = 0;
}

void receive_scenario_file(MpSession self, gaddr<const uint8_t> data, uint32_t size, gaddr<const char> path) {
	uint8_t line_storage[0x104]{};
	// The scenario's load's mask and the log's line, where the original's
	// frame has them.
	crt::remove(scenario_temp());
	if (!write_file(scenario_temp(), data, size)) return;
	if (self.custom_rules()) {
		const Scenario s = the_scenario();
		if (const gaddr<const char> rules = rules_temp(); rules)
			copy_at_most(s.rules_file().ptr(), rules, 0x104);
		else
			s.rules_file().bytes()[0].set(0);
	}
	load_scenario(scenario_temp(), path, {~0u, ~0u, ~0u, ~0u, ~0u});
	// "Scenario: <its file>".
	const gaddr<uint8_t> line = civ3::local_view<uint8_t[0x104]>(line_storage).ptr();
	Bytes(line).strcpy(Bytes(label(labels::scenario)));
	Bytes(line).strcat(Bytes(::civ3::source_literals::str_colon_space.ptr()));
	Bytes(line).strcat(civ3::bytes_of(the_scenario().file()));
	session_add_line(self, line.as<const char>(), 0u);
	self.sends_scenario() = 1;
	self.from_save() = 0;
}

void receive_save_file(MpSession self, gaddr<const uint8_t> data, uint32_t size) {
	const bool had_no_setup = !game::has_setup_kind(the_game(), uint8_t{2});
	const uint32_t preferences = the_game().preferences();
	const gaddr<const char> name(::source_literals::str_mp_save_tmp.ptr());
	crt::remove(name);
	// The original writes through the stream unchecked (0x00493a79), which a
	// file of the game's folder that cannot be made would fault.
	const gaddr<CrtFile> stream = crt::fopen(name, ::civ3::source_literals::str_wb.ptr().as<const char>());
	crt::fwrite(data.as<const void>(), 1u, size, stream);
	crt::fclose(stream);
	close_setup_pickers(self);
	save::load_game_dialog(name.as<char>());
	self.redraw() = 1;
	const bool has_no_setup = !game::has_setup_kind(the_game(), uint8_t{2});
	if (had_no_setup && has_no_setup && !civ3::net::is_multiplayer_host()) scenario::load_default(the_scenario(), false);
	the_game().preferences() = preferences;
	self.sends_scenario() = 0;
	self.from_save() = 1;
	crt::remove(name);
}

bool scenario_file_is_tournament() {
	constexpr uint32_t chunk = 0x1000;
	// The five scenarios' Adler-32s.
	constexpr uint32_t known[] = {0x2e908e3a, 0x3c950bb0, 0xc2faa1a3, 0x974bfb87, 0x28ff4386};
	uint32_t sum = 1;
	const gaddr<void> buffer = crt::operator_new(chunk);
	if (const gaddr<CrtFile> stream =
	        crt::fopen(::civ3::image_strings::str_mp_scenario_tmp.ptr().as<const char>(), ::civ3::source_literals::str_rb.ptr().as<const char>());
	    stream) {
		for (uint32_t n; (n = crt::fread(gaddr<void>(buffer), 1u, chunk, stream)) != 0;) {
			// Without a buffer the original starts the sum anew at each
			// read; it reads into none either way (0x0059aaa6).
			if (!buffer) {
				sum = 1;
				continue;
			}
			uint32_t a = sum & 0xffff, b = sum >> 16;
			for (uint32_t k = 0; k < n; ++k) {
				a = (Bytes(buffer).at<uint8_t>(k).get() + a) % 0xfff1;
				b = (b + a) % 0xfff1;
			}
			sum = b << 16 | a;
		}
		crt::fclose(stream);
	}
	if (buffer) crt::operator_delete(gaddr<void>(buffer));
	for (const uint32_t k : known)
		if (sum == k) return true;
	return false;
}

void scenario_write_temp(Scenario self, gaddr<const char> path) {
	// The writer's mask, where the original's frame has it: the LEAD records
	// left out (its first word clear) where the scenario loaded default rules
	// of its own kind.
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const Array<Field<uint32_t>, 5> mask = civ3::local_view<uint32_t[5]>(mask_storage);
	const bool own_rules = self.loaded() && self.rules_kind() && self.default_rules_kind() == self.rules_kind();
	const uint32_t words[] = {own_rules ? 0u : ~0u, 0, ~0u, ~0u, ~0u};
	for (uint32_t k = 0; k < 5; ++k) mask[k] = words[k];
	const gaddr<const char> to = path && Bytes(path).at<uint8_t>(0) ? path : image_strings::bic_out_tmp_name().get();
	biq::write_file(self, to, mask.ptr().as<uint32_t>());
}

void scenario_load_temp(Scenario self, gaddr<const char> path) {
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const Array<Field<uint32_t>, 5> mask = civ3::local_view<uint32_t[5]>(mask_storage);
	const uint32_t words[] = {~0u, 0, ~0u, ~0u, ~0u};
	for (uint32_t k = 0; k < 5; ++k) mask[k] = words[k];
	const gaddr<const char> from = path && Bytes(path).at<uint8_t>(0) ? path : image_strings::bic_in_tmp_name().get();
	scenario::load(self, from, gaddr<const char>(nullptr), mask.ptr().as<const uint32_t>(), 0u);
}

} // namespace civ3::net

