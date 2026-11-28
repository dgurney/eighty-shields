// Game code never reads _errno (0x00651db0) or __doserrno (0x00651db9).
// The latter is read only inside the CRT after _lseek and _write failures.

#include "civ3/crt/runtime.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/override.h"
#include "platform/file.h"

#include <algorithm>
#include <optional>
#include <vector>

namespace file = platform::file;

namespace {

using civ3::FindData;

constexpr uint32_t file_attribute_normal = 0x80;
constexpr uint32_t access_write = 2;

// A file time as _findfirst's 32-bit time_t: -1 before 1970 and from 2039
// on, and wrapped past 2038-01-19. Windows counts file times in 100 ns
// ticks, so a time less than one tick before 1970 still counts as 1970.
int32_t timet(int64_t ns) {
	const int64_t ticks = ns / 100;
	if (ticks < 0) return -1;
	const int64_t seconds = ticks / 10000000;
	if (seconds >= 2177452800) return -1;
	return static_cast<int32_t>(static_cast<uint32_t>(seconds));
}

// The searches _findfirst has begun, by the number it gave the game; a
// closed search's number is given again.
std::vector<std::optional<file::Search>> g_searches;

// The search a number names, or null for one that is no search under way.
std::optional<file::Search>* live(int32_t search) {
	const auto i = static_cast<uint32_t>(search);
	return i < g_searches.size() && g_searches[i] ? &g_searches[i] : nullptr;
}

void fill(FindData data, const file::Entry& e) {
	const uint32_t attrib = file::windows_attributes(e.directory, e.read_only);
	data.attrib() = attrib == file_attribute_normal ? 0 : attrib;
	data.time_create() = timet(e.created);
	data.time_access() = timet(e.accessed);
	data.time_write() = timet(e.written);
	data.size() = static_cast<uint32_t>(e.size);
	civ3::Bytes(data.name().ptr()).strcpy(e.name.c_str());
}

} // namespace

int32_t civ3::crt::remove(gaddr<const char> path) {
	return file::remove(civ3::Bytes(path).str()) == file::Error::none ? 0 : -1;
}

int32_t civ3::crt::_access(gaddr<const char> path, int32_t mode) {
	const file::Attributes a = file::attributes(civ3::Bytes(path).str());
	if (a.error != file::Error::none) return -1;
	return a.read_only && mode & access_write ? -1 : 0;
}

// The platform does not track a read-only attribute; only existence is checked.
int32_t civ3::crt::_chmod(gaddr<const char> path, int32_t) {
	return file::attributes(civ3::Bytes(path).str()).error == file::Error::none ? 0 : -1;
}

int32_t civ3::crt::_mkdir(gaddr<const char> path) {
	return file::make_directory(civ3::Bytes(path).str()) == file::Error::none ? 0 : -1;
}

int32_t civ3::crt::rename(gaddr<const char> from, gaddr<const char> to) {
	return file::rename(civ3::Bytes(from).str(), civ3::Bytes(to).str()) == file::Error::none ? 0 : -1;
}

int32_t civ3::crt::_findfirst(gaddr<const char> pattern, FindData data) {
	file::Found f = file::find_first(civ3::Bytes(pattern).str());
	if (f.error != file::Error::none) return -1;
	fill(data, f.entry);
	auto it = std::find_if(g_searches.begin(), g_searches.end(), [](const auto& s) { return !s; });
	if (it == g_searches.end()) it = g_searches.insert(it, std::nullopt);
	*it = std::move(f.search);
	return static_cast<int32_t>(it - g_searches.begin());
}

int32_t civ3::crt::_findnext(int32_t search, FindData data) {
	std::optional<file::Search>* s = live(search);
	file::Entry e;
	if (!s || !file::find_next(**s, e)) return -1;
	fill(data, e);
	return 0;
}

int32_t civ3::crt::_findclose(int32_t search) {
	std::optional<file::Search>* s = live(search);
	if (!s) return -1;
	s->reset();
	return 0;
}

