// Where the game's files are (civ3/include/civ3/game/paths.h).
//
// The resolver tries its candidates in the original's order, and takes the
// first that `_access` finds. Each candidate is built on the host and written
// into the scenario's `found` before the test, which takes a guest path: so
// the buffer holds what the original's string copies leave in it, which the
// tester compares, and what is past its NUL too. So does the finder's buffer,
// which is where the original's frame has it, below the entry esp, with the
// calls below it.
//
// The folders of Civilization III and Play the World are where the exe reads
// the registry that its installer writes: the platform's install root stands
// for it.

#include "civ3/engine/snippets.h"
#include "civ3/game/interface.h"
#include "civ3/globals.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/exe_names.h"
#include "civ3/game/paths.h"

#include "civ3/crt/runtime.h"
#include "platform/vfs.h"
#include "civ3/game/state.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>

namespace {
namespace source_literals {

CIV3_STRING(str_installation_error_civ3, "INSTALLATION_ERROR_CIV3");
CIV3_STRING(str_loadnotfound, "LOADNOTFOUND");

} // namespace source_literals
} // namespace
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif

namespace {

namespace crt = civ3::crt;
using civ3::Scenario;

std::string text(const char* source) { return std::string(civ3::cstr::view(source)); }

// The game's buffers of paths: MAX_PATH bytes.
constexpr uint32_t max_path = 0x104;

// The error box's keys.
const char* const error_installation = ::source_literals::str_installation_error_civ3.ptr();
const char* const error_not_found = ::source_literals::str_loadnotfound.ptr();
constexpr std::string_view scenarios = "Scenarios\\";
// The finder's buffer: room for its longest candidate, the Play the World
// folder, "Scenarios\\" and a file name of up to MAX_PATH - 1 bytes.
constexpr size_t finder_size = platform::vfs::kInstallRoot.size() + sizeof("\\civ3PTW\\") - 1 + scenarios.size() + max_path;

// The resolver's strcpy into found (0x104 bytes): a longer path, from a
// scenario's folder and search folders, runs on past pad4 into the
// scenario's sections_loaded, so the spill is written into it.
void put_found(Scenario* scenario, std::string_view s) {
	std::string text(s.substr(0, s.find('\0')));
	text += '\0';
	std::string_view rest = text;
	const auto take = [&](uint8_t* to, size_t n) {
		n = std::min(n, rest.size());
		std::memcpy(to, rest.data(), n);
		rest.remove_prefix(n);
	};
	take(reinterpret_cast<uint8_t*>(scenario->found.data()), max_path);
	// pad4 (0x847, 1 byte) comes next; nothing reads it, so its bytes are
	// passed over.
	rest.remove_prefix(std::min(rest.size(), sizeof(civ3::Scenario::pad4)));
	for (uint32_t k = 0; k < std::size(scenario->sections_loaded) && !rest.empty(); ++k) {
		uint32_t word = scenario->sections_loaded[k];
		for (uint32_t b = 0; b < 4 && !rest.empty(); ++b) {
			word = (word & ~(0xffu << (8 * b))) | uint32_t{static_cast<uint8_t>(rest[0])} << (8 * b);
			rest.remove_prefix(1);
		}
		scenario->sections_loaded[k] = word;
	}
	if (!rest.empty()) platform::fatal("a resolved path past the scenario's sections_loaded");
}

// _access's test for reading, its calls `depth` bytes below c.esp.
bool exists(const char* path) {
	return crt::_access(path, 4) != -1;
}

// A folder of the scenario, set when first asked for, with a '\' at its end:
// the original tests the byte before the NUL, which for an empty folder is
// the byte before the field, `before`. The folders are the install root's,
// far shorter than the field, so the '\' always fits.
template <auto set> char* folder(civ3::FixedString<max_path>& field, const uint8_t& before) {
	if (field[0]) return field.ptr();
	if (!set(field.ptr(), max_path))
		civ3::game::the_interface().error(error_installation, 1);
	const size_t n = field.size();
	if ((n ? static_cast<uint8_t>(field[n - 1]) : before) != '\\') field.append("\\");
	return field.ptr();
}

} // namespace

