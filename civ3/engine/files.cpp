// How the engine finds and reads its files: the search path that a file's
// name is looked for along, the reader of the `#KEY` sections of the text
// files, and the file mapped into memory whole.
//
// The reader keeps the original's text handling, which players' mods depend
// on: a section starts at the line that is `#` and the key once trimmed,
// compared without case; lines are read with fgets into a buffer of 0x1ff
// bytes, so that a longer line goes on as the next one, then lose their last
// newline and the white space at both ends (isspace's: space, tab, LF, VT, FF
// and CR); and a search goes from where the reader is, round to the start
// only if the file was open already or the key's offset was known.
//
// The compiler inlined strlen, strcpy and strcat as string instructions,
// whose results some of its functions return.

#include "civ3/crt/strings.h"
#include "civ3/engine/state.h"
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/files.h"
#include "civ3/engine/text.h"
#include "civ3/engine/source_literals.h"
#include "civ3/host_pointers.h"
#include "civ3/raw.h"
#include "civ3/text.h"
#include "platform/file.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <functional>

namespace {

namespace source_literals {

CIV3_STRING(str_hash, "#");
CIV3_STRING(str_rt, "rt");

} // namespace source_literals

// The search path's four strings, 0x100 bytes apart in one run of memory as
// the original keeps them: a string too long for its 0x100 bytes runs on
// into the next, where the original's inlined strcat writes it and its strlen
// and fopen read it back.
CIV3_GLOBAL(search_strings, search_paths, uint8_t[0x400]);
// The last folder tried, the scenario's folder, a name tried in a folder,
// and the game's folder.
enum class SearchString : uint32_t { last = 0x000, folder = 0x100, buffer = 0x200, base = 0x300, strings_end = 0x400 };

char* search_string(SearchString at) { return reinterpret_cast<char*>(civ3::raw_bytes(&search_strings())) + static_cast<uint32_t>(at); }

bool in_strings(const char* s) {
	const std::less<const char*> before;
	return !before(s, search_string(SearchString::last)) && before(s, search_string(SearchString::strings_end));
}

// A string's length: to its NUL, and for one in the search strings at most
// to their end, where the rewrite's copies stop.
size_t search_length(const char* s) {
	if (!in_strings(s)) return std::strlen(s);
	return strnlen(s, static_cast<size_t>(search_string(SearchString::strings_end) - s));
}

// strcat as the compiler inlines it, onto the string at `to` in the search
// strings: the source's length, then the copy, forwards, of it and its NUL,
// which run on through the strings after `to`'s. Past the last the original
// writes on into memory at 0x00ccc8f0 that nothing reads; the rewrite stops
// at their end and answers false, as it does where the source already runs
// to it. A path that long is over 0x100 bytes from the base folder's start
// and 0x200 from the buffer's, past the 259 characters Windows' file calls
// take, so the original's lookup along it finds nothing either.
bool search_append(char* to, const char* text) {
	char* const end = search_string(SearchString::strings_end);
	const size_t length = search_length(text);
	const bool ended = !in_strings(text) || text + length < end;
	const size_t n = length + (ended ? 1 : 0);
	char* const at = to + search_length(to);
	const size_t room = static_cast<size_t>(end - at);
	civ3::copy_forward(reinterpret_cast<uint8_t*>(at), reinterpret_cast<const uint8_t*>(text), static_cast<uint32_t>(std::min(n, room)));
	return ended && n <= room;
}

using civ3::FixedString;
using civ3::CrtFile;
using civ3::MappedFile;
using civ3::TextReader;
namespace crt = civ3::crt;
namespace file = platform::file;

constexpr uint32_t invalid_handle = 0xffffffff;

// FindFirstFileA's wildcards never occur in the names searched here.
bool exists(const char* path) {
	return file::attributes(path).error == file::Error::none;
}

bool at_eof(const TextReader* reader) { return crt::at_eof(reader->stream); }

// MSVC copies forward one byte at a time, including for overlapping strings.
// Its trim_start returns the source position after reading the terminator.
char* copy_string(char* dest, char* src) {
	char* const to = dest;
	const char* const from = src;
	int32_t n = 0;
	char byte;
	do {
		byte = from[n];
		to[n++] = byte;
	} while (byte);
	return src + n;
}

} // namespace

// ------------------------------------------------------------ mapped files

civ3::MappedFile::MappedFile() {
	view = nullptr;
	handle = invalid_handle;
}

civ3::MappedFile::~MappedFile() { close(); }

