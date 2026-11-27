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
#include "civ3/engine/debug_trace.h"
#include "civ3/engine/native/files.h"
#include "civ3/engine/native/text_fields.h"
#include "civ3/engine/source_literals.h"
#include "civ3/guest/bytes.h"
#include "platform/file.h"

#include <cstring>

namespace {

namespace source_literals {

CIV3_STRING(str_hash, "#");
CIV3_STRING(str_rt, "rt");

} // namespace source_literals

CIV3_GLOBAL(search_buffer, search_path_buffer, char[0x100]);
CIV3_GLOBAL(search_folder, search_path_folder, char[0x100]);
CIV3_GLOBAL(search_base, search_path_base, char[0x100]);
CIV3_GLOBAL(search_last, search_path_last, char[0x100]);

using civ3::Bytes;
using civ3::CrtFile;
using civ3::MappedFile;
using civ3::TextReader;
using civ3::gaddr;
namespace crt = civ3::crt;
namespace file = platform::file;

constexpr uint32_t invalid_handle = 0xffffffff;

// FindFirstFileA's wildcards never occur in the names searched here.
bool exists(rc::Cpu& c, gaddr<const char> path) {
	return file::attributes(civ3::Bytes(c, path).str()).error == file::Error::none;
}

bool at_eof(const rc::Cpu& c, const TextReader reader) { return crt::at_eof(c, reader.stream().get()); }

void append(rc::Cpu& c, const Bytes& dest, const Bytes& src) {
	(dest + static_cast<uint32_t>(dest.str().size())).copy_forward(c, src, static_cast<uint32_t>(src.str().size()) + 1);
}

// MSVC copies forward one byte at a time, including for overlapping strings.
// Its trim_start returns the source position after reading the terminator.
gaddr<char> copy_string(Bytes dest, Bytes src) {
	uint8_t byte;
	do {
		byte = src.at<uint8_t>(0);
		dest.at<uint8_t>(0) = byte;
		src = src + 1;
		dest = dest + 1;
	} while (byte);
	return src.ptr<char>();
}

} // namespace

// ------------------------------------------------------------ mapped files

civ3::MappedFile civ3::engine::mapped_file_construct(rc::Cpu&, MappedFile file) {
	file.vtable() = CIV3_VTABLE(mapped_file_vtable);
	file.view() = nullptr;
	file.handle() = invalid_handle;
	return file;
}

void civ3::engine::mapped_file_destruct(rc::Cpu& c, MappedFile file) {
	file.vtable() = CIV3_VTABLE(mapped_file_vtable);
	civ3::direct<mapped_file_close>(c, file);
}

// The deleting destructor (its vtable's slot 0): destroyed, and freed for
// flag 1.
MappedFile civ3::engine::mapped_file_delete(rc::Cpu& c, MappedFile file, uint32_t flags) {
	civ3::direct<civ3::engine::mapped_file_destruct>(c, file);
	if (flags & 1) civ3::direct<civ3::crt::operator_delete>(c, file.ptr());
	return file;
}

// open(path, sequential): what it had closed, the file found along the
// search path (or `path` itself) opened and mapped.
civ3::gaddr<uint8_t> civ3::engine::mapped_file_open(rc::Cpu& c, MappedFile file, gaddr<const char> path, uint32_t) {
	civ3::direct<mapped_file_close>(c, file);
	const gaddr<char> found = civ3::direct<search_path_find>(c, path);
	const file::Opened f = file::open(civ3::Bytes(c, found ? found : path).str(), file::reading, file::Disposition::open_existing);
	if (f.error != file::Error::none) return 0u;
	file.handle() = f.handle;
	const file::View v = file::map(c, f.handle, false);
	if (v.error != file::Error::none) {
		civ3::direct<mapped_file_close>(c, file);
		return 0u;
	}
	const civ3::gaddr<uint8_t> view = civ3::pointer_from_host<uint8_t>(c, v.data);
	file.view().set(view);
	// The original asks GetFileSize: -1 where it fails.
	const file::Position p = file::size(c, f.handle);
	file.file_size() = p.error == file::Error::none ? static_cast<uint32_t>(p.offset) : 0xffffffff;
	return view;
}

