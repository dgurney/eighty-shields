// What jgl.dll's code takes of the debug C runtime it links (#379): its heap,
// on a TLSF heap of jgl's own in guest memory (platform/heap.h), as the
// runtime's was a heap of its own (_heap_init's HeapCreate, 0x10056be0), and
// its exit. The rest of the runtime is dropped
// (tools/tester/data/jgl-areas.toml, docs/ARCHITECTURE.md, "Dropped
// libraries"). A block keeps no header or guards, which only the runtime's
// own checks read, and its bytes are zeros until they are written, where the
// debug runtime filled them with 0xcd: what jgl's code and the platform read
// of a block before writing it (docs/re/heap.md, "jgl.dll's debug heap")
// takes the sensible reading of nothing set (docs/re/departures.md,
// "jgl.dll's new blocks").
//
// The tester runs the originals in place of these (platform = true).

#include "platform/lifetime.h"
#include "platform/dialog.h"
#include "platform/module.h"
#include "civ3/guest/jgl_override.h"
#include "civ3/guest/native.h"
#include "civ3/guest/view.h"
#include "platform/heap.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace jgl::crt {

civ3::gaddr<void> malloc(rc::Cpu& c, uint32_t size);
civ3::gaddr<void> operator_new(rc::Cpu& c, uint32_t size);
void free(rc::Cpu& c, civ3::gaddr<void> block);
void operator_delete(rc::Cpu& c, civ3::gaddr<void> block);

} // namespace jgl::crt

JGL_NATIVE(cdecl, jgl::crt::malloc, crt_malloc);
JGL_NATIVE(cdecl, jgl::crt::operator_new, crt_operator_new);
JGL_NATIVE(cdecl, jgl::crt::free, crt_free);
JGL_NATIVE(cdecl, jgl::crt::operator_delete, crt_operator_delete);

namespace {

// _heap_alloc_dbg (0x1004e2c6 to 0x1004e2d5): a request whose size, or size
// with the header and guards, is past the most _heap_alloc_base takes is
// reported; one whose sum wraps past 0 is taken.
constexpr uint32_t overhead = 0x24, most = 0xffffffe0;
// The int3 that the report's Retry runs (0x1004e2f5), and the fill of the
// block that a wrapped sum gives (0x1004e4be), past the end of guest memory.
constexpr uint32_t retry_break = 0x1004e2f5, wrapped_fill = 0x1004e4be;

// MessageBoxA's answers, and the style of the runtime's report:
// MB_ABORTRETRYIGNORE | MB_ICONHAND | MB_TASKMODAL | MB_SETFOREGROUND.
constexpr uint32_t id_abort = 3, id_retry = 4;
constexpr uint32_t report_style = 0x12012;
// CrtMessageWindow's buffers (0x100517de): the program's name (MAX_PATH),
// and its message (0x1000 bytes), below the caller's esp.
constexpr uint32_t name_size = 0x104, text_size = 0x1000, frame = name_size + text_size;
// The longest program name the report shows whole (MAXLINELEN).
constexpr size_t longest_name = 0x40;

void put(rc::Cpu& c, uint32_t at, const std::string& text) {
	civ3::guest_copy(c, at, text.c_str(), text.size() + 1);
}

uint32_t heap() {
	static const uint32_t made = platform::heap::create();
	return made;
}

// _CrtDbgReport(_CRT_ERROR, ..., "Invalid allocation size: %u bytes.\n")
// (0x1004e2e8): _CRT_ERROR's mode is only a window (_CrtDbgMode, 0x1006c968,
// which nothing writes) and no report hook is set, so CrtMessageWindow
// (0x10051790) shows its message box. Abort raises SIGABRT, whose default
// is _exit(3): the process ends without the atexit table; Retry breaks
// into the debugger; Ignore makes the allocation fail. The box's owner, the
// active window's last popup, is none here: the platform's message box has
// no owner.
uint32_t invalid_size(rc::Cpu& c, uint32_t size) {
	const uint32_t name = c.esp - frame, text = name + name_size;
	std::string program = "<program name unknown>";
	if (civ3::platform_at<platform::module::file_name>(c, frame, 0u, name, name_size))
		program = civ3::ptr(c, name);
	if (program.size() > longest_name) program = "..." + program.substr(program.size() - longest_name + 3);
	char message[64];
	std::snprintf(message, sizeof message, "Invalid allocation size: %u bytes.\n", size); // raw: a host buffer
	const std::string shown =
	    "Debug Error!\n\nProgram: " + program + "\n\n" + message + "\n\n(Press Retry to debug the application)";
	put(c, text, shown);
	const uint32_t caption = text + static_cast<uint32_t>(shown.size()) + 1;
	put(c, caption, "Microsoft Visual C++ Debug Library");
	const uint32_t answer = civ3::platform_at<platform::dialog::message>(c, frame, 0, text, caption, report_style);
	if (answer == id_abort) {
		civ3::platform_at<platform::lifetime::terminate>(c, frame, 3);
		rc::trap(c, retry_break, "ExitProcess returned");
	}
	if (answer == id_retry) rc::trap(c, retry_break, "int3 of jgl.dll's debug heap's report of an allocation's size");
	return 0;
}

// _nh_malloc_dbg (0x1004e120): no new handler is ever set (_pnhHeap,
// 0x10071038, which nothing writes), so a failed allocation is null for
// malloc and operator new alike. A request of 0 bytes is a block.
uint32_t allocate(rc::Cpu& c, uint32_t size) {
	const uint32_t whole = size + overhead;
	if (size > most || whole > most) return invalid_size(c, size);
	if (whole < overhead) rc::trap(c, wrapped_fill, "jgl.dll's debug heap fills a block past the end of guest memory");
	return platform::heap::allocate(c, heap(), size, true);
}

} // namespace

civ3::gaddr<void> jgl::crt::malloc(rc::Cpu& c, uint32_t size) { return allocate(c, size); }

civ3::gaddr<void> jgl::crt::operator_new(rc::Cpu& c, uint32_t size) { return allocate(c, size); }

// free goes through _free_dbg, whose unlock leaves LeaveCriticalSection's 0
// in eax, for a null block too; sprite slot 0x08 returns it (jgl/sprite.cpp).
void jgl::crt::free(rc::Cpu& c, civ3::gaddr<void> block) {
	if (block.addr) platform::heap::release(heap(), block.addr);
	c.eax = 0;
}

// operator delete returns at once for a null block, leaving eax as it was.
void jgl::crt::operator_delete(rc::Cpu& c, civ3::gaddr<void> block) {
	if (!block.addr) return;
	platform::heap::release(heap(), block.addr);
	c.eax = 0;
}

JGL_ADAPTER(crt_malloc, jgl::crt::malloc);
JGL_ADAPTER(crt_operator_new, jgl::crt::operator_new);
JGL_ADAPTER(crt_free, jgl::crt::free);
JGL_ADAPTER(crt_operator_delete, jgl::crt::operator_delete);

// exit(4), which surface create calls where it makes no DIB section
// (jgl/surface.cpp): doexit (0x1004df60) runs jgl's atexit table, which only
// frees the display modes' arrays and the object list's nodes, and its
// terminators, which flush no stream (jgl.dll opens none) and put back the
// unhandled exception filter, which nothing calls; then ExitProcess. So the
// process ends as ExitProcess ends it, without the game's static destructors,
// which are the exe's (platform::lifetime::exit runs those).
JGL_CDECL(crt_exit) {
	platform::lifetime::terminate(c, A(0));
	rc::trap(c, rc::rd32(c.mem, c.esp), "ExitProcess returned");
}
