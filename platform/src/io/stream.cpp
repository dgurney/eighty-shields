// The platform's streams (platform/stream.h): the host C library's streams
// of the platform's files, with Windows' text mode over their bytes.

#include "platform/host/process.h"
#include "platform/stream.h"
#include "platform/host/rounds.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <set>
#include <string>

namespace platform::stream {

struct Stream {
	std::FILE* f;
	file::Handle handle;
	bool text, writes;
	bool eof = false;
	// Text mode met a Ctrl-Z: it reads nothing more until a seek.
	bool ctrl_z = false;
	// What unget() gave back, the last first.
	std::string pushed;
	// A stream that only reads takes the file's bytes in blocks, which its
	// byte and line reads go through: from `at` to `end` is read from the
	// host stream but not yet by the game.
	std::unique_ptr<uint8_t[]> block;
	uint32_t at = 0, end = 0;
};

namespace {

constexpr int cr = '\r', lf = '\n', ctrl_z = 0x1a;
constexpr uint32_t block_size = 4096;

// The open streams, which flush_all() flushes.
std::mutex g_lock;
std::set<Stream*> g_open;

void flush_at_exit() { flush_all(); }

// The bytes read from the host stream that the game hasn't read yet.
int64_t held(const Stream& s) { return static_cast<int64_t>(s.end - s.at) + static_cast<int64_t>(s.pushed.size()); }

// Whether the block has a byte more, reading the next block if it has none.
bool refill(Stream& s) {
	if (s.at < s.end) return true;
	s.at = s.end = 0;
	s.end = static_cast<uint32_t>(std::fread(s.block.get(), 1, block_size, s.f));
	return s.end != 0;
}

// The file's next byte, or EOF; `peek` leaves it to be read again, and its
// EOF doesn't end the stream.
int byte(Stream& s, bool peek) {
	if (s.block) {
		if (!refill(s)) {
			if (!peek && !std::ferror(s.f)) s.eof = true;
			return EOF;
		}
		return peek ? s.block[s.at] : s.block[s.at++];
	}
	const int b = std::getc(s.f);
	if (peek) {
		if (b != EOF) std::ungetc(b, s.f);
	} else if (b == EOF && !std::ferror(s.f)) {
		s.eof = true;
	}
	return b;
}

// The next byte as text mode reads it. Of a CR it looks at one byte more, for
// the LF that would make the pair a LF.
int text(Stream& s) {
	if (s.ctrl_z) {
		s.eof = true;
		return EOF;
	}
	const int b = byte(s, false);
	if (b == ctrl_z) {
		s.ctrl_z = s.eof = true;
		return EOF;
	}
	if (b != cr) return b;
	if (byte(s, true) != lf) return cr;
	byte(s, false);
	return lf;
}

int next_slowly(Stream& s) {
	if (!s.pushed.empty()) {
		const auto b = static_cast<uint8_t>(s.pushed.back());
		s.pushed.pop_back();
		return b;
	}
	return s.text ? text(s) : byte(s, false);
}

// The next byte as the stream reads it: most come straight from the block.
[[gnu::always_inline]] inline int next(Stream& s) {
	if (s.at < s.end && s.pushed.empty() && !s.ctrl_z) {
		const uint8_t b = s.block[s.at];
		if (!s.text || (b != cr && b != ctrl_z)) {
			++s.at;
			return b;
		}
	}
	return next_slowly(s);
}

bool put_byte(Stream& s, int b) { return std::putc(b, s.f) != EOF; }

// Forgets what the reads held back, as a seek does.
void reset(Stream& s) {
	s.pushed.clear();
	s.at = s.end = 0;
	s.ctrl_z = s.eof = false;
}

} // namespace

Opened open(std::string_view path, const Mode& mode) {
	const file::OpenedStream o = file::open_stream(path, mode.access, mode.disposition, mode.append);
	if (!o.stream) return {nullptr, o.error};
	auto* s = new Stream;
	s->f = o.stream;
	s->handle = o.handle;
	s->text = mode.text;
	s->writes = mode.access & file::writing;
	if (!s->writes) s->block = std::make_unique<uint8_t[]>(block_size);
	// Windows' C runtime cuts the Ctrl-Z off through the handle and reads on
	// from the start.
	if (mode.text && mode.access == (file::reading | file::writing) && std::fseek(s->f, -1, SEEK_END) == 0) {
		const long last = std::ftell(s->f);
		if (std::getc(s->f) == ctrl_z) {
			const file::Position p = file::seek(o.handle, last, file::Origin::begin);
			const file::Error e = p.error != file::Error::none ? p.error : file::truncate(o.handle);
			if (e != file::Error::none) {
				close(s);
				return {nullptr, e};
			}
		}
		std::rewind(s->f);
	}
	{
		std::lock_guard lk(g_lock);
		static std::once_flag once;
		std::call_once(once, [] { platform::host::at_process_exit(flush_at_exit); });
		g_open.insert(s);
	}
	return {s, file::Error::none};
}

bool close(Stream* s) {
	{
		std::lock_guard lk(g_lock);
		g_open.erase(s);
	}
	const bool ok = file::close_stream(s->handle, s->f) == file::Error::none;
	delete s;
	return ok;
}

uint32_t read(Stream& s, uint8_t* to, uint32_t count) {
	uint32_t n = 0;
	while (n < count && !s.pushed.empty()) to[n++] = static_cast<uint8_t>(next(s));
	if (!s.text) {
		const uint32_t from_block = std::min(count - n, s.end - s.at);
		if (from_block) std::memcpy(to + n, s.block.get() + s.at, from_block);
		s.at += from_block;
		n += from_block;
		n += static_cast<uint32_t>(std::fread(to + n, 1, count - n, s.f));
		if (n < count && !std::ferror(s.f)) s.eof = true;
	} else {
		for (int b; n < count && (b = next(s)) != EOF;) to[n++] = static_cast<uint8_t>(b);
	}
	return n;
}

uint32_t write(Stream& s, const uint8_t* from, uint32_t count) {
	platform::host::rounds::effect("stream::write");
	if (!s.text) {
		return static_cast<uint32_t>(std::fwrite(from, 1, count, s.f));
	}
	uint32_t n = 0;
	for (; n < count; ++n)
		if (!put(s, from[n])) break;
	return n;
}

uint32_t read_line(Stream& s, uint8_t* to, uint32_t count) {
	uint32_t n = 0;
	while (n < count) {
		// The block's bytes up to the line's end or a byte that text mode
		// reads otherwise, at once; that byte, and the rest, one at a time.
		if (s.at < s.end && s.pushed.empty() && !s.ctrl_z) {
			const uint8_t* from = s.block.get() + s.at;
			const uint32_t span = std::min(count - n, s.end - s.at);
			uint32_t k = 0;
			while (k < span && from[k] != lf && (!s.text || (from[k] != cr && from[k] != ctrl_z))) ++k;
			const bool line_end = k < span && from[k] == lf;
			k += line_end;
			std::memcpy(to + n, from, k);
			s.at += k;
			n += k;
			if (line_end) break;
			if (k == span) continue;
		}
		const int b = next_slowly(s);
		if (b == EOF) break;
		to[n++] = static_cast<uint8_t>(b);
		if (b == lf) break;
	}
	return n;
}

int get(Stream& s) { return next(s); }

void unget(Stream& s, uint8_t byte) {
	s.pushed.push_back(static_cast<char>(byte));
	s.eof = false;
}

bool put(Stream& s, uint8_t byte) {
	platform::host::rounds::effect("stream::put");
	if (s.text && byte == lf && !put_byte(s, cr)) return false;
	return put_byte(s, byte);
}

bool seek(Stream& s, int64_t offset, int origin) {
	static constexpr int whence[] = {SEEK_SET, SEEK_CUR, SEEK_END};
	s.eof = false;
	// What unget() gave back and the block's unread bytes are before the
	// host stream's position.
	if (origin == 1) offset -= held(s);
	if (std::fseek(s.f, static_cast<long>(offset), whence[origin]) != 0) return false;
	reset(s);
	return true;
}

int64_t tell(Stream& s) {
	const long at = std::ftell(s.f);
	return at < 0 ? -1 : at - held(s);
}

bool flush(Stream& s) { return std::fflush(s.f) == 0; }

bool flush_all() {
	std::lock_guard lk(g_lock);
	bool ok = true;
	for (Stream* s : g_open)
		if (s->writes && !flush(*s)) ok = false;
	return ok;
}

int64_t size(Stream& s) {
	const file::Position p = file::size(s.handle);
	return p.error == file::Error::none ? p.offset : -1;
}

bool eof(const Stream& s) { return s.eof; }

void clear(Stream& s) {
	// The block's bytes stay to be read: they are past the stream's position.
	s.pushed.clear();
	s.ctrl_z = s.eof = false;
	std::clearerr(s.f);
}


} // namespace platform::stream
