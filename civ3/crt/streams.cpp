// The C runtime's streams (MSVC 6, multithreaded) on the platform's
// (platform/stream.h): the host C library's buffered files, in Windows' text
// mode where the original's are.
//
// A FILE stays in guest memory as the game's handle on its stream. The
// game reads two of its fields: _flag's _IOEOF
// (feof: map_music_custom, high_scores_read and the text reader) and _file,
// which it gives to _filelength (0x00493300, 0x00493480, 0x004935b0). _file
// is the stream's handle here, from `handle_base` on, past the original's
// handles, which _isatty takes for no device. _cnt stays 0, so printf's and
// scanf's formatting call _flsbuf, _filbuf and _ungetc_lk for each byte.
// Nothing sets errno, which the game never reads (it never calls _errno).
//
// The game's modes are the literals of its fopen calls, "rb", "wb", "r",
// "rt", "a" and "a+", and its one stream that both reads and writes
// (0x0047aea0's "a+") is only written: so the original's failures of a read
// after a write without a seek, and the reverse, are not kept. Nor is its
// failed seek's loss of what its buffer held.

#include "platform/sync.h"
#include "civ3/crt/runtime.h"
#include "civ3/crt/scan.h"
#include "civ3/guest/stdio.h"
#include "civ3/guest/override.h"
#include "civ3/guest/bytes.h"
#include "platform/stream.h"

#include <cstdio>
#include <mutex>
#include <string_view>
#include <vector>

namespace stream = platform::stream;
namespace file = platform::file;

namespace {

using civ3::Bytes;
using civ3::CrtFile;
CIV3_GLOBAL(stdin_buffer, _bufin, uint8_t[0x1000]);
CIV3_GLOBAL_INIT(standard_files, _iob, civ3::embed<CrtFile>[20],
                 {{{civ3::global_ptr<&stdin_buffer>(), 0, civ3::global_ptr<&stdin_buffer>(), 0x101, 0, 0, 0x1000, 0}},
                  {{nullptr, 0, nullptr, 2, 1, 0, 0, 0}},
                  {{nullptr, 0, nullptr, 2, 2, 0, 0, 0}}});

constexpr uint32_t eof = 0xFFFFFFFFu;
// The original's handles end at _NHANDLE_.
constexpr uint32_t handle_base = 0x800;
constexpr uint32_t file_size = sizeof(civ3::CrtFileLayout);

// The streams open, by their handle less handle_base: the FILE of each, 0
// for a free slot.
struct Slot {
	civ3::gaddr<civ3::CrtFile> file;
	stream::Stream* s;
};
std::mutex g_lock;
std::vector<Slot> g_slots;

// The platform's stream of a FILE, or null for one that is not open here: a
// string's, or one that was closed.
stream::Stream* of(const rc::Cpu&, CrtFile at) {
	const uint32_t i = at.file() - handle_base;
	std::lock_guard lk(g_lock);
	return i < g_slots.size() && civ3::same_place(g_slots[i].file, at) ? g_slots[i].s : nullptr;
}
stream::Stream* of(const rc::Cpu& c, civ3::gaddr<CrtFile> at) { return of(c, CrtFile(c, at)); }

// The FILE's end of the file and failure, as its stream has them.
void mirror(CrtFile f, const stream::Stream& s) {
	uint32_t flag = f.flag() & ~(CrtFile::eof | CrtFile::error);
	if (stream::eof(s)) flag |= CrtFile::eof;
	if (stream::error(s)) flag |= CrtFile::error;
	f.flag() = flag;
}

// What one of the game's modes asks for: text mode without a b, as the game
// never changes _fmode.
struct Parsed {
	stream::Mode mode;
	uint32_t flag;
};
Parsed parse(std::string_view m) {
	Parsed p{{file::reading, file::Disposition::open_existing, false, m.find('b') == m.npos}, CrtFile::read};
	if (m[0] == 'w') {
		p.mode = {file::writing, file::Disposition::create_always, false, p.mode.text};
		p.flag = CrtFile::write;
	} else if (m[0] == 'a') {
		p.mode = {file::writing, file::Disposition::open_always, true, p.mode.text};
		p.flag = CrtFile::write;
	}
	if (m.find('+') != m.npos) {
		p.mode.access = file::reading | file::writing;
		p.flag = CrtFile::update;
	}
	return p;
}

} // namespace

