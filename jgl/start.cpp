// jgl.dll's entry, _DllMainCRTStartup (0x10050260), which the HLE calls once,
// for DLL_PROCESS_ATTACH, when the exe loads the library
// (hle/src/k32_process.cpp's load_library), and never for a detach
// (FreeLibrary keeps it, and the process ends in ExitProcess). Of what the
// original starts, later code reads only what is set here:
//
// - the debug C runtime's start-up (_CRT_INIT, 0x10050120: its heap, thread
//   data, locks, streams, command line, environment, multibyte tables and
//   floating point) makes state that only the runtime reads, which is
//   dropped with it (jgl/crt.cpp). Its _setdefaultprecision sets the x87's
//   precision to 53 bits, which it already is;
// - the static initializers of its __xc table (0x1006c004 to 0x1006c014)
//   give the object list and the global at 0x10070d54 zeros, which the image
//   has already, and vtables that nothing reads
//   (tools/tester/data/jgl-areas.toml, `interface_vtables`); and the three
//   growing arrays the same, but for their growth of 1 (0x1003b13b,
//   0x1003b1db), which graphsy's append reads of the display's modes and
//   their records (jgl/graphsy.cpp). The third array (0x10070f08) is read
//   only by its own atexit destructor, which never runs;
// - DllMain (0x1003b250) makes a critical section (0x10070edc) that nothing
//   enters, and returns 1.

#include "jgl/graphsy.h"
#include "civ3/guest/jgl_override.h"

#include <mutex>

namespace jgl::startup {
uint32_t attach(rc::Cpu& c, uint32_t, uint32_t, uint32_t);
}

JGL_NATIVE(stdcall, jgl::startup::attach, dll_entry);

void jgl::initialize_display_lists(rc::Cpu& c) {
	static std::once_flag initialized;
	std::call_once(initialized, [&] {
		the_display_modes(c).growth() = 1;
		the_display_mode_records(c).growth() = 1;
	});
}

uint32_t jgl::startup::attach(rc::Cpu& c, uint32_t, uint32_t, uint32_t) {
	initialize_display_lists(c);
	return 1;
}

JGL_ADAPTER(dll_entry, jgl::startup::attach);
