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
// for it, as the HLE's answer to the registry does (hle/src/services.cpp).

#include "civ3/engine/native/snippets.h"
#include "civ3/ui/native/error_message.h"
#include "civ3/guest/bytes.h"
#include "civ3/game/scenario.h"
#include "civ3/source_literals.h"
#include "civ3/guest/override.h"
#include "civ3/game/paths.h"

#include "civ3/crt/runtime.h"
#include "platform/vfs.h"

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
using civ3::gaddr;
using civ3::Scenario;

using civ3::Bytes;

std::string text(Bytes source) { return std::string(source.str()); }

// strcpy's bytes, including a NUL even for a string_view of part of a string.
void put(Bytes to, std::string_view s) {
	to.copy(s.data(), s.size());
	to.at<uint8_t>(static_cast<uint32_t>(s.size())) = 0;
}

// lstrcpynA: copy one byte at a time, and include the ending NUL.
void lstrcpyn(Bytes to, Bytes from, uint32_t n) {
	uint32_t i = 0;
	for (; i + 1 < n && from.at<uint8_t>(i); ++i)
		to.at<uint8_t>(i) = from.at<uint8_t>(i).get();
	to.at<uint8_t>(i) = 0;
}

// The game's buffers of paths: MAX_PATH bytes.
constexpr uint32_t max_path = 0x104;

// The error box's keys.
const gaddr<const char> error_installation = ::source_literals::str_installation_error_civ3.ptr();
const gaddr<const char> error_not_found = ::source_literals::str_loadnotfound.ptr();
constexpr std::string_view scenarios = "Scenarios\\";

// _access's test for reading, its calls `depth` bytes below c.esp.
bool exists(rc::Cpu& c, Bytes path, uint32_t depth = 0) {
	return civ3::direct_at<crt::_access>(c, depth, path.ptr<const char>(), 4) != -1;
}

// A folder of the scenario, set when first asked for, with a '\' at its end:
// the original tests the byte before the NUL, which for an empty folder is
// the byte before the field.
template <auto set> gaddr<char> folder(rc::Cpu& c, Bytes field) {
	if (field.at<uint8_t>(0)) return field.ptr<char>();
	if (!civ3::direct<set>(c, field.ptr<char>(), max_path))
		civ3::direct<civ3::ui::error_message>(c, error_installation, 1);
	const uint32_t n = static_cast<uint32_t>(field.str().size());
	if (field.at<uint8_t>(n - 1) != '\\') put(field + n, "\\");
	return field.ptr<char>();
}

} // namespace

// ------------------------------------------------------------ the folders

namespace {

// RegQueryValueExA's of Install_Path into `size` bytes: nothing written where
// the value and its NUL do not fit.
bool install_path(Bytes buffer, uint32_t size, std::string_view path) {
	if (size < path.size() + 1) return false;
	put(buffer, path);
	return true;
}

} // namespace

bool civ3::paths::civ3_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t size) {
	return install_path(Bytes(c, buffer), size, platform::vfs::kInstallRoot);
}

bool civ3::paths::ptw_folder(rc::Cpu& c, gaddr<char> buffer, uint32_t size) {
	return install_path(Bytes(c, buffer), size, std::string(platform::vfs::kInstallRoot) + "\\civ3PTW");
}

civ3::gaddr<char> civ3::paths::scenario_civ3_folder(rc::Cpu& c, Scenario scenario) {
	return folder<civ3_folder>(c, civ3::bytes_of(scenario.civ3_folder()));
}

civ3::gaddr<char> civ3::paths::scenario_ptw_folder(rc::Cpu& c, Scenario scenario) {
	return folder<ptw_folder>(c, civ3::bytes_of(scenario.ptw_folder()));
}

// ------------------------------------------------------------ the scenario's folder

void civ3::paths::scenario_set_folder(rc::Cpu& c, Scenario scenario, gaddr<const char> path) {
	std::string dir = text(Bytes(c, path)).substr(0, max_path - 1);
	if (!dir.empty() && dir.back() != '\\') {
		if (const size_t dot = dir.rfind('.'); dot != std::string::npos) dir.resize(dot);
		if (dir.size() < max_path - 1) dir += '\\';
	}
	const bool changed = strncasecmp(dir.c_str(), civ3::bytes_of(scenario.path()).str().data(), max_path) != 0;
	scenario.path_changed() = changed;
	if (!changed) return;
	put(civ3::bytes_of(scenario.path()), dir);
	// From the guest's string, which can be the folder just written.
	lstrcpyn(civ3::bytes_of(scenario.file()), Bytes(c, path), max_path);
}

// ------------------------------------------------------------ the scenario file's sum

uint32_t civ3::paths::file_adler32(rc::Cpu& c, gaddr<const char> path, uint32_t depth) {
	constexpr uint32_t block_size = 0x1000, base = 65521;
	const Bytes block(c, direct_at<crt::operator_new>(c, depth, block_size));
	uint32_t sum = 1;
	if (const civ3::gaddr<civ3::CrtFile> stream = direct_at<crt::fopen>(c, depth, path, ::civ3::source_literals::str_rb.ptr())) {
		while (const uint32_t n = direct_at<crt::fread>(c, depth, block.ptr(), 1u, block_size, stream)) {
			if (!block) {
				sum = 1;
				continue;
			}
			uint32_t a = sum & 0xffff, b = sum >> 16;
			for (uint32_t i = 0; i < n; ++i) {
				a = (block.at<uint8_t>(i) + a) % base;
				b = (b + a) % base;
			}
			sum = b << 16 | a;
		}
		direct_at<crt::fclose>(c, depth, stream);
	}
	if (block) direct_at<crt::operator_delete>(c, depth, block.ptr());
	return sum;
}