// ------------------------------------------------------------ the folders

namespace {

// RegQueryValueExA's of Install_Path into `size` bytes: nothing written where
// the value and its NUL do not fit.
bool install_path(char* buffer, uint32_t size, std::string_view path) {
	if (size < path.size() + 1) return false;
	civ3::cstr::copy(buffer, path);
	return true;
}

} // namespace

bool civ3::paths::civ3_folder(char* buffer, uint32_t size) {
	return install_path(buffer, size, platform::vfs::kInstallRoot);
}

bool civ3::paths::ptw_folder(char* buffer, uint32_t size) {
	return install_path(buffer, size, std::string(platform::vfs::kInstallRoot) + "\\civ3PTW");
}

char* civ3::Scenario::get_civ3_folder() {
	Scenario* scenario = this;
	// The byte before civ3_folder is from_saved_game.
	const uint8_t before = scenario->from_saved_game;
	return folder<paths::civ3_folder>(scenario->civ3_folder, before);
}

char* civ3::Scenario::get_ptw_folder() {
	Scenario* scenario = this;
	// The byte before ptw_folder is civ3_folder's last.
	const uint8_t before = static_cast<uint8_t>(scenario->civ3_folder[max_path - 1]);
	return folder<paths::ptw_folder>(scenario->ptw_folder, before);
}

// ------------------------------------------------------------ the scenario's folder

void civ3::ScenarioBase::set_folder(const char* path) {
	ScenarioBase* scenario = this;
	std::string dir = text(path).substr(0, max_path - 1);
	if (!dir.empty() && dir.back() != '\\') {
		if (const size_t dot = dir.rfind('.'); dot != std::string::npos) dir.resize(dot);
		if (dir.size() < max_path - 1) dir += '\\';
	}
	const bool changed = strncasecmp(dir.c_str(), scenario->path.view().data(), max_path) != 0;
	scenario->path_changed = changed;
	if (!changed) return;
	scenario->path.assign(dir);
	// From the guest's string, which can be the folder just written.
	scenario->file.assign_capped(path, max_path);
}

// ------------------------------------------------------------ the scenario file's sum

uint32_t civ3::paths::file_adler32(const char* path) {
	constexpr uint32_t block_size = 0x1000, base = 65521;
	uint8_t* const block = static_cast<uint8_t*>(crt::operator_new(block_size));
	uint32_t sum = 1;
	if (civ3::CrtFile* const stream = crt::fopen(path, ::civ3::source_literals::str_rb.ptr())) {
		while (const uint32_t n = crt::fread(block, 1u, block_size, stream)) {
			if (!block) {
				sum = 1;
				continue;
			}
			uint32_t a = sum & 0xffff, b = sum >> 16;
			for (uint32_t i = 0; i < n; ++i) {
				a = (civ3::raw_bytes(block)[i] + a) % base;
				b = (b + a) % base;
			}
			sum = b << 16 | a;
		}
		crt::fclose(stream);
	}
	if (block) crt::operator_delete(block);
	return sum;
}

void civ3::Scenario::find_folder(const char* path) {
	Scenario* scenario = this;
	// The original's buffer is MAX_PATH bytes, which a folder, "Scenarios\\"
	// and a long file name overrun; this one holds the longest of them.
	civ3::FixedString<finder_size> local{};
	const uint32_t sum = paths::file_adler32(path);
	const std::string name = text(path);
	const std::string base = name.substr(name.rfind('\\') + 1);
	const auto same_file = [&](std::string_view candidate) {
		local.assign(candidate);
		return exists(local.ptr()) && paths::file_adler32(local.ptr()) == sum;
	};
	const auto in = [&](char* folder) { return text(folder) + std::string(scenarios) + base; };
	const bool found = same_file(name) || same_file(std::string(scenarios) + base) ||
	                   same_file(in(scenario->get_ptw_folder())) ||
	                   same_file(in(scenario->get_civ3_folder()));
	if (!found) local[0] = 0;
	scenario->set_folder(local.ptr());
}

