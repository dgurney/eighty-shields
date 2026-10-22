// KERNEL32: files, directories, file mappings and INI files.

#include "hle/config.h"
#include "hle/cp1252.h"
#include "hle/hle.h"
#include "hle/objects.h"
#include "hle/vfs.h"

#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <fstream>
#include <map>
#include <mutex>
#include <optional>
#include <sstream>

namespace hle {

namespace fs = std::filesystem;

namespace {

// The host's file calls: POSIX's, or the UCRT's equivalents, which take the
// wide paths fs::path holds on Windows and must not translate line ends.
#ifdef _WIN32
using sys_stat_t = struct _stat64;
int sys_stat(const fs::path& p, sys_stat_t* st) { return _wstat64(p.c_str(), st); }
int sys_fstat(int fd, sys_stat_t* st) { return _fstat64(fd, st); }
int sys_open(const fs::path& p, int flags) {
	return _wopen(p.c_str(), flags | _O_BINARY | _O_NOINHERIT, _S_IREAD | _S_IWRITE);
}
int sys_close(int fd) { return _close(fd); }
int64_t sys_read(int fd, void* buf, uint32_t n) { return _read(fd, buf, n); }
int64_t sys_write(int fd, const void* buf, uint32_t n) { return _write(fd, buf, n); }
int64_t sys_lseek(int fd, int64_t off, int whence) { return _lseeki64(fd, off, whence); }
bool sys_truncate(int fd, int64_t size) { return _chsize_s(fd, size) == 0; }
// No positional I/O in the UCRT: the file's position is put back afterwards,
// as the guest's own reads and writes go on from it.
template <class Io> int64_t at_offset(int fd, int64_t off, Io io) {
	const int64_t pos = _lseeki64(fd, 0, SEEK_CUR);
	if (pos < 0 || _lseeki64(fd, off, SEEK_SET) < 0) return -1;
	const int64_t r = io();
	_lseeki64(fd, pos, SEEK_SET);
	return r;
}
int64_t sys_pread(int fd, void* buf, uint32_t n, int64_t off) {
	return at_offset(fd, off, [&] { return int64_t{_read(fd, buf, n)}; });
}
int64_t sys_pwrite(int fd, const void* buf, uint32_t n, int64_t off) {
	return at_offset(fd, off, [&] { return int64_t{_write(fd, buf, n)}; });
}
bool sys_writable(const fs::path& p) { return _waccess(p.c_str(), 2) == 0; }
int sys_rename(const fs::path& from, const fs::path& to) { return _wrename(from.c_str(), to.c_str()); }
int sys_mkdir(const fs::path& p) { return _wmkdir(p.c_str()); }
bool is_dir(const sys_stat_t& st) { return (st.st_mode & _S_IFMT) == _S_IFDIR; }
// The UCRT has whole seconds only; st_ctime is the creation time, as
// Windows reports it.
struct timespec mtime(const sys_stat_t& st) { return {st.st_mtime, 0}; }
struct timespec ctime_(const sys_stat_t& st) { return {st.st_ctime, 0}; }
struct timespec atime(const sys_stat_t& st) { return {st.st_atime, 0}; }
#else
using sys_stat_t = struct stat;
int sys_stat(const fs::path& p, sys_stat_t* st) { return ::stat(p.c_str(), st); }
int sys_fstat(int fd, sys_stat_t* st) { return ::fstat(fd, st); }
int sys_open(const fs::path& p, int flags) { return ::open(p.c_str(), flags | O_CLOEXEC, 0644); }
int sys_close(int fd) { return ::close(fd); }
int64_t sys_read(int fd, void* buf, uint32_t n) { return ::read(fd, buf, n); }
int64_t sys_write(int fd, const void* buf, uint32_t n) { return ::write(fd, buf, n); }
int64_t sys_lseek(int fd, int64_t off, int whence) { return ::lseek(fd, off, whence); }
bool sys_truncate(int fd, int64_t size) { return ftruncate(fd, size) == 0; }
int64_t sys_pread(int fd, void* buf, uint32_t n, int64_t off) { return ::pread(fd, buf, n, off); }
int64_t sys_pwrite(int fd, const void* buf, uint32_t n, int64_t off) { return ::pwrite(fd, buf, n, off); }
bool sys_writable(const fs::path& p) { return access(p.c_str(), W_OK) == 0; }
int sys_rename(const fs::path& from, const fs::path& to) { return ::rename(from.c_str(), to.c_str()); }
int sys_mkdir(const fs::path& p) { return ::mkdir(p.c_str(), 0755); }
bool is_dir(const sys_stat_t& st) { return S_ISDIR(st.st_mode); }
#ifdef __APPLE__
const struct timespec& mtime(const sys_stat_t& st) { return st.st_mtimespec; }
const struct timespec& ctime_(const sys_stat_t& st) { return st.st_birthtimespec; }
const struct timespec& atime(const sys_stat_t& st) { return st.st_atimespec; }
#else
const struct timespec& mtime(const sys_stat_t& st) { return st.st_mtim; }
const struct timespec& ctime_(const sys_stat_t& st) { return st.st_ctim; }
const struct timespec& atime(const sys_stat_t& st) { return st.st_atim; }
#endif
#endif

struct File : KObject {
	int fd = -1;
	fs::path path;
	bool console = false;
	const char* kind() const override { return "file"; }
	~File() override {
		if (fd >= 0 && !console) sys_close(fd);
	}
};

uint32_t g_std[3] = {0, 0, 0};

uint32_t std_handle(int which) {
	if (!g_std[which]) {
		auto f = std::make_shared<File>();
		f->fd = which;
		f->console = true;
		g_std[which] = handle_new(f);
	}
	return g_std[which];
}

uint32_t errno_to_win(int e) {
	switch (e) {
	case ENOENT: return ERROR_FILE_NOT_FOUND;
	case ENOTDIR: return ERROR_PATH_NOT_FOUND;
	case EACCES:
	case EPERM:
	case EISDIR: return ERROR_ACCESS_DENIED;
	case EEXIST: return ERROR_FILE_EXISTS;
	case ENOSPC: return 112; // ERROR_DISK_FULL
	default: return ERROR_INVALID_FUNCTION;
	}
}

// FILETIME: 100 ns intervals since 1601-01-01.
uint64_t to_filetime(const struct timespec& ts) {
	return (static_cast<uint64_t>(ts.tv_sec) + 11644473600ull) * 10000000ull + static_cast<uint64_t>(ts.tv_nsec) / 100;
}

uint32_t attributes(const fs::path& p, const sys_stat_t& st) {
	uint32_t a = 0;
	if (is_dir(st)) a |= 0x10;
	if (!sys_writable(p)) a |= 0x1; // FILE_ATTRIBUTE_READONLY
	if (!a) a = 0x80;                            // FILE_ATTRIBUTE_NORMAL
	else if (!(a & 0x10)) a |= 0x20;             // + ARCHIVE, as Windows reports
	return a;
}

std::optional<fs::path> host_path(uint32_t guest_ptr) {
	const std::string g = cstr(guest_ptr);
	auto h = vfs::to_host(g);
	if (!h) RC_DEBUG("path outside the virtual filesystem: %s", g.c_str());
	return h;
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
	auto f = handle_as<File>(A(0));
	if (!f) return 0; // FILE_TYPE_UNKNOWN
	return f->console ? 2 : 1;
}

HLE_API("kernel32", SetHandleCount, 1) { return A(0); }

// ----------------------------------------------------------------- files

HLE_API("kernel32", CreateFileA, 7) {
	const uint32_t access_mask = A(1), disposition = A(4);
	const std::string name = cstr(A(0));
	auto host = host_path(A(0));
	if (!host) {
		set_last_error(ERROR_PATH_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	const bool rd = access_mask & 0x80000000 || access_mask & 0x1; // GENERIC_READ / FILE_READ_DATA
	const bool wr = access_mask & 0x40000000 || access_mask & 0x2 || access_mask & 0x10000000;
	int flags = (rd && wr) ? O_RDWR : (wr ? O_WRONLY : O_RDONLY);
	sys_stat_t st;
	const bool exists = sys_stat(*host, &st) == 0;
	const bool writes = wr || disposition == 1 || disposition == 2 || disposition == 4 || disposition == 5;
	if (writes) {
		// Opening for update keeps the contents; creating/truncating doesn't.
		host = vfs::to_host_write(name, exists && (disposition == 3 || disposition == 4));
		if (!host) {
			set_last_error(ERROR_PATH_NOT_FOUND);
			return INVALID_HANDLE_VALUE;
		}
	}
	switch (disposition) {
	case 1: // CREATE_NEW
		if (exists) {
			set_last_error(ERROR_FILE_EXISTS);
			return INVALID_HANDLE_VALUE;
		}
		flags |= O_CREAT | O_EXCL;
		break;
	case 2: flags |= O_CREAT | O_TRUNC; break; // CREATE_ALWAYS
	case 3: break;                             // OPEN_EXISTING
	case 4: flags |= O_CREAT; break;           // OPEN_ALWAYS
	case 5:                                    // TRUNCATE_EXISTING
		// With an overlay the file may so far exist only in the install.
		flags |= O_TRUNC | (exists ? O_CREAT : 0);
		break;
	default: set_last_error(ERROR_INVALID_PARAMETER); return INVALID_HANDLE_VALUE;
	}
	if (exists && is_dir(st)) {
		set_last_error(ERROR_ACCESS_DENIED);
		return INVALID_HANDLE_VALUE;
	}
	if (!exists && !(flags & O_CREAT)) {
		std::error_code ec;
		set_last_error(fs::is_directory(host->parent_path(), ec) ? ERROR_FILE_NOT_FOUND : ERROR_PATH_NOT_FOUND);
		RC_DEBUG("CreateFileA(%s): not found", cstr(A(0)).c_str());
		return INVALID_HANDLE_VALUE;
	}
	const int fd = sys_open(*host, flags);
	if (fd < 0) {
		set_last_error(errno_to_win(errno));
		RC_DEBUG("CreateFileA(%s): %s", cstr(A(0)).c_str(), strerror(errno));
		return INVALID_HANDLE_VALUE;
	}
	if (writes) vfs::written(name);
	auto f = std::make_shared<File>();
	f->fd = fd;
	f->path = *host;
	RC_TRACE("CreateFileA(%s) -> fd %d", cstr(A(0)).c_str(), fd);
	set_last_error((exists && (disposition == 2 || disposition == 4)) ? ERROR_ALREADY_EXISTS : ERROR_SUCCESS);
	return handle_new(f);
}

HLE_API("kernel32", ReadFile, 5) {
	auto f = handle_as<File>(A(0));
	const uint32_t buf = A(1), n = A(2), out = A(3);
	if (!f) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	uint32_t done = 0;
	while (done < n) {
		const int64_t r = sys_read(f->fd, gm() + buf + done, n - done);
		if (r < 0) {
			if (errno == EINTR) continue;
			set_last_error(errno_to_win(errno));
			wrnz32(out, done);
			return 0;
		}
		if (r == 0) break;
		written(buf + done, static_cast<size_t>(r));
		done += static_cast<uint32_t>(r);
	}
	wrnz32(out, done);
	return 1;
}

HLE_API("kernel32", WriteFile, 5) {
	auto f = handle_as<File>(A(0));
	const uint32_t buf = A(1), n = A(2), out = A(3);
	if (!f) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	if (f->console) {
		std::string s(reinterpret_cast<const char*>(gm() + buf), n);
		while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
		if (!s.empty()) RC_INFO("guest %s: %s", f->fd == 2 ? "stderr" : "stdout", s.c_str());
		wrnz32(out, n);
		return 1;
	}
	reading(buf, n);
	uint32_t done = 0;
	while (done < n) {
		const int64_t r = sys_write(f->fd, gm() + buf + done, n - done);
		if (r < 0) {
			if (errno == EINTR) continue;
			set_last_error(errno_to_win(errno));
			wrnz32(out, done);
			return 0;
		}
		done += static_cast<uint32_t>(r);
	}
	wrnz32(out, done);
	return 1;
}

HLE_API("kernel32", SetFilePointer, 4) {
	auto f = handle_as<File>(A(0));
	const uint32_t hi_ptr = A(2), method = A(3);
	if (!f) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0xFFFFFFFF;
	}
	int64_t off = static_cast<int32_t>(A(1));
	if (hi_ptr) off = static_cast<int64_t>((static_cast<uint64_t>(rd32(hi_ptr)) << 32) | A(1));
	const int whence = method == 0 ? SEEK_SET : (method == 1 ? SEEK_CUR : SEEK_END);
	const int64_t r = sys_lseek(f->fd, off, whence);
	if (r < 0) {
		set_last_error(ERROR_INVALID_PARAMETER); // ERROR_NEGATIVE_SEEK really
		return 0xFFFFFFFF;
	}
	wrnz32(hi_ptr, static_cast<uint32_t>(static_cast<uint64_t>(r) >> 32));
	set_last_error(ERROR_SUCCESS);
	return static_cast<uint32_t>(r);
}

HLE_API("kernel32", GetFileSize, 2) {
	auto f = handle_as<File>(A(0));
	sys_stat_t st;
	if (!f || sys_fstat(f->fd, &st) != 0) return 0xFFFFFFFF;
	wrnz32(A(1), static_cast<uint32_t>(static_cast<uint64_t>(st.st_size) >> 32));
	return static_cast<uint32_t>(st.st_size);
}

HLE_API("kernel32", SetEndOfFile, 1) {
	auto f = handle_as<File>(A(0));
	if (!f) return 0;
	const int64_t pos = sys_lseek(f->fd, 0, SEEK_CUR);
	return pos >= 0 && sys_truncate(f->fd, pos);
}

HLE_API("kernel32", FlushFileBuffers, 1) { return 1; }

HLE_API("kernel32", DeleteFileA, 1) {
	if (!vfs::remove(cstr(A(0)))) {
		const auto h = host_path(A(0));
		std::error_code ec;
		set_last_error(h && fs::is_directory(*h, ec) ? ERROR_ACCESS_DENIED : ERROR_FILE_NOT_FOUND);
		return 0;
	}
	return 1;
}

HLE_API("kernel32", MoveFileA, 2) {
	auto from = host_path(A(0)), to = host_path(A(1));
	sys_stat_t st;
	if (!from || !to) {
		set_last_error(ERROR_PATH_NOT_FOUND);
		return 0;
	}
	if (sys_stat(*to, &st) == 0) {
		set_last_error(ERROR_ALREADY_EXISTS);
		return 0;
	}
	if (vfs::overlay_active()) {
		// Never move files out of the install: copy into the overlay instead.
		auto target = vfs::to_host_write(cstr(A(1)), false);
		std::error_code ec;
		if (!target || !fs::copy_file(*from, *target, ec)) {
			set_last_error(ERROR_ACCESS_DENIED);
			return 0;
		}
		vfs::written(cstr(A(1)));
		vfs::remove(cstr(A(0)));
		return 1;
	}
	if (sys_rename(*from, *to) != 0) {
		set_last_error(errno_to_win(errno));
		return 0;
	}
	vfs::invalidate(from->parent_path());
	vfs::written(cstr(A(1)));
	return 1;
}

HLE_API("kernel32", CreateDirectoryA, 2) {
	auto existing = host_path(A(0));
	std::error_code dir_ec;
	if (existing && fs::is_directory(*existing, dir_ec)) {
		set_last_error(ERROR_ALREADY_EXISTS);
		return 0;
	}
	auto h = vfs::to_host_write(cstr(A(0)), false);
	if (!h) {
		set_last_error(ERROR_PATH_NOT_FOUND);
		return 0;
	}
	if (sys_mkdir(*h) != 0) {
		set_last_error(errno == EEXIST ? ERROR_ALREADY_EXISTS : errno_to_win(errno));
		return 0;
	}
	vfs::written(cstr(A(0)));
	return 1;
}

HLE_API("kernel32", GetFileAttributesA, 1) {
	auto h = host_path(A(0));
	sys_stat_t st;
	if (!h || sys_stat(*h, &st) != 0) {
		set_last_error(ERROR_FILE_NOT_FOUND);
		return 0xFFFFFFFF;
	}
	return attributes(*h, st);
}

HLE_API("kernel32", SetFileAttributesA, 2) { return 1; }

HLE_API("kernel32", GetCurrentDirectoryA, 2) {
	const std::string d = vfs::cwd();
	if (A(0) <= d.size()) return static_cast<uint32_t>(d.size() + 1);
	return copy_out(A(1), A(0), d);
}

HLE_API("kernel32", SetCurrentDirectoryA, 1) {
	if (!vfs::set_cwd(cstr(A(0)))) {
		set_last_error(ERROR_PATH_NOT_FOUND);
		return 0;
	}
	return 1;
}

HLE_API("kernel32", GetDriveTypeA, 1) {
	std::string root = A(0) ? cstr(A(0)) : vfs::cwd().substr(0, 3);
	const char d = static_cast<char>(std::toupper(static_cast<unsigned char>(root[0])));
	return d == 'C' ? 3 : 1; // DRIVE_FIXED : DRIVE_NO_ROOT_DIR
}

// ------------------------------------------------------------------ find

namespace {
struct Find : KObject {
	struct Entry {
		std::string name;
		fs::path path;
	};
	std::vector<Entry> entries;
	size_t pos = 0;
	const char* kind() const override { return "find"; }
};

void fill_find_data(uint32_t p, const Find::Entry& e) {
	std::memset(gw(p, 320), 0, 320);
	sys_stat_t st {};
	sys_stat(e.path, &st);
	wr32(p + 0, attributes(e.path, st));
	const uint64_t mt = to_filetime(mtime(st)), ct = to_filetime(ctime_(st)), at = to_filetime(atime(st));
	wr32(p + 4, static_cast<uint32_t>(ct)); wr32(p + 8, static_cast<uint32_t>(ct >> 32));
	wr32(p + 12, static_cast<uint32_t>(at)); wr32(p + 16, static_cast<uint32_t>(at >> 32));
	wr32(p + 20, static_cast<uint32_t>(mt)); wr32(p + 24, static_cast<uint32_t>(mt >> 32));
	if (!is_dir(st)) {
		wr32(p + 28, static_cast<uint32_t>(static_cast<uint64_t>(st.st_size) >> 32));
		wr32(p + 32, static_cast<uint32_t>(st.st_size));
	}
	copy_out(p + 44, 260, e.name);
}
} // namespace

HLE_API("kernel32", FindFirstFileA, 2) {
	const std::string pattern_full = vfs::absolute(cstr(A(0)));
	const size_t slash = pattern_full.find_last_of('\\');
	const std::string dir = pattern_full.substr(0, slash == 2 ? 3 : slash);
	const std::string pat = pattern_full.substr(slash + 1);
	auto hdir = vfs::to_host(dir);
	std::error_code ec;
	if (!hdir || !fs::is_directory(*hdir, ec)) {
		set_last_error(ERROR_PATH_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	auto f = std::make_shared<Find>();
	const bool wild = pat.find_first_of("*?") != std::string::npos;
	if (wild && dir.size() > 3) {
		if (vfs::wildcard_match(pat, ".")) f->entries.push_back({".", *hdir});
		if (vfs::wildcard_match(pat, "..")) f->entries.push_back({"..", hdir->parent_path()});
	}
	std::vector<Find::Entry> found;
	for (auto& e : vfs::list(dir))
		if (vfs::wildcard_match(pat, e.name)) found.push_back({e.name, e.path});
	// NTFS returns entries in upper-case collation order.
	std::sort(found.begin(), found.end(), [](const Find::Entry& a, const Find::Entry& b) {
		return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(), [](char x, char y) {
			auto key = [](char ch) { return cp1252::to_unicode(cp1252::to_upper(static_cast<uint8_t>(ch))); };
			return key(x) < key(y);
		});
	});
	f->entries.insert(f->entries.end(), found.begin(), found.end());
	if (f->entries.empty()) {
		set_last_error(ERROR_FILE_NOT_FOUND);
		return INVALID_HANDLE_VALUE;
	}
	fill_find_data(A(1), f->entries[0]);
	f->pos = 1;
	return handle_new(f);
}

HLE_API("kernel32", FindNextFileA, 2) {
	auto f = handle_as<Find>(A(0));
	if (!f) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	if (f->pos >= f->entries.size()) {
		set_last_error(ERROR_NO_MORE_FILES);
		return 0;
	}
	fill_find_data(A(1), f->entries[f->pos++]);
	return 1;
}

HLE_API("kernel32", FindClose, 1) { return handle_close(A(0)); }

// ---------------------------------------------------------- file mapping
//
// Views are private copies of the file; writable views are written back
// when unmapped.

namespace {
struct Mapping : KObject {
	std::shared_ptr<File> file;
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
		m->file = handle_as<File>(A(0));
		if (!m->file) {
			set_last_error(ERROR_INVALID_HANDLE);
			return 0;
		}
	}
	m->size = (static_cast<uint64_t>(A(3)) << 32) | A(4);
	if (!m->size && m->file) {
		sys_stat_t st;
		if (sys_fstat(m->file->fd, &st) != 0) {
			set_last_error(errno_to_win(errno));
			return 0;
		}
		m->size = static_cast<uint64_t>(st.st_size);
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
	if (m->file && sys_pread(m->file->fd, gw(a, size), size, static_cast<int64_t>(off)) < 0) {
		set_last_error(errno_to_win(errno));
		rc::vm_release(a);
		return 0;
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
	if (v.writable && v.map->file) reading(A(0), v.size);
	const bool ok = !v.writable || !v.map->file ||
	                sys_pwrite(v.map->file->fd, gm() + A(0), v.size, static_cast<int64_t>(v.offset)) == int64_t{v.size};
	if (!ok) {
		RC_WARN("UnmapViewOfFile: writing back %s failed: %s", v.map->file->path.string().c_str(), strerror(errno));
		set_last_error(errno_to_win(errno));
	}
	rc::vm_release(A(0));
	return ok;
}

// ------------------------------------------------------------- INI files

namespace {

std::mutex g_ini_lock;

// A bare file name means "the Windows directory" on Windows; the game's INI
// files live next to the exe, so look there instead.
std::string ini_guest_name(uint32_t name_ptr) {
	std::string n = name_ptr ? cstr(name_ptr) : "win.ini";
	if (n.find_first_of("\\/") == std::string::npos) n = std::string(vfs::kInstallRoot) + "\\Conquests\\" + n;
	return n;
}

fs::path ini_path(uint32_t name_ptr) { return vfs::to_host(ini_guest_name(name_ptr)).value_or(fs::path()); }

std::string trim(std::string s) {
	const auto ws = " \t\r\n";
	s.erase(0, s.find_first_not_of(ws));
	s.erase(s.find_last_not_of(ws) + 1);
	return s;
}

bool ieq(std::string_view a, std::string_view b) {
	return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) {
		return cp1252::to_lower(static_cast<uint8_t>(x)) == cp1252::to_lower(static_cast<uint8_t>(y));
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
	const auto path = vfs::to_host_write(ini_name, true);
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
	vfs::written(ini_name);
	return 1;
}

} // namespace hle
