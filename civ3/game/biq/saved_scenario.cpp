// The scenario in a saved game (civ3/include/civ3/game/biq/scenario_file.h).
//
// A saved game's first record is the scenario's "BIC " record, its bytes
// 0x124 to 0x32f (biq_size, the folder and the file), and the BIQ data
// follows it. A save has the writer write the scenario to bic__out.tmp and
// copies the file into the saved game; a load copies the data out to
// bic__in_.tmp and has the scenario loader (0x0059b030) load that, keeping
// the folder the record gave. The
// files go through the platform's (platform/file.h) instead of the
// original's CreateFileA and file mappings: the save maps its file
// read-only and copies biq_size bytes of the view, the load makes its file,
// sets its end at biq_size, maps it writable and copies the data into the
// view, which the unmap writes to the file. Both copy as the original's
// `rep movsd`, which nothing overlaps.
//
// Neither removes its file, nor does the loader: the scenario's constructor
// removes both at the start, and its destructor at the exit
// (remove_temp_files, through atexit), so that bic__out.tmp stays after a
// save and bic__in_.tmp after a load until the game ends, as in the
// original; the overlay keeps them out of the install.
//
// The calls go from where the original's are, and the masks that the writer
// and the loader get stay where the original's frames have them. What else
// the frames hold nothing
// reads: the read's copy of the folder before the record, which it compares
// with the new one, the mapping's handle and the flag of a copy made. The
// debug output (a file that cannot be written, opened, sized or mapped) is
// to the empty logger (0x005f9920), which is not called.

#include "civ3/engine/saved_fields.h"
#include "civ3/engine/native/dataio.h"
#include "civ3/game/scenario_load.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/guest/override.h"
#include "platform/file.h"

#include <cstddef>
#include <string>
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif


namespace {

namespace biq = civ3::biq;
namespace file = platform::file;
using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

constexpr uint32_t none = 0xffffffff;


// Whether the default rules are those the scenario loaded last (0x0059b680,
// which the original inlines).
bool default_rules_loaded(const Scenario& s) {
	return s.loaded() && s.rules_kind() && s.default_rules_kind() == s.rules_kind();
}


} // namespace

uint32_t civ3::biq::write_bic_record(Cpu& c, Scenario s, gaddr<uint8_t> bytes) {
	constexpr uint32_t depth = 0x10;
	const uint32_t n = write_saved_record(c, s.io(), s, civ3::scenario_block, civ3::Bytes(c, bytes.as<void>()));
	if (!n) return 0;
	const uint32_t data = direct_at<save_to_stream>(c, depth, s, gaddr<uint8_t>(bytes + n));
	// Again, with the data's biq_size.
	write_saved_record(c, s.io(), s, civ3::scenario_block, civ3::Bytes(c, bytes.as<void>()));
	return data + n;
}

uint32_t civ3::biq::read_bic_record(Cpu& c, Scenario s, gaddr<const uint8_t> bytes) {
	constexpr uint32_t depth = 0x118;
	const Bytes path_bytes = civ3::bytes_of(s.path());
	const std::string folder(path_bytes.str());
	const uint32_t n = read_saved_record(c, s.io(), s, civ3::scenario_block, civ3::Bytes(c, bytes.as<void>()));
	// The kind stays only for a whole record.
	uint8_t kind = s.rules_kind();
	bool keep = kind != 0;
	if (n != direct_at<engine::dataio_record_size>(c, depth, s.io())) {
		keep = false;
		kind = 0;
	}
	s.rules_kind() = kind;
	s.path_changed() = strcasecmp(path_bytes.str().data(), folder.c_str()) != 0;
	s.from_saved_game() = 1;
	const uint32_t data = direct_at<load_from_stream>(c, depth, s, gaddr<const uint8_t>(bytes + n));
	s.from_saved_game() = 0;
	if (!keep && default_rules_loaded(s)) {
		keep = true;
		kind = s.rules_kind();
	}
	s.rules_kind() = keep && s.rules_kind() ? kind : 0;
	return data + n;
}

uint32_t civ3::biq::save_to_stream(Cpu& c, Scenario s, gaddr<uint8_t> to) {
	constexpr uint32_t depth = 0x28;
	uint32_t words[5] = {default_rules_loaded(s) ? 0 : none, 0, none, none, none};
	const gaddr<uint32_t> mask = local_view<uint32_t[5]>(words).ptr();
	const gaddr<const char> path = bic_output_path(c).get();
	if (direct_at<write_file>(c, depth, s, path, mask) != 0) return 0;
	const file::Opened f = file::open(civ3::Bytes(c, path).str(), file::reading, file::Disposition::open_existing);
	if (f.error != file::Error::none) return 0;
	uint32_t r = 0;
	if (const file::View v = file::map(c, f.handle, false); v.error == file::Error::none) {
		r = s.biq_size();
		Bytes(c, to).copy(v.data, r);
		file::unmap(v.data);
	}
	file::close(c, f.handle);
	return r;
}

uint32_t civ3::biq::load_from_stream(Cpu& c, Scenario s, gaddr<const uint8_t> from) {
	constexpr uint32_t depth = 0x28;
	const gaddr<const char> path = bic_input_path(c).get();
	const file::Opened f =
		file::open(civ3::Bytes(c, path).str(), file::reading | file::writing, file::Disposition::create_always);
	if (f.error != file::Error::none) return 0;
	bool copied = false;
	// SetFilePointer's offset without its high dword is signed. An empty
	// file has no view.
	if (file::seek(c, f.handle, static_cast<int32_t>(s.biq_size().get()), file::Origin::begin).error ==
	        file::Error::none &&
	    file::truncate(c, f.handle) == file::Error::none) {
		if (const file::View v = file::map(c, f.handle, true); v.error == file::Error::none) {
			std::memcpy(v.data, Bytes(c, from).host(), s.biq_size());
			file::unmap(v.data);
			copied = true;
		}
	}
	file::close(c, f.handle);
	if (!copied) return 0;
	const uint32_t size = s.biq_size();
	s.unknown_331() = 1;
	uint32_t words[5] = {none, 0, none, none, none};
	const gaddr<uint32_t> mask = local_view<uint32_t[5]>(words).ptr();
	if (direct_at<scenario::load>(c, depth, s, bic_input_path(c).get(), gaddr<const char>{}, mask.as<const uint32_t>(), 0u))
		return 0;
	return size;
}

void civ3::biq::remove_temp_files(Cpu& c) {
	file::remove(civ3::Bytes(c, bic_input_path(c).get()).str());
	file::remove(civ3::Bytes(c, bic_output_path(c).get()).str());
}

CIV3_ADAPTER(scenario_record_write, civ3::biq::write_bic_record);
CIV3_ADAPTER(scenario_record_read, civ3::biq::read_bic_record);
CIV3_ADAPTER(scenario_save_to_stream, civ3::biq::save_to_stream);
CIV3_ADAPTER(scenario_load_from_stream, civ3::biq::load_from_stream);
CIV3_ADAPTER(scenario_remove_temp_files, civ3::biq::remove_temp_files);
