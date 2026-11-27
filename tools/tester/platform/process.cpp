// The platform's process API (platform/process.h) on the same guest stubs as
// the originals' Win32 calls, so that the call log has the lock's name and
// handle, and the debugger's text; and the process's fatal ends on the stubs
// of the C runtime's functions that the originals call there,
// _CxxThrowException and _amsg_exit, which end the state as those calls do.
#include "platform/process.h"
#include "civ3/guest/override.h"
#include "civ3/guest/jgl_override.h"

// The tester's stubs of the two, which take the names that overrides.toml
// gives them (`recompiled = true`) as the tester's other stubs do
// (tools/tester/crates/gen-core/src/generate.rs, prepare).
void civ3_cxx_throw_exception(rc::Cpu& c);
void civ3__amsg_exit(rc::Cpu& c);

namespace platform::process {

// ERROR_ALREADY_EXISTS, which CreateMutexA leaves where the name was taken.
constexpr uint32_t already_exists = 0xb7;

uint32_t lock_instance(rc::Cpu& c, uint32_t name, bool& running) {
	const uint32_t handle = civ3::platform_import(c, civ3::imports::CreateMutexA, {0, 1, name});
	running = handle && civ3::platform_import(c, civ3::imports::GetLastError) == already_exists;
	return handle;
}

uint32_t unlock_instance(rc::Cpu& c, uint32_t handle) { return civ3::platform_import(c, civ3::imports::ReleaseMutex, {handle}); }

uint32_t command_line(rc::Cpu& c) { return civ3::platform_import(c, civ3::imports::GetCommandLineA); }

void debug_output(rc::Cpu& c, const char* text) { civ3::platform_import(c, civ3::imports::OutputDebugStringA, {civ3::to_platform(civ3::pointer_from_host<const char>(c, text))}); }

uint32_t format_last_error(rc::Cpu& c, uint32_t buffer, uint32_t size) {
	// FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, LANG_USER_DEFAULT.
	const uint32_t error = civ3::platform_import(c, jgl::imports::GetLastError);
	return civ3::platform_import(c, jgl::imports::FormatMessageA, {0x1200, 0, error, 0x400, buffer, size, 0});
}

void make_guid(rc::Cpu& c, uint32_t destination) {
	civ3::platform_import(c, civ3::imports::CoCreateGuid, {destination});
}

void uncaught_throw(rc::Cpu& c, uint32_t at, uint32_t object, uint32_t throw_info, std::string_view) {
	civ3::call(c, civ3_cxx_throw_exception, {object, throw_info});
	rc::trap(c, at, "_CxxThrowException's stub returned");
}

void runtime_error(rc::Cpu& c, uint32_t number, std::string_view) {
	civ3::call(c, civ3__amsg_exit, {number});
	rc::trap(c, rc::rd32(c.mem, c.esp), "_amsg_exit's stub returned");
}
} // namespace platform::process
