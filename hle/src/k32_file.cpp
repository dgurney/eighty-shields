// KERNEL32: files, directories, file mappings and INI files. The files
// and directories are the platform's (platform/file.h): these keep the
// rules of Windows that the platform leaves to its callers, the access
// rights, the dispositions' and calls' last errors, and the find data.

#include "hle/config.h"
#include "hle/hle.h"
#include "hle/objects.h"
#include "platform/cp1252.h"
#include "platform/file.h"
#include "platform/vfs.h"

#include <fstream>
#include <map>
#include <mutex>

namespace hle {

namespace fs = std::filesystem;
namespace file = platform::file;
using file::Error;

namespace {

// The standard handles, which write to the log; a file's handle is the
// platform's.
struct Console : KObject {
	int which = 0;
	const char* kind() const override { return "console"; }
};

uint32_t g_std[3] = {0, 0, 0};

uint32_t std_handle(int which) {
	if (!g_std[which]) {
		auto f = std::make_shared<Console>();
		f->which = which;
		g_std[which] = handle_new(f);
	}
	return g_std[which];
}

// Sets the last error of a call that failed with `e`, for its result.
uint32_t fail(Error e, uint32_t result, uint32_t exists = ERROR_FILE_EXISTS) {
	set_last_error(file::windows_error(e, exists));
	return result;
}

// Windows' attributes: a directory, a read-only file, or a file with the
// archive attribute, which Windows reports for one that is neither.
uint32_t win32_attributes(bool directory, bool read_only) {
	if (directory) return 0x10 | (read_only ? 0x1 : 0);
	return read_only ? 0x21 : 0x80; // FILE_ATTRIBUTE_READONLY | ARCHIVE, or NORMAL
}

} // namespace

// ------------------------------------------------------------ std handles

HLE_API("kernel32", GetStdHandle, 1) {
	switch (A(0)) {
	case 0xFFFFFFF6: return std_handle(0);
	case 0xFFFFFFF5: return std_handle(1);
	case 0xFFFFFFF4: return std_handle(2);
	}
	return INVALID_HANDLE_VALUE;
}

HLE_API("kernel32", SetStdHandle, 2) { return 1; }

HLE_API("kernel32", GetFileType, 1) {
	if (file::is_open(A(0))) return 1;       // FILE_TYPE_DISK
	return handle_as<Console>(A(0)) ? 2 : 0; // FILE_TYPE_CHAR : FILE_TYPE_UNKNOWN
}

HLE_API("kernel32", SetHandleCount, 1) { return A(0); }

// ----------------------------------------------------------------- files

HLE_API("kernel32", CreateFileA, 7) {
	const uint32_t access_mask = A(1), disposition = A(4);
	// GENERIC_READ or FILE_READ_DATA, GENERIC_WRITE or FILE_WRITE_DATA, or GENERIC_ALL for both.
	const uint8_t access = (access_mask & 0x90000001 ? file::reading : 0) |
	                       (access_mask & 0x50000002 ? file::writing : 0);
	file::Disposition how;
	switch (disposition) {
	case 1: how = file::Disposition::create_new; break;
	case 2: how = file::Disposition::create_always; break;
	case 3: how = file::Disposition::open_existing; break;
	case 4: how = file::Disposition::open_always; break;
	case 5: how = file::Disposition::truncate_existing; break;
	default: set_last_error(ERROR_INVALID_PARAMETER); return INVALID_HANDLE_VALUE;
	}
	const file::Opened f = file::open(c, A(0), access, how);
	if (f.error != Error::none) return fail(f.error, INVALID_HANDLE_VALUE);
	const bool reopened = f.existed && (how == file::Disposition::create_always || how == file::Disposition::open_always);
	set_last_error(reopened ? ERROR_ALREADY_EXISTS : ERROR_SUCCESS);
	return f.handle;
}

HLE_API("kernel32", ReadFile, 5) {
	const uint32_t buf = A(1), n = A(2), out = A(3);
	const file::Transfer t = file::read(c, A(0), buf, n);
	wrnz32(out, t.bytes);
	return t.error == Error::none ? 1 : fail(t.error, 0);
}

HLE_API("kernel32", WriteFile, 5) {
	const uint32_t buf = A(1), n = A(2), out = A(3);
	if (const auto con = handle_as<Console>(A(0))) {
		std::string s(reinterpret_cast<const char*>(gm() + buf), n);
		while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
		if (!s.empty()) RC_INFO("guest %s: %s", con->which == 2 ? "stderr" : "stdout", s.c_str());
		wrnz32(out, n);
		return 1;
	}
	const file::Transfer t = file::write(c, A(0), buf, n);
	wrnz32(out, t.bytes);
	return t.error == Error::none ? 1 : fail(t.error, 0);
}

HLE_API("kernel32", SetFilePointer, 4) {
	const uint32_t hi_ptr = A(2), method = A(3);
	int64_t off = static_cast<int32_t>(A(1));
	if (hi_ptr) off = static_cast<int64_t>((static_cast<uint64_t>(rd32(hi_ptr)) << 32) | A(1));
	const file::Position p = file::seek(c, A(0), off, static_cast<file::Origin>(method));
	if (p.error != Error::none) return fail(p.error, 0xFFFFFFFF);
	wrnz32(hi_ptr, static_cast<uint32_t>(static_cast<uint64_t>(p.offset) >> 32));
	set_last_error(ERROR_SUCCESS);
	return static_cast<uint32_t>(p.offset);
}

HLE_API("kernel32", GetFileSize, 2) {
	const file::Position p = file::size(c, A(0));
	if (p.error != Error::none) return fail(p.error, 0xFFFFFFFF);
	wrnz32(A(1), static_cast<uint32_t>(static_cast<uint64_t>(p.offset) >> 32));
	return static_cast<uint32_t>(p.offset);
}

HLE_API("kernel32", SetEndOfFile, 1) {
	const Error e = file::truncate(c, A(0));
	return e == Error::none ? 1 : fail(e, 0);
}

HLE_API("kernel32", FlushFileBuffers, 1) {
	const Error e = file::commit(c, A(0));
	return e == Error::none ? 1 : fail(e, 0);
}

HLE_API("kernel32", DeleteFileA, 1) {
	const Error e = file::remove(c, A(0));
	return e == Error::none ? 1 : fail(e, 0);
}

HLE_API("kernel32", MoveFileA, 2) {
	const Error e = file::rename(c, A(0), A(1));
	return e == Error::none ? 1 : fail(e, 0, ERROR_ALREADY_EXISTS);
}

HLE_API("kernel32", CreateDirectoryA, 2) {
	const Error e = file::make_directory(c, A(0));
	return e == Error::none ? 1 : fail(e, 0, ERROR_ALREADY_EXISTS);
}

HLE_API("kernel32", GetFileAttributesA, 1) {
	const file::Attributes a = file::attributes(c, A(0));
	if (a.error != Error::none) return fail(a.error, 0xFFFFFFFF);
	return win32_attributes(a.directory, a.read_only);
}

// The game only sets or clears the read-only attribute of its own files
// (WinMain's on conquests.biq and conquests.mb), which changes nothing it reads.
HLE_API("kernel32", SetFileAttributesA, 2) { return 1; }

HLE_API("kernel32", GetCurrentDirectoryA, 2) {
	const std::string d = platform::vfs::cwd();
	if (A(0) <= d.size()) return static_cast<uint32_t>(d.size() + 1);
	return copy_out(A(1), A(0), d);
}

HLE_API("kernel32", SetCurrentDirectoryA, 1) {
	if (!platform::vfs::set_cwd(cstr(A(0)))) {
		set_last_error(ERROR_PATH_NOT_FOUND);
		return 0;
	}
	return 1;
}

HLE_API("kernel32", GetDriveTypeA, 1) {
	std::string root = A(0) ? cstr(A(0)) : platform::vfs::cwd().substr(0, 3);
	const char d = static_cast<char>(std::toupper(static_cast<unsigned char>(root[0])));
	return d == 'C' ? 3 : 1; // DRIVE_FIXED : DRIVE_NO_ROOT_DIR
}

// ------------------------------------------------------------------ find

namespace {
void fill_find_data(uint32_t p, const file::Entry& e) {
	std::memset(gw(p, 320), 0, 320);
	wr32(p + 0, win32_attributes(e.directory, e.read_only));
	wr32(p + 4, static_cast<uint32_t>(e.created)); wr32(p + 8, static_cast<uint32_t>(e.created >> 32));
	wr32(p + 12, static_cast<uint32_t>(e.accessed)); wr32(p + 16, static_cast<uint32_t>(e.accessed >> 32));
	wr32(p + 20, static_cast<uint32_t>(e.written)); wr32(p + 24, static_cast<uint32_t>(e.written >> 32));
	wr32(p + 28, static_cast<uint32_t>(e.size >> 32));
	wr32(p + 32, static_cast<uint32_t>(e.size));
	copy_out(p + 44, 260, e.name);
}
} // namespace

HLE_API("kernel32", FindFirstFileA, 2) {
	const file::Found f = file::find_first(c, A(0));
	if (f.error != Error::none) return fail(f.error, INVALID_HANDLE_VALUE);
	fill_find_data(A(1), f.entry);
	return f.search;
}

HLE_API("kernel32", FindNextFileA, 2) {
	file::Entry e;
	const Error error = file::find_next(c, A(0), e);
	if (error != Error::none) return fail(error, 0);
	fill_find_data(A(1), e);
	return 1;
}

HLE_API("kernel32", FindClose, 1) {
	const Error e = file::find_close(c, A(0));
	return e == Error::none ? 1 : fail(e, 0);
}

// ---------------------------------------------------------- file mapping
//
// Views are private copies of the file; writable views are written back
// when unmapped. The game unmaps a view before it closes the file.

namespace {
struct Mapping : KObject {
	file::Handle file = 0; // 0 for memory without a file
	uint64_t size = 0;
	const char* kind() const override { return "mapping"; }
};
struct View {
	std::shared_ptr<Mapping> map;
	uint64_t offset = 0;
	uint32_t size = 0;
	bool writable = false;
};
std::mutex g_views_lock;
std::map<uint32_t, View> g_views;

} // namespace

HLE_API("kernel32", CreateFileMappingA, 6) {
	auto m = std::make_shared<Mapping>();
	if (A(0) != INVALID_HANDLE_VALUE) {
		if (!file::is_open(A(0))) {
			set_last_error(ERROR_INVALID_HANDLE);
			return 0;
		}
		m->file = A(0);
	}
	m->size = (static_cast<uint64_t>(A(3)) << 32) | A(4);
	if (!m->size && m->file) {
		const file::Position p = file::size(c, m->file);
		if (p.error != Error::none) return fail(p.error, 0);
		m->size = static_cast<uint64_t>(p.offset);
	}
	if (!m->size) {
		set_last_error(ERROR_FILE_INVALID); // as Windows does for an empty file
		return 0;
	}
	if (A(5)) {
		const std::string name = cstr(A(5));
		if (auto existing = find_named(name)) {
			if (!std::dynamic_pointer_cast<Mapping>(existing)) {
				set_last_error(ERROR_INVALID_HANDLE);
				return 0;
			}
			set_last_error(ERROR_ALREADY_EXISTS);
			return handle_new(existing);
		}
		add_named(name, m); // views are private copies, so other processes don't matter
	}
	set_last_error(ERROR_SUCCESS);
	return handle_new(m);
}

HLE_API("kernel32", MapViewOfFile, 5) {
	auto m = handle_as<Mapping>(A(0));
	if (!m) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	const uint64_t off = (static_cast<uint64_t>(A(2)) << 32) | A(3);
	uint32_t size = A(4) ? A(4) : static_cast<uint32_t>(m->size - off);
	const uint32_t a = rc::vm_reserve(0, size, "file view");
	if (!a) {
		set_last_error(ERROR_NOT_ENOUGH_MEMORY);
		return 0;
	}
	rc::vm_commit(a, size);
	if (!m->file) written(a, size);
	if (m->file) {
		if (const Error e = file::read_at(c, m->file, off, a, size).error; e != Error::none) {
			rc::vm_release(a);
			return fail(e, 0);
		}
	}
	std::lock_guard lk(g_views_lock);
	g_views[a] = View{m, off, size, (A(1) & 0x2) != 0}; // FILE_MAP_WRITE
	return a;
}

HLE_API("kernel32", UnmapViewOfFile, 1) {
	View v;
	{
		std::lock_guard lk(g_views_lock);
		auto it = g_views.find(A(0));
		if (it == g_views.end()) return 0;
		v = it->second;
		g_views.erase(it);
	}
	Error e = Error::none;
	if (v.writable && v.map->file)
		e = file::write_at(c, v.map->file, v.offset, A(0), v.size).error;
	if (e != Error::none) {
		RC_WARN("UnmapViewOfFile: writing a view back failed");
		set_last_error(file::windows_error(e));
	}
	rc::vm_release(A(0));
	return e == Error::none;
}

// ------------------------------------------------------------- INI files

namespace {

std::mutex g_ini_lock;

// A bare file name means "the Windows directory" on Windows; the game's INI
// files live next to the exe, so look there instead.
std::string ini_guest_name(uint32_t name_ptr) {
	std::string n = name_ptr ? cstr(name_ptr) : "win.ini";
	if (n.find_first_of("\\/") == std::string::npos) n = std::string(platform::vfs::kInstallRoot) + "\\Conquests\\" + n;
	return n;
}

fs::path ini_path(uint32_t name_ptr) { return platform::vfs::to_host(ini_guest_name(name_ptr)).value_or(fs::path()); }

std::string trim(std::string s) {
	const auto ws = " \t\r\n";
	s.erase(0, s.find_first_not_of(ws));
	s.erase(s.find_last_not_of(ws) + 1);
	return s;
}

bool ieq(std::string_view a, std::string_view b) {
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
		return platform::cp1252::to_lower(static_cast<uint8_t>(x)) == platform::cp1252::to_lower(static_cast<uint8_t>(y));
	});
}