// The host's opened stream, with a guest FILE for remaining guest readers,
// and the CRITICAL_SECTION after it that the original's FILE (_FILEX) has,
// which lock_stream takes.
civ3::gaddr<civ3::CrtFile> civ3::crt::fopen(rc::Cpu& c, gaddr<const char> name, gaddr<const char> mode) {
	const Parsed parsed = parse(Bytes(c, mode).str());
	const stream::Opened o = stream::open(c, civ3::to_platform(name), parsed.mode);
	if (!o.stream) return nullptr;
	const gaddr<CrtFile> at = civ3::direct<operator_new>(c, file_size + 24).as<CrtFile>();
	if (!at) {
		stream::close(o.stream);
		return nullptr;
	}
	platform::sync::initialize(c, civ3::to_platform(at.as<uint8_t>() + file_size));
	{
		uint32_t i;
		{
			std::lock_guard lk(g_lock);
			i = 0;
			while (i < g_slots.size() && g_slots[i].file) ++i;
			if (i == g_slots.size()) g_slots.emplace_back();
			g_slots[i] = {at, o.stream};
		}
		const CrtFile f(c, at);
		f.next() = nullptr;
		f.cnt() = 0;
		f.base() = nullptr;
		f.charbuf() = 0;
		f.bufsiz() = 0;
		f.tmpfname() = 0;
		f.file() = handle_base + i;
		f.flag() = parsed.flag;
	}
	return at;
}

// 0, or EOF where the flush or the close failed, or for a stream not open.
// Any stream ends free.
int32_t civ3::crt::fclose(rc::Cpu& c, gaddr<CrtFile> at) {
	const CrtFile f = CrtFile(c, at);
	stream::Stream* s = of(c, at);
	f.flag() = 0;
	if (!s) return -1;
	{
		std::lock_guard lk(g_lock);
		g_slots[f.file() - handle_base].file = nullptr;
	}
	const bool ok = stream::close(s);
	platform::sync::destroy(c, civ3::to_platform(at.as<uint8_t>() + file_size));
	civ3::direct<operator_delete>(c, at);
	return ok ? 0 : -1;
}

// size * count bytes, the product wrapping at 32 bits: count where all of
// them are read, else the elements read whole.
uint32_t civ3::crt::fread(rc::Cpu& c, gaddr<void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> at) {
	const uint32_t total = size * count;
	stream::Stream* s = of(c, at);
	if (!total || !s) return 0;
	const uint32_t n = stream::read(c, *s, civ3::to_platform(buffer), total);
	mirror(CrtFile(c, at), *s);
	return n == total ? count : n / size;
}

// As fread.
uint32_t civ3::crt::fwrite(rc::Cpu& c, gaddr<const void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> at) {
	const uint32_t total = size * count;
	stream::Stream* s = of(c, at);
	if (!total || !s) return 0;
	const uint32_t n = stream::write(c, *s, civ3::to_platform(buffer), total);
	mirror(CrtFile(c, at), *s);
	return n == total ? count : n / size;
}

// 0, or -1 for a stream not open or a position before the start. The end of
// the file is over whatever the result. The game's origins are SEEK_SET,
// SEEK_CUR and SEEK_END, constants of its calls.
int32_t civ3::crt::fseek(rc::Cpu& c, gaddr<CrtFile> at, int32_t offset, int32_t origin) {
	stream::Stream* s = of(c, at);
	if (!s) return -1;
	const bool ok = stream::seek(*s, offset, origin);
	mirror(CrtFile(c, at), *s);
	return ok ? 0 : -1;
}

// The position, or -1.
int32_t civ3::crt::ftell(rc::Cpu& c, gaddr<CrtFile> at) {
	stream::Stream* s = of(c, at);
	return s ? static_cast<int32_t>(stream::tell(*s)) : -1;
}

