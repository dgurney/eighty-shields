// Where the game's files are (civ3/include/civ3/game/paths.h).
//
// The resolver tries its candidates in docs/re/exe-os.md's order (3.2), and
// takes the first that `_access` finds. Each candidate is built on the host
// and written into the scenario's `found` before the test, which takes a
// guest path: so the buffer holds what the original's string copies leave in
// it, which the tester compares, and what is past its NUL too. So does the
// finder's buffer, which is where the original's frame has it, below the
// entry esp, with the calls below it.
//
// Both releases' code is the same but for the folders of Civilization III
// and Play the World (docs/re/gog.md, 3.1), where GOG's exe reads the
// registry that its installer writes: the platform's install root stands for
// it, as the HLE's answer to the registry does (hle/src/services.cpp).

#include "civ3/game/paths.h"

#include "civ3/crt/runtime.h"
#include "civ3/override.h"
#include "platform/vfs.h"

#include <cstring>
#include <string>
#include <string_view>
#ifdef _WIN32
// The UCRT's name for it; it folds ASCII only in the C locale.
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif

CIV3_RECOMPILED(error_message);
CIV3_RECOMPILED(text_param_string);

namespace {

namespace crt = civ3::crt;
using civ3::gaddr;
using civ3::Scenario;

uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr8(rc::Cpu& c, uint32_t a, uint8_t v) { rc::wr8(c.mem, a, v); }
std::string text(const rc::Cpu& c, uint32_t a) { return civ3::ptr(c, a); }

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

// lstrcpynA's: at most n - 1 bytes, a byte at a time, and a NUL after them.
void lstrcpyn(rc::Cpu& c, uint32_t to, uint32_t from, uint32_t n) {
	uint32_t i = 0;
	for (; i + 1 < n && rd8(c, from + i); ++i) wr8(c, to + i, rd8(c, from + i));
	wr8(c, to + i, 0);
}

// The game's buffers of paths: MAX_PATH bytes.
constexpr uint32_t max_path = 0x104;

// The error box's keys.
constexpr uint32_t error_installation = civ3::globals::str_installation_error_civ3;
constexpr uint32_t error_not_found = civ3::globals::str_loadnotfound;
constexpr std::string_view scenarios = "Scenarios\\";

// _access's test for reading, its calls `depth` bytes below c.esp.
bool exists(rc::Cpu& c, uint32_t path, uint32_t depth = 0) {
	return civ3::direct_at<crt::_access>(c, depth, path, 4) != -1;
}

// A folder of the scenario, set when first asked for, with a '\' at its end:
// the original tests the byte before the NUL, which for an empty folder is
// the byte before the field.
template <auto set> uint32_t folder(rc::Cpu& c, uint32_t field) {
	if (rd8(c, field)) return field;
	if (!civ3::direct<set>(c, gaddr<char>(field), max_path)) civ3::call(c, civ3_error_message, {error_installation, 1});
	const uint32_t n = static_cast<uint32_t>(std::strlen(civ3::ptr(c, field)));
	if (rd8(c, field + n - 1) != '\\') put(c, field + n, "\\");
	return field;
}

} // namespace

// ------------------------------------------------------------ the folders

#ifdef CIV3_RELEASE_STEAM

bool civ3::paths::civ3_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t) {
	put(c, buffer.addr, "..");
	return true;
}

bool civ3::paths::ptw_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t) {
	put(c, buffer.addr, "..\\Civ3PTW");
	return true;
}

#else

namespace {

// RegQueryValueExA's of Install_Path into `size` bytes: nothing written where
// the value and its NUL do not fit.
bool install_path(rc::Cpu& c, uint32_t buffer, uint32_t size, std::string_view path) {
	if (size < path.size() + 1) return false;
	put(c, buffer, path);
	return true;
}

} // namespace

bool civ3::paths::civ3_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t size) {
	return install_path(c, buffer.addr, size, platform::vfs::kInstallRoot);
}

bool civ3::paths::ptw_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t size) {
	return install_path(c, buffer.addr, size, std::string(platform::vfs::kInstallRoot) + "\\civ3PTW");
}

#endif

civ3::gaddr<char> civ3::paths::scenario_civ3_folder(rc::Cpu& c, Scenario scenario) {
	return folder<civ3_folder>(c, scenario.civ3_folder().addr);
}

civ3::gaddr<char> civ3::paths::scenario_ptw_folder(rc::Cpu& c, Scenario scenario) {
	return folder<ptw_folder>(c, scenario.ptw_folder().addr);
}

// ------------------------------------------------------------ the scenario's folder

void civ3::paths::scenario_set_folder(rc::Cpu& c, Scenario scenario, gaddr<const char> path) {
	std::string dir = text(c, path.addr).substr(0, max_path - 1);
	if (!dir.empty() && dir.back() != '\\') {
		if (const size_t dot = dir.rfind('.'); dot != std::string::npos) dir.resize(dot);
		if (dir.size() < max_path - 1) dir += '\\';
	}
	const bool changed = strncasecmp(dir.c_str(), civ3::ptr(c, scenario.path().addr), max_path) != 0;
	scenario.path_changed() = changed;
	if (!changed) return;
	put(c, scenario.path().addr, dir);
	// From the guest's string, which can be the folder just written.
	lstrcpyn(c, scenario.file().addr, path.addr, max_path);
}

