// MSVC 6 _purecall.

#include "civ3/crt/runtime.h"
#include "civ3/guest/override.h"
#include "platform/process.h"

// _purecall (0x0064a3e7)
void pure_virtual_call_error() {
	constexpr uint32_t pure_virtual_call = 25;
	platform::process::runtime_error(pure_virtual_call, "R6025, pure virtual function call");
}

