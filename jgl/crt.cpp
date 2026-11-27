// jgl's debug runtime reports oversized requests and returns zero-filled blocks.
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

// _heap_alloc_dbg (0x1004e2c6): reject sizes (or size + header/guards) above
// `most`, unless the sum wraps around 0.
constexpr uint32_t overhead = 0x24, most = 0xffffffe0;

// MB_ABORTRETRYIGNORE | MB_ICONHAND | MB_TASKMODAL | MB_SETFOREGROUND.
constexpr uint32_t id_abort = 3, id_retry = 4;
constexpr uint32_t report_style = 0x12012;
constexpr uint32_t name_size = 0x104, text_size = 0x1000;
constexpr size_t longest_name = 0x40;

// _CrtDbgReport / CrtMessageWindow (0x1004e2e8, 0x10051790): show the debug CRT
// error dialog; Abort terminates with 3, Retry traps, Ignore returns null.
civ3::gaddr<void> invalid_size(uint32_t size) {
	civ3::storage_t<char[name_size]> name_storage{};
	const civ3::Text<name_size> name = civ3::local_view<char[name_size]>(name_storage);
	civ3::storage_t<char[text_size]> text_storage{};
	const civ3::Text<text_size> text = civ3::local_view<char[text_size]>(text_storage);
	std::string program = "<program name unknown>";
	if (platform::module::file_name(name_storage, name_size))
		program = name.get();
	if (program.size() > longest_name) program = "..." + program.substr(program.size() - longest_name + 3);
	char message[64];
	std::snprintf(message, sizeof message, "Invalid allocation size: %u bytes.\n", size);
	const std::string shown =
	    "Debug Error!\n\nProgram: " + program + "\n\n" + message + "\n\n(Press Retry to debug the application)";
	civ3::bytes_of(text).strcpy(shown.c_str());
	const civ3::Bytes caption = civ3::bytes_of(text) + static_cast<uint32_t>(shown.size() + 1);
	caption.strcpy("Microsoft Visual C++ Debug Library");
	const uint32_t answer = platform::dialog::message(0, civ3::host_text(text.ptr()), civ3::host_text(caption.ptr()), report_style);
	if (answer == id_abort) {
		platform::lifetime::terminate(3);
		civ3::trap_at(civ3::DiagnosticSite::jgl_debug_heap_retry, "ExitProcess returned");
	}
	if (answer == id_retry) civ3::trap_at(civ3::DiagnosticSite::jgl_debug_heap_retry, "int3 of jgl.dll's debug heap's report of an allocation's size");
	return nullptr;
}

// _nh_malloc_dbg (0x1004e120): no new-handler is ever installed.
civ3::gaddr<void> allocate(uint32_t size) {
	const uint32_t whole = size + overhead;
	if (size > most || whole > most) return invalid_size(size);
	if (whole < overhead) civ3::trap_at(civ3::DiagnosticSite::jgl_debug_heap_wrapped_fill, "jgl.dll's debug heap fills a block past the end of guest memory");
	return civ3::pointer_from_host<void>(platform::heap::allocate(size));
}

} // namespace

civ3::gaddr<void> jgl::crt::malloc(uint32_t size) { return allocate(size); }

civ3::gaddr<void> jgl::crt::operator_new(uint32_t size) { return allocate(size); }

// _free_dbg returns 0 (used by sprite slot 0x08).
uint32_t jgl::crt::free(civ3::gaddr<void> block) {
	if (block) platform::heap::release(civ3::host_buffer(block));
	return 0;
}

uint32_t jgl::crt::operator_delete(civ3::gaddr<void> block) {
	if (!block) return 0u;
	platform::heap::release(civ3::host_buffer(block));
	return 0;
}

// doexit (0x1004df60): terminate immediately without running the exe's static destructors.
void jgl::crt::exit(uint32_t status) {
	platform::lifetime::terminate(status);
	civ3::trap_at_return("ExitProcess returned");
}

