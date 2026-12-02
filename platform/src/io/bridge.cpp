#include "civ3-io/src/bridge.rs.h"

#include "platform/cp1252.h"
#include "platform/file.h"
#include "platform/host/config.h"
#include "platform/host/process.h"
#include "platform/host/rounds.h"
#include "platform/ini.h"
#include "platform/stream.h"
#include "platform/vfs.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <utility>
#ifdef _WIN32
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace platform {
namespace {

rust::Slice<const uint8_t> bytes(std::string_view text) {
	return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

rust::Slice<const uint8_t> bytes(std::u8string_view text) {
	return {reinterpret_cast<const uint8_t*>(text.data()), text.size()};
}

std::string text(const rust::Vec<uint8_t>& data) {
	return {reinterpret_cast<const char*>(data.data()), data.size()};
}

std::optional<std::string> optional_text(const io_bridge::Bytes& data) {
	if (!data.present) return std::nullopt;
	return text(data.value);
}

std::filesystem::path path_from(const rust::Vec<uint8_t>& data) {
	return std::u8string_view(reinterpret_cast<const char8_t*>(data.data()), data.size());
}

std::optional<std::filesystem::path> optional_path(const io_bridge::Bytes& data) {
	if (!data.present) return std::nullopt;
	return path_from(data.value);
}

} // namespace

namespace io_bridge {

void io_effect(rust::Slice<const uint8_t> operation) {
	// Rust passes a static C string because rounds retains the pointer.
	host::rounds::effect(reinterpret_cast<const char*>(operation.data()));
}

} // namespace io_bridge

namespace cp1252 {

char32_t to_unicode(uint8_t b) { return static_cast<char32_t>(io_bridge::cp_to_unicode(b)); }
std::optional<uint8_t> from_unicode(char32_t u) {
	const auto b = io_bridge::cp_from_unicode(static_cast<uint32_t>(u));
	if (b < 0) return std::nullopt;
	return static_cast<uint8_t>(b);
}
std::string to_utf8(std::string_view s) {
	const auto converted = io_bridge::cp_to_utf8(bytes(s));
	return {converted.data(), converted.size()};
}
std::string from_utf8(std::string_view s) { return text(io_bridge::cp_from_utf8(bytes(s))); }
uint8_t to_upper(uint8_t b) { return io_bridge::cp_upper(b); }
uint8_t to_lower(uint8_t b) { return io_bridge::cp_lower(b); }
std::string to_lower(std::string_view s) { return text(io_bridge::cp_lowercase(bytes(s))); }
void copy_bounded(char* dst, const char* src, uint32_t capacity) {
	io_bridge::cp_copy_bounded(reinterpret_cast<uint8_t*>(dst), reinterpret_cast<const uint8_t*>(src), capacity);
}
void uppercase(char* s) {
	io_bridge::cp_uppercase({reinterpret_cast<uint8_t*>(s), std::strlen(s)});
}

} // namespace cp1252

namespace vfs {

void init(const fs::path& install, std::string_view cwd) { io_bridge::vfs_init(bytes(install.u8string()), bytes(cwd)); }
std::string absolute(std::string_view guest) { return text(io_bridge::vfs_absolute(bytes(guest))); }
std::optional<fs::path> to_host(std::string_view guest) { return optional_path(io_bridge::vfs_to_host(bytes(guest))); }
std::optional<fs::path> to_install(std::string_view guest) { return optional_path(io_bridge::vfs_to_install(bytes(guest))); }
std::optional<fs::path> to_host_write(std::string_view guest, bool preserve) {
	return optional_path(io_bridge::vfs_to_host_write(bytes(guest), preserve));
}
void written(std::string_view guest) { io_bridge::vfs_written(bytes(guest)); }
bool remove(std::string_view guest) { return io_bridge::vfs_remove(bytes(guest)); }
std::vector<Entry> list(std::string_view dir) {
	const auto entries = io_bridge::vfs_list(bytes(dir));
	std::vector<Entry> out;
	out.reserve(entries.size());
	for (const auto& entry : entries) out.push_back({text(entry.name), path_from(entry.path)});
	return out;
}
void set_overlay(const fs::path& dir) { io_bridge::vfs_set_overlay(bytes(dir.u8string())); }
bool overlay_active() { return io_bridge::vfs_overlay_active(); }
fs::path overlay_dir() { return path_from(io_bridge::vfs_overlay_dir()); }
void hide(std::string_view dir) { io_bridge::vfs_hide(bytes(dir)); }
std::string to_guest(const fs::path& host) { return text(io_bridge::vfs_to_guest(bytes(host.u8string()))); }
std::optional<std::string> guest_path(const fs::path& host) {
	return optional_text(io_bridge::vfs_guest_path(bytes(host.u8string())));
}
std::string cwd() { return text(io_bridge::vfs_cwd()); }
bool set_cwd(std::string_view guest) { return io_bridge::vfs_set_cwd(bytes(guest)); }
void invalidate(const fs::path& dir) { io_bridge::vfs_invalidate(bytes(dir.u8string())); }
void move_overlay(const fs::path& dir) { io_bridge::vfs_move_overlay(bytes(dir.u8string())); }
bool wildcard_match(std::string_view pattern, std::string_view name) {
	return io_bridge::vfs_wildcard_match(bytes(pattern), bytes(name));
}

} // namespace vfs

namespace file {
namespace {

Error legacy_error(int error) {
	switch (error) {
	case EACCES:
	case EPERM: return Error::access_denied;
	case ENOSPC: return Error::disk_full;
	case EMFILE:
	case ENFILE: return Error::too_many_open;
	case EBADF: return Error::invalid_handle;
	case EINVAL: return Error::invalid_parameter;
	default: return Error::other;
	}
}

} // namespace

Opened open(std::string_view name, uint8_t access, Disposition disposition) {
	const auto opened = io_bridge::file_open(bytes(name), access, static_cast<uint8_t>(disposition));
	return {opened.handle, static_cast<Error>(opened.error)};
}

Error close(Handle handle) { return static_cast<Error>(io_bridge::file_close(handle)); }

// Keep the public FILE* entry point for callers that require the host CRT.
// Game streams never use it. The C stream owns a duplicate of the Rust
// file's handle, so position and metadata calls see the same open file.
OpenedStream open_stream(std::string_view name, uint8_t access, Disposition disposition, bool append) {
	uint8_t error;
	auto file = io_bridge::legacy_open(bytes(name), access, static_cast<uint8_t>(disposition), append, error);
	if (error == 0) {
		size_t native;
		error = io_bridge::legacy_clone(*file, native);
		if (error == 0) {
			const bool both = (access & (reading | writing)) == (reading | writing);
			const char* mode = both ? (append ? "a+b" : "r+b") : access & writing ? (append ? "ab" : "wb") : "rb";
#ifdef _WIN32
			const int flags = _O_BINARY | _O_NOINHERIT | (append ? _O_APPEND : 0) | (access & writing ? 0 : _O_RDONLY);
			const int fd = _open_osfhandle(static_cast<intptr_t>(native), flags);
			if (fd < 0) {
				const auto failed = legacy_error(errno);
				CloseHandle(reinterpret_cast<HANDLE>(native));
				return {nullptr, -1, failed};
			}
			std::FILE* stream = _fdopen(fd, mode);
#else
			const int fd = static_cast<int>(native);
			std::FILE* stream = fdopen(fd, mode);
#endif
			if (stream) {
				io_bridge::legacy_register(std::move(file), fd);
				return {stream, fd, Error::none};
			}
			error = static_cast<uint8_t>(legacy_error(errno));
#ifdef _WIN32
			_close(fd);
#else
			::close(fd);
#endif
		}
	}
	return {nullptr, -1, static_cast<Error>(error)};
}

Error close_stream(Handle handle, std::FILE* stream) {
	close(handle);
	return std::fclose(stream) == 0 ? Error::none : legacy_error(errno);
}

Position seek(Handle handle, int64_t offset, Origin origin) {
	const auto position = io_bridge::file_seek(handle, offset, static_cast<uint32_t>(origin));
	return {position.offset, static_cast<Error>(position.error)};
}
Position size(Handle handle) {
	const auto position = io_bridge::file_size(handle);
	return {position.offset, static_cast<Error>(position.error)};
}
Error truncate(Handle handle) { return static_cast<Error>(io_bridge::file_truncate(handle)); }
Attributes attributes(std::string_view name) {
	const auto a = io_bridge::file_attributes(bytes(name));
	return {static_cast<Error>(a.error), a.directory, a.read_only};
}
std::string current_directory() { return vfs::cwd(); }
bool set_current_directory(std::string_view name) { return io_bridge::file_set_current_directory(bytes(name)); }
Error remove(std::string_view name) { return static_cast<Error>(io_bridge::file_remove(bytes(name))); }
Error rename(std::string_view from, std::string_view to) {
	return static_cast<Error>(io_bridge::file_rename(bytes(from), bytes(to)));
}
Error make_directory(std::string_view name) { return static_cast<Error>(io_bridge::file_make_directory(bytes(name))); }
View map(Handle handle, bool writable) {
	uint8_t error;
	auto* data = io_bridge::file_map(handle, writable, error);
	return {data, static_cast<Error>(error)};
}
Error unmap(uint8_t* view) { return static_cast<Error>(io_bridge::file_unmap(view)); }
Found find_first(std::string_view pattern) {
	const auto found = io_bridge::file_find(bytes(pattern));
	if (found.error) return {{}, static_cast<Error>(found.error), {}};
	std::vector<Entry> entries;
	entries.reserve(found.entries.size());
	for (const auto& e : found.entries)
		entries.push_back({text(e.name), e.directory, e.read_only, e.size, e.created, e.accessed, e.written});
	Entry first = std::move(entries.front());
	return {{std::move(entries), 1}, Error::none, std::move(first)};
}
bool find_next(Search& search, Entry& entry) {
	if (search.next == search.entries.size()) return false;
	entry = search.entries[search.next++];
	return true;
}
std::vector<Handle> descriptors() {
	const auto descriptors = io_bridge::file_descriptors();
	return {descriptors.begin(), descriptors.end()};
}

} // namespace file

namespace stream {

Opened open(std::string_view name, const Mode& mode) {
	uint8_t error;
	auto* stream = io_bridge::stream_open(bytes(name), mode.access, static_cast<uint8_t>(mode.disposition), mode.append, mode.text, error);
	if (stream) {
		static std::once_flag once;
		std::call_once(once, [] { host::at_process_exit([] { flush_all(); }); });
	}
	return {stream, static_cast<file::Error>(error)};
}
bool close(Stream* s) { return io_bridge::stream_close(s); }
uint32_t read(Stream& s, uint8_t* to, uint32_t count) { return io_bridge::stream_read(s, to, count); }
uint32_t read_line(Stream& s, uint8_t* to, uint32_t count) { return io_bridge::stream_read_line(s, to, count); }
uint32_t write(Stream& s, const uint8_t* from, uint32_t count) { return io_bridge::stream_write(s, {from, count}); }
int get(Stream& s) { return io_bridge::stream_get(s); }
void unget(Stream& s, uint8_t byte) { io_bridge::stream_unget(s, byte); }
bool put(Stream& s, uint8_t byte) { return io_bridge::stream_put(s, byte); }
bool seek(Stream& s, int64_t offset, int origin) { return io_bridge::stream_seek(s, offset, origin); }
int64_t tell(Stream& s) { return io_bridge::stream_tell(s); }
bool flush(Stream& s) { return io_bridge::stream_flush(s); }
bool flush_all() { return io_bridge::stream_flush_all(); }
int64_t size(Stream& s) { return io_bridge::stream_size(s); }
bool eof(const Stream& s) { return io_bridge::stream_eof(s); }
void clear(Stream& s) { io_bridge::stream_clear(s); }

} // namespace stream

namespace ini {

std::optional<std::string> get(std::string_view file, std::string_view section, std::string_view key) {
	return optional_text(io_bridge::ini_get(bytes(file), bytes(section), bytes(key)));
}
bool set(std::string_view file, std::string_view section, std::string_view key, std::string_view value) {
	return io_bridge::ini_set(bytes(file), bytes(section), bytes(key), bytes(value));
}
void answer(std::string_view section, std::string_view key, std::string value) {
	io_bridge::ini_answer(bytes(section), bytes(key), bytes(value));
}

} // namespace ini

namespace host {
namespace {

// Preserve the identity of the Config referenced by C++ callers.
Config live_config;

io_bridge::Settings settings(const Config& c) {
	rust::Vec<uint8_t> driver;
	for (const auto byte : bytes(c.gpu_driver)) driver.push_back(byte);
	return {
		c.skip_intro, c.fullscreen, c.high_dpi, c.game_width, c.game_height, c.scale,
		c.keep_aspect, c.integer_scale, static_cast<uint8_t>(c.backend), std::move(driver),
		static_cast<uint8_t>(c.present_mode), c.frames_in_flight, c.allow_uncompared_builds,
		c.update_rate, c.window_width, c.window_height,
	};
}

} // namespace

const Config& config() { return live_config; }
bool game_chooses_display() { return io_bridge::config_game_chooses_display(); }
std::string settings_text(const Config& c) { return text(io_bridge::config_text(settings(c))); }

void load_config(const std::string& path) {
	auto c = settings(live_config);
	if (!io_bridge::config_load(bytes(path), c)) std::exit(1);
	live_config = {
		c.skip_intro, c.fullscreen, c.high_dpi, c.game_width, c.game_height, c.scale,
		c.keep_aspect, c.integer_scale, static_cast<PresentBackend>(c.backend), text(c.gpu_driver),
		static_cast<PresentMode>(c.present_mode), c.frames_in_flight, c.allow_uncompared_builds,
		c.update_rate, c.window_width, c.window_height,
	};
}

bool save_remaster_settings(const RemasterSettings& s) {
	live_config.fullscreen = s.fullscreen;
	live_config.scale = s.scale;
	live_config.skip_intro = s.skip_intro;
	return io_bridge::config_save_remaster(s.fullscreen, s.scale, s.skip_intro);
}

void save_window_size(int width, int height) {
	if (width == live_config.window_width && height == live_config.window_height) return;
	if (io_bridge::config_save_window(width, height)) {
		live_config.window_width = width;
		live_config.window_height = height;
	}
}

void move_config_path(const std::string& from_dir, const std::string& to_dir) {
	io_bridge::config_move_path(bytes(from_dir), bytes(to_dir));
}

} // namespace host
} // namespace platform
