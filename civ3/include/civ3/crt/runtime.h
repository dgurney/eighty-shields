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

// Strings and memory (civ3/crt/string.cpp). The comparisons give -1, 0 or 1,
// and those that ignore case fold ASCII letters only (the C locale).
uint32_t strlen(rc::Cpu& c, gaddr<const char> s);
gaddr<char> strcpy(rc::Cpu& c, gaddr<char> dst, gaddr<const char> src);
gaddr<char> strcat(rc::Cpu& c, gaddr<char> dst, gaddr<const char> src);
gaddr<char> strncpy(rc::Cpu& c, gaddr<char> dst, gaddr<const char> src, uint32_t n);
int32_t strncmp(rc::Cpu& c, gaddr<const char> a, gaddr<const char> b, uint32_t n);
int32_t _stricmp(rc::Cpu& c, gaddr<const char> a, gaddr<const char> b);
int32_t _strnicmp(rc::Cpu& c, gaddr<const char> a, gaddr<const char> b, uint32_t n);
// The character's first or last place in the string, its terminator for a
// character of 0, or null.
gaddr<char> strchr(rc::Cpu& c, gaddr<const char> s, int32_t ch);
gaddr<char> strrchr(rc::Cpu& c, gaddr<const char> s, int32_t ch);
gaddr<void> memcpy(rc::Cpu& c, gaddr<void> dst, gaddr<const void> src, uint32_t n);
gaddr<void> memset(rc::Cpu& c, gaddr<void> dst, int32_t value, uint32_t n);

// Characters and numbers (civ3/crt/ctype.cpp, civ3/crt/convert.cpp).
// isspace gives the ctype table's bit, not 1.
int32_t isspace(rc::Cpu& c, int32_t ch);
int32_t abs(rc::Cpu& c, int32_t v);
gaddr<char> _itoa(rc::Cpu& c, int32_t value, gaddr<char> buffer, int32_t radix);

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

CIV3_NATIVE(cdecl, civ3::crt::strlen, strlen);
CIV3_NATIVE(cdecl, civ3::crt::strcpy, strcpy);
CIV3_NATIVE(cdecl, civ3::crt::strcat, strcat);
CIV3_NATIVE(cdecl, civ3::crt::strncpy, strncpy);
CIV3_NATIVE(cdecl, civ3::crt::strncmp, strncmp);
CIV3_NATIVE(cdecl, civ3::crt::_stricmp, _stricmp);
CIV3_NATIVE(cdecl, civ3::crt::_strnicmp, _strnicmp);
CIV3_NATIVE(cdecl, civ3::crt::strchr, strchr);
CIV3_NATIVE(cdecl, civ3::crt::strrchr, strrchr);
CIV3_NATIVE(cdecl, civ3::crt::memcpy, memcpy);
CIV3_NATIVE(cdecl, civ3::crt::memset, memset);
CIV3_NATIVE(cdecl, civ3::crt::isspace, isspace);
CIV3_NATIVE(cdecl, civ3::crt::abs, abs);
CIV3_NATIVE(cdecl, civ3::crt::_itoa, _itoa);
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
