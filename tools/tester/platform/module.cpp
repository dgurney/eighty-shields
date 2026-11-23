// The native module API and original Win32 imports use the same stubs.
#include "platform/module.h"
#include "civ3/guest/override.h"

namespace platform::module {

Handle open(rc::Cpu& c, uint32_t name) { return civ3::platform_import(c, civ3::imports::LoadLibraryA, {name}); }
void close(rc::Cpu& c, Handle handle) { civ3::platform_import(c, civ3::imports::FreeLibrary, {handle}); }
uint32_t symbol(rc::Cpu& c, Handle handle, uint32_t name) {
	return civ3::platform_import(c, civ3::imports::GetProcAddress, {handle, name});
}
uint32_t ordinal(rc::Cpu& c, Handle handle, uint16_t number) {
	return civ3::platform_import(c, civ3::imports::GetProcAddress, {handle, number});
}

} // namespace platform::module
