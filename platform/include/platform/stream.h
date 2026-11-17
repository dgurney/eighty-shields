// The platform's streams: the host C library's buffered files, opened by the
// guest's paths through the platform's file system (platform/file.h), which
// the guest C runtime's streams are (civ3/crt/streams.cpp).
//
// A stream opened in text mode reads and writes as Windows' C runtime does
// in its text mode, as the game's files are written for it: CR LF reads as
// LF and a CR before any other byte as CR, a Ctrl-Z ends what is read until
// the next seek, and LF writes as CR LF. A binary stream is the file's bytes.
#pragma once

#include "platform/file.h"

#include <cstdint>
#ifdef CIV3_SHADOW
#include <string>
#endif

namespace platform::stream {

// What opening asks for: the access, what is done with a file that is there
// or not, and writes that go to the end of the file whatever the position.
struct Mode {
	uint8_t access = 0; // file::reading, file::writing
	file::Disposition disposition = file::Disposition::open_existing;
	bool append = false;
	bool text = false;
};

struct Stream;

struct Opened {
	Stream* stream;
	file::Error error;
};
// A text stream opened for reading and writing loses a Ctrl-Z that ends the
// file, as Windows' C runtime cuts it off.
Opened open(rc::Cpu& c, uint32_t path, const Mode& mode);
// Flushes and closes the stream, which is freed whatever the result: false
// where the flush or the close failed.
bool close(Stream* s);

// Transfers of guest memory: the bytes read or written, fewer where the
// stream ends or fails, which eof() and error() then say.
uint32_t read(rc::Cpu& c, Stream& s, uint32_t buffer, uint32_t count);
uint32_t write(rc::Cpu& c, Stream& s, uint32_t buffer, uint32_t count);
// The bytes of a line: up to `count`, ending after a LF, or fewer where the
// stream ends or fails.
uint32_t read_line(rc::Cpu& c, Stream& s, uint32_t buffer, uint32_t count);
// A byte, or -1 where the stream ends or fails.
int get(Stream& s);
// A byte that the next read gives back first, until a seek.
void unget(Stream& s, uint8_t byte);
bool put(Stream& s, uint8_t byte);

// Origins 0, 1 and 2, from the start, the position and the end; false for a
// position before the start, which leaves the stream where it was. A seek
// ends the end of the stream, though it fails, and a failure stays.
bool seek(Stream& s, int64_t offset, int origin);
// The position in the file's bytes, or -1.
int64_t tell(Stream& s);
bool flush(Stream& s);
// Flushes every stream that writes, as the process's exit does, which closes
// none: false where one failed.
bool flush_all();
// The file's size, without what the stream has not written to it yet, or -1.
int64_t size(rc::Cpu& c, Stream& s);

bool eof(const Stream& s);
bool error(const Stream& s);
// Ends the end of the stream and its failure.
void clear(Stream& s);

#ifdef CIV3_SHADOW
// What the shadow check's two runs must leave alike of the open streams, a
// line each: its file's handle, its position in the file's bytes, its end
// and failure, a Ctrl-Z met and the bytes given back. Not where the host
// C library has read the file to, which depends on how the stream was read,
// not on what was read.
std::string describe();
#endif

} // namespace platform::stream
