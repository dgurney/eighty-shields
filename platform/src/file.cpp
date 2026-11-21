// The platform's file system on the host's files (platform/file.h), through
// platform::vfs.

#include "platform/file.h"
#include "platform/host/rounds.h"

#include "platform/cp1252.h"
#include "platform/vfs.h"
#include "rc/runtime.h"

#include <fcntl.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

#include <algorithm>
#include <map>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <optional>

namespace platform::file {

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
bool sys_commit(int fd) { return _commit(fd) == 0; }
// No positional I/O in the UCRT: the file's position is put back afterwards,
// as the guest's own reads and writes go on from it.
template <class Io> int64_t at_offset(int fd, int64_t off, Io io) {
	const int64_t pos = _lseeki64(fd, 0, SEEK_CUR);
	if (pos < 0 || _lseeki64(fd, off, SEEK_SET) < 0) return -1;
	const int64_t r = io();
	if (_lseeki64(fd, pos, SEEK_SET) < 0) return -1;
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
int64_t ns(time_t s) { return static_cast<int64_t>(s) * 1000000000; }
int64_t written_ns(const sys_stat_t& st) { return ns(st.st_mtime); }
int64_t created_ns(const sys_stat_t& st) { return ns(st.st_ctime); }
int64_t accessed_ns(const sys_stat_t& st) { return ns(st.st_atime); }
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
bool sys_commit(int fd) { return fsync(fd) == 0; }
int64_t sys_pread(int fd, void* buf, uint32_t n, int64_t off) { return ::pread(fd, buf, n, off); }
int64_t sys_pwrite(int fd, const void* buf, uint32_t n, int64_t off) { return ::pwrite(fd, buf, n, off); }
bool sys_writable(const fs::path& p) { return access(p.c_str(), W_OK) == 0; }
int sys_rename(const fs::path& from, const fs::path& to) { return ::rename(from.c_str(), to.c_str()); }
int sys_mkdir(const fs::path& p) { return ::mkdir(p.c_str(), 0755); }
bool is_dir(const sys_stat_t& st) { return S_ISDIR(st.st_mode); }
int64_t ns(const struct timespec& ts) { return static_cast<int64_t>(ts.tv_sec) * 1000000000 + ts.tv_nsec; }
#ifdef __APPLE__
int64_t written_ns(const sys_stat_t& st) { return ns(st.st_mtimespec); }
int64_t created_ns(const sys_stat_t& st) { return ns(st.st_birthtimespec); }
int64_t accessed_ns(const sys_stat_t& st) { return ns(st.st_atimespec); }
#else
int64_t written_ns(const sys_stat_t& st) { return ns(st.st_mtim); }
int64_t created_ns(const sys_stat_t& st) { return ns(st.st_ctim); }
int64_t accessed_ns(const sys_stat_t& st) { return ns(st.st_atim); }
#endif
#endif

Error from_errno(int e) {
	switch (e) {
	case ENOENT: return Error::not_found;
	case ENOTDIR: return Error::path_not_found;
	case EACCES:
	case EPERM:
	case EROFS: return Error::access_denied;
	case EISDIR: return Error::is_directory;
	case EEXIST: return Error::exists;
	case ENOSPC: return Error::disk_full;
	case EMFILE:
	case ENFILE: return Error::too_many_open;
	case EBADF: return Error::invalid_handle;
	default: return Error::other;
	}
}

// The open files: handle kBase + 4 * i is slot i, and a closed file's slot
// is taken again by the next open, as Windows reuses handles. Each keeps
// the access it was opened with, which Windows checks of every read and
// write.
constexpr Handle kBase = 0x50000000;
struct OpenFile {
	int fd; // -1 for a free slot
	uint8_t access;
	// The host C library's stream owns it (open_stream), so its descriptor's
	// position is where that stream's buffer has read to.
	bool stream;
};
std::mutex g_lock;
std::vector<OpenFile> g_files;

Handle add(int fd, uint8_t access, bool stream) {
	std::lock_guard lk(g_lock);
	auto it = std::find_if(g_files.begin(), g_files.end(), [](const OpenFile& f) { return f.fd < 0; });
	if (it == g_files.end()) it = g_files.insert(it, {fd, access, stream});
	else *it = {fd, access, stream};
	return kBase + 4 * static_cast<Handle>(it - g_files.begin());
}

std::optional<size_t> slot(Handle h) {
	if (h < kBase || (h - kBase) % 4) return std::nullopt;
	const size_t i = (h - kBase) / 4;
	if (i >= g_files.size() || g_files[i].fd < 0) return std::nullopt;
	return i;
}

// The directory searches under way, as the open files: search kSearchBase +
// 4 * i is slot i.
constexpr Search kSearchBase = 0x58000000;
struct SearchState {
	std::vector<Entry> entries;
	size_t next;
};
std::vector<std::optional<SearchState>> g_searches;

std::optional<size_t> search_slot(Search s) {
	if (s < kSearchBase || (s - kSearchBase) % 4) return std::nullopt;
	const size_t i = (s - kSearchBase) / 4;
	if (i >= g_searches.size() || !g_searches[i]) return std::nullopt;
	return i;
}

// The views of map(), by their addresses.
struct MappedView {
	Handle file;
	uint32_t size;
	bool writable;
};
std::map<uint32_t, MappedView> g_views;

uint64_t filetime(int64_t unix_ns) { return static_cast<uint64_t>(unix_ns / 100) + 116444736000000000ull; }

// The host's descriptor of an open file, if it was opened with the access
// `need`.
struct Descriptor {
	int fd;
	Error error;
};
Descriptor fd_of(Handle h, uint8_t need = 0) {
	std::lock_guard lk(g_lock);
	const auto i = slot(h);
	if (!i) return {-1, Error::invalid_handle};
	if ((g_files[*i].access & need) != need) return {-1, Error::access_denied};
	return {g_files[*i].fd, Error::none};
}

std::string guest_path(const rc::Cpu& c, uint32_t a) { return reinterpret_cast<const char*>(c.mem + a); }

// Windows refuses these in a name, and the host would make a file of it.
bool valid_name(std::string_view guest) {
	for (size_t i = 0; i < guest.size(); ++i) {
		const auto ch = static_cast<uint8_t>(guest[i]);
		if (ch < 0x20 || std::strchr("<>\"|?*", ch)) return false;
		if (ch == ':' && i != 1) return false;
	}
	return true;
}

bool host_dir(const fs::path& p) {
	std::error_code ec;
	return fs::is_directory(p, ec);
}

// What is not there of a guest path: the file, or the directory it would be
// in, as the guest sees it (the overlay's view of the install).
Error missing(std::string_view guest) {
	const std::string a = vfs::absolute(guest);
	const auto parent = vfs::to_host(a.substr(0, std::max<size_t>(a.find_last_of('\\'), 3)));
	return parent && host_dir(*parent) ? Error::not_found : Error::path_not_found;
}

template <class Buf> Transfer read_into(Handle h, Buf at, uint32_t count) {
	const auto [fd, denied] = fd_of(h, reading);
	if (denied != Error::none) return {0, denied};
	uint32_t done = 0;
	while (done < count) {
		const int64_t r = sys_read(fd, at(done), count - done);
		if (r < 0) {
			if (errno == EINTR) continue;
			return {done, from_errno(errno)};
		}
		if (r == 0) break;
		done += static_cast<uint32_t>(r);
	}
	return {done, Error::none};
}

template <class Buf> Transfer write_from(Handle h, Buf at, uint32_t count) {
	const auto [fd, denied] = fd_of(h, writing);
	if (denied != Error::none) return {0, denied};
#ifdef CIV3_SHADOW
	vfs::changing(false);
#endif
	uint32_t done = 0;
	while (done < count) {
		const int64_t r = sys_write(fd, at(done), count - done);
		if (r < 0) {
			if (errno == EINTR) continue;
			return {done, from_errno(errno)};
		}
		done += static_cast<uint32_t>(r);
	}
	return {done, Error::none};
}

} // namespace

namespace {

// open()'s and open_stream()'s descriptor of the file.
struct Fd {
	int fd;
	Error error;
	bool existed;
};
Fd open_fd(rc::Cpu& c, uint32_t path, uint8_t access, Disposition disposition, bool append) {
	const std::string name = guest_path(c, path);
	if (!valid_name(name)) return {-1, Error::invalid_name, false};
	auto host = vfs::to_host(name);
	if (!host) return {-1, Error::path_not_found, false};
	sys_stat_t st;
	const bool exists = sys_stat(*host, &st) == 0;
	const bool keeps = disposition == Disposition::open_existing || disposition == Disposition::open_always;
	if (access & writing || disposition != Disposition::open_existing) {
		// Opening for update keeps the contents; creating or truncating doesn't.
		host = vfs::to_host_write(name, exists && keeps);
		if (!host) return {-1, Error::path_not_found, exists};
	}
	int flags = access & reading && access & writing ? O_RDWR : access & writing ? O_WRONLY : O_RDONLY;
	if (append) flags |= O_APPEND;
	switch (disposition) {
	case Disposition::open_existing: break;
	case Disposition::truncate_existing:
		// With an overlay the file may so far exist only in the install.
		flags |= O_TRUNC | (exists ? O_CREAT : 0);
		break;
	case Disposition::open_always: flags |= O_CREAT; break;
	case Disposition::create_always: flags |= O_CREAT | O_TRUNC; break;
	case Disposition::create_new:
		if (exists) return {-1, Error::exists, true};
		flags |= O_CREAT | O_EXCL;
		break;
	}
	if (exists && is_dir(st)) return {-1, Error::is_directory, true};
	if (!exists && !(flags & O_CREAT)) {
		RC_DEBUG("open(%s): not found", name.c_str());
		return {-1, missing(name), false};
	}
	const int fd = sys_open(*host, flags);
	if (fd < 0) {
		RC_DEBUG("open(%s): %s", name.c_str(), std::strerror(errno));
		return {-1, errno == ENOENT ? missing(name) : from_errno(errno), exists};
	}
	if (access & writing || disposition != Disposition::open_existing) vfs::written(name);
	RC_TRACE("open(%s) -> fd %d", name.c_str(), fd);
	return {fd, Error::none, exists};
}

} // namespace

Opened open(rc::Cpu& c, uint32_t path, uint8_t access, Disposition disposition) {
	const Fd f = open_fd(c, path, access, disposition, false);
	if (f.fd < 0) return {0, f.error, f.existed};
	return {add(f.fd, access, false), Error::none, f.existed};
}

OpenedStream open_stream(rc::Cpu& c, uint32_t path, uint8_t access, Disposition disposition, bool append) {
	const Fd f = open_fd(c, path, access, disposition, append);
	if (f.fd < 0) return {nullptr, 0, f.error};
	const bool both = access & reading && access & writing;
	const char* mode = both ? (append ? "a+b" : "r+b") : access & writing ? (append ? "ab" : "wb") : "rb";
#ifdef _WIN32
	std::FILE* stream = _fdopen(f.fd, mode);
#else
	std::FILE* stream = fdopen(f.fd, mode);
#endif
	if (!stream) {
		const Error e = from_errno(errno);
		sys_close(f.fd);
		return {nullptr, 0, e};
	}
	return {stream, add(f.fd, access, true), Error::none};
}

Error close_stream(Handle file, std::FILE* stream) {
	{
		std::lock_guard lk(g_lock);
		if (const auto i = slot(file)) g_files[*i].fd = -1;
	}
	return std::fclose(stream) == 0 ? Error::none : from_errno(errno);
}

Error close(rc::Cpu&, Handle file) {
	int fd;
	{
		std::lock_guard lk(g_lock);
		const auto i = slot(file);
		if (!i) return Error::invalid_handle;
		fd = g_files[*i].fd;
		g_files[*i].fd = -1;
	}
	return sys_close(fd) == 0 ? Error::none : from_errno(errno);
}

Transfer read(rc::Cpu& c, Handle file, uint32_t buffer, uint32_t count) {
	const Transfer t = read_into(file, [&](uint32_t done) { return c.mem + buffer + done; }, count);
	RC_AUDIT_WRITE(buffer, t.bytes);
	return t;
}

Transfer read(rc::Cpu&, Handle file, void* buffer, uint32_t count) {
	return read_into(file, [&](uint32_t done) { return static_cast<uint8_t*>(buffer) + done; }, count);
}

Transfer write(rc::Cpu& c, Handle file, uint32_t buffer, uint32_t count) {
	platform::host::rounds::effect("file::write");
	RC_AUDIT_HOST_READ(buffer, count);
	return write_from(file, [&](uint32_t done) { return c.mem + buffer + done; }, count);
}

Transfer write(rc::Cpu&, Handle file, const void* buffer, uint32_t count) {
	platform::host::rounds::effect("file::write");
	return write_from(file, [&](uint32_t done) { return static_cast<const uint8_t*>(buffer) + done; }, count);
}

Position seek(rc::Cpu&, Handle file, int64_t offset, Origin origin) {
	const auto [fd, denied] = fd_of(file);
	if (denied != Error::none) return {0, denied};
	int whence;
	switch (origin) {
	case Origin::begin: whence = SEEK_SET; break;
	case Origin::current: whence = SEEK_CUR; break;
	case Origin::end: whence = SEEK_END; break;
	default: return {0, Error::invalid_parameter};
	}
	const int64_t r = sys_lseek(fd, offset, whence);
	if (r < 0) return {0, errno == EINVAL ? Error::negative_seek : from_errno(errno)};
	return {r, Error::none};
}

Position size(rc::Cpu&, Handle file) {
	const auto [fd, denied] = fd_of(file);
	if (denied != Error::none) return {0, denied};
	sys_stat_t st;
	if (sys_fstat(fd, &st) != 0) return {0, from_errno(errno)};
	return {static_cast<int64_t>(st.st_size), Error::none};
}

Error truncate(rc::Cpu&, Handle file) {
	platform::host::rounds::effect("file::truncate");
	const auto [fd, denied] = fd_of(file, writing);
	if (denied != Error::none) return denied;
#ifdef CIV3_SHADOW
	vfs::changing(false);
#endif
	const int64_t pos = sys_lseek(fd, 0, SEEK_CUR);
	if (pos < 0 || !sys_truncate(fd, pos)) return from_errno(errno);
	return Error::none;
}

Error commit(rc::Cpu&, Handle file) {
	const auto [fd, denied] = fd_of(file);
	if (denied != Error::none) return denied;
	return sys_commit(fd) ? Error::none : from_errno(errno);
}

std::string current_directory(rc::Cpu&) { return vfs::cwd(); }

// Windows' limit, MAX_PATH less the '\' it adds and the NUL, which keeps the
// folder within the MAX_PATH bytes the game copies it into.
constexpr size_t folder_max = 0x102;

bool set_current_directory(rc::Cpu& c, uint32_t path) {
	const std::string name = guest_path(c, path);
	return vfs::absolute(name).size() <= folder_max && vfs::set_cwd(name);
}

Attributes attributes(rc::Cpu& c, uint32_t path) {
	const std::string name = guest_path(c, path);
	if (!valid_name(name)) return {Error::invalid_name, false, false};
	const auto host = vfs::to_host(name);
	if (!host) return {Error::path_not_found, false, false};
	sys_stat_t st;
	if (sys_stat(*host, &st) != 0) return {missing(name), false, false};
	return {Error::none, is_dir(st), !sys_writable(*host)};
}

Error remove(rc::Cpu& c, uint32_t path) {
	platform::host::rounds::effect("file::remove");
	const std::string name = guest_path(c, path);
	if (!valid_name(name)) return Error::invalid_name;
	if (vfs::remove(name)) return Error::none;
	const auto host = vfs::to_host(name);
	if (!host) return Error::path_not_found;
	return host_dir(*host) ? Error::is_directory : missing(name);
}

Error rename(rc::Cpu& c, uint32_t from_path, uint32_t to_path) {
	platform::host::rounds::effect("file::rename");
	const std::string from_name = guest_path(c, from_path), to_name = guest_path(c, to_path);
	if (!valid_name(from_name) || !valid_name(to_name)) return Error::invalid_name;
	const auto from = vfs::to_host(from_name), to = vfs::to_host(to_name);
	if (!from || !to) return Error::path_not_found;
	sys_stat_t st;
	if (sys_stat(*from, &st) != 0) return missing(from_name);
	if (sys_stat(*to, &st) == 0) return Error::exists;
	if (vfs::overlay_active()) {
		// Never move files out of the install: copy into the overlay instead.
		const auto target = vfs::to_host_write(to_name, false);
		if (!target) return Error::path_not_found;
		std::error_code ec;
		if (!host_dir(target->parent_path())) return missing(to_name);
		// The game renames files only; a directory's copy fails.
		if (!fs::copy_file(*from, *target, ec)) return Error::access_denied;
		vfs::written(to_name);
		if (!vfs::remove(from_name)) rc::fatal("overlay: cannot hide %s after copying it", from_name.c_str());
		return Error::none;
	}
	if (sys_rename(*from, *to) != 0) {
		// Onto another file system (a folder outside the install that a file
		// dialog chose), which MoveFileA does by a copy.
		if (errno != EXDEV) return errno == ENOENT ? missing(to_name) : from_errno(errno);
		std::error_code ec;
		if (!fs::copy_file(*from, *to, ec)) return Error::access_denied;
		fs::remove(*from, ec);
	}
	vfs::invalidate(from->parent_path());
	vfs::written(to_name);
	return Error::none;
}

Error make_directory(rc::Cpu& c, uint32_t path) {
	platform::host::rounds::effect("file::make_directory");
	const std::string name = guest_path(c, path);
	if (!valid_name(name)) return Error::invalid_name;
	const auto existing = vfs::to_host(name);
	if (existing && host_dir(*existing)) return Error::exists;
	const auto h = vfs::to_host_write(name, false);
	if (!h) return Error::path_not_found;
	if (sys_mkdir(*h) != 0) return errno == ENOENT ? missing(name) : from_errno(errno);
	vfs::written(name);
	return Error::none;
}

Found find_first(rc::Cpu& c, uint32_t pattern) {
	const std::string full = vfs::absolute(guest_path(c, pattern));
	const size_t slash = full.find_last_of('\\');
	const std::string dir = full.substr(0, slash == 2 ? 3 : slash), pat = full.substr(slash + 1);
	const auto hdir = vfs::to_host(dir);
	if (!hdir || !host_dir(*hdir)) return {0, Error::path_not_found, {}};
	// An entry that is gone by the time it is looked at is left out.
	const auto add = [](std::vector<Entry>& to, std::string name, const fs::path& host) {
		sys_stat_t st;
		if (sys_stat(host, &st) != 0) return;
		const bool d = is_dir(st);
		to.push_back({std::move(name), d, !sys_writable(host), d ? 0 : static_cast<uint64_t>(st.st_size),
		              filetime(created_ns(st)), filetime(accessed_ns(st)), filetime(written_ns(st))});
	};
	std::vector<Entry> entries;
	if (pat.find_first_of("*?") != std::string::npos && dir.size() > 3) {
		if (vfs::wildcard_match(pat, ".")) add(entries, ".", *hdir);
		if (vfs::wildcard_match(pat, "..")) add(entries, "..", hdir->parent_path());
	}
	std::vector<Entry> found;
	for (const auto& e : vfs::list(dir))
		if (vfs::wildcard_match(pat, e.name)) add(found, e.name, e.path);
	// NTFS returns entries in upper-case collation order.
	std::sort(found.begin(), found.end(), [](const Entry& a, const Entry& b) {
		return std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(), [](char x, char y) {
			const auto key = [](char ch) { return cp1252::to_unicode(cp1252::to_upper(static_cast<uint8_t>(ch))); };
			return key(x) < key(y);
		});
	});
	entries.insert(entries.end(), std::make_move_iterator(found.begin()), std::make_move_iterator(found.end()));
	if (entries.empty()) return {0, Error::not_found, {}};
	Entry first = std::move(entries.front());
	std::lock_guard lk(g_lock);
	auto it = std::find_if(g_searches.begin(), g_searches.end(), [](const auto& s) { return !s; });
	if (it == g_searches.end()) it = g_searches.insert(it, std::nullopt);
	*it = SearchState{std::move(entries), 1};
	return {kSearchBase + 4 * static_cast<Search>(it - g_searches.begin()), Error::none, std::move(first)};
}

