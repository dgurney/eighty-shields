// Guest paths as Windows resolves them from a current directory, without a
// file system: the platform's (platform::vfs::absolute, from the process's)
// and the file browser's, which keeps its folder to itself
// (civ3/ui/file_browser.cpp).
#pragma once

#include <cctype>
#include <string>
#include <string_view>
#include <vector>

namespace platform::path {

// `path` made absolute from the folder `from` (an absolute "X:\a\b"):
// "X:\a\b" again, '/' read as '\', without "." and "..", and without the
// dots and spaces that end a component, which Windows drops. A path with a
// drive is taken as it is, but a drive-relative one ("X:a"), which is from
// `from` where it is on that drive and from the drive's root otherwise; one
// that starts with '\' is from `from`'s drive's root.
inline std::string absolute(std::string_view path, std::string_view from) {
	std::string p(path);
	for (char& ch : p)
		if (ch == '/') ch = '\\';
	const std::string cwd(from);
	std::string drive;
	std::string rest;
	if (p.size() >= 2 && p[1] == ':') {
		drive = std::string(1, static_cast<char>(std::toupper(static_cast<unsigned char>(p[0])))) + ":";
		rest = p.substr(2);
		if (rest.empty() || rest[0] != '\\') {
			if (cwd.compare(0, 2, drive) == 0) rest = cwd.substr(2) + "\\" + rest;
			else rest = "\\" + rest;
		}
	} else if (!p.empty() && p[0] == '\\') {
		drive = cwd.substr(0, 2);
		rest = p;
	} else {
		drive = cwd.substr(0, 2);
		rest = cwd.substr(2) + "\\" + p;
	}
	std::vector<std::string> parts;
	size_t i = 0;
	while (i <= rest.size()) {
		size_t j = rest.find('\\', i);
		if (j == std::string::npos) j = rest.size();
		std::string comp = rest.substr(i, j - i);
		while (!comp.empty() && comp != "." && comp != ".." && (comp.back() == '.' || comp.back() == ' '))
			comp.pop_back();
		if (comp.empty() || comp == ".") {
		} else if (comp == "..") {
			if (!parts.empty()) parts.pop_back();
		} else {
			parts.push_back(comp);
		}
		i = j + 1;
	}
	std::string out = drive;
	for (const std::string& part : parts) out += "\\" + part;
	if (parts.empty()) out += "\\";
	return out;
}

} // namespace platform::path