// create(path, size, sequential): the file made, `size` bytes long, and
// mapped for writing, its view zeroed.
// The size is kept before the file is made.
civ3::gaddr<uint8_t> civ3::engine::mapped_file_create(rc::Cpu& c, MappedFile file, gaddr<const char> path,
                                                      uint32_t size, uint32_t) {
	civ3::direct<mapped_file_close>(c, file);
	file.file_size() = size;
	const file::Opened f =
		file::open(civ3::Bytes(c, path).str(), file::reading | file::writing, file::Disposition::create_always);
	if (f.error != file::Error::none) return 0u;
	file.handle() = f.handle;
	// The original sets the end of the file at the size, whether that works
	// or not, and maps what the file then holds.
	const auto fail = [&] {
		civ3::direct<mapped_file_close>(c, file);
		return gaddr<uint8_t>(nullptr);
	};
	// SetFilePointer's offset without its high dword is signed.
	if (file::seek(c, f.handle, static_cast<int32_t>(size), file::Origin::begin).error != file::Error::none)
		return fail();
	file::truncate(c, f.handle);
	if (file::seek(c, f.handle, 0, file::Origin::begin).error != file::Error::none) return fail();
	const file::View v = file::map(c, f.handle, true);
	if (v.error != file::Error::none) return fail();
	const civ3::gaddr<uint8_t> view = civ3::pointer_from_host<uint8_t>(c, v.data);
	file.view().set(view);
	Bytes(c, view).fill(0, size);
	return view;
}

// The view unmapped (and written back, if it was made by create), and the
// file closed.
void civ3::engine::mapped_file_close(rc::Cpu& c, MappedFile file) {
	if (const gaddr<uint8_t> view = file.view().get()) {
		file::unmap(Bytes(c, view).contiguous_data());
		file.view() = nullptr;
	}
	if (file.handle() == invalid_handle) return;
	file::close(c, file.handle());
	file.handle() = invalid_handle;
}

CIV3_ADAPTER(mapped_file_construct, civ3::engine::mapped_file_construct);
CIV3_ADAPTER(mapped_file_destruct, civ3::engine::mapped_file_destruct);
CIV3_ADAPTER(mapped_file_open, civ3::engine::mapped_file_open);
CIV3_ADAPTER(mapped_file_create, civ3::engine::mapped_file_create);
CIV3_ADAPTER(mapped_file_close, civ3::engine::mapped_file_close);
CIV3_ADAPTER(mapped_file_delete, civ3::engine::mapped_file_delete);

// The reader's constructor: no file, its name empty.
civ3::TextReader civ3::engine::text_reader_construct(rc::Cpu&, const civ3::TextReader reader) {
	reader.vtable() = CIV3_VTABLE(text_reader_vtable);
	reader.name().bytes()[0] = 0;
	reader.next() = nullptr;
	reader.stream() = nullptr;
	reader.line() = nullptr;
	reader.field() = nullptr;
	return reader;
}
CIV3_ADAPTER(text_reader_construct, civ3::engine::text_reader_construct);

// ------------------------------------------------------------ strings

// The last LF, and anything after it, is cut off.
gaddr<char> civ3::engine::string_strip_newline(rc::Cpu& c, gaddr<char> text) {
	const Bytes buffer(c, text);
	const size_t newline = buffer.str().rfind('\n');
	if (newline == std::string_view::npos) return 0u;
	const Bytes end = buffer + static_cast<uint32_t>(newline);
	end.at<uint8_t>(0) = 0;
	return end.ptr<char>();
}
CIV3_ADAPTER(string_strip_newline, civ3::engine::string_strip_newline);

// 0x00601d80 walks backwards over trailing spaces. An empty text-reader
// line starts at the allocation boundary and has no preceding character.
uint32_t civ3::engine::string_trim_end(rc::Cpu& c, gaddr<char> text) {
	const Bytes buffer(c, text);
	uint32_t end = static_cast<uint32_t>(buffer.str().size());
	while (end && crt::is_space(buffer.at<uint8_t>(end - 1))) buffer.at<uint8_t>(--end) = 0;
	return 0;
}
CIV3_ADAPTER(string_trim_end, civ3::engine::string_trim_end);

