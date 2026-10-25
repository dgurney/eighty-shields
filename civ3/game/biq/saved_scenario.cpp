// The scenario in a saved game (civ3/include/civ3/game/biq/scenario_file.h,
// docs/re/bic.md, "Loading and writing").
//
// A saved game's first record is the scenario's "BIC " record, its bytes
// 0x124 to 0x32f (biq_size, the folder and the file), and the BIQ data
// follows it. A save has the writer write the scenario to bic__out.tmp and
// copies the file into the saved game; a load copies the data out to
// bic__in_.tmp and has the scenario loader (0x005a8b60 / 0x0059b030, which
// stays recompiled) load that, keeping the folder the record gave. The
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
// and the loader get stay where the original's frames have them (in both
// releases, whose code is the same). What else the frames hold nothing
// reads: the read's copy of the folder before the record, which it compares
// with the new one, the mapping's handle and the flag of a copy made. The
// debug output (a file that cannot be written, opened, sized or mapped) is
// to the empty logger (0x00403a40 / 0x005f9920), which is not called.

#include "civ3/engine/dataio.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/override.h"
#include "platform/file.h"

#include <cstddef>
#include <string>
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

CIV3_HAND_WRITTEN(dataio_set_block);
CIV3_HAND_WRITTEN(dataio_write);
CIV3_HAND_WRITTEN(dataio_read);
CIV3_HAND_WRITTEN(dataio_record_size);
CIV3_RECOMPILED(scenario_load);

namespace {

namespace biq = civ3::biq;
namespace file = platform::file;
using civ3::gaddr;
using civ3::Scenario;
using rc::Cpu;

void wr32(Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }

constexpr uint32_t none = 0xffffffff;

// The "BIC " record's block: from biq_size to the file's last byte.
void set_block(Cpu& c, uint32_t depth, Scenario s) {
	constexpr uint32_t first = offsetof(civ3::ScenarioLayout, biq_size), last = offsetof(civ3::ScenarioLayout, file);
	civ3::method_at(c, depth, civ3_dataio_set_block, s.addr,
	                {s.addr + first, s.addr + last, sizeof(civ3::ScenarioLayout::file)});
}

// Whether the default rules are those the scenario loaded last (0x005a91c0,
// which the original inlines).
bool default_rules_loaded(const Scenario& s) {
	return s.loaded() && s.rules_kind() && s.default_rules_kind() == s.rules_kind();
}

// The request mask, five words where the original's frame has them, 0x14
// below the entry in the save and the load: the rules' (`rules`), none of
// the map's, GAME's and LEAD's, and the two above.
uint32_t mask_of(Cpu& c, uint32_t rules) {
	const uint32_t mask = c.esp - 0x14;
	const uint32_t words[] = {rules, 0, none, none, none};
	for (uint32_t k = 0; k < 5; ++k) wr32(c, mask + 4 * k, words[k]);
	return mask;
}

gaddr<const char> name_at(const Cpu& c, uint32_t global) { return rc::rd32(c.mem, global); }

} // namespace

uint32_t civ3::biq::write_bic_record(Cpu& c, Scenario s, gaddr<uint8_t> bytes) {
	constexpr uint32_t depth = 0x10;
	set_block(c, depth, s);
	const uint32_t n = method_at(c, depth, civ3_dataio_write, s.addr, {bytes.addr});
	if (!n) return 0;
	const uint32_t data = direct_at<save_to_stream>(c, depth, s, gaddr<uint8_t>(bytes.addr + n));
	// Again, with the data's biq_size.
	set_block(c, depth, s);
	method_at(c, depth, civ3_dataio_write, s.addr, {bytes.addr});
	return data + n;
}

uint32_t civ3::biq::read_bic_record(Cpu& c, Scenario s, gaddr<const uint8_t> bytes) {
	constexpr uint32_t depth = 0x118;
	const std::string folder = ptr(c, s.path().addr);
	set_block(c, depth, s);
	const uint32_t n = method_at(c, depth, civ3_dataio_read, s.addr, {bytes.addr});
	// The kind stays only for a whole record.
	uint8_t kind = s.rules_kind();
	bool keep = kind != 0;
	if (n != method_at(c, depth, civ3_dataio_record_size, s.addr)) {
		keep = false;
		kind = 0;
	}
	s.rules_kind() = kind;
	s.path_changed() = strcasecmp(ptr(c, s.path().addr), folder.c_str()) != 0;
	s.from_saved_game() = 1;
	const uint32_t data = direct_at<load_from_stream>(c, depth, s, gaddr<const uint8_t>(bytes.addr + n));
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
	const uint32_t mask = mask_of(c, default_rules_loaded(s) ? 0 : none);
	const gaddr<const char> path = name_at(c, globals::bic_out_tmp_name);
	if (direct_at<write_file>(c, depth, s, path, gaddr<uint32_t>(mask)) != 0) return 0;
	const file::Opened f = file::open(c, path.addr, file::reading, file::Disposition::open_existing);
	if (f.error != file::Error::none) return 0;
	uint32_t r = 0;
	if (const file::View v = file::map(c, f.handle, false); v.error == file::Error::none) {
		r = s.biq_size();
		copy_forward(c, to.addr, v.address, r);
		file::unmap(c, v.address);
	}
	file::close(c, f.handle);
	return r;
}

uint32_t civ3::biq::load_from_stream(Cpu& c, Scenario s, gaddr<const uint8_t> from) {
	constexpr uint32_t depth = 0x28;
	const gaddr<const char> path = name_at(c, globals::bic_in_tmp_name);
	const file::Opened f =
		file::open(c, path.addr, file::reading | file::writing, file::Disposition::create_always);
	if (f.error != file::Error::none) return 0;
	bool copied = false;
	// SetFilePointer's offset without its high dword is signed. An empty
	// file has no view.
	if (file::seek(c, f.handle, static_cast<int32_t>(s.biq_size().get()), file::Origin::begin).error ==
	        file::Error::none &&
	    file::truncate(c, f.handle) == file::Error::none) {
		if (const file::View v = file::map(c, f.handle, true); v.error == file::Error::none) {
			copy_forward(c, v.address, from.addr, s.biq_size());
			file::unmap(c, v.address);
			copied = true;
		}
	}
	file::close(c, f.handle);
	if (!copied) return 0;
	const uint32_t size = s.biq_size();
	s.unknown_331() = 1;
	const uint32_t mask = mask_of(c, none);
	if (method_at(c, depth, civ3_scenario_load, s.addr, {name_at(c, globals::bic_in_tmp_name).addr, 0, mask, 0}))
		return 0;
	return size;
}

void civ3::biq::remove_temp_files(Cpu& c) {
	file::remove(c, name_at(c, globals::bic_in_tmp_name).addr);
	file::remove(c, name_at(c, globals::bic_out_tmp_name).addr);
}

CIV3_ADAPTER(scenario_record_write, civ3::biq::write_bic_record);
CIV3_ADAPTER(scenario_record_read, civ3::biq::read_bic_record);
CIV3_ADAPTER(scenario_save_to_stream, civ3::biq::save_to_stream);
CIV3_ADAPTER(scenario_load_from_stream, civ3::biq::load_from_stream);
CIV3_ADAPTER(scenario_remove_temp_files, civ3::biq::remove_temp_files);