// The deleting destructor (its vtable's slot 0): destroyed, and freed for
// flag 1.
MappedFile* civ3::MappedFile::scalar_deleting_destructor(uint32_t flags) {
	MappedFile* file = this;
	file->~MappedFile();
	if (flags & 1) civ3::crt::operator_delete(file);
	return file;
}

// open(path, sequential): what it had closed, the file found along the
// search path (or `path` itself) opened and mapped.
uint8_t* civ3::MappedFile::open(const char* path, uint32_t) {
	MappedFile* file = this;
	file->close();
	char* const found = engine::search_path_find(path);
	const file::Opened f = file::open((found ? static_cast<const char*>(found) : path), file::reading, file::Disposition::open_existing);
	if (f.error != file::Error::none) return 0u;
	file->handle = f.handle;
	const file::View v = file::map(f.handle, false);
	if (v.error != file::Error::none) {
		file->close();
		return 0u;
	}
	uint8_t* const view = civ3::pointer_from_host<uint8_t>(v.data);
	file->view = view;
	// The original asks GetFileSize: -1 where it fails.
	const file::Position p = file::size(f.handle);
	file->file_size = p.error == file::Error::none ? static_cast<uint32_t>(p.offset) : 0xffffffff;
	return view;
}

// create(path, size, sequential): the file made, `size` bytes long, and
// mapped for writing, its view zeroed.
// The size is kept before the file is made.
uint8_t* civ3::MappedFile::create(const char* path, uint32_t size, uint32_t) {
	MappedFile* file = this;
	file->close();
	file->file_size = size;
	const file::Opened f =
		file::open(path, file::reading | file::writing, file::Disposition::create_empty);
	if (f.error != file::Error::none) return 0u;
	file->handle = f.handle;
	// The original sets the end of the file at the size, whether that works
	// or not, and maps what the file then holds.
	const auto fail = [&] {
		file->close();
		return static_cast<uint8_t*>(nullptr);
	};
	// SetFilePointer's offset without its high dword is signed.
	if (file::seek(f.handle, static_cast<int32_t>(size), file::Origin::begin).error != file::Error::none)
		return fail();
	file::truncate(f.handle);
	if (file::seek(f.handle, 0, file::Origin::begin).error != file::Error::none) return fail();
	const file::View v = file::map(f.handle, true);
	if (v.error != file::Error::none) return fail();
	uint8_t* const view = civ3::pointer_from_host<uint8_t>(v.data);
	file->view = view;
	std::memset(civ3::raw_bytes(view), 0, size);
	return view;
}

// The view unmapped (and written back, if it was made by create), and the
// file closed.
void civ3::MappedFile::close() {
	MappedFile* file = this;
	if (uint8_t* const view = file->view) {
		file::unmap(civ3::raw_bytes(view));
		file->view = nullptr;
	}
	if (file->handle == invalid_handle) return;
	file::close(file->handle);
	file->handle = invalid_handle;
}

// The reader's constructor: no file, its name empty.
civ3::TextReader::TextReader() {
	name[0] = 0;
	next = nullptr;
	stream = nullptr;
	line = nullptr;
	field = nullptr;
}
// ------------------------------------------------------------ strings

// The last LF, and anything after it, is cut off.
char* civ3::engine::string_strip_newline(char* text) {
	const size_t newline = std::string_view(text).rfind('\n');
	if (newline == std::string_view::npos) return 0u;
	char* const end = text + static_cast<int32_t>(newline);
	end[0] = 0;
	return end;
}
// 0x00601d80 walks backwards over trailing spaces. An empty text-reader
// line starts at the allocation boundary and has no preceding character.
uint32_t civ3::engine::string_trim_end(char* text) {
	char* const buffer = text;
	size_t end = std::strlen(buffer);
	while (end && crt::is_space(static_cast<uint8_t>(buffer[end - 1]))) buffer[--end] = 0;
	return 0;
}
char* civ3::engine::string_trim_start(char* text) {
	const char* const buffer = text;
	int32_t first = 0;
	while (crt::is_space(static_cast<uint8_t>(buffer[first]))) ++first;
	return first ? copy_string(text, text + first) : static_cast<char*>(nullptr);
}
char* civ3::engine::string_trim(char* text) {
	string_trim_end(text);
	return string_trim_start(text);
}
// ------------------------------------------------------------ the search path

