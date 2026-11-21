// The platform's streams (platform/stream.h): the host C library's streams
// of the platform's files, with Windows' text mode over their bytes.

#include "platform/stream.h"
#include "platform/host/rounds.h"

#include "rc/guest.h"
#include "rc/runtime.h"

#include <cstdio>
#include <mutex>
#include <set>
#include <string>

namespace platform::stream {

struct Stream {
	std::FILE* f;
	file::Handle handle;
	bool text, writes;
	bool eof = false, failed = false;
	// Text mode met a Ctrl-Z: it reads nothing more until a seek.
	bool ctrl_z = false;
	// What unget() gave back, the last first.
	std::string pushed;
};

namespace {

constexpr int cr = '\r', lf = '\n', ctrl_z = 0x1a;

// The open streams, which flush_all() flushes.
std::mutex g_lock;
std::set<Stream*> g_open;

void flush_at_exit() { flush_all(); }

// The file's next byte.
int raw(Stream& s) {
	const int b = std::getc(s.f);
	if (b == EOF) (std::ferror(s.f) ? s.failed : s.eof) = true;
	return b;
}

// The next byte as text mode reads it. Of a CR it reads one byte more, for
// the LF that would make the pair a LF, and puts back any other.
int text(Stream& s) {
	if (s.ctrl_z) {
		s.eof = true;
		return EOF;
	}
	const int b = raw(s);
	if (b == ctrl_z) {
		s.ctrl_z = s.eof = true;
		return EOF;
	}
	if (b != cr) return b;
	const int next = std::getc(s.f);
	if (next == lf) return lf;
	if (next != EOF) std::ungetc(next, s.f);
	else if (std::ferror(s.f)) s.failed = true;
	return cr;
}

int next(Stream& s) {
	if (!s.pushed.empty()) {
		const auto b = static_cast<uint8_t>(s.pushed.back());
		s.pushed.pop_back();
		return b;
	}
	return s.text ? text(s) : raw(s);
}

bool put_byte(Stream& s, int b) {
	if (std::putc(b, s.f) != EOF) return true;
	s.failed = true;
	return false;
}

// Forgets what the reads held back, as a seek does.
void reset(Stream& s) {
	s.pushed.clear();
	s.ctrl_z = s.eof = false;
}

} // namespace

Opened open(rc::Cpu& c, uint32_t path, const Mode& mode) {
	const file::OpenedStream o = file::open_stream(c, path, mode.access, mode.disposition, mode.append);
	if (!o.stream) return {nullptr, o.error};
	auto* s = new Stream;
	s->f = o.stream;
	s->handle = o.handle;
	s->text = mode.text;
	s->writes = mode.access & file::writing;
	// Windows' C runtime cuts the Ctrl-Z off through the handle and reads on
	// from the start.
	if (mode.text && mode.access == (file::reading | file::writing) && std::fseek(s->f, -1, SEEK_END) == 0) {
		const long last = std::ftell(s->f);
		if (std::getc(s->f) == ctrl_z) {
			const file::Position p = file::seek(c, o.handle, last, file::Origin::begin);
			const file::Error e = p.error != file::Error::none ? p.error : file::truncate(c, o.handle);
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
		std::call_once(once, [] { rc::at_process_exit(flush_at_exit); });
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

uint32_t read(rc::Cpu& c, Stream& s, uint32_t buffer, uint32_t count) {
	uint8_t* const to = c.mem + buffer;
	uint32_t n = 0;
	while (n < count && !s.pushed.empty()) to[n++] = static_cast<uint8_t>(next(s));
	if (!s.text) {
		n += static_cast<uint32_t>(std::fread(to + n, 1, count - n, s.f));
		if (n < count) (std::ferror(s.f) ? s.failed : s.eof) = true;
	} else {
		for (int b; n < count && (b = next(s)) != EOF;) to[n++] = static_cast<uint8_t>(b);
	}
	RC_AUDIT_WRITE(buffer, n);
	return n;
}

uint32_t write(rc::Cpu& c, Stream& s, uint32_t buffer, uint32_t count) {
	platform::host::rounds::effect("stream::write");
	RC_AUDIT_HOST_READ(buffer, count);
	const uint8_t* const from = c.mem + buffer;
	if (!s.text) {
		const auto n = static_cast<uint32_t>(std::fwrite(from, 1, count, s.f));
		if (n < count) s.failed = true;
		return n;
	}
	uint32_t n = 0;
	for (; n < count; ++n)
		if (!put(s, from[n])) break;
	return n;
}

uint32_t read_line(rc::Cpu& c, Stream& s, uint32_t buffer, uint32_t count) {
	uint8_t* const to = c.mem + buffer;
	uint32_t n = 0;
	for (int b; n < count && (b = next(s)) != EOF;) {
		to[n++] = static_cast<uint8_t>(b);
		if (b == lf) break;
	}
	RC_AUDIT_WRITE(buffer, n);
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
	// What unget() gave back is before the file's position.
	if (origin == 1) offset -= static_cast<int64_t>(s.pushed.size());
	if (std::fseek(s.f, static_cast<long>(offset), whence[origin]) != 0) return false;
	reset(s);
	return true;
}

int64_t tell(Stream& s) {
	const long at = std::ftell(s.f);
	return at < 0 ? -1 : at - static_cast<int64_t>(s.pushed.size());
}

bool flush(Stream& s) {
	if (std::fflush(s.f) == 0) return true;
	s.failed = true;
	return false;
}

bool flush_all() {
	std::lock_guard lk(g_lock);
	bool ok = true;
	for (Stream* s : g_open)
		if (s->writes && !flush(*s)) ok = false;
	return ok;
}

int64_t size(rc::Cpu& c, Stream& s) {
	const file::Position p = file::size(c, s.handle);
	return p.error == file::Error::none ? p.offset : -1;
}

bool eof(const Stream& s) { return s.eof; }
bool error(const Stream& s) { return s.failed; }

void clear(Stream& s) {
	reset(s);
	s.failed = false;
	std::clearerr(s.f);
}

#ifdef CIV3_SHADOW
std::string describe() {
	std::lock_guard lk(g_lock);
	std::string out;
	for (Stream* s : g_open) {
		char b[128];
		std::snprintf(b, sizeof b, "stream %08x at %lld%s%s%s pushed", s->handle, static_cast<long long>(tell(*s)),
		              s->eof ? " eof" : "", s->failed ? " failed" : "", s->ctrl_z ? " ctrl-z" : "");
		out += b;
		for (const char p : s->pushed) {
			std::snprintf(b, sizeof b, " %02x", static_cast<uint8_t>(p));
			out += b;
		}
		out += "\n";
	}
	return out;
}
#endif

} // namespace platform::stream
