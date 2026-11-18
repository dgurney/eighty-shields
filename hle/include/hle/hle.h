// High-level emulation (HLE) of the Win32 API surface used by the game.
//
// Each API is a host function registered under its DLL and symbol name. The
// HLE_API macro declares a stdcall implementation: the body sees `c` (the
// guest CPU at the call), reads arguments with A(i) and returns the value for
// eax; the wrapper pops the return address and arguments like the real API.
#pragma once

#include "rc/runtime.h"

#include <cstdint>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace hle {

using rc::Cpu;

inline uint32_t arg(const Cpu& c, int i) { return rc::rd32(c.mem, c.esp + 4 + 4 * static_cast<uint32_t>(i)); }

struct ApiRegistrar {
	ApiRegistrar(const char* dll, const char* name, rc::HostFn fn) { rc::register_api(dll, name, fn); }
};

#define HLE_CAT2(a, b) a##b
#define HLE_CAT(a, b) HLE_CAT2(a, b)

#define HLE_API(dll, name, nargs) HLE_API_AS(dll, #name, name, nargs)
#define HLE_API_AS(dll, sym, ident, nargs)                                                    \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c);                                     \
	static void HLE_CAT(thunk_, ident)(::rc::Cpu & c) {                                       \
		const uint32_t r_ = HLE_CAT(impl_, ident)(c);                                         \
		c.eax = r_;                                                                           \
		c.esp += 4 + 4 * (nargs);                                                             \
	}                                                                                         \
	static const ::hle::ApiRegistrar HLE_CAT(reg_, ident)(dll, sym, HLE_CAT(thunk_, ident)); \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c)

// cdecl: the caller pops the arguments.
#define HLE_CDECL(dll, name) HLE_CDECL_AS(dll, #name, name)
#define HLE_CDECL_AS(dll, sym, ident)                                                         \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c);                                     \
	static void HLE_CAT(thunk_, ident)(::rc::Cpu & c) {                                       \
		const uint32_t r_ = HLE_CAT(impl_, ident)(c);                                         \
		c.eax = r_;                                                                           \
		c.esp += 4;                                                                           \
	}                                                                                         \
	static const ::hle::ApiRegistrar HLE_CAT(reg_, ident)(dll, sym, HLE_CAT(thunk_, ident)); \
	static uint32_t HLE_CAT(impl_, ident)(::rc::Cpu & c)

#define A(i) ::hle::arg(c, (i))

// ------------------------------------------- host-implemented guest objects
//
// Guest C++ objects whose methods are implemented on the host (the sound.dll
// replacement, Bink buffers, ...) need a vtable in guest memory whose slots
// are thunk addresses. Methods are written as `uint32_t f(rc::Cpu& c)`, read
// `this` from c.ecx and stack arguments with A(i), and are wrapped by one of
// these adapters, which pop the arguments like the real calling convention.

template <uint32_t (*F)(rc::Cpu&), int N> void thiscall(rc::Cpu& c) {
	const uint32_t r = F(c);
	c.eax = r;
	c.esp += 4 + 4 * N;
}
template <uint32_t (*F)(rc::Cpu&), int N> void stdcall(rc::Cpu& c) {
	const uint32_t r = F(c);
	c.eax = r;
	c.esp += 4 + 4 * N;
}
template <uint32_t (*F)(rc::Cpu&)> void cdecl_(rc::Cpu& c) {
	const uint32_t r = F(c);
	c.eax = r;
	c.esp += 4;
}

// Allocates a guest vtable whose slots call the given host functions.
uint32_t make_vtable(std::initializer_list<rc::HostFn> slots, const char* name);

// A DLL implemented on the host: LoadLibraryA(name) returns a module whose
// exports are the given host functions ("#N" names export by ordinal).
void register_host_dll(const char* name, std::initializer_list<std::pair<const char*, rc::HostFn>> exports);

