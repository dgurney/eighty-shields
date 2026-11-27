#pragma once

#include "civ3/guest/hand_written.h"
#include "civ3/guest/platform.h"
#include "civ3/guest/view.h"
#include "platform/process.h"

namespace civ3 {

// Original instruction sites reported by the platform's diagnostics. The
// exception sites identify the calls of _CxxThrowException, not the entries
// of the functions that make the exception objects.
enum class DiagnosticSite : uint32_t {
	vector_subscript_throw = 0x00576da0,
	lava_subscript_throw = 0x004f73b0,
	unit_row_subscript_throw = 0x005772a0,
	string_length_throw = 0x00499803,
	flavor_version_throw = 0x0052cd79,
	flavors_version_throw = 0x0052d31d,
	network_remark = 0x00499900,
	jgl_debug_heap_retry = 0x1004e2f5,
	jgl_debug_heap_wrapped_fill = 0x1004e4be,
};

[[noreturn]] inline void uncaught_throw_at(DiagnosticSite site, const char* type, std::string_view what) {
	platform::process::uncaught_throw(static_cast<uint32_t>(site), type, what);
}

[[noreturn]] inline void trap_at(rc::Cpu& c, DiagnosticSite site, const char* reason) {
	trap_at_address(c, static_cast<uint32_t>(site), reason);
}

} // namespace civ3
