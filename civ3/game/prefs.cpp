// The game's preferences (civ3/include/civ3/game/prefs.h).

#include "civ3/game/prefs.h"

#include "civ3/engine/files.h"
#include "civ3/override.h"
#include "platform/ini.h"

#include <algorithm>
#include <cstring>
#include <string>

namespace {

using civ3::gaddr;

std::string text(const rc::Cpu& c, uint32_t a) { return civ3::ptr(c, a); }

// strcpy's: the bytes and the NUL.
void put(rc::Cpu& c, uint32_t to, std::string_view s) {
	std::memcpy(civ3::ptr(c, to), s.data(), s.size());
	rc::wr8(c.mem, to + static_cast<uint32_t>(s.size()), 0);
	RC_AUDIT_WRITE(to, static_cast<uint32_t>(s.size() + 1));
}

std::string file(const rc::Cpu& c) { return text(c, rc::rd32(c.mem, civ3::globals::prefs_file)); }
std::string section(const rc::Cpu& c) { return text(c, rc::rd32(c.mem, civ3::globals::prefs_section)); }
uint32_t value_buffer(const rc::Cpu& c) { return rc::rd32(c.mem, civ3::globals::prefs_value); }

// GetPrivateProfileStringA's into the value buffer of its 0x100 bytes: the
// key's value, or the default without the spaces at its end, cut to 0xff
// bytes.
void profile_string(rc::Cpu& c, uint32_t key, std::string def) {
	auto v = platform::ini::get(c, file(c), section(c), text(c, key));
	if (!v) {
		def.erase(def.find_last_not_of(' ') + 1);
		v = std::move(def);
	}
	put(c, value_buffer(c), std::string_view(*v).substr(0, 0xff));
}

// The reader's line, its next reset to it, as the originals leave them.
uint32_t line(rc::Cpu& c) {
	const civ3::TextReader reader(c, civ3::globals::text_reader);
	reader.next().set(reader.line().get());
	return reader.line().get();
}

// atoi's in the C locale: white space, a sign and the digits, wrapping.
int32_t number(const rc::Cpu& c, uint32_t s) {
	const char* p = civ3::ptr(c, s);
	while (*p == ' ' || (*p >= '\t' && *p <= '\r')) ++p;
	const char sign = *p;
	if (sign == '-' || sign == '+') ++p;
	uint32_t total = 0;
	for (; *p >= '0' && *p <= '9'; ++p) total = total * 10 + static_cast<uint32_t>(*p - '0');
	return static_cast<int32_t>(sign == '-' ? 0 - total : total);
}

} // namespace

int32_t civ3::prefs::read_int(rc::Cpu& c, gaddr<const char> key, int32_t value, int32_t flag) {
	const std::string def = std::to_string(value);
	put(c, civ3::globals::temp_str, def);
	if (flag) put(c, value_buffer(c), def);
	else profile_string(c, key.addr, def);
	return number(c, line(c));
}

civ3::gaddr<char> civ3::prefs::read_string(rc::Cpu& c, gaddr<const char> key, gaddr<const char> value, int32_t flag) {
	bool ask = false;
	if (!flag) {
		profile_string(c, civ3::globals::prefs_format_key, "0");
		ask = number(c, value_buffer(c)) == 2;
	}
	if (ask) profile_string(c, key.addr, text(c, value.addr));
	else put(c, value_buffer(c), text(c, value.addr));
	return line(c);
}

uint32_t civ3::prefs::write_int(rc::Cpu& c, gaddr<const char> key, uint32_t value, int32_t bits) {
	std::string s;
	if (bits)
		for (int i = 31; i >= 0; --i) s += value >> i & 1 ? '1' : '0';
	else
		s = std::to_string(static_cast<int32_t>(value));
	put(c, civ3::globals::temp_str, s);
	return platform::ini::set(c, file(c), section(c), text(c, key.addr), s);
}

uint32_t civ3::prefs::write_string(rc::Cpu& c, gaddr<const char> key, gaddr<const char> value) {
	return platform::ini::set(c, file(c), section(c), text(c, key.addr), text(c, value.addr));
}

int32_t civ3::prefs::read_and_write_int(rc::Cpu& c, gaddr<const char> key, int32_t value) {
	const int32_t v = civ3::direct<read_int>(c, key, value, 0);
	civ3::direct<write_int>(c, key, static_cast<uint32_t>(v), 0);
	return v;
}

CIV3_ADAPTER(prefs_read_int, civ3::prefs::read_int);
CIV3_ADAPTER(prefs_read_string, civ3::prefs::read_string);
CIV3_ADAPTER(prefs_write_int, civ3::prefs::write_int);
CIV3_ADAPTER(prefs_write_string, civ3::prefs::write_string);
CIV3_ADAPTER(prefs_read_and_write_int, civ3::prefs::read_and_write_int);
