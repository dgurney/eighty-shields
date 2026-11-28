// The platform's file system on the host's files (platform/file.h), through
// platform::vfs.

#include "platform/log.h"
#include "platform/file.h"
#include "platform/host/rounds.h"

#include "platform/cp1252.h"
#include "platform/vfs.h"
#include <memory>
#include <new>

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
#include <set>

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
int64_t sys_lseek(int fd, int64_t off, int whence) { return _lseeki64(fd, off, whence); }
bool sys_truncate(int fd, int64_t size) { return _chsize_s(fd, size) == 0; }
// No positional I/O in the UCRT: the file's position is put back afterwards,
// as the game's seeks and truncations go on from it.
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
int64_t sys_lseek(int fd, int64_t off, int whence) { return ::lseek(fd, off, whence); }
bool sys_truncate(int fd, int64_t size) { return ftruncate(fd, size) == 0; }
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

// The open files' descriptors, for descriptors().
std::mutex g_lock;
std::set<Handle> g_open;

Handle add(int fd) {
	std::lock_guard lk(g_lock);
	g_open.insert(fd);
	return fd;
}

void forget(Handle file) {
	std::lock_guard lk(g_lock);
	g_open.erase(file);
}

// The views of map(), by their addresses.
struct MappedView {
	std::unique_ptr<uint8_t[]> storage;
	Handle file;
	uint32_t size;
	bool writable;
};
std::map<uint8_t*, MappedView> g_views;

// Reads and writes at an offset, which leave the file's position alone, for
// the views of map().
Error read_at(Handle file, uint8_t* buffer, uint32_t count) {
	for (uint32_t done = 0; done < count;) {
		const int64_t r = sys_pread(file, buffer + done, count - done, done);
		if (r < 0) {
			if (errno == EINTR) continue;
			return from_errno(errno);
		}
		if (r == 0) break;
		done += static_cast<uint32_t>(r);
	}
	return Error::none;
}

Error write_at(Handle file, const uint8_t* buffer, uint32_t count) {
	platform::host::rounds::effect("file::write_at");
	for (uint32_t done = 0; done < count;) {
		const int64_t r = sys_pwrite(file, buffer + done, count - done, done);
		if (r < 0) {
			if (errno == EINTR) continue;
			return from_errno(errno);
		}
		done += static_cast<uint32_t>(r);
	}
	return Error::none;
}

// Windows refuses these in a name, and the host would make a file of it.
bool valid_name(std::string_view name) {
	for (size_t i = 0; i < name.size(); ++i) {
		const auto ch = static_cast<uint8_t>(name[i]);
		if (ch < 0x20 || std::strchr("<>\"|?*", ch)) return false;
		if (ch == ':' && i != 1) return false;
	}
	return true;
}

bool host_dir(const fs::path& p) {
	std::error_code ec;
	return fs::is_directory(p, ec);
}

// What is not there of a game path: the file, or the directory it would be
// in, as the game sees it (the overlay's view of the install).
Error missing(std::string_view name) {
	const std::string a = vfs::absolute(name);
	const auto parent = vfs::to_host(a.substr(0, std::max<size_t>(a.find_last_of('\\'), 3)));
	return parent && host_dir(*parent) ? Error::not_found : Error::path_not_found;
}

