// Runtime services for recompiled guest code: guest address space, module
// loading, indirect-call dispatch, guest threads and host<->guest calls.
#pragma once

#include "rc/guest.h"
#include "rc/log.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace rc {

// -------------------------------------------------------- address space

// The 4 GiB guest address space, reserved at startup.
uint8_t* mem();
void memory_init();

enum Prot : uint32_t { prot_none = 0, prot_read = 1, prot_write = 2, prot_rw = 3 };

// Reserves (and optionally commits) a region of guest address space.
// `at` == 0 picks a free address. Granularity is 64 KiB, like Windows.
uint32_t vm_reserve(uint32_t at, uint32_t size, const char* tag);
void vm_commit(uint32_t addr, uint32_t size, Prot prot = prot_rw);
void vm_decommit(uint32_t addr, uint32_t size);
bool vm_release(uint32_t addr); // false if addr is not a region base
struct VmRegion {
	uint32_t base = 0, size = 0;
	const char* tag = "";
};
// Region containing `addr`, if any.
bool vm_query(uint32_t addr, VmRegion* out);
bool vm_is_committed(uint32_t addr, uint32_t size);
std::vector<VmRegion> vm_regions();
#ifdef CIV3_SHADOW
// How many times the address space has changed (a reserve, commit, decommit
// or release), which tells the shadow check's list of committed pages that
// it is stale.
uint64_t vm_changes();
#endif

template <class T> inline T* gptr(uint32_t a) { return reinterpret_cast<T*>(mem() + a); }
std::string read_cstr(uint32_t a, size_t max = 1 << 20);
std::u16string read_wstr(uint32_t a, size_t max = 1 << 20);
void write_cstr(uint32_t a, std::string_view s); // includes terminator

// FNV-1a 64; pass a previous result as `h` to hash data in pieces.
constexpr uint64_t kFnvBasis = 0xCBF29CE484222325ull;
uint64_t fnv1a64(const void* data, size_t n, uint64_t h = kFnvBasis);

// -------------------------------------------------- host functions/thunks

// Gives a host function a guest-callable address (inside the thunk area).
uint32_t make_thunk(HostFn fn, const char* name);
const char* thunk_name(uint32_t addr);

// Registry of guest function addresses -> host implementations.
void register_function(uint32_t addr, HostFn fn);
HostFn lookup_function(uint32_t addr);

// ----------------------------------------------------------- host APIs

// Host implementation of an imported API, looked up by DLL and symbol name.
struct ApiEntry {
	const char* dll;
	const char* name;
	HostFn fn;
};
void register_api(const char* dll, const char* name, HostFn fn);
HostFn find_api(std::string_view dll, std::string_view name);

// --------------------------------------------------------------- modules

struct LoadedModule {
	const ModuleDesc* desc = nullptr; // null for host-implemented modules
	std::string name;
	uint32_t base = 0, size = 0;
	std::filesystem::path path;
	std::vector<std::pair<std::string, uint32_t>> exports;
	bool initialised = false;
	// System DLL stand-ins: GetProcAddress resolves through the API registry.
	bool api_backed = false;
};

// Registers a recompiled module so LoadLibrary can find it by file name.
void register_module(const ModuleDesc* desc);
// Maps a recompiled module's image from its original PE file and resolves
// imports. Does not run its entry point.
LoadedModule* map_module(const ModuleDesc* desc, const std::filesystem::path& file);
LoadedModule* find_loaded_module(std::string_view name);
LoadedModule* module_by_base(uint32_t base);
const ModuleDesc* find_registered_module(std::string_view file_name);
// A pseudo-module whose exports are host functions (e.g. our sound.dll).
LoadedModule* add_host_module(std::string_view name, std::initializer_list<std::pair<const char*, HostFn>> exports);
uint32_t module_export(LoadedModule* mod, std::string_view name);
std::vector<LoadedModule*> loaded_modules();

// --------------------------------------------------------------- threads

struct GuestThread {
	Cpu cpu;
	uint32_t id = 0;
	uint32_t teb = 0;
	uint32_t stack_base = 0, stack_size = 0;
	uint32_t handle = 0; // HLE handle, if any
	std::string name;
};

GuestThread* current_thread();
// Creates the guest-side state (stack, TEB) for the calling host thread.
GuestThread* attach_thread(uint32_t stack_size, const char* name);
void detach_thread();
uint32_t current_thread_id();

// Calls guest code. `args` are pushed right to left; for cdecl the caller
// cleans up, for stdcall the callee does. Returns eax.
enum class CallConv { cdecl_, stdcall_ };
uint32_t guest_call(uint32_t addr, std::initializer_list<uint32_t> args, CallConv cc = CallConv::stdcall_);
uint32_t guest_call(Cpu& c, uint32_t addr, std::initializer_list<uint32_t> args, CallConv cc = CallConv::stdcall_);
// How many bytes below its esp a call into guest code fills with the call
// guard's byte, before the call and after it (civ3/guest/call_guard.h), so that a
// hand-written caller's local kept below its esp across a host call that
// reaches guest code reads the fill: 0, the default, for none.
inline uint32_t guest_call_scribble = 0;

// Time source for rdtsc, in nanoseconds (defaults to the host's monotonic
// clock; the HLE substitutes its virtual clock in deterministic mode).
void set_rdtsc_source(uint64_t (*now_ns)());

// Called when the guest exits the process. It skips static destructors, so
// host state that must not outlive the process (files in shared directories)
// is cleaned up by functions registered with at_process_exit.
[[noreturn]] void process_exit(uint32_t code);
void at_process_exit(void (*fn)());

// Reports guest access violations with the guest's state; call once at startup.
void install_fault_handler();

// Whether this process is the shadow check's copy of the game (CIV3_SHADOW,
// civ3/state/shadow.cpp), a fork in which a hand-written function's original
// runs: what would leave the process (the display, the script's outputs, the
// control socket, files outside the overlay) does nothing there. Always false
// outside shadow builds.
#ifdef CIV3_SHADOW
bool in_shadow_copy();
// Makes this process the copy: process_exit calls `ended` instead of the
// exit functions, which would write the session's logs.
void enter_shadow_copy(void (*ended)(uint32_t code));
#else
constexpr bool in_shadow_copy() { return false; }
#endif

} // namespace rc