namespace {

// The finder's buffer, where the original's frame has it.
constexpr uint32_t depth = 0x104;

// Adler-32 of the file at `path`, read 0x1000 bytes at a time into a block of
// the heap: 1 for a file that cannot be opened, or without a block.
uint32_t adler32(rc::Cpu& c, uint32_t path) {
	constexpr uint32_t block_size = 0x1000, base = 65521;
	const uint32_t block = civ3::direct_at<crt::operator_new>(c, depth, block_size).addr;
	uint32_t sum = 1;
	if (const uint32_t stream = civ3::direct_at<crt::fopen>(c, depth, path, civ3::globals::str_rb).addr) {
		while (const uint32_t n = civ3::direct_at<crt::fread>(c, depth, block, 1u, block_size, stream)) {
			if (!block) {
				sum = 1;
				continue;
			}
			uint32_t a = sum & 0xffff, b = sum >> 16;
			for (uint32_t i = 0; i < n; ++i) {
				a = (rd8(c, block + i) + a) % base;
				b = (b + a) % base;
			}
			sum = b << 16 | a;
		}
		civ3::direct_at<crt::fclose>(c, depth, stream);
	}
	if (block) civ3::direct_at<crt::operator_delete>(c, depth, block);
	return sum;
}

} // namespace

void civ3::paths::scenario_find_folder(rc::Cpu& c, Scenario scenario, gaddr<const char> path) {
	const uint32_t local = c.esp - depth;
	const uint32_t sum = adler32(c, path.addr);
	const std::string name = text(c, path.addr);
	const std::string base = name.substr(name.rfind('\\') + 1);
	const auto same_file = [&](std::string_view candidate) {
		put(c, local, candidate);
		return exists(c, local, depth) && adler32(c, local) == sum;
	};
	const auto in = [&](gaddr<char> folder) { return text(c, folder.addr) + std::string(scenarios) + base; };
	const bool found = same_file(name) || same_file(std::string(scenarios) + base) ||
	                   same_file(in(direct_at<scenario_ptw_folder>(c, depth, scenario))) ||
	                   same_file(in(direct_at<scenario_civ3_folder>(c, depth, scenario)));
	if (!found) wr8(c, local, 0);
	direct_at<scenario_set_folder>(c, depth, scenario, local);
}

// ------------------------------------------------------------ the resolver

civ3::gaddr<char> civ3::paths::scenario_resolve(rc::Cpu& c, Scenario scenario, gaddr<const char> name, bool fatal) {
	const uint32_t found = scenario.found().addr;
	const std::string file = text(c, name.addr);
	const auto try_at = [&](std::string candidate) {
		put(c, found, candidate + file);
		return exists(c, found);
	};
	// A folder and the file: a '\' between them where the folder has none at
	// its end, or, for an empty one, where the byte before the buffer is none.
	const auto in = [&](std::string dir) {
		if ((dir.empty() ? rd8(c, found - 1) : static_cast<uint8_t>(dir.back())) != '\\') dir += '\\';
		return try_at(std::move(dir));
	};
	const std::string dir = text(c, scenario.path().addr);
	if (!dir.empty()) {
		// The search folders are in the folder's parent: the original copies
		// the folder and cuts it at its last '\' but one, or wholly where
		// it does not end in one, before it adds the search folder.
		const std::string list = text(c, civ3::globals::scenario_search_folders);
		std::string parent;
		if (dir.size() >= 2 && dir.back() == '\\') {
			const size_t cut = dir.rfind('\\', dir.size() - 2);
			if (cut != std::string::npos) parent = dir.substr(0, cut + 1);
		}
		for (size_t at = 0; at < list.size();) {
			const size_t end = std::min(list.find(';', at), list.size());
			put(c, found, dir);
			if (dir.back() == '\\') wr8(c, found + static_cast<uint32_t>(dir.size()) - 1, 0);
			wr8(c, found + static_cast<uint32_t>(parent.size()), 0);
			if (in(parent + list.substr(at, end - at))) return found;
			at = end + 1;
		}
		if (in(dir)) return found;
	}
	// The fantasy folder is the scenario's GAME section's too, which the
	// resolver clears before each search that gets this far.
	constexpr uint32_t fantasy = civ3::globals::scenario_search_path;
	constexpr uint32_t fantasy_size = sizeof(civ3::biq::GameSetupLayout::search_path);
	std::memset(civ3::ptr(c, fantasy), 0, fantasy_size);
	RC_AUDIT_WRITE(fantasy, fantasy_size);
	if (static_cast<int32_t>(rc::rd32(c.mem, civ3::globals::scenario_fantasy)) == 1) {
		put(c, fantasy, "Fantasy");
		if (in("Fantasy")) return found;
	}
	if (try_at("")) return found;
	if (try_at(text(c, direct<scenario_ptw_folder>(c, scenario).addr))) return found;
	if (try_at(text(c, direct<scenario_civ3_folder>(c, scenario).addr))) return found;
	put(c, found, file);
	if (fatal) {
		civ3::call(c, civ3_text_param_string, {0, name.addr, ~0u, ~0u});
		civ3::call(c, civ3_error_message, {error_not_found, 1});
	}
	return found;
}

CIV3_ADAPTER(civ3_folder, civ3::paths::civ3_folder);
CIV3_ADAPTER(ptw_folder, civ3::paths::ptw_folder);
CIV3_ADAPTER(scenario_civ3_folder, civ3::paths::scenario_civ3_folder);
CIV3_ADAPTER(scenario_ptw_folder, civ3::paths::scenario_ptw_folder);
CIV3_ADAPTER(scenario_set_folder, civ3::paths::scenario_set_folder);
CIV3_ADAPTER(scenario_find_folder, civ3::paths::scenario_find_folder);
CIV3_ADAPTER(scenario_resolve, civ3::paths::scenario_resolve);
