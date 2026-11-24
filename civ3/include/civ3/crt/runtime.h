// The C runtime's functions that hand-written code outside civ3/crt/ calls,
// as native functions (civ3/guest/native.h): MSVC 6's, statically linked, with
// their C signatures, a guest pointer for each pointer (gaddr). Their
// definitions say what they keep of the originals; they are in civ3/crt/
// with the rest of the runtime's hand-written functions, which only
// hand-written code and the runtime itself call, through their guest ABI;
// the others are not in the hand-written build (tools/tester/data/areas.toml,
// crt).
#pragma once

#include "civ3/guest/code.h"
#include "civ3/guest/view.h"

#include <string_view>

namespace civ3 {

// A stream, the C runtime's FILE, which the game holds as its handle on the
// platform's stream (civ3/crt/streams.cpp): the game reads _flag's end of
// the file and _file, and of the buffer's fields printf's and scanf's
// formatting read _cnt and _ptr.
struct CrtFileLayout {
	uint32_t ptr;                      // 0x00, the buffer's next byte
	int32_t cnt;                       // 0x04, and the bytes left from it
	uint32_t base;                     // 0x08, the buffer
	uint32_t flag;                     // 0x0c
	uint32_t file;                     // 0x10, the stream's handle
	uint32_t charbuf;                  // 0x14
	uint32_t bufsiz;                   // 0x18
	uint32_t tmpfname;                 // 0x1c
};
static_assert(offsetof(CrtFileLayout, flag) == 0x0c);
static_assert(offsetof(CrtFileLayout, file) == 0x10);
static_assert(offsetof(CrtFileLayout, tmpfname) == 0x1c);
static_assert(sizeof(CrtFileLayout) == 0x20);

struct CrtFile : View<CrtFile, CrtFileLayout> {
	using View::View;
	CIV3_FIELDS(ptr, cnt, base, flag, file, charbuf, bufsiz, tmpfname)

	// _flag's bits: _IOREAD, _IOWRT and _IORW, how the stream is open;
	// _IOEOF, a read has reached the end of the file; _IOERR, a read or a
	// write failed.
	static constexpr uint32_t read = 0x1, write = 0x2, eof = 0x10, error = 0x20, update = 0x80;
};

// What _findfirst and _findnext give of a file, `struct _finddata_t`: its
// attributes (0 for FILE_ATTRIBUTE_NORMAL), times as time_t (-1 for none
// that can be one) and size.
struct FindDataLayout {
	uint32_t attrib;                   // 0x000
	int32_t time_create;               // 0x004
	int32_t time_access;               // 0x008
	int32_t time_write;                // 0x00c
	uint32_t size;                     // 0x010
	char name[260];                    // 0x014
};
static_assert(offsetof(FindDataLayout, time_create) == 0x004);
static_assert(offsetof(FindDataLayout, time_access) == 0x008);
static_assert(offsetof(FindDataLayout, time_write) == 0x00c);
static_assert(offsetof(FindDataLayout, size) == 0x010);
static_assert(offsetof(FindDataLayout, name) == 0x014);
static_assert(sizeof(FindDataLayout) == 0x118);

struct FindData : View<FindData, FindDataLayout> {
	using View::View;
	CIV3_FIELDS(attrib, time_create, time_access, time_write, size, name)
};

namespace crt {
gaddr<char> strncpy(rc::Cpu& c, gaddr<char> dst, gaddr<const char> src, uint32_t count); // raw: typed CRT entry

// The heap (civ3/crt/heap.cpp). free and operator delete return nothing:
// eax is what its path leaves there, which callers pass on.
gaddr<void> malloc(rc::Cpu& c, uint32_t size);
gaddr<void> realloc(rc::Cpu& c, gaddr<void> block, uint32_t size);
void free(rc::Cpu& c, gaddr<void> block);
gaddr<void> operator_new(rc::Cpu& c, uint32_t size);
void operator_delete(rc::Cpu& c, gaddr<void> block);

// Streams (civ3/crt/streams.cpp), the platform's. fflush of a null stream
// flushes every stream being written.
gaddr<CrtFile> fopen(rc::Cpu& c, gaddr<const char> path, gaddr<const char> mode);
int32_t fclose(rc::Cpu& c, gaddr<CrtFile> stream);
uint32_t fread(rc::Cpu& c, gaddr<void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> stream);
uint32_t fwrite(rc::Cpu& c, gaddr<const void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> stream);
int32_t fseek(rc::Cpu& c, gaddr<CrtFile> stream, int32_t offset, int32_t origin);
int32_t ftell(rc::Cpu& c, gaddr<CrtFile> stream);
int32_t fflush(rc::Cpu& c, gaddr<CrtFile> stream);
void rewind(rc::Cpu& c, gaddr<CrtFile> stream);
gaddr<char> fgets(rc::Cpu& c, gaddr<char> buffer, int32_t n, gaddr<CrtFile> stream);
// The stream's lock, which fprintf and fscanf hold around their work, from
// `depth` bytes below c.esp (civ3::call_at); and fprintf's write of a text
// that the host formatted, a byte at a time as its putc writes, false where a
// write failed (which ends it).
void lock_stream(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> stream);
void unlock_stream(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> stream);
bool put_text(rc::Cpu& c, uint32_t depth, gaddr<CrtFile> stream, std::string_view text);

// The file system (civ3/crt/fileops.cpp), on the platform's
// (platform/file.h): 0, or -1, without the errno that nothing reads.
// _access's mode asks for writing with 2; _chmod's is ignored, as the
// platform keeps no read-only attribute. A search's handle is the
// platform's, or -1.
int32_t remove(rc::Cpu& c, gaddr<const char> path);
int32_t rename(rc::Cpu& c, gaddr<const char> from, gaddr<const char> to);
int32_t _access(rc::Cpu& c, gaddr<const char> path, int32_t mode);
int32_t _chmod(rc::Cpu& c, gaddr<const char> path, int32_t mode);
int32_t _mkdir(rc::Cpu& c, gaddr<const char> path);
int32_t _findfirst(rc::Cpu& c, gaddr<const char> pattern, FindData data);
int32_t _findnext(rc::Cpu& c, int32_t search, FindData data);
int32_t _findclose(rc::Cpu& c, int32_t search);

// rand's state of the calling thread (civ3/crt/rand.cpp), which srand sets,
// for the state hash.
uint32_t rand_state();
uint32_t rand(rc::Cpu& c);
void srand(rc::Cpu& c, uint32_t seed);

using SortCompare = Code<int32_t(gaddr<const void>, gaddr<const void>)>;
void qsort(rc::Cpu& c, gaddr<void> array, uint32_t count, uint32_t width, SortCompare compare);

// The compiler's helpers (civ3/crt/helpers.cpp). The iterators
// call the thiscall constructor or destructor at a guest address on each
// element of an array of objects (that of a class with virtual bases with
// the flag that makes them, eh_vector_vb_constructor_iterator); the
// constructors' give the count constructed, and the destructor's nothing,
// which no caller reads (overrides.toml).
uint32_t eh_vector_constructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count, uint32_t ctor,
                                        uint32_t dtor);
uint32_t eh_vector_vb_constructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count, uint32_t ctor,
                                           uint32_t dtor);