Error find_next(rc::Cpu&, Search search, Entry& entry) {
	std::lock_guard lk(g_lock);
	const auto i = search_slot(search);
	if (!i) return Error::invalid_handle;
	SearchState& s = *g_searches[*i];
	if (s.next == s.entries.size()) return Error::no_more_files;
	entry = s.entries[s.next++];
	return Error::none;
}

Error find_close(rc::Cpu&, Search search) {
	std::lock_guard lk(g_lock);
	const auto i = search_slot(search);
	if (!i) return Error::invalid_handle;
	g_searches[*i].reset();
	return Error::none;
}

View map(rc::Cpu& c, Handle file, bool writable) {
	// Windows maps for writing only a file open for reading and writing.
	if (const auto [fd, denied] = fd_of(file, writable ? reading | writing : reading); denied != Error::none)
		return {0, denied};
	const Position p = size(c, file);
	if (p.error != Error::none) return {0, p.error};
	// Windows maps no empty file, and guest memory holds 4 GiB.
	if (!p.offset || p.offset > UINT32_MAX) return {0, Error::other};
	const auto bytes = static_cast<uint32_t>(p.offset);
	const uint32_t a = rc::vm_reserve(0, bytes, "file view");
	if (!a) return {0, Error::other};
	rc::vm_commit(a, bytes);
	if (const Transfer t = read_at(c, file, 0, a, bytes); t.error != Error::none) {
		rc::vm_release(a);
		return {0, t.error};
	}
	std::lock_guard lk(g_lock);
	g_views[a] = {file, bytes, writable};
	return {a, Error::none};
}