std::vector<std::string> read_lines(const fs::path& p) {
	std::vector<std::string> lines;
	std::ifstream in(p, std::ios::binary);
	std::string l;
	while (std::getline(in, l)) {
		if (!l.empty() && l.back() == '\r') l.pop_back();
		lines.push_back(l);
	}
	return lines;
}

} // namespace

HLE_API("kernel32", GetPrivateProfileStringA, 6) {
	const uint32_t sec_p = A(0), key_p = A(1), def_p = A(2), buf = A(3), size = A(4);
	std::lock_guard lk(g_ini_lock);
	const auto lines = read_lines(ini_path(A(5)));
	const std::string sec = sec_p ? cstr(sec_p) : "", key = key_p ? cstr(key_p) : "";
	// Display settings belong to the remaster: the game always runs at the
	// "desktop" resolution our display layer reports.
	if (config().force_keep_res && sec_p && key_p && ieq(sec, "Conquests")) {
		if (ieq(key, "KeepRes")) return copy_out(buf, size, "1");
		if (ieq(key, "Video Mode") || ieq(key, "Refresh")) return copy_out(buf, size, "0");
	}
	std::string def = def_p ? cstr(def_p) : "";
	while (!def.empty() && def.back() == ' ') def.pop_back();
	std::vector<std::string> list; // for NULL section/key enumeration
	bool in_sec = false;
	for (const auto& raw : lines) {
		const std::string l = trim(raw);
		if (l.empty() || l[0] == ';') continue;
		if (l[0] == '[') {
			const std::string name = l.substr(1, l.find(']') - 1);
			in_sec = sec_p && ieq(name, sec);
			if (!sec_p) list.push_back(name);
			continue;
		}
		if (!in_sec) continue;
		const size_t eq = l.find('=');
		const std::string k = trim(l.substr(0, eq));
		if (!key_p) {
			list.push_back(k);
			continue;
		}
		if (eq != std::string::npos && ieq(k, key)) {
			std::string v = trim(l.substr(eq + 1));
			if (v.size() >= 2 && ((v.front() == '"' && v.back() == '"') || (v.front() == '\'' && v.back() == '\'')))
				v = v.substr(1, v.size() - 2);
			return copy_out(buf, size, v);
		}
	}
	if (!sec_p || !key_p) {
		// Double-NUL-terminated list.
		uint32_t n = 0;
		for (auto& s : list) {
			if (n + s.size() + 2 > size) break;
			std::memcpy(gw(buf + n, s.size()), s.data(), s.size());
			n += static_cast<uint32_t>(s.size());
			wr8(buf + n++, 0);
		}
		if (size) wr8(buf + n, 0);
		return n;
	}
	return copy_out(buf, size, def);
}