// open()'s and open_stream()'s descriptor of the file, or -1.
Opened open_fd(std::string_view name, uint8_t access, Disposition disposition, bool append) {
	if (!valid_name(name)) return {-1, Error::invalid_name};
	auto host = vfs::to_host(name);
	if (!host) return {-1, Error::path_not_found};
	sys_stat_t st;
	const bool exists = sys_stat(*host, &st) == 0;
	if (access & writing || disposition != Disposition::open_existing) {
		// Opening for update keeps the contents; emptying doesn't.
		host = vfs::to_host_write(name, exists && disposition != Disposition::create_empty);
		if (!host) return {-1, Error::path_not_found};
	}
	int flags = access & reading && access & writing ? O_RDWR : access & writing ? O_WRONLY : O_RDONLY;
	if (append) flags |= O_APPEND;
	switch (disposition) {
	case Disposition::open_existing: break;
	case Disposition::open_or_create: flags |= O_CREAT; break;
	case Disposition::create_empty: flags |= O_CREAT | O_TRUNC; break;
	}
	if (exists && is_dir(st)) return {-1, Error::is_directory};
	if (!exists && !(flags & O_CREAT)) {
		PLATFORM_DEBUG("open(%.*s): not found", static_cast<int>(name.size()), name.data());
		return {-1, missing(name)};
	}
	const int fd = sys_open(*host, flags);
	if (fd < 0) {
		PLATFORM_DEBUG("open(%.*s): %s", static_cast<int>(name.size()), name.data(), std::strerror(errno));
		return {-1, errno == ENOENT ? missing(name) : from_errno(errno)};
	}
	if (access & writing || disposition != Disposition::open_existing) vfs::written(name);
	PLATFORM_TRACE("open(%.*s) -> fd %d", static_cast<int>(name.size()), name.data(), fd);
	return {fd, Error::none};
}

} // namespace

Opened open(std::string_view name, uint8_t access, Disposition disposition) {
	const Opened f = open_fd(name, access, disposition, false);
	if (f.handle >= 0) add(f.handle);
	return f;
}

OpenedStream open_stream(std::string_view path, uint8_t access, Disposition disposition, bool append) {
	const Opened f = open_fd(path, access, disposition, append);
	if (f.handle < 0) return {nullptr, -1, f.error};
	const bool both = access & reading && access & writing;
	const char* mode = both ? (append ? "a+b" : "r+b") : access & writing ? (append ? "ab" : "wb") : "rb";
#ifdef _WIN32
	std::FILE* stream = _fdopen(f.handle, mode);
#else
	std::FILE* stream = fdopen(f.handle, mode);
#endif
	if (!stream) {
		const Error e = from_errno(errno);
		sys_close(f.handle);
		return {nullptr, -1, e};
	}
	return {stream, add(f.handle), Error::none};
}

Error close_stream(Handle file, std::FILE* stream) {
	forget(file);
	return std::fclose(stream) == 0 ? Error::none : from_errno(errno);
}

Error close(Handle file) {
	forget(file);
	return sys_close(file) == 0 ? Error::none : from_errno(errno);
}

Position seek(Handle file, int64_t offset, Origin origin) {
	int whence;
	switch (origin) {
	case Origin::begin: whence = SEEK_SET; break;
	case Origin::current: whence = SEEK_CUR; break;
	case Origin::end: whence = SEEK_END; break;
	default: return {0, Error::invalid_parameter};
	}
	const int64_t r = sys_lseek(file, offset, whence);
	if (r < 0) return {0, errno == EINVAL ? Error::negative_seek : from_errno(errno)};
	return {r, Error::none};
}

Position size(Handle file) {
	sys_stat_t st;
	if (sys_fstat(file, &st) != 0) return {0, from_errno(errno)};
	return {static_cast<int64_t>(st.st_size), Error::none};
}

Error truncate(Handle file) {
	platform::host::rounds::effect("file::truncate");
	const int64_t pos = sys_lseek(file, 0, SEEK_CUR);
	if (pos < 0 || !sys_truncate(file, pos)) return from_errno(errno);
	return Error::none;
}

std::string current_directory() { return vfs::cwd(); }

// Windows' limit, MAX_PATH less the '\' it adds and the NUL, which keeps the
// folder within the MAX_PATH bytes the game copies it into.
constexpr size_t folder_max = 0x102;

bool set_current_directory(std::string_view name) {
	return vfs::absolute(name).size() <= folder_max && vfs::set_cwd(name);
}

Attributes attributes(std::string_view name) {
	if (!valid_name(name)) return {Error::invalid_name, false, false};
	const auto host = vfs::to_host(name);
	if (!host) return {Error::path_not_found, false, false};
	sys_stat_t st;
	if (sys_stat(*host, &st) != 0) return {missing(name), false, false};
	return {Error::none, is_dir(st), !sys_writable(*host)};
}