Error unmap(rc::Cpu& c, uint32_t view) {
	MappedView v;
	{
		std::lock_guard lk(g_lock);
		const auto it = g_views.find(view);
		if (it == g_views.end()) return Error::invalid_parameter;
		v = it->second;
		g_views.erase(it);
	}
	Error e = Error::none;
	if (v.writable) e = write_at(c, v.file, 0, view, v.size).error;
	if (e != Error::none) RC_WARN("writing back a view of %u bytes failed", v.size);
	rc::vm_release(view);
	return e;
}

Transfer read_at(rc::Cpu& c, Handle file, uint64_t offset, uint32_t buffer, uint32_t count) {
	const auto [fd, denied] = fd_of(file, reading);
	if (denied != Error::none) return {0, denied};
	uint32_t done = 0;
	while (done < count) {
		const int64_t r = sys_pread(fd, c.mem + buffer + done, count - done, static_cast<int64_t>(offset + done));
		if (r < 0) {
			if (errno == EINTR) continue;
			RC_AUDIT_WRITE(buffer, done);
			return {done, from_errno(errno)};
		}
		if (r == 0) break;
		done += static_cast<uint32_t>(r);
	}
	RC_AUDIT_WRITE(buffer, done);
	return {done, Error::none};
}

Transfer write_at(rc::Cpu& c, Handle file, uint64_t offset, uint32_t buffer, uint32_t count) {
	platform::host::rounds::effect("file::write_at");
	const auto [fd, denied] = fd_of(file, writing);
	if (denied != Error::none) return {0, denied};
#ifdef CIV3_SHADOW
	vfs::changing(false);
#endif
	RC_AUDIT_HOST_READ(buffer, count);
	uint32_t done = 0;
	while (done < count) {
		const int64_t r = sys_pwrite(fd, c.mem + buffer + done, count - done, static_cast<int64_t>(offset + done));
		if (r < 0) {
			if (errno == EINTR) continue;
			return {done, from_errno(errno)};
		}
		done += static_cast<uint32_t>(r);
	}
	return {done, Error::none};
}

