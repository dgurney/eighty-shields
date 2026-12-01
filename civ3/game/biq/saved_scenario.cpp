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
#include "civ3/engine/dataio.h"
#include "civ3/game/scenario_load.h"
#include "civ3/globals.h"
#include "civ3/game/biq/scenario_file.h"
#include "civ3/exe_names.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "platform/file.h"
#include "civ3/engine/state.h"

#include <cstddef>
#include <cstring>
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
using civ3::Scenario;
constexpr uint32_t none = 0xffffffff;

// Whether the default rules are those the scenario loaded last (0x0059b680,
// which the original inlines).
bool default_rules_loaded(Scenario* s) {
	return s->loaded && s->rules_kind && s->default_rules_kind == s->rules_kind;
}

} // namespace

uint32_t civ3::ScenarioBase::write(civ3::GameState& rules_state, void* a0) {
	Scenario* s = static_cast<civ3::Scenario*>(this);
	uint8_t* bytes = static_cast<uint8_t*>(a0);
	const uint32_t n = write_saved_record(s, s, civ3::scenario_block, civ3::raw_bytes(static_cast<void*>(bytes)));
	if (!n) return 0;
	const uint32_t data = s->save_to_stream(rules_state, static_cast<uint8_t*>(bytes + static_cast<int32_t>(n)));
	// Again, with the data's biq_size.
	write_saved_record(s, s, civ3::scenario_block, civ3::raw_bytes(static_cast<void*>(bytes)));
	return data + n;
}

uint32_t civ3::ScenarioBase::read(civ3::GameState& rules_state, void* a0) {
	Scenario* s = static_cast<civ3::Scenario*>(this);
	const uint8_t* bytes = static_cast<const uint8_t*>(a0);
	const std::string folder(s->path.view());
	const uint32_t n = read_saved_record(s, s, civ3::scenario_block, civ3::raw_bytes(reinterpret_cast<void*>(const_cast<uint8_t*>(bytes))));
	// The kind stays only for a whole record.
	uint8_t kind = s->rules_kind;
	bool keep = kind != 0;
	if (n != s->DataIO::block_record_size()) {
		keep = false;
		kind = 0;
	}
	s->rules_kind = kind;
	s->path_changed = strcasecmp(s->path.data(), folder.c_str()) != 0;
	s->from_saved_game = 1;
	const uint32_t data = s->load_from_stream(rules_state, static_cast<const uint8_t*>(bytes + static_cast<int32_t>(n)));
	s->from_saved_game = 0;
	if (!keep && default_rules_loaded(s)) {
		keep = true;
		kind = s->rules_kind;
	}
	s->rules_kind = keep && s->rules_kind ? kind : 0;
	return data + n;
}

uint32_t civ3::Scenario::save_to_stream(civ3::GameState& rules_state, uint8_t* to) {
	Scenario* s = this;
	uint32_t words[5] = {default_rules_loaded(s) ? 0 : none, 0, none, none, none};
	uint32_t* const mask = words;
	const char* const path = civ3::image_strings::bic_out_tmp_name();
	if (s->write_file(rules_state, path, mask) != 0) return 0;
	const file::Opened f = file::open(civ3::cstr::view(path), file::reading, file::Disposition::open_existing);
	if (f.error != file::Error::none) return 0;
	uint32_t r = 0;
	if (const file::View v = file::map(f.handle, false); v.error == file::Error::none) {
		r = s->biq_size;
		std::memmove(civ3::raw_bytes(to), v.data, r);
		file::unmap(v.data);
	}
	file::close(f.handle);
	return r;
}

uint32_t civ3::Scenario::load_from_stream(civ3::GameState& rules_state, const uint8_t* from) {
	Scenario* s = this;
	const char* const path = civ3::image_strings::bic_in_tmp_name();
	const file::Opened f =
		file::open(civ3::cstr::view(path), file::reading | file::writing, file::Disposition::create_empty);
	if (f.error != file::Error::none) return 0;
	bool copied = false;
	// SetFilePointer's offset without its high dword is signed. An empty
	// file has no view.
	if (file::seek(f.handle, static_cast<int32_t>(s->biq_size), file::Origin::begin).error ==
	        file::Error::none &&
	    file::truncate(f.handle) == file::Error::none) {
		if (const file::View v = file::map(f.handle, true); v.error == file::Error::none) {
			std::memcpy(v.data, civ3::raw_bytes(from), s->biq_size);
			file::unmap(v.data);
			copied = true;
		}
	}
	file::close(f.handle);
	if (!copied) return 0;
	const uint32_t size = s->biq_size;
	s->unknown_331 = 1;
	uint32_t words[5] = {none, 0, none, none, none};
	uint32_t* const mask = words;
	if (s->load(rules_state, civ3::image_strings::bic_in_tmp_name(), static_cast<const char*>(nullptr), static_cast<const uint32_t*>(mask), 0u))
		return 0;
	return size;
}

void civ3::biq::remove_temp_files() {
	file::remove(civ3::cstr::view((civ3::image_strings::bic_in_tmp_name())));
	file::remove(civ3::cstr::view((civ3::image_strings::bic_out_tmp_name())));
}