// Guest memory access shorthands.
inline uint8_t* gm() { return rc::mem(); }
// What host code writes to guest memory past the accessors below (memset, a
// file's read), which the stack audit has to hear of (rc/audit.h): `n` bytes
// at `a` were written, and gw gives the place to write them.
inline void written(uint32_t a, size_t n) { RC_AUDIT_WRITE(a, static_cast<uint32_t>(n)); }
inline uint8_t* gw(uint32_t a, size_t n) {
	written(a, n);
	return rc::mem() + a;
}
// What host code reads of guest memory past the accessors (a file's write),
// which the heap audit notes (rc/audit.h).
inline void reading(uint32_t a, size_t n) { RC_AUDIT_HOST_READ(a, static_cast<uint32_t>(n)); }
inline uint32_t rd32(uint32_t a) { return rc::rd32(rc::mem(), a); }
inline uint16_t rd16(uint32_t a) { return rc::rd16(rc::mem(), a); }
inline uint8_t rd8(uint32_t a) { return rc::rd8(rc::mem(), a); }
inline void wr32(uint32_t a, uint32_t v) { rc::wr32(rc::mem(), a, v); }
inline void wr16(uint32_t a, uint16_t v) { rc::wr16(rc::mem(), a, v); }
inline void wr8(uint32_t a, uint8_t v) { rc::wr8(rc::mem(), a, v); }
inline void wrnz32(uint32_t a, uint32_t v) {
	if (a) wr32(a, v);
}
inline std::string cstr(uint32_t a) { return rc::read_cstr(a); }

// Copies `s` into a guest buffer of `size` bytes, always terminating it if
// size > 0. Returns the number of characters copied (excluding the NUL).
uint32_t copy_out(uint32_t buf, uint32_t size, std::string_view s);

// ---------------------------------------------------------- last error

void set_last_error(uint32_t err);
uint32_t last_error();

// Common Win32 error codes.
enum : uint32_t {
	ERROR_SUCCESS = 0,
	ERROR_INVALID_FUNCTION = 1,
	ERROR_FILE_NOT_FOUND = 2,
	ERROR_PATH_NOT_FOUND = 3,
	ERROR_TOO_MANY_OPEN_FILES = 4,
	ERROR_ACCESS_DENIED = 5,
	ERROR_INVALID_HANDLE = 6,
	ERROR_NOT_ENOUGH_MEMORY = 8,
	ERROR_NO_MORE_FILES = 18,
	ERROR_HANDLE_EOF = 38,
	ERROR_NOT_SUPPORTED = 50,
	ERROR_FILE_EXISTS = 80,
	ERROR_INVALID_PARAMETER = 87,
	ERROR_DISK_FULL = 112,
	ERROR_INSUFFICIENT_BUFFER = 122,
	ERROR_INVALID_NAME = 123,
	ERROR_MOD_NOT_FOUND = 126,
	ERROR_PROC_NOT_FOUND = 127,
	ERROR_NEGATIVE_SEEK = 131,
	ERROR_ALREADY_EXISTS = 183,
	ERROR_ENVVAR_NOT_FOUND = 203,
	ERROR_MORE_DATA = 234,
	ERROR_FILE_INVALID = 1006,
	ERROR_NO_MORE_ITEMS = 259,
	ERROR_CALL_NOT_IMPLEMENTED = 120,
};

constexpr uint32_t INVALID_HANDLE_VALUE = 0xFFFFFFFFu;

// ------------------------------------------------- guest allocations

// Memory owned by the HLE layer itself (strings and structures it hands to
// the guest). Never freed by the guest.
uint32_t galloc(uint32_t size, bool zero = true);
void gfree(uint32_t addr);
uint32_t gsize(uint32_t addr); // the size passed to galloc
uint32_t gstrdup(std::string_view s);

// The guest heaps' use, for the debug overlay: a walk of each heap's blocks
// under its lock.
struct HeapStats {
	uint32_t handle;
	bool internal; // galloc's
	uint64_t reserved, used, free, largest_free;
	uint32_t used_blocks, free_blocks;
};
std::vector<HeapStats> heap_stats();
#ifdef CIV3_SHADOW
// The heaps' free blocks, or with `used` their allocations, as (guest
// address, size), in order: what the shadow check takes for freed memory,
// and where it says a byte it can't place is.
std::vector<std::pair<uint32_t, uint32_t>> heap_free_blocks(bool used = false);
#endif

// ------------------------------------------------------- environment

// Install layout, decided at startup.
struct Paths {
	std::string install_root; // host path of the Civ3 Complete directory
	std::string exe_dir;      // host path of the Conquests directory
};
const Paths& paths();
void set_paths(Paths p);

uint64_t ticks_ms(); // monotonic milliseconds since startup
uint32_t tick_count(); // GetTickCount's value, also used for message times

} // namespace hle
