// The tester's definitions of the platform's file API (platform/file.h),
// which hand-written code calls in its tests: the file system of the state's
// guest memory that the stubs of the Win32 file functions work on
// (tools/tester/crates/gen-stubs/src/files_stubs.rs), its file and handle records and its failure countdown, as
// those stubs leave them. A platform handle or search is a handle record.
//
// The two sides of a test leave the same records behind where the platform
// does what Windows' functions do, and the stubs keep the platform's rules
// rather than Windows' where the two differ (tools/tester/crates/gen-stubs/src/files_stubs.rs). Each failure is a
// Win32 error that the stubs' last error gets, as a stub's would, and that
// error_of() turns into the platform's.

#include "platform/file.h"
#include "platform/vfs.h"
#include "tester_files.h"

#include <algorithm>
#include <cstring>

namespace platform::file {

namespace {

namespace tf = tester_files;

using tf::error_file_not_found, tf::error_path_not_found, tf::error_too_many_open_files, tf::error_access_denied,
	tf::error_invalid_handle, tf::error_no_more_files, tf::error_file_exists, tf::error_invalid_parameter,
	tf::error_disk_full, tf::error_invalid_name, tf::error_negative_seek, tf::error_already_exists,
	tf::error_not_enough_memory, tf::error_file_invalid;
constexpr uint32_t kind_free = 0, kind_file = 1, kind_search = 2;

uint32_t rd(const rc::Cpu& c, uint32_t a) { return rc::rd32(c.mem, a); }
uint8_t rd8(const rc::Cpu& c, uint32_t a) { return rc::rd8(c.mem, a); }
void wr(rc::Cpu& c, uint32_t a, uint32_t v) { rc::wr32(c.mem, a, v); }
uint32_t fs(const rc::Cpu& c) { return rd(c, tf::FS_PTR); }

Error error_of(uint32_t code) {
	switch (code) {
	case error_file_not_found: return Error::not_found;
	case error_path_not_found: return Error::path_not_found;
	case error_file_exists:
	case error_already_exists: return Error::exists;
	case error_access_denied: return Error::access_denied;
	case error_invalid_name: return Error::invalid_name;
	case error_disk_full: return Error::disk_full;
	case error_negative_seek: return Error::negative_seek;
	case error_too_many_open_files: return Error::too_many_open;
	case error_invalid_handle: return Error::invalid_handle;
	case error_invalid_parameter: return Error::invalid_parameter;
	case error_no_more_files: return Error::no_more_files;
	default: return Error::other;
	}
}

// A failure with the Win32 error `code`, which the stubs' last error keeps.
Error fail(rc::Cpu& c, uint32_t code) {
	wr(c, tf::LAST_ERROR, code);
	return error_of(code);
}

// A path in the current directory where the stubs keep one (the file
// browser's tests, files.CWD_PTR): its name in it, which is what the
// original, whose path is relative to it, gives the stubs. Other paths as
// they are.
uint32_t in_cwd(const rc::Cpu& c, uint32_t path) {
	if (rd(c, tf::CWD_MARK) != tf::CWD_MAGIC) return path;
	const uint32_t cwd = rd(c, tf::CWD_PTR);
	uint32_t n = 0;
	for (; rd8(c, cwd + n); ++n)
		if (rd8(c, path + n) != rd8(c, cwd + n)) return path;
	if (n && rd8(c, cwd + n - 1) == '\\') return path + n;
	return rd8(c, path + n) == '\\' ? path + n + 1 : path;
}

// The current directory where the stubs keep one, else the game's folder, as
// GetCurrentDirectoryA's stub gives it.
std::string cwd(const rc::Cpu& c) {
	if (rd(c, tf::CWD_MARK) != tf::CWD_MAGIC) return std::string(platform::vfs::kGameFolder);
	return reinterpret_cast<const char*>(c.mem + rd(c, tf::CWD_PTR));
}

// The record of the file whose name is at `name`, compared exactly, or 0.
uint32_t find_file(const rc::Cpu& c, uint32_t name) {
	for (uint32_t i = 0; i < tf::NFILES; ++i) {
		const uint32_t rec = fs(c) + i * tf::FILE_SIZE;
		if (!rd(c, rec + tf::F_ATTR)) continue;
		for (uint32_t k = 0; k < tf::NAME_CAPACITY; ++k) {
			const uint8_t ch = rd8(c, name + k);
			if (ch != rd8(c, rec + tf::F_NAME + k)) break;
			if (!ch) return rec;
		}
	}
	return 0;
}

uint32_t free_file(const rc::Cpu& c) {
	for (uint32_t i = 0; i < tf::NFILES; ++i)
		if (!rd(c, fs(c) + i * tf::FILE_SIZE + tf::F_ATTR)) return fs(c) + i * tf::FILE_SIZE;
	return 0;
}

// The handle record of `h` if it is of `kind`, or 0.
uint32_t handle_record(const rc::Cpu& c, uint32_t h, uint32_t kind) {
	const uint32_t i = h - tf::HANDLE_BASE;
	if (!fs(c) || i >= tf::NHANDLES) return 0;
	const uint32_t rec = fs(c) + tf::FS_HANDLES + i * tf::HANDLE_SIZE;
	return rd(c, rec + tf::H_KIND) == kind ? rec : 0;
}

// A free handle record and its index, or 0.
uint32_t free_handle(const rc::Cpu& c, uint32_t& index) {
	for (index = 0; index < tf::NHANDLES; ++index) {
		const uint32_t rec = fs(c) + tf::FS_HANDLES + index * tf::HANDLE_SIZE;
		if (rd(c, rec + tf::H_KIND) == kind_free) return rec;
	}
	return 0;
}

// The error of a name that no record can take (1 to 15 bytes), or 0.
uint32_t bad_name(const rc::Cpu& c, uint32_t name) {
	uint32_t n = 0;
	while (n < tf::NAME_CAPACITY && rd8(c, name + n)) ++n;
	if (n == tf::NAME_CAPACITY) return error_invalid_name;
	return n ? 0 : error_path_not_found;
}

// A record's name: its bytes and NULs to the record's end, as the stubs
// keep it (files.copy_name).
void copy_name(rc::Cpu& c, uint32_t to, uint32_t from) {
	bool end = false;
	for (uint32_t k = 0; k < tf::NAME_CAPACITY; ++k) {
		const uint8_t ch = end ? 0 : rd8(c, from + k);
		end = end || !ch;
		rc::wr8(c.mem, to + k, ch);
	}
}

// The countdown of reads and writes: whether this one fails, and with what
// error (files.FAIL_ERRORS, the platform's).
bool counted_out(rc::Cpu& c, uint32_t& error) {
	const uint32_t at = fs(c) + tf::FS_FAIL;
	if (!rd(c, at)) return false;
	wr(c, at, rd(c, at) - 1);
	if (rd(c, at)) return false;
	error = rd(c, fs(c) + tf::FS_FAIL_ERROR);
	return true;
}

// The stubs' match of a name against a pattern: '*' any bytes, '?' any one.
bool matches(const rc::Cpu& c, uint32_t pattern, uint32_t name) {
	uint32_t p = pattern, n = name, star = 0, mark = 0;
	for (;;) {
		const uint8_t ch = rd8(c, n), pc = rd8(c, p);
		if (pc == '*') {
			star = ++p;
			mark = n;
		} else if (ch && (pc == '?' || pc == ch)) {
			++p;
			++n;
		} else if (!ch) {
			return !pc;
		} else if (star) {
			n = ++mark;
			p = star;
		} else {
			return false;
		}
	}
}

// The next file of a search's record that its pattern matches, from its next
// index, which goes past it.
bool next_match(rc::Cpu& c, uint32_t search, Entry& entry) {
	for (;;) {
		const uint32_t i = rd(c, search + tf::H_NEXT);
		if (i >= tf::NFILES) return false;
		wr(c, search + tf::H_NEXT, i + 1);
		const uint32_t rec = fs(c) + i * tf::FILE_SIZE;
		const uint32_t attr = rd(c, rec + tf::F_ATTR);
		if (!attr || !matches(c, search + tf::H_PATTERN, rec + tf::F_NAME)) continue;
		const auto time = [&](uint32_t at) { return rd(c, rec + at) | uint64_t{rd(c, rec + at + 4)} << 32; };
		entry.name.clear();
		for (uint32_t k = 0; k < tf::NAME_CAPACITY && rd8(c, rec + tf::F_NAME + k); ++k)
			entry.name += static_cast<char>(rd8(c, rec + tf::F_NAME + k));
		entry.directory = attr & tf::ATTR_DIRECTORY;
		entry.read_only = attr & tf::ATTR_READONLY;
		entry.size = rd(c, rec + tf::F_SIZE) | uint64_t{rd(c, rec + tf::F_SIZE_HIGH)} << 32;
		entry.created = time(tf::F_CTIME);
		entry.accessed = time(tf::F_ATIME);
		entry.written = time(tf::F_MTIME);
		return true;
	}
}

// A read that gives each byte to `copy(k, from)`, the k-th of the buffer.
template <class Copy> Transfer read_with(rc::Cpu& c, Handle h, uint32_t count, Copy copy) {
	const uint32_t r = handle_record(c, h, kind_file);
	if (!r) return {0, fail(c, error_invalid_handle)};
	if (uint32_t e; counted_out(c, e)) return {0, fail(c, e)};
	if (!(rd(c, r + tf::H_ACCESS) & tf::GENERIC_READ)) return {0, fail(c, error_access_denied)};
	const uint32_t file = rd(c, r + tf::H_FILE), pos = rd(c, r + tf::H_POS);
	const int32_t left = static_cast<int32_t>(rd(c, file + tf::F_SIZE) - pos);
	const uint32_t n = std::min(left > 0 ? static_cast<uint32_t>(left) : 0, count);
	const uint32_t data = rd(c, file + tf::F_DATA) + pos;
	wr(c, r + tf::H_POS, pos + n);
	for (uint32_t k = 0; k < n; ++k) copy(k, data + k);
	return {n, Error::none};
}

// A write of the bytes `byte(k)`. One past the end fills the gap with zeros;
// one past the capacity writes what fits and fails as a full disk.
template <class Byte> Transfer write_with(rc::Cpu& c, Handle h, uint32_t count, Byte byte) {
	const uint32_t r = handle_record(c, h, kind_file);
	if (!r) return {0, fail(c, error_invalid_handle)};
	if (uint32_t e; counted_out(c, e)) return {0, fail(c, e)};
	if (!(rd(c, r + tf::H_ACCESS) & tf::GENERIC_WRITE)) return {0, fail(c, error_access_denied)};
	const uint32_t file = rd(c, r + tf::H_FILE), pos = rd(c, r + tf::H_POS), cap = rd(c, file + tf::F_CAP);
	const uint32_t data = rd(c, file + tf::F_DATA), gap = std::min(pos, cap);
	for (uint32_t k = rd(c, file + tf::F_SIZE); k < gap; ++k) rc::wr8(c.mem, data + k, 0);
	if (gap > rd(c, file + tf::F_SIZE)) wr(c, file + tf::F_SIZE, gap);
	const uint32_t n = std::min(cap > pos ? cap - pos : 0, count);
	for (uint32_t k = 0; k < n; ++k) rc::wr8(c.mem, data + pos + k, byte(k));
	wr(c, r + tf::H_POS, pos + n);
	// The size grows to the end of what was written, never past the
	// capacity (a write from past it writes nothing).
	if (pos + n <= cap && pos + n > rd(c, file + tf::F_SIZE)) wr(c, file + tf::F_SIZE, pos + n);
	return {n, n == count ? Error::none : fail(c, error_disk_full)};
}

} // namespace

Opened open(rc::Cpu& c, uint32_t path, uint8_t access, Disposition disposition) {
	path = in_cwd(c, path);
	const uint32_t rights = (access & reading ? tf::GENERIC_READ : 0) | (access & writing ? tf::GENERIC_WRITE : 0);
	uint32_t file = find_file(c, path);
	const bool existed = file;
	if (file) {
		const uint32_t attr = rd(c, file + tf::F_ATTR);
		if (disposition == Disposition::create_new) return {0, fail(c, error_file_exists), true};
		if (attr & tf::ATTR_DIRECTORY || (rights & tf::GENERIC_WRITE && attr & tf::ATTR_READONLY))
			return {0, fail(c, error_access_denied), true};
		if (disposition == Disposition::create_always || disposition == Disposition::truncate_existing)
			wr(c, file + tf::F_SIZE, 0);
	} else {
		if (disposition == Disposition::open_existing || disposition == Disposition::truncate_existing)
			return {0, fail(c, error_file_not_found), false};
		if (const uint32_t e = bad_name(c, path)) return {0, fail(c, e), false};
		file = free_file(c);
		if (!file) return {0, fail(c, error_disk_full), false};
		copy_name(c, file + tf::F_NAME, path);
		wr(c, file + tf::F_ATTR, tf::ATTR_NORMAL);
		wr(c, file + tf::F_SIZE, 0);
		wr(c, file + tf::F_TYPE, tf::TYPE_DISK);
	}
	uint32_t index;
	const uint32_t r = free_handle(c, index);
	if (!r) return {0, fail(c, error_too_many_open_files), existed};
	wr(c, r + tf::H_FILE, file);
	wr(c, r + tf::H_POS, 0);
	wr(c, r + tf::H_ACCESS, rights);
	wr(c, r + tf::H_KIND, kind_file);
	wr(c, tf::LAST_ERROR, 0);
	return {tf::HANDLE_BASE + index, Error::none, existed};
}

Error close(rc::Cpu& c, Handle file) {
	const uint32_t r = handle_record(c, file, kind_file);
	if (!r) return fail(c, error_invalid_handle);
	wr(c, r + tf::H_KIND, kind_free);
	return Error::none;
}

Transfer read(rc::Cpu& c, Handle file, uint32_t buffer, uint32_t count) {
	return read_with(c, file, count, [&](uint32_t k, uint32_t from) { rc::wr8(c.mem, buffer + k, rd8(c, from)); });
}

Transfer read(rc::Cpu& c, Handle file, void* buffer, uint32_t count) {
	return read_with(c, file, count, [&](uint32_t k, uint32_t from) { static_cast<uint8_t*>(buffer)[k] = rd8(c, from); });
}

Transfer write(rc::Cpu& c, Handle file, uint32_t buffer, uint32_t count) {
	return write_with(c, file, count, [&](uint32_t k) { return rd8(c, buffer + k); });
}

Transfer write(rc::Cpu& c, Handle file, const void* buffer, uint32_t count) {
	return write_with(c, file, count, [&](uint32_t k) { return static_cast<const uint8_t*>(buffer)[k]; });
}

// Positions of 31 bits, as the stubs' SetFilePointer takes no high dword.
Position seek(rc::Cpu& c, Handle file, int64_t offset, Origin origin) {
	const uint32_t r = handle_record(c, file, kind_file);
	if (!r) return {0, fail(c, error_invalid_handle)};
	uint32_t base;
	switch (origin) {
	case Origin::begin: base = 0; break;
	case Origin::current: base = rd(c, r + tf::H_POS); break;
	case Origin::end: base = rd(c, rd(c, r + tf::H_FILE) + tf::F_SIZE); break;
	default: return {0, fail(c, error_invalid_parameter)};
	}
	const uint32_t pos = base + static_cast<uint32_t>(offset);
	if (static_cast<int32_t>(pos) < 0) return {0, fail(c, error_negative_seek)};
	wr(c, r + tf::H_POS, pos);
	wr(c, tf::LAST_ERROR, 0);
	return {pos, Error::none};
}

Position size(rc::Cpu& c, Handle file) {
	const uint32_t r = handle_record(c, file, kind_file);
	if (!r) return {0, fail(c, error_invalid_handle)};
	// The size's high dword is the find data's only, as the stubs' seeks.
	return {rd(c, rd(c, r + tf::H_FILE) + tf::F_SIZE), Error::none};
}

Error truncate(rc::Cpu& c, Handle file) {
	const uint32_t r = handle_record(c, file, kind_file);
	if (!r) return fail(c, error_invalid_handle);
	if (!(rd(c, r + tf::H_ACCESS) & tf::GENERIC_WRITE)) return fail(c, error_access_denied);
	const uint32_t f = rd(c, r + tf::H_FILE), pos = rd(c, r + tf::H_POS);
	if (pos > rd(c, f + tf::F_CAP)) return fail(c, error_disk_full);
	for (uint32_t k = rd(c, f + tf::F_SIZE); k < pos; ++k) rc::wr8(c.mem, rd(c, f + tf::F_DATA) + k, 0);
	wr(c, f + tf::F_SIZE, pos);
	return Error::none;
}

Error commit(rc::Cpu& c, Handle file) {
	return handle_record(c, file, kind_file) ? Error::none : fail(c, error_invalid_handle);
}

std::string current_directory(rc::Cpu& c) { return cwd(c); }

// As SetCurrentDirectoryA's stub: the path from the current directory, its
// drive or as it is, then its components, "." dropped and ".." taking the one
// before it away; set where it is at most FOLDER_MAX bytes (every folder is
// there), and nothing done where the stubs keep no current directory.
bool set_current_directory(rc::Cpu& c, uint32_t path) {
	if (rd(c, tf::CWD_MARK) != tf::CWD_MAGIC) return true;
	const std::string here = cwd(c), to = reinterpret_cast<const char*>(c.mem + path);
	std::string full;
	if (to.size() >= 2 && to[1] == ':') full = to;
	else if (!to.empty() && to[0] == '\\') full = here.substr(0, 2) + to;
	else full = here + "\\" + to;
	std::string out = full.substr(0, 2);
	for (size_t at = 2; at < full.size();) {
		if (full[at] == '\\') {
			++at;
			continue;
		}
		const size_t end = std::min(full.find('\\', at), full.size());
		const std::string part = full.substr(at, end - at);
		if (part == "..") {
			const size_t cut = out.rfind('\\');
			if (cut != std::string::npos && cut >= 2) out.resize(cut);
		} else if (part != ".") {
			out += "\\" + part;
		}
		at = end;
	}
	if (out.size() == 2) out += '\\';
	if (out.size() > tf::FOLDER_MAX) return false;
	std::memcpy(c.mem + rd(c, tf::CWD_PTR), out.c_str(), out.size() + 1);
	return true;
}

Attributes attributes(rc::Cpu& c, uint32_t path) {
	path = in_cwd(c, path);
	const uint32_t file = find_file(c, path);
	if (!file) return {fail(c, error_file_not_found), false, false};
	const uint32_t attr = rd(c, file + tf::F_ATTR);
	return {Error::none, (attr & tf::ATTR_DIRECTORY) != 0, (attr & tf::ATTR_READONLY) != 0};
}

Error remove(rc::Cpu& c, uint32_t path) {
	path = in_cwd(c, path);
	const uint32_t file = find_file(c, path);
	if (!file) return fail(c, error_file_not_found);
	if (rd(c, file + tf::F_ATTR) & tf::ATTR_DIRECTORY) return fail(c, error_access_denied);
	wr(c, file + tf::F_ATTR, 0);
	return Error::none;
}

Error rename(rc::Cpu& c, uint32_t from, uint32_t to) {
	from = in_cwd(c, from);
	to = in_cwd(c, to);
	const uint32_t file = find_file(c, from);
	if (!file) return fail(c, error_file_not_found);
	if (find_file(c, to)) return fail(c, error_already_exists);
	if (const uint32_t e = bad_name(c, to)) return fail(c, e);
	copy_name(c, file + tf::F_NAME, to);
	return Error::none;
}

Error make_directory(rc::Cpu& c, uint32_t path) {
	path = in_cwd(c, path);
	if (find_file(c, path)) return fail(c, error_already_exists);
	if (const uint32_t e = bad_name(c, path)) return fail(c, e);
	const uint32_t file = free_file(c);
	if (!file) return fail(c, error_disk_full);
	copy_name(c, file + tf::F_NAME, path);
	wr(c, file + tf::F_ATTR, tf::ATTR_DIRECTORY);
	wr(c, file + tf::F_SIZE, 0);
	return Error::none;
}

// CreateFileMappingA's and MapViewOfFile's: the file's bytes where the file
// system keeps them, unless the file is empty or the file system says the
// mapping or the view fails.
View map(rc::Cpu& c, Handle file, bool) {
	const uint32_t r = handle_record(c, file, kind_file);
	if (!r) return {0, fail(c, error_invalid_handle)};
	if (rd(c, fs(c) + tf::FS_MAP_FAIL)) return {0, fail(c, error_not_enough_memory)};
	const uint32_t f = rd(c, r + tf::H_FILE);
	if (!rd(c, f + tf::F_SIZE)) return {0, fail(c, error_file_invalid)};
	// A file without bytes is a mapping of 0, a failure without an error.
	if (!rd(c, f + tf::F_DATA)) return {0, Error::other};
	if (rd(c, fs(c) + tf::FS_VIEW_FAIL)) return {0, fail(c, error_not_enough_memory)};
	return {rd(c, f + tf::F_DATA), Error::none};
}

// The view is the file's own bytes, which the stubs' UnmapViewOfFile leaves.
Error unmap(rc::Cpu&, uint32_t) { return Error::none; }

// A search's handle record freed: its kind, its next match and its pattern
// cleared, as the stubs' FindClose leaves it (files_stubs.rs, free_search).
static void free_search(rc::Cpu& c, uint32_t r) {
	wr(c, r + tf::H_KIND, kind_free);
	wr(c, r + tf::H_NEXT, 0);
	for (uint32_t k = tf::H_PATTERN; k < tf::HANDLE_SIZE; k += 4) wr(c, r + k, 0);
}

// The pattern's last component, against the names: the file system has no
// directories of its own.
Found find_first(rc::Cpu& c, uint32_t pattern) {
	uint32_t last = pattern;
	for (uint32_t p = pattern; rd8(c, p); ++p)
		if (rd8(c, p) == '\\') last = p + 1;
	if (const uint32_t e = bad_name(c, last)) return {0, fail(c, e), {}};
	uint32_t index;
	const uint32_t r = free_handle(c, index);
	if (!r) return {0, fail(c, error_too_many_open_files), {}};
	copy_name(c, r + tf::H_PATTERN, last);
	wr(c, r + tf::H_KIND, kind_search);
	wr(c, r + tf::H_NEXT, 0);
	Found f{tf::HANDLE_BASE + index, Error::none, {}};
	if (!next_match(c, r, f.entry)) {
		free_search(c, r);
		return {0, fail(c, error_file_not_found), {}};
	}
	wr(c, tf::LAST_ERROR, 0);
	return f;
}

Error find_next(rc::Cpu& c, Search search, Entry& entry) {
	const uint32_t r = handle_record(c, search, kind_search);
	if (!r) return fail(c, error_invalid_handle);
	return next_match(c, r, entry) ? Error::none : fail(c, error_no_more_files);
}

Error find_close(rc::Cpu& c, Search search) {
	const uint32_t r = handle_record(c, search, kind_search);
	if (!r) return fail(c, error_invalid_handle);
	free_search(c, r);
	return Error::none;
}

} // namespace platform::file