namespace {

// The finder's buffer, where the original's frame has it.
constexpr uint32_t depth = 0x104;

} // namespace

void civ3::paths::scenario_find_folder(rc::Cpu& c, Scenario scenario, gaddr<const char> path) {
	civ3::storage_t<char[max_path]> local_storage{};
	const Bytes local = civ3::bytes_of(civ3::local_view<char[max_path]>(local_storage));
	const uint32_t sum = file_adler32(c, path, depth);
	const std::string name = text(Bytes(c, path));
	const std::string base = name.substr(name.rfind('\\') + 1);
	const auto same_file = [&](std::string_view candidate) {
		put(local, candidate);
		return exists(c, local, depth) && file_adler32(c, local.ptr<const char>(), depth) == sum;
	};
	const auto in = [&](gaddr<char> folder) { return text(Bytes(c, folder)) + std::string(scenarios) + base; };
	const bool found = same_file(name) || same_file(std::string(scenarios) + base) ||
	                   same_file(in(direct_at<scenario_ptw_folder>(c, depth, scenario))) ||
	                   same_file(in(direct_at<scenario_civ3_folder>(c, depth, scenario)));
	if (!found) local.at<uint8_t>(0) = 0;
	direct_at<scenario_set_folder>(c, depth, scenario, local.ptr<const char>());
}

// ------------------------------------------------------------ the resolver

civ3::gaddr<char> civ3::paths::scenario_resolve(rc::Cpu& c, Scenario scenario, gaddr<const char> name, bool fatal) {
	const Bytes found = civ3::bytes_of(scenario.found());
	const std::string file = text(Bytes(c, name));
	const auto try_at = [&](std::string candidate) {
		put(found, candidate + file);
		return exists(c, found);
	};
	// A folder and the file: a '\' between them where the folder has none at
	// its end, or, for an empty one, where the byte before the buffer is none.
	const auto in = [&](std::string dir) {
		if ((dir.empty() ? found.at<uint8_t>(~0u).get() : static_cast<uint8_t>(dir.back())) != '\\') dir += '\\';
		return try_at(std::move(dir));
	};
	const std::string dir = text(civ3::bytes_of(scenario.path()));
	if (!dir.empty()) {
		// The search folders are in the folder's parent: the original copies
		// the folder and cuts it at its last '\' but one, or wholly where
		// it does not end in one, before it adds the search folder.
		const std::string list = text(civ3::bytes_of(the_scenario(c).game_setup().search_folders()));
		std::string parent;
		if (dir.size() >= 2 && dir.back() == '\\') {
			const size_t cut = dir.rfind('\\', dir.size() - 2);
			if (cut != std::string::npos) parent = dir.substr(0, cut + 1);
		}
		for (size_t at = 0; at < list.size();) {
			const size_t end = std::min(list.find(';', at), list.size());
			put(found, dir);
			if (dir.back() == '\\') found.at<uint8_t>(static_cast<uint32_t>(dir.size()) - 1) = 0;
			found.at<uint8_t>(static_cast<uint32_t>(parent.size())) = 0;
			if (in(parent + list.substr(at, end - at))) return found.ptr<char>();
			at = end + 1;
		}
		if (in(dir)) return found.ptr<char>();
	}
	// The fantasy folder is the scenario's GAME section's too, which the
	// resolver clears before each search that gets this far.
	const Text<sizeof(biq::GameSetupLayout::search_path)> search_path = the_scenario(c).game_setup().search_path();
	const Bytes fantasy = civ3::bytes_of(search_path);
	fantasy.fill(0, search_path.count);
	if (civ3::the_scenario(c).game_setup().fantasy_mode() == 1) {
		put(fantasy, "Fantasy");
		if (in("Fantasy")) return found.ptr<char>();
	}
	if (try_at("")) return found.ptr<char>();
	if (try_at(text(Bytes(c, direct<scenario_ptw_folder>(c, scenario))))) return found.ptr<char>();
	if (try_at(text(Bytes(c, direct<scenario_civ3_folder>(c, scenario))))) return found.ptr<char>();
	put(found, file);
	if (fatal) {
		direct<engine::text_param_string>(c, 0, name, -1, -1);
		direct<ui::error_message>(c, error_not_found, 1);
	}
	return found.ptr<char>();
}

CIV3_ADAPTER(civ3_folder, civ3::paths::civ3_folder);
CIV3_ADAPTER(ptw_folder, civ3::paths::ptw_folder);
CIV3_ADAPTER(scenario_civ3_folder, civ3::paths::scenario_civ3_folder);
CIV3_ADAPTER(scenario_ptw_folder, civ3::paths::scenario_ptw_folder);
CIV3_ADAPTER(scenario_set_folder, civ3::paths::scenario_set_folder);
CIV3_ADAPTER(scenario_find_folder, civ3::paths::scenario_find_folder);
CIV3_ADAPTER(scenario_resolve, civ3::paths::scenario_resolve);
