// KERNEL32: process, environment, modules, errors and diagnostics.

#include "hle/clock.h"
#include "hle/hle.h"
#include "hle/objects.h"
#include "platform/vfs.h"


#include <chrono>
#include <cstring>
#include <map>
#include <mutex>
#include <vector>

namespace hle {

namespace {
Paths g_paths;
uint32_t g_cmdline = 0;
uint32_t g_env_a = 0, g_env_w = 0;
uint32_t g_unhandled_filter = 0;

const char* const kSystemDlls[] = {"kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll", "winmm.dll",
                                    "ole32.dll", "shell32.dll", "comdlg32.dll", "wsock32.dll", "ws2_32.dll",
                                    "opengl32.dll", "ntdll.dll", "msvcrt.dll", "binkw32.dll", "steam_api.dll",
                                    "ifc23.dll", "version.dll", "imm32.dll"};

std::string lower(std::string s) {
	for (auto& ch : s) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
	return s;
}

std::string base_name(std::string_view p) {
	std::string s(p);
	if (auto k = s.find_last_of("\\/"); k != std::string::npos) s = s.substr(k + 1);
	if (s.find('.') == std::string::npos) s += ".dll";
	return lower(s);
}

std::map<std::string, std::vector<std::pair<std::string, rc::HostFn>>>& host_dlls() {
	static std::map<std::string, std::vector<std::pair<std::string, rc::HostFn>>> m;
	return m;
}

rc::LoadedModule* system_module(const std::string& name) {
	if (auto* m = rc::find_loaded_module(name)) return m;
	if (auto it = host_dlls().find(name); it != host_dlls().end()) {
		auto* m = rc::add_host_module(name, {});
		for (auto& [ename, fn] : it->second) m->exports.emplace_back(ename, rc::make_thunk(fn, ename.c_str()));
		return m;
	}
	for (const char* s : kSystemDlls) {
		if (name == s) {
			auto* m = rc::add_host_module(name, {});
			m->api_backed = true;
			return m;
		}
	}
	return nullptr;
}

std::string module_guest_path(rc::LoadedModule* m) {
	if (m->desc) return platform::vfs::to_guest(m->path);
	return "C:\\Windows\\System32\\" + m->name;
}

} // namespace

void register_host_dll(const char* name, std::initializer_list<std::pair<const char*, rc::HostFn>> exports) {
	auto& v = host_dlls()[lower(name)];
	for (auto& [n, fn] : exports) v.emplace_back(n, fn);
}

uint32_t make_vtable(std::initializer_list<rc::HostFn> slots, const char* name) {
	const uint32_t vt = galloc(4 * static_cast<uint32_t>(slots.size()));
	uint32_t i = 0;
	for (rc::HostFn fn : slots) {
		const std::string n = std::string(name) + "[" + std::to_string(i) + "]";
		wr32(vt + 4 * i++, fn ? rc::make_thunk(fn, n.c_str()) : 0);
	}
	return vt;
}

const Paths& paths() { return g_paths; }
void set_paths(Paths p) { g_paths = std::move(p); }
uint64_t ticks_ms() { return clock::now_us() / 1000; }

uint32_t copy_out(uint32_t buf, uint32_t size, std::string_view s) {
	if (!buf || !size) return 0;
	const uint32_t n = std::min<uint32_t>(static_cast<uint32_t>(s.size()), size - 1);
	std::memcpy(gw(buf, n), s.data(), n);
	wr8(buf + n, 0);
	return n;
}

void set_last_error(uint32_t err) {
	if (auto* t = rc::current_thread()) wr32(t->teb + 0x34, err);
}
uint32_t last_error() {
	auto* t = rc::current_thread();
	return t ? rd32(t->teb + 0x34) : 0;
}

uint32_t gstrdup(std::string_view s) {
	const uint32_t a = galloc(static_cast<uint32_t>(s.size()) + 1, false);
	rc::write_cstr(a, s);
	return a;
}

// ------------------------------------------------------------ version

HLE_API("kernel32", GetVersion, 0) {
	return 0x0A280105; // Windows XP SP3: build 2600, 5.1
}

HLE_API("kernel32", GetVersionExA, 1) {
	const uint32_t p = A(0);
	const uint32_t sz = rd32(p);
	if (sz < 148) return 0;
	std::memset(gw(p + 4, sz - 4), 0, sz - 4);
	wr32(p + 4, 5);    // major
	wr32(p + 8, 1);    // minor
	wr32(p + 12, 2600); // build
	wr32(p + 16, 2);   // VER_PLATFORM_WIN32_NT
	rc::write_cstr(p + 20, "Service Pack 3");
	return 1;
}

// ------------------------------------------------- command line, environment

HLE_API("kernel32", GetCommandLineA, 0) {
	if (!g_cmdline) g_cmdline = gstrdup("\"" + std::string(platform::vfs::kInstallRoot) + "\\Conquests\\Civ3Conquests.exe\"");
	return g_cmdline;
}

HLE_API("kernel32", GetStartupInfoA, 1) {
	const uint32_t p = A(0);
	std::memset(gw(p, 68), 0, 68);
	wr32(p, 68);
	return 0;
}

HLE_API("kernel32", GetEnvironmentStrings, 0) {
	if (!g_env_a) {
		static const char env[] = "WINDIR=C:\\Windows\0SystemRoot=C:\\Windows\0\0";
		g_env_a = galloc(sizeof env);
		std::memcpy(gw(g_env_a, sizeof env), env, sizeof env);
	}
	return g_env_a;
}

HLE_API("kernel32", GetEnvironmentStringsW, 0) {
	if (!g_env_w) {
		static const char env[] = "WINDIR=C:\\Windows\0SystemRoot=C:\\Windows\0\0";
		g_env_w = galloc(2 * sizeof env);
		for (size_t i = 0; i < sizeof env; ++i) wr16(g_env_w + 2 * static_cast<uint32_t>(i), static_cast<uint8_t>(env[i]));
	}
	return g_env_w;
}

HLE_API("kernel32", FreeEnvironmentStringsA, 1) { return 1; }
HLE_API("kernel32", FreeEnvironmentStringsW, 1) { return 1; }

// The VC6 runtime of GOG's binaries asks for __MSVCRT_HEAP_SELECT; the
// environment above has nothing else either.
HLE_API("kernel32", GetEnvironmentVariableA, 3) {
	RC_DEBUG("GetEnvironmentVariableA(%s)", cstr(A(0)).c_str());
	set_last_error(ERROR_ENVVAR_NOT_FOUND);
	return 0;
}

HLE_API("kernel32", SetEnvironmentVariableA, 2) {
	RC_DEBUG("SetEnvironmentVariableA(%s, %s)", cstr(A(0)).c_str(), A(1) ? cstr(A(1)).c_str() : "(null)");
	return 1;
}

// ---------------------------------------------------------------- errors

HLE_API("kernel32", GetLastError, 0) { return last_error(); }
HLE_API("kernel32", SetLastError, 1) {
	set_last_error(A(0));
	return 0;
}

HLE_API("kernel32", SetUnhandledExceptionFilter, 1) {
	const uint32_t prev = g_unhandled_filter;
	g_unhandled_filter = A(0);
	return prev;
}

HLE_API("kernel32", UnhandledExceptionFilter, 1) {
	RC_ERROR("UnhandledExceptionFilter called");
	return 0; // EXCEPTION_CONTINUE_SEARCH
}

HLE_API("kernel32", OutputDebugStringA, 1) {
	std::string s = cstr(A(0));
	while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
	if (!s.empty()) RC_INFO("OutputDebugStringA: %s", s.c_str());
	return 0;
}

// PF_FLOATING_POINT_PRECISION_ERRATA (the Pentium FDIV bug) and friends: no.
HLE_API("kernel32", IsProcessorFeaturePresent, 1) { return 0; }

HLE_API("kernel32", IsBadReadPtr, 2) { return (A(1) == 0 || rc::vm_is_committed(A(0), A(1))) ? 0 : 1; }
HLE_API("kernel32", IsBadWritePtr, 2) { return (A(1) == 0 || rc::vm_is_committed(A(0), A(1))) ? 0 : 1; }
HLE_API("kernel32", IsBadCodePtr, 1) { return (rc::lookup_function(A(0)) || rc::vm_is_committed(A(0), 1)) ? 0 : 1; }

// ------------------------------------------------------------- process

HLE_API("kernel32", GetCurrentProcess, 0) { return CURRENT_PROCESS; }
HLE_API("kernel32", GetCurrentThreadId, 0) { return rc::current_thread_id(); }
HLE_API("kernel32", ExitProcess, 1) { rc::process_exit(A(0)); }

HLE_API("kernel32", TerminateProcess, 2) {
	if (A(0) == CURRENT_PROCESS) rc::process_exit(A(1));
	return 0;
}

HLE_API("kernel32", GetProcessAffinityMask, 3) {
	wrnz32(A(1), 1);
	wrnz32(A(2), 1);
	return 1;
}
HLE_API("kernel32", SetProcessAffinityMask, 2) { return 1; }

HLE_API("kernel32", OpenProcess, 3) {
	RC_DEBUG("OpenProcess(%08x, %u, %u)", A(0), A(1), A(2));
	set_last_error(ERROR_INVALID_PARAMETER);
	return 0;
}

// Toolhelp: the snapshot contains just this process.
struct Snapshot : KObject {
	uint32_t pos = 0;
	const char* kind() const override { return "snapshot"; }
};

HLE_API("kernel32", CreateToolhelp32Snapshot, 2) { return handle_new(std::make_shared<Snapshot>()); }

static uint32_t process_entry(uint32_t h, uint32_t p, bool first) {
	auto s = handle_as<Snapshot>(h);
	if (!s) return 0;
	if (first) s->pos = 0;
	if (s->pos++ > 0) {
		set_last_error(ERROR_NO_MORE_FILES);
		return 0;
	}
	const uint32_t size = rd32(p);
	std::memset(gw(p + 4, size - 4), 0, size - 4);
	wr32(p + 8, 0x1000);  // th32ProcessID
	wr32(p + 20, 1);      // cntThreads
	wr32(p + 28, 8);      // pcPriClassBase
	rc::write_cstr(p + 36, "Civ3Conquests.exe");
	return 1;
}
HLE_API("kernel32", Process32First, 2) { return process_entry(A(0), A(1), true); }
HLE_API("kernel32", Process32Next, 2) { return process_entry(A(0), A(1), false); }

// ------------------------------------------------------------- modules

HLE_API("kernel32", GetModuleHandleA, 1) {
	if (!A(0)) return 0x400000;
	const std::string n = base_name(cstr(A(0)));
	if (n == "civ3conquests.exe") return 0x400000;
	if (auto* m = system_module(n)) return m->base;
	set_last_error(ERROR_MOD_NOT_FOUND);
	return 0;
}

HLE_API("kernel32", GetModuleFileNameA, 3) {
	const uint32_t h = A(0), buf = A(1), size = A(2);
	std::string path = std::string(platform::vfs::kInstallRoot) + "\\Conquests\\Civ3Conquests.exe";
	if (h && h != 0x400000) {
		auto* m = rc::module_by_base(h);
		if (!m) {
			set_last_error(ERROR_MOD_NOT_FOUND);
			return 0;
		}
		path = module_guest_path(m);
	}
	return copy_out(buf, size, path);
}

uint32_t load_library(const std::string& requested) {
	const std::string n = base_name(requested);
	if (auto* m = rc::find_loaded_module(n)) return m->base;
	if (const rc::ModuleDesc* d = rc::find_registered_module(n)) {
		auto host = platform::vfs::to_host(platform::vfs::absolute(requested.find_first_of("\\/") == std::string::npos
		                                           ? std::string(platform::vfs::kInstallRoot) + "\\Conquests\\" + d->name
		                                           : requested));
		std::error_code ec;
		if (!host || !std::filesystem::exists(*host, ec)) host = platform::vfs::to_host(std::string(platform::vfs::kInstallRoot) + "\\Conquests\\" + d->name);
		rc::LoadedModule* m = rc::map_module(d, *host);
		m->initialised = true;
		RC_INFO("running DllMain of %s", d->name);
		rc::guest_call(d->entry, {m->base, 1, 0});
		return m->base;
	}
	if (auto* m = system_module(n)) return m->base;
	RC_INFO("LoadLibrary(%s): not available", requested.c_str());
	set_last_error(ERROR_MOD_NOT_FOUND);
	return 0;
}

HLE_API("kernel32", LoadLibraryA, 1) { return load_library(cstr(A(0))); }

HLE_API("kernel32", FreeLibrary, 1) {
	// The game frees jgl.dll before static destructors that still use it, so
	// modules are never really unloaded.
	return 1;
}

HLE_API("kernel32", GetProcAddress, 2) {
	auto* m = A(0) == 0x400000 ? nullptr : rc::module_by_base(A(0));
	const uint32_t name_ptr = A(1);
	if (!m) {
		set_last_error(ERROR_INVALID_HANDLE);
		return 0;
	}
	const std::string name = name_ptr < 0x10000 ? "#" + std::to_string(name_ptr) : cstr(name_ptr);
	if (uint32_t a = rc::module_export(m, name)) return a;
	if (m->api_backed) {
		if (rc::HostFn fn = rc::find_api(m->name, name)) return rc::make_thunk(fn, name.c_str());
	}
	RC_INFO("GetProcAddress(%s, %s): not found", m->name.c_str(), name.c_str());
	set_last_error(ERROR_PROC_NOT_FOUND);
	return 0;
}

// ------------------------------------------------------------ exceptions

// Guest exceptions are fatal (docs/ARCHITECTURE.md, "Exceptions"): nothing in
// the game catches what it raises, so RaiseException is where it ends, as
// the original does after the C runtime's unhandled-exception filter calls
// terminate(). A C++ throw (_CxxThrowException's code, MSVC's magic number,
// then the object and its ThrowInfo) is reported by the thrown type's
// decorated name: ".H" for the int the game throws, else a class derived
// from `exception`, whose message is its second dword.
namespace {
constexpr uint32_t kCxxExceptionCode = 0xE06D7363, kCxxMagic = 0x19930520;

void report_cxx_throw(uint32_t object, uint32_t throw_info) {
	const uint32_t types = throw_info ? rd32(throw_info + 12) : 0;
	const uint32_t type = types && rd32(types) ? rd32(rd32(types + 4) + 4) : 0;
	if (!type) {
		RC_ERROR("C++ exception: object %08x, ThrowInfo %08x without types", object, throw_info);
		return;
	}
	const std::string name = cstr(type + 8);
	if (name == ".H") {
		RC_ERROR("C++ exception: int %d", static_cast<int32_t>(rd32(object)));
	} else {
		const uint32_t what = rd32(object + 4);
		RC_ERROR("C++ exception: %s (\"%s\")", name.c_str(), what ? cstr(what).c_str() : "");
	}
}
} // namespace

HLE_API("kernel32", RaiseException, 4) {
	const uint32_t code = A(0), flags = A(1), nargs = A(2), args = A(3);
	RC_ERROR("RaiseException(code=%08x, flags=%x, nargs=%u)", code, flags, nargs);
	for (uint32_t i = 0; i < nargs && i < 8; ++i) RC_ERROR("  arg[%u] = %08x", i, rd32(args + 4 * i));
	if (code == kCxxExceptionCode && nargs == 3 && rd32(args) == kCxxMagic) {
		report_cxx_throw(rd32(args + 4), rd32(args + 8));
		rc::trap(c, rd32(c.esp), "uncaught C++ exception (guest exceptions are fatal)");
	}
	rc::trap(c, rd32(c.esp), "RaiseException (guest exceptions are fatal)");
}

HLE_API("kernel32", RtlUnwind, 4) {
	rc::trap(c, rd32(c.esp), "RtlUnwind (guest exceptions are fatal)");
}

} // namespace hle
