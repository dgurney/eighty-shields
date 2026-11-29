// MSVC 6 C runtime functions used by game code.
#pragma once

#include "civ3/crt/host.h"
#include "civ3/guest/code.h"
#include "civ3/guest/view.h"

#include <string_view>

namespace civ3 {

// A stream opened through the runtime (civ3/crt/streams.cpp), which the game
// only passes back to the stream functions.
struct CrtFile;

// What _findfirst and _findnext give of a file, `struct _finddata_t`: its
// attributes (0 for FILE_ATTRIBUTE_NORMAL), times as time_t (-1 for none
// that can be one) and size.
struct FindDataLayout {
	uint32_t attrib;                   // 0x000
	int32_t time_create;               // 0x004
	int32_t time_access;               // 0x008
	int32_t time_write;                // 0x00c
	uint32_t size;                     // 0x010
	FixedString<260> name;             // 0x014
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

// Heap allocation. free/operator_delete return the original's eax value for callers that propagate it.
gaddr<void> malloc(uint32_t size);
gaddr<void> realloc(gaddr<void> block, uint32_t size);
Word free(gaddr<void> block);
gaddr<void> operator_new(uint32_t size);
Word operator_delete(gaddr<void> block);

// Platform-backed streams; fflush(nullptr) flushes all writable streams.
gaddr<CrtFile> fopen(gaddr<const char> path, gaddr<const char> mode);
int32_t fclose(gaddr<CrtFile> stream);
uint32_t fread(gaddr<void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> stream);
uint32_t fwrite(gaddr<const void> buffer, uint32_t size, uint32_t count, gaddr<CrtFile> stream);
int32_t fseek(gaddr<CrtFile> stream, int32_t offset, int32_t origin);
int32_t ftell(gaddr<CrtFile> stream);
int32_t fflush(gaddr<CrtFile> stream);
void rewind(gaddr<CrtFile> stream);
gaddr<char> fgets(gaddr<char> buffer, int32_t n, gaddr<CrtFile> stream);
void lock_stream(gaddr<CrtFile> stream);
void unlock_stream(gaddr<CrtFile> stream);
// A formatted write's bytes, put while the caller holds the stream's lock:
// false where the stream fails.
bool put_byte(gaddr<CrtFile> stream, uint8_t byte);
bool put_text(gaddr<CrtFile> stream, std::string_view text);

bool at_eof(gaddr<CrtFile> stream);
uint32_t file_length(gaddr<CrtFile> stream);

// File system operations returning 0 or -1 (no errno). _access checks write bit 2; _chmod only checks existence.
int32_t remove(gaddr<const char> path);
int32_t rename(gaddr<const char> from, gaddr<const char> to);
int32_t _access(gaddr<const char> path, int32_t mode);
int32_t _chmod(gaddr<const char> path, int32_t mode);
int32_t _mkdir(gaddr<const char> path);
int32_t _findfirst(gaddr<const char> pattern, FindData data);
int32_t _findnext(int32_t search, FindData data);
int32_t _findclose(int32_t search);

// Thread-local MSVC 6 LCG state (exposed for value hashing).
uint32_t rand_state();
uint32_t rand();
void srand(uint32_t seed);

using SortCompare = Code<int32_t(gaddr<const void>, gaddr<const void>)>;
void qsort(gaddr<void> array, uint32_t count, uint32_t width, SortCompare compare);
gaddr<char> strncpy_msvc(gaddr<char> dst, gaddr<const char> src, uint32_t count);

// MSVC array construction/destruction helpers.
using ElementFunction = Code<void(gaddr<void>)>;
using VirtualBaseConstructor = Code<void(gaddr<void>, uint32_t)>;
uint32_t eh_vector_constructor_iterator(gaddr<void> array, uint32_t size, int32_t count, ElementFunction ctor, ElementFunction dtor);
uint32_t eh_vector_vb_constructor_iterator(gaddr<void> array, uint32_t size, int32_t count, VirtualBaseConstructor ctor, ElementFunction dtor);
void eh_vector_destructor_iterator(gaddr<void> array, uint32_t size, int32_t count, ElementFunction dtor);

// new[] of elements with a destructor keeps their count in a header before
// them, padded to the elements' alignment.
struct ArrayHeaderLayout {
	int32_t count;
};
struct ArrayHeader : View<ArrayHeader, ArrayHeaderLayout> {
	using View::View;
	CIV3_FIELDS(count)
};
template <class Layout> inline constexpr uint32_t array_header_size = alignof(Layout) > sizeof(int32_t) ? alignof(Layout) : sizeof(int32_t);
// The header of an array that new[] made, from its first element.
template <class Layout, class V> ArrayHeader array_header(gaddr<V> array) {
	return ArrayHeader((array.template as<uint8_t>() - static_cast<int32_t>(array_header_size<Layout>)).template as<ArrayHeader>());
}

} // namespace crt

} // namespace civ3

