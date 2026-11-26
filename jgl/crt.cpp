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
#include "civ3/guest/bytes.h"
#include "civ3/guest/diagnostics.h"
#include "jgl/crt.h"
#include "platform/heap.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

// _heap_alloc_dbg (0x1004e2c6 to 0x1004e2d5): a request whose size, or size
// with the header and guards, is past the most _heap_alloc_base takes is
// reported; one whose sum wraps past 0 is taken.
constexpr uint32_t overhead = 0x24, most = 0xffffffe0;

// MessageBoxA's answers, and the style of the runtime's report:
// MB_ABORTRETRYIGNORE | MB_ICONHAND | MB_TASKMODAL | MB_SETFOREGROUND.
constexpr uint32_t id_abort = 3, id_retry = 4;
constexpr uint32_t report_style = 0x12012;
// CrtMessageWindow's buffers (0x100517de): the program's name (MAX_PATH),
// and its message (0x1000 bytes), below the caller's esp.
constexpr uint32_t name_size = 0x104, text_size = 0x1000, frame = name_size + text_size;
// The longest program name the report shows whole (MAXLINELEN).
constexpr size_t longest_name = 0x40;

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
civ3::gaddr<void> invalid_size(rc::Cpu& c, uint32_t size) {
	const civ3::Frame locals(c);
	const civ3::Text<name_size> name = locals.local<char[name_size]>(frame);
	const civ3::Text<text_size> text = locals.local<char[text_size]>(text_size);
	std::string program = "<program name unknown>";
	if (civ3::platform_at<platform::module::file_name>(c, frame, 0u, civ3::to_platform(name.ptr()), name_size))
		program = name.get();
	if (program.size() > longest_name) program = "..." + program.substr(program.size() - longest_name + 3);
	char message[64];
	std::snprintf(message, sizeof message, "Invalid allocation size: %u bytes.\n", size); // raw: a host buffer
	const std::string shown =
	    "Debug Error!\n\nProgram: " + program + "\n\n" + message + "\n\n(Press Retry to debug the application)";
	civ3::bytes_of(text).strcpy(shown.c_str());
	const civ3::Bytes caption = civ3::bytes_of(text) + static_cast<uint32_t>(shown.size() + 1);
	caption.strcpy("Microsoft Visual C++ Debug Library");
	const uint32_t answer = civ3::platform_at<platform::dialog::message>(c, frame, 0, civ3::to_platform(text.ptr()),
	                                                                    civ3::to_platform(caption.ptr()), report_style);
	if (answer == id_abort) {
		civ3::platform_at<platform::lifetime::terminate>(c, frame, 3);
		civ3::trap_at(c, civ3::DiagnosticSite::jgl_debug_heap_retry, "ExitProcess returned");
	}
	if (answer == id_retry) civ3::trap_at(c, civ3::DiagnosticSite::jgl_debug_heap_retry, "int3 of jgl.dll's debug heap's report of an allocation's size");
	return nullptr;
}

// _nh_malloc_dbg (0x1004e120): no new handler is ever set (_pnhHeap,
// 0x10071038, which nothing writes), so a failed allocation is null for
// malloc and operator new alike. A request of 0 bytes is a block.
civ3::gaddr<void> allocate(rc::Cpu& c, uint32_t size) {
	const uint32_t whole = size + overhead;
	if (size > most || whole > most) return invalid_size(c, size);
	if (whole < overhead) civ3::trap_at(c, civ3::DiagnosticSite::jgl_debug_heap_wrapped_fill, "jgl.dll's debug heap fills a block past the end of guest memory");
	return civ3::from_platform<civ3::gaddr<void>>(platform::heap::allocate(c, heap(), size, true));
}

} // namespace

civ3::gaddr<void> jgl::crt::malloc(rc::Cpu& c, uint32_t size) { return allocate(c, size); }

civ3::gaddr<void> jgl::crt::operator_new(rc::Cpu& c, uint32_t size) { return allocate(c, size); }

// free goes through _free_dbg, whose unlock leaves LeaveCriticalSection's 0
// in eax, for a null block too; sprite slot 0x08 returns it (jgl/sprite.cpp).
uint32_t jgl::crt::free(rc::Cpu&, civ3::gaddr<void> block) {
	if (block) platform::heap::release(heap(), civ3::to_platform(block));
	return 0;
}

// operator delete returns at once for a null block, leaving eax as it was.
uint32_t jgl::crt::operator_delete(rc::Cpu& c, civ3::gaddr<void> block) {
	if (!block) return civ3::previous_result(c);
	platform::heap::release(heap(), civ3::to_platform(block));
	return 0;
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
void jgl::crt::exit(rc::Cpu& c, uint32_t status) {
	platform::lifetime::terminate(c, status);
	civ3::trap_at_return(c, "ExitProcess returned");
}

JGL_ADAPTER(crt_exit, jgl::crt::exit);