// Drive-qualified names are tried on their own. Other names are looked for
// in the scenario folder, the base folder and the last folder, in order.
char* civ3::engine::search_path_find(const char* name) {
	if (!name) return 0u;
	char* const buffer = search_string(SearchString::buffer);
	char* const found = civ3::pointer_from_host<char>(buffer);
	if (name == found) return found;
	const char* const filename = name;
	if (filename[1] == ':') {
		buffer[0] = 0;
		const bool fits = search_append(buffer, filename);
		return fits && exists(found) ? found : static_cast<char*>(nullptr);
	}
	const auto found_in = [&](const char* directory) {
		buffer[0] = 0;
		const bool fits = search_append(buffer, directory);
		const bool name_fits = search_append(buffer, filename);
		return fits && name_fits && exists(found);
	};
	const char* const folder = search_string(SearchString::folder);
	const char* const last = search_string(SearchString::last);
	if (folder[0] && found_in(folder)) return found;
	if (found_in(search_string(SearchString::base))) return found;
	if (last[0] && found_in(last)) return found;
	return 0u;
}
void civ3::engine::search_path_set_folder(const char* folder) {
	char* const to = search_string(SearchString::folder);
	to[0] = 0;
	if (!folder) return;
	const char* const source = folder;
	if (!std::strchr(source, ':') && source[0] != '\\') search_append(to, search_string(SearchString::base));
	search_append(to, source);
}
// 0x006340b0 jumps to fopen with the resolved path in its own argument slot.
CrtFile* civ3::engine::search_path_fopen(const char* name, const char* mode) {
	char* const found = search_path_find(name);
	return crt::fopen(found ? static_cast<const char*>(found) : name, mode);
}
// ------------------------------------------------------------ the text reader

// The first failed read yields an empty line. Once EOF is already set the
// result is null. Neither case advances the field cursor.
char* civ3::TextReader::read_line() {
	TextReader* reader = this;
	char* const line = reader->line;
	if (at_eof(reader)) {
		line[0] = 0;
		return nullptr;
	}
	if (!crt::fgets(line, TextReader::line_max, reader->stream)) {
		line[0] = 0;
		return line;
	}
	engine::string_strip_newline(line);
	engine::string_trim(line);
	reader->next = line;
	return line;
}
int32_t civ3::TextReader::close() {
	TextReader* reader = this;
	CrtFile* const stream = reader->stream;
	if (!stream) return 0;
	const int32_t status = crt::fclose(stream);
	reader->stream = nullptr;
	return status;
}
// Reuse a reader whose name matches the requested prefix. An already open
// file or a known index offset permits one rewind. The last line at EOF is
// compared as read, before any trimming.
bool civ3::TextReader::open(const char* name, const char* key) {
	TextReader* reader = this;
	FixedString<0x50> key_buffer{};
	FixedString<0x104>& own_name = reader->name;
	const bool other_name = name && !crt::starts_ignoring_case(name, own_name.ptr(), static_cast<uint32_t>(std::strlen(name)));
	bool may_rewind = !other_name && reader->stream;
	if (!may_rewind) {
		if (other_name) {
			own_name.assign(name);
			if (own_name.view().find('.') == std::string_view::npos) own_name.append((::civ3::source_literals::str_txt.ptr()));
			reader->close();
		}
		CrtFile* const stream = engine::search_path_fopen(own_name.ptr(), ::source_literals::str_rt.ptr());
		reader->stream = stream;
		if (!stream) return true;
		// Where it was found, cut to `path`: the original's strcpy of a folder
		// and a name of over 0x103 characters together runs on over the
		// reader's pointers, but Windows opens no file by a path that long,
		// so only the rewrite's platform reaches it. Nothing reads `path`.
		reader->path.assign_truncated(search_string(SearchString::buffer));
	}
	if (!key) return false;

	key_buffer.assign((::source_literals::str_hash.ptr()));
	key_buffer.append(key);
	const int32_t offset = engine::text_index_find(own_name.ptr(), key);
	if (offset >= 0) {
		engine::debug_trace();
		crt::fseek(reader->stream, offset, 0);
		may_rewind = true;
	}
	const auto stream = [&] { return static_cast<CrtFile*>(reader->stream); };
	char* const line = reader->line;
	for (;;) {
		if (at_eof(reader)) {
			if (!may_rewind) return true;
			may_rewind = false;
			crt::rewind(stream());
		}
		if (!crt::fgets(line, TextReader::line_max, stream()) && !at_eof(reader)) {
			reader->close();
			return true;
		}
		if (!at_eof(reader)) {
			engine::string_strip_newline(line);
			engine::string_trim(line);
		}
		if (crt::same_ignoring_case(key_buffer.ptr(), line)) break;
	}
	reader->next = line;
	return false;
}
bool civ3::engine::text_open(const char* name, const char* key) {
	return the_text_reader().open(name, key);
}
char* civ3::engine::text_read_line() {
	return the_text_reader().read_line();
}