bool is_open(Handle handle) {
	std::lock_guard lk(g_lock);
	return slot(handle).has_value();
}

bool is_search(Search search) {
	std::lock_guard lk(g_lock);
	return search_slot(search).has_value();
}

std::vector<std::pair<Handle, int>> descriptors() {
	std::lock_guard lk(g_lock);
	std::vector<std::pair<Handle, int>> out;
	for (size_t i = 0; i < g_files.size(); ++i)
		if (g_files[i].fd >= 0) out.emplace_back(kBase + 4 * static_cast<Handle>(i), g_files[i].fd);
	return out;
}

#ifdef CIV3_SHADOW
std::string describe() {
	std::lock_guard lk(g_lock);
	std::string out;
	char b[96];
	for (size_t i = 0; i < g_files.size(); ++i) {
		if (g_files[i].fd < 0) continue;
		const Handle h = kBase + 4 * static_cast<Handle>(i);
		// A stream's position is stream::describe()'s.
		if (g_files[i].stream) std::snprintf(b, sizeof b, "file %08x access %u stream\n", h, g_files[i].access);
		else
			std::snprintf(b, sizeof b, "file %08x access %u at %lld\n", h, g_files[i].access,
			              static_cast<long long>(sys_lseek(g_files[i].fd, 0, SEEK_CUR)));
		out += b;
	}
	for (size_t i = 0; i < g_searches.size(); ++i) {
		if (!g_searches[i]) continue;
		std::snprintf(b, sizeof b, "search %08x at %zu of", kSearchBase + 4 * static_cast<Search>(i), g_searches[i]->next);
		out += b;
		for (const Entry& e : g_searches[i]->entries) out += " " + e.name;
		out += "\n";
	}
	return out;
}
#endif

} // namespace platform::file
