// Checks of the platform's streams (platform/src/stream.cpp): Windows' text
// mode over the host's binary streams, and the opening, positions and ends
// of the C runtime's streams. Run with `ctest --test-dir build`.

#include "check.h"
#include "platform/stream.h"
#include "platform/vfs.h"
#include "rc/runtime.h"

#ifdef _WIN32
#include <random>
#else
#include <unistd.h>
#endif

#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace fs = std::filesystem;
namespace file = platform::file;
namespace stream = platform::stream;

static uint32_t g_strings;

// Copies a guest path into guest memory.
static uint32_t gstr(std::string_view s) {
	const uint32_t at = g_strings;
	std::memcpy(rc::gptr<char>(at), s.data(), s.size());
	rc::gptr<char>(at)[s.size()] = 0;
	g_strings += static_cast<uint32_t>(s.size()) + 1;
	return at;
}

static std::string contents(const fs::path& p) {
	std::ifstream in(p, std::ios::binary);
	std::stringstream ss;
	ss << in.rdbuf();
	return ss.str();
}

static void put(const fs::path& p, std::string_view bytes) {
	std::ofstream(p, std::ios::binary).write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
}

static stream::Mode reading(bool text) { return {file::reading, file::Disposition::open_existing, false, text}; }

int main() {
	rc::memory_init();
	rc::attach_thread(0x10000, "main");
	rc::Cpu& c = rc::current_thread()->cpu;
	g_strings = rc::vm_reserve(0, 0x10000, "test");
	rc::vm_commit(g_strings, 0x10000);
	const uint32_t buf = g_strings + 0x8000;
	const auto text_at = [&](uint32_t n) { return std::string(rc::gptr<char>(buf), n); };

#ifdef _WIN32
	const fs::path root = fs::temp_directory_path() / ("platform_stream_test." + std::to_string(std::random_device{}()));
	fs::create_directories(root);
#else
	char tmpl[] = "/tmp/platform_stream_test.XXXXXX";
	const fs::path root = mkdtemp(tmpl);
#endif
	const fs::path install = root / "install" / "Conquests", overlay = root / "overlay" / "Conquests";
	fs::create_directories(install);
	fs::create_directories(root / "overlay");
	platform::vfs::init(root / "install", "C:\\Civ3\\Conquests");
	platform::vfs::set_overlay(root / "overlay");

	// Text mode: CR LF reads as LF, a CR before anything else or at the end
	// as CR, and a Ctrl-Z ends what is read, until a seek.
	put(install / "a.txt", std::string("one\r\ntwo\r\rthree\rx\r\n\r\nlast\x1atail\r", 31));
	stream::Opened o = stream::open(c, gstr("a.txt"), reading(true));
	CHECK(o.stream && o.error == file::Error::none);
	stream::Stream& s = *o.stream;
	CHECK(stream::read_line(c, s, buf, 100) == 4 && text_at(4) == "one\n");
	CHECK(stream::read_line(c, s, buf, 100) == 13 && text_at(13) == "two\r\rthree\rx\n");
	CHECK(stream::read_line(c, s, buf, 100) == 1 && text_at(1) == "\n");
	CHECK(!stream::eof(s));
	CHECK(stream::read_line(c, s, buf, 100) == 4 && text_at(4) == "last");
	CHECK(stream::eof(s) && !stream::error(s));
	CHECK(stream::get(s) == -1 && stream::read_line(c, s, buf, 100) == 0);
	// A seek ends the Ctrl-Z's end: from it on, the tail, and a CR at the end.
	CHECK(stream::seek(s, 25, 0) && !stream::eof(s));
	CHECK(stream::read(c, s, buf, 100) == 0);
	CHECK(stream::seek(s, 26, 0));
	CHECK(stream::read(c, s, buf, 100) == 5 && text_at(5) == "tail\r" && stream::eof(s));
	// A line no longer than the count, which a CR LF counts once in.
	CHECK(stream::seek(s, 0, 0));
	CHECK(stream::read_line(c, s, buf, 3) == 3 && text_at(3) == "one");
	CHECK(stream::read_line(c, s, buf, 3) == 1 && text_at(1) == "\n");
	CHECK(stream::tell(s) == 5);
	// What unget gives back comes first, before the file's position.
	CHECK(stream::get(s) == 't');
	stream::unget(s, 't');
	CHECK(stream::tell(s) == 5);
	CHECK(stream::get(s) == 't' && stream::get(s) == 'w');
	CHECK(stream::close(o.stream));

	// Binary mode is the file's bytes.
	o = stream::open(c, gstr("A.TXT"), reading(false));
	CHECK(o.stream);
	CHECK(stream::read(c, *o.stream, buf, 100) == 31 && text_at(5) == "one\r\n" && stream::eof(*o.stream));
	CHECK(stream::seek(*o.stream, -4, 2) && stream::tell(*o.stream) == 27 && !stream::eof(*o.stream));
	CHECK(!stream::seek(*o.stream, -40, 1) && stream::tell(*o.stream) == 27);
	CHECK(stream::size(c, *o.stream) == 31);
	// Not opened for writing.
	CHECK(!stream::put(*o.stream, 'x') && stream::error(*o.stream));
	stream::clear(*o.stream);
	CHECK(!stream::error(*o.stream));
	CHECK(stream::close(o.stream));
	CHECK(stream::open(c, gstr("none.txt"), reading(true)).error == file::Error::not_found);

	// Writing in text mode makes each LF a CR LF, into the overlay.
	o = stream::open(c, gstr("w.txt"), {file::writing, file::Disposition::create_always, false, true});
	CHECK(o.stream);
	std::memcpy(rc::gptr<char>(buf), "a\nb\n", 4);
	CHECK(stream::write(c, *o.stream, buf, 4) == 4);
	CHECK(stream::put(*o.stream, '\n'));
	CHECK(stream::close(o.stream));
	CHECK(contents(overlay / "w.txt") == "a\r\nb\r\n\r\n");
	CHECK(!fs::exists(install / "w.txt"));

	// Appending, and a text stream that also reads cuts a Ctrl-Z that ends
	// the file off.
	put(install / "log.txt", "old\r\n\x1a");
	o = stream::open(c, gstr("log.txt"), {file::reading | file::writing, file::Disposition::open_always, true, true});
	CHECK(o.stream);
	std::memcpy(rc::gptr<char>(buf), "new\n", 4);
	CHECK(stream::write(c, *o.stream, buf, 4) == 4);
	CHECK(stream::close(o.stream));
	CHECK(contents(overlay / "log.txt") == "old\r\nnew\r\n");
	CHECK(contents(install / "log.txt") == "old\r\n\x1a");
	// A binary one keeps it.
	put(install / "log.bin", "old\x1a");
	o = stream::open(c, gstr("log.bin"), {file::writing, file::Disposition::open_always, true, false});
	CHECK(o.stream);
	CHECK(stream::put(*o.stream, '!'));
	// flush_all writes what a stream holds, without closing it.
	CHECK(stream::flush_all());
	CHECK(contents(overlay / "log.bin") == "old\x1a!");
	CHECK(stream::close(o.stream));

	fs::remove_all(root);
	if (!g_fail) std::printf("platform stream_test: ok\n");
	return g_fail ? EXIT_FAILURE : EXIT_SUCCESS;
}