// To the start, with the end of the file and a failure over.
void civ3::crt::rewind(rc::Cpu& c, gaddr<CrtFile> at) {
	stream::Stream* s = of(c, at);
	if (!s) return;
	stream::seek(*s, 0, 0);
	stream::clear(*s);
	mirror(CrtFile(c, at), *s);
}

// Up to n - 1 bytes, through a LF, which it keeps, and a NUL after them: the
// buffer, or null where the stream ends or fails before a byte, which leaves
// the buffer as it was. The game's n are 0x104 and 0x1ff.
civ3::gaddr<char> civ3::crt::fgets(rc::Cpu& c, gaddr<char> buffer, int32_t n, gaddr<CrtFile> at) {
	stream::Stream* s = of(c, at);
	if (!s) return 0;
	const uint32_t got = stream::read_line(c, *s, civ3::to_platform(buffer), static_cast<uint32_t>(n) - 1);
	mirror(CrtFile(c, at), *s);
	if (!got) return 0;
	Bytes(c, buffer).at<uint8_t>(got) = 0;
	return buffer;
}

// 0, or EOF where the flush failed. A null stream flushes every stream open
// for writing, and gives EOF where one failed.
int32_t civ3::crt::fflush(rc::Cpu& c, gaddr<CrtFile> at) {
	if (!at) return stream::flush_all() ? 0 : -1;
	stream::Stream* s = of(c, at);
	if (!s) return 0;
	const bool ok = stream::flush(*s);
	mirror(CrtFile(c, at), *s);
	return ok ? 0 : -1;
}

// The lock that fprintf and fscanf take around their work (_lock_file and
// _unlock_file, 0x00651194 and 0x006511e6): of one of _iob's twenty streams
// the runtime's lock of it (_lock's 0x1c on, civ3/crt/host.cpp), of another
// the CRITICAL_SECTION after its FILE, here the platform's lock. It decides
// nothing in the game, where no other thread uses the game's streams; the
// hand-written callers take it where the originals do, as the platform's
// locks are calls that the tester's call log compares (as the network
// layer's, civ3/net/layer.cpp).
namespace {
bool in_iob(const rc::Cpu& c, civ3::gaddr<CrtFile> at) {
	const civ3::gaddr<civ3::CrtFile> base = standard_files(c).ptr();
	return at >= base && at <= base.plus(19);
}
} // namespace
void civ3::crt::lock_stream(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> at) {
	if (in_iob(c, at)) civ3::direct_at<_lock>(c, depth, 0x1c + at.elements_since(standard_files(c).ptr()));
	else civ3::platform_at<platform::sync::enter>(c, depth, civ3::to_platform(at.as<uint8_t>() + file_size));
}
void civ3::crt::unlock_stream(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> at) {
	if (in_iob(c, at)) civ3::direct_at<_unlock>(c, depth, 0x1c + at.elements_since(standard_files(c).ptr()));
	else civ3::platform_at<platform::sync::leave>(c, depth, civ3::to_platform(at.as<uint8_t>() + file_size));
}

// fprintf's output of a text, each byte as its putc writes it (the buffer's
// next byte, else _flsbuf), the char sign-extended as _output passes it, up
// to the first that fails: false where one did.
bool civ3::crt::put_text(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> at, std::string_view text) {
	const CrtFile f = CrtFile(c, at);
	for (const char ch : text) {
		f.cnt() -= 1;
		if (f.cnt() >= 0) {
			const gaddr<uint8_t> p = f.next();
			deref(c, p) = static_cast<uint8_t>(ch);
			f.next() = p + 1;
		} else if (civ3::direct_at<_flsbuf>(c, depth, static_cast<uint32_t>(static_cast<int32_t>(ch)), f) ==
		           eof) {
			return false;
		}
	}
	return true;
}

CIV3_ADAPTER(fopen, civ3::crt::fopen);
CIV3_ADAPTER(fclose, civ3::crt::fclose);
CIV3_ADAPTER(fread, civ3::crt::fread);
CIV3_ADAPTER(fwrite, civ3::crt::fwrite);
CIV3_ADAPTER(fseek, civ3::crt::fseek);
CIV3_ADAPTER(ftell, civ3::crt::ftell);
CIV3_ADAPTER(rewind, civ3::crt::rewind);
CIV3_ADAPTER(fgets, civ3::crt::fgets);
CIV3_ADAPTER(fflush, civ3::crt::fflush);