// ------------------------------------------------------------ the resolver

// The scenario's storage is zero there: no folder, so no search folders;
// fantasy mode off; no install folder asked for yet. So the search tries the
// name as it is, then in Play the World's folder and Civilization III's,
// and takes the name where none has it. The found path is a buffer of its
// own: the original's lands in the scenario's `found` and folder fields,
// which the start-up's resolve of the same file on the constructed scenario
// (labels_load) writes again with the same paths before anything reads
// them.
char* civ3::paths::resolve_before_scenario(const char* name, bool fatal) {
	static civ3::FixedString<max_path> found;
	const std::string file = text(name);
	const auto try_at = [&](const std::string& candidate) {
		found.assign(candidate + file);
		return exists(found.ptr());
	};
	const auto install_folder = [](auto set) {
		civ3::FixedString<max_path> folder{};
		if (!set(folder.ptr(), max_path)) civ3::game::the_interface().error(error_installation, 1);
		const size_t n = folder.size();
		if (!n || folder[n - 1] != '\\') folder.append("\\");
		return text(folder.ptr());
	};
	if (try_at("")) return found.ptr();
	if (try_at(install_folder(&paths::ptw_folder))) return found.ptr();
	if (try_at(install_folder(&paths::civ3_folder))) return found.ptr();
	found.assign(file);
	if (fatal) {
		engine::text_param_string(0, name, -1, -1);
		civ3::game::the_interface().error(error_not_found, 1);
	}
	return found.ptr();
}

char* civ3::Scenario::resolve(const char* name, bool fatal) {
	Scenario* scenario = this;
	civ3::FixedString<max_path>& found = scenario->found;
	const std::string file = text(name);
	const auto try_at = [&](std::string candidate) {
		put_found(scenario, candidate + file);
		return exists(found.ptr());
	};
	// A folder and the file: a '\' between them where the folder has none at
	// its end, or, for an empty one, where the byte before the buffer is none.
	const auto in = [&](std::string dir) {
		// The byte before found is load_path's last.
		const uint8_t before = static_cast<uint8_t>(scenario->load_path[max_path - 1]);
		if ((dir.empty() ? before : static_cast<uint8_t>(dir.back())) != '\\') dir += '\\';
		return try_at(std::move(dir));
	};
	const std::string dir(scenario->path.view());
	if (!dir.empty()) {
		// The search folders are in the folder's parent: the original copies
		// the folder and cuts it at its last '\' but one, or wholly where
		// it does not end in one, before it adds the search folder.
		const std::string list(the_scenario().game_setup.search_folders.view());
		std::string parent;
		if (dir.size() >= 2 && dir.back() == '\\') {
			const size_t cut = dir.rfind('\\', dir.size() - 2);
			if (cut != std::string::npos) parent = dir.substr(0, cut + 1);
		}
		for (size_t at = 0; at < list.size();) {
			const size_t end = std::min(list.find(';', at), list.size());
			found.assign(dir);
			if (dir.back() == '\\') found[dir.size() - 1] = 0;
			found[parent.size()] = 0;
			if (in(parent + list.substr(at, end - at))) return found.ptr();
			at = end + 1;
		}
		if (in(dir)) return found.ptr();
	}
	// The fantasy folder is the scenario's GAME section's too, which the
	// resolver clears before each search that gets this far.
	civ3::FixedString<sizeof(biq::GameSetup::search_path)>& search_path = the_scenario().game_setup.search_path;
	std::memset(search_path.data(), 0, search_path.capacity);
	if (civ3::the_scenario().game_setup.fantasy_mode == 1) {
		search_path.assign("Fantasy");
		if (in("Fantasy")) return found.ptr();
	}
	if (try_at("")) return found.ptr();
	if (try_at(text(scenario->get_ptw_folder()))) return found.ptr();
	if (try_at(text(scenario->get_civ3_folder()))) return found.ptr();
	put_found(scenario, file);
	if (fatal) {
		engine::text_param_string(0, name, -1, -1);
		civ3::game::the_interface().error(error_not_found, 1);
	}
	return found.ptr();
}

