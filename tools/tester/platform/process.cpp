// The platform's process API (platform/process.h) on the same guest stubs as
// the originals' Win32 calls, so that the call log has the lock's name and
// handle, and the debugger's text.
#include "platform/process.h"
#include "civ3/override.h"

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

void debug_output(rc::Cpu& c, uint32_t text) { civ3::platform_import(c, civ3::imports::OutputDebugStringA, {text}); }

void make_guid(rc::Cpu& c, uint32_t destination) {
	civ3::platform_import(c, civ3::imports::CoCreateGuid, {destination});
}
} // namespace platform::process
