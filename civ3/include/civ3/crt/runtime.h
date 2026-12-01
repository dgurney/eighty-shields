// MSVC 6 C runtime functions used by game code.
#pragma once

#include "civ3/crt/host.h"
#include "civ3/classes.h"
#include "civ3/word.h"

#include <string_view>

namespace civ3 {

// A stream opened through the runtime (civ3/crt/streams.cpp), which the game
// only passes back to the stream functions.
struct CrtFile;

// What _findfirst and _findnext give of a file, `struct _finddata_t`: its
// attributes (0 for FILE_ATTRIBUTE_NORMAL), times as time_t (-1 for none
// that can be one) and size.
struct FindData {
	uint32_t attrib;                   // 0x000
	int32_t time_create;               // 0x004
	int32_t time_access;               // 0x008
	int32_t time_write;                // 0x00c
	uint32_t size;                     // 0x010
	FixedString<260> name;             // 0x014
	CIV3_FIELDS(attrib, time_create, time_access, time_write, size, name)
};
static_assert(offsetof(FindData, time_create) == 0x004);
static_assert(offsetof(FindData, time_access) == 0x008);
static_assert(offsetof(FindData, time_write) == 0x00c);
static_assert(offsetof(FindData, size) == 0x010);
static_assert(offsetof(FindData, name) == 0x014);
static_assert(sizeof(FindData) == 0x118);

namespace crt {

// Heap allocation. free/operator_delete return the original's eax value for callers that propagate it.
void* malloc(uint32_t size);
void* realloc(void* block, uint32_t size);
Word free(void* block);
void* operator_new(uint32_t size);
Word operator_delete(void* block);

// Platform-backed streams; fflush(nullptr) flushes all writable streams.
CrtFile* fopen(const char* path, const char* mode);
int32_t fclose(CrtFile* stream);
uint32_t fread(void* buffer, uint32_t size, uint32_t count, CrtFile* stream);
uint32_t fwrite(const void* buffer, uint32_t size, uint32_t count, CrtFile* stream);
int32_t fseek(CrtFile* stream, int32_t offset, int32_t origin);
int32_t ftell(CrtFile* stream);
int32_t fflush(CrtFile* stream);
void rewind(CrtFile* stream);
char* fgets(char* buffer, int32_t n, CrtFile* stream);
void lock_stream(CrtFile* stream);
void unlock_stream(CrtFile* stream);
// A formatted write's bytes, put while the caller holds the stream's lock:
// false where the stream fails.
bool put_byte(CrtFile* stream, uint8_t byte);
bool put_text(CrtFile* stream, std::string_view text);

bool at_eof(CrtFile* stream);
uint32_t file_length(CrtFile* stream);

// File system operations returning 0 or -1 (no errno). _access checks write bit 2; _chmod only checks existence.
int32_t remove(const char* path);
int32_t rename(const char* from, const char* to);
int32_t _access(const char* path, int32_t mode);
int32_t _chmod(const char* path, int32_t mode);
int32_t _mkdir(const char* path);
int32_t _findfirst(const char* pattern, FindData* data);
int32_t _findnext(int32_t search, FindData* data);
int32_t _findclose(int32_t search);

// Thread-local MSVC 6 LCG state (exposed for value hashing).
uint32_t rand_state();
uint32_t rand();
void srand(uint32_t seed);

using SortCompare = int32_t (*)(const void*, const void*);
void qsort(void* array, uint32_t count, uint32_t width, SortCompare compare);
char* strncpy_msvc(char* dst, const char* src, uint32_t count);

// new[] of elements with a destructor keeps their count in a header before
// them, padded to the elements' alignment.
struct ArrayHeader {
	int32_t count;
	CIV3_FIELDS(count)
};

template <class Layout> inline constexpr uint32_t array_header_size = alignof(Layout) > sizeof(int32_t) ? alignof(Layout) : sizeof(int32_t);
// The header of an array that new[] made, from its first element.
template <class Layout, class V> ArrayHeader* array_header(V* array) {
	return reinterpret_cast<ArrayHeader*>(reinterpret_cast<uint8_t*>(array) - static_cast<int32_t>(array_header_size<Layout>));
}

// new[] of `count` elements with a destructor: the block (its size of the
// count taken unsigned, as the original's multiply does) with the header
// first, then each element constructed in order, none for a count below 1.
// Its first element, or null where the heap gives no block.
template <class T> T* new_array(int32_t count) {
	void* const block = operator_new(static_cast<uint32_t>(count) * uint32_t{sizeof(T)} + array_header_size<T>);
	if (!block) return nullptr;
	new (block) ArrayHeader{count};
	uint8_t* const elements = static_cast<uint8_t*>(block) + array_header_size<T>;
	for (int32_t k = 0; k < count; ++k) new (elements + static_cast<size_t>(k) * sizeof(T)) T;
	return std::launder(reinterpret_cast<T*>(elements));
}
// A static array's elements constructed in order, and destroyed from the
// last, as the C runtime's array iterators do.
template <class T, size_t N> void construct_array(T (&array)[N]) {
	for (T& element : array) new (&element) T;
}
template <class T, size_t N> void destroy_array(T (&array)[N]) {
	for (size_t k = N; k-- > 0;) std::destroy_at(&array[k]);
}
// The elements of an array that new_array made, each destroyed from the
// last, its block kept (a vector deleting destructor without its free).
template <class T> void destroy_array_elements(T* first) {
	for (int32_t k = array_header<T>(first)->count; k-- > 0;) std::destroy_at(first + k);
}
// delete[] of what new_array made: its elements destroyed, from the last,
// then the block freed with its header. operator delete's eax.
template <class T> Word delete_array(T* first) {
	destroy_array_elements(first);
	return operator_delete(array_header<T>(first));
}

} // namespace crt

} // namespace civ3

