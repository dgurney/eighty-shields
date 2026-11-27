// The guest's INI files on the host's (platform/ini.h).

#include "platform/log.h"
#include "platform/ini.h"
#include "platform/host/rounds.h"

#include "platform/cp1252.h"
#include "platform/vfs.h"

#include <algorithm>
#include <fstream>
#include <mutex>

namespace platform::ini {

namespace {

std::mutex g_lock;

struct Answer {
	std::string section, key, value;
};
std::vector<Answer> g_answers;

std::string trim(std::string_view s) {
	const auto ws = " \t\r\n";
	const size_t a = s.find_first_not_of(ws);
	if (a == std::string_view::npos) return {};
	return std::string(s.substr(a, s.find_last_not_of(ws) + 1 - a));
}

bool ieq(std::string_view a, std::string_view b) {
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
		return cp1252::to_lower(static_cast<uint8_t>(x)) == cp1252::to_lower(static_cast<uint8_t>(y));
	});
}

std::vector<std::string> read_lines(std::string_view file) {
	std::vector<std::string> lines;
	const auto host = vfs::to_host(file);
	if (!host) return lines;
	std::ifstream in(*host, std::ios::binary);
	std::string l;
	while (std::getline(in, l)) {
		if (!l.empty() && l.back() == '\r') l.pop_back();
		lines.push_back(l);
	}
	return lines;
}

bool write_lines(std::string_view file, const std::vector<std::string>& lines) {
	const auto path = vfs::to_host_write(file, true);
	if (!path) return false;
	std::ofstream out(*path, std::ios::binary | std::ios::trunc);
	for (const auto& l : lines) out << l << "\r\n";
	out.close();
	if (!out) {
		PLATFORM_WARN("cannot write %s", path->string().c_str());
		return false;
	}
	vfs::written(file);
	return true;
}

// A section's name if the line starts one.
std::optional<std::string> section_of(const std::string& raw) {
	const std::string l = trim(raw);
	if (l.empty() || l[0] != '[') return std::nullopt;
	return l.substr(1, l.find(']') - 1);
}

// The lines of `section`: its header's index and the index past its last
// line, or none.
std::optional<std::pair<size_t, size_t>> find_section(const std::vector<std::string>& lines, std::string_view section) {
	for (size_t i = 0; i < lines.size(); ++i) {
		const auto name = section_of(lines[i]);
		if (!name || !ieq(*name, section)) continue;
		size_t end = i + 1;
		while (end < lines.size() && !section_of(lines[end])) ++end;
		return std::pair{i, end};
	}
	return std::nullopt;
}

// The key of a line of keys, or none (a comment or a line without '=').
std::optional<std::string> key_of(const std::string& raw) {
	const std::string l = trim(raw);
	const size_t eq = l.find('=');
	if (l.empty() || l[0] == ';' || eq == std::string::npos) return std::nullopt;
	return trim(std::string_view(l).substr(0, eq));
}

} // namespace

std::optional<std::string> get(rc::Cpu&, std::string_view file, std::string_view section, std::string_view key) {
	std::lock_guard lk(g_lock);
	for (const auto& a : g_answers)
		if (ieq(a.section, section) && ieq(a.key, key)) return a.value;
	const auto lines = read_lines(file);
	const auto s = find_section(lines, section);
	if (!s) return std::nullopt;
	for (size_t i = s->first + 1; i < s->second; ++i) {
		if (const auto k = key_of(lines[i]); !k || !ieq(*k, key)) continue;
		std::string v = trim(std::string_view(lines[i]).substr(lines[i].find('=') + 1));
		if (v.size() >= 2 && ((v.front() == '"' && v.back() == '"') || (v.front() == '\'' && v.back() == '\'')))
			v = v.substr(1, v.size() - 2);
		return v;
	}
	return std::nullopt;
}

bool set(rc::Cpu&, std::string_view file, std::string_view section, std::string_view key, std::string_view value) {
	platform::host::rounds::effect("ini::set");
	std::lock_guard lk(g_lock);
	auto lines = read_lines(file);
	auto s = find_section(lines, section);
	if (!s) {
		lines.push_back("[" + std::string(section) + "]");
		s = std::pair{lines.size() - 1, lines.size()};
	}
	const std::string line = std::string(key) + "=" + std::string(value);
	bool done = false;
	for (size_t i = s->first + 1; i < s->second && !done; ++i)
		if (const auto k = key_of(lines[i]); k && ieq(*k, key)) {
			lines[i] = line;
			done = true;
		}
	if (!done) {
		// After the section's last line that is not blank.
		size_t at = s->second;
		while (at > s->first + 1 && trim(lines[at - 1]).empty()) --at;
		lines.insert(lines.begin() + static_cast<std::ptrdiff_t>(at), line);
	}
	return write_lines(file, lines);
}

std::vector<std::string> sections(std::string_view file) {
	std::lock_guard lk(g_lock);
	std::vector<std::string> out;
	for (const auto& l : read_lines(file))
		if (auto name = section_of(l)) out.push_back(std::move(*name));
	return out;
}

std::vector<std::string> keys(std::string_view file, std::string_view section) {
	std::lock_guard lk(g_lock);
	std::vector<std::string> out;
	const auto lines = read_lines(file);
	// Windows lists a line without '=' as a key too.
	if (const auto s = find_section(lines, section))
		for (size_t i = s->first + 1; i < s->second; ++i)
			if (const std::string l = trim(lines[i]); !l.empty() && l[0] != ';')
				out.push_back(trim(std::string_view(l).substr(0, l.find('='))));
	return out;
}

bool remove(std::string_view file, std::string_view section, std::optional<std::string_view> key) {
	platform::host::rounds::effect("ini::remove");
	std::lock_guard lk(g_lock);
	auto lines = read_lines(file);
	const auto s = find_section(lines, section);
	if (!s) return true;
	const auto begin = lines.begin();
	if (!key) {
		lines.erase(begin + static_cast<std::ptrdiff_t>(s->first), begin + static_cast<std::ptrdiff_t>(s->second));
	} else {
		for (size_t i = s->first + 1; i < s->second; ++i)
			if (const auto k = key_of(lines[i]); k && ieq(*k, *key)) {
				lines.erase(begin + static_cast<std::ptrdiff_t>(i));
				break;
			}
	}
	return write_lines(file, lines);
}

void answer(std::string_view section, std::string_view key, std::string value) {
	std::lock_guard lk(g_lock);
	g_answers.push_back({std::string(section), std::string(key), std::move(value)});
}

} // namespace platform::ini
