#include "platform/sync.h"
#include "civ3/guest/override.h"

namespace platform::sync {
void initialize(rc::Cpu& c, uint32_t section) {
	civ3::platform_import(c, civ3::imports::InitializeCriticalSection, {section});
}
void destroy(rc::Cpu& c, uint32_t section) {
	civ3::platform_import(c, civ3::imports::DeleteCriticalSection, {section});
}
void enter(rc::Cpu& c, uint32_t section) {
	civ3::platform_import(c, civ3::imports::EnterCriticalSection, {section});
}
void leave(rc::Cpu& c, uint32_t section) {
	civ3::platform_import(c, civ3::imports::LeaveCriticalSection, {section});
}
bool signal_event(rc::Cpu& c, uint32_t handle, bool set) {
	return civ3::platform_import(c, set ? civ3::imports::SetEvent : civ3::imports::ResetEvent, {handle}) != 0;
}
uint32_t wait_handles(rc::Cpu& c, uint32_t count, uint32_t handles, bool all, uint32_t timeout) {
	return civ3::platform_import(c, civ3::imports::WaitForMultipleObjects, {count, handles, all ? 1u : 0u, timeout});
}
} // namespace platform::sync