void eh_vector_destructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count, uint32_t dtor);

} // namespace crt

} // namespace civ3

CIV3_NATIVE(cdecl, civ3::crt::malloc, malloc);
CIV3_NATIVE(cdecl, civ3::crt::realloc, realloc);
CIV3_NATIVE(cdecl, civ3::crt::free, free);
CIV3_NATIVE(cdecl, civ3::crt::operator_new, operator_new);
CIV3_NATIVE(cdecl, civ3::crt::operator_delete, operator_delete);
CIV3_NATIVE(cdecl, civ3::crt::fopen, fopen);
CIV3_NATIVE(cdecl, civ3::crt::fclose, fclose);
CIV3_NATIVE(cdecl, civ3::crt::fread, fread);
CIV3_NATIVE(cdecl, civ3::crt::fwrite, fwrite);
CIV3_NATIVE(cdecl, civ3::crt::fseek, fseek);
CIV3_NATIVE(cdecl, civ3::crt::ftell, ftell);
CIV3_NATIVE(cdecl, civ3::crt::fflush, fflush);
CIV3_NATIVE(cdecl, civ3::crt::rewind, rewind);
CIV3_NATIVE(cdecl, civ3::crt::fgets, fgets);
CIV3_NATIVE(cdecl, civ3::crt::remove, remove);
CIV3_NATIVE(cdecl, civ3::crt::rename, rename);
CIV3_NATIVE(cdecl, civ3::crt::_access, _access);
CIV3_NATIVE(cdecl, civ3::crt::_chmod, _chmod);
CIV3_NATIVE(cdecl, civ3::crt::_mkdir, _mkdir);
CIV3_NATIVE(cdecl, civ3::crt::_findfirst, _findfirst);
CIV3_NATIVE(cdecl, civ3::crt::_findnext, _findnext);
CIV3_NATIVE(cdecl, civ3::crt::_findclose, _findclose);
CIV3_NATIVE(stdcall, civ3::crt::eh_vector_constructor_iterator, eh_vector_constructor_iterator);
CIV3_NATIVE(stdcall, civ3::crt::eh_vector_vb_constructor_iterator, eh_vector_vb_constructor_iterator);
CIV3_NATIVE(stdcall, civ3::crt::eh_vector_destructor_iterator, eh_vector_destructor_iterator);

CIV3_NATIVE(cdecl, civ3::crt::rand, rand);
CIV3_NATIVE(cdecl, civ3::crt::srand, srand);
CIV3_NATIVE(cdecl, civ3::crt::qsort, qsort);

CIV3_NATIVE(cdecl, civ3::crt::strncpy, strncpy);