gaddr<char> civ3::engine::string_trim_start(rc::Cpu& c, gaddr<char> text) {
	const Bytes buffer(c, text);
	uint32_t first = 0;
	while (crt::is_space(buffer.at<uint8_t>(first))) ++first;
	return first ? copy_string(buffer, buffer + first) : gaddr<char>(nullptr);
}
CIV3_ADAPTER(string_trim_start, civ3::engine::string_trim_start);

gaddr<char> civ3::engine::string_trim(rc::Cpu& c, gaddr<char> text) {
	civ3::direct<string_trim_end>(c, text);
	return civ3::direct<string_trim_start>(c, text);
}
CIV3_ADAPTER(string_trim, civ3::engine::string_trim);

// ------------------------------------------------------------ the search path

// Drive-qualified names are tried on their own. Other names are looked for
// in the scenario folder, the base folder and the last folder, in order.
gaddr<char> civ3::engine::search_path_find(rc::Cpu& c, gaddr<const char> name) {
	if (!name) return 0u;
	const Bytes buffer = civ3::bytes_of(search_buffer(c));
	if (name == buffer.ptr<char>()) return buffer.ptr<char>();
	const Bytes filename(c, name);
	if (filename.at<uint8_t>(1) == ':') {
		buffer.at<uint8_t>(0) = 0;
		append(c, buffer, filename);
		return exists(c, buffer.ptr<const char>()) ? buffer.ptr<char>() : gaddr<char>(nullptr);
	}
	const auto found_in = [&](const Text<0x100>& directory) {
		buffer.at<uint8_t>(0) = 0;
		append(c, buffer, civ3::bytes_of(directory));
		append(c, buffer, filename);
		return exists(c, buffer.ptr<const char>());
	};
	if (search_folder(c).bytes()[0] && found_in(search_folder(c))) return buffer.ptr<char>();
	if (found_in(search_base(c))) return buffer.ptr<char>();
	if (search_last(c).bytes()[0] && found_in(search_last(c))) return buffer.ptr<char>();
	return 0u;
}
CIV3_ADAPTER(search_path_find, civ3::engine::search_path_find);

void civ3::engine::search_path_set_folder(rc::Cpu& c, gaddr<const char> folder) {
	const Bytes dest = civ3::bytes_of(search_folder(c));
	dest.at<uint8_t>(0) = 0;
	if (!folder) return;
	const Bytes source(c, folder);
	if (source.str().find(':') == std::string_view::npos && source.at<uint8_t>(0) != '\\')
		append(c, dest, civ3::bytes_of(search_base(c)));
	append(c, dest, source);
}
CIV3_ADAPTER(search_path_set_folder, civ3::engine::search_path_set_folder);

// 0x006340b0 jumps to fopen with the resolved path in its own argument slot.
gaddr<CrtFile> civ3::engine::search_path_fopen(rc::Cpu& c, gaddr<const char> name, gaddr<const char> mode) {
	const gaddr<char> found = civ3::direct<search_path_find>(c, name);
	return civ3::direct<crt::fopen>(c, found ? found.as<const char>() : name, mode);
}
CIV3_ADAPTER(search_path_fopen, civ3::engine::search_path_fopen);

// ------------------------------------------------------------ the text reader

// The first failed read yields an empty line. Once EOF is already set the
// result is null. Neither case advances the field cursor.
civ3::gaddr<char> civ3::engine::text_reader_read_line(rc::Cpu& c, TextReader reader) {
	const gaddr<char> line = reader.line().get();
	if (at_eof(c, reader)) {
		Bytes(c, line).at<uint8_t>(0) = 0;
		return nullptr;
	}
	if (!civ3::direct<crt::fgets>(c, line, TextReader::line_max, reader.stream().get())) {
		Bytes(c, line).at<uint8_t>(0) = 0;
		return line;
	}
	civ3::direct<string_strip_newline>(c, line);
	civ3::direct<string_trim>(c, line);
	reader.next().set(line);
	return line;
}
CIV3_ADAPTER(text_reader_read_line, civ3::engine::text_reader_read_line);

