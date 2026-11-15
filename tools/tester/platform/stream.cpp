// The tester's definitions of the platform's streams (platform/stream.h),
// which civ3/crt/streams.cpp calls: the tester runs the original's streams
// in its place (overrides.toml's `platform` entries), so a call of one of
// these is the tester's mistake, which ends the run.

#include "platform/stream.h"

#include <cstdio>
#include <cstdlib>

namespace platform::stream {

namespace {

[[noreturn]] void never(const char* what) {
	std::fprintf(stderr, "platform::stream::%s: the tester runs the original's streams\n", what);
	std::abort();
}

} // namespace

Opened open(rc::Cpu&, uint32_t, const Mode&) { never("open"); }
bool close(Stream*) { never("close"); }
uint32_t read(rc::Cpu&, Stream&, uint32_t, uint32_t) { never("read"); }
uint32_t write(rc::Cpu&, Stream&, uint32_t, uint32_t) { never("write"); }
uint32_t read_line(rc::Cpu&, Stream&, uint32_t, uint32_t) { never("read_line"); }
int get(Stream&) { never("get"); }
void unget(Stream&, uint8_t) { never("unget"); }
bool put(Stream&, uint8_t) { never("put"); }
bool seek(Stream&, int64_t, int) { never("seek"); }
int64_t tell(Stream&) { never("tell"); }
bool flush(Stream&) { never("flush"); }
bool flush_all() { never("flush_all"); }
int64_t size(rc::Cpu&, Stream&) { never("size"); }
bool eof(const Stream&) { never("eof"); }
bool error(const Stream&) { never("error"); }
void clear(Stream&) { never("clear"); }

} // namespace platform::stream