// _filbuf(stream), which getc calls once the buffer is empty: the next byte,
// or EOF where the stream ends or fails, or is sscanf's string at its end.
uint32_t civ3::crt::_filbuf(rc::Cpu& c, CrtFile f) {
	stream::Stream* s = of(c, f);
	if (!s) return eof;
	f.cnt() = 0;
	const int b = stream::get(*s);
	mirror(f, *s);
	return b < 0 ? eof : static_cast<uint32_t>(b);
}

// _flsbuf(ch, stream), which putc calls once the buffer is full: the byte
// written, or EOF with _IOERR where the write fails, or for _snprintf's
// string, which has no more room. stdout and stderr, which printf writes to
// (the game's one call, 0x004971c0, on GameSpy's failure, whose result it
// drops), write to the host's.
uint32_t civ3::crt::_flsbuf(rc::Cpu& c, uint32_t ch, CrtFile f) {
	if (stream::Stream* s = of(c, f)) {
		f.cnt() = 0;
		const bool ok = stream::put(*s, static_cast<uint8_t>(ch));
		mirror(f, *s);
		return ok ? ch & 0xff : eof;
	}
	const bool is_stdout = f == standard_files(c)[1];
	if ((is_stdout || f == standard_files(c)[2]) &&
	    std::fputc(static_cast<int>(ch & 0xff), is_stdout ? stdout : stderr) != EOF)
		return ch & 0xff;
	f.flag() = f.flag() | CrtFile::error;
	return eof;
}

// _ungetc_lk(ch, stream), which scanf's formatting calls with the byte it
// read last, short of the end: the byte, which the next read gives back.
// sscanf's string steps back over it.
uint32_t civ3::crt::_ungetc_lk(rc::Cpu& c, uint32_t ch, CrtFile f) {
	if (stream::Stream* s = of(c, f)) {
		stream::unget(*s, static_cast<uint8_t>(ch));
		mirror(f, *s);
	} else {
		f.next() = f.next().get() - 1;
		f.cnt() = f.cnt() + 1;
		f.flag() = (f.flag() & ~CrtFile::eof) | CrtFile::read;
	}
	return ch & 0xff;
}

// _filelength(handle), which the game calls with the _file of a stream it
// opened: the size of its file, without what the stream has not written to
// it yet, or -1.
uint32_t civ3::crt::_filelength(rc::Cpu& c, uint32_t handle) {
	stream::Stream* s;
	{
		std::lock_guard lk(g_lock);
		s = g_slots[handle - handle_base].s;
	}
	return static_cast<uint32_t>(stream::size(c, *s));
}

CIV3_ADAPTER(_filbuf, civ3::crt::_filbuf);
CIV3_ADAPTER(_flsbuf, civ3::crt::_flsbuf);
CIV3_ADAPTER(_ungetc_lk, civ3::crt::_ungetc_lk);
CIV3_ADAPTER(_filelength, civ3::crt::_filelength);

bool civ3::crt::at_eof(const rc::Cpu& c, gaddr<CrtFile> stream) {
	return (CrtFile(c, stream).flag() & CrtFile::eof) != 0;
}

uint32_t civ3::crt::file_length(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> stream) {
	return direct_at<_filelength>(c, depth, CrtFile(c, stream).file().get());
}

int32_t civ3::crt::scan::Stream::get() {
	const CrtFile stream = CrtFile(c, file);
	stream.cnt() -= 1;
	if (stream.cnt() >= 0) {
		const gaddr<uint8_t> at = stream.next();
		stream.next() = at + 1;
		return deref(c, at);
	}
	return static_cast<int32_t>(direct_at<_filbuf>(c, depth, stream));
}

void civ3::crt::scan::Stream::unget(int32_t byte) {
	if (byte != end) direct_at<_ungetc_lk>(c, depth, static_cast<uint32_t>(byte), CrtFile(c, file));
}
