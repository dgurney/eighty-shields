// MSVC 6 C runtime functions used by game code.
#pragma once

#include "civ3/crt/host.h"
#include "civ3/guest/view.h"
#include "civ3/guest/word.h"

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

// MSVC array construction/destruction helpers (without exception unwind):
// each of `count` elements `size` bytes apart from `array`, built or
// destroyed by a function of the element. The constructors' iterators take
// the destructor too, for the unwind they leave out.
namespace detail {
template <class F> struct element_of;
template <class R, class E, class... A> struct element_of<R (*)(E, A...)> {
	using type = E;
};
template <class F> typename element_of<F>::type element(void* array, uint32_t size, uint32_t n) {
	return static_cast<typename element_of<F>::type>(static_cast<void*>(static_cast<uint8_t*>(array) + static_cast<int32_t>(n * size)));
}
} // namespace detail
template <class Destroy> void eh_vector_destructor_iterator(void* array, uint32_t size, int32_t count, Destroy destroy) {
	// Decrements until negative, so INT_MIN wraps to INT_MAX as in the original.
	for (uint32_t n = static_cast<uint32_t>(count) - 1; static_cast<int32_t>(n) >= 0; --n)
		destroy(detail::element<Destroy>(array, size, n));
}
template <class Construct, class Destroy>
uint32_t eh_vector_constructor_iterator(void* array, uint32_t size, int32_t count, Construct construct, Destroy) {
	int32_t index = 0;
	for (; index < count; ++index) construct(detail::element<Construct>(array, size, static_cast<uint32_t>(index)));
	return static_cast<uint32_t>(index);
}
// The same, passing 1 to construct virtual bases (0x0064bdea).
template <class Construct, class Destroy>
uint32_t eh_vector_vb_constructor_iterator(void* array, uint32_t size, int32_t count, Construct construct, Destroy) {
	int32_t index = 0;
	for (; index < count; ++index) construct(detail::element<Construct>(array, size, static_cast<uint32_t>(index)), 1);
	return static_cast<uint32_t>(index);
}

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

} // namespace crt

} // namespace civ3