int32_t civ3::engine::text_reader_close(rc::Cpu& c, TextReader reader) {
	const gaddr<CrtFile> stream = reader.stream().get();
	if (!stream) return 0;
	const int32_t status = civ3::direct<crt::fclose>(c, stream);
	reader.stream() = nullptr;
	return status;
}
CIV3_ADAPTER(text_reader_close, civ3::engine::text_reader_close);

// Reuse a reader whose name matches the requested prefix. An already open
// file or a known index offset permits one rewind. The last line at EOF is
// compared as read, before any trimming.
bool civ3::engine::text_reader_open(rc::Cpu& c, TextReader reader, gaddr<const char> name, gaddr<const char> key) {
	constexpr uint32_t depth = 0x50;
	civ3::storage_t<char[depth]> key_slot_storage{};
	const Text<depth> key_slot = civ3::local_view<char[depth]>(key_slot_storage);
	const Bytes key_buffer = civ3::bytes_of(key_slot);
	const Bytes own_name = civ3::bytes_of(reader.name());
	const bool other_name = name && !crt::starts_ignoring_case(
		c, name, own_name.ptr<const char>(), static_cast<uint32_t>(Bytes(c, name).str().size()));
	bool may_rewind = !other_name && reader.stream();
	if (!may_rewind) {
		if (other_name) {
			copy_string(own_name, Bytes(c, name));
			if (own_name.str().find('.') == std::string_view::npos)
				append(c, own_name, Bytes(c, ::civ3::source_literals::str_txt.ptr()));
			civ3::direct_at<text_reader_close>(c, depth, reader);
		}
		const gaddr<CrtFile> stream = civ3::direct_at<search_path_fopen>(
			c, depth, own_name.ptr<const char>(), ::source_literals::str_rt.ptr());
		reader.stream().set(stream);
		if (!stream) return true;
		copy_string(civ3::bytes_of(reader.path()), civ3::bytes_of(search_buffer(c)));
	}
	if (!key) return false;

	copy_string(key_buffer, Bytes(c, ::source_literals::str_hash.ptr()));
	append(c, key_buffer, Bytes(c, key));
	const int32_t offset = civ3::direct_at<text_index_find>(c, depth, own_name.ptr<const char>(), key);
	if (offset >= 0) {
		civ3::direct_at<debug_trace>(c, depth);
		civ3::direct_at<crt::fseek>(c, depth, reader.stream().get(), offset, 0);
		may_rewind = true;
	}
	const auto stream = [&] { return gaddr<CrtFile>(reader.stream().get()); };
	const gaddr<char> line = reader.line().get();
	for (;;) {
		if (at_eof(c, reader)) {
			if (!may_rewind) return true;
			may_rewind = false;
			civ3::direct_at<crt::rewind>(c, depth, stream());
		}
		if (!civ3::direct_at<crt::fgets>(c, depth, line, TextReader::line_max, stream()) && !at_eof(c, reader)) {
			civ3::direct_at<text_reader_close>(c, depth, reader);
			return true;
		}
		if (!at_eof(c, reader)) {
			civ3::direct_at<string_strip_newline>(c, depth, line);
			civ3::direct_at<string_trim>(c, depth, line);
		}
		if (crt::same_ignoring_case(c, key_buffer.ptr<const char>().as<char>(), line)) break;
	}
	reader.next().set(line);
	return false;
}
CIV3_ADAPTER(text_reader_open, civ3::engine::text_reader_open);

bool civ3::engine::text_open(rc::Cpu& c, gaddr<const char> name, gaddr<const char> key) {
	return civ3::direct<text_reader_open>(c, the_text_reader(c), name, key);
}
CIV3_ADAPTER(text_open, civ3::engine::text_open);

gaddr<char> civ3::engine::text_read_line(rc::Cpu& c) {
	return civ3::direct<text_reader_read_line>(c, the_text_reader(c));
}
CIV3_ADAPTER(text_read_line, civ3::engine::text_read_line);
