// The C runtime's streams on platform::stream. A FILE is a host object of
// its stream and its lock: the game only passes FILE pointers back to these
// functions and never reads into one, so the MSVC 6 layout, its buffer
// counts and its handle numbers are not kept.

#include "civ3/crt/runtime.h"
#include "civ3/crt/scan.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "civ3/guest/platform.h"
#include "platform/stream.h"

#include <mutex>
#include <string_view>

namespace stream = platform::stream;
namespace file = platform::file;

struct civ3::CrtFile {
	stream::Stream* stream;
	// _lock_file's (0x00651194) critical section, which the formatted reads
	// and writes hold.
	std::recursive_mutex lock;
};

namespace {

using civ3::Bytes;
using civ3::CrtFile;

CrtFile& of(civ3::gaddr<CrtFile> at) { return *reinterpret_cast<CrtFile*>(civ3::host_buffer(at.as<void>())); }
stream::Stream& stream_of(civ3::gaddr<CrtFile> at) { return *of(at).stream; }

// What one of the game's modes asks for: text mode without a b, as the game
// never changes _fmode.
stream::Mode parse(std::string_view m) {
	stream::Mode mode{file::reading, file::Disposition::open_existing, false, m.find('b') == m.npos};
	if (m[0] == 'w') mode = {file::writing, file::Disposition::create_empty, false, mode.text};
	else if (m[0] == 'a') mode = {file::writing, file::Disposition::open_or_create, true, mode.text};
	if (m.find('+') != m.npos) mode.access = file::reading | file::writing;
	return mode;
}

} // namespace

civ3::gaddr<civ3::CrtFile> civ3::crt::fopen(gaddr<const char> name, gaddr<const char> mode) {
	const stream::Opened o = stream::open(Bytes(name).str(), parse(Bytes(mode).str()));
	if (!o.stream) return nullptr;
	return civ3::pointer_from_host<CrtFile>(new CrtFile{o.stream, {}});
}

// 0, or EOF where the flush or the close failed. The FILE ends free.
int32_t civ3::crt::fclose(gaddr<CrtFile> at) {
	CrtFile* f = &of(at);
	const bool ok = stream::close(f->stream);
	delete f;
	return ok ? 0 : -1;
}

// size * count bytes, the product wrapping at 32 bits: count where all of
// them are read, else the elements read whole.
uint32_t civ3::crt::fread(gaddr<void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> at) {
	const uint32_t total = size * count;
	if (!total) return 0;
	const uint32_t n = stream::read(stream_of(at), Bytes(buffer).contiguous_data(), total);
	return n == total ? count : n / size;
}

// As fread.
uint32_t civ3::crt::fwrite(gaddr<const void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> at) {
	const uint32_t total = size * count;
	if (!total) return 0;
	const uint32_t n = stream::write(stream_of(at), Bytes(buffer).contiguous_data(), total);
	return n == total ? count : n / size;
}

// 0, or -1 for a position before the start. The end of the file is over
// whatever the result. The game's origins are SEEK_SET, SEEK_CUR and
// SEEK_END, constants of its calls.
int32_t civ3::crt::fseek(gaddr<CrtFile> at, int32_t offset, int32_t origin) {
	return stream::seek(stream_of(at), offset, origin) ? 0 : -1;
}

// The position, or -1.
int32_t civ3::crt::ftell(gaddr<CrtFile> at) { return static_cast<int32_t>(stream::tell(stream_of(at))); }

// To the start, with the end of the file and a failure over.
void civ3::crt::rewind(gaddr<CrtFile> at) {
	stream::Stream& s = stream_of(at);
	stream::seek(s, 0, 0);
	stream::clear(s);
}

// Up to n - 1 bytes, through a LF, which it keeps, and a NUL after them: the
// buffer, or null where the stream ends or fails before a byte, which leaves
// the buffer as it was. The game's n are 0x104 and 0x1ff.
civ3::gaddr<char> civ3::crt::fgets(gaddr<char> buffer, int32_t n, gaddr<CrtFile> at) {
	const uint32_t got = stream::read_line(stream_of(at), Bytes(buffer).contiguous_data(), static_cast<uint32_t>(n) - 1);
	if (!got) return 0;
	Bytes(buffer).at<uint8_t>(got) = 0;
	return buffer;
}

// 0, or EOF where the flush failed. A null stream flushes every stream open
// for writing, and gives EOF where one failed.
int32_t civ3::crt::fflush(gaddr<CrtFile> at) {
	if (!at) return stream::flush_all() ? 0 : -1;
	return stream::flush(stream_of(at)) ? 0 : -1;
}

// _lock_file (0x00651194) and _unlock_file (0x006511e6).
void civ3::crt::lock_stream(gaddr<CrtFile> at) { of(at).lock.lock(); }
void civ3::crt::unlock_stream(gaddr<CrtFile> at) { of(at).lock.unlock(); }

bool civ3::crt::put_byte(gaddr<CrtFile> at, uint8_t byte) { return stream::put(stream_of(at), byte); }

bool civ3::crt::put_text(gaddr<CrtFile> at, std::string_view text) {
	for (const char ch : text)
		if (!put_byte(at, static_cast<uint8_t>(ch))) return false;
	return true;
}

bool civ3::crt::at_eof(gaddr<CrtFile> at) { return stream::eof(stream_of(at)); }

uint32_t civ3::crt::file_length(gaddr<CrtFile> at) { return static_cast<uint32_t>(stream::size(stream_of(at))); }

int32_t civ3::crt::scan::Stream::get() {
	const int b = stream::get(stream_of(file));
	return b < 0 ? end : b;
}

void civ3::crt::scan::Stream::unget(int32_t byte) {
	if (byte != end) stream::unget(stream_of(file), static_cast<uint8_t>(byte));
}