Error remove(std::string_view name) {
	platform::host::rounds::effect("file::remove");
	if (!valid_name(name)) return Error::invalid_name;
	if (vfs::remove(name)) return Error::none;
	const auto host = vfs::to_host(name);
	if (!host) return Error::path_not_found;
	return host_dir(*host) ? Error::is_directory : missing(name);
}

Error rename(std::string_view from_name, std::string_view to_name) {
	platform::host::rounds::effect("file::rename");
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
		if (!vfs::remove(from_name)) platform::fatal("overlay: cannot hide %.*s after copying it", static_cast<int>(from_name.size()), from_name.data());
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

Error make_directory(std::string_view name) {
	platform::host::rounds::effect("file::make_directory");
	if (!valid_name(name)) return Error::invalid_name;
	const auto existing = vfs::to_host(name);
	if (existing && host_dir(*existing)) return Error::exists;
	const auto h = vfs::to_host_write(name, false);
	if (!h) return Error::path_not_found;
	if (sys_mkdir(*h) != 0) return errno == ENOENT ? missing(name) : from_errno(errno);
	vfs::written(name);
	return Error::none;
}

Found find_first(std::string_view pattern) {
	const std::string full = vfs::absolute(pattern);
	const size_t slash = full.find_last_of('\\');
	const std::string dir = full.substr(0, slash == 2 ? 3 : slash), pat = full.substr(slash + 1);
	const auto hdir = vfs::to_host(dir);
	if (!hdir || !host_dir(*hdir)) return {{}, Error::path_not_found, {}};
	// An entry that is gone by the time it is looked at is left out.
	const auto add = [](std::vector<Entry>& to, std::string name, const fs::path& host) {
		sys_stat_t st;
		if (sys_stat(host, &st) != 0) return;
		const bool d = is_dir(st);
		to.push_back({std::move(name), d, !sys_writable(host), d ? 0 : static_cast<uint64_t>(st.st_size),
		              created_ns(st), accessed_ns(st), written_ns(st)});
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
	if (entries.empty()) return {{}, Error::not_found, {}};
	Entry first = std::move(entries.front());
	return {{std::move(entries), 1}, Error::none, std::move(first)};
}

bool find_next(Search& search, Entry& entry) {
	if (search.next == search.entries.size()) return false;
	entry = search.entries[search.next++];
	return true;
}

View map(Handle file, bool writable) {
	const Position p = size(file);
	if (p.error != Error::none) return {0, p.error};
	// File lengths are 32-bit in the game's mapped-file record.
	if (p.offset <= 0 || p.offset > UINT32_MAX) return {nullptr, Error::other};
	const auto bytes = static_cast<uint32_t>(p.offset);
	std::unique_ptr<uint8_t[]> storage(new (std::nothrow) uint8_t[bytes]{});
	if (!storage) return {nullptr, Error::other};
	if (const Error e = read_at(file, storage.get(), bytes); e != Error::none) return {nullptr, e};
	auto* data = storage.get();
	std::lock_guard lk(g_lock);
	g_views.emplace(data, MappedView{std::move(storage), file, bytes, writable});
	return {data, Error::none};
}

Error unmap(uint8_t* view) {
	MappedView v;
	{
		std::lock_guard lk(g_lock);
		const auto it = g_views.find(view);
		if (it == g_views.end()) return Error::invalid_parameter;
		v = std::move(it->second);
		g_views.erase(it);
	}
	Error e = Error::none;
	if (v.writable) e = write_at(v.file, view, v.size);
	if (e != Error::none) PLATFORM_WARN("writing back a view of %u bytes failed", v.size);
	return e;
}

std::vector<Handle> descriptors() {
	std::lock_guard lk(g_lock);
	return {g_open.begin(), g_open.end()};
}


} // namespace platform::file
