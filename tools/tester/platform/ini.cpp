// The tester's definitions of the platform's INI files (platform/ini.h) that
// hand-written code calls: the profile table of the state's file system
// (tools/tester/crates/gen-stubs/src/files_stubs.rs, FS_PROFILE), whatever the file and the section, as the stubs of
// GetPrivateProfileStringA and WritePrivateProfileStringA leave it.

#include "platform/ini.h"
#include "tester_files.h"

namespace platform::ini {

namespace {

namespace tf = tester_files;

uint32_t table(const rc::Cpu& c) { return rc::rd32(c.mem, tf::FS_PTR) + tf::FS_PROFILE; }

char fold(char ch) { return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch + 0x20) : ch; }

// The entry whose key is `key` without ASCII case, or 0.
uint32_t entry(const rc::Cpu& c, std::string_view key) {
	for (uint32_t i = 0; i < tf::NPROFILE; ++i) {
		const uint32_t e = table(c) + i * tf::PROFILE_ENTRY;
		if (!rc::rd8(c.mem, e)) continue;
		for (uint32_t k = 0; k < tf::PROFILE_KEY; ++k) {
			const char a = fold(k < key.size() ? key[k] : 0), b = fold(static_cast<char>(rc::rd8(c.mem, e + k)));
			if (a != b) break;
			if (!a) return e;
		}
	}
	return 0;
}

std::string text(const rc::Cpu& c, uint32_t a) {
	std::string s;
	for (uint8_t ch; (ch = rc::rd8(c.mem, a)); ++a) s += static_cast<char>(ch);
	return s;
}

void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	for (char ch : s) rc::wr8(c.mem, to++, static_cast<uint8_t>(ch));
	rc::wr8(c.mem, to, 0);
}

} // namespace

std::optional<std::string> get(rc::Cpu& c, std::string_view, std::string_view, std::string_view key) {
	const uint32_t e = entry(c, key);
	if (!e) return std::nullopt;
	return text(c, e + tf::PROFILE_KEY);
}

bool set(rc::Cpu& c, std::string_view, std::string_view, std::string_view key, std::string_view value) {
	if (key.size() >= tf::PROFILE_KEY || value.size() >= tf::PROFILE_VALUE) return false;
	uint32_t e = entry(c, key);
	for (uint32_t i = 0; !e && i < tf::NPROFILE; ++i)
		if (!rc::rd8(c.mem, table(c) + i * tf::PROFILE_ENTRY)) {
			e = table(c) + i * tf::PROFILE_ENTRY;
			put(c, e, key);
		}
	if (!e) return false;
	put(c, e + tf::PROFILE_KEY, value);
	return true;
}

} // namespace platform::ini