HLE_API("kernel32", WritePrivateProfileStringA, 4) {
	const uint32_t sec_p = A(0), key_p = A(1), val_p = A(2);
	if (!sec_p) return 1;
	std::lock_guard lk(g_ini_lock);
	auto lines = read_lines(ini_path(A(3)));
	const std::string ini_name = ini_guest_name(A(3));
	const auto path = platform::vfs::to_host_write(ini_name, true);
	if (!path) {
		set_last_error(ERROR_PATH_NOT_FOUND);
		return 0;
	}
	const std::string sec = cstr(sec_p);
	const std::string key = key_p ? cstr(key_p) : "";
	const std::string val = val_p ? cstr(val_p) : "";
	int sec_start = -1, sec_end = static_cast<int>(lines.size());
	for (int i = 0; i < static_cast<int>(lines.size()); ++i) {
		const std::string l = trim(lines[i]);
		if (!l.empty() && l[0] == '[') {
			if (sec_start >= 0) {
				sec_end = i;
				break;
			}
			if (ieq(l.substr(1, l.find(']') - 1), sec)) sec_start = i;
		}
	}
	if (sec_start < 0) {
		if (!key_p) return 1;
		lines.push_back("[" + sec + "]");
		sec_start = static_cast<int>(lines.size()) - 1;
		sec_end = static_cast<int>(lines.size());
	}
	if (!key_p) {
		lines.erase(lines.begin() + sec_start, lines.begin() + sec_end);
	} else {
		bool done = false;
		for (int i = sec_start + 1; i < sec_end; ++i) {
			const size_t eq = lines[i].find('=');
			if (eq != std::string::npos && ieq(trim(lines[i].substr(0, eq)), key)) {
				if (val_p) lines[i] = key + "=" + val;
				else lines.erase(lines.begin() + i);
				done = true;
				break;
			}
		}
		if (!done && val_p) {
			int at = sec_end;
			while (at > sec_start + 1 && trim(lines[at - 1]).empty()) --at;
			lines.insert(lines.begin() + at, key + "=" + val);
		}
	}
	std::ofstream out(*path, std::ios::binary | std::ios::trunc);
	for (auto& l : lines) out << l << "\r\n";
	out.close();
	if (!out) {
		RC_WARN("WritePrivateProfileStringA: cannot write %s", path->string().c_str());
		set_last_error(ERROR_ACCESS_DENIED);
		return 0;
	}
	platform::vfs::written(ini_name);
	return 1;
}

} // namespace hle
