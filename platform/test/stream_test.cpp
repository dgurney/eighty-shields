// Checks of the platform's streams (platform/src/io/stream.cpp): Windows' text
// mode over the host's binary streams, and the opening, positions and ends
// of the C runtime's streams. Run with `ctest --test-dir build`.

#include "check.h"
#include "platform/stream.h"
#include "platform/vfs.h"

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
	uint8_t buf[100];
	const auto text_at = [&](uint32_t n) { return std::string(reinterpret_cast<const char*>(buf), n); };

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
	stream::Opened o = stream::open("a.txt", reading(true));
	CHECK(o.stream && o.error == file::Error::none);
	stream::Stream& s = *o.stream;
	CHECK(stream::read_line(s, buf, 100) == 4 && text_at(4) == "one\n");
	CHECK(stream::read_line(s, buf, 100) == 13 && text_at(13) == "two\r\rthree\rx\n");
	CHECK(stream::read_line(s, buf, 100) == 1 && text_at(1) == "\n");
	CHECK(!stream::eof(s));
	CHECK(stream::read_line(s, buf, 100) == 4 && text_at(4) == "last");
	CHECK(stream::eof(s));
	CHECK(stream::get(s) == -1 && stream::read_line(s, buf, 100) == 0);
	// A seek ends the Ctrl-Z's end: from it on, the tail, and a CR at the end.
	CHECK(stream::seek(s, 25, 0) && !stream::eof(s));
	CHECK(stream::read(s, buf, 100) == 0);
	CHECK(stream::seek(s, 26, 0));
	CHECK(stream::read(s, buf, 100) == 5 && text_at(5) == "tail\r" && stream::eof(s));
	// A line no longer than the count, which a CR LF counts once in.
	CHECK(stream::seek(s, 0, 0));
	CHECK(stream::read_line(s, buf, 3) == 3 && text_at(3) == "one");
	CHECK(stream::read_line(s, buf, 3) == 1 && text_at(1) == "\n");
	CHECK(stream::tell(s) == 5);
	// What unget gives back comes first, before the file's position.
	CHECK(stream::get(s) == 't');
	stream::unget(s, 't');
	CHECK(stream::tell(s) == 5);
	CHECK(stream::get(s) == 't' && stream::get(s) == 'w');
	CHECK(stream::close(o.stream));

	// Text mode across the host's buffer refills: CR LF pairs and lone CRs at
	// every offset, read a byte at a time, by lines and in blocks, with a byte
	// given back between reads.
	{
		std::string raw, want;
		for (int i = 0; raw.size() < 70000; ++i) {
			const std::string word(static_cast<size_t>(i % 7), static_cast<char>('a' + i % 26));
			raw += word + (i % 3 ? "\r\n" : "\r");
			want += word + (i % 3 ? "\n" : "\r");
		}
		put(install / "long.txt", raw);
		for (int how = 0; how < 3; ++how) {
			o = stream::open("long.txt", reading(true));
			CHECK(o.stream);
			std::string got;
			for (uint32_t n = 1;; n = n % 97 + 1) {
				if (how == 0) {
					const int b = stream::get(*o.stream);
					if (b < 0) break;
					got += static_cast<char>(b);
					if (got.size() % 5 == 0) {
						stream::unget(*o.stream, static_cast<uint8_t>(b));
						CHECK(stream::get(*o.stream) == b);
					}
					continue;
				}
				const uint32_t k = how == 1 ? stream::read_line(*o.stream, buf, n) : stream::read(*o.stream, buf, n);
				if (!k) break;
				got += text_at(k);
			}
			CHECK(got == want && stream::eof(*o.stream));
			CHECK(stream::close(o.stream));
		}
		// Binary bytes and blocks mixed, the position after each, and seeks
		// from the position over bytes read ahead.
		o = stream::open("long.txt", reading(false));
		CHECK(o.stream);
		std::string got;
		for (uint32_t n = 1; got.size() < raw.size(); n = n * 7 % 5003 + 1) {
			if (n % 3 == 0) {
				const int b = stream::get(*o.stream);
				if (b < 0) break;
				got += static_cast<char>(b);
			} else if (n % 3 == 1) {
				const uint32_t k = stream::read(*o.stream, buf, std::min<uint32_t>(n, sizeof buf));
				got += text_at(k);
			} else {
				const int64_t back = std::min<int64_t>(n % 50, static_cast<int64_t>(got.size()));
				CHECK(stream::seek(*o.stream, -back, 1));
				got.resize(got.size() - static_cast<size_t>(back));
			}
			CHECK(stream::tell(*o.stream) == static_cast<int64_t>(got.size()));
		}
		CHECK(got == raw);
		CHECK(stream::close(o.stream));
	}

	// Binary mode is the file's bytes.
	o = stream::open("A.TXT", reading(false));
	CHECK(o.stream);
	CHECK(stream::read(*o.stream, buf, 100) == 31 && text_at(5) == "one\r\n" && stream::eof(*o.stream));
	CHECK(stream::seek(*o.stream, -4, 2) && stream::tell(*o.stream) == 27 && !stream::eof(*o.stream));
	CHECK(!stream::seek(*o.stream, -40, 1) && stream::tell(*o.stream) == 27);
	CHECK(stream::size(*o.stream) == 31);
	// Not opened for writing.
	CHECK(!stream::put(*o.stream, 'x'));
	CHECK(stream::close(o.stream));
	CHECK(stream::open("none.txt", reading(true)).error == file::Error::not_found);

	// Writing in text mode makes each LF a CR LF, into the overlay.
	o = stream::open("w.txt", {file::writing, file::Disposition::create_empty, false, true});
	CHECK(o.stream);
	std::memcpy(buf, "a\nb\n", 4);
	CHECK(stream::write(*o.stream, buf, 4) == 4);
	CHECK(stream::put(*o.stream, '\n'));
	CHECK(stream::close(o.stream));
	CHECK(contents(overlay / "w.txt") == "a\r\nb\r\n\r\n");
	CHECK(!fs::exists(install / "w.txt"));

	// Appending, and a text stream that also reads cuts a Ctrl-Z that ends
	// the file off.
	put(install / "log.txt", "old\r\n\x1a");
	o = stream::open("log.txt", {file::reading | file::writing, file::Disposition::open_or_create, true, true});
	CHECK(o.stream);
	std::memcpy(buf, "new\n", 4);
	CHECK(stream::write(*o.stream, buf, 4) == 4);
	CHECK(stream::close(o.stream));
	CHECK(contents(overlay / "log.txt") == "old\r\nnew\r\n");
	CHECK(contents(install / "log.txt") == "old\r\n\x1a");
	// A binary one keeps it.
	put(install / "log.bin", "old\x1a");
	o = stream::open("log.bin", {file::writing, file::Disposition::open_or_create, true, false});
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
