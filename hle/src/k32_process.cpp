#include "platform/host/process.h"
#include "hle/hle.h"
#include "platform/process.h"
#include "platform/module.h"
#include "platform/lifetime.h"
#include "platform/objects.h"

namespace hle {
using namespace platform::sync;

// Guest exceptions are fatal (docs/ARCHITECTURE.md, "Exceptions"): nothing in
// the game catches what it raises, so RaiseException is where it ends, as
// the original does after the C runtime's unhandled-exception filter calls
// terminate(). A C++ throw (_CxxThrowException's code, MSVC's magic number,
// then the object and its ThrowInfo) ends as the platform ends one that the
// hand-written code throws (platform::process::uncaught_throw), with what the
// object says: the int the game throws, else that of a class derived from
// `exception`, its message, the second dword.
namespace {
constexpr uint32_t kCxxExceptionCode = 0xE06D7363, kCxxMagic = 0x19930520;

[[noreturn]] void end_cxx_throw(rc::Cpu& c, uint32_t object, uint32_t throw_info) {
	const uint32_t types = throw_info ? rd32(throw_info + 12) : 0;
	const uint32_t type = types && rd32(types) ? rd32(rd32(types + 4) + 4) : 0;
	std::string what;
	if (type && cstr(type + 8) == ".H") what = std::to_string(static_cast<int32_t>(rd32(object)));
	else if (type) what = rd32(object + 4) ? cstr(rd32(object + 4)) : "";
	platform::process::uncaught_throw(c, rd32(c.esp), object, throw_info, what);
}
} // namespace

static uint32_t g_unhandled_filter = 0;
static uint32_t g_env_a = 0, g_env_w = 0;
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

HLE_API("kernel32", GetCommandLineA, 0) { return platform::process::command_line(c); }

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

HLE_API("kernel32", GetEnvironmentVariableA, 3) {
	RC_DEBUG("GetEnvironmentVariableA(%s)", cstr(A(0)).c_str());
	set_last_error(ERROR_ENVVAR_NOT_FOUND);
	return 0;
}

HLE_API("kernel32", SetEnvironmentVariableA, 2) {
	RC_DEBUG("SetEnvironmentVariableA(%s, %s)", cstr(A(0)).c_str(), A(1) ? cstr(A(1)).c_str() : "(null)");
	return 1;
}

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
	platform::process::debug_output(c, A(0) ? reinterpret_cast<const char*>(c.mem + A(0)) : nullptr);
	return 0;
}

HLE_API("kernel32", IsProcessorFeaturePresent, 1) { return 0; }

HLE_API("kernel32", IsBadReadPtr, 2) { return (A(1) == 0 || rc::vm_is_committed(A(0), A(1))) ? 0 : 1; }

HLE_API("kernel32", IsBadWritePtr, 2) { return (A(1) == 0 || rc::vm_is_committed(A(0), A(1))) ? 0 : 1; }

HLE_API("kernel32", IsBadCodePtr, 1) { return (rc::lookup_function(A(0)) || rc::vm_is_committed(A(0), 1)) ? 0 : 1; }

HLE_API("kernel32", GetCurrentProcess, 0) { return CURRENT_PROCESS; }

HLE_API("kernel32", GetCurrentThreadId, 0) { return platform::host::current_thread_id(); }

HLE_API("kernel32", ExitProcess, 1) { platform::lifetime::terminate(c, A(0)); return 0; }

HLE_API("kernel32", TerminateProcess, 2) {
	if (A(0) == CURRENT_PROCESS) platform::host::process_exit(A(1));
	return 0;
}

HLE_API("kernel32", GetProcessAffinityMask, 3) {
	wrnz32(A(1), 1);
	wrnz32(A(2), 1);
	return 1;
}

HLE_API("kernel32", SetProcessAffinityMask, 2) { return 1; }

HLE_API("kernel32", GetModuleHandleA, 1) { return find_module(c, A(0)); }

HLE_API("kernel32", GetModuleFileNameA, 3) { return platform::module::file_name(c, A(0), A(1), A(2)); }

HLE_API("kernel32", LoadLibraryA, 1) { return platform::module::open(c, A(0)); }

HLE_API("kernel32", FreeLibrary, 1) {
	platform::module::close(c, A(0));
	return 1;
}

HLE_API("kernel32", GetProcAddress, 2) {
	return A(1) < 0x10000 ? platform::module::ordinal(c, A(0), static_cast<uint16_t>(A(1)))
	                       : platform::module::symbol(c, A(0), A(1));
}

HLE_API("kernel32", RaiseException, 4) {
	const uint32_t code = A(0), flags = A(1), nargs = A(2), args = A(3);
	RC_ERROR("RaiseException(code=%08x, flags=%x, nargs=%u)", code, flags, nargs);
	for (uint32_t i = 0; i < nargs && i < 8; ++i) RC_ERROR("  arg[%u] = %08x", i, rd32(args + 4 * i));
	if (code == kCxxExceptionCode && nargs == 3 && rd32(args) == kCxxMagic) {
		end_cxx_throw(c, rd32(args + 4), rd32(args + 8));
	}
	rc::trap(c, rd32(c.esp), "RaiseException (guest exceptions are fatal)");
}

HLE_API("kernel32", RtlUnwind, 4) {
	rc::trap(c, rd32(c.esp), "RtlUnwind (guest exceptions are fatal)");
}

} // namespace hle
