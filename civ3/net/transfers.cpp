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
#include "civ3/engine/native/text_fields.h"
#include "civ3/ui/native/picker.h"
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

#include <cstring>


namespace civ3::net {

namespace {

uint32_t u32(int32_t v) { return static_cast<uint32_t>(v); }

// The temporary files' names: the pointers to them that the originals read
// at each use, and the saved game's own.
CIV3_GLOBAL(save_temp_name, mp_save_temp_name, gaddr<const char>);
CIV3_GLOBAL(rules_temp_name, mp_rules_temp_name, gaddr<const char>);
CIV3_GLOBAL(scenario_temp_name, mp_scenario_temp_name, gaddr<const char>);
CIV3_GLOBAL(biq_out_name, bic_out_tmp_name, gaddr<const char>);
CIV3_GLOBAL(biq_in_name, bic_in_tmp_name, gaddr<const char>);

gaddr<const char> save_temp(const rc::Cpu& c) { return save_temp_name(c).get(); }
gaddr<const char> rules_temp(const rc::Cpu& c) { return rules_temp_name(c).get(); }
gaddr<const char> scenario_temp(const rc::Cpu& c) { return scenario_temp_name(c).get(); }

// The senders' temporary file of the compressor, where each original's frame
// has it, and the depths each calls decompress and compress from.
constexpr uint32_t temp_at = 0x40c;
constexpr uint32_t save_compress_at = 0x420, rules_compress_at = 0x410, scenario_compress_at = 0x41c;

// The file at `name` compressed from `path` (decompressed first, as a saved
// game is) through a temporary file, and opened for reading.
gaddr<CrtFile> compress_to(rc::Cpu& c, TempFile temp, gaddr<const char> path, gaddr<const char> name,
                           uint32_t depth) {
	direct_at<crt::remove>(c, temp_at, name);
	const gaddr<const char> file = direct_at<save::decompress_file>(c, depth, temp, path, name);
	direct_at<save::compress_file>(c, depth, temp, file, name);
	return direct_at<crt::fopen>(c, depth, name, ::civ3::source_literals::str_rb.ptr().as<const char>());
}

// lstrcpynA's copy: at most n - 1 bytes of `from`, and a NUL after them.
void copy_at_most(rc::Cpu& c, gaddr<char> to, gaddr<const char> from, uint32_t n) {
	const Bytes source(c, from), destination(c, to);
	uint32_t length = 0;
	while (length < n - 1 && source.at<uint8_t>(length)) ++length;
	destination.copy(source, length);
	destination.at<uint8_t>(length) = 0;
}

// `size` bytes of `data` written to the file `name`, which is opened anew;
// the stream, or null where it cannot be.
gaddr<CrtFile> write_file(rc::Cpu& c, uint32_t depth, gaddr<const char> name, gaddr<const uint8_t> data, uint32_t size) {
	const gaddr<CrtFile> stream = direct_at<crt::fopen>(c, depth, name, ::civ3::source_literals::str_wb.ptr().as<const char>());
	if (stream) {
		direct_at<crt::fwrite>(c, depth, data.as<const void>(), 1u, size, stream);
		direct_at<crt::fclose>(c, depth, stream);
	}
	return stream;
}

// A label's text, as text_buffer_check_ptr gives it.
gaddr<char> label(rc::Cpu& c, uint32_t depth, uint32_t offset) {
	const gaddr<const char> line = civ3::text_labels(c)[offset / sizeof(uint32_t)].get();
	return civ3::direct_at<civ3::engine::text_buffer_check_ptr>(c, depth,
		civ3::the_text_buffer(c), line);
}

// The log's line of a label in the session's black (the originals' ask of
// jgl's IsRGB565 before it answers 0: every surface is RGB555).
void log_label(rc::Cpu& c, uint32_t depth, MpSession self, uint32_t offset) {
	self.text().bytes()[0] = 0;
	civ3::bytes_of(self.text()).strcat(Bytes(c, label(c, depth, offset)));
	direct_at<session_add_line>(c, depth, self, self.text().ptr().as<const char>(), MpSession::log_black);
}

// The scenario loaded from `path` with the mask the originals give a
// network game's loads (all but its first word clear), which stays in the
// caller's frame at `mask_at`.
int32_t load_scenario(rc::Cpu& c, uint32_t mask_at, gaddr<const char> path, gaddr<const char> folder,
                      std::initializer_list<uint32_t> mask) {
	civ3::storage_t<uint32_t[5]> words_storage{};
	const Array<Field<uint32_t>, 5> words = civ3::local_view<uint32_t[5]>(words_storage);
	uint32_t k = 0;
	for (const uint32_t word : mask) words[k++] = word;
	return direct_at<scenario::load>(c, mask_at, the_scenario(c), path, folder, words.ptr().as<const uint32_t>(), 0u);
}

bool hosting(rc::Cpu& c, uint32_t depth) { return static_cast<uint8_t>(civ3::direct_at<civ3::net::is_multiplayer_host>(c,
	depth)) != 0; }

} // namespace

void send_save_file(rc::Cpu& c, MpSession self, int32_t to, gaddr<const char> path) {
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	direct_at<save::temp_file_construct>(c, temp_at, temp);
	const gaddr<CrtFile> stream = compress_to(c, temp, path, save_temp(c), save_compress_at);
	if (stream) {
		const uint32_t size = crt::file_length(c, temp_at, stream);
		// The head made in a block of its own, which then grows to the
		// message's size: a failed allocation of the head faults the original
		// (0x004933c1), as no game's heap does.
		const MessageHead head = MessageHead(c, direct_at<crt::operator_new>(c, temp_at, head_size).as<MessageHead>());
		direct_at<message_make>(c, temp_at, head, MessageKind::setup_save, size + head_size, 0u, int32_t{to_all});
		const SetupSaveMessage message = SetupSaveMessage(c, direct_at<crt::realloc>(c, temp_at, head.ptr(), head.size().get()).as<SetupSaveMessage>());
		direct_at<crt::fread>(c, temp_at, message.data().ptr(), 1u, size, stream);
		direct_at<civ3::net::message_send>(c, temp_at, static_cast<int32_t>(u32(to)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		direct_at<crt::operator_delete>(c, temp_at, message.ptr());
		direct_at<crt::fclose>(c, temp_at, stream);
	}
	direct_at<crt::remove>(c, temp_at, save_temp(c));
	self.ready()[u32(mp_player::local_slot(c))] = 1;
	direct_at<save::temp_file_destruct>(c, temp_at, temp);
}

void send_rules_file(rc::Cpu& c, int32_t to) {
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	direct_at<save::temp_file_construct>(c, temp_at, temp);
	// civ3F.bix for a scenario of the Fantasy rules, else conquests.biq.
	const gaddr<const char> rules = civ3::the_scenario(c).rules_kind().get() == 2 ? ::civ3::source_literals::str_civ3f_bix.ptr()
	                                                                           : ::civ3::source_literals::str_conquests_biq.ptr();
	const gaddr<CrtFile> stream =
		compress_to(c, temp, gaddr<const char>(rules), rules_temp(c), rules_compress_at);
	if (stream) {
		const uint32_t size = crt::file_length(c, temp_at, stream);
		const RulesFileMessage message = RulesFileMessage(c, direct_at<crt::operator_new>(c, temp_at, size + RulesFileMessage::extra).as<RulesFileMessage>());
		// Clear header padding and the trailing extra byte (extra = offsetof(data) + 1)
		// so message_send never transmits uninitialised heap bytes over UDP.
		Bytes(c, message.ptr()).fill(0, RulesFileMessage::extra);
		Bytes(c, message.data().ptr()).at<uint8_t>(size) = 0;
		message.defaults() = direct_at<game::has_setup_kind>(c, temp_at, the_game(c), uint8_t{2}) ? 0 : 1;
		message.head().size() = size + RulesFileMessage::extra;
		message.head().kind() = MessageKind::rules_file;
		message.size() = size;
		direct_at<crt::fread>(c, temp_at, message.data().ptr(), 1u, size, stream);
		direct_at<crt::fclose>(c, temp_at, stream);
		direct_at<civ3::net::message_send>(c, temp_at, static_cast<int32_t>(u32(to)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		direct_at<crt::operator_delete>(c, temp_at, message.ptr());
	}
	direct_at<save::temp_file_destruct>(c, temp_at, temp);
}

void send_scenario_file(rc::Cpu& c, MpSession self, int32_t to) {
	civ3::storage_t<TempFile> temp_storage{};
	const TempFile temp = civ3::local_view<TempFile>(temp_storage);
	direct_at<save::temp_file_construct>(c, temp_at, temp);
	const gaddr<CrtFile> stream =
		compress_to(c, temp, the_scenario(c).file().ptr().as<const char>(), scenario_temp(c), scenario_compress_at);
	if (stream) {
		const uint32_t size = crt::file_length(c, temp_at, stream);
		const ScenarioFileMessage message = ScenarioFileMessage(c, direct_at<crt::operator_new>(c, temp_at, size + ScenarioFileMessage::extra).as<ScenarioFileMessage>());
		// Clear header padding and the trailing extra byte (extra = offsetof(data) + 1)
		// so message_send never transmits uninitialised heap bytes over UDP.
		Bytes(c, message.ptr()).fill(0, ScenarioFileMessage::extra);
		Bytes(c, message.data().ptr()).at<uint8_t>(size) = 0;
		message.head().kind() = MessageKind::scenario_file;
		copy_at_most(c, message.path().ptr(), the_scenario(c).file().ptr(), 0x104);
		message.size() = size;
		message.head().size() = size + ScenarioFileMessage::extra;
		direct_at<crt::fread>(c, temp_at, message.data().ptr(), 1u, size, stream);
		direct_at<crt::fclose>(c, temp_at, stream);
		direct_at<civ3::net::message_send>(c, temp_at, static_cast<int32_t>(u32(to)), message.as<civ3::net::MessageHead>(), static_cast<uint32_t>(guaranteed));
		direct_at<crt::operator_delete>(c, temp_at, message.ptr());
	}
	self.ready()[u32(mp_player::local_slot(c))] = 1;
	direct_at<crt::remove>(c, temp_at, scenario_temp(c));
	direct_at<save::temp_file_destruct>(c, temp_at, temp);
}

void receive_rules_file(rc::Cpu& c, MpSession self, gaddr<const uint8_t> data, uint32_t size, int32_t defaults) {
	// The scenario's load's mask, where the original's frame has it.
	constexpr uint32_t mask_at = 0x14;
	if (!write_file(c, mask_at, rules_temp(c), data, size)) return;
	if (defaults == 0) {
		log_label(c, mask_at, self, labels::receiving_custom_rules);
		load_scenario(c, mask_at, rules_temp(c), gaddr<const char>(nullptr), {~0u, 0, 0, 0, 0});
		self.custom_rules() = 1;
		return;
	}
	if (!direct_at<game::has_setup_kind>(c, mask_at, the_game(c), uint8_t{2})) return;
	log_label(c, mask_at, self, labels::receiving_default_rules);
	direct_at<scenario::load_default>(c, mask_at, the_scenario(c), false);
	self.custom_rules() = 0;
}

void receive_scenario_file(rc::Cpu& c, MpSession self, gaddr<const uint8_t> data, uint32_t size,
                           gaddr<const char> path) {
	uint8_t line_storage[0x104]{};
	// The scenario's load's mask and the log's line, where the original's
	// frame has them.
	constexpr uint32_t mask_at = 0x118, depth = 0x124;
	direct_at<crt::remove>(c, depth, scenario_temp(c));
	if (!write_file(c, depth, scenario_temp(c), data, size)) return;
	if (self.custom_rules()) {
		const Scenario s = the_scenario(c);
		if (const gaddr<const char> rules = rules_temp(c); rules)
			copy_at_most(c, s.rules_file().ptr(), rules, 0x104);
		else
			s.rules_file().bytes()[0].set(0);
	}
	load_scenario(c, mask_at, scenario_temp(c), path, {~0u, ~0u, ~0u, ~0u, ~0u});
	// "Scenario: <its file>".
	const gaddr<uint8_t> line = civ3::local_view<uint8_t[0x104]>(line_storage).ptr();
	Bytes(c, line).strcpy(Bytes(c, label(c, depth, labels::scenario)));
	Bytes(c, line).strcat(Bytes(c, ::civ3::source_literals::str_colon_space.ptr()));
	Bytes(c, line).strcat(civ3::bytes_of(the_scenario(c).file()));
	direct_at<session_add_line>(c, depth, self, line.as<const char>(), 0u);
	self.sends_scenario() = 1;
	self.from_save() = 0;
}

void receive_save_file(rc::Cpu& c, MpSession self, gaddr<const uint8_t> data, uint32_t size) {
	const bool had_no_setup = !direct<game::has_setup_kind>(c, the_game(c), uint8_t{2});
	const uint32_t preferences = the_game(c).preferences();
	const gaddr<const char> name(::source_literals::str_mp_save_tmp.ptr());
	direct<crt::remove>(c, name);
	// The original writes through the stream unchecked (0x00493a79), which a
	// file of the game's folder that cannot be made would fault.
	const gaddr<CrtFile> stream = direct<crt::fopen>(c, name, ::civ3::source_literals::str_wb.ptr().as<const char>());
	direct<crt::fwrite>(c, data.as<const void>(), 1u, size, stream);
	direct<crt::fclose>(c, stream);
	close_setup_pickers(c, self);
	direct<save::load_game_dialog>(c, name.as<char>());
	self.redraw() = 1;
	const bool has_no_setup = !direct<game::has_setup_kind>(c, the_game(c), uint8_t{2});
	if (had_no_setup && has_no_setup && !hosting(c, 0)) direct<scenario::load_default>(c, the_scenario(c), false);
	the_game(c).preferences() = preferences;
	self.sends_scenario() = 0;
	self.from_save() = 1;
	direct<crt::remove>(c, name);
}

bool scenario_file_is_tournament(rc::Cpu& c) {
	constexpr uint32_t chunk = 0x1000;
	// The five scenarios' Adler-32s.
	constexpr uint32_t known[] = {0x2e908e3a, 0x3c950bb0, 0xc2faa1a3, 0x974bfb87, 0x28ff4386};
	uint32_t sum = 1;
	const gaddr<void> buffer = direct<crt::operator_new>(c, chunk);
	if (const gaddr<CrtFile> stream =
	        direct<crt::fopen>(c, ::civ3::image_strings::str_mp_scenario_tmp.ptr().as<const char>(), ::civ3::source_literals::str_rb.ptr().as<const char>());
	    stream) {
		for (uint32_t n; (n = direct<crt::fread>(c, gaddr<void>(buffer), 1u, chunk, stream)) != 0;) {
			// Without a buffer the original starts the sum anew at each
			// read; it reads into none either way (0x0059aaa6).
			if (!buffer) {
				sum = 1;
				continue;
			}
			uint32_t a = sum & 0xffff, b = sum >> 16;
			for (uint32_t k = 0; k < n; ++k) {
				a = (Bytes(c, buffer).at<uint8_t>(k).get() + a) % 0xfff1;
				b = (b + a) % 0xfff1;
			}
			sum = b << 16 | a;
		}
		direct<crt::fclose>(c, stream);
	}
	if (buffer) direct<crt::operator_delete>(c, gaddr<void>(buffer));
	for (const uint32_t k : known)
		if (sum == k) return true;
	return false;
}

void scenario_write_temp(rc::Cpu& c, Scenario self, gaddr<const char> path) {
	// The writer's mask, where the original's frame has it: the LEAD records
	// left out (its first word clear) where the scenario loaded default rules
	// of its own kind.
	constexpr uint32_t mask_at = 0x14;
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const Array<Field<uint32_t>, 5> mask = civ3::local_view<uint32_t[5]>(mask_storage);
	const bool own_rules = self.loaded() && self.rules_kind() && self.default_rules_kind() == self.rules_kind();
	const uint32_t words[] = {own_rules ? 0u : ~0u, 0, ~0u, ~0u, ~0u};
	for (uint32_t k = 0; k < 5; ++k) mask[k] = words[k];
	const gaddr<const char> to = path && Bytes(c, path).at<uint8_t>(0) ? path : gaddr<const char>(biq_out_name(c).get());
	direct_at<biq::write_file>(c, mask_at, self, to, mask.ptr().as<uint32_t>());
}

void scenario_load_temp(rc::Cpu& c, Scenario self, gaddr<const char> path) {
	constexpr uint32_t mask_at = 0x14;
	civ3::storage_t<uint32_t[5]> mask_storage{};
	const Array<Field<uint32_t>, 5> mask = civ3::local_view<uint32_t[5]>(mask_storage);
	const uint32_t words[] = {~0u, 0, ~0u, ~0u, ~0u};
	for (uint32_t k = 0; k < 5; ++k) mask[k] = words[k];
	const gaddr<const char> from = path && Bytes(c, path).at<uint8_t>(0) ? path : gaddr<const char>(biq_in_name(c).get());
	direct_at<scenario::load>(c, mask_at, self, from, gaddr<const char>(nullptr), mask.ptr().as<const uint32_t>(), 0u);
}

} // namespace civ3::net

CIV3_ADAPTER(mp_send_save_file, civ3::net::send_save_file);
CIV3_ADAPTER(mp_send_rules_file, civ3::net::send_rules_file);
CIV3_ADAPTER(mp_send_scenario_file, civ3::net::send_scenario_file);
CIV3_ADAPTER(mp_receive_rules_file, civ3::net::receive_rules_file);
CIV3_ADAPTER(mp_receive_scenario_file, civ3::net::receive_scenario_file);
CIV3_ADAPTER(mp_receive_save_file, civ3::net::receive_save_file);
CIV3_ADAPTER(scenario_file_is_tournament, civ3::net::scenario_file_is_tournament);
CIV3_ADAPTER(scenario_write_temp, civ3::net::scenario_write_temp);
CIV3_ADAPTER(scenario_load_temp, civ3::net::scenario_load_temp);
