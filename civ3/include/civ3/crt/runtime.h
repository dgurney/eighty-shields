// The C runtime's functions that hand-written code outside civ3/crt/ calls,
// as native functions (civ3/native.h): MSVC 6's, statically linked, with
// their C signatures, a guest pointer for each pointer (gaddr). Their
// definitions say what they keep of the originals; they are in civ3/crt/
// with the rest of the runtime, whose other functions only recompiled code
// and the runtime itself call, through their guest ABI.
#pragma once

#include "civ3/native.h"
#include "civ3/view.h"

namespace civ3 {

// A stream, the C runtime's FILE (civ3/engine/files.h has the fields the
// text reader reads).
struct CrtFile;

namespace crt {

// The heap (civ3/crt/heap.cpp). free and operator delete return nothing:
// eax is what the release's path leaves there, which callers pass on.
gaddr<void> malloc(rc::Cpu& c, uint32_t size);
gaddr<void> realloc(rc::Cpu& c, gaddr<void> block, uint32_t size);
void free(rc::Cpu& c, gaddr<void> block);
gaddr<void> operator_new(rc::Cpu& c, uint32_t size);
void operator_delete(rc::Cpu& c, gaddr<void> block);

// Streams (civ3/crt/stdio.cpp, civ3/crt/fileops.cpp). rewind returns
// nothing: eax is what its unlock leaves.
gaddr<CrtFile> fopen(rc::Cpu& c, gaddr<const char> path, gaddr<const char> mode);
int32_t fclose(rc::Cpu& c, gaddr<CrtFile> stream);
uint32_t fread(rc::Cpu& c, gaddr<void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> stream);
int32_t fseek(rc::Cpu& c, gaddr<CrtFile> stream, int32_t offset, int32_t origin);
void rewind(rc::Cpu& c, gaddr<CrtFile> stream);
gaddr<char> fgets(rc::Cpu& c, gaddr<char> buffer, int32_t n, gaddr<CrtFile> stream);

// The compiler's helpers (civ3/crt/fp.cpp, civ3/crt/helpers.cpp). _ftol
// converts ST(0), which it pops, truncating towards zero. The iterators
// call the thiscall constructor or destructor at a guest address on each
// element of an array of objects; they give the count constructed, or what
// the last destructor returned.
int64_t _ftol(rc::Cpu& c);
uint32_t eh_vector_constructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count, uint32_t ctor,
                                        uint32_t dtor);
uint32_t eh_vector_destructor_iterator(rc::Cpu& c, gaddr<void> array, uint32_t size, int32_t count, uint32_t dtor);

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
CIV3_NATIVE(cdecl, civ3::crt::fseek, fseek);
CIV3_NATIVE(cdecl, civ3::crt::rewind, rewind);
CIV3_NATIVE(cdecl, civ3::crt::fgets, fgets);
CIV3_NATIVE(cdecl, civ3::crt::_ftol, _ftol);
CIV3_NATIVE(stdcall, civ3::crt::eh_vector_constructor_iterator, eh_vector_constructor_iterator);
CIV3_NATIVE(stdcall, civ3::crt::eh_vector_destructor_iterator, eh_vector_destructor_iterator);
